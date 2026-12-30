import type { GameEvent } from './types.ts';

type Sound =
  'jump' | 'land' | 'death' | 'switch' | 'reject' | 'discovery' | 'checkpoint' | 'complete';

export interface AudioSettings {
  musicEnabled: boolean;
  effectsEnabled: boolean;
  musicVolume: number;
  effectsVolume: number;
}

const DEFAULT_SETTINGS: AudioSettings = {
  musicEnabled: true,
  effectsEnabled: true,
  musicVolume: 0.16,
  effectsVolume: 0.55,
};

const PRESETS: Record<Sound, [number, number, number, OscillatorType]> = {
  jump: [280, 520, 0.09, 'square'],
  land: [110, 70, 0.07, 'triangle'],
  death: [260, 55, 0.28, 'sawtooth'],
  switch: [420, 760, 0.12, 'sine'],
  reject: [180, 120, 0.1, 'triangle'],
  discovery: [520, 1040, 0.22, 'sine'],
  checkpoint: [330, 660, 0.2, 'sine'],
  complete: [440, 880, 0.38, 'triangle'],
};

/** Original procedural ambience and effects; no external audio assets. */
export function createOriginsAudio(initial: AudioSettings = DEFAULT_SETTINGS) {
  let context: AudioContext | null = null;
  let musicGain: GainNode | null = null;
  let effectsGain: GainNode | null = null;
  let musicNodes: OscillatorNode[] = [];
  let settings = { ...DEFAULT_SETTINGS, ...initial };

  function ensureContext(): AudioContext | null {
    if (typeof window === 'undefined' || !window.AudioContext) return null;
    try {
      context ??= new window.AudioContext();
      if (!musicGain) {
        musicGain = context.createGain();
        musicGain.gain.value = settings.musicEnabled ? settings.musicVolume : 0;
        musicGain.connect(context.destination);
      }
      if (!effectsGain) {
        effectsGain = context.createGain();
        effectsGain.gain.value = settings.effectsEnabled ? settings.effectsVolume : 0;
        effectsGain.connect(context.destination);
      }
      return context;
    } catch {
      return null;
    }
  }

  function startMusic(): void {
    const audio = ensureContext();
    if (!audio || musicNodes.length || !settings.musicEnabled) return;
    // A quiet, slowly beating three-note synth pad, composed for Origins.
    const voices: Array<[number, OscillatorType, number]> = [
      [55, 'sine', 0],
      [82.41, 'triangle', 0.7],
      [123.47, 'sine', -0.5],
      [164.81, 'sine', 0.4],
    ];
    musicNodes = voices.map(([frequency, type, detune]) => {
      const oscillator = audio.createOscillator();
      const voiceGain = audio.createGain();
      oscillator.type = type;
      oscillator.frequency.value = frequency;
      oscillator.detune.value = detune;
      voiceGain.gain.value = 0.22;
      oscillator.connect(voiceGain);
      voiceGain.connect(musicGain!);
      oscillator.start();
      return oscillator;
    });
  }

  function stopMusic(): void {
    for (const oscillator of musicNodes) {
      try {
        oscillator.stop();
        oscillator.disconnect();
      } catch {
        // The voice may already have stopped during teardown.
      }
    }
    musicNodes = [];
  }

  function unlock(): void {
    const audio = ensureContext();
    if (audio?.state === 'suspended') void audio.resume();
    startMusic();
  }

  function play(sound: Sound): void {
    if (!settings.effectsEnabled) return;
    const audio = ensureContext();
    if (!audio) return;
    const [from, to, duration, type] = PRESETS[sound];
    const oscillator = audio.createOscillator();
    const gain = audio.createGain();
    oscillator.type = type;
    oscillator.frequency.setValueAtTime(from, audio.currentTime);
    oscillator.frequency.exponentialRampToValueAtTime(to, audio.currentTime + duration);
    gain.gain.setValueAtTime(0.0001, audio.currentTime);
    gain.gain.exponentialRampToValueAtTime(0.12, audio.currentTime + 0.012);
    gain.gain.exponentialRampToValueAtTime(0.0001, audio.currentTime + duration);
    oscillator.connect(gain);
    gain.connect(effectsGain!);
    oscillator.start();
    oscillator.stop(audio.currentTime + duration + 0.02);
  }

  function onEvent(event: GameEvent): void {
    const sounds: Partial<Record<GameEvent['type'], Sound>> = {
      'player-jumped': 'jump',
      'player-landed': 'land',
      'player-died': 'death',
      'world-switch-succeeded': 'switch',
      'world-switch-rejected': 'reject',
      'checkpoint-reached': 'checkpoint',
      'discovery-found': 'discovery',
      'level-completed': 'complete',
    };
    const sound = sounds[event.type];
    if (sound) play(sound);
  }

  function updateSettings(next: Partial<AudioSettings>): void {
    settings = { ...settings, ...next };
    if (musicGain)
      musicGain.gain.setTargetAtTime(
        settings.musicEnabled ? settings.musicVolume : 0,
        context!.currentTime,
        0.08,
      );
    if (effectsGain)
      effectsGain.gain.setTargetAtTime(
        settings.effectsEnabled ? settings.effectsVolume : 0,
        context!.currentTime,
        0.02,
      );
    if (settings.musicEnabled) startMusic();
    else stopMusic();
  }

  return {
    onEvent,
    unlock,
    getSettings: () => ({ ...settings }),
    updateSettings,
    dispose() {
      stopMusic();
      void context?.close();
      context = null;
      musicGain = null;
      effectsGain = null;
    },
  };
}
