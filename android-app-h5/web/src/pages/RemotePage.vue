<script setup lang="ts">
/**
 * 遥控页。
 *
 * 数据源 lib/deviceMap.ts 的 REMOTE_KEYS（40+ 条 Consumer Page 键）。
 * 三种操作：
 *   1. 单击 = 点按（固件内部按下 80ms 再松开）
 *   2. 长按 = 持续按住（报表里一直是按下态），超过 remHoldToRepeat 后自动转连发
 *   3. 线性键（音量/亮度/频道）：滑条拖动 = 连续点按，步进可调
 *
 * 顶部显示「固件支持 / 键表比对 / 同时按下数」，页脚是原始 usage 探针，
 * 以后遇到表里没有的键，直接填十六进制就能发。
 */
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'
import { state, buzz, send, setStatus, log, toast } from '@/state/store'
import {
  remoteTap,
  remoteHold,
  remoteHoldRelease,
  remoteReleaseAll,
} from '@/state/store'
import {
  REMOTE_KEYS,
  REMOTE_GROUP_NAMES,
  keysOfGroup,
  usageHex,
  type RemoteGroup,
  type RemoteKey,
} from '@/lib/deviceMap'
import { t } from '@/lib/i18n'

const supported = computed(() => state.padOk)

function guard(): boolean {
  if (!state.ble.ready) {
    toast(t('先连接 ESP 键盘'), 'err')
    return false
  }
  // 同手柄页：padOk 只做提示，不挡操作
  return true
}

// ---------------- 单击 / 长按：严格两包 ----------------
//
// ⚠️ 遥控器标准 Consumer 协议：一次按键 = 两个 HID 报表
//      按下（usage 进数组） → 松开（usage 清掉）
//    少发任何一个，主机会认为键一直按着 —— 这就是之前"无限长按"的根因。
//
// 策略（单击 / 长按分开）：
//   单击（< 400ms）→ 发一条 hremote:<u>，固件内部按下 → 80ms → 松开，两包都由固件发
//   长按（≥ 400ms）→ 先发 hremote:<u>,h（只有按下包），松手时补 hremote-release:<u>
//   长按期间连发 → 每帧发 hremote:<u>,r（一对按下+松开）
const heldUsage = ref<number | null>(null)
let holdTimer: number | null = null
let repeatTimer: number | null = null
let pressAt = 0

/** 超过这个时长算"长按"，走按下/松开两段式 */
const LONG_PRESS_MS = 400

function clearTimers() {
  if (holdTimer !== null) { window.clearTimeout(holdTimer); holdTimer = null }
  if (repeatTimer !== null) { window.clearInterval(repeatTimer); repeatTimer = null }
}

function pressStart(k: RemoteKey) {
  if (!guard()) return
  if (heldUsage.value !== null) return        // 一次只处理一个键，避免报表交叉
  clearTimers()
  heldUsage.value = k.usage
  pressAt = performance.now()
  buzz()

  // 先不急着发：如果 400ms 内就松手，按"单击"走（固件一条指令两包）
  holdTimer = window.setTimeout(() => {
    holdTimer = null
    if (heldUsage.value !== k.usage) return
    // 长按：此刻才发「按下」包，键保持按下态
    remoteHold(k.usage)
    setStatus(t('按住：{desc}', { desc: t(k.desc) }))
    // 再过一个阈值开始连发（每帧一对按下+松开）
    repeatTimer = window.setInterval(() => {
      send('remote.input', { usage: k.usage, kind: 3 })
    }, Math.max(80, state.prefs.remRepeatMs))
  }, LONG_PRESS_MS)
}

function pressEnd(k: RemoteKey) {
  if (heldUsage.value === null) return
  const usage = heldUsage.value
  const heldFor = performance.now() - pressAt
  const wasLong = heldFor >= LONG_PRESS_MS
  clearTimers()
  heldUsage.value = null

  if (wasLong) {
    // 长按结束：补「松开」包
    remoteHoldRelease(usage)
    setStatus(t('{desc} 松开', { desc: t(k.desc) }))
  } else {
    // 单击：一条指令，固件自己发 按下+松开 两个报表
    remoteTap(usage)
    setStatus(t('{desc}（{hex}）', { desc: t(k.desc), hex: usageHex(usage) }))
  }
}

/** 兜底：切页面 / App 后台 / 组件卸载时把挂着的键全部松开 */
function releaseEverything() {
  const u = heldUsage.value
  clearTimers()
  if (u !== null) {
    heldUsage.value = null
    remoteHoldRelease(u)
  }
  if (state.remoteHeld.length) remoteReleaseAll()
}

onBeforeUnmount(releaseEverything)
onMounted(() => {
  window.addEventListener('blur', releaseEverything)
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'hidden') releaseEverything()
  })
})
onBeforeUnmount(() => {
  window.removeEventListener('blur', releaseEverything)
})


// ---------------- 线性键 ----------------
const linearValues = ref<Record<number, number>>({})

function linearPos(usage: number): number {
  return linearValues.value[usage] ?? 50
}

function linearStep(k: RemoteKey, dir: 1 | -1) {
  if (!guard()) return
  // 一次点击 = 一次点按（音量 +/- 这类键本身是离散的）
  remoteTap(k.usage)
  void dir
}

function onLinearInput(k: RemoteKey, e: Event) {
  if (!guard()) return
  const v = Number((e.target as HTMLInputElement).value)
  const prev = linearPos(k.usage)
  linearValues.value = { ...linearValues.value, [k.usage]: v }
  // 滑条走一格 = 点按一次该键，步进由 remStep 控制
  const step = Math.max(1, state.prefs.remStep)
  const delta = v - prev
  if (Math.abs(delta) < step) return
  const clicks = Math.min(8, Math.floor(Math.abs(delta) / step))
  for (let i = 0; i < clicks; i++) send('remote.input', { usage: k.usage, kind: 0 })
}

// ---------------- 分组 ----------------
const groups: RemoteGroup[] = ['power', 'menu', 'play', 'volume', 'screen', 'channel', 'app', 'web']

// 线性键在"线性控制"区单独展示，普通网格里不再重复
const linearKeys = computed(() => REMOTE_KEYS.filter((k) => k.linear))

// ---------------- 原始 usage 探针 ----------------
const probe = ref('0x00B0')

function parseUsage(s: string): number {
  const t = s.trim().toLowerCase().replace(/^0x/, '')
  const n = parseInt(t, 16)
  return Number.isNaN(n) ? -1 : n
}

function doProbe() {
  if (!guard()) return
  const u = parseUsage(probe.value)
  if (u <= 0 || u > 0x03ff) {
    toast(t('usage 要在 0x0001..0x03FF 之间'), 'err')
    return
  }
  remoteTap(u)
  log(t('hremote:{hex}（探针）', { hex: usageHex(u) }))
  setStatus(t('已发送 {hex}', { hex: usageHex(u) }))
}

// ---------------- 状态 ----------------
const heldCount = computed(() => state.remoteHeld.length)
</script>

<template>
  <div class="page scroll-y">
    <header class="head">
      <div>
        <p class="eyebrow">USB HID · Report 4 · Consumer 0x0C</p>
        <h1>{{ t('遥控器') }}</h1>
      </div>
      <span class="badge" :class="{ on: supported }">
        {{ supported ? t('{n}/3 按下', { n: heldCount }) : state.ble.ready ? t('固件不支持') : t('未连接') }}
      </span>
    </header>

    <p v-if="state.ble.ready && !supported" class="warn">
      {{ state.padReason || t('当前固件没有 Consumer 报表，请烧录新版 1.ino（USB 模式）') }}
    </p>

    <!-- 线性控制 -->
    <section class="card">
      <div class="sec-head">
        <span class="eyebrow">{{ t('线性控制') }}</span>
        <span class="hint">{{ t('滑条拖动 = 连续点按') }}</span>
      </div>
      <div class="linear-list">
        <div v-for="k in linearKeys" :key="k.usage" class="linear-row">
          <button class="lin-btn" :title="`${k.name} ${usageHex(k.usage)}`" @click="linearStep(k, -1)">
            {{ t(k.desc) }}
          </button>
          <input
            type="range"
            min="0"
            max="100"
            :value="linearPos(k.usage)"
            @input="onLinearInput(k, $event)"
          />
          <span class="lin-v mono">{{ usageHex(k.usage) }}</span>
        </div>
      </div>
    </section>

    <!-- 分组网格 -->
    <section v-for="g in groups" :key="g" class="card group">
      <div class="sec-head">
        <span class="eyebrow">{{ t(REMOTE_GROUP_NAMES[g]) }}</span>
        <span class="hint mono">{{ keysOfGroup(g).length }}</span>
      </div>
      <div class="grid">
        <button
          v-for="k in keysOfGroup(g)"
          :key="k.usage"
          class="key"
          :class="{ on: state.remoteHeld.includes(k.usage), linear: !!k.linear }"
          :title="`${k.name} · ${usageHex(k.usage)}`"
          @pointerdown.prevent="pressStart(k)"
          @pointerup="pressEnd(k)"
          @pointercancel="pressEnd(k)"
          @pointerleave="pressEnd(k)"
        >
          <span class="k-desc">{{ t(k.desc) }}</span>
          <span class="k-usage mono">{{ usageHex(k.usage) }}</span>
        </button>
      </div>
    </section>

    <!-- 原始探针 -->
    <section class="card probe">
      <div class="sec-head">
        <span class="eyebrow">{{ t('原始 usage 探针') }}</span>
      </div>
      <div class="probe-row">
        <input v-model="probe" class="probe-input mono" placeholder="0x00B0" />
        <button class="probe-go" @click="doProbe">{{ t('发送') }}</button>
      </div>
      <p class="foot">
        {{ t('并发送出的上限是 3 个键，与固件报表一致；超出会回 err:hremote_full。') }}
      </p>
    </section>

    <div class="tools">
      <button class="tool" @click="remoteReleaseAll">{{ t('全部松开') }}</button>
      <button class="tool" @click="() => send('remote.list')">{{ t('重新校验固件键表') }}</button>
    </div>
  </div>
</template>

<style scoped>
.page {
  flex: 1;
  min-height: 0;
  padding: var(--s3) var(--s4) var(--s2);
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}

.head {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: var(--s3);
  flex: none;
}
.head h1 {
  margin: 2px 0 0;
  font-size: 21px;
  font-weight: 650;
  letter-spacing: -0.02em;
}
.badge {
  font-size: 10.5px;
  padding: 4px 10px;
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

.warn {
  margin: 0;
  font-size: 12px;
  color: var(--danger);
  background: var(--danger-soft);
  border: 1px solid color-mix(in srgb, var(--danger) 30%, transparent);
  border-radius: var(--r-chip);
  padding: 8px 12px;
}

.card {
  background: var(--surface);
  border: 1px solid var(--hairline);
  border-radius: var(--r-card);
  box-shadow: var(--shadow-card);
  padding: var(--s3);
  display: flex;
  flex-direction: column;
  gap: var(--s2);
}

.sec-head {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
}
.hint {
  font-size: 10px;
  color: var(--text-faint);
}

/* 线性键 */
.linear-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
}
.linear-row {
  display: grid;
  grid-template-columns: 84px 1fr 58px;
  align-items: center;
  gap: var(--s2);
}
.lin-btn {
  font-size: 11px;
  padding: 5px 8px;
  border-radius: var(--r-pill);
  border: 1px solid var(--hairline-strong);
  color: var(--text-dim);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.linear-row input[type='range'] {
  width: 100%;
  accent-color: var(--accent-solid);
}
.lin-v {
  font-size: 10px;
  color: var(--text-faint);
  text-align: right;
}

/* 分组网格 */
.grid {
  display: grid;
  grid-template-columns: repeat(2, 1fr);
  gap: 6px;
}
@media (min-width: 560px) {
  .grid {
    grid-template-columns: repeat(3, 1fr);
  }
}
@media (min-width: 900px) {
  .grid {
    grid-template-columns: repeat(4, 1fr);
  }
}

.key {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 1px;
  padding: 9px 11px;
  border-radius: var(--r-chip);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  color: var(--text);
  text-align: left;
  touch-action: none;
  user-select: none;
  transition: transform var(--t-micro) var(--ease-out), background-color var(--t-micro),
    border-color var(--t-micro);
  min-width: 0;
}
.key:active,
.key.on {
  transform: translateY(1px);
  background: var(--accent-soft);
  border-color: color-mix(in srgb, var(--accent-solid) 42%, transparent);
}
.key.linear {
  border-style: dashed;
}
.k-desc {
  font-size: 12.5px;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
  max-width: 100%;
}
.k-usage {
  font-size: 9.5px;
  color: var(--text-faint);
}

/* 探针 */
.probe-row {
  display: flex;
  gap: var(--s2);
}
.probe-input {
  flex: 1;
  min-width: 0;
  padding: 9px 12px;
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline-strong);
  color: var(--text);
  font-size: 13px;
  outline: none;
}
.probe-input:focus {
  border-color: var(--accent-solid);
}
.probe-go {
  padding: 0 18px;
  border-radius: var(--r-pill);
  background: var(--accent-solid);
  color: var(--accent-ink);
  font-weight: 600;
  font-size: 12.5px;
}
.foot {
  margin: 0;
  font-size: 10.5px;
  color: var(--text-faint);
  line-height: 1.5;
}

/* 工具条 */
.tools {
  display: flex;
  gap: var(--s2);
  padding-bottom: var(--s2);
}
.tool {
  flex: 1;
  padding: 11px 0;
  border-radius: var(--r-pill);
  border: 1px solid var(--hairline-strong);
  background: var(--surface);
  font-size: 12px;
  color: var(--text-dim);
}
</style>
