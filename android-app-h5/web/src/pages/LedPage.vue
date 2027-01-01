<script setup lang="ts">
/**
 * 灯光页。
 * 设计取势：整页以当前灯色为主光源——顶部一块"发光板"实时渲染
 * 选中颜色 + 亮度 + 呼吸相位，下面的控件只是给这束光调参。
 */
import { computed, ref, onBeforeUnmount, onMounted } from 'vue'
import { LED_PRESETS, LED_BRIGHT_STEPS, BREATH_MODES, BREATH_PERIODS } from '@/lib/keymap'
import { state, buzz, send, setStatus, log, toast, savePrefs } from '@/state/store'
import { t } from '@/lib/i18n'

const glowPhase = ref(0)
let raf = 0
let t0 = performance.now()

function loop(now: number) {
  glowPhase.value = (now - t0) / 1000
  raf = requestAnimationFrame(loop)
}
onMounted(() => {
  const reduce = window.matchMedia?.('(prefers-reduced-motion: reduce)').matches
  if (!reduce) raf = requestAnimationFrame(loop)
})
onBeforeUnmount(() => cancelAnimationFrame(raf))

const preset = computed(() => LED_PRESETS[state.prefs.ledPreset] ?? LED_PRESETS[0])
const rgb = computed(() => preset.value.rgb)

const bright01 = computed(() => {
  if (state.prefs.breathOn) {
    const p = BREATH_PERIODS[state.prefs.breathPeriodIdx].ms / 1000
    const mode = state.prefs.breathMode
    const t = (glowPhase.value % p) / p // 0..1
    if (mode === 0) return 0.5 - 0.5 * Math.cos(t * Math.PI * 2)
    if (mode === 1) return t < 0.5 ? t * 2 : (1 - t) * 2
    // 心跳：双跳
    const p1 = 0.12, gap = 0.16, p2 = 0.1
    if (t < p1) return 1
    if (t < p1 + gap) return 0.15
    if (t < p1 + gap + p2) return 0.7
    return 0.15
  }
  return state.prefs.ledBright / 255
})

const glowAlpha = computed(() => {
  const min = state.prefs.breathOn ? state.prefs.breathMin / 255 : 0.06
  const max = state.prefs.breathOn ? state.prefs.breathMax / 255 : state.prefs.ledBright / 255
  return Math.max(0.02, min + (max - min) * bright01.value)
})

const glowStyle = computed(() => {
  const a = glowAlpha.value
  const [r, g, b] = rgb.value
  if (r + g + b === 0) {
    return { '--glow': 'transparent', '--glow-dim': 'transparent' }
  }
  return {
    '--glow': `rgba(${r},${g},${b},${(a * 0.75).toFixed(3)})`,
    '--glow-dim': `rgba(${r},${g},${b},${(a * 0.24).toFixed(3)})`,
  } as Record<string, string>
})

const brightIdx = computed(() => {
  let best = 0
  for (let i = 0; i < LED_BRIGHT_STEPS.length; i++) {
    if (Math.abs(LED_BRIGHT_STEPS[i] - state.prefs.ledBright) <
        Math.abs(LED_BRIGHT_STEPS[best] - state.prefs.ledBright)) best = i
  }
  return best
})

function guard(): boolean {
  if (state.ble.ready) return true
  toast(t('先连接 ESP 键盘'), 'err')
  return false
}

function pickPreset(i: number) {
  state.prefs.ledPreset = i
  state.prefs.breathOn = false
  savePrefs()
  buzz()
  const [r, g, b] = LED_PRESETS[i].rgb
  if (guard() && send('send', { cmd: `led:${r},${g},${b},${state.prefs.ledBright}` })) {
    log(`led:${r},${g},${b},${state.prefs.ledBright}`)
    setStatus(t('灯色：{name} · 亮度 {n}', { name: t(LED_PRESETS[i].name), n: state.prefs.ledBright }))
  }
}

function stepBright(dir: 1 | -1) {
  const i = brightIdx.value
  const next = Math.max(0, Math.min(LED_BRIGHT_STEPS.length - 1, i + dir))
  if (next === i) return
  state.prefs.ledBright = LED_BRIGHT_STEPS[next]
  savePrefs()
  buzz()
  const [r, g, b] = rgb.value
  if (guard() && send('send', { cmd: `led:${r},${g},${b},${state.prefs.ledBright}` })) {
    setStatus(t('亮度：{n}', { n: state.prefs.ledBright }))
    log(t('led 亮度 {n}', { n: state.prefs.ledBright }))
  }
}

function applyBreath() {
  savePrefs()
  buzz()
  const [r, g, b] = rgb.value
  const p = BREATH_PERIODS[state.prefs.breathPeriodIdx].ms
  const cmd = `breath:${r},${g},${b},${p},${state.prefs.breathMin},${state.prefs.breathMax},${state.prefs.breathMode}`
  if (guard() && send('send', { cmd })) {
    log(cmd)
    setStatus(t('呼吸灯：{mode} · {period}', { mode: t(BREATH_MODES[state.prefs.breathMode].name), period: BREATH_PERIODS[state.prefs.breathPeriodIdx].name }))
  }
}

function toggleBreath() {
  state.prefs.breathOn = !state.prefs.breathOn
  if (state.prefs.breathOn) {
    applyBreath()
  } else {
    savePrefs()
    buzz()
    if (guard() && send('send', { cmd: 'brstop' })) {
      log('brstop')
      setStatus(t('呼吸已停止，保持静态色'))
    }
  }
}
</script>

<template>
  <div class="page scroll-y">
    <!-- 主光源：当前灯色的实时发光板 -->
    <section class="glow" :style="glowStyle">
      <div class="glow-orb" :class="{ breathing: state.prefs.breathOn }"></div>
      <div class="glow-meta">
        <span class="eyebrow">{{ t('当前灯色') }}</span>
        <div class="glow-name">{{ t(preset.name) }}</div>
        <div class="mono glow-rgb">rgb({{ rgb[0] }}, {{ rgb[1] }}, {{ rgb[2] }})</div>
        <div class="mono glow-cmd">
          {{ state.prefs.breathOn ? 'breath' : 'led' }} · {{ t('亮度 {n}', { n: state.prefs.ledBright }) }}
        </div>
      </div>
    </section>

    <!-- 颜色 -->
    <section>
      <div class="sec-head"><span class="eyebrow">{{ t('颜色预设') }}</span></div>
      <div class="swatches">
        <button
          v-for="(p, i) in LED_PRESETS"
          :key="p.name"
          class="sw"
          :class="{ on: state.prefs.ledPreset === i, off: p.rgb.every((v) => v === 0) }"
          :style="{ '--c': `rgb(${p.rgb[0]},${p.rgb[1]},${p.rgb[2]})` }"
          :aria-label="t(p.name)"
          @click="pickPreset(i)"
        >
          <span class="dot"></span>
          <span class="nm">{{ t(p.name) }}</span>
        </button>
      </div>
    </section>

    <!-- 亮度 -->
    <section class="card block">
      <div class="block-head">
        <span class="eyebrow">{{ t('亮度') }}</span>
        <span class="mono val">{{ state.prefs.ledBright }}</span>
      </div>
      <div class="stepper">
        <button class="step" :aria-label="t('降低亮度')" @click="stepBright(-1)">−</button>
        <div class="bars">
          <span
            v-for="(b, i) in LED_BRIGHT_STEPS"
            :key="b"
            class="bar"
            :class="{ on: i <= brightIdx }"
            :style="{ '--c': `rgb(${rgb[0]},${rgb[1]},${rgb[2]})` }"
          ></span>
        </div>
        <button class="step" :aria-label="t('提高亮度')" @click="stepBright(1)">+</button>
      </div>
      <p class="hint">{{ t('共 7 档，与固件 LED_BRIGHT_STEPS 一致（3 → 255）') }}</p>
    </section>

    <!-- 呼吸灯 -->
    <section class="card block">
      <div class="block-head">
        <span class="eyebrow">{{ t('呼吸灯') }}</span>
        <button class="switch" :class="{ on: state.prefs.breathOn }" role="switch"
                :aria-checked="state.prefs.breathOn" @click="toggleBreath">
          <span class="knob"></span>
        </button>
      </div>

      <div class="seg" :class="{ disabled: !state.prefs.breathOn }">
        <button
          v-for="m in BREATH_MODES"
          :key="m.id"
          class="segbtn"
          :class="{ on: state.prefs.breathMode === m.id }"
          @click="state.prefs.breathMode = m.id; applyBreath()"
        >{{ t(m.name) }}</button>
      </div>

      <div class="seg" :class="{ disabled: !state.prefs.breathOn }">
        <button
          v-for="(p, i) in BREATH_PERIODS"
          :key="p.ms"
          class="segbtn"
          :class="{ on: state.prefs.breathPeriodIdx === i }"
          @click="state.prefs.breathPeriodIdx = i; applyBreath()"
        >{{ p.name }}</button>
      </div>

      <div class="range-row" :class="{ disabled: !state.prefs.breathOn }">
        <span class="mono lab">{{ t('最低 {n}', { n: state.prefs.breathMin }) }}</span>
        <input v-model.number="state.prefs.breathMin" class="range" type="range" min="0" max="255" step="15"
               @change="applyBreath()" />
        <span class="mono lab">{{ t('最高 {n}', { n: state.prefs.breathMax }) }}</span>
        <input v-model.number="state.prefs.breathMax" class="range" type="range" min="0" max="255" step="15"
               @change="applyBreath()" />
      </div>

      <button class="broad" :disabled="!state.prefs.breathOn" @click="applyBreath">{{ t('重新应用呼吸参数') }}</button>
    </section>
  </div>
</template>

<style scoped>
.page {
  flex: 1;
  min-height: 0;
  padding: 0 var(--s4) 96px;
  display: flex;
  flex-direction: column;
  gap: var(--s4);
}

/* ---------- 发光板 ---------- */
.glow {
  position: relative;
  height: 132px;
  border-radius: var(--r-card);
  background:
    radial-gradient(80% 130% at 22% 0%, var(--glow), transparent 68%),
    radial-gradient(70% 110% at 78% 100%, var(--glow-dim), transparent 70%),
    var(--surface);
  border: 1px solid var(--hairline);
  box-shadow: var(--shadow-card);
  overflow: hidden;
  display: flex;
  align-items: center;
  padding: 0 var(--s5);
  transition: background 320ms linear;
}

.glow-orb {
  position: absolute;
  right: -26px;
  top: 50%;
  width: 150px;
  height: 150px;
  margin-top: -75px;
  border-radius: 50%;
  background: var(--glow);
  filter: blur(26px);
  opacity: 0.9;
  transition: opacity 200ms linear;
  pointer-events: none;
}
.glow-orb.breathing {
  animation: breathe 2.4s var(--ease-out) infinite;
}
@keyframes breathe {
  0%, 100% { transform: scale(0.94); }
  50% { transform: scale(1.06); }
}

.glow-meta {
  position: relative;
  z-index: 1;
}
.glow-name {
  font-size: 26px;
  font-weight: 650;
  letter-spacing: -0.03em;
  margin: 2px 0 1px;
}
.glow-rgb,
.glow-cmd {
  font-size: 10.5px;
  color: var(--text-faint);
  line-height: 1.6;
}

/* ---------- 颜色 ---------- */
.sec-head { margin-bottom: var(--s2); }

.swatches {
  display: grid;
  grid-template-columns: repeat(8, 1fr);
  gap: 6px;
}
@media (max-width: 380px) {
  .swatches { grid-template-columns: repeat(4, 1fr); }
}

.sw {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 5px;
  padding: 9px 2px 7px;
  border-radius: var(--r-chip);
  background: var(--surface);
  border: 1px solid var(--hairline);
  transition: transform var(--t-micro) var(--ease-out),
              border-color var(--t-micro) var(--ease-out);
}
.sw:active { transform: scale(0.95); }
.sw.on {
  border-color: var(--c);
  background: color-mix(in srgb, var(--c) 10%, var(--surface));
}

.dot {
  width: 20px;
  height: 20px;
  border-radius: 50%;
  background: var(--c);
  box-shadow: 0 0 0 1px rgba(0, 0, 0, 0.25) inset,
              0 0 12px color-mix(in srgb, var(--c) 55%, transparent);
}
.sw.off .dot {
  background: var(--surface-3);
  box-shadow: none;
  border: 1px dashed var(--hairline-strong);
}
.nm {
  font-size: 10px;
  color: var(--text-faint);
}
.sw.on .nm { color: var(--text); }

/* ---------- 通用块 ---------- */
.block {
  padding: var(--s4);
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}
.block-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.val {
  font-size: 12px;
  color: var(--text-dim);
}

.stepper {
  display: flex;
  align-items: center;
  gap: var(--s3);
}
.step {
  width: 38px;
  height: 38px;
  flex: none;
  border-radius: var(--r-chip);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 18px;
  color: var(--text-dim);
  transition: transform 90ms var(--ease-out);
}
.step:active { transform: scale(0.94); }

.bars {
  flex: 1;
  display: flex;
  gap: 4px;
  align-items: flex-end;
  height: 38px;
}
.bar {
  flex: 1;
  height: calc(10px + var(--i, 0) * 4px);
  min-height: 8px;
  border-radius: 3px;
  background: var(--surface-3);
  transition: background-color 160ms var(--ease-out), height 160ms var(--ease-out);
}
.bar:nth-child(1) { height: 9px; }
.bar:nth-child(2) { height: 12px; }
.bar:nth-child(3) { height: 16px; }
.bar:nth-child(4) { height: 21px; }
.bar:nth-child(5) { height: 27px; }
.bar:nth-child(6) { height: 32px; }
.bar:nth-child(7) { height: 38px; }
.bar.on {
  background: var(--c);
  box-shadow: 0 0 8px color-mix(in srgb, var(--c) 50%, transparent);
}

.hint {
  margin: 0;
  font-size: 10.5px;
  color: var(--text-faint);
}

/* ---------- 开关 ---------- */
.switch {
  width: 46px;
  height: 27px;
  border-radius: var(--r-pill);
  background: var(--surface-3);
  border: 1px solid var(--hairline);
  position: relative;
  transition: background-color var(--t-micro) var(--ease-out);
}
.switch .knob {
  position: absolute;
  top: 3px;
  left: 3px;
  width: 19px;
  height: 19px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 1px 3px rgba(0, 0, 0, 0.3);
  transition: transform var(--t-page) var(--ease-spring);
}
.switch.on {
  background: var(--accent-solid);
  border-color: transparent;
}
.switch.on .knob {
  transform: translateX(19px);
}

/* ---------- 分段控件 ---------- */
.seg {
  display: flex;
  gap: 4px;
  padding: 4px;
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
  transition: opacity 160ms var(--ease-out);
}
.seg.disabled { opacity: 0.45; pointer-events: none; }
.segbtn {
  flex: 1;
  height: 34px;
  border-radius: 10px;
  font-size: 12px;
  color: var(--text-dim);
  transition: background-color var(--t-micro) var(--ease-out),
              color var(--t-micro) var(--ease-out);
}
.segbtn.on {
  background: var(--surface);
  color: var(--text);
  font-weight: 600;
  box-shadow: 0 1px 3px rgba(0, 0, 0, 0.16);
}

/* ---------- 双滑杆 ---------- */
.range-row {
  display: grid;
  grid-template-columns: auto 1fr;
  gap: 8px var(--s3);
  align-items: center;
  transition: opacity 160ms var(--ease-out);
}
.range-row.disabled { opacity: 0.45; pointer-events: none; }
.lab {
  font-size: 10.5px;
  color: var(--text-faint);
}

.range {
  -webkit-appearance: none;
  appearance: none;
  height: 3px;
  border-radius: 2px;
  background: var(--hairline-strong);
  outline: none;
  width: 100%;
}
.range::-webkit-slider-thumb {
  -webkit-appearance: none;
  width: 18px;
  height: 18px;
  border-radius: 50%;
  background: var(--accent-solid);
  box-shadow: 0 0 0 4px var(--accent-soft);
}

.broad {
  width: 100%;
  height: 44px;
  border-radius: var(--r-chip);
  background: var(--accent-solid);
  color: var(--accent-ink);
  font-weight: 650;
  font-size: 13px;
}
.broad:disabled {
  background: var(--surface-3);
  color: var(--text-faint);
}
</style>
