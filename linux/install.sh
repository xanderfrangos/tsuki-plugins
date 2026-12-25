#!/bin/bash
# Adds the Gamepad UI to a Tsuki AppImage, or removes it. The AppImage isn't changed.
# Everything goes into one folder, which Tsuki uses while Steam's launch options name it.
#   bash install.sh Tsuki.AppImage                        install or update
#   bash install.sh Tsuki.AppImage --without-controllers  keep Tsuki's controller input
#   bash install.sh --remove
set -euo pipefail
from=$(cd "$(dirname "$0")" && pwd)
to=${XDG_DATA_HOME:-$HOME/.local/share}/tsuki-plugins
image=; pads=1; remove=
for word in "$@"; do
  case $word in
    --without-controllers) pads= ;;
    --remove) remove=1 ;;
    -*) echo "Unknown option $word"; exit 2 ;;
    *) image=$(realpath -- "$word") ;;
  esac
done
if [ "$remove" ]; then
  # Only what this script put there
  rm -rf -- "$to/feed" "$to/qml" "$to/modules.installed" "$to/modules.json"
  rmdir -- "$to" 2>/dev/null || true
  echo "Removed. Clear the launch options of Tsuki in Steam too."
  exit
fi
[ -x "$image" ] || { echo "Give the Tsuki AppImage, for example: bash install.sh ~/Applications/Tsuki.AppImage"; exit 2; }
case $to in *[!A-Za-z0-9/._-]*) echo "Can't install into $to, because of the characters in its name"; exit 1 ;; esac

mkdir -p "$to"
rm -rf -- "$to/feed" "$to/qml.new"
cp -r "$from/feed" "$to/feed"
cp -r "$from/qml" "$to/qml.new"
key=$(cat "$from/key.txt")
{
  printf '{"core.launcher-ui": {"repository": "%s/feed/core.launcher-ui", "key": "%s"}' "$to" "$key"
  [ -z "$pads" ] || printf ',\n "client.input": {"native": true, "repository": "%s/feed/client.input", "key": "%s"}' "$to" "$key"
  echo '}'
} >"$to/modules.json"
export STREAMING_MODULES=$to/modules.json
"$image" --backend modules update core.launcher-ui
[ -z "$pads" ] || "$image" --backend modules update client.input
rm -rf -- "$to/qml"; mv -- "$to/qml.new" "$to/qml"
rm -rf -- "$to/feed" # Tsuki made its copy

cat <<TEXT

Installed into $to
In Steam, open Tsuki's Properties and set the launch options to:

STREAMING_MODULES=$to/modules.json QML_IMPORT_PATH=$to/qml %command%

Without them, Tsuki starts with its normal launcher.
TEXT
