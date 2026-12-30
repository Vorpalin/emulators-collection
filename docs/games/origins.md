# PortalByte Origins: game specification

This document holds the concrete values and content of the MVP. Architecture, platform targets, saves, and acceptance criteria are defined in [issue #206](https://github.com/Vorpalin/emulators-collection/issues/206).

The Digital Spirit's approved identity and Origins-specific presentation are documented separately in [the Origins Digital Spirit specification](origins/README.md). The PortalByte brand guide and official mascot SVG assets remain authoritative for visual identity.

All numbers are **starting values**, to be tuned through playtesting. Keep this file in sync with the engine configuration.

## 1. Units and dimensions

One world unit (u) is one logical pixel at 320 × 180. The origin is the top-left corner of the level; `x` grows to the right and `y` grows downward.

| Element | Value |
| --- | --- |
| Tile | 16 × 16 u |
| Visible area | 20 × 11.25 tiles |
| Level size | 320 × 24 tiles (5120 × 384 u) |
| Player hitbox | 10 × 14 u |
| Player sprite frame | 24 × 24 px, feet aligned with the hitbox bottom |
| Camera dead zone | 48 × 32 u, centered |
| Camera smoothing | Exponential, about 90% of the distance in 200 ms |

## 2. Physics

The simulation runs at a fixed 60 Hz.

| Parameter | Value |
| --- | --- |
| Maximum run speed | 96 u/s |
| Ground acceleration | 720 u/s² |
| Ground deceleration | 960 u/s² |
| Air acceleration | 540 u/s² |
| Air deceleration | 360 u/s² |
| Gravity | 900 u/s² |
| Jump initial velocity | 270 u/s (about 2.4 tiles high) |
| Jump release | Upward speed is clamped to 170 u/s (about 1 tile minimum) |
| Maximum fall speed | 300 u/s |
| Coyote time | 6 ticks (100 ms) |
| Jump buffer | 6 ticks (100 ms) |

Level design limits derived from these values:

- Mandatory gaps are at most 3 tiles wide.
- Mandatory ledges are at most 2 tiles high.
- A mid-air switch leaves at least 250 ms of reaction time.

### Tick order

1. Read the input and detect new presses.
2. Apply restart, then the world switch (overlap check first).
3. Update horizontal velocity, jump, and gravity.
4. Move and resolve on the X axis, then on the Y axis.
5. Resolve hazards, checkpoints, discoveries, and the exit.
6. Update the camera and animation state, then queue events.

## 3. World states and objects

`dormant` is the initial state. Every collider declares the states in which it is active: `dormant`, `awake`, or `both`.

| Object | Behavior |
| --- | --- |
| Solid platform | Collides on all faces |
| One-way platform | Collides only when descending onto it |
| Static spikes | Kills on contact while active |
| Corrupted block | Solid in one state, hazard in the other |
| Data void | Kills below the bottom of the level |
| Checkpoint | Stores position and world state |
| Memory fragment | Optional collectible, unlocks an archive entry |
| Anomaly | Optional interaction on touch, unlocks an archive entry |
| Exit portal | Completes the level |

The MVP has no enemies, moving platforms, or physics objects.

## 4. Level: "Boot Sector"

| Sequence | Tiles (x) | Teaches | Checkpoints | Discoveries |
| --- | --- | --- | --- | --- |
| 1. Cold start | 0–70 | Run, jump, variable height, one-way platforms | 1 | 1 fragment |
| 2. First signal | 70–145 | World switch at a blocked passage, rejected switch | 1 | 1 fragment, 1 anomaly |
| 3. Phase jump | 145–230 | Switch in mid-air, corrupted blocks | 2 | 2 fragments, 1 anomaly, 1 hidden path |
| 4. Chain | 230–320 | Chained switches up to the portal | 2 | 1 fragment, 1 anomaly, 1 hidden path |

Total: 6 checkpoints, 5 fragments, 3 anomalies, 2 hidden paths. A first playthrough should take 3 to 5 minutes.

- A new mechanic is always introduced where failing is harmless.
- A checkpoint precedes every new difficulty.
- A checkpoint never respawns the player inside a collider or a hazard.

### Completion

There is no numeric score. Completion is the number of discoveries found out of 8. Time is shown on the end screen only. Finding all 8 unlocks a final archive entry and an alternate title screen.

## 5. Narrative

Proposal, to be validated. The Digital Spirit wakes up in a dormant archive of forgotten games. Each discovery restores a piece of its memory. Reaching the portal reboots one sector and reveals that other sectors are still silent.

No text is required to progress. Archive entries are short (60 words maximum) and written in English and French.

## 6. Art direction

PortalByte Origins uses a deliberately hybrid visual language: **artistic ASCII typography and glyph animation for its interface and atmosphere, combined with crisp pixel art for the playable world and the official Digital Spirit mascot**. It is not a generic terminal skin and must not become a conventional neon game UI.

### ASCII identity and interface

- The title lockup places the official Digital Spirit pixel artwork to the left of a monospace wordmark: `PORTALBYTE` in warm ivory, with the smaller, widely tracked `ORIGINS` beneath it.
- On entry, a restrained reconstruction animation reveals the Digital Spirit first, then rebuilds the title glyph by glyph over roughly 1–1.5 seconds before settling.
- Menus are centered and use a consistent monospace grid. The selected option is cyan and prefixed by `›`; unselected options remain muted light grey.
- Glyph transitions are subtle and deliberate. Never use persistent glitching, rapid flicker, or repeated full-title reconstruction.
- Use ASCII and compact glyph compositions for fragments, anomalies, portals, transitions, and Digital Spirit effects. The mascot's effects may combine pixel particles with ASCII glyphs, but must never alter its official silhouette or identity.
- The terminal/CRT treatment stays understated: faint scanlines, restrained grain/phosphor, no screen curvature, no global blur, and no permanent glitch overlay.
- Switching between Dormant and Awake briefly gathers a sparse field of monospace glyphs toward the new world's palette. The trace is deterministic, drawn behind gameplay objects, and settles within the existing short world-switch transition; it must not obscure the player or collision silhouettes.
- Respect reduced-motion preferences by showing the complete, stable title immediately and suppressing decorative glyph animation.

### In-world ASCII signatures

The world renderer layers compact ASCII signatures over selected pixel-art objects:
- Memory fragments: a small star/spark composition.
- Checkpoints: a centered plus/crosshair.
- Portals: a framed opening motif.
- Corrupted blocks: a broken-hash warning motif.

These marks are decorative reinforcement, not interaction prompts or substitutes for the pixel-art silhouettes. They must not obscure collision boundaries, hazards, or nearby platform edges. Their pulse is subtle, uses each world's established accent palette, and is fully suppressed when reduced motion is enabled. Collected fragments do not keep displaying their signature.

### Pixel-art world

Detailed 16-bit-inspired pixel art, crisp edges, nearest-neighbor scaling. Mysterious and contemplative rather than noisy. The ASCII interface language complements the world; it does not replace gameplay sprites, collision readability, or the official mascot artwork.

### Palette

| Role | Hex |
| --- | --- |
| Void black | `#07070F` |
| Deep background | `#12122A` |
| Electric blue | `#2F6BFF` |
| Cyan | `#3FE0FF` |
| Violet | `#8B5CF6` |
| Interactive highlight | `#F4F7FF` |
| Hazard | `#FF4D8D` |
| Mascot cream | `#E9E0CC` |
| Mascot amber | `#F0A44B` |
| Mascot teal | `#4D9B91` |

This neon palette applies to the **game world only**. Menus, dialogs, and the website keep the tokens of [DESIGN_SYSTEM.md](../DESIGN_SYSTEM.md). The Digital Spirit keeps the colors and silhouette of its master artwork.

### World identities

| | Dormant | Awake |
| --- | --- | --- |
| Dominant colors | Deep blue and violet | Cyan and electric blue |
| Platform pattern | Solid stone-like circuit blocks | Lit grid with animated traces |
| Background | Still, sparse particles | Slow data streams |

Inactive platforms are drawn as dashed outlines. Hazards always have a spiked or broken shape, so color is never the only cue.

### Player animations

| Animation | Frames | FPS | Loop |
| --- | --- | --- | --- |
| `idle` | 4 | 6 | yes |
| `run` | 6 | 12 | yes |
| `jump` | 2 | 10 | no |
| `fall` | 2 | 8 | yes |
| `land` | 2 | 16 | no |
| `death` | 6 | 14 | no |

Respawn happens 400 ms after death. The world switch transition lasts 120 ms, without full-screen flashes; with reduced motion it becomes an instant change.

## 7. Audio

| ID | Kind |
| --- | --- |
| `music-boot-sector` | Looping music, with a dormant and an awake layer crossfaded over 250 ms |
| `jump`, `land` | Sound effects |
| `switch-ok`, `switch-rejected` | Sound effects |
| `checkpoint`, `discovery` | Sound effects |
| `death`, `portal` | Sound effects |

## 8. Asset ownership

Proposal, to be validated: original sprites, levels, story, music, and sounds are PortalByte assets, all rights reserved and not covered by the MIT License. Third-party assets must be CC0 or explicitly allow commercial redistribution, and be listed with their source and license in a credits file. [TRADEMARKS.md](../../TRADEMARKS.md) must be updated accordingly.

## 9. Data formats

```ts
type WorldState = 'dormant' | 'awake';
type ActiveIn = WorldState | 'both';

/** Held actions; the engine detects new presses itself. */
interface GameInput {
  left: boolean;
  right: boolean;
  jump: boolean;
  switchWorld: boolean;
  restart: boolean;
}

interface Vec2 {
  x: number;
  y: number;
}

interface Rect extends Vec2 {
  width: number;
  height: number;
}

interface EntitySnapshot extends Rect {
  id: string;
  type: string;
  assetId: string;
  activeIn: ActiveIn;
  collected?: boolean;
}

interface GameSnapshot {
  tick: number;
  worldState: WorldState;
  camera: { previous: Vec2; current: Vec2 };
  player: {
    previous: Vec2;
    current: Vec2;
    width: number;
    height: number;
    facing: 'left' | 'right';
    animation: 'idle' | 'run' | 'jump' | 'fall' | 'land' | 'death';
  };
  entities: EntitySnapshot[];
}

interface GameEvent {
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

interface GameManifest {
  schemaVersion: 1;
  id: string;
  version: string;
  name: { en: string; fr: string };
  description: { en: string; fr: string };
  category: 'game';
  status: 'available' | 'in-development' | 'unavailable';
  thumbnail: string;
  wasm: string;
  startLevel: string;
  assets: { id: string; type: 'image' | 'audio' | 'json'; path: string }[];
}
```

### Level file

Level coordinates are in world units.

```json
{
  "schemaVersion": 1,
  "id": "boot-sector",
  "size": { "width": 5120, "height": 384 },
  "gameplay": {
    "spawn": { "x": 32, "y": 306, "worldState": "dormant" },
    "colliders": [
      {
        "id": "floor-01",
        "type": "solid",
        "activeIn": "both",
        "x": 0,
        "y": 320,
        "width": 640,
        "height": 64
      }
    ],
    "checkpoints": [{ "id": "cp-01", "x": 480, "y": 288, "width": 16, "height": 32 }],
    "discoveries": [
      {
        "id": "fragment-01",
        "type": "fragment",
        "archiveId": "boot-01",
        "x": 256,
        "y": 272,
        "width": 12,
        "height": 12
      }
    ],
    "exit": { "x": 5056, "y": 288, "width": 24, "height": 32 }
  },
  "visuals": {
    "layers": [{ "assetId": "bg-circuits", "parallax": 0.3 }]
  }
}
```
