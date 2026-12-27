#!/bin/bash
# Packs each built plugin into dist, as build.yml publishes them.
#   .github/package.sh <build folder> <windows or linux> [tag]
# Several of them can be unpacked into the same folder. install.ps1 then installs them all.
set -euo pipefail
build=$1; system=$2; tag=${3:-$(git rev-parse HEAD)}
tsuki=external/Tsuki
rm -rf dist; mkdir -p dist
for plugin in timestamp-pacing scaler audio-buffer controllers graphs gamepad-ui; do
  files=$build/out/$plugin
  # The build leaves out what it can't make, which is fine for a user but not for a release
  if [ "$system" = windows ]; then library='*.dll'; else library='*.so'; fi
  [ "$(find "$files" -name "$library")" ] || { echo "$plugin was not built"; exit 1; }
  pack=dist/$plugin; notices=$pack/licenses/$plugin
  mkdir -p "$pack/out" "$notices"
  cp -R "$files" "$pack/out/"
  cp LICENSE "$pack/LICENSE.txt"
  case $plugin in
    controllers|graphs|gamepad-ui) cp common/fonts/*-OFL.txt "$notices/" ;;
    scaler)
      cp plugins/scaler/fork/README.md "$notices/shaders.txt"
      sed '/^\/\/ ABOUT/,$d' plugins/scaler/fork/shaders/enhancer/AMD/ffx_a.h >"$notices/FSR1.txt" ;;
  esac
  if [ "$plugin" = gamepad-ui ]; then
    cp "$tsuki/ui/windows/LICENSE" "$notices/Tsuki.txt"
    cp "$tsuki/ui/windows/assets/material/LICENSE" "$notices/Material-Icons.txt"
    cp "$tsuki/ui/windows/assets/Inter-OFL.txt" "$notices/"
  fi
  cat >"$notices/source.txt" <<TEXT
Source: https://github.com/xanderfrangos/tsuki-plugins/tree/$tag
Built against Tsuki $(git -C $tsuki rev-parse HEAD): https://github.com/Nonary/Tsuki
TEXT
  if [ "$system" = windows ]; then
    cp install.ps1 "$pack/"
    (cd "$pack" && cmake -E tar cf "../$plugin-windows.zip" --format=zip -- *)
  else
    tar -C "$pack" -czf "dist/$plugin-linux.tar.gz" .
  fi
  rm -rf "$pack"
done
ls -l dist
