import { createApp } from 'vue'
import App from './App.vue'
import './styles/base.css'
// 只装拉丁子集：中文交给系统字体，避免几 MB 的字库
import '@fontsource/geist-mono/latin-400.css'
import '@fontsource/geist-mono/latin-500.css'
import { applyTheme, onSystemTheme, state, setStatus, log, toast, applyBleState, upsertDevice, syncEngine, applyMtuState, compareDeviceCfg, adoptRemoteList, markPadUnsupported, resetPadLocal } from './state/store'
import { onNativeEvent, call, getPref, setPref } from './lib/bridge'
import { t, trNative } from './lib/i18n'

const app = createApp(App)
app.mount('#app')

applyTheme()

// ---- 原生 → H5 事件 ----
onNativeEvent((type, payload) => {
  switch (type) {
    case 'theme':
      onSystemTheme(!!payload?.dark, payload?.mode)
      break
    case 'insets':
    case 'Insets':
      document.documentElement.style.setProperty('--inset-top', (payload?.top ?? 0) + 'px')
      document.documentElement.style.setProperty('--inset-bottom', (payload?.bottom ?? 0) + 'px')
      break
    case 'perm':
      state.hasPerm = !!payload?.granted
      setStatus(payload?.granted ? t('蓝牙权限已授予，可以扫描') : t('需要蓝牙权限才能连接键盘'))
      break
    case 'status':
      if (payload?.text) setStatus(trNative(String(payload.text)))
      break
    // ---- BLE ----
    case 'ble.state':
      applyBleState(payload)
      // 掉线了把手柄/遥控的本地状态清零，避免主机侧"卡住某个键"
      if (payload && payload.ready === false) resetPadLocal()
      // 连上（NUS 就绪）后主动拉一次设备配置做比对
      if (payload?.ready) {
        state.cfgConflicts = []
        call('cfg.query')
        // 顺手问一下固件带不带手柄/遥控（老固件会回 err:unknown）
        call('remote.list')
      }
      break
    case 'ble.mtu':
      applyMtuState(payload)
      break
    case 'ble.cfg':
      if (payload && typeof payload === 'object') compareDeviceCfg(payload as never)
      break
    case 'ble.renamed':
      if (payload?.name) {
        state.ble.lastDevice = String(payload.name)
        setPref('last_name', String(payload.name))
      }
      break
    case 'hremote.list':
      // 固件确认带手柄/遥控，并回传键表做版本比对
      if (payload?.raw) adoptRemoteList(String(payload.raw))
      break
    case 'pad.unsupported':
      markPadUnsupported(trNative(String(payload?.reason ?? '')))
      break
    case 'ble.reconnect':
      state.ble.reconnect = Number(payload?.attempt ?? 0)
      state.ble.reconnectMax = Number(payload?.max ?? 3)
      setStatus(t('自动重连中 {n}/{max}…', { n: state.ble.reconnect, max: state.ble.reconnectMax }))
      break
    case 'scan.result':
      upsertDevice({
        name: String(payload?.name ?? ''),
        address: String(payload?.address ?? ''),
        rssi: Number(payload?.rssi ?? -127),
      })
      break
    case 'scan.done':
      state.ble.scanning = false
      setStatus(state.devices.length ? t('扫描结束 · 发现 {n} 台', { n: state.devices.length }) : t('扫描结束 · 没发现设备'))
      break
    case 'log':
      if (payload?.text) log(trNative(String(payload.text)), 'out')
      break
    case 'firmware':
      if (payload?.text) log('← ' + String(payload.text), 'in')
      break
    case 'toast':
      if (payload?.text) toast(trNative(String(payload.text)))
      break
    default:
      break
  }
})

// ---- H5 → 原生 的钩子 ----
window.__espTheme = (mode: string, dark: boolean) => onSystemTheme(dark, mode as never)
window.__espInsets = (top: number, bottom: number) => {
  document.documentElement.style.setProperty('--inset-top', top + 'px')
  document.documentElement.style.setProperty('--inset-bottom', bottom + 'px')
}
window.__espBack = () => {
  if (state.consoleOpen) {
    state.consoleOpen = false
    return true
  }
  if (state.page !== 'keyboard') {
    state.page = 'keyboard'
    return true
  }
  return false
}

// 首次进入把主题模式同步给原生（保证系统栏图标与 H5 一致）
const mode = (getPref('theme_mode') as string) ?? 'system'
setPref('theme_mode', mode)
call('theme.set', { mode })

// 把已保存的打字引擎参数推给原生，保证拆字/中文模式在启动时就正确
syncEngine()

// 拉一次真实连接态（冷启动可能已在连接中）
const st = call<Record<string, unknown>>('ble.state')
if (st.ok && st.data) applyBleState(st.data as never)
