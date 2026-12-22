# Emulators Collection — Design system

This document defines the shared visual language for the web application. The goal is a modern, accessible interface with a nostalgic computing character—not a recreation of a specific console UI.

For brand positioning, identity rationale, logo rules, palette hierarchy, typography, and mascot direction, see [Brand Guidelines v1](./BRAND.md). This document focuses on translating those guidelines into reusable interface patterns.

## Brand foundations

**Positioning:** a modern home for exploring classic gaming systems and playing them in the browser.

**Signature:** *Play the classics. Relive the experience.*

**Personality:** immersive, nostalgic, precise, welcoming, and technically credible.

## Core palette

| Token | Hex | Intended use |
|---|---|---|
| Midnight | `#171A2B` | Primary dark background and brand foundation |
| Arcade Amber | `#F0A44B` | Primary action, active navigation, key emphasis |
| Vintage Cream | `#E9E0CC` | Logo foreground, high-emphasis text on dark surfaces |
| Pixel Teal | `#4D9B91` | Secondary accents, status details, decorative pixels |
| Deep Surface | `#202438` | Elevated dark surfaces |

The core palette is expressed as CSS custom properties in `src/index.css`:

- `--brand-midnight`
- `--brand-amber`
- `--brand-cream`
- `--brand-teal`
- `--brand-surface`
- `--brand-border`
- `--brand-focus`

Use Amber as the main interaction accent. Teal is supporting color and should not compete with primary actions. Avoid bringing back the former cyan/green neon treatment as a global accent.

## Typography

- **Space Grotesk:** display headings and brand wordmark.
- **Inter:** interface copy, labels, descriptions, and body text.
- **IBM Plex Mono:** technical metadata, emulator diagnostics, keyboard labels, and code-oriented details.

Use the system sans-serif stack as a resilient fallback. Do not rely on a remote font being available for layout correctness.

## Surfaces and visual language

- Use Midnight for the global dark foundation.
- Separate cards and panels with subtle surface shifts and borders rather than heavy gradients.
- Reserve glow, scanlines, pixel grids, and CRT effects for selected hero or emulator contexts.
- Keep text and controls visually calm; decoration must never reduce legibility.
- Use consistent rounded geometry. Pixel-inspired shapes belong primarily in brand artwork and small accents.

## Shared component primitives

The shared primitives are implemented in `src/index.css` and should be preferred over one-off styling for common product UI:

- `.ec-card` and `.ec-panel`: shared card and panel surfaces.
- `.ec-field`: text inputs and selects, with semantic focus and disabled states.
- `.ec-file-drop`: file-selection surface.
- `.ec-button-primary`: primary actions, using the theme-aware Amber token.
- `.ec-icon-button`: compact secondary actions and icon-only controls.
- `.ec-notice`: non-blocking status and update notices.

The primitives use semantic `--ec-*` tokens. Their dark and light values are intentionally different: the light theme uses a darker Amber for readable text on the primary action. Do not hard-code the dark-theme foreground/background pair into reusable controls.

## Interaction states

- Primary actions and selected navigation use Arcade Amber.
- Secondary and informational accents may use Pixel Teal.
- Every interactive element must have a clearly visible keyboard focus state using `--brand-focus`.
- Hover must not be the only indication of interactivity or selection.
- Disabled states must remain distinguishable without relying on color alone.
- Preserve system-specific accents on emulator cards and player controls; shared primitives must not override those contextual colors.

## Emulator player primitives

The emulator player uses a dedicated set of shared controls in `src/index.css`:

- `.ec-player-control`: toolbar actions, save-state actions, and compact settings controls. Use `aria-pressed` for persistent toggles so the active state is visible and accessible.
- `.ec-player-select`: compact save-slot selection.
- `.ec-player-summary`: the mobile save-state disclosure trigger.
- `.ec-player-dialog`: save-slot dialogs and their backdrop.
- `.ec-player-panel` and `.ec-player-well`: shared surfaces for display settings and the optional desktop controller.
- `.ec-player-range`: volume range control.
- `.ec-touch-button`: tactile surface and pressed feedback for touch controls.

Keep the emulated screen itself black and preserve console-specific device frames and palettes. Touch controls retain their hardware-inspired shapes and Amber pressed state; desktop controller feedback may retain its distinct active-state color. Do not apply generic card styling to the emulated display canvas.

The immersive landscape-phone layout must remain viewport-bound: player controls and display settings must not introduce page scrolling or cover the game controls. All new transitions must respect `prefers-reduced-motion`.

## Library states and controls

The game library uses shared brand primitives rather than one-off slate styling:

- Search and rename fields use `.ec-field`; sorting uses the compact `.ec-player-select`.
- System filters use Amber for the selected state and expose selection with `aria-pressed`.
- The populated-library hero includes a quiet, static Digital Spirit companion; the empty-library state uses the curious/exploring expression with a clear import action. A search/filter miss uses a separate search illustration and a reset action; do not show the mascot as though the library itself were empty.
- Loading cards use `.ec-library-skeleton`, with animation disabled for reduced-motion preferences.
- Import/rename success feedback remains in the live status region; failures use `.ec-notice--error` with `role="alert"`.
- Rename and delete confirmation use the native dialog and `.ec-library-dialog`; destructive confirmation uses `.ec-button-danger`, visually distinct from neutral cancel and primary rename actions.

Keep the collection's console-specific accents on game cards. Shared library controls should use the global Midnight & Amber tokens and remain legible in both themes.

## Light theme

The light theme must preserve the same hierarchy: warm amber for primary emphasis, dark Midnight text, pale neutral surfaces, and teal only for secondary accents. Never use Vintage Cream as body text on a white surface.

## Motion and accessibility

- Respect `prefers-reduced-motion`; nonessential movement and looping effects must be disabled or simplified. The mascot also stops its timed scene rotation when reduced motion is enabled.
- Avoid flashing, rapid glitch effects, and strong persistent glow.
- Maintain readable contrast for text and controls in both themes.
- Provide accessible names for meaningful images; decorative logo marks must use empty alternative text.
- Keep dialogs, keyboard navigation, focus restoration, and skip navigation behavior intact.

## Emulator-specific identity

Each emulator may use a restrained system-specific accent for hardware identity, cartridge labels, or screen decoration. These accents are subordinate to the shared brand palette and must not recolor global navigation, primary buttons, or shared controls.

## Authentication and mascot placement

- Keep the horizontal logo lockup at the top of both sign-in and password-reset forms.
- Place the Digital Spirit beside the authentication panel on wide screens and above it on narrow screens; keep the layout readable without forcing the form below the initial viewport.
- Authentication mascot states are contextual: curious for sign-in, happy for account creation, focused for password recovery, sad for an invalid recovery link, and happy/celebrating after a successful password update.
- Keep authentication mascot scenes static by default. The expression and pose communicate context without making a security-sensitive form visually distracting.
- Reuse the shared .ec-panel, .ec-field, .ec-button-primary, .ec-icon-button, and .ec-notice primitives. Do not reintroduce the previous cyan/purple gradients or CPU mark.
- Treat the mascot artwork as decorative when adjacent text and controls already communicate the page state.

## Logo usage

- Use `public/brand/logo-horizontal-transparent.svg` as the primary desktop application lockup and for wide placements on the dark application shell; it includes the signature and has no background rectangle.
- Use `public/brand/logo-horizontal-light.svg` when the transparent horizontal lockup must sit on a pale surface; its wordmark and signature use Midnight for contrast. The header, sign-in, and password-reset screens select the lockup from the resolved theme so the cream wordmark is never placed on a pale surface.
- Use the 180 × 180 `public/icons/apple-touch-icon.png` for iOS home-screen compatibility; keep the SVG source alongside it.
- Use the 1200 × 630 `public/og-image.png` for Open Graph and Twitter previews; keep `public/og-image.svg` as the editable source.
- Use the compact `public/icons/favicon.svg` mark in the narrow application header; it replaces, rather than sits beside, the full wordmark at small widths.
- Use `public/brand/logo-stacked-transparent.svg` for square promotional or presentation placements on dark surfaces; use `public/brand/logo-stacked.svg` when a self-contained Midnight tile is preferred.
- Use `public/brand/symbol.svg` when the product context already identifies the application and a larger symbol is appropriate.
- Use the monochrome symbol only when color reproduction is constrained.
- The authentication screen uses the transparent horizontal lockup above its form; keep the form title and status copy as live text.
- The original background-tile lockups remain available for self-contained promotional panels. Prefer the dedicated transparent variants for UI placements; do not stretch, rotate, add effects to, or recolor any supplied mark.
- Keep the mascot as a separate character for first-run onboarding, the empty-library state, and occasional reactions; it is not a replacement for the CRT logo.
- The approved mascot is the Digital Spirit defined in [Brand Guidelines v1](./BRAND.md#approved-character-direction--digital-spirit). Its master SVG is `public/brand/mascot/mascot-master.svg`.
- Preserve its monobloc rounded body, balanced pixel-stepped silhouette, minimal face, Cream base, and restrained Amber/Teal accents in every variant.
- Use the compact `companion` variant in the empty-library state and keep it visible on narrow screens.


## Controls page integration

The Controls page uses the shared panel, notice, secondary-action, and player-control primitives for its settings surface. Its heading, system selector, keyboard-binding cards, and controller preview use the semantic Midnight/neutral surfaces and Arcade Amber interaction tokens in both themes. Do not reintroduce the former teal heading glow, emerald pressed state, or slate-only component colours. Keyboard binding keycaps retain their compact monospace treatment and expose their active state through `aria-pressed`.

The player keeps its console-specific screen and controller colours. Shared error notices, start actions, save-dialog cancellation, and destructive save-slot actions use the common brand primitives; success feedback remains semantically green.


### Mobile display settings overlay

On touch devices, the display-settings panel is a compact, centered overlay within the player viewport rather than a full-width bottom sheet. It must remain scrollable within the available height and must not cover the left/right touch-controller clusters, especially the Game Boy-style D-pad and face buttons. Keep the screen-ratio and device-frame controls reachable while playing in landscape or fullscreen mode.
