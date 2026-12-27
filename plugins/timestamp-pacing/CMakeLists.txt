set(id core.vrr.xanderfrangos.timestamp)
plugin(timestamp-pacing ${id} ${CMAKE_CURRENT_SOURCE_DIR}/plugin.cpp)
target_include_directories(${id} PRIVATE fork)

add_executable(tst_timestamppacing test/tst_timestamppacing.cpp)
target_include_directories(tst_timestamppacing PRIVATE fork)
target_link_options(tst_timestamppacing PRIVATE -static)
add_test(NAME timestamp-policy COMMAND tst_timestamppacing)
