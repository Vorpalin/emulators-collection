import type { ControlLease, CommandEnvelope, EventEnvelope, EmulatorEvent } from './protocol.ts';
import { PROTOCOL_VERSION } from './protocol.ts';
import type { EmulatorSession } from './session';

const MAX_ADVANCE_FRAMES = 300;
const MAX_RECENT_COMMANDS = 256;

export interface BrowserRuntimeBridgeOptions {
  sessionId: string;
  session: Pick<
    EmulatorSession,
    | 'isDestroyed'
    | 'isPaused'
    | 'currentFrameNumber'
    | 'pause'
    | 'resume'
    | 'setActionPressed'
    | 'advanceFrames'
    | 'captureScreenshot'
  >;
  actions: ReadonlySet<string>;
  getControlLease: () => ControlLease | null;
  emit: (event: EventEnvelope) => void;
  /** Screenshot bytes travel out-of-band; only metadata is sent in the event envelope. */
  onScreenshot: (requestId: string, image: Blob) => void | Promise<void>;
  /** Sequence already used by runtime.ready or other bootstrap events. */
  initialEventSequence?: number;
}

/**
 * Executes protocol v1 commands against the already-running browser EmulatorSession.
 *
 * Authentication and lease issuance remain server responsibilities. The bridge only
 * accepts commands while the caller supplies a current, unexpired agent lease.
 */
export class BrowserRuntimeBridge {
  private lastSequence = 0;
  private eventSequence = 0;
  private commandQueue: Promise<void> = Promise.resolve();
  private readonly heldActions = new Set<string>();
  private readonly recentCommands = new Map<string, EventEnvelope[]>();
  private readonly options: BrowserRuntimeBridgeOptions;

  constructor(options: BrowserRuntimeBridgeOptions) {
    this.options = options;
    this.eventSequence = options.initialEventSequence ?? 0;
  }

  handleCommand(envelope: CommandEnvelope): Promise<readonly EventEnvelope[]> {
    const result = this.commandQueue.then(() => this.executeCommand(envelope));
    this.commandQueue = result.then(
      () => undefined,
      () => undefined,
    );
    return result;
  }

  /** Releases every action pressed by the agent. Call when a lease is revoked or expires. */
  revokeControl(): void {
    this.releaseAgentInputs();
  }

  private releaseAgentInputs(): void {
    for (const actionId of this.heldActions) {
      this.options.session.setActionPressed(actionId, false);
    }
    this.heldActions.clear();
  }

  private async executeCommand(envelope: CommandEnvelope): Promise<readonly EventEnvelope[]> {
    const cached = this.recentCommands.get(envelope.command_id);
    if (cached) return cached;

    const reject = (code: string, message: string): readonly EventEnvelope[] =>
      this.remember(envelope.command_id, [
        this.event({
          kind: 'command.rejected',
          command_id: envelope.command_id,
          code,
          message,
        }),
      ]);

    if (envelope.protocol_version !== PROTOCOL_VERSION || envelope.message_type !== 'command') {
      return reject('unsupported_protocol', 'Unsupported command protocol.');
    }
    if (envelope.session_id !== this.options.sessionId) {
      return reject('wrong_session', 'The command targets another browser session.');
    }
    if (!Number.isSafeInteger(envelope.sequence) || envelope.sequence !== this.lastSequence + 1) {
      return reject('invalid_sequence', 'Command sequence must increase by exactly one.');
    }

    const lease = this.options.getControlLease();
    if (
      !lease ||
      lease.session_id !== this.options.sessionId ||
      lease.controller_type !== 'agent' ||
      !Number.isFinite(Date.parse(lease.expires_at)) ||
      Date.parse(lease.expires_at) <= Date.now()
    ) {
      this.releaseAgentInputs();
      return reject(
        'control_lease_required',
        'A valid, unexpired agent control lease is required.',
      );
    }

    if (this.options.session.isDestroyed) {
      return reject('runtime_unavailable', 'The browser emulator session is no longer available.');
    }

    this.lastSequence = envelope.sequence;

    if (
      envelope.command.kind === 'input' &&
      !this.options.actions.has(envelope.command.action_id)
    ) {
      return reject('unknown_action', 'The action is not supported by the active emulator system.');
    }
    if (
      envelope.command.kind === 'advance_frames' &&
      (!Number.isInteger(envelope.command.frames) ||
        envelope.command.frames < 1 ||
        envelope.command.frames > MAX_ADVANCE_FRAMES)
    ) {
      return reject(
        'invalid_frame_count',
        `Frame count must be between 1 and ${MAX_ADVANCE_FRAMES}.`,
      );
    }
    if (
      envelope.command.kind === 'input' &&
      envelope.command.pressed &&
      this.options.session.isPaused
    ) {
      return reject('session_paused', 'Resume the emulator before pressing an action.');
    }

    const events: EventEnvelope[] = [
      this.event({ kind: 'command.accepted', command_id: envelope.command_id }),
    ];

    try {
      switch (envelope.command.kind) {
        case 'input': {
          this.options.session.setActionPressed(
            envelope.command.action_id,
            envelope.command.pressed,
          );
          if (envelope.command.pressed) this.heldActions.add(envelope.command.action_id);
          else this.heldActions.delete(envelope.command.action_id);
          events.push(
            this.event({
              kind: 'input.applied',
              action_id: envelope.command.action_id,
              pressed: envelope.command.pressed,
            }),
          );
          break;
        }
        case 'set_paused':
          if (envelope.command.paused) {
            this.releaseAgentInputs();
            this.options.session.pause();
          } else this.options.session.resume();
          events.push(
            this.event({
              kind: 'session.status',
              status: envelope.command.paused ? 'paused' : 'running',
            }),
          );
          break;
        case 'advance_frames': {
          const frames = envelope.command.frames;
          const advanced = this.options.session.advanceFrames(frames);
          events.push(
            this.event({
              kind: 'frames.advanced',
              frames: advanced,
              frame_number: this.options.session.currentFrameNumber,
            }),
          );
          break;
        }
        case 'request_screenshot': {
          const image = await this.options.session.captureScreenshot();
          const currentLease = this.options.getControlLease();
          if (
            !currentLease ||
            currentLease.lease_id !== lease.lease_id ||
            Date.parse(currentLease.expires_at) <= Date.now()
          ) {
            this.releaseAgentInputs();
            throw new Error('The agent control lease expired while capturing the screenshot.');
          }
          await this.options.onScreenshot(envelope.command_id, image);
          events.push(
            this.event({
              kind: 'screenshot.ready',
              request_id: envelope.command_id,
              frame_number: this.options.session.currentFrameNumber,
              content_type: 'image/png',
            }),
          );
          break;
        }
        default: {
          const exhaustive: never = envelope.command;
          throw new Error(`Unsupported command: ${String(exhaustive)}`);
        }
      }
    } catch (error) {
      events.push(
        this.event({
          kind: 'runtime.error',
          code: 'runtime_command_failed',
          message: error instanceof Error ? error.message : 'The runtime command failed.',
          retryable: false,
        }),
      );
      return this.remember(envelope.command_id, events);
    }

    return this.remember(envelope.command_id, events);
  }

  private event(event: EmulatorEvent): EventEnvelope {
    const envelope: EventEnvelope = {
      protocol_version: PROTOCOL_VERSION,
      message_type: 'event',
      event_id: crypto.randomUUID(),
      session_id: this.options.sessionId,
      sequence: ++this.eventSequence,
      occurred_at: new Date().toISOString(),
      event,
    };
    return envelope;
  }

  private remember(commandId: string, events: EventEnvelope[]): readonly EventEnvelope[] {
    for (const event of events) this.options.emit(event);
    this.recentCommands.set(commandId, events);
    if (this.recentCommands.size > MAX_RECENT_COMMANDS) {
      const oldest = this.recentCommands.keys().next().value;
      if (oldest) this.recentCommands.delete(oldest);
    }
    return events;
  }
}
