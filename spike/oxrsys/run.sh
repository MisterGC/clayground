#!/usr/bin/env bash
# (c) Clayground Contributors - MIT License, see "LICENSE" file
# Throwaway (#698): builds the three test apps with the Qt macOS kit and runs
# one through OXRSys, keeping the app's output and OXRSys's streaming numbers.
#
#   spike/oxrsys/run.sh build
#   spike/oxrsys/run.sh <xr_simple|xr_input|xr_locomotion> <usb|wifi|mac>
#
# "mac" sets nothing for the headset, but if the OXRSys client runs on a
# headset that can reach the Mac, the app streams to it all the same.
# A run lasts until the app is closed (Ctrl-C here works too). Afterwards it
# prints the frame rate the app saw and OXRSys's latencies, from the files
# it leaves under build-xrspike/runs/.
#
# Environment:
#   OXRSYS_RUNTIME_JSON  the runtime manifest of the unpacked OXRSys package,
#                        default ~/Applications/OXRSys-macOS/runtime/oxrsys-runtime.json
#   QT_MACOS             Qt macOS kit, default ~/Qt/6.11.1/macos
#   CLAY_BUILD           clayground build with bin/qml, default <repo>/build
#
# Qt's OpenXR loader on macOS reads only XR_RUNTIME_JSON and
# /usr/local/share/openxr/1/, never ~/.config/openxr/1/ (#698), so the
# runtime is always named here. OXRSys Home does not have to run: the runtime
# loads into the app, reads the toml beside its library and waits for the
# headset on Wi-Fi and on USB at once (seen 20 Dec).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
qt="${QT_MACOS:-$HOME/Qt/6.11.1/macos}"
out="$repo/build-xrspike"
runtime_json="${OXRSYS_RUNTIME_JSON:-$HOME/Applications/OXRSys-macOS/runtime/oxrsys-runtime.json}"
clay_build="${CLAY_BUILD:-$repo/build}"
status_file="$HOME/Library/Application Support/OXRSys/runtime_status.json"

build_one() {   # name source_dir
    # a build dir configured from another source (before the STAGE copies) starts over
    if [[ -f "$out/$1/CMakeCache.txt" ]] && ! grep -q "^CMAKE_HOME_DIRECTORY:INTERNAL=$2\$" "$out/$1/CMakeCache.txt"; then
        rm -rf "${out:?}/$1"
    fi
    cmake -S "$2" -B "$out/$1" -G Ninja -DCMAKE_PREFIX_PATH="$qt" \
        -DCMAKE_BUILD_TYPE=Release > "$out/$1-configure.log" 2>&1 \
        || { echo "$1: configure failed, see $out/$1-configure.log"; return 1; }
    cmake --build "$out/$1" > "$out/$1-build.log" 2>&1 \
        || { echo "$1: build failed, see $out/$1-build.log"; return 1; }
    echo "$1: built, $out/$1/$1.app"
}

# Qt's examples ask for the floor Qt builds from STAGE. With OXRSys that floor
# ends at eye height: OXRSys moves LOCAL to the head when the headset connects
# and Qt ignores the event saying so (6.11.1 to dev). STAGE itself carries the
# headset's height above the floor, so the copies built here ask for STAGE.
stage_copy() {   # name -> prints the patched source dir
    local src="$examples/$1" dst="$out/src/$1"
    rm -rf "$dst"; mkdir -p "$out/src"; cp -R "$src" "$dst"
    sed -i '' 's/XrView.ReferenceSpaceLocalFloor/XrView.ReferenceSpaceStage/' "$dst/main.qml"
    grep -q "XrView.ReferenceSpaceStage" "$dst/main.qml" \
        || { echo "$1: no reference space line to patch" >&2; return 1; }
    # 4x MSAA where the example has none (xr_simple): its edges stair-stepped
    # in the headset, xr_input's with MSAA did not (21 Dec); the examples end
    # their lines with CR LF, so no end-of-line anchor
    if ! grep -q "antialiasingMode" "$dst/main.qml"; then
        sed -i '' 's/^\( *\)backgroundMode: SceneEnvironment.Color/&\
\1antialiasingMode: SceneEnvironment.MSAA\
\1antialiasingQuality: SceneEnvironment.High/' "$dst/main.qml"
        grep -q "antialiasingMode" "$dst/main.qml" \
            || { echo "$1: no environment to add MSAA to" >&2; return 1; }
    fi
    echo "$dst"
}

if [[ "${1:-}" == "build" ]]; then
    mkdir -p "$out"
    examples="$HOME/Qt/Examples/Qt-$(basename "$(dirname "$qt")")/quick3d"
    build_one xr_simple "$(stage_copy xr_simple)"
    build_one xr_input "$(stage_copy xr_input)"
    build_one xr_locomotion "$here/xr_locomotion"
    [[ -d "$clay_build/bin/qml/Clayground/Canvas3D" ]] \
        || echo "note: $clay_build/bin/qml has no Clayground.Canvas3D; build clayground for xr_locomotion"
    exit 0
fi

app="${1:-}"; label="${2:-}"
case "$app" in xr_simple|xr_input|xr_locomotion) ;; *) sed -n 5,19p "$0"; exit 2 ;; esac
case "$label" in usb|wifi|mac) ;; *) sed -n 5,19p "$0"; exit 2 ;; esac

bin="$out/$app/$app.app/Contents/MacOS/$app"
[[ -x "$bin" ]] || { echo "no $bin - run: $0 build"; exit 1; }
[[ -f "$runtime_json" ]] || { echo "no OXRSys runtime at $runtime_json - set OXRSYS_RUNTIME_JSON"; exit 1; }

# Without a runtime Qt logs the same poll error every frame (80 MB in six
# seconds): repeated lines are written once, with their count.
collapse() {
    awk '{ if ($0 == prev) { n++; next }
           if (n) print "    (the line above " n " more times)"
           print; fflush(); prev = $0; n = 0 }
         END { if (n) print "    (the line above " n " more times)" }'
}

# Over USB the headset reaches the runtime through adb reverse on four ports.
# OXRSys Home would set them; the runtime itself runs without Home.
if [[ "$label" == "usb" ]]; then
    if command -v adb > /dev/null; then
        for port in 9944 9945 9946 9948; do
            adb reverse "tcp:$port" "tcp:$port" > /dev/null \
                || echo "adb reverse tcp:$port failed - is the headset on the cable and allowed?"
        done
        echo "adb reverse: $(adb reverse --list | tr '\n' ' ')"
    else
        echo "no adb on PATH - put the Android platform-tools on PATH for a USB run"
        exit 1
    fi
fi

# USB gets settings of its own: OXRSys's adaptive bitrate walked down to its
# 10 Mbps floor within seconds in every run, and 0.75 of the render size is
# encoded; the owner found the picture blurry. Over USB the bandwidth is
# there, so: a fixed 50 Mbps, the full render size, light sharpening. The
# runtime reads the toml beside its library and follows a link to the real
# file, so a copy of the library next to a toml of our own carries them;
# OXRSys's own files stay as they are.
if [[ "$label" == "usb" ]]; then
    rt_src="$(dirname "$runtime_json")"
    rt="$out/oxrsys-usb"
    mkdir -p "$rt"
    for f in liboxrsys-runtime.dylib oxrsys-encoder-helper; do
        rm -f "$rt/$f"; cp -p "$rt_src/$f" "$rt/$f"
    done
    cp "$runtime_json" "$rt/oxrsys-runtime.json"
    sed -e 's/^resolution_scale = .*/resolution_scale = 1.0/' \
        -e 's/^abr_mode = .*/abr_mode = "off"/' \
        -e 's/^bitrate_mbps = .*/bitrate_mbps = 50/' \
        -e 's/^client_sharpening = .*/client_sharpening = 0.3/' \
        "$rt_src/oxrsys-runtime.toml" > "$rt/oxrsys-runtime.toml"
    runtime_json="$rt/oxrsys-runtime.json"
fi

mkdir -p "$out/runs"
stem="$out/runs/$(date +%Y%m%d-%H%M%S)-$app-$label"
echo "run: $app over $label, runtime $runtime_json"
echo "log: $stem.log, OXRSys samples: $stem-oxrsys.jsonl"

# One OXRSys status sample a second while the app runs.
( while sleep 1; do
      [[ -f "$status_file" ]] && { tr -d '\n' < "$status_file"; echo; }
  done ) > "$stem-oxrsys.jsonl" &
sampler=$!
trap 'kill $sampler 2>/dev/null || true' EXIT

# -NSAppSleepDisabled: macOS puts an app without a window in front to App Nap
# after about 30 seconds, and its frames drop from 72 to 9 a second (seen in
# every run until 20 Dec). The argument keeps it awake, nothing is stored.
# Ctrl-C ends the app; this script stays to write the summary. A handler,
# not an ignore, so the app still gets the signal.
trap 'true' INT
set +e
env XR_RUNTIME_JSON="$runtime_json" \
    QML_IMPORT_PATH="$clay_build/bin/qml" \
    CLAY_SOUND_MUTE=1 QT_DISABLE_SHADER_DISK_CACHE=1 \
    "$bin" -NSAppSleepDisabled YES 2>&1 | collapse | tee "$stem.log"
code=${PIPESTATUS[0]}
set -e
kill $sampler 2>/dev/null || true

echo "app exit $code"
python3 -I "$here/summarize.py" "$stem.log" "$stem-oxrsys.jsonl" | tee "$stem-summary.txt"
