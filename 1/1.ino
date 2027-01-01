/*
 * ============================================================
 *  ESP32-S3 双模式键盘 —— USB HID (App 控制) / 蓝牙 HID (五按键)
 * ============================================================
 *
 *  开机时按住任意按键 → 蓝牙 HID 模式；没按 → USB HID 模式（默认）
 *
 *  【USB HID 模式】（原 1.ino 功能原样保留）
 *   1. USB 口 (OTG) 以 TinyUSB 复合 HID 插入电脑：
 *        Report ID 1 = 键盘   2 = 鼠标   3 = 游戏手柄   4 = 遥控器
 *      （四个设备共用同一个 USB HID 接口，主机看到"一个复合 HID 设备"）
 *   2. 蓝牙只开 Nordic UART 服务 (NUS)，手机 App 发指令控制
 *   3. 指令：tap / combo / hold / press / releaseall / type /
 *            mmove / mwheel / mclick / mpress / mrelease / ping
 *            hpad / hpadpress / hpadrelease / hpadhat / hpadreset
 *            hremote / hremote-release / hremote:releaseall / hremote:list
 *
 *  【蓝牙 HID 模式】（参考 moyu.ino，纯按键控制，电脑蓝牙配对）
 *   1. BLEHIDDevice 键盘+鼠标复合，广播 HID_KEYBOARD，名 "ESP 键盘"
 *   2. 五按键三页面（OK 键循环切换）：
 *      页面0 默认：上=↑ 下=↓ 左=空格→Win+D 右=Alt+F4
 *      页面1 媒体：上=音量+ 下=音量- 左=← 右=→
 *      页面2 抖音：上=Win+R→开抖音网页版 下=切输入法 左=Alt+Tab 右=Alt+F4
 *   3. 只广播 HID，不开 NUS；USB HID 不启动
 *   ⚠️ 手柄/遥控器只在 USB 模式存在，蓝牙模式不广播它们
 *      （蓝牙模式下 hpad* / hremote* 一律回 err:mode）
 *
 *  【G48 WS2812 模式指示】
 *   绿色常亮           = USB HID 模式
 *   蓝色（闪/常亮）    = 蓝牙页面0 默认（闪烁=广播中未连接，连上常亮）
 *   紫色（闪/常亮）    = 蓝牙页面1 媒体
 *   红色（闪/常亮）    = 蓝牙页面2 抖音
 *
 *  【按键】（避开 GPIO 32-38 保留脚，INPUT_PULLUP，另一端接 GND）
 *    上=GPIO4  下=GPIO5  左=GPIO6  右=GPIO7  OK=GPIO15
 *
 *  ⚠️ 编译选项（ESP32S3 板）：USB Mode = "USB-OTG (TinyUSB)"
 * ============================================================
 */

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <BLEHIDDevice.h>

#include "USB.h"
#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"
#include "GamepadReport.h"    // 手柄描述符（Report ID 3）
#include "RemoteReport.h"     // 遥控器描述符（Report ID 4）
#include "USBHIDExtras.h"     // 手柄 / 遥控器设备实现
#include <string.h>
#include <Preferences.h>      // NVS：设备名 / MTU / 发送模式等持久化

#include "Buttons.h"
#include "ReportMapBody.h"    // 手柄/遥控器描述符字节展开（蓝牙 HID 报表映射用）

// ==================== 用户可配置参数 ====================
#define DEVICE_NAME   "ESP 键盘"   // 蓝牙广播名（App 搜索 / 电脑配对都用）
#define CHAR_DELAY_MS 12           // 打字时每个字符之间的间隔
#define TAP_HOLD_MS   12           // 单键/组合键按住时长

// ---- WS2812 灯（G48 板载） ----
#define LED_PIN             48
#define LED_ADV_INTERVAL_MS 500    // 蓝牙广播未连接时闪烁周期

// ---- 蓝牙按键动作参数（moyu 同款） ----
#define ARROW_HOLD_MS     40       // ↑/↓/←/→ 每次按住时长
#define COMBO_HOLD_MS     50       // 组合键按住时长
#define DY_URL            "https://www.douyin.com"
#define DY_TYPE_DELAY     10       // 打字间隔
#define DY_WIN_WAIT       500      // Win+R 后等运行框弹出
// =======================================================

// ---------------- HID 报表描述符（moyu BLEHidCombo.h 原样） ----------------
#define REPORT_ID_KEYBOARD 0x01
#define REPORT_ID_MOUSE    0x02
#ifndef HID_KEYBOARD
#define HID_KEYBOARD 0x03C1
#endif

static const uint8_t HID_REPORT_MAP[] = {
  // ---------- 键盘 ----------
  0x05, 0x01,        // Usage Page (Generic Desktop)
  0x09, 0x06,        // Usage (Keyboard)
  0xA1, 0x01,        // Collection (Application)
  0x85, REPORT_ID_KEYBOARD,  //   Report ID (1)
  0x05, 0x07,        //   Usage Page (Key Codes)
  0x19, 0xE0,        //   Usage Min (224)
  0x29, 0xE7,        //   Usage Max (231)
  0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08,
  0x81, 0x02,        //   Input (Data,Var,Abs) 修饰键
  0x75, 0x08, 0x95, 0x01,
  0x81, 0x01,        //   Input (Const) 保留字节
  0x75, 0x08, 0x95, 0x06,
  0x15, 0x00, 0x25, 0x65,
  0x05, 0x07, 0x19, 0x00, 0x29, 0x65,
  0x81, 0x00,        //   Input (Data,Arr,Abs) 6键无冲
  0xC0,              // End Collection
  // ---------- 鼠标 ----------
  0x05, 0x01,        // Usage Page (Generic Desktop)
  0x09, 0x02,        // Usage (Mouse)
  0xA1, 0x01,        // Collection (Application)
  0x85, REPORT_ID_MOUSE,     //   Report ID (2)
  0x09, 0x01,        //   Usage (Pointer)
  0xA1, 0x00,        //   Collection (Physical)
  0x05, 0x09,        //     Usage Page (Buttons)
  0x19, 0x01, 0x29, 0x03,
  0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x03,
  0x81, 0x02,        //     Input (Data,Var,Abs) 3个按键
  0x95, 0x05,
  0x81, 0x03,        //     Input (Const) 填充5bit
  0x05, 0x01,        //     Usage Page (Generic Desktop)
  0x09, 0x30, 0x09, 0x31,
  0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x02,
  0x81, 0x06,        //     Input (Data,Var,Rel) X/Y
  0x09, 0x38,        //     Usage (Wheel)
  0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01,
  0x81, 0x06,        //     Input (Data,Var,Rel) 滚轮
  0xC0,              //   End Collection
  0xC0,              // End Collection

  // ---------- 游戏手柄（Report ID 3） ----------
  // 逐字节展开自 GamepadReport.h 的 GAMEPAD_REPORT_MAP
  GAMEPAD_REPORT_MAP_BYTES,

  // ---------- 遥控器 Consumer Page（Report ID 4） ----------
  // 逐字节展开自 RemoteReport.h 的 REMOTE_REPORT_MAP
  REMOTE_REPORT_MAP_BYTES
};

// ---------------- 键码 ----------------
#define KC_UP     0x52
#define KC_DOWN   0x51
#define KC_LEFT   0x50
#define KC_RIGHT  0x4F
#define KC_SPACE  0x2C
#define KC_D      0x07
#define KC_F4     0x3D
#define KC_ENTER  0x28
#define KC_R      0x15
#define KC_EQUAL  0x2E
#define KC_MINUS  0x2D
#define KC_TAB    0x2B
#define MOD_NONE    0x00
#define MOD_LCTRL   0x01
#define MOD_LSHIFT  0x02
#define MOD_LALT    0x04
#define MOD_LGUI    0x08

// ---------------- 模式定义 ----------------
enum RunMode : uint8_t {
  MODE_USB = 0,     // USB HID + BLE NUS（App 控制）
  MODE_BT  = 1,     // BLE HID 键鼠（五按键）
};
static RunMode g_mode = MODE_USB;

// 蓝牙三页面（moyu 同款）
enum BtPage : uint8_t {
  BT_PAGE_DEFAULT = 0,   // 蓝色
  BT_PAGE_MEDIA   = 1,   // 紫色
  BT_PAGE_DOUYIN  = 2,   // 红色
};
static BtPage g_btPage = BT_PAGE_DEFAULT;

// ---------------- 全局对象 ----------------
USBHIDKeyboard Keyboard;
USBHIDMouse Mouse;
// 手柄 / 遥控器：必须在 USB.begin() 之前构造，才能按 键盘→鼠标→手柄→遥控
// 的顺序拼进同一个 HID 接口（Report ID 1/2/3/4）。构造函数里已 addDevice。
USBHIDExtGamepad Gamepad;
USBHIDExtRemote  Remote;

BLEServer*         pServer      = nullptr;
BLECharacteristic* pRxChar      = nullptr;   // NUS 接收（App -> ESP32）
BLECharacteristic* pTxChar      = nullptr;   // NUS 发送（ESP32 -> App）
BLEHIDDevice*      pHid         = nullptr;
BLECharacteristic* pKbdReport   = nullptr;
BLECharacteristic* pMouseReport = nullptr;

volatile bool g_btConnected     = false;   // 蓝牙 HID 连接状态
volatile bool g_bleAppConnected = false;   // NUS（App）连接状态
bool oldDeviceConnected = false;

// Nordic UART Service UUID
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// ==================== 持久化配置（NVS） ====================
static void reply(const String& s);   // 前向声明：NVS / 分片代码要用
void usbNusBegin();                    // 前向声明：改名后重建 NUS 服务要调用
static void bleRestartAdvertising();   // 前向声明：loop() 里延后执行改名重启

// 设备名 / MTU / 分片 / 发送模式 / 打字节奏，双端各存一份，连接后校验
static Preferences  g_prefs;
static String       g_devName       = DEVICE_NAME;  // 蓝牙广播名（来自 NVS）
static uint16_t     g_cfgMtu        = 517;          // 协商出的 MTU
static uint16_t     g_cfgFrag       = 0;            // 分片大小（0 = 未测）。MTU 517 时分片可到 509，必须用 16 位
static uint8_t      g_cfgSendMode   = 0;            // 0 固件内置 / 1 App 控速 / 2 固件调速
static uint16_t     g_cfgCharGap    = CHAR_DELAY_MS;// 固件调速：键间隔
static uint16_t     g_cfgNlPause    = 200;          // 固件调速：换行停
static bool         g_cfgLoaded     = false;
/** 改名后等多久重启广播（在 loop 里执行，不占着 BLE 回调栈） */
static uint32_t     g_bootRenameAt  = 0;

static void cfgSave() {
  g_prefs.putString("ble_name", g_devName);
  g_prefs.putUShort("mtu",      g_cfgMtu);
  g_prefs.putUShort("frag",     g_cfgFrag);
  g_prefs.putUChar ("sendmode", g_cfgSendMode);
  g_prefs.putUShort("chargap",  g_cfgCharGap);
  g_prefs.putUShort("nlpause",  g_cfgNlPause);
}

static void cfgLoad() {
  if (g_cfgLoaded) return;
  g_prefs.begin("espkb", false);
  g_devName     = g_prefs.getString("ble_name", DEVICE_NAME);
  if (g_devName.length() == 0) g_devName = DEVICE_NAME;
  g_cfgMtu      = g_prefs.getUShort("mtu",      517);
  g_cfgFrag     = g_prefs.getUShort("frag",     0);
  g_cfgSendMode = g_prefs.getUChar ("sendmode", 0);
  g_cfgCharGap  = g_prefs.getUShort("chargap",  CHAR_DELAY_MS);
  g_cfgNlPause  = g_prefs.getUShort("nlpause",  200);
  g_cfgLoaded = true;
  Serial.printf("[NVS] 设备名=\"%s\" mtu=%u frag=%u mode=%u gap=%u nl=%u\n",
                g_devName.c_str(), g_cfgMtu, g_cfgFrag, g_cfgSendMode,
                g_cfgCharGap, g_cfgNlPause);
  // MTU 大于 517 无意义，小于 23 非法
  if (g_cfgMtu < 23 || g_cfgMtu > 517) g_cfgMtu = 517;
}

static void cfgToJson(String& out) {
  char buf[224];
  snprintf(buf, sizeof(buf),
           "cfg:{\"name\":\"%s\",\"mtu\":%u,\"frag\":%u,\"sendMode\":%u,"
           "\"charGap\":%u,\"nlPause\":%u}",
           g_devName.c_str(), g_cfgMtu, g_cfgFrag, g_cfgSendMode,
           g_cfgCharGap, g_cfgNlPause);
  out = buf;
}

// ==================== 二进制分片协议 ====================
// [Header 1B][Seq 1B][Total 1B][CharGap 1B][NlPause 1B][Payload...]
//   Header 0xA1 单包文本  0xA2 多包文本  0xB1 旧 ASCII 指令
// 拼包缓冲静态分配在内部 SRAM（绝不能放 PSRAM：慢速读写会拖垮蓝牙流）
#define PKT_HDR_TEXT_ONE   0xA1
#define PKT_HDR_TEXT_MULTI 0xA2
#define PKT_HDR_ASCII      0xB1
#define PKT_HDR_LEN        5
#define FRAG_BUF_SIZE      4096     // 内部 SRAM 重排窗口（非整段缓存，按 Seq 顺序流式消费）
#define FRAG_MAX_PARTS     30
#define FRAG_TIMEOUT_MS    2000

static uint8_t  g_fragBuf[FRAG_BUF_SIZE];
static uint16_t g_fragLen    = 0;
static uint8_t  g_fragTotal  = 0;
static uint8_t  g_fragGot    = 0;
static uint8_t  g_fragNext   = 0;                      // 下一个该打出去的序号
static uint8_t  g_fragCharGap = CHAR_DELAY_MS;
static uint8_t  g_fragNlPause = 200;
static uint32_t g_fragT0     = 0;
static uint8_t  g_fragSeen[FRAG_MAX_PARTS / 8 + 1];   // 位图：记录哪些包到了
static uint16_t g_fragOff[FRAG_MAX_PARTS];            // 每个序号在 g_fragBuf 里的偏移
static uint16_t g_fragCnt[FRAG_MAX_PARTS];            // 每个序号的包体长度

// ---- 待打字缓冲：解耦「收包」与「打字」 ----
// 收包在 BLE 回调里（必须快速返回），打字在 loop 里（可以慢）
#define TYPE_BUF_SIZE  2048      // 内部 SRAM
#define TYPE_CHUNK     64        // 每轮 loop 最多打多少字节，保证 BLE 回调能插进来
static uint8_t  g_typeBuf[TYPE_BUF_SIZE];
static uint16_t g_typeLen     = 0;
static uint8_t  g_typeCharGap = CHAR_DELAY_MS;
static uint8_t  g_typeNlPause = 200;

static void fragReset() {
  g_fragLen = 0; g_fragTotal = 0; g_fragGot = 0; g_fragNext = 0; g_fragT0 = 0;
  memset(g_fragSeen, 0, sizeof(g_fragSeen));
  memset(g_fragOff, 0, sizeof(g_fragOff));
  memset(g_fragCnt, 0, sizeof(g_fragCnt));
}

static bool fragSeen(uint8_t seq) { return (g_fragSeen[seq >> 3] >> (seq & 7)) & 1; }
static void fragMark(uint8_t seq) { g_fragSeen[seq >> 3] |= (uint8_t)(1 << (seq & 7)); }

// 从极简 JSON 里抠整数字段（"key" 后跟 : 再跟数字），找不到返回 -1
static int jsonInt(const String& js, const char* key) {
  String pat = String("\"") + key + "\":";
  int p = js.indexOf(pat);
  if (p < 0) return -1;
  p += pat.length();
  while (p < (int)js.length() && (js[p] == ' ' || js[p] == '\t')) p++;
  int start = p;
  if (p < (int)js.length() && js[p] == '-') p++;
  while (p < (int)js.length() && js[p] >= '0' && js[p] <= '9') p++;
  if (p == start) return -1;
  return js.substring(start, p).toInt();
}


// ---------------- G48 WS2812 ----------------
// 灯状态：颜色(r,g,b) + 亮度(0-255)，模式颜色乘以亮度输出
static uint8_t g_ledR = 0, g_ledG = 255, g_ledB = 0;   // 当前颜色（USB 模式默认绿）
static uint8_t g_ledBrightness = 12;                    // 默认亮度 12/255（不刺眼）

// 呼吸灯参数（App 可调）
static bool     g_breathOn     = false;   // 呼吸开关
static uint32_t g_breathPeriod = 2000;    // 呼吸周期 ms（一个完整亮-灭循环）
static uint8_t  g_breathMin    = 0;       // 呼吸最低亮度 0-255
static uint8_t  g_breathMax    = 255;     // 呼吸最高亮度 0-255
static uint8_t  g_breathMode   = 0;       // 0=正弦(平滑) 1=三角(线性) 2=心跳(双跳)
static uint32_t g_breathT0     = 0;       // 呼吸相位起点

static void ledSet(uint8_t r, uint8_t g, uint8_t b) {
  neopixelWrite(LED_PIN,
                (uint8_t)((uint32_t)r * g_ledBrightness / 255),
                (uint8_t)((uint32_t)g * g_ledBrightness / 255),
                (uint8_t)((uint32_t)b * g_ledBrightness / 255));
}

// 用「指定亮度」直接输出一帧，不碰 g_ledBrightness。
// 呼吸帧必须走这个口，否则呼吸结束后静态灯色会被最后一帧的亮度改花。
static void ledSetAt(uint8_t r, uint8_t g, uint8_t b, uint8_t bright) {
  neopixelWrite(LED_PIN,
                (uint8_t)((uint32_t)r * bright / 255),
                (uint8_t)((uint32_t)g * bright / 255),
                (uint8_t)((uint32_t)b * bright / 255));
}

// 按当前呼吸参数输出一帧（ledTask 周期调用）
static void ledBreathFrame() {
  uint32_t t = millis() - g_breathT0;
  if (t >= g_breathPeriod) { t %= g_breathPeriod; g_breathT0 = millis() - t; }
  uint32_t span = (g_breathMax > g_breathMin) ? (uint32_t)(g_breathMax - g_breathMin) : 0;
  uint32_t bright;
  if (g_breathMode == 0) {
    // 正弦：平滑呼吸
    float phase = (float)t / g_breathPeriod * 6.28318f;
    bright = g_breathMin + (uint32_t)((float)span * (0.5f - 0.5f * cosf(phase)));
  } else if (g_breathMode == 1) {
    // 三角：线性升-线性降
    uint32_t half = g_breathPeriod / 2;
    if (half == 0) half = 1;
    if (t < half) bright = g_breathMin + (uint32_t)((uint64_t)span * t / half);
    else          bright = g_breathMax - (uint32_t)((uint64_t)span * (t - half) / half);
  } else {
    // 心跳：一个周期内「跳-歇-跳-歇」四个等分段，完整循环
    uint32_t seg = g_breathPeriod / 4;
    if (seg == 0) seg = 1;
    uint32_t phase = t / seg;          // 0..3
    if (phase == 0)      bright = g_breathMax;          // 第一跳（重）
    else if (phase == 2) bright = g_breathMax * 3 / 4;  // 第二跳（轻）
    else                 bright = g_breathMin;          // 两次间隔
  }
  ledSetAt(g_ledR, g_ledG, g_ledB, (uint8_t)bright);
}

// App 指令控制：led:<r>,<g>,<b>[,<亮度>]   （亮度 0-255 可省略）
static void ledApplyColor(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness) {
  g_ledR = r; g_ledG = g; g_ledB = b;
  if (brightness != 0xFF) g_ledBrightness = brightness;
  if (g_breathOn) {         // 设置静态颜色即退出呼吸
    g_breathOn = false;
    g_breathT0 = 0;         // 重置相位，下次开呼吸从 0 开始，不跳变
    g_ledBrightness = 12;   // 呼吸帧不会改全局亮度，但保险起见恢复默认
    if (brightness != 0xFF) g_ledBrightness = brightness;
  }
  ledSet(g_ledR, g_ledG, g_ledB);
}

// 呼吸指令：breath:<r>,<g>,<b>,<周期ms>,<最低亮度>,<最高亮度>,<模式>
// 周期 200-10000ms；亮度 0-255；模式 0=正弦 1=三角 2=心跳
static void ledApplyBreath(int r, int g, int b, int period, int bmin, int bmax, int mode) {
  g_ledR = (uint8_t)constrain(r, 0, 255);
  g_ledG = (uint8_t)constrain(g, 0, 255);
  g_ledB = (uint8_t)constrain(b, 0, 255);
  g_breathPeriod = (uint32_t)constrain(period, 200, 10000);
  g_breathMin = (uint8_t)constrain(bmin, 0, 255);
  g_breathMax = (uint8_t)constrain(bmax, 0, 255);
  if (g_breathMax < g_breathMin) { uint8_t tmp = g_breathMax; g_breathMax = g_breathMin; g_breathMin = tmp; }
  g_breathMode = (mode >= 0 && mode <= 2) ? (uint8_t)mode : 0;
  g_breathOn = true;
  g_breathT0 = millis();
}

// 呼吸停止：brstop / breath:...周期0
static void ledBreathOff() {
  if (!g_breathOn) return;
  g_breathOn = false;
  g_breathT0 = 0;
  // 呼吸帧用 ledSetAt 输出，g_ledBrightness 全程未被污染，直接按静态灯色恢复即可
  ledSet(g_ledR, g_ledG, g_ledB);
}

// 呼吸参数查询（App 回读用）
static void ledBreathReport() {
  char buf[96];
  snprintf(buf, sizeof(buf), "breath:%u,%u,%u,%lu,%u,%u,%u,%d",
           g_ledR, g_ledG, g_ledB, (unsigned long)g_breathPeriod,
           g_breathMin, g_breathMax, g_breathMode, g_breathOn ? 1 : 0);
  reply(buf);
}

// 蓝牙页面灯色
static void ledShowBtPage(BtPage page) {
  if      (page == BT_PAGE_DEFAULT) ledSet(0, 0, 255);    // 蓝
  else if (page == BT_PAGE_MEDIA)   ledSet(128, 0, 255);  // 紫
  else                              ledSet(255, 0, 0);    // 红
}

// 灯任务：蓝牙未连接闪烁 / 连上常亮；呼吸开启时输出呼吸帧
static void ledTask() {
  static uint32_t lastBlink = 0;
  static bool on = false;
  static bool lastState = false;   // false=闪过灭相 true=处理过
  static bool wasBreathing = false;

  if (g_breathOn) {
    ledBreathFrame();
    // 呼吸期间不能让闪烁状态机偷偷推进，否则退出呼吸瞬间会闪错相位
    wasBreathing = true;
    return;
  }
  if (wasBreathing) {
    // 刚从呼吸退出：重置闪烁状态机，立刻按连接态重新点亮
    wasBreathing = false;
    lastState = false;
    lastBlink = 0;
    on = false;
  }

  if (g_btConnected) {
    if (!lastState) { ledShowBtPage(g_btPage); lastState = true; }   // 连上常亮（只设一次）
  } else {
    lastState = false;
    uint32_t now = millis();
    if (now - lastBlink >= LED_ADV_INTERVAL_MS) {
      lastBlink = now;
      on = !on;
      if (on) ledShowBtPage(g_btPage);
      else    ledSet(0, 0, 0);
    }
  }
}

// ---------------- 按键（扫描 + 开机检测 anyButtonPressed 都在 Buttons.h） ----------------

// ---------------- USB HID 键盘（原 1.ino） ----------------
static void usbTapCombo(const uint8_t* keys, size_t n, uint8_t modifiers) {
  Keyboard.releaseAll();
  for (uint8_t b = 0; b < 8; b++)
    if (modifiers & (1 << b)) Keyboard.pressRaw(0xE0 + b);
  for (size_t i = 0; i < n; i++)
    if (keys[i]) Keyboard.pressRaw(keys[i]);
  delay(TAP_HOLD_MS);
  Keyboard.releaseAll();
}
static void usbTapKey(uint8_t modifiers, uint8_t key) { usbTapCombo(&key, 1, modifiers); }

static void usbHoldKey(uint8_t modifiers, uint8_t key) {
  for (uint8_t b = 0; b < 8; b++)
    if (modifiers & (1 << b)) Keyboard.pressRaw(0xE0 + b);
  if (key) Keyboard.pressRaw(key);
}

static void usbReleaseKey(uint8_t modifiers, uint8_t key) {
  if (key) Keyboard.releaseRaw(key);
  for (uint8_t b = 0; b < 8; b++)
    if (modifiers & (1 << b)) Keyboard.releaseRaw(0xE0 + b);
}

static void usbMouseMove(int x, int y) {
  Mouse.move((int8_t)constrain(x, -127, 127), (int8_t)constrain(y, -127, 127));
}
static void usbMouseClick(uint8_t btn) { Mouse.click(btn); }
static void usbMousePress(uint8_t btn) { Mouse.press(btn); }
static void usbMouseRelease(uint8_t btn) { Mouse.release(btn); }
static void usbMouseWheel(int w) { Mouse.move(0, 0, (int8_t)constrain(w, -127, 127)); }

// ---------------- ASCII → (修饰位, HID 键码) ----------------
static bool asciiToKey(char ch, uint8_t* mods, uint8_t* key) {
  if (ch >= 'a' && ch <= 'z') { *mods = 0x00; *key = 4 + (ch - 'a'); return true; }
  if (ch >= 'A' && ch <= 'Z') { *mods = 0x02; *key = 4 + (ch - 'A'); return true; }
  if (ch >= '1' && ch <= '9') { *mods = 0x00; *key = 30 + (ch - '1'); return true; }
  switch (ch) {
    case '0': *mods = 0x00; *key = 39; return true;
    case '!': *mods = 0x02; *key = 30; return true;
    case '@': *mods = 0x02; *key = 31; return true;
    case '#': *mods = 0x02; *key = 32; return true;
    case '$': *mods = 0x02; *key = 33; return true;
    case '%': *mods = 0x02; *key = 34; return true;
    case '^': *mods = 0x02; *key = 35; return true;
    case '&': *mods = 0x02; *key = 36; return true;
    case '*': *mods = 0x02; *key = 37; return true;
    case '(': *mods = 0x02; *key = 38; return true;
    case ')': *mods = 0x02; *key = 39; return true;
    case '\n': case '\r': *mods = 0x00; *key = 40; return true;
    case 0x08: *mods = 0x00; *key = 42; return true;
    case '\t': *mods = 0x00; *key = 43; return true;
    case ' ': *mods = 0x00; *key = 44; return true;
    case '-': *mods = 0x00; *key = 45; return true;
    case '_': *mods = 0x02; *key = 45; return true;
    case '=': *mods = 0x00; *key = 46; return true;
    case '+': *mods = 0x02; *key = 46; return true;
    case '[': *mods = 0x00; *key = 47; return true;
    case '{': *mods = 0x02; *key = 47; return true;
    case ']': *mods = 0x00; *key = 48; return true;
    case '}': *mods = 0x02; *key = 48; return true;
    case '\\': *mods = 0x00; *key = 49; return true;
    case '|': *mods = 0x02; *key = 49; return true;
    case ';': *mods = 0x00; *key = 51; return true;
    case ':': *mods = 0x02; *key = 51; return true;
    case '\'': *mods = 0x00; *key = 52; return true;
    case '"': *mods = 0x02; *key = 52; return true;
    case '`': *mods = 0x00; *key = 53; return true;
    case '~': *mods = 0x02; *key = 53; return true;
    case ',': *mods = 0x00; *key = 54; return true;
    case '<': *mods = 0x02; *key = 54; return true;
    case '.': *mods = 0x00; *key = 55; return true;
    case '>': *mods = 0x02; *key = 55; return true;
    case '/': *mods = 0x00; *key = 56; return true;
    case '?': *mods = 0x02; *key = 56; return true;
  }
  return false;
}

// 固件内置节奏打字（模式 2 未启用时的默认行为）
static void usbTypeString(const String& text, uint16_t charGap, uint16_t nlPause);

static void usbTypeString(const String& text) {
  usbTypeString(text, CHAR_DELAY_MS, CHAR_DELAY_MS);
}

// 带节奏参数打字：charGap = 每字间隔，nlPause = 换行后额外停顿（固件调速 / 包头调速都走这里）
static void usbTypeString(const String& text, uint16_t charGap, uint16_t nlPause) {
  for (size_t i = 0; i < text.length(); i++) {
    char c = text.charAt(i);
    if (c == '\r' && i + 1 < text.length() && text.charAt(i + 1) == '\n') continue;
    // 防御：二进制通道理论上只应收到 ASCII。若真收到 >=128 的字节
    // （UTF-8 汉字被原样透传过来），逐个字节查表必然落空，
    // 再往下读还可能越界乱打。这里直接丢弃，宁可少字也不打乱码。
    if ((uint8_t)c >= 128) continue;
    uint8_t mods = 0, key = 0;
    if (asciiToKey(c, &mods, &key)) {
      usbTapKey(mods, key);
      delay(charGap);
      if (c == '\n' && nlPause > 0) delay(nlPause);
    }
  }
}

// ---------------- BLE HID 发送（moyu 同款） ----------------
static void hidKeyboardReport(uint8_t mods, uint8_t key) {
  if (!pKbdReport) return;
  uint8_t r[8] = { mods, 0, key, 0, 0, 0, 0, 0 };
  pKbdReport->setValue(r, sizeof(r));
  pKbdReport->notify();
}
static void hidKeyboardRelease() {
  if (!pKbdReport) return;
  uint8_t r[8] = {0};
  pKbdReport->setValue(r, sizeof(r));
  pKbdReport->notify();
}
static void hidMouseReport(uint8_t buttons, int8_t x, int8_t y, int8_t wheel) {
  if (!pMouseReport) return;
  uint8_t r[4] = { buttons, (uint8_t)x, (uint8_t)y, (uint8_t)wheel };
  pMouseReport->setValue(r, sizeof(r));
  pMouseReport->notify();
}

// ---------------- 蓝牙页面动作（moyu 同款） ----------------
static void btCombo(uint8_t mods, uint8_t key, uint32_t holdMs) {
  hidKeyboardReport(mods, key);
  delay(holdMs);
  hidKeyboardRelease();
  delay(20);
}

// 切英文输入法：双击 Shift + Ctrl+Space
static void btImeToEnglish() {
  for (int i = 0; i < 2; i++) {
    hidKeyboardReport(MOD_LSHIFT, 0);
    delay(60);
    hidKeyboardRelease();
    delay(120);
  }
  hidKeyboardReport(MOD_LCTRL, KC_SPACE);
  delay(40);
  hidKeyboardRelease();
  delay(120);
}

// 逐字打字（BLE HID）
static void btTypeText(const char* text, uint32_t charDelayMs) {
  for (size_t i = 0; i < strlen(text); i++) {
    char c = text[i];
    uint8_t mods = MOD_NONE, key = 0;
    if (c >= 'a' && c <= 'z')      key = 0x04 + (c - 'a');
    else if (c >= 'A' && c <= 'Z') { mods = MOD_LSHIFT; key = 0x04 + (c - 'A'); }
    else if (c >= '1' && c <= '9') key = 0x1E + (c - '1');
    else if (c == '0')             key = 0x27;
    else if (c == '.')             key = 0x37;
    else if (c == '/')             key = 0x38;
    else if (c == '-')             key = 0x2D;
    else if (c == ':')             { mods = MOD_LSHIFT; key = 0x33; }
    else { delay(charDelayMs); continue; }
    hidKeyboardReport(mods, key);
    delay(10);
    hidKeyboardRelease();
    delay(charDelayMs);
  }
}

// 抖音页面：Win+R → 切输入法 → 打 URL → 回车
static void btDouyinOpen() {
  btCombo(MOD_LGUI, KC_R, COMBO_HOLD_MS);   // Win+R
  delay(DY_WIN_WAIT);
  btImeToEnglish();                          // 切英文
  btTypeText(DY_URL, DY_TYPE_DELAY);         // 打 URL
  delay(150);
  btCombo(MOD_NONE, KC_ENTER, 30);           // 回车
}

// 蓝牙按键动作分发（松开时执行）
static void onBtButton(const BtnEvent& ev) {
  const char* names[] = {"上","下","左","右"};
  if (ev.pressed) { Serial.printf("[P%u][%s] 按下\n", g_btPage, names[ev.btn]); return; }

  if (g_btPage == BT_PAGE_DEFAULT) {              // ---- 页面0 默认 ----
    if      (ev.btn == BTN_UP)    btCombo(MOD_NONE, KC_UP,    ARROW_HOLD_MS);
    else if (ev.btn == BTN_DOWN)  btCombo(MOD_NONE, KC_DOWN,  ARROW_HOLD_MS);
    else if (ev.btn == BTN_LEFT)  { btCombo(MOD_NONE, KC_SPACE, ARROW_HOLD_MS); delay(100); btCombo(MOD_LGUI, KC_D, COMBO_HOLD_MS); }
    else if (ev.btn == BTN_RIGHT) btCombo(MOD_LALT, KC_F4, 60);
  }
  else if (g_btPage == BT_PAGE_MEDIA) {           // ---- 页面1 媒体 ----
    if      (ev.btn == BTN_UP)    btCombo(MOD_LSHIFT, KC_EQUAL, COMBO_HOLD_MS);   // 音量+
    else if (ev.btn == BTN_DOWN)  btCombo(MOD_LSHIFT, KC_MINUS, COMBO_HOLD_MS);   // 音量-
    else if (ev.btn == BTN_LEFT)  btCombo(MOD_NONE, KC_LEFT,  ARROW_HOLD_MS);
    else if (ev.btn == BTN_RIGHT) btCombo(MOD_NONE, KC_RIGHT, ARROW_HOLD_MS);
  }
  else {                                          // ---- 页面2 抖音 ----
    if      (ev.btn == BTN_UP)    btDouyinOpen();
    else if (ev.btn == BTN_DOWN)  btImeToEnglish();
    else if (ev.btn == BTN_LEFT)  btCombo(MOD_LALT, KC_TAB, COMBO_HOLD_MS);
    else if (ev.btn == BTN_RIGHT) btCombo(MOD_LALT, KC_F4, COMBO_HOLD_MS);
  }
}

// ---------------- 统一按键操作（App 指令 → 按 g_mode 分发） ----------------
static void tapCombo(const uint8_t* keys, size_t n, uint8_t modifiers) {
  if (g_mode == MODE_USB) usbTapCombo(keys, n, modifiers);
}
static void tapKey(uint8_t modifiers, uint8_t key) {
  if (g_mode == MODE_USB) usbTapKey(modifiers, key);
}
static void holdKey(uint8_t modifiers, uint8_t key) {
  if (g_mode == MODE_USB) usbHoldKey(modifiers, key);
}
static void releaseKey(uint8_t modifiers, uint8_t key) {
  if (g_mode == MODE_USB) usbReleaseKey(modifiers, key);
}
static void releaseAll() {
  if (g_mode == MODE_USB) Keyboard.releaseAll();
}
static void typeString(const String& text) {
  if (g_mode == MODE_USB) usbTypeString(text);
}
// ==================== 鼠标高回报率（动态拆包） ====================
// 实测链路：write-without-response 约 950 包/秒（单包 1.1ms），USB HID 轮询 1ms。
// 所以「拆成小包」不是瓶颈，真正的敌人是【积压】——快速滑动时累加器越积越多，
// 光标就落后于手指，表现为一顿一顿地追赶。
//
// 策略：按【积压量】动态提速。积压越多，单步越大、每 tick 发多包，尽快把账还清；
//       积压清零后回到小步（保精度）。这样既跟手又不抖。
#define MMOVE_IDLE_MS      50      // 多久没新包就清零累加器（抬手立即停）
#define MMOVE_TICK_MS      1       // 步进节拍（1ms ≈ 与 USB HID 轮询对齐）
#define MMOVE_STEP_MIN     4       // 慢速时的单步（保精度，不抖）
#define MMOVE_STEP_MAX     96      // 快速时的单步上限（一次可吃掉大段位移）
#define MMOVE_BACKLOG_HI   240     // 积压超过这个值 = 全速追赶
#define MMOVE_BURST_MAX    4       // 单 tick 最多连发几个 HID 包（追赶用）

static int32_t  g_mvAccX = 0;      // 待走的像素
static int32_t  g_mvAccY = 0;
static uint32_t g_mvLastRx = 0;    // 上次收到 mmove 的时刻
static uint32_t g_mvLastTick = 0;

// 收到一条 mmove：只累加，不立刻发
static void mouseMoveQueue(int x, int y) {
  g_mvAccX += x;
  g_mvAccY += y;
  g_mvLastRx = millis();
}

// loop() 每轮调用：按积压量动态决定步长与包数
static void mouseMovePump() {
  // 空闲超时 → 清零，防止抬手后继续滑
  if (g_mvAccX != 0 || g_mvAccY != 0) {
    if (millis() - g_mvLastRx > MMOVE_IDLE_MS) {
      g_mvAccX = 0;
      g_mvAccY = 0;
      return;
    }
  }
  if (g_mvAccX == 0 && g_mvAccY == 0) return;

  uint32_t now = millis();
  if (now - g_mvLastTick < MMOVE_TICK_MS) return;
  g_mvLastTick = now;

  int32_t ax = g_mvAccX < 0 ? -g_mvAccX : g_mvAccX;
  int32_t ay = g_mvAccY < 0 ? -g_mvAccY : g_mvAccY;
  int32_t peak = ax > ay ? ax : ay;

  // 积压映射到步长：小积压走小步（精准），大积压走大步（追速度）
  int32_t step;
  if (peak >= MMOVE_BACKLOG_HI) {
    step = MMOVE_STEP_MAX;
  } else {
    // 线性插值：4px 起，拉到 96px
    step = MMOVE_STEP_MIN + (MMOVE_STEP_MAX - MMOVE_STEP_MIN) * peak / MMOVE_BACKLOG_HI;
  }

  // 积压大时单 tick 连发多包（追上手指），否则只发一包
  uint8_t burst = 1;
  if (peak >= MMOVE_BACKLOG_HI) burst = MMOVE_BURST_MAX;
  else if (peak >= MMOVE_BACKLOG_HI / 2) burst = 2;

  for (uint8_t k = 0; k < burst; k++) {
    if (g_mvAccX == 0 && g_mvAccY == 0) break;
    int32_t sx = g_mvAccX;
    if (sx >  step) sx =  step;
    if (sx < -step) sx = -step;
    int32_t sy = g_mvAccY;
    if (sy >  step) sy =  step;
    if (sy < -step) sy = -step;
    if (sx == 0 && sy == 0) break;
    g_mvAccX -= sx;
    g_mvAccY -= sy;
    if (g_mode == MODE_USB) usbMouseMove((int)sx, (int)sy);
  }
}

static void mouseMove(int x, int y) {
  mouseMoveQueue(x, y);
}
static void mouseClick(uint8_t btn) {
  if (g_mode == MODE_USB) usbMouseClick(btn);
}
static void mousePress(uint8_t btn) {
  if (g_mode == MODE_USB) usbMousePress(btn);
}
static void mouseRelease(uint8_t btn) {
  if (g_mode == MODE_USB) usbMouseRelease(btn);
}
static void mouseWheel(int w) {
  if (g_mode == MODE_USB) usbMouseWheel(w);
}

// ==================== 游戏手柄（Report ID 3） ====================
// 报表布局见 GamepadReport.h：9 字节 x,y,z,rz,hat,btnLo,btnHi,rx,ry
//
// 发送策略：H5 拖摇杆时每帧都在变，但 USB HID 与 BLE 都承受不住"每帧一发"。
//   1) 标脏 —— 任何 set 只改 g_pad 并置 g_padDirty
//   2) gamepadPump() 每 PAD_TICK_MS 才真正发一次（约 50Hz）
//   3) 发之前与上次实际发出的帧逐字节比较，相同就跳过
// 这样"摇杆停住不动"时零流量，"快速拖动"时最多 50 包/秒。
#define PAD_TICK_MS 20

static uint8_t  g_pad[GAMEPAD_REPORT_LEN];        // 当前期望帧
static uint8_t  g_padSent[GAMEPAD_REPORT_LEN];    // 最近一次真正发出的帧
static bool     g_padDirty    = true;             // 有改动待发
static uint32_t g_padLastTick = 0;

static void padInit() {
  memset(g_pad, 0, sizeof(g_pad));
  g_pad[0] = PAD_AXIS_CENTER;   // X
  g_pad[1] = PAD_AXIS_CENTER;   // Y
  g_pad[2] = PAD_AXIS_CENTER;   // Z
  g_pad[3] = PAD_AXIS_CENTER;   // Rz
  g_pad[4] = PAD_HAT_CENTER;    // 十字键中位（4bit hat + 4bit 填充）
  g_pad[5] = 0;                 // 按钮低 8 位
  g_pad[6] = 0;                 // 按钮高 4 位（bit8..11）
  g_pad[7] = 0;                 // LT
  g_pad[8] = 0;                 // RT
  memset(g_padSent, 0xFF, sizeof(g_padSent));   // 强迫第一帧一定发出去
  g_padDirty = true;
}

static inline uint16_t padButtons() {
  return (uint16_t)g_pad[5] | ((uint16_t)(g_pad[6] & 0x0F) << 8);
}

static void padSetButton(uint8_t btn, bool down) {
  if (btn >= 32) return;
  uint16_t m = (uint16_t)(1u << btn);
  uint16_t cur = padButtons();
  uint16_t next = down ? (cur | m) : (cur & ~m);
  if (next == cur) return;
  g_pad[5] = (uint8_t)(next & 0xFF);
  g_pad[6] = (uint8_t)((next >> 8) & 0x0F);
  g_padDirty = true;
}

static void padSetHat(uint8_t hat) {
  // 0..7 = 八向，8 = 中位；大于 8 一律当中位处理
  if (hat > PAD_HAT_CENTER) hat = PAD_HAT_CENTER;
  g_pad[4] = hat;               // 低 4 位是 hat（描述符里低位在前）
  g_padDirty = true;
}

static void padSetAxis(uint8_t idx, int v) {
  g_pad[idx] = (uint8_t)constrain(v, 0, 255);
  g_padDirty = true;
}

// 整帧设置：hpad:x,y,z,rz|hat|btn|rx,ry
static void padSetFrame(int x, int y, int z, int rz, int hat,
                        uint16_t btn, int rx, int ry) {
  padSetAxis(0, x);
  padSetAxis(1, y);
  padSetAxis(2, z);
  padSetAxis(3, rz);
  padSetHat((uint8_t)hat);
  g_pad[5] = (uint8_t)(btn & 0xFF);
  g_pad[6] = (uint8_t)((btn >> 8) & 0x0F);
  padSetAxis(7, rx);
  padSetAxis(8, ry);
}

static void padReset() {
  padInit();
}

// loop() 里调用：到点了才真正发，并且只发变化过的帧
static void gamepadPump() {
  if (g_mode != MODE_USB) return;
  if (!g_padDirty) return;
  uint32_t now = millis();
  if (g_padLastTick != 0 && now - g_padLastTick < PAD_TICK_MS) return;
  g_padLastTick = now;
  if (memcmp(g_pad, g_padSent, sizeof(g_pad)) == 0) { g_padDirty = false; return; }
  memcpy(g_padSent, g_pad, sizeof(g_pad));
  g_padDirty = false;
  Gamepad.send(g_pad);
}

// ==================== 遥控器（Report ID 4） ====================
// 报表：3 个 16 位 usage，0 = 空位。同时按的最大数 = REMOTE_MAX_KEYS。
//
// ⚠️ 协议语义（标准 Consumer 遥控器）：
//   一次按键 = 两个 HID 报表：先发「按下」（usage 进数组），再发「松开」（usage 清掉）。
//   少发任何一个，主机都会认为那个键一直按着 —— 这就是"无限长按"。
//   - 单击  hremote:<u>      → 固件内部按下 → 等 REMOTE_TAP_HOLD_MS → 松开（两个包）
//   - 长按  hremote:<u>,h    → 只发按下；App 松手时再发 hremote-release:<u>
//   - 连发  hremote:<u>,r    → 每次都是一对按下+松开
#define REMOTE_TAP_HOLD_MS     80    // 单击时按下保持时长（像实体遥控的一次点按）
#define REMOTE_REPEAT_HOLD_MS  40    // 连发帧的按下保持时长（短一点，节奏更密）

static uint16_t g_remoteBuf[REMOTE_MAX_KEYS];

static void remoteInit() { memset(g_remoteBuf, 0, sizeof(g_remoteBuf)); }

static bool remoteHas(uint16_t usage) {
  for (uint8_t i = 0; i < REMOTE_MAX_KEYS; i++)
    if (g_remoteBuf[i] == usage) return true;
  return false;
}

// -1 = 已满，按下失败；否则返回该键落在第几槽
static int remoteAdd(uint16_t usage) {
  if (usage == 0) return 0;
  if (remoteHas(usage)) return 0;
  for (uint8_t i = 0; i < REMOTE_MAX_KEYS; i++) {
    if (g_remoteBuf[i] == 0) { g_remoteBuf[i] = usage; return 0; }
  }
  return -1;
}

static void remoteRemove(uint16_t usage) {
  for (uint8_t i = 0; i < REMOTE_MAX_KEYS; i++)
    if (g_remoteBuf[i] == usage) g_remoteBuf[i] = 0;
}

static void remoteSendNow() {
  if (g_mode != MODE_USB) return;
  uint8_t rep[REMOTE_REPORT_LEN];
  for (uint8_t i = 0; i < REMOTE_MAX_KEYS; i++) {
    rep[i * 2]     = (uint8_t)(g_remoteBuf[i] & 0xFF);
    rep[i * 2 + 1] = (uint8_t)((g_remoteBuf[i] >> 8) & 0x03);
  }
  Remote.sendIfChanged(rep);
}

static void remoteReleaseAll() {
  remoteInit();
  remoteSendNow();
}

// 点按：按下 → 发 → 等 → 松开 → 发（只在 loop 之外的小函数里用，几十毫秒）
static void remoteTap(uint16_t usage, uint16_t holdMs) {
  if (remoteAdd(usage) < 0) return;
  remoteSendNow();
  delay(holdMs);
  remoteRemove(usage);
  remoteSendNow();
}

// hremote:list 回执：把固件内置键码表回给 App 做版本比对
static void remoteListReply() {
  String s = "hremote:list:";
  for (uint8_t i = 0; i < REMOTE_KEY_COUNT; i++) {
    if (i) s += ',';
    s += String(REMOTE_KEYS[i].usage);
  }
  reply(s);
}

// ---------------- NUS 回复 ----------------
static void reply(const String& s) {
  if (!pTxChar) return;
  // 必须传 String 重载：传 s.c_str() 会退化成 bool→uint16_t，长度和内容都会错
  pTxChar->setValue(s);
  pTxChar->notify();
}

// ==================== 二进制分片处理 ====================
// 收到 0xA1/0xA2 包：按 Seq 归位，凑齐顺序就推进「待打字队列」
// 关键：不在 BLE 回调里直接打字。打字是几十秒的阻塞操作，
// 在回调里打会把 BLE 栈卡死，后面所有包都收不到（正是"只打出一个冒号"的原因）。
// 所以这里只负责把数据顺序拼进缓冲，实际打字由 loop() 消费。
static void fragConsumeInOrder() {
  // 把已连续收到的包合并成一段可打印文本放进打字缓冲。
  // 打字缓冲满时必须停下且【不要推进 g_fragNext】，否则那一包会被静默丢弃。
  while (g_fragNext < g_fragTotal && fragSeen(g_fragNext)) {
    uint16_t off = g_fragOff[g_fragNext];
    uint16_t cnt = g_fragCnt[g_fragNext];
    if (cnt > 0 && off + cnt <= FRAG_BUF_SIZE) {
      if (g_typeLen + cnt > TYPE_BUF_SIZE) {
        // 缓冲不够：先让 loop 把已攒的打出去，本包下轮再处理
        break;
      }
      for (uint16_t i = 0; i < cnt; i++) {
        g_typeBuf[g_typeLen++] = g_fragBuf[off + i];
      }
    }
    g_fragNext++;
  }
}

// loop() 里调用：有待打内容就按节奏打出去（不占 BLE 回调栈）
static void typePumpOnce() {
  if (g_typeLen == 0) return;
  // 防御：计数若因任何原因越界，先钳回合法范围，绝不读到缓冲之外
  if (g_typeLen > TYPE_BUF_SIZE) {
    Serial.printf("[type] g_typeLen 越界 %u，钳到 %u\n", (unsigned)g_typeLen, (unsigned)TYPE_BUF_SIZE);
    g_typeLen = TYPE_BUF_SIZE;
  }
  uint16_t n = g_typeLen;
  if (n > TYPE_CHUNK) n = TYPE_CHUNK;
  String piece;
  piece.reserve(n);
  for (uint16_t i = 0; i < n; i++) piece += (char)g_typeBuf[i];
  // 搬走已处理部分
  memmove(g_typeBuf, g_typeBuf + n, g_typeLen - n);
  g_typeLen -= n;
  if (g_mode == MODE_USB) usbTypeString(piece, g_typeCharGap, g_typeNlPause);
}

static void fragHandle(const uint8_t* p, size_t n) {
  if (n < PKT_HDR_LEN) { reply("err:frag_short"); return; }
  uint8_t hdr   = p[0];
  uint8_t seq   = p[1];
  uint8_t total = p[2];
  uint8_t gap   = p[3];
  uint8_t nl    = p[4];
  const uint8_t* payload = p + PKT_HDR_LEN;
  size_t plen = n - PKT_HDR_LEN;

  if (total == 0) { reply("err:frag_total"); return; }
  if (seq >= total || total > FRAG_MAX_PARTS) { reply("err:frag_seq"); return; }

  // ---- 批次判定 ----
  // 不能只看 seq==0：BLE 不保证顺序，seq=1 可能先到。
  // 条件：已有半截批次且(超时 或 total 变了) → 丢弃重来。
  if (g_fragTotal != 0) {
    bool timeout  = (millis() - g_fragT0) > FRAG_TIMEOUT_MS;
    bool mismatch = (g_fragTotal != total);
    if (timeout || mismatch) {
      Serial.printf("[frag] 丢弃半截批次 timeout=%d mismatch=%d\n", timeout, mismatch);
      fragReset();
    }
  }
  if (g_fragTotal == 0) {
    fragReset();
    g_fragTotal   = total;
    g_fragCharGap = gap;
    g_fragNlPause = nl;
    g_fragT0      = millis();
    // 包头带的节奏参数决定这一批的打字速度
    g_typeCharGap = gap;
    g_typeNlPause = nl;
  }

  // 重复包忽略（必须在批次判定之后）
  if (fragSeen(seq)) { reply("ok:frag_dup:" + String(seq)); return; }

  // 存放：追加到缓冲尾部，记录该序号的偏移
  if (g_fragLen + plen > FRAG_BUF_SIZE) {
    reply("err:frag_full");
    fragReset();
    g_fragT0 = millis();
    return;
  }
  g_fragOff[seq] = g_fragLen;
  g_fragCnt[seq] = (uint16_t)plen;
  memcpy(g_fragBuf + g_fragLen, payload, plen);
  g_fragLen += plen;
  fragMark(seq);
  g_fragGot++;

  // 立刻按序消费能打的那些
  uint8_t before = g_fragNext;
  fragConsumeInOrder();

  if (g_fragNext >= g_fragTotal) {
    reply("ok:frag_done");
    Serial.printf("[frag] 批次完成 %u 包 / %u 字节\n", (unsigned)g_fragTotal, (unsigned)g_fragLen);
    fragReset();
  } else if (g_fragNext != before) {
    // 有推进：回 ACK 让 App 继续发
    reply("ok:frag_adv:" + String(g_fragNext));
  } else {
    reply("ok:frag:" + String(seq));
  }
}

// ==================== 改名 ====================
// 校验：1–20 字节，UTF-8 边界安全（不把汉字切成半个）
static bool nameValid(const String& s, size_t* outLen) {
  size_t n = s.length();
  if (n == 0 || n > 20) return false;
  size_t i = 0;
  while (i < n) {
    uint8_t c = (uint8_t)s[i];
    size_t need;
    if      ((c & 0x80) == 0x00) need = 0;   // ASCII
    else if ((c & 0xE0) == 0xC0) need = 1;   // 2 字节
    else if ((c & 0xF0) == 0xE0) need = 2;   // 3 字节（汉字）
    else if ((c & 0xF8) == 0xF0) need = 3;   // 4 字节（emoji）
    else return false;                       // 非法首字节
    if (i + need >= n) return false;         // 尾部被截断
    for (size_t k = 1; k <= need; k++) {
      if (((uint8_t)s[i + k] & 0xC0) != 0x80) return false;  // 后续字节必须是 10xxxxxx
    }
    i += need + 1;
  }
  if (outLen) *outLen = n;
  return true;
}

// 改名后立即用新名字重启广播（会断连，App 侧负责提示重连）
static void bleRestartAdvertising() {
  Serial.printf("[*] 用新名字 \"%s\" 重启广播\n", g_devName.c_str());
  // 先把所有指向旧 BLE 对象的指针置空，防止 deinit 后回调踩野指针
  pTxChar = nullptr;
  pRxChar = nullptr;
  pKbdReport = nullptr;
  pMouseReport = nullptr;
  pHid = nullptr;
  pServer = nullptr;
  fragReset();

  BLEDevice::deinit(true);
  delay(80);
  if (g_mode == MODE_BT) {
    btHidBegin();
  } else {
    usbNusBegin();
  }
}

// ---------------- NUS 指令接收（USB 模式） ----------------
class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    // 先取原始字节：可能是二进制包，也可能是旧 ASCII 指令
    size_t rawLen = characteristic->getLength();
    uint8_t* raw = characteristic->getData();
    if (rawLen == 0 || raw == nullptr) return;

    uint8_t hdr = raw[0];
    if (hdr == PKT_HDR_TEXT_ONE || hdr == PKT_HDR_TEXT_MULTI) {
      fragHandle(raw, rawLen);
      return;
    }
    if (hdr == PKT_HDR_ASCII) {
      // App 想显式走 ASCII 通道：剥掉 1 字节包头再按老协议解析
      String value((char*)(raw + 1), rawLen - 1);
      handleAsciiCommand(value);
      return;
    }

    // 老 App / 老固件兼容：整包当 ASCII 指令
    String value = characteristic->getValue();
    if (value.length() == 0) return;
    handleAsciiCommand(value);
  }

  // 原 ASCII 指令解析（内容与改造前完全一致）
  void handleAsciiCommand(String value) {
    if (value.length() == 0) return;

    if (value.startsWith("tap:")) {
      String rest = value.substring(4);
      int comma = rest.indexOf(',');
      long key = rest.toInt();
      long mods = 0;
      if (comma >= 0) mods = rest.substring(comma + 1).toInt();
      tapKey((uint8_t)mods, (uint8_t)key);
      reply("ok:tap");
      Serial.printf("[tap] key=%ld mods=0x%02lX\n", key, mods);

    } else if (value.startsWith("combo:")) {
      String rest = value.substring(6);
      uint8_t keys[6]; size_t n = 0;
      long mods = 0;
      int bar = rest.indexOf('|');
      if (bar >= 0) {
        mods = rest.substring(bar + 1).toInt();
        rest = rest.substring(0, bar);
      }
      int from = 0;
      while (from < (int)rest.length() && n < 6) {
        int sp = rest.indexOf(' ', from);
        String tok = (sp < 0) ? rest.substring(from) : rest.substring(from, sp);
        tok.trim();
        if (tok.length()) keys[n++] = (uint8_t)tok.toInt();
        if (sp < 0) break;
        from = sp + 1;
      }
      tapCombo(keys, n, (uint8_t)mods);
      reply("ok:combo");
      Serial.printf("[combo] n=%u mods=0x%02lX\n", (unsigned)n, mods);

    } else if (value.startsWith("hold:")) {
      String rest = value.substring(5);
      int comma = rest.indexOf(',');
      long key = rest.toInt();
      long mods = 0;
      if (comma >= 0) mods = rest.substring(comma + 1).toInt();
      holdKey((uint8_t)mods, (uint8_t)key);
      reply("ok:hold");
      Serial.printf("[hold] key=%ld mods=0x%02lX\n", key, mods);

    } else if (value.startsWith("press:")) {
      String rest = value.substring(6);
      int comma = rest.indexOf(',');
      long key = rest.toInt();
      long mods = 0;
      if (comma >= 0) mods = rest.substring(comma + 1).toInt();
      releaseKey((uint8_t)mods, (uint8_t)key);
      reply("ok:release");
      Serial.printf("[release] key=%ld mods=0x%02lX\n", key, mods);

    } else if (value.startsWith("releaseall")) {
      releaseAll();
      reply("ok:releaseall");
      Serial.println("[releaseall]");

    } else if (value.startsWith("mmove:")) {
      // 只累加位移，不立刻发 HID；由 loop() 的 mouseMovePump 拆包送出。
      //
      // ⚠️ 这里绝对不能 reply()。
      // NimBLE 的 notify() 是同步阻塞的，每回一次 ACK 就要等一个完整的
      // connection event（实测把吞吐从 950 包/秒压到 65 包/秒 = 慢 15 倍），
      // 这正是触摸板「一卡一卡」的根因。
      // 鼠标靠的是 write-without-response 的单向流，不需要任何回执。
      String rest = value.substring(6);
      int comma = rest.indexOf(',');
      long x = rest.toInt();
      long y = comma >= 0 ? rest.substring(comma + 1).toInt() : 0;
      mouseMove((int)x, (int)y);

    } else if (value.startsWith("mwheel:")) {
      // 滚轮可能连续触发（快速拨动），同样不回 ACK 以免拖慢
      long w = value.substring(7).toInt();
      mouseWheel((int)w);

    } else if (value.startsWith("mclick:")) {
      long b = value.substring(7).toInt();
      mouseClick((uint8_t)b);
      reply("ok:mclick");

    } else if (value.startsWith("mpress:")) {
      long b = value.substring(7).toInt();
      mousePress((uint8_t)b);
      reply("ok:mpress");

    } else if (value.startsWith("mrelease:")) {
      long b = value.substring(9).toInt();
      mouseRelease((uint8_t)b);
      reply("ok:mrelease");

    // ---------- 游戏手柄 / 遥控器（仅 USB 模式） ----------
    } else if (value.startsWith("hpadpress:")) {
      // 按下第 N 个按钮（0..11），真正发帧交给 gamepadPump 节拍
      int b = value.substring(10).toInt();
      if (g_mode != MODE_USB)          reply("err:mode");
      else if (b < 0 || b >= PAD_BTN_COUNT) reply("err:hpad_btn");
      else { padSetButton((uint8_t)b, true); reply("ok:hpadpress"); }

    } else if (value.startsWith("hpadrelease:")) {
      int b = value.substring(12).toInt();
      if (g_mode != MODE_USB)          reply("err:mode");
      else if (b < 0 || b >= PAD_BTN_COUNT) reply("err:hpad_btn");
      else { padSetButton((uint8_t)b, false); reply("ok:hpadrelease"); }

    } else if (value.startsWith("hpadhat:")) {
      // 十字键：0..7 八向，8 = 中位
      int d = value.substring(8).toInt();
      if (g_mode != MODE_USB) reply("err:mode");
      else { padSetHat((uint8_t)constrain(d, 0, 8)); reply("ok:hpadhat"); }

    } else if (value.startsWith("hpadreset")) {
      if (g_mode != MODE_USB) reply("err:mode");
      else { padReset(); reply("ok:hpad_reset"); }

    } else if (value.startsWith("hpad:")) {
      // hpad:x,y,z,rz|hat|btn|rx,ry
      //   x,y,z,rz = 0..255  rx,ry = 0..255  hat = 0..8  btn = 12 位位图
      // 字段全可省略，省略即用当前值（所以 "hpad:200" 只改 X 轴）
      String rest = value.substring(5);
      int p1 = rest.indexOf('|');
      int p2 = (p1 >= 0) ? rest.indexOf('|', p1 + 1) : -1;
      int p3 = (p2 >= 0) ? rest.indexOf('|', p2 + 1) : -1;
      String sAxis  = (p1 >= 0) ? rest.substring(0, p1) : rest;
      String sHat   = (p1 >= 0 && p2 >= 0) ? rest.substring(p1 + 1, p2) : String();
      String sBtn   = (p2 >= 0) ? rest.substring(p2 + 1, (p3 >= 0) ? p3 : rest.length()) : String();
      String sTrig  = (p3 >= 0) ? rest.substring(p3 + 1) : String();

      // 轴：最多 4 段
      int ax[4] = { g_pad[0], g_pad[1], g_pad[2], g_pad[3] };
      {
        int from = 0, idx = 0;
        while (idx < 4 && from <= (int)sAxis.length()) {
          int comma = sAxis.indexOf(',', from);
          String tok = (comma < 0) ? sAxis.substring(from) : sAxis.substring(from, comma);
          tok.trim();
          if (tok.length()) ax[idx] = tok.toInt();
          idx++;
          if (comma < 0) break;
          from = comma + 1;
        }
      }
      // 扳机：最多 2 段
      int tr[2] = { g_pad[7], g_pad[8] };
      {
        int from = 0, idx = 0;
        while (idx < 2 && from <= (int)sTrig.length()) {
          int comma = sTrig.indexOf(',', from);
          String tok = (comma < 0) ? sTrig.substring(from) : sTrig.substring(from, comma);
          tok.trim();
          if (tok.length()) tr[idx] = tok.toInt();
          idx++;
          if (comma < 0) break;
          from = comma + 1;
        }
      }
      sHat.trim();
      sBtn.trim();
      uint8_t hat = sHat.length() ? (uint8_t)constrain(sHat.toInt(), 0, 8) : g_pad[4];
      uint16_t btn = sBtn.length() ? (uint16_t)sBtn.toInt() : padButtons();

      if (g_mode != MODE_USB) {
        // 蓝牙模式才回：USB 模式下 hpad 是高频流，绝不回执
        reply("err:mode");
      } else {
        padSetFrame(ax[0], ax[1], ax[2], ax[3], hat, btn, tr[0], tr[1]);
        // ⚠️ 故意不回 ok：手柄帧每秒最多 50 条，每条都 notify 会把 BLE 回调拖慢
      }

    } else if (value.startsWith("hremote:releaseall")) {
      if (g_mode != MODE_USB) reply("err:mode");
      else { remoteReleaseAll(); reply("ok:hremote_releaseall"); }

    } else if (value.startsWith("hremote-release:")) {
      long u = strtol(value.c_str() + 15, nullptr, 0);
      if (g_mode != MODE_USB) reply("err:mode");
      else { remoteRemove((uint16_t)u); remoteSendNow(); reply("ok:hremote_release"); }

    } else if (value.startsWith("hremote:list")) {
      if (g_mode != MODE_USB) reply("err:mode");
      else remoteListReply();

    } else if (value.startsWith("hremote:")) {
      // hremote:<usage>        单击：固件自己完成「按下 → 80ms → 松开」两个 HID 报表
      // hremote:<usage>,h      长按起始：只发「按下」报表，键保持在按下态
      //   （配 hremote-release:<usage> 收尾）
      // hremote:<usage>,r      连发帧：同样是一对「按下+松开」，App 侧定时重发
      //
      // <usage> 支持十进制或 0x 十六进制。
      const char* p = value.c_str() + 8;
      char* end = nullptr;
      long u = strtol(p, &end, 0);
      if (end == p || u <= 0 || u > 0x03FF) {
        reply("err:hremote_usage");
      } else if (g_mode != MODE_USB) {
        reply("err:mode");
      } else {
        bool hold   = (strchr(end, 'h') != nullptr);   // 长按起始：只按下
        bool repeat = (strchr(end, 'r') != nullptr);   // 连发帧：按下+松开
        if (hold) {
          if (remoteAdd((uint16_t)u) < 0) reply("err:hremote_full");
          else { remoteSendNow(); reply("ok:hremote"); }
        } else {
          // ⚠️ 遥控器标准协议：一个按键事件 = 「按下」报表 + 「松开」报表，
          //    两个包都必须由固件真正发出去，否则主机认为键一直按着。
          remoteTap((uint16_t)u, repeat ? REMOTE_REPEAT_HOLD_MS : REMOTE_TAP_HOLD_MS);
          if (!repeat) reply("ok:hremote");
        }
      }

    } else if (value.startsWith("type:")) {
      String text = value.substring(5);
      typeString(text);
      reply("ok:type");
      Serial.printf("[type] %u 字符\n", text.length());

    } else if (value.startsWith("led:")) {
      // 格式：led:<r>,<g>,<b>[,<亮度>]   亮度 0-255 可省略，省略=只改颜色
      String rest = value.substring(4);
      int c1 = rest.indexOf(',');
      int c2 = rest.indexOf(',', c1 + 1);
      int c3 = rest.indexOf(',', c2 + 1);
      if (c1 > 0 && c2 > c1) {
        long r = rest.substring(0, c1).toInt();
        long g = rest.substring(c1 + 1, c2).toInt();
        long b = (c3 > c2) ? rest.substring(c2 + 1, c3).toInt() : rest.substring(c2 + 1).toInt();
        long br = (c3 > c2) ? rest.substring(c3 + 1).toInt() : -1;
        ledApplyColor((uint8_t)constrain(r, 0, 255), (uint8_t)constrain(g, 0, 255),
                      (uint8_t)constrain(b, 0, 255),
                      (br >= 0) ? (uint8_t)constrain(br, 0, 255) : 0xFF);
        reply("ok:led");
      } else {
        reply("err:led");
      }

    } else if (value.startsWith("breath:")) {
      // 格式：breath:<r>,<g>,<b>,<周期ms>,<最低亮度>,<最高亮度>,<模式>
      // 模式 0=正弦(平滑) 1=三角(线性) 2=心跳(双跳)；参数全部可省略
      String rest = value.substring(7);
      int v[7] = {0, 255, 0, 2000, 0, 255, 0};   // 默认：绿 2s 正弦
      int idx = 0, from = 0;
      while (idx < 7 && from <= (int)rest.length()) {
        int comma = rest.indexOf(',', from);
        String tok = (comma < 0) ? rest.substring(from) : rest.substring(from, comma);
        tok.trim();
        if (tok.length()) v[idx] = tok.toInt();
        idx++;
        if (comma < 0) break;
        from = comma + 1;
      }
      if (v[3] == 0) {   // 周期 0 = 停止呼吸
        ledBreathOff();
        reply("ok:breath_off");
      } else {
        ledApplyBreath(v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
        reply("ok:breath");
      }

    } else if (value.startsWith("ping")) {
      reply("ok:pong");

    } else if (value.startsWith("brstop")) {
      ledBreathOff();
      reply("ok:breath_off");

    } else if (value.startsWith("breath?")) {
      ledBreathReport();

    // ---------- 改名 ----------
    } else if (value.startsWith("name?")) {
      reply("name:" + g_devName);

    } else if (value.startsWith("name:")) {
      String nn = value.substring(5);
      nn.trim();
      size_t nlen = 0;
      if (!nameValid(nn, &nlen)) {
        reply("err:name_invalid");
        Serial.printf("[name] 拒绝：\"%s\"（%u 字节，需 1-20 字节合法 UTF-8）\n",
                      nn.c_str(), (unsigned)nn.length());
      } else {
        g_devName = nn;
        cfgSave();
        reply("ok:name:" + g_devName);
        Serial.printf("[name] 已改名 -> \"%s\"，稍后重启广播\n", g_devName.c_str());
        // 关键：绝不能在 onWrite 回调里做 deinit —— BLE 栈会在自己的回调栈里被销毁，
        // 回调永远返回不了，主机侧看到的是 GATT write 失败。
        // 这里只打个标记，让 loop() 在回调之外执行重启。
        g_bootRenameAt = millis() + 500;   // 留 500ms 把回包发出去
      }

    // ---------- 配置同步 ----------
    } else if (value.startsWith("cfg?")) {
      String js; cfgToJson(js); reply(js);

    } else if (value.startsWith("cfg:")) {
      // cfg:{"mtu":247,"frag":239,"sendMode":2,"charGap":40,"nlPause":200}
      String js = value.substring(4);
      int v;
      v = jsonInt(js, "mtu");      if (v >= 23 && v <= 517) g_cfgMtu = (uint16_t)v;
      v = jsonInt(js, "frag");     if (v >= 0  && v <= 512) g_cfgFrag = (uint16_t)v;
      v = jsonInt(js, "sendMode"); if (v >= 0  && v <= 2)   g_cfgSendMode = (uint8_t)v;
      v = jsonInt(js, "charGap");  if (v >= 0  && v <= 2000) g_cfgCharGap = (uint16_t)v;
      v = jsonInt(js, "nlPause");  if (v >= 0  && v <= 10000) g_cfgNlPause = (uint16_t)v;
      cfgSave();
      String back; cfgToJson(back); reply(back);
      Serial.printf("[cfg] 已保存 mtu=%u frag=%u mode=%u gap=%u nl=%u\n",
                    g_cfgMtu, g_cfgFrag, g_cfgSendMode, g_cfgCharGap, g_cfgNlPause);

    } else if (value.startsWith("mtu?")) {
      char b[64];
      snprintf(b, sizeof(b), "mtu:%u,%u", g_cfgMtu, BLEDevice::getMTU());
      reply(b);

    } else {
      reply("err:unknown");
      Serial.printf("[?] 未知指令: %s\n", value.c_str());
    }
  }
};

// ---------------- BLE 连接回调 ----------------
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    if (g_mode == MODE_BT) g_btConnected = true;
    else                   g_bleAppConnected = true;
    Serial.println("[+] BLE 已连接");
  }
  void onDisconnect(BLEServer* s) override {
    if (g_mode == MODE_BT) g_btConnected = false;
    else                   g_bleAppConnected = false;
    Serial.println("[-] BLE 已断开");
  }
};

// ---------------- 蓝牙 HID 模式初始化 ----------------
static void btHidBegin() {
  BLEDevice::init(g_devName.c_str());
  BLEDevice::setPower(ESP_PWR_LVL_P9);
  BLEDevice::setMTU(517);          // 与 NUS 模式一致，给电脑侧 HID 也留足 MTU

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());
  pServer->advertiseOnDisconnect(true);

  pHid = new BLEHIDDevice(pServer);
  pKbdReport   = pHid->inputReport(REPORT_ID_KEYBOARD);
  pMouseReport = pHid->inputReport(REPORT_ID_MOUSE);
  pHid->reportMap((uint8_t*)HID_REPORT_MAP, sizeof(HID_REPORT_MAP));
  pHid->manufacturer()->setValue("dsh");
  pHid->pnp(0x01, 0xE502, 0xBB13, 0x0110);
  pHid->hidInfo(0x00, 0x01);
  pHid->setBatteryLevel(80);
  pHid->startServices();

  BLEAdvertising* pAdv = pServer->getAdvertising();
  pAdv->setAppearance(HID_KEYBOARD);
  pAdv->addServiceUUID(BLEUUID((uint16_t)0x1812));
  pAdv->setMinInterval(0x20);
  pAdv->setMaxInterval(0x30);
  pAdv->start();
  Serial.printf("[*] 蓝牙 HID \"%s\" 广播中，等待电脑配对 ...\n", g_devName.c_str());
}

// ---------------- USB 模式：BLE NUS 服务（可重复调用，改名后重建） ----------------
void usbNusBegin() {
  BLEDevice::init(g_devName.c_str());
  BLEDevice::setMTU(517);          // 关键：不设这里，App 怎么测都被卡在 23
  BLEDevice::setPower(ESP_PWR_LVL_P9);

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  BLEService* pNus = pServer->createService(BLEUUID(SERVICE_UUID));
  pRxChar = pNus->createCharacteristic(
      BLEUUID(CHARACTERISTIC_UUID_RX),
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  pRxChar->setCallbacks(new RxCallbacks());
  pTxChar = pNus->createCharacteristic(
      BLEUUID(CHARACTERISTIC_UUID_TX),
      BLECharacteristic::PROPERTY_NOTIFY);
  pTxChar->addDescriptor(new BLE2902());
  pNus->start();

  BLEAdvertising* pAdv = pServer->getAdvertising();
  pAdv->addServiceUUID(BLEUUID(SERVICE_UUID));
  pAdv->start();
  g_bleAppConnected = false;
  oldDeviceConnected = false;
  Serial.printf("[*] BLE \"%s\" 广播中（MTU 上限 517），等待 App 连接 ...\n", g_devName.c_str());
}

// ---------------- Arduino 入口 ----------------
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== ESP32-S3 双模式键盘 ===");

  cfgLoad();   // 先读 NVS：设备名 / MTU / 发送模式，后面 BLEDevice::init 要用

  // 1. 按键初始化 + 开机模式判断：按住任意一键 = 蓝牙 HID
  buttonsBegin();
  delay(50);   // 等引脚电平稳定
  g_mode = anyButtonPressed() ? MODE_BT : MODE_USB;
  Serial.printf("[*] 开机模式: %s\n", g_mode == MODE_BT ? "蓝牙 HID" : "USB HID");
  Serial.printf("[*] 按键接线: 上=GPIO%d 下=GPIO%d 左=GPIO%d 右=GPIO%d OK=GPIO%d\n",
                BTN_UP_PIN, BTN_DOWN_PIN, BTN_LEFT_PIN, BTN_RIGHT_PIN, BTN_OK_PIN);

  if (g_mode == MODE_USB) {
    // ---- USB HID 模式：USB HID + BLE NUS ----
    ledSet(0, 255, 0);   // 绿色常亮
    // ⚠️ 顺序敏感：Keyboard / Mouse 必须前两个，保证 Report ID 1/2 与前几版一致
    Keyboard.begin();
    Mouse.begin();
    Gamepad.begin();
    Remote.begin();
    USB.begin();
    Serial.println("[*] USB HID 复合设备已启动：键盘(1) + 鼠标(2) + 手柄(3) + 遥控器(4)");

    padInit();
    remoteInit();

    usbNusBegin();
  } else {
    // ---- 蓝牙 HID 模式：BLE HID 键鼠 ----
    ledShowBtPage(g_btPage);
    btHidBegin();
    Serial.println("[*] 蓝牙 HID 模式已启动（OK 键切换页面）");
  }
}

void loop() {
  // 改名后的广播重启：在 BLE 回调之外执行，避免在回调栈里 deinit
  if (g_bootRenameAt != 0 && millis() >= g_bootRenameAt) {
    g_bootRenameAt = 0;
    bleRestartAdvertising();
    return;   // 本轮不再做别的，让重启过程干净
  }

  if (g_mode == MODE_USB) {
    // 鼠标拆包步进：把累加的位移按 1ms 节奏切成小 HID 包送出（高回报率、跟手）
    mouseMovePump();

    // 手柄节拍：最多 50Hz，只发变化过的帧
    gamepadPump();

    // 后台打字：把待打缓冲里的内容按节奏打出去（不占 BLE 回调栈）
    typePumpOnce();
    // 打完腾出了空间，把因缓冲满而暂停的分片继续消费掉
    if (g_typeLen < TYPE_BUF_SIZE / 2) fragConsumeInOrder();

    // NUS 断线重连
    if (!g_bleAppConnected && oldDeviceConnected) {
      oldDeviceConnected = false;
      delay(300);
      pServer->startAdvertising();
      Serial.println("[*] 重新开始广播");
    }
    if (g_bleAppConnected && !oldDeviceConnected) oldDeviceConnected = true;

    // 接线排查：USB 模式下也扫按键，每 1 秒打印一次实时电平
    // （USB 模式下按键不触发任何动作，只用来对线）
    static uint32_t lastDump = 0;
    if (millis() - lastDump > 1000) {
      lastDump = millis();
      Serial.printf("[对线] 上=%d 下=%d 左=%d 右=%d OK=%d  (1=悬空 0=按下)\n",
                    digitalRead(BTN_UP_PIN),   digitalRead(BTN_DOWN_PIN),
                    digitalRead(BTN_LEFT_PIN), digitalRead(BTN_RIGHT_PIN),
                    digitalRead(BTN_OK_PIN));
    }
  } else {
    // 蓝牙模式：断线重广播 + 灯 + 按键
    if (!g_btConnected && oldDeviceConnected) {
      oldDeviceConnected = false;
      delay(300);
      pServer->startAdvertising();
      Serial.println("[*] 重新广播");
    }
    if (g_btConnected && !oldDeviceConnected) oldDeviceConnected = true;
    ledTask();

    // 按键扫描与分发
    BtnEvent ev;
    while (buttonsPoll(&ev)) {
      const char* allNames[] = {"上", "下", "左", "右", "OK"};
      Serial.printf("[按键] %s(GPIO%d) %s，按住 %ums\n",
                    allNames[ev.btn], g_btn[ev.btn].pin,
                    ev.pressed ? "按下" : "松开", ev.holdMs);
      if (ev.btn == BTN_OK) {
        if (ev.pressed) {   // OK 按下即切页面
          g_btPage = (BtPage)((g_btPage + 1) % 3);
          ledShowBtPage(g_btPage);
          Serial.printf("[OK] 页面 -> %u\n", g_btPage);
        }
      } else {
        onBtButton(ev);
      }
    }
  }
  // 循环让步：有鼠标/打字/手柄积压时不睡（让 1ms 步进与 50Hz 节拍真正生效），空闲时才睡。
  // 原来是固定 delay(2)，会把 1ms 节拍压成 500Hz 且带抖动 —— 手感上就是"掉帧"。
  if ((g_mvAccX != 0 || g_mvAccY != 0) || g_typeLen != 0 || g_padDirty) {
    yield();          // 让出 CPU 给 BLE 任务，但不下延时
  } else {
    delay(2);
  }
}
