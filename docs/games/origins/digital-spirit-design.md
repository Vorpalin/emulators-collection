# Digital Spirit — Design specification

> Status: approved design specification for PortalByte Origins. This document defines the intended player-facing behavior; it does not claim that every behavior is implemented yet.

## 1. Authority and identity

Digital Spirit is the official PortalByte mascot, not a new Origins character design.

The authoritative sources are:
- [PortalByte brand guide](../../../BRAND.md), especially the mascot-universe and motion principles.
- [Master mascot artwork](../../../../web/public/brand/mascot/mascot-master.svg).
- [Mascot reference sheet](../../../brand/mascot-reference-sheet.svg).
- Official expression and pose assets under `web/public/brand/mascot/`.

Origins must preserve the approved monolithic silhouette, proportions, stepped contour, face placement, official palette and facial features. It must not add anatomy, accessories, or a new interpretation. Expressions and poses must use approved brand resources. Procedural animation may move the approved artwork and add effects, but may not redefine the character.

The mascot's identity is protected. Any future change to its official design belongs in the PortalByte brand guide and approved brand assets, not in Origins.

## 2. Personality and expression

The Origins presentation is curious and mysterious, while remaining benevolent and unobtrusive.

The official expression set remains authoritative: `happy`, `curious`, `mischievous`, `sad`, `sleepy`, and `focused`. Procedural gaze and subtle eye movement may animate these expressions, but must not invent replacement expressions or distort the official face.

The official pose set remains authoritative: `neutral`, `exploring`, `celebrating`, and `resting`. Motion is layered around these resources rather than used to create new anatomy.

Face readability takes precedence over decorative effects. The character never rotates its body merely to look at a target.

## 3. Gaze and observation

The idle character is observant. It may look toward relevant, visible targets:
- the player;
- an accessible anomaly;
- a memory fragment;
- a portal;
- a relevant environmental feature.

Target selection is hybrid: prioritize the most important relevant target, occasionally glance at another interesting visible target, then return. Avoid rapid target switching. Never look toward or otherwise hint at an inaccessible or undiscovered secret.

Direct eye contact with the player is very rare and reserved for deliberate moments (for example, after extended inactivity, a major discovery, an exceptional success, or a selected narrative beat). It is brief and ambiguous, not an attention-seeking loop.

When an important observation occurs, use eye/gaze movement and an appropriate official expression. Do not rotate the body.

## 4. Motion and effects

Normal movement uses subtle motion; important events may be more expressive. Temporary squash/stretch is permitted only within a restrained range (initial tuning target: approximately 90–110% scale). Preserve the recognizable silhouette and face placement throughout.

Use a hybrid animation approach:
1. official brand assets for the character and its approved expressions/poses;
2. procedural movement for gaze, float, transitions and restrained deformation;
3. dedicated authored sequences only for rare special events.

Death and respawn may combine pixels and ASCII-like glyphs: death disperses chaotically; respawn reconstructs the official silhouette in an orderly way. The official silhouette must remain the endpoint.

Particles are contextual: nearly absent at idle, more visible during movement, interactions and discoveries. Avoid persistent decorative noise.

### World-state switch

A successful Dormant/Awake switch may trigger a short particle/glyph impulse and a subtle official expression change. It must not affect gameplay, physics or input. A rejected switch receives distinct restrained Amber feedback and must not play the success reaction.

### Portals

For an ordinary portal interaction, Digital Spirit looks toward the portal, adopts a curious expression, and may show a small glyph link or particle resonance. A major narrative portal may cause a brief stillness, a `focused` expression and a small glyph composition suggesting recognition. These are visual/audio reactions only.

### Discoveries and hints

- Minor anomaly: `curious` and a few glyphs.
- Interesting discovery: `focused`, a short resonance and restrained celebration.
- Major narrative secret: a rare, distinctive recognition reaction.
- The character may glance between a discovered secret and the player as if drawing attention to it.

Hints remain very subtle. The character may occasionally look toward an accessible anomaly or subtly change its behavior; it never uses explicit arrows, markers, text or direct directions. Never reveal an inaccessible secret or repeat hints excessively.

### Celebrations

- Light: small bounce, `happy`, a few Amber particles.
- Medium: stronger bounce and brief orbiting glyphs.
- Narrative: rare authored sequence, expressive official face, special glyph composition and sound.

Do not celebrate every ordinary movement or jump.

## 5. Idle and player support

### Evolving idle

The following are initial tuning values, subject to playtesting:
- 0–5 seconds: baseline float, small eye movements, occasional nearby gaze, almost no particles.
- 5–15 seconds: more attentive gaze toward accessible anomalies, occasional `curious`, a few particles and a very rare light sound.
- More than 15 seconds: slower float, gentle environmental observation, occasional `focused` and subtle nearby glyph interaction.

Player input resets the inactivity timer. Major events override idle. Reduced-motion settings keep phases mostly static.

On return after a long idle, Digital Spirit may give a brief knowing glance at the player, slightly curious, then resume normal idle. It must not delay input or require a sound/effect.

### Failures and encouragement

The character is empathetic, never judgmental or mocking:
- occasional failure: brief attentive expression and tiny eye movement, no specific sound;
- repeated failures: `curious`, reassuring float movement, optionally a soft synthetic note;
- return after failure: brief glance and slightly positive expression, then normal behavior.

Use cooldowns to avoid repeating the same reaction after every death.

### Progress recognition

Reactions are contextual and selective:
- difficult section completed after retries: small movement and `happy`;
- checkpoint: light reaction and particles;
- first mastery of a mechanic: `focused`, then `happy`;
- memory fragment: resonance and a harmonic motif;
- major narrative secret: unique narrative celebration;
- level completion: a fuller but restrained celebration.

### Behavioral memory

Behavior is derived from existing Origins progression; do not create a second progression or personality system.
- previously discovered fragment: familiar glance, no full discovery replay;
- unknown accessible fragment: ordinary curious reaction;
- explored secret: no repeated hint;
- activated portal: calmer reaction, possibly `focused`;
- known area revisited: baseline observant behavior.

Memory is per save. A new game starts fresh; loading a save restores discoveries and related behavior; resetting that save clears it. If a previously inaccessible secret becomes accessible, a brief subtle recognition is allowed, but never an explicit clue.

## 6. Menus, pause and transitions

- Main menu: observant idle and occasional gaze.
- Hovered option: subtle look toward the option.
- Selected option: small curious reaction.
- Archives: observes discovered fragments.
- Settings: mostly resting.
- Loading: a few floating particles, never excessive.
- Pause: gameplay reactions stop; very slow float may remain, with an occasional glance at the player/interface. No discovery hints or spontaneous sound. Resume smoothly.
- Level entry: reconstruct from pixels/glyphs into the official silhouette.
- Narrative transition: `focused`, looking toward the portal/trigger.
- Return to menu: observant idle.

Transitions are short and must never block level loading or input.

## 7. Audio identity

Use original, procedural audio only:
- crystalline synthetic notes as the recognizable character signature;
- abstract digital textures for portals, anomalies and memory fragments;
- no spoken voice and no comic sound effects.

Audio is reactive, not continuous. Short signatures may accompany observations, discoveries and interactions. Silence remains important. Audio must respect independent SFX mute/volume settings and remain nonessential to gameplay.

## 8. Reaction intensity customization

Provide three player-facing levels:
- **Discreet:** reduce reactions and secondary effects.
- **Normal:** intended Origins art direction; default.
- **Expressive:** more present movement and effects, never intrusive.

Personality, official expressions, identity and essential narrative reactions do not change between levels. Accessibility settings always take precedence.

The global default is **Normal**. A save may override the global setting; otherwise it inherits the global value. Changing the global value does not overwrite existing per-save overrides. A new save inherits the global setting at creation.

The settings UI provides an immediate preview. The selected value is committed only when the player confirms it; cancelling restores the previous value. The setting is edited through settings, not a gameplay hotkey.

## 9. Accessibility and presentation

Respect `prefers-reduced-motion` and explicit in-game accessibility settings. Reduce or disable nonessential movement, particles, glyphs and ambient sound while preserving a useful static presentation and essential gameplay/narrative information.

At small sizes, simplify secondary detail while preserving the official silhouette, proportions, contour, palette and facial features. Keep eyes and mouth legible; do not invent alternate expressions.

On mobile, retain the same personality and essential reactions but reduce particle density, shorten/subdue effects and keep the mascot clear of touch controls.

During demanding passages, use adaptive discretion:
- level design may explicitly mark a demanding passage;
- the engine/controller may also recognize an unexpected dangerous situation;
- presentation context is `calm`, `focused` or `critical`.

As difficulty subsides, restore secondary motion and effects progressively.

## 10. Visual budget and degradation

The visual budget adapts to exploration, discovery, demanding passages, menus and narrative scenes.

When reducing visual load, apply this order:
1. decorative glyphs;
2. secondary particles;
3. nonessential body movement/deformation;
4. secondary facial animation.

Keep official expressions and important gaze/reactions for as long as accessibility and performance permit. At very small scales, simplify secondary details first.

Under performance pressure, progressively remove decorative particles, reduce glyphs, simplify body movement, then simplify nonessential transitions. Preserve essential expressions and important reactions. Animation is based on elapsed time, not frame count; do not catch up missed animation after a slowdown.

When the document becomes hidden (`document.hidden`), suspend animations, gaze, particles/glyphs and ambient sounds. On return, resume in a coherent current state without catch-up or replay. Gameplay events remain owned by the game engine.

## 11. Cross-reference

Implementation responsibilities and event contracts are defined in [Digital Spirit architecture](digital-spirit-architecture.md). Verification requirements are defined in [Digital Spirit testing](digital-spirit-testing.md).
