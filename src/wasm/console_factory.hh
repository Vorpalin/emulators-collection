// clang-format off
#pragma once

#include <memory>
#include <string>

#include "emulators/console/Console.hh"

/**
 * Construct one of the emulator cores supported by the WebAssembly host.
 *
 * Keeping system selection in this factory makes the supported C++/WASM
 * systems explicit and independently testable.
 *
 * @param system Stable system identifier used by the frontend registry.
 * @return A fresh console instance, or nullptr for an unknown identifier.
 */
std::unique_ptr<Console> createWasmConsole(const std::string& system);
// clang-format on
