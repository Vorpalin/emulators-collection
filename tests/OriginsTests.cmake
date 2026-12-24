# PortalByte Origins: physics, world switching, checkpoints and level validation.
add_executable(origins_engine ${CMAKE_CURRENT_LIST_DIR}/origins/engine.cc)
target_link_libraries(origins_engine PRIVATE origins)
# The checks are asserts, which the default Release build would disable.
target_compile_options(origins_engine PRIVATE -UNDEBUG)
add_test(NAME origins.engine COMMAND origins_engine)
