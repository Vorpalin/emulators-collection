/** Held actions; the engine detects new presses itself. */
export interface GameInput {
  left: boolean;
  right: boolean;
  jump: boolean;
  switchWorld: boolean;
  restart: boolean;
}

export type WorldState = 'dormant' | 'awake';

export interface Point {
  x: number;
  y: number;
}

export interface EntitySnapshot extends Point {
  id: string;
  type: string;
  assetId: string;
  activeIn: WorldState | 'both';
  width: number;
  height: number;
  collected?: boolean;
  hintable?: boolean;
}

export interface GameSnapshot {
  tick: number;
  worldState: WorldState;
  camera: { previous: Point; current: Point };
  player: {
    previous: Point;
    current: Point;
    width: number;
    height: number;
    facing: 'left' | 'right';
    animation: 'idle' | 'run' | 'jump' | 'fall' | 'land' | 'death';
  };
  entities: EntitySnapshot[];
}

export interface GameEvent {
  seq: number;
  type:
    | 'player-jumped'
    | 'player-landed'
    | 'player-died'
    | 'world-switch-succeeded'
    | 'world-switch-rejected'
    | 'checkpoint-reached'
    | 'discovery-found'
    | 'level-completed';
  entityId?: string;
}
