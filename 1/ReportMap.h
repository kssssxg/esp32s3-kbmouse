/*
 * ============================================================
 *  REPORT_MAP / REPORT —— 标准 USB HID 键盘报表描述符
 * ============================================================
 *
 *  8 字节 boot keyboard 报表布局：
 *    byte0 = 修饰键位图（Ctrl/Shift/Alt/GUI）
 *    byte1 = 保留位（必须为 0）
 *    byte2~7 = 普通键码（最多 6 键同时按住）
 * ============================================================
 */

#ifndef BLE_KEYBOARD_REPORT_H
#define BLE_KEYBOARD_REPORT_H

// 标准 HID 键盘报表描述符（8 字节 boot protocol）
static const uint8_t REPORT_MAP[] = {
  0x05, 0x01,        // Usage Page (Generic Desktop)
  0x09, 0x06,        // Usage (Keyboard)
  0xA1, 0x01,        // Collection (Application)
  0x85, 0x01,        //   Report ID (1)
  0x05, 0x07,        //   Usage Page (Key Codes)
  0x19, 0xE0,        //   Usage Minimum (224)
  0x29, 0xE7,        //   Usage Maximum (231)
  0x15, 0x00,        //   Logical Minimum (0)
  0x25, 0x01,        //   Logical Maximum (1)
  0x75, 0x01,        //   Report Size (1)
  0x95, 0x08,        //   Report Count (8)
  0x81, 0x02,        //   Input (Data, Variable, Absolute) - 修饰键
  0x95, 0x01,        //   Report Count (1)
  0x75, 0x08,        //   Report Size (8)
  0x81, 0x01,        //   Input (Constant) - 保留位
  0x95, 0x06,        //   Report Count (6)
  0x75, 0x08,        //   Report Size (8)
  0x15, 0x00,        //   Logical Minimum (0)
  0x25, 0x65,        //   Logical Maximum (101)
  0x05, 0x07,        //   Usage Page (Key Codes)
  0x19, 0x00,        //   Usage Minimum (0)
  0x29, 0x65,        //   Usage Maximum (101)
  0x81, 0x00,        //   Input (Data, Array) - 普通键码
  0x05, 0x08,        //   Usage Page (LEDs)
  0x19, 0x01,        //   Usage Minimum (1)
  0x29, 0x05,        //   Usage Maximum (5)
  0x95, 0x05,        //   Report Count (5)
  0x75, 0x01,        //   Report Size (1)
  0x91, 0x02,        //   Output (Data, Variable, Absolute) - LED
  0x95, 0x01,        //   Report Count (1)
  0x75, 0x03,        //   Report Size (3)
  0x91, 0x01,        //   Output (Constant)
  0xC0               // End Collection
};

#define KEYBOARD_REPORT_ID   1
#define KEYBOARD_REPORT_MAP  REPORT_MAP

#endif
