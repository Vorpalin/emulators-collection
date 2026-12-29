import { createGameRuntime } from '../runtime/gameRuntime.ts';
import { createInput } from './input.ts';
import levelJson from './levels/boot-sector.json?raw';
import { createOriginsEngine, type OriginsModule } from './originsEngine.ts';
import { createOriginsSession } from './originsSession.ts';
import { createRenderer } from './renderer.ts';

// Development page (npm run dev, then /origins.html). Not part of the website build.
type Factory = () => Promise<OriginsModule>;

const canvas = document.querySelector('canvas')!;
const status = document.querySelector('output')!;
const modules = import.meta.glob<Factory>('../../wasm/origins.js', { import: 'default' });
const gamepad = () => navigator.getGamepads().find((pad) => pad !== null) ?? null;
let saved: string | null = null;

const runtime = createGameRuntime({
  async createSession(_gameId, _options, signal) {
    const load = Object.values(modules)[0];
    if (!load) throw new Error('src/wasm/origins.js is missing: build the WASM module first.');
    const engine = await createOriginsEngine(await load(), signal);
    return createOriginsSession({
      engine,
      input: createInput(window, gamepad),
      renderer: createRenderer(canvas.getContext('2d')!),
      levelJson,
      save: {
        read: async () => saved,
        write: async (state) => {
          saved = state;
        },
      },
      onEvent: (event) => {
        status.textContent = event.type;
      },
      onError: console.error,
    });
  },
  requestFrame: (callback) => requestAnimationFrame(callback),
  cancelFrame: (handle) => cancelAnimationFrame(handle),
  onError: console.error,
});

function togglePause(): void {
  if (runtime.getStatus() === 'paused') runtime.resume();
  else runtime.pause();
}

window.addEventListener('keydown', (event) => {
  if (event.code === 'Escape') togglePause();
});
document.addEventListener('visibilitychange', () => {
  if (document.hidden) runtime.pause();
});
window.addEventListener('gamepaddisconnected', () => runtime.pause());

// The Start button must also work while the game loop is paused.
let startHeld = false;
function pollStart(): void {
  const pressed = gamepad()?.buttons[9]?.pressed ?? false;
  if (pressed && !startHeld) togglePause();
  startHeld = pressed;
  requestAnimationFrame(pollStart);
}
pollStart();

runtime.launch('origins', { saveSlot: 0 }).catch((error: unknown) => {
  status.textContent = 'Could not start the game, see the console.';
  console.error(error);
});
