# PortalByte Origins: physics, world switching, checkpoints and level validation.
add_executable(origins_engine ${CMAKE_CURRENT_LIST_DIR}/origins/engine.cc)
target_link_libraries(origins_engine PRIVATE origins)
# The checks are asserts, which the default Release build would disable.
target_compile_options(origins_engine PRIVATE -UNDEBUG)
add_test(NAME origins.engine COMMAND origins_engine)

# Snapshot, camera, events and save state.
add_executable(origins_session ${CMAKE_CURRENT_LIST_DIR}/origins/session.cc)
target_link_libraries(origins_session PRIVATE origins)
target_compile_options(origins_session PRIVATE -UNDEBUG)
add_test(NAME origins.session COMMAND origins_session)
