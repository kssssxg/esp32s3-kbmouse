/**
 * 与原生壳的桥。浏览器里跑（预览/截图）时自动降级为只读模拟，
 * 所有动作如实返回 preview，绝不在界面上伪造"已连接"。
 */

export interface BridgeResult<T = any> {
  ok: boolean
  code?: string
  error?: string
  data?: T
  [k: string]: any
}

export interface NativeBle {
  connected: boolean
  ready: boolean
  device: string | null
  address: string | null
  scanning: boolean
  sending: boolean
  queued: number
  lastDevice: string | null
  lastAddress: string | null
}

export interface NativeState {
  themeMode: 'system' | 'light' | 'dark'
  systemDark: boolean
  dark: boolean
  stub: boolean
  sdk: number
  model: string
  hasPerm: boolean
  ble: NativeBle
}

export const isNative = (): boolean => typeof window.EspBridge !== 'undefined'

/** 预览环境也尊重系统深浅色，避免截图/开发时永远是深色 */
function prefersDark(): boolean {
  return typeof window.matchMedia === 'function'
    ? window.matchMedia('(prefers-color-scheme: dark)').matches
    : true
}

const PREVIEW_STATE: NativeState = {
  themeMode: 'system',
  systemDark: prefersDark(),
  dark: prefersDark(),
  stub: true,
  sdk: 34,
  model: 'Preview',
  hasPerm: false,
  ble: {
    connected: false,
    ready: false,
    device: null,
    address: null,
    scanning: false,
    sending: false,
    queued: 0,
    lastDevice: null,
    lastAddress: null,
  },
}

export function nativeState(): NativeState {
  if (!isNative()) return PREVIEW_STATE
  try {
    return JSON.parse(window.EspBridge!.state()) as NativeState
  } catch {
    return PREVIEW_STATE
  }
}

/**
 * 鼠标移动专用快速通道。
 *
 * 普通的 call() 每次都要 JSON.stringify + JS↔Java 同步跨语言往返 + JSON.parse，
 * 在 pointermove（60–120Hz）下这套开销非常可观，而且每次都阻塞主线程，
 * 正是触摸板「一卡一卡」的源头之一。
 *
 * 这里直接调原生的 mouse() 方法：不传 JSON、不返回、不解析，纯数值推过去。
 * 原生侧 fire-and-forget，只把 dx/dy 塞进累加器就返回。
 */
export function mouseMoveFast(dx: number, dy: number): void {
  if (!window.EspBridge) return
  const b = window.EspBridge as unknown as {
    mouse?: (dx: number, dy: number) => void
    call: (a: string, p: string) => string
  }
  if (typeof b.mouse === 'function') {
    b.mouse(dx, dy)
  } else {
    // 老版本原生没有 mouse()，退回普通通道
    try { b.call('send', JSON.stringify({ cmd: `mmove:${dx},${dy}` })) } catch { /* 忽略 */ }
  }
}

export function call<T = any>(action: string, payload: Record<string, unknown> = {}): BridgeResult<T> {
  if (!isNative()) {
    // 预览模式：主题与偏好仍可切换（存内存），蓝牙动作统一拒绝
    if (action === 'theme.set') return { ok: true }
    if (action === 'haptic') return { ok: true }
    if (action === 'engine.config') return { ok: true }
    if (action === 'scan.stop' || action === 'disconnect') return { ok: true }
    return {
      ok: false,
      code: 'preview',
      error: '当前是界面预览，蓝牙功能在 APK 里才可用',
    }
  }
  try {
    const raw = window.EspBridge!.call(action, JSON.stringify(payload))
    return JSON.parse(raw) as BridgeResult<T>
  } catch (e) {
    return { ok: false, code: 'bridge_error', error: String(e) }
  }
}

/** 同步读偏好（原生 SharedPreferences；预览用 localStorage） */
export function getPref(key: string): string | null {
  if (isNative()) {
    try {
      const r = JSON.parse(window.EspBridge!.call('prefs.get', JSON.stringify({ key })))
      return r.ok && typeof r.value === 'string' ? r.value : null
    } catch {
      return null
    }
  }
  try {
    return localStorage.getItem('esp.' + key)
  } catch {
    return null
  }
}

export function setPref(key: string, value: string): void {
  if (isNative()) {
    call('prefs.set', { key, value })
    return
  }
  try {
    localStorage.setItem('esp.' + key, value)
  } catch {
    /* 忽略配额错误 */
  }
}

export function getPrefJson<T>(key: string, fallback: T): T {
  const raw = getPref(key)
  if (!raw) return fallback
  try {
    return JSON.parse(raw) as T
  } catch {
    return fallback
  }
}

export function setPrefJson(key: string, value: unknown): void {
  setPref(key, JSON.stringify(value))
}

/** 订阅原生事件（连接态、日志、主题、权限、insets） */
export function onNativeEvent(handler: (type: string, payload: any) => void): void {
  window.__espEmit = (type: string, payload: any) => handler(type, payload)
}

export function haptic(): void {
  call('haptic')
}
