package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;
import android.view.accessibility.AccessibilityNodeInfo;

/** Reusable rounded button used by dialogs, secondary actions and the editor toolbar. */
public final class LauncherButton extends PressView {
    public static final int STYLE_PRIMARY = 0;
    public static final int STYLE_SECONDARY = 1;
    public static final int STYLE_GHOST = 2;
    public static final int STYLE_DESTRUCTIVE = 3;

    private final Paint fillPaint = Ui.fillPaint(Ui.ACCENT);
    private final Paint strokePaint = Ui.strokePaint(1f, Ui.BORDER_SUBTLE);
    private final Paint textPaint = Ui.textPaint(14f, Ui.TEXT_PRIMARY, Ui.SANS_SEMIBOLD);
    private final float radius;
    private final float padH;
    private String label = "";
    private String drawnLabel = "";
    private int style = STYLE_SECONDARY;

    public LauncherButton(Context context) {
        super(context);
        Ui.init(context);
        radius = Ui.dp(8f);
        padH = Ui.dp(18f);
        setElevation(0f);
    }

    public void setLabel(String label) {
        this.label = label == null ? "" : label;
        setContentDescription(this.label);
        recompute();
        requestLayout();
        invalidate();
    }

    public void setStyle(int style) {
        this.style = style;
        if (style == STYLE_PRIMARY) {
            setFocusRingColor(Ui.TAB_ACTIVE);
            setRippleColor(Ui.TEXT_ON_LIGHT);
        } else {
            setFocusRingColor(Ui.ACCENT);
            setRippleColor(0xFFFFF0E1);
        }
        invalidate();
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        float textWidth = Ui.measureSpaced(textPaint, label, 0.005f);
        int desiredWidth = (int) Math.ceil(textWidth + padH * 2f);
        int desiredHeight = Ui.dpi(48f);
        setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                resolveSize(desiredHeight, heightMeasureSpec));
        recompute();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        recompute();
    }

    private void recompute() {
        float maxWidth = getWidth() - padH * 2f;
        if (maxWidth <= 0f) {
            drawnLabel = label;
            return;
        }
        drawnLabel = Ui.ellipsize(label, textPaint, maxWidth, TextUtils.TruncateAt.END);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        boolean enabled = isEnabled();
        boolean primary = style == STYLE_PRIMARY;
        boolean destructive = style == STYLE_DESTRUCTIVE;
        boolean ghost = style == STYLE_GHOST;
        int fill;
        int border;
        int fg;
        if (!enabled) {
            fill = Ui.DISABLED_SURFACE;
            border = Ui.DISABLED_BORDER;
            fg = Ui.DISABLED_TEXT;
        } else if (primary) {
            fill = isPressed() ? Ui.ACCENT_PRESSED : Ui.ACCENT;
            border = 0;
            fg = Ui.TEXT_ON_LIGHT;
        } else if (destructive) {
            fill = isPressed() ? 0x33E8645A : Ui.DESTRUCTIVE_SURFACE;
            border = Ui.DESTRUCTIVE_BORDER;
            fg = Ui.DESTRUCTIVE_TEXT;
        } else if (ghost) {
            fill = 0x001C1917;
            border = Ui.BORDER_SUBTLE;
            fg = Ui.TEXT_SECONDARY;
        } else {
            fill = isPressed() ? 0xFF27221E : 0xFF1C1917;
            border = Ui.BORDER_CONTROL;
            fg = Ui.TEXT_PRIMARY;
        }
        fillPaint.setColor(fill);
        canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);
        if (border != 0) {
            strokePaint.setColor(border);
            canvas.drawRoundRect(0.5f, 0.5f, w - 0.5f, h - 0.5f, radius, radius, strokePaint);
        }

        textPaint.setColor(fg);
        float textWidth = Ui.measureSpaced(textPaint, drawnLabel, 0.005f);
        float startX = (w - textWidth) * 0.5f;
        float cy = h * 0.5f;
        Ui.drawSpaced(canvas, drawnLabel, startX, Ui.baselineForCenter(cy, textPaint), textPaint,
                0.005f);
        boolean overlay = enabled && !primary && !destructive;
        drawState(canvas, 8f, 8f, overlay);
    }

    @Override
    public void setEnabled(boolean enabled) {
        super.setEnabled(enabled);
        invalidate();
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName(android.widget.Button.class.getName());
        info.setContentDescription(label);
    }
}
