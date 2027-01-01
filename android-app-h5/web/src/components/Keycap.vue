<script setup lang="ts">
/**
 * 单个键帽。手感是这个 App 的核心资产，所以这里把物理感做足：
 * 顶部微高光 + 底部 2px 实边模拟键帽侧壁，按下时整体下压 1px 并压掉阴影。
 *
 * 交互（与原版语义一致）：
 *   轻点 = tap（带修饰键锁定）
 *   长按 = 按住不放（hold），再点一次该键或「全松开」解除
 *   长按修饰键 = 直接常驻锁定
 *
 * 连发不在这里：连发由底部工具条上独立的「连发」按钮驱动
 * （按住连发按钮 + 按住某个键 = 该键连发），长按永远等于 hold。
 */
import { ref, computed, onBeforeUnmount } from 'vue'
import type { KeyDef } from '@/lib/keymap'
import { t } from '@/lib/i18n'

const props = defineProps<{
  keydef: KeyDef
  /** 三态锁：0 无 / 1 一次性 / 2 常驻（仅修饰键） */
  lockState?: number
  /** 该键当前是否处于"按住"状态 */
  held?: boolean
  /**
   * 「连发」已武装（底部连发按钮正被按住）。
   * 为 true 时轻按本键 = 立即开始连发，长按语义被临时接管。
   */
  arm?: boolean
  repeatMs?: number
}>()

const emit = defineEmits<{
  (e: 'tap'): void
  (e: 'hold'): void
  (e: 'lock'): void
  (e: 'sticky-lock'): void
  (e: 'repeat'): void
}>()

const pressed = ref(false)
let timer: number | null = null
let repeatTimer: number | null = null
let used = false

const label = computed(() => props.keydef.label)
const shiftLabel = computed(() => props.keydef.shiftLabel ?? '')
const isMod = computed(() => !!props.keydef.mod || props.keydef.code === 0)
const isFn = computed(() => !!props.keydef.fn && !isMod.value)

const lockClass = computed(() => {
  const s = props.lockState ?? 0
  return s === 1 ? 'lock-oneshot' : s === 2 ? 'lock-sticky' : ''
})

function clearTimers() {
  if (timer !== null) { window.clearTimeout(timer); timer = null }
  if (repeatTimer !== null) { window.clearInterval(repeatTimer); repeatTimer = null }
}

function onDown(ev: PointerEvent) {
  if (ev.button !== undefined && ev.button > 0) return
  pressed.value = true
  used = false
  clearTimers()

  // 连发已武装：立刻开始连发，不等 340ms，也不进入 hold
  if (props.arm && !isMod.value) {
    used = true
    emit('repeat')
    repeatTimer = window.setInterval(
      () => emit('repeat'),
      Math.max(20, props.repeatMs ?? 60),
    )
    return
  }

  timer = window.setTimeout(() => {
    used = true
    if (isMod.value) {
      // 长按修饰键 = 直接常驻锁定（与原版一致）
      emit('sticky-lock')
      return
    }
    emit('hold')
  }, 340)
}

function onUp() {
  if (!pressed.value) return
  pressed.value = false
  clearTimers()
  if (used) {
    used = false
    return
  }
  if (isMod.value) emit('lock')
  else emit('tap')
}

function onCancel() {
  pressed.value = false
  clearTimers()
  used = false
}

onBeforeUnmount(clearTimers)
</script>

<template>
  <button
    class="cap"
    :class="[lockClass, { fn: isFn, mod: isMod, held, down: pressed, armed: arm }]"
    :style="{ '--w': keydef.w ?? 1 }"
    @pointerdown="onDown"
    @pointerup="onUp"
    @pointercancel="onCancel"
    @pointerleave="onCancel"
    @contextmenu.prevent
  >
    <span class="sym" v-if="shiftLabel && shiftLabel !== label">{{ shiftLabel }}</span>
    <span class="lbl">{{ t(label) }}</span>
  </button>
</template>

<style scoped>
.cap {
  position: relative;
  flex: var(--w) 1 0;
  min-width: var(--cap-min);
  /* 高度跟随所在行（行按可用空间均分），--cap-h 只兜底 */
  height: 100%;
  min-height: var(--cap-h);
  border-radius: var(--r-cap);
  background: linear-gradient(180deg, var(--cap-top), var(--cap-bot));
  box-shadow: var(--shadow-cap);
  color: var(--cap-text);
  font-size: var(--cap-fs);
  font-weight: 500;
  letter-spacing: -0.005em;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 2px;
  transition: transform 90ms var(--ease-out), box-shadow 90ms var(--ease-out),
              background-color 120ms var(--ease-out), color 120ms var(--ease-out);
  will-change: transform;
  user-select: none;
  -webkit-user-select: none;
}

.cap.fn {
  font-size: calc(var(--cap-fs) * 0.82);
  color: var(--cap-fn-text);
  font-weight: 500;
}

.cap.mod {
  font-size: calc(var(--cap-fs) * 0.86);
  color: var(--cap-fn-text);
}

/* 右上角的 shift 符号，像真键帽的副印字 */
.sym {
  position: absolute;
  top: 3px;
  right: 4px;
  font-size: calc(var(--cap-fs) * 0.62);
  color: var(--cap-fn-text);
  opacity: 0.75;
  line-height: 1;
}
[data-theme="light"] .sym {
  opacity: 0.6;
}

.lbl {
  line-height: 1;
  transform: translateY(0.5px);
}

/* 按下：压 1px，边影消失 */
.cap.down {
  transform: translateY(1.5px);
  box-shadow: 0 0 0 0 var(--cap-edge), 0 1px 2px rgba(0, 0, 0, 0.2);
}

/* 一次性锁定：玫红 */
.cap.lock-oneshot {
  background: linear-gradient(180deg, color-mix(in srgb, var(--danger) 88%, #fff), var(--danger));
  color: #fff;
  box-shadow: 0 2px 0 0 color-mix(in srgb, var(--danger) 55%, #000),
              0 3px 10px color-mix(in srgb, var(--danger) 40%, transparent);
}
.cap.lock-oneshot .lbl { color: #fff; }

/* 常驻锁定：琥珀 */
.cap.lock-sticky {
  background: linear-gradient(180deg, color-mix(in srgb, var(--accent-solid) 92%, #fff), var(--accent-solid));
  color: var(--accent-ink);
  box-shadow: 0 2px 0 0 color-mix(in srgb, var(--accent-solid) 55%, #000),
              0 3px 10px color-mix(in srgb, var(--accent-solid) 40%, transparent);
}
.cap.lock-sticky .lbl { color: var(--accent-ink); font-weight: 600; }

/* 按住不放：青色描边 + 轻微内凹 */
.cap.held {
  background: linear-gradient(180deg, color-mix(in srgb, var(--info) 26%, var(--cap-top)), color-mix(in srgb, var(--info) 16%, var(--cap-bot)));
  box-shadow: inset 0 0 0 1.5px var(--info), 0 1px 3px rgba(0, 0, 0, 0.25);
  color: var(--text);
}

/* 连发已武装：所有键轻微描一道琥珀边，提示「现在按住就是连发」 */
.cap.armed {
  box-shadow: var(--shadow-cap), inset 0 0 0 1px color-mix(in srgb, var(--accent-solid) 45%, transparent);
}
</style>
