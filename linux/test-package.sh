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

run bash "$package/install.sh" "$image"; check $code "installs"
run "${with[@]}" "$image" --smoke-test; { [ $code = 0 ] && lacks "without its helper|not installed|no longer has"; }; check $? "the launcher starts with its native half"
run "${with[@]}" "$image" --backend plugins check-media; { [ $code = 0 ] && has "^core\.sdl-gamepad\s+controller-source/1"; }; check $? "Tsuki loads our controller input"
run "${with[@]}" "$image" --backend plugins manage state; has '"id":"core\.sdl-gamepad"[^}]*"packaged":true'; check $? "and says so to the launcher"
run bash "$package/install.sh" "$image"; { [ $code = 0 ] && has "already installed"; }; check $? "installing again changes nothing"
# Open for real, where it reads controllers with SDL2 while Tsuki has SDL3 loaded
(cd "$work" && "$image" --appimage-extract >/dev/null)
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
run bash "$package/install.sh" "$image" --without-controllers; check $code "installs without the controllers"
run "${with[@]}" "$image" --backend plugins check-media; { [ $code = 0 ] && lacks "^core\.sdl-gamepad"; }; check $? "Tsuki keeps its controller input then"
run "$image" --smoke-test; { [ $code = 0 ] && has "loaded core.launcher-ui" && lacks "Gamepad UI"; }; check $? "nothing changes without the launch options"
run bash "$package/install.sh" --remove; { [ $code = 0 ] && [ ! -e "$to" ]; }; check $? "removes everything"
said=; [ "$before" = "$(sha256sum <"$image")" ]; check $? "the AppImage is unchanged"
[ $failed = 1 ] || rm -rf -- "$work"
exit $failed
