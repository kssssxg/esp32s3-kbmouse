<script setup lang="ts">
/**
 * 设置页：打字引擎、中文处理、主题、触感、高级操作。
 * 危险操作（写注册表）单独隔开，二次确认后才执行。
 */
import { ref, computed, onMounted } from 'vue'
import Sheet from '@/components/Sheet.vue'
import { CN_MODES } from '@/lib/keymap'
import { state, buzz, send, setStatus, log, toast, savePrefs, syncEngine, setTheme, applyMtuState, type ThemeMode } from '@/state/store'
import { call } from '@/lib/bridge'
import { t, lang, setLang } from '@/lib/i18n'

const showHexConfirm = ref(false)
const showCnSheet = ref(false)

function guard(): boolean {
  if (state.ble.ready) return true
  toast(t('先连接 ESP 键盘'), 'err')
  return false
}

function applyGaps() {
  state.prefs.charGap = Math.max(1, Math.min(255, Number(state.prefs.charGap) || 40))
  state.prefs.nlPause = Math.max(0, Math.min(255, Number(state.prefs.nlPause) || 200))
  savePrefs()
  syncEngine()
  buzz()
  // 固件调速模式下立即把新节奏写进设备，避免下次连接又弹配置冲突
  if (state.ble.ready && state.prefs.sendMode === 2) {
    send('cfg.apply', {
      sendMode: 2,
      charGap: state.prefs.charGap,
      nlPause: state.prefs.nlPause,
    })
  }
  toast(t('已保存'), 'ok')
}

function setCnMode(id: number) {
  state.prefs.cnMode = id as 0 | 1 | 2 | 3
  savePrefs()
  syncEngine()
  buzz()
  setStatus(t('中文模式：{mode}', { mode: t(CN_MODES[id].name) }))
  showCnSheet.value = false
}

function hapticToggle() {
  state.prefs.haptics = !state.prefs.haptics
  savePrefs()
  if (state.prefs.haptics) buzz()
}

function writeHexNumpad() {
  showHexConfirm.value = false
  if (!guard()) return
  if (send('send', { cmd: 'autoHexNumpad' })) {
    log(t('自动打开 CMD 写入 EnableHexNumpad=1'), 'out')
    setStatus(t('正在打字写入注册表（写完需重启电脑）'))
  }
}

const themes: { id: ThemeMode; label: string }[] = [
  { id: 'system', label: '跟随系统' },
  { id: 'light', label: '浅色' },
  { id: 'dark', label: '深色' },
]

// ---------------- 设备名 ----------------
const devName = ref(state.ble.device ?? '')

/** UTF-8 字节数（中文 3 字节），与固件校验一致 */
const nameBytes = computed(() => new TextEncoder().encode(devName.value).length)

function doRename() {
  const n = devName.value.trim()
  if (!n) { toast(t('名字不能为空'), 'err'); return }
  const b = new TextEncoder().encode(n).length
  if (b > 20) { toast(t('名字 {n} 字节，超过 20 字节上限', { n: b }), 'err'); return }
  if (!guard()) return
  buzz()
  if (send('device.rename', { name: n })) {
    log(t('请求改名 → {name}（{bytes} 字节）', { name: n, bytes: b }), 'out')
    setStatus(t('已发送改名请求，设备将断连重启广播'))
  }
}

// ---------------- MTU ----------------
const mtuModes = [
  { id: 0, short: '系统默认', hint: '不主动协商，用系统分配的 MTU（常见 23，部分机型 247）' },
  { id: 1, short: '二分探测', hint: '从 517 开始试，失败自动降级 247 / 185 / 128，每轮间隔 300ms 防队列拥堵' },
  { id: 2, short: '固定值', hint: '只请求你选定的那一个值，失败直接回退 23' },
  { id: 3, short: '手动指定', hint: '自己填 MTU（23–517），单次请求，适合已知机型' },
]

function setMtuMode(id: number) {
  state.prefs.mtuMode = id
  savePrefs()
  buzz()
  setStatus(t('MTU 模式：{mode}', { mode: t(mtuModes[id].short) }))
}

function clampManual() {
  const v = Number(state.prefs.mtuManual) || 247
  state.prefs.mtuManual = Math.max(23, Math.min(517, Math.round(v)))
  savePrefs()
}

function doProbeMtu() {
  if (!guard()) return
  buzz()
  const ok = send('mtu.probe', {
    mode: state.prefs.mtuMode,
    fixed: state.prefs.mtuFixed,
    manual: state.prefs.mtuManual,
  })
  if (ok) {
    log(t('开始 MTU 测速（{mode}）', { mode: t(mtuModes[state.prefs.mtuMode].short) }), 'out')
    setStatus(t('正在测速…'))
  }
}

// ---------------- 发送模式 ----------------
const sendModeNames = ['固件内置', 'App 控速', '固件调速']
const sendModeHints = [
  '整段交给固件，按内置 12ms 固定节奏打字，最快',
  '逐条发单键 tap，由手机自己控间隔，最灵活但最慢',
  '文字按 MTU 切片，包头带上键间隔与换行停顿，固件按参数打',
]

function setSendMode(i: number) {
  state.prefs.sendMode = i
  savePrefs()
  syncEngine()
  buzz()
  setStatus(t('发送模式：{name}', { name: t(sendModeNames[i]) }))
  // 立即把选择同步到设备，避免下次连接又弹冲突
  if (state.ble.ready) send('cfg.apply', { sendMode: i })
}

// 进入设置页时主动拉一次 MTU 状态（否则只在测速/变化时才有值）
onMounted(() => {
  const r = call<Record<string, unknown>>('mtu.state')
  if (r.ok && r.data) applyMtuState(r.data as never)
})
</script>

<template>
  <div class="page scroll-y">
    <!-- 语言 -->
    <section class="card block">
      <div class="block-head"><span class="eyebrow">{{ t('语言') }}</span></div>
      <div class="seg">
        <button class="segbtn" :class="{ on: lang === 'zh' }" @click="setLang('zh'); buzz()">中文</button>
        <button class="segbtn" :class="{ on: lang === 'en' }" @click="setLang('en'); buzz()">English</button>
      </div>
      <p class="hint">{{ t('界面语言，立即生效。') }}</p>
    </section>


    <!-- 中文处理 -->
    <section class="card block">
      <div class="block-head">
        <span class="eyebrow">{{ t('中文处理') }}</span>
        <span class="mono small">{{ ['skip', 'alt', 'csu', 'pinyin'][state.prefs.cnMode] }}</span>
      </div>
      <button class="picker" @click="showCnSheet = true">
        <span>{{ t(CN_MODES[state.prefs.cnMode].name) }}</span>
        <svg viewBox="0 0 24 24" fill="none">
          <path d="M9 6l6 6-6 6" stroke="currentColor" stroke-width="2"
                stroke-linecap="round" stroke-linejoin="round" />
        </svg>
      </button>
      <p class="hint">{{ t(CN_MODES[state.prefs.cnMode].hint) }}</p>
    </section>

    <!-- 外观 -->
    <section class="card block">
      <div class="block-head"><span class="eyebrow">{{ t('外观') }}</span></div>
      <div class="seg">
        <button
          v-for="th in themes"
          :key="th.id"
          class="segbtn"
          :class="{ on: state.theme === th.id }"
          @click="setTheme(th.id); buzz()"
        >{{ t(th.label) }}</button>
      </div>
      <p class="hint">{{ t('默认跟随系统深浅色；手动选择会被记住。') }}</p>
    </section>

    <!-- 交互 -->
    <section class="card block">
      <div class="block-head"><span class="eyebrow">{{ t('交互') }}</span></div>
      <label class="toggle-row" @click.prevent="hapticToggle()">
        <span>{{ t('按键震动') }}</span>
        <span class="switch" :class="{ on: state.prefs.haptics }"><span class="knob"></span></span>
      </label>
      <div class="dual">
        <label class="numfield">
          <span class="lab">{{ t('连发间隔 ms') }}</span>
          <input
            v-model.number="state.prefs.repeatMs"
            class="num mono"
            inputmode="numeric"
            @change="savePrefs()"
          />
        </label>
      </div>
      <p class="hint">
        {{ t('连发不用开关：按住底部工具条的「连发」按钮，再按住任意键，该键就连续触发；松开任意一个即停止。长按永远是「按住不放」。') }}
      </p>
    </section>

    <!-- 设备 -->
    <section class="card block">
      <div class="block-head">
        <span class="eyebrow">{{ t('设备') }}</span>
        <span class="mono small">{{ state.ble.device ?? '—' }}</span>
      </div>
      <label class="numfield">
        <span class="lab">{{ t('蓝牙名称') }}</span>
        <input
          v-model="devName"
          class="num mono txt"
          maxlength="20"
          :placeholder="t('1–20 字节，允许中文')"
          spellcheck="false"
        />
      </label>
      <p class="hint">
        {{ t('改名后设备会立即断连并用新名字重启广播，需要重新扫描连接。') }}
        <span class="mono">{{ t('{n} 字节', { n: nameBytes }) }}</span>
      </p>
      <button class="wide" @click="doRename">{{ t('保存设备名') }}</button>
    </section>

    <!-- 连接 · MTU -->
    <section class="card block">
      <div class="block-head">
        <span class="eyebrow">{{ t('连接 · MTU') }}</span>
        <span class="mono small">{{ state.mtu.mtu }} / {{ t('分片 {n}', { n: state.mtu.frag }) }}</span>
      </div>
      <div class="seg">
        <button
          v-for="m in mtuModes"
          :key="m.id"
          class="segbtn"
          :class="{ on: state.prefs.mtuMode === m.id }"
          @click="setMtuMode(m.id)"
        >{{ t(m.short) }}</button>
      </div>
      <p class="hint">{{ t(mtuModes[state.prefs.mtuMode].hint) }}</p>

      <div v-if="state.prefs.mtuMode === 2" class="dual">
        <label class="numfield">
          <span class="lab">{{ t('固定 MTU') }}</span>
          <select v-model.number="state.prefs.mtuFixed" class="num mono" @change="savePrefs()">
            <option :value="517">517</option>
            <option :value="247">247</option>
            <option :value="185">185</option>
            <option :value="128">128</option>
          </select>
        </label>
      </div>
      <div v-if="state.prefs.mtuMode === 3" class="dual">
        <label class="numfield">
          <span class="lab">{{ t('手动 MTU（23–517）') }}</span>
          <input
            v-model.number="state.prefs.mtuManual"
            class="num mono"
            inputmode="numeric"
            @change="clampManual"
          />
        </label>
      </div>

      <button class="wide" :disabled="!state.ble.ready" @click="doProbeMtu">{{ t('开始测速') }}</button>
      <p class="hint">
        {{ t('实测结果：MTU') }} <b class="mono">{{ state.mtu.mtu }}</b> ·
        {{ t('可用分片') }} <b class="mono">{{ state.mtu.frag }}</b> {{ t('字节') }} ·
        {{ t('模式') }} <b>{{ t(state.mtu.modeName) }}</b>
        <span v-if="!state.mtu.probed"> · {{ t('尚未测速') }}</span>
      </p>
    </section>

    <!-- 发送模式（唯一的速度配置入口） -->
    <section class="card block">
      <div class="block-head">
        <span class="eyebrow">{{ t('发送模式') }}</span>
        <span class="mono small">{{ t(sendModeNames[state.prefs.sendMode]) }}</span>
      </div>
      <div class="seg">
        <button
          v-for="(n, i) in sendModeNames"
          :key="n"
          class="segbtn"
          :class="{ on: state.prefs.sendMode === i }"
          @click="setSendMode(i)"
        >{{ t(n) }}</button>
      </div>
      <p class="hint">{{ t(sendModeHints[state.prefs.sendMode]) }}</p>

      <!-- 只有「固件调速」用得上这两个值 -->
      <div v-if="state.prefs.sendMode === 2" class="dual">
        <label class="numfield">
          <span class="lab">{{ t('键间隔 ms') }}</span>
          <input
            v-model.number="state.prefs.charGap"
            class="num mono"
            inputmode="numeric"
            @change="applyGaps"
          />
        </label>
        <label class="numfield">
          <span class="lab">{{ t('换行停 ms') }}</span>
          <input
            v-model.number="state.prefs.nlPause"
            class="num mono"
            inputmode="numeric"
            @change="applyGaps"
          />
        </label>
      </div>
      <p v-if="state.prefs.sendMode === 2" class="hint">
        {{ t('这两个值会随每个数据包一起下发（各 1 字节，0–255ms），固件按包内参数打字。') }}
      </p>
    </section>

    <!-- 高级 -->
    <section class="card block danger-zone">
      <div class="block-head"><span class="eyebrow">{{ t('高级 · Windows') }}</span></div>
      <button class="wide danger" @click="showHexConfirm = true">{{ t('写入十六进制 Alt 码注册表') }}</button>
      <p class="hint">
        {{ t('自动打开 CMD 执行 reg add ... EnableHexNumpad=1。写入后需重启电脑，Windows 才支持按住 Alt + 小键盘「+」再敲十六进制码点。') }}
      </p>
    </section>

    <div class="foot mono">
      {{ t('ESP 键盘 H5 · 界面 Vue 3 · 传输原生 BLE') }}
      <span v-if="state.previewOnly">· {{ t('当前为浏览器预览') }}</span>
    </div>
  </div>

  <Sheet :open="showCnSheet" :title="t('中文处理方式')" @close="showCnSheet = false">
    <ul class="opts">
      <li v-for="m in CN_MODES" :key="m.id">
        <button class="opt" :class="{ on: state.prefs.cnMode === m.id }" @click="setCnMode(m.id)">
          <span class="radio"></span>
          <span class="opt-body">
            <b>{{ t(m.name) }}</b>
            <em>{{ t(m.hint) }}</em>
          </span>
        </button>
      </li>
    </ul>
  </Sheet>

  <Sheet :open="showHexConfirm" :title="t('确认写入注册表？')" @close="showHexConfirm = false">
    <p class="warn">
      {{ t('这条操作会通过 ESP 键盘模拟按键，依次打开 CMD 并输入命令。过程中请不要在电脑上做别的事。') }}
    </p>
    <div class="kv mono">
      <span>{{ t('目标') }}</span><span>HKCU\Control Panel\Input Method</span>
      <span>{{ t('键值') }}</span><span>EnableHexNumpad = 1</span>
    </div>
    <button class="wide danger" @click="writeHexNumpad">{{ t('确认写入') }}</button>
  </Sheet>
</template>

<style scoped>
.page {
  flex: 1;
  min-height: 0;
  padding: 0 var(--s4) 96px;
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}

.block {
  padding: var(--s4);
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}
.block-head {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
}
.small { font-size: 10.5px; color: var(--text-faint); }

.hint {
  margin: 0;
  font-size: 11px;
  line-height: 1.6;
  color: var(--text-faint);
}

/* 分段 */
.seg {
  display: flex;
  gap: 4px;
  padding: 4px;
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
}
.segbtn {
  flex: 1;
  height: 36px;
  border-radius: 10px;
  font-size: 12.5px;
  color: var(--text-dim);
  transition: background-color var(--t-micro) var(--ease-out), color var(--t-micro) var(--ease-out);
}
.segbtn.on {
  background: var(--surface);
  color: var(--text);
  font-weight: 600;
  box-shadow: 0 1px 3px rgba(0, 0, 0, 0.16);
}

/* 数字输入 */
.dual {
  display: flex;
  align-items: flex-end;
  gap: var(--s2);
  transition: opacity 160ms var(--ease-out);
}
.dual.disabled { opacity: 0.42; pointer-events: none; }

.numfield {
  flex: 1;
  display: flex;
  flex-direction: column;
  gap: 5px;
}
.lab {
  font-size: 10.5px;
  color: var(--text-faint);
}
.num {
  height: 40px;
  padding: 0 var(--s3);
  border-radius: 10px;
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
  font-size: 13px;
  color: var(--text);
  outline: none;
  width: 100%;
}
.num:focus { border-color: var(--accent); }

.apply {
  height: 40px;
  padding: 0 var(--s4);
  border-radius: 10px;
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 12.5px;
  color: var(--text);
  font-weight: 600;
  flex: none;
}

/* 选择器 */
.picker {
  display: flex;
  align-items: center;
  justify-content: space-between;
  height: 44px;
  padding: 0 var(--s3);
  border-radius: 10px;
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
  font-size: 13px;
  color: var(--text);
}
.picker svg { width: 16px; height: 16px; color: var(--text-faint); }

/* 开关行 */
.toggle-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: var(--s4);
  padding: 4px 0;
  font-size: 13px;
  cursor: pointer;
}
.sub {
  display: block;
  font-style: normal;
  font-size: 10.5px;
  color: var(--text-faint);
  margin-top: 3px;
  line-height: 1.5;
}
.switch {
  width: 46px;
  height: 27px;
  flex: none;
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
.switch.on .knob { transform: translateX(19px); }

/* 危险区 */
.danger-zone { border-color: color-mix(in srgb, var(--danger) 26%, var(--hairline)); }
.wide {
  height: 44px;
  border-radius: 10px;
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 13px;
  font-weight: 600;
  width: 100%;
  color: var(--text);
}
.wide.danger {
  background: color-mix(in srgb, var(--danger) 12%, var(--surface));
  border-color: color-mix(in srgb, var(--danger) 40%, transparent);
  color: var(--danger);
}

.foot {
  text-align: center;
  font-size: 9.5px;
  color: var(--text-faint);
  padding: var(--s4) 0 var(--s2);
  line-height: 1.7;
}

/* 弹层内容 */
.opts {
  list-style: none;
  margin: 0 0 var(--s4);
  padding: 0;
  display: flex;
  flex-direction: column;
  gap: 6px;
}
.opt {
  display: flex;
  align-items: flex-start;
  gap: var(--s3);
  width: 100%;
  text-align: left;
  padding: var(--s3);
  border-radius: var(--r-chip);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
}
.opt.on {
  border-color: var(--accent);
  background: var(--accent-soft);
}
.radio {
  width: 16px;
  height: 16px;
  border-radius: 50%;
  border: 2px solid var(--hairline-strong);
  flex: none;
  margin-top: 2px;
  transition: border-color var(--t-micro) var(--ease-out);
}
.opt.on .radio {
  border-color: var(--accent);
  background: radial-gradient(circle, var(--accent) 45%, transparent 50%);
}
.opt-body { display: flex; flex-direction: column; gap: 3px; }
.opt-body b { font-size: 13px; font-weight: 600; }
.opt-body em {
  font-style: normal;
  font-size: 10.5px;
  color: var(--text-faint);
  line-height: 1.5;
}

.warn {
  margin: 0 0 var(--s3);
  font-size: 12px;
  line-height: 1.65;
  color: var(--text-dim);
}
.kv {
  display: grid;
  grid-template-columns: auto 1fr;
  gap: 6px var(--s4);
  font-size: 11px;
  padding: var(--s3);
  border-radius: 10px;
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
  margin-bottom: var(--s4);
  color: var(--text-dim);
}
.kv span:nth-child(odd) { color: var(--text-faint); }
</style>
