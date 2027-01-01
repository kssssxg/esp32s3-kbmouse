# ESP32-S3 Keyboard & Mouse

**English** | [简体中文](README.zh.md)

An ESP32-S3 dual-mode HID keyboard and mouse firmware, paired with an Android control app built as a native WebView shell around a Vue 3 interface. Over one USB cable the board presents itself to a computer as a composite HID device (keyboard, mouse, gamepad and media remote), while a phone talks to it over Bluetooth LE. Hold a button at power-on and the same board becomes a pure Bluetooth HID device driven by five physical keys.

> Hobby hardware project. Pin assignments, BLE behavior and the app protocol are tailored to this board and firmware pair; read the notes below before flashing your own hardware.

## Screenshots

| Keyboard | Mouse |
| --- | --- |
| ![Keyboard page, dark theme](android-app-h5/screenshots/01-keyboard-dark.png) | ![Mouse page, dark theme](android-app-h5/screenshots/03-mouse-dark.png) |
| LED | Settings |
| ![LED page, dark theme](android-app-h5/screenshots/04-led-dark.png) | ![Settings page, dark theme](android-app-h5/screenshots/05-settings-dark.png) |

More captures live in [`android-app-h5/screenshots`](android-app-h5/screenshots).

## Highlights

- **USB composite HID**: Report ID 1 keyboard, 2 mouse, 3 gamepad, 4 consumer remote — all on one USB HID interface.
- **Phone control over BLE**: the board exposes a Nordic UART Service (NUS); the Android app sends text commands such as `tap:4,0`, `mmove:3,-2` or `hremote:0x00B0`.
- **Bluetooth HID fallback**: five physical buttons, three function pages, works without the phone or USB.
- **Gamepad and remote**: 8-way hat, analog sticks, triggers and digital buttons; 40+ Consumer Page remote keys including linear volume/brightness/channel controls.
- **Text input engine**: firmware built-in pacing, app-paced per-key typing, or firmware-paced packet slicing with configurable key gap and newline pause. Chinese text can be sent via Windows Alt codes, Linux `Ctrl+Shift+U`, or toneless pinyin.
- **Companion app**: keyboard, mouse touchpad, gamepad, remote, LED and settings pages; dark/light theme; **Chinese / English UI switch**; BLE scanning, reconnect and MTU tuning; device/phone configuration conflict resolution.
- **Persistent settings**: device name, MTU, send mode and timing are stored in ESP32 NVS; app preferences and language are stored in Android SharedPreferences.
- **Bundled predecessor**: the original [moyu](moyu/) ESP32 BLE keyboard/mouse remote lives in this repo too; its HID report map and button logic are the basis of the S3 firmware's Bluetooth HID mode.

## Repository layout

```
esp32s3-kbmouse/
├─ README.md                 English README (GitHub default)
├─ README.zh.md              Chinese README
├─ moyu/                     original classic-ESP32 BLE keyboard & mouse remote — reference project
│  ├─ moyu.ino               main sketch: BLE HID + button actions
│  ├─ BLEHidCombo.h          keyboard + mouse combo HID report map (reused by 1/)
│  ├─ MoyuButtons.h          button scanning / debounce / hold-time measurement
│  ├─ button_test/           standalone button test sketch
│  └─ README.md              original moyu notes (Chinese)
├─ 1/                        ESP32-S3 firmware — Arduino sketch
│  ├─ 1.ino                  main firmware: modes, HID, NUS protocol, LED, gamepad/remote
│  ├─ Buttons.h              five-button GPIO helpers
│  ├─ ReportMap.h            BLE HID keyboard + mouse report map
│  ├─ ReportMapBody.h        flattened report map bytes for the composite BLE HID device
│  ├─ GamepadReport.h        USB gamepad report descriptor (Report ID 3)
│  ├─ RemoteReport.h         USB consumer remote report descriptor (Report ID 4)
│  └─ USBHIDExtras.h         gamepad / remote HID device implementations
└─ android-app-h5/           Android companion app
   ├─ app/                   native Android shell (Java)
   │  └─ src/main/java/com/dsh/blekeyboard/h5/
   │     ├─ MainActivity.java   WebView, EspBridge JS bridge, permissions, theme
   │     ├─ BleClient.java      GATT client, NUS protocol, queue, MTU probing, typing engine
   │     └─ Prefs.java          SharedPreferences wrapper
   ├─ web/                   frontend source (Vite + Vue 3 + TypeScript)
   │  └─ src/
   │     ├─ pages/           Keyboard, Mouse, Gamepad, Remote, Led, Settings
   │     ├─ components/      StatusRail, Dock, Keycap, Sheet, ConfigConflictSheet
   │     ├─ lib/             bridge.ts, keymap.ts, deviceMap.ts, i18n.ts
   │     └─ state/store.ts   reactive state, BLE events, protocol helpers
   ├─ screenshots/           rendered app screenshots
   ├─ README.md              original development notes (Chinese)
   ├─ build.gradle / settings.gradle / gradlew(.bat)
   └─ app/build.gradle
```

The firmware folder is deliberately named `1` because Arduino requires the sketch folder name to match `1.ino`.

## Hardware

| Item | Connection / note |
| --- | --- |
| MCU | ESP32-S3 with native USB OTG, flashed through the Arduino ESP32 core (built here with core 3.3.12) |
| USB | Native USB port, TinyUSB composite HID; the computer needs no driver or pairing |
| WS2812 status LED | GPIO48 (onboard LED on the G48 board used here) |
| Buttons | `UP` GPIO4, `DOWN` GPIO5, `LEFT` GPIO6, `RIGHT` GPIO7, `OK` GPIO15 |
| Button wiring | `INPUT_PULLUP`, other side to GND; GPIO32–38 are avoided because they are reserved |

## Firmware

### Operating modes

| Mode | How to enter | USB | Bluetooth | Status LED |
| --- | --- | --- | --- | --- |
| **USB HID** (default) | Power on without holding any button | Composite HID: keyboard, mouse, gamepad, remote | NUS server only; phone app sends commands | Green solid |
| **Bluetooth HID** | Hold any button while powering on | Off | BLE HID keyboard + mouse, five-button pages | Blue / purple / red per page; blinking = advertising, solid = connected |

#### USB HID + NUS (phone-controlled)

1. The USB port (OTG) enumerates as a TinyUSB composite HID device: Report ID 1 keyboard, 2 mouse, 3 gamepad, 4 consumer remote.
2. Bluetooth only advertises the Nordic UART Service (NUS). The Android app scans, connects, subscribes to notifications and sends text commands.
3. Supported command families (dispatched in `1/1.ino`):
   - Keyboard: `tap:<hid>,<mods>`, `combo:<key>|<mods>`, `hold:<hid>,<mods>`, `press:<hid>,<mods>`, `releaseall`
   - Typing: `type:<ascii>` and the binary text packet channel used by the app; `autoHexNumpad` drives the Windows registry flow
   - Mouse: `mmove:<dx>,<dy>`, `mwheel:<delta>`, `mclick:<btn>`, `mpress:<btn>`, `mrelease:<btn>`
   - LED: `led:<r>,<g>,<b>[,<brightness>]`, `breath:<r>,<g>,<b>,<period_ms>,<min>,<max>,<mode>`, `brstop`
   - Gamepad: `hpad:<x>,<y>,<z>,<rz>|<hat>|<btn>|<lt>,<rt>`, `hpadpress:<btn>`, `hpadrelease:<btn>`, `hpadhat:<dir>`, `hpadreset`
   - Remote: `hremote:<usage>` (tap), `hremote:<usage>,h` (hold), `hremote:<usage>,r` (repeat frame), `hremote-release:<usage>`, `hremote:releaseall`, `hremote:list`
   - Housekeeping: `ping`, `breath?`, `name?`, `name:<new name>`, `cfg?`, `cfg:<json>`, `mtu?`
   - Replies are short text lines such as `ok:...`, `err:...`, `cfg:{...}` or `hremote:list:...`.
4. Report ID 3/4 devices exist only in USB mode. In Bluetooth HID mode commands beginning with `hpad` or `hremote` are rejected.

Mouse movement is not sent packet-by-packet directly to USB: `mmove` accumulates the delta and the firmware drains it on a 1 ms tick with adaptive step size, so slow movement stays precise and fast swipes catch up smoothly.

#### Bluetooth HID (five physical buttons)

The board advertises a BLE HID keyboard + mouse combo named `ESP 键盘` (configurable in code via `DEVICE_NAME`). `OK` cycles through three pages:

| Page | LED | Up | Down | Left | Right |
| --- | --- | --- | --- | --- | --- |
| 0 — Default | Blue | ↑ | ↓ | Space → Win+D (show desktop) | Alt+F4 |
| 1 — Media | Purple | Volume + | Volume − | ← | → |
| 2 — Douyin | Red | Win+R → open `https://www.douyin.com` | Switch input method | Alt+Tab | Alt+F4 |

In this mode NUS is off and USB HID is not started, so the Android app cannot send commands.

### Flashing the firmware

1. Install the Arduino IDE or `arduino-cli` with the **esp32** core (esp32-arduino 3.3.12 was used for the checked build).
2. Open [`1/1.ino`](1/1.ino). No third-party libraries are required beyond the ESP32 Arduino core (BLE, USB HID and Preferences are bundled).
3. Select an ESP32S3 board and set **USB Mode → USB-OTG (TinyUSB)** as required by the header comment. The G48 LED pin assumes GPIO48.
4. Compile and upload over USB. Power-cycle without touching buttons for USB HID mode, or hold a button while powering on for Bluetooth HID mode.

Build directories (`1/build`, `1/build_new`) are local artifacts and are not committed.

## `moyu/`: the original BLE keyboard & mouse remote

`moyu` (Chinese title: 课间摸鱼遥控器, roughly "between-class slacking remote") predates the ESP32-S3 board. It is a standalone Arduino sketch for the **classic ESP32** (`ESP32 Dev Module`) that turns five buttons into a Bluetooth HID keyboard + mouse combo. It does not use USB HID, NUS or the Android app, and it is not flashed together with `1/1.ino`; it is kept here because the S3 firmware's Bluetooth HID mode is derived from it.

How it relates to `1/`:

- `moyu/BLEHidCombo.h` is the keyboard + mouse HID report map; `1/1.ino` states that its BLE report map is taken from it verbatim.
- `moyu/MoyuButtons.h` is the scan / debounce / hold-duration source for `1/Buttons.h`.
- The three-page action scheme and five-button layout are inherited by the S3 firmware's Bluetooth mode (`1/1.ino` marks them "moyu 同款" — same as moyu).

What the standalone sketch does:

| Button | Action |
| --- | --- |
| Up | Mouse wheel up ×3 |
| Down | Mouse wheel down ×3 |
| Left | Space (pause video) → wait W → Win+D (show desktop); `W = hold duration ÷ 10` ms, Win hold = `W − 50` ms with a 30 ms floor |
| Right | Alt+F4 |
| OK | Reserved page switch — the state machine is in place, currently only prints to serial |

- **Wiring** (classic ESP32, `INPUT_PULLUP`, other side to GND): Up GPIO32, Down GPIO33, Left GPIO25, Right GPIO26, OK GPIO27.
- **Bluetooth**: advertises as `bear big cow 13`, manufacturer `bear`. Pair once in Windows Bluetooth settings (remove any old pairing first); after that it reconnects automatically on power-up.
- **Build**: Arduino IDE board `ESP32 Dev Module`, or `arduino-cli` from inside `moyu/` (no third-party libraries). Tunable macros and the original notes are in [moyu/README.md](moyu/README.md) (Chinese).


## Android companion app

The app is a native Android WebView shell (`com.dsh.blekeyboard.h5`, minSdk 26) with a Vite + Vue 3 + TypeScript interface. Android WebView does not support Web Bluetooth, so all BLE traffic goes through the Java `BleClient` via the `EspBridge` JavaScript bridge.

### Pages

| Page | What it does |
| --- | --- |
| **Keyboard** | Full HID key map, shortcut chips (`Ctrl+C/V/X/Z/A/S`, `Alt+Tab`, `Alt+F4`, `Win+D`, `Win+R`), quick text favorites, tri-state modifiers (one-shot / sticky), repeat-arm button, type-to-send panel, release all |
| **Mouse** | Glass touchpad: tap = left click, double-tap = double click, long-press 0.4 s and drag = hold left button and move, two-finger swipe = wheel; left/right/middle click buttons, wheel buttons, release all, sensitivity 1×–20× |
| **Gamepad** | Face buttons A/B/X/Y, shoulders LB/RB, stick clicks LS/RS, Back/Start/Guide, analog left stick, right-stick sliders, LT/RT triggers (tap for full press or drag for analog), 8-way D-pad, sensitivity and dead zone tuning |
| **Remote** | 40+ HID Consumer Page keys in eight groups; linear sliders for brightness, channel and volume; tap, hold and auto-repeat; raw `usage` probe (`0x0001`–`0x03FF`); up to 3 keys held at once |
| **LED** | Eight color presets (green, blue, red, purple, orange, cyan, white, off), seven brightness steps 3–255, breathing light with Smooth / Linear / Heartbeat modes and 1–8 s periods, min/max brightness |
| **Settings** | Chinese input mode (Skip, Alt code, Ctrl+Shift+U, Pinyin); language 中文 / English; appearance System / Light / Dark; haptics; repeat interval; Bluetooth name (1–20 UTF-8 bytes); MTU mode and probe; send mode and pacing; Windows `EnableHexNumpad` helper; on-screen console |

### Architecture notes

- `MainActivity` loads the built UI from `https://appassets.androidplatform.net/assets/www/index.html` using `WebViewAssetLoader`, injects `EspBridge` (`state()`, `call(action, payload)`, `log(...)`) and forwards native events (`ble.state`, `scan.result`, `log`, `theme`, `insets`, …) to `window.__espEmit`.
- `BleClient` owns the GATT connection to the NUS service (RX/TX characteristics), a write queue with watchdog, MTU probing (system default / binary search / fixed / manual), auto-reconnect with 1 s / 2 s / 4 s backoff for the last device only, a mouse-move fast path throttled to roughly 80 Hz, a typing engine with Chinese conversion via pinyin4j, and configuration exchange with the firmware.
- `web/src/state/store.ts` mirrors BLE state reactively. `web/src/lib/bridge.ts` degrades gracefully in a normal browser: theme and preferences can be previewed, BLE actions are refused instead of faking a connection.
- `web/src/lib/i18n.ts` implements the Chinese/English switch. Chinese source strings are the keys; `t()` looks up English, and `trNative()` translates status/log/toast text emitted by the Java side. The selected language is persisted under the `app_lang` preference.
- On connect the app sends `cfg?`; firmware and phone settings are compared field by field. If MTU, fragment size, send mode, key gap or newline pause differ, a configuration conflict sheet lets the user pick per item or choose one side for all.
- The firmware stores its configuration in NVS and reports it back in the `cfg:{...}` reply. The app keeps its preferences in Android `SharedPreferences` through `Prefs.java`.

### Build the web UI

Requirements: Node.js and pnpm. From `android-app-h5/web`:

```bash
pnpm install
pnpm dev       # browser preview at http://127.0.0.1:5178
pnpm build     # vue-tsc --noEmit && vite build -> ../app/src/main/assets/www
```

The Vite output directory is `../app/src/main/assets/www`; it is generated and deliberately ignored by git. In browser preview the UI loads with a `PREVIEW` tag and Bluetooth actions are disabled.

### Build the Android APK

Requirements: JDK 17, Android SDK with platform 34 and matching build-tools. AGP 8.5.2 / Gradle 8.7 / compileSdk 34 / minSdk 26.

1. Build the web UI first (above), or make sure `app/src/main/assets/www` exists.
2. Create `android-app-h5/local.properties` with your SDK path, for example `sdk.dir=C\:\\Android\\Sdk` (on Windows) or `sdk.dir=/path/to/Android/Sdk`.
3. Build the debug APK:

```bash
cd android-app-h5
./gradlew :app:assembleDebug        # Windows: gradlew.bat :app:assembleDebug
```

Output: `android-app-h5/app/build/outputs/apk/debug/app-debug.apk`. If your Gradle cache is incomplete or Maven Central is unreachable, use your usual mirror via `--init-script`; the project itself declares standard `google()` and `mavenCentral()` repositories.

## Status and limitations

- This is a personal hardware/firmware/app project under ongoing development; no formal test suite or release process exists yet.
- The app needs an actual Android phone with BLE and the flashed ESP32-S3 to control hardware. The browser preview is UI-only.
- Firmware comments and the app's detailed development notes are in Chinese. The app UI itself is fully bilingual.
- Raw HID `usage` and command syntax are specific to this firmware; notifications from unknown firmware versions are reported in the app console.
- No open-source license has been attached yet; add one before redistributing.

## Credits

- The Bluetooth HID mode is derived from the bundled [moyu](moyu/) project: its keyboard + mouse report map, button scanning and three-page actions are reused in `1/1.ino`.
- Built with the ESP32 Arduino core, Vue 3, Vite and pinyin4j.
