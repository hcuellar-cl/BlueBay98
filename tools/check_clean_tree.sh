#!/bin/sh
# Release gate for BlueBay98: the repository must never contain original game
# data, binaries or a developer's local paths. Checks every tracked file (and
# files staged for the next commit). Exits 77 outside a Git checkout.
set -eu

root=${1:-.}
cd "$root"
if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    echo "[SKIP] not a Git checkout"
    exit 77
fi

status=0
fail() {
    printf 'FAIL %s: %s\n' "$1" "$2"
    status=1
}

home_prefix='/Us''ers/'
asset_ext='pcx|bnk|spr|bod|cup|a60|ang|psa|mnu|wav|snd|mdi|dig|smk|rpl|iso|bin|img|cab|dll|exe|ico|icns|cur|dab|sav'

files=$(git ls-files --cached)
old_ifs=$IFS
IFS='
'
for f in $files; do
    [ -f "$f" ] || continue
    lower=$(printf '%s' "$f" | tr '[:upper:]' '[:lower:]')
    if printf '%s' "$lower" | grep -Eq "\\.($asset_ext)\$"; then
        fail "$f" "game asset or binary extension"
        continue
    fi
    case "$lower" in
        *.dat) fail "$f" "original .DAT data file"; continue ;;
    esac
    size=$(wc -c < "$f" | tr -d ' ')
    limit=1048576
    # The README demo video is the only file allowed to exceed 1 MB.
    case "$f" in docs/media/*.mp4|docs/media/*.webm) limit=10485760 ;; esac
    if [ "$size" -gt "$limit" ]; then
        fail "$f" "larger than $((limit / 1048576)) MB ($size bytes)"
    fi
    magic=$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')
    case "$magic" in
        52494646*)
            # RIFF also wraps WebP images; reject only WAVE audio.
            form=$(head -c 12 "$f" | tail -c 4)
            if [ "$form" = "WAVE" ]; then fail "$f" "RIFF/WAV data"; fi ;;
        4d5a*) fail "$f" "DOS/PE executable" ;;
        534d4b*) fail "$f" "Smacker video" ;;
        0a0001*|0a0201*|0a0301*|0a0401*|0a0501*) fail "$f" "PCX image" ;;
    esac
    if [ "$f" != "tools/check_clean_tree.sh" ] && grep -Iq "$home_prefix" "$f" 2>/dev/null; then
        fail "$f" "contains an absolute home-directory path"
    fi
done
IFS=$old_ifs

if [ "$status" -eq 0 ]; then
    echo "[PASS] clean tree: $(printf '%s\n' "$files" | wc -l | tr -d ' ') tracked files checked"
fi
exit "$status"
