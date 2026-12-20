/**
 * Runtime-neutral PortalByte emulator control protocol.
 *
 * Keep these wire types aligned with protocol/schema.json. This module contains
 * types only; transport, authorization and runtime execution are separate layers.
 */

export const PROTOCOL_VERSION = '1.0' as const;

export type RuntimeKind = 'browser' | 'remote';

export type SessionStatus =
  | 'created'
  | 'waiting_for_runtime'
  | 'ready'
  | 'running'
  | 'paused'
  | 'stopping'
  | 'stopped'
  | 'failed'
  | 'expired';

export interface InputCommand {
  kind: 'input';
  action_id: string;
  pressed: boolean;
}

export interface AdvanceFramesCommand {
  kind: 'advance_frames';
  /** Bounded batch size; runtimes must reject values outside 1..300. */
  frames: number;
}

export interface SetPausedCommand {
  kind: 'set_paused';
  paused: boolean;
}

export interface RequestScreenshotCommand {
  kind: 'request_screenshot';
}

export type EmulatorCommand =
  | InputCommand
  | AdvanceFramesCommand
  | SetPausedCommand
  | RequestScreenshotCommand;

export interface CommandEnvelope {
  protocol_version: typeof PROTOCOL_VERSION;
  message_type: 'command';
  command_id: string;
  session_id: string;
  /** Monotonically increasing per session and sender. */
  sequence: number;
  sent_at: string;
  command: EmulatorCommand;
}

export type EmulatorEvent =
  | { kind: 'runtime.ready'; runtime: RuntimeKind }
  | { kind: 'session.status'; status: SessionStatus }
  | { kind: 'command.accepted'; command_id: string }
  | { kind: 'command.rejected'; command_id: string; code: string; message: string }
  | { kind: 'input.applied'; action_id: string; pressed: boolean }
  | { kind: 'frames.advanced'; frames: number; frame_number: number }
  | {
      kind: 'screenshot.ready';
      request_id: string;
      frame_number: number;
      content_type: 'image/png' | 'image/jpeg' | 'image/webp';
    }
  | { kind: 'runtime.error'; code: string; message: string; retryable: boolean }
  | { kind: 'session.closed'; reason: string };

export interface EventEnvelope {
  protocol_version: typeof PROTOCOL_VERSION;
  message_type: 'event';
  event_id: string;
  session_id: string;
  sequence: number;
  occurred_at: string;
  event: EmulatorEvent;
}

export interface SessionDescriptor {
  protocol_version: typeof PROTOCOL_VERSION;
  session_id: string;
  runtime: RuntimeKind;
  status: SessionStatus;
  system_id: string;
  frame_rate: number;
  created_at: string;
  updated_at: string;
}

export interface ControlLease {
  lease_id: string;
  session_id: string;
  controller_type: 'user' | 'agent';
  controller_id: string;
  expires_at: string;
}
