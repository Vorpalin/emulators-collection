# Digital Spirit — Testing and acceptance criteria

> Tests verify both the character's official identity and the runtime behavior specified in [Digital Spirit design](digital-spirit-design.md) and [Digital Spirit architecture](digital-spirit-architecture.md).

## 1. Test layers

### Unit tests
Cover pure controller logic:
- priority ordering and interruption;
- duplicate coalescing and stale-event invalidation;
- target relevance/accessibility validation, including level-authored discovery opt-in and line-of-sight occlusion;
- gaze target selection, target invalidation, smooth transitions, occasional secondary glances and rare direct eye contact;
- official pose selection for exploration, celebration and long-idle states;
- pose transform interpolation, bounds and reduced-motion behavior;
- intensity resolution and accessibility precedence;
- inactivity phases and input reset;
- transition cancellation and timing bounds;
- session/level reset behavior;
- performance-budget degradation order.

### Integration tests
Exercise the C++ event/context adapter, TypeScript controller, renderer and audio service together:
- successful versus rejected world switch;
- portal interaction and major narrative portal;
- pose transitions on discovery, checkpoint, exploration and long inactivity;
- anomaly, fragment, checkpoint and level completion;
- death/respawn and level transition;
- pause/resume and session replacement;
- save load with known/unknown discoveries;
- document visibility changes;
- intensity preview, confirm and cancel.

### Scenario tests
Use deterministic scenarios representing:
- baseline exploration and idle;
- minor anomaly followed by a higher-priority discovery;
- repeated failures and a later successful passage;
- a newly accessible previously inaccessible secret;
- demanding passage entry and progressive return to normal;
- save reload in an area with already discovered fragments;
- rapid successive events and session replacement.

### Visual regression
Use deterministic reference captures at controlled animation instants, plus graphical assertions for identity-critical properties. Allow small browser rasterization differences, but do not tolerate changes to silhouette, proportions, contour, palette or face placement. Distinguish intentional animation states from regressions.

### Robustness and performance
Test small viewports, mobile/touch controls, low frame rates, long frame stalls, reduced motion, muted SFX, hidden tabs, missing audio support and rapid pause/resume/session replacement. Verify bounded event queues and no animation catch-up after stalls.

## 2. Identity acceptance criteria

- The rendered character uses the official master artwork, approved expression assets and the four official pose transforms from the shared brand component.
- Silhouette, proportions, stepped contour, palette and face placement remain consistent with the brand assets.
- No arms, legs, antennae, mechanical accessories, separate head/torso or invented facial states are introduced.
- At small sizes, secondary details may simplify but identity-critical features remain recognizable.
- Decorative effects never obscure the face or gameplay.

## 3. Behavioral acceptance criteria

- Idle behavior progresses through the specified phases and resets on player input.
- Gaze targets are visible and accessible; inaccessible secrets are never hinted at.
- Direct eye contact is rare and only occurs at designated moments.
- Exploring, celebrating and resting poses follow their corresponding context and transition without changing the official artwork.
- Important reactions interrupt ambient reactions; stale secondary events are dropped.
- A rejected world switch never triggers the success reaction.
- Previously processed discoveries are not replayed after reload or revisit.
- Failure reactions are empathetic and cooldown-limited.
- Pause, hidden-tab and session-reset behavior follows the lifecycle contract.
- Character presentation never changes physics, collision, input response or progression.

## 4. Accessibility and intensity acceptance criteria

- Effective settings always honor reduced-motion/accessibility constraints before intensity.
- Discreet, Normal and Expressive alter only presentation intensity.
- Normal is the default global value.
- A per-save override takes precedence over the global setting; absent override inherits global.
- Changing the global value does not overwrite existing save overrides.
- Preview changes are temporary; confirm persists, cancel restores the previous value.
- Muting SFX silences all optional character cues.
- Reduced motion provides a stable, legible static presentation.

## 5. Event and lifecycle acceptance criteria

- Critical events are never dropped by ambient or exploration events.
- Similar events coalesce without duplicating discovery reactions.
- Events from an old session or level cannot affect the new session.
- Hidden-tab suspension causes no catch-up burst or replay on return.
- Gameplay events and valid progression remain owned by the engine/save layer.

## 6. Suggested test organization

Keep tests close to the existing Origins suite, for example:
- `web/tests/origins-spirit-controller.test.mjs`
- `web/tests/origins-spirit-events.test.mjs`
- `web/tests/origins-spirit-settings.test.mjs`
- `web/tests/origins-save-settings.test.mjs`
- `web/tests/origins-spirit-visual.test.mjs`

Names are suggestions; follow the repository's existing test conventions. Prefer deterministic clocks and seeded effect randomness. Do not make screenshot tests depend on uncontrolled wall-clock timing.

## 7. Completion gate

The Digital Spirit implementation should not be considered complete until:
1. identity acceptance criteria pass against the official assets;
2. controller/event and lifecycle tests pass;
3. accessibility and intensity persistence/preview tests pass;
4. representative browser visual regressions pass;
5. mobile and degraded-performance scenarios remain usable.

## 8. Cross-reference

See [Digital Spirit design](digital-spirit-design.md) and [Digital Spirit architecture](digital-spirit-architecture.md).
