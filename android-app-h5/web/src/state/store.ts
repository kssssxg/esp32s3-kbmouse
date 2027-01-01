import { reactive, computed } from 'vue'
import { call, getPrefJson, setPrefJson, getPref, nativeState } from '@/lib/bridge'
import { REMOTE_KEYS, usageHex, AXIS_CENTER, HAT_CENTER } from '@/lib/deviceMap'
import { t, trNative, lang } from '@/lib/i18n'

export type Page = 'keyboard' | 'mouse' | 'gamepad' | 'remote' | 'led' | 'settings'
export type ThemeMode = 'system' | 'light' | 'dark'

export interface Prefs {
  theme: ThemeMode
  charGap: number
  nlPause: number
  /** 0 跳过 / 1 Alt 码 / 2 Ctrl+Shift+U / 3 拼音 */
  cnMode: 0 | 1 | 2 | 3
  ledPreset: number
  ledBright: number
  breathOn: boolean
  breathMode: number
  breathPeriodIdx: number
  breathMin: number
  breathMax: number
  haptics: boolean
  /** 连发间隔（按住「连发」按钮 + 按住某个键时的重复毫秒数） */
  repeatMs: number
  /** 触摸板灵敏度倍率 */
  touchSens: number
  /** 快捷文本收藏 */
  favorites: string[]
  // ---- 与固件同步的连接参数 ----
  /** MTU 测速模式：0 系统默认 / 1 二分 / 2 固定 / 3 手动 */
  mtuMode: number
  /** 固定值模式选择的 MTU */
  mtuFixed: number
  /** 手动模式填的 MTU */
  mtuManual: number
  /** 发送模式：0 固件内置 / 1 App 控速 / 2 固件调速 */
  sendMode: number
  // ---- 手柄 ----
  /** 摇杆灵敏度（1..12，越大光标/摇杆动得越猛） */
  padSens: number
  /** 摇杆死区（像素比例，0..0.3） */
  padDead: number
  /** 扳机是否一触到底（true = 点一下就是 255） */
  padTrigFull: boolean
  /** 手柄按钮连发间隔 ms */
  padRepeatMs: number
  /** 宏预设，最多 5 条；每条是一串 {btn, hold} 顺序 */
  padMacros: string[]
  // ---- 遥控器 ----
  /** 遥控长按多久转连发 ms */
  remHoldToRepeat: number
  /** 遥控连发间隔 ms */
  remRepeatMs: number
  /** 线性键步进（滑条一格对应几次点按） */
  remStep: number
}

const DEFAULTS: Prefs = {
  theme: 'system',
  charGap: 40,
  nlPause: 200,
  cnMode: 0,
  ledPreset: 0,
  ledBright: 12,
  breathOn: false,
  breathMode: 0,
  breathPeriodIdx: 1,
  breathMin: 30,
  breathMax: 255,
  haptics: true,
  repeatMs: 60,
  touchSens: 6,
  favorites: [],
  mtuMode: 1,
  mtuFixed: 247,
  mtuManual: 247,
  sendMode: 0,
  padSens: 6,
  padDead: 0.08,
  padTrigFull: false,
  padRepeatMs: 80,
  padMacros: [],
  remHoldToRepeat: 600,
  remRepeatMs: 120,
  remStep: 2,
}

/** 扫描到的设备（原生推 scan.result） */
export interface DeviceItem {
  name: string
  address: string
  rssi: number
}

/** 固件上报的配置（cfg: 回包） */
export interface DeviceCfg {
  name: string
  mtu: number
  frag: number
  sendMode: number
  charGap: number
  nlPause: number
}

/** MTU 实测状态（native ble.mtu 事件） */
export interface MtuState {
  mtu: number
  frag: number
  mode: number
  modeName: string
  fixed: number
  manual: number
  probed: boolean
}

export interface LogItem {
  id: number
  at: string
  text: string
  kind: 'out' | 'in' | 'err'
}

const initialNative = nativeState()

export const state = reactive({
  page: 'keyboard' as Page,
  theme: ((getPref('theme_mode') as ThemeMode) ?? DEFAULTS.theme) as ThemeMode,
  systemDark: initialNative.systemDark,
  prefs: getPrefJson<Prefs>('prefs', DEFAULTS),
  // 蓝牙态：由原生 ble.state / 各事件驱动
  ble: {
    connected: initialNative.ble?.connected ?? false,
    ready: initialNative.ble?.ready ?? false,
    device: (initialNative.ble?.device ?? null) as string | null,
    address: (initialNative.ble?.address ?? null) as string | null,
    scanning: false,
    sending: false,
    queued: 0,
    /** 上次连过的设备，用于「重连」按钮与自动重连提示 */
    lastDevice: (initialNative.ble?.lastDevice ?? null) as string | null,
    lastAddress: (initialNative.ble?.lastAddress ?? null) as string | null,
    /** 自动重连进度：0 = 未在重连 */
    reconnect: 0,
    reconnectMax: 3,
  },
  /** 扫描到的设备列表（原生 scan.result 推送） */
  devices: [] as DeviceItem[],
  /** MTU 实测状态 */
  mtu: { mtu: 23, frag: 0, mode: 1, modeName: '二分探测', fixed: 247, manual: 247, probed: false } as MtuState,
  /** 固件上报的配置 */
  deviceCfg: null as DeviceCfg | null,
  /** 配置冲突项（连接后比对得出，非空则弹窗） */
  cfgConflicts: [] as { key: string; label: string; device: string; phone: string }[],
  hasPerm: initialNative.hasPerm,
  previewOnly: !window.EspBridge,
  status: t('就绪 · 扫描后连接 ESP 键盘'),
  logs: [] as LogItem[],
  toast: null as { text: string; kind: 'info' | 'ok' | 'err'; id: number } | null,
  consoleOpen: false,
  // 修饰键三态：0 无 / 1 一次性 / 2 常驻
  locks: { Ctrl: 0, Shift: 0, Alt: 0, Win: 0 } as Record<string, number>,
  heldKey: null as string | null,
  /** 「连发」按钮是否被按住：此时按住任意键 = 该键连发 */
  repeatArm: false,
  // ==================== 手柄 / 遥控器 ====================
  /** 固件是否带手柄/遥控（收到 hremote:list 回执才 true） */
  padOk: false,
  /** 固件不支持时的提示文案（页面上直接显示） */
  padReason: '' as string,
  /** 手柄当前帧，字段与固件 9 字节报表一一对应 */
  pad: {
    x: AXIS_CENTER,
    y: AXIS_CENTER,
    z: AXIS_CENTER,
    rz: AXIS_CENTER,
    hat: HAT_CENTER,
    /** 12 位按钮位图 */
    btn: 0,
    /** 扳机 0..255 */
    lt: 0,
    rt: 0,
  },
  /** 遥控器当前按住的 usage（最多 3 个，与固件一致） */
  remoteHeld: [] as number[],
  /** 遥控器原始探针输入 */
  remoteProbe: '',
})

/** 合并缺省值，避免旧版本存储字段缺失导致 undefined */
state.prefs = { ...DEFAULTS, ...state.prefs }

let logSeq = 0
let toastSeq = 0

export const resolvedDark = computed(() => {
  if (state.theme === 'dark') return true
  if (state.theme === 'light') return false
  return state.systemDark
})

export const lockedMods = computed(() => {
  let m = 0
  if (state.locks.Ctrl) m |= 1
  if (state.locks.Shift) m |= 2
  if (state.locks.Alt) m |= 4
  if (state.locks.Win) m |= 8
  return m
})

export const lockedNames = computed(() =>
  Object.entries(state.locks)
    .filter(([, v]) => v > 0)
    .map(([k]) => k),
)

export function applyTheme(): void {
  const dark = resolvedDark.value
  document.documentElement.setAttribute('data-theme', dark ? 'dark' : 'light')
  const meta = document.querySelector('meta[name="theme-color"]')
  if (meta) meta.setAttribute('content', dark ? '#0E1116' : '#F3F4F6')
}

export function setTheme(mode: ThemeMode): void {
  state.theme = mode
  call('theme.set', { mode })
  setPrefJson('theme_mode_raw', mode)
  applyTheme()
}

/** 系统深浅色变化（原生推过来） */
export function onSystemTheme(systemDark: boolean, mode?: ThemeMode): void {
  state.systemDark = systemDark
  if (mode) state.theme = mode
  applyTheme()
}

export function savePrefs(): void {
  setPrefJson('prefs', state.prefs)
}

/**
 * 把打字引擎参数同步给原生。
 * 注意：前端只有「发送模式」一个速度开关（sendMode），
 * 原生的 typeMode 是历史字段，这里由 sendMode 推导：
 *   sendMode 1（App 控速）→ typeMode 1（原生逐字发 tap）
 *   其余 → typeMode 0（原生整段发 type:）
 */
export function syncEngine(): void {
  call('engine.config', {
    typeMode: state.prefs.sendMode === 1 ? 1 : 0,
    charGap: state.prefs.charGap,
    nlPause: state.prefs.nlPause,
    cnMode: state.prefs.cnMode,
  })
}

export function setStatus(text: string): void {
  state.status = text
}

export function log(text: string, kind: LogItem['kind'] = 'out'): void {
  const d = new Date()
  const at =
    String(d.getHours()).padStart(2, '0') +
    ':' +
    String(d.getMinutes()).padStart(2, '0') +
    ':' +
    String(d.getSeconds()).padStart(2, '0')
  state.logs.unshift({ id: ++logSeq, at, text, kind })
  if (state.logs.length > 200) state.logs.length = 200
}

export function toast(text: string, kind: 'info' | 'ok' | 'err' = 'info'): void {
  const id = ++toastSeq
  state.toast = { text, kind, id }
  window.setTimeout(() => {
    if (state.toast && state.toast.id === id) state.toast = null
  }, 2200)
}

export function buzz(): void {
  if (!state.prefs.haptics) return
  call('haptic')
}

/**
 * 统一发送入口：空壳阶段蓝牙未接入时，如实告知而不假装成功。
 * 返回是否真的发出去了。
 */
export function send(action: string, payload: Record<string, unknown> = {}): boolean {
  const r = call(action, payload)
  if (!r.ok) {
    const msg = r.error ? trNative(r.error) : t('发送失败')
    toast(msg, 'err')
    log(msg, 'err')
    return false
  }
  return true
}

export function clearOneShotLocks(): void {
  for (const n of Object.keys(state.locks)) {
    if (state.locks[n] === 1) state.locks[n] = 0
  }
}

// ==================== 蓝牙状态 / 扫描列表 ====================

/** 原生 ble.state 事件：把连接态写回 store */
export function applyBleState(s: Partial<typeof state.ble> | null | undefined): void {
  if (!s) return
  const b = state.ble
  if (typeof s.connected === 'boolean') b.connected = s.connected
  if (typeof s.ready === 'boolean') b.ready = s.ready
  if (s.device !== undefined) b.device = s.device ?? null
  if (s.address !== undefined) b.address = s.address ?? null
  if (typeof s.scanning === 'boolean') b.scanning = s.scanning
  if (typeof s.sending === 'boolean') b.sending = s.sending
  if (typeof s.queued === 'number') b.queued = s.queued
  if (s.lastDevice !== undefined) b.lastDevice = s.lastDevice ?? null
  if (s.lastAddress !== undefined) b.lastAddress = s.lastAddress ?? null
  if (b.ready) b.reconnect = 0
}

/** 扫描结果：按地址 upsert，名字后到也能刷新 */
export function upsertDevice(d: DeviceItem): void {
  const i = state.devices.findIndex((x) => x.address === d.address)
  if (i >= 0) {
    const old = state.devices[i]
    state.devices[i] = {
      address: d.address,
      name: d.name || old.name,
      rssi: d.rssi,
    }
  } else if (state.devices.length < 64) {
    state.devices.push(d)
  }
}

/** ESP 置顶 + RSSI 从强到弱 */
export const sortedDevices = computed(() => {
  const score = (d: DeviceItem) => (/esp/i.test(d.name) ? 0 : d.name ? 1 : 2)
  return [...state.devices].sort((a, b) => {
    const s = score(a) - score(b)
    return s !== 0 ? s : b.rssi - a.rssi
  })
})

// ==================== MTU / 配置同步 ====================

/** 原生 ble.mtu 事件 */
export function applyMtuState(m: Partial<MtuState> | null | undefined): void {
  if (!m) return
  state.mtu = { ...state.mtu, ...m } as MtuState
}

const CFG_LABELS: Record<string, string> = {
  mtu: 'MTU',
  frag: '分片大小',
  sendMode: '发送模式',
  charGap: '键间隔 ms',
  nlPause: '换行停 ms',
}

const SEND_MODE_NAMES = ['固件内置', 'App 控速', '固件调速']

function fmtCfg(key: string, v: number): string {
  if (key === 'sendMode') return SEND_MODE_NAMES[v] ? t(SEND_MODE_NAMES[v]) : String(v)
  return String(v)
}

/**
 * 收到固件 cfg: 后与本地逐字段比对。
 * 有差异就填充 cfgConflicts，由 H5 弹窗让用户逐项选择保留哪一侧。
 */
export function compareDeviceCfg(dev: DeviceCfg): void {
  state.deviceCfg = dev
  const p = state.prefs
  const phone: Record<string, number> = {
    mtu: state.mtu.mtu,
    frag: state.mtu.frag,
    sendMode: p.sendMode,
    charGap: p.charGap,
    nlPause: p.nlPause,
  }
  const out: typeof state.cfgConflicts = []
  for (const key of Object.keys(CFG_LABELS)) {
    const d = (dev as unknown as Record<string, number>)[key]
    const ph = phone[key]
    if (typeof d === 'number' && typeof ph === 'number' && d !== ph) {
      out.push({
        key,
        label: t(CFG_LABELS[key]),
        device: fmtCfg(key, d),
        phone: fmtCfg(key, ph),
      })
    }
  }
  state.cfgConflicts = out
  if (out.length) {
    const sep = lang.value === 'en' ? ', ' : '、'
    log(t('配置不一致 {n} 项（{list}）', { n: out.length, list: out.map((c) => c.label).join(sep) }), 'err')
    setStatus(t('设备配置与手机不一致，请选择保留哪一侧'))
  } else {
    log(t('设备配置与手机一致'), 'in')
    setStatus(t('配置已同步'))
  }
}

/** 把 H5 的最终选择写回固件 */
export function pushCfgToDevice(cfg: Partial<DeviceCfg>): boolean {
  const p = state.prefs
  const ok = send('cfg.apply', {
    mtu: cfg.mtu ?? state.mtu.mtu,
    frag: cfg.frag ?? state.mtu.frag,
    sendMode: cfg.sendMode ?? p.sendMode,
    charGap: cfg.charGap ?? p.charGap,
    nlPause: cfg.nlPause ?? p.nlPause,
  })
  if (ok) {
    state.cfgConflicts = []
    log(t('已将配置写入设备'), 'out')
  }
  return ok
}

/** 采用设备侧配置，覆盖本地 */
export function adoptDeviceCfg(): void {
  const d = state.deviceCfg
  if (!d) return
  state.prefs.sendMode = d.sendMode
  state.prefs.charGap = d.charGap
  state.prefs.nlPause = d.nlPause
  applyMtuState({ mtu: d.mtu, frag: d.frag })
  savePrefs()
  state.cfgConflicts = []
  log(t('已采用设备配置'), 'in')
  toast(t('已采用设备配置'), 'ok')
}

/** 修饰键点击循环：0 → 1(一次性) → 2(常驻) → 0 */
export function cycleLock(name: string): void {
  const now = state.locks[name] ?? 0
  state.locks[name] = (now + 1) % 3
  buzz()
  const v = state.locks[name]
  setStatus(
    v === 1
      ? t('{name} 一次性锁定 · 按下一个键后自动解除', { name })
      : v === 2
        ? t('{name} 常驻锁定 · 再点一次解除', { name })
        : t('{name} 已解锁', { name }),
  )
}

export function stickyLock(name: string): void {
  state.locks[name] = 2
  buzz()
  setStatus(t('{name} 常驻锁定 · 再点一次解除', { name }))
}

export function clearLocks(): void {
  for (const n of Object.keys(state.locks)) state.locks[n] = 0
}

export function addFavorite(text: string): void {
  const v = text.trim()
  if (!v) return
  if (state.prefs.favorites.includes(v)) {
    toast(t('已经收藏过了'))
    return
  }
  if (state.prefs.favorites.length >= 20) {
    toast(t('最多 20 条，先删一条'), 'err')
    return
  }
  state.prefs.favorites.push(v)
  savePrefs()
  toast(t('已收藏'), 'ok')
}

export function removeFavorite(index: number): void {
  state.prefs.favorites.splice(index, 1)
  savePrefs()
}

// ==================== 手柄 ====================
//
// 发送策略与固件对齐：
//   - 固件按 20ms 节拍（50Hz）发 USB HID，并且只发"变了的帧"
//   - 所以这里不需要每帧都发：留一帧 pending + 16ms 合并，够了
//   - 走原生的 gamepad() 快速通道（不 JSON、不排队、不回包）

let padTimer: number | null = null
let padLastSent = ''

function padCmd(): string {
  const p = state.pad
  return `hpad:${p.x | 0},${p.y | 0},${p.z | 0},${p.rz | 0}|${p.hat | 0}|${p.btn | 0}|${p.lt | 0},${p.rt | 0}`
}

/** 把当前帧推给固件。force=true 时跳过 16ms 合并（点按钮这种离散动作要立刻生效） */
export function flushPad(force = false): void {
  if (!state.ble.ready) return
  const p = state.pad
  p.x = Math.max(0, Math.min(255, Math.round(p.x)))
  p.y = Math.max(0, Math.min(255, Math.round(p.y)))
  p.z = Math.max(0, Math.min(255, Math.round(p.z)))
  p.rz = Math.max(0, Math.min(255, Math.round(p.rz)))
  p.lt = Math.max(0, Math.min(255, Math.round(p.lt)))
  p.rt = Math.max(0, Math.min(255, Math.round(p.rt)))
  const cmd = padCmd()
  if (!force && cmd === padLastSent) return
  padLastSent = cmd
  const b = window.EspBridge as unknown as {
    gamepad?: (x: number, y: number, z: number, rz: number, hat: number, btn: number, rx: number, ry: number) => void
    call: (a: string, p: string) => string
  } | undefined
  if (b && typeof b.gamepad === 'function') {
    b.gamepad(p.x, p.y, p.z, p.rz, p.hat, p.btn, p.lt, p.rt)
  } else {
    send('pad.send', { cmd })
  }
}

/** 摇杆/扳机/十字键连续变化时调这个：合并到 16ms 一帧 */
export function setPadFrame(): void {
  if (padTimer !== null) return
  padTimer = window.setTimeout(() => {
    padTimer = null
    flushPad(false)
  }, 16)
}

export function padPress(bit: number): void {
  state.pad.btn |= 1 << bit
  buzz()
  flushPad(true)
}

export function padRelease(bit: number): void {
  state.pad.btn &= ~(1 << bit)
  flushPad(true)
}

export function padReset(): void {
  state.pad.x = AXIS_CENTER
  state.pad.y = AXIS_CENTER
  state.pad.z = AXIS_CENTER
  state.pad.rz = AXIS_CENTER
  state.pad.lt = 0
  state.pad.rt = 0
  state.pad.hat = HAT_CENTER
  state.pad.btn = 0
  padLastSent = ''
  flushPad(true)
  setStatus(t('手柄已回中'))
}

export function padSetHat(hat: number): void {
  state.pad.hat = hat
  setPadFrame()
}

/** 断线/重连后把手柄状态清零，避免"卡住某个键" */
export function resetPadLocal(): void {
  state.pad.x = AXIS_CENTER
  state.pad.y = AXIS_CENTER
  state.pad.z = AXIS_CENTER
  state.pad.rz = AXIS_CENTER
  state.pad.lt = 0
  state.pad.rt = 0
  state.pad.hat = HAT_CENTER
  state.pad.btn = 0
  padLastSent = ''
  state.remoteHeld = []
}

// ==================== 遥控器 ====================

function remoteBridge(): { remote?: (usage: number, kind: number) => void } | undefined {
  return window.EspBridge as unknown as { remote?: (usage: number, kind: number) => void } | undefined
}

/**
 * 遥控指令。
 * kind 0 = 点按（固件内部按下 80ms 再松开）
 * kind 1 = 按下（按住不放，固件保持报表）
 * kind 2 = 松开
 */
export function remoteInput(usage: number, kind: 0 | 1 | 2 | 3): void {
  if (!state.ble.ready) {
    toast(t('先连接 ESP 键盘'), 'err')
    return
  }
  if (kind === 1) {
    if (state.remoteHeld.includes(usage)) return
    if (state.remoteHeld.length >= 3) {
      toast(t('最多同时按 3 个遥控键'), 'err')
      return
    }
    state.remoteHeld = [...state.remoteHeld, usage]
  } else if (kind === 2) {
    state.remoteHeld = state.remoteHeld.filter((u) => u !== usage)
  }
  const b = remoteBridge()
  if (b && typeof b.remote === 'function') {
    b.remote(usage, kind)
  } else {
    send('remote.input', { usage, kind })
  }
}

/** 点按一次（界面上最常用） */
export function remoteTap(usage: number): void {
  buzz()
  remoteInput(usage, 0)
  log(t('hremote:{hex} 点按', { hex: usageHex(usage) }))
}

/**
 * 长按起始：只发「按下」报表（usage 挂进数组）。
 * ⚠️ 必须配一次 remoteHoldRelease()，否则主机会一直认为这个键按着不放。
 */
export function remoteHold(usage: number): void {
  remoteInput(usage, 1)
}

/** 立即"松开"（报表摘掉）。总是发，不做去重 —— 去重正是"卡住"的来源 */
export function remoteHoldRelease(usage: number): void {
  if (!state.ble.ready) return
  send('remote.input', { usage, kind: 2 })
  state.remoteHeld = state.remoteHeld.filter((u) => u !== usage)
}

export function remoteReleaseAll(): void {
  state.remoteHeld = []
  if (state.ble.ready) send('remote.releaseall')
  setStatus(t('遥控器已全部松开'))
}

let remoteRepeatTimer: number | null = null
let remoteRepeatUsage = 0

/** 长按转连发：按住不放的键每 remRepeatMs 重发一次"连发帧" */
export function startRemoteRepeat(usage: number): void {
  stopRemoteRepeat()
  remoteRepeatUsage = usage
  remoteRepeatTimer = window.setInterval(() => {
    if (!state.ble.ready) {
      stopRemoteRepeat()
      return
    }
    send('remote.input', { usage: remoteRepeatUsage, kind: 0 })
  }, Math.max(40, state.prefs.remRepeatMs))
}

export function stopRemoteRepeat(): void {
  if (remoteRepeatTimer !== null) {
    window.clearInterval(remoteRepeatTimer)
    remoteRepeatTimer = null
  }
}

/**
 * 固件回执 hremote:list:<usage,usage,...>：
 * 与本地 REMOTE_KEYS 比对，防"刷了一半固件"。
 */
export function adoptRemoteList(raw: string): void {
  state.padOk = true
  state.padReason = ''
  const nums = raw
    .split(',')
    .map((s) => parseInt(s.trim(), 10))
    .filter((n) => !Number.isNaN(n))
  const local = REMOTE_KEYS.map((k) => k.usage).sort((a, b) => a - b)
  const fw = [...nums].sort((a, b) => a - b)
  if (local.length !== fw.length || local.some((v, i) => v !== fw[i])) {
    log(t('err:remote_map 固件键表({fw}) 与 App({app}) 不一致', { fw: fw.length, app: local.length }), 'err')
  } else {
    log(t('固件遥控键表校验通过（{n} 键）', { n: fw.length }), 'in')
  }
}

/** 固件不支持手柄/遥控（老固件或蓝牙模式） */
export function markPadUnsupported(reason: string): void {
  state.padOk = false
  state.padReason = reason || t('当前固件不支持手柄 / 遥控器')
}

