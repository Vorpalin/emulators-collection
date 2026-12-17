# Final quality audit

**Audit snapshot:** 17 December 2026  
**Baseline commit:** `8cbf194bd29d21e6008340b17cf733bd8651ab57` (main, after PR #172)  
**Purpose:** record what was checked, distinguish passing automated gates from pending checks, and make the remaining compatibility work explicit.

This is a repository-level audit of the source tree and GitHub Actions configuration. It is not a claim that every commercial title has been manually tested or that every hardware edge case is implemented.

## Executive result

The repository has a coherent separation between C++ emulator cores, the Embind/WebAssembly boundary and the React/TypeScript browser application. The main branch includes native C++ tests, frontend tests and type-checking, formatting/lint hooks, security workflows, documentation generation and a release workflow.

At the audit snapshot, the latest main-branch CI run had already passed the build, fast C++ tests, frontend tests/typecheck, pre-commit and GitHub Pages deployment. The slow C++ suite was still running. Documentation generation had succeeded. Security analysis and release packaging were still running, so they must not be reported as passed until GitHub records their final conclusions.

## Feature audit

| Area | Source checked | Result |
| --- | --- | --- |
| Supported systems | `web/src/emulator/systems.ts`, CMake targets and `docs/COMPATIBILITY.md` | Registry/build list is documented for CHIP-8, Atari 2600, Game Boy/Color, NES, Master System, Game Gear and Mega Drive. |
| ROM import and library | `AddGameForm.tsx`, `useGames.ts`, `romValidation.ts`, `romStore.ts` | File validation, local ROM storage, metadata, rename and removal paths are present. |
| Emulator lifecycle | `PlayerPage.tsx`, `session.ts`, `wasm.ts` | Async startup, route invalidation, session cleanup and the host/core boundary are implemented. |
| Input | `systems.ts`, `gamepad.ts`, `keyboardLayout.ts`, Controls page | Per-system bindings, keyboard layout labels, gamepad and touch input paths are present. |
| Persistence | `batteryStore.ts`, `saveStateStore.ts`, `emulatorDatabase.ts` | ROMs, metadata, battery RAM and named save-state slots have separate IndexedDB stores. |
| Settings and display | `useSettings.ts`, `PlayerPage.tsx`, theme and i18n providers | Account/guest settings, per-system display preferences and English/French UI are present. |
| Offline / deployment | PWA configuration and CI deployment job | The application is built and deployed to GitHub Pages by CI; the PWA provides offline support. |

A feature being present in the UI is not evidence that every system implements the same hardware capability. In particular, battery-backed RAM is cartridge-dependent and must not be confused with explicit save states.

## Automated test and workflow audit

### Latest main-branch runs at the snapshot

| Workflow | Run | Observed result |
| --- | --- | --- |
| CI | [50174575198](https://github.com/Vorpalin/emulators-collection/actions/runs/50174575198) | Build, fast C++ tests, frontend tests/typecheck, pre-commit and Pages deployment passed; slow C++ tests were still running. |
| Security | [50174575016](https://github.com/Vorpalin/emulators-collection/actions/runs/50174575016) | CVE vulnerability gate and GitHub Actions security job passed; CodeQL, Docker scan and ASan/UBSan were still running. |
| Documentation | [50174575222](https://github.com/Vorpalin/emulators-collection/actions/runs/50174575222) | Generate and publish Wiki succeeded. |
| Release | [50174575257](https://github.com/Vorpalin/emulators-collection/actions/runs/50174575257) | Release job was still running. |

These are point-in-time observations, not permanent workflow guarantees. Follow the run links for their final conclusions.

### What the workflows cover

- **CI (`.github/workflows/checks.yml`):** native build, fast C++ CTest suite, frontend typecheck and Node tests with coverage, pre-commit/format checks, commit-message validation on PRs, and deployment on pushes to the deployment branch. Slow C++ tests run on pushes rather than every pull request.
- **Security (`.github/workflows/security.yml`):** CodeQL for C++, ASan/UBSan, dependency/CVE review, Docker image scanning and GitHub Actions security analysis.
- **Documentation (`.github/workflows/documentation.yml`):** Doxygen and TypeDoc generation, verification of generated pages, and synchronization of handwritten documentation to the GitHub Wiki.
- **Release (`.github/workflows/release.yml`):** builds the optimized WebAssembly modules and production frontend, packages the web artifact and invokes semantic-release on pushes to main.

## Known compatibility and regression gaps

The following are explicitly documented in `tests/README.md` and `docs/COMPATIBILITY.md`; they remain follow-up engineering work, not failures hidden by this audit:

- **Game Boy:** interrupt sequencing and HALT/interrupt edge cases, M-cycle memory timing and DMG APU behavior need additional accuracy.
- **NES:** dummy bus reads, MMC3 scanline IRQ timing, PPU vblank/NMI edges, APU frame/DMC timing and instruction-level CPU/PPU interleaving remain incomplete.
- **Atari 2600:** expand curated compatibility-ROM coverage and cycle-level TIA/RIOT timing checks.
- **Master System / Game Gear:** broaden machine-specific compatibility coverage and validate PAL/NTSC edge cases.
- **Mega Drive:** add broader compatibility ROMs and additional 68000, VDP and YM2612 timing coverage.

Tests marked `known-failure` are intentionally excluded from the fast CI gate until the corresponding behavior is accurate. The source of truth for the exact ROM list and labels is `tests/RomTests.cmake`. When one passes, remove its known-failure label so it becomes part of the regression gate.

## Manual smoke-test checklist

Automated tests cannot fully validate browser/device interactions. Before tagging a release, run this checklist in a clean browser profile and on at least one desktop and one touch-capable device:

- [ ] Import a valid image for each supported system; reject an empty file and a mismatched extension.
- [ ] Search, filter, sort, rename and remove library entries.
- [ ] Launch, pause, resume, reset, change volume and enter/leave fullscreen.
- [ ] Test keyboard remapping on AZERTY and QWERTY layouts; export and re-import a controls JSON file.
- [ ] Test a gamepad and the on-screen controller.
- [ ] Create multiple save-state slots for one game; load, overwrite and delete a slot.
- [ ] Download a `.state.json` file, reload the page and restore it.
- [ ] Verify battery-backed RAM is restored for a supported cartridge.
- [ ] Verify local data remains available after a normal page reload and is not assumed to sync to another device.
- [ ] Check light/dark themes, English/French text, responsive layout and offline launch.
- [ ] Inspect browser console and network errors during import, startup, play, save and teardown.

Record the browser, OS, system, ROM format and exact reproduction steps for any failure. Do not use copyrighted ROMs as CI fixtures or attach them to public bug reports.

## Exit criteria

The documentation/stabilization phase is ready to close when:

1. The technical architecture and user guide are merged and discoverable from the documentation index.
2. The latest PR CI checks pass, and the main-branch slow tests and security jobs reach a final successful conclusion or have explicitly tracked exceptions.
3. The manual smoke-test checklist has been exercised for the target release.
4. Any newly discovered regression is fixed or tracked separately with a reproducible issue; known hardware-accuracy gaps remain clearly documented.

**Audit conclusion:** the automated foundation is in place and the checks observed as complete at the snapshot were green. The slow C++ suite, the remaining security jobs, release packaging and the manual browser/device checklist were not yet complete at the time of this audit. Do not mark the entire repository as fully regression-free until those items have been verified.
