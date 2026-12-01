#!/bin/sh
set -eu
cd "$(dirname "$0")"
VERSION="${VERSION:-$(git describe --tags --always --dirty 2>/dev/null || echo dev)}"
UAL_VERSION=v10.0.5
SAFETYHOOK_VERSION=v0.7.0  # bundles Zydis v4.0.0
INIPP_COMMIT=3f224f1eed7a67d5d7e5fc8cab72de02a056b966

if [ ! -f external/safetyhook/safetyhook.cpp ]; then
  mkdir -p external/safetyhook
  curl -sfL -o external/safetyhook-amalgamated-zydis.zip \
    "https://github.com/cursey/safetyhook/releases/download/$SAFETYHOOK_VERSION/safetyhook-amalgamated-zydis.zip"
  unzip -q -o external/safetyhook-amalgamated-zydis.zip -d external/safetyhook
  rm external/safetyhook-amalgamated-zydis.zip
fi
if [ ! -f external/inipp/inipp.h ]; then
  mkdir -p external/inipp
  curl -sfL -o external/inipp/inipp.h "https://raw.githubusercontent.com/mcmtroffaes/inipp/$INIPP_COMMIT/inipp/inipp.h"
fi

mkdir -p dist build
# Zydis is C; compiled on its own so it does not get C++ flags.
[ -f build/zydis.o ] || zig cc -target x86_64-windows-gnu -O2 -ffunction-sections -fdata-sections -Iexternal/safetyhook -c -o build/zydis.o external/safetyhook/Zydis.c
zig c++ -target x86_64-windows-gnu -shared -O2 -s -ffunction-sections -fdata-sections \
  -Wl,--gc-sections \
  -DEWF_VERSION="\"$VERSION\"" -std=c++23 \
  -Iexternal/safetyhook -Iexternal/inipp \
  -o dist/EvilWithinFix.asi src/dllmain.cpp external/safetyhook/safetyhook.cpp build/zydis.o -luser32
rm -f dist/*.lib dist/*.pdb
cp EvilWithinFix.ini LICENSE dist/
# The release ships these libraries in binary form, so their licenses go with it, in one file.
mkdir -p build/licenses
notice() {
  f="build/licenses/$1.txt"
  [ -s "$f" ] || curl -sfL -o "$f" "$3" || { echo "could not download the $1 license" >&2; exit 1; }
  printf '%s\n%s\n\n' "$1" "$2"
  cat "$f"
  printf '\n\n'
}
{
  echo "EvilWithinFix includes the following third-party software."
  echo
  notice "Ultimate ASI Loader $UAL_VERSION (winmm.dll)" "https://github.com/ThirteenAG/Ultimate-ASI-Loader" \
    "https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/$UAL_VERSION/license"
  notice "safetyhook $SAFETYHOOK_VERSION" "https://github.com/cursey/safetyhook" \
    "https://raw.githubusercontent.com/cursey/safetyhook/$SAFETYHOOK_VERSION/LICENSE"
  notice "Zydis v4.0.0" "https://github.com/zyantific/zydis" \
    "https://raw.githubusercontent.com/zyantific/zydis/v4.0.0/LICENSE"
  notice "inipp" "https://github.com/mcmtroffaes/inipp" \
    "https://raw.githubusercontent.com/mcmtroffaes/inipp/$INIPP_COMMIT/LICENSE.txt"
} > dist/THIRD-PARTY-NOTICES.txt
if [ ! -f dist/winmm.dll ]; then
  tmp=$(mktemp -d)
  curl -sfL -o "$tmp/Ultimate-ASI-Loader_x64.zip" \
    "https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/$UAL_VERSION/Ultimate-ASI-Loader_x64.zip"
  unzip -q -o "$tmp/Ultimate-ASI-Loader_x64.zip" -d "$tmp/ual"
  cp "$(find "$tmp/ual" -iname 'dinput8.dll' -o -iname 'winmm.dll' | head -1)" dist/winmm.dll
  rm -rf "$tmp"
fi
ls -la dist
