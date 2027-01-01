package com.dsh.blekeyboard.h5;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.Configuration;

/**
 * 轻量偏好存储：主题、引擎参数、快捷文本收藏都放这里，
 * 与 JS 侧 localStorage 分开，卸载前一直存在。
 */
public class Prefs {

    private static final String FILE = "esp_h5";
    private final SharedPreferences sp;

    public Prefs(Context ctx) {
        sp = ctx.getSharedPreferences(FILE, Context.MODE_PRIVATE);
    }

    public String getString(String key, String def) {
        return sp.getString(key, def);
    }

    public int getInt(String key, int def) {
        return sp.getInt(key, def);
    }

    public boolean getBool(String key, boolean def) {
        return sp.getBoolean(key, def);
    }

    public void putString(String key, String v) {
        sp.edit().putString(key, v).apply();
    }

    public void putInt(String key, int v) {
        sp.edit().putInt(key, v).apply();
    }

    public void putBool(String key, boolean v) {
        sp.edit().putBoolean(key, v).apply();
    }

    /** 主题模式：system / light / dark */
    public String themeMode() {
        return sp.getString("theme_mode", "system");
    }

    public void setThemeMode(String mode) {
        sp.edit().putString("theme_mode", mode).apply();
    }

    public static boolean systemDark(Context ctx) {
        int mode = ctx.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK;
        return mode == Configuration.UI_MODE_NIGHT_YES;
    }

    /** 实际生效是否深色：system 模式下跟随系统，否则听手动选择 */
    public boolean effectiveDark(Context ctx) {
        String m = themeMode();
        if ("light".equals(m)) return false;
        if ("dark".equals(m)) return true;
        return systemDark(ctx);
    }
}
