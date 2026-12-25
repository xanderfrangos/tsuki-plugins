set(id core.audio-output.xanderfrangos.buffer)
plugin(audio-buffer ${id} ${CMAKE_CURRENT_SOURCE_DIR}/plugin.cpp)
target_include_directories(${id} PRIVATE ${SDL2_INCLUDE_DIRS})
# Tsuki's own SDL2.dll, which its audio worker has already loaded
target_link_libraries(${id} PRIVATE ${SDL2_LIBRARY_DIRS}/libSDL2.dll.a)

add_executable(audio-buffer-test test/test_buffer.cpp)
target_link_options(audio-buffer-test PRIVATE -static)
add_test(NAME audio-buffer COMMAND audio-buffer-test)
