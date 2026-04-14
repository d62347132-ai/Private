package com.esp;

import android.util.Log;

// ImGui Renderer bridge by @VDYYDV
// Calls native ImGui rendering from Java
public class ImGuiRenderer {

    private static final String TAG = "ImGuiRenderer";

    static {
        try {
            System.loadLibrary("memory");
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "Failed: " + e.getMessage());
        }
    }

    // ── Init / lifecycle ─────────────────────────────────────────────────
    public static native void    init();
    public static native void    resize(int width, int height);
    public static native void    render();
    public static native void    touch(boolean down, float x, float y);
    public static native boolean wantsInput();

    // ── ESP config state (read after each frame) ──────────────────────────
    public static native boolean isEspEnabled();
    public static native boolean isBoxEnabled();
    public static native boolean isLineEnabled();
    public static native boolean isNamesEnabled();
    public static native boolean isDistanceEnabled();
    public static native boolean isHealthEnabled();
    public static native boolean isCounterEnabled();
    public static native float   getMaxDist();

    // ── Helper: sync ImGui config → EspConfig ────────────────────────────
    public static void syncToConfig(EspConfig cfg) {
        cfg.espEnabled      = isEspEnabled();
        cfg.boxEnabled      = isBoxEnabled();
        cfg.lineEnabled     = isLineEnabled();
        cfg.namesEnabled    = isNamesEnabled();
        cfg.distanceEnabled = isDistanceEnabled();
        cfg.healthEnabled   = isHealthEnabled();
        cfg.counterEnabled  = isCounterEnabled();
        cfg.maxEspDistance  = getMaxDist();
    }
}
