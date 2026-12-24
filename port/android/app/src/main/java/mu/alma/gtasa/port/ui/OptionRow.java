package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;
import android.view.accessibility.AccessibilityNodeInfo;

/** Dialog choice row or folder row; optional trailing caption and checkmark. */
public final class OptionRow extends PressView {
    private final Paint labelPaint = Ui.textPaint(14.5f, Ui.TEXT_PRIMARY, Ui.SANS_MEDIUM);
    private final Paint captionPaint = Ui.textPaint(10.5f, Ui.STATUS_SUCCESS, Ui.SANS_SEMIBOLD);
    private final Paint dividerPaint = Ui.fillPaint(Ui.DIVIDER);
    private final float padH;
    private final float checkSize;
    private String label;
    private String drawnLabel;
    private String caption;
    private boolean selected;
    private boolean showCheck;
    private int checkColor = Ui.ACCENT;
    private boolean showDivider = true;

    public OptionRow(Context context, String label) {
        super(context);
        Ui.init(context);
        this.label = label == null ? "" : label;
        padH = Ui.dp(16f);
        checkSize = Ui.dp(16f);
        setContentDescription(this.label);
    }

    public void setCaption(String caption) {
        this.caption = caption;
        invalidate();
    }

    public void setTrailingCheck(int color) {
        showCheck = true;
        checkColor = color;
        invalidate();
    }

    public void setSelected(boolean selected) {
        this.selected = selected;
        showCheck = selected;
        checkColor = Ui.ACCENT;
        invalidate();
    }

    public void setShowDivider(boolean showDivider) {
        this.showDivider = showDivider;
        invalidate();
    }

    public void setActionable(boolean actionable) {
        setClickable(actionable);
        setFocusable(actionable);
        invalidate();
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int desiredWidth = Ui.dpi(240f);
        int height = Ui.dpi(48f);
        setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                resolveSize(height, heightMeasureSpec));
        recompute();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        recompute();
    }

    private float trailingWidth() {
        float width = 0f;
        if (showCheck) {
            width += checkSize;
            if (caption != null && !caption.isEmpty())
                width += Ui.dp(8f) + Ui.measureSpaced(captionPaint, caption, 0.05f);
        } else if (caption != null && !caption.isEmpty()) {
            width += Ui.measureSpaced(captionPaint, caption, 0.05f);
        }
        return width;
    }

    private void recompute() {
        float trailing = trailingWidth();
        float maxWidth = getWidth() - padH * 2f - (trailing > 0f ? trailing + Ui.dp(12f) : 0f);
        if (maxWidth <= 0f) {
            drawnLabel = label;
            return;
        }
        drawnLabel = Ui.ellipsize(label, labelPaint, maxWidth, TextUtils.TruncateAt.END);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        float cy = h * 0.5f;
        labelPaint.setColor(isEnabled() ? (selected ? Ui.TEXT_PRIMARY : Ui.TEXT_SECONDARY)
                : Ui.DISABLED_TEXT);
        Ui.drawSpaced(canvas, drawnLabel, padH, Ui.baselineForCenter(cy, labelPaint), labelPaint, 0f);

        float right = w - padH;
        if (showCheck) {
            Icons.draw(canvas, Icons.Icon.CHECK, right - checkSize * 0.5f, cy, checkSize,
                    checkColor, 2f);
            right -= checkSize;
            if (caption != null && !caption.isEmpty()) {
                right -= Ui.dp(8f);
                captionPaint.setColor(checkColor);
                Ui.drawRight(canvas, caption, right, cy, captionPaint, 0.05f);
            }
        } else if (caption != null && !caption.isEmpty()) {
            captionPaint.setColor(Ui.STATUS_SUCCESS);
            Ui.drawRight(canvas, caption, right, cy, captionPaint, 0.05f);
        }
        if (showDivider)
            canvas.drawRect(0f, h - Ui.dp(1f), w, h, dividerPaint);
        if (isClickable() || isFocusable())
            drawState(canvas, 6f, 6f);
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        if (showCheck)
            info.setChecked(selected);
        if (!isClickable())
            info.setClassName(android.widget.TextView.class.getName());
        info.setContentDescription(label);
    }
}
