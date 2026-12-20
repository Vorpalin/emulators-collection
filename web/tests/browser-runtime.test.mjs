import test from 'node:test';
import assert from 'node:assert/strict';
import { webcrypto } from 'node:crypto';

globalThis.crypto ??= webcrypto;

const { BrowserRuntimeBridge } = await import('../src/emulator/browserRuntime.ts');

function setup() {
  const calls = [];
  const emitted = [];
  const screenshots = [];
  const session = {
    isPaused: false,
    isDestroyed: false,
    currentFrameNumber: 0,
    pause() {
      this.isPaused = true;
      calls.push(['pause']);
    },
    resume() {
      this.isPaused = false;
      calls.push(['resume']);
    },
    setActionPressed(action, pressed) {
      calls.push(['input', action, pressed]);
    },
    advanceFrames(frames) {
      calls.push(['frames', frames]);
      this.currentFrameNumber += frames;
      return frames;
    },
    async captureScreenshot() {
      calls.push(['screenshot']);
      return new Blob(['png'], { type: 'image/png' });
    },
  };
  let lease = {
    lease_id: 'lease-1',
    session_id: 'session-1',
    controller_type: 'agent',
    controller_id: 'agent-1',
    expires_at: new Date(Date.now() + 60_000).toISOString(),
  };
  const bridge = new BrowserRuntimeBridge({
    sessionId: 'session-1',
    session,
    actions: new Set(['A', 'LEFT']),
    getControlLease: () => lease,
    emit: (event) => emitted.push(event),
    onScreenshot: async (id, blob) => screenshots.push([id, blob]),
  });
  const command = (sequence, command, commandId = `cmd-${sequence}`) => ({
    protocol_version: '1.0',
    message_type: 'command',
    command_id: commandId,
    session_id: 'session-1',
    sequence,
    sent_at: new Date().toISOString(),
    command,
  });
  return {
    bridge,
    session,
    calls,
    emitted,
    screenshots,
    command,
    setLease: (value) => (lease = value),
  };
}

test('applies declared input actions and emits protocol events', async () => {
  const ctx = setup();
  const result = await ctx.bridge.handleCommand(
    ctx.command(1, { kind: 'input', action_id: 'A', pressed: true }),
  );
  assert.deepEqual(ctx.calls, [['input', 'A', true]]);
  assert.deepEqual(
    result.map((event) => event.event.kind),
    ['command.accepted', 'input.applied'],
  );
  assert.equal(ctx.emitted.length, 2);
});

test('rejects unknown actions without touching the emulator', async () => {
  const ctx = setup();
  const result = await ctx.bridge.handleCommand(
    ctx.command(1, { kind: 'input', action_id: 'CHEAT', pressed: true }),
  );
  assert.equal(result.at(-1).event.code, 'unknown_action');
  assert.deepEqual(ctx.calls, []);
});

test('bounds deterministic frame advancement', async () => {
  const ctx = setup();
  const result = await ctx.bridge.handleCommand(
    ctx.command(1, { kind: 'advance_frames', frames: 301 }),
  );
  assert.equal(result[0].event.code, 'invalid_frame_count');
  assert.deepEqual(ctx.calls, []);
});

test('advances frames and keeps duplicate commands idempotent', async () => {
  const ctx = setup();
  const envelope = ctx.command(1, { kind: 'advance_frames', frames: 12 }, 'stable-command-id');
  const first = await ctx.bridge.handleCommand(envelope);
  const second = await ctx.bridge.handleCommand(envelope);
  assert.equal(first, second);
  assert.deepEqual(ctx.calls, [['frames', 12]]);
  assert.equal(ctx.emitted.length, 2);
});

test('sends screenshot bytes out of band and emits metadata', async () => {
  const ctx = setup();
  const result = await ctx.bridge.handleCommand(ctx.command(1, { kind: 'request_screenshot' }));
  assert.equal(ctx.screenshots.length, 1);
  assert.equal(ctx.screenshots[0][1].type, 'image/png');
  assert.equal(result.at(-1).event.kind, 'screenshot.ready');
});

test('requires a valid, unexpired agent lease', async () => {
  const ctx = setup();
  ctx.setLease(null);
  const result = await ctx.bridge.handleCommand(
    ctx.command(1, { kind: 'set_paused', paused: true }),
  );
  assert.equal(result[0].event.code, 'control_lease_required');
  assert.deepEqual(ctx.calls, []);
});

test('releases agent-held actions when control is revoked', async () => {
  const ctx = setup();
  await ctx.bridge.handleCommand(ctx.command(1, { kind: 'input', action_id: 'A', pressed: true }));
  ctx.bridge.revokeControl();
  assert.deepEqual(ctx.calls, [
    ['input', 'A', true],
    ['input', 'A', false],
  ]);
});
