<script setup lang="ts">
/**
 * 手柄页 —— 按实体手柄的布局排布，横屏优先。
 *
 * 版面（横屏时左右两大块）：
 *   左：LT/LB ─────── 左摇杆 ─────── 十字键
 *   右：RT/RB ─────── 右摇杆 ─────── 面键(A/B/X/Y)
 *   中间：Back / Guide / Start 竖排 + 参数开关
 *
 * 竖屏时自动折成「上半手柄 / 下半参数」两段。
 *
 * 交互：
 *   - 摇杆 pointer + getCoalescedEvents，16ms 合并，对齐固件 50Hz；抬手 120ms 软回中
 *   - 按钮按下/抬起立即发，不走合并
 *   - 十字键 3×3 网格可拖动 + 斜向
 *   - 扳机可拖动填充，也可点击一触到底
 */
import { computed, onBeforeUnmount, ref } from 'vue'
import { state, buzz, log, toast, savePrefs } from '@/state/store'
import { setPadFrame, padPress, padRelease, padReset, flushPad } from '@/state/store'
import { GAMEPAD_BUTTONS, HAT_DIRS, HAT_CENTER, AXIS_CENTER } from '@/lib/deviceMap'
import { t } from '@/lib/i18n'

function guard(): boolean {
  if (!state.ble.ready) {
    toast(t('先连接 ESP 键盘'), 'err')
    return false
  }
  // ⚠️ 不再用 padOk 当硬护栏。
  //    padOk 只是"固件回执确认过"，没确认不代表不能用：
  //    以前拿它挡按钮，结果摇杆能动、按钮全废。现在只要求"已连接"，
  //    固件真不支持时它会回 err:unknown，控制台里能看到。
  return true
}
/** 只在"已连接"时启用控件；padOk 只影响顶部提示，不挡操作 */
const ready = computed(() => state.ble.ready)

// ==================== 左摇杆 ====================
const stickEl = ref<HTMLDivElement | null>(null)
const knob = ref({ x: 0, y: 0 })
const stickActive = ref(false)
let centerTween: number | null = null

const axisToByte = (v: number) => Math.round(AXIS_CENTER + v * 127)

function stickFromEvent(e: PointerEvent) {
  const el = stickEl.value
  if (!el) return
  const r = el.getBoundingClientRect()
  const cx = r.left + r.width / 2
  const cy = r.top + r.height / 2
  const rad = Math.min(r.width, r.height) / 2
  let dx = (e.clientX - cx) / rad
  let dy = (e.clientY - cy) / rad
  const len = Math.hypot(dx, dy)
  if (len > 1) { dx /= len; dy /= len }
  const dead = state.prefs.padDead
  const mag = Math.hypot(dx, dy)
  if (mag < dead) { dx = 0; dy = 0 }
  else if (mag > 0) {
    const k = (mag - dead) / (1 - dead)
    dx = (dx / mag) * k
    dy = (dy / mag) * k
  }
  const sens = state.prefs.padSens / 6
  const gain = (v: number) => Math.max(-1, Math.min(1, v * Math.min(2, sens)))
  knob.value = { x: dx, y: dy }
  state.pad.x = axisToByte(gain(dx))
  state.pad.y = axisToByte(gain(dy))
  setPadFrame()
}

function onStickDown(e: PointerEvent) {
  if (!guard()) return
  ;(e.currentTarget as HTMLElement).setPointerCapture(e.pointerId)
  stickActive.value = true
  if (centerTween !== null) { window.clearInterval(centerTween); centerTween = null }
  stickFromEvent(e)
  buzz()
}

function onStickMove(e: PointerEvent) {
  if (!stickActive.value) return
  const evts = typeof (e as any).getCoalescedEvents === 'function'
    ? (e as any).getCoalescedEvents()
    : null
  if (evts && evts.length) stickFromEvent(evts[evts.length - 1])
  else stickFromEvent(e)
}

function onStickUp() {
  if (!stickActive.value) return
  stickActive.value = false
  const from = { ...knob.value }
  const t0 = performance.now()
  const dur = 120
  if (centerTween !== null) window.clearInterval(centerTween)
  centerTween = window.setInterval(() => {
    const p = Math.min(1, (performance.now() - t0) / dur)
    const k = 1 - Math.pow(1 - p, 3)
    knob.value = { x: from.x * (1 - k), y: from.y * (1 - k) }
    state.pad.x = axisToByte(knob.value.x)
    state.pad.y = axisToByte(knob.value.y)
    setPadFrame()
    if (p >= 1) {
      window.clearInterval(centerTween!)
      centerTween = null
      knob.value = { x: 0, y: 0 }
      state.pad.x = AXIS_CENTER
      state.pad.y = AXIS_CENTER
      flushPad(true)
    }
  }, 16)
}

const knobStyle = computed(() => ({
  transform: `translate(calc(-50% + ${knob.value.x * 28}px), calc(-50% + ${knob.value.y * 28}px))`,
}))

onBeforeUnmount(() => {
  if (centerTween !== null) window.clearInterval(centerTween)
  centerTween = null
})

// ==================== 按钮 ====================
const btnHeld = ref<Set<number>>(new Set())
const syncHeld = () => { btnHeld.value = new Set(btnHeld.value) }

function onBtnDown(bit: number) {
  if (!guard()) return
  btnHeld.value.add(bit)
  syncHeld()
  padPress(bit)
}

function onBtnUp(bit: number) {
  if (!btnHeld.value.has(bit)) return
  btnHeld.value.delete(bit)
  syncHeld()
  padRelease(bit)
}

function releaseAllBtns() {
  for (const b of Array.from(btnHeld.value)) padRelease(b)
  btnHeld.value = new Set()
}

const byLabel = (l: string) => GAMEPAD_BUTTONS.find((b) => b.label === l)!
const faceBtns = computed(() => [byLabel('Y'), byLabel('X'), byLabel('B'), byLabel('A')])
const btnLS = computed(() => byLabel('LS'))
const btnRS = computed(() => byLabel('RS'))
const centerBtns = computed(() =>
  GAMEPAD_BUTTONS.filter((b) => b.slot === 'center').sort((a, b) => a.bit - b.bit))

// ==================== 十字键 ====================
const dpadEl = ref<HTMLDivElement | null>(null)
const hatHeld = ref<number | null>(null)
let dpadActive = false

function hatFromPoint(clientX: number, clientY: number): number {
  const el = dpadEl.value
  if (!el) return HAT_CENTER
  const r = el.getBoundingClientRect()
  const dx = clientX - (r.left + r.width / 2)
  const dy = clientY - (r.top + r.height / 2)
  const dist = Math.hypot(dx, dy) / (Math.min(r.width, r.height) / 2)
  if (dist < 0.28) return HAT_CENTER
  const ang = Math.atan2(dy, dx)
  const idx = Math.round((((ang * 180) / Math.PI + 360) % 360) / 45) % 8
  // atan2: 0°=右 → 2(右) 1=右下 → 3 2=下 → 4 3=左下 → 5 4=左 → 6 5=左上 → 7 6=上 → 0 7=右上 → 1
  const map = [2, 3, 4, 5, 6, 7, 0, 1]
  return map[idx]
}

function applyHat(v: number) {
  if (hatHeld.value === v) return
  hatHeld.value = v
  state.pad.hat = v
  buzz()
  flushPad(true)
}

function onDpadDown(e: PointerEvent) {
  if (!guard()) return
  ;(e.currentTarget as HTMLElement).setPointerCapture(e.pointerId)
  dpadActive = true
  applyHat(hatFromPoint(e.clientX, e.clientY))
}
function onDpadMove(e: PointerEvent) {
  if (!dpadActive) return
  applyHat(hatFromPoint(e.clientX, e.clientY))
}
function onDpadUp() {
  if (!dpadActive) return
  dpadActive = false
  hatHeld.value = null
  state.pad.hat = HAT_CENTER
  flushPad(true)
}

// ==================== 右摇杆 ====================
function onRightStickZ(e: Event) {
  if (!guard()) return
  state.pad.z = Number((e.target as HTMLInputElement).value)
  setPadFrame()
}
function onRightStickRz(e: Event) {
  if (!guard()) return
  state.pad.rz = Number((e.target as HTMLInputElement).value)
  setPadFrame()
}

// ==================== 扳机 ====================
function onTrigger(side: 'lt' | 'rt', v: number) {
  if (!guard()) return
  if (side === 'lt') state.pad.lt = v
  else state.pad.rt = v
  setPadFrame()
}
function triggerFull(side: 'lt' | 'rt') {
  if (!guard()) return
  const cur = side === 'lt' ? state.pad.lt : state.pad.rt
  const v = cur > 127 ? 0 : 255
  if (side === 'lt') state.pad.lt = v
  else state.pad.rt = v
  buzz()
  flushPad(true)
}

// ==================== 参数 ====================
function setSens(e: Event) {
  state.prefs.padSens = Number((e.target as HTMLInputElement).value)
  savePrefs()
}
function setDead(e: Event) {
  state.prefs.padDead = Number((e.target as HTMLInputElement).value) / 100
  savePrefs()
}
const moreOpen = ref(false)

// ==================== 工具 ====================
function doReset() {
  if (!guard()) return
  buzz()
  padReset()
  knob.value = { x: 0, y: 0 }
  hatHeld.value = null
  btnHeld.value = new Set()
  log('hpadreset')
  toast(t('手柄已回中'), 'ok')
}
</script>

<template>
  <div class="page">
    <header class="head">
      <h1>{{ t('游戏手柄') }}</h1>
      <div class="hd-r">
        <span class="badge" :class="{ on: ready }">
          {{ !state.ble.ready ? t('未连接') : state.padOk ? t('就绪') : t('未确认') }}
        </span>
        <button class="chip" :class="{ on: moreOpen }" @click="moreOpen = !moreOpen">
          {{ moreOpen ? t('收起') : t('参数') }}
        </button>
        <button class="chip" :disabled="!ready" @click="doReset">{{ t('回中') }}</button>
      </div>
    </header>

    <p v-if="state.ble.ready && !state.padOk" class="warn soft">
      {{ t('固件还没有回应手柄探针（hremote:list）。若按钮无反应，请确认板子烧的是新版 1.ino 且处于 USB 模式。') }}
    </p>

    <!-- ================= 手柄主体 ================= -->
    <section class="pad">
      <!-- 左半 -->
      <div class="side left">
        <div class="trig-row">
          <button class="shoulder" :class="{ on: btnHeld.has(6) }" :disabled="!ready"
                  @pointerdown.prevent="onBtnDown(6)" @pointerup="onBtnUp(6)"
                  @pointercancel="onBtnUp(6)" @pointerleave="onBtnUp(6)">LB</button>
        </div>
        <button class="trig" :class="{ on: state.pad.lt > 0 }" :disabled="!ready" @click="triggerFull('lt')">
          <span class="t-l">LT</span>
          <span class="t-bar"><i :style="{ width: (state.pad.lt / 255) * 100 + '%' }"></i></span>
          <span class="t-v mono">{{ state.pad.lt }}</span>
        </button>

        <div class="row">
          <!-- 左摇杆 -->
          <div class="stick-wrap">
            <div ref="stickEl" class="stick" :class="{ active: stickActive, off: !ready }"
                 @pointerdown.prevent="onStickDown" @pointermove.prevent="onStickMove"
                 @pointerup="onStickUp" @pointercancel="onStickUp">
              <div class="stick-ring"></div>
              <div class="stick-cross"></div>
              <div class="knob" :style="knobStyle"></div>
            </div>
            <div class="foot">
              <button class="mini" :class="{ on: btnHeld.has(btnLS.bit) }" :disabled="!ready"
                      @pointerdown.prevent="onBtnDown(btnLS.bit)" @pointerup="onBtnUp(btnLS.bit)"
                      @pointercancel="onBtnUp(btnLS.bit)" @pointerleave="onBtnUp(btnLS.bit)">LS</button>
              <span class="coord mono">{{ state.pad.x }},{{ state.pad.y }}</span>
            </div>
          </div>

          <!-- 十字键 -->
          <div class="dpad-wrap">
            <div ref="dpadEl" class="dpad" :class="{ off: !ready }"
                 @pointerdown.prevent="onDpadDown" @pointermove.prevent="onDpadMove"
                 @pointerup="onDpadUp" @pointercancel="onDpadUp" @pointerleave="onDpadUp">
              <span v-for="d in HAT_DIRS" :key="d.value" class="dp-cell"
                    :class="[`d${d.value}`, { on: hatHeld === d.value }]">{{ d.label }}</span>
              <span class="dp-mid" :class="{ on: hatHeld === HAT_CENTER }"></span>
            </div>
            <span class="coord mono">HAT {{ state.pad.hat === HAT_CENTER ? '·' : state.pad.hat }}</span>
          </div>
        </div>
      </div>

      <!-- 中间：中央三键 -->
      <div class="side mid">
        <button v-for="b in centerBtns" :key="b.bit" class="dot"
                :class="{ on: btnHeld.has(b.bit), guide: b.bit === 10 }"
                :title="t(b.name)" :disabled="!ready"
                @pointerdown.prevent="onBtnDown(b.bit)" @pointerup="onBtnUp(b.bit)"
                @pointercancel="onBtnUp(b.bit)" @pointerleave="onBtnUp(b.bit)">{{ b.label }}</button>
        <span class="mid-hint">BACK<br />GUIDE<br />START</span>
      </div>

      <!-- 右半 -->
      <div class="side right">
        <div class="trig-row">
          <button class="shoulder" :class="{ on: btnHeld.has(7) }" :disabled="!ready"
                  @pointerdown.prevent="onBtnDown(7)" @pointerup="onBtnUp(7)"
                  @pointercancel="onBtnUp(7)" @pointerleave="onBtnUp(7)">RB</button>
        </div>
        <button class="trig" :class="{ on: state.pad.rt > 0 }" :disabled="!ready" @click="triggerFull('rt')">
          <span class="t-v mono">{{ state.pad.rt }}</span>
          <span class="t-bar"><i :style="{ width: (state.pad.rt / 255) * 100 + '%' }"></i></span>
          <span class="t-l">RT</span>
        </button>

        <div class="row">
          <!-- 右摇杆 -->
          <div class="stick-wrap">
            <div class="rstick" :class="{ off: !ready }">
              <input class="rs-v" type="range" min="0" max="255" :value="state.pad.z"
                     :disabled="!ready" @input="onRightStickZ" />
              <input class="rs-h" type="range" min="0" max="255" :value="state.pad.rz"
                     :disabled="!ready" @input="onRightStickRz" />
              <span class="rs-knob" :style="{
                left: (state.pad.z / 255) * 100 + '%',
                top: (state.pad.rz / 255) * 100 + '%',
              }"></span>
            </div>
            <div class="foot">
              <button class="mini" :class="{ on: btnHeld.has(btnRS.bit) }" :disabled="!ready"
                      @pointerdown.prevent="onBtnDown(btnRS.bit)" @pointerup="onBtnUp(btnRS.bit)"
                      @pointercancel="onBtnUp(btnRS.bit)" @pointerleave="onBtnUp(btnRS.bit)">RS</button>
              <span class="coord mono">{{ state.pad.z }},{{ state.pad.rz }}</span>
            </div>
          </div>

          <!-- 面键 -->
          <div class="face" :class="{ off: !ready }">
            <button v-for="b in faceBtns" :key="b.bit" class="face-btn"
                    :class="[`f-${b.label}`, { on: btnHeld.has(b.bit) }]"
                    :title="t(b.name)" :disabled="!ready"
                    @pointerdown.prevent="onBtnDown(b.bit)" @pointerup="onBtnUp(b.bit)"
                    @pointercancel="onBtnUp(b.bit)" @pointerleave="onBtnUp(b.bit)">{{ b.label }}</button>
          </div>
        </div>
      </div>
    </section>

    <!-- 扳机细调 -->
    <div class="fine">
      <span class="f-l">LT</span>
      <input type="range" min="0" max="255" :value="state.pad.lt" :disabled="!ready"
             @input="onTrigger('lt', Number(($event.target as HTMLInputElement).value))" />
      <input type="range" min="0" max="255" :value="state.pad.rt" :disabled="!ready"
             @input="onTrigger('rt', Number(($event.target as HTMLInputElement).value))" />
      <span class="f-l">RT</span>
    </div>

    <transition name="fold">
      <section v-if="moreOpen" class="params">
        <div class="prow">
          <span class="eyebrow">{{ t('灵敏度') }}</span>
          <input type="range" min="1" max="12" :value="state.prefs.padSens" @input="setSens" />
          <span class="mono">{{ state.prefs.padSens }}</span>
        </div>
        <div class="prow">
          <span class="eyebrow">{{ t('死区') }}</span>
          <input type="range" min="0" max="30" :value="Math.round(state.prefs.padDead * 100)" @input="setDead" />
          <span class="mono">{{ Math.round(state.prefs.padDead * 100) }}%</span>
        </div>
        <button class="wide" :disabled="!ready" @click="releaseAllBtns">{{ t('松开所有按钮') }}</button>
      </section>
    </transition>
  </div>
</template>

<style scoped>
.page {
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding: 6px var(--s3) 4px;
  overflow-y: auto;
}

/* ---------------- 头部 ---------------- */
.head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: var(--s2);
  flex: none;
}
.head h1 {
  margin: 0;
  font-size: 18px;
  font-weight: 650;
  letter-spacing: -0.02em;
}
.hd-r { display: flex; align-items: center; gap: 5px; }
.badge {
  font-size: 10px;
  padding: 3px 9px;
  border-radius: var(--r-pill);
  border: 1px solid var(--hairline-strong);
  color: var(--text-faint);
  white-space: nowrap;
}
.badge.on {
  color: var(--ok);
  border-color: color-mix(in srgb, var(--ok) 42%, transparent);
  background: var(--ok-soft);
}
.chip {
  font-size: 10.5px;
  padding: 3px 10px;
  border-radius: var(--r-pill);
  border: 1px solid var(--hairline-strong);
  color: var(--text-dim);
  white-space: nowrap;
}
.chip.on {
  background: var(--accent-soft);
  color: var(--accent);
  border-color: color-mix(in srgb, var(--accent-solid) 42%, transparent);
}
.warn.soft {
  color: var(--text-dim);
  background: var(--surface-2);
  border-color: var(--hairline-strong);
}
.warn {
  margin: 0; font-size: 11px; color: var(--danger);
  background: var(--danger-soft);
  border: 1px solid color-mix(in srgb, var(--danger) 30%, transparent);
  border-radius: var(--r-chip);
  padding: 6px 10px;
}

/* ---------------- 手柄主体：左|中|右 三栏 ---------------- */
.pad {
  flex: 1;
  min-height: 0;
  display: grid;
  grid-template-columns: 1fr auto 1fr;
  /* 真机横屏很宽，撑满会让左右两侧控件离得太远；限宽后更像一台手柄 */
  width: 100%;
  max-width: 760px;
  margin: 0 auto;
  align-items: center;
  gap: 4px;
  padding: 8px 6px;
  border-radius: var(--r-card);
  background: radial-gradient(120% 100% at 50% 0%, var(--surface-2), var(--surface) 64%);
  border: 1px solid var(--hairline);
}

.side {
  display: flex;
  flex-direction: column;
  gap: 5px;
  min-width: 0;
}
.side.right { align-items: flex-end; }

.trig-row { display: flex; }
.side.left .trig-row { justify-content: flex-start; }
.side.right .trig-row { justify-content: flex-end; }

.shoulder {
  min-width: 62px;
  padding: 6px 14px;
  border-radius: 999px 999px 6px 6px;
  background: linear-gradient(to bottom, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--cap-edge);
  box-shadow: var(--shadow-cap);
  color: var(--cap-text);
  font-size: 11px;
  font-weight: 600;
  touch-action: none;
  transition: transform var(--t-micro), background-color var(--t-micro), color var(--t-micro);
}
.shoulder.on {
  transform: translateY(2px);
  color: var(--accent);
  background: var(--accent-soft);
  box-shadow: none;
}

.trig {
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 4px 8px;
  border-radius: var(--r-cap);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  touch-action: none;
  max-width: 150px;
}
.side.left .trig { align-self: flex-start; }
.side.right .trig { align-self: flex-end; }
.trig.on {
  border-color: color-mix(in srgb, var(--accent-solid) 45%, transparent);
  background: var(--accent-soft);
}
.t-l { font-size: 9px; font-family: var(--font-mono); color: var(--text-faint); }
.t-v { font-size: 9.5px; color: var(--text-dim); min-width: 20px; text-align: center; }
.t-bar { flex: 1; height: 4px; min-width: 46px; border-radius: var(--r-pill); background: var(--surface-3); overflow: hidden; }
.t-bar i { display: block; height: 100%; background: var(--accent-solid); transition: width 60ms linear; }

/* 摇杆 + 十字键 / 右摇杆 + 面键 一行 */
.row {
  display: flex;
  align-items: center;
  gap: var(--s3);
  min-width: 0;
}
.side.left .row { justify-content: flex-start; }
.side.right .row { justify-content: flex-end; }

.stick-wrap, .dpad-wrap { display: flex; flex-direction: column; align-items: center; gap: 3px; }

.stick {
  position: relative;
  width: 104px; height: 104px;
  border-radius: 50%;
  background: radial-gradient(circle at 50% 36%, var(--surface-3), var(--surface-2) 70%);
  border: 1px solid var(--hairline-strong);
  box-shadow: inset 0 6px 14px rgba(0, 0, 0, 0.3);
  touch-action: none;
  flex: none;
}
.stick.active { box-shadow: inset 0 8px 18px rgba(0, 0, 0, 0.42), 0 0 0 2px var(--accent-soft); }
.stick.off, .dpad.off, .rstick.off, .face.off { opacity: 0.45; }
.stick-ring { position: absolute; inset: 12px; border-radius: 50%; border: 1px dashed var(--hairline-strong); }
.stick-cross::before, .stick-cross::after { content: ''; position: absolute; background: var(--hairline); }
.stick-cross::before { left: 50%; top: 9%; bottom: 9%; width: 1px; margin-left: -0.5px; }
.stick-cross::after { top: 50%; left: 9%; right: 9%; height: 1px; margin-top: -0.5px; }
.knob {
  position: absolute; left: 50%; top: 50%;
  width: 42px; height: 42px; border-radius: 50%;
  background: radial-gradient(circle at 40% 32%, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--cap-edge);
  box-shadow: 0 2px 0 0 var(--cap-edge), 0 5px 12px rgba(0, 0, 0, 0.34);
}

.foot { display: flex; align-items: center; gap: 4px; }
.coord { font-size: 8px; color: var(--text-faint); font-family: var(--font-mono); white-space: nowrap; }
.mini {
  font-size: 9px; padding: 2px 8px;
  border-radius: var(--r-pill);
  border: 1px solid var(--hairline-strong);
  color: var(--text-faint);
  touch-action: none;
  transition: background-color var(--t-micro), color var(--t-micro);
}
.mini.on { background: var(--accent-soft); color: var(--accent); border-color: color-mix(in srgb, var(--accent-solid) 42%, transparent); }

/* 十字键 */
.dpad {
  position: relative;
  display: grid;
  grid-template-columns: repeat(3, 30px);
  grid-template-rows: repeat(3, 30px);
  touch-action: none;
  user-select: none;
}
.dp-cell {
  display: flex; align-items: center; justify-content: center;
  font-size: 12px; color: var(--cap-text);
  background: linear-gradient(to bottom, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--cap-edge);
  transition: background-color var(--t-micro), color var(--t-micro);
}
.d0 { grid-area: 1 / 2; border-radius: 7px 7px 0 0; }
.d2 { grid-area: 2 / 3; border-radius: 0 7px 7px 0; }
.d4 { grid-area: 3 / 2; border-radius: 0 0 7px 7px; }
.d6 { grid-area: 2 / 1; border-radius: 7px 0 0 7px; }
.d1 { grid-area: 1 / 3; font-size: 9px; border-radius: 0 7px 0 0; opacity: 0.84; }
.d3 { grid-area: 3 / 3; font-size: 9px; border-radius: 0 0 7px 0; opacity: 0.84; }
.d5 { grid-area: 3 / 1; font-size: 9px; border-radius: 0 0 0 7px; opacity: 0.84; }
.d7 { grid-area: 1 / 1; font-size: 9px; border-radius: 7px 0 0 0; opacity: 0.84; }
.dp-mid { grid-area: 2 / 2; background: linear-gradient(to bottom, var(--cap-top), var(--cap-bot)); border: 1px solid var(--cap-edge); }
.dp-cell.on, .dp-mid.on { background: var(--accent-soft); color: var(--accent); }

/* 右摇杆：方框内两条交叉滑条 + 一个自绘旋钮 */
.rstick {
  position: relative;
  width: 104px; height: 104px;
  border-radius: 14px;
  background: radial-gradient(circle at 50% 36%, var(--surface-3), var(--surface-2) 70%);
  border: 1px solid var(--hairline-strong);
  box-shadow: inset 0 6px 14px rgba(0, 0, 0, 0.28);
  flex: none;
  overflow: hidden;
}
.rs-v, .rs-h { position: absolute; width: 84px; height: 84px; opacity: 0.001; z-index: 2; }
.rs-v { left: 50%; top: 50%; transform: translate(-50%, -50%) rotate(-90deg); }
.rs-h { left: 50%; top: 50%; transform: translate(-50%, -50%); }
.rs-knob {
  position: absolute;
  width: 34px; height: 34px;
  border-radius: 50%;
  background: radial-gradient(circle at 40% 32%, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--cap-edge);
  box-shadow: 0 2px 0 0 var(--cap-edge), 0 4px 10px rgba(0, 0, 0, 0.32);
  transform: translate(-50%, -50%);
  pointer-events: none;
  transition: left 40ms linear, top 40ms linear;
}

/* 面键 */
.face { position: relative; width: 96px; height: 96px; flex: none; }
.face-btn {
  position: absolute; left: 50%; top: 50%;
  width: 34px; height: 34px; border-radius: 50%;
  font-size: 12px; font-weight: 650;
  background: linear-gradient(to bottom, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--cap-edge);
  box-shadow: var(--shadow-cap);
  display: flex; align-items: center; justify-content: center;
  touch-action: none;
  transition: transform var(--t-micro), background-color var(--t-micro);
}
.f-Y { transform: translate(-50%, -50%) translateY(-31px); color: var(--led-orange); }
.f-X { transform: translate(-50%, -50%) translateX(-31px); color: var(--led-blue); }
.f-B { transform: translate(-50%, -50%) translateX(31px); color: var(--led-red); }
.f-A { transform: translate(-50%, -50%) translateY(31px); color: var(--led-green); }
.face-btn.on { background: var(--accent-soft); }

/* 中央三键 */
.side.mid {
  align-items: center;
  gap: 4px;
  padding: 0 6px;
}
.dot {
  width: 24px; height: 24px; border-radius: 50%;
  background: linear-gradient(to bottom, var(--cap-top), var(--cap-bot));
  border: 1px solid var(--cap-edge);
  box-shadow: var(--shadow-cap);
  color: var(--cap-text);
  font-size: 10px;
  display: flex; align-items: center; justify-content: center;
  touch-action: none;
  transition: transform var(--t-micro), background-color var(--t-micro), color var(--t-micro);
}
.dot.guide { width: 28px; height: 28px; font-size: 12px; }
.dot.on { transform: translateY(2px); color: var(--accent); background: var(--accent-soft); box-shadow: none; }
.mid-hint {
  font-size: 6.5px; line-height: 1.5; text-align: center;
  color: var(--text-faint); font-family: var(--font-mono);
}

/* 扳机细调 */
.fine {
  display: grid;
  grid-template-columns: auto 1fr 1fr auto;
  align-items: center;
  gap: 6px;
  flex: none;
  padding: 0 4px;
}
.f-l { font-size: 9px; font-family: var(--font-mono); color: var(--text-faint); }
.fine input[type='range'] { width: 100%; accent-color: var(--accent-solid); }

/* 参数 */
.params {
  flex: none;
  display: flex;
  flex-direction: column;
  gap: 5px;
  padding: 8px 10px;
  border-radius: var(--r-card);
  background: var(--surface);
  border: 1px solid var(--hairline);
}
.prow {
  display: grid;
  grid-template-columns: 52px 1fr 40px;
  align-items: center;
  gap: 8px;
  font-size: 10.5px;
  color: var(--text-dim);
}
.prow input[type='range'] { width: 100%; accent-color: var(--accent-solid); }
.wide {
  padding: 7px 0;
  border-radius: var(--r-pill);
  border: 1px solid var(--hairline-strong);
  background: var(--surface-2);
  font-size: 11px;
  color: var(--text-dim);
}
.fold-enter-active, .fold-leave-active {
  transition: opacity var(--t-micro) var(--ease-out), transform var(--t-micro) var(--ease-out);
}
.fold-enter-from, .fold-leave-to { opacity: 0; transform: translateY(-5px); }
button:disabled { opacity: 0.45; }

/* ---------------- 横屏：加大手柄块 ---------------- */
@media (orientation: landscape) {
  .page { padding: 4px var(--s3); gap: 4px; }
  .head h1 { font-size: 15px; }
  .pad { padding: 8px 14px; gap: 10px; }
  .stick, .rstick { width: 132px; height: 132px; }
  .knob { width: 54px; height: 54px; }
  .dpad { grid-template-columns: repeat(3, 40px); grid-template-rows: repeat(3, 40px); }
  .dp-cell { font-size: 15px; }
  .d1, .d3, .d5, .d7 { font-size: 11px; }
  .face { width: 136px; height: 136px; }
  .face-btn { width: 48px; height: 48px; font-size: 15px; }
  .f-Y { transform: translate(-50%, -50%) translateY(-44px); }
  .f-X { transform: translate(-50%, -50%) translateX(-44px); }
  .f-B { transform: translate(-50%, -50%) translateX(44px); }
  .f-A { transform: translate(-50%, -50%) translateY(44px); }
  .shoulder { min-width: 78px; padding: 8px 18px; font-size: 12px; }
  .trig { max-width: 190px; padding: 5px 10px; }
  .t-bar { min-width: 80px; }
  .dot { width: 30px; height: 30px; font-size: 12px; }
  .dot.guide { width: 36px; height: 36px; font-size: 14px; }
  .row { gap: var(--s4); }
}

/* 很矮的横屏（手机横放）：再压一档 */
@media (orientation: landscape) and (max-height: 400px) {
  .page { padding: 2px var(--s3); gap: 2px; }
  .head h1 { font-size: 13px; }
  .head .chip, .badge { padding: 2px 8px; font-size: 9px; }
  .pad { padding: 5px 10px; }
  .stick, .rstick { width: 108px; height: 108px; }
  .knob { width: 44px; height: 44px; }
  .dpad { grid-template-columns: repeat(3, 32px); grid-template-rows: repeat(3, 32px); }
  .face { width: 110px; height: 110px; }
  .face-btn { width: 38px; height: 38px; font-size: 12px; }
  .f-Y { transform: translate(-50%, -50%) translateY(-35px); }
  .f-X { transform: translate(-50%, -50%) translateX(-35px); }
  .f-B { transform: translate(-50%, -50%) translateX(35px); }
  .f-A { transform: translate(-50%, -50%) translateY(35px); }
  .shoulder { min-width: 52px; padding: 4px 10px; font-size: 10px; }
  .trig { padding: 3px 6px; }
  .t-bar { min-width: 32px; }
  .fine { display: none; }
  .mid-hint { display: none; }
  .dot { width: 21px; height: 21px; font-size: 9px; }
  .dot.guide { width: 24px; height: 24px; font-size: 10px; }
}
</style>
