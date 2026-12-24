package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;
import android.view.accessibility.AccessibilityNodeInfo;

/** Monospace path display; tap opens the manual path editor. */
public final class PathBoxView extends PressView {
    private final Paint fillPaint = Ui.fillPaint(Ui.INPUT_SURFACE);
    private final Paint strokePaint = Ui.strokePaint(1f, Ui.BORDER_SUBTLE);
    private final Paint textPaint = Ui.textPaint(14.5f, Ui.TEXT_MONO, Ui.MONO_REGULAR);
    private final float radius;
    private final float padding;
    private String path = "";
    private String drawnPath = "";

    public PathBoxView(Context context) {
        super(context);
        radius = Ui.dp(8f);
        padding = Ui.dp(16f);
        setContentDescription("Game folder path");
    }

    public void setPath(String value) {
        path = value == null ? "" : value;
        setContentDescription("Game folder path: " + path + ". Tap to edit.");
        recompute();
        invalidate();
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int desiredWidth = Ui.dpi(220f);
        int height = Ui.dpi(54f);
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
        float maxWidth = getWidth() - padding * 2f;
        if (maxWidth <= 0f) {
            drawnPath = path;
            return;
        }
        drawnPath = Ui.ellipsize(path, textPaint, maxWidth, TextUtils.TruncateAt.MIDDLE);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);
        canvas.drawRoundRect(0.5f, 0.5f, w - 0.5f, h - 0.5f, radius, radius, strokePaint);
        float baseline = Ui.baselineForCenter(h * 0.5f, textPaint);
        Ui.drawSpaced(canvas, drawnPath, padding, baseline, textPaint, 0f);
        drawState(canvas, 8f, 8f);
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName(android.widget.EditText.class.getName());
    }
}
