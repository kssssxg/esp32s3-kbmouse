/*
 * ============================================================
 *  USBHIDExtras.h —— 手柄 / 遥控器 两个 USB HID 设备的实现
 * ============================================================
 *
 *  核心库（Arduino-ESP32 3.3.12）自带的 USBHIDGamepad 用的是 TinyUSB 宏
 *  TUD_HID_REPORT_DESC_GAMEPAD：8 个轴（int8 有符号）+ 32 按钮，
 *  和我们需要的「Xbox 风格 0..255 + 十字键」对不上，所以这里自己实现。
 *
 *  ★ 最关键的坑：ESP 核心的 HID 把【所有 HID 设备合成同一个 USB 接口】，
 *    描述符是逐个设备取自己那份 ReportMap 段、按 addDevice() 的先后顺序拼接的。
 *    所以 4 个设备必须：
 *        1) 都在 USB.begin() 之前构造（构造函数里 addDevice）
 *        2) 顺序为 键盘 → 鼠标 → 手柄 → 遥控器（= Report ID 1/2/3/4）
 *    begin() 只负责把 TinyUSB 的读写信号量建起来，可以随便调。
 *
 *  × 不要继承 TinyUSB 的 HID 类，也不要用 HID_INTERFACE 宏：
 *    那样会另开一个 USB 接口，多数主机（尤其 Windows）不认。
 * ============================================================
 */

#ifndef ESPKB_USB_HID_EXTRAS_H
#define ESPKB_USB_HID_EXTRAS_H

#include <Arduino.h>
#include "USBHID.h"
#if SOC_USB_OTG_SUPPORTED
#if CONFIG_TINYUSB_HID_ENABLED

#include "GamepadReport.h"
#include "RemoteReport.h"

/** 单个报表等待主机取走的超时：超时直接丢帧，绝不阻塞 loop() */
#define HID_REPORT_TIMEOUT_MS 50

// ------------------------------------------------------------------
//  手柄
// ------------------------------------------------------------------
class USBHIDExtGamepad : public USBHIDDevice {
public:
  USBHIDExtGamepad() : _hid() {
    // 构造函数里注册：此时还在 setup() 里、USB.begin() 之前，描述符拼接顺序才对
    _hid.addDevice(this, sizeof(GAMEPAD_REPORT_MAP));
    memset(_last, 0, sizeof(_last));
  }

  void begin() { _hid.begin(); }

  uint16_t _onGetDescriptor(uint8_t* dst) override {
    memcpy(dst, GAMEPAD_REPORT_MAP, sizeof(GAMEPAD_REPORT_MAP));
    return sizeof(GAMEPAD_REPORT_MAP);
  }
  uint16_t _onGetFeature(uint8_t, uint8_t*, uint16_t) override { return 0; }
  void     _onSetFeature(uint8_t, const uint8_t*, uint16_t) override {}

  /** 原样发一帧 9 字节（布局见 GamepadReport.h） */
  bool send(const uint8_t* report) {
    bool ok = _hid.SendReport(GAMEPAD_REPORT_ID, report, GAMEPAD_REPORT_LEN, HID_REPORT_TIMEOUT_MS);
    if (ok) memcpy(_last, report, GAMEPAD_REPORT_LEN);
    return ok;
  }

  /** 与上一帧完全相同就跳过（省 USB 带宽，也省主机轮询） */
  bool sendIfChanged(const uint8_t* report) {
    if (memcmp(_last, report, GAMEPAD_REPORT_LEN) == 0) return true;
    return send(report);
  }

private:
  USBHID  _hid;
  uint8_t _last[GAMEPAD_REPORT_LEN];
};

// ------------------------------------------------------------------
//  遥控器（Consumer Control）
// ------------------------------------------------------------------
class USBHIDExtRemote : public USBHIDDevice {
public:
  USBHIDExtRemote() : _hid() {
    _hid.addDevice(this, sizeof(REMOTE_REPORT_MAP));
    memset(_last, 0, sizeof(_last));
  }

  void begin() { _hid.begin(); }

  uint16_t _onGetDescriptor(uint8_t* dst) override {
    memcpy(dst, REMOTE_REPORT_MAP, sizeof(REMOTE_REPORT_MAP));
    return sizeof(REMOTE_REPORT_MAP);
  }
  uint16_t _onGetFeature(uint8_t, uint8_t*, uint16_t) override { return 0; }
  void     _onSetFeature(uint8_t, const uint8_t*, uint16_t) override {}

  /** 原样发一帧 6 字节（3 个 16 位 usage，0 = 空位） */
  bool send(const uint8_t* report) {
    bool ok = _hid.SendReport(REMOTE_REPORT_ID, report, REMOTE_REPORT_LEN, HID_REPORT_TIMEOUT_MS);
    if (ok) memcpy(_last, report, REMOTE_REPORT_LEN);
    return ok;
  }

  bool sendIfChanged(const uint8_t* report) {
    if (memcmp(_last, report, REMOTE_REPORT_LEN) == 0) return true;
    return send(report);
  }

private:
  USBHID  _hid;
  uint8_t _last[REMOTE_REPORT_LEN];
};

#endif /* CONFIG_TINYUSB_HID_ENABLED */
#endif /* SOC_USB_OTG_SUPPORTED */

#endif // ESPKB_USB_HID_EXTRAS_H
