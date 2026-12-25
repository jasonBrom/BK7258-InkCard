import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'
import tailwindcss from '@tailwindcss/vite'

export default defineConfig({
  base: './',
  plugins: [react(), tailwindcss()],
  build: {target:'es2022', assetsInlineLimit: 512, chunkSizeWarningLimit: 720},
  server: {host: '127.0.0.1', fs: {allow: ['.', '../docs/assets/screens', '../examples/lights', '../examples/summit', '../examples/frame']}},
})
