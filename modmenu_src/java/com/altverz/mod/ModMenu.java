package com.altverz.mod;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

/**
 * Floating mod menu for PvZ 2: AltverZ.
 *
 * The menu attaches to the game Activity's DecorView, so it needs no
 * SYSTEM_ALERT_WINDOW permission and no overlay service.
 *
 * The UI is data driven: native code returns one descriptor per feature.
 * Descriptor format: "kind|id|category|label|min|max|default|available"
 *   kind = S (SeekBar multiplier), T (toggle), B (one-shot button), H (info text)
 * The UI only writes values to native code. Native code applies them from
 * hooked game-thread functions, never from this UI thread.
 */
public final class ModMenu {
    private static final String TAG = "AltverZMod";
    private static boolean sStarted = false;
    private static boolean sNativeOk = false;

    // ---- native bridge (libAltverZMod.so) ----
    private static native String[] nativeFeatures();
    private static native void nativeSetValue(int id, int value);
    private static native void nativeTrigger(int id);
    private static native String nativeStatus();

    private ModMenu() {}

    /** Called from PvZ2GameActivity.onCreate after super.onCreate. */
    public static void start(final Activity activity) {
        if (sStarted || activity == null) return;
        sStarted = true;
        try {
            // libPVZ2.so and libSnowie.so are already loaded by the activity <clinit>.
            System.loadLibrary("AltverZMod");
            sNativeOk = true;
        } catch (Throwable t) {
            Log.e(TAG, "loadLibrary(AltverZMod) failed", t);
        }
        // Post twice: the game replaces its content view during startup.
        final Handler h = new Handler(Looper.getMainLooper());
        h.postDelayed(new Runnable() {
            @Override public void run() {
                try {
                    attach(activity);
                } catch (Throwable t) {
                    Log.e(TAG, "menu attach failed", t);
                }
            }
        }, 4000);
    }

    private static int dp(Context c, float v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                c.getResources().getDisplayMetrics());
    }

    private static GradientDrawable bg(int color, float radius) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(radius);
        return d;
    }

    private static void attach(final Activity act) {
        final ViewGroup decor = (ViewGroup) act.getWindow().getDecorView();
        final FrameLayout root = new FrameLayout(act);
        root.setClickable(false);

        // ---- collapsed floating icon ----
        final TextView icon = new TextView(act);
        icon.setText("AZ");
        icon.setTextColor(Color.WHITE);
        icon.setTypeface(Typeface.DEFAULT_BOLD);
        icon.setGravity(Gravity.CENTER);
        icon.setBackground(bg(0xCC2E7D32, dp(act, 26)));
        FrameLayout.LayoutParams ilp = new FrameLayout.LayoutParams(dp(act, 52), dp(act, 52));
        ilp.leftMargin = dp(act, 12);
        ilp.topMargin = dp(act, 80);
        root.addView(icon, ilp);

        // ---- expanded panel ----
        final LinearLayout panel = new LinearLayout(act);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackground(bg(0xEE1B1B1B, dp(act, 10)));
        panel.setPadding(dp(act, 10), dp(act, 8), dp(act, 10), dp(act, 8));
        panel.setVisibility(View.GONE);

        LinearLayout header = new LinearLayout(act);
        header.setOrientation(LinearLayout.HORIZONTAL);
        TextView title = new TextView(act);
        title.setText("AltverZ Mod Menu");
        title.setTextColor(0xFF8BC34A);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setTextSize(16);
        header.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        Button close = new Button(act);
        close.setText("—");
        close.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                panel.setVisibility(View.GONE);
                icon.setVisibility(View.VISIBLE);
            }
        });
        header.addView(close, new LinearLayout.LayoutParams(dp(act, 48), dp(act, 40)));
        panel.addView(header);

        final TextView status = new TextView(act);
        status.setTextColor(0xFFBDBDBD);
        status.setTextSize(11);
        panel.addView(status);

        ScrollView sv = new ScrollView(act);
        LinearLayout list = new LinearLayout(act);
        list.setOrientation(LinearLayout.VERTICAL);
        sv.addView(list);
        panel.addView(sv, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        buildFeatures(act, list);

        FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(dp(act, 330), dp(act, 300));
        plp.leftMargin = dp(act, 12);
        plp.topMargin = dp(act, 20);
        root.addView(panel, plp);

        icon.setOnTouchListener(new DragListener(icon, new Runnable() {
            @Override public void run() {
                status.setText(sNativeOk ? safeStatus() : "native library not loaded");
                icon.setVisibility(View.GONE);
                panel.setVisibility(View.VISIBLE);
            }
        }));

        decor.addView(root, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        root.bringToFront();
    }

    private static String safeStatus() {
        try { return nativeStatus(); } catch (Throwable t) { return "status unavailable"; }
    }

    private static void buildFeatures(final Activity act, final LinearLayout list) {
        String[] feats;
        try {
            feats = sNativeOk ? nativeFeatures() : new String[0];
        } catch (Throwable t) {
            feats = new String[0];
        }
        if (feats == null || feats.length == 0) {
            TextView tv = new TextView(act);
            tv.setText("No features available (native library missing or game version mismatch).");
            tv.setTextColor(Color.RED);
            list.addView(tv);
            return;
        }
        String lastCat = null;
        LinearLayout catBody = null;
        for (String f : feats) {
            final String[] p = f.split("\\|", -1);
            if (p.length < 8) continue;
            final String kind = p[0];
            final int id = Integer.parseInt(p[1]);
            final String cat = p[2];
            final String label = p[3];
            final int min = Integer.parseInt(p[4]);
            final int max = Integer.parseInt(p[5]);
            final int def = Integer.parseInt(p[6]);
            final boolean avail = "1".equals(p[7]);

            if (!cat.equals(lastCat)) {
                lastCat = cat;
                final LinearLayout body = new LinearLayout(act);
                body.setOrientation(LinearLayout.VERTICAL);
                final TextView h = new TextView(act);
                h.setText("▼ " + cat);
                h.setTextColor(0xFFFFC107);
                h.setTypeface(Typeface.DEFAULT_BOLD);
                h.setPadding(0, dp(act, 8), 0, dp(act, 4));
                h.setOnClickListener(new View.OnClickListener() {
                    @Override public void onClick(View v) {
                        boolean show = body.getVisibility() != View.VISIBLE;
                        body.setVisibility(show ? View.VISIBLE : View.GONE);
                        h.setText((show ? "▼ " : "► ") + cat);
                    }
                });
                list.addView(h);
                list.addView(body);
                catBody = body;
            }
            final String suffix = avail ? "" : "  (unavailable)";
            if ("S".equals(kind)) {
                final TextView tv = new TextView(act);
                tv.setTextColor(avail ? Color.WHITE : Color.GRAY);
                tv.setText(label + ": " + def + "x" + suffix);
                SeekBar sb = new SeekBar(act);
                sb.setMax(max - min);
                sb.setProgress(def - min);
                sb.setEnabled(avail);
                sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                    @Override public void onProgressChanged(SeekBar s, int prog, boolean user) {
                        int v = prog + min;
                        tv.setText(label + ": " + v + "x" + suffix);
                        set(id, v);
                    }
                    @Override public void onStartTrackingTouch(SeekBar s) {}
                    @Override public void onStopTrackingTouch(SeekBar s) {}
                });
                catBody.addView(tv);
                catBody.addView(sb);
            } else if ("T".equals(kind)) {
                Switch sw = new Switch(act);
                sw.setText(label + suffix);
                sw.setTextColor(avail ? Color.WHITE : Color.GRAY);
                sw.setEnabled(avail);
                sw.setChecked(def != 0);
                sw.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
                    @Override public void onCheckedChanged(CompoundButton b, boolean on) {
                        set(id, on ? 1 : 0);
                    }
                });
                catBody.addView(sw);
            } else if ("B".equals(kind)) {
                Button b = new Button(act);
                b.setText(label + suffix);
                b.setEnabled(avail);
                b.setAllCaps(false);
                b.setOnClickListener(new View.OnClickListener() {
                    @Override public void onClick(View v) {
                        try { nativeTrigger(id); } catch (Throwable t) { Log.e(TAG, "trigger", t); }
                    }
                });
                catBody.addView(b);
            } else {
                TextView tv = new TextView(act);
                tv.setText(label);
                tv.setTextColor(0xFFBDBDBD);
                tv.setTextSize(11);
                catBody.addView(tv);
            }
        }
    }

    private static void set(int id, int v) {
        try { nativeSetValue(id, v); } catch (Throwable t) { Log.e(TAG, "set", t); }
    }

    /** Drags the floating icon. A tap without movement opens the panel. */
    private static final class DragListener implements View.OnTouchListener {
        private final View view;
        private final Runnable onTap;
        private float downX, downY;
        private int startLeft, startTop;
        private boolean moved;

        DragListener(View v, Runnable tap) { view = v; onTap = tap; }

        @Override public boolean onTouch(View v, MotionEvent e) {
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) view.getLayoutParams();
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    downX = e.getRawX(); downY = e.getRawY();
                    startLeft = lp.leftMargin; startTop = lp.topMargin;
                    moved = false;
                    return true;
                case MotionEvent.ACTION_MOVE:
                    float dx = e.getRawX() - downX, dy = e.getRawY() - downY;
                    if (Math.abs(dx) > 10 || Math.abs(dy) > 10) moved = true;
                    lp.leftMargin = Math.max(0, startLeft + (int) dx);
                    lp.topMargin = Math.max(0, startTop + (int) dy);
                    view.setLayoutParams(lp);
                    return true;
                case MotionEvent.ACTION_UP:
                    if (!moved) onTap.run();
                    return true;
                default:
                    return false;
            }
        }
    }
}
