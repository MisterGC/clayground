#!/usr/bin/env bash
# (c) Clayground Contributors - MIT License, see "LICENSE" file
# Throwaway (#671): builds and runs the probe app for the ten VR questions.
#
#   spike/xr671/run.sh build mac            the macOS app (simulator, OXRSys, desk)
#   spike/xr671/run.sh build quest          the signed Quest apk
#   spike/xr671/run.sh desk <scene> [args]  the scene in a window (GPU time)
#   spike/xr671/run.sh sim <scene> [args]   the scene in Meta's XR Simulator,
#                                           with a picture of its window
#   spike/xr671/run.sh oxrsys <scene> [args] the scene through OXRSys over USB
#   spike/xr671/run.sh quest <scene> [args] install if needed, start on the
#                                           headset, keep its log and Meta's
#                                           VrApi frame lines
#
# Every run keeps <stamp>-<mode>-<scene>.log under build-xr671/runs/ and
# prints the last stats line. [args] go to the app: --seconds, --param k=v,
# --backend, --unit, --origin-scale, --url (see main.cpp).
#
# Environment: QT_MACOS (default ~/Qt/6.11.1/macos), QT_ANDROID (default
# ~/Qt/6.11.1/android_arm64_v8a), ANDROID_SDK_ROOT (default Homebrew's
# android-commandlinetools), QUEST_JAVA_HOME (default Homebrew's openjdk@21),
# OXRSYS_RUNTIME_JSON (default ~/Applications/OXRSys-macOS/runtime/oxrsys-runtime.json).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
out="$repo/build-xr671"
qt_mac="${QT_MACOS:-$HOME/Qt/6.11.1/macos}"
qt_android="${QT_ANDROID:-$HOME/Qt/6.11.1/android_arm64_v8a}"
sdk="${ANDROID_SDK_ROOT:-/opt/homebrew/share/android-commandlinetools}"
# not JAVA_HOME: a shell's own JAVA_HOME (Java 11 here) made Gradle refuse to run
java="${QUEST_JAVA_HOME:-/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home}"
export PATH="$sdk/platform-tools:$PATH"
pkg="org.clayground.xrprobe"
activity="org.qtproject.qt.android.bindings.QtActivity"
bin="$out/mac/xr_probe.app/Contents/MacOS/xr_probe"
apk="$out/xr_probe-quest.apk"
mkdir -p "$out/runs"

mode="${1:-}"; shift || true

stamp() { date +%Y%m%d-%H%M%S; }
finish() {   # log
    echo "log: $1"
    grep -E "xrprobe: (stats|fall|walk|phase|voxel|shot|runtime|scene|initializeFailed)" "$1" | tail -n 3 || true
}

case "$mode" in
build)
    case "${1:-}" in
    mac)
        cmake -S "$here" -B "$out/mac" -G Ninja -DCMAKE_PREFIX_PATH="$qt_mac" \
            -DCMAKE_BUILD_TYPE=Release > "$out/mac-configure.log" 2>&1 \
            || { echo "configure failed: $out/mac-configure.log"; exit 1; }
        cmake --build "$out/mac" > "$out/mac-build.log" 2>&1 \
            || { echo "build failed: $out/mac-build.log"; exit 1; }
        echo "built $bin" ;;
    quest)
        export JAVA_HOME="$java" ANDROID_SDK_ROOT="$sdk"
        "$qt_android/bin/qt-cmake" -S "$here" -B "$out/quest" -G Ninja \
            -DQT_HOST_PATH="$qt_mac" -DANDROID_SDK_ROOT="$sdk" \
            -DANDROID_NDK_ROOT="$sdk/ndk/27.2.12479018" -DCMAKE_BUILD_TYPE=Release \
            > "$out/quest-configure.log" 2>&1 \
            || { echo "configure failed: $out/quest-configure.log"; exit 1; }
        cmake --build "$out/quest" --target apk > "$out/quest-build.log" 2>&1 \
            || { echo "build failed: $out/quest-build.log"; exit 1; }
        # A throwaway development key of this build directory (gitignored),
        # never the key of a store upload; the headset installs only signed apks.
        ks="$out/keys/xrprobe-dev.keystore"
        if [[ ! -f "$ks" ]]; then
            mkdir -p "$out/keys"
            "$java/bin/keytool" -genkeypair -keystore "$ks" -alias dev -keyalg RSA \
                -keysize 2048 -validity 10000 -storepass android -keypass android \
                -dname "CN=Android Debug,O=Android,C=US" > /dev/null 2>&1
        fi
        bt="$sdk/build-tools/36.0.0"
        "$bt/apksigner" sign --ks "$ks" --ks-pass pass:android --ks-key-alias dev \
            --out "$apk" "$out/quest/android-build/build/outputs/apk/release/android-build-release-unsigned.apk"
        "$bt/apksigner" verify "$apk" && echo "built and signed $apk" ;;
    *) sed -n 5,16p "$0"; exit 2 ;;
    esac ;;

desk)
    scene="${1:?scene}"; shift
    log="$out/runs/$(stamp)-desk-$scene.log"
    # QSG_RHI_PROFILE=1: GPU timestamps, so the stats carry gpu=
    env CLAY_SOUND_MUTE=1 QT_DISABLE_SHADER_DISK_CACHE=1 QSG_RHI_PROFILE=1 \
        "$bin" --desk --scene "$scene" --seconds 12 "$@" -NSAppSleepDisabled YES > "$log" 2>&1 || true
    finish "$log" ;;

sim|oxrsys)
    scene="${1:?scene}"; shift
    log="$out/runs/$(stamp)-$mode-$scene.log"
    rt=()
    if [[ "$mode" == "oxrsys" ]]; then
        # over USB with the settings #698 found sharp: a copy of the runtime
        # beside a toml of its own - 50 Mbps fixed, full size, light
        # sharpening; the runtime follows a link to its library, so the
        # library is copied. OXRSys's own files stay as they are.
        rt_json="${OXRSYS_RUNTIME_JSON:-$HOME/Applications/OXRSys-macOS/runtime/oxrsys-runtime.json}"
        rt_src="$(dirname "$rt_json")"; rt_dir="$out/oxrsys-usb"
        mkdir -p "$rt_dir"
        for f in liboxrsys-runtime.dylib oxrsys-encoder-helper; do rm -f "$rt_dir/$f"; cp -p "$rt_src/$f" "$rt_dir/$f"; done
        cp "$rt_json" "$rt_dir/oxrsys-runtime.json"
        sed -e 's/^resolution_scale = .*/resolution_scale = 1.0/' -e 's/^abr_mode = .*/abr_mode = "off"/' \
            -e 's/^bitrate_mbps = .*/bitrate_mbps = 50/' -e 's/^client_sharpening = .*/client_sharpening = 0.3/' \
            "$rt_src/oxrsys-runtime.toml" > "$rt_dir/oxrsys-runtime.toml"
        rt=(XR_RUNTIME_JSON="$rt_dir/oxrsys-runtime.json")
        for port in 9944 9945 9946 9948; do adb reverse "tcp:$port" "tcp:$port" > /dev/null || true; done
    else
        # the simulator is found through /usr/local/share/openxr/1 (#670)
        readlink /usr/local/share/openxr/1/active_runtime.json | grep -q MetaXRSimulator \
            || { echo "the active OpenXR runtime is not Meta's simulator - switch it on in its window"; exit 1; }
    fi
    shots="${SHOTS:-}"   # seconds at which to take a picture of the simulator window, e.g. "6 10"
    env "${rt[@]}" CLAY_SOUND_MUTE=1 QT_DISABLE_SHADER_DISK_CACHE=1 \
        "$bin" --scene "$scene" --seconds "${SECONDS_RUN:-15}" "$@" -NSAppSleepDisabled YES > "$log" 2>&1 &
    app=$!
    if [[ "$mode" == "sim" && -n "$shots" ]]; then
        t=0
        for s in $shots; do
            sleep $((s - t)); t=$s
            id="$(swift "$here/winid.swift" "Meta XR Simulator" | head -n 1 | cut -d' ' -f1)"
            if [[ -n "$id" ]]; then
                screencapture -x -o -l "$id" "${log%.log}-${s}s.png" && echo "picture: ${log%.log}-${s}s.png"
            else
                echo "no simulator window on screen"
            fi
        done
    fi
    wait $app || true
    finish "$log" ;;

quest)
    scene="${1:?scene}"; shift
    adb get-state > /dev/null 2>&1 || { echo "no headset on adb"; exit 1; }
    [[ -f "$apk" ]] || { echo "no $apk - run: $0 build quest"; exit 1; }
    adb shell pm path "$pkg" > /dev/null 2>&1 || adb install -r "$apk"
    log="$out/runs/$(stamp)-quest-$scene.log"
    secs="${SECONDS_RUN:-30}"
    adb shell am force-stop "$pkg" || true
    # a scene from --url http://127.0.0.1:8671/... is served on the Mac
    adb reverse tcp:8671 tcp:8671 > /dev/null || true
    adb logcat -c
    # the arguments travel in the start intent; Qt passes them to main()
    adb shell am start -n "$pkg/$activity" --es applicationArguments "'--scene $scene --seconds $secs $*'" > /dev/null
    sleep $((secs + 3))
    # the app's lines, and VrApi's once-a-second frame line (FPS, app GPU time)
    adb logcat -d -v time > "${log%.log}-all.log"
    grep -E "xrprobe:|VrApi.*FPS=|E Qt|W Qt|qml:" "${log%.log}-all.log" > "$log" || true
    adb shell am force-stop "$pkg" || true
    finish "$log" ;;

*) sed -n 5,16p "$0"; exit 2 ;;
esac
