set(id core.video-draw.xanderfrangos.scaler)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(made "${CMAKE_CURRENT_BINARY_DIR}/made")
file(MAKE_DIRECTORY "${made}")
file(GLOB shaders CONFIGURE_DEPENDS *.hlsl fork/shaders/*.fxc fork/shaders/*.hlsli)
add_custom_command(OUTPUT "${made}/shaders.h"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/embed.py" "${made}/shaders.h"
  DEPENDS embed.py ${shaders} VERBATIM)
plugin(scaler ${id} ${CMAKE_CURRENT_SOURCE_DIR}/plugin.cpp "${made}/shaders.h")
target_include_directories(${id} PRIVATE "${made}")
target_link_libraries(${id} PRIVATE d3d11 dxgi dxguid uuid advapi32 user32)

get_filename_component(tools "${CMAKE_C_COMPILER}" DIRECTORY)

# Tsuki's presenter with this plugin in it. See test/test_main.c.
pkg_check_modules(SWSCALE REQUIRED libswscale libavutil)
add_custom_command(OUTPUT "${made}/harness.c"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/test/make_harness.py"
    "${TSUKI}/sdk/runtime/native/tests/dxgi_draw.c" "${made}/harness.c" "${CMAKE_CURRENT_SOURCE_DIR}/test/test_main.c"
  DEPENDS test/make_harness.py test/test_main.c "${TSUKI}/sdk/runtime/native/tests/dxgi_draw.c" VERBATIM)
add_executable(scaler-test "${made}/harness.c")
set_target_properties(scaler-test PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_compile_options(scaler-test PRIVATE -w)
target_compile_definitions(scaler-test PRIVATE M7_SESSION_HOOKS)
target_include_directories(scaler-test PRIVATE test ${TSUKI}/sdk/client/include ${TSUKI}/sdk/runtime/native ${SDL2_INCLUDE_DIRS} ${SWSCALE_INCLUDE_DIRS})
target_link_libraries(scaler-test PRIVATE ${SWSCALE_LDFLAGS} d3d11 d3dcompiler dxguid dwrite gdi32 user32)
foreach(part colour up10 up8 up444 down effects hdr life live)
  add_test(NAME scaler-${part} COMMAND scaler-test $<TARGET_FILE:${id}> ${part})
  set_tests_properties(scaler-${part} PROPERTIES TIMEOUT 60 ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${tools}")
endforeach()
# Timing runs alone, so nothing disturbs it.
add_test(NAME scaler-cost COMMAND scaler-test $<TARGET_FILE:${id}> cost)
set_tests_properties(scaler-cost PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${tools}")
# The same test as on Linux, without Tsuki's presenter
add_executable(scaler-pictures-test test/test_pictures.cpp)
target_compile_definitions(scaler-pictures-test PRIVATE PLUGIN="$<TARGET_FILE:${id}>")
target_include_directories(scaler-pictures-test PRIVATE "${CMAKE_SOURCE_DIR}/common" "${TSUKI}/sdk/client/include" ${SDL2_INCLUDE_DIRS})
target_link_libraries(scaler-pictures-test PRIVATE ${SDL2_LDFLAGS} d3d11 dxguid)
add_dependencies(scaler-pictures-test ${id})
add_test(NAME scaler-pictures COMMAND scaler-pictures-test)
set_tests_properties(scaler-pictures PROPERTIES TIMEOUT 60 ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${tools}")
add_executable(scaler-recipe-test test/test_recipe.cpp)
target_include_directories(scaler-recipe-test PRIVATE . "${CMAKE_SOURCE_DIR}/common" "${TSUKI}/sdk/client/include")
target_link_options(scaler-recipe-test PRIVATE -static)
add_test(NAME scaler-recipe COMMAND scaler-recipe-test)
