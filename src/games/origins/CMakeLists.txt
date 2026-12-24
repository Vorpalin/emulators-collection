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
