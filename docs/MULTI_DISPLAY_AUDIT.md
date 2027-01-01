# Multi-display architecture audit

**Scope:** Phase A of [issue #226](https://github.com/Vorpalin/emulators-collection/issues/226), audited on `refactor/multi-display-architecture`.

**Status:** The "Current state" section records the contracts as audited, before any change. The multi-display and pointer API that follows from it is now implemented (`Console.hh`, `bindings.cc` and the web player). No system declares a second display yet, and no Nintendo DS hardware is implemented.

## Executive summary

The current architecture has a clean host/core separation, but its video and input contracts model a single-screen, button-driven console. Nintendo DS requires two independently addressable displays and coordinate-based touch input. The existing audio, save-state, battery-RAM and emulator lifecycle boundaries can largely be retained.

The recommended direction is an additive, capability-oriented API: expose a collection of display descriptors and framebuffer views, and add pointer/touch events without removing the existing single-display and button methods. Existing systems should continue to work through a primary-display compatibility path.

## Current state

### C++ core: `src/emulators/console/Console.hh`

The shared `Console` interface currently exposes:

- One video surface through `width()`, `height()` and `framebuffer()`.
- One logical button channel through `setKey(int, bool)`.
- One stereo audio stream through `setAudioSampleRate()`, `audioFrameCount()` and `audioSamples()`.
- Frame-based execution through `stepFrame()`.
- State serialization through `saveState()` / `loadState()`.
- Optional cartridge battery RAM through default virtual methods.

The framebuffer contract is a tightly packed RGBA byte buffer sized as `width * height * 4`. Its lifetime is documented until the next frame/reset/load operation. There is no display identifier, display count, per-display metadata, stride, pixel format descriptor or pointer-input event.

This is the principal abstraction gap for DS. Two screens cannot be represented without either changing the contract or adding a parallel API.

### WebAssembly bridge: `src/wasm/bindings.cc`

`EmulatorWrapper` forwards the single-display API as `width()`, `height()` and `framebufferPtr()`. The wrapper owns one `Console`, and the factory remains separate in `console_factory.cc`.

Audio, save states and battery RAM are already exposed independently of video. The bridge should therefore be extended with display enumeration/access and touch forwarding rather than replacing unrelated methods.

The WASM pointer is a byte address into linear memory. Any new display view must document its byte length and lifetime, and the TypeScript side must recreate typed-array views after memory growth where appropriate.

### Frontend contract: `web/src/emulator/wasm.ts`

`EmulatorInstance` mirrors the single-framebuffer methods. It has no display descriptor or touch/pointer methods. This interface is the TypeScript contract that must evolve alongside Embind.

### Frontend session: `web/src/emulator/session.ts`

`SessionOptions` currently receives exactly one `HTMLCanvasElement`. The draw path reads one width, one height and one framebuffer pointer, then writes one `ImageData` to one 2D context.

The session already centralizes timing, audio, pause/resume, keyboard and gamepad handling, lifecycle cleanup, save states and battery-RAM persistence. Those responsibilities should remain in the session/host layer; a DS implementation should not introduce browser APIs into C++.

The input path translates keyboard/gamepad actions to integer keys through `setKey`. No coordinate-bearing touch event is part of the core-facing `EmulatorInstance` contract. The DS touchscreen will need a separate pointer/touch operation with explicit coordinates and press/release state.

### System registry: `web/src/emulator/systems.ts`

A `SystemDef` currently describes one `displayAspect`, frame rate, actions and key bindings. There is no display topology or capability metadata. This is adequate for existing single-display systems, but it cannot describe two stacked screens or identify which screen is touch-sensitive.

Avoid hard-coding DS layout decisions into the generic session. The system definition or runtime display descriptors should supply the necessary metadata, while presentation preferences decide how the displays are arranged.

### Existing core implementations

Game Boy and NES both implement the same single-screen methods with fixed-size RGBA arrays. This confirms that the current API is widely used by concrete cores and should not be broken in one large migration.

## Compatibility and design constraints

1. **Preserve existing behavior.** Existing cores should continue to expose one primary display without requiring immediate rewrites.
2. **Do not assume exactly two displays.** A collection-based API scales to future systems and supports systems with optional or dynamically configured outputs.
3. **Keep hardware semantics in the core.** Display identity, pixel data and touch coordinate interpretation belong to the emulated system; CSS layout and canvas placement belong to the frontend.
4. **Make buffer contracts explicit.** A display view needs width, height, pixel format, stride/byte length and a documented validity period.
5. **Keep input types distinct.** Button input and pointer/touch input are not interchangeable. Touch needs at least coordinates, contact state and a clear coordinate space.
6. **Keep audio and persistence orthogonal.** DS should use the existing audio stream and save-state lifecycle, while adding any DS-specific cartridge save-memory behavior through the established persistence boundary.
7. **Keep the WASM adapter generic.** Do not add a DS-specific rendering branch to `EmulatorWrapper`; expose generic display and pointer operations.

## API direction (implemented)

Introduce a display descriptor/view concept with a stable display identifier and metadata:

- `displayCount()` or an equivalent descriptor collection.
- Per-display `width`, `height`, `stride` / byte length and pixel format.
- Per-display framebuffer access by display identifier.
- Optional display metadata such as a semantic role (main/sub) and whether it accepts touch.

Add a pointer/touch input operation separate from `setKey`, with a display identifier, coordinates in that display's native pixel space, and contact state. The API should define out-of-bounds behavior and whether coordinates are clamped or rejected.

For backward compatibility, retain `width()`, `height()` and `framebuffer()` as primary-display conveniences, or provide a default adapter that maps legacy single-display implementations to display zero. The exact C++ shape should be chosen after checking compiler/toolchain constraints and the native test patterns.

On the frontend, replace the one-canvas assumption with a display collection while keeping the current single-canvas path as the default for existing systems. The DS player can then render two canvases in a configurable stacked/side-by-side layout and route pointer events to the touch-enabled display.

## Recommended implementation sequence

1. **API and compatibility tests:** add display descriptors and primary-display fallback; verify existing console tests remain unchanged.
2. **WASM bridge:** expose generic display metadata, framebuffer access and touch input; update the TypeScript interface.
3. **Frontend session:** support one or more canvases/displays, render each buffer and route pointer events using native display coordinates.
4. **Presentation:** add DS-specific layout options without embedding layout policy in the C++ core.
5. **Nintendo DS core:** implement ARM9/ARM7, memory/bus, graphics, audio, input/touch and cartridge behavior against the new contracts.

## Risks and open questions

- **Buffer lifetime and WASM memory growth:** returning raw pointers is efficient but callers must not retain stale typed-array views across memory growth or core reallocation.
- **Frame synchronization:** both DS screens belong to one emulated frame; the host should not advance the core independently per display.
- **Touch mapping:** CSS scaling, letterboxing, rotation and stacked layouts must be inverted before forwarding coordinates to the core.
- **Display changes:** future systems may change resolution or display count at runtime, so the frontend must detect descriptor changes safely.
- **Input compatibility:** the existing action registry is button-oriented; pointer input should be modeled separately rather than encoded as synthetic keyboard keys.

## Audit conclusion

The architecture is a suitable base for Nintendo DS, but the single-framebuffer and button-only contracts must be generalized first. Audio, save-state, battery-RAM and lifecycle responsibilities can remain largely intact. The next change should be a narrowly scoped, backward-compatible multi-display API with tests, before any Nintendo DS hardware implementation begins.
