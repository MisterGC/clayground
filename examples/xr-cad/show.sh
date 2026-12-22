#!/usr/bin/env bash
# (c) Clayground Contributors - MIT License, see "LICENSE" file
#
# Shows a CAD file of your own in the built xr-cad example:
#
#   examples/xr-cad/show.sh window <file> [--y-up]   in a window
#   examples/xr-cad/show.sh sim <file> [--y-up]      in the VR runtime that is
#                                                    on, such as Meta's simulator
#   examples/xr-cad/show.sh quest <file> [--y-up]    on the Quest 3 on the cable,
#                                                    where xr_cad is installed
#   examples/xr-cad/show.sh forget                   takes the file off the Quest
#
# --y-up is for a file whose Y axis points up. A file that is not a .dxf is
# taken for a DWG and converted with dwg2dxf (LibreDWG, `brew install
# libredwg`) in a temporary folder. The file never enters the repository.
#
# CLAY_BUILD names the build folder (default: build), QUEST_ADB the adb to use.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
build="${CLAY_BUILD:-$here/../../build}"
adb="${QUEST_ADB:-$(command -v adb || echo "${ANDROID_SDK_ROOT:-/opt/homebrew/share/android-commandlinetools}/platform-tools/adb")}"
package="org.clayground.xr_cad"
# Readable for an app without a permission; it stays there until `forget`
on_quest="/data/local/tmp/clay-xr-cad.dxf"

usage() { sed -n '4,17p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }

mode="${1:-}"
case "$mode" in
window|sim|quest) [[ $# -ge 2 ]] || usage ;;
forget)
    "$adb" shell am force-stop "$package"
    "$adb" shell rm -f "$on_quest"
    exit ;;
*) usage ;;
esac
file="$2"
shift 2
for option in "$@"; do [[ "$option" == "--y-up" ]] || usage; done
[[ -f "$file" ]] || { echo "no such file: $file" >&2; exit 1; }
file="$(cd "$(dirname "$file")" && pwd)/$(basename "$file")"

temp="$(mktemp -d)"
trap 'rm -rf "$temp"' EXIT
case "$file" in
*.dxf|*.DXF) dxf="$file" ;;
*)
    command -v dwg2dxf > /dev/null || {
        echo "$file is not a .dxf, and dwg2dxf is not installed (brew install libredwg)" >&2; exit 1; }
    dxf="$temp/drawing.dxf"
    dwg2dxf -o "$dxf" "$file"
    [[ -s "$dxf" ]] || { echo "dwg2dxf wrote no DXF" >&2; exit 1; } ;;
esac

if [[ "$mode" == "quest" ]]; then
    "$adb" push "$dxf" "$on_quest"
    "$adb" shell chmod 644 "$on_quest"
    "$adb" shell am force-stop "$package"
    # Quoted twice, once for the headset's shell: Qt hands the words to the app
    "$adb" shell am start -n "$package/org.qtproject.qt.android.bindings.QtActivity" \
        --es applicationArguments "'--file $on_quest $*'"
    exit
fi

app="$build/bin/xr_cad"
[[ -d "$app.app" ]] && app="$app.app/Contents/MacOS/xr_cad"
[[ -x "$app" ]] || { echo "not built: $app" >&2; exit 1; }
xr=()
[[ "$mode" == "sim" ]] && xr=(--xr)
"$app" ${xr[@]+"${xr[@]}"} --file "$dxf" "$@"
