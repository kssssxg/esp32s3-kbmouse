/*
 * ============================================================
 *  ESP32 按键测试固件 —— moyu 项目用
 * ============================================================
 *
 *  仅测试 5 个按键接线是否正确，不用蓝牙。
 *  串口 115200 打印：按下/松开事件 + 按住时长。
 *
 *  测完把 moyu.ino 重新烧回去即可。
 * ============================================================
 */

#include <Arduino.h>
#include "MoyuButtons.h"

static const char* NAMES[] = {"上", "下", "左", "右", "OK"};

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== ESP32 按键测试 ===");
  Serial.printf("引脚: 上=%d 下=%d 左=%d 右=%d OK=%d\n",
                BTN_UP_PIN, BTN_DOWN_PIN, BTN_LEFT_PIN, BTN_RIGHT_PIN, BTN_OK_PIN);
  Serial.println("按下一个键看串口输出，没反应的键就是接线问题\n");

  buttonsBegin();
}

void loop() {
  BtnEvent ev;
  if (buttonsPoll(&ev)) {
    if (ev.pressed) {
      Serial.printf("[%s] 按下 (GPIO%d = LOW)\n", NAMES[ev.btn], g_btn[ev.btn].pin);
    } else {
      Serial.printf("[%s] 松开，按住 %u ms\n", NAMES[ev.btn], ev.holdMs);
    }
  }

  // 兜底：每 2 秒打印一次所有键的实时电平，方便排查
  static uint32_t lastDump = 0;
  if (millis() - lastDump > 2000) {
    lastDump = millis();
    Serial.printf("电平: 上=%d 下=%d 左=%d 右=%d OK=%d  (1=空闲 0=按下)\n",
      digitalRead(BTN_UP_PIN),   digitalRead(BTN_DOWN_PIN),
      digitalRead(BTN_LEFT_PIN), digitalRead(BTN_RIGHT_PIN),
      digitalRead(BTN_OK_PIN));
  }
}
