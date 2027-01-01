<script setup lang="ts">
/**
 * 底部 Dock：6 个页签。选中态的背景块会滑动过去（不是各自淡入），
 * 这是整套动效里唯一"跟随"的元件，用来强化"工具栏"的物理感。
 *
 * 键鼠是主功能，手柄/遥控是 USB HID 复合设备新增的两个外设面板，
 * 顺序上贴着"鼠标"放，避免用户来回横跳。
 */
import { computed } from 'vue'
import { state, buzz, type Page } from '@/state/store'
import { t as tr } from '@/lib/i18n'

const tabs: { id: Page; label: string; icon: string }[] = [
  { id: 'keyboard', label: '键盘', icon: 'keyboard' },
  { id: 'mouse', label: '鼠标', icon: 'mouse' },
  { id: 'gamepad', label: '手柄', icon: 'gamepad' },
  { id: 'remote', label: '遥控', icon: 'remote' },
  { id: 'led', label: '灯光', icon: 'led' },
  { id: 'settings', label: '设置', icon: 'gear' },
]

const index = computed(() => Math.max(0, tabs.findIndex((t) => t.id === state.page)))

function go(p: Page) {
  if (p === state.page) return
  buzz()
  state.page = p
}
</script>

<template>
  <nav class="dock-wrap">
    <div class="dock">
      <div class="thumb" :style="{ transform: `translateX(${index * 100}%)` }" aria-hidden="true"></div>
      <button
        v-for="t in tabs"
        :key="t.id"
        class="tab"
        :class="{ on: state.page === t.id }"
        @click="go(t.id)"
      >
        <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
          <template v-if="t.icon === 'keyboard'">
            <rect x="2.5" y="6" width="19" height="12" rx="3" stroke="currentColor" stroke-width="1.8" />
            <path d="M6 10h.01M9.5 10h.01M13 10h.01M16.5 10h.01M6 13.5h.01M16.5 13.5h.01M9 13.6h6"
                  stroke="currentColor" stroke-width="1.8" stroke-linecap="round" />
          </template>
          <template v-else-if="t.icon === 'mouse'">
            <rect x="6" y="2.5" width="12" height="19" rx="6" stroke="currentColor" stroke-width="1.8" />
            <path d="M12 7v4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" />
          </template>
          <!-- 手柄：机身 + 十字 + 两颗面键 -->
          <template v-else-if="t.icon === 'gamepad'">
            <path d="M7.2 8h9.6c1.5 0 2.6 1.1 3 2.6l1 4.2c.4 1.7-.9 3.2-2.6 3.2-.9 0-1.7-.5-2.2-1.2l-1.4-2h-6.2l-1.4 2c-.5.7-1.3 1.2-2.2 1.2-1.7 0-3-1.5-2.6-3.2l1-4.2C4.6 9.1 5.7 8 7.2 8z"
                  stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" />
            <path d="M8 13h2.4M9.2 11.8v2.4" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" />
            <circle cx="15.6" cy="12.2" r=".9" fill="currentColor" />
            <circle cx="17.4" cy="14" r=".9" fill="currentColor" />
          </template>
          <!-- 遥控器：竖机身 + 电源点 + 十字 -->
          <template v-else-if="t.icon === 'remote'">
            <rect x="8" y="2.5" width="8" height="19" rx="3.2" stroke="currentColor" stroke-width="1.8" />
            <circle cx="12" cy="6" r="1.1" fill="currentColor" />
            <path d="M12 11v2M10.5 12v1M13.5 12v1M12 14.6v.9"
                  stroke="currentColor" stroke-width="1.5" stroke-linecap="round" />
            <path d="M9.6 18.4h4.8" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" />
          </template>
          <template v-else-if="t.icon === 'led'">
            <path d="M9 17.5h6M10 20.5h4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" />
            <path d="M12 3a6.5 6.5 0 00-3.7 11.85V17h7.4v-2.15A6.5 6.5 0 0012 3z"
                  stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" />
          </template>
          <template v-else>
            <circle cx="12" cy="12" r="3" stroke="currentColor" stroke-width="1.8" />
            <path d="M12 2.8v2.2M12 19v2.2M4.9 4.9l1.6 1.6M17.5 17.5l1.6 1.6M2.8 12H5M19 12h2.2M4.9 19.1l1.6-1.6M17.5 6.5l1.6-1.6"
                  stroke="currentColor" stroke-width="1.7" stroke-linecap="round" />
          </template>
        </svg>
        <span>{{ tr(t.label) }}</span>
      </button>
    </div>
  </nav>
</template>

<style scoped>
.dock-wrap {
  flex: none;
  padding: var(--s2) var(--s4);
  /* 底部预留状态条高度（22px）+ 呼吸间距，避免 Dock 压住状态条 */
  padding-bottom: calc(var(--inset-bottom) + 28px);
  background: linear-gradient(to top, var(--bg) 55%, transparent);
}

.dock {
  position: relative;
  display: grid;
  grid-template-columns: repeat(6, 1fr);
  padding: 5px;
  border-radius: var(--r-pill);
  background: var(--surface);
  border: 1px solid var(--hairline);
  box-shadow: var(--shadow-card);
}

.thumb {
  position: absolute;
  top: 5px;
  left: 5px;
  width: calc((100% - 10px) / 6);
  bottom: 5px;
  border-radius: var(--r-pill);
  background: var(--surface-3);
  transition: transform var(--t-page) var(--ease-spring);
  will-change: transform;
}

.tab {
  position: relative;
  z-index: 1;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 3px;
  padding: 7px 0 6px;
  color: var(--text-faint);
  transition: color var(--t-micro) var(--ease-out);
  min-width: 0;
}
.tab svg {
  width: 20px;
  height: 20px;
  transition: transform var(--t-micro) var(--ease-spring);
  flex: none;
}
.tab span {
  font-size: 10.5px;
  letter-spacing: 0.02em;
  font-weight: 500;
  white-space: nowrap;
}
.tab.on {
  color: var(--text);
}
.tab.on svg {
  transform: translateY(-1px) scale(1.04);
}
.tab.on span {
  color: var(--accent);
  font-weight: 600;
}

/* 极窄屏（<340px）：6 个页签会挤，字号略缩一档 */
@media (max-width: 340px) {
  .tab span { font-size: 9.5px; }
  .tab svg { width: 18px; height: 18px; }
}
</style>
