#!/bin/bash
# Makes a copy of a Tsuki AppImage with the graphs, the in-stream menu and the scaler in it.
# They add something to Tsuki, and it only takes additions from inside its package.
# The menu shares a library with our controller input, which comes along.
#   linux/appimage.sh <Tsuki AppImage> <build folder of build.sh> <new AppImage> [folder with linuxdeploy and the AppImage runtime]
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
image=$(realpath -- "$1"); build=$(realpath -- "$2"); new=$(realpath -m -- "$3"); tools=$(realpath -- "${4:-$(dirname "$image")/tools}")
[ "$image" != "$new" ] || { echo "The new AppImage needs a name of its own"; exit 2; }
work=$build/appimage; rm -rf -- "$work"; mkdir -p "$work"; cd "$work"
"$image" --appimage-extract >/dev/null
to=squashfs-root/usr/bin/core-plugins
[ -d "$to" ] || { echo "This is not an AppImage of Tsuki"; exit 1; }
cp "$build"/drawing/core.*.so "$to/"
cp "$root"/plugins/graphs/*.json "$root"/plugins/controllers/*.json "$root"/plugins/scaler/*.json "$to/"
# The Steam Controller (2026) is left to Steam, which is always running on SteamOS
python3 - "$to/controller-source.xanderfrangos.pads.json" <<'PY'
import json, sys
page = json.load(open(sys.argv[1], encoding="utf-8"))
page["settings"] = [s for s in page["settings"] if not s["key"].startswith("steam")]
json.dump(page, open(sys.argv[1], "w", encoding="utf-8"), indent=2, ensure_ascii=False)
PY
chmod 644 "$to"/*xanderfrangos*
# Everything they need has to be there already, or be something that AppImages leave to the system
for file in "$to"/core.*xanderfrangos*.so; do
  for needs in $(objdump -p "$file" | sed -n 's/^ *NEEDED *//p'); do
    case $needs in libGL.so.1|libfreetype.so.6|libstdc++.so.6|libgcc_s.so.1|libm.so.6|libc.so.6|ld-linux-x86-64.so.2) ;;
      *) [ -e "squashfs-root/usr/lib/$needs" ] || { echo "$file needs $needs, which is not in the AppImage"; exit 1; } ;; esac
  done
done
mkdir packer; (cd packer && "$tools/linuxdeploy-x86_64.AppImage" --appimage-extract >/dev/null)
packer=$(find packer -name mksquashfs -type f -o -name mksquashfs -type l | head -1)
[ "$packer" ] || { echo "linuxdeploy has no mksquashfs"; exit 1; }
"$packer" squashfs-root image.squashfs -root-owned -noappend -no-progress -quiet
mkdir -p "$(dirname "$new")"
cat "$tools/runtime-x86_64" image.squashfs >"$new.part"; chmod +x "$new.part"; mv -- "$new.part" "$new"
"$new" --appimage-offset >/dev/null
echo "Made $new"
