package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.content.res.AssetManager;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.text.TextUtils;
import android.util.DisplayMetrics;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/** Shared tokens, typefaces and small drawing helpers for the launcher UI. */
public final class Ui {
    public static final int BG_BASE = 0xFF080605;
    public static final int TAB_INACTIVE = 0xE01C1917;
    public static final int TAB_ACTIVE = 0xFFFAF6F0;
    public static final int TAB_PRESSED = 0xEB302A26;
    public static final int TAB_HOVER = 0xF226211D;
    public static final int INPUT_SURFACE = 0xA60E0B09;
    public static final int DIALOG_SURFACE = 0xFF161210;
    public static final int ACCENT = 0xFFF29152;
    public static final int ACCENT_PRESSED = 0xFFDC7D40;
    public static final int ACCENT_HEADER = 0xFFF09154;
    public static final int TEXT_PRIMARY = 0xFFF5F0EB;
    public static final int TEXT_ON_LIGHT = 0xFF120E0C;
    public static final int TEXT_SECONDARY = 0xFFD9D2CB;
    public static final int TEXT_MUTED = 0xFFA39A92;
    public static final int TEXT_MONO = 0xFFEAE4DE;
    public static final int TEXT_TAB_INACTIVE = 0xFFF2ECE6;
    public static final int TEXT_CHECK = 0xFFE8E2DC;
    public static final int TEXT_FOOTNOTE = 0xFFA59B93;
    public static final int ICON_PRIMARY = 0xFFEAE4DE;
    public static final int ICON_CHEVRON = 0xFFB8AEA6;
    public static final int BORDER_SUBTLE = 0x24FFFFFF;
    public static final int BORDER_CONTROL = 0x29FFFFFF;
    public static final int DIVIDER = 0x1AFFFFFF;
    public static final int STATE_HOVER = 0x0FFFF0E1;
    public static final int STATE_PRESSED = 0x1CFFF0E1;
    public static final int STATE_FOCUS_WASH = 0x14FFF0E1;
    public static final int DISABLED_SURFACE = 0xFF2B2521;
    public static final int DISABLED_BORDER = 0xFF3E3630;
    public static final int DISABLED_TEXT = 0xFF7A7068;
    public static final int SWITCH_OFF = 0xFF2E2925;
    public static final int SWITCH_OFF_BORDER = 0x29FFFFFF;
    public static final int SWITCH_THUMB_OFF = 0xFFA39A92;
    public static final int SLIDER_TRACK = 0x24FFFFFF;
    public static final int SLIDER_THUMB = 0xFFFAF6F0;
    public static final int STATUS_SUCCESS = 0xFF69C982;
    public static final int STATUS_WARNING = 0xFFF2B84B;
    public static final int STATUS_ERROR = 0xFFE8645A;
    public static final int DESTRUCTIVE_TEXT = 0xFFE8645A;
    public static final int DESTRUCTIVE_SURFACE = 0x1AE8645A;
    public static final int DESTRUCTIVE_BORDER = 0x59E8645A;

    public static Typeface SANS_REGULAR;
    public static Typeface SANS_MEDIUM;
    public static Typeface SANS_SEMIBOLD;
    public static Typeface SANS_BOLD;
    public static Typeface MONO_REGULAR;
    public static Typeface MONO_MEDIUM;

    private static float density = 1f;
    private static float scaledDensity = 1f;
    public static boolean compact;

    private Ui() {
    }

    public static void init(Context context) {
        if (context == null)
            return;
        Context app = context.getApplicationContext();
        if (app == null)
            app = context;
        DisplayMetrics metrics = app.getResources().getDisplayMetrics();
        boolean first = SANS_REGULAR == null;
        float newDensity = metrics.density;
        float newScaledDensity = metrics.scaledDensity;
        boolean newCompact = Math.round(metrics.heightPixels / newDensity) < 420;
        if (!first && newDensity == density && newScaledDensity == scaledDensity
                && newCompact == compact)
            return;
        density = newDensity;
        scaledDensity = newScaledDensity;
        compact = newCompact;
        if (!first)
            return;
        AssetManager assets = app.getAssets();
        SANS_REGULAR = load(assets, "fonts/inter_regular.ttf");
        SANS_MEDIUM = load(assets, "fonts/inter_medium.ttf");
        SANS_SEMIBOLD = load(assets, "fonts/inter_semibold.ttf");
        SANS_BOLD = load(assets, "fonts/inter_bold.ttf");
        MONO_REGULAR = load(assets, "fonts/jetbrains_mono_regular.ttf");
        MONO_MEDIUM = load(assets, "fonts/jetbrains_mono_medium.ttf");
    }

    public static void configureFullscreenWindow(Window window) {
        if (window == null)
            return;
        if (Build.VERSION.SDK_INT >= 30)
            window.setDecorFitsSystemWindows(false);
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        window.setStatusBarColor(Color.TRANSPARENT);
        window.setNavigationBarColor(Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= 29) {
            window.setStatusBarContrastEnforced(false);
            window.setNavigationBarContrastEnforced(false);
        }
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                    ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                    : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(lp);
        }
    }

    public static void hideSystemBars(Window window) {
        if (window == null)
            return;
        int legacyFlags = View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY;
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            WindowInsetsController controller = window.getInsetsController();
            if (controller == null)
                controller = window.getDecorView().getWindowInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
            }
        }
        window.getDecorView().setSystemUiVisibility(legacyFlags);
    }

    private static Typeface load(AssetManager assets, String path) {
        try {
            return Typeface.createFromAsset(assets, path);
        } catch (RuntimeException e) {
            return Typeface.create(Typeface.SANS_SERIF, Typeface.NORMAL);
        }
    }

    public static float dp(float value) {
        return value * density;
    }

    public static int dpi(float value) {
        return Math.round(value * density);
    }

    public static float sp(float value) {
        return value * scaledDensity;
    }

    public static float rowHeightDp() {
        return compact ? 62f : 72f;
    }

    public static float rowHeight() {
        return dp(rowHeightDp());
    }

    public static float playHeight() {
        return dp(compact ? 62f : 76f);
    }

    public static Paint textPaint(float sizeSp, int color, Typeface typeface) {
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        paint.setTypeface(typeface != null ? typeface : SANS_REGULAR);
        paint.setTextSize(sp(sizeSp));
        paint.setColor(color);
        return paint;
    }

    public static Paint fillPaint(int color) {
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        return paint;
    }

    public static Paint strokePaint(float widthDp, int color) {
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(dp(widthDp));
        paint.setColor(color);
        return paint;
    }

    public static GradientDrawable rounded(int fill, int stroke, float radiusDp, float strokeDp) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(fill);
        drawable.setCornerRadius(dp(radiusDp));
        if (strokeDp > 0f)
            drawable.setStroke(dpi(strokeDp), stroke);
        return drawable;
    }

    public static int blend(int from, int to, float t) {
        if (t <= 0f)
            return from;
        if (t >= 1f)
            return to;
        int a = Math.round(Color.alpha(from) + (Color.alpha(to) - Color.alpha(from)) * t);
        int r = Math.round(Color.red(from) + (Color.red(to) - Color.red(from)) * t);
        int g = Math.round(Color.green(from) + (Color.green(to) - Color.green(from)) * t);
        int b = Math.round(Color.blue(from) + (Color.blue(to) - Color.blue(from)) * t);
        return Color.argb(a, r, g, b);
    }

    public static int withAlpha(int color, float alpha) {
        int a = Math.round(Math.max(0f, Math.min(1f, alpha)) * 255f);
        return (color & 0x00FFFFFF) | (a << 24);
    }

    public static String ellipsize(String text, Paint paint, float maxWidth, TextUtils.TruncateAt where) {
        if (text == null || maxWidth <= 0f)
            return "";
        if (paint.measureText(text) <= maxWidth)
            return text;
        return TextUtils.ellipsize(text, new android.text.TextPaint(paint), maxWidth, where).toString();
    }

    /** Width of text including manual composition-based letter spacing (em units). */
    public static float measureSpaced(Paint paint, String text, float spacingEm) {
        if (text == null || text.isEmpty())
            return 0f;
        if (spacingEm == 0f)
            return paint.measureText(text);
        float spacing = spacingEm * paint.getTextSize();
        float total = 0f;
        for (int i = 0; i < text.length(); i++) {
            total += paint.measureText(text, i, i + 1);
            if (i < text.length() - 1)
                total += spacing;
        }
        return total;
    }

    public static void drawSpaced(Canvas canvas, String text, float x, float baseline, Paint paint,
                                  float spacingEm) {
        if (text == null || text.isEmpty())
            return;
        if (spacingEm == 0f) {
            canvas.drawText(text, x, baseline, paint);
            return;
        }
        float spacing = spacingEm * paint.getTextSize();
        float cursor = x;
        for (int i = 0; i < text.length(); i++) {
            float width = paint.measureText(text, i, i + 1);
            if (width > 0f)
                canvas.drawText(text, i, i + 1, cursor, baseline, paint);
            cursor += width + spacing;
        }
    }

    public static float baselineForCenter(float centerY, Paint paint) {
        Paint.FontMetrics metrics = paint.getFontMetrics();
        return centerY - (metrics.ascent + metrics.descent) * 0.5f;
    }

    public static void drawCentered(Canvas canvas, String text, float cx, float cy, Paint paint,
                                    float spacingEm) {
        float width = measureSpaced(paint, text, spacingEm);
        drawSpaced(canvas, text, cx - width * 0.5f, baselineForCenter(cy, paint), paint, spacingEm);
    }

    public static void drawRight(Canvas canvas, String text, float right, float cy, Paint paint,
                                 float spacingEm) {
        float width = measureSpaced(paint, text, spacingEm);
        drawSpaced(canvas, text, right - width, baselineForCenter(cy, paint), paint, spacingEm);
    }
}
