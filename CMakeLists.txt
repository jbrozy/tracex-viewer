# TraceX Viewer: plattformuebergreifender Build (Windows/MSVC, Linux, macOS)
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#
# raylib 5.5 wird beim Konfigurieren per Git geholt und statisch gelinkt.

cmake_minimum_required(VERSION 3.20)
project(tracex_viewer C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Statische MSVC-Laufzeit (/MT) fuer ALLE Ziele, auch raylib und GLFW: keine VC++-Redistributable
# noetig, und keine gemischten /MD-/MT-Objekte (sonst LNK2019 __imp_... beim Linken).
# raylib setzt cmake_minimum_required(3.5); ohne den Policy-Default ignoriert es die Variable.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG        c1ab645ca298a2801097931d1079b10ff7eb9df8   # Tag 5.5
  GIT_SHALLOW    FALSE)
FetchContent_MakeAvailable(raylib)

add_executable(tracex_viewer src/main.c src/trx.c)
target_link_libraries(tracex_viewer PRIVATE raylib)
# raylib ist statisch gelinkt, damit sind die GLFW-Funktionen fuer den Trackpad-Klick-Fix erreichbar
target_compile_definitions(tracex_viewer PRIVATE TRX_GLFW_HOOK=1)

add_executable(gen_trx tools/gen_trx.c)

foreach(t tracex_viewer gen_trx)
  if(MSVC)
    # /utf-8: Quelltext und Umlaute in der Oberflaeche sind UTF-8
    target_compile_options(${t} PRIVATE /utf-8 /W3)
    target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra)
  endif()
  if(NOT WIN32)
    target_link_libraries(${t} PRIVATE m)
  endif()
endforeach()

if(MINGW)
  target_link_options(tracex_viewer PRIVATE -static -static-libgcc)
  target_link_options(gen_trx PRIVATE -static -static-libgcc)
endif()
