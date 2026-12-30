# Digital Spirit — Architecture and runtime contract

> This is the target architecture for the approved design. Existing implementation details must be checked against this contract before claiming a feature is complete.

## 1. Responsibilities

Keep gameplay authoritative and presentation isolated.

### C++ Origins engine
- Owns gameplay state, physics, collision, player input outcomes, level progression and save-state data.
- Emits typed events for significant gameplay/narrative events.
- Provides a read-only context snapshot to the presentation layer.
- Never depends on mascot animation, particles, audio or renderer state.

### TypeScript Digital Spirit controller
- Consumes typed events and the latest read-only context snapshot.
- Resolves reaction priority, coalescing, cancellation, gaze target and presentation intensity.
- Coordinates expression/pose selection, animation timing, particles/glyphs and optional audio cues.
- Reads progression only from the supplied snapshot; it must not read or write save storage directly.
- Does not alter physics, collision, controls, player position or game progression.

### Renderer
- Draws the official mascot artwork, approved expression/pose resources and presentation effects.
- Does not make gameplay decisions or mutate controller state.
- Keeps the mascot recognizable at every supported scale and provides a static fallback.

### Audio service
- Plays original, optional character cues through the existing audio lifecycle/settings.
- Does not own reaction priority or progression.
- Respects SFX mute/volume and visibility/pause lifecycle.

## 2. Data flow

1. C++ advances the game and emits typed events with stable sequence identifiers.
2. The session adapter forwards events and a current context snapshot to the TypeScript controller.
3. The controller validates event relevance, coalesces duplicates and chooses the highest-priority valid reaction.
4. The controller emits presentation state (expression, gaze, pose/motion, effects and optional cue).
5. The renderer/audio service presents that state without feeding changes back into gameplay.

The controller receives a read-only snapshot, not direct access to save storage. Persistent discoveries remain in the existing Origins save. Transient animation state is never serialized.

## 3. Context snapshot

The snapshot should expose only what presentation needs, such as:
- current level/session identity and world state;
- player position, facing, movement state and whether input/gameplay is paused;
- visible/relevant entities and their stable IDs/types;
- whether a target is currently accessible/reachable and visible;
- current danger or designer-authored demanding-passage context;
- progression facts needed for recognition (discovered fragments, explored secrets, activated portals);
- visibility and presentation constraints (document hidden, reduced motion, mobile/small presentation, selected intensity).

Use immutable data or a clearly read-only interface. Do not expose mutable engine objects.

## 4. Typed event model

The current Origins event union is intentionally small. Extend it only when the engine can authoritatively identify the event. Candidate semantic events include:
- player death and respawn;
- level entry/exit;
- successful/rejected world switch;
- checkpoint reached;
- fragment/anomaly/secret discovered;
- portal approached/activated;
- mechanic mastery, when explicitly recognized by level/gameplay logic;
- demanding passage entered/left;
- newly accessible previously inaccessible discovery target.

Events should carry a sequence ID, session/level identity, optional entity ID and only the context required to validate them. Do not infer major narrative events from visual proximity alone.

## 5. Priority and queue policy

Priority order (highest first):
1. critical: death, respawn, level transition;
2. narrative: major secret/discovery, major portal recognition;
3. progress: fragment, checkpoint, mechanic mastery;
4. interaction: portal activation, world-state change;
5. exploration: accessible anomaly and subtle hint;
6. ambient: idle, float and ordinary observation.

Higher-priority events interrupt lower-priority reactions. Similar events may be coalesced; obsolete secondary events may be dropped. Important discoveries must not be discarded in favor of ambient activity. Critical events interrupt immediately. The queue must never delay input.

Event validity is contextual:
- anomaly observations expire when the target disappears or becomes inaccessible;
- environmental observations remain valid only while the target remains relevant;
- a fragment discovery reaction remains pending until processed but is never replayed as a new discovery;
- world-state changes are immediate;
- death/respawn retains critical priority;
- major narrative reactions remain pending only while their narrative context remains valid;
- level/session reset or save load invalidates stale events.

## 6. Interruption and timing

Transitions blend smoothly from the previous reaction. Cancel obsolete secondary effects. Critical events use dedicated transitions.

Initial tuning targets (not hard real-time guarantees):
| Reaction | Duration |
| --- | ---: |
| Ordinary expression | 150–200 ms |
| Gaze movement | 150–250 ms |
| Exploration reaction | 200–300 ms |
| Discovery | 250–400 ms |
| Major narrative reaction | 400–600 ms |

Death/respawn uses its dedicated sequence. Timings are subject to playtesting and reduced-motion behavior.

## 7. Focus and demanding passages

Use three presentation contexts: `calm`, `focused`, `critical`.

Level designers may mark demanding passages; the engine/controller may additionally detect unexpected danger. During focused/critical passages, reduce secondary gaze motion, nonessential expressions, decorative glyphs/particles and ambient sound. Preserve critical and narrative reactions. Restore presentation progressively when the passage ends.

## 8. Intensity and accessibility resolution

Resolve effective presentation settings in this order:
1. system/in-game accessibility constraints (including reduced motion);
2. current presentation context and performance budget;
3. per-save intensity override, if present;
4. global intensity setting;
5. default `normal`.

Intensity affects only presentation strength and frequency. It cannot change personality, identity, gameplay, essential narrative reactions or the official expression/pose library.

The settings preview is temporary until confirmation; cancelling discards the draft. The global preference is stored in local browser settings. A per-save override is stored as metadata in the same IndexedDB save-slot record as progression, and clearing a slot clears its override. The effective value is resolved from the per-save override, then global preference, then `normal`. The menu previews the official mascot artwork at the selected intensity before confirmation.

## 9. Session lifecycle and reset

On session replacement, level reset or save load:
- cancel active animation sequences and pending events from the previous session;
- reset gaze targets and transient effects;
- load the current progression snapshot;
- derive initial behavior from known discoveries and activated portals;
- never replay a previously processed discovery.

On pause, stop gameplay reactions. A very slow ambient float and occasional interface glance may remain; no hints or spontaneous audio. On resume, continue smoothly.

When `document.hidden` becomes true, suspend ambient animation, gaze, effects and ambient sounds. On visibility return, recompute from the latest context; do not catch up elapsed frames or replay stale reactions. The engine remains responsible for preserving gameplay events/state.

## 10. Determinism and performance

Use elapsed time or a monotonic presentation clock rather than assuming a stable render frame rate. Do not replay missed animation steps after a stall. Keep controller work bounded; avoid unbounded event queues and per-frame allocations where practical.

Degrade progressively: decorative particles, glyph count, body deformation/movement, then nonessential transitions. Preserve official identity, readable face and essential reactions.

## 11. Known implementation alignment items

At the time of this update:
- `web/src/games/origins/spirit.ts` loads the official master and all five available expression variants (`curious`, `focused`, `mischievous`, `sad`, `sleepy`). The master is the approved `happy` expression. It also defines the four official pose transforms (`neutral`, `exploring`, `celebrating`, `resting`) from the shared brand component. Translations are scaled down for the 24 px Origins sprite; the transforms never redraw or alter the mascot artwork. The renderer waits for all expression assets before session rendering.
- `web/src/games/origins/spiritController.ts` consumes the current gameplay event union, coalesces duplicate same-target events in a frame, applies reaction priorities/durations, supports the three intensity duration scales, evolves idle expressions, and resolves nearby gaze targets with a short lock and eased transitions. After a sustained primary observation, it may briefly glance at a second visible target, then returns to the primary target; cooldowns prevent repetitive scanning. It considers visible, same-world portals/checkpoints, nearby environmental hazards and only discoveries explicitly marked `hintable` by level data. Line-of-sight checks reject targets hidden behind active solid/hazard colliders. A just-triggered discovery reaction may briefly retain focus on that exact collected fragment. A single direct player glance is allowed after prolonged inactivity; reduced motion, pause and hidden-tab states suppress gaze movement. The controller accepts a `demand` context, but the current Origins snapshot does not yet provide designer-authored demanding-passage metadata.
- `web/src/games/origins/renderer.ts` presents the controller's expression, gaze and pose state. It interpolates pose transforms over 240 ms and draws tiny directional glints within the official eye shapes without replacing the SVG face or rotating the body. The controller receives the interpolated camera viewport for off-screen rejection. Reduced motion snaps pose changes without transitional movement and suppresses gaze glints and locomotion offsets. `preview.ts` forwards gameplay events and suspends the controller when gameplay is paused.
- `web/src/games/origins/spiritSettings.ts` validates the three intensity levels and resolves per-save overrides over the global `normal` default. Global preference uses local storage; per-save overrides are stored atomically as metadata alongside the existing save record. The settings menu offers a temporary official-art preview, Apply and Cancel.
- The current event union and snapshot remain intentionally small. The C++ snapshot exposes the level-authored `hintable` flag for discoveries; the boot-sector opts in standard fragments and its first accessible anomaly, while later anomalies/secrets remain opted out. This is a conservative authoring gate, not a general pathfinding/reachability solver: new levels must mark only targets known to be accessible. The current pose mapping uses movement context for `exploring`, progress events for `celebrating`, and long inactivity for `resting`; observation gaze itself never rotates the body; richer narrative event expansion, designer-authored demanding-passage metadata and broader in-game accessibility preference integration remain follow-up work.

This is a first working presentation-controller increment, not completion of the full specification. Preserve existing gameplay and save compatibility while extending it incrementally.

## 12. Cross-reference

Player-facing behavior is specified in [Digital Spirit design](digital-spirit-design.md). Verification requirements are specified in [Digital Spirit testing](digital-spirit-testing.md).
