# PortalByte — Brand Guidelines v1

This document is the source of truth for the PortalByte brand. It defines the positioning, visual identity, logo rules, mascot direction, and practical usage constraints for product, documentation, and promotional work.

The identity should feel like a welcoming portal into classic gaming: recognisably retro, but designed with the clarity and restraint of a modern software product.

## 1. Brand foundations

### Positioning

PortalByte is a modern, browser-based home for discovering and playing classic gaming systems. It brings the character of retro hardware into an accessible, carefully engineered web experience.

### Audience

- Players who feel nostalgic about classic consoles and games.
- Curious newcomers discovering older gaming systems.
- Developers and emulator enthusiasts who value technical quality.

### Brand promise

Make classic gaming systems easy to explore and enjoyable to revisit, without sacrificing usability or technical credibility.

### Signature

**Play the classics. Relive the experience.**

Use the signature with the full wordmark on brand and promotional surfaces when space allows. It is optional in compact application contexts; never force it into small placements where it becomes illegible.

### Personality

| Trait | What it means in practice |
|---|---|
| Nostalgic | References to CRT displays, pixels, cartridges, and arcade culture. |
| Immersive | Dark, atmospheric moments that make the player feel like a portal into another era. |
| Welcoming | Clear language, friendly guidance, and low-friction interactions. |
| Precise | Consistent spacing, sharp hierarchy, reliable controls, and technically credible details. |
| Playful | Small surprises and character moments, without making the interface childish. |

The brand is **modern retro**, not a literal recreation of an old operating system or a single console manufacturer.

## 2. Visual concept

### CRT Pixel Portal

The identity combines three ideas:

1. **CRT monitor:** the frame represents the gateway to classic systems and the familiar shape of retro displays.
2. **Pixel portal:** the amber stepped form inside the screen suggests entering a game world or rediscovering a classic.
3. **Pixel accents:** small teal and amber squares create movement and evoke pixel graphics without turning the entire interface into pixel art.

The symbol should remain legible at small sizes. Preserve its geometry and do not add extra pixel decorations around it.

### Visual balance

- Use modern layout, typography, spacing, and controls as the foundation.
- Apply retro references selectively through the logo, pixel details, subtle scanlines, and restrained CRT effects.
- Prefer a few deliberate visual accents over a screen full of glow, noise, or decoration.
- Keep gameplay content and emulator screens visually dominant when the user is playing.

## 3. Logo system

### Supplied assets

| Asset | File | Intended use |
|---|---|---|
| Primary horizontal lockup (Midnight backdrop) | `web/public/brand/logo-horizontal.svg` | Wide brand placements where a self-contained dark panel is wanted. |
| Transparent horizontal lockup | `web/public/brand/logo-horizontal-transparent.svg` | Primary UI/header logo and dark-surface placements; includes the signature. |
| Transparent horizontal lockup (light surfaces) | `web/public/brand/logo-horizontal-light.svg` | Transparent placements on pale surfaces; uses Midnight wordmark text. |
| Stacked lockup (Midnight backdrop) | `web/public/brand/logo-stacked.svg` | Square or vertically constrained placements with a dark panel. |
| Transparent stacked lockup | `web/public/brand/logo-stacked-transparent.svg` | Square or vertical placements on dark surfaces. |
| Primary symbol (Midnight backdrop) | `web/public/brand/symbol.svg` | Compact placements with a self-contained dark tile. |
| Transparent symbol | `web/public/brand/symbol-transparent.svg` | Brand placements on dark surfaces without a background tile. |
| Monochrome symbol | `web/public/brand/symbol-monochrome.svg` | Restricted one-colour reproduction with a Midnight tile. |
| Transparent monochrome symbol | `web/public/brand/symbol-monochrome-transparent.svg` | One-colour reproduction on dark surfaces. |
| Favicon | `web/public/icons/favicon.svg` | Browser and application icon. |
| Apple touch icon source | `web/public/icons/apple-touch-icon.svg` | Editable vector source for the iOS home-screen mark. |
| Apple touch icon export | `web/public/icons/apple-touch-icon.png` | 180 × 180 PNG for iOS/Safari compatibility. |
| Social preview source | `web/public/og-image.svg` | Editable vector source for the social preview. |
| Social preview export | `web/public/og-image.png` | 1200 × 630 PNG for Open Graph and Twitter cards. |

The original `logo-horizontal.svg`, `logo-stacked.svg`, `symbol.svg`, and `symbol-monochrome.svg` retain their Midnight background tiles. Dedicated transparent variants are supplied separately; use the cream wordmark on dark surfaces and `logo-horizontal-light.svg` on pale surfaces. Transparent means the canvas has no background rectangle: the mark itself retains its approved colours and geometry.

### Selection rules

- Prefer the transparent horizontal lockup when both the name and signature should be visible in the application or on a dark surface. Use the light-surface horizontal variant on pale backgrounds.
- Choose the original horizontal lockup with its Midnight tile only when a self-contained dark brand panel is desired.
- Use the transparent stacked lockup when the available area is close to square on a dark surface; choose the original stacked lockup when a Midnight tile is preferred.
- Use the transparent symbol when the product context already identifies PortalByte (for example, a compact navigation area on a dark surface). Use the tiled symbol for self-contained icon placements.
- Use the monochrome symbol only when colour reproduction is unavailable or explicitly restricted; choose its transparent variant for dark surfaces.
- Use the favicon, Apple touch icon, and social preview exports for their platform-specific purposes; do not substitute them for larger logo placements.

### Clear space and sizing

- Keep clear space around the complete asset. As a practical minimum, leave at least the width of one of the small pixel accent squares on every side; increase it for prominent placements.
- Preserve the original aspect ratio. Never stretch, squash, crop, rotate, or skew a logo.
- Do not place text, controls, borders, or other graphics inside the clear-space area.
- At small sizes, prefer the symbol over a compressed wordmark. The full name and signature must remain comfortably readable.
- Check every placement at its actual rendered size, not only in the source SVG.

### Do not

- Recolour individual logo elements or replace the core palette.
- Add drop shadows, bevels, outlines, gradients, or glow effects to the supplied mark.
- Rebuild the symbol from text, emoji, or approximate shapes.
- Put the dark-background artwork on a dark surface where its boundary disappears; use a clear surrounding surface or a separately prepared transparent asset.
- Use the mascot as a substitute for the primary logo.

## 4. Colour system

### Core palette

| Name | Hex | Role |
|---|---|---|
| Midnight | `#171A2B` | Primary dark foundation, dark-theme background, brand backdrop. |
| Arcade Amber | `#F0A44B` | Primary action, active state, key emphasis, portal highlight. |
| Vintage Cream | `#E9E0CC` | Warm light surface, high-emphasis text and logo foreground on Midnight. |
| Pixel Teal | `#4D9B91` | Secondary accent, supporting details, decorative pixels, selected status accents. |

### Colour hierarchy

1. Midnight establishes the main dark brand environment.
2. Arcade Amber is the primary interaction and emphasis colour.
3. Vintage Cream provides warmth and readable contrast on dark surfaces.
4. Pixel Teal supports the composition; it must not compete with Amber for primary actions.

Use the palette consistently across shared UI, documentation, and brand assets. Emulator-specific colours may appear in emulator-specific contexts, but remain subordinate to the shared identity.

### Theme guidance

**Dark theme**
- Use Midnight as the main background.
- Use slightly lighter dark surfaces to separate cards and panels.
- Use Vintage Cream for prominent text.
- Reserve Amber for primary actions and important emphasis; use Teal sparingly.

**Light theme**
- Use warm, pale neutral surfaces rather than pure white everywhere.
- Use Midnight or another sufficiently dark text colour for body copy.
- Use Amber for accents and primary actions only where text and control contrast remain accessible.
- Do not use Vintage Cream as text on a pale background.
- Do not assume that a colour combination accessible on dark surfaces is also accessible on light surfaces.

Always verify text, icons, focus indicators, borders, and interactive states against their actual backgrounds. Colour must not be the only way to communicate status or selection.

## 5. Typography

| Typeface | Role | Usage |
|---|---|---|
| Space Grotesk | Display and brand | Page headings, prominent section titles, and wordmark styling. |
| Inter | Interface | Body copy, navigation, labels, buttons, forms, and explanatory text. |
| IBM Plex Mono | Technical | Emulator metadata, diagnostics, keyboard shortcuts, code-oriented details, and compact technical values. |

### Typographic hierarchy

- Use Space Grotesk selectively for clear, confident headings; do not use it for every paragraph.
- Use Inter for the majority of the product interface to preserve readability.
- Use IBM Plex Mono to signal technical information, not as a decorative replacement for body text.
- Keep hierarchy consistent through size, weight, and spacing rather than excessive uppercase text.
- Provide robust system fallbacks. Layout and comprehension must not depend on a web font loading successfully.

The SVG wordmarks declare Space Grotesk and include fallback fonts. Keep text editable in SVG source where practical; convert to paths only for final print or vendor delivery where font availability must be guaranteed.

## 6. Graphic language and effects

### Recommended elements

- Pixel blocks and stepped geometry, primarily in brand artwork and small supporting accents.
- Subtle CRT scanlines or screen texture in selected hero or player contexts.
- Soft, low-intensity glow around a focal element when it reinforces the portal concept.
- Deep layered surfaces and restrained gradients to create depth.
- Console-specific visual details inside the relevant emulator experience.

### Restraint rules

- Effects must never reduce text legibility, control clarity, or perceived performance.
- Avoid full-screen scanlines, persistent heavy glow, excessive blur, and noisy backgrounds.
- Avoid rapid glitching, flashing, and high-frequency visual changes.
- Do not apply a CRT treatment to every card or every section; the effect is an accent, not the default surface.
- Prefer CSS tokens and reusable styles over one-off colour values and decorative overrides.

## 7. Mascot universe

### Role

The mascot is a supporting character and friendly guide within PortalByte. It adds warmth and personality to moments where the interface can feel empty or technical. It is not the logo, the product's main navigation symbol, or a permanent decoration on every page.

### Approved character direction — Digital Spirit

The mascot is a friendly digital spirit born from the Pixel Portal. It is an original companion character, not a robot, not a ghost wearing hardware, and never a replacement for the primary brand mark.

The approved master design is defined by:
- A single, almost circular body, slightly wider than it is tall; there is no separate head or torso.
- A soft, matte Vintage Cream body with restrained warm Amber shading and subtle Pixel Teal reflections.
- A balanced pixelated silhouette: rounded overall, with clearly visible stepped edges and a few offset pixel fragments.
- No permanent arms, legs, antenna, screen, headset, or mechanical accessories.
- A minimal face centred on the body: two vertical dark eyes and a small mouth.
- A small number of optional floating square particles in Amber and Teal.
- A silhouette that remains recognisable at 32 × 32 px.

The approved reference illustration is represented by `web/public/brand/mascot/mascot-master.svg`. Treat this SVG as the source asset for the master neutral/happy character. New expressions, poses, and animations must preserve its geometry, proportions, face placement, and restrained palette. Do not independently reinterpret the character.

### Personality

- Curious: explores systems and discovers games and forgotten details.
- Playful: expressive, enthusiastic, and gently mischievous.
- Benevolent: offers calm, friendly assistance without being intrusive.

The mascot should feel like a companion for players and developers, not a loud or childish cartoon host. Avoid sarcastic, aggressive, frightening, or overly juvenile expressions.

### Expression and pose library

The first expression pack is implemented as six variants: happy, curious, mischievous, sad, sleepy, and focused. The happy face is the master SVG; the other expressions live in `web/public/brand/mascot/expressions/`. Each SVG preserves the master's exact body silhouette, palette, and particle composition while changing only facial features. The component exposes these through its optional `expression` prop (default: `happy`). Automated asset tests verify the shared canvas, accessible SVG metadata, silhouette consistency, distinct facial artwork, and reduced-motion safeguards.

The four foundational poses are available through the component's optional `pose` prop: `neutral` (default), `exploring`, `celebrating`, and `resting`. They are restrained transforms on the artwork layer, preserving the master SVG silhouette rather than introducing separate body redraws. Keep pose changes subtle and avoid combining them with motion in ways that obscure the face or reduce legibility.

### Usage contexts

Good placements include:
- First-use or empty-library onboarding.
- Helpful empty states where a visual companion adds context.
- Loading or progress moments when a short, nonessential reaction is useful.
- Success or discovery moments, used sparingly.

Avoid:
- Repeating the mascot in every card or every page section.
- Covering gameplay, controls, error details, or important content.
- Using animation to communicate information that is not also available in text.
- Showing a celebratory pose for a failure or a confusing state.

### Existing scenes and future extensions

The current component provides ambient floating, a brief happy bounce, and a pixel-style teleport transition. These are motion reactions and remain separate from the six static facial expressions and four foundational poses; do not conflate an animation with a distinct character pose.

Future expressions and poses should remain consistent with the character's silhouette and personality. Each new state should have a clear product purpose, a static fallback, and a reduced-motion behaviour.

## 8. Motion principles

- Motion should explain state, provide feedback, or add a brief moment of character—not exist only to attract attention.
- Prefer short, gentle transitions and occasional ambient movement.
- Avoid continuous movement on primary controls and dense interface regions.
- Never rely on animation alone to communicate loading, success, failure, or progress.
- Respect `prefers-reduced-motion`: disable or simplify nonessential animation, looping scenes, parallax, and decorative movement.
- Provide a useful static presentation when animation is disabled or unavailable.
- Do not use flashing or rapid glitch effects.

The mascot's timed scene rotation must remain disabled when reduced motion is requested.

## 9. Accessibility and implementation

- Maintain readable contrast for text, icons, borders, and controls in both themes.
- Do not use colour as the only signal for active, disabled, success, or error states.
- Provide visible keyboard focus and preserve logical focus order.
- Give meaningful images accessible names; mark purely decorative artwork as decorative.
- Keep the interface usable at narrow viewport widths and with browser zoom.
- Preserve native and accessible interaction patterns for dialogs, forms, navigation, and player controls.
- Keep reduced-motion behaviour functional as components evolve.
- Use shared design tokens for brand colours and common surfaces instead of introducing near-duplicate values.

The brand must support the product's accessibility requirements rather than override them.

## 10. Governance and change control

- Treat this document and the supplied SVG assets as the baseline for new visual work.
- New colours, fonts, logo variants, mascot accessories, and visual effects should have a clear use case and be documented before they become shared patterns.
- Keep emulator-specific identity local to the emulator experience.
- Update this guide when a brand decision changes; do not let implementation drift silently.
- When a visual choice conflicts with readability, accessibility, or usability, prioritise the user experience.

## 11. Asset checklist

Before considering a new brand asset complete, verify:
- It uses the approved palette and typography.
- Its intended background and placement are documented.
- It preserves the logo or mascot's recognisable geometry.
- It remains legible at its intended size.
- It has an appropriate accessible treatment.
- It has a static or reduced-motion alternative where relevant.
- It is exported in the formats and dimensions required by its actual use.

---

**Brand in one sentence:** PortalByte is a welcoming, technically precise portal to classic gaming, expressed through a restrained CRT-and-pixel identity, Midnight foundations, Arcade Amber emphasis, and a friendly Digital Spirit companion.


### Approved CRT Pixel Portal symbol

The approved symbol geometry is the **rounded geometric CRT frame** with a **square amber portal** and a dark square aperture. The portal uses a restrained stepped silhouette to retain a pixel character without reading as a triangle or pyramid.

- `web/public/brand/symbol.svg` is the primary standard symbol.
- `web/public/brand/symbol-monochrome.svg` is its single-colour counterpart.
- `web/public/icons/favicon.svg` and `web/public/icons/apple-touch-icon.svg` use the simplified compact construction.
- The compact construction removes decorative fragments and prioritises the CRT frame, portal and aperture.
- Keep the horizontal and stacked lockups aligned with this approved geometry when they are next revised.

Use the standard symbol at 64 px and above where possible. Prefer the compact construction at 16–32 px. Do not add fragments to the compact version or alter the square aperture.


### Wordmark lockups

The horizontal and stacked lockups now use the approved CRT Pixel Portal symbol geometry.

- The **horizontal lockup** places the symbol to the left of the two-line wordmark, with the signature on a separate baseline beneath the name.
- The **stacked lockup** centres the symbol above the two-line wordmark and places the signature below it on two short lines.
- Use the PortalByte wordmark in Space Grotesk (with Arial as a rendering fallback), with Vintage Cream for “Portal” and Arcade Amber for “Byte” on dark surfaces; use the approved dark and amber tones on light surfaces.
- Set the signature in Inter (with Arial as a rendering fallback), in Vintage Cream.
- Preserve the Midnight background and original aspect ratio of each supplied SVG.
- Do not use the signature at sizes where it becomes difficult to read; use the symbol alone in compact placements.


## 10. Legal and trademark use

The PortalByte identity is governed separately from the software source code license. The MIT License does not grant permission to use the PortalByte name, logos, Digital Spirit mascot, or related brand artwork as the identity of a fork or derivative product. See [`TRADEMARKS.md`](../TRADEMARKS.md) for permitted nominative use, fork requirements, and permission requests. The software remains forkable and modifiable under the MIT License; forks must use a distinct identity and must not imply official status or endorsement.
