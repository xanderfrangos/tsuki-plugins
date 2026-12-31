set(id core.video-draw.xanderfrangos.picture)
plugin(picture-effects ${id} plugin.c)

if(BUILD_TESTING)
  test_program(picture-effects test/test_plan.cpp)
  target_compile_definitions(picture-effects-test PRIVATE PLUGIN="$<TARGET_FILE:${id}>")
  add_dependencies(picture-effects-test ${id})
  test_run(picture-effects picture-effects)
endif()
