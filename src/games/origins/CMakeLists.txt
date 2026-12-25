# PortalByte Origins: an original game, independent from the emulators.
add_library(origins STATIC
    OriginsEngine.cc
    OriginsSession.cc
)

target_link_libraries(origins
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# A module of its own (origins.js / origins.wasm), separate from the emulators.
if(EMSCRIPTEN)
    # Invalid level and save data are rejected through C++ exceptions, which
    # Emscripten does not catch unless asked to.
    target_compile_options(origins PUBLIC -fexceptions)
    target_link_options(origins PUBLIC -fexceptions)

    add_executable(origins_wasm bindings.cc)
    set_target_properties(origins_wasm PROPERTIES OUTPUT_NAME origins)
    target_link_libraries(origins_wasm PRIVATE origins)
    target_link_options(origins_wasm
        PRIVATE
            --bind
            -sMODULARIZE=1
            -sEXPORT_ES6=1
            -sALLOW_MEMORY_GROWTH=1
    )
endif()
