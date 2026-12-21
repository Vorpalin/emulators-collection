import { apiRequest } from '../lib/api.ts';
import type { ControlLease, CommandEnvelope, EventEnvelope } from './protocol.ts';
import { PROTOCOL_VERSION } from './protocol.ts';
import { BrowserRuntimeBridge } from './browserRuntime.ts';
import type { EmulatorSession } from './session.ts';

interface CreatedBrowserSession {
  session: { session_id: string };
  runtime_ticket: string;
  runtime_websocket_path: string;
}

interface BrowserRuntimeConnectionOptions {
  session: EmulatorSession;
  systemId: string;
  actions: ReadonlySet<string>;
  onStateChange?: (state: 'connecting' | 'connected' | 'disconnected') => void;
  /** Called with the active agent lease, or null when control ends (revoked, expired, closed). */
  onLeaseChange?: (lease: ControlLease | null) => void;
  onError?: (error: Error) => void;
  request?: typeof apiRequest;
  webSocketFactory?: (url: string, protocols: string[]) => WebSocket;
  origin?: string;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/**
 * Opt-in transport between the authenticated PortalByte session API and the
 * local browser emulator. The ROM and emulator state never leave this tab.
 */
export class BrowserRuntimeConnection {
  private socket: WebSocket | null = null;
  private sessionId: string | null = null;
  private lease: ControlLease | null = null;
  private leaseExpiryTimer: ReturnType<typeof setTimeout> | null = null;
  private bridge: BrowserRuntimeBridge | null = null;
  private closed = false;
  private readonly request: typeof apiRequest;
  private readonly createSocket: (url: string, protocols: string[]) => WebSocket;
  private readonly origin: string;
  private readonly options: BrowserRuntimeConnectionOptions;

  constructor(options: BrowserRuntimeConnectionOptions) {
    this.options = options;
    this.request = options.request ?? apiRequest;
    this.createSocket =
      options.webSocketFactory ?? ((url, protocols) => new WebSocket(url, protocols));
    this.origin = options.origin ?? window.location.origin;
  }

  async connect(): Promise<void> {
    if (this.socket || this.sessionId) throw new Error('Runtime connection already started.');
    this.closed = false;
    this.options.onStateChange?.('connecting');

    const created = await this.request<CreatedBrowserSession>('emulator/sessions', {
      method: 'POST',
      body: JSON.stringify({ system_id: this.options.systemId }),
    });
    this.sessionId = created.session.session_id;
    if (this.closed) {
      await this.request<void>(`emulator/sessions/${this.sessionId}`, { method: 'DELETE' });
      this.sessionId = null;
      throw new Error('Runtime connection was cancelled.');
    }

    const socketUrl = new URL(created.runtime_websocket_path, this.origin);
    socketUrl.protocol = socketUrl.protocol === 'https:' ? 'wss:' : 'ws:';
    let socket: WebSocket;
    try {
      socket = this.createSocket(socketUrl.toString(), [
        'portalbyte.runtime.v1',
        `portalbyte.ticket.${created.runtime_ticket}`,
      ]);
    } catch (error) {
      await this.close();
      throw error;
    }
    this.socket = socket;
    socket.binaryType = 'arraybuffer';

    this.bridge = new BrowserRuntimeBridge({
      sessionId: created.session.session_id,
      session: this.options.session,
      actions: this.options.actions,
      getControlLease: () => this.lease,
      initialEventSequence: 1,
      emit: (event) => this.sendJson(event),
      onScreenshot: (_requestId, image) => {
        if (image.size > 4 * 1024 * 1024) {
          throw new Error('Screenshot exceeds the 4 MiB transport limit.');
        }
        if (socket.readyState !== 1) {
          throw new Error('Runtime connection is not open.');
        }
        socket.send(image);
      },
    });

    await new Promise<void>((resolve, reject) => {
      let settled = false;
      const fail = (error: Error) => {
        if (settled) return;
        settled = true;
        reject(error);
      };

      socket.addEventListener(
        'open',
        () => {
          if (this.closed) {
            socket.close(1000, 'Runtime connection cancelled');
            fail(new Error('Runtime connection was cancelled.'));
            return;
          }
          this.sendJson({
            protocol_version: PROTOCOL_VERSION,
            message_type: 'event',
            event_id: crypto.randomUUID(),
            session_id: created.session.session_id,
            sequence: 1,
            occurred_at: new Date().toISOString(),
            event: { kind: 'runtime.ready', runtime: 'browser' },
          } satisfies EventEnvelope);
          settled = true;
          this.options.onStateChange?.('connected');
          resolve();
        },
        { once: true },
      );

      socket.addEventListener('error', () => {
        const error = new Error('Could not connect the browser runtime to PortalByte.');
        fail(error);
        this.options.onError?.(error);
        this.options.onStateChange?.('disconnected');
      });

      socket.addEventListener(
        'close',
        () => {
          this.setLease(null);
          this.bridge?.revokeControl();
          this.options.onStateChange?.('disconnected');
          fail(new Error('The browser runtime connection closed before it was ready.'));
          if (!this.closed) void this.close();
        },
        { once: true },
      );

      socket.addEventListener('message', (event) => {
        void this.handleMessage(event.data).catch((error: unknown) => {
          this.options.onError?.(
            error instanceof Error ? error : new Error('Invalid runtime control message.'),
          );
        });
      });
    }).catch(async (error: unknown) => {
      await this.close();
      throw error;
    });
  }

  async close(): Promise<void> {
    if (this.closed) return;
    this.closed = true;
    this.setLease(null);
    this.bridge?.revokeControl();
    this.bridge = null;

    const socket = this.socket;
    this.socket = null;
    if (socket && socket.readyState < 2) {
      socket.close(1000, 'User disabled remote control');
    }

    const sessionId = this.sessionId;
    this.sessionId = null;
    if (sessionId) {
      try {
        await this.request<void>(`emulator/sessions/${sessionId}`, { method: 'DELETE' });
      } catch (error) {
        this.options.onError?.(
          error instanceof Error ? error : new Error('Could not close the PortalByte session.'),
        );
      }
    }
    this.options.onStateChange?.('disconnected');
  }

  /** ID the owner gives to an MCP client so it can attach to this browser session. */
  get currentSessionId(): string | null {
    return this.sessionId;
  }

  /** The lease an agent currently holds on this session, if any. */
  get activeLease(): ControlLease | null {
    return this.lease;
  }

  /**
   * Owner-initiated revocation: the server releases the lease, tells the runtime to drop
   * any input the agent is holding, and the agent's next command is refused.
   */
  async revokeLease(): Promise<void> {
    const sessionId = this.sessionId;
    if (!sessionId) throw new Error('The browser runtime is not connected.');
    await this.request<void>(`emulator/sessions/${sessionId}/control-lease`, {
      method: 'DELETE',
    });
    this.bridge?.revokeControl();
    this.setLease(null);
  }

  private setLease(lease: ControlLease | null): void {
    if (this.leaseExpiryTimer) {
      clearTimeout(this.leaseExpiryTimer);
      this.leaseExpiryTimer = null;
    }
    const previous = this.lease;
    this.lease = lease;
    if (lease) {
      // The agent renews while it is in control; if renewals stop, the lease simply lapses.
      const remaining = Math.max(0, Date.parse(lease.expires_at) - Date.now());
      this.leaseExpiryTimer = setTimeout(() => {
        if (this.lease?.lease_id === lease.lease_id) this.setLease(null);
      }, remaining);
    }
    if (previous?.lease_id !== lease?.lease_id) this.options.onLeaseChange?.(lease);
  }

  private sendJson(message: unknown): void {
    const socket = this.socket;
    if (!socket || socket.readyState !== 1) return;
    socket.send(JSON.stringify(message));
  }

  private async handleMessage(data: unknown): Promise<void> {
    if (typeof data !== 'string') return;
    let message: unknown;
    try {
      message = JSON.parse(data);
    } catch {
      throw new Error('PortalByte sent an invalid runtime message.');
    }
    if (!isRecord(message) || message.session_id !== this.sessionId) {
      throw new Error('PortalByte sent a message for another runtime session.');
    }

    if (message.message_type === 'control.lease') {
      if (!isRecord(message.lease)) throw new Error('PortalByte sent an invalid control lease.');
      const lease = message.lease as unknown as ControlLease;
      if (
        lease.session_id !== this.sessionId ||
        lease.controller_type !== 'agent' ||
        typeof lease.lease_id !== 'string' ||
        !Number.isFinite(Date.parse(lease.expires_at)) ||
        Date.parse(lease.expires_at) <= Date.now()
      )
        throw new Error('PortalByte sent an invalid or expired control lease.');
      this.setLease(lease);
      return;
    }

    if (message.message_type === 'control.revoked') {
      this.setLease(null);
      this.bridge?.revokeControl();
      return;
    }

    if (message.message_type === 'command') {
      await this.bridge?.handleCommand(message as unknown as CommandEnvelope);
    }
  }
}
