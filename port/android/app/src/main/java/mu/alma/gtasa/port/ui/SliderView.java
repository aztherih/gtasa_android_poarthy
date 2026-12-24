package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.Bundle;
import android.text.TextUtils;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;

/** Setting row with a custom 4dp track and 16dp thumb. */
public final class SliderView extends View {
    public interface OnValueChangedListener {
        void onValueChanged(SliderView view, int value);
    }

    private final Paint titlePaint = Ui.textPaint(16.5f, Ui.TEXT_PRIMARY, Ui.SANS_SEMIBOLD);
    private final Paint subtitlePaint = Ui.textPaint(13f, Ui.TEXT_MUTED, Ui.SANS_REGULAR);
    private final Paint valuePaint = Ui.textPaint(13f, Ui.ACCENT_HEADER, Ui.MONO_MEDIUM);
    private final Paint trackPaint = Ui.fillPaint(Ui.SLIDER_TRACK);
    private final Paint activePaint = Ui.fillPaint(Ui.ACCENT);
    private final Paint thumbPaint = Ui.fillPaint(Ui.SLIDER_THUMB);
    private final Paint dividerPaint = Ui.fillPaint(Ui.DIVIDER);
    private final Paint focusPaint = Ui.strokePaint(2f, Ui.ACCENT);
    private final Paint focusWashPaint = Ui.fillPaint(Ui.STATE_FOCUS_WASH);
    private final RectF rect = new RectF();
    private final String title;
    private final String subtitle;
    private final boolean hasSubtitle;
    private final int min;
    private final int max;
    private final int step;
    private final String suffix;
    private String drawnTitle;
    private String drawnSubtitle;
    private String valueText;
    private OnValueChangedListener listener;
    private int value;
    private boolean dragging;

    public SliderView(Context context, String title, String subtitle, int min, int max, int value,
                      int step, String suffix) {
        super(context);
        Ui.init(context);
        this.title = title;
        this.subtitle = subtitle;
        this.hasSubtitle = subtitle != null && !subtitle.isEmpty();
        this.min = min;
        this.max = max;
        this.step = Math.max(1, step);
        this.suffix = suffix == null ? "" : suffix;
        this.value = clamp(min + Math.round((value - min) / (float) this.step) * this.step);
        setFocusable(true);
        setFocusableInTouchMode(false);
        setSoundEffectsEnabled(false);
        setContentDescription(title);
        recompute();
    }

    public void setOnValueChangedListener(OnValueChangedListener listener) {
        this.listener = listener;
    }

    private int clamp(int v) {
        if (v < min)
            return min;
        if (v > max)
            return max;
        return v;
    }

    private void setValueInternal(int newValue, boolean notify) {
        int clamped = clamp(min + Math.round((newValue - min) / (float) step) * step);
        if (clamped == value)
            return;
        value = clamped;
        recompute();
        invalidate();
        if (notify && listener != null)
            listener.onValueChanged(this, value);
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        float titleH = titlePaint.descent() - titlePaint.ascent();
        float height = Ui.dp(12f) + titleH;
        if (hasSubtitle)
            height += Ui.dp(2f) + (subtitlePaint.descent() - subtitlePaint.ascent());
        height += Ui.dp(8f) + Ui.dp(26f) + Ui.dp(10f) + Ui.dp(1f);
        int desiredWidth = Ui.dpi(240f);
        setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                resolveSize(Math.round(height), heightMeasureSpec));
        recompute();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        recompute();
    }

    private void recompute() {
        valueText = value + suffix;
        float padH = Ui.dp(16f);
        float available = getWidth() - padH * 2f;
        if (available <= 0f) {
            drawnTitle = title;
            drawnSubtitle = subtitle;
            return;
        }
        float valueWidth = valuePaint.measureText(valueText);
        float titleMax = available - valueWidth - Ui.dp(12f);
        if (titleMax <= 0f) {
            drawnTitle = title;
            drawnSubtitle = subtitle;
            return;
        }
        drawnTitle = Ui.ellipsize(title, titlePaint, titleMax, TextUtils.TruncateAt.END);
        drawnSubtitle = hasSubtitle
                ? Ui.ellipsize(subtitle, subtitlePaint, available, TextUtils.TruncateAt.END)
                : null;
    }

    private float sliderZoneTop() {
        float titleH = titlePaint.descent() - titlePaint.ascent();
        float top = Ui.dp(12f) + titleH;
        if (hasSubtitle)
            top += Ui.dp(2f) + (subtitlePaint.descent() - subtitlePaint.ascent());
        return top + Ui.dp(8f);
    }

    private float thumbRadius() {
        return Ui.dp(8f);
    }

    private float trackStart() {
        return Ui.dp(16f) + thumbRadius();
    }

    private float trackEnd() {
        return getWidth() - Ui.dp(16f) - thumbRadius();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        boolean enabled = isEnabled();
        if (isFocused()) {
            rect.set(0f, 0f, w, h - Ui.dp(1f));
            canvas.drawRoundRect(rect, Ui.dp(6f), Ui.dp(6f), focusWashPaint);
        }
        float padH = Ui.dp(16f);
        float titleTop = Ui.dp(12f);
        float titleH = titlePaint.descent() - titlePaint.ascent();
        float titleCenterY = titleTop + titleH * 0.5f;
        titlePaint.setColor(enabled ? Ui.TEXT_PRIMARY : Ui.DISABLED_TEXT);
        subtitlePaint.setColor(enabled ? Ui.TEXT_MUTED : Ui.DISABLED_TEXT);
        valuePaint.setColor(enabled ? Ui.ACCENT_HEADER : Ui.DISABLED_TEXT);
        Ui.drawSpaced(canvas, drawnTitle, padH, Ui.baselineForCenter(titleCenterY, titlePaint),
                titlePaint, 0f);
        Ui.drawRight(canvas, valueText, w - padH, titleCenterY, valuePaint, 0f);

        float nextTop = titleTop + titleH;
        if (hasSubtitle) {
            float subtitleTop = nextTop + Ui.dp(2f);
            float subtitleH = subtitlePaint.descent() - subtitlePaint.ascent();
            Ui.drawSpaced(canvas, drawnSubtitle, padH,
                    Ui.baselineForCenter(subtitleTop + subtitleH * 0.5f, subtitlePaint),
                    subtitlePaint, 0f);
            nextTop = subtitleTop + subtitleH;
        }
        float zoneTop = nextTop + Ui.dp(8f);
        float zoneHeight = Ui.dp(26f);
        float cy = zoneTop + zoneHeight * 0.5f;
        float xStart = trackStart();
        float xEnd = trackEnd();
        float fraction = max == min ? 0f : (value - min) / (float) (max - min);
        float thumbCx = xStart + (xEnd - xStart) * fraction;
        float trackH = Ui.dp(4f);
        float trackRadius = trackH * 0.5f;

        if (!enabled) {
            trackPaint.setColor(Ui.DISABLED_SURFACE);
            activePaint.setColor(Ui.DISABLED_TEXT);
            thumbPaint.setColor(Ui.DISABLED_BORDER);
        } else {
            trackPaint.setColor(Ui.SLIDER_TRACK);
            activePaint.setColor(Ui.ACCENT);
            thumbPaint.setColor(Ui.SLIDER_THUMB);
        }
        rect.set(xStart, cy - trackH * 0.5f, xEnd, cy + trackH * 0.5f);
        canvas.drawRoundRect(rect, trackRadius, trackRadius, trackPaint);
        if (thumbCx > xStart) {
            rect.set(xStart, cy - trackH * 0.5f, thumbCx, cy + trackH * 0.5f);
            canvas.drawRoundRect(rect, trackRadius, trackRadius, activePaint);
        }
        float radius = thumbRadius();
        canvas.drawCircle(thumbCx, cy, radius, thumbPaint);
        if (isFocused()) {
            float inset = Ui.dp(1.5f);
            rect.set(inset, inset, w - inset, h - Ui.dp(1f) - inset);
            float r = Math.max(0f, Ui.dp(6f) - inset);
            canvas.drawRoundRect(rect, r, r, focusPaint);
        }
        canvas.drawRect(0f, h - Ui.dp(1f), w, h, dividerPaint);
    }

    private boolean inSliderHit(float y) {
        float top = sliderZoneTop() - Ui.dp(10f);
        return y >= top && y <= getHeight();
    }

    private void updateFromTouch(float x) {
        float xStart = trackStart();
        float xEnd = trackEnd();
        if (xEnd <= xStart)
            return;
        float fraction = (x - xStart) / (xEnd - xStart);
        fraction = Math.max(0f, Math.min(1f, fraction));
        int newValue = min + Math.round(fraction * (max - min));
        setValueInternal(newValue, true);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (!isEnabled())
            return false;
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (!inSliderHit(event.getY()))
                    return false;
                dragging = true;
                if (getParent() != null)
                    getParent().requestDisallowInterceptTouchEvent(true);
                updateFromTouch(event.getX());
                return true;
            case MotionEvent.ACTION_MOVE:
                if (!dragging)
                    return false;
                updateFromTouch(event.getX());
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (dragging) {
                    dragging = false;
                    if (getParent() != null)
                        getParent().requestDisallowInterceptTouchEvent(false);
                    if (event.getActionMasked() == MotionEvent.ACTION_UP)
                        performClick();
                    return true;
                }
                return false;
            default:
                return dragging;
        }
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (isEnabled()) {
            if (keyCode == KeyEvent.KEYCODE_DPAD_LEFT || keyCode == KeyEvent.KEYCODE_DPAD_RIGHT) {
                int delta = keyCode == KeyEvent.KEYCODE_DPAD_RIGHT ? step : -step;
                setValueInternal(value + delta, true);
                return true;
            }
            if (keyCode == KeyEvent.KEYCODE_MOVE_HOME || keyCode == KeyEvent.KEYCODE_MOVE_END) {
                setValueInternal(keyCode == KeyEvent.KEYCODE_MOVE_HOME ? min : max, true);
                return true;
            }
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
        super.onFocusChanged(gainFocus, direction, previouslyFocusedRect);
        invalidate();
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName("android.widget.SeekBar");
        info.setRangeInfo(AccessibilityNodeInfo.RangeInfo.obtain(
                AccessibilityNodeInfo.RangeInfo.RANGE_TYPE_INT, min, max, value));
        info.setContentDescription(title + (hasSubtitle ? ", " + subtitle : "") + ", " + valueText);
    }

    @Override
    public boolean performAccessibilityAction(int action, Bundle arguments) {
        if (super.performAccessibilityAction(action, arguments))
            return true;
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD) {
            setValueInternal(value + step, true);
            return true;
        }
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD) {
            setValueInternal(value - step, true);
            return true;
        }
        if (action == AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_PROGRESS.getId()
                && arguments != null) {
            float progress = arguments.getFloat(
                    AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE, value);
            setValueInternal(Math.round(progress), true);
            return true;
        }
        return false;
    }
}
