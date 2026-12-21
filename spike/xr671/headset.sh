#!/usr/bin/env bash
# (c) Clayground Contributors - MIT License, see "LICENSE" file
# Throwaway (#671): every Quest 3 measurement of the probe in one go, for the
# questions that need the headset itself (1, 2, 4, 6, 7, 9). Headset on the
# cable, developer mode on, worn or not (see --awake). Installs the probe apk
# if it is not there yet, then runs each scene for 30 s and keeps the app's
# log and Meta's once-a-second VrApi frame line under build-xr671/runs/.
#
#   spike/xr671/headset.sh            all runs, about 8 minutes
#   spike/xr671/headset.sh --awake    first keeps the headset awake off the
#                                     face (Meta's prox_close broadcast; undone
#                                     at the end with automation_disable)
set -uo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
export PATH="${ANDROID_SDK_ROOT:-/opt/homebrew/share/android-commandlinetools}/platform-tools:$PATH"
run="$here/run.sh"

adb get-state > /dev/null 2>&1 || { echo "no headset on adb - cable in, USB debugging allowed?"; exit 1; }
awake=0
if [[ "${1:-}" == "--awake" ]]; then
    awake=1
    adb shell am broadcast -a com.oculus.vrpowermanager.prox_close > /dev/null
fi

# question 9: a scene served by the Mac, reached through adb reverse
python3 -I -m http.server 8671 --bind 127.0.0.1 --directory "$here/remote" > "$repo/build-xr671/runs/http-headset.log" 2>&1 &
http=$!
cleanup() {
    kill "$http" 2> /dev/null
    if (( awake )); then adb shell am broadcast -a com.oculus.vrpowermanager.automation_disable > /dev/null; fi
}
trap cleanup EXIT

export SECONDS_RUN=30
runs=(
    "card"                                         # 1, 2: shows, two eyes (OpenGL ES, Qt's default)
    "card --backend vulkan"                        # 7
    "voxel"                                        # 6
    "voxel --backend vulkan"                       # 6, 7
    "mesh"                                         # 6
    "mesh --backend vulkan"                        # 6, 7
    "comfort --param only=open --param burn=60"    # 4: drawing time without cover
    "comfort --param only=blend --param burn=60"   # 4: clayground's shell today
    "comfort --param only=opaque --param burn=60"  # 4: an opaque shell
    "card --url http://127.0.0.1:8671/Remote.qml"  # 9
)
for r in "${runs[@]}"; do
    echo "== $r"
    # shellcheck disable=SC2086
    "$run" quest $r
done

echo
echo "Summary, one line per run: the app's last stats line and the median VrApi FPS and App GPU time"
for f in $(ls -t "$repo"/build-xr671/runs/*-quest-*.log | grep -v -- '-all.log' | head -n ${#runs[@]} | sort); do
    printf '%s\n' "$(basename "$f")"
    grep 'xrprobe: start' "$f" | tail -n 1 | sed 's/^.*xrprobe: /  /'
    grep 'xrprobe: stats' "$f" | tail -n 1 | sed 's/^.*xrprobe: /  /'
    grep -o 'FPS=[0-9]*/[0-9]*' "$f" | sort | uniq -c | sort -rn | head -n 1 | sed 's/^/  VrApi most common /'
    grep -o 'App=[0-9.]*ms' "$f" | sed 's/App=//; s/ms//' | sort -n | awk '{a[NR]=$1} END {if (NR) print "  VrApi App GPU median " a[int((NR+1)/2)] " ms over " NR " s"}'
done
grep -q 'GET /Remote.qml' "$repo/build-xr671/runs/http-headset.log" && echo "question 9: the headset fetched Remote.qml from the Mac" \
    || echo "question 9: the headset never asked the Mac for Remote.qml"
