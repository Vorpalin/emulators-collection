import test from 'node:test';
import assert from 'node:assert/strict';
import { webcrypto } from 'node:crypto';

globalThis.crypto ??= webcrypto;

const { BrowserRuntimeConnection } = await import('../src/emulator/browserRuntimeConnection.ts');

class FakeWebSocket {
  static instances = [];
  readyState = 0;
  binaryType = 'blob';
  sent = [];
  listeners = new Map();

  constructor(url, protocols) {
    this.url = url;
    this.protocols = protocols;
    FakeWebSocket.instances.push(this);
  }

  addEventListener(type, callback) {
    const listeners = this.listeners.get(type) ?? [];
    listeners.push(callback);
    this.listeners.set(type, listeners);
  }

  emit(type, event = {}) {
    for (const callback of this.listeners.get(type) ?? []) callback(event);
  }

  open() {
    this.readyState = 1;
    this.emit('open');
  }

  receive(data) {
    this.emit('message', { data });
  }

  send(data) {
    this.sent.push(data);
  }

  close() {
    this.readyState = 3;
    this.emit('close');
  }
}

function flush() {
  return new Promise((resolve) => setImmediate(resolve));
}

function setup() {
  FakeWebSocket.instances = [];
  const calls = [];
  const api = async (path, init = {}) => {
    calls.push([path, init.method ?? 'GET']);
    if (init.method === 'POST') {
      return {
        session: { session_id: 'session-1' },
        runtime_ticket: 'a'.repeat(64),
        runtime_websocket_path: '/api/emulator/sessions/session-1/runtime',
      };
    }
    return undefined;
  };
  const emulator = {
    isPaused: false,
    isDestroyed: false,
    currentFrameNumber: 0,
    pause() {
      this.isPaused = true;
    },
    resume() {
      this.isPaused = false;
    },
    setActionPressed(action, pressed) {
      calls.push(['input', action, pressed]);
    },
    advanceFrames(frames) {
      this.currentFrameNumber += frames;
      return frames;
    },
    async captureScreenshot() {
      return new Blob(['png'], { type: 'image/png' });
    },
  };
  const states = [];
  const errors = [];
  const connection = new BrowserRuntimeConnection({
    session: emulator,
    systemId: 'gameboy',
    actions: new Set(['A', 'B']),
    request: api,
    webSocketFactory: (url, protocols) => new FakeWebSocket(url, protocols),
    origin: 'https://portalbyte.example',
    onStateChange: (state) => states.push(state),
    onError: (error) => errors.push(error),
  });
  return { connection, calls, emulator, states, errors };
}

test('creates an authenticated browser runtime socket and announces readiness', async () => {
  const ctx = setup();
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  assert.ok(socket);
  assert.equal(socket.url, 'wss://portalbyte.example/api/emulator/sessions/session-1/runtime');
  assert.deepEqual(socket.protocols, [
    'portalbyte.runtime.v1',
    `portalbyte.ticket.${'a'.repeat(64)}`,
  ]);

  socket.open();
  await connecting;
  const ready = JSON.parse(socket.sent[0]);
  assert.equal(ready.event.kind, 'runtime.ready');
  assert.equal(ready.sequence, 1);
  assert.deepEqual(ctx.states, ['connecting', 'connected']);
  assert.equal(ctx.connection.currentSessionId, 'session-1');
  await ctx.connection.close();
  assert.equal(ctx.connection.currentSessionId, null);
});

test('applies leased controller commands and releases agent input on revocation', async () => {
  const ctx = setup();
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  socket.open();
  await connecting;

  socket.receive(
    JSON.stringify({
      message_type: 'control.lease',
      session_id: 'session-1',
      lease: {
        lease_id: 'lease-1',
        session_id: 'session-1',
        controller_type: 'agent',
        controller_id: 'agent-1',
        expires_at: new Date(Date.now() + 30_000).toISOString(),
      },
    }),
  );
  await flush();

  socket.receive(
    JSON.stringify({
      protocol_version: '1.0',
      message_type: 'command',
      command_id: crypto.randomUUID(),
      session_id: 'session-1',
      sequence: 1,
      sent_at: new Date().toISOString(),
      command: { kind: 'input', action_id: 'A', pressed: true },
    }),
  );
  await flush();
  assert.ok(ctx.calls.some((call) => call[0] === 'input' && call[1] === 'A' && call[2] === true));

  socket.receive(
    JSON.stringify({
      message_type: 'control.revoked',
      session_id: 'session-1',
      lease_id: 'lease-1',
    }),
  );
  await flush();
  assert.ok(ctx.calls.some((call) => call[0] === 'input' && call[1] === 'A' && call[2] === false));
  assert.ok(
    socket.sent.some(
      (item) => typeof item === 'string' && JSON.parse(item).event?.kind === 'input.applied',
    ),
  );
});

test('sends screenshot bytes before the matching screenshot metadata event', async () => {
  const ctx = setup();
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  socket.open();
  await connecting;

  socket.receive(
    JSON.stringify({
      message_type: 'control.lease',
      session_id: 'session-1',
      lease: {
        lease_id: 'lease-1',
        session_id: 'session-1',
        controller_type: 'agent',
        controller_id: 'agent-1',
        expires_at: new Date(Date.now() + 30_000).toISOString(),
      },
    }),
  );
  await flush();
  socket.receive(
    JSON.stringify({
      protocol_version: '1.0',
      message_type: 'command',
      command_id: crypto.randomUUID(),
      session_id: 'session-1',
      sequence: 1,
      sent_at: new Date().toISOString(),
      command: { kind: 'request_screenshot' },
    }),
  );
  await flush();

  const binaryIndex = socket.sent.findIndex((item) => item instanceof Blob);
  const metadataIndex = socket.sent.findIndex(
    (item) => typeof item === 'string' && JSON.parse(item).event?.kind === 'screenshot.ready',
  );
  assert.ok(binaryIndex >= 0);
  assert.ok(metadataIndex > binaryIndex);
});

test('closes the socket and deletes the server session when access is disabled', async () => {
  const ctx = setup();
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  socket.open();
  await connecting;

  await ctx.connection.close();
  assert.equal(socket.readyState, 3);
  assert.ok(
    ctx.calls.some((call) => call[0] === 'emulator/sessions/session-1' && call[1] === 'DELETE'),
  );
  assert.deepEqual(ctx.states.at(-1), 'disconnected');
});

function leaseMessage(overrides = {}) {
  return JSON.stringify({
    message_type: 'control.lease',
    session_id: 'session-1',
    lease: {
      lease_id: 'lease-1',
      session_id: 'session-1',
      controller_type: 'agent',
      controller_id: 'mcp-client:client-1',
      expires_at: new Date(Date.now() + 30_000).toISOString(),
      ...overrides,
    },
  });
}

test('reports the active agent lease and its end to the player', async () => {
  const ctx = setup();
  const leases = [];
  ctx.connection.options.onLeaseChange = (lease) => leases.push(lease?.lease_id ?? null);
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  socket.open();
  await connecting;

  socket.receive(leaseMessage());
  await flush();
  assert.equal(ctx.connection.activeLease?.controller_id, 'mcp-client:client-1');
  assert.deepEqual(leases, ['lease-1']);

  // A renewal of the same lease must not re-notify the UI.
  socket.receive(leaseMessage());
  await flush();
  assert.deepEqual(leases, ['lease-1']);

  socket.receive(
    JSON.stringify({
      message_type: 'control.revoked',
      session_id: 'session-1',
      lease_id: 'lease-1',
    }),
  );
  await flush();
  assert.equal(ctx.connection.activeLease, null);
  assert.deepEqual(leases, ['lease-1', null]);
});

test('lets the owner revoke the agent lease through the API and releases held input', async () => {
  const ctx = setup();
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  socket.open();
  await connecting;
  socket.receive(leaseMessage());
  await flush();
  socket.receive(
    JSON.stringify({
      protocol_version: '1.0',
      message_type: 'command',
      command_id: crypto.randomUUID(),
      session_id: 'session-1',
      sequence: 1,
      sent_at: new Date().toISOString(),
      command: { kind: 'input', action_id: 'A', pressed: true },
    }),
  );
  await flush();

  await ctx.connection.revokeLease();

  assert.ok(
    ctx.calls.some(
      (call) => call[0] === 'emulator/sessions/session-1/control-lease' && call[1] === 'DELETE',
    ),
  );
  assert.equal(ctx.connection.activeLease, null);
  assert.ok(ctx.calls.some((call) => call[0] === 'input' && call[1] === 'A' && call[2] === false));
});

test('forgets an expired lease without waiting for a server message', async () => {
  const ctx = setup();
  const leases = [];
  ctx.connection.options.onLeaseChange = (lease) => leases.push(lease?.lease_id ?? null);
  const connecting = ctx.connection.connect();
  await flush();
  const socket = FakeWebSocket.instances[0];
  socket.open();
  await connecting;

  socket.receive(leaseMessage({ expires_at: new Date(Date.now() + 40).toISOString() }));
  await flush();
  assert.deepEqual(leases, ['lease-1']);
  await new Promise((resolve) => setTimeout(resolve, 120));
  assert.equal(ctx.connection.activeLease, null);
  assert.deepEqual(leases, ['lease-1', null]);
  await ctx.connection.close();
});

test('refuses to revoke when the runtime is not connected', async () => {
  const ctx = setup();
  await assert.rejects(() => ctx.connection.revokeLease(), /not connected/);
});
