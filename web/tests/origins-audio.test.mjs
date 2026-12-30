import assert from 'node:assert/strict';
import test from 'node:test';
import { createOriginsAudio } from '../src/games/origins/audio.ts';

function installAudioMock() {
  const oscillators = [];
  class MockAudioContext {
    state = 'suspended';
    currentTime = 1;
    destination = {};
    closed = false;
    createGain() {
      return {
        gain: {
          value: 0,
          setValueAtTime() {},
          exponentialRampToValueAtTime() {},
          setTargetAtTime() {},
        },
        connect() {},
      };
    }
    createOscillator() {
      const oscillator = {
        type: 'sine',
        frequency: { value: 0, setValueAtTime() {}, exponentialRampToValueAtTime() {} },
        detune: { value: 0 },
        connect() {},
        start() {},
        stop() {},
        disconnect() {},
      };
      oscillators.push(oscillator);
      return oscillator;
    }
    resume() {
      this.state = 'running';
      return Promise.resolve();
    }
    close() {
      this.closed = true;
      return Promise.resolve();
    }
  }
  const previous = globalThis.window;
  globalThis.window = { AudioContext: MockAudioContext };
  return {
    oscillators,
    restore() {
      if (previous === undefined) delete globalThis.window;
      else globalThis.window = previous;
    },
  };
}

test('ambient music starts only after unlock and stops when disabled', () => {
  const mock = installAudioMock();
  try {
    const audio = createOriginsAudio();
    assert.equal(mock.oscillators.length, 0);
    audio.unlock();
    assert.equal(mock.oscillators.length, 4);
    audio.updateSettings({ musicEnabled: false });
    assert.equal(audio.getSettings().musicEnabled, false);
    audio.updateSettings({ musicEnabled: true });
    assert.equal(mock.oscillators.length, 8);
    audio.dispose();
  } finally {
    mock.restore();
  }
});

test('sound effects can be disabled independently from music', () => {
  const mock = installAudioMock();
  try {
    const audio = createOriginsAudio({
      musicEnabled: false,
      effectsEnabled: false,
      musicVolume: 0.1,
      effectsVolume: 0.2,
    });
    audio.onEvent({ seq: 1, type: 'player-jumped' });
    assert.equal(mock.oscillators.length, 0);
    audio.updateSettings({ effectsEnabled: true });
    audio.onEvent({ seq: 2, type: 'player-jumped' });
    assert.equal(mock.oscillators.length, 1);
    audio.dispose();
  } finally {
    mock.restore();
  }
});
