set(id core.vrr.xanderfrangos.timestamp)
plugin(timestamp-pacing ${id} ${CMAKE_CURRENT_SOURCE_DIR}/plugin.cpp)
target_include_directories(${id} PRIVATE fork)

add_executable(tst_timestamppacing test/tst_timestamppacing.cpp)
target_include_directories(tst_timestamppacing PRIVATE fork)
target_link_options(tst_timestamppacing PRIVATE -static)
add_test(NAME timestamp-policy COMMAND tst_timestamppacing)

# Runs captures through Tsuki's own plugin loader, with and without this plugin.
add_executable(timestamp-replay test/replay.cpp ${TSUKI}/sdk/plugins/native/pacing_loader.c)
target_include_directories(timestamp-replay PRIVATE ${TSUKI}/sdk/client/include ${TSUKI}/sdk/runtime/native)
target_link_options(timestamp-replay PRIVATE -static -municode)
