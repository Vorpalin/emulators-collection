import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
import tailwindcss from '@tailwindcss/vite';

export default defineConfig({
  // Relative asset URLs let the build run from file:// in Electron as well as
  // from any static web host.
  base: './',
  plugins: [react(), tailwindcss()],
  build: {
    outDir: 'dist-standalone',
    emptyOutDir: true,
    rollupOptions: {
      input: 'origins.html',
    },
  },
});
