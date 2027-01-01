/**
 * 界面多语言：中文为源文案，英文查表。
 * t('中文原文 {占位}', { 占位: 值 }) —— 中文模式直接填占位，英文模式查 EN 后填占位。
 * 英文表缺条目时回退中文原文，方便发现漏翻。
 */
import { ref } from 'vue'
import { getPref, setPref } from './bridge'

export type Lang = 'zh' | 'en'

function initialLang(): Lang {
  try {
    return getPref('app_lang') === 'en' ? 'en' : 'zh'
  } catch {
    return 'zh'
  }
}

export const lang = ref<Lang>(initialLang())

export function setLang(l: Lang): void {
  lang.value = l
  setPref('app_lang', l)
  document.documentElement.lang = l === 'en' ? 'en' : 'zh-CN'
}

document.documentElement.lang = lang.value === 'en' ? 'en' : 'zh-CN'

const EN: Record<string, string> = {
  // ---------- 通用 ----------
  '关闭': 'Close',
  '收起': 'Collapse',
  '删除': 'Delete',
  '发送': 'Send',
  '保存': 'Save',
  '已保存': 'Saved',
  '先连接 ESP 键盘': 'Connect to the ESP Keyboard first',
  '扫描': 'Scan',
  '停止': 'Stop',
  '断开': 'Disconnect',
  '重连': 'Reconnect',
  '未连接': 'Disconnected',
  '已断开': 'Disconnected',
  '扫描中…': 'Scanning…',
  '扫描中…（8 秒）': 'Scanning… (8 s)',
  '扫描中...（8 秒）': 'Scanning... (8 s)',
  '已停止扫描': 'Scan stopped',

  // ---------- 外壳 / Dock ----------
  '控制台': 'Console',
  '暂无日志': 'No logs yet',
  '键盘': 'Keyboard',
  '鼠标': 'Mouse',
  '手柄': 'Gamepad',
  '遥控': 'Remote',
  '灯光': 'LED',
  '设置': 'Settings',

  // ---------- 顶栏 StatusRail ----------
  'ESP 键盘': 'ESP Keyboard',
  '链路建立中…': 'Linking…',
  '自动重连 {n}/{max}…': 'Reconnecting {n}/{max}…',
  '已发现 {n} 台设备': '{n} device(s) found',
  'USB HID 通道就绪 · 可以开始打字': 'USB HID channel ready · start typing',
  '已连接，等待 NUS 服务就绪': 'Connected, waiting for NUS service',
  '上次连过 {name}，可直接重连': 'Last connected to {name} · reconnect available',
  '点开右侧面板扫描并连接设备': 'Open the panel to scan and connect',
  '连接中：{name}': 'Connecting: {name}',
  '还没有连过的设备，先扫描': 'No previous device — scan first',
  '重连中：{name}': 'Reconnecting: {name}',
  '未命名设备': 'Unnamed device',
  '还没有设备。ESP32 用 USB 线插电脑并上电，点「扫描」后手机蓝牙连它即可。电脑端不需要配对任何蓝牙设备。':
    'No devices yet. Plug the ESP32 into a computer over USB to power it, tap Scan, then connect from the phone. No Bluetooth pairing is needed on the computer.',

  // ---------- 配置冲突 ----------
  '配置同步': 'Config Sync',
  '设备配置与手机不一致': 'Device settings differ from phone',
  '共 {n} 项不同。逐项选择要保留哪一侧，或直接全部用某一侧覆盖。':
    '{n} item(s) differ. Pick which side to keep for each, or overwrite everything with one side.',
  '设备': 'Device',
  '手机': 'Phone',
  '全部用设备': 'Use all from device',
  '全部用手机': 'Use all from phone',
  '按我的选择同步': 'Sync my choices',
  '已用手机配置覆盖设备': 'Device overwritten with phone settings',
  '已按你的选择同步': 'Synced with your choices',

  // ---------- 键盘页 ----------
  '组合键': 'Combos',
  '管理收藏': 'Manage favorites',
  '快捷文本': 'Quick text',
  '空格': 'Space',
  '全松开': 'Release all',
  '连发': 'Repeat',
  '打字': 'Type',
  '发送文本': 'Send text',
  '输入要打到电脑上的内容…': 'Type what to send to the computer…',
  '模式': 'Mode',
  '中文': 'Chinese',
  '固件内置': 'Firmware built-in',
  'App 控速 {gap}ms': 'App-paced {gap}ms',
  '固件调速 {gap}/{nl}ms': 'Firmware-paced {gap}/{nl}ms',
  '内置': 'built-in',
  'App控速': 'app-paced',
  '固件调速': 'firmware-paced',
  '收藏': 'Save',
  '快捷文本收藏': 'Quick text favorites',
  '最多 20 条，点一下即按当前模式打出去。': 'Up to 20. Tap one to type it with the current mode.',
  '还没有收藏 · 在打字面板里点「收藏」': 'No favorites yet · tap Save in the Type panel',
  '未连接：操作被拒绝': 'Not connected: action rejected',
  '松开 {label}': 'Release {label}',
  '按住 {label}': 'Hold {label}',
  '{label} 按住中 · 再点该键或「全松开」解除': '{label} held · tap the key again or tap Release all',
  '连发已武装 · 按住任意键连续触发': 'Repeat armed · hold any key to auto-repeat',
  '连发已解除': 'Repeat disarmed',
  '已松开全部按键': 'All keys released',
  '先输入内容': 'Type something first',
  '中文模式「{mode}」需逐键发送，已自动切到原生通道': 'Chinese mode "{mode}" needs per-key sending; switched to the native channel',
  'type {n} 字 · {mode}': 'type {n} char(s) · {mode}',
  '正在打字…': 'Typing…',

  // ---------- 鼠标页 ----------
  '左键按住中 · 拖动移动 · 抬起松开': 'Left button held · drag to move · release to drop',
  'mpress:1（长按拖动）': 'mpress:1 (long-press drag)',
  'mclick:1（双击）': 'mclick:1 (double click)',
  '左键单击': 'Left click',
  '触摸板': 'Touchpad',
  '单击 = 左键 · 双击 = 双击': 'Tap = left click · Double-tap = double click',
  '长按 0.4s 拖动 = 按住左键移动': 'Long-press 0.4s and drag = hold left button and move',
  '双指滑动 = 滚轮': 'Two-finger swipe = scroll wheel',
  '左键': 'Left',
  '右键': 'Right',
  '中键': 'Middle',
  '滚轮 ↑': 'Wheel ↑',
  '滚轮 ↓': 'Wheel ↓',
  '灵敏度': 'Sensitivity',

  // ---------- 灯光页 ----------
  '绿': 'Green',
  '蓝': 'Blue',
  '红': 'Red',
  '紫': 'Purple',
  '橙': 'Orange',
  '青': 'Cyan',
  '白': 'White',
  '灭': 'Off',
  '平滑': 'Smooth',
  '线性': 'Linear',
  '心跳': 'Heartbeat',
  '当前灯色': 'Current color',
  '亮度 {n}': 'Brightness {n}',
  '灯色：{name} · 亮度 {n}': 'Color: {name} · Brightness {n}',
  '亮度：{n}': 'Brightness: {n}',
  'led 亮度 {n}': 'led brightness {n}',
  '呼吸灯：{mode} · {period}': 'Breathing: {mode} · {period}',
  '呼吸已停止，保持静态色': 'Breathing off · static color kept',
  '颜色预设': 'Color presets',
  '亮度': 'Brightness',
  '降低亮度': 'Decrease brightness',
  '提高亮度': 'Increase brightness',
  '共 7 档，与固件 LED_BRIGHT_STEPS 一致（3 → 255）': '7 steps, matching firmware LED_BRIGHT_STEPS (3 → 255)',
  '呼吸灯': 'Breathing light',
  '最低 {n}': 'Min {n}',
  '最高 {n}': 'Max {n}',
  '重新应用呼吸参数': 'Re-apply breathing settings',

  // ---------- 手柄页 ----------
  '游戏手柄': 'Gamepad',
  '就绪': 'Ready',
  '未确认': 'Unverified',
  '参数': 'Options',
  '回中': 'Center',
  '手柄已回中': 'Gamepad centered',
  '固件还没有回应手柄探针（hremote:list）。若按钮无反应，请确认板子烧的是新版 1.ino 且处于 USB 模式。':
    'Firmware has not answered the gamepad probe (hremote:list). If buttons do nothing, make sure the board runs the new 1.ino in USB mode.',
  '死区': 'Dead zone',
  '松开所有按钮': 'Release all buttons',
  'A 键': 'A button',
  'B 键': 'B button',
  'X 键': 'X button',
  'Y 键': 'Y button',
  '左摇杆按下': 'Left stick click',
  '右摇杆按下': 'Right stick click',
  '左肩键 LB': 'Left bumper LB',
  '右肩键 RB': 'Right bumper RB',
  'Back 退格': 'Back',
  'Start 开始': 'Start',
  'Guide 主页': 'Guide',

  // ---------- 遥控页 ----------
  '遥控器': 'Remote',
  '{n}/3 按下': '{n}/3 held',
  '固件不支持': 'Unsupported by firmware',
  '当前固件没有 Consumer 报表，请烧录新版 1.ino（USB 模式）':
    'This firmware has no Consumer report. Flash the new 1.ino and use USB mode.',
  '当前固件不支持手柄 / 遥控器': 'Current firmware does not support gamepad / remote',
  '线性控制': 'Linear controls',
  '滑条拖动 = 连续点按': 'Drag slider = repeated presses',
  '原始 usage 探针': 'Raw usage probe',
  '并发送出的上限是 3 个键，与固件报表一致；超出会回 err:hremote_full。':
    'Up to 3 keys can be held at once, matching the firmware report; extra keys return err:hremote_full.',
  '全部松开': 'Release all',
  '重新校验固件键表': 'Re-check firmware keymap',
  '按住：{desc}': 'Holding: {desc}',
  '{desc} 松开': '{desc} released',
  '{desc}（{hex}）': '{desc} ({hex})',
  'usage 要在 0x0001..0x03FF 之间': 'usage must be within 0x0001..0x03FF',
  '已发送 {hex}': 'Sent {hex}',
  '电源': 'Power',
  '菜单 / 导航': 'Menu / Navigation',
  '播放控制': 'Playback',
  '音量 / 音效': 'Volume / Audio',
  '屏幕 / 模式': 'Screen / Mode',
  '频道': 'Channel',
  '应用': 'Apps',
  '网页 / 浏览': 'Web / Browsing',
  '重置': 'Reset',
  '睡眠': 'Sleep',
  '确认 / 中心键': 'OK / Center',
  '方向上': 'Up',
  '方向下': 'Down',
  '方向左': 'Left',
  '方向右': 'Right',
  '菜单退出': 'Menu Exit',
  '亮度加': 'Brightness +',
  '亮度减': 'Brightness −',
  'VCR 模式': 'VCR Mode',
  '调谐器': 'Tuner',
  '退出': 'Exit',
  '频道加': 'Channel +',
  '频道减': 'Channel −',
  '播放': 'Play',
  '暂停': 'Pause',
  '录制': 'Record',
  '快进': 'Fast Forward',
  '快退': 'Rewind',
  '下一曲': 'Next Track',
  '上一曲': 'Previous Track',
  '弹出': 'Eject',
  '播放 / 暂停': 'Play / Pause',
  '音量（线性控制）': 'Volume (linear)',
  '静音': 'Mute',
  '低音增强': 'Bass Boost',
  '音量加': 'Volume +',
  '音量减': 'Volume −',
  '打开配置': 'Open Config',
  '邮件': 'Email',
  '计算器': 'Calculator',
  '本地浏览器': 'File Browser',
  '搜索': 'Search',
  '主页': 'Home',
  '返回': 'Back',
  '前进': 'Forward',
  '刷新': 'Refresh',
  '书签': 'Bookmarks',
  '水平滚动': 'Pan',

  // ---------- 设置页 ----------
  '中文处理': 'Chinese input',
  '跳过': 'Skip',
  'Alt 码': 'Alt code',
  '拼音': 'Pinyin',
  '中文不输出，只打 ASCII': 'Drop Chinese; send ASCII only',
  'Win：按住 Alt + 小键盘十进制码点（需 NumLock 开）': 'Windows: hold Alt + decimal code on numpad (NumLock on)',
  'Linux/GTK：十六进制码点 + 回车': 'Linux/GTK: hex code point + Enter',
  '中文转无声调拼音输出（多音字取第一个）': 'Convert Chinese to toneless pinyin (first reading for polyphones)',
  '中文模式：{mode}': 'Chinese mode: {mode}',
  '外观': 'Appearance',
  '语言': 'Language',
  '界面语言，立即生效。': 'Interface language, applied immediately.',
  '跟随系统': 'System',
  '浅色': 'Light',
  '深色': 'Dark',
  '默认跟随系统深浅色；手动选择会被记住。': 'Follows system light/dark by default; manual choice is remembered.',
  '交互': 'Interaction',
  '按键震动': 'Haptics',
  '连发间隔 ms': 'Repeat interval ms',
  '连发不用开关：按住底部工具条的「连发」按钮，再按住任意键，该键就连续触发；松开任意一个即停止。长按永远是「按住不放」。':
    'Repeat has no toggle: hold the Repeat button in the bottom bar, then hold any key to auto-repeat it; release either to stop. Long-press always means hold-down.',
  '蓝牙名称': 'Bluetooth name',
  '1–20 字节，允许中文': '1–20 bytes, Chinese allowed',
  '改名后设备会立即断连并用新名字重启广播，需要重新扫描连接。':
    'After renaming, the device disconnects and re-advertises with the new name; scan and reconnect.',
  '{n} 字节': '{n} bytes',
  '保存设备名': 'Save device name',
  '名字不能为空': 'Name cannot be empty',
  '名字 {n} 字节，超过 20 字节上限': 'Name is {n} bytes, over the 20-byte limit',
  '请求改名 → {name}（{bytes} 字节）': 'Rename request → {name} ({bytes} bytes)',
  '已发送改名请求，设备将断连重启广播': 'Rename request sent; device will disconnect and re-advertise',
  '连接 · MTU': 'Connection · MTU',
  '分片 {n}': 'frag {n}',
  '系统默认': 'System default',
  '二分探测': 'Binary search',
  '固定值': 'Fixed',
  '手动指定': 'Manual',
  '不主动协商，用系统分配的 MTU（常见 23，部分机型 247）':
    'Do not negotiate; use the system MTU (usually 23, some phones 247)',
  '从 517 开始试，失败自动降级 247 / 185 / 128，每轮间隔 300ms 防队列拥堵':
    'Try from 517, falling back to 247 / 185 / 128, 300 ms apart to avoid queue congestion',
  '只请求你选定的那一个值，失败直接回退 23': 'Request only the chosen value; fall back to 23 on failure',
  '自己填 MTU（23–517），单次请求，适合已知机型': 'Enter an MTU (23–517); single request, for known devices',
  'MTU 模式：{mode}': 'MTU mode: {mode}',
  '开始 MTU 测速（{mode}）': 'Starting MTU probe ({mode})',
  '正在测速…': 'Probing…',
  '固定 MTU': 'Fixed MTU',
  '手动 MTU（23–517）': 'Manual MTU (23–517)',
  '开始测速': 'Start probe',
  '实测结果：MTU': 'Measured: MTU',
  '可用分片': 'usable fragment',
  '字节': 'bytes',
  '尚未测速': 'not probed yet',
  '发送模式': 'Send mode',
  'App 控速': 'App-paced',
  '整段交给固件，按内置 12ms 固定节奏打字，最快':
    'Send the whole text to firmware; fixed 12 ms built-in pacing, fastest',
  '逐条发单键 tap，由手机自己控间隔，最灵活但最慢':
    'Send one tap per key, paced by the phone; most flexible, slowest',
  '文字按 MTU 切片，包头带上键间隔与换行停顿，固件按参数打':
    'Split text by MTU; each packet carries key gap and newline pause for firmware to pace',
  '发送模式：{name}': 'Send mode: {name}',
  '键间隔 ms': 'Key gap ms',
  '换行停 ms': 'Newline pause ms',
  '这两个值会随每个数据包一起下发（各 1 字节，0–255ms），固件按包内参数打字。':
    'Both values travel in every packet (1 byte each, 0–255 ms); firmware paces typing from the packet.',
  '高级 · Windows': 'Advanced · Windows',
  '写入十六进制 Alt 码注册表': 'Enable hex Alt codes in registry',
  '自动打开 CMD 执行 reg add ... EnableHexNumpad=1。写入后需重启电脑，Windows 才支持按住 Alt + 小键盘「+」再敲十六进制码点。':
    'Opens CMD automatically and runs reg add ... EnableHexNumpad=1. Restart the PC afterwards; then Windows accepts Alt + keypad "+" followed by a hex code point.',
  '自动打开 CMD 写入 EnableHexNumpad=1': 'Auto-open CMD and write EnableHexNumpad=1',
  '正在打字写入注册表（写完需重启电脑）': 'Typing the registry command (restart the PC afterwards)',
  'ESP 键盘 H5 · 界面 Vue 3 · 传输原生 BLE': 'ESP Keyboard H5 · Vue 3 UI · Native BLE transport',
  '当前为浏览器预览': 'browser preview',
  '中文处理方式': 'Chinese input mode',
  '确认写入注册表？': 'Write to the registry?',
  '这条操作会通过 ESP 键盘模拟按键，依次打开 CMD 并输入命令。过程中请不要在电脑上做别的事。':
    'This simulates keystrokes through the ESP Keyboard to open CMD and type the command. Do not use the computer meanwhile.',
  '目标': 'Target',
  '键值': 'Value',
  '确认写入': 'Confirm write',

  // ---------- store.ts ----------
  '就绪 · 扫描后连接 ESP 键盘': 'Ready · scan and connect the ESP Keyboard',
  '发送失败': 'Send failed',
  '分片大小': 'Fragment size',
  '配置不一致 {n} 项（{list}）': 'Config mismatch in {n} item(s) ({list})',
  '设备配置与手机不一致，请选择保留哪一侧': 'Device settings differ from phone; choose which side to keep',
  '设备配置与手机一致': 'Device settings match phone',
  '配置已同步': 'Settings synced',
  '已将配置写入设备': 'Settings written to device',
  '已采用设备配置': 'Device settings adopted',
  '{name} 一次性锁定 · 按下一个键后自动解除': '{name} one-shot lock · clears after the next key',
  '{name} 常驻锁定 · 再点一次解除': '{name} locked · tap again to release',
  '{name} 已解锁': '{name} unlocked',
  '已经收藏过了': 'Already saved',
  '最多 20 条，先删一条': 'Limit is 20 — delete one first',
  '已收藏': 'Saved',
  '最多同时按 3 个遥控键': 'Up to 3 remote keys can be held at once',
  '遥控器已全部松开': 'All remote keys released',
  '固件遥控键表校验通过（{n} 键）': 'Firmware remote keymap verified ({n} keys)',
  'err:remote_map 固件键表({fw}) 与 App({app}) 不一致': 'err:remote_map firmware keymap ({fw}) differs from app ({app})',
  'hremote:{hex} 点按': 'hremote:{hex} tap',
  'hremote:{hex}（探针）': 'hremote:{hex} (probe)',

  // ---------- main.ts ----------
  '蓝牙权限已授予，可以扫描': 'Bluetooth permission granted — ready to scan',
  '需要蓝牙权限才能连接键盘': 'Bluetooth permission is required to connect',
  '自动重连中 {n}/{max}…': 'Reconnecting {n}/{max}…',
  '扫描结束 · 发现 {n} 台': 'Scan finished · {n} device(s) found',
  '扫描结束 · 没发现设备': 'Scan finished · no devices found',

  // ---------- 原生壳回传的固定文案 ----------
  '当前是界面预览，蓝牙功能在 APK 里才可用': 'This is a UI preview; Bluetooth works only in the APK',
  '未连接，先连上设备再测速': 'Not connected — connect a device before probing',
  '未连接，先连接 ESP 键盘': 'Not connected — connect the ESP Keyboard first',
  '名字为空': 'Name is empty',
  '先开启蓝牙': 'Turn on Bluetooth first',
  'BLE 扫描不可用': 'BLE scanning unavailable',
  '扫描失败': 'Scan failed',
  '扫描结束，点一台设备连接': 'Scan finished — tap a device to connect',
  '没找到该设备的地址，请先点「扫描」': 'Device address not found; tap Scan first',
  '连接失败：请先扫描': 'Connection failed: scan first',
  '设备地址为空': 'Device address is empty',
  '缺少 cmd': 'Missing cmd',
  'usage 必须在 1..0x3FF': 'usage must be within 1..0x3FF',
  '→ 正在打字写入注册表（写完需重启电脑）': '→ Typing the registry command (restart the PC afterwards)',
  '✓ 已发送完毕': '✓ Sent',
  '没找到 NUS 服务（固件刷对了吗？）': 'NUS service not found (is the right firmware flashed?)',
  '已连接 ESP 键盘，可以用了': 'Connected to ESP Keyboard — ready',
  '名字不合法（1–20 字节，UTF-8）': 'Invalid name (1–20 bytes, UTF-8)',
  '当前是蓝牙 HID 模式，手柄/遥控器只在 USB 模式可用':
    'Bluetooth HID mode: gamepad/remote work only in USB mode',
  '当前固件不支持手柄 / 遥控器。': 'Current firmware does not support gamepad / remote.',
}

/** 原生 BleClient.java 发出的动态文案：英文模式下按模式翻译，未命中则原样返回 */
const NATIVE_RULES: [RegExp, string][] = [
  // 状态 / 提示 / 错误
  [/^名字需 1–20 字节，当前 (\d+) 字节$/, 'Name must be 1–20 bytes; currently $1 bytes'],
  [/^地址无效: (.+)$/, 'Invalid address: $1'],
  [/^连接中: (.+)$/, 'Connecting: $1'],
  [/^mmove 参数错误: (.+)$/, 'Bad mmove parameter: $1'],
  [/^✗ 固件拒绝: (.+)$/, '✗ Firmware rejected: $1'],
  [/^改名成功 → (.+)$/, 'Renamed → $1'],
  [/^已改名：(.+)，请重新扫描连接$/, 'Renamed to $1 — scan and reconnect'],
  [/^已连接 (.+)，可以用了$/, 'Connected to $1 — ready'],
  [/^自动重连中: (.+)$/, 'Auto-reconnecting: $1'],
  [/^自动重连 (\d+)\/(\d+)（(\d+)ms 后）$/, 'Auto-reconnect $1/$2 (in $3 ms)'],
  [/^自动重连失败（已 3 次），请点扫描手动连$/, 'Auto-reconnect failed after 3 tries; tap Scan to connect manually'],

  // 控制台日志（原生）
  [/^requestMtu\((\d+)\) 被系统拒绝$/, 'requestMtu($1) rejected by the system'],
  [/^requestMtu 异常: (.+)$/, 'requestMtu error: $1'],
  [/^二分降级 → (\d+)$/, 'Binary-search fallback → $1'],
  [/^系统默认模式：不主动协商，当前 MTU = (\d+)$/, 'System default: no negotiation, current MTU = $1'],
  [/^NUS 通道尚未就绪，稍后自动读取$/, 'NUS channel not ready yet; will read later'],
  [/^开始测速：模式 (.+)，目标 (\d+)$/, 'Probing: mode $1, target $2'],
  [/^已把 MTU=(\d+) 分片=(\d+) 同步给固件$/, 'Synced MTU=$1 fragment=$2 to firmware'],
  [/^同步 MTU=(\d+)$/, 'Sync MTU=$1'],
  [/^文本含中文，已按「(.+)」转成 ASCII 再分片$/, 'Text contains Chinese; converted to ASCII via "$1" before splitting'],
  [/^转换后无可发送内容（中文模式为「跳过」时中文会被丢弃）$/, 'Nothing left to send (Chinese is dropped in Skip mode)'],
  [/^单包仅 (\d+) 字节，回退旧 ASCII type: 协议$/, 'Only $1 bytes per packet; falling back to legacy ASCII type: protocol'],
  [/^文本 (\d+) 字节需 (\d+) 包 > (\d+)，拆成多批依次发送$/, 'Text of $1 bytes needs $2 packets > $3; sending in batches'],
  [/^分片发送 (\d+) 包 \/ (\d+) 字节（单包 (\d+)B，MTU (\d+)）$/, 'Sending $1 packet(s) / $2 bytes (max $3B per packet, MTU $4)'],
  [/^text\(单包\) (\d+)B$/, 'text(single packet) $1B'],
  [/^改名请求: (.+)（(\d+) 字节），设备将断连重启广播$/, 'Rename request: $1 ($2 bytes); device will disconnect and re-advertise'],
  [/^开始扫描\.\.\.$/, 'Scanning...'],
  [/^发现: (.+)$/, 'Found: $1'],
  [/^扫描失败 code=(\d+)$/, 'Scan failed code=$1'],
  [/^扫描结束$/, 'Scan finished'],
  [/^连接 (.+) \[(.+)\] \.\.\.$/, 'Connecting $1 [$2] ...'],
  [/^已断开 status=(\d+)$/, 'Disconnected status=$1'],
  [/^\[引擎\] 模式=(.+) 键间隔=(\d+)ms 换行停=(\d+)ms 中文=(.+)$/, '[Engine] mode=$1 keyGap=$2ms newlinePause=$3ms Chinese=$4'],
  [/^滚轮 (上|下)$/, 'Wheel scroll'],
  [/^滚轮 (.+)$/, 'Wheel $1'],
  [/^(.+)键点击$/, 'Click $1 button'],
  [/^灯 (.+) 亮度(\d+)$/, 'LED $1 brightness $2'],
  [/^呼吸 (.+)$/, 'Breathing $1'],
  [/^呼吸停止$/, 'Breathing stop'],
  [/^等运行框弹出$/, 'Wait for Run box'],
  [/^Shift 按住$/, 'Shift down'],
  [/^Shift 松开间隔$/, 'Shift release gap'],
  [/^Ctrl\+Space 切输入法$/, 'Ctrl+Space switch IME'],
  [/^等输入法切完$/, 'Wait for IME switch'],
  [/^cmd 打完停$/, 'Pause after typing cmd'],
  [/^⏎ 打开CMD$/, '⏎ Open CMD'],
  [/^等 CMD 窗口就绪$/, 'Wait for CMD window'],
  [/^命令打完停$/, 'Pause after typing command'],
  [/^⏎ 执行$/, '⏎ Execute'],
  [/^\[注册表\] (.+)$/, '[Registry] Win+R → switch to English → cmd → reg add EnableHexNumpad=1'],
  [/^(.+) 按住中$/, '$1 held'],
  [/^(.+) 松开$/, '$1 released'],
  [/^跳过: (.+)$/, 'Skipped: $1'],
  [/^跳过中文: (.+)$/, 'Skipped Chinese: $1'],
  [/^无拼音: (.+)$/, 'No pinyin: $1'],
  [/^打字\(固件\) (.+)$/, 'Typing (firmware) $1'],
  [/^Alt 码模式在分片通道不可用，跳过: (.+)$/, 'Alt code unavailable in packet channel, skipped: $1'],
  [/^Ctrl\+Shift\+U 模式在分片通道不可用，跳过: (.+)$/, 'Ctrl+Shift+U unavailable in packet channel, skipped: $1'],
  [/^\(超时继续\)$/, '(timeout, continuing)'],
  [/^✗ 发送失败$/, '✗ Send failed'],
  [/^writeCharacteristic 返回 (.+)$/, 'writeCharacteristic returned $1'],
  [/^writeCharacteristic 返回 false$/, 'writeCharacteristic returned false'],
  [/^发送异常: (.+)$/, 'Send error: $1'],
  [/^  ↻ 第 (\d+) 次重试：(.+)$/, '  ↻ Retry #$1: $2'],
  [/^✗ 连续失败 (\d+) 次，丢弃该包：(.+)$/, '✗ Failed $1 times in a row, dropping packet: $2'],
  [/^已连接，使用系统默认 MTU（不主动协商）$/, 'Connected with system default MTU (no negotiation)'],
  [/^已连接，请求 MTU=(\d+)（模式 (.+)）$/, 'Connected, requesting MTU=$1 (mode $2)'],
  [/^MTU=(\d+)（单包文本 (\d+) 字节，含 (\d+) 字节包头）$/, 'MTU=$1 (text per packet $2 bytes, including $3-byte header)'],
  [/^MTU 协商失败 status=(\d+)（目标 (\d+)）$/, 'MTU negotiation failed status=$1 (target $2)'],
  [/^MTU 回退到 23，长文本改走旧 ASCII 协议$/, 'MTU fell back to 23; long text uses legacy ASCII protocol'],
  [/^没有 NUS 服务!$/, 'No NUS service!'],
  [/^通知订阅 (.+)$/, 'Notification subscription $1'],
  [/^NUS 通道就绪$/, 'NUS channel ready'],
  [/^← 固件: (.+)$/, '← Firmware: $1'],
  [/^固件 MTU：记录 (\d+) \/ 实际 (\d+)$/, 'Firmware MTU: saved $1 / actual $2'],
  [/^按固件实际上限下调：MTU=(\d+) 分片=(\d+)$/, 'Lowered to firmware limit: MTU=$1 fragment=$2'],
  [/^固件 MTU 回包解析失败: (.+)$/, 'Failed to parse firmware MTU reply: $1'],
  [/^固件不认识这条指令: (.+)$/, 'Firmware does not know this command: $1'],
  [/^分片被固件拒绝: (.+)$/, 'Fragment rejected by firmware: $1'],
  [/^固件: (.+)$/, 'Firmware: $1'],
]

export function t(zh: string, params?: Record<string, string | number>): string {
  let s = lang.value === 'en' ? (EN[zh] ?? zh) : zh
  if (params) {
    for (const k of Object.keys(params)) {
      s = s.split('{' + k + '}').join(String(params[k]))
    }
  }
  return s
}

export function trNative(text: string): string {
  if (lang.value !== 'en' || !text) return text
  if (EN[text]) return EN[text]
  for (const [re, rep] of NATIVE_RULES) {
    if (re.test(text)) return text.replace(re, rep)
  }
  return text
}

/** 英文模式下给 t() 用：判断某个中文原文有无译文（调试/自检用） */
export function hasEn(zh: string): boolean {
  return Object.prototype.hasOwnProperty.call(EN, zh)
}
