#!/bin/bash
# Adds the Gamepad UI, Timestamp Pacing and the Audio Buffer to a Tsuki AppImage,
# or removes them. The AppImage isn't changed.
# Everything goes into one folder, which Tsuki uses while Steam's launch options name it.
#   bash install.sh Tsuki.AppImage                        install or update
#   bash install.sh Tsuki.AppImage --without-controllers  keep Tsuki's controller input
#                                  --without-pacing       keep Tsuki's VRR and frame pacing part
#                                  --without-audio        keep Tsuki's sound output
#   bash install.sh --remove
set -euo pipefail
from=$(cd "$(dirname "$0")" && pwd)
to=${XDG_DATA_HOME:-$HOME/.local/share}/tsuki-plugins
image=; remove=; parts="core.launcher-ui client.input client.vrr client.audio"
without() { parts=$(printf '%s' " $parts " | sed "s/ $1 / /; s/^ //; s/ \$//"); }
for word in "$@"; do
  case $word in
    --without-controllers) without client.input ;;
    --without-pacing) without client.vrr ;;
    --without-audio) without client.audio ;;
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

# An older Tsuki refuses the options that the Gamepad UI starts streams with. This
# never connects: the size is wrong, which is all that a new enough one complains about.
said=$("$image" --backend stream 192.0.2.1 1 --launch --decoder=auto --mode=none 2>&1 || true)
case $said in *Usage:*) echo "This Tsuki is too old for these plugins. Update the AppImage first."; exit 1 ;; esac

mkdir -p "$to"
rm -rf -- "$to/feed" "$to/qml.new"
cp -r "$from/feed" "$to/feed"
cp -r "$from/qml" "$to/qml.new"
key=$(cat "$from/key.txt")
{
  between='{'
  for part in $parts; do
    printf '%s"%s": {%s"repository": "%s/feed/%s", "key": "%s"}' "$between" "$part" "$([ "$part" != client.input ] || echo '"native": true, ')" "$to" "$part" "$key"
    between=$',\n '
  done
  echo '}'
} >"$to/modules.json"
export STREAMING_MODULES=$to/modules.json
for part in $parts; do "$image" --backend modules update "$part"; done
rm -rf -- "$to/qml"; mv -- "$to/qml.new" "$to/qml"
rm -rf -- "$to/feed" # Tsuki made its copy

cat <<TEXT

Installed into $to
In Steam, open Tsuki's Properties and set the launch options to:

STREAMING_MODULES=$to/modules.json QML_IMPORT_PATH=$to/qml %command%

Without them, Tsuki starts with its normal launcher.
TEXT
