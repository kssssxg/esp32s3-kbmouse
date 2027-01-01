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
  bool     rawDown;      // 消抖后的电平状态
  bool     reported;     // 是否已上报"按下"
  uint32_t downAt;       // 按下时刻
  uint32_t lastChange;   // 上次电平跳变时刻
};

static BtnState g_btn[BTN_COUNT];

static void buttonsBegin() {
  const uint8_t pins[BTN_COUNT] = { BTN_UP_PIN, BTN_DOWN_PIN, BTN_LEFT_PIN, BTN_RIGHT_PIN, BTN_OK_PIN };
  for (int i = 0; i < BTN_COUNT; i++) {
    g_btn[i].pin        = pins[i];
    g_btn[i].rawDown    = false;
    g_btn[i].reported   = false;
    g_btn[i].downAt     = 0;
    g_btn[i].lastChange = millis();
    pinMode(pins[i], INPUT_PULLUP);
  }
}

// 扫描所有按键，产生事件返回 true；每 loop() 调一次
static bool buttonsPoll(BtnEvent* ev) {
  static uint8_t scan = 0;
  const uint32_t now = millis();

  // 每次调用只扫一个键，五路轮流，等效 ~每键每 5ms 扫描一次
  BtnState& b = g_btn[scan];
  uint8_t idx = scan;
  scan = (scan + 1) % BTN_COUNT;

  bool level = (digitalRead(b.pin) == LOW);   // 按下=LOW
  if (level != b.rawDown) {
    if (now - b.lastChange >= BTN_DEBOUNCE_MS) {
      b.rawDown    = level;
      b.lastChange = now;
      if (level) {
        b.downAt = now;
        ev->pressed = true;  ev->btn = (BtnId)idx;  ev->holdMs = 0;
        b.reported  = true;
        return true;
      } else {
        if (b.reported) {
          ev->pressed = false; ev->btn = (BtnId)idx; ev->holdMs = now - b.downAt;
          b.reported  = false;
          return true;
        }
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
