#!/bin/bash
set -euo pipefail

if [[ $# -ne 5 ]]; then
    printf 'Usage: %s OUTPUT.app ICON.icns NATIVE.app DATA_DIR CD_AUDIO_DIR\n' "$0" >&2
    exit 2
fi

output=$1
icon=$2
native_app=$3
data_dir=$4
audio_dir=$5
if [[ $output != /* || $output != *.app || $native_app != /* || $data_dir != /* || $audio_dir != /* ||
      ! -f $icon || ! -d $native_app || ! -d $data_dir || ! -d $audio_dir ]]; then
    printf 'Provide absolute paths and an existing icon, native app, data directory and audio directory.\n' >&2
    exit 2
fi

parent=$(dirname "$output")
stage=$(mktemp -d "$parent/.bluebay98-launcher.XXXXXX")
trap 'rm -rf "$stage"' EXIT
candidate="$stage/BlueBay98.app"
bundle_id=io.github.hcuellar-cl.bluebay98.launcher

# Quote for the shell, then escape the complete command as an AppleScript string.
python3 - "$native_app" "$data_dir" "$audio_dir" > "$stage/launch.applescript" <<'PY'
import shlex
import sys

command = shlex.join(["/usr/bin/open", "-n", sys.argv[1], "--args", *sys.argv[2:]])
escaped = command.replace("\\", "\\\\").replace('"', '\\"')
# Use the Standard Additions event directly so compilation needs no scripting dictionary.
print(f'«event sysoexec» "{escaped}"')
PY
osacompile -o "$candidate" "$stage/launch.applescript"

plist="$candidate/Contents/Info.plist"
resources="$candidate/Contents/Resources"
/usr/bin/install -m 0644 "$icon" "$resources/applet.icns"
rm -f "$resources/Assets.car"
if plutil -extract CFBundleIconName raw "$plist" >/dev/null 2>&1; then
    plutil -remove CFBundleIconName "$plist"
fi
plutil -replace CFBundleIconFile -string applet.icns "$plist"
plutil -replace CFBundleIdentifier -string "$bundle_id" "$plist"
plutil -replace CFBundleName -string 'BlueBay98' "$plist"
plutil -replace CFBundleDisplayName -string 'BlueBay98' "$plist"
codesign --force --sign - "$candidate"
codesign --verify --strict "$candidate"

backup=
if [[ -e $output ]]; then
    backup=$(mktemp -d "$parent/.bluebay98-previous.XXXXXX")
    mv "$output" "$backup/launcher.backup"
fi
if ! mv "$candidate" "$output"; then
    if [[ -n $backup ]]; then mv "$backup/launcher.backup" "$output"; fi
    exit 1
fi
touch "$output"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$output"
printf 'Launcher installed at %s\n' "$output"
if [[ -n $backup ]]; then printf 'Previous launcher kept at %s/launcher.backup\n' "$backup"; fi
