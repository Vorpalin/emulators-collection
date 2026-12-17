import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import test from 'node:test';

const root = new URL('../../', import.meta.url);
const read = (path) => readFile(new URL(path, root), 'utf8');

test('Embind exports every method declared by the TypeScript emulator contract', async () => {
  const [bindings, declarations] = await Promise.all([
    read('src/wasm/bindings.cc'),
    read('web/src/emulator/wasm.ts'),
  ]);

  const interfaceBody = declarations.match(
    /export interface EmulatorInstance \{([\s\S]*?)\n\}/,
  )?.[1];
  assert.ok(interfaceBody, 'EmulatorInstance interface must exist');

  // Embind supplies delete() automatically on bound class instances.
  const declared = [...interfaceBody.matchAll(/^\s{2}(\w+)\(/gm)]
    .map((match) => match[1])
    .filter((name) => name !== 'delete')
    .sort();
  const exported = [...bindings.matchAll(/\.function\("([^"]+)"/g)]
    .map((match) => match[1])
    .sort();

  assert.deepEqual(
    exported,
    declared,
    'C++ Embind and TypeScript method names must stay in sync',
  );
});

test('every frontend system has a matching C++ WebAssembly factory branch', async () => {
  const [systems, bindings] = await Promise.all([
    read('web/src/emulator/systems.ts'),
    read('src/wasm/bindings.cc'),
  ]);
  // The factory is extracted in the follow-up registration refactor. Keep this
  // check compatible with either merge order so the two PRs remain independent.
  const factory = await read('src/wasm/console_factory.cc').catch(() => bindings);

  const typeBody = systems.match(/export type SystemId =([\s\S]*?);/)?.[1];
  assert.ok(typeBody, 'SystemId union must exist');

  const frontendIds = [...typeBody.matchAll(/'([a-z0-9]+)'/g)]
    .map((match) => match[1])
    .sort();
  const wasmIds = [...factory.matchAll(/(?:type|system) == "([a-z0-9]+)"/g)]
    .map((match) => match[1])
    .sort();

  assert.deepEqual(
    wasmIds,
    frontendIds,
    'frontend and WebAssembly system identifiers must match',
  );
});

test('the WebAssembly linker exports the memory views used by the frontend', async () => {
  const [bindings, cmake, declarations] = await Promise.all([
    read('src/wasm/bindings.cc'),
    read('CMakeLists.txt'),
    read('web/src/emulator/wasm.ts'),
  ]);

  assert.match(bindings, /typed_memory_view\(/, 'bindings must expose typed memory views');
  assert.match(cmake, /-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPF32/);
  assert.match(declarations, /HEAPU8: Uint8Array/);
  assert.match(declarations, /HEAPF32: Float32Array/);
});
