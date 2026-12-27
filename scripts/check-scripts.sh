#!/usr/bin/env bash
# The checks around mods in JavaScript.
#
#     scripts/check-scripts.sh                             the engine, the builder and the hooks; needs nothing of the game
#     scripts/check-scripts.sh ED_EN_02.ISO [FOLDER]       and every script of the game to JavaScript and back, byte by byte.
#                                                          FOLDER: keep the .js files there (never in the repository)
#
# TOOLKIT: where the toolkit is, if not in build/. OUT: where to build.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd); toolkit=${TOOLKIT:-$here/build/pcenginerecomp}; out=${OUT:-$here/build/check-scripts}; mkdir -p "$out"
cat > "$out/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.20)
project(check_scripts LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory("$here/third_party/quickjs" quickjs)
file(GLOB runtime "$toolkit/runtime/src/*.cpp")
list(FILTER runtime EXCLUDE REGEX "headless|desktop|audio_host|dev_server")
file(GLOB port "$here/src/modding/*.cpp" "$here/src/rules/*.cpp")
add_library(everything STATIC \${port} \${runtime})
target_include_directories(everything PUBLIC "$toolkit/runtime/include")
target_link_libraries(everything PUBLIC quickjs \${CMAKE_DL_LIBS})
foreach(one mods_test check_scripts)
  add_executable(\${one} "$here/tests/\${one}.cpp")
  target_link_libraries(\${one} PRIVATE everything)
endforeach()
EOF
cmake -S "$out" -B "$out/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE=-O1 > /dev/null
cmake --build "$out/build" -j"${JOBS:-2}" > "$out/build.log" 2>&1 || { grep -E "error|undefined" "$out/build.log" | head -20; exit 1; }
"$out/build/mods_test"
[ $# -eq 0 ] || "$out/build/check_scripts" "$@"
