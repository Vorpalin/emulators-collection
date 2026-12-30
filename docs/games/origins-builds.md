# PortalByte Origins builds

## Website catalogue

The main web build includes both the PortalByte application and the dedicated
`origins.html` entry. The CI WASM build must run first and copy
`origins.js` and `origins.wasm` into `web/src/wasm/`.

## Standalone HTML5

From `web/`, run:

```sh
npm run build:standalone
npm run preview:standalone
```

The static game is written to `web/dist-standalone/`. It uses relative asset
URLs so it can be hosted from a subdirectory or loaded by the desktop shell.
The generated `origins.js` and `origins.wasm` files must be present in
`web/src/wasm/` before building.

## Electron desktop

From the repository root:

```sh
cd desktop/electron
npm install
npm start
```

To package the application for the current operating system:

```sh
npm run dist
```

The Electron window loads the standalone HTML5 build and keeps Node integration
disabled, context isolation enabled, and Chromium sandboxing enabled. Save data
continues to use the browser IndexedDB API within Electron's persistent profile.

Builds are platform-specific. Produce Windows, Linux, and macOS installers on
their respective CI runners; cross-compilation is not assumed.
