<script setup lang="ts">
/**
 * 鼠标页：触摸板沿用原版手势语义（单击=左键、双击=左键双击、
 * 长按拖动=按住左键移动、双指滑动=滚轮），只是把外观做成一块玻璃面板。
 * 触感上做了两层反馈：按下时面板轻微内凹 + 光标涟漪。
 */
import { ref } from 'vue'
import { state, buzz, send, setStatus, log, toast, savePrefs } from '@/state/store'
import { mouseMoveFast } from '@/lib/bridge'
import { t } from '@/lib/i18n'

const pad = ref<HTMLDivElement | null>(null)
const ripple = ref<{ x: number; y: number; id: number } | null>(null)
const holding = ref(false)

let lastX = 0
let lastY = 0
let moved = false
let downAt = 0
let lastTapAt = 0
let longTimer: number | null = null
/** 亚像素残留：高倍率慢速移动时累积到 1 才发，避免被取整吃掉 */
let restX = 0
let restY = 0

function guard(): boolean {
  if (state.ble.ready) return true
  toast(t('先连接 ESP 键盘'), 'err')
  return false
}

function emitMove(dx: number, dy: number) {
  // 方向与手指同向：手上推 = 光标上移。
  const s = state.prefs.touchSens
  // 高倍率下先做亚像素残留，避免慢速微调被 Math.round 吃掉
  const fx = dx * s + restX
  const fy = dy * s + restY
  const mx = Math.round(fx)
  const my = Math.round(fy)
  restX = fx - mx
  restY = fy - my
  // 走快速通道：不序列化、不等回包，纯数值推给原生
  if (mx || my) mouseMoveFast(mx, my)
}

function onDown(e: PointerEvent) {
  const el = pad.value
  if (!el) return
  el.setPointerCapture(e.pointerId)
  const r = el.getBoundingClientRect()
  const px = e.clientX - r.left
  const py = e.clientY - r.top
  ripple.value = { x: px, y: py, id: Date.now() }
  window.setTimeout(() => (ripple.value = null), 460)

  if (!guard()) return
  lastX = e.clientX
  lastY = e.clientY
  moved = false
  downAt = Date.now()

  longTimer = window.setTimeout(() => {
    if (moved) return
    buzz()
    holding.value = true
    send('send', { cmd: 'mpress:1' })
    setStatus(t('左键按住中 · 拖动移动 · 抬起松开'))
    log(t('mpress:1（长按拖动）'))
  }, 420)
}

function onMove(e: PointerEvent) {
  if (!pad.value || !(e.buttons > 0 || e.pointerType === 'touch')) return

  // 关键：WebView 会把多个触控采样点合并进一个 pointermove（跟渲染帧走，约 60Hz）。
  // 只取 e.clientX 等于把中间轨迹全丢了 —— 表现为光标从一个点"跳"到下一个点，
  // 也就是用户说的"断续跳动、像掉帧"。getCoalescedEvents() 能拿到被合并的原始采样，
  // 触屏通常 120–240Hz，逐点推送后轨迹才连续。
  const evts = typeof (e as any).getCoalescedEvents === 'function'
    ? (e as any).getCoalescedEvents()
    : null

  let px = lastX
  let py = lastY
  if (evts && evts.length) {
    for (const ce of evts) {
      const dx = ce.clientX - px
      const dy = ce.clientY - py
      if (Math.abs(dx) + Math.abs(dy) >= 0.6) {
        if (!moved && Math.abs(dx) + Math.abs(dy) > 2) {
          moved = true
          if (longTimer !== null) { window.clearTimeout(longTimer); longTimer = null }
        }
        emitMove(dx, dy)
      }
      px = ce.clientX
      py = ce.clientY
    }
  } else {
    const dx = e.clientX - px
    const dy = e.clientY - py
    if (Math.abs(dx) + Math.abs(dy) >= 0.6) {
      if (!moved && Math.abs(dx) + Math.abs(dy) > 2) {
        moved = true
        if (longTimer !== null) { window.clearTimeout(longTimer); longTimer = null }
      }
      emitMove(dx, dy)
    }
    px = e.clientX
    py = e.clientY
  }

  lastX = px
  lastY = py
}

function onUp() {
  if (longTimer !== null) {
    window.clearTimeout(longTimer)
    longTimer = null
  }
  if (holding.value) {
    holding.value = false
    if (send('send', { cmd: 'mrelease:1' })) log('mrelease:1')
    return
  }
  if (!moved) releaseHeld()
  if (!moved && guard()) {
    const now = Date.now()
    buzz()
    if (now - lastTapAt < 300) {
      if (send('send', { cmd: 'mclick:1' })) log(t('mclick:1（双击）'))
    } else {
      if (send('send', { cmd: 'mclick:1' })) log('mclick:1')
    }
    lastTapAt = now
    setStatus(t('左键单击'))
  }
}

function releaseHeld() {
  const idle = 0
  void idle
}

// 双指滚轮：用轮事件近似，双指滑动在 WebView 里也能收到 wheel
function onWheel(e: WheelEvent) {
  if (!guard()) return
  e.preventDefault()
  const w = e.deltaY < 0 ? 2 : -2
  send('send', { cmd: `mwheel:${w}` })
}

function click(btn: number) {
  if (!guard()) return
  buzz()
  if (send('send', { cmd: `mclick:${btn}` })) log(`mclick:${btn}`)
}

function press(btn: number) {
  if (!guard()) return
  buzz()
  if (send('send', { cmd: `mpress:${btn}` })) log(`mpress:${btn}`)
}

function release(btn: number) {
  if (!guard()) return
  if (send('send', { cmd: `mrelease:${btn}` })) log(`mrelease:${btn}`)
}

function wheel(w: number) {
  if (!guard()) return
  buzz()
  if (send('send', { cmd: `mwheel:${w}` })) log(`mwheel:${w}`)
}
</script>

<template>
  <div class="page">
    <div
      ref="pad"
      class="pad"
      :class="{ live: state.ble.ready, down: holding }"
      @pointerdown="onDown"
      @pointermove="onMove"
      @pointerup="onUp"
      @pointercancel="onUp"
      @wheel.prevent="onWheel"
      @contextmenu.prevent
    >
      <div v-if="ripple" class="ripple" :style="{ left: ripple.x + 'px', top: ripple.y + 'px' }"></div>

      <div class="pad-hint">
        <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
          <rect x="7" y="2.5" width="10" height="19" rx="5" stroke="currentColor" stroke-width="1.6" />
          <path d="M12 6.5v3" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" />
        </svg>
        <p class="t1">{{ t('触摸板') }}</p>
        <p class="t2 mono">
          {{ t('单击 = 左键 · 双击 = 双击') }}<br />
          {{ t('长按 0.4s 拖动 = 按住左键移动') }}<br />
          {{ t('双指滑动 = 滚轮') }}
        </p>
      </div>
    </div>

    <div class="bottom">
      <div class="buttons">
        <button class="mbtn" @click="click(1)">{{ t('左键') }}</button>
        <button class="mbtn" @click="click(2)">{{ t('右键') }}</button>
        <button class="mbtn" @click="click(4)">{{ t('中键') }}</button>
      </div>
      <div class="buttons">
        <button class="mbtn small" @click="wheel(2)">{{ t('滚轮 ↑') }}</button>
        <button class="mbtn small" @click="wheel(-2)">{{ t('滚轮 ↓') }}</button>
        <button class="mbtn small danger" @click="release(1); release(2); release(4)">{{ t('全松开') }}</button>
      </div>

      <div class="sens">
        <span class="eyebrow">{{ t('灵敏度') }}</span>
        <input
          v-model.number="state.prefs.touchSens"
          class="range"
          type="range"
          min="1"
          max="20"
          step="0.1"
          @change="savePrefs(); buzz()"
        />
        <span class="mono val">{{ state.prefs.touchSens.toFixed(1) }}×</span>
      </div>
    </div>
  </div>
</template>

<style scoped>
.page {
  flex: 1;
  min-height: 0;
  /* 鼠标页没有悬浮工具条，底部只需避开 Dock（63px + 安全区） */
  padding: 0 var(--s4);
  padding-bottom: calc(var(--inset-bottom) + 74px);
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}

.pad {
  position: relative;
  flex: 1;
  min-height: 200px;
  border-radius: var(--r-card);
  background:
    radial-gradient(120% 90% at 50% 0%, color-mix(in srgb, var(--info) 7%, transparent), transparent 62%),
    var(--surface);
  border: 1px solid var(--hairline);
  box-shadow: var(--shadow-card);
  display: grid;
  place-items: center;
  overflow: hidden;
  touch-action: none;
  transition: transform 120ms var(--ease-out), box-shadow 140ms var(--ease-out),
              border-color 140ms var(--ease-out);
  user-select: none;
  -webkit-user-select: none;
}
.pad.live {
  border-color: color-mix(in srgb, var(--info) 26%, var(--hairline));
}
.pad.down {
  transform: scale(0.994);
  box-shadow: inset 0 2px 14px rgba(0, 0, 0, 0.22);
}

.ripple {
  position: absolute;
  width: 24px;
  height: 24px;
  margin: -12px 0 0 -12px;
  border-radius: 50%;
  background: color-mix(in srgb, var(--info) 34%, transparent);
  pointer-events: none;
  animation: ripple 460ms var(--ease-out) forwards;
}
@keyframes ripple {
  from { transform: scale(0.4); opacity: 0.85; }
  to { transform: scale(6); opacity: 0; }
}

.pad-hint {
  text-align: center;
  color: var(--text-faint);
  padding: var(--s5);
  pointer-events: none;
}
.pad-hint svg {
  width: 30px;
  height: 30px;
  opacity: 0.5;
  margin-bottom: 8px;
}
.pad-hint .t1 {
  margin: 0 0 6px;
  font-size: 13px;
  font-weight: 600;
  color: var(--text-dim);
  letter-spacing: 0.02em;
}
.pad-hint .t2 {
  margin: 0;
  font-size: 10.5px;
  line-height: 1.85;
  letter-spacing: 0.02em;
}

.bottom {
  display: flex;
  flex-direction: column;
  gap: 8px;
  flex: none;
  /* 触摸板吃掉剩余高度，按钮组贴着它下沿，不再在底部留一大块空 */
  margin-top: auto;
}
.buttons {
  display: flex;
  gap: 8px;
}
.mbtn {
  flex: 1;
  height: 46px;
  border-radius: var(--r-chip);
  background: linear-gradient(180deg, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--hairline);
  box-shadow: var(--shadow-cap);
  font-size: 13px;
  font-weight: 600;
  transition: transform 90ms var(--ease-out);
}
.mbtn:active { transform: translateY(1.5px); }
.mbtn.small { height: 40px; font-size: 12px; font-weight: 500; color: var(--text-dim); }
.mbtn.danger {
  color: var(--danger);
  border-color: color-mix(in srgb, var(--danger) 30%, transparent);
}

.sens {
  display: flex;
  align-items: center;
  gap: var(--s3);
  padding: 10px var(--s4);
  border-radius: var(--r-chip);
  background: var(--surface);
  border: 1px solid var(--hairline);
}
.range {
  flex: 1;
  -webkit-appearance: none;
  appearance: none;
  height: 3px;
  border-radius: 2px;
  background: var(--hairline-strong);
  outline: none;
}
.range::-webkit-slider-thumb {
  -webkit-appearance: none;
  width: 18px;
  height: 18px;
  border-radius: 50%;
  background: var(--accent-solid);
  box-shadow: 0 0 0 4px var(--accent-soft);
}
.val {
  font-size: 11.5px;
  color: var(--text-dim);
  min-width: 34px;
  text-align: right;
}
</style>
