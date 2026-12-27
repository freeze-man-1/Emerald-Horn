# QuickJS-ng (https://github.com/quickjs-ng/quickjs), the JavaScript engine for mods:
# only the engine itself, unchanged, at commit f7a7f0748a4a9fa05e6efc3a2c9e5c6eaefaba7a (0.19).
# Its library for files, clocks and programs (quickjs-libc) is left out on purpose: a mod has none of these.
cmake_minimum_required(VERSION 3.16)
project(quickjs LANGUAGES C)
add_library(quickjs STATIC quickjs.c libregexp.c libunicode.c dtoa.c)
target_include_directories(quickjs SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(quickjs PRIVATE QUICKJS_NG_BUILD _GNU_SOURCE)
set_target_properties(quickjs PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
if(WIN32)
  target_compile_definitions(quickjs PRIVATE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
endif()
if(NOT MSVC)
  target_compile_options(quickjs PRIVATE -funsigned-char -w)
  find_library(QUICKJS_MATH m)
  if(QUICKJS_MATH)
    target_link_libraries(quickjs PUBLIC m)
  endif()
endif()
