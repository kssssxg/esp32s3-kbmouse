<script setup lang="ts">
/**
 * 应用外壳：状态栏胶囊 + 页面 + Dock + 控制台抽屉 + Toast。
 * 宽屏（≥900px）时变成"左导轨 + 主区"的控制台式布局。
 */
import { computed } from 'vue'
import StatusRail from '@/components/StatusRail.vue'
import Dock from '@/components/Dock.vue'
import ConfigConflictSheet from '@/components/ConfigConflictSheet.vue'
import KeyboardPage from '@/pages/KeyboardPage.vue'
import MousePage from '@/pages/MousePage.vue'
import GamepadPage from '@/pages/GamepadPage.vue'
import RemotePage from '@/pages/RemotePage.vue'
import LedPage from '@/pages/LedPage.vue'
import SettingsPage from '@/pages/SettingsPage.vue'
import { state, resolvedDark } from '@/state/store'
import { t } from '@/lib/i18n'

const pages = {
  keyboard: KeyboardPage,
  mouse: MousePage,
  gamepad: GamepadPage,
  remote: RemotePage,
  led: LedPage,
  settings: SettingsPage,
} as const

const current = computed(() => pages[state.page])
</script>

<template>
  <div class="shell" :class="{ dark: resolvedDark }">
    <div class="stage">
      <StatusRail />

      <transition name="page" mode="out-in">
        <component :is="current" :key="state.page" />
      </transition>

      <Dock />
    </div>

    <!-- 控制台：可上拉查看发送日志 -->
    <transition name="console">
      <div v-if="state.consoleOpen" class="console">
        <div class="console-head">
          <span class="eyebrow">{{ t('控制台') }}</span>
          <button class="close" @click="state.consoleOpen = false">{{ t('收起') }}</button>
        </div>
        <div class="console-body scroll-y">
          <p v-for="l in state.logs" :key="l.id" class="line mono" :class="l.kind">
            <span class="at">{{ l.at }}</span>{{ l.text }}
          </p>
          <p v-if="!state.logs.length" class="empty mono">{{ t('暂无日志') }}</p>
        </div>
      </div>
    </transition>

    <!-- 底部状态条：单行状态 + 控制台入口 -->
    <button class="statusline" @click="state.consoleOpen = !state.consoleOpen">
      <span class="dot" :class="{ on: state.ble.ready }"></span>
      <span class="txt">{{ state.status }}</span>
      <span class="cn mono">{{ state.logs.length }}</span>
    </button>

    <transition name="toast">
      <div v-if="state.toast" class="toast" :class="state.toast.kind">
        {{ state.toast.text }}
      </div>
    </transition>

    <!-- 配置冲突弹窗（设备与手机配置不一致时） -->
    <ConfigConflictSheet />
  </div>
</template>

<style scoped>
.shell {
  position: relative;
  height: 100%;
  display: flex;
  flex-direction: column;
  background: var(--bg);
  overflow: hidden;
}

.stage {
  position: relative;
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
  max-width: 1100px;
  width: 100%;
  margin: 0 auto;
}

/* 宽屏：整体加一点内边距，键盘区不至于贴边 */
@media (min-width: 720px) {
  .stage {
    padding: 0 var(--s5);
  }
}

/* ---------- 控制台 ---------- */
.console {
  position: absolute;
  left: 0;
  right: 0;
  bottom: calc(var(--inset-bottom) + 22px);
  max-height: 46vh;
  display: flex;
  flex-direction: column;
  background: var(--surface);
  border-top: 1px solid var(--hairline);
  box-shadow: 0 -8px 32px rgba(0, 0, 0, 0.28);
  z-index: 40;
  padding: 0 var(--s4);
}
.console-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: var(--s3) 0 var(--s2);
  flex: none;
}
.close {
  font-size: 11.5px;
  color: var(--accent);
}
.console-body {
  padding-bottom: var(--s3);
}
.line {
  margin: 0;
  font-size: 10.5px;
  line-height: 1.85;
  color: var(--text-dim);
  display: flex;
  gap: 8px;
}
.line .at {
  color: var(--text-faint);
  flex: none;
  opacity: 0.7;
}
.line.err { color: var(--danger); }
.line.in { color: var(--ok); }
.empty {
  font-size: 10.5px;
  color: var(--text-faint);
  margin: 0;
  padding: var(--s3) 0;
}

.console-enter-active,
.console-leave-active {
  transition: opacity var(--t-page) var(--ease-out), transform var(--t-page) var(--ease-out);
}
.console-enter-from,
.console-leave-to {
  opacity: 0;
  transform: translateY(12px);
}

/* ---------- 底部状态条 ---------- */
.statusline {
  position: absolute;
  left: 0;
  right: 0;
  bottom: 0;
  height: calc(var(--inset-bottom) + 22px);
  padding: 0 var(--s4);
  padding-bottom: var(--inset-bottom);
  display: flex;
  align-items: center;
  gap: 7px;
  background: var(--bg-sunken);
  border-top: 1px solid var(--hairline);
  font-size: 10.5px;
  color: var(--text-faint);
  z-index: 45;
  text-align: left;
}
.statusline .dot {
  width: 5px;
  height: 5px;
  border-radius: 50%;
  background: var(--text-faint);
  flex: none;
}
.statusline .dot.on {
  background: var(--ok);
  box-shadow: 0 0 6px var(--ok);
}
.statusline .txt {
  flex: 1;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.statusline .cn {
  font-size: 9.5px;
  opacity: 0.8;
}

/* ---------- Toast ---------- */
.toast {
  position: absolute;
  left: 50%;
  bottom: calc(var(--inset-bottom) + 44px);
  transform: translateX(-50%);
  max-width: calc(100% - 48px);
  padding: 10px 16px;
  border-radius: var(--r-pill);
  background: var(--surface-3);
  border: 1px solid var(--hairline-strong);
  color: var(--text);
  font-size: 12.5px;
  box-shadow: 0 8px 28px rgba(0, 0, 0, 0.34);
  z-index: 80;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.toast.ok { border-color: color-mix(in srgb, var(--ok) 40%, transparent); }
.toast.err {
  border-color: color-mix(in srgb, var(--danger) 42%, transparent);
  color: color-mix(in srgb, var(--danger) 82%, var(--text));
}

.toast-enter-active,
.toast-leave-active {
  transition: opacity 180ms var(--ease-out), transform 180ms var(--ease-spring);
}
.toast-enter-from,
.toast-leave-to {
  opacity: 0;
  transform: translate(-50%, 8px) scale(0.96);
}
</style>
