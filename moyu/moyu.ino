/*
 * ============================================================
 *  ESP32 课间摸鱼遥控器 —— BLE 键鼠一体 · 三模式
 * ============================================================
 *
 *  ⚠️ 仅供个人学习使用，请遵守课堂纪律 :)
 *
 *  五个按键（接 GPIO，另一端接 GND）：
 *    上 / 下 / 左 / 右 / OK
 *
 *  模式（按 OK 循环切换，TX 灯每秒闪烁频率区分模式）：
 *    模式0 默认（灯灭）：上=↑ 下=↓ 左=空格→Win+D 右=Alt+F4
 *    模式1 媒体（1Hz） ：上=Shift++(音量+) 下=Shift+-(音量-) 左=← 右=→
 *    模式2 抖音（2Hz） ：上=Win+R→输网址→回车打开抖音网页版（只打开不切回）
 *
 *  模式2 速度公式（n = 按压秒数，>=1 才走公式；不足 1s 走默认）：
 *    打字间隔     = (n-1)*100 + 20 ms   （默认 20ms）
 *    窗口切换等待 = n * 1000 ms          （默认 1000ms）
 *    组合键       = 50 ms 固定
 *    打字前先切英文输入法（空按 Shift）
 * ============================================================
 */

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLE2902.h>
#include <string.h>

#include "BLEHidCombo.h"
#include "MoyuButtons.h"

// ==================== 用户可配置参数 ====================
#define DEVICE_NAME       "bear big cow 13"  // 蓝牙广播名
#define MANUFACTURER      "bear"             // 厂商名

#define BOOT_DELAY_MS     2500   // 连接后等待系统完成 HID 枚举

// ---- 模式2 抖音 ----
#define DOUYIN_URL        "https://www.douyin.com"  // 完整 URL，确保 Win+R 直接唤起浏览器
#define DY_PAGE_LOAD_MS   8000           // 按下后等网页加载的时间（脚本执行前置等待）

// ---- 多步骤动作间隔（线性缩放：W = holdMs / 10，Win时长 = W - 50） ----
#define W_DENOM           10     // W = holdMs / W_DENOM
#define WIN_HOLD_FLOOR_MS 30     // Win 按住时长下限

// ---- 方向键 ----
#define ARROW_HOLD_MS     40     // ↑/↓/←/→ 每次按住时长

// ---- 按键 ----
#define BTN_DEBOUNCE_MS   25

// ---- 模式指示灯（TX 灯） ----
// TX 灯由 CH340 驱动：串口有数据时才亮，GPIO 控制不了。
// 改用"打印字符"驱动：每到节拍打印一小串字符 → TX 灯闪一次。
#define LED_CHARS_PER_BLINK 40     // 每次闪烁打印的字符数（越多闪得越明显，40个≈3.5ms）
#define MODE_COUNT        3

// 全局灯状态变量：0=灭（不打印），500=每500ms打印一次=1Hz，250=每250ms=2Hz
static volatile uint32_t g_ledInterval = 0;

BLEServer*         pServer      = nullptr;
BLEHIDDevice*      pHid         = nullptr;
BLECharacteristic* pKbdReport   = nullptr;
BLECharacteristic* pMouseReport = nullptr;

volatile bool deviceConnected    = false;
bool          oldDeviceConnected = false;

static uint8_t g_mode = 0;          // 当前模式 0~2

// TX 灯闪烁用的数据缓冲（打印这些字符让 CH340 TX 灯亮一下）
static const char ledBlinkBuf[LED_CHARS_PER_BLINK] = {0};

// ---------------- 连接 / 配对回调 ----------------
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    deviceConnected = true;
    Serial.println("[+] 已连接");
  }

// ===== 连接参数优化：HID 设备要快连接间隔，抗干扰 + 低延迟 =====
// NimBLE(3.x默认栈) 重载签名不同，两套分开写
#if defined(CONFIG_NIMBLE_ENABLED)
  void onConnect(BLEServer* s, ble_gap_conn_desc* desc) override {
    deviceConnected = true;
    Serial.println("[+] 已连接 (NimBLE)");
    // min=6(7.5ms) max=12(15ms) latency=0 timeout=400(4s)
    s->requestConnParams(desc->conn_handle, 6, 12, 0, 400);
  }
#else
  void onConnect(BLEServer* s, esp_ble_gatts_cb_param_t* param) override {
    deviceConnected = true;
    Serial.println("[+] 已连接 (Bluedroid)");
    // min=6(7.5ms) max=12(15ms) latency=0 timeout=400(4s)
    s->updateConnParams(param->connect.remote_bda, 6, 12, 0, 400);
  }
#endif

  void onDisconnect(BLEServer* s) override {
    deviceConnected = false;
    Serial.println("[-] 已断开");
    delay(200);
    s->startAdvertising();   // 断开立刻重广播，不靠 loop（m2_up 阻塞期间 loop 跑不到）
  }
};

class SecurityCallbacks : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() override { return 123456; }
  void onPassKeyNotify(uint32_t pass_key) override {
    Serial.printf("[*] 配对秘钥: %06u\n", (unsigned)pass_key);
  }
  bool onSecurityRequest() override { return true; }
  bool onConfirmPIN(uint32_t pin) override { return true; }
#if defined(CONFIG_NIMBLE_ENABLED)
  bool onAuthorizationRequest(uint16_t connHandle, uint16_t attrHandle, bool isRead) override { return true; }
  void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
    Serial.println("[+] 配对完成");
  }
#else
  void onAuthenticationComplete(esp_ble_auth_cmpl_t cmpl) override {
    Serial.println(cmpl.success ? "[+] 配对完成" : "[-] 配对失败");
  }
#endif
};

// ---------------- HID 发送实现（BLEHidCombo.h 声明） ----------------
void hidKeyboardReport(uint8_t mods, uint8_t key) {
  if (!pKbdReport) return;
  uint8_t r[8] = { mods, 0, key, 0, 0, 0, 0, 0 };
  pKbdReport->setValue(r, sizeof(r));
  pKbdReport->notify();
}

void hidKeyboardRelease() {
  if (!pKbdReport) return;
  uint8_t r[8] = {0};
  pKbdReport->setValue(r, sizeof(r));
  pKbdReport->notify();
}

void hidMouseReport(uint8_t buttons, int8_t x, int8_t y, int8_t wheel) {
  if (!pMouseReport) return;
  uint8_t r[4] = { buttons, (uint8_t)x, (uint8_t)y, (uint8_t)wheel };
  pMouseReport->setValue(r, sizeof(r));
  pMouseReport->notify();
}

void hidMouseRelease() {
  hidMouseReport(0, 0, 0, 0);
}

// ---------------- 底层键盘动作 ----------------
static void tapKey(uint8_t mods, uint8_t key, uint32_t holdMs) {
  hidKeyboardReport(mods, key);
  delay(holdMs);
  hidKeyboardRelease();
  delay(20);
}

static void combo(uint8_t mods, uint8_t key, uint32_t holdMs) {
  hidKeyboardReport(mods, key);
  delay(holdMs);
  hidKeyboardRelease();
  delay(20);
}

// ---------------- 输入法切换（精简快速版） ----------------
// 单击 Shift ×2：微软拼音中英切换（最常见，命中即稳）
// Ctrl+Space：搜狗/QQ拼音兜底
// Win+Space 语言切换太慢且会弹浮窗，不再默认发；
// 跨设备兜底场景由用户长按（m2_down 手动切）。
static void imeToEnglish() {
  for (int i = 0; i < 2; i++) {              // 双击 Shift
    hidKeyboardReport(MOD_LSHIFT, 0);
    delay(60);
    hidKeyboardRelease();
    delay(120);
  }
  // Ctrl+Space 一次
  hidKeyboardReport(MOD_LCTRL, KC_SPACE);
  delay(40);
  hidKeyboardRelease();
  delay(120);
}

// 兼容旧调用名
static void tapMods(uint8_t mods) {
  if (mods == MOD_LSHIFT) { imeToEnglish(); return; }
  // 其它修饰键：维持原空按逻辑
  for (int i = 0; i < 2; i++) {
    hidKeyboardReport(mods, 0);
    delay(90);
    hidKeyboardRelease();
    delay(150);
  }
  delay(60);
}

// 逐字打字（可指定每字符间隔）
static void typeText(const char* text, uint32_t charDelayMs) {
  for (size_t i = 0; i < strlen(text); i++) {
    char c = text[i];
    if (c >= 'a' && c <= 'z')      tapKey(MOD_NONE, 0x04 + (c - 'a'), 10);
    else if (c >= 'A' && c <= 'Z') tapKey(MOD_LSHIFT, 0x04 + (c - 'A'), 10);
    else if (c >= '1' && c <= '9') tapKey(MOD_NONE, 0x1E + (c - '1'), 10);
    else if (c == '0')             tapKey(MOD_NONE, 0x27, 10);
    else if (c == '.')             tapKey(MOD_NONE, 0x37, 10);
    else if (c == '/')             tapKey(MOD_NONE, 0x38, 10);
    else if (c == '-')             tapKey(MOD_NONE, 0x2D, 10);
    else if (c == ':')             tapKey(MOD_LSHIFT, 0x33, 10);
    delay(charDelayMs);
  }
}

// ---------------- 键码表 ----------------
#define KC_UP     0x52
#define KC_DOWN   0x51
#define KC_LEFT   0x50
#define KC_RIGHT  0x4F
#define KC_EQUAL  0x2E   // =/+ 键
#define KC_MINUS  0x2D   // -/_ 键
#define KC_R      0x15
#define KC_TAB    0x2B
#define KC_SPACE  0x2C
#define KC_D      0x07
#define KC_F4     0x3D
#define KC_ENTER  0x28

// ---------------- 模式0 动作 ----------------
static void m0_up()   { tapKey(MOD_NONE, KC_UP,   ARROW_HOLD_MS); }
static void m0_down() { tapKey(MOD_NONE, KC_DOWN, ARROW_HOLD_MS); }
static void m0_left(uint32_t hold) {
  uint32_t w = hold / W_DENOM;
  uint32_t winHold = (w > 50) ? (w - 50) : WIN_HOLD_FLOOR_MS;
  Serial.printf("[M0-L] hold=%ums -> W=%ums win=%ums\n", hold, w, winHold);
  tapKey(MOD_NONE, KC_SPACE, w);          // 空格暂停视频
  delay(w);
  combo(MOD_LGUI, KC_D, winHold);         // Win+D 回桌面
}
static void m0_right() { combo(MOD_LALT, KC_F4, 60); }

// ---------------- 模式1（媒体）动作 ----------------
static void m1_up()   { combo(MOD_LSHIFT, KC_EQUAL, 50); }        // Shift+= 即 +（音量+）
static void m1_down() { tapKey(MOD_LSHIFT, KC_MINUS, 50); }       // Shift+- 即 _（音量-）
static void m1_left() { tapKey(MOD_NONE, KC_LEFT,  ARROW_HOLD_MS); }
static void m1_right(){ tapKey(MOD_NONE, KC_RIGHT, ARROW_HOLD_MS); }

// ---------------- 模式2 动作：打开抖音网页版 ----------------
// n = 按压秒数。不足 1s 不走公式，进默认间隔（打字 10ms / 窗口等待 500ms）
//   公式（n >= 1）：
//   打字间隔     = (n-1)*100 + 10 ms
//   窗口切换等待 = (n-1)*500 + 500 ms
//   组合键       = 50 ms 固定
//   打字前先切英文输入法（Shift×2 + Ctrl+Space，约 0.6s）
//   Enter 在 URL 打完后自动发（KC_ENTER）
static void m2_up(uint32_t hold) {
  uint32_t n = hold / 1000;
  uint32_t charDelay, winWait;
  if (n >= 1) {                              // >=1s 走公式
    charDelay = (n - 1) * 100 + 10;          // 打字间隔
    winWait   = (n - 1) * 500 + 500;         // 窗口切换等待
  } else {                                   // 不足 1s：默认间隔
    charDelay = 10;
    winWait   = 500;
  }

  Serial.printf("[M2-UP] hold=%ums n=%us -> 打字间隔=%ums 窗口等待=%ums\n",
                hold, n, charDelay, winWait);

  imeToEnglish();                            // 切英文输入法（Shift×2 + Ctrl+Space）
  combo(MOD_LGUI, KC_R, 50);                 // Win+R（组合键 50ms 固定）
  delay(winWait);                            // 等运行框弹出（窗口等待）
  imeToEnglish();                            // 再切一次：运行框焦点变化可能重置输入法
  typeText(DOUYIN_URL, charDelay);           // 打完整 URL（Win+R 识别 http:// 才会走浏览器）
  delay(150);
  // 连发 3 次回车：第一次启动搜索，其余兜底（输入法吞键/系统丢键时保证执行）
  tapKey(MOD_NONE, KC_ENTER, 30);
  delay(200);
  tapKey(MOD_NONE, KC_ENTER, 30);
  delay(200);
  tapKey(MOD_NONE, KC_ENTER, 30);

  // 等 5 秒网页加载，然后点一下屏幕中心：
  // 抖音网页版首次会弹登录/年龄提示遮罩，点空白处关掉，顺便开始播放
  Serial.println("[M2-UP] 等 5s 页面加载 ...");
  delay(5000);
  mouseClickCenter();
  Serial.println("[M2-UP] 抖音打开中（已点屏幕中心，不切回）");
}

// ---------------- 屏幕中心点击（BLE HID 绝对/相对坐标） ----------------
// BLE HID 鼠标是"相对位移"报表，没有绝对坐标，不知道光标在哪。
// 策略：先把光标拖回屏幕左上角原点（大幅负位移，撞墙即停），
// 再正向走到屏幕中心，然后左键单击。
// 步数按 1920x1080 估：X 走 960，Y 走 540，每步 127。
static void mouseClickCenter() {
  if (!pMouseReport) return;

  // 1. 光标归零：向左上猛撞 3 轮（每轮 X-127 Y-127），确保到 (0,0)
  for (int i = 0; i < 3; i++) {
    hidMouseReport(0, -127, -127, 0);
    delay(15);
  }
  hidMouseReport(0, 0, 0, 0);
  delay(30);

  // 2. 从 (0,0) 走到中心 (960, 540)
  int8_t sx = 127, sy = 127;
  for (int x = 0; x < 960; x += sx) hidMouseReport(0, sx, 0, 0), delay(6);
  for (int y = 0; y < 540; y += sy) hidMouseReport(0, 0, sy, 0), delay(6);
  hidMouseReport(0, 0, 0, 0);
  delay(50);

  // 3. 左键单击（按下 40ms 再松开）
  hidMouseReport(0x01, 0, 0, 0);   // bit0 = 左键
  delay(40);
  hidMouseReport(0, 0, 0, 0);
  delay(30);
}

static void m2_down(uint32_t hold) { (void)hold; imeToEnglish(); }       // 切输入法
static void m2_left()  { combo(MOD_LALT, KC_TAB, 50); }                  // 切回窗口
static void m2_right() { combo(MOD_LALT, KC_F4, 50); }                   // 关当前窗口

// ---------------- 模式管理 ----------------
// 真循环：0 → 1 → 2 → 0 → 1 → 2 ...
// 灯 interval 集中在这里更新（唯一写入点），动作分发只判断 g_mode 的值
static void actionOk() {
  g_mode = (g_mode + 1) % MODE_COUNT;

  if      (g_mode == 0) g_ledInterval = 0;    // 默认：不打印，灯灭
  else if (g_mode == 1) g_ledInterval = 500;  // 媒体：每500ms闪 = 1Hz
  else if (g_mode == 2) g_ledInterval = 250;  // 抖音：每250ms闪 = 2Hz

  Serial.printf("[OK] 模式 -> %u\n", g_mode);
}

// ---------------- TX 灯：打印驱动闪烁 ----------------
// CH340 的 TX 灯只跟串口数据走，GPIO 控制不了。
// 维护全局变量 g_ledInterval（0=灭 500=1Hz 250=2Hz），
// 到节拍就打印一串字符 → TX 灯闪一次。setMode() 是唯一写入点。
static void ledTask() {
  static uint32_t lastBlink = 0;

  if (g_ledInterval == 0) return;            // 模式0：不打印，灯灭

  uint32_t now = millis();
  if (now - lastBlink >= g_ledInterval) {
    lastBlink = now;
    Serial.write(ledBlinkBuf, LED_CHARS_PER_BLINK);   // TX 灯闪
    Serial.flush();                                   // 立刻发出，闪得干脆
  }
}

// ---------------- 事件处理 ----------------
static void onButton(const BtnEvent& ev) {
  const char* names[] = {"上","下","左","右","OK"};

  // OK 任何时候都响应切换（按下即切，不等松开）
  if (ev.btn == BTN_OK) {
    if (ev.pressed) {
      actionOk();
      Serial.printf("[%s] 切换模式 (当前=%u)\n", names[ev.btn], g_mode);
    }
    return;
  }

  if (ev.pressed) {
    Serial.printf("[M%u][%s] 按下\n", g_mode, names[ev.btn]);
    return;   // 动作统一在松开时执行（保证能测到完整按住时长）
  }

  // 松开
  uint32_t hold = ev.holdMs;
  if (g_mode == 0) {                        // ---- 模式0：默认 ----
    if      (ev.btn == BTN_UP)    m0_up();
    else if (ev.btn == BTN_DOWN)  m0_down();
    else if (ev.btn == BTN_LEFT)  m0_left(hold);
    else if (ev.btn == BTN_RIGHT) m0_right();
  }
  else if (g_mode == 1) {                   // ---- 模式1：媒体 ----
    if      (ev.btn == BTN_UP)    m1_up();
    else if (ev.btn == BTN_DOWN)  m1_down();
    else if (ev.btn == BTN_LEFT)  m1_left();
    else if (ev.btn == BTN_RIGHT) m1_right();
  }
  else if (g_mode == 2) {                   // ---- 模式2：抖音 ----
    if      (ev.btn == BTN_UP)    m2_up(hold);
    else if (ev.btn == BTN_DOWN)  m2_down(hold);
    else if (ev.btn == BTN_LEFT)  m2_left();
    else if (ev.btn == BTN_RIGHT) m2_right();
  }
}

// ---------------- Arduino 入口 ----------------
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== ESP32 课间摸鱼遥控器 v6 (三模式+抗干扰) ===");
  Serial.printf("设备名: %s | 厂商: %s\n", DEVICE_NAME, MANUFACTURER);
  Serial.println("模式: 0=默认(灯灭) 1=媒体(1Hz) 2=抖音(2Hz) | TX灯闪烁频率=模式(打印驱动)");

  buttonsBegin();

  BLEDevice::init(DEVICE_NAME);

  // ===== 抗干扰/防丢包优化 =====
  // 1. 发射功率拉满：+9dBm，芯片最高档
  BLEDevice::setPower(ESP_PWR_LVL_P9);

  // 2. MTU 拉大，减少 HID 报文分片重传开销
  BLEDevice::setMTU(128);

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  // 4. 断开后自动重新广播（库内 m_advertiseOnDisconnect 双保险，
  //    即使回调里的 startAdvertising 因时序没跑，这里也会兜底）
  //    注意：必须在 createServer() 之后调用，pServer 为 null 时会崩！
  pServer->advertiseOnDisconnect(true);

  pHid = new BLEHIDDevice(pServer);

  pKbdReport   = pHid->inputReport(REPORT_ID_KEYBOARD);
  pMouseReport = pHid->inputReport(REPORT_ID_MOUSE);
  pHid->reportMap((uint8_t*)HID_REPORT_MAP, sizeof(HID_REPORT_MAP));
  pHid->manufacturer()->setValue(MANUFACTURER);
  pHid->pnp(0x01, 0xE502, 0xBB13, 0x0110);
  pHid->hidInfo(0x00, 0x01);
  pHid->setBatteryLevel(80);

  pHid->startServices();

  BLEAdvertising* pAdv = pServer->getAdvertising();
  pAdv->setAppearance(HID_KEYBOARD);
  pAdv->addServiceUUID(BLEUUID((uint16_t)0x1812));

  // 3. 广播间隔收紧（单位0.625ms）：默认 0x20~0x40(20~40ms) 改为
  //    0x20~0x30(20~30ms)，回连更快、广播包被同频干扰打断的概率更低
  pAdv->setMinInterval(0x20);
  pAdv->setMaxInterval(0x30);

  BLEDevice::setSecurityCallbacks(new SecurityCallbacks());

  pAdv->start();
  Serial.println("[*] 广播中，等待连接 ...");
}

void loop() {
  // 断线重连广播
  if (!deviceConnected && oldDeviceConnected) {
    oldDeviceConnected = false;
    delay(300);
    pServer->startAdvertising();
    Serial.println("[*] 重新广播");
  }
  if (deviceConnected && !oldDeviceConnected) {
    oldDeviceConnected = true;
    delay(BOOT_DELAY_MS);
    Serial.println("[*] HID 就绪");
  }

  // 按键扫描与事件分发（while 排空，防止连按丢事件）
  // OK 切模式在任何连接状态下都走 onButton，无需分支
  BtnEvent ev;
  while (buttonsPoll(&ev)) {
    onButton(ev);
  }

  ledTask();
}
