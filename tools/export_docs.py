#!/usr/bin/env python3
"""Copy the public subset of the research notes into docs/.

Usage: tools/export_docs.py RESEARCH_DOCS_DIR OUTPUT_DOCS_DIR

Links to pages that are not exported (analysis notes, plans, captures of the
original game) keep their text and lose the link. The output must pass
tools/check_clean_tree.sh.
"""
import pathlib
import re
import sys

PAGES = {
    "architecture.md": "architecture.md",
    "bugs_fixed.md": "bugs_fixed.md",
    "structs_globals.md": "structs_globals.md",
    "translation_units.md": "translation_units.md",
    "phase5b_renderer.md": "renderer.md",
    "phase5_audio.md": "audio.md",
    "phase6_viewport_bundle.md": "viewport_bundle.md",
    "phase7_verification.md": "verification.md",
    "native_port_baseline.md": "baseline.md",
}
LINK = re.compile(r"(!?)\[([^\]]*)\]\(([^)\s]+)\)")


def rewrite(text: str, in_formats: bool) -> str:
    def replace(match: re.Match) -> str:
        bang, label, target = match.groups()
        if re.match(r"^[a-z]+://", target) or target.startswith("#"):
            return match.group(0)
        path, _, anchor = target.partition("#")
        name = pathlib.PurePosixPath(path).name
        parent = pathlib.PurePosixPath(path).parent.name
        suffix = f"#{anchor}" if anchor else ""
        if parent == "formats" or (in_formats and "/" not in path and name.endswith(".md")):
            new = name if in_formats else f"formats/{name}"
            return f"{bang}[{label}]({new}{suffix})"
        if name in PAGES and (parent in ("", "docs", "..") or path == name):
            new = PAGES[name] if not in_formats else f"../{PAGES[name]}"
            return f"{bang}[{label}]({new}{suffix})"
        return label  # not published: keep the words only

    return LINK.sub(replace, text)


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    source, output = map(pathlib.Path, sys.argv[1:])
    (output / "formats").mkdir(parents=True, exist_ok=True)
    jobs = [(source / name, output / out, False) for name, out in PAGES.items()]
    jobs += [(p, output / "formats" / p.name, True) for p in sorted((source / "formats").glob("*.md"))]
    for src, dst, in_formats in jobs:
        text = rewrite(src.read_text(encoding="utf-8"), in_formats)
        if "/Us" "ers/" in text:
            print(f"{src}: absolute home path", file=sys.stderr)
            return 1
        dst.write_text(text, encoding="utf-8")
        print(f"{dst.relative_to(output)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
