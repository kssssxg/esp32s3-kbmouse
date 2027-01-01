/**
 * 手柄 / 遥控器数据源。
 *
 * ★ 这里是「唯一真相」，三条链路必须逐条对齐：
 *     1. 固件 1/RemoteReport.h  :: REMOTE_KEYS[]     （USB HID 上报的 usage）
 *     2. 固件 1/GamepadReport.h :: 9 字节报表布局     （摇杆/十字键/按钮位）
 *     3. 本文件                                    （H5 的按钮与键表）
 *   启动后如果收到 `hremote:list:` 回执，App 会用回执里的 usage 序列与本表比对；
 *   不一致只会在控制台写一条 err:remote_map（防止刷了半新固件）。
 */

/** 遥控器一个键的定义 */
export interface RemoteKey {
  /** Consumer Page usage（0x0C 页） */
  usage: number
  /** 英文名，与固件 REMOTE_KEYS[].name 一致 */
  name: string
  /** 中文说明，界面上显示 */
  desc: string
  /** 分组，RemotePage 按这个分区 */
  group: RemoteGroup
  /**
   * 线性/方向类按键：界面上额外渲染成「滑条 + 加减」，
   * 拖滑条 = 连续点按该键（比如音量、亮度、频道）
   */
  linear?: 'up' | 'down'
}

export type RemoteGroup = 'power' | 'menu' | 'play' | 'volume' | 'screen' | 'channel' | 'app' | 'web'

export const REMOTE_GROUP_NAMES: Record<RemoteGroup, string> = {
  power: '电源',
  menu: '菜单 / 导航',
  play: '播放控制',
  volume: '音量 / 音效',
  screen: '屏幕 / 模式',
  channel: '频道',
  app: '应用',
  web: '网页 / 浏览',
}

/**
 * 40 条常用遥控键 —— 严格按用户给的 HID Consumer Page 映射表，
 * 顺序也保持一致（分组展示时再分组）。
 */
export const REMOTE_KEYS: RemoteKey[] = [
  { usage: 0x0030, name: 'Power',        desc: '电源',            group: 'power' },
  { usage: 0x0031, name: 'Reset',        desc: '重置',            group: 'power' },
  { usage: 0x0032, name: 'Sleep',        desc: '睡眠',            group: 'power' },

  { usage: 0x0041, name: 'MenuPick',     desc: '确认 / 中心键',    group: 'menu' },
  { usage: 0x0042, name: 'MenuUp',       desc: '方向上',          group: 'menu' },
  { usage: 0x0043, name: 'MenuDown',     desc: '方向下',          group: 'menu' },
  { usage: 0x0044, name: 'MenuLeft',     desc: '方向左',          group: 'menu' },
  { usage: 0x0045, name: 'MenuRight',    desc: '方向右',          group: 'menu' },
  { usage: 0x0046, name: 'MenuEscape',   desc: '菜单退出',        group: 'menu' },

  { usage: 0x006F, name: 'BrightnessInc', desc: '亮度加',          group: 'screen', linear: 'up' },
  { usage: 0x0070, name: 'BrightnessDec', desc: '亮度减',          group: 'screen', linear: 'down' },
  { usage: 0x0092, name: 'MediaSelectVCR',   desc: 'VCR 模式',     group: 'screen' },
  { usage: 0x0093, name: 'MediaSelectTuner', desc: '调谐器',       group: 'screen' },
  { usage: 0x0094, name: 'MediaSelectExit',  desc: '退出',         group: 'screen' },

  { usage: 0x009C, name: 'ChannelInc',   desc: '频道加',          group: 'channel', linear: 'up' },
  { usage: 0x009D, name: 'ChannelDec',   desc: '频道减',          group: 'channel', linear: 'down' },

  { usage: 0x00B0, name: 'Play',         desc: '播放',            group: 'play' },
  { usage: 0x00B1, name: 'Pause',        desc: '暂停',            group: 'play' },
  { usage: 0x00B2, name: 'Record',       desc: '录制',            group: 'play' },
  { usage: 0x00B3, name: 'FastForward',  desc: '快进',            group: 'play' },
  { usage: 0x00B4, name: 'Rewind',       desc: '快退',            group: 'play' },
  { usage: 0x00B5, name: 'ScanNextTrack',desc: '下一曲',          group: 'play' },
  { usage: 0x00B6, name: 'ScanPrevTrack',desc: '上一曲',          group: 'play' },
  { usage: 0x00B7, name: 'Stop',         desc: '停止',            group: 'play' },
  { usage: 0x00B8, name: 'Eject',        desc: '弹出',            group: 'play' },
  { usage: 0x00CD, name: 'PlayPause',    desc: '播放 / 暂停',      group: 'play' },

  { usage: 0x00E0, name: 'Volume',       desc: '音量（线性控制）',  group: 'volume' },
  { usage: 0x00E2, name: 'Mute',         desc: '静音',            group: 'volume' },
  { usage: 0x00E5, name: 'BassBoost',    desc: '低音增强',        group: 'volume' },
  { usage: 0x00E9, name: 'VolumeInc',    desc: '音量加',          group: 'volume', linear: 'up' },
  { usage: 0x00EA, name: 'VolumeDec',    desc: '音量减',          group: 'volume', linear: 'down' },

  { usage: 0x0183, name: 'ConfigHome',   desc: '打开配置',        group: 'app' },
  { usage: 0x018A, name: 'EmailReader',  desc: '邮件',            group: 'app' },
  { usage: 0x0192, name: 'Calculator',   desc: '计算器',          group: 'app' },
  { usage: 0x0194, name: 'FileBrowser',  desc: '本地浏览器',      group: 'app' },

  { usage: 0x0221, name: 'ACSearch',     desc: '搜索',            group: 'web' },
  { usage: 0x0223, name: 'ACHome',       desc: '主页',            group: 'web' },
  { usage: 0x0224, name: 'ACBack',       desc: '返回',            group: 'web' },
  { usage: 0x0225, name: 'ACForward',    desc: '前进',            group: 'web' },
  { usage: 0x0226, name: 'ACStop',       desc: '停止',            group: 'web' },
  { usage: 0x0227, name: 'ACRefresh',    desc: '刷新',            group: 'web' },
  { usage: 0x022A, name: 'ACBookmarks',  desc: '书签',            group: 'web' },
  { usage: 0x0238, name: 'ACPan',        desc: '水平滚动',        group: 'web' },
]

/** 按分组取键（保持 REMOTE_KEYS 里的原始顺序） */
export function keysOfGroup(g: RemoteGroup): RemoteKey[] {
  return REMOTE_KEYS.filter((k) => k.group === g)
}

/** usage → 0x00B0 这样的展示形式 */
export function usageHex(u: number): string {
  return '0x' + u.toString(16).toUpperCase().padStart(4, '0')
}

// ======================================================================
//  手柄：12 个按钮，位号与固件 GamepadReport.h 的 PAD_BTN_* 完全对应
// ======================================================================
export interface GamepadButton {
  /** 位号（写进 hpad 的 btn 位图） */
  bit: number
  /** 显示名（ABXY 用字母，其余用短标签） */
  label: string
  /** 长名，给无障碍与提示用 */
  name: string
  /** 手柄示意图上的位置：left/right 两组，top 是肩键 */
  slot: 'face' | 'shoulder' | 'center' | 'stick'
}

export const GAMEPAD_BUTTONS: GamepadButton[] = [
  { bit: 0,  label: 'A',   name: 'A 键',        slot: 'face' },
  { bit: 1,  label: 'B',   name: 'B 键',        slot: 'face' },
  { bit: 2,  label: 'X',   name: 'X 键',        slot: 'face' },
  { bit: 3,  label: 'Y',   name: 'Y 键',        slot: 'face' },
  { bit: 4,  label: 'LS',  name: '左摇杆按下',   slot: 'stick' },
  { bit: 5,  label: 'RS',  name: '右摇杆按下',   slot: 'stick' },
  { bit: 6,  label: 'LB',  name: '左肩键 LB',    slot: 'shoulder' },
  { bit: 7,  label: 'RB',  name: '右肩键 RB',    slot: 'shoulder' },
  { bit: 8,  label: '⧉',   name: 'Back 退格',    slot: 'center' },
  { bit: 9,  label: '▶',   name: 'Start 开始',   slot: 'center' },
  { bit: 10, label: '◎',   name: 'Guide 主页',   slot: 'center' },
]

/** 十字键：8 向 + 中心，值与描述符的 Hat switch 一致 */
export const HAT_DIRS: { value: number; label: string; dx: number; dy: number }[] = [
  { value: 0, label: '↑',  dx: 0,  dy: -1 },
  { value: 1, label: '↗',  dx: 1,  dy: -1 },
  { value: 2, label: '→',  dx: 1,  dy: 0 },
  { value: 3, label: '↘',  dx: 1,  dy: 1 },
  { value: 4, label: '↓',  dx: 0,  dy: 1 },
  { value: 5, label: '↙',  dx: -1, dy: 1 },
  { value: 6, label: '←',  dx: -1, dy: 0 },
  { value: 7, label: '↖',  dx: -1, dy: -1 },
]
export const HAT_CENTER = 8

/** 摇杆中位 */
export const AXIS_CENTER = 128
