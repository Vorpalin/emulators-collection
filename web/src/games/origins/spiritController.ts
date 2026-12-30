import type { GameEvent, GameSnapshot } from './types.ts';

export type SpiritExpression = 'happy' | 'curious' | 'mischievous' | 'sad' | 'sleepy' | 'focused';
export type SpiritIntensity = 'discreet' | 'normal' | 'expressive';
export type SpiritDemand = 'calm' | 'focused' | 'critical';

export interface SpiritPresentation {
  expression: SpiritExpression;
  reaction: GameEvent['type'] | null;
}

export interface SpiritPresentationContext {
  nowMs: number;
  hidden?: boolean;
  reducedMotion?: boolean;
  demand?: SpiritDemand;
}

interface Reaction {
  expression: SpiritExpression;
  priority: number;
  durationMs: number;
}

const REACTIONS: Partial<Record<GameEvent['type'], Reaction>> = {
  'player-died': { expression: 'sad', priority: 100, durationMs: 850 },
  'level-completed': { expression: 'happy', priority: 90, durationMs: 1400 },
  'discovery-found': { expression: 'curious', priority: 70, durationMs: 900 },
  'checkpoint-reached': { expression: 'happy', priority: 50, durationMs: 650 },
  'world-switch-succeeded': { expression: 'curious', priority: 40, durationMs: 450 },
  'world-switch-rejected': { expression: 'focused', priority: 30, durationMs: 350 },
};

const DURATION_SCALE: Record<SpiritIntensity, number> = {
  discreet: 0.7,
  normal: 1,
  expressive: 1.2,
};

/**
 * Converts gameplay events and player inactivity into presentation-only mascot
 * expressions. It never mutates the game snapshot or gameplay state.
 */
export function createSpiritController(initialIntensity: SpiritIntensity = 'normal') {
  let intensity = initialIntensity;
  let pending: GameEvent[] = [];
  let active: { reaction: GameEvent['type'] | null; expression: SpiritExpression; priority: number; until: number } | null = null;
  let lastActivityAt = 0;
  let lastPosition: { x: number; y: number } | null = null;
  let lastWorld: GameSnapshot['worldState'] | null = null;
  let suspended = false;

  function enqueue(event: GameEvent): void {
    if (suspended) return;
    // Events of the same kind for the same target are coalesced within a frame.
    if (!pending.some((item) => item.type === event.type && item.entityId === event.entityId)) {
      pending.push(event);
    }
  }

  function setIntensity(next: SpiritIntensity): void {
    intensity = next;
  }

  function suspend(): void {
    suspended = true;
    pending = [];
    active = null;
  }

  function resume(): void {
    suspended = false;
    lastActivityAt = 0;
    lastPosition = null;
    lastWorld = null;
  }

  function update(
    snapshot: GameSnapshot,
    context: SpiritPresentationContext,
  ): SpiritPresentation {
    const { nowMs, hidden = false, reducedMotion = false, demand = 'calm' } = context;
    const position = snapshot.player.current;
    const moved =
      lastPosition !== null &&
      (Math.abs(position.x - lastPosition.x) > 0.1 || Math.abs(position.y - lastPosition.y) > 0.1);
    const changedWorld = lastWorld !== null && lastWorld !== snapshot.worldState;
    const idleBeforeUpdate = lastActivityAt === 0 ? 0 : nowMs - lastActivityAt;
    if (
      moved &&
      idleBeforeUpdate >= 15_000 &&
      !reducedMotion &&
      !hidden &&
      !suspended &&
      (!active || active.until <= nowMs)
    ) {
      active = { reaction: null, expression: 'curious', priority: 10, until: nowMs + 600 };
    }
    if (lastActivityAt === 0 || moved || changedWorld) lastActivityAt = nowMs;
    lastPosition = { ...position };
    lastWorld = snapshot.worldState;

    if (hidden || suspended) {
      pending = [];
      active = null;
      return { expression: 'happy', reaction: null };
    }

    for (const event of pending) {
      const reaction = REACTIONS[event.type];
      if (!reaction) continue;
      if (active && active.until > nowMs && reaction.priority < active.priority) continue;
      active = {
        reaction: event.type,
        expression: reaction.expression,
        priority: reaction.priority,
        until: nowMs + reaction.durationMs * DURATION_SCALE[intensity],
      };
      lastActivityAt = nowMs;
    }
    pending = [];

    if (active && active.until > nowMs) {
      return { expression: active.expression, reaction: active.reaction };
    }
    active = null;

    // Avoid ambient expressions while the player is negotiating a difficult section.
    if (demand !== 'calm' || reducedMotion) return { expression: 'happy', reaction: null };

    const idleFor = Math.max(0, nowMs - lastActivityAt);
    if (idleFor >= 15_000) return { expression: 'focused', reaction: null };
    if (idleFor >= 5_000) return { expression: 'curious', reaction: null };
    return { expression: 'happy', reaction: null };
  }

  return { enqueue, update, setIntensity, suspend, resume };
}
