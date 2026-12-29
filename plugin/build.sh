#!/usr/bin/env bash
# Builds NVCombat.dll with the mingw-w64 i686 cross-compiler (Linux: apt install g++-mingw-w64-i686; macOS: brew install mingw-w64).
set -euo pipefail
cd "$(dirname "$0")"
i686-w64-mingw32-g++ -std=c++17 -O2 -msse2 -mfpmath=sse -Wall -Wno-unused-function -shared -static -static-libgcc -static-libstdc++ \
  -o NVCombat.dll nvcombat.cpp -Wl,--kill-at -s
ls -la NVCombat.dll
