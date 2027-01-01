# ESP32 课间摸鱼遥控器（BLE 键鼠一体）

⚠️ 仅供个人学习使用，请遵守课堂纪律 :)

## 功能

| 按键 | 动作 |
|------|------|
| 上 | 鼠标滚轮 上滚 ×3（固定一次一格，长按无特殊行为） |
| 下 | 鼠标滚轮 下滚 ×3 |
| 左 | `空格`（暂停视频）→ 等 W → `Win+D`（回桌面） |
| 右 | `Alt+F4` |
| OK | 预留模式切换（目前串口打印，状态机已就位） |

### 左键间隔规则（随按住总时长线性缩放）

```
W = 按住时长 ÷ 10
空格按下时长 = W
等待时长     = W
Win 按住时长 = W - 50（下限 30ms）
```

| 按住时长 | 空格按下 | 等待 | Win 按住 |
|---------|---------|------|---------|
| 1s（短按） | 100ms | 100ms | 50ms |
| 1.5s | 150ms | 150ms | 100ms |
| 2s | 200ms | 200ms | 150ms |

## 接线（按键一端接 GPIO，另一端接 GND）

```
上   -> GPIO 32
下   -> GPIO 33
左   -> GPIO 25
右   -> GPIO 26
OK   -> GPIO 27
```

内部上拉，无需外接电阻。

## 烧录

Arduino IDE 选 `ESP32 Dev Module`，无第三方库依赖。或用命令行：

```
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload -p COM7 --fqbn esp32:esp32:esp32 .
```

## 蓝牙

- 广播名：**bear big cow 13**
- 厂商：**bear**
- 首次使用在 Windows 蓝牙设置里配对（若之前配过 badbluetooth 的旧配对，先删除再配）
- 配对一次后上电自动回连

## 可调参数（moyu.ino 顶部）

```cpp
#define DEVICE_NAME       "bear big cow 13"
#define MANUFACTURER      "bear"
#define BOOT_DELAY_MS     2500  // 连接后等 HID 枚举
#define W_DENOM           10    // W = 按住ms ÷ 10
#define WIN_HOLD_FLOOR_MS 30    // Win 按住时长下限
#define WHEEL_TICKS_SHORT 3     // 滚轮短按格数
#define WHEEL_TICK_MS     60    // 滚轮两格间隔
#define BTN_DEBOUNCE_MS   25    // 按键消抖
```

## 文件结构

| 文件 | 说明 |
|------|------|
| `moyu.ino` | 主程序：BLE + 按键事件分发 + 动作实现 |
| `BLEHidCombo.h` | 键盘+鼠标复合 HID 报告描述符 |
| `MoyuButtons.h` | 按键扫描/消抖/按住时长测量 |

## OK 模式扩展（预留）

`actionOk()` 里已有 4 模式循环的状态机，后续给每个模式定义上/下/左/右的不同行为映射即可，例如：模式0=当前行为，模式1=音量键，模式2=指针模式…
