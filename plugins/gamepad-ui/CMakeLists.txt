# The launcher is one resource file, core.launcher-ui.xanderfrangos.gamepad.rcc. The settings
# logic and controller names come from Tsuki's launcher sources at build time.
find_program(QT_RCC rcc HINTS "${QT}/bin" "$ENV{QTDIR}/bin" NO_CACHE)
if(NOT QT_RCC)
  message(STATUS "Qt 6 was not found, so gamepad-ui is left out. Pass build.ps1 -Qt with its folder.")
  return()
endif()
set(scene "${CMAKE_CURRENT_BINARY_DIR}/scene")
set(out "${CMAKE_SOURCE_DIR}/build/plugins/gamepad-ui")
file(GLOB_RECURSE ours CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/qml" "${CMAKE_CURRENT_SOURCE_DIR}/qml/*")
file(STRINGS "${TSUKI}/ui/windows/ui.qrc" listed REGEX "<file>")
set(sources)
set(entries)
file(REMOVE_RECURSE "${scene}")
macro(stage from to)
  configure_file("${from}" "${scene}/${to}" COPYONLY)
  list(APPEND sources "${from}")
  string(APPEND entries "    <file>${to}</file>\n")
endmacro()
foreach(file ${ours})
  stage("${CMAKE_CURRENT_SOURCE_DIR}/qml/${file}" "${file}")
endforeach()
file(GLOB shared_fonts CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/common/fonts/*")
foreach(file ${shared_fonts})
  get_filename_component(name "${file}" NAME)
  stage("${file}" "fonts/${name}")
endforeach()
foreach(line ${listed})
  string(REGEX REPLACE ".*<file>(.*)</file>.*" "\\1" file "${line}")
  if(NOT file MATCHES "^(Main\\.qml|launcher-languages\\.json)$")
    stage("${TSUKI}/ui/windows/${file}" "tsuki/${file}")
  endif()
endforeach()
file(WRITE "${scene}/scene.qrc" "<RCC>\n  <qresource prefix=\"/\">\n${entries}  </qresource>\n</RCC>\n")
set(rcc "${out}/core.launcher-ui.xanderfrangos.gamepad.rcc")
add_custom_command(OUTPUT "${rcc}" DEPENDS ${sources} "${scene}/scene.qrc" "${CMAKE_CURRENT_SOURCE_DIR}/launcher-ui.json"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/launcher-ui.json" "${out}/launcher-ui.json"
  COMMAND "${QT_RCC}" --binary scene.qrc -o "${rcc}"
  WORKING_DIRECTORY "${scene}" COMMENT "Packing core.launcher-ui.xanderfrangos.gamepad.rcc" VERBATIM)
# The native half needs the same compiler as Tsuki's Qt. Without it, the launcher still works.
execute_process(COMMAND "$ENV{ProgramFiles\(x86\)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  OUTPUT_VARIABLE vs ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
if(vs)
  set(helper "${out}/qml/XanderFrangos/Gamepad/xanderfrangos-gamepad.dll")
  file(GLOB_RECURSE native CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/helper/*")
  add_custom_command(OUTPUT "${helper}" DEPENDS ${native} "${CMAKE_SOURCE_DIR}/plugins/controllers/players.h" "${CMAKE_SOURCE_DIR}/plugins/controllers/sdl_pads.h"
      "${CMAKE_SOURCE_DIR}/common/pad_identity.h" "${CMAKE_SOURCE_DIR}/common/shared_files.h"
    COMMAND pwsh -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/helper/build.ps1" -Qt "${QT}" -Tsuki "${TSUKI}" -Msys2 "${SDL2_LIBRARY_DIRS}/../.." -Work "${CMAKE_CURRENT_BINARY_DIR}/helper" -Out "${out}/qml/XanderFrangos/Gamepad"
    COMMENT "Building the Gamepad UI's helper" VERBATIM)
else()
  message(STATUS "Visual Studio's C++ tools were not found, so gamepad-ui is built without its helper")
endif()
add_custom_target(gamepad-ui ALL DEPENDS "${rcc}" ${helper})
