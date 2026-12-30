import type { GameEvent } from './types.ts';

type Sound =
  | 'jump'
  | 'land'
  | 'death'
  | 'switch'
  | 'reject'
  | 'discovery'
  | 'checkpoint'
  | 'complete';

/** Small synthesized effects: no external audio assets or autoplay request. */
export function createOriginsAudio() {
  const Audio = window.AudioContext;
  let context: AudioContext | null = null;
  let muted = false;

  function play(sound: Sound): void {
    if (muted) return;
    try {
      context ??= new Audio();
      if (context.state === 'suspended') void context.resume();
      const now = context.currentTime;
      const oscillator = context.createOscillator();
      const gain = context.createGain();
      const presets: Record<Sound, [number, number, number, OscillatorType]> = {
        jump: [280, 520, 0.09, 'square'],
        land: [110, 70, 0.07, 'triangle'],
        death: [260, 55, 0.28, 'sawtooth'],
        switch: [420, 760, 0.12, 'sine'],
        reject: [180, 120, 0.1, 'triangle'],
        discovery: [520, 1040, 0.22, 'sine'],
        checkpoint: [330, 660, 0.2, 'sine'],
        complete: [440, 880, 0.38, 'triangle'],
      };
      const [from, to, duration, type] = presets[sound];
      oscillator.type = type;
      oscillator.frequency.setValueAtTime(from, now);
      oscillator.frequency.exponentialRampToValueAtTime(to, now + duration);
      gain.gain.setValueAtTime(0.0001, now);
      gain.gain.exponentialRampToValueAtTime(0.12, now + 0.012);
      gain.gain.exponentialRampToValueAtTime(0.0001, now + duration);
      oscillator.connect(gain);
      gain.connect(context.destination);
      oscillator.start(now);
      oscillator.stop(now + duration + 0.02);
    } catch {
      // Audio is an enhancement; gameplay must remain available when blocked.
    }
  }

  function unlock(): void {
    try {
      context ??= new Audio();
      if (context.state === 'suspended') void context.resume();
    } catch {
      // Some browsers may disable audio entirely.
    }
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

  return {
    onEvent,
    unlock,
    setMuted(value: boolean) {
      muted = value;
    },
    dispose() {
      if (context) void context.close();
      context = null;
    },
  };
}
