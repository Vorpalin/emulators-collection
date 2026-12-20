import { defineConfig, loadEnv } from 'vite';
import react from '@vitejs/plugin-react';
import tailwindcss from '@tailwindcss/vite';
import { pwaPlugin } from './vite-pwa.ts';

export default defineConfig(({ mode }) => {
  const env = loadEnv(mode, '.', 'VITE_');
  return {
    base: env.VITE_BASE || '/',
    plugins: [react(), tailwindcss(), pwaPlugin()],
    server: {
      // Forward /api to the local Worker (`npm run dev` in cloud/) so that
      // authentication requests do not fall back to index.html.
      proxy: {
        '/api': { target: env.VITE_DEV_API_ORIGIN || 'http://localhost:8787' },
      },
    },
  };
});
