<script setup lang="ts">
/**
 * 键盘页。
 * 结构：快捷区（组合键 + 收藏文本）→ 键位区 → 底部工具条（修饰键/连发/全松开）
 * 响应式：手机竖屏单列；横屏或 ≥720px 时键位与控制区并排。
 */
import { computed, ref } from 'vue'
import Keycap from '@/components/Keycap.vue'
import Sheet from '@/components/Sheet.vue'
import { KEY_ROWS, MODS, COMBOS } from '@/lib/keymap'
import {
  state, buzz, send, setStatus, log, toast,
  cycleLock, stickyLock, clearLocks, clearOneShotLocks,
  lockedMods, addFavorite, removeFavorite,
} from '@/state/store'
import { t } from '@/lib/i18n'

const text = ref('')
const showTextSheet = ref(false)

const lows = computed(() => KEY_ROWS)
const holdLabel = computed(() => state.heldKey)

const modeLabel = computed(() => {
  const p = state.prefs
  if (p.sendMode === 0) return t('固件内置')
  if (p.sendMode === 1) return t('App 控速 {gap}ms', { gap: p.charGap })
  return t('固件调速 {gap}/{nl}ms', { gap: p.charGap, nl: p.nlPause })
})
const cnLabel = computed(() => t(['跳过', 'Alt 码', 'Ctrl+Shift+U', '拼音'][state.prefs.cnMode]))

function guard(): boolean {
  if (state.ble.ready) return true
  toast(t('先连接 ESP 键盘'), 'err')
  log(t('未连接：操作被拒绝'), 'err')
  return false
}

/** 轻点：带上锁定修饰后发送 tap */
function tapKey(label: string, code: number, mods: number) {
  if (!guard()) return
  if (state.heldKey === label) {
    // 再点一次 = 松开
    if (send('send', { cmd: `press:${code},${mods}` })) {
      log(t('松开 {label}', { label: t(label) }))
      state.heldKey = null
    }
    return
  }
  const m = mods | lockedMods.value
  buzz()
  if (send('send', { cmd: `tap:${code},${m}` })) {
    log(`tap ${label}${m ? ` +mods:${m}` : ''}`)
    clearOneShotLocks()
  }
}

/** 长按：按住不放 */
function holdKey(label: string, code: number, mods: number) {
  if (!guard()) return
  const m = mods | lockedMods.value
  buzz()
  if (send('send', { cmd: `hold:${code},${m}` })) {
    state.heldKey = label
    log(t('按住 {label}', { label: t(label) }))
    setStatus(t('{label} 按住中 · 再点该键或「全松开」解除', { label: t(label) }))
    clearOneShotLocks()
  }
}

/** 连发模式下的重复触发（held by 「连发」按钮） */
function repeatKey(label: string, code: number, mods: number) {
  if (!guard()) return
  const m = mods | lockedMods.value
  send('send', { cmd: `tap:${code},${m}` })
}

/** 「连发」按钮按下：武装连发；抬起：解除 */
function armRepeat() {
  if (!guard()) return
  buzz()
  state.repeatArm = true
  setStatus(t('连发已武装 · 按住任意键连续触发'))
}

function disarmRepeat() {
  if (!state.repeatArm) return
  state.repeatArm = false
  setStatus(t('连发已解除'))
}

function sendCombo(label: string, code: number, mods: number) {
  if (!guard()) return
  buzz()
  if (send('send', { cmd: `combo:${code}|${mods}` })) log(`combo ${label}`)
}

function releaseAll() {
  buzz()
  state.heldKey = null
  state.repeatArm = false
  clearLocks()
  if (send('send', { cmd: 'releaseall' })) {
    log(t('全松开'), 'out')
    setStatus(t('已松开全部按键'))
  }
}

function doType() {
  const raw = text.value
  if (!raw.trim()) { toast(t('先输入内容')); return }
  if (!guard()) return
  buzz()

  const mode = state.prefs.sendMode
  const hasCjk = /[^\x00-\x7F]/.test(raw)
  // Alt 码 / Ctrl+Shift+U 是「组合键序列」，固件二进制通道表达不了（它只认 ASCII 键码），
  // 这两种中文模式下含中文的文本必须走原生逐字通道，否则中文会被静默丢弃。
  const needNativeCn = hasCjk && (state.prefs.cnMode === 1 || state.prefs.cnMode === 2)

  let ok = false
  if (mode === 1 || needNativeCn) {
    ok = send('text.send', { text: raw })
    if (needNativeCn && mode !== 1) {
      log(t('中文模式「{mode}」需逐键发送，已自动切到原生通道', { mode: t(['跳过', 'Alt 码', 'Ctrl+Shift+U', '拼音'][state.prefs.cnMode]) }), 'out')
    }
  } else {
    ok = send('text.binary', {
      text: raw,
      charGap: state.prefs.charGap,
      nlPause: state.prefs.nlPause,
    })
  }

  if (ok) {
    log(t('type {n} 字 · {mode}', { n: raw.length, mode: t(['内置', 'App控速', '固件调速'][mode]) }), 'out')
    setStatus(t('正在打字…'))
    showTextSheet.value = false
  }
}
function typeFavorite(v: string) {
  text.value = v
  doType()
}

const showFavManage = ref(false)
</script>

<template>
  <div class="page scroll-y">
    <!-- 快捷区 -->
    <section class="quick">
      <div class="quick-head">
        <span class="eyebrow">{{ t('组合键') }}</span>
        <button class="link" @click="showFavManage = true">{{ t('管理收藏') }}</button>
      </div>
      <div class="chips scroll-x">
        <button
          v-for="c in COMBOS"
          :key="c.label"
          class="chip mono"
          @click="sendCombo(c.label, c.code, c.mods)"
        >{{ c.label }}</button>
      </div>

      <template v-if="state.prefs.favorites.length">
        <div class="quick-head" style="margin-top: 10px">
          <span class="eyebrow">{{ t('快捷文本') }}</span>
        </div>
        <div class="chips scroll-x">
          <button
            v-for="(f, i) in state.prefs.favorites"
            :key="i"
            class="chip text"
            @click="typeFavorite(f)"
          >{{ f }}</button>
        </div>
      </template>
    </section>

    <!-- 键位区 -->
    <section class="keys">
      <div v-for="(row, ri) in lows" :key="ri" class="krow" :class="{ fnrow: ri === 0 }">
        <Keycap
          v-for="kd in row"
          :key="kd.label + kd.code"
          :keydef="kd"
          :lock-state="kd.code === 0 ? state.locks[kd.label] ?? 0 : 0"
          :held="state.heldKey === kd.label"
          :arm="state.repeatArm"
          :repeat-ms="state.prefs.repeatMs"
          @tap="tapKey(kd.label, kd.code, kd.mods)"
          @hold="holdKey(kd.label, kd.code, kd.mods)"
          @repeat="repeatKey(kd.label, kd.code, kd.mods)"
          @lock="cycleLock(kd.label)"
          @sticky-lock="stickyLock(kd.label)"
        />
      </div>

      <!-- 底排：空格 + 全松开 -->
      <div class="krow">
        <Keycap
          :keydef="{ label: '空格', code: 44, mods: 0, w: 4 }"
          :arm="state.repeatArm"
          :repeat-ms="state.prefs.repeatMs"
          @tap="tapKey('空格', 44, 0)"
          @hold="holdKey('空格', 44, 0)"
          @repeat="repeatKey('空格', 44, 0)"
        />
        <button class="cap wide-action" @click="releaseAll">{{ t('全松开') }}</button>
      </div>
    </section>
  </div>

  <!-- 修饰键工具条（固定悬浮在 Dock 上方） -->
  <div class="modbar">
    <button
      v-for="m in MODS"
      :key="m.name"
      class="modpill"
      :class="{ oneshot: state.locks[m.name] === 1, sticky: state.locks[m.name] === 2 }"
      @click="cycleLock(m.name)"
      @contextmenu.prevent="stickyLock(m.name)"
    >{{ m.name }}</button>

    <!-- 连发：按住它 + 按住任意键 = 该键连发 -->
    <button
      class="modpill repeat"
      :class="{ on: state.repeatArm }"
      :aria-pressed="state.repeatArm"
      @pointerdown.prevent="armRepeat"
      @pointerup="disarmRepeat"
      @pointercancel="disarmRepeat"
      @pointerleave="disarmRepeat"
      @contextmenu.prevent
    >{{ t('连发') }}</button>

    <button class="modpill send" @click="showTextSheet = true">{{ t('打字') }}</button>
  </div>

  <!-- 打字面板 -->
  <Sheet :open="showTextSheet" :title="t('发送文本')" @close="showTextSheet = false">
    <textarea
      v-model="text"
      class="ta mono"
      rows="4"
      :placeholder="t('输入要打到电脑上的内容…')"
      spellcheck="false"
    ></textarea>
    <div class="sheet-row">
      <span class="hint mono">
        {{ t('模式') }} {{ modeLabel }} · {{ t('中文') }} {{ cnLabel }}
      </span>
      <button class="mini" @click="addFavorite(text)">{{ t('收藏') }}</button>
    </div>
    <button class="broad" @click="doType">{{ t('发送') }}</button>
  </Sheet>

  <!-- 收藏管理 -->
  <Sheet :open="showFavManage" :title="t('快捷文本收藏')" @close="showFavManage = false">
    <p class="hint">{{ t('最多 20 条，点一下即按当前模式打出去。') }}</p>
    <ul class="favs">
      <li v-for="(f, i) in state.prefs.favorites" :key="i">
        <span class="mono">{{ f }}</span>
        <button class="del" @click="removeFavorite(i)">{{ t('删除') }}</button>
      </li>
      <li v-if="!state.prefs.favorites.length" class="empty">{{ t('还没有收藏 · 在打字面板里点「收藏」') }}</li>
    </ul>
  </Sheet>
</template>

<style scoped>
.page {
  flex: 1;
  min-height: 0;
  /* 底部留出 modbar(≈53) + Dock(≈99) 的高度，顶部不额外留白 */
  padding: 0 var(--s4) 96px;
  display: flex;
  flex-direction: column;
  gap: var(--s2);
  justify-content: flex-start;
}
/* 矮屏：工具条与 Dock 高度固定，底部留白可再压一档，把空间让给键位 */
@media (max-height: 700px) {
  .page { padding-bottom: 88px; gap: 6px; }
}

/* ---------- 快捷区 ---------- */
.quick {
  padding-top: 0;
  flex: none;
}
.quick-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 6px;
}
.link {
  font-size: 11px;
  color: var(--accent);
  padding: 2px 0;
}
.chips {
  display: flex;
  gap: 7px;
  padding-bottom: 2px;
}
.chip {
  flex: none;
  height: 32px;
  padding: 0 12px;
  border-radius: var(--r-pill);
  background: var(--surface);
  border: 1px solid var(--hairline);
  color: var(--text-dim);
  font-size: 11.5px;
  transition: transform var(--t-micro) var(--ease-out), background-color var(--t-micro) var(--ease-out);
}
.chip:active {
  transform: scale(0.96);
  background: var(--surface-2);
}
.chip.text {
  color: var(--text);
  max-width: 180px;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

/* ---------- 键位 ---------- */
/*
 * 键位区撑满剩余高度，但键帽高度有上限：
 * 六排键按 flex 均分可用高度，超过 --cap-h-max 就不再长高，
 * 多余空间留在底部（而不是把键帽拉成细长胶囊）。
 */
.keys {
  --cap-h: 46px;
  --cap-h-max: 58px;
  --cap-fs: 12.5px;
  --cap-min: 0px;
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
  /* 键帽到上限后剩余空间均分到各排之间；矮屏时自动退化为最小间距 + 可滚动 */
  gap: clamp(6px, 2.2vh, 16px);
  justify-content: center;
  overflow-y: auto;
  overscroll-behavior: contain;
  /* 吃掉滚动条占位，避免横向抖动 */
  scrollbar-width: none;
}
.keys::-webkit-scrollbar { display: none; }
/* 矮屏：行不再拉伸，按最小高度排，超出的部分滚动查看 */
@media (max-height: 700px) {
  .keys {
    justify-content: flex-start;
    gap: 5px;
  }
  .krow {
    flex: none;
    height: var(--cap-h);
    max-height: none;
  }
}
.krow {
  display: flex;
  gap: 5px;
  flex: 1 1 0;
  min-height: var(--cap-h);
  max-height: var(--cap-h-max);
}
.fnrow {
  gap: 4px;
}

.wide-action {
  flex: 1.6 1 0;
  height: 100%;
  min-height: var(--cap-h);
  border-radius: var(--r-cap);
  background: linear-gradient(180deg, color-mix(in srgb, var(--danger) 10%, var(--cap-top)), color-mix(in srgb, var(--danger) 6%, var(--cap-bot)));
  border: 1px solid color-mix(in srgb, var(--danger) 32%, transparent);
  color: var(--danger);
  font-size: 12px;
  font-weight: 600;
  box-shadow: var(--shadow-cap);
  transition: transform 90ms var(--ease-out);
}
.wide-action:active {
  transform: translateY(1.5px);
}

/* 矮屏：chips 压一档，键位区多留出 ~20px */
@media (max-height: 700px) {
  .chip { height: 28px; padding: 0 10px; font-size: 11px; }
  .quick-head { margin-bottom: 4px; }
  .keys { --cap-h: 42px; }
}

/* 窄屏再压一档字号，保证 6 排完整可见 */
@media (max-width: 400px) {
  .keys { --cap-h: 42px; --cap-h-max: 52px; --cap-fs: 11.5px; }
  .krow { gap: 4px; }
}

/* 横屏 / 平板：键帽更大，但同样有上限 */
@media (min-width: 720px) {
  .keys { --cap-h: 52px; --cap-h-max: 68px; --cap-fs: 14px; }
}

/* ---------- 修饰键工具条 ---------- */
.modbar {
  position: absolute;
  left: 0;
  right: 0;
  /* Dock 容器高 99px（Dock 63 + 上下留白），药丸贴在其正上方 4px 处 */
  bottom: calc(var(--inset-bottom) + 100px);
  display: flex;
  gap: 6px;
  padding: 7px var(--s4) 8px;
  background: linear-gradient(to top, var(--bg) 62%, transparent);
  pointer-events: none;
}
.modpill {
  pointer-events: auto;
  flex: 1;
  height: 38px;
  border-radius: var(--r-chip);
  background: var(--surface);
  border: 1px solid var(--hairline);
  color: var(--text-dim);
  font-size: 11.5px;
  font-weight: 600;
  box-shadow: var(--shadow-card);
  transition: transform var(--t-micro) var(--ease-out),
              background-color var(--t-micro) var(--ease-out),
              color var(--t-micro) var(--ease-out);
}
.modpill:active { transform: scale(0.96); }
.modpill.oneshot {
  background: var(--danger);
  border-color: transparent;
  color: #fff;
}
.modpill.sticky {
  background: var(--accent-solid);
  border-color: transparent;
  color: var(--accent-ink);
}
.modpill.repeat.on {
  background: var(--accent-solid);
  border-color: transparent;
  color: var(--accent-ink);
  box-shadow: 0 0 0 2px color-mix(in srgb, var(--accent-solid) 30%, transparent),
              var(--shadow-card);
}
.modpill.send {
  background: var(--accent-soft);
  border-color: color-mix(in srgb, var(--accent) 40%, transparent);
  color: var(--accent);
}

/* ---------- 打字面板 ---------- */
.ta {
  width: 100%;
  border-radius: var(--r-chip);
  background: var(--bg-sunken);
  border: 1px solid var(--hairline);
  padding: var(--s3);
  font-size: 13px;
  line-height: 1.6;
  resize: none;
  outline: none;
  color: var(--text);
}
.ta:focus { border-color: var(--accent); }

.sheet-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: var(--s3);
  margin: var(--s3) 0;
}
.mini {
  height: 32px;
  padding: 0 14px;
  border-radius: var(--r-pill);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 12px;
  color: var(--text-dim);
}
.broad {
  width: 100%;
  height: 46px;
  border-radius: var(--r-chip);
  background: var(--accent-solid);
  color: var(--accent-ink);
  font-weight: 650;
  font-size: 14px;
  margin-bottom: var(--s3);
}

.hint {
  margin: 0;
  font-size: 11px;
  color: var(--text-faint);
  line-height: 1.5;
}

.favs {
  list-style: none;
  margin: var(--s3) 0 0;
  padding: 0;
  display: flex;
  flex-direction: column;
  gap: 6px;
}
.favs li {
  display: flex;
  align-items: center;
  gap: var(--s3);
  padding: 10px var(--s3);
  border-radius: var(--r-chip);
  background: var(--surface-2);
  border: 1px solid var(--hairline);
  font-size: 12.5px;
}
.favs li span {
  flex: 1;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.favs li.empty {
  color: var(--text-faint);
  font-size: 12px;
  justify-content: center;
}
.del {
  font-size: 11.5px;
  color: var(--danger);
  flex: none;
}
</style>
