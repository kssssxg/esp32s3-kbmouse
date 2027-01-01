/*
 * ============================================================
 *  RemoteReport.h —— HID Consumer Page (0x0C) 遥控器
 * ============================================================
 *
 *  标准「Consumer Control 数组报表」：一次最多同时按 3 个键，
 *  报表里存的就是 usage 原值，主机按值查表。
 *
 *  ⚠️ 为什么不用「每个键 1 bit」的位图报表：
 *     位图报表会被 Windows 认成"一串按钮"；而数组报表是媒体遥控器/键盘
 *     真实使用的形态，Windows 把它当「HID Consumer Control Device」。
 *     本固件选了 Usage 0x00 兜底 + Logical 0..0x3FF 的写法，
 *     **不会**让 volume 之类的键被系统抢去当真实音量控制 —— 键值原样送到主机。
 *
 *  【报表布局】（REMOTE_REPORT_LEN 字节 = 6）
 *    byte0..1 = 第 1 个 usage（小端，0 = 空位）
 *    byte2..3 = 第 2 个 usage
 *    byte4..5 = 第 3 个 usage
 *
 *  ⚠️ Report ID 4：1=键盘 2=鼠标 3=手柄 4=遥控器。
 * ============================================================
 */

#ifndef ESPKB_REMOTE_REPORT_H
#define ESPKB_REMOTE_REPORT_H

#include <stdint.h>

#define REMOTE_REPORT_ID   0x04
#define REMOTE_MAX_KEYS    3
/** 每个 usage 占 2 字节，逻辑范围 0..0x3FF 实际只用低 10 位 */
#define REMOTE_REPORT_LEN  (REMOTE_MAX_KEYS * 2)

static const uint8_t REMOTE_REPORT_MAP[] = {
  // ---------- Consumer Page 遥控器 ----------
  0x05, 0x0C,                    // Usage Page (Consumer)
  0x09, 0x01,                    // Usage (Consumer Control)
  0xA1, 0x01,                    // Collection (Application)
  0x85, REMOTE_REPORT_ID,        //   Report ID (4)
  0x15, 0x00,                    //   Logical Minimum (0)
  0x26, 0xFF, 0x03,              //   Logical Maximum (0x03FF = 1023)
  0x19, 0x00,                    //   Usage Minimum (0)
  0x2A, 0xFF, 0x03,              //   Usage Maximum (1023)
  0x75, 0x10,                    //   Report Size (16)
  0x95, REMOTE_MAX_KEYS,         //   Report Count (3)
  0x81, 0x00,                    //   Input (Data,Array,Abs)
  0xC0                           // End Collection
};

/* ============================================================
 *  遥控器键码表 —— 固件与 App 的唯一数据源
 *  App 连上后会发 hremote:list 取这张表的 usage 序列做比对，
 *  不一致说明「固件/APK 有一半是旧的」，App 会提示升级。
 * ============================================================ */
typedef struct {
  uint16_t    usage;   // Consumer Page usage
  const char* name;    // 英文名（与 H5 deviceMap.ts 一致）
  const char* group;   // 分组，H5 用它分页
} RemoteKeyDef;

static const RemoteKeyDef REMOTE_KEYS[] = {
  { 0x0030, "Power",             "power"  },
  { 0x0031, "Reset",             "power"  },
  { 0x0032, "Sleep",             "power"  },
  { 0x0041, "MenuPick",          "menu"   },
  { 0x0042, "MenuUp",            "menu"   },
  { 0x0043, "MenuDown",          "menu"   },
  { 0x0044, "MenuLeft",          "menu"   },
  { 0x0045, "MenuRight",         "menu"   },
  { 0x0046, "MenuEscape",        "menu"   },
  { 0x006F, "BrightnessInc",     "screen" },
  { 0x0070, "BrightnessDec",     "screen" },
  { 0x0092, "MediaSelectVCR",    "screen" },
  { 0x0093, "MediaSelectTuner",  "screen" },
  { 0x0094, "MediaSelectExit",   "screen" },
  { 0x009C, "ChannelInc",        "channel"},
  { 0x009D, "ChannelDec",        "channel"},
  { 0x00B0, "Play",              "play"   },
  { 0x00B1, "Pause",             "play"   },
  { 0x00B2, "Record",            "play"   },
  { 0x00B3, "FastForward",       "play"   },
  { 0x00B4, "Rewind",            "play"   },
  { 0x00B5, "ScanNextTrack",     "play"   },
  { 0x00B6, "ScanPrevTrack",     "play"   },
  { 0x00B7, "Stop",              "play"   },
  { 0x00B8, "Eject",             "play"   },
  { 0x00CD, "PlayPause",         "play"   },
  { 0x00E0, "Volume",            "volume" },
  { 0x00E2, "Mute",              "volume" },
  { 0x00E5, "BassBoost",         "volume" },
  { 0x00E9, "VolumeInc",         "volume" },
  { 0x00EA, "VolumeDec",         "volume" },
  { 0x0183, "ConfigHome",        "app"    },
  { 0x018A, "EmailReader",       "app"    },
  { 0x0192, "Calculator",        "app"    },
  { 0x0194, "FileBrowser",       "app"    },
  { 0x0221, "ACSearch",          "web"    },
  { 0x0223, "ACHome",            "web"    },
  { 0x0224, "ACBack",            "web"    },
  { 0x0225, "ACForward",         "web"    },
  { 0x0226, "ACStop",            "web"    },
  { 0x0227, "ACRefresh",         "web"    },
  { 0x022A, "ACBookmarks",       "web"    },
  { 0x0238, "ACPan",             "web"    },
};

#define REMOTE_KEY_COUNT ((uint8_t)(sizeof(REMOTE_KEYS) / sizeof(REMOTE_KEYS[0])))

#endif // ESPKB_REMOTE_REPORT_H
