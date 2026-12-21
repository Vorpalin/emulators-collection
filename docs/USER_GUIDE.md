# User guide

This guide covers the browser application. The interface is available in English and French; the labels below are described in English, with the French equivalents where useful.

## Before you start

Open the hosted application at [PortalByte](https://portalbyte.pages.dev/). A desktop browser is recommended for keyboard/gamepad play. The application runs the emulator in WebAssembly; no separate emulator installation is needed.

You need a ROM or cartridge image for a supported system. Use only game images that you are legally entitled to use. The project does not provide commercial ROMs.

See [System compatibility and ROM formats](COMPATIBILITY.md) for accepted extensions and implementation limits. A recognized extension only identifies the intended system; a particular game, mapper or cartridge feature may still be unsupported.

## Import a game

1. Open the **Library** page.
2. Select **Add game**.
3. Choose the ROM file from your device.
4. Select the matching system. The form may suggest a system based on the file extension; verify it before importing.
5. Enter or edit the game title.
6. Select **Add** and wait for the import to finish.
7. Select the new library entry to open the player.

The importer checks that the file is not empty and that its extension is accepted by the selected system. It does not guarantee that the emulator can run every image with that extension; an unsupported or malformed cartridge can still be rejected when starting the game.

Supported filename extensions:

| System | Extensions |
| --- | --- |
| CHIP-8 | `.ch8` |
| Atari 2600 | `.a26` |
| Game Boy / Game Boy Color | `.gb`, `.gbc` |
| NES | `.nes` |
| Master System | `.sms` |
| Game Gear | `.gg` |
| Mega Drive / Genesis | `.md`, `.gen`, `.bin`, `.smd` |

You can search, filter by system, sort the library and rename an entry. Removing a game deletes its local library metadata and ROM; the app also attempts to remove that game's battery-backed save. It does not mean that the original file on your computer is deleted.

## Where your games are stored

ROM files and library metadata are stored in the browser's **IndexedDB** on the device where you imported them. They are not uploaded to any server or synchronized to another browser/device by signing in.

- Opening the same site in another browser or on another device does not automatically bring your ROMs with it.
- Clearing site data, browser storage or the browser profile can remove local ROMs and saves.
- Browser storage is quota-limited. If an import fails because storage is full, remove unused games or free browser storage, then import again.
- Keep the original ROM files somewhere safe. The library is not a backup service.

You can use PortalByte immediately as a guest; signing in with Google is optional. Game ROMs, metadata, battery saves and save states stay in this browser before and after sign-in. Settings are stored locally for guests and are migrated to your account on the first sign-in when no account settings exist.

## Play a game

Open a game from the library. The player starts the selected emulator and restores a compatible battery save when one exists.

The player provides the available controls for the selected system:

- **Keyboard** — use the configured key bindings.
- **Gamepad** — connect a controller supported by the browser and use the mapped buttons.
- **On-screen controls** — use the virtual controller on touch devices; where available, it can also be opened on desktop.
- **Pause / resume** — suspend and resume the running session.
- **Reset** — restart the emulated machine.
- **Volume / mute** — adjust or mute emulator audio.
- **Fullscreen** — expand the player when the browser permits it.
- **Fast-forward** — temporarily run the emulator faster where supported by the player.

When the browser tab loses focus, input is released and the session may pause to avoid continuing to run in the background.

## Understand the two kinds of saves

There are two distinct mechanisms. They are not interchangeable.

### In-game save (battery-backed RAM)

Some cartridges expose battery-backed RAM. When a supported game writes to it, the application detects the change and stores the bytes automatically in IndexedDB for that game. The next time you launch that game in the same browser profile, the saved RAM is restored.

This is separate from the game's ROM and from save states. Not every system or cartridge supports battery-backed RAM. The application does not currently provide a dedicated user-facing export/import control for this internal battery save, so keep in mind that clearing browser data can remove it.

### Save states

A save state captures the complete emulated machine at a particular moment.

- **Save slot / Enregistrer** — create or update a named slot stored in this browser.
- **Load slot / Charger** — restore the selected local slot.
- **New save slot / Nouvel emplacement** — create another independent slot for the current game.
- **Delete slot / Supprimer** — remove the selected slot.
- **Save state / Télécharger une sauvegarde** — download a portable `.state.json` file.
- **Load state / Charger une sauvegarde** — choose a previously downloaded state file and restore it.

Slots are associated with a game, so the same slot identifier used by another game does not overwrite that game's data. Downloaded state files can be kept as backups, but a state is only expected to load correctly with a compatible game/core version. Do not edit the JSON manually.

## Configure controls

Open **Controls** (Commandes) from the application navigation.

1. Choose the system whose controls you want to configure.
2. Select a displayed key/action to remap it, then press the physical key you want to use.
3. Use the add-key control to assign an alternative key to an action.
4. Test the mapping in the keyboard/controller preview.
5. Changes are saved to your settings when applied.

The key labels follow the active keyboard layout. The physical key code is used for input, so an AZERTY keyboard can show its own labels without changing the emulator's logical button layout.

Use **Export JSON** to download the selected system's bindings. Use **Import JSON** to load a previously exported mapping for the same system. Imports are validated; malformed mappings, unknown actions, duplicate assignments or a file for another selected system are rejected. Use the reset action to restore the default mapping for the selected system.

A connected gamepad is mapped separately from keyboard bindings. The on-screen controller can be used when touch or mouse input is more convenient.

## Display and application preferences

Player display options are saved locally per system. Depending on the selected core, the available options include:

- Scanlines, curvature and blur.
- Integer scaling and display ratio.
- Game Boy palette selection where applicable.
- Device frame and ambient glow.

The application also supports light, dark and system theme selection, and English/French language selection. Volume is adjustable in the player; account-backed settings include volume, CRT filter preference and keyboard bindings. Guest mode keeps settings in localStorage.

## Troubleshooting

| Symptom | What to try |
| --- | --- |
| The file is rejected by the form | Check that the selected system matches the extension and that the file is not empty. |
| The game is rejected after import | The extension is not a compatibility guarantee. Check [the compatibility notes](COMPATIBILITY.md) and try a known-good image for that system. |
| A game is missing on another device | ROMs and saves are local to the browser/device. Import the original ROM again on that device. |
| Import or save fails with a storage error | Free browser storage, remove unused library entries, and retry. |
| A battery save is missing | Confirm that the cartridge supports battery RAM and that you are using the same browser profile and device. |
| A save state cannot be loaded | Use a state created for the same game and a compatible emulator version. |
| A controller key does not work | Check the selected system's mapping in Controls and test it in the preview. |

For a bug report, include the system, file extension, browser/OS, exact steps and any visible error message. Do not attach copyrighted ROMs or private account data.
