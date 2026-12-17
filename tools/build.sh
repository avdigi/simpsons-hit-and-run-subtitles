#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
bundled="$PWD/vendor/llvm-mingw-20260922-ucrt-macos-universal/bin/i686-w64-mingw32-clang++"
if [ -x "$bundled" ]; then
    default_cxx="$bundled"
else
    default_cxx=i686-w64-mingw32-clang++
fi
CXX="${SUBTITLE_CXX:-$default_cxx}"
if ! command -v "$CXX" >/dev/null 2>&1; then
    echo "Install LLVM-MinGW or point SUBTITLE_CXX to its i686-w64-mingw32-clang++ compiler." >&2
    exit 1
fi
"$CXX" -std=c++17 -O2 -Wall -Wextra -Werror -shared -static src/subtitles.cpp src/d3d8.def -o d3d8.dll -ldxguid -lole32 -lgdi32 -luser32
mkdir -p package
cp d3d8.dll package/d3d8.dll
