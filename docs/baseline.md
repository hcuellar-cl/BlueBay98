# Native port baseline and fidelity gaps

Use the recovered code, external captures, and native regression results as distinct evidence. A native test passing in two build modes establishes consistency for the tested inputs. References to the original executable and Watcom mnemonic similarity establish traceability for the functions examined. Behavioral equivalence requires matched inputs and observed outputs.

| Area | Evidence in the current build | Open comparison |
| --- | --- | --- |
| Physics and AI | The full demo completed in 43,029 ticks with 111 points (`0–2`), and `RG98_PLAY_ENGLAND=1` won all five England rounds `2–0` (171,935 ticks, 531 points, 1,204 human returns). The service probe matched release and contact coordinates on both sides, and the x86 reference probe matched `0x004061e8` (7 × 640 = 4,480 points + bounces/net), `0x004647a1` (88/88 control curves), `0x0045d72c` (`INTERF.DAT` Amateur/Pro), `0x0041ccf7` (7/7 normalizer branches), `0x0041a681` (4/4 live `viseur16m.bnk` reticle cases), `0x0041b330` (6/6 full end-to-end shots incl. Magnus aerodynamics), and `0x00462efe` (6/6 hit volumes) bit for bit in Unicorn x86-32. | Optional side-by-side manual multi-shot Win32 rally trace capture. |
| Camera | The preview opens with an elevated baseline camera and adaptive pullback. F5 makes the loaded camera table available. Replay restores the captured camera during drawing. Unicorn x86 checks matched `camera_compute_lookat` (`0x0040a40e`), `camera_update_showcase` (`0x0040c2af`, position and rotation), `camera_update_mode_a` (`0x0040a919`, including 64-entry ring smoother; 1-ULP x87 80-bit vs IEEE-754 double boundary at `220 / 2.2`), and `camera_update_mode_b` (`0x0040b654`, including orbits 107/108). | Compare full-rally camera switches and projected court landmarks at the same game event against a Win32 capture. The preview default is a design choice. |
| Menus | Local match setup and the season pages draw the original `.mnu` art, fonts and hit regions. Season matches update the tournament and rankings. | Verify navigation and state transitions for each exposed feature. The preview has an independent visual design. |
| Players and scene | Player sprites, shadows, net, ball, `viseur16m.bnk` aiming reticle and sky use original assets. Locked `.A60` paths (`+0x3913`) and `+0x50db` root pinning achieved 100% (15/15) pre-contact swing sync in Metal and exact `.A60` contact-frame returns (`SLFO2.A60:51`, `CLFO2.A60:21`, `RLNO1.A60:21`) in live HID desktop QA. | Manual visual playthrough review across all venues. |
| Audio | CoreAudio decodes all eleven supplied tracks and passed the 30 Hz live demo track 11 → 12 transition (`13.070 s` + `0.576 s`). Offline mixer tests verified **30/30** Full CD WAV slots (`frappe1..10`, `serv1..5`, `rebond`, `bande2`, `filet`, `faute`, `applau1/2/18`, etc.) and `0x00462efe` speed-scaled PCM RMS (`0.0113 < 0.0663`, serve `0.0928`). | Subjective listening pass through a full point and music transition. |

The 640 × 480 Metal capture from frame 149 was pixel-identical between Debug ASan/UBSan and Release. Both suites passed 12/12. The comparison used the current ARM64 renderer and the same Full CD inputs. The original screenshots provide visual context for menu structure and court framing.

The native platform work in phase 6 can be exercised while phase 5B presentation and the phase 7 release gate remain open. Use controlled state traces for physics and camera claims. Use capture comparisons for framing and readability. Use an interactive session for controls and audible timing.

[Rendering evidence](renderer.md) · [Native verification](verification.md)

## Demo tick trace

The headless smoke executable can emit a CSV for a 2,400-tick seeded demo. It records position, velocity, trajectory index, service state, bounce flag, dispatched bounce and out cues, point outcome, and both scores. The trace checks that a bounce cue matches the current tick and that the out cue matches a new out result.

```sh
build-metal-debug/test_headless_smoke --trace-demo > /tmp/rg98-debug.csv
build-phase5a/test_headless_smoke --trace-demo > /tmp/rg98-release.csv
cmp /tmp/rg98-debug.csv /tmp/rg98-release.csv
```

Before the service changes, the native traces matched byte for byte. The run had 27 points and 34 bounce cues. It did not produce an out result. A separate regression injects an out result and verifies the synchronized caption and cue. Replay checks cover slow playback of the same audio frame, re-entering that frame, and the oldest entry after ring wrap. The native match now clears the bounce flag before each live tick, including serve tosses.


## Native season preview

**Jouer → saison** follows the `.mnu` link to **Menu Saison**. **Nouvelle saison** opens the name and level page, then Choix Joueur, then the Inscriptions map. Up to ten of sixteen tournaments can be enrolled; enrolled names end with `*`. The confirm button fixes the calendar and opens Debut Tournoi for the first enrolled tournament in calendar order, then Debut Tour shows the round and opponent. The go button starts a singles match on the tournament court at the season level. Escape leaves the draw intact. A win advances one round. A loss lets the core play the rest of the tournament; the calendar then plays the tournaments without the human and opens the next enrolled one, or Fin Saison after the last. Classement, Arbre and Fiche Perso return to the page that opened them. Page details and evidence: [season pages](renderer.md#season-pages-phase-8c).

**Charger/Sauver** on Debut Tour lists 16 slots `saison0.sav`..`saison15.sav`; Fin Saison saves `saison%d.end` files, which **Consulter** reopens. On macOS the signed app stores them in `~/Library/Application Support/REA/TennisPreview/`.

The file retains the prior native record layout as a prefix and appends a tagged random seed. The loader still accepts the earlier native layout. It validates records before publishing them, checks bracket indices and pairings, and reconstructs the next opponent from the saved round. Saving writes a unique temporary file in the same directory and renames it after flushing it. Loading a missing or invalid slot leaves the active season untouched. A separate core test covers the earlier native format, a truncated file, and a malformed tournament index.

New seasons use the selected CD profile and the first 49 other enabled entries in index order. The native preview uses the saved DAT filename to recover running speed when a round starts. Draws, AI entries, match simulation, awards with bonus points and rankings follow the original season core (see [season core](renderer.md#season-core-0x00466a830x0046833d)). Saves from the earlier native season model no longer load.
