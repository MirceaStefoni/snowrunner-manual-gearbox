cmake_minimum_required(VERSION 3.20)
project(ManualGearbox VERSION 1.0.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT MINGW OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Build with MinGW-w64 for Windows x64")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(TOOLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.tools" CACHE PATH "Folder for the HUD compiler download")
add_custom_command(
  OUTPUT "${GENERATED}/hud_abc.hpp" "${GENERATED}/layout.hpp"
  COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_hud.py" --out "${GENERATED}" --tools "${TOOLS_DIR}"
  DEPENDS hud/ManualGearboxHud.as hud/layout.json tools/build_hud.py
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  VERBATIM)
add_custom_target(generated_headers DEPENDS "${GENERATED}/hud_abc.hpp" "${GENERATED}/layout.hpp")

add_library(minhook STATIC
  vendor/minhook/src/buffer.c
  vendor/minhook/src/hook.c
  vendor/minhook/src/trampoline.c
  vendor/minhook/src/hde/hde64.c)
target_include_directories(minhook PUBLIC vendor/minhook/include PRIVATE vendor/minhook/src vendor/minhook/src/hde)

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/miniz_export.h" "#pragma once\n#define MINIZ_EXPORT\n")
add_library(miniz STATIC
  vendor/miniz/miniz.c
  vendor/miniz/miniz_zip.c
  vendor/miniz/miniz_tdef.c
  vendor/miniz/miniz_tinfl.c)
target_include_directories(miniz PUBLIC vendor/miniz "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(miniz PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
target_compile_options(miniz PRIVATE -fno-strict-aliasing)

add_library(manual_gearbox SHARED
  src/main.cpp
  src/bridge.cpp
  src/config.cpp
  src/file_hooks.cpp
  src/game.cpp
  src/gate.cpp
  src/gearbox.cpp
  src/hud_pak.cpp
  src/input.cpp
  src/log.cpp
  src/text.cpp
  src/dinput8.def)
add_dependencies(manual_gearbox generated_headers)
target_include_directories(manual_gearbox PRIVATE src "${GENERATED}")
target_compile_definitions(manual_gearbox PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE MG_VERSION="${PROJECT_VERSION}")
target_compile_options(manual_gearbox PRIVATE -Wall -Wextra -Wno-cast-function-type -O2)
target_link_libraries(manual_gearbox PRIVATE minhook miniz dinput8 dxguid ole32 xinput1_4 user32)
target_link_options(manual_gearbox PRIVATE -static-libgcc -static-libstdc++ -static -s)
set_target_properties(manual_gearbox PROPERTIES PREFIX "" OUTPUT_NAME "dinput8")

add_executable(gearbox_lab WIN32 lab/main.cpp src/gate.cpp src/config.cpp)
add_dependencies(gearbox_lab generated_headers)
target_include_directories(gearbox_lab PRIVATE src "${GENERATED}")
target_compile_definitions(gearbox_lab PRIVATE NOMINMAX UNICODE _UNICODE)
target_compile_options(gearbox_lab PRIVATE -Wall -Wextra -O2)
target_link_libraries(gearbox_lab PRIVATE gdiplus winmm shell32 user32)
target_link_options(gearbox_lab PRIVATE -municode -static-libgcc -static-libstdc++ -static)
