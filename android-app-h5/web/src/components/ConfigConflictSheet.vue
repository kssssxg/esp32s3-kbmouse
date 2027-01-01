<script setup lang="ts">
/**
 * 配置冲突弹窗：设备上的配置和手机上存的不一致时弹出。
 * 逐字段对照「设备值 / 手机值」，每项单独选，最后一次性写回。
 */
import { ref, watch, computed } from 'vue'
import { state, adoptDeviceCfg, pushCfgToDevice, buzz, toast } from '@/state/store'
import { t } from '@/lib/i18n'

const open = computed(() => state.cfgConflicts.length > 0 && !dismissed.value)

const dismissed = ref(false)
/** 每一项的选择：'device' | 'phone'，默认留在手机侧 */
const choice = ref<Record<string, 'device' | 'phone'>>({})

watch(
  () => state.cfgConflicts,
  (list) => {
    dismissed.value = false
    const next: Record<string, 'device' | 'phone'> = {}
    for (const c of list) next[c.key] = 'phone'
    choice.value = next
  },
  { deep: true, immediate: true },
)

function pick(key: string, side: 'device' | 'phone') {
  choice.value = { ...choice.value, [key]: side }
  buzz()
}

function useAllDevice() {
  buzz()
  adoptDeviceCfg()
}

function useAllPhone() {
  buzz()
  // 全部按手机侧覆盖到设备
  const p = state.prefs
  if (pushCfgToDevice({ sendMode: p.sendMode, charGap: p.charGap, nlPause: p.nlPause })) {
    toast(t('已用手机配置覆盖设备'), 'ok')
  }
  dismissed.value = true
}

/** 逐项确认：按每项的选择拼出最终配置写回设备 */
function applyPicked() {
  const d = state.deviceCfg
  if (!d) return
  const out = {
    mtu: choice.value.mtu === 'device' ? d.mtu : state.mtu.mtu,
    frag: choice.value.frag === 'device' ? d.frag : state.mtu.frag,
    sendMode: choice.value.sendMode === 'device' ? d.sendMode : state.prefs.sendMode,
    charGap: choice.value.charGap === 'device' ? d.charGap : state.prefs.charGap,
    nlPause: choice.value.nlPause === 'device' ? d.nlPause : state.prefs.nlPause,
  }
  // 设备侧胜出的项同步回本地，保证下次不再报冲突
  if (choice.value.sendMode === 'device') state.prefs.sendMode = d.sendMode
  if (choice.value.charGap === 'device') state.prefs.charGap = d.charGap
  if (choice.value.nlPause === 'device') state.prefs.nlPause = d.nlPause
  if (pushCfgToDevice(out)) {
    toast(t('已按你的选择同步'), 'ok')
    dismissed.value = true
  }
}

function later() {
  dismissed.value = true
  state.cfgConflicts = []
}
</script>

<template>
  <transition name="sheet">
    <div v-if="open" class="scrim" @click.self="later">
      <div class="sheet" role="dialog" aria-modal="true" aria-labelledby="cfg-title">
        <div class="head">
          <span class="eyebrow">{{ t('配置同步') }}</span>
          <button class="x" @click="later" :aria-label="t('关闭')">✕</button>
        </div>

        <h2 id="cfg-title" class="title">{{ t('设备配置与手机不一致') }}</h2>
        <p class="sub">
          {{ t('共 {n} 项不同。逐项选择要保留哪一侧，或直接全部用某一侧覆盖。', { n: state.cfgConflicts.length }) }}
        </p>

        <ul class="rows">
          <li v-for="c in state.cfgConflicts" :key="c.key" class="row">
            <div class="row-head">
              <span class="label">{{ c.label }}</span>
              <span class="mono key">{{ c.key }}</span>
            </div>
            <div class="picks">
              <button
                class="pick"
                :class="{ on: choice[c.key] === 'device' }"
                @click="pick(c.key, 'device')"
              >
                <span class="side">{{ t('设备') }}</span>
                <span class="val mono">{{ c.device }}</span>
              </button>
              <button
                class="pick"
                :class="{ on: choice[c.key] === 'phone' }"
                @click="pick(c.key, 'phone')"
              >
                <span class="side">{{ t('手机') }}</span>
                <span class="val mono">{{ c.phone }}</span>
              </button>
            </div>
          </li>
        </ul>

        <div class="quick">
          <button class="qbtn" @click="useAllDevice">{{ t('全部用设备') }}</button>
          <button class="qbtn" @click="useAllPhone">{{ t('全部用手机') }}</button>
        </div>

        <button class="broad" @click="applyPicked">{{ t('按我的选择同步') }}</button>
      </div>
    </div>
  </transition>
</template>

<style scoped>
.scrim {
  position: fixed;
  inset: 0;
  z-index: 90;
  background: var(--scrim);
  display: flex;
  align-items: flex-end;
  justify-content: center;
  backdrop-filter: blur(2px);
}
.sheet {
  width: 100%;
  max-width: 560px;
  max-height: 86vh;
  overflow-y: auto;
  background: var(--surface);
  border-radius: var(--r-sheet) var(--r-sheet) 0 0;
  border-top: 1px solid var(--hairline);
  box-shadow: var(--shadow-sheet);
  padding: var(--s4) var(--s4) calc(var(--inset-bottom) + var(--s5));
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}

.head {
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.x {
  width: 32px;
  height: 32px;
  border-radius: 50%;
  background: var(--surface-2);
  color: var(--text-dim);
  font-size: 13px;
}

.title {
  margin: 0;
  font-size: 17px;
  font-weight: 650;
  letter-spacing: -0.02em;
  color: var(--text);
}
.sub {
  margin: 0;
  font-size: 12px;
  line-height: 1.6;
  color: var(--text-dim);
}

.rows {
  list-style: none;
  margin: 0;
  padding: 0;
  display: flex;
  flex-direction: column;
  gap: var(--s2);
}
.row {
  padding: var(--s3);
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
}
.row-head {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  margin-bottom: 8px;
}
.label {
  font-size: 12.5px;
  font-weight: 600;
  color: var(--text);
}
.key {
  font-size: 10px;
  color: var(--text-faint);
}

.picks {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 8px;
}
.pick {
  display: flex;
  flex-direction: column;
  gap: 3px;
  padding: 9px 10px;
  border-radius: var(--r-cap);
  background: var(--surface);
  border: 1px solid var(--hairline);
  text-align: left;
  transition: border-color var(--t-micro) var(--ease-out),
              background-color var(--t-micro) var(--ease-out);
}
.pick.on {
  border-color: var(--accent-solid);
  background: var(--accent-soft);
}
.side {
  font-size: 10px;
  color: var(--text-faint);
  letter-spacing: 0.06em;
}
.pick.on .side {
  color: var(--accent);
}
.val {
  font-size: 13px;
  font-weight: 600;
  color: var(--text);
}

.quick {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 8px;
}
.qbtn {
  height: 40px;
  border-radius: var(--r-chip);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 12.5px;
  color: var(--text-dim);
}
.qbtn:active {
  transform: scale(0.98);
}

.broad {
  height: 48px;
  border-radius: var(--r-chip);
  background: var(--accent-solid);
  color: var(--accent-ink);
  font-weight: 650;
  font-size: 14px;
}

.sheet-enter-active,
.sheet-leave-active {
  transition: opacity var(--t-sheet) var(--ease-out);
}
.sheet-enter-active .sheet,
.sheet-leave-active .sheet {
  transition: transform var(--t-sheet) var(--ease-out);
}
.sheet-enter-from,
.sheet-leave-to {
  opacity: 0;
}
.sheet-enter-from .sheet,
.sheet-leave-to .sheet {
  transform: translateY(100%);
}
</style>
