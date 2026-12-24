package mu.alma.gtasa.port.ui;

import android.animation.Animator;
import android.animation.AnimatorListenerAdapter;
import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.animation.DecelerateInterpolator;

/** Shared press, hover, focus and ripple feedback for custom controls. */
public abstract class PressView extends View {
    private static final DecelerateInterpolator RIPPLE_INTERPOLATOR =
            new DecelerateInterpolator(1.6f);

    private final Paint overlayPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ripplePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint focusPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path clipPath = new Path();
    private final Path rippleCircle = new Path();
    private final Path rippleClip = new Path();
    private final RectF clipRect = new RectF();
    private ValueAnimator rippleAnimator;
    private float clippedWidth = -1f;
    private float clippedHeight = -1f;
    private float clippedRadius = -1f;
    private float rippleX;
    private float rippleY;
    private float rippleProgress = -1f;
    private boolean hovered;
    private int focusColor = Ui.ACCENT;

    protected PressView(Context context) {
        super(context);
        Ui.init(context);
        setFocusable(true);
        setClickable(true);
        setSoundEffectsEnabled(false);
        overlayPaint.setStyle(Paint.Style.FILL);
        ripplePaint.setStyle(Paint.Style.FILL);
        ripplePaint.setColor(0xFFFFF0E1);
        focusPaint.setStyle(Paint.Style.STROKE);
        focusPaint.setStrokeWidth(Ui.dp(2f));
    }

    protected void drawState(Canvas canvas, float overlayRadiusDp, float focusRadiusDp) {
        drawState(canvas, overlayRadiusDp, focusRadiusDp, true);
    }

    protected void drawState(Canvas canvas, float overlayRadiusDp, float focusRadiusDp,
                             boolean pressOverlay) {
        float radius = Ui.dp(overlayRadiusDp);
        if (pressOverlay) {
            int overlay = 0;
            if (isEnabled() && isPressed())
                overlay = Ui.STATE_PRESSED;
            else if (isEnabled() && hovered)
                overlay = Ui.STATE_HOVER;
            else if (isFocused())
                overlay = Ui.STATE_FOCUS_WASH;
            if (overlay != 0) {
                overlayPaint.setColor(overlay);
                canvas.drawRoundRect(0f, 0f, getWidth(), getHeight(), radius, radius, overlayPaint);
            }
        }

        if (isEnabled() && rippleProgress >= 0f && getWidth() > 0 && getHeight() > 0) {
            float width = getWidth();
            float height = getHeight();
            float maxRadius = (float) Math.hypot(
                    Math.max(rippleX, width - rippleX),
                    Math.max(rippleY, height - rippleY));
            float current = maxRadius * rippleProgress;
            ripplePaint.setAlpha(Math.round(255f * 0.12f * (1f - rippleProgress)));
            float clipRadius = Math.min(radius, Math.min(width, height) * 0.5f);
            if (clipRadius <= 0.01f) {
                canvas.save();
                canvas.clipRect(0f, 0f, width, height);
                canvas.drawCircle(rippleX, rippleY, current, ripplePaint);
                canvas.restore();
            } else if (rippleX - current >= clipRadius && rippleX + current <= width - clipRadius
                    && rippleY - current >= clipRadius
                    && rippleY + current <= height - clipRadius) {
                canvas.drawCircle(rippleX, rippleY, current, ripplePaint);
            } else {
                if (clippedWidth != width || clippedHeight != height
                        || clippedRadius != clipRadius) {
                    clipRect.set(0f, 0f, width, height);
                    clipPath.reset();
                    clipPath.addRoundRect(clipRect, clipRadius, clipRadius, Path.Direction.CW);
                    clippedWidth = width;
                    clippedHeight = height;
                    clippedRadius = clipRadius;
                }
                rippleCircle.reset();
                rippleCircle.addCircle(rippleX, rippleY, current, Path.Direction.CW);
                if (rippleClip.op(rippleCircle, clipPath, Path.Op.INTERSECT))
                    canvas.drawPath(rippleClip, ripplePaint);
            }
        }

        if (isFocused())
            drawFocusRing(canvas, focusRadiusDp, focusColor, 2f);
    }

    protected void setFocusRingColor(int color) {
        focusColor = color;
    }

    protected void setRippleColor(int color) {
        ripplePaint.setColor(color);
    }

    protected void drawFocusRing(Canvas canvas, float radiusDp, int color, float widthDp) {
        float inset = Ui.dp(widthDp * 0.5f + 0.5f);
        float radius = Math.max(0f, Ui.dp(radiusDp) - inset);
        focusPaint.setColor(color);
        focusPaint.setStrokeWidth(Ui.dp(widthDp));
        canvas.drawRoundRect(inset, inset, getWidth() - inset, getHeight() - inset,
                radius, radius, focusPaint);
    }

    private void startRipple(float x, float y) {
        if (rippleAnimator != null) {
            rippleAnimator.cancel();
            rippleAnimator = null;
        }
        rippleX = x;
        rippleY = y;
        rippleProgress = 0f;
        rippleAnimator = ValueAnimator.ofFloat(0f, 1f);
        rippleAnimator.setDuration(320L);
        rippleAnimator.setInterpolator(RIPPLE_INTERPOLATOR);
        rippleAnimator.addUpdateListener(new ValueAnimator.AnimatorUpdateListener() {
            @Override
            public void onAnimationUpdate(ValueAnimator animation) {
                rippleProgress = (Float) animation.getAnimatedValue();
                invalidate();
            }
        });
        rippleAnimator.addListener(new AnimatorListenerAdapter() {
            @Override
            public void onAnimationEnd(Animator animation) {
                rippleProgress = -1f;
                invalidate();
            }

            @Override
            public void onAnimationCancel(Animator animation) {
                rippleProgress = -1f;
            }
        });
        rippleAnimator.start();
        invalidate();
    }

    public void cancelPress() {
        boolean changed = false;
        if (rippleAnimator != null) {
            rippleAnimator.cancel();
            rippleAnimator = null;
            changed = true;
        }
        if (rippleProgress >= 0f) {
            rippleProgress = -1f;
            changed = true;
        }
        if (isPressed()) {
            setPressed(false);
            changed = true;
        }
        if (changed)
            invalidate();
    }

    @Override
    public void setPressed(boolean pressed) {
        boolean changed = isPressed() != pressed;
        super.setPressed(pressed);
        if (changed)
            invalidate();
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (!isEnabled() || !isClickable())
            return super.onTouchEvent(event);
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            startRipple(event.getX(), event.getY());
            setPressed(true);
            return true;
        }
        if (action == MotionEvent.ACTION_MOVE) {
            boolean inside = event.getX() >= 0f && event.getX() < getWidth()
                    && event.getY() >= 0f && event.getY() < getHeight();
            if (inside != isPressed())
                setPressed(inside);
            invalidate();
            return true;
        }
        if (action == MotionEvent.ACTION_UP) {
            boolean inside = event.getX() >= 0f && event.getX() < getWidth()
                    && event.getY() >= 0f && event.getY() < getHeight();
            boolean wasPressed = isPressed();
            setPressed(false);
            invalidate();
            if (wasPressed && inside && !post(this::performClick))
                performClick();
            return true;
        }
        if (action == MotionEvent.ACTION_CANCEL) {
            cancelPress();
            return true;
        }
        return isPressed();
    }

    @Override
    public boolean onHoverEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_HOVER_ENTER) {
            hovered = true;
            invalidate();
            return true;
        }
        if (action == MotionEvent.ACTION_HOVER_EXIT) {
            hovered = false;
            invalidate();
            return true;
        }
        return super.onHoverEvent(event);
    }

    @Override
    protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
        super.onFocusChanged(gainFocus, direction, previouslyFocusedRect);
        invalidate();
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (isClickable() && isEnabled() && (keyCode == KeyEvent.KEYCODE_DPAD_CENTER
                || keyCode == KeyEvent.KEYCODE_ENTER || keyCode == KeyEvent.KEYCODE_SPACE)) {
            if (!isPressed())
                setPressed(true);
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (isClickable() && isEnabled() && (keyCode == KeyEvent.KEYCODE_DPAD_CENTER
                || keyCode == KeyEvent.KEYCODE_ENTER || keyCode == KeyEvent.KEYCODE_SPACE)) {
            if (isPressed()) {
                setPressed(false);
                performClick();
            }
            return true;
        }
        return super.onKeyUp(keyCode, event);
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName(android.widget.Button.class.getName());
    }

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        cancelPress();
    }
}
