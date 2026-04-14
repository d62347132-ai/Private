package com.esp;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Intent;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.Log;
import android.view.WindowManager;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.List;

// ESP Service by @VDYYDV — IL2CPP Function Call approach
public class EspService extends Service {
    private static final String TAG = "EspService";

    private WindowManager wm;
    private EspView espView;
    private ImGuiOverlayView imguiView;
    private MemoryReader mr;
    private EspConfig cfg;
    private Handler handler;
    private Runnable ticker;
    private boolean running = false;

    private long il2cppBase = 0L;
    private long localGO = 0L;
    private float lx = 0f, ly = 0f, lz = 0f;
    private boolean hasLocalPos = false;

    @Override
    public void onCreate() {
        super.onCreate();
        wm = (WindowManager) getSystemService(WINDOW_SERVICE);
        mr = new MemoryReader();
        handler = new Handler(Looper.getMainLooper());
        cfg = new EspConfig();
        Offsets.load(getSharedPreferences("esp", MODE_PRIVATE));
        loadCfg();
    }

    private void loadCfg() {
        try {
            String s = getSharedPreferences("esp_cfg", MODE_PRIVATE).getString("c", null);
            if (s != null) {
                byte[] d = android.util.Base64.decode(s, android.util.Base64.DEFAULT);
                Object obj = new java.io.ObjectInputStream(new java.io.ByteArrayInputStream(d)).readObject();
                if (obj instanceof EspConfig) cfg = (EspConfig) obj;
            }
        } catch (Exception e) {
            Log.w(TAG, "Failed to load cfg", e);
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null) {
            Object extra = intent.getSerializableExtra("cfg");
            if (extra instanceof EspConfig) cfg = (EspConfig) extra;
        }
        cfg.espEnabled = true;
        startFg();
        if (!running) startEsp();
        else if (espView != null) espView.setConfig(cfg);
        return START_STICKY;
    }

    private void startFg() {
        String ch = "esp";
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            NotificationChannel nc = new NotificationChannel(ch, "ESP", NotificationManager.IMPORTANCE_LOW);
            NotificationManager nm = (NotificationManager) getSystemService(NOTIFICATION_SERVICE);
            if (nm != null) nm.createNotificationChannel(nc);
        }
        Notification n = new Notification.Builder(this, ch)
                .setContentTitle("ESP Oxide — @VDYYDV")
                .setContentText("Active")
                .setSmallIcon(android.R.drawable.ic_dialog_info)
                .build();
        startForeground(1, n);
    }

    private void startEsp() {
        if (!mr.hasRoot()) {
            Toast.makeText(this, "ROOT недоступен!", Toast.LENGTH_LONG).show();
            stopSelf();
            return;
        }

        int pid = mr.findProcess(cfg.getGamePackage());
        if (pid < 0) {
            Toast.makeText(this, "Oxide не запущена!", Toast.LENGTH_LONG).show();
            stopSelf();
            return;
        }

        long base = mr.findLibIl2Cpp();
        if (base == 0L) {
            Toast.makeText(this, "libil2cpp не найден!", Toast.LENGTH_LONG).show();
            stopSelf();
            return;
        }

        il2cppBase = base;
        Offsets.LIBIL2CPP_BASE = base;
        Offsets.save(getSharedPreferences("esp", MODE_PRIVATE));
        Log.i(TAG, "base=0x" + Long.toHexString(base));

        addOverlay();
        running = true;
        startLoop();
    }

    private void addOverlay() {
        if (espView != null || imguiView != null) return;
        espView = new EspView(this, cfg);
        imguiView = new ImGuiOverlayView(this);
        int t = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                ? WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY
                : WindowManager.LayoutParams.TYPE_PHONE;
        WindowManager.LayoutParams espParams = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.MATCH_PARENT,
                WindowManager.LayoutParams.MATCH_PARENT,
                t,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                        | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT);
        espParams.setTitle("ESP Overlay");
        wm.addView(espView, espParams);

        WindowManager.LayoutParams imguiParams = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.MATCH_PARENT,
                WindowManager.LayoutParams.MATCH_PARENT,
                t,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                        | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT);
        imguiParams.setTitle("ImGui Overlay");
        wm.addView(imguiView, imguiParams);
    }

    private void startLoop() {
        ticker = new Runnable() {
            @Override
            public void run() {
                if (!running) return;
                long t0 = System.currentTimeMillis();
                try {
                    tick();
                } catch (Throwable e) {
                    Log.e(TAG, "tick", e);
                }
                long dt = System.currentTimeMillis() - t0;
                if (running) handler.postDelayed(this, Math.max(8L, 33L - dt));
            }
        };
        handler.post(ticker);
    }

    private void tick() {
        if (espView == null) return;
        ImGuiRenderer.syncToConfig(cfg);
        espView.setConfig(cfg);

        if (!cfg.espEnabled) {
            espView.clearEnemies();
            return;
        }

        long cam = mr.il2cpp_Camera_getMain(il2cppBase);
        if (cam == 0L) {
            espView.clearEnemies();
            return;
        }

        hasLocalPos = false;
        long lp = mr.il2cpp_GetLocalPlayer(il2cppBase);
        if (lp != 0L) {
            localGO = lp;
            long lt = mr.il2cpp_GetTransform(il2cppBase, lp);
            if (lt != 0L) {
                float[] pos = mr.il2cpp_GetPosition(il2cppBase, lt);
                if (pos != null && pos.length >= 3 && isFinite3(pos)) {
                    lx = pos[0];
                    ly = pos[1];
                    lz = pos[2];
                    hasLocalPos = true;
                }
            }
        }

        long[] gos = findTargets();
        if (gos == null || gos.length == 0) {
            espView.clearEnemies();
            return;
        }

        int viewH = Math.max(1, espView.getHeight());
        int viewW = Math.max(1, espView.getWidth());
        List<Enemy> list = new ArrayList<>();
        int idx = 0;

        for (long go : gos) {
            if (go == 0L || go == localGO) continue;
            long tr = mr.il2cpp_GetTransform(il2cppBase, go);
            if (tr == 0L) continue;

            float[] wp = mr.il2cpp_GetPosition(il2cppBase, tr);
            if (wp == null || wp.length < 3 || !isFinite3(wp)) continue;
            float ex = wp[0], ey = wp[1], ez = wp[2];
            if (Math.abs(ex) < 0.0001f && Math.abs(ey) < 0.0001f && Math.abs(ez) < 0.0001f) continue;

            float[] sc = mr.il2cpp_Camera_WorldToScreen(il2cppBase, cam, ex, ey, ez);
            if (sc == null || sc.length < 3 || !isFinite3(sc) || sc[2] <= 0f) continue;

            float dist;
            if (hasLocalPos) {
                float dx = ex - lx, dy = ey - ly, dz = ez - lz;
                dist = (float) Math.sqrt(dx * dx + dy * dy + dz * dz);
                if (!Float.isFinite(dist) || dist < 0.5f || dist > cfg.maxEspDistance) continue;
            } else {
                dist = Math.max(1f, sc[2]);
            }

            float sx = sc[0];
            float sy = viewH - sc[1];
            if (!Float.isFinite(sx) || !Float.isFinite(sy)) continue;
            if (sx < -128 || sy < -128 || sx > viewW + 128 || sy > viewH + 128) continue;

            String name = mr.il2cpp_GetName(il2cppBase, go);
            Enemy e = new Enemy(idx++);
            e.setWorldPosition(ex, ey, ez);
            e.setScreenPosition(sx, sy);
            e.distance = dist;
            e.isAlive = true;
            e.isVisible = true;
            e.name = (name != null && !name.trim().isEmpty()) ? name.trim() : "Player";
            e.setHealth(100f, 100f);
            list.add(e);
            if (list.size() >= Offsets.MAX_ENTITIES) break;
        }

        espView.updateEnemies(list);
    }

    private long[] findTargets() {
        String[] tags = {"Player", "player", "Enemy"};
        for (String tag : tags) {
            long[] list = mr.il2cpp_FindGameObjectsWithTag(il2cppBase, tag);
            if (list != null && list.length > 0) return list;
        }
        return null;
    }

    private boolean isFinite3(float[] v) {
        return Float.isFinite(v[0]) && Float.isFinite(v[1]) && Float.isFinite(v[2]);
    }

    @Override
    public void onDestroy() {
        running = false;
        if (handler != null) handler.removeCallbacksAndMessages(null);
        if (espView != null && wm != null) {
            try {
                wm.removeViewImmediate(espView);
            } catch (Exception ignored) {
            }
        }
        if (imguiView != null && wm != null) {
            try {
                wm.removeViewImmediate(imguiView);
            } catch (Exception ignored) {
            }
        }
        espView = null;
        imguiView = null;
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent i) {
        return null;
    }
}
