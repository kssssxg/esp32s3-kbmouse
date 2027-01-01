import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'
import { fileURLToPath, URL } from 'node:url'

// 产物直接落进 Android assets，离线可用；
// base 用相对路径，既能被 WebViewAssetLoader 加载，也能本地 preview。
export default defineConfig({
  base: './',
  plugins: [vue()],
  resolve: {
    alias: { '@': fileURLToPath(new URL('./src', import.meta.url)) },
  },
  build: {
    outDir: '../app/src/main/assets/www',
    emptyOutDir: true,
    target: 'chrome90',
    cssTarget: 'chrome90',
    assetsInlineLimit: 0,
    rollupOptions: {
      output: {
        entryFileNames: 'app.js',
        chunkFileNames: 'chunk-[name].js',
        assetFileNames: (info) => {
          const n = info.name || ''
          if (n.endsWith('.css')) return 'app.css'
          return 'assets/[name][extname]'
        },
      },
    },
  },
  server: { host: '127.0.0.1', port: 5178 },
  preview: { host: '127.0.0.1', port: 4178 },
})
