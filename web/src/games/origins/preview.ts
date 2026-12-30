import { createGameRuntime } from '../runtime/gameRuntime.ts';
import { createOriginsAudio } from './audio.ts';
import type { GameSession } from '../runtime/types.ts';
import { archiveEntries } from './archives.ts';
import { createInput } from './input.ts';
import levelJson from './levels/boot-sector.json?raw';
import { createMenu, type MenuItem } from './menu.ts';
import { createOriginsEngine, type OriginsModule } from './originsEngine.ts';
import { createOriginsSession } from './originsSession.ts';
import { createRenderer } from './renderer.ts';
import { SPIRIT_ARTWORK_URL } from './spirit.ts';
import { SLOT_COUNT, createMemorySaves, openIndexedDbSaves, summarize } from './saves.ts';
import { stringsFor } from './strings.ts';
import {
  readGlobalSpiritIntensity,
  resolveSpiritIntensity,
  SPIRIT_INTENSITIES,
  writeGlobalSpiritIntensity,
  type SpiritIntensity,
} from './spiritSettings.ts';

// Development page (npm run dev, then /origins.html). Not part of the website build.
type Factory = () => Promise<OriginsModule>;

const canvas = document.querySelector('canvas')!;
const hud = document.querySelector('output')!;
const modules = import.meta.glob<Factory>('../../wasm/origins.js', { import: 'default' });
const gamepad = () => navigator.getGamepads().find((pad) => pad !== null) ?? null;
const AUDIO_SETTINGS_KEY = 'portalbyte-origins-audio';
function readAudioSettings() {
  try {
    const raw = localStorage.getItem(AUDIO_SETTINGS_KEY);
    if (!raw) return undefined;
    const value = JSON.parse(raw) as Record<string, unknown>;
    return {
      musicEnabled: typeof value.musicEnabled === 'boolean' ? value.musicEnabled : true,
      effectsEnabled: typeof value.effectsEnabled === 'boolean' ? value.effectsEnabled : true,
      musicVolume:
        typeof value.musicVolume === 'number' ? Math.max(0, Math.min(1, value.musicVolume)) : 0.16,
      effectsVolume:
        typeof value.effectsVolume === 'number'
          ? Math.max(0, Math.min(1, value.effectsVolume))
          : 0.55,
    };
  } catch {
    return undefined;
  }
}
const audio = createOriginsAudio(readAudioSettings());
function saveAudioSettings() {
  try {
    localStorage.setItem(AUDIO_SETTINGS_KEY, JSON.stringify(audio.getSettings()));
  } catch {
    // Audio preferences are optional and must not prevent the game from starting.
  }
}
window.addEventListener('keydown', () => audio.unlock(), { once: true });
document
  .querySelector('#touch-controls')
  ?.addEventListener('pointerdown', () => audio.unlock(), { once: true });

// Touch buttons dispatch the same physical-key events as the keyboard controls.
document.querySelectorAll<HTMLButtonElement>('[data-origin-key]').forEach((button) => {
  const code = button.dataset.originKey!;
  const press = (event: PointerEvent) => {
    event.preventDefault();
    button.setPointerCapture(event.pointerId);
    window.dispatchEvent(new KeyboardEvent('keydown', { code, bubbles: true }));
  };
  const release = (event: PointerEvent) => {
    event.preventDefault();
    window.dispatchEvent(new KeyboardEvent('keyup', { code, bubbles: true }));
  };
  button.addEventListener('pointerdown', press);
  button.addEventListener('pointerup', release);
  button.addEventListener('pointercancel', release);
  button.addEventListener('lostpointercapture', release);
});
const language = navigator.language;
const strings = stringsFor(language);
document.documentElement.lang = language.toLowerCase().startsWith('fr') ? 'fr' : 'en';
document.querySelector('#controls')!.textContent = strings.controls;

let notice = '';
const saves = await openIndexedDbSaves(window.indexedDB).catch(() => {
  notice = strings.noStorage;
  return createMemorySaves();
});

let session: GameSession | null = null;
let spiritRenderer: ReturnType<typeof createRenderer> | null = null;
let found = 0;

function report(error: unknown): void {
  console.error(error);
  hud.textContent = strings.saveFailed;
}

const runtime = createGameRuntime({
  async createSession(_gameId, { saveSlot }, signal) {
    const load = Object.values(modules)[0];
    if (!load) throw new Error('src/wasm/origins.js is missing: build the WASM module first.');
    const engine = await createOriginsEngine(await load(), signal);
    const slotSave = saves.slot(saveSlot);
    const slotIntensity = (await slotSave.readSpiritIntensity?.()) ?? null;
    const renderer = createRenderer(canvas.getContext('2d')!);
    renderer.setIntensity(resolveSpiritIntensity(readGlobalSpiritIntensity(), slotIntensity));
    spiritRenderer = renderer;
    return createOriginsSession({
      engine,
      input: createInput(window, gamepad),
      renderer: {
        ready: renderer.ready,
        draw(snapshot, alpha) {
          renderer.draw(snapshot, alpha);
          found = snapshot.entities.filter((entity) => entity.collected).length;
          hud.textContent = strings.discoveries(found);
        },
      },
      levelJson,
      save: slotSave,
      onEvent: (event) => {
        renderer.onEvent(event);
        audio.onEvent(event);
        // Deferred: the runtime must finish the current frame first.
        if (event.type === 'level-completed') setTimeout(showEnd);
      },
      onError: report,
    });
  },
  requestFrame: (callback) => requestAnimationFrame(callback),
  cancelFrame: (handle) => cancelAnimationFrame(handle),
  onError: report,
});

// Registered before the menu, so that the Escape that resumes does not pause again.
window.addEventListener('keydown', (event) => {
  if (event.code === 'Escape' && !event.repeat && runtime.getStatus() === 'running') {
    // After the menu has seen this key, so that it does not close at once.
    setTimeout(pause);
  }
});

document
  .querySelector('#menu')
  ?.addEventListener('pointerdown', () => audio.unlock(), { once: true });
const menu = createMenu(document.querySelector<HTMLElement>('#menu')!, () => {
  if (runtime.getStatus() === 'running') pause();
  else if (runtime.getStatus() === 'paused') resume();
});

async function showTitle(): Promise<void> {
  await runtime.stop();
  session = null;
  spiritRenderer = null;
  hud.textContent = '';
  const items: MenuItem[] = [];
  const erasers: MenuItem[] = [];
  for (let index = 0; index < SLOT_COUNT; index++) {
    const state = await saves.slot(index).read();
    const summary = state === null ? null : summarize(state);
    const slot = index + 1;
    if (!summary) {
      items.push({ label: strings.newGame(slot), select: () => play(index) });
      continue;
    }
    items.push(
      summary.completed
        ? { label: strings.finishedSlot(slot, summary.found), select: () => confirmErase(index) }
        : { label: strings.resumeSlot(slot, summary.found), select: () => play(index) },
    );
    erasers.push({ label: strings.erase(slot), select: () => confirmErase(index) });
  }
  items.push({ label: strings.archives, select: showArchiveSlots });
  items.push({ label: strings.audioSettings, select: showAudioSettings });
  items.push({ label: strings.spiritSettings, select: showSpiritSettings });
  menu.show({
    title: strings.title,
    text: notice,
    brand: { spiritSrc: SPIRIT_ARTWORK_URL },
    items: [...items, ...erasers],
  });
}

function showAudioSettings(): void {
  menu.show({
    title: strings.audioSettings,
    items: [
      {
        label: strings.music(audio.getSettings().musicEnabled),
        select: () => {
          audio.updateSettings({ musicEnabled: !audio.getSettings().musicEnabled });
          saveAudioSettings();
          showAudioSettings();
        },
      },
      {
        label: strings.musicVolume(audio.getSettings().musicVolume),
        select: () => {
          const volume = audio.getSettings().musicVolume;
          audio.updateSettings({ musicVolume: volume >= 0.95 ? 0 : Math.min(1, volume + 0.1) });
          saveAudioSettings();
          showAudioSettings();
        },
      },
      {
        label: strings.effects(audio.getSettings().effectsEnabled),
        select: () => {
          audio.updateSettings({ effectsEnabled: !audio.getSettings().effectsEnabled });
          saveAudioSettings();
          showAudioSettings();
        },
      },
      {
        label: strings.effectsVolume(audio.getSettings().effectsVolume),
        select: () => {
          const volume = audio.getSettings().effectsVolume;
          audio.updateSettings({ effectsVolume: volume >= 0.95 ? 0 : Math.min(1, volume + 0.1) });
          saveAudioSettings();
          showAudioSettings();
        },
      },
      { label: strings.audioBack, select: () => void showTitle() },
    ],
    back: () => void showTitle(),
  });
}

function intensityName(value: SpiritIntensity | null): string {
  if (value === null) return strings.spiritInherit;
  if (value === 'discreet') return strings.spiritDiscreet;
  if (value === 'expressive') return strings.spiritExpressive;
  return strings.spiritNormal;
}

async function showSpiritSettings(): Promise<void> {
  const originalGlobal = readGlobalSpiritIntensity();
  let draftGlobal = originalGlobal;
  const draftSlots = await Promise.all(
    Array.from(
      { length: SLOT_COUNT },
      (_, slot) => saves.slot(slot).readSpiritIntensity?.() ?? null,
    ),
  );
  let previewIntensity: SpiritIntensity = draftGlobal;

  function render(): void {
    menu.show({
      title: strings.spiritSettings,
      text: strings.spiritPreviewLabel(intensityName(previewIntensity)),
      preview: {
        src: SPIRIT_ARTWORK_URL,
        alt: 'Digital Spirit — intensity preview',
        intensity: previewIntensity,
      },
      items: [
        {
          label: strings.spiritIntensity(intensityName(draftGlobal)),
          select: () => {
            const index = SPIRIT_INTENSITIES.indexOf(draftGlobal);
            draftGlobal = SPIRIT_INTENSITIES[(index + 1) % SPIRIT_INTENSITIES.length];
            previewIntensity = draftGlobal;
            render();
          },
        },
        ...draftSlots.map((current, slot) => ({
          label: strings.spiritSlotIntensity(slot + 1, intensityName(current)),
          select: () => {
            const choices: (SpiritIntensity | null)[] = [null, ...SPIRIT_INTENSITIES];
            const index = choices.indexOf(current);
            draftSlots[slot] = choices[(index + 1) % choices.length];
            previewIntensity = draftSlots[slot] ?? draftGlobal;
            render();
          },
        })),
        {
          label: strings.spiritApply,
          select: () => {
            writeGlobalSpiritIntensity(draftGlobal);
            void Promise.all(
              draftSlots.map((value, slot) => saves.slot(slot).writeSpiritIntensity?.(value)),
            ).then(showTitle, report);
          },
        },
        { label: strings.spiritCancel, select: () => void showTitle() },
      ],
      back: () => void showTitle(),
    });
  }

  render();
}

function showArchiveSlots(): void {
  menu.show({
    title: strings.archives,
    text: strings.chooseArchiveSlot,
    items: Array.from({ length: SLOT_COUNT }, (_, index) => ({
      label: strings.archiveSlot(index + 1),
      select: () => void showArchiveList(index),
    })),
    back: () => void showTitle(),
  });
}

async function showArchiveList(slot: number): Promise<void> {
  const state = await saves.slot(slot).read();
  const foundIds = state ? readFoundIds(state) : [];
  const entries = archiveEntries(foundIds, language);
  menu.show({
    title: strings.archives,
    text: entries.length ? strings.discoveries(entries.length) : strings.archiveEmpty,
    items: [
      ...entries.map((entry) => ({
        label: entry.title,
        select: () =>
          menu.show({
            title: entry.title,
            text: entry.body,
            items: [{ label: strings.archiveBack, select: () => void showArchiveList(slot) }],
            back: () => void showArchiveList(slot),
          }),
      })),
      { label: strings.toTitle, select: () => void showTitle() },
    ],
    back: () => showArchiveSlots(),
  });
}

function readFoundIds(state: string): string[] {
  try {
    const foundIds = (JSON.parse(state) as { found?: unknown }).found;
    return Array.isArray(foundIds)
      ? foundIds.filter((id): id is string => typeof id === 'string')
      : [];
  } catch {
    return [];
  }
}

function confirmErase(index: number): void {
  const back = () => void showTitle();
  menu.show({
    title: strings.title,
    text: strings.confirmErase(index + 1),
    // Cancel comes first, so that it is the default choice.
    items: [
      { label: strings.no, select: back },
      {
        label: strings.yes,
        select: () => {
          void saves.clear(index).then(showTitle, report);
        },
      },
    ],
    back,
  });
}

function play(saveSlot: number): void {
  menu.hide();
  runtime.launch('origins', { saveSlot }).then(
    (launched) => (session = launched),
    (error: unknown) => {
      console.error('Origins launch failed:', error);
      if (error instanceof Error && error.cause) {
        console.error('Origins launch cause:', error.cause);
      }
      menu.show({
        title: strings.title,
        text: strings.startFailed,
        items: [{ label: strings.toTitle, select: () => void showTitle() }],
      });
    },
  );
}

function pause(): void {
  spiritRenderer?.suspend();
  runtime.pause();
  menu.show({
    title: strings.pause,
    items: [
      { label: strings.resume, select: resume },
      { label: strings.quit, select: () => void showTitle() },
    ],
    back: resume,
  });
}

function resume(): void {
  menu.hide();
  spiritRenderer?.resume();
  runtime.resume();
}

function showEnd(): void {
  runtime.pause();
  session?.save().catch(report);
  menu.show({
    title: strings.complete,
    text: strings.discoveries(found),
    items: [{ label: strings.toTitle, select: () => void showTitle() }],
  });
}

document.addEventListener('visibilitychange', () => {
  if (!document.hidden) return;
  if (runtime.getStatus() === 'running') pause();
  session?.save().catch(report);
});
window.addEventListener('gamepaddisconnected', () => {
  if (runtime.getStatus() === 'running') pause();
});

void showTitle();

window.addEventListener('pagehide', () => audio.dispose(), { once: true });
