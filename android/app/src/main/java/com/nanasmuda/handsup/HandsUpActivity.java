package com.nanasmuda.handsup;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.text.InputType;
import android.view.Display;
import android.view.DisplayCutout;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.EditText;

import java.nio.ByteBuffer;

public class HandsUpActivity extends NativeActivity {
    public static final String GLYPHS =
            " !\"#$%&'()*+,-./0123456789:;<=>?@" +
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`" +
            "abcdefghijklmnopqrstuvwxyz{|}~\u00B0\u00B7\u25C0\u25B6\u2014\u2605";

    private static native void nativeOnTextResult(int tag, String value);
    private float maxRefreshHz = 0.0f;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        requestMaxRefreshRate();
        applyImmersive();
    }

    @Override
    protected void onResume() {
        super.onResume();
        requestMaxRefreshRate();
        applyImmersive();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            requestMaxRefreshRate();
            applyImmersive();
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        super.surfaceCreated(holder);
        applySurfaceFrameRate(holder);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        super.surfaceChanged(holder, format, width, height);
        applySurfaceFrameRate(holder);
    }

    @SuppressWarnings("deprecation")
    private void requestMaxRefreshRate() {
        try {
            Display disp = (Build.VERSION.SDK_INT >= 30) ? getDisplay() : null;
            if (disp == null) {
                WindowManager wm = (WindowManager) getSystemService(Context.WINDOW_SERVICE);
                if (wm != null) disp = wm.getDefaultDisplay();
            }
            if (disp == null) return;
            Display.Mode cur = disp.getMode();
            Display.Mode best = cur;
            Display.Mode[] modes = disp.getSupportedModes();
            if (modes != null) {
                for (Display.Mode m : modes) {
                    if (m.getPhysicalWidth() == cur.getPhysicalWidth()
                            && m.getPhysicalHeight() == cur.getPhysicalHeight()) {
                        float hz = m.getRefreshRate();
                        // Prefer stable 60Hz over 120Hz for open-world 3D thermal consistency
                        if (hz >= 59.0f && hz <= 62.0f) {
                            best = m;
                            break;
                        }
                        if (hz > best.getRefreshRate() + 0.1f && hz <= 92.0f) {
                            best = m;
                        }
                    }
                }
            }
            maxRefreshHz = best.getRefreshRate();
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.preferredDisplayModeId = best.getModeId();
            if (Build.VERSION.SDK_INT >= 21) {
                lp.preferredRefreshRate = best.getRefreshRate();
            }
            getWindow().setAttributes(lp);
        } catch (Throwable ignored) {
        }
    }

    private void applySurfaceFrameRate(SurfaceHolder holder) {
        if (holder == null) return;
        try {
            Surface sf = holder.getSurface();
            if (sf == null || !sf.isValid()) return;
            if (maxRefreshHz <= 1.0f) requestMaxRefreshRate();
            float targetHz = (maxRefreshHz >= 59.0f) ? Math.min(maxRefreshHz, 60.0f) : 60.0f;
            if (Build.VERSION.SDK_INT >= 31) {
                sf.setFrameRate(targetHz, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT, Surface.CHANGE_FRAME_RATE_ALWAYS);
            } else if (Build.VERSION.SDK_INT >= 30) {
                sf.setFrameRate(targetHz, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
            }
        } catch (Throwable ignored) {
        }
    }

    private void applyImmersive() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_FULLSCREEN);
    }

    public void vibrateMs(int ms) {
        try {
            Vibrator vib = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
            if (vib == null || !vib.hasVibrator()) return;
            if (Build.VERSION.SDK_INT >= 26) {
                vib.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE));
            } else {
                vib.vibrate(ms);
            }
        } catch (Throwable ignored) {
        }
    }

    public int[] getSafeInsets() {
        int[] out = new int[]{0, 0, 0, 0};
        if (Build.VERSION.SDK_INT >= 28) {
            try {
                WindowInsets wi = getWindow().getDecorView().getRootWindowInsets();
                if (wi != null) {
                    DisplayCutout dc = wi.getDisplayCutout();
                    if (dc != null) {
                        out[0] = dc.getSafeInsetLeft();
                        out[1] = dc.getSafeInsetTop();
                        out[2] = dc.getSafeInsetRight();
                        out[3] = dc.getSafeInsetBottom();
                    }
                }
            } catch (Throwable ignored) {
            }
        }
        return out;
    }

    public void showTextPrompt(final int tag, final String title, final String initial) {
        runOnUiThread(() -> {
            final EditText input = new EditText(HandsUpActivity.this);
            input.setInputType(InputType.TYPE_CLASS_TEXT);
            input.setSingleLine(true);
            if (initial != null) {
                input.setText(initial);
                input.setSelection(initial.length());
            }
            new AlertDialog.Builder(HandsUpActivity.this)
                    .setTitle(title != null ? title : "HANDS UP")
                    .setView(input)
                    .setPositiveButton("OK", (d, w) -> {
                        nativeOnTextResult(tag, input.getText().toString());
                        applyImmersive();
                    })
                    .setNegativeButton("Batal", (d, w) -> applyImmersive())
                    .setOnCancelListener(d -> applyImmersive())
                    .show();
        });
    }

    public void quitApp() {
        runOnUiThread(this::finish);
    }

    public float getDisplayDensity() {
        try {
            return getResources().getDisplayMetrics().density;
        } catch (Throwable ignored) {
            return 2.0f;
        }
    }

    public byte[] buildFontAtlas(float[] metricsOut) {
        final int W = 2048, H = 1024, CELL = 128, COLS = 16;
        Bitmap bmp = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
        Canvas cv = new Canvas(bmp);
        cv.drawColor(Color.TRANSPARENT);

        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        p.setColor(Color.WHITE);
        final float textPx = 76f;
        p.setTextSize(textPx);
        p.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));

        float baselineInCell = 92f;
        int n = GLYPHS.length();
        for (int i = 0; i < n; i++) {
            String ch = GLYPHS.substring(i, i + 1);
            int col = i % COLS;
            int row = i / COLS;
            float cx = col * CELL + 12f;
            float cy = row * CELL + baselineInCell;
            cv.drawText(ch, cx, cy, p);

            float adv = p.measureText(ch);
            float padL = 8f;
            float x0 = col * CELL + padL;
            float x1 = x0 + adv + 8f;
            float y0 = row * CELL + 12f;
            float y1 = (row + 1) * CELL - 8f;

            int k = i * 6;
            if (metricsOut != null && k + 5 < metricsOut.length) {
                metricsOut[k + 0] = x0 / W;
                metricsOut[k + 1] = y0 / H;
                metricsOut[k + 2] = x1 / W;
                metricsOut[k + 3] = y1 / H;
                metricsOut[k + 4] = adv / textPx;
                metricsOut[k + 5] = (x1 - x0) / (y1 - y0);
            }
        }

        byte[] rgba = new byte[W * H * 4];
        bmp.copyPixelsToBuffer(ByteBuffer.wrap(rgba));
        bmp.recycle();
        return rgba;
    }
}
