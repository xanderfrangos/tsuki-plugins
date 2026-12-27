#!/bin/bash
# Installs the finished package for the real AppImage in an empty home folder, and
# checks that Tsuki uses it, copes with damage and is back to normal without it.
#   linux/test-package.sh <AppImage> <package folder> <work folder>
set -uo pipefail
image=$(realpath -- "$1"); package=$(realpath -- "$2"); work=$3/package-test
rm -rf -- "$work"; mkdir -p "$work/home" "$work/runtime" "$work/pads"; chmod 700 "$work/runtime"
before=$(sha256sum <"$image"); failed=0
to=$work/home/.local/share/tsuki-plugins
clean=(env -u DISPLAY -u WAYLAND_DISPLAY -u XDG_DATA_HOME -u XDG_CONFIG_HOME -u XDG_CACHE_HOME -u STREAMING_MODULES -u QML_IMPORT_PATH HOME="$work/home" XDG_RUNTIME_DIR="$work/runtime"
  APPIMAGE_EXTRACT_AND_RUN=1 QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software SDL_VIDEODRIVER=dummy SDL_JOYSTICK_HIDAPI=0 QT_FORCE_STDERR_LOGGING=1)
with=(STREAMING_MODULES="$to/modules.json" QML_IMPORT_PATH="$to/qml")
run() { said=$(timeout 60 "${clean[@]}" "$@" 2>&1); code=$?; }
check() { if [ "$1" = 0 ]; then echo "ok     $2"; else echo "FAILED $2"; echo "$said" | grep -v qt.text.font | tail -12; failed=1; fi; }
has() { grep -qE -- "$1" <<<"$said"; }
lacks() { ! has "$1"; }
pads='core\.sdl-gamepad|core\.controller-source\.xanderfrangos\.pads' # the second in an AppImage from appimage.sh

run bash "$package/install.sh" "$image"; check $code "installs"
run "${with[@]}" "$image" --smoke-test; { [ $code = 0 ] && lacks "without its helper|not installed|no longer has"; }; check $? "the launcher starts with its native half"
run "${with[@]}" "$image" --backend plugins check-media; { [ $code = 0 ] && has "^($pads)\s+controller-source/1"; }; check $? "Tsuki loads our controller input"
{ has "^core\.opus-sdl\s+audio-output/1" && lacks "can't be loaded"; }; check $? "our sound output"
run "${with[@]}" "$image" --backend plugins check-pacing; { [ $code = 0 ] && has "loaded core\.vrr" && lacks "\[timestamp\]"; }; check $? "our frame timing, with Tsuki's behind it"
run "${with[@]}" "$image" --backend plugins manage state; has "\"id\":\"($pads)\"[^}]*\"packaged\":true"; check $? "and says so to the launcher"
run bash "$package/install.sh" "$image"; { [ $code = 0 ] && has "already installed"; }; check $? "installing again changes nothing"
# Tsuki's test clip with and without Timestamp Pacing, and its test tones. Tsuki only
# asks for frame times in a real window, so one clip opens one for 10 seconds, in
# WSL's own X server. The other clip and the sound go nowhere.
(cd "$work" && "$image" --appimage-extract >/dev/null)
backend=("$work/squashfs-root/AppRun" --backend)
revision=$("${clean[@]}" "${with[@]}" "${backend[@]}" plugins manage state 2>/dev/null | python3 -c '
import json, sys
print(next(p["revision"] for p in json.load(sys.stdin)["state"]["settings"]["pages"] if p["id"] == "core.video-repair.fsr3"))')
run "${with[@]}" "${backend[@]}" plugins manage save-settings core.video-repair.fsr3 "$revision" '{"enabled":true}'; { [ $code = 0 ] && has '"ok":true'; }; check $? "FSR Frame Smoothing can be turned on"
clip() { # <name> <settings.json> <environment>...
  mkdir -p "$work/$1/moonlight-7/xanderfrangos"; cp -r "$work/home/.local/share/moonlight-7/." "$work/$1/moonlight-7/" 2>/dev/null
  echo "$2" >"$work/$1/moonlight-7/xanderfrangos/settings.json"
  timeout 40 "${clean[@]}" "${with[@]}" XDG_DATA_HOME="$work/$1" "${@:3}" "${backend[@]}" demo-video --presentation=windowed,1,1 --vrr=0 --decoder=auto >"$work/$1.log" 2>&1
}
# One after the other: without a graphics card, two at once are too slow
if [ -z "${DISPLAY:-}" ]; then echo "SKIPPED the test clip with Timestamp Pacing, since there is no X server"
else
  clip paced '{"core.vrr.xanderfrangos.timestamp": {"pacing": true}}' DISPLAY="$DISPLAY" SDL_VIDEODRIVER=x11; code=$?; said=$(cat "$work/paced.log")
  { [ $code = 0 ] && has "\[timestamp\] pacing 60 FPS" && has "\[timestamp\] (59|60)\.[0-9] FPS source" && has "FSR Frame Smoothing active" && has "submitted (5[5-9][0-9]|600)" && lacks "judder.*failed"; }; check $? "the test clip plays with Timestamp Pacing and FSR Frame Smoothing"
fi
clip smoothed '{}' SDL_VIDEODRIVER=offscreen & smoothed=$!
"${clean[@]}" "${with[@]}" SDL_AUDIODRIVER=dummy "${backend[@]}" audio-fixture >"$work/sound.log" 2>&1; code=$?
said=$(cat "$work/sound.log"); { [ $code = 0 ] && has "\[audio buffer\] dummy, 2 channels at 48000 Hz" && has "in total: .* 0 packets refused"; }; check $? "sound plays through our buffer"
wait $smoothed; code=$?; said=$(cat "$work/smoothed.log"); { [ $code = 0 ] && has "submitted (5[5-9][0-9]|600)" && lacks "\[timestamp\]|bypassing|failed"; }; check $? "and with only FSR Frame Smoothing while Timestamp Pacing is off"
# Open for real, where it reads controllers with SDL2 while Tsuki has SDL3 loaded
"${clean[@]}" "${with[@]}" "$work/squashfs-root/AppRun" >"$work/open.log" 2>&1 & pid=$!
for _ in $(seq 40); do sleep 0.25; grep -q libSDL2 "/proc/$pid/maps" 2>/dev/null && break; done; sleep 1
used=$(grep -oE "/[^ ]*/lib(SDL|Qt6)[^ ]*" "/proc/$pid/maps" | sort -u)
said=$used$'\n'$(cat "$work/open.log")
{ grep -q "squashfs-root/.*libSDL2-2" <<<"$used" && grep -q libSDL3 <<<"$used" && ! grep -v squashfs-root <<<"$used"; }; check $? "it reads controllers with the AppImage's libraries"
kill -TERM $pid 2>/dev/null; for _ in $(seq 20); do sleep 0.1; kill -0 $pid 2>/dev/null || break; done
! kill -0 $pid 2>/dev/null; check $? "it closes when asked"
kill -KILL $pid 2>/dev/null; wait $pid 2>/dev/null
f=$(find "$to/modules.installed/core.launcher-ui" -name '*.so' -size +100k); cp "$f" "$work/keep"; echo x >>"$f"
run "${with[@]}" "$image" --smoke-test; { [ $code = 0 ] && lacks "Gamepad UI"; }; check $? "Tsuki's launcher takes over from a damaged file"
cp "$work/keep" "$f"
run bash "$package/install.sh" "$image" --without-controllers --without-pacing --without-audio; check $code "installs only the launcher"
run "${with[@]}" "$image" --backend plugins manage state; { [ $code = 0 ] && [ "$(grep -oE '"version":"100\.2' <<<"$said" | wc -l)" = 1 ]; }; check $? "Tsuki keeps its own parts then"
run "$image" --smoke-test; { [ $code = 0 ] && has "loaded core.launcher-ui" && lacks "Gamepad UI"; }; check $? "nothing changes without the launch options"
run bash "$package/install.sh" --remove; { [ $code = 0 ] && [ ! -e "$to" ]; }; check $? "removes everything"
said=; [ "$before" = "$(sha256sum <"$image")" ]; check $? "the AppImage is unchanged"
[ $failed = 1 ] || rm -rf -- "$work"
exit $failed
