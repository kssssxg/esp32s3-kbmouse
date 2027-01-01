/*
 * MoyuButtons.h —— 5 路按键扫描（消抖）+ 按压时长测量
 *
 * 接线：按键一端接 GPIO，另一端接 GND（INPUT_PULLUP，按下=LOW）
 */
#ifndef MOYU_BUTTONS_H
#define MOYU_BUTTONS_H

#include <Arduino.h>
#include <stdint.h>

// ---- 按键引脚（可按实际接线在 .ino include 前覆盖） ----
#ifndef BTN_UP_PIN
#define BTN_UP_PIN    32
#endif
#ifndef BTN_DOWN_PIN
#define BTN_DOWN_PIN  33
#endif
#ifndef BTN_LEFT_PIN
#define BTN_LEFT_PIN  25
#endif
#ifndef BTN_RIGHT_PIN
#define BTN_RIGHT_PIN 26
#endif
#ifndef BTN_OK_PIN
#define BTN_OK_PIN    27
#endif

#ifndef BTN_DEBOUNCE_MS
#define BTN_DEBOUNCE_MS 25   // 消抖时间
#endif

// ---- 按键编号 ----
enum BtnId : uint8_t {
  BTN_UP = 0,
  BTN_DOWN,
  BTN_LEFT,
  BTN_RIGHT,
  BTN_OK,
  BTN_COUNT
};

// ---- 按键事件 ----
struct BtnEvent {
  bool     pressed;      // true=刚按下 false=刚松开
  BtnId    btn;
  uint32_t holdMs;       // 松开时=总按住时长；按下时=0
};

// ---- 内部状态 ----
struct BtnState {
  uint8_t  pin;
  bool     rawDown;      // 消抖后确认的电平状态
  bool     reported;     // 是否已上报"按下"
  uint32_t downAt;       // 按下时刻
  bool     candLevel;    // 候选新状态（去抖确认中）
  uint32_t candAt;       // 候选开始时刻，0=无候选
};

static BtnState g_btn[BTN_COUNT];

static void buttonsBegin() {
  const uint8_t pins[BTN_COUNT] = { BTN_UP_PIN, BTN_DOWN_PIN, BTN_LEFT_PIN, BTN_RIGHT_PIN, BTN_OK_PIN };
  for (int i = 0; i < BTN_COUNT; i++) {
    g_btn[i].pin       = pins[i];
    g_btn[i].rawDown   = false;
    g_btn[i].reported  = false;
    g_btn[i].downAt    = 0;
    g_btn[i].candLevel = false;
    g_btn[i].candAt    = 0;
    pinMode(pins[i], INPUT_PULLUP);
  }
}

// 扫描所有按键，产生事件返回 true；每 loop() 调用：
// while (buttonsPoll(&ev)) { handle(ev); }
//
// 消抖算法（经典"稳定确认"式，不丢事件）：
//   - 读到电平与已确认状态不同 -> 记为"候选新状态"
//   - 候选状态必须连续稳定满 BTN_DEBOUNCE_MS 才真正确认并产生事件
//   - 候选期间电平又变回去 -> 撤销候选，恢复计时
static bool buttonsPoll(BtnEvent* ev) {
  const uint32_t now = millis();

  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    BtnState& b = g_btn[i];
    bool level = (digitalRead(b.pin) == LOW);   // 按下=LOW

    if (level == b.rawDown) continue;           // 与已确认状态一致，无事

    // 电平与已确认状态不同
    if (b.candAt == 0 || level != b.candLevel) {
      b.candLevel = level;                      // 新候选，开始计时
      b.candAt    = now;
      continue;
    }
    if (now - b.candAt < BTN_DEBOUNCE_MS) continue;  // 候选未稳定

    // 候选稳定满消抖时间 -> 确认状态翻转，产生事件
    b.rawDown = level;
    b.candAt  = 0;
    if (level) {
      b.downAt = now;
      ev->pressed = true;  ev->btn = (BtnId)i;  ev->holdMs = 0;
      b.reported  = true;
      return true;
    } else {
      if (b.reported) {
        ev->pressed = false; ev->btn = (BtnId)i; ev->holdMs = now - b.downAt;
        b.reported  = false;
        return true;
      }
    }
  }
  return false;
}

// 某键当前是否按着
static bool buttonDown(BtnId id) { return g_btn[id].rawDown; }

// 某键已按住多久（未按返回0）
static uint32_t buttonHoldMs(BtnId id) {
  return g_btn[id].rawDown ? (millis() - g_btn[id].downAt) : 0;
}

#endif // MOYU_BUTTONS_H
