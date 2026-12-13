#!/usr/bin/env python3
"""
Open Watcom v2 x86 compilation & assembly diff harness for Roland Garros 1998 (rg983dfx.exe).

Compiles decompiled C modules using Open Watcom v2 (`wcc386 -mf -4r -zp1 -bt=nt`) inside
Docker (`rg98-watcom:latest`), disassembles with `wdis`, and compares normalized x86
instruction sequences against the original Full CD `rg983dfx.exe` binary.

Usage:
    python3 tools/diff_func.py --report
    python3 tools/diff_func.py --func crt_rand
"""

import argparse
import difflib
import os
import re
import struct
import subprocess
import sys
import tempfile

# Try Capstone from current Python or retrokit's uv venv
try:
    import capstone
except ImportError:
    retro_site = os.path.expanduser("~/.local/share/uv/tools/retrokit/lib")
    if os.path.isdir(retro_site):
        for entry in os.listdir(retro_site):
            cand = os.path.join(retro_site, entry, "site-packages")
            if os.path.isdir(cand) and cand not in sys.path:
                sys.path.insert(0, cand)
    import capstone

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PORT_C_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, ".."))
DEFAULT_EXE = os.path.abspath(
    os.path.join(PORT_C_DIR, "..", "analysis", "CD_FULL", "installed", "rg98", "rg98", "rg983dfx.exe")
)
DOCKER_IMAGE = "rg98-watcom:latest"

# Phase 3 critical functions tracked in the Watcom x86 diff report:
# (func_name, source_file_rel, orig_va, orig_size)
PHASE3_TARGETS = [
    ("crt_rand",                   "src/game/rng.c",       0x0046dadd, 36),
    ("rg_round_half_up",           "src/data/tables.c",    0x00453598, 114),
    ("gfx_build_sincos_luts",      "src/data/tables.c",    0x0041a104, 298),
    ("gfx_build_gouraud_sqrt_lut", "src/data/tables.c",    0x0041a22e, 93),
    ("gfx_build_aux_trig_luts",    "src/data/tables.c",    0x0041a28b, 203),
    ("gfx_build_invz_luts",        "src/data/tables.c",    0x0041a356, 172),
    ("gfx_build_sq_lut",           "src/data/tables.c",    0x0041a402, 75),
    ("gfx_build_abs_lut",          "src/data/tables.c",    0x0041a44d, 76),
    ("gfx_build_palette_luma_lut", "src/data/tables.c",    0x0045337b, 160),
    ("zbucket_clear_all",          "src/game/render_3d.c", 0x00458deb, 67),
    ("asm3d_wrap_deg",             "src/game/render_3d.c", 0x004017f3, 39),
    ("asm3d_wrap_ang32",           "src/game/render_3d.c", 0x004028a7, 39),
    ("camera_compute_lookat",      "src/game/camera.c",    0x0040a40e, 390),
    ("camera_update_showcase",     "src/game/camera.c",    0x0040c2af, 257),
    ("camera_select_next",         "src/game/camera.c",    0x0040d145, 171),
    ("camera_alloc_default",       "src/game/camera.c",    0x0040d1f0, 295),
    ("camera_cb_noop",             "src/game/camera.c",    0x0040caad, 31),
    # Phase 4A critical functions (ball_physics.c, ai.c, player_sim.c)
    ("math_dist3d_i16",            "src/game/ball_physics.c", 0x0045771a, 262),
    ("ball_is_inside_arena",       "src/game/ball_physics.c", 0x004556fa, 182),
    ("ball_is_in_service_box_z",   "src/game/ball_physics.c", 0x00455c78, 146),
    ("ball_flag_body_hit",         "src/game/ball_physics.c", 0x00456dad, 74),
    ("players_check_all_ready",    "src/game/ball_physics.c", 0x00455d0a, 114),
    ("players_all_anims_done",     "src/game/ball_physics.c", 0x00455d7c, 97),
    ("ai_select_active_button_stats", "src/game/ai.c",        0x0041c89e, 1113),
    ("ai_reset_shot_prep",         "src/game/ai.c",           0x0041ddcc, 214),
    ("player_human_post_update",   "src/game/player_sim.c",   0x00431f41, 113),
    ("player_ai_post_update",      "src/game/player_sim.c",   0x0043e7c3, 113),
    # Phase 4B critical functions (audio_logic.c, match.c)
    ("timer_cb_30hz_sim_input",    "src/game/audio_logic.c",  0x00468ce0, 249),
    ("audio_redbook_stop",         "src/game/audio_logic.c",  0x00469d27, 71),
    ("audio_redbook_play_track",   "src/game/audio_logic.c",  0x00469d6e, 129),
    ("match_poll_redbook_music",   "src/game/audio_logic.c",  0x0045a407, 212),
    ("match_format_clock_hud",     "src/game/match.c",        0x0045e087, 366),
    ("match_format_serve_speed",   "src/game/match.c",        0x0045e1f5, 415),
    # Phase 4C critical functions (menu.c, tournament.c, main_loop.c)
    ("timer_cb_28hz_menu_tick",    "src/game/menu.c",         0x0042ea8c, 48),
    ("menu_get_page_ptr_by_name",  "src/game/menu.c",         0x004595df, 102),
    ("atp_toggle_tournament_enroll","src/game/tournament.c",  0x0044c9c8, 723),
]


def load_pe_sections(exe_path):
    data = open(exe_path, "rb").read()
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe_off + 6)[0]
    opt_sz = struct.unpack_from("<H", data, pe_off + 20)[0]
    img_base = struct.unpack_from("<I", data, pe_off + 24 + 28)[0]
    sec_off = pe_off + 24 + opt_sz
    secs = []
    for i in range(nsec):
        s = sec_off + i * 40
        vsz, va, rsz, rptr = struct.unpack_from("<IIII", data, s + 8)
        secs.append((img_base + va, vsz, rptr, rsz))
    return data, secs


def read_va(data, secs, va, size):
    for sva, _vsz, rp, rs in secs:
        if sva <= va < sva + rs:
            off = rp + (va - sva)
            return data[off : off + size]
    raise ValueError(f"VA 0x{va:08x} not found in PE sections")


def disasm_orig(data, secs, va, size):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    raw = read_va(data, secs, va, size)
    insns = []
    for ins in md.disasm(raw, va):
        insns.append((ins.mnemonic.lower(), ins.op_str.lower()))
    return insns


def compile_and_disasm_watcom(src_rel):
    """Compile a C file with Open Watcom v2 inside Docker and return {func_name: [(mnem, ops)]}."""
    with tempfile.TemporaryDirectory(prefix="rg98_ow_") as tmpdir:
        base = os.path.splitext(os.path.basename(src_rel))[0]
        obj_name = f"{base}.obj"
        # Watcom 10.5 ABI flags: flat 32-bit (-mf), register convention (-4r), 1-byte pack (-zp1),
        # NT target (-bt=nt), C99 (-za99), -od (unoptimized, matching full frame pointers & __CHK).
        cmd = [
            "docker", "run", "--rm", "--platform", "linux/amd64",
            "-v", f"{PORT_C_DIR}:/work:ro",
            "-v", f"{tmpdir}:/out",
            DOCKER_IMAGE,
            "sh", "-c",
            (
                f"wcc386 -q -mf -4r -zp1 -bt=nt -od -za99 -i=/work/include "
                f"-fo=/out/{obj_name} /work/{src_rel} && "
                f"wdis -a -s /out/{obj_name}"
            ),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"Watcom compile failed for {src_rel}:\n{res.stdout}\n{res.stderr}")
        return parse_wdis_output(res.stdout)


def parse_wdis_output(wdis_text):
    """Parse `wdis -a -s` assembly listing into {func_name: [(mnem, ops)]}."""
    funcs = {}
    cur_fn = None
    # Function label lines in wdis -a look like: `crt_rand_:` or `crt_rand:`
    label_re = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*):\s*$")
    insn_re = re.compile(r"^\s+([a-z][a-z0-9]*)\b(.*)$")
    directives = {
        "segment", "ends", "assume", "public", "extrn", "db", "dw", "dd",
        "dq", "align", "end", "group", "dgroup", "org", "proc", "endp",
    }

    for line in wdis_text.splitlines():
        s = line.strip()
        if not s or s.startswith(";") or s.startswith("."):
            continue
        m_lbl = label_re.match(s)
        if m_lbl:
            lbl = m_lbl.group(1)
            # Local jump labels look like L$1, L$2
            if not lbl.startswith("L$"):
                cur_fn = lbl.rstrip("_")
                funcs.setdefault(cur_fn, [])
            continue
        if cur_fn is None:
            continue
        # Strip inline comments
        code_part = line.split(";", 1)[0]
        m_ins = insn_re.match(code_part)
        if m_ins:
            mnem = m_ins.group(1).lower()
            if mnem in directives:
                continue
            ops = re.sub(r"\s+", " ", m_ins.group(2).strip().lower())
            funcs[cur_fn].append((mnem, ops))
    return funcs


def normalize_mnem(mnem):
    """Normalize equivalent x86 mnemonics between Capstone and wdis."""
    aliases = {
        "movzx": "movzx",
        "movsx": "movsx",
        "jmp": "jmp",
        "ret": "ret",
        "retn": "ret",
        "faddp": "faddp",
        "fmulp": "fmulp",
        "fsubp": "fsubp",
        "fdivp": "fdivp",
        "sal": "shl",
        "je": "je",
        "jz": "je",
        "jne": "jne",
        "jnz": "jne",
        "jb": "jb",
        "jc": "jb",
        "jae": "jae",
        "jnc": "jae",
    }
    return aliases.get(mnem, mnem)


def compare_insns(orig_insns, new_insns):
    orig_m = [normalize_mnem(m) for m, _ in orig_insns]
    new_m = [normalize_mnem(m) for m, _ in new_insns]
    ratio = difflib.SequenceMatcher(None, orig_m, new_m).ratio()
    return ratio, orig_m, new_m


def main():
    ap = argparse.ArgumentParser(description="Open Watcom v2 x86 assembly diff harness")
    ap.add_argument("--exe", default=DEFAULT_EXE, help="Path to original rg983dfx.exe")
    ap.add_argument("--report", action="store_true", help="Print similarity report for all Phase 3 targets")
    ap.add_argument("--func", default=None, help="Show detailed assembly diff for a specific function")
    args = ap.parse_args()

    if not os.path.isfile(args.exe):
        print(f"ERROR: original binary not found at {args.exe}", file=sys.stderr)
        return 1

    pe_data, pe_secs = load_pe_sections(args.exe)

    targets = PHASE3_TARGETS
    if args.func:
        targets = [t for t in PHASE3_TARGETS if t[0] == args.func]
        if not targets:
            print(f"ERROR: unknown function '{args.func}'", file=sys.stderr)
            return 1

    compiled_cache = {}
    for _fn, src_rel, _va, _sz in targets:
        if src_rel not in compiled_cache:
            compiled_cache[src_rel] = compile_and_disasm_watcom(src_rel)

    print(f"{'Function':<28} {'Orig VA':<11} {'Orig Insns':>10} {'OW2 Insns':>10} {'Mnemonic Sim':>13}")
    print("-" * 78)
    scores = []
    for fn, src_rel, va, sz in targets:
        orig_insns = disasm_orig(pe_data, pe_secs, va, sz)
        ow_funcs = compiled_cache[src_rel]
        new_insns = ow_funcs.get(fn, [])
        ratio, orig_m, new_m = compare_insns(orig_insns, new_insns)
        scores.append(ratio)
        print(f"{fn:<28} 0x{va:08x}  {len(orig_insns):>10} {len(new_insns):>10} {ratio * 100:>12.1f}%")
        if args.func:
            print("\n--- Normalized mnemonic diff (orig vs OW2) ---")
            for line in difflib.unified_diff(orig_m, new_m, fromfile=f"orig:0x{va:08x}", tofile=f"ow2:{fn}", lineterm=""):
                print(line)

    if scores:
        avg = sum(scores) / len(scores)
        print("-" * 78)
        print(f"Compiled {len(compiled_cache)} TU(s) cleanly with Open Watcom v2 (-mf -4r -zp1); avg mnemonic similarity: {avg * 100:.1f}%")
    return 0


if __name__ == "__main__":
    sys.exit(main())
