cmake_minimum_required(VERSION 3.20)
project(tsuki_plugins LANGUAGES C CXX RC)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(TSUKI "${CMAKE_CURRENT_SOURCE_DIR}/../Tsuki" CACHE PATH "Tsuki source folder, with its sdk submodule")
if(NOT EXISTS "${TSUKI}/sdk/client/include/draw_provider.h")
  message(FATAL_ERROR "Tsuki with its sdk submodule was not found at ${TSUKI}")
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-Wall> $<$<COMPILE_LANGUAGE:C,CXX>:-Wextra>)
enable_testing()

# plugin(<folder> <core ID> <sources>...) builds one DLL and puts it with its
# binding files in build/plugins/<folder>, ready for install.ps1.
function(plugin folder id)
  set(target "${id}")
  add_library(${target} SHARED ${ARGN})
  set(out "${CMAKE_SOURCE_DIR}/build/plugins/${folder}")
  set_target_properties(${target} PROPERTIES PREFIX "" OUTPUT_NAME "${id}"
    RUNTIME_OUTPUT_DIRECTORY "${out}" C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
  target_include_directories(${target} PRIVATE "${TSUKI}/sdk/client/include" "${CMAKE_SOURCE_DIR}/common")
  # One file per plugin: only Windows' DLLs and the SDL2.dll that ships with Tsuki are loaded.
  target_link_options(${target} PRIVATE -static)
  file(GLOB bindings CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/plugins/${folder}/*.json")
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${bindings})
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${bindings} "${out}")
endfunction()

# For plugins that draw text and shapes over the stream, with common/canvas.h
set(overlay_sources "${CMAKE_SOURCE_DIR}/common/overlay.c" "${CMAKE_SOURCE_DIR}/common/fonts.rc")
set(overlay_includes "${TSUKI}/sdk/client/examples/draw")
set(overlay_libraries d2d1 dwrite gdi32 d3d11 d3dcompiler_47)
file(GLOB fonts "${CMAKE_SOURCE_DIR}/common/fonts/*.ttf")
set_source_files_properties("${CMAKE_SOURCE_DIR}/common/fonts.rc" PROPERTIES OBJECT_DEPENDS "${fonts}")

add_subdirectory(plugins/timestamp-pacing)
add_subdirectory(plugins/scaler)
add_subdirectory(plugins/audio-buffer)
add_subdirectory(plugins/controllers)
add_subdirectory(plugins/graphs)
add_subdirectory(plugins/gamepad-ui)
