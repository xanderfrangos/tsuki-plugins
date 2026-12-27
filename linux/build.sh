#!/bin/bash
# Builds and tests the Gamepad UI for Linux, on the distribution that Tsuki's
# AppImage is built on. package-linux.ps1 calls this.
#   linux/build.sh <Tsuki's source> <build folder>
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
tsuki=$(cd "${1:?Tsuki source folder}" && pwd)
mkdir -p "${2:?build folder}"; build=$(cd "$2" && pwd)
fail() { echo "FAILED $*"; exit 1; }

cmake -S "$root/linux" -B "$build" -DCMAKE_BUILD_TYPE=Release "-DTSUKI=$tsuki" >"$build/configure.log" || { tail -20 "$build/configure.log"; fail "to configure"; }
cmake --build "$build" -j "$(nproc)" >"$build/build.log" 2>&1 || { grep -E "error|Error" -A4 "$build/build.log" | head -60; fail "to build"; }
grep -E "warning:" "$build/build.log" | sort -u | head -20 || true

# The launcher's tests expect our folder next to Tsuki's
tests=$build/tests; rm -rf -- "$tests"; mkdir -p "$tests/ours/plugins" "$tests/ours/build/cmake/plugins/gamepad-ui"
for name in "$root"/plugins/*/; do mkdir "$tests/ours/plugins/$(basename "$name")"; cp "$name"*.json "$tests/ours/plugins/$(basename "$name")/"; done
cp -r "$root/plugins/gamepad-ui/test" "$tests/ours/plugins/gamepad-ui/"
cp -r "$build/scene" "$tests/ours/build/cmake/plugins/gamepad-ui/"
ln -s "$tsuki" "$tests/Tsuki"
qml() { # <name> [import folder]
  local home=$tests/$1; mkdir "$home"
  (cd "$home" && env -u DISPLAY -u WAYLAND_DISPLAY HOME="$home" XDG_DATA_HOME="$home" XDG_CONFIG_HOME="$home" SDL_JOYSTICK_HIDAPI=0 SDL_VIDEODRIVER=dummy \
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_QUICK_CONTROLS_STYLE=Basic QT_FORCE_STDERR_LOGGING=1 QML_XHR_ALLOW_FILE_READ=1 \
    timeout 120 "$(qmake6 -query QT_HOST_BINS)/qmltestrunner" -import "$tsuki/sdk/client/qml" ${2:+-import "$2"} \
    -input "$tests/ours/plugins/gamepad-ui/test/tst_gamepad.qml") >"$build/$1.log" 2>&1
}
status=0
(env -u DISPLAY -u WAYLAND_DISPLAY ctest --test-dir "$build" -j 5 --output-on-failure >"$build/ctest.log" 2>&1) & programs=$!
qml launcher "$build/out/qml" & with=$!
qml launcher-alone & without=$!
wait $programs || status=1
wait $with || status=1
wait $without || status=1
grep -E "Passed|Failed|FAILED|Skipped" "$build/ctest.log" || true
for log in launcher launcher-alone; do grep -E "^FAIL|^Totals" -A3 "$build/$log.log" | grep -vE "^--|Finished" || true; done
[ $status = 0 ] || fail "tests, see $build"
echo "Built into $build/out"
