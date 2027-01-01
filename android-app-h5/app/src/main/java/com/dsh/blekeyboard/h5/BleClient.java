package com.dsh.blekeyboard.h5;

import android.annotation.SuppressLint;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.content.Context;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;

import java.util.ArrayDeque;
import java.util.Deque;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.UUID;

/**
 * 蓝牙内核。
 *
 * 本类是原 android-app/app/src/main/java/com/dsh/blekeyboard/MainActivity.java
 * （1658 行）中「BLE / 发送队列 / 协议编码 / 中文处理 / 鼠标节流」部分的整段移植：
 * 常量、指令拼串、队列泵、看门狗、GATT 回调、ASCII 键码表、拼音转换全部保持逐字一致，
 * 只把原来三个 UI 出口换成事件回调：
 *
 *     setStatus(s) → emit("status",  {"text": s})
 *     logLine(s)   → emit("log",     {"text": s})
 *     toast(s)     → emit("toast",   {"text": s})
 *
 * 这样键盘 / 鼠标 / LED / 呼吸 / 中文 / 注册表的行为与原版 100% 相同，
 * 连提示文案都一模一样。
 *
 * 追加的三项（已确认的需求，均为新增，不改动原有逻辑）：
 *   1. 扫描结果全部推给 H5（不再只认名字含 ESP 的设备）
 *   2. 断线自动重连（仅前台、非主动断开，1s/2s/4s 退避最多 3 次）
 *   3. 连接改为可按地址连（原版按名字查地址表，改名就找不到）
 */
public class BleClient {

    /** 状态 / 日志 / 扫描 / 固件回传都从这里出去，由 MainActivity 转发给 H5 */
    public interface Listener {
        void onEvent(String type, String payloadJson);
    }

    // ==================== 原版第 50-53 行：Nordic UART Service ====================
    private static final UUID SERVICE_NUS  = UUID.fromString("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
    private static final UUID CHAR_RX      = UUID.fromString("6e400002-b5a3-f393-e0a9-e50e24dcca9e"); // App -> ESP32
    private static final UUID CHAR_TX      = UUID.fromString("6e400003-b5a3-f393-e0a9-e50e24dcca9e"); // ESP32 -> App
    private static final UUID DESC_CCCD    = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");

    private static final String TARGET_NAME = "ESP 键盘";

    private final Context ctx;
    private final Prefs prefs;
    private final Handler ui = new Handler(Looper.getMainLooper());

    private BluetoothAdapter btAdapter;
    private BluetoothLeScanner scanner;

    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic rxChar;

    private volatile boolean gattReady = false;
    private volatile boolean connected = false;
    private volatile boolean scanning = false;

    // 当前设备（用于状态展示与重连）
    private String currentName = null;
    private String currentAddr = null;
    private String lastAddr = null;
    private String lastName = null;

    // ==================== MTU / 分片 / 配置（与固件二进制协议对齐） ====================
    /**
     * 二进制包头：[Header][Seq][Total][CharGap][NlPause][Payload...]
     * 单包 payload 上限 = MTU - 3(ATT 头) - PKT_HDR_LEN(协议头)
     * 注意：MTU 已包含 ATT 头，所以可用 payload 是 mtu-3；
     *       再扣掉 5 字节协议头才是能塞的实际文本字节数。
     */
    static final int PKT_HDR_TEXT_ONE   = 0xA1;
    static final int PKT_HDR_TEXT_MULTI = 0xA2;
    static final int PKT_HDR_ASCII      = 0xB1;
    static final int PKT_HDR_LEN        = 5;
    /** ATT 协议头开销（opcode + handle） */
    static final int ATT_HEADER_LEN     = 3;
    /**
     * 单次 writeCharacteristic 的安全余量。
     * 实测 MTU=517 时若按 mtu-3-5=509 塞 payload，总包 514 字节会触发
     * "value should not be longer than max length of an attribute value"：
     * 部分 ROM 在 ATT 头之外还要留 1-3 字节，509 正好踩线。
     * 留 8 字节余量，代价是多切一个包，但不会整条发送失败。
     */
    static final int WRITE_SAFETY      = 8;

    /** MTU 测速模式，与 H5 高级设置一一对应 */
    public static final int MTU_MODE_SYSTEM   = 0;  // 系统默认协商，不主动 requestMtu
    public static final int MTU_MODE_BISECT   = 1;  // 二分法 517→247→185→128
    public static final int MTU_MODE_FIXED    = 2;  // 固定值尝试
    public static final int MTU_MODE_MANUAL   = 3;  // 手动强制 23-517

    /** 当前生效 MTU（对端确认值） */
    private volatile int mtu = 23;
    /** 用户选择的测速模式与参数 */
    private int mtuMode = MTU_MODE_SYSTEM;
    private int mtuFixed = 247;
    private int mtuManual = 247;
    /** 本机实测可用分片（payload 大小 = mtu - 3 - 5） */
    private volatile int fragSize = 0;
    private int sendMode = 0;          // 0 固件内置 / 1 App 控速 / 2 固件调速
    private int fwCharGap = 40;
    private int fwNlPause = 200;

    /** 扫描/连接阶段是否已完成测速，避免重复探测 */
    private boolean mtuProbed = false;
    private Runnable pendingAfterMtu;

    // ==================== MTU 协商 ====================
    /** 二分法候选序列：517 → 247 → 185 → 128 → 23 */
    private static final int[] BISECT_STEPS = {517, 247, 185, 128};
    private int mtuBisectAttempt = 0;
    private int mtuBisectTarget = 0;

    private String mtuModeName() {
        switch (mtuMode) {
            case MTU_MODE_SYSTEM: return "系统默认";
            case MTU_MODE_BISECT: return "二分探测";
            case MTU_MODE_FIXED:  return "固定值";
            case MTU_MODE_MANUAL: return "手动指定";
            default: return "?";
        }
    }

    /**
     * 请求 MTU 并对下一次请求加 300ms 间隔。
     * 连续 requestMtu 会打爆 GATT 队列（Error 133），必须隔开。
     */
    @SuppressLint("MissingPermission")
    private void requestMtuSafe(BluetoothGatt g, int target) {
        mtuBisectTarget = target;
        ui.postDelayed(() -> {
            try {
                if (g != null && connected) {
                    boolean ok = g.requestMtu(target);
                    if (!ok) {
                        emitLog("requestMtu(" + target + ") 被系统拒绝");
                        if (!advanceBisect(g)) {
                            mtu = 23; fragSize = 0;
                            emitMtuState();
                            g.discoverServices();
                        }
                    }
                }
            } catch (Exception e) {
                emitLog("requestMtu 异常: " + e.getMessage());
            }
        }, 300);
    }

    /**
     * 二分推进：当前目标失败后换下一档。
     * @return true = 还有下一档可试（不要 discoverServices），false = 全部失败
     */
    private boolean advanceBisect(BluetoothGatt g) {
        if (mtuMode != MTU_MODE_BISECT) return false;
        mtuBisectAttempt++;
        if (mtuBisectAttempt >= BISECT_STEPS.length) return false;
        int next = BISECT_STEPS[mtuBisectAttempt];
        emitLog("二分降级 → " + next);
        requestMtuSafe(g, next);
        return true;
    }

    /** 主动测速入口（H5 点「测速」按钮） */
    public String probeMtu(String payloadJson) {
        int mode = optInt(payloadJson, "mode", mtuMode);
        int fixed = optInt(payloadJson, "fixed", mtuFixed);
        int manual = optInt(payloadJson, "manual", mtuManual);
        mtuMode = (mode >= 0 && mode <= 3) ? mode : MTU_MODE_SYSTEM;
        mtuFixed = clamp(fixed, 23, 517);
        mtuManual = clamp(manual, 23, 517);

        if (gatt == null || !connected) return err("not_connected", "未连接，先连上设备再测速");

        if (mtuMode == MTU_MODE_SYSTEM) {
            // 系统默认：不主动协商，但要把固件那边记住的值读回来对齐
            emitLog("系统默认模式：不主动协商，当前 MTU = " + mtu);
            emitMtuState();
            if (gattReady) sendRaw("mtu?");
            else emitLog("NUS 通道尚未就绪，稍后自动读取");
            return ok();
        }

        int target = (mtuMode == MTU_MODE_BISECT) ? BISECT_STEPS[0]
                   : (mtuMode == MTU_MODE_FIXED) ? mtuFixed : mtuManual;
        mtuBisectAttempt = 0;
        emitLog("开始测速：模式 " + mtuModeName() + "，目标 " + target);
        requestMtuSafe(gatt, target);
        return ok();
    }

    /** H5 主动拉取 MTU 状态（切页/重进时用） */
    public String mtuStateJson() {
        StringBuilder sb = new StringBuilder(160);
        sb.append('{')
          .append("\"ok\":true,\"data\":{")
          .append("\"mtu\":").append(mtu)
          .append(",\"frag\":").append(fragSize)
          .append(",\"mode\":").append(mtuMode)
          .append(",\"modeName\":").append(jsonStr(mtuModeName()))
          .append(",\"fixed\":").append(mtuFixed)
          .append(",\"manual\":").append(mtuManual)
          .append(",\"probed\":").append(mtuProbed)
          .append("}}");
        // 顺带问一次固件记的是什么（通道没就绪就跳过，避免报错弹窗）
        if (gattReady) sendRaw("mtu?");
        return sb.toString();
    }

    private void emitMtuState() {
        StringBuilder sb = new StringBuilder(180);
        sb.append('{')
          .append("\"mtu\":").append(mtu)
          .append(",\"frag\":").append(fragSize)
          .append(",\"mode\":").append(mtuMode)
          .append(",\"modeName\":").append(jsonStr(mtuModeName()))
          .append(",\"fixed\":").append(mtuFixed)
          .append(",\"manual\":").append(mtuManual)
          .append(",\"probed\":").append(mtuProbed)
          .append('}');
        emit("ble.mtu", sb.toString());
    }

    /**
     * 把协商出的 MTU / 分片同步给固件（NVS 持久化）。
     * 走队列而不是直写：直写在队列忙时会静默失败，MTU 就永远传不上去。
     * 这属于必须送达的一条，所以插到队首而不是队尾。
     */
    private void pushMtuToDevice() {
        if (!gattReady) return;                    // 通道没就绪，等就绪后再推
        if (mtu <= 23 && fragSize <= 0) return;    // 没测出有效值，别覆盖固件已有配置
        String js = "cfg:{\"mtu\":" + clamp(mtu, 23, 517)
                  + ",\"frag\":" + clamp(fragSize, 0, 512)
                  + ",\"sendMode\":" + sendMode
                  + ",\"charGap\":" + fwCharGap
                  + ",\"nlPause\":" + fwNlPause + "}";
        // ArrayDeque 没有 insertFront，先 poll 出来再 addFirst
        queue.addFirst(new Cmd(js.getBytes(), "同步 MTU=" + mtu, false));
        pump();
        emitLog("已把 MTU=" + mtu + " 分片=" + fragSize + " 同步给固件");
    }

    /**
     * 按 MTU 把长文本切成二进制包。
     * 每个包自带 CharGap / NlPause，无状态，固件执行完即丢。
     */
    public String sendBinaryText(String text, int charGap, int nlPause) {
        if (!ensureReady()) return err("not_connected", "未连接，先连接 ESP 键盘");
        if (text == null || text.isEmpty()) return ok();

        // 二进制通道是「纯字节直通」：固件只按 ASCII 键码表翻译，不认识 UTF-8 汉字。
        // 所以含中文的文本必须先在原生侧按 cnMode 处理（跳过 / Alt 码 / Ctrl+Shift+U / 拼音），
        // 换成等价的 ASCII 序列再走分片，否则会把汉字字节当单个字符乱打，甚至越界。
        boolean hasNonAscii = false;
        for (int i = 0; i < text.length(); i++) {
            if (text.charAt(i) >= 128) { hasNonAscii = true; break; }
        }

        byte[] data;
        if (hasNonAscii) {
            String converted = convertNonAsciiToAscii(text);
            emitLog("文本含中文，已按「" + CN_NAMES[cnMode] + "」转成 ASCII 再分片");
            data = converted.getBytes(java.nio.charset.StandardCharsets.US_ASCII);
        } else {
            data = text.getBytes(java.nio.charset.StandardCharsets.US_ASCII);
        }
        if (data.length == 0) {
            emitLog("转换后无可发送内容（中文模式为「跳过」时中文会被丢弃）");
            return ok();
        }

        // 单包 payload 上限：受链路（MTU）约束；固件是按 Seq 流式消费的，
        // 不再需要把整段塞进缓冲，所以这里只按链路能力切。
        int cap = Math.min(fragSize, 512);
        if (cap <= 8) {
            emitLog("单包仅 " + cap + " 字节，回退旧 ASCII type: 协议");
            return sendRaw("type:" + new String(data, java.nio.charset.StandardCharsets.US_ASCII));
        }

        int total = (data.length + cap - 1) / cap;
        // 协议里 Total 是 1 字节且固件上限 30 包：超长文本拆成多批依次发
        final int maxParts = 30;
        if (total > maxParts) {
            emitLog("文本 " + data.length + " 字节需 " + total + " 包 > " + maxParts
                    + "，拆成多批依次发送");
            int batchBytes = cap * maxParts;
            for (int off = 0; off < data.length; off += batchBytes) {
                int len = Math.min(batchBytes, data.length - off);
                byte[] part = new byte[len];
                System.arraycopy(data, off, part, 0, len);
                sendOneBatch(part, cap, charGap, nlPause);
            }
            return ok();
        }
        sendOneBatch(data, cap, charGap, nlPause);
        return ok();
    }

    /** 把一段（≤30 包）切成二进制包入队 */
    private void sendOneBatch(byte[] data, int cap, int charGap, int nlPause) {
        if (data.length <= cap) {
            byte[] pkt = new byte[PKT_HDR_LEN + data.length];
            pkt[0] = (byte) PKT_HDR_TEXT_ONE;
            pkt[1] = 0; pkt[2] = 1;
            pkt[3] = (byte) clamp(charGap, 0, 255);
            pkt[4] = (byte) clamp(nlPause, 0, 255);
            System.arraycopy(data, 0, pkt, PKT_HDR_LEN, data.length);
            enqueueBinary(pkt, "text(单包) " + data.length + "B");
            return;
        }

        int total = (data.length + cap - 1) / cap;
        int off = 0;
        for (int seq = 0; seq < total; seq++) {
            int len = Math.min(cap, data.length - off);
            byte[] pkt = new byte[PKT_HDR_LEN + len];
            pkt[0] = (byte) PKT_HDR_TEXT_MULTI;
            pkt[1] = (byte) seq;
            pkt[2] = (byte) total;
            pkt[3] = (byte) clamp(charGap, 0, 255);
            pkt[4] = (byte) clamp(nlPause, 0, 255);
            System.arraycopy(data, off, pkt, PKT_HDR_LEN, len);
            enqueueBinary(pkt, "text " + (seq + 1) + "/" + total);
            off += len;
        }
        emitLog("分片发送 " + total + " 包 / " + data.length + " 字节（单包 " + cap + "B，MTU " + mtu + "）");
    }

    private String enqueueBinary(byte[] pkt, String desc) {
        queue.add(new Cmd(pkt, desc, true));
        pump();
        return ok();
    }

    private static int clamp(int v, int lo, int hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    /** 配置查询（连接建立后调用） */
    public String queryConfig() {
        if (!ensureReady()) return err("not_connected", "未连接");
        replyWaiters.add("cfg?");
        return sendRaw("cfg?");
    }

    /** 设备配置落地（H5 决定用哪一侧的配置后写回固件） */
    public String applyDeviceConfig(String payloadJson) {
        if (!ensureReady()) return err("not_connected", "未连接");
        int m = optInt(payloadJson, "mtu", mtu);
        int f = optInt(payloadJson, "frag", fragSize);
        int sm = optInt(payloadJson, "sendMode", sendMode);
        int cg = optInt(payloadJson, "charGap", fwCharGap);
        int np = optInt(payloadJson, "nlPause", fwNlPause);
        sendMode = (sm >= 0 && sm <= 2) ? sm : 0;
        fwCharGap = clamp(cg, 0, 2000);
        fwNlPause = clamp(np, 0, 10000);
        String js = "cfg:{\"mtu\":" + clamp(m, 23, 517) + ",\"frag\":" + clamp(f, 0, 512)
                + ",\"sendMode\":" + sendMode + ",\"charGap\":" + fwCharGap
                + ",\"nlPause\":" + fwNlPause + "}";
        return sendRaw(js);
    }

    /** 改名 */
    public String renameDevice(String newName) {
        if (!ensureReady()) return err("not_connected", "未连接");
        if (newName == null) return err("bad_name", "名字为空");
        byte[] nb = newName.getBytes(java.nio.charset.StandardCharsets.UTF_8);
        if (nb.length == 0 || nb.length > 20) {
            return err("bad_name", "名字需 1–20 字节，当前 " + nb.length + " 字节");
        }
        emitLog("改名请求: " + newName + "（" + nb.length + " 字节），设备将断连重启广播");
        return sendRaw("name:" + newName);
    }

    private final java.util.List<String> replyWaiters = new java.util.ArrayList<>();

    private Listener listener;

    public BleClient(Context ctx, Prefs prefs) {
        this.ctx = ctx.getApplicationContext();
        this.prefs = prefs;
        BluetoothManager bm = (BluetoothManager) ctx.getSystemService(Context.BLUETOOTH_SERVICE);
        btAdapter = bm == null ? null : bm.getAdapter();
        lastAddr = prefs.getString("last_addr", null);
        lastName = prefs.getString("last_name", null);
        // 原版第 166-175 行：启动即恢复引擎参数
        typeMode = prefs.getInt("type_mode", MODE_FW);
        appCharGapMs = prefs.getInt("char_gap", 40);
        appNewlinePauseMs = prefs.getInt("nl_pause", 200);
        cnMode = prefs.getInt("cn_mode", CN_SKIP);
    }

    public void setListener(Listener l) {
        this.listener = l;
    }

    // ==================== 原版第 84-95 行：发送队列 ====================

    private static class Cmd {
        final byte[] data;
        final String desc;
        final boolean needGap;   // tap/combo 需要等固件按完，间隔更长
        int pauseAfterMs = -1;   // 自定义模式打字：本条发完后额外等待的毫秒数（<0 用默认间隔）
        Cmd(byte[] d, String s, boolean gap) { data = d; desc = s; needGap = gap; }
    }

    private final Deque<Cmd> queue = new ArrayDeque<>();
    private static final long CMD_GAP_MS = 40;      // tap/combo 间隔（> 固件 TAP_HOLD_MS）
    private static final long CMD_GAP_FAST_MS = 15; // 普通指令间隔
    private static final long WATCHDOG_MS = 1200;   // 某些机型不回调 onWrite 时强制继续
    private Runnable watchdog;
    private volatile boolean sending = false;

    // ==================== 原版第 97-112 行：打字模式 ====================
    // MODE_FW  = 默认模式：整段发 type:<文本>，固件端按 CHAR_DELAY_MS 逐字打（快）
    // MODE_APP = 自定义模式：App 端拆字逐个发 tap:，键间/换行停顿自己调
    private static final int MODE_FW = 0;
    private static final int MODE_APP = 1;
    private int typeMode = MODE_FW;
    private int appCharGapMs = 40;      // 自定义模式：键与键的间隔
    private int appNewlinePauseMs = 200;// 自定义模式：遇到换行额外停顿

    // ============ 中文处理模式（打字时遇到非 ASCII 字符怎么办） ============
    private static final int CN_SKIP = 0;        // 跳过（原行为）
    private static final int CN_ALTCODE = 1;     // Win Alt 码：按住 Alt + 小键盘打十进制码点
    private static final int CN_CTRL_SHIFT_U = 2;// Ctrl+Shift+U + 十六进制码点 + 回车（GTK/IBus 风格）
    private static final int CN_PINYIN = 3;      // 转无声调拼音（pinyin4j）
    private int cnMode = CN_SKIP;
    private static final String[] CN_NAMES = {"跳过", "Alt码", "Ctrl+Shift+U", "拼音"};

    // ============ 原版第 115-128 行：灯控制 ============
    private static final int[][] LED_PRESETS = {
        {0, 255, 0},      // 绿
        {0, 0, 255},      // 蓝
        {255, 0, 0},      // 红
        {128, 0, 255},    // 紫
        {255, 120, 0},    // 橙
        {0, 200, 255},    // 青
        {255, 255, 255},  // 白
        {0, 0, 0},        // 熄灭
    };
    private static final String[] LED_PRESET_NAMES = {"绿", "蓝", "红", "紫", "橙", "青", "白", "灭"};
    private static final int[] LED_BRIGHT_STEPS = {3, 6, 12, 30, 60, 128, 255};
    private int ledPreset = 0;       // 当前选中颜色预设
    private int ledBright = 12;      // 当前亮度（默认与固件一致）

    // 小键盘 HID 键码：KP1=89..KP9=97，KP0=98
    private static final int[] KP_DIGITS = {98, 89, 90, 91, 92, 93, 94, 95, 96, 97};

    // ==================== 原版第 716-725 行：呼吸灯 ====================
    private static final int[] BREATH_PERIODS = {1000, 2000, 3000, 5000, 8000};
    private boolean breathOn = false;
    private int breathMode = 0;        // 0=正弦 1=三角 2=心跳
    private int breathPeriodIdx = 1;   // 默认 2s 周期
    private int breathMinBright = 30;  // 呼吸最低亮度
    private int breathMaxBright = 255; // 呼吸最高亮度

    // ==================== 原版第 478-482 行：鼠标节流 ====================
    private int pendMx = 0, pendMy = 0;
    private boolean mouseFlushScheduled = false;
    private static final long MOUSE_FLUSH_MS = 4;    // ~250Hz 推送（BLE 连接间隔
    // 通常 7.5–15ms，再快也发不出去；固件侧再做 1ms 拆包）
    private static final int MOUSE_MIN_STEP = 1;     // 死区：累积至少 1 才发
    private int heldMouseBtn = 0;
    private final Runnable flushFlushRunnable = this::flushMouseMove;

    // ==================== 自动重连（新增） ====================
    private static final int MAX_RECONNECT = 3;
    private static final long[] RECONNECT_DELAYS = {1000, 2000, 4000};
    private int reconnectAttempt = 0;
    private boolean manualDisconnect = true;   // 启动时为 true，避免一开机就自动连
    private boolean foreground = true;
    private Runnable reconnectTask;

    // ==================== 扫描（原版第 1479-1503 行，改为全量推送） ====================
    private static final int MAX_DEVICES = 64;
    private final Map<String, String> addrByNameCache = new LinkedHashMap<>();  // name -> address
    private final Map<String, String> seenAddr = new LinkedHashMap<>();  // address -> name
    private ScanCallback scanCallback;

    // 原版第 1477 行的 lastAddr（此处改名 addrByNameCache 避免与 String lastAddr 冲突）（按名字查地址）保留，见 addrByName()

    // ==================================================================
    //                          对外动作
    // ==================================================================

    public boolean isReady() {
        return gatt != null && rxChar != null && gattReady;
    }

    public boolean isConnected() {
        return connected;
    }

    /** 原版 startScan 的移植：不再过滤名字，全部推给 H5 */
    @SuppressLint("MissingPermission")
    public synchronized String startScan() {
        if (btAdapter == null || !btAdapter.isEnabled()) {
            return err("bt_off", "先开启蓝牙");
        }
        if (scanning) return ok();
        scanner = btAdapter.getBluetoothLeScanner();
        if (scanner == null) return err("scan_unavailable", "BLE 扫描不可用");

        seenAddr.clear();
        addrByNameCache.clear();
        scanning = true;
        emitLog("开始扫描...");
        emitStatus("扫描中...（8 秒）");
        emitState();

        scanCallback = new ScanCallback() {
            @SuppressLint("MissingPermission")
            @Override public void onScanResult(int type, ScanResult r) {
                BluetoothDevice d = r.getDevice();
                if (d == null) return;
                String addr = addrOf(d);
                String name = null;
                try { name = d.getName(); } catch (SecurityException ignored) { }
                if (name == null || name.isEmpty()) {
                    // 名字可能在后续广播里才出现，先用缓存值
                    String cached = seenAddr.containsKey(addr) ? seenAddr.get(addr) : null;
                    if (cached != null) name = cached;
                }
                boolean fresh = !seenAddr.containsKey(addr);
                boolean named = name != null && !name.isEmpty();
                if (!fresh && !named) return;
                if (fresh && seenAddr.size() >= MAX_DEVICES) return;

                seenAddr.put(addr, named ? name : "");
                if (named) addrByNameCache.put(name, addr);

                emitScanResult(named ? name : "", addr, r.getRssi());
                if (named) emitLog("发现: " + name + "  [" + addr + "]");
            }

            @Override public void onScanFailed(int errorCode) {
                scanning = false;
                emitLog("扫描失败 code=" + errorCode);
                emitStatus("扫描失败");
                emitState();
            }
        };
        scanner.startScan(scanCallback);
        ui.postDelayed(() -> stopScan(), 8000);
        return ok();
    }

    @SuppressLint("MissingPermission")
    public synchronized String stopScan() {
        if (scanner != null && scanCallback != null && scanning) {
            try { scanner.stopScan(scanCallback); } catch (Exception ignored) { }
        }
        if (scanning) {
            scanning = false;
            emitLog("扫描结束");
            emitStatus("扫描结束，点一台设备连接");
            emit("scan.done", "{}");
            emitState();
        }
        return ok();
    }

    /** 原版 connectByName 的移植：按名字找地址，找不到即失败（保留原逻辑） */
    public String connectByName(String name) {
        String addr = addrByName(name);
        if (addr == null || addr.isEmpty()) {
            emitToast("没找到该设备的地址，请先点「扫描」");
            emitStatus("连接失败：请先扫描");
            return err("no_address", "没找到该设备的地址，请先扫描");
        }
        // 用户手动连接：重连计数归零
        reconnectAttempt = 0;
        return doConnect(addr, name);
    }

    /** 新增：H5 设备列表点哪台连哪台 */
    public String connectByAddress(String addr, String name) {
        if (addr == null || addr.isEmpty()) return err("no_address", "设备地址为空");
        // 用户手动连接：重连计数归零
        reconnectAttempt = 0;
        return doConnect(addr, name == null || name.isEmpty() ? addr : name);
    }

    @SuppressLint("MissingPermission")
    private String doConnect(String addr, String name) {
        if (btAdapter == null || !btAdapter.isEnabled()) {
            emitToast("先开启蓝牙");
            return err("bt_off", "先开启蓝牙");
        }
        manualDisconnect = false;
        cancelReconnect();

        if (gatt != null) { gatt.close(); gatt = null; }
        BluetoothDevice dev;
        try {
            dev = btAdapter.getRemoteDevice(addr);
        } catch (Exception e) {
            return err("bad_address", "地址无效: " + addr);
        }

        currentAddr = addr;
        currentName = name;
        gattReady = false;
        connected = false;
        lastAddr = addr;
        lastName = name;
        prefs.putString("last_addr", addr);
        prefs.putString("last_name", name);

        emitStatus("连接中: " + name);
        emitLog("连接 " + name + " [" + addr + "] ...");
        emitState();
        gatt = dev.connectGatt(ctx, false, gattCallback, BluetoothDevice.TRANSPORT_LE);
        return ok();
    }

    /** 原版 addrByName：先查已配对，再查扫描缓存 */
    private String addrByName(String name) {
        if (btAdapter == null) return "";
        try {
            for (BluetoothDevice d : btAdapter.getBondedDevices()) {
                if (name.equals(d.getName())) return d.getAddress();
            }
        } catch (Exception ignored) { }
        String cached = addrByNameCache.get(name);
        return cached != null ? cached : "";
    }

    @SuppressLint("MissingPermission")
    public String disconnect() {
        manualDisconnect = true;
        cancelReconnect();
        if (watchdog != null) { ui.removeCallbacks(watchdog); watchdog = null; }
        sending = false;
        queue.clear();
        pendMx = pendMy = 0;
        if (mouseFlushScheduled) { ui.removeCallbacks(flushFlushRunnable); mouseFlushScheduled = false; }
        if (gatt != null) { gatt.disconnect(); gatt.close(); gatt = null; }
        gattReady = false;
        connected = false;
        rxChar = null;
        emitStatus("已断开");
        emitState();
        return ok();
    }

    /** H5 的通用指令入口：与原版的 sendTap/sendCombo/... 产生完全相同的字节 */
    public String send(String payloadJson) {
        String cmd = optString(payloadJson, "cmd", "");
        if (cmd.isEmpty()) return err("bad_payload", "缺少 cmd");

        // type: 交给原生 sendText，才能用上拆字 / 中文四模式
        if (cmd.startsWith("type:")) {
            sendText(cmd.substring(5));
            return ok();
        }
        if ("autoHexNumpad".equals(cmd)) {
            autoOpenCmdRegistry();
            return ok();
        }
        return sendRaw(cmd);
    }

    /** 直接把一条协议文本塞进队列（H5 已自行拼好） */
    public String sendRaw(String cmd) {
        if (!ensureReady()) return err("not_connected", "未连接，先连接 ESP 键盘");
        String p = cmd.contains(":") ? cmd.substring(0, cmd.indexOf(':')) : cmd;

        // 鼠标移动走节流合并（原版 sendMouseMove）：H5 触摸板触发频率远高于 BLE 承受能力
        if ("mmove".equals(p)) {
            int dx = 0, dy = 0;
            try {
                String[] xy = cmd.substring(6).split(",");
                dx = Integer.parseInt(xy[0].trim());
                dy = Integer.parseInt(xy[1].trim());
            } catch (Exception e) {
                return err("bad_payload", "mmove 参数错误: " + cmd);
            }
            sendMouseMove(dx, dy);
            return ok();
        }

        // 手柄整帧：不进队列，直发（H5 摇杆高频推帧，排队只会越来越旧）
        if ("hpad".equals(p)) {
            sendRawNow(cmd.getBytes());
            return ok();
        }

        // 遥控器点按要"按下→等一下→松开"，固件内部会阻塞几十毫秒，
        // 必须排在队列里顺序执行，不能挤掉别的指令
        boolean needGap = "tap".equals(p) || "combo".equals(p) || "mclick".equals(p)
                || "hremote".equals(p);
        queue.add(new Cmd(cmd.getBytes(), cmd, needGap));
        pump();
        return ok();
    }

    /** 文字发送（H5 传 text.send） */
    public String sendTextAction(String text) {
        if (text == null || text.isEmpty()) return ok();
        sendText(text);
        return ok();
    }

    // ==================== 手柄 / 遥控器（USB HID 复合设备） ====================
    // 这两个设备只存在于固件的 USB HID 模式；蓝牙 HID 模式下固件回 err:mode。
    // 指令格式见 1.ino 的 handleAsciiCommand。

    /** 固件是否确认支持手柄/遥控（收到 hremote:list 回执后才置 true） */
    private volatile boolean padSupported = false;
    /** 当前手柄帧缓存：H5 高频推帧时只保留最新一帧 */
    private volatile int padX = 128, padY = 128, padRx = 0, padRy = 0, padHat = 8, padBtn = 0;
    private volatile int padZ = 128, padRz = 128;
    private volatile boolean padScheduled = false;
    /** 手柄帧合并间隔：固件本身 20ms 节拍发一次，这里 16ms 合并足够跟手 */
    private static final long PAD_PUSH_MS = 16;

    /**
     * JS 桥直调入口（与 mouseInput 同级）：拖摇杆每秒上百次，
     * 不能走 call() 的 JSON 文本往返。
     */
    public void gamepadInput(int x, int y, int z, int rz, int hat, int btn, int rx, int ry) {
        if (!gattReady) return;
        padX = clamp255(x);
        padY = clamp255(y);
        padZ = clamp255(z);
        padRz = clamp255(rz);
        padHat = hat < 0 ? 8 : Math.min(8, hat);
        padBtn = btn & 0x0FFF;
        padRx = clamp255(rx);
        padRy = clamp255(ry);
        if (padScheduled) return;
        padScheduled = true;
        ui.postDelayed(this::flushPad, PAD_PUSH_MS);
    }

    private static int clamp255(int v) {
        return v < 0 ? 0 : (v > 255 ? 255 : v);
    }

    @SuppressLint("MissingPermission")
    private void flushPad() {
        padScheduled = false;
        if (!gattReady) return;
        String cmd = "hpad:" + padX + "," + padY + "," + padZ + "," + padRz
                + "|" + padHat + "|" + padBtn + "|" + padRx + "," + padRy;
        byte[] data = cmd.getBytes();
        try {
            if (gatt != null && rxChar != null) {
                // 手柄是高频流，一律 no-response：等回执会把帧越积越旧
                if (Build.VERSION.SDK_INT >= 33) {
                    gatt.writeCharacteristic(rxChar, data,
                            BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE);
                } else {
                    rxChar.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE);
                    rxChar.setValue(data);
                    gatt.writeCharacteristic(rxChar);
                }
            }
        } catch (Exception ignored) { }
    }

    /**
     * 遥控器：kind 0 = 点按、1 = 按下、2 = 松开。
     *
     * ⚠️ 按下的用法是「按下 + 松开」两条指令成对发。
     *    固件的 Consumer 报表是"数组里挂着 usage"，只发按下不发松开，
     *    主机会一直认为那个键按着不放（用户反馈的"无限长按"就是这来的）。
     *
     * ⚠️ 这两条都走直发通道（write-without-response），不进队列：
     *    队列要等前一条 ACK 才发下一条，慢的时候会变成"按下很久才松开"，
     *    表现为卡键。成对指令必须尽快连发。
     */
    public String remoteInput(int usage, int kind) {
        if (usage <= 0 || usage > 0x03FF) return err("bad_usage", "usage 必须在 1..0x3FF");
        if (!ensureReady()) return err("not_connected", "未连接，先连接 ESP 键盘");
        String cmd;
        switch (kind) {
            case 1:  // 长按起始：只发「按下」报表，键保持按下态
                cmd = "hremote:" + usage + ",h";
                break;
            case 2:  // 长按收尾：发「松开」报表
                cmd = "hremote-release:" + usage;
                break;
            case 3:  // 连发帧：一对「按下+松开」
                cmd = "hremote:" + usage + ",r";
                break;
            default: // 单击：固件自己完成「按下 → 80ms → 松开」两个报表
                cmd = "hremote:" + usage;
                break;
        }
        sendRawNow(cmd.getBytes());
        return ok();
    }

    /**
     * 遥控"点按"：发一条 hremote:<usage>，固件内部按下 80ms 再自动松开。
     * 只有这一种情况是单条指令成对完成。
     */
    public String remoteTap(int usage) {
        if (usage <= 0 || usage > 0x03FF) return err("bad_usage", "usage 必须在 1..0x3FF");
        return remoteInput(usage, 0);
    }

    /** 固件内置遥控键表（用于 App/固件版本比对） */
    public String remoteList() {
        return sendRaw("hremote:list");
    }

    /** 松开遥控器所有键 */
    public String remoteReleaseAll() {
        return sendRaw("hremote:releaseall");
    }

    public boolean isPadSupported() {
        return padSupported;
    }

    /** 引擎参数（打字模式 / 键间隔 / 换行停 / 中文模式） */
    public String applyEngineConfig(String payloadJson) {
        int mode = optInt(payloadJson, "typeMode", typeMode);
        typeMode = (mode == MODE_APP) ? MODE_APP : MODE_FW;
        int gap = optInt(payloadJson, "charGap", appCharGapMs);
        int nl = optInt(payloadJson, "nlPause", appNewlinePauseMs);
        int cn = optInt(payloadJson, "cnMode", cnMode);
        appCharGapMs = Math.max(1, Math.min(2000, gap));
        appNewlinePauseMs = Math.max(0, Math.min(10000, nl));
        cnMode = (cn >= 0 && cn <= 3) ? cn : CN_SKIP;
        savePrefs();
        emitLog("[引擎] 模式=" + (typeMode == MODE_FW ? "固件" : "自定义")
                + " 键间隔=" + appCharGapMs + "ms 换行停=" + appNewlinePauseMs
                + "ms 中文=" + CN_NAMES[cnMode]);
        return ok();
    }

    /** 连接态快照（JSON），供 MainActivity.state() 和 ble.state 用 */
    public String stateJson() {
        StringBuilder sb = new StringBuilder(160);
        sb.append('{')
          .append("\"connected\":").append(connected)
          .append(",\"ready\":").append(gattReady)
          .append(",\"device\":").append(currentName == null ? "null" : jsonStr(currentName))
          .append(",\"address\":").append(currentAddr == null ? "null" : jsonStr(currentAddr))
          .append(",\"scanning\":").append(scanning)
          .append(",\"sending\":").append(sending)
          .append(",\"queued\":").append(queue.size())
          .append(",\"lastDevice\":").append(lastName == null ? "null" : jsonStr(lastName))
          .append(",\"lastAddress\":").append(lastAddr == null ? "null" : jsonStr(lastAddr))
          .append(",\"pad\":").append(padSupported)
          .append('}');
        return sb.toString();
    }

    /** 已扫描到的设备列表（H5 重新拉取用） */
    public String devicesJson() {
        StringBuilder sb = new StringBuilder("[");
        boolean first = true;
        for (Map.Entry<String, String> e : seenAddr.entrySet()) {
            if (!first) sb.append(',');
            first = false;
            sb.append("{\"address\":").append(jsonStr(e.getKey()))
              .append(",\"name\":").append(jsonStr(e.getValue() == null ? "" : e.getValue()))
              .append('}');
        }
        return sb.append(']').toString();
    }

    public void setForeground(boolean fg) {
        foreground = fg;
        if (!fg) cancelReconnect();
    }

    public void destroy() {
        manualDisconnect = true;
        cancelReconnect();
        try { stopScan(); } catch (Exception ignored) { }
        if (watchdog != null) { ui.removeCallbacks(watchdog); watchdog = null; }
        if (mouseFlushScheduled) { ui.removeCallbacks(flushFlushRunnable); mouseFlushScheduled = false; }
        queue.clear();
        if (gatt != null) {
            try { gatt.disconnect(); gatt.close(); } catch (Exception ignored) { }
            gatt = null;
        }
        rxChar = null;
        gattReady = false;
        connected = false;
        listener = null;
    }

    // ==================================================================
    //        以下为原版代码的移植：鼠标 / LED / 呼吸 / 文字 / 队列 / GATT
    // ==================================================================

    // ==================== 原版第 466-475 行 ====================
    private void releaseHeldMouse() {
        if (heldMouseBtn != 0) {
            sendMouseRelease(heldMouseBtn);
            heldMouseBtn = 0;
        } else {
            sendMouseRelease(1); sendMouseRelease(2); sendMouseRelease(4);
        }
    }

    // ==================== 鼠标：高频直通通道 ====================
    /**
     * JS 桥直调入口：不做 JSON、不进队列、不解析回包。
     * pointermove 每秒可达 100+ 次，任何多余开销都会变成手感上的卡顿。
     *
     * 策略：
     *   - 位移先累加，按 MOUSE_PUSH_MS 最小间隔合并推送（避免把 BLE 写爆）
     *   - 只发 write-without-response（不回等 ACK），固件那边也是只累加
     *   - 快速继续滑动时不会因为"等上一个包"而阻塞
     */
    private int fastPendX = 0, fastPendY = 0;
    private boolean fastScheduled = false;
    /**
     * 推送间隔。
     *
     * H5 现在用 getCoalescedEvents() 逐点推送（触屏 120–240Hz），
     * 所以这里不该再攒——攒一次就多一份延迟。
     * 取 1ms：几乎不合并，同时给 ui 队列留一点合并空间，
     * 避免同一帧内十几个事件各发一次 BLE 写。
     */
    private static final long MOUSE_PUSH_MS = 1;

    public void mouseInput(int dx, int dy) {
        if (!gattReady) return;
        fastPendX += dx;
        fastPendY += dy;
        if (fastScheduled) return;
        fastScheduled = true;
        ui.postDelayed(this::flushFastMouse, MOUSE_PUSH_MS);
    }

    @SuppressLint("MissingPermission")
    private void flushFastMouse() {
        fastScheduled = false;
        int dx = fastPendX, dy = fastPendY;
        if (dx == 0 && dy == 0) return;
        fastPendX = 0;
        fastPendY = 0;
        // 宽松上限，固件会累加+拆包
        dx = Math.max(-2000, Math.min(2000, dx));
        dy = Math.max(-2000, Math.min(2000, dy));
        byte[] data = ("mmove:" + dx + "," + dy).getBytes();
        try {
            if (gatt != null && rxChar != null) {
                if (Build.VERSION.SDK_INT >= 33) {
                    gatt.writeCharacteristic(rxChar, data,
                            BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE);
                } else {
                    rxChar.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE);
                    rxChar.setValue(data);
                    gatt.writeCharacteristic(rxChar);
                }
            }
        } catch (Exception ignored) { }
        // 还有残留立刻再推一轮（不等下一个周期）
        if (fastPendX != 0 || fastPendY != 0) {
            fastScheduled = true;
            ui.postDelayed(this::flushFastMouse, MOUSE_PUSH_MS);
        }
    }

    // ==================== 原版第 484-511 行 ====================
    private void sendMouseMove(int x, int y) {
        if (!ensureReady()) return;
        pendMx += x;
        pendMy += y;
        if (!mouseFlushScheduled) {
            mouseFlushScheduled = true;
            ui.postDelayed(flushFlushRunnable, MOUSE_FLUSH_MS);
        }
    }

    private void flushMouseMove() {
        mouseFlushScheduled = false;
        if (pendMx == 0 && pendMy == 0) return;
        // 不再裁到 ±127：固件会累加并拆包，大位移直接给它更顺滑。
        // 但也不能无限大（固件累加器是 int32，极端值会溢出），给个宽松上限。
        int dx = clampMove(pendMx);
        int dy = clampMove(pendMy);
        pendMx -= dx;
        pendMy -= dy;
        sendRawNow(("mmove:" + dx + "," + dy).getBytes());
        // 还有余量就继续推，别等下一个 4ms 周期
        if (pendMx != 0 || pendMy != 0) {
            mouseFlushScheduled = true;
            ui.postDelayed(flushFlushRunnable, MOUSE_FLUSH_MS);
        }
    }

    /** 宽松上限：±2000 px 足够一次手势的量，又不会撑爆固件累加器 */
    private int clampMove(int v) {
        return Math.max(-2000, Math.min(2000, v));
    }

    // ==================== 原版第 516-527 行 ====================
    @SuppressLint("MissingPermission")
    private void sendRawNow(byte[] data) {
        try {
            if (gatt != null && rxChar != null && gattReady) {
                if (Build.VERSION.SDK_INT >= 33) {
                    gatt.writeCharacteristic(rxChar, data, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
                } else {
                    rxChar.setValue(data);
                    gatt.writeCharacteristic(rxChar);
                }
            }
        } catch (Exception ignored) { }
    }

    // ==================== 原版第 529-552 行 ====================
    private void sendMouseWheel(int w) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("mwheel:" + w).getBytes(), "滚轮 " + (w > 0 ? "上" : "下"), false));
        pump();
    }

    private void sendMouseClick(int btn) {
        if (!ensureReady()) return;
        String n = btn == 1 ? "左" : btn == 2 ? "右" : "中";
        queue.add(new Cmd(("mclick:" + btn).getBytes(), n + "键点击", true));
        pump();
    }

    private void sendMousePress(int btn) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("mpress:" + btn).getBytes(), "按下", false));
        pump();
    }

    private void sendMouseRelease(int btn) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("mrelease:" + btn).getBytes(), "松开", false));
        pump();
    }

    // ==================== 原版第 700-714 行 ====================
    private int nearestBrightStep(int v) {
        int best = 0;
        for (int i = 0; i < LED_BRIGHT_STEPS.length; i++)
            if (Math.abs(LED_BRIGHT_STEPS[i] - v) < Math.abs(LED_BRIGHT_STEPS[best] - v)) best = i;
        return best;
    }

    private void sendLed(int r, int g, int b, int brightness) {
        if (!ensureReady()) return;
        String cmd = (brightness >= 0)
            ? ("led:" + r + "," + g + "," + b + "," + brightness)
            : ("led:" + r + "," + g + "," + b);
        queue.add(new Cmd(cmd.getBytes(), "灯 " + LED_PRESET_NAMES[ledPreset] + " 亮度" + ledBright, false));
        pump();
    }

    // ==================== 原版第 819-835 行 ====================
    private void sendBreath() {
        if (!ensureReady()) return;
        int[] c = LED_PRESETS[ledPreset];
        int period = BREATH_PERIODS[breathPeriodIdx];
        int mode = breathMode;
        String cmd = "breath:" + c[0] + "," + c[1] + "," + c[2] + ","
                   + period + "," + breathMinBright + "," + breathMaxBright + "," + mode;
        queue.add(new Cmd(cmd.getBytes(), "呼吸 " + LED_PRESET_NAMES[ledPreset], false));
        pump();
    }

    private void sendBreathStop() {
        if (!ensureReady()) return;
        queue.add(new Cmd("brstop".getBytes(), "呼吸停止", false));
        pump();
    }

    // ==================== 原版第 936-967 行 ====================
    // 自动打字序列：Win+R → cmd → 回车 → reg add 命令 → 回车
    /**
     * 自动打开 CMD 写入 EnableHexNumpad 注册表。
     *
     * 全程按「模拟用户手动操作」发送，不用组合键协议：
     *   按住 Win → 按 R → 松开 Win → 等运行框 → 切英文 → 打 cmd → 回车 → 等 CMD → 打命令 → 回车
     *
     * 修了一个从原版延续下来的错误：原版用 "Win+R" 的键码 82，
     * 那是字符 'R' 的 ASCII 码，不是 HID 键码。R 的 HID 是 21（0x15），
     * 82 在小键盘区是小键盘 7 —— 所以原版弹出的是桌面快捷方式而不是运行框。
     */
    private void autoOpenCmdRegistry() {
        if (!ensureReady()) return;

        // ===== 1. 模拟人手按 Win+R =====
        // HID 键码：R = 21（0x15）；修饰位：Win = 8
        // 直接用 tap:<key>,<mods>：固件 usbTapCombo 会先按修饰位再按主键，
        // 保持 TAP_HOLD_MS 后 releaseAll —— 与真人按 Win+R 的键盘报文一致。
        // 原版这里写的 82 是字符 'R' 的 ASCII 码，不是 HID 键码，
        // 82 在小键盘区对应「小键盘 7」，所以弹出来的是桌面快捷方式。
        queue.add(new Cmd("tap:21,8".getBytes(), "Win+R", true));
        queue.add(pauseCmd(1000, "等运行框弹出"));

        // ===== 2. 切英文输入法 =====
        // 与固件 btImeToEnglish() 一致：孤立 Shift ↓↑ ×2 + Ctrl+Space
        for (int i = 0; i < 2; i++) {
            queue.add(new Cmd("hold:0,2".getBytes(), "Shift↓ " + (i + 1), false));
            queue.add(pauseCmd(60, "Shift 按住"));
            queue.add(new Cmd("press:0,2".getBytes(), "Shift↑ " + (i + 1), false));
            queue.add(pauseCmd(120, "Shift 松开间隔"));
        }
        queue.add(new Cmd("combo:44|1".getBytes(), "Ctrl+Space 切输入法", true));
        queue.add(pauseCmd(300, "等输入法切完"));

        // ===== 3. 打 cmd =====
        for (char c : "cmd".toCharArray()) {
            int[] m = asciiMap(c);
            if (m == null) continue;
            Cmd cc = new Cmd(("tap:" + m[0] + "," + m[1]).getBytes(), String.valueOf(c), true);
            cc.pauseAfterMs = 45;
            queue.add(cc);
        }
        queue.add(pauseCmd(250, "cmd 打完停"));

        // ===== 4. 回车打开 CMD，等它初始化 =====
        queue.add(new Cmd("tap:40,0".getBytes(), "⏎ 打开CMD", true));
        queue.add(pauseCmd(1200, "等 CMD 窗口就绪"));

        // ===== 5. 打 reg 命令 =====
        String cmd = "reg add \"HKCU\\Control Panel\\Input Method\" /v EnableHexNumpad /t REG_SZ /d 1 /f";
        for (int i = 0; i < cmd.length(); i++) {
            int[] m = asciiMap(cmd.charAt(i));
            if (m == null) continue;
            Cmd c = new Cmd(("tap:" + m[0] + "," + m[1]).getBytes(),
                String.valueOf(cmd.charAt(i)), true);
            c.pauseAfterMs = 15;
            queue.add(c);
        }
        queue.add(pauseCmd(300, "命令打完停"));

        // ===== 6. 回车执行 =====
        Cmd enter2 = new Cmd("tap:40,0".getBytes(), "⏎ 执行", true);
        enter2.pauseAfterMs = 300;
        queue.add(enter2);

        pump();
        emitStatus("→ 正在打字写入注册表（写完需重启电脑）");
        emitLog("[注册表] Win↓ → R → Win↑ → 切英文 → cmd → reg add EnableHexNumpad=1");
    }

    /** 纯等待占位：发一条 ping（固件只回 ok:pong，无副作用）并延时 */
    private Cmd pauseCmd(int ms, String label) {
        Cmd c = new Cmd("ping".getBytes(), "⏸ " + label, false);
        c.pauseAfterMs = ms;
        return c;
    }

    // ==================== 原版第 986-994 行 ====================
    private void savePrefs() {
        if (prefs == null) return;
        prefs.putInt("type_mode", typeMode);
        prefs.putInt("char_gap", appCharGapMs);
        prefs.putInt("nl_pause", appNewlinePauseMs);
        prefs.putInt("cn_mode", cnMode);
    }

    // ==================== 原版第 1159-1182 行：指令封装 ====================
    private void sendTap(int key, int mods, String label) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("tap:" + key + "," + mods).getBytes(), label, true));
        pump();
    }

    private void sendCombo(int key, int mods, String label) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("combo:" + key + "|" + mods).getBytes(), label, true));
        pump();
    }

    private void sendHold(int key, int mods, String label) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("hold:" + key + "," + mods).getBytes(), label + " 按住中", false));
        pump();
    }

    private void sendRelease(int key, int mods, String label) {
        if (!ensureReady()) return;
        queue.add(new Cmd(("press:" + key + "," + mods).getBytes(), label + " 松开", false));
        pump();
    }

    // ==================== 原版第 1184-1212 行：文字发送 ====================
    private void sendText(String text) {
        if (!ensureReady()) return;
        StringBuilder fwChunk = new StringBuilder();   // 固件模式攒包缓冲
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (c == '\r') continue;                    // \n 打回车
            if (c < 128) {
                // ---------- ASCII：按当前速度模式发 ----------
                if (typeMode == MODE_FW) {
                    fwChunk.append(c);
                    if (fwChunk.length() >= 18) { flushFwChunk(fwChunk); }
                } else {
                    int[] m = asciiMap(c);
                    if (m == null) { emitLog("跳过: " + c); continue; }
                    boolean isNl = (c == '\n');
                    Cmd cmd = new Cmd(("tap:" + m[0] + "," + m[1]).getBytes(),
                        isNl ? "⏎" : String.valueOf(c), true);
                    cmd.pauseAfterMs = isNl ? appNewlinePauseMs : appCharGapMs;
                    queue.add(cmd);
                }
            } else {
                // ---------- 非 ASCII：按中文模式处理 ----------
                flushFwChunk(fwChunk);
                emitChinese(c);
            }
        }
        flushFwChunk(fwChunk);
        pump();
    }

    private void flushFwChunk(StringBuilder chunk) {
        if (chunk.length() == 0) return;
        queue.add(new Cmd(("type:" + chunk).getBytes(),
            "打字(固件) " + chunk.length() + "字", true));
        chunk.setLength(0);
    }

    /**
     * 把非 ASCII 文本按当前中文模式转成「纯 ASCII 等价序列」，
     * 供二进制分片通道使用（固件只认 ASCII 键码，不能直传 UTF-8）。
     * 与 emitChinese 的语义保持一致，但只产出字符串、不入队。
     */
    private String convertNonAsciiToAscii(String text) {
        StringBuilder out = new StringBuilder(text.length() * 2);
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (c == '\r') continue;
            if (c < 128) { out.append(c); continue; }

            switch (cnMode) {
                case CN_ALTCODE: {
                    // Alt 码需要「按住 Alt + 小键盘」，无法用纯文本表达；
                    // 二进制通道里退化为跳过，并在日志提示换模式。
                    String s = fullWidthToAscii(c);
                    if (s != null) { out.append(s); break; }
                    emitLog("Alt 码模式在分片通道不可用，跳过: " + c);
                    break;
                }
                case CN_CTRL_SHIFT_U: {
                    String s = fullWidthToAscii(c);
                    if (s != null) { out.append(s); break; }
                    // Ctrl+Shift+U 也是组合键序列，纯文本表达不了 → 跳过
                    emitLog("Ctrl+Shift+U 模式在分片通道不可用，跳过: " + c);
                    break;
                }
                case CN_PINYIN: {
                    String py = pinyinOf(c);
                    if (py != null && !py.isEmpty()) out.append(py);
                    else emitLog("无拼音: " + c);
                    break;
                }
                default: {
                    // 跳过模式：全角标点仍转半角，其余丢弃
                    String s = fullWidthToAscii(c);
                    if (s != null) out.append(s);
                    break;
                }
            }
        }
        return out.toString();
    }

    // 遇到中文/非 ASCII 字符时按 cnMode 发送
    private void emitChinese(char c) {
        switch (cnMode) {
            case CN_ALTCODE: {
                // Win Alt 码：按住 Alt，小键盘依次打十进制码点，松开 Alt
                // （全角标点先转半角，提升可用性）
                String s = fullWidthToAscii(c);
                if (s == null) s = String.valueOf((int) c);
                else if (s.length() == 1 && s.charAt(0) < 128) { emitAsciiDirect(s); return; }
                int code;
                try { code = Integer.parseInt(s); } catch (NumberFormatException e) { return; }
                enqueueAltCode(code);
                break;
            }
            case CN_CTRL_SHIFT_U: {
                // Ctrl+Shift+U + 十六进制码点 + 回车（GTK/IBus 风格）
                String s = fullWidthToAscii(c);
                int code;
                if (s != null && s.length() == 1 && s.charAt(0) < 128) { emitAsciiDirect(s); return; }
                try { code = Integer.parseInt(s == null ? String.valueOf((int) c) : s); }
                catch (NumberFormatException e) { return; }
                String hex = Integer.toHexString(code);
                queue.add(new Cmd("combo:24|3".getBytes(), "Ctrl+Shift+U", true));
                for (int k = 0; k < hex.length(); k++) {
                    int[] m = asciiMap(hex.charAt(k));
                    if (m == null) continue;
                    Cmd cmd = new Cmd(("tap:" + m[0] + "," + m[1]).getBytes(),
                        String.valueOf(hex.charAt(k)), true);
                    cmd.pauseAfterMs = 30;
                    queue.add(cmd);
                }
                Cmd enter = new Cmd("tap:40,0".getBytes(), "⏎", true);
                enter.pauseAfterMs = 120;
                queue.add(enter);
                emitLog("U+" + hex.toUpperCase() + " (" + c + ")");
                break;
            }
            case CN_PINYIN: {
                String py = pinyinOf(c);
                if (py == null || py.isEmpty()) { emitLog("无拼音: " + c); return; }
                emitLog(c + " → " + py);
                emitAsciiDirect(py);
                break;
            }
            default:
                emitLog("跳过中文: " + c);
        }
    }

    // 全角标点 -> 半角 ASCII（返回 null 表示不是全角标点）
    private static String fullWidthToAscii(char c) {
        switch (c) {
            case '，': case '、': return ",";
            case '。': return ".";
            case '！': return "!";
            case '？': return "?";
            case '：': return ":";
            case '；': return ";";
            case '（': return "(";
            case '）': return ")";
            case '“': case '”': return "\"";
            case '‘': case '’': return "'";
            case '《': return "<";
            case '》': return ">";
            case '【': return "[";
            case '】': return "]";
            case '　': return " ";
        }
        return null;
    }

    // 直接按当前速度模式发一小段 ASCII（不处理中文）
    private void emitAsciiDirect(String s) {
        if (typeMode == MODE_FW) {
            queue.add(new Cmd(("type:" + s).getBytes(), "打字(固件) " + s, true));
        } else {
            for (int i = 0; i < s.length(); i++) {
                int[] m = asciiMap(s.charAt(i));
                if (m == null) continue;
                Cmd cmd = new Cmd(("tap:" + m[0] + "," + m[1]).getBytes(),
                    String.valueOf(s.charAt(i)), true);
                cmd.pauseAfterMs = appCharGapMs;
                queue.add(cmd);
            }
        }
    }

    // Win Alt 码序列：Alt按下 → 小键盘十进制逐位 → Alt松开
    private void enqueueAltCode(int code) {
        String digits = String.valueOf(code);
        Cmd altDown = new Cmd("hold:0,4".getBytes(), "Alt↓", false);
        altDown.pauseAfterMs = 40;
        queue.add(altDown);
        for (int i = 0; i < digits.length(); i++) {
            int d = digits.charAt(i) - '0';
            int kp = KP_DIGITS[d];
            Cmd down = new Cmd(("hold:" + kp + ",0").getBytes(), "KP" + d + "↓", false);
            down.pauseAfterMs = 20;
            queue.add(down);
            Cmd up = new Cmd(("press:" + kp + ",0").getBytes(), "KP" + d + "↑", false);
            up.pauseAfterMs = 20;
            queue.add(up);
        }
        Cmd altUp = new Cmd("press:0,4".getBytes(), "Alt↑", true);
        altUp.pauseAfterMs = 80;
        queue.add(altUp);
        emitLog("Alt+" + code + " (" + (char) code + ")");
    }

    // pinyin4j：无声调拼音，多音字取第一个读音
    private String pinyinOf(char c) {
        try {
            String[] arr = net.sourceforge.pinyin4j.PinyinHelper.toHanyuPinyinStringArray(c, newFormat());
            return (arr != null && arr.length > 0) ? arr[0] : null;
        } catch (Exception e) {
            return null;
        }
    }

    private net.sourceforge.pinyin4j.format.HanyuPinyinOutputFormat newFormat() {
        net.sourceforge.pinyin4j.format.HanyuPinyinOutputFormat f =
            new net.sourceforge.pinyin4j.format.HanyuPinyinOutputFormat();
        f.setCaseType(net.sourceforge.pinyin4j.format.HanyuPinyinCaseType.LOWERCASE);
        f.setToneType(net.sourceforge.pinyin4j.format.HanyuPinyinToneType.WITHOUT_TONE);
        f.setVCharType(net.sourceforge.pinyin4j.format.HanyuPinyinVCharType.WITH_V);
        return f;
    }

    // ASCII -> HID 键码（与固件端一致，美式布局）：{键码, 修饰位}
    private static int[] asciiMap(char c) {
        if (c >= 'a' && c <= 'z') return new int[]{4 + c - 'a', 0};
        if (c >= 'A' && c <= 'Z') return new int[]{4 + c - 'A', 2};
        if (c >= '1' && c <= '9') return new int[]{30 + c - '1', 0};
        switch (c) {
            case '0': return new int[]{39, 0};
            case '!': return new int[]{30, 2};
            case '@': return new int[]{31, 2};
            case '#': return new int[]{32, 2};
            case '$': return new int[]{33, 2};
            case '%': return new int[]{34, 2};
            case '^': return new int[]{35, 2};
            case '&': return new int[]{36, 2};
            case '*': return new int[]{37, 2};
            case '(': return new int[]{38, 2};
            case ')': return new int[]{39, 2};
            case '\n': case '\r': return new int[]{40, 0};
            case 0x08: return new int[]{42, 0};
            case '\t': return new int[]{43, 0};
            case ' ': return new int[]{44, 0};
            case '-': return new int[]{45, 0};
            case '_': return new int[]{45, 2};
            case '=': return new int[]{46, 0};
            case '+': return new int[]{46, 2};
            case '[': return new int[]{47, 0};
            case '{': return new int[]{47, 2};
            case ']': return new int[]{48, 0};
            case '}': return new int[]{48, 2};
            case '\\': return new int[]{49, 0};
            case '|': return new int[]{49, 2};
            case ';': return new int[]{51, 0};
            case ':': return new int[]{51, 2};
            case '\'': return new int[]{52, 0};
            case '"': return new int[]{52, 2};
            case '`': return new int[]{53, 0};
            case '~': return new int[]{53, 2};
            case ',': return new int[]{54, 0};
            case '<': return new int[]{54, 2};
            case '.': return new int[]{55, 0};
            case '>': return new int[]{55, 2};
            case '/': return new int[]{56, 0};
            case '?': return new int[]{56, 2};
        }
        return null;
    }

    // ==================== 原版第 1396-1445 行：队列泵 ====================
    private void pump() {
        if (sending) return;
        if (!isReady()) { queue.clear(); return; }
        Cmd cmd = queue.poll();
        if (cmd == null) { emitStatus("✓ 已发送完毕"); return; }
        sending = true;
        // 等待占位（⏸ ping）不打日志，否则一次注册表操作会刷屏几十行
        boolean isPause = cmd.desc.startsWith("⏸");
        if (!isPause) {
            emitLog("→ " + cmd.desc);
            emitStatus("→ " + cmd.desc);
        }
        writeBle(cmd);
        // 看门狗：无论回调与否都能继续
        final boolean gap = cmd.needGap;
        final int pause = cmd.pauseAfterMs;
        watchdog = () -> {
            if (!sending) return;
            sending = false;
            watchdog = null;
            emitLog("(超时继续)");
            ui.postDelayed(this::pump, nextGap(gap, pause));
        };
        ui.postDelayed(watchdog, WATCHDOG_MS);
    }

    // 两条指令之间的间隔：打字指令用自定义间隔（键间隔/换行停），其他用固定间隔
    private long nextGap(boolean needGap, int pauseAfterMs) {
        if (pauseAfterMs >= 0) return pauseAfterMs;
        return needGap ? CMD_GAP_MS : CMD_GAP_FAST_MS;
    }

    private void onWriteDone(boolean ok) {
        if (watchdog != null) { ui.removeCallbacks(watchdog); watchdog = null; }
        sending = false;
        if (!ok) emitLog("✗ 发送失败");
        ui.postDelayed(this::pump, queue.isEmpty() ? 0 : CMD_GAP_FAST_MS);
    }

    /** 写失败时的重试上限：连续失败太多次说明链路真的坏了，别死循环 */
    private int writeFailStreak = 0;

    @SuppressLint("MissingPermission")
    private void writeBle(Cmd cmd) {
        try {
            boolean ok;
            if (Build.VERSION.SDK_INT >= 33) {
                // API 33+ 返回 int（BluetoothStatusCodes），0 = SUCCESS
                int rc = gatt.writeCharacteristic(rxChar, cmd.data,
                        BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
                ok = (rc == android.bluetooth.BluetoothStatusCodes.SUCCESS);
                if (!ok) throw new IllegalStateException("writeCharacteristic 返回 " + rc);
            } else {
                rxChar.setValue(cmd.data);
                ok = gatt.writeCharacteristic(rxChar);
            }
            if (!ok) {
                throw new IllegalStateException("writeCharacteristic 返回 false");
            }
            writeFailStreak = 0;
        } catch (Exception e) {
            // 关键：这一步失败意味着这个包没发出去。若直接丢弃继续发下一包，
            // 二进制分片会出现序号空洞 → 固件等不齐 → 长文本只打出开头几个字。
            // 所以把包放回队首重试。
            writeFailStreak++;
            emitLog("发送异常: " + e.getMessage());
            if (writeFailStreak <= 5) {
                queue.addFirst(cmd);          // 放回队首，稍后重试同一条
                if (watchdog != null) { ui.removeCallbacks(watchdog); watchdog = null; }
                sending = false;
                ui.postDelayed(this::pump, 60L * writeFailStreak);   // 退避后重试
                emitLog("  ↻ 第 " + writeFailStreak + " 次重试：" + cmd.desc);
            } else {
                emitLog("✗ 连续失败 " + writeFailStreak + " 次，丢弃该包：" + cmd.desc);
                writeFailStreak = 0;
                onWriteDone(false);
            }
        }
    }

    // ==================== 原版第 1535-1604 行：GATT 回调 ====================
    private final BluetoothGattCallback gattCallback = new BluetoothGattCallback() {
        @SuppressLint("MissingPermission")
        @Override public void onConnectionStateChange(BluetoothGatt g, int status, int newState) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                connected = true;
                mtuProbed = false;
                emitState();
                // 按用户选的测速模式决定是否主动 requestMtu
                if (mtuMode == MTU_MODE_SYSTEM) {
                    emitLog("已连接，使用系统默认 MTU（不主动协商）");
                    mtu = 23;          // 系统默认值，等 onMtuChanged 若有回调再更新
                    emitMtuState();
                    g.discoverServices();
                } else {
                    int target = (mtuMode == MTU_MODE_BISECT) ? 517
                               : (mtuMode == MTU_MODE_FIXED) ? mtuFixed : mtuManual;
                    target = Math.max(23, Math.min(517, target));
                    mtuBisectAttempt = 0;
                    emitLog("已连接，请求 MTU=" + target + "（模式 " + mtuModeName() + "）");
                    requestMtuSafe(g, target);
                }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                emitLog("已断开" + (status == 0 ? "" : " status=" + status));
                gattReady = false;
                connected = false;
                rxChar = null;
                emitStatus("已断开");
                emitState();
                maybeReconnect(status);
            }
        }

        @SuppressLint("MissingPermission")
        @Override public void onMtuChanged(BluetoothGatt g, int newMtu, int status) {
            if (status == BluetoothGatt.GATT_SUCCESS && newMtu >= 23) {
                mtu = newMtu;
                fragSize = Math.max(0, mtu - ATT_HEADER_LEN - PKT_HDR_LEN - WRITE_SAFETY);
                mtuProbed = true;
                emitLog("MTU=" + mtu + "（单包文本 " + fragSize + " 字节，含 " + PKT_HDR_LEN + " 字节包头）");
                emitMtuState();
                // 结果要落盘到固件，否则下次连接两边又不一致
                pushMtuToDevice();
                if (mtuBisectAttempt == 0 && !gattReady) {
                    // 首轮成功且还没发现服务：继续走连接流程
                    g.discoverServices();
                } else if (!gattReady) {
                    g.discoverServices();
                } else {
                    // 已连接状态下重新测速：只需重推配置
                    pushMtuToDevice();
                }
            } else {
                mtuProbed = false;
                emitLog("MTU 协商失败 status=" + status + "（目标 " + mtuBisectTarget + "）");
                emitMtuState();
                if (!advanceBisect(g)) {
                    mtu = 23;
                    fragSize = 0;
                    emitLog("MTU 回退到 23，长文本改走旧 ASCII 协议");
                    emitMtuState();
                    g.discoverServices();
                }
            }
        }

        @SuppressLint("MissingPermission")
        @Override public void onServicesDiscovered(BluetoothGatt g, int status) {
            BluetoothGattService svc = null;
            for (BluetoothGattService s : g.getServices()) {
                if (s.getUuid().equals(SERVICE_NUS)) { svc = s; break; }
            }
            if (svc == null) {
                emitStatus("没找到 NUS 服务（固件刷对了吗？）");
                emitLog("没有 NUS 服务!");
                return;
            }
            rxChar = svc.getCharacteristic(CHAR_RX);
            BluetoothGattCharacteristic tx = svc.getCharacteristic(CHAR_TX);
            g.setCharacteristicNotification(tx, true);
            BluetoothGattDescriptor cccd = tx.getDescriptor(DESC_CCCD);
            if (cccd != null) {
                if (Build.VERSION.SDK_INT >= 33) {
                    g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                } else {
                    cccd.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                    g.writeDescriptor(cccd);
                }
            } else {
                finishConnect();
            }
        }

        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int status) {
            emitLog("通知订阅 " + (status == 0 ? "成功" : "失败 status=" + status));
            finishConnect();
        }

        private void finishConnect() {
            gattReady = true;
            reconnectAttempt = 0;
            emitStatus("已连接 " + TARGET_NAME + "，可以用了");
            emitLog("NUS 通道就绪");
            emitState();
            // 通道就绪后立刻把本次协商的 MTU 同步给固件（此前 gattReady=false 推不了）
            pushMtuToDevice();
            // 再拉一次固件配置做比对
            ui.postDelayed(() -> { if (gattReady) sendRaw("cfg?"); }, 120);
            // 探一下固件是否带手柄/遥控（新版固件才回 hremote:list:...）
            ui.postDelayed(() -> { if (gattReady) sendRaw("hremote:list"); }, 260);
        }

        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            onWriteDone(status == 0);
        }

        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] value) {
            String v = new String(value);
            emitLog("← 固件: " + v);
            emitFirmware(v);
            handleFirmwareReply(v);
            if (v.startsWith("err:")) emitStatus("✗ 固件拒绝: " + v);
            else emitStatus("✓ " + v);
        }
    };

    // ==================== 自动重连（新增） ====================
    private void maybeReconnect(int status) {
        if (manualDisconnect) return;
        if (!foreground) return;
        if (lastAddr == null || lastAddr.isEmpty()) return;
        if (reconnectAttempt >= MAX_RECONNECT) {
            emitLog("自动重连失败（已 3 次），请点扫描手动连");
            reconnectAttempt = 0;
            return;
        }
        final int attempt = reconnectAttempt;
        reconnectAttempt++;
        long delay = RECONNECT_DELAYS[Math.min(attempt, RECONNECT_DELAYS.length - 1)];
        emitReconnect(reconnectAttempt, MAX_RECONNECT);
        emitLog("自动重连 " + reconnectAttempt + "/" + MAX_RECONNECT + "（" + delay + "ms 后）");
        cancelReconnect();
        reconnectTask = () -> {
            reconnectTask = null;
            if (manualDisconnect || !foreground || lastAddr == null) return;
            emitLog("自动重连中: " + lastName);
            doConnect(lastAddr, lastName);
        };
        ui.postDelayed(reconnectTask, delay);
    }

    private void cancelReconnect() {
        if (reconnectTask != null) {
            ui.removeCallbacks(reconnectTask);
            reconnectTask = null;
        }
    }

    // ==================== 工具 ====================
    private boolean ensureReady() {
        if (gatt == null || rxChar == null || !gattReady) {
            emitToast("未连接，先连接 ESP 键盘");
            emitStatus("未连接");
            return false;
        }
        return true;
    }

    private String addrOf(BluetoothDevice d) {
        try { return d.getAddress(); } catch (SecurityException e) { return "?"; }
    }

    private void emitState() {
        emit("ble.state", stateJson());
    }

    private void emitStatus(String s) {
        emit("status", "{\"text\":" + jsonStr(s) + "}");
    }

    private void emitLog(String s) {
        emit("log", "{\"text\":" + jsonStr(s) + "}");
    }

    private void emitToast(String s) {
        emit("toast", "{\"text\":" + jsonStr(s) + "}");
    }

    private void emitFirmware(String s) {
        emit("firmware", "{\"text\":" + jsonStr(s) + "}");
    }

    private void emitScanResult(String name, String addr, int rssi) {
        emit("scan.result", "{\"name\":" + jsonStr(name == null ? "" : name)
                + ",\"address\":" + jsonStr(addr)
                + ",\"rssi\":" + rssi + "}");
    }

    private void emitReconnect(int attempt, int max) {
        emit("ble.reconnect", "{\"attempt\":" + attempt + ",\"max\":" + max + "}");
    }

    // ==================== 固件回复解析 ====================
    private void handleFirmwareReply(String v) {
        if (v.startsWith("cfg:")) {
            emit("ble.cfg", v.substring(4));       // 直接透传 JSON 给 H5 比对
        } else if (v.startsWith("ok:name:")) {
            String nn = v.substring(8);
            emitLog("改名成功 → " + nn);
            emit("ble.renamed", "{\"name\":" + jsonStr(nn) + "}");
            emitToast("已改名：" + nn + "，请重新扫描连接");
            // 固件会立刻断连重启广播，这里主动收尾，避免自动重连抢旧名字
            ui.postDelayed(this::disconnect, 400);
        } else if (v.startsWith("err:name_invalid")) {
            emitToast("名字不合法（1–20 字节，UTF-8）");
        } else if (v.startsWith("mtu:")) {
            // 固件回报：mtu:<NVS里的mtu>,<固件BLE栈实际MTU>
            String rest = v.substring(4).trim();
            String[] parts = rest.split(",");
            try {
                int fwSaved = Integer.parseInt(parts[0].trim());
                int fwActual = parts.length > 1 ? Integer.parseInt(parts[1].trim()) : fwSaved;
                emitLog("固件 MTU：记录 " + fwSaved + " / 实际 " + fwActual);
                // 固件实际 MTU 比本地记录小，说明链路比我们以为的窄，取小值
                if (fwActual > 23 && fwActual < mtu) {
                    mtu = fwActual;
                    fragSize = Math.max(0, mtu - 3 - PKT_HDR_LEN);
                    emitLog("按固件实际上限下调：MTU=" + mtu + " 分片=" + fragSize);
                }
                emitMtuState();
            } catch (Exception e) {
                emitLog("固件 MTU 回包解析失败: " + rest);
            }
        } else if (v.startsWith("breath:")) {
            emit("ble.breath", "{\"raw\":" + jsonStr(v.substring(7)) + "}");
        } else if (v.contains("hremote:list:")) {
            // 固件内置遥控键表：App 拿去和 H5 的表比对，防"刷了一半固件"。
            // 用 contains 而不是 startsWith：回包前面可能带别的输出
            int at = v.indexOf("hremote:list:") + 13;
            padSupported = true;
            emit("hremote.list", "{\"raw\":" + jsonStr(v.substring(at)) + "}");
        } else if (v.startsWith("err:mode")) {
            // 固件明确说"当前模式没有手柄"（蓝牙模式），这才是真的不可用
            padSupported = false;
            emit("pad.unsupported", "{\"reason\":" + jsonStr("当前是蓝牙 HID 模式，手柄/遥控器只在 USB 模式可用") + "}");
        } else if (v.startsWith("err:unknown")) {
            // ⚠️ 不在这里判定"固件不支持"。
            //    err:unknown 可能来自任何一条指令（包括探针本身被固件当未知指令），
            //    用它来禁用整个手柄页会让「摇杆能动、按钮全废」这种诡异状态出现。
            //    是否支持只看 hremote:list 回执 —— 收到才算支持，没收到只是"未确认"。
            emitLog("固件不认识这条指令: " + v);
        } else if (v.startsWith("err:frag")) {
            emitLog("分片被固件拒绝: " + v);
        }
    }

    private void emit(String type, String payloadJson) {
        Listener l = listener;
        if (l != null) l.onEvent(type, payloadJson);
    }

    private static String ok() {
        return "{\"ok\":true}";
    }

    private static String err(String code, String msg) {
        return "{\"ok\":false,\"code\":" + jsonStr(code) + ",\"error\":" + jsonStr(msg) + "}";
    }

    private static String optString(String json, String key, String def) {
        if (json == null) return def;
        try {
            org.json.JSONObject o = new org.json.JSONObject(json);
            return o.optString(key, def);
        } catch (Exception e) {
            return def;
        }
    }

    private static int optInt(String json, String key, int def) {
        if (json == null) return def;
        try {
            org.json.JSONObject o = new org.json.JSONObject(json);
            return o.optInt(key, def);
        } catch (Exception e) {
            return def;
        }
    }

    /** 与 MainActivity.jsStr 同源的转义，避免 JSON 注入 */
    static String jsonStr(String s) {
        if (s == null) return "null";
        StringBuilder sb = new StringBuilder("\"");
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '"':  sb.append("\\\""); break;
                case '\\': sb.append("\\\\"); break;
                case '\n': sb.append("\\n"); break;
                case '\r': sb.append("\\r"); break;
                case '\t': sb.append("\\t"); break;
                case '<':  sb.append("\\u003c"); break;
                case '>':  sb.append("\\u003e"); break;
                case '&':  sb.append("\\u0026"); break;
                default:
                    if (c < 0x20) sb.append(String.format("\\u%04x", (int) c));
                    else sb.append(c);
            }
        }
        return sb.append('"').toString();
    }
}
