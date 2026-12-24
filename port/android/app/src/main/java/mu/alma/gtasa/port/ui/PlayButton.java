package mu.alma.gtasa.port.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.animation.DecelerateInterpolator;
import android.view.animation.LinearInterpolator;

/** Pinned primary CTA with ready, pressed, disabled and launching states. */
public final class PlayButton extends PressView {
    private final Paint fillPaint = Ui.fillPaint(Ui.ACCENT);
    private final Paint strokePaint = Ui.strokePaint(1f, Ui.DISABLED_BORDER);
    private final Paint textPaint = Ui.textPaint(22f, Ui.TEXT_ON_LIGHT, Ui.SANS_BOLD);
    private final Paint spinnerPaint = Ui.strokePaint(2.2f, Ui.TEXT_ON_LIGHT);
    private final RectF spinnerRect = new RectF();
    private final float radius;
    private boolean loading;
    private float spinAngle;
    private ValueAnimator spinAnimator;
    private ValueAnimator scaleAnimator;

    public PlayButton(Context context) {
        super(context);
        Ui.init(context);
        radius = Ui.dp(12f);
        setFocusRingColor(Ui.TAB_ACTIVE);
        setRippleColor(Ui.TEXT_ON_LIGHT);
        setContentDescription("Play");
        spinnerPaint.setStrokeCap(Paint.Cap.ROUND);
        spinnerPaint.setStyle(Paint.Style.STROKE);
        setElevation(0f);
    }

    public void setLoading(boolean value) {
        if (loading == value)
            return;
        loading = value;
        setContentDescription(loading ? "Play, launching game" : "Play");
        if (loading)
            startSpinner();
        else
            stopSpinner();
        invalidate();
    }

    private void startSpinner() {
        if (spinAnimator != null || getWindowVisibility() != VISIBLE)
            return;
        spinAnimator = ValueAnimator.ofFloat(0f, 360f);
        spinAnimator.setDuration(900L);
        spinAnimator.setRepeatCount(ValueAnimator.INFINITE);
        spinAnimator.setInterpolator(new LinearInterpolator());
        spinAnimator.addUpdateListener(animation -> {
            spinAngle = (Float) animation.getAnimatedValue();
            invalidate();
        });
        spinAnimator.start();
    }

    private void stopSpinner() {
        if (spinAnimator != null) {
            spinAnimator.cancel();
            spinAnimator = null;
        }
        spinAngle = 0f;
    }

    @Override
    public void setEnabled(boolean enabled) {
        super.setEnabled(enabled);
        if (!enabled)
            setPressed(false);
        invalidate();
    }

    @Override
    public void setPressed(boolean pressed) {
        super.setPressed(pressed);
        if (scaleAnimator != null)
            scaleAnimator.cancel();
        float target = pressed && isEnabled() && !loading ? 0.985f : 1f;
        if (!isAttachedToWindow()) {
            setScaleX(target);
            setScaleY(target);
        } else {
            scaleAnimator = ValueAnimator.ofFloat(getScaleX(), target);
            scaleAnimator.setDuration(140L);
            scaleAnimator.setInterpolator(new DecelerateInterpolator(1.6f));
            scaleAnimator.addUpdateListener(animation -> {
                float value = (Float) animation.getAnimatedValue();
                setScaleX(value);
                setScaleY(value);
            });
            scaleAnimator.start();
        }
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int desiredWidth = Ui.dpi(220f);
        int height = Math.round(Ui.playHeight());
        setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                resolveSize(height, heightMeasureSpec));
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        boolean enabled = isEnabled();
        int fill;
        int fg;
        if (!enabled) {
            fill = Ui.DISABLED_SURFACE;
            fg = Ui.DISABLED_TEXT;
        } else {
            fill = isPressed() ? Ui.ACCENT_PRESSED : Ui.ACCENT;
            fg = Ui.TEXT_ON_LIGHT;
        }
        fillPaint.setColor(fill);
        canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);
        if (!enabled) {
            strokePaint.setColor(Ui.DISABLED_BORDER);
            canvas.drawRoundRect(0.5f, 0.5f, w - 0.5f, h - 0.5f, radius, radius, strokePaint);
        }

        textPaint.setColor(fg);
        textPaint.setTypeface(Ui.SANS_BOLD);
        float textWidth = Ui.measureSpaced(textPaint, "Play", 0.01f);
        float iconSlot = Ui.dp(22f);
        float gap = Ui.dp(12f);
        float total = iconSlot + gap + textWidth;
        float startX = (w - total) * 0.5f;
        float iconCx = startX + iconSlot * 0.5f;
        float cy = h * 0.5f;
        float textX = startX + iconSlot + gap;
        float textBaseline = Ui.baselineForCenter(cy, textPaint);

        if (loading) {
            if (!enabled)
                spinnerPaint.setColor(fg);
            else
                spinnerPaint.setColor(Ui.TEXT_ON_LIGHT);
            float r = Ui.dp(10f);
            spinnerRect.set(iconCx - r, cy - r, iconCx + r, cy + r);
            canvas.drawArc(spinnerRect, spinAngle, 270f, false, spinnerPaint);
        } else {
            Icons.draw(canvas, Icons.Icon.PLAY, iconCx, cy, Ui.dp(28f), fg, 1f);
        }
        Ui.drawSpaced(canvas, "Play", textX, textBaseline, textPaint, 0.01f);

        if (enabled)
            drawState(canvas, 12f, 12f, false);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (loading)
            return true;
        return super.onTouchEvent(event);
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (loading)
            return true;
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (loading)
            return true;
        return super.onKeyUp(keyCode, event);
    }

    @Override
    public boolean performClick() {
        if (loading)
            return false;
        return super.performClick();
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName(android.widget.Button.class.getName());
    }

    @Override
    protected void onWindowVisibilityChanged(int visibility) {
        super.onWindowVisibilityChanged(visibility);
        if (visibility == VISIBLE) {
            if (loading)
                startSpinner();
        } else {
            stopSpinner();
        }
    }

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        stopSpinner();
        if (scaleAnimator != null) {
            scaleAnimator.cancel();
            scaleAnimator = null;
        }
    }
}
