/*
 * ============================================================
 *  GamepadReport.h —— 游戏手柄 HID 报表描述符（Xbox 360 兼容风格）
 * ============================================================
 *
 *  与 ReportMap.h 同一套写法：纯 static const uint8_t，零依赖。
 *  只被 1.ino 的 HID_REPORT_MAP[] 拼接使用（先键盘、后鼠标、再手柄、最后遥控器）。
 *
 *  ⚠️ Report ID 3：1=键盘 2=鼠标 3=手柄 4=遥控器，顺序不能乱。
 *
 *  【16 字节报表布局】（App / H5 与固件共用这一张表）
 *    byte0 = X    左摇杆横轴   0..255（128 = 中位）
 *    byte1 = Y    左摇杆纵轴   0..255（128 = 中位，0 = 最上）
 *    byte2 = Z    右摇杆横轴   0..255（128 = 中位）
 *    byte3 = Rz   右摇杆纵轴   0..255（128 = 中位）
 *    byte4 = 十字键 + 填充
 *            bit0..3 = Hat switch  0..7 八向，8 = 中位（Null），9..15 保留
 *            bit4..7 = 填充（必须 0）
 *    byte5..6 = 按钮位图（小端 16 位，实际只用到低 12 位）
 *            bit0  = A       bit6  = LB
 *            bit1  = B       bit7  = RB
 *            bit2  = X       bit8  = Back
 *            bit3  = Y       bit9  = Start
 *            bit4  = LS 按下 bit10 = Guide
 *            bit5  = RS 按下 bit11 = 保留
 *    byte7 = Rx   左扳机 LT 0..255（0 = 松开）
 *    byte8 = Ry   右扳机 RT 0..255（0 = 松开）
 *
 *  【为什么不是 XInput】
 *    这是标准 HID 手柄，Windows 识别成「HID-compliant game controller」，
 *    joy.cpl / Linux evdev / Android 输入层都免驱可用；
 *    XInput（Xbox 专属协议）需要微软签名驱动，本板不做。
 * ============================================================
 */

#ifndef ESPKB_GAMEPAD_REPORT_H
#define ESPKB_GAMEPAD_REPORT_H

#include <stdint.h>

#define GAMEPAD_REPORT_ID   0x03
#define GAMEPAD_REPORT_LEN  9      // 见上表 byte0..byte8
// ---- 按钮位（与 byte5..6 的位图一一对应）----
#define PAD_BTN_A       0
#define PAD_BTN_B       1
#define PAD_BTN_X       2
#define PAD_BTN_Y       3
#define PAD_BTN_LS      4   // 左摇杆按下
#define PAD_BTN_RS      5   // 右摇杆按下
#define PAD_BTN_LB      6
#define PAD_BTN_RB      7
#define PAD_BTN_BACK    8
#define PAD_BTN_START   9
#define PAD_BTN_GUIDE   10
#define PAD_BTN_COUNT   12

// ---- 十字键（Hat switch）----
#define PAD_HAT_UP         0
#define PAD_HAT_UP_RIGHT   1
#define PAD_HAT_RIGHT      2
#define PAD_HAT_DOWN_RIGHT 3
#define PAD_HAT_DOWN       4
#define PAD_HAT_DOWN_LEFT  5
#define PAD_HAT_LEFT       6
#define PAD_HAT_UP_LEFT    7
#define PAD_HAT_CENTER     8   // Null state = 没按方向键

// ---- 摇杆中位 ----
#define PAD_AXIS_CENTER  128

static const uint8_t GAMEPAD_REPORT_MAP[] = {
  // ---------- 游戏手柄 ----------
  0x05, 0x01,                    // Usage Page (Generic Desktop)
  0x09, 0x05,                    // Usage (Game Pad)
  0xA1, 0x01,                    // Collection (Application)
  0x85, GAMEPAD_REPORT_ID,       //   Report ID (3)

  // ---- 四个摇杆轴 ----
  //   ⚠️ 不要写成 0x09,0x30, 0x09,0x31, 0x09,0x32, 0x09,0x35
  //   那样的"多 usage + 单 Input"在 3.3.12 的 HID 解析器里会被当成
  //   Usage Min/Max 区间展开，字节长度直接错乱。四个轴必须各写一段。
  //   —— 与 ReportMapBody.h 的 GAMEPAD_REPORT_MAP_BYTES 保持一致 ----
  0x05, 0x01,                    //   Usage Page (Generic Desktop)
  0x09, 0x30,                    //   Usage (X)   左摇杆横
  0x15, 0x00,                    //   Logical Minimum (0)
  0x26, 0xFF, 0x00,              //   Logical Maximum (255)
  0x75, 0x08,                    //   Report Size (8)
  0x95, 0x01,                    //   Report Count (1)
  0x81, 0x02,                    //   Input (Data,Var,Abs)

  0x05, 0x01,                    //   Usage Page (Generic Desktop)
  0x09, 0x31,                    //   Usage (Y)   左摇杆纵
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,

  0x05, 0x01,                    //   Usage Page (Generic Desktop)
  0x09, 0x32,                    //   Usage (Z)   右摇杆横
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,

  0x05, 0x01,                    //   Usage Page (Generic Desktop)
  0x09, 0x35,                    //   Usage (Rz)  右摇杆纵
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,

  // ---- 十字键：先 4 bit 填充，再 4 bit Hat（Null = 8 表示没按）----
  0x15, 0x00,                    //   Logical Minimum (0)
  0x25, 0x07,                    //   Logical Maximum (7)
  0x75, 0x04,                    //   Report Size (4)
  0x95, 0x01,                    //   Report Count (1)
  0x81, 0x03,                    //   Input (Const) 填充
  0x35, 0x00,                    //   Physical Minimum (0)
  0x46, 0x3B, 0x01,              //   Physical Maximum (315)
  0x65, 0x14,                    //   Unit (Eng Rot: Degree)
  0x09, 0x39,                    //   Usage (Hat switch)
  0x75, 0x04,                    //   Report Size (4)
  0x95, 0x01,                    //   Report Count (1)
  0x81, 0x42,                    //   Input (Data,Var,Abs,Null)
  0x65, 0x00,                    //   Unit (None)

  // ---- 12 个按钮 + 4 bit 填充（凑成 2 字节）----
  0x05, 0x09,                    //   Usage Page (Button)
  0x19, 0x01,                    //   Usage Minimum (1)
  0x29, 0x0C,                    //   Usage Maximum (12)
  0x15, 0x00,                    //   Logical Minimum (0)
  0x25, 0x01,                    //   Logical Maximum (1)
  0x75, 0x01,                    //   Report Size (1)
  0x95, 0x0C,                    //   Report Count (12)
  0x81, 0x02,                    //   Input (Data,Var,Abs)
  0x75, 0x04,                    //   Report Size (4)
  0x95, 0x01,                    //   Report Count (1)
  0x81, 0x03,                    //   Input (Const) 填充

  // ---- 两个扳机 ----
  0x05, 0x01,                    //   Usage Page (Generic Desktop)
  0x09, 0x33,                    //   Usage (Rx)  左扳机 LT
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,

  0x05, 0x01,                    //   Usage Page (Generic Desktop)
  0x09, 0x34,                    //   Usage (Ry)  右扳机 RT
  0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,

  0xC0                           // End Collection
};

#endif // ESPKB_GAMEPAD_REPORT_H
