package com.altverz.mod;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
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
import android.widget.ImageView;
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
    private static final String VERSION = "v1.1";
    private static final long POLL_MS = 2500L;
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

    // ----------------------------------------------------------------------------------
    // Icon: a PvZ sun drawn on a green lawn badge (no bundled resources needed).
    // ----------------------------------------------------------------------------------
    private static Bitmap drawIcon(Context c) {
        final float s = dp(c, 56);          // bitmap size in px
        Bitmap bmp = Bitmap.createBitmap((int) s, (int) s, Bitmap.Config.ARGB_8888);
        Canvas cv = new Canvas(bmp);
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

        // -- lawn badge: rounded square, green vertical gradient --
        float corner = s * 0.30f;
        RectF all = new RectF(0f, 0f, s, s);
        p.setShader(new LinearGradient(0f, 0f, 0f, s,
                0xFF4CAF50, 0xFF1B5E20, Shader.TileMode.CLAMP));
        cv.drawRoundRect(all, corner, corner, p);

        // top gloss
        p.setShader(new LinearGradient(0f, 0f, 0f, s * 0.55f,
                0x55FFFFFF, 0x00FFFFFF, Shader.TileMode.CLAMP));
        cv.drawRoundRect(all, corner, corner, p);

        // dark rim
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(s * 0.045f);
        p.setColor(0xFF10420F);
        cv.drawRoundRect(new RectF(s * 0.022f, s * 0.022f, s * 0.978f, s * 0.978f),
                corner, corner, p);
        p.setStyle(Paint.Style.FILL);

        final float cx = s * 0.5f, cy = s * 0.5f;

        // -- sun rays: 12 alternating long/short round-capped spokes --
        Paint rp = new Paint(Paint.ANTI_ALIAS_FLAG);
        rp.setStyle(Paint.Style.STROKE);
        rp.setStrokeCap(Paint.Cap.ROUND);
        rp.setStrokeWidth(s * 0.062f);
        rp.setColor(0xFFFFC107);
        for (int i = 0; i < 12; i++) {
            double ang = Math.PI * 2.0 * i / 12.0;
            float r0 = s * 0.175f;
            float r1 = (i % 2 == 0) ? s * 0.405f : s * 0.335f;
            cv.drawLine(cx + (float) Math.cos(ang) * r0, cy + (float) Math.sin(ang) * r0,
                        cx + (float) Math.cos(ang) * r1, cy + (float) Math.sin(ang) * r1, rp);
        }

        // -- sun disc: golden radial gradient with soft drop shadow --
        float bodyR = s * 0.215f;
        Paint sp = new Paint(Paint.ANTI_ALIAS_FLAG);
        sp.setColor(0x33000000);
        cv.drawCircle(cx, cy + s * 0.018f, bodyR * 1.05f, sp);   // shadow under disc
        Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
        bp.setShader(new RadialGradient(cx, cy, bodyR,
                new int[]{0xFFFFF59D, 0xFFFFD54F, 0xFFF9A825, 0xFFF57F17},
                new float[]{0f, 0.45f, 0.8f, 1f}, Shader.TileMode.CLAMP));
        cv.drawCircle(cx, cy, bodyR, bp);

        // rim of the disc
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(s * 0.014f);
        p.setColor(0xFFE65100);
        cv.drawCircle(cx, cy, bodyR, p);
        p.setStyle(Paint.Style.FILL);

        // specular highlight: short bright arc, top-left
        Paint hp = new Paint(Paint.ANTI_ALIAS_FLAG);
        hp.setStyle(Paint.Style.STROKE);
        hp.setStrokeCap(Paint.Cap.ROUND);
        hp.setStrokeWidth(s * 0.028f);
        hp.setColor(0xB3FFFFFF);
        RectF hb = new RectF(cx - bodyR * 0.72f, cy - bodyR * 0.72f,
                             cx + bodyR * 0.72f, cy + bodyR * 0.72f);
        cv.drawArc(hb, 195f, 55f, false, hp);

        return bmp;
    }

    // ----------------------------------------------------------------------------------
    // Status dot colors
    // ----------------------------------------------------------------------------------
    private static final int DOT_GREEN = 0xFF4CAF50;   // hooks active
    private static final int DOT_AMBER = 0xFFFFC107;   // waiting for libraries
    private static final int DOT_RED   = 0xFFEF5350;   // error / mismatch / no native

    private static int dotColorFor(String status) {
        if (!sNativeOk || status == null) return DOT_RED;
        if (status.contains("active:")) return DOT_GREEN;
        if (status.contains("waiting")) return DOT_AMBER;
        return DOT_RED;
    }

    private static String statusLine() {
        return sNativeOk ? safeStatus() : "native library not loaded";
    }

    private static void attach(final Activity act) {
        final ViewGroup decor = (ViewGroup) act.getWindow().getDecorView();
        final FrameLayout root = new FrameLayout(act);
        root.setClickable(false);

        // ---- collapsed floating icon: badge bitmap + live status dot ----
        final Bitmap iconBmp = drawIcon(act);
        final FrameLayout iconWrap = new FrameLayout(act);
        iconWrap.setBackground(bg(0x00000000, 0f));
        final ImageView iconIv = new ImageView(act);
        iconIv.setImageBitmap(iconBmp);
        iconWrap.addView(iconIv, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        final TextView dot = new TextView(act);
        dot.setBackground(dotDrawable(act));
        FrameLayout.LayoutParams dlp = new FrameLayout.LayoutParams(dp(act, 12), dp(act, 12), Gravity.TOP | Gravity.END);
        dlp.rightMargin = dp(act, 1);
        dlp.topMargin = dp(act, 1);
        iconWrap.addView(dot, dlp);
        if (Build.VERSION.SDK_INT >= 21) iconWrap.setElevation(dp(act, 6));

        FrameLayout.LayoutParams ilp = new FrameLayout.LayoutParams(dp(act, 52), dp(act, 52));
        ilp.leftMargin = dp(act, 12);
        ilp.topMargin = dp(act, 80);
        root.addView(iconWrap, ilp);

        // ---- expanded panel ----
        final LinearLayout panel = new LinearLayout(act);
        panel.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable pbg = bg(0xEE1B1B1B, dp(act, 10));
        pbg.setStroke(dp(act, 1), 0x33FFFFFF);
        panel.setBackground(pbg);
        panel.setPadding(dp(act, 10), dp(act, 8), dp(act, 10), dp(act, 8));
        panel.setVisibility(View.GONE);

        LinearLayout header = new LinearLayout(act);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        ImageView hIcon = new ImageView(act);
        hIcon.setImageBitmap(iconBmp);
        LinearLayout.LayoutParams hIlp = new LinearLayout.LayoutParams(dp(act, 24), dp(act, 24));
        hIlp.rightMargin = dp(act, 8);
        header.addView(hIcon, hIlp);
        TextView title = new TextView(act);
        title.setText("AltverZ Mod Menu");
        title.setTextColor(0xFF8BC34A);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setTextSize(15);
        header.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        Button close = new Button(act);
        close.setText("\u2014");
        close.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                panel.setVisibility(View.GONE);
                iconWrap.setVisibility(View.VISIBLE);
            }
        });
        header.addView(close, new LinearLayout.LayoutParams(dp(act, 44), dp(act, 40)));
        panel.addView(header);

        final TextView subtitle = new TextView(act);
        subtitle.setText("AltverZ 1.8.3f \u00b7 Mod Menu " + VERSION);
        subtitle.setTextColor(0xFF8A8A8A);
        subtitle.setTextSize(10);
        panel.addView(subtitle);

        final TextView status = new TextView(act);
        status.setTextColor(0xFFBDBDBD);
        status.setTextSize(11);
        panel.addView(status);

        ScrollView sv = new ScrollView(act);
        final LinearLayout list = new LinearLayout(act);
        list.setOrientation(LinearLayout.VERTICAL);
        sv.addView(list, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        panel.addView(sv, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        Button reset = new Button(act);
        reset.setText("Reset all to defaults");
        reset.setAllCaps(false);
        reset.setTextSize(12);
        reset.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                String[] feats;
                try {
                    feats = sNativeOk ? nativeFeatures() : new String[0];
                } catch (Throwable t) {
                    feats = new String[0];
                }
                if (feats != null) {
                    for (String f : feats) {
                        String[] p = f.split("\\|", -1);
                        if (p.length < 8) continue;
                        try {
                            set(Integer.parseInt(p[1]), Integer.parseInt(p[6]));
                        } catch (Throwable ignored) {}
                    }
                }
                list.removeAllViews();
                buildFeatures(act, list);
            }
        });
        panel.addView(reset, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        buildFeatures(act, list);

        FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(dp(act, 330), dp(act, 300));
        plp.leftMargin = dp(act, 12);
        plp.topMargin = dp(act, 20);
        root.addView(panel, plp);

        iconWrap.setOnTouchListener(new DragListener(iconWrap, new Runnable() {
            @Override public void run() {
                status.setText(statusLine());
                iconWrap.setVisibility(View.GONE);
                panel.setVisibility(View.VISIBLE);
            }
        }));

        // live status: dot on the collapsed badge, status text while open
        final Handler ph = new Handler(Looper.getMainLooper());
        final Runnable poll = new Runnable() {
            @Override public void run() {
                String st = statusLine();
                int col = dotColorFor(st);
                GradientDrawable dd = (GradientDrawable) dot.getBackground();
                dd.setColor(col);
                if (panel.getVisibility() == View.VISIBLE) status.setText(st);
                ph.postDelayed(this, POLL_MS);
            }
        };
        ph.postDelayed(poll, POLL_MS);
        root.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override public void onViewAttachedToWindow(View v) {}
            @Override public void onViewDetachedFromWindow(View v) { ph.removeCallbacks(poll); }
        });

        decor.addView(root, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        root.bringToFront();
        status.setText(statusLine());
    }

    private static GradientDrawable dotDrawable(Context c) {
        GradientDrawable d = new GradientDrawable();
        d.setShape(GradientDrawable.OVAL);
        d.setColor(DOT_AMBER);
        d.setStroke(dp(c, 2), 0xFFFFFFFF);
        return d;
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
                h.setText("\u25bc " + cat);
                h.setTextColor(0xFFFFC107);
                h.setTypeface(Typeface.DEFAULT_BOLD);
                h.setPadding(0, dp(act, 8), 0, dp(act, 4));
                h.setOnClickListener(new View.OnClickListener() {
                    @Override public void onClick(View v) {
                        boolean show = body.getVisibility() != View.VISIBLE;
                        body.setVisibility(show ? View.VISIBLE : View.GONE);
                        h.setText((show ? "\u25bc " : "\u25ba ") + cat);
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
