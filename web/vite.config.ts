import { defineConfig, loadEnv } from 'vite';
import react from '@vitejs/plugin-react';
import tailwindcss from '@tailwindcss/vite';
import { pwaPlugin } from './vite-pwa.ts';

export default defineConfig(({ mode }) => {
  const env = loadEnv(mode, '.', 'VITE_');
  const apiOrigin = env.VITE_DEV_API_ORIGIN || 'http://localhost:8787';

  return {
    base: env.VITE_BASE || '/',
    plugins: [react(), tailwindcss(), pwaPlugin()],
    // Keep the game preview as a real build entry so the catalogue route can embed it.
    build: {
      rollupOptions: {
        input: {
          main: 'index.html',
          origins: 'origins.html',
        },
      },
    },
    server: {
      // Forward API/authentication and OAuth discovery requests to the local
      // Worker instead of letting Vite serve the frontend fallback page.
      proxy: {
        '/api': { target: apiOrigin },
        '/.well-known': { target: apiOrigin },
      },
    },
  };
});
