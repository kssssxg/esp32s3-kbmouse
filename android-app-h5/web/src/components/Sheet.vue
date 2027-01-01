<script setup lang="ts">
/**
 * 通用弹层：底部抽屉（手机）/ 居中卡片（宽屏）。
 * 用 <dialog> 语义 + 手动控制，保证返回键与焦点行为可预期。
 */
import { watch, ref } from 'vue'
import { t } from '@/lib/i18n'

const props = defineProps<{ open: boolean; title?: string }>()
const emit = defineEmits<{ (e: 'close'): void }>()
const el = ref<HTMLDivElement | null>(null)

watch(
  () => props.open,
  (v) => {
    document.body.style.overflow = v ? 'hidden' : ''
  },
)
</script>

<template>
  <transition name="scrim">
    <div v-if="open" class="scrim" @click.self="emit('close')">
      <div ref="el" class="sheet" role="dialog" aria-modal="true">
        <div class="grip" aria-hidden="true"></div>
        <header v-if="title || $slots.header" class="head">
          <slot name="header">
            <h2>{{ title }}</h2>
          </slot>
          <button class="x" :aria-label="t('关闭')" @click="emit('close')">
            <svg viewBox="0 0 24 24" fill="none">
              <path d="M7 7l10 10M17 7L7 17" stroke="currentColor" stroke-width="2" stroke-linecap="round" />
            </svg>
          </button>
        </header>
        <div class="body scroll-y">
          <slot />
        </div>
      </div>
    </div>
  </transition>
</template>

<style scoped>
.scrim {
  position: fixed;
  inset: 0;
  z-index: 60;
  background: var(--scrim);
  display: flex;
  align-items: flex-end;
  justify-content: center;
  padding: 0;
}

.sheet {
  width: 100%;
  max-width: 560px;
  max-height: 86vh;
  display: flex;
  flex-direction: column;
  background: var(--surface);
  border: 1px solid var(--hairline);
  border-bottom: 0;
  border-radius: var(--r-sheet) var(--r-sheet) 0 0;
  box-shadow: var(--shadow-sheet);
  padding-bottom: var(--s4);
}

@media (min-width: 720px) {
  .scrim { align-items: center; padding: var(--s6); }
  .sheet {
    border-radius: var(--r-sheet);
    border-bottom: 1px solid var(--hairline);
    max-height: 80vh;
  }
}

.grip {
  width: 38px;
  height: 4px;
  border-radius: 2px;
  background: var(--hairline-strong);
  margin: 8px auto 0;
  flex: none;
}
@media (min-width: 720px) {
  .grip { display: none; }
}

.head {
  display: flex;
  align-items: center;
  gap: var(--s3);
  padding: var(--s4) var(--s5) var(--s2);
  flex: none;
}
.head h2 {
  margin: 0;
  font-size: 16px;
  font-weight: 650;
  letter-spacing: -0.02em;
  flex: 1;
}

.x {
  width: 32px;
  height: 32px;
  border-radius: var(--r-pill);
  background: var(--surface-2);
  color: var(--text-dim);
  display: grid;
  place-items: center;
  flex: none;
}
.x svg { width: 16px; height: 16px; }

.body {
  padding: var(--s2) var(--s5) 0;
  flex: 1;
}

.scrim-enter-active,
.scrim-leave-active {
  transition: opacity var(--t-sheet) var(--ease-out);
}
.scrim-enter-active .sheet,
.scrim-leave-active .sheet {
  transition: transform var(--t-sheet) var(--ease-spring), opacity var(--t-sheet) var(--ease-out);
}
.scrim-enter-from,
.scrim-leave-to {
  opacity: 0;
}
.scrim-enter-from .sheet,
.scrim-leave-to .sheet {
  transform: translateY(24px) scale(0.985);
  opacity: 0;
}
</style>
