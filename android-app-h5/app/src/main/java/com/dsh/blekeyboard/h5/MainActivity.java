package com.dsh.blekeyboard.h5;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.widget.FrameLayout;

import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;
import androidx.webkit.WebSettingsCompat;
import androidx.webkit.WebViewAssetLoader;
import androidx.webkit.WebViewFeature;

import org.json.JSONObject;

/**
 * 纯壳 Activity：只负责 WebView、系统栏、权限与 JS 桥。
 * 所有界面表现为 web/ 下的 H5 负责。
 */
public class MainActivity extends Activity {

    private static final String DOMAIN = "appassets.androidplatform.net";
    private static final String URL = "https://" + DOMAIN + "/assets/www/index.html";

    private WebView web;
    private Prefs prefs;
    private BleClient ble;
    /** 点了扫描但还没权限：授予后自动继续 */
    private boolean pendingScan = false;

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        prefs = new Prefs(this);
        ble = new BleClient(this, prefs);
        applySystemBars();

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xFF0E1116);

        web = new WebView(this);
        web.setBackgroundColor(0x00000000);
        root.addView(web, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        setContentView(root);

        WebSettings ws = web.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(false);
        ws.setAllowFileAccess(false);
        ws.setAllowContentAccess(false);
        ws.setSupportZoom(false);
        ws.setBuiltInZoomControls(false);
        ws.setMediaPlaybackRequiresUserGesture(true);
        ws.setTextZoom(100);            // 不让系统字号缩放撕裂布局，字号由 H5 自己控
        ws.setCacheMode(WebSettings.LOAD_NO_CACHE);
        if (Build.VERSION.SDK_INT >= 26) ws.setSafeBrowsingEnabled(false);
        // 我们的配色是手调的，禁止 WebView 自己反色
        if (WebViewFeature.isFeatureSupported(WebViewFeature.ALGORITHMIC_DARKENING)) {
            WebSettingsCompat.setAlgorithmicDarkeningAllowed(ws, false);
        }
        web.setOverScrollMode(View.OVER_SCROLL_NEVER);

        final WebViewAssetLoader loader = new WebViewAssetLoader.Builder()
                .setDomain(DOMAIN)
                .addPathHandler("/assets/", new WebViewAssetLoader.AssetsPathHandler(this))
                .build();

        web.setWebViewClient(new android.webkit.WebViewClient() {
            @Override
            public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest req) {
                return loader.shouldInterceptRequest(req.getUrl());
            }
        });

        web.addJavascriptInterface(new Bridge(), "EspBridge");

        ble.setListener((type, payload) -> runOnUiThread(() -> {
            if (web == null) return;
            web.evaluateJavascript("window.__espEmit && window.__espEmit("
                    + jsStr(type) + "," + (payload == null ? "null" : payload) + ")", null);
        }));

        // 系统栏 insets 传给 H5，避免内容被刘海/手势条压住
        ViewCompat.setOnApplyWindowInsetsListener(root, (v, insets) -> {
            int top = insets.getInsets(WindowInsetsCompat.Type.statusBars()).top;
            int bottom = insets.getInsets(WindowInsetsCompat.Type.navigationBars()).bottom;
            int ime = insets.getInsets(WindowInsetsCompat.Type.ime()).bottom;
            pushInsets(top, bottom, ime);
            return insets;
        });

        web.loadUrl(URL);
    }

    // ==================== 系统栏 / 主题 ====================

    private void applySystemBars() {
        boolean dark = prefs.effectiveDark(this);
        WindowCompat.setDecorFitsSystemWindows(getWindow(), false);
        getWindow().setStatusBarColor(0x00000000);
        getWindow().setNavigationBarColor(0x00000000);
        WindowInsetsControllerCompat c = WindowCompat.getInsetsController(getWindow(), getWindow().getDecorView());
        c.setAppearanceLightStatusBars(!dark);
        c.setAppearanceLightNavigationBars(!dark);
        getWindow().setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(
                dark ? 0xFF0E1116 : 0xFFF3F4F6));
        if (Build.VERSION.SDK_INT >= 28) {
            getWindow().getAttributes().layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
    }

    private void pushInsets(int top, int bottom, int ime) {
        if (web == null) return;
        web.evaluateJavascript("window.__espInsets&&window.__espInsets(" + top + "," + bottom + "," + ime + ")", null);
    }

    private void syncTheme() {
        boolean dark = prefs.effectiveDark(this);
        applySystemBars();
        if (web != null) {
            web.evaluateJavascript("window.__espTheme&&window.__espTheme(" + jsStr(prefs.themeMode()) + "," + dark + ")", null);
        }
    }

    @Override
    public void onConfigurationChanged(android.content.res.Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        // 只改了 uiMode（系统深浅色切换）时也要把新值推给 H5
        if ("system".equals(prefs.themeMode())) syncTheme();
    }

    // ==================== 返回键 ====================

    @Override
    public void onBackPressed() {
        if (web == null) { super.onBackPressed(); return; }
        web.evaluateJavascript("window.__espBack&&window.__espBack()", handled -> {
            if (!"true".equals(handled)) finish();
        });
    }

    // ==================== JS 桥 ====================

    private class Bridge {

        @JavascriptInterface
        public String state() {
            JSONObject o = new JSONObject();
            try {
                o.put("themeMode", prefs.themeMode());
                o.put("systemDark", Prefs.systemDark(MainActivity.this));
                o.put("dark", prefs.effectiveDark(MainActivity.this));
                o.put("stub", false);
                o.put("sdk", Build.VERSION.SDK_INT);
                o.put("model", Build.MODEL);
                o.put("ble", new JSONObject(ble.stateJson()));
                o.put("hasPerm", hasBlePerms());
            } catch (Exception ignored) { }
            return o.toString();
        }

        @JavascriptInterface
        public String call(String action, String payloadJson) {
            try {
                switch (action) {
                    case "scan.start":
                        // 没权限先申请，授予后 onRequestPermissionsResult 里自动重扫
                        if (!hasBlePerms()) {
                            pendingScan = true;
                            runOnUiThread(MainActivity.this::requestBlePerms);
                            return "{\"ok\":true,\"code\":\"perm_pending\"}";
                        }
                        return ble.startScan();
                    case "scan.stop":    return ble.stopScan();
                    case "connect": {
                        String addr = optString(payloadJson, "address", "");
                        String nm = optString(payloadJson, "name", "");
                        if (!addr.isEmpty()) return ble.connectByAddress(addr, nm);
                        return ble.connectByName(nm);
                    }
                    case "disconnect":   return ble.disconnect();
                    case "send":         return ble.send(payloadJson);
                    case "text.send":    return ble.sendTextAction(optString(payloadJson, "text", ""));
                    case "engine.config": return ble.applyEngineConfig(payloadJson);
                    // ---- MTU / 分片 / 配置 / 改名 ----
                    case "mtu.probe":    return ble.probeMtu(payloadJson);
                    case "mtu.state":    return ble.mtuStateJson();
                    case "text.binary":  return ble.sendBinaryText(
                            optString(payloadJson, "text", ""),
                            optInt(payloadJson, "charGap", 40),
                            optInt(payloadJson, "nlPause", 200));
                    case "cfg.query":    return ble.queryConfig();
                    case "cfg.apply":    return ble.applyDeviceConfig(payloadJson);
                    case "device.rename": return ble.renameDevice(optString(payloadJson, "name", ""));
                    case "ble.state": {
                        JSONObject o = new JSONObject();
                        o.put("ok", true);
                        o.put("data", new JSONObject(ble.stateJson()));
                        return o.toString();
                    }
                    case "ble.devices": {
                        JSONObject o = new JSONObject();
                        o.put("ok", true);
                        o.put("data", new org.json.JSONArray(ble.devicesJson()));
                        return o.toString();
                    }
                    case "theme.set": {
                        String mode = optString(payloadJson, "mode", "system");
                        if (!"system".equals(mode) && !"light".equals(mode) && !"dark".equals(mode)) mode = "system";
                        prefs.setThemeMode(mode);
                        runOnUiThread(MainActivity.this::syncTheme);
                        return ok();
                    }
                    case "haptic":       runOnUiThread(MainActivity.this::buzz); return ok();
                    // ---- 手柄 / 遥控器（USB HID 复合设备） ----
                    case "pad.send":     return ble.send(payloadJson);
                    case "remote.input": return ble.remoteInput(
                            optInt(payloadJson, "usage", 0),
                            optInt(payloadJson, "kind", 0));
                    case "remote.list":  return ble.remoteList();
                    case "remote.releaseall": return ble.remoteReleaseAll();
                    case "pad.supported": {
                        JSONObject o = new JSONObject();
                        o.put("ok", true);
                        o.put("data", ble.isPadSupported());
                        return o.toString();
                    }
                    case "perm.request": runOnUiThread(MainActivity.this::requestBlePerms); return ok();
                    case "prefs.get":    return prefsGet(optString(payloadJson, "key", ""));
                    case "prefs.set":    return prefsSet(payloadJson);
                    case "app.exit":     runOnUiThread(MainActivity.this::finish); return ok();
                    default:
                        return "{\"ok\":false,\"code\":\"unknown_action\",\"error\":" + jsStr(action) + "}";
                }
            } catch (Exception e) {
                return "{\"ok\":false,\"error\":" + jsStr(String.valueOf(e.getMessage())) + "}";
            }
        }

        @JavascriptInterface
        public void log(String msg) {
            android.util.Log.i("EspH5", String.valueOf(msg));
        }

        /**
         * 鼠标移动快速通道：不返回任何东西、不做 JSON 解析。
         * pointermove 下每秒上百次调用，走 call() 的序列化开销太大，
         * 这里直接把两个整数交给累加器就返回。
         */
        @JavascriptInterface
        public void mouse(int dx, int dy) {
            ble.mouseInput(dx, dy);
        }

        /**
         * 手柄快速通道：与 mouse() 同级，纯数值、无 JSON、无返回值。
         * 摇杆 pointermove 每秒可达 100+ 次，走 call() 的序列化开销太大。
         */
        @JavascriptInterface
        public void gamepad(int x, int y, int z, int rz, int hat, int btn, int rx, int ry) {
            ble.gamepadInput(x, y, z, rz, hat, btn, rx, ry);
        }

        /** 遥控器：kind 0=点按 1=按下 2=松开 */
        @JavascriptInterface
        public void remote(int usage, int kind) {
            ble.remoteInput(usage, kind);
        }
    }

    private String prefsGet(String key) {
        String v = prefs.getString(key, null);
        return "{\"ok\":true,\"value\":" + (v == null ? "null" : jsStr(v)) + "}";
    }

    private String prefsSet(String payloadJson) {
        try {
            JSONObject o = new JSONObject(payloadJson);
            prefs.putString(o.getString("key"), o.getString("value"));
            return ok();
        } catch (Exception e) {
            return "{\"ok\":false,\"error\":\"bad_payload\"}";
        }
    }

    private static String optString(String json, String key, String def) {
        if (json == null) return def;
        try {
            JSONObject o = new JSONObject(json);
            return o.optString(key, def);
        } catch (Exception e) {
            return def;
        }
    }

    private static int optInt(String json, String key, int def) {
        if (json == null) return def;
        try {
            JSONObject o = new JSONObject(json);
            return o.optInt(key, def);
        } catch (Exception e) {
            return def;
        }
    }

    private static String ok() {
        return "{\"ok\":true}";
    }

    private static String jsStr(String s) {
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

    // ==================== 震动 / 权限 ====================

    @SuppressLint("MissingPermission")
    private void buzz() {
        try {
            android.os.Vibrator v = (android.os.Vibrator) getSystemService(VIBRATOR_SERVICE);
            if (v == null || !v.hasVibrator()) return;
            if (Build.VERSION.SDK_INT >= 26) {
                v.vibrate(android.os.VibrationEffect.createOneShot(18,
                        android.os.VibrationEffect.DEFAULT_AMPLITUDE));
            } else {
                v.vibrate(18);
            }
        } catch (Exception ignored) { }
    }

    private boolean hasBlePerms() {
        if (Build.VERSION.SDK_INT >= 31) {
            return checkSelfPermission("android.permission.BLUETOOTH_SCAN") == PackageManager.PERMISSION_GRANTED
                    && checkSelfPermission("android.permission.BLUETOOTH_CONNECT") == PackageManager.PERMISSION_GRANTED;
        }
        return checkSelfPermission(android.Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED;
    }

    private void requestBlePerms() {
        if (Build.VERSION.SDK_INT >= 31) {
            requestPermissions(new String[]{
                    "android.permission.BLUETOOTH_SCAN",
                    "android.permission.BLUETOOTH_CONNECT"}, 1);
        } else {
            requestPermissions(new String[]{android.Manifest.permission.ACCESS_FINE_LOCATION}, 1);
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] perms, int[] results) {
        super.onRequestPermissionsResult(code, perms, results);
        boolean granted = results.length > 0;
        for (int r : results) if (r != PackageManager.PERMISSION_GRANTED) granted = false;
        if (web != null) {
            web.evaluateJavascript("window.__espEmit&&window.__espEmit('perm',{granted:" + granted + "})", null);
        }
        // 申请前就想扫描的，授予后自动开始
        if (granted && pendingScan) {
            pendingScan = false;
            ble.startScan();
        } else if (!granted) {
            pendingScan = false;
        }
    }

    // ==================== 生命周期 ====================

    @Override
    protected void onResume() {
        super.onResume();
        if (ble != null) ble.setForeground(true);
    }

    @Override
    protected void onPause() {
        super.onPause();
        // 离开前台就停掉自动重连，回前台再连（避免后台耗电/误连）
        if (ble != null) ble.setForeground(false);
    }

    @Override
    protected void onDestroy() {
        if (web != null) {
            web.removeJavascriptInterface("EspBridge");
            web.destroy();
            web = null;
        }
        if (ble != null) ble.destroy();
        super.onDestroy();
    }
}
