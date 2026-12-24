package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;
import android.view.accessibility.AccessibilityNodeInfo;

/** Single readiness line with status glyph and label. */
public final class ChecklistRow extends PressView {
    public static final int STATE_SUCCESS = 0;
    public static final int STATE_WARNING = 1;
    public static final int STATE_ERROR = 2;

    private final Paint textPaint = Ui.textPaint(14.5f, Ui.TEXT_CHECK, Ui.SANS_REGULAR);
    private String text;
    private String drawnText;
    private int state = STATE_SUCCESS;

    public ChecklistRow(Context context, String text) {
        super(context);
        this.text = text == null ? "" : text;
        setActionable(false);
    }

    public void setActionable(boolean actionable) {
        setClickable(actionable);
        setFocusable(actionable);
        setFocusableInTouchMode(false);
        invalidate();
    }

    public void setState(int state, String newText) {
        this.state = state;
        if (newText != null && !newText.contentEquals(text))
            text = newText;
        String prefix = state == STATE_SUCCESS ? "Ready: "
                : state == STATE_WARNING ? "Warning: " : "Needs attention: ";
        setContentDescription(prefix + text);
        recompute();
        invalidate();
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int desiredWidth = Ui.dpi(240f);
        int height = Ui.dpi(36f);
        setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                resolveSize(height, heightMeasureSpec));
        recompute();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        recompute();
    }

    private void recompute() {
        float textX = Ui.dp(15f) + Ui.dp(14f);
        float maxWidth = getWidth() - textX;
        if (maxWidth <= 0f) {
            drawnText = text;
            return;
        }
        drawnText = Ui.ellipsize(text, textPaint, maxWidth, TextUtils.TruncateAt.END);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float cy = getHeight() * 0.5f;
        int color;
        Icons.Icon icon;
        if (state == STATE_SUCCESS) {
            color = Ui.STATUS_SUCCESS;
            icon = Icons.Icon.CHECK;
        } else if (state == STATE_WARNING) {
            color = Ui.STATUS_WARNING;
            icon = Icons.Icon.WARNING;
        } else {
            color = Ui.STATUS_ERROR;
            icon = Icons.Icon.CROSS;
        }
        Icons.draw(canvas, icon, Ui.dp(15f) * 0.5f, cy, Ui.dp(15f), color, 2f);
        float textX = Ui.dp(15f) + Ui.dp(14f);
        Ui.drawSpaced(canvas, drawnText, textX, Ui.baselineForCenter(cy, textPaint), textPaint, 0f);
        if (isClickable())
            drawState(canvas, 6f, 6f);
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName(isClickable() ? android.widget.Button.class.getName()
                : android.widget.TextView.class.getName());
        info.setClickable(isClickable());
    }
}
