# ESP32-S3 键鼠

[English](README.md) | **简体中文**

一套 ESP32-S3 双模式 HID 键鼠固件，加上配套的安卓控制 App。App 是原生 WebView 壳套 Vue 3 界面。一根 USB 线插电脑，板子就以复合 HID 设备出现（键盘、鼠标、手柄、媒体遥控器），手机这边通过低功耗蓝牙发指令控制。开机时按住任意按键，同一块板子又变成纯蓝牙 HID 设备，用五个实体按键操作。

> 个人硬件项目。引脚、蓝牙行为和 App 协议都是按这块板子这套固件配的，刷自己的硬件前先把下面的说明看完。

## 截图

| 键盘 | 鼠标 |
| --- | --- |
| ![键盘页（深色）](android-app-h5/screenshots/01-keyboard-dark.png) | ![鼠标页（深色）](android-app-h5/screenshots/03-mouse-dark.png) |
| 灯光 | 设置 |
| ![灯光页（深色）](android-app-h5/screenshots/04-led-dark.png) | ![设置页（深色）](android-app-h5/screenshots/05-settings-dark.png) |

更多截图在 [`android-app-h5/screenshots`](android-app-h5/screenshots)。

## 亮点

- **USB 复合 HID**：Report ID 1 键盘、2 鼠标、3 手柄、4 消费级遥控器，共用一个 USB HID 接口。
- **手机经 BLE 控制**：板子开 Nordic UART Service（NUS），安卓 App 发 `tap:4,0`、`mmove:3,-2`、`hremote:0x00B0` 这类文本指令。
- **蓝牙 HID 兜底**：五个实体按键，三套功能页，不依赖手机和 USB。
- **手柄 + 遥控器**：八向十字键、左右摇杆、扳机、数字按钮；40 多个 Consumer Page 遥控键，音量/亮度/频道支持滑条线性控制。
- **文字输入引擎**：支持固件内置节奏、App 逐键控速、固件按包内参数调速三种发送模式，键间隔和换行停顿可调。中文可按 Windows Alt 码、Linux `Ctrl+Shift+U` 或无声调拼音输出。
- **配套 App**：键盘、触摸板鼠标、手柄、遥控、灯光、设置六个页面；深色/浅色主题；**中文 / English 界面切换**；BLE 扫描、自动重连、MTU 调优；设备与手机配置冲突逐项选择。
- **配置持久化**：设备名、MTU、发送模式和节奏存在 ESP32 的 NVS；App 偏好和语言存在安卓 SharedPreferences。
- **附带的前身工程**：最早那套 [moyu](moyu/) ESP32 蓝牙键鼠遥控器也收在仓库里；它的 HID 报告描述符和按键逻辑是 S3 固件蓝牙 HID 模式的基础。

## 仓库结构

```
esp32s3-kbmouse/
├─ README.md                 英文 README（GitHub 默认显示）
├─ README.zh.md              中文 README
├─ moyu/                     原版经典 ESP32 蓝牙键鼠遥控器 —— 参考工程
│  ├─ moyu.ino               主程序：BLE HID + 按键动作
│  ├─ BLEHidCombo.h          键鼠复合 HID 报告描述符（被 1/ 沿用）
│  ├─ MoyuButtons.h          按键扫描 / 消抖 / 按住时长测量
│  ├─ button_test/           独立的按键测试 sketch
│  └─ README.md              moyu 原始说明（中文）
├─ 1/                        ESP32-S3 固件 —— Arduino 工程
│  ├─ 1.ino                  主固件：模式切换、HID、NUS 协议、灯效、手柄/遥控
│  ├─ Buttons.h              五按键 GPIO 辅助
│  ├─ ReportMap.h            蓝牙 HID 键盘 + 鼠标报表映射
│  ├─ ReportMapBody.h        供蓝牙复合 HID 设备使用的展开后报表字节
│  ├─ GamepadReport.h        USB 手柄报表描述符（Report ID 3）
│  ├─ RemoteReport.h         USB 遥控器报表描述符（Report ID 4）
│  └─ USBHIDExtras.h         手柄 / 遥控器 HID 设备实现
└─ android-app-h5/           配套安卓 App
   ├─ app/                   原生安卓壳（Java）
   │  └─ src/main/java/com/dsh/blekeyboard/h5/
   │     ├─ MainActivity.java   WebView、EspBridge JS 桥、权限、主题
   │     ├─ BleClient.java      GATT 客户端、NUS 协议、写队列、MTU 探测、打字引擎
   │     └─ Prefs.java          SharedPreferences 封装
   ├─ web/                   前端源码（Vite + Vue 3 + TypeScript）
   │  └─ src/
   │     ├─ pages/           键盘、鼠标、手柄、遥控、灯光、设置
   │     ├─ components/      StatusRail、Dock、Keycap、Sheet、ConfigConflictSheet
   │     ├─ lib/             bridge.ts、keymap.ts、deviceMap.ts、i18n.ts
   │     └─ state/store.ts   响应式状态、BLE 事件、协议辅助
   ├─ screenshots/           实际渲染截图
   ├─ README.md              原开发说明（中文）
   ├─ build.gradle / settings.gradle / gradlew(.bat)
   └─ app/build.gradle
```

固件目录故意叫 `1`：Arduino 要求工程目录名和 `1.ino` 同名，改了反而打不开。

## 硬件

| 项目 | 接法 / 说明 |
| --- | --- |
| 主控 | 带原生 USB OTG 的 ESP32-S3，用 Arduino ESP32 核心编译（这里的构建用的是 3.3.12） |
| USB | 原生 USB 口，TinyUSB 复合 HID；电脑端免驱、免配对 |
| WS2812 状态灯 | GPIO48（这里用的 G48 板载灯） |
| 按键 | `上` GPIO4、`下` GPIO5、`左` GPIO6、`右` GPIO7、`OK` GPIO15 |
| 按键接法 | `INPUT_PULLUP`，另一端接 GND；避开保留脚 GPIO32–38 |

## 固件

### 两种工作模式

| 模式 | 进入方式 | USB | 蓝牙 | 状态灯 |
| --- | --- | --- | --- | --- |
| **USB HID**（默认） | 上电时不按任何按键 | 复合 HID：键盘、鼠标、手柄、遥控器 | 只开 NUS 服务，等手机 App 发指令 | 绿色常亮 |
| **蓝牙 HID** | 上电时按住任意按键 | 不启动 | BLE HID 键盘 + 鼠标，五按键三页面 | 按页面显示蓝 / 紫 / 红；闪烁 = 广播中，常亮 = 已连接 |

#### USB HID + NUS（手机控制）

1. USB 口（OTG）以 TinyUSB 复合 HID 枚举：Report ID 1 键盘、2 鼠标、3 手柄、4 消费级遥控器。
2. 蓝牙只广播 Nordic UART Service（NUS）。安卓 App 扫描、连接、订阅通知后发文本指令。
3. 支持的指令族（在 `1/1.ino` 里分发）：
   - 键盘：`tap:<hid>,<mods>`、`combo:<key>|<mods>`、`hold:<hid>,<mods>`、`press:<hid>,<mods>`、`releaseall`
   - 打字：`type:<ascii>` 以及 App 使用的二进制文本分包通道；`autoHexNumpad` 触发 Windows 注册表流程
   - 鼠标：`mmove:<dx>,<dy>`、`mwheel:<delta>`、`mclick:<btn>`、`mpress:<btn>`、`mrelease:<btn>`
   - 灯光：`led:<r>,<g>,<b>[,<亮度>]`、`breath:<r>,<g>,<b>,<周期ms>,<最低>,<最高>,<模式>`、`brstop`
   - 手柄：`hpad:<x>,<y>,<z>,<rz>|<hat>|<btn>|<lt>,<rt>`、`hpadpress:<btn>`、`hpadrelease:<btn>`、`hpadhat:<dir>`、`hpadreset`
   - 遥控器：`hremote:<usage>`（点按）、`hremote:<usage>,h`（按住）、`hremote:<usage>,r`（连发帧）、`hremote-release:<usage>`、`hremote:releaseall`、`hremote:list`
   - 杂项：`ping`、`breath?`、`name?`、`name:<新名字>`、`cfg?`、`cfg:<json>`、`mtu?`
   - 回执是短文本行，如 `ok:...`、`err:...`、`cfg:{...}`、`hremote:list:...`。
4. Report ID 3/4 只在 USB 模式存在。蓝牙 HID 模式下 `hpad*`、`hremote*` 指令一律被拒，返回 `err:mode` 一类回执。

鼠标移动不是收到一包就直接发一包：`mmove` 只累加位移，固件按 1ms 节拍、自适应步长消化，慢速微调保持精度，快速滑动也能平滑追上。

#### 蓝牙 HID（五个实体按键）

板子广播名为 `ESP 键盘` 的 BLE HID 键鼠复合设备（可在代码里改 `DEVICE_NAME`）。`OK` 键循环切三页：

| 页面 | 灯色 | 上 | 下 | 左 | 右 |
| --- | --- | --- | --- | --- | --- |
| 0 — 默认 | 蓝 | ↑ | ↓ | 空格 → Win+D（显示桌面） | Alt+F4 |
| 1 — 媒体 | 紫 | 音量 + | 音量 − | ← | → |
| 2 — 抖音 | 红 | Win+R → 打开 `https://www.douyin.com` | 切输入法 | Alt+Tab | Alt+F4 |

这个模式不开 NUS，也不启动 USB HID，安卓 App 此时发不了指令。

### 烧录固件

1. 装 Arduino IDE 或 `arduino-cli`，安装 **esp32** 核心（仓库里这份构建用的是 esp32-arduino 3.3.12）。
2. 打开 [`1/1.ino`](1/1.ino)。除 ESP32 Arduino 核心外不需要第三方库（BLE、USB HID、Preferences 都是核心自带的）。
3. 选 ESP32S3 开发板，按文件头注释把 **USB Mode 设为 USB-OTG (TinyUSB)**。板载灯按 GPIO48 配置，板子不同要自己改 `LED_PIN`。
4. USB 编译上传。重新上电时不按键进 USB HID 模式；按住任意键再上电进蓝牙 HID 模式。

`1/build`、`1/build_new` 是本地编译产物，不进仓库。

## `moyu/`：最早的蓝牙键鼠遥控器

`moyu`（全称「ESP32 课间摸鱼遥控器（BLE 键鼠一体）」）比 ESP32-S3 这套更早。它是跑在**经典 ESP32**（Arduino 板型 `ESP32 Dev Module`）上的独立 Arduino 工程，用五个按键模拟蓝牙 HID 键盘 + 鼠标。它不用 USB HID、不用 NUS，也不连安卓 App，和 `1/1.ino` 不是一起烧的；把它收进仓库，是因为 S3 固件的蓝牙 HID 模式就是从它演化来的。

和 `1/` 的关系：

- `moyu/BLEHidCombo.h` 是键鼠复合 HID 报告描述符，`1/1.ino` 注释写明蓝牙报表映射是「moyu BLEHidCombo.h 原样」。
- `moyu/MoyuButtons.h` 的按键扫描、消抖、按住时长测量是 `1/Buttons.h` 的来源（注释标「moyu 同款」）。
- 三页面动作方案和五按键布局被 S3 固件的蓝牙模式沿用（`1/1.ino` 多处标「moyu 同款」）。

这个独立工程原本的行为：

| 按键 | 动作 |
| --- | --- |
| 上 | 鼠标滚轮上滚 ×3 |
| 下 | 鼠标滚轮下滚 ×3 |
| 左 | `空格`（暂停视频）→ 等 W → `Win+D`（回桌面）；`W = 按住时长 ÷ 10` ms，Win 按住 = `W − 50` ms，下限 30 ms |
| 右 | Alt+F4 |
| OK | 预留模式切换 —— 状态机已就位，目前只往串口打印 |

- **接线**（经典 ESP32，内部上拉 `INPUT_PULLUP`，按键另一端接 GND）：上 GPIO32、下 GPIO33、左 GPIO25、右 GPIO26、OK GPIO27。
- **蓝牙**：广播名 `bear big cow 13`，厂商 `bear`。在 Windows 蓝牙设置里配对一次（之前配过旧设备先删掉再配），之后上电自动回连。
- **烧录**：Arduino IDE 选 `ESP32 Dev Module`，或在 `moyu/` 目录里用 `arduino-cli`，不依赖第三方库。可调宏和原始说明见 [moyu/README.md](moyu/README.md)。


## 安卓配套 App

原生 WebView 壳（包名 `com.dsh.blekeyboard.h5`，minSdk 26）套 Vite + Vue 3 + TypeScript 界面。安卓 WebView 不支持 Web Bluetooth，所以 BLE 全走 Java 的 `BleClient`，通过 `EspBridge` JS 桥通信。

### 六个页面

| 页面 | 功能 |
| --- | --- |
| **键盘** | 完整 HID 键位表、组合键快捷条（`Ctrl+C/V/X/Z/A/S`、`Alt+Tab`、`Alt+F4`、`Win+D`、`Win+R`）、快捷文本收藏、三态修饰键（一次性 / 常驻）、连发武装、打字发送面板、全松开 |
| **鼠标** | 玻璃触摸板：单击 = 左键、双击 = 双击、长按 0.4 秒拖动 = 按住左键移动、双指滑动 = 滚轮；左/右/中键按钮、滚轮上下、全松开、灵敏度 1×–20× |
| **手柄** | 面键 A/B/X/Y、肩键 LB/RB、摇杆按下 LS/RS、Back/Start/Guide、左摇杆、右摇杆滑条、LT/RT 扳机（点一下到底或拖动模拟量）、八向十字键、灵敏度与死区调节 |
| **遥控** | 40 多条 HID Consumer Page 按键，分八组；亮度、频道、音量提供线性滑条；点按、长按、自动连发；原始 `usage` 探针（`0x0001`–`0x03FF`）；最多同时按 3 个键 |
| **灯光** | 八种颜色预设（绿、蓝、红、紫、橙、青、白、灭）、七档亮度 3–255、呼吸灯（平滑 / 线性 / 心跳，周期 1–8 秒，最低/最高亮度可调） |
| **设置** | 中文处理方式（跳过 / Alt 码 / Ctrl+Shift+U / 拼音）；语言 中文 / English；外观 跟随系统 / 浅色 / 深色；按键震动；连发间隔；蓝牙名称（1–20 字节 UTF-8）；MTU 模式与测速；发送模式与节奏；Windows `EnableHexNumpad` 一键流程；可上拉的控制台日志 |

### 架构说明

- `MainActivity` 用 `WebViewAssetLoader` 从 `https://appassets.androidplatform.net/assets/www/index.html` 加载前端产物，注入 `EspBridge`（`state()`、`call(action, payload)`、`log(...)`），把原生事件（`ble.state`、`scan.result`、`log`、`theme`、`insets` 等）转到 `window.__espEmit`。
- `BleClient` 负责 NUS 服务的 GATT 连接（RX/TX 特征）、带看门狗的写队列、MTU 探测（系统默认 / 二分 / 固定 / 手动）、只针对上次设备的 1s / 2s / 4s 退避自动重连、约 80Hz 的鼠标移动快速通道、基于 pinyin4j 的中文打字引擎，以及与固件的配置交换。
- `web/src/state/store.ts` 把 BLE 状态做成响应式数据。`web/src/lib/bridge.ts` 在普通浏览器里自动降级：主题和偏好可以预览，蓝牙动作如实拒绝，不伪造“已连接”。
- `web/src/lib/i18n.ts` 实现中英文切换。中文原文作 key，`t()` 查英文表；Java 侧回传的状态、日志、Toast 由 `trNative()` 按模式表翻译。语言选择存在 `app_lang` 偏好里，重启后保留。
- 连接后 App 发 `cfg?`，把固件和手机两侧的 MTU、分片大小、发送模式、键间隔、换行停顿逐项比对；不一致就弹配置同步面板，可以逐项选保留哪边，也可以整侧覆盖。
- 固件配置存 NVS，并用 `cfg:{...}` 回包上报；App 偏好由 `Prefs.java` 存进安卓 `SharedPreferences`。

### 构建前端

需要 Node.js 和 pnpm。在 `android-app-h5/web` 目录下：

```bash
pnpm install
pnpm dev       # 浏览器预览 http://127.0.0.1:5178
pnpm build     # vue-tsc --noEmit && vite build -> ../app/src/main/assets/www
```

Vite 的输出目录固定是 `../app/src/main/assets/www`，这是生成物，已在 `.gitignore` 里排除。浏览器预览时界面会带 `PREVIEW` 标记，蓝牙动作不可用。

### 构建安卓 APK

需要 JDK 17、Android SDK（platform 34 及对应 build-tools）。工程使用 AGP 8.5.2 / Gradle 8.7 / compileSdk 34 / minSdk 26。

1. 先按上面构建前端，确保 `app/src/main/assets/www` 存在。
2. 在 `android-app-h5/` 下新建 `local.properties`，写你本机的 SDK 路径，比如 Windows：`sdk.dir=C\:\\Android\\Sdk`，或者 Linux/macOS：`sdk.dir=/path/to/Android/Sdk`。
3. 构建调试包：

```bash
cd android-app-h5
./gradlew :app:assembleDebug        # Windows 用 gradlew.bat :app:assembleDebug
```

产物在 `android-app-h5/app/build/outputs/apk/debug/app-debug.apk`。如果 Gradle 缓存不全或直连 Maven Central 不通，用 `--init-script` 挂自己的镜像即可；工程本身只声明了标准的 `google()` 和 `mavenCentral()`。

## 现状与限制

- 这是个人在持续折腾的软硬件项目，还没有正式测试套件和发布流程。
- App 要控制硬件，需要一台支持 BLE 的安卓真机加上刷好固件的 ESP32-S3。浏览器里只能看界面。
- 固件注释和 App 原开发说明是中文；App 界面本身已经是中英双语。
- 原始 HID `usage` 和指令语法是这套固件专用；遇到不认识的固件版本，回执会显示在 App 控制台里。
- 目前还没挂开源许可证，公开分发前请自己补一份 LICENSE。

## 致谢

- 蓝牙 HID 模式源自仓库里附带的 [moyu](moyu/) 工程：键鼠报告描述符、按键扫描和三页面动作都被 `1/1.ino` 沿用。
- 用到的开源组件：ESP32 Arduino 核心、Vue 3、Vite、pinyin4j。
