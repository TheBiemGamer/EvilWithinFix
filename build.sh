#!/bin/sh
set -eu
cd "$(dirname "$0")"
VERSION="${VERSION:-$(git describe --tags --always --dirty 2>/dev/null || echo dev)}"
UAL_VERSION=v10.0.5
mkdir -p dist
zig c++ -target x86_64-windows-gnu -shared -O2 -s \
  -DEWF_VERSION="\"$VERSION\"" -std=c++20 \
  -o dist/EvilWithinFix.asi src/dllmain.cpp -luser32
rm -f dist/*.lib dist/*.pdb
cp EvilWithinFix.ini dist/
if [ ! -f dist/winmm.dll ]; then
  tmp=$(mktemp -d)
  gh release download "$UAL_VERSION" -R ThirteenAG/Ultimate-ASI-Loader -p 'Ultimate-ASI-Loader_x64.zip' -D "$tmp"
  unzip -q -o "$tmp/Ultimate-ASI-Loader_x64.zip" -d "$tmp/ual"
  cp "$(find "$tmp/ual" -iname 'dinput8.dll' -o -iname 'winmm.dll' | head -1)" dist/winmm.dll
  rm -rf "$tmp"
fi
ls -la dist
