#!/usr/bin/env bash
# Builds the public Windows version on Linux (or WSL), from nothing but this
# repository and its tools. The result contains no game code: whatever hasn't
# been rewritten yet is read from the player's own disc while playing.
#
#     scripts/build-windows.sh          makes build/EmeraldHorn.zip
#
# Needs git, curl, cmake, ninja, unzip, zip and python3.
set -euo pipefail
cd "$(dirname "$0")/.."; here=$PWD; mkdir -p build; cd build

fetch() {   # file, address, sha256
    [ -f "$1" ] || curl -fsSL -o "$1" "$2"
    echo "$3  $1" | sha256sum -c --quiet
}
checkout() {   # folder, address, commit
    [ -d "$1/.git" ] || git clone -q "$2" "$1"
    git -C "$1" checkout -qf "$3"; git -C "$1" clean -qfd
}
fetch llvm-mingw.tar.xz https://github.com/mstorsjo/llvm-mingw/releases/download/20250910/llvm-mingw-20250910-ucrt-ubuntu-22.04-x86_64.tar.xz f83556c9ffa4d4291fadea1a0776c1383332dacdf4d7fbdf974c2928cb32c6f7
fetch sdl3.zip https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-devel-3.4.18-mingw.zip cd98158c8d025a816f430a600b4e9526524e6219ee884ec72bd498b80fd3bf58
[ -d mingw ] || { mkdir mingw; tar xf llvm-mingw.tar.xz -C mingw --strip-components=1; }
[ -d sdl3 ] || { unzip -q sdl3.zip; mv SDL3-3.4.18 sdl3; }
checkout pcenginerecomp https://github.com/rages4calm/pcenginerecomp a223161edb5f90c8441f024d1a3dd130e6811592
git -C pcenginerecomp apply "$here/toolkit/pcenginerecomp.patch"

cat > mingw.cmake <<EOF
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER $PWD/mingw/bin/x86_64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER $PWD/mingw/bin/x86_64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER $PWD/mingw/bin/x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH $PWD/mingw/x86_64-w64-mingw32 $PWD/sdl3/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
cmake -S pcenginerecomp -B game -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/mingw.cmake" -DCMAKE_BUILD_TYPE=Release \
    -DPCE_BUILD_TESTS=OFF -DPCE_BUILD_DESKTOP=ON -DSDL3_DIR="$PWD/sdl3/x86_64-w64-mingw32/lib/cmake/SDL3" -DED_PORT_DIR="$here" > cmake.log
cmake --build game --target pce-desktop || [ -f game/pce-desktop.exe ]   # its last step runs the program, which needs Windows

bin=$PWD/mingw/bin/x86_64-w64-mingw32
out=$PWD/EmeraldHorn; rm -rf "$out" EmeraldHorn.zip; mkdir -p "$out"
"$bin-windres" -I "$here/launcher" "$here/launcher/icon.rc" -o icon.o
"$bin-clang++" -std=c++20 -O2 -static -s -mwindows -DPUBLIC_EDITION -DED_FONT_FILE="\"$here/fonts/MPLUS1p-Medium.ttf\"" \
    -I"$here/src" -Ipcenginerecomp/runtime/include -Isdl3/x86_64-w64-mingw32/include \
    "$here"/launcher/launcher.cpp "$here"/src/window/*.cpp "$here"/src/rules/*.cpp icon.o sdl3/x86_64-w64-mingw32/lib/libSDL3.dll.a -o "$out/EmeraldDragon.exe"
cp game/pce-desktop.exe "$out/EmeraldDragonGame.exe"; "$bin-strip" "$out/EmeraldDragonGame.exe"
cp sdl3/x86_64-w64-mingw32/bin/SDL3.dll mingw/x86_64-w64-mingw32/bin/libc++.dll mingw/x86_64-w64-mingw32/bin/libunwind.dll "$out/"
cp "$here"/launcher/{input.json,options.txt} "$here/recomplauncher.json" "$here/tools/save-editor.html" "$out/"
cp -r "$here/mods" "$here/languages" "$here/licenses" "$out/"; rm -rf "$out/mods/game-scripts"; cp "$here/docs/modding.md" "$out/mods/MODDING.md"; cp "$here/launcher/README-public.txt" "$out/README.txt"
cp "$here/LICENSE" "$out/licenses/EmeraldHorn.txt"
find "$out" -maxdepth 3 -name '*.txt' ! -path '*/licenses/*' -exec sed -i 's/\r$//;s/$/\r/' {} +
python3 "$here/tools/check_no_game_data.py" "$out"
zip -qr EmeraldHorn.zip EmeraldHorn; ls -la EmeraldHorn.zip
