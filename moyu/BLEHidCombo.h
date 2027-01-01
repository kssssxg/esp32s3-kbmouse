/*
 * BLEHidCombo.h —— BLE HID 键盘+鼠标(滚轮)复合设备
 * Report ID 1 = 键盘（8字节标准 boot keyboard）
 * Report ID 2 = 鼠标（3按键 + X/Y + 滚轮）
 */
#ifndef BLE_HID_COMBO_H
#define BLE_HID_COMBO_H

#include <Arduino.h>
#include <stdint.h>

// ==================== 键码（USB HID Usage ID） ====================
#define KC_LGUI      0xE3
#define KC_SPACE     0x2C
#define KC_D         0x07
#define KC_F4        0x3D

// 修饰键位掩码（键盘报表第 1 字节）
#define MOD_NONE    0x00
#define MOD_LCTRL   0x01
#define MOD_LSHIFT  0x02
#define MOD_LALT    0x04
#define MOD_LGUI    0x08
#define MOD_RALT    0x40

#define REPORT_ID_KEYBOARD 0x01
#define REPORT_ID_MOUSE    0x02

// 键盘外观码
#ifndef HID_KEYBOARD
#define HID_KEYBOARD 0x03C1
#endif

// ==================== HID 报告描述符 ====================
// Collection 1: 键盘（Report ID 1），Collection 2: 鼠标（Report ID 2）
static const uint8_t HID_REPORT_MAP[] = {
  // ---------- 键盘 ----------
  0x05, 0x01,        // Usage Page (Generic Desktop)
  0x09, 0x06,        // Usage (Keyboard)
  0xA1, 0x01,        // Collection (Application)
  0x85, REPORT_ID_KEYBOARD,  //   Report ID (1)

  0x05, 0x07,        //   Usage Page (Key Codes)
  0x19, 0xE0,        //   Usage Min (224) 左Ctrl
  0x29, 0xE7,        //   Usage Max (231) 右GUI
  0x15, 0x00,        //   Logical Min (0)
  0x25, 0x01,        //   Logical Max (1)
  0x75, 0x01,        //   Report Size (1)
  0x95, 0x08,        //   Report Count (8)
  0x81, 0x02,        //   Input (Data,Var,Abs) 修饰键

  0x75, 0x08,        //   Report Size (8)
  0x95, 0x01,        //   Report Count (1)
  0x81, 0x01,        //   Input (Const) 保留字节

  0x75, 0x08,        //   Report Size (8)
  0x95, 0x06,        //   Report Count (6)
  0x15, 0x00,        //   Logical Min (0)
  0x25, 0x65,        //   Logical Max (101)
  0x05, 0x07,        //   Usage Page (Key Codes)
  0x19, 0x00,        //   Usage Min (0)
  0x29, 0x65,        //   Usage Max (101)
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
  0x19, 0x01,        //     Usage Min (1)
  0x29, 0x03,        //     Usage Max (3)
  0x15, 0x00,        //     Logical Min (0)
  0x25, 0x01,        //     Logical Max (1)
  0x75, 0x01,        //     Report Size (1)
  0x95, 0x03,        //     Report Count (3)
  0x81, 0x02,        //     Input (Data,Var,Abs) 3个按键
  0x95, 0x05,        //     Report Count (5)
  0x81, 0x03,        //     Input (Const) 填充5bit

  0x05, 0x01,        //     Usage Page (Generic Desktop)
  0x09, 0x30,        //     Usage (X)
  0x09, 0x31,        //     Usage (Y)
  0x15, 0x81,        //     Logical Min (-127)
  0x25, 0x7F,        //     Logical Max (127)
  0x75, 0x08,        //     Report Size (8)
  0x95, 0x02,        //     Report Count (2)
  0x81, 0x06,        //     Input (Data,Var,Rel) X/Y

  0x09, 0x38,        //     Usage (Wheel)
  0x15, 0x81,        //     Logical Min (-127)
  0x25, 0x7F,        //     Logical Max (127)
  0x75, 0x08,        //     Report Size (8)
  0x95, 0x01,        //     Report Count (1)
  0x81, 0x06,        //     Input (Data,Var,Rel) 滚轮

  0xC0,              //   End Collection
  0xC0               // End Collection
};

// ==================== 发送函数（在 .ino 中实现） ====================
// 键盘报表：byte0=修饰键, byte1=保留, byte2~7=键码
void hidKeyboardReport(uint8_t mods, uint8_t key);
void hidKeyboardRelease();
// 鼠标报表：buttons bit0左键 bit1右键 bit2中键；wheel 负=上滚 正=下滚
void hidMouseReport(uint8_t buttons, int8_t x, int8_t y, int8_t wheel);
void hidMouseRelease();

#endif // BLE_HID_COMBO_H
