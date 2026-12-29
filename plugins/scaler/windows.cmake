file(GLOB shaders CONFIGURE_DEPENDS *.hlsl fork/shaders/*.fxc fork/shaders/*.hlsli)
add_custom_command(OUTPUT "${made}/shaders.h"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/embed.py" "${made}/shaders.h"
  DEPENDS embed.py ${shaders} VERBATIM)
plugin(scaler ${id} plugin.cpp "${made}/shaders.h")
target_include_directories(${id} PRIVATE "${made}")
target_link_libraries(${id} PRIVATE d3d11 dxgi dxguid uuid advapi32 user32)

# Tsuki's presenter with this plugin in it. See test/test_main.c.
pkg_check_modules(SWSCALE libswscale libavutil)
if(NOT BUILD_TESTING)
  return()
elseif(NOT SWSCALE_FOUND)
  message(STATUS "FFmpeg was not found, so the scaler isn't tested in Tsuki's presenter")
  return()
endif()
set(presenter "${TSUKI}/sdk/runtime/native/tests/dxgi_draw.c")
add_custom_command(OUTPUT "${made}/harness.c"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/test/make_harness.py" "${presenter}" "${made}/harness.c" "${CMAKE_CURRENT_SOURCE_DIR}/test/test_main.c"
  DEPENDS test/make_harness.py test/test_main.c "${presenter}" VERBATIM)
add_executable(scaler-test "${made}/harness.c")
set_target_properties(scaler-test PROPERTIES C_EXTENSIONS ON)
target_compile_options(scaler-test PRIVATE -w)
target_compile_definitions(scaler-test PRIVATE STREAMING_SESSION_HOOKS)
target_include_directories(scaler-test PRIVATE test "${TSUKI}/sdk/client/include" "${TSUKI}/sdk/runtime/native" ${SDL2_INCLUDE_DIRS} ${SWSCALE_INCLUDE_DIRS})
target_link_libraries(scaler-test PRIVATE ${SWSCALE_LDFLAGS} d3d11 d3dcompiler dxguid dwrite gdi32 user32)
foreach(part colour up10 up8 up444 effects hdr life live cost)
  test_run(scaler-${part} scaler $<TARGET_FILE:${id}> ${part})
endforeach()
set_tests_properties(scaler-cost PROPERTIES RUN_SERIAL TRUE) # so that nothing disturbs its timing
