<script setup lang="ts">
/**
 * 顶栏：把「设备状态」做成一颗胶囊。
 * 左边 LED 呼吸点 = 连接态，中间设备名/状态，右边展开按钮。
 * 展开后是扫描面板 + 设备列表：点哪台连哪台（不再靠手输设备名）。
 */
import { ref, computed } from 'vue'
import { state, buzz, setStatus, toast, send, sortedDevices } from '@/state/store'
import type { DeviceItem } from '@/state/store'
import { t } from '@/lib/i18n'

const open = ref(false)
const connecting = ref<string | null>(null)

const dot = computed(() => {
  if (state.ble.reconnect > 0) return 'link'
  if (state.ble.scanning) return 'scan'
  if (state.ble.ready) return 'ready'
  if (state.ble.connected) return 'link'
  return 'idle'
})

const title = computed(() => {
  if (state.ble.scanning) return t('扫描中…')
  if (state.ble.ready) return state.ble.device ?? t('ESP 键盘')
  if (state.ble.connected) return t('链路建立中…')
  return t('未连接')
})

const subtitle = computed(() => {
  if (state.ble.reconnect > 0)
    return t('自动重连 {n}/{max}…', { n: state.ble.reconnect, max: state.ble.reconnectMax })
  if (state.ble.scanning) return t('已发现 {n} 台设备', { n: state.devices.length })
  if (state.ble.ready) return t('USB HID 通道就绪 · 可以开始打字')
  if (state.ble.connected) return t('已连接，等待 NUS 服务就绪')
  if (state.ble.lastDevice) return t('上次连过 {name}，可直接重连', { name: state.ble.lastDevice })
  return t('点开右侧面板扫描并连接设备')
})

/** 名字含 ESP 的排前面（sortedDevices 已排序，这里只判高亮） */
const isEsp = (d: DeviceItem) => /esp/i.test(d.name)

/** RSSI → 0..1 信号强度（-100dBm 以下算 0，-40 以上算满格） */
function signal(rssi: number): number {
  if (!rssi) return 0
  return Math.max(0, Math.min(1, (rssi + 100) / 60))
}

function shortAddr(addr: string): string {
  return addr ? addr.slice(-5).replace(/:/g, '') : ''
}

function doScan() {
  buzz()
  if (!state.hasPerm && !state.previewOnly) {
    send('perm.request')
    return
  }
  const r = send('scan.start')
  if (r) {
    state.devices.length = 0
    state.ble.scanning = true
    setStatus(t('扫描中…（8 秒）'))
    open.value = true
  }
}

function doStop() {
  buzz()
  if (send('scan.stop')) {
    state.ble.scanning = false
    setStatus(t('已停止扫描'))
  }
}

function doConnect(d: DeviceItem) {
  buzz()
  connecting.value = d.address
  const ok = send('connect', { address: d.address, name: d.name })
  if (ok) {
    state.ble.scanning = false
    setStatus(t('连接中：{name}', { name: d.name || d.address }))
  }
  window.setTimeout(() => (connecting.value = null), 4000)
}

/** 重连上次那台（不扫描，直接用记住的地址） */
function doReconnect() {
  if (!state.ble.lastAddress) {
    toast(t('还没有连过的设备，先扫描'), 'err')
    return
  }
  buzz()
  const ok = send('connect', {
    address: state.ble.lastAddress,
    name: state.ble.lastDevice ?? '',
  })
  if (ok) setStatus(t('重连中：{name}', { name: state.ble.lastDevice ?? state.ble.lastAddress }))
}

function doDisconnect() {
  buzz()
  const ok = send('disconnect')
  if (ok) {
    state.ble.connected = false
    state.ble.ready = false
    state.ble.reconnect = 0
    setStatus(t('已断开'))
  }
}
</script>

<template>
  <div class="rail" :class="{ open }">
    <div class="capsule" :class="dot" @click="open = !open">
      <span class="led" aria-hidden="true"></span>
      <div class="meta">
        <div class="name">
          {{ title }}
          <span v-if="state.previewOnly" class="tag mono">PREVIEW</span>
        </div>
        <div class="sub">{{ subtitle }}</div>
      </div>
      <svg class="chev" viewBox="0 0 24 24" fill="none" aria-hidden="true">
        <path d="M6 9l6 6 6-6" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round" />
      </svg>
    </div>

    <transition name="slide">
      <div v-if="open" class="panel card">
        <!-- 操作行 -->
        <div class="row">
          <button v-if="!state.ble.scanning" class="btn primary" @click="doScan">
            <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
              <circle cx="11" cy="11" r="7" stroke="currentColor" stroke-width="2" />
              <path d="M16.5 16.5L21 21" stroke="currentColor" stroke-width="2" stroke-linecap="round" />
            </svg>
            {{ t('扫描') }}
          </button>
          <button v-else class="btn" @click="doStop">
            <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
              <rect x="7" y="7" width="10" height="10" rx="2" stroke="currentColor" stroke-width="2" />
            </svg>
            {{ t('停止') }}
          </button>
          <button
            v-if="state.ble.ready || state.ble.connected"
            class="btn ghost"
            @click="doDisconnect"
          >{{ t('断开') }}</button>
          <button
            v-else-if="state.ble.lastAddress"
            class="btn"
            @click="doReconnect"
          >{{ t('重连') }}</button>
        </div>

        <!-- 扫描中：骨架屏 -->
        <div v-if="state.ble.scanning && !sortedDevices.length" class="skeleton">
          <div v-for="i in 3" :key="i" class="sk-row">
            <span class="sk-dot"></span>
            <span class="sk-bar" :style="{ width: 40 + i * 14 + '%' }"></span>
          </div>
        </div>

        <!-- 设备列表 -->
        <ul v-else-if="sortedDevices.length" class="devices scroll-y">
          <li v-for="d in sortedDevices" :key="d.address">
            <button
              class="dev"
              :class="{ esp: isEsp(d), busy: connecting === d.address }"
              @click="doConnect(d)"
            >
              <span class="dev-body">
                <span class="dev-name">
                  {{ d.name || t('未命名设备') }}
                  <span v-if="isEsp(d)" class="badge">ESP</span>
                </span>
                <span class="dev-addr mono">{{ shortAddr(d.address) }}</span>
              </span>
              <span class="bars" :title="d.rssi + ' dBm'">
                <i v-for="n in 4" :key="n" :class="{ on: signal(d.rssi) >= n / 4 }"></i>
              </span>
            </button>
          </li>
        </ul>

        <p v-else class="hint">
          {{ t('还没有设备。ESP32 用 USB 线插电脑并上电，点「扫描」后手机蓝牙连它即可。电脑端不需要配对任何蓝牙设备。') }}
        </p>
      </div>
    </transition>
  </div>
</template>

<style scoped>
.rail {
  padding: var(--s2) var(--s4) 0;
  padding-top: calc(var(--inset-top) + var(--s2));
  flex: none;
}

.capsule {
  display: flex;
  align-items: center;
  gap: var(--s3);
  padding: 11px var(--s4);
  border-radius: var(--r-pill);
  background: var(--surface);
  border: 1px solid var(--hairline);
  box-shadow: var(--shadow-card);
  transition: background-color var(--t-micro) var(--ease-out),
              border-color var(--t-micro) var(--ease-out);
  user-select: none;
}
.capsule:active {
  background: var(--surface-2);
}

.led {
  width: 9px;
  height: 9px;
  border-radius: 50%;
  flex: none;
  background: var(--led-off);
  box-shadow: 0 0 0 4px color-mix(in srgb, var(--led-off) 18%, transparent);
  transition: background-color 200ms var(--ease-out), box-shadow 200ms var(--ease-out);
}
.capsule.idle .led {
  background: var(--text-faint);
  box-shadow: 0 0 0 4px color-mix(in srgb, var(--text-faint) 15%, transparent);
}
.capsule.link .led {
  background: var(--led-orange);
  box-shadow: 0 0 0 4px color-mix(in srgb, var(--led-orange) 20%, transparent);
  animation: pulse 1.4s var(--ease-out) infinite;
}
.capsule.ready .led {
  background: var(--led-green);
  box-shadow: 0 0 10px 2px color-mix(in srgb, var(--led-green) 55%, transparent),
              0 0 0 4px color-mix(in srgb, var(--led-green) 16%, transparent);
}
.capsule.scan .led {
  background: var(--led-cyan);
  box-shadow: 0 0 0 4px color-mix(in srgb, var(--led-cyan) 20%, transparent);
  animation: pulse 0.9s var(--ease-out) infinite;
}

@keyframes pulse {
  0%, 100% { opacity: 1; }
  50% { opacity: 0.35; }
}

.meta {
  flex: 1;
  min-width: 0;
}
.name {
  font-size: 14px;
  font-weight: 600;
  letter-spacing: -0.015em;
  display: flex;
  align-items: center;
  gap: 6px;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.tag {
  font-size: 9px;
  padding: 1px 5px;
  border-radius: 5px;
  color: var(--accent);
  background: var(--accent-soft);
  letter-spacing: 0.1em;
}
.sub {
  font-size: 11.5px;
  color: var(--text-faint);
  margin-top: 1px;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.chev {
  width: 18px;
  height: 18px;
  flex: none;
  color: var(--text-faint);
  transition: transform var(--t-micro) var(--ease-out);
}
.open .chev {
  transform: rotate(180deg);
}

.panel {
  margin-top: var(--s2);
  padding: var(--s3);
  display: flex;
  flex-direction: column;
  gap: var(--s3);
}

.row {
  display: flex;
  gap: var(--s2);
}

.btn {
  flex: 1;
  height: 40px;
  border-radius: var(--r-chip);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 13px;
  font-weight: 600;
  color: var(--text);
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  transition: transform var(--t-micro) var(--ease-out),
              background-color var(--t-micro) var(--ease-out);
}
.btn svg { width: 15px; height: 15px; }
.btn:active { transform: scale(0.97); }
.btn.primary {
  background: var(--accent-solid);
  color: var(--accent-ink);
  border-color: transparent;
}
.btn.ghost {
  background: transparent;
  color: var(--text-dim);
}

/* ---------- 设备列表 ---------- */
.devices {
  list-style: none;
  margin: 0;
  padding: 0;
  display: flex;
  flex-direction: column;
  gap: 6px;
  max-height: 46vh;
}

.dev {
  width: 100%;
  display: flex;
  align-items: center;
  gap: var(--s3);
  padding: 10px var(--s3);
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
  text-align: left;
  transition: transform var(--t-micro) var(--ease-out),
              background-color var(--t-micro) var(--ease-out),
              border-color var(--t-micro) var(--ease-out);
}
.dev:active { transform: scale(0.985); }
.dev.busy {
  border-color: var(--accent);
  background: var(--accent-soft);
}
.dev.esp {
  border-color: color-mix(in srgb, var(--ok) 34%, transparent);
  background: color-mix(in srgb, var(--ok) 7%, var(--bg-sunken));
}

.dev-body {
  flex: 1;
  min-width: 0;
  display: flex;
  flex-direction: column;
  gap: 2px;
}
.dev-name {
  font-size: 13px;
  font-weight: 600;
  color: var(--text);
  display: flex;
  align-items: center;
  gap: 5px;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.dev.esp .dev-name { color: var(--ok); }
.badge {
  font-size: 8.5px;
  padding: 1px 4px;
  border-radius: 4px;
  background: var(--ok-soft);
  color: var(--ok);
  letter-spacing: 0.08em;
  flex: none;
}
.dev-addr {
  font-size: 10.5px;
  color: var(--text-faint);
}

/* 信号格 */
.bars {
  display: flex;
  align-items: flex-end;
  gap: 2px;
  height: 14px;
  flex: none;
}
.bars i {
  width: 3px;
  border-radius: 1.5px;
  background: var(--text-faint);
  opacity: 0.28;
  transition: opacity var(--t-micro) var(--ease-out),
              background-color var(--t-micro) var(--ease-out);
}
.bars i:nth-child(1) { height: 4px; }
.bars i:nth-child(2) { height: 7px; }
.bars i:nth-child(3) { height: 10px; }
.bars i:nth-child(4) { height: 14px; }
.bars i.on {
  opacity: 1;
  background: var(--ok);
}

/* ---------- 扫描骨架 ---------- */
.skeleton {
  display: flex;
  flex-direction: column;
  gap: 6px;
}
.sk-row {
  display: flex;
  align-items: center;
  gap: var(--s3);
  padding: 13px var(--s3);
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
}
.sk-dot {
  width: 9px;
  height: 9px;
  border-radius: 50%;
  background: var(--text-faint);
  opacity: 0.3;
  animation: pulse 1.2s var(--ease-out) infinite;
}
.sk-bar {
  height: 9px;
  border-radius: var(--r-pill);
  background: var(--text-faint);
  opacity: 0.18;
  animation: pulse 1.2s var(--ease-out) infinite;
}

.hint {
  margin: 0;
  font-size: 11px;
  line-height: 1.6;
  color: var(--text-faint);
}

.slide-enter-active,
.slide-leave-active {
  transition: opacity var(--t-page) var(--ease-out), transform var(--t-page) var(--ease-out);
}
.slide-enter-from,
.slide-leave-to {
  opacity: 0;
  transform: translateY(-6px);
}
</style>
