# Adding a new emulator

Use the scaffold generator to create a minimal implementation of the shared
`Console` contract:

```sh
sh scripts/new-console.sh "Game Boy Advance"
```

The generator creates:

- `src/emulators/console/game-boy-advance/GameBoyAdvance.hh`
- `src/emulators/console/game-boy-advance/GameBoyAdvance.cc`
- `tests/game-boy-advance/console_core.cc`

The generated implementation is deliberately a compile-ready placeholder, not
a working emulator. Its methods return safe defaults and contain TODOs. Replace
those placeholders with real hardware behavior before advertising the system
as supported.

## Integration checklist

1. **Core and build**
   - Implement ROM parsing and validation in `loadProgram()`.
   - Implement reset, frame stepping, input, video and audio output.
   - Serialize all timing-sensitive state in `saveState()` and validate it in
     `loadState()`.
   - Add the console source and its hardware dependencies to
     `CMakeLists.txt`.
2. **Native tests**
   - Turn the generated smoke test into synthetic hardware tests.
   - Register its executable and CTest entry in `tests/CMakeLists.txt`.
   - Add public compatibility ROMs only through the pinned download mechanism
     in `tests/fetch_roms.sh` and `tests/RomTests.cmake`.
3. **WebAssembly**
   - Register the constructor in `src/wasm/console_factory.cc`.
   - Keep the Embind wrapper generic; do not add another console-specific
     branch to `bindings.cc`.
4. **Frontend**
   - Add the system identifier, ROM extensions, aspect ratio, actions and
     default bindings to `web/src/emulator/systems.ts`.
   - Add localized display names and controller labels.
   - Add the system to the controller layouts and compatibility documentation.
5. **Validation**
   - Run the native CTest suite, frontend tests, TypeScript check and WASM build.
   - Verify ROM loading, input, framebuffer, audio, battery RAM (if present),
     save states and browser lifecycle in the actual player.
   - Document unsupported hardware features instead of implying full title
     compatibility from extension recognition alone.

## Design rules

- Keep the C++ core independent from the DOM, React, IndexedDB and Supabase.
- Reuse existing CPU, video and audio components only when their timing and
  hardware behavior genuinely match the target system.
- Keep browser-specific behavior in the TypeScript session and storage layers.
- Prefer small, synthetic tests for individual hardware behaviors; add
  compatibility ROMs as a separate validation layer.
