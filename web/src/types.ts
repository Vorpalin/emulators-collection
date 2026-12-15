import type { SystemId } from './emulator/systems';

export interface Game {
  id: string;
  owner_id: string;
  title: string;
  system: SystemId;
  size_bytes: number | null;
  created_at: string;
}

export type KeyBinding = string | string[];

export interface Settings {
  key_bindings: Partial<Record<SystemId, Record<string, KeyBinding>>>;
  crt_filter: boolean;
  volume: number;
}
