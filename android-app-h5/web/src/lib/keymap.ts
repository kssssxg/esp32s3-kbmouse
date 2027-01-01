/**
 * 键位表：HID 键码与固件 1/1.ino 完全一致（十进制）。
 * mods 位：Ctrl=1 Shift=2 Alt=4 Win=8
 */
export interface KeyDef {
  /** 显示标签 */
  label: string
  /** shift 状态下的标签（数字行/符号键才会不同） */
  shiftLabel?: string
  code: number
  mods: number
  /** flex 权重，1 = 标准键宽 */
  w?: number
  /** 功能键（Esc/F1-F12/编辑键）用较小的字号与次级色 */
  fn?: boolean
  /** 修饰键（可三态锁定），code=0 表示纯修饰 */
  mod?: boolean
  /** 供原生发送时使用的描述 */
  desc?: string
}

const k = (label: string, code: number, extra: Partial<KeyDef> = {}): KeyDef => ({
  label,
  code,
  mods: 0,
  ...extra,
})

/** 第 1 排放外，键盘主体按行组织，与原版逐键一致 */
export const KEY_ROWS: KeyDef[][] = [
  [
    k('Esc', 41, { fn: true, w: 1.25 }),
    k('F1', 58, { fn: true }), k('F2', 59, { fn: true }),
    k('F3', 60, { fn: true }), k('F4', 61, { fn: true }),
    k('F5', 62, { fn: true }), k('F6', 63, { fn: true }),
    k('F7', 64, { fn: true }), k('F8', 65, { fn: true }),
    k('F9', 66, { fn: true }), k('F10', 67, { fn: true }),
    k('F11', 68, { fn: true }), k('F12', 69, { fn: true }),
  ],
  [
    { label: '`', shiftLabel: '~', code: 53, mods: 0 },
    { label: '1', shiftLabel: '!', code: 30, mods: 0 },
    { label: '2', shiftLabel: '@', code: 31, mods: 0 },
    { label: '3', shiftLabel: '#', code: 32, mods: 0 },
    { label: '4', shiftLabel: '$', code: 33, mods: 0 },
    { label: '5', shiftLabel: '%', code: 34, mods: 0 },
    { label: '6', shiftLabel: '^', code: 35, mods: 0 },
    { label: '7', shiftLabel: '&', code: 36, mods: 0 },
    { label: '8', shiftLabel: '*', code: 37, mods: 0 },
    { label: '9', shiftLabel: '(', code: 38, mods: 0 },
    { label: '0', shiftLabel: ')', code: 39, mods: 0 },
    { label: '-', shiftLabel: '_', code: 45, mods: 0 },
    { label: '=', shiftLabel: '+', code: 46, mods: 0 },
    k('⌫', 42, { w: 1.45 }),
  ],
  [
    k('Tab', 43, { w: 1.45, fn: true }),
    k('Q', 20), k('W', 26), k('E', 8), k('R', 21), k('T', 23), k('Y', 28),
    k('U', 24), k('I', 12), k('O', 18), k('P', 19),
    k('[', 47, { shiftLabel: '{' }),
    k(']', 48, { shiftLabel: '}' }),
    k('\\', 49, { shiftLabel: '|', w: 1.3 }),
  ],
  [
    k('Caps', 57, { w: 1.7, fn: true }),
    k('A', 4), k('S', 22), k('D', 7), k('F', 9), k('G', 10), k('H', 11),
    k('J', 13), k('K', 14), k('L', 15),
    k(';', 51, { shiftLabel: ':' }),
    k("'", 52, { shiftLabel: '"' }),
    k('⏎', 40, { w: 2.05 }),
  ],
  [
    { label: 'Shift', code: 0, mods: 0, mod: true, w: 2.2, fn: true },
    k('Z', 29), k('X', 27), k('C', 6), k('V', 25), k('B', 5), k('N', 17), k('M', 16),
    k(',', 54, { shiftLabel: '<' }),
    k('.', 55, { shiftLabel: '>' }),
    k('/', 56, { shiftLabel: '?', w: 1.6 }),
  ],
  [
    k('Ins', 73, { fn: true }), k('Del', 76, { fn: true }),
    k('Home', 74, { fn: true }), k('End', 77, { fn: true }),
    k('PgUp', 75, { fn: true }), k('PgDn', 78, { fn: true }),
    k('←', 80, { w: 1.15 }), k('↑', 82, { w: 1.15 }),
    k('↓', 81, { w: 1.15 }), k('→', 79, { w: 1.15 }),
  ],
]

export interface ModDef {
  name: string
  bit: number
}

export const MODS: ModDef[] = [
  { name: 'Ctrl', bit: 1 },
  { name: 'Shift', bit: 2 },
  { name: 'Alt', bit: 4 },
  { name: 'Win', bit: 8 },
]

/**
 * 组合键快捷区。
 *
 * ⚠️ 这里必须是 HID 键码，不是字符的 ASCII 码！
 * 原版抄的是 "Ctrl+C" 对应的写法 67（= 'C' 的 ASCII），
 * 而 C 的 HID 键码是 6，67 在小键盘区是「小键盘 9」——
 * 所以原版这些按钮按下去全是错的。
 *   a=4..z=29（小写序列）  F1=58..F12=69  Tab=43
 */
export const COMBOS: { label: string; code: number; mods: number }[] = [
  { label: 'Ctrl+C', code: 6, mods: 1 },    // c = 4+2
  { label: 'Ctrl+V', code: 25, mods: 1 },   // v = 4+21
  { label: 'Ctrl+X', code: 27, mods: 1 },   // x = 4+23
  { label: 'Ctrl+Z', code: 29, mods: 1 },   // z = 4+25
  { label: 'Ctrl+A', code: 4, mods: 1 },    // a = 4
  { label: 'Ctrl+S', code: 22, mods: 1 },   // s = 4+18
  { label: 'Alt+Tab', code: 43, mods: 4 },  // Tab = 43
  { label: 'Alt+F4', code: 61, mods: 4 },   // F4 = 61
  { label: 'Win+D', code: 7, mods: 8 },     // d = 4+3
  { label: 'Win+R', code: 21, mods: 8 },    // r = 4+17
]

/** LED 八色预设，与固件 LED_PRESETS 一一对应 */
export const LED_PRESETS: { name: string; rgb: [number, number, number] }[] = [
  { name: '绿', rgb: [0, 255, 0] },
  { name: '蓝', rgb: [0, 0, 255] },
  { name: '红', rgb: [255, 0, 0] },
  { name: '紫', rgb: [128, 0, 255] },
  { name: '橙', rgb: [255, 120, 0] },
  { name: '青', rgb: [0, 200, 255] },
  { name: '白', rgb: [255, 255, 255] },
  { name: '灭', rgb: [0, 0, 0] },
]

export const LED_BRIGHT_STEPS = [3, 6, 12, 30, 60, 128, 255]

export const BREATH_MODES = [
  { id: 0, name: '平滑' },
  { id: 1, name: '线性' },
  { id: 2, name: '心跳' },
]

export const BREATH_PERIODS = [
  { ms: 1000, name: '1s' },
  { ms: 2000, name: '2s' },
  { ms: 3000, name: '3s' },
  { ms: 5000, name: '5s' },
  { ms: 8000, name: '8s' },
]

export const CN_MODES = [
  { id: 0, name: '跳过', hint: '中文不输出，只打 ASCII' },
  { id: 1, name: 'Alt 码', hint: 'Win：按住 Alt + 小键盘十进制码点（需 NumLock 开）' },
  { id: 2, name: 'Ctrl+Shift+U', hint: 'Linux/GTK：十六进制码点 + 回车' },
  { id: 3, name: '拼音', hint: '中文转无声调拼音输出（多音字取第一个）' },
]
