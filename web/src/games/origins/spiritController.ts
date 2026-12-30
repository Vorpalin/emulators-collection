import type { EntitySnapshot, GameEvent, GameSnapshot, Point } from './types.ts';
import type { SpiritPose } from './spirit.ts';

export type SpiritExpression = 'happy' | 'curious' | 'mischievous' | 'sad' | 'sleepy' | 'focused';
export type SpiritIntensity = 'discreet' | 'normal' | 'expressive';
export type SpiritDemand = 'calm' | 'focused' | 'critical';
export type SpiritGazeKind = 'player' | 'discovery' | 'portal' | 'checkpoint' | 'environment';

export interface SpiritGaze {
  x: number;
  y: number;
  targetId: string | null;
  kind: SpiritGazeKind | null;
}

export interface SpiritPresentation {
  expression: SpiritExpression;
  reaction: GameEvent['type'] | null;
  gaze: SpiritGaze;
  pose: SpiritPose;
}

export interface SpiritPresentationContext {
  nowMs: number;
  hidden?: boolean;
  reducedMotion?: boolean;
  demand?: SpiritDemand;
  viewport?: { x: number; y: number; width: number; height: number };
}

interface Reaction {
  expression: SpiritExpression;
  priority: number;
  durationMs: number;
}

interface ActiveReaction extends Reaction {
  reaction: GameEvent['type'] | null;
  targetId: string | null;
  until: number;
}

interface GazeTarget {
  id: string;
  kind: SpiritGazeKind;
  point: Point;
  score: number;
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

const ZERO_GAZE: SpiritGaze = { x: 0, y: 0, targetId: null, kind: null };
const GAZE_BLEND_MS = 190;
const GAZE_LOCK_MS = 1_800;
const SECONDARY_GLANCE_AFTER_MS = 3_200;
const SECONDARY_GLANCE_DURATION_MS = 700;
const SECONDARY_GLANCE_COOLDOWN_MS = 8_000;

function activeInWorld(entity: EntitySnapshot, world: GameSnapshot['worldState']): boolean {
  return entity.activeIn === 'both' || entity.activeIn === world;
}

function insideViewport(point: Point, viewport: SpiritPresentationContext['viewport']): boolean {
  if (!viewport) return true;
  return (
    point.x >= viewport.x - 8 &&
    point.x <= viewport.x + viewport.width + 8 &&
    point.y >= viewport.y - 8 &&
    point.y <= viewport.y + viewport.height + 8
  );
}

function segmentIntersectsRect(start: Point, end: Point, rect: EntitySnapshot): boolean {
  const dx = end.x - start.x;
  const dy = end.y - start.y;
  let low = 0;
  let high = 1;
  const axes: [number, number, number, number][] = [
    [-dx, start.x - rect.x, 0, 0],
    [dx, rect.x + rect.width - start.x, 0, 0],
    [-dy, start.y - rect.y, 0, 0],
    [dy, rect.y + rect.height - start.y, 0, 0],
  ];
  for (const [p, q] of axes) {
    if (p === 0) {
      if (q < 0) return false;
      continue;
    }
    const ratio = q / p;
    if (p < 0) low = Math.max(low, ratio);
    else high = Math.min(high, ratio);
    if (low > high) return false;
  }
  return high >= 0 && low <= 1;
}

function canSee(
  origin: Point,
  target: Point,
  entities: EntitySnapshot[],
  world: GameSnapshot['worldState'],
  targetId: string,
): boolean {
  return !entities.some((entity) => {
    if (entity.id === targetId || !activeInWorld(entity, world)) return false;
    if (!['solid', 'corrupted', 'spikes'].includes(entity.type)) return false;
    return segmentIntersectsRect(origin, target, entity);
  });
}

function candidateTargets(
  snapshot: GameSnapshot,
  context: SpiritPresentationContext,
  player: Point,
  activeTargetId: string | null,
): GazeTarget[] {
  const candidates: GazeTarget[] = [];
  for (const entity of snapshot.entities) {
    if (!activeInWorld(entity, snapshot.worldState)) continue;
    const point = { x: entity.x + entity.width / 2, y: entity.y + entity.height / 2 };
    if (!insideViewport(point, context.viewport)) continue;

    const dx = point.x - player.x;
    const dy = point.y - player.y;
    const distance = Math.hypot(dx, dy);
    let kind: SpiritGazeKind;
    let range: number;
    let score: number;
    switch (entity.type) {
      case 'discovery':
        if (
          (entity.id !== activeTargetId && (!entity.hintable || entity.collected)) ||
          Math.abs(dx) > 144 ||
          Math.abs(dy) > 72
        )
          continue;
        kind = 'discovery';
        range = 162;
        score = 120;
        break;
      case 'exit':
        if (distance > 184) continue;
        kind = 'portal';
        range = 184;
        score = 82;
        break;
      case 'checkpoint':
        if (distance > 104) continue;
        kind = 'checkpoint';
        range = 104;
        score = 62;
        break;
      case 'spikes':
      case 'corrupted':
        if (distance > 76) continue;
        kind = 'environment';
        range = 76;
        score = 32;
        break;
      default:
        continue;
    }
    if (
      distance > range ||
      !canSee(player, point, snapshot.entities, snapshot.worldState, entity.id)
    )
      continue;
    candidates.push({ id: entity.id, kind, point, score: score - (distance / range) * 18 });
  }
  return candidates.sort((a, b) => b.score - a.score);
}

/**
 * Converts gameplay events and read-only world context into presentation-only
 * mascot expressions and gaze. It never mutates gameplay state.
 */
export function createSpiritController(initialIntensity: SpiritIntensity = 'normal') {
  let intensity = initialIntensity;
  let pending: GameEvent[] = [];
  let active: ActiveReaction | null = null;
  let lastActivityAt = 0;
  let lastPosition: Point | null = null;
  let lastWorld: GameSnapshot['worldState'] | null = null;
  let suspended = false;
  let gaze = { ...ZERO_GAZE };
  let gazeFrom = { ...ZERO_GAZE };
  let gazeTarget = { ...ZERO_GAZE };
  let gazeChangedAt = 0;
  let gazeLockedUntil = 0;
  let playerGlanceDone = false;
  let playerGlanceUntil = 0;
  let primaryGazeTargetId: string | null = null;
  let primaryGazeSince = 0;
  let secondaryGazeTargetId: string | null = null;
  let secondaryGazeUntil = 0;
  let lastSecondaryGazeAt = Number.NEGATIVE_INFINITY;

  function enqueue(event: GameEvent): void {
    if (suspended) return;
    if (!pending.some((item) => item.type === event.type && item.entityId === event.entityId)) {
      pending.push(event);
    }
  }

  function setIntensity(next: SpiritIntensity): void {
    intensity = next;
  }

  function setGazeTarget(next: SpiritGaze, nowMs: number, force = false): void {
    if (
      !force &&
      nowMs < gazeLockedUntil &&
      next.targetId !== gazeTarget.targetId &&
      next.kind !== 'player'
    )
      return;
    if (next.targetId === gazeTarget.targetId && next.kind === gazeTarget.kind) return;
    gazeFrom = { ...gaze };
    gazeTarget = next;
    gazeChangedAt = nowMs;
    gazeLockedUntil = nowMs + GAZE_LOCK_MS;
  }

  function resetGaze(): void {
    gaze = { ...ZERO_GAZE };
    gazeFrom = { ...ZERO_GAZE };
    gazeTarget = { ...ZERO_GAZE };
    gazeChangedAt = 0;
    gazeLockedUntil = 0;
    playerGlanceDone = false;
    playerGlanceUntil = 0;
    primaryGazeTargetId = null;
    primaryGazeSince = 0;
    secondaryGazeTargetId = null;
    secondaryGazeUntil = 0;
    lastSecondaryGazeAt = Number.NEGATIVE_INFINITY;
  }

  function suspend(): void {
    suspended = true;
    pending = [];
    active = null;
    resetGaze();
  }

  function resume(): void {
    suspended = false;
    lastActivityAt = 0;
    lastPosition = null;
    lastWorld = null;
    resetGaze();
  }

  function update(snapshot: GameSnapshot, context: SpiritPresentationContext): SpiritPresentation {
    const { nowMs, hidden = false, reducedMotion = false, demand = 'calm' } = context;
    const position = snapshot.player.current;
    const playerCenter = {
      x: position.x + snapshot.player.width / 2,
      y: position.y + snapshot.player.height / 2,
    };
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
      active = {
        reaction: null,
        targetId: null,
        expression: 'curious',
        priority: 10,
        durationMs: 600,
        until: nowMs + 600,
      };
    }
    if (lastActivityAt === 0 || moved || changedWorld) {
      lastActivityAt = nowMs;
      if (moved || changedWorld) {
        playerGlanceDone = false;
        playerGlanceUntil = 0;
        primaryGazeTargetId = null;
        primaryGazeSince = nowMs;
        secondaryGazeTargetId = null;
        secondaryGazeUntil = 0;
      }
    }
    lastPosition = { ...position };
    lastWorld = snapshot.worldState;

    if (hidden || suspended) {
      pending = [];
      active = null;
      resetGaze();
      return { expression: 'happy', reaction: null, gaze: { ...ZERO_GAZE }, pose: 'neutral' };
    }

    for (const event of pending) {
      const reaction = REACTIONS[event.type];
      if (!reaction) continue;
      if (active && active.until > nowMs && reaction.priority < active.priority) continue;
      active = {
        ...reaction,
        reaction: event.type,
        targetId: event.entityId ?? null,
        until: nowMs + reaction.durationMs * DURATION_SCALE[intensity],
      };
      lastActivityAt = nowMs;
    }
    pending = [];

    const activeReaction = active && active.until > nowMs ? active : null;
    if (!activeReaction) active = null;

    const idleFor = Math.max(0, nowMs - lastActivityAt);
    const candidates = candidateTargets(
      snapshot,
      context,
      playerCenter,
      activeReaction?.targetId ?? null,
    );
    const activeTarget = activeReaction?.targetId
      ? candidates.find((candidate) => candidate.id === activeReaction.targetId)
      : undefined;
    const chosen = activeTarget ?? candidates[0];
    let gazeChoice = chosen;
    let forceGazeChoice = Boolean(activeTarget);
    const targetInvalid = Boolean(
      gazeTarget.targetId && !candidates.some((candidate) => candidate.id === gazeTarget.targetId),
    );

    if (chosen) {
      if (chosen.id !== primaryGazeTargetId) {
        primaryGazeTargetId = chosen.id;
        primaryGazeSince = nowMs;
        secondaryGazeTargetId = null;
        secondaryGazeUntil = 0;
      }
      if (activeTarget) {
        secondaryGazeTargetId = null;
        secondaryGazeUntil = 0;
      } else if (secondaryGazeTargetId) {
        const secondary = candidates.find((candidate) => candidate.id === secondaryGazeTargetId);
        if (secondary && nowMs < secondaryGazeUntil) {
          gazeChoice = secondary;
          forceGazeChoice = true;
        } else {
          secondaryGazeTargetId = null;
          secondaryGazeUntil = 0;
          forceGazeChoice = true;
        }
      } else if (
        candidates.length > 1 &&
        nowMs - primaryGazeSince >= SECONDARY_GLANCE_AFTER_MS &&
        nowMs - lastSecondaryGazeAt >= SECONDARY_GLANCE_COOLDOWN_MS
      ) {
        const secondary = candidates.find((candidate) => candidate.id !== chosen.id);
        if (secondary) {
          secondaryGazeTargetId = secondary.id;
          secondaryGazeUntil = nowMs + SECONDARY_GLANCE_DURATION_MS;
          lastSecondaryGazeAt = nowMs;
          gazeChoice = secondary;
          forceGazeChoice = true;
        }
      }
    } else {
      primaryGazeTargetId = null;
      primaryGazeSince = nowMs;
      secondaryGazeTargetId = null;
      secondaryGazeUntil = 0;
    }

    if (activeReaction) playerGlanceUntil = 0;

    if (activeReaction?.reaction === 'player-died' || demand !== 'calm' || reducedMotion) {
      setGazeTarget({ ...ZERO_GAZE }, nowMs, true);
    } else if (nowMs < playerGlanceUntil) {
      setGazeTarget({ x: 0, y: -1, targetId: null, kind: 'player' }, nowMs, true);
    } else if (idleFor >= 30_000 && !playerGlanceDone) {
      // One short direct glance per inactivity period, even when a nearby
      // environmental target would otherwise keep the eyes occupied.
      playerGlanceDone = true;
      playerGlanceUntil = nowMs + 900;
      primaryGazeSince = nowMs;
      lastSecondaryGazeAt = nowMs;
      secondaryGazeTargetId = null;
      secondaryGazeUntil = 0;
      setGazeTarget({ x: 0, y: -1, targetId: null, kind: 'player' }, nowMs, true);
    } else if (gazeChoice) {
      setGazeTarget(
        {
          x: Math.sign(gazeChoice.point.x - playerCenter.x),
          y: Math.sign(gazeChoice.point.y - playerCenter.y),
          targetId: gazeChoice.id,
          kind: gazeChoice.kind,
        },
        nowMs,
        forceGazeChoice || targetInvalid,
      );
    } else {
      setGazeTarget({ ...ZERO_GAZE }, nowMs, targetInvalid);
    }

    if (reducedMotion) {
      gaze = { ...ZERO_GAZE };
    } else {
      const elapsed = Math.max(0, nowMs - gazeChangedAt);
      const linear = Math.min(1, elapsed / GAZE_BLEND_MS);
      const blend = linear * linear * (3 - 2 * linear);
      gaze = {
        ...gazeTarget,
        x: gazeFrom.x + (gazeTarget.x - gazeFrom.x) * blend,
        y: gazeFrom.y + (gazeTarget.y - gazeFrom.y) * blend,
      };
    }

    let expression: SpiritExpression = 'happy';
    if (activeReaction) {
      expression = activeReaction.expression;
    } else if (demand !== 'calm' || reducedMotion) {
      expression = 'happy';
    } else if (idleFor >= 15_000) {
      expression = 'focused';
    } else if (idleFor >= 5_000) {
      expression = 'curious';
    }

    let pose: SpiritPose = 'neutral';
    if (
      activeReaction?.reaction === 'level-completed' ||
      activeReaction?.reaction === 'checkpoint-reached'
    ) {
      pose = 'celebrating';
    } else if (
      !activeReaction &&
      ['run', 'jump', 'fall'].includes(snapshot.player.animation)
    ) {
      pose = 'exploring';
    } else if (!activeReaction && idleFor >= 15_000) {
      pose = 'resting';
    }

    return {
      expression,
      reaction: activeReaction?.reaction ?? null,
      gaze: { ...gaze },
      pose,
    };
  }

  return { enqueue, update, setIntensity, suspend, resume };
}
