/** Shared, immutable gameplay snapshots consumed by presentation systems. */
export interface Point {
  x: number;
  y: number;
}

export type WorldState = 'dormant' | 'awake';

export type EntityType =
  | 'solid'
  | 'corrupted'
  | 'spikes'
  | 'discovery'
  | 'exit'
  | 'checkpoint';

export interface EntitySnapshot {
  id: string;
  type: EntityType;
  assetId: string;
  activeIn: WorldState | 'both';
  x: number;
  y: number;
  width: number;
  height: number;
  collected?: boolean;
}

export type GameEventType =
  | 'player-died'
  | 'level-completed'
  | 'discovery-found'
  | 'checkpoint-reached'
  | 'world-switch-succeeded'
  | 'world-switch-rejected';

export interface GameEvent {
  seq: number;
  type: GameEventType;
  entityId?: string;
}

export interface GameSnapshot {
  tick: number;
  worldState: WorldState;
  camera: {
    previous: Point;
    current: Point;
  };
  player: {
    previous: Point;
    current: Point;
    width: number;
    height: number;
    facing: 'left' | 'right';
    animation: string;
  };
  entities: EntitySnapshot[];
}
