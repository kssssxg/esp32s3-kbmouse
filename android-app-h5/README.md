# ESP 键盘 H5 · 项目说明

> 由最早的原生 Java UI 版（历史版本，未随本仓库发布）重做为「WebView 壳 + 响应式 H5」。
> **原项目保持不动**，本项目完全独立。
>
> 记录时间：2026-11-07 · 当前阶段：**P1 蓝牙已接入（原版 BLE 代码整段移植），待真机验证**

---

## 1. 项目定位与关键决策

| 项目 | 决定 |
| --- | --- |
| 路径 | `android-app-h5`（本仓库内） |
| 包名 | `com.dsh.blekeyboard.h5` |
| 应用名 | ESP 键盘 |
| 承载方式 | **WebView 壳 APK**（Android WebView 不支持 Web Bluetooth，纯网页无法直连 BLE） |
| 前端栈 | Vite + Vue 3 + TypeScript |
| 功能范围 | 严格功能对齐原版，只换皮，外加增强：连发按钮、快捷文本收藏、断线自动重连 |
| 深色模式 | 跟随系统 + 手动切换（system / light / dark） |
| 长按行为 | **长按 = 按住不放（hold）**；连发用底部工具条独立按钮：按住「连发」+ 按住任意键 = 该键连发，长按语义不被占用 |
| 最低版本 | minSdk 26（Android 8+），与原项目一致 |
| 推进方式 | 空壳 + 视觉框架 → P1 蓝牙（原版代码整段移植）→ 真机验证 → 视觉微调 |

### 已确认的增强项细节

- **自动重连**：只重连「上次连接过的那个设备地址」，不扫描任意含 ESP 的设备（避免误连旁边别人的板子）；仅 App 在前台且非用户主动断开时触发，1s / 2s / 4s 退避，最多 3 次。
- **扫描交互**：列出扫描到的**全部 BLE 设备**（名称 + 地址 + RSSI），名字含 ESP 的高亮置顶，其余按信号强度排序，点击某一台连接；不沿用原版「自动填最早发现的设备名」。
- **连发**：不是开关，是「按住连发按钮 + 按住某个键」的双按时序，松开任一即停。

---

## 2. 目录结构

```
android-app-h5/
├─ build.gradle / settings.gradle / gradle.properties / local.properties
├─ gradlew(.bat) + gradle/wrapper/          # AGP 8.5.2，Gradle 8.x
├─ app/
│  ├─ build.gradle                          # compileSdk 34 / minSdk 26 / JDK 17
│  └─ src/main/
│     ├─ AndroidManifest.xml                # BLE 权限、全屏 Activity
│     ├─ java/com/dsh/blekeyboard/h5/
│     │  ├─ MainActivity.java               # 壳：WebView + Insets + 主题 + JS Bridge
│     │  ├─ BleClient.java                  # 原版 BLE/协议/中文/鼠标逻辑整段移植
│     │  └─ Prefs.java                      # SharedPreferences 封装 + 深浅色判定
│     ├─ res/                               # 图标、主题、启动底色
│     └─ assets/www/                        # ← Vite 构建产物（自动生成，勿手改）
├─ web/                                     # 前端工程
│  ├─ index.html / vite.config.ts / tsconfig.json / package.json
│  └─ src/
│     ├─ main.ts                            # 挂载 + 原生事件桥 + 系统栏钩子
│     ├─ App.vue                            # 外壳：状态胶囊 + 页面切换 + Dock + 控制台 + Toast
│     ├─ components/  StatusRail / Dock / Keycap / Sheet
│     ├─ pages/       KeyboardPage / MousePage / LedPage / SettingsPage
│     ├─ lib/         bridge.ts（JS 桥 + 预览降级） / keymap.ts（键位表）
│     ├─ state/       store.ts（全局状态 + 偏好 + 日志 + Toast）
│     └─ styles/      tokens.css（设计令牌/双主题） / base.css
└─ screenshots/                             # 7 张实际渲染截图
```

---

## 3. 已完成（P0）

### 3.1 前端（web/）

- **视觉体系**
  - 设计令牌集中在 `styles/tokens.css`：圆角体系（键帽 12 / 卡片 20 / 抽屉 28 / 药丸全圆）、4 的倍数间距、三档动效时长 + 两条缓动曲线。
  - 语义色直接取自硬件 LED 八色预设（绿/蓝/红/紫/橙/青/白/灭），琥珀为主强调，玫红=一次性锁定/危险，青绿=连接就绪。
  - 浅色/深色两套 token，靠 `data-theme` 切换，`body` 有 260ms 颜色过渡。
- **四个页面**
  - 键盘：组合键 chips → 收藏文本 → 键位区 → 底部工具条（修饰键三态锁定 / 连发 / 打字 / 全松开）。
  - 鼠标：玻璃触摸板，保留原版手势语义（单击=左键、双击=左键双击、长按拖动=按住左键移动、双指滚动=滚轮），加了按下内凹与涟漪反馈。
  - 灯光：以当前灯色为主光源的「发光板」，实时渲染颜色 + 亮度 + 呼吸相位，下方是调参控件。
  - 设置：打字引擎（固件整段 / 自定义逐字 + 键间隔/换行停）、中文处理方式、外观、交互、Windows 高级（写注册表，二次确认）。
- **状态胶囊展开即设备列表**：扫描中显示骨架屏，扫到后列出设备（ESP 绿框置顶 + 四格信号条），点一台即连；未连接但有历史设备时显示「重连」。
- **交互件**：Dock 选中块滑动跟随、Sheet 底部抽屉、状态胶囊（LED 呼吸点=连接态）、可上拉控制台日志、Toast。
- **响应式**：手机竖屏单列；横屏 / ≥720px 键位与控制区并排；≥900px 变「左导轨 + 主区」控制台布局。
- `prefers-reduced-motion` 时关闭呼吸动画。

### 3.2 原生壳（app/）

- `MainActivity`：
  - `WebViewAssetLoader` 以 `https://appassets.androidplatform.net/assets/www/index.html` 加载本地资源（避免 `file://` 的 CORS / localStorage 问题）。
  - `web.addJavascriptInterface(new Bridge(), "EspBridge")`，支持 `state()` / `call(action, payload)` / `log(msg)`。
  - 系统栏透明 + Insets 下发给 H5（`--inset-top` / `--inset-bottom`）。
  - 返回键先问 H5（`window.__espBack()`），H5 不接管才 `finish()`。
  - 权限申请（Android 12+ 用 BLUETOOTH_SCAN/CONNECT，以下用定位）、震动、主题同步。
  - 关闭 WebView 的算法反色（`setAlgorithmicDarkeningAllowed(false)`），防止手调配色被二次处理。
  - `setTextZoom(100)`，字号完全由 H5 自己控制，避免系统字号撕裂布局。
- `Prefs`：`theme_mode` = system / light / dark，`effectiveDark()` 决定实际生效深浅色。
- `BleClient`（P1 已完成）：原 `MainActivity.java` 的非 UI 部分**整段移植**——UUID、`Cmd` 队列、两档间隔 + 1200ms 看门狗、全部协议指令、`asciiMap` 键码表、鼠标 12ms 节流、中文四模式、pinyin4j。只把三个 UI 出口换成事件：

  | 原版 | 现在 |
  | --- | --- |
  | `setStatus(s)` | `emit("status", {"text": s})` |
  | `logLine(s)` | `emit("log", {"text": s})` |
  | `toast(s)` | `emit("toast", {"text": s})` |

  因此键盘 / 鼠标 / LED / 呼吸 / 中文 / 注册表行为与原版完全一致，提示文案也一致。

### 3.2.1 桥接接口（P1）

| action | 入参 | 说明 |
| --- | --- | --- |
| `scan.start` / `scan.stop` | – | 结果走 `scan.result` / `scan.done` 事件；无权限时自动申请并在授予后续扫 |
| `connect` | `{address, name}` | 按地址连（原版按名字查地址表，改名就找不到） |
| `disconnect` | – | 标记用户主动，禁用自动重连 |
| `send` | `{cmd}` | 通用协议指令；`type:` 前缀与 `autoHexNumpad` 由原生拦截 |
| `text.send` | `{text}` | 走原生 `sendText`（拆字 / 中文四模式 / 拼音） |
| `engine.config` | `{typeMode, charGap, nlPause, cnMode}` | 打字引擎参数写入 Prefs |
| `ble.state` / `ble.devices` | – | 拉全量连接态 / 已扫到的设备列表 |

原生 → H5 事件：`ble.state` / `ble.reconnect` / `scan.result` / `scan.done` / `status` / `log` / `firmware` / `toast` / `perm` / `theme` / `insets`

### 3.3 验证状态

| 检查 | 结果 |
| --- | --- |
| `npx vue-tsc --noEmit` | ✅ 0 错误 |
| `npx vite build` | ✅ 产物写入 `app/src/main/assets/www`（app.js / app.css / assets） |
| `./gradlew :app:assembleDebug --offline` | ✅ 产出 `app/build/outputs/apk/debug/app-debug.apk`（2.4 MB，含 assets/www） |
| 截图 | ✅ `screenshots/` 下 7 张（深色键盘、浅色键盘、鼠标、灯光、设置、平板浅色、小屏深色） |
| 桥接对齐 | ✅ H5 发出的 12 个 action 原生全部有对应 case |
| 蓝牙功能 | ⚠ 代码已移植完、编译通过，**尚未真机验证**（本机没有 ESP32） |

---

## 4. 待办

### P1 — 蓝牙打通 ✅ 已完成（待真机验证）

最早的原生 Java UI 版（1658 行）里的 BLE 逻辑已整体搬进 `BleClient.java`（约 1050 行）：

1. ✅ **GATT 骨架**：NUS 服务、RX/TX、CCCD；`requestMtu(247)` → `discoverServices` → 订阅通知 → 就绪。
2. ✅ **发送队列**：`onWrite` 回调 + 1200ms 看门狗；tap/combo 40ms、普通 15ms、逐条 `pauseAfterMs`。
3. ✅ **协议指令集**：`tap` / `combo` / `hold` / `press` / `releaseall` / `type` / `led` / `breath` / `brstop` / `mmove` / `mwheel` / `mclick` / `mpress` / `mrelease` / `autoHexNumpad`。
4. ✅ **鼠标节流**：`mmove` 走 `sendMouseMove` 合并，12ms、±127 限幅、余量顺延（~80Hz）。
5. ✅ **中文处理**四种模式（含全角标点半角化）。
6. ✅ **扫描 → 设备列表**：`scan.result` 推全部设备（含 RSSI），H5 侧 ESP 置顶高亮 + RSSI 排序，点哪台连哪台。
7. ✅ **自动重连**：记住 `last_addr`，仅前台、非主动断开时 1s/2s/4s 退避最多 3 次。

### P2 — 真机自测（需要你插 ESP32）

按顺序点一遍，任何一步失败把 `控制台` 日志贴给我（固件回传也会打在控制台）：

1. 首次进入 → 授予蓝牙权限 → 点「扫描」
2. 列表里找到 ESP 设备（应高亮绿框 + ESP 角标）→ 点它
3. 状态胶囊变绿 `/ 已连接 ESP 键盘，可以用了`
4. 单键 `A` / `Ctrl+C` / 长按按住 / 「全松开」
5. 「打字」→ 固件整段模式打一段 ASCII
6. 设置里切「自定义逐字」→ 再打一段，听打字节奏
7. 中文模式切 Alt 码（Windows）→ 打一个汉字
8. 鼠标页：单指滑动 / 单击 / 双击 / 长按拖动 / 双指滚轮
9. 灯光页：八个色块 + 亮度 ± → 呼吸灯开关
10. 关掉 ESP32 电源 → 看是否按 1s/2s/4s 自动重连 3 次后停
11. 手动「断开」→ 确认不会自动重连

### P3 — 视觉微调（等你给 8 条）

视觉框架已按「圆角简洁现代 + 深色 + 流畅动画」落地，等你口述具体修改点后逐条改。

---

## 5. 注意事项（踩过的坑 / 必须遵守）

### 5.1 承载与资源

- **Web Bluetooth 在 Android WebView 里不可用**，BLE 必须走原生 `BluetoothGatt` + JS 桥，不要试图用前端 API。
- 资源用 `WebViewAssetLoader`（`https://appassets.androidplatform.net`）而不是 `file://`；`vite.config.ts` 里 `base: './'` 是相对路径，两边都能用。
- 构建产物文件名被 `rollupOptions.output` 固定成 `app.js` / `app.css`，改动时注意别破坏 `assetFileNames` 判断。
- `assets/www` 是生成目录，`emptyOutDir: true`，**不要手改**，改 `web/src` 后重新 build。

### 5.2 主题与显示

- 必须关掉 WebView 算法反色（`setAlgorithmicDarkeningAllowed(ws, false)`），否则深色下颜色会被二次处理，出现反色/发灰。
- `setTextZoom(100)` 必须保留；否则系统字号放大时键帽会被撑破。
- 深色背景要同时设三处：`themes.xml` 的 `windowBackground`、`MainActivity` 里根 View 背景、H5 的 `--bg`，否则冷启动会闪白。
- 主题改动要走 `theme.set` → `Prefs` → `syncTheme()` 链路，系统栏图标颜色（`setAppearanceLightStatusBars`）和 H5 的 `data-theme` 必须同源。

### 5.3 桥接约定

- H5 → 原生：`EspBridge.call(action, jsonString)`，返回 JSON 字符串，**永远返回对象**，不要抛异常。
- 原生 → H5：统一 `window.__espEmit(type, payload)`；另外三个保留钩子 `__espTheme` / `__espInsets` / `__espBack`。
- 浏览器预览（无 `EspBridge`）时 `bridge.ts` 自动降级：主题和触感可以假装成功，**蓝牙动作一律如实拒绝**，界面上不得出现「已连接」。
- 任何新增 action 都要在 `MainActivity.Bridge.call()` 的 switch 里补 case，并在 `bridge.ts` 的预览分支里考虑降级行为。

### 5.4 协议对齐

- HID 键码与固件 `1/1.ino` 一致：`a=4..z=29`、`1=30..0=39`、回车 40、Esc 41、退格 42、Tab 43、空格 44；修饰位 Ctrl=1 / Shift=2 / Alt=4 / Win=8。
- 指令文本要**逐字**对齐固件解析器（冒号、逗号、竖线、大小写），否则固件侧静默忽略。
- `tap` / `combo` 之间必须留 ≥40ms（要大于固件的 `TAP_HOLD_MS`），否则按键会被吞。

### 5.5 构建环境

- JDK 17（当前 `openjdk 17.0.19`），AGP 8.5.2，compileSdk 34，minSdk 26。
- Android SDK 路径写在本机 `local.properties`（该文件不提交）。
- 离线构建用 `./gradlew :app:assembleDebug --offline`；改依赖后需要去掉 `--offline`。
- 前端 dev server 固定 `127.0.0.1:5178`，preview `4178`。

### 5.6 常用命令

```bash
# 前端（web/ 目录）
cd web
pnpm dev                 # 开发预览 http://127.0.0.1:5178
npx vue-tsc --noEmit     # 类型检查
npx vite build           # 构建进 app/src/main/assets/www

# Android（项目根目录）
./gradlew :app:assembleDebug --offline
# 产物：app/build/outputs/apk/debug/app-debug.apk

# 截图（系统 Edge 无头）
# 截图：用浏览器打开 preview 地址自行截取即可
```

---

## 6. 参考资料

- 最早的原生 Java UI 版：历史参考，未随本仓库发布
- 原版 BLE / 协议实现集中在这一个文件里：`android-app/app/src/main/java/com/dsh/blekeyboard/MainActivity.java`
- 固件侧协议解析：原项目注释指向 `1/1.ino`
