#!/usr/bin/env bash
# Builds the public Linux version, with no game code in it, as build-windows.sh does for Windows.
#
#     scripts/build-linux.sh            makes build/EmeraldHorn-x86_64.AppImage
#
# Made on Ubuntu 22.04 it runs on every distribution from 2022 on. What it needs there:
#     apt-get install git curl cmake ninja-build python3 pkg-config squashfs-tools g++-12 libx11-dev libxext-dev libxrandr-dev \
#         libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev libdecor-0-dev \
#         libpipewire-0.3-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev libegl-dev libgles-dev libdrm-dev libgbm-dev
set -euo pipefail
cd "$(dirname "$0")/.."; here=$PWD; mkdir -p build/linux; cd build/linux
export CC=${CC:-gcc-12} CXX=${CXX:-g++-12}

fetch() {   # file, address, sha256
    [ -f "$1" ] || curl -fsSL -o "$1" "$2"
    echo "$3  $1" | sha256sum -c --quiet
}
fetch sdl3.tar.gz https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
fetch runtime https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
[ -d SDL3-3.4.18 ] || tar xf sdl3.tar.gz
[ -f sdl/lib/libSDL3.so.0 ] || { cmake -S SDL3-3.4.18 -B sdl3 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PWD/sdl" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TEST_LIBRARY=OFF > sdl.log; cmake --build sdl3 --target install > sdl.log; }
commit=$(sed -n 's/^checkout pcenginerecomp .* //p' "$here/scripts/build-windows.sh")
[ -d pcenginerecomp/.git ] || git clone -q https://github.com/rages4calm/pcenginerecomp pcenginerecomp
git -C pcenginerecomp checkout -qf "$commit"; git -C pcenginerecomp clean -qfd; git -C pcenginerecomp apply "$here/toolkit/pcenginerecomp.patch"

# Each program looks for SDL in lib/ beside it, and needs nothing of the compiler's.
cmake -S pcenginerecomp -B game -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-Wno-misleading-indentation -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON -DCMAKE_INSTALL_RPATH='$ORIGIN/lib' -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" \
    -DPCE_BUILD_TESTS=OFF -DPCE_BUILD_DESKTOP=ON -DSDL3_DIR="$PWD/sdl/lib/cmake/SDL3" -DED_PORT_DIR="$here" > cmake.log
cmake --build game --target pce-desktop
out=$PWD/EmeraldHorn; rm -rf "$out"; mkdir -p "$out/lib"
"$CXX" -std=c++20 -O2 -s -static-libstdc++ -static-libgcc -DPUBLIC_EDITION -DED_FONT_FILE="\"$here/fonts/MPLUS1p-Medium.ttf\"" \
    -I"$here/src" -Ipcenginerecomp/runtime/include -Isdl/include \
    "$here"/launcher/launcher.cpp "$here"/src/window/*.cpp "$here"/src/rules/*.cpp -Lsdl/lib -lSDL3 -lpthread '-Wl,-rpath,$ORIGIN/lib' -o "$out/EmeraldDragon"
cp game/pce-desktop "$out/EmeraldDragonGame"; strip "$out/EmeraldDragonGame"
cp -L sdl/lib/libSDL3.so.0 "$out/lib/"; strip "$out/lib/libSDL3.so.0"
cp "$here"/launcher/{input.json,options.txt} "$here/recomplauncher.json" "$here/tools/save-editor.html" "$out/"
cp -r "$here/mods" "$here/languages" "$here/licenses" "$out/"; rm -rf "$out/mods/game-scripts"; cp "$here/docs/modding.md" "$out/mods/MODDING.md"; cp "$here/launcher/README-public.txt" "$out/README.txt"
cp "$here/LICENSE" "$out/licenses/EmeraldHorn.txt"
(cd "$out" && find . -type f -printf '%P\n' | LC_ALL=C sort | xargs -d '\n' sha256sum) > files.txt; mv files.txt "$out/"
cp "$here"/launcher/{AppRun,emerald-horn.desktop} "$out/"; cp "$here/docs/images/icon.png" "$out/emerald-horn.png"; ln -s emerald-horn.png "$out/.DirIcon"
python3 "$here/tools/check_no_game_data.py" "$out"
rm -f payload; mksquashfs "$out" payload -root-owned -noappend -comp zstd -quiet -no-progress
cat runtime payload > ../EmeraldHorn-x86_64.AppImage; chmod +x ../EmeraldHorn-x86_64.AppImage; ls -la ../EmeraldHorn-x86_64.AppImage
