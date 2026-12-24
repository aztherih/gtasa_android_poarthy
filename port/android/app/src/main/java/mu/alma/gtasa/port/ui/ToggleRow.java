package mu.alma.gtasa.port.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.animation.DecelerateInterpolator;

/** Full-row setting with title, optional description and animated pill switch. */
public final class ToggleRow extends PressView {
    public interface OnCheckedChangeListener {
        void onCheckedChanged(ToggleRow row, boolean checked);
    }

    private final Paint titlePaint = Ui.textPaint(16.5f, Ui.TEXT_PRIMARY, Ui.SANS_SEMIBOLD);
    private final Paint subtitlePaint = Ui.textPaint(13f, Ui.TEXT_MUTED, Ui.SANS_REGULAR);
    private final Paint dividerPaint = Ui.fillPaint(Ui.DIVIDER);
    private final Paint trackPaint = Ui.fillPaint(Ui.SWITCH_OFF);
    private final Paint trackStrokePaint = Ui.strokePaint(1f, Ui.SWITCH_OFF_BORDER);
    private final Paint thumbPaint = Ui.fillPaint(Ui.SWITCH_THUMB_OFF);
    private final String title;
    private final String subtitle;
    private String drawnTitle;
    private String drawnSubtitle;
    private OnCheckedChangeListener listener;
    private boolean checked;
    private float fraction;
    private ValueAnimator animator;

    public ToggleRow(Context context, String title, String subtitle, boolean checked) {
        super(context);
        this.title = title;
        this.subtitle = subtitle;
        this.checked = checked;
        this.fraction = checked ? 1f : 0f;
        setContentDescription(subtitle == null || subtitle.isEmpty() ? title
                : title + ", " + subtitle);
    }

    public void setOnCheckedChangeListener(OnCheckedChangeListener listener) {
        this.listener = listener;
    }

    private void animateTo(boolean value, boolean animate) {
        checked = value;
        float target = value ? 1f : 0f;
        if (!animate || !isAttachedToWindow()) {
            if (animator != null)
                animator.cancel();
            fraction = target;
            invalidate();
        } else {
            if (animator != null)
                animator.cancel();
            animator = ValueAnimator.ofFloat(fraction, target);
            animator.setDuration(160L);
            animator.setInterpolator(new DecelerateInterpolator(1.5f));
            animator.addUpdateListener(animation -> {
                fraction = (Float) animation.getAnimatedValue();
                invalidate();
            });
            animator.start();
        }
        invalidate();
        if (listener != null)
            listener.onCheckedChanged(this, checked);
    }

    @Override
    public boolean performClick() {
        boolean handled = super.performClick();
        if (isEnabled())
            animateTo(!checked, true);
        return true;
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int desiredWidth = Ui.dpi(260f);
        int height = Math.round(Ui.rowHeight());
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
        float padH = Ui.dp(16f);
        float maxWidth = getWidth() - padH * 2f - Ui.dp(46f) - Ui.dp(12f);
        if (maxWidth <= 0f) {
            drawnTitle = title;
            drawnSubtitle = subtitle;
            return;
        }
        drawnTitle = Ui.ellipsize(title, titlePaint, maxWidth, TextUtils.TruncateAt.END);
        drawnSubtitle = subtitle == null ? null
                : Ui.ellipsize(subtitle, subtitlePaint, maxWidth, TextUtils.TruncateAt.END);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        float rowH = h - Ui.dp(1f);
        float padH = Ui.dp(16f);
        float cy = rowH * 0.5f;
        boolean enabled = isEnabled();

        boolean hasSubtitle = drawnSubtitle != null && !drawnSubtitle.isEmpty();
        titlePaint.setColor(enabled ? Ui.TEXT_PRIMARY : Ui.DISABLED_TEXT);
        subtitlePaint.setColor(enabled ? Ui.TEXT_MUTED : Ui.DISABLED_TEXT);
        if (hasSubtitle) {
            float titleH = titlePaint.descent() - titlePaint.ascent();
            float subtitleH = subtitlePaint.descent() - subtitlePaint.ascent();
            float gap = Ui.dp(3f);
            float total = titleH + gap + subtitleH;
            float top = (rowH - total) * 0.5f;
            Ui.drawSpaced(canvas, drawnTitle, padH, top - titlePaint.ascent(), titlePaint, 0f);
            Ui.drawSpaced(canvas, drawnSubtitle, padH,
                    top + titleH + gap - subtitlePaint.ascent(), subtitlePaint, 0f);
        } else {
            Ui.drawSpaced(canvas, drawnTitle, padH, Ui.baselineForCenter(cy, titlePaint),
                    titlePaint, 0f);
        }

        float trackW = Ui.dp(46f);
        float trackH = Ui.dp(26f);
        float trackLeft = w - padH - trackW;
        float trackTop = cy - trackH * 0.5f;
        float trackRadius = trackH * 0.5f;
        float f = enabled ? fraction : 0f;
        if (enabled) {
            trackPaint.setColor(Ui.blend(Ui.SWITCH_OFF, Ui.ACCENT, f));
            canvas.drawRoundRect(trackLeft, trackTop, trackLeft + trackW, trackTop + trackH,
                    trackRadius, trackRadius, trackPaint);
            if (f < 0.999f) {
                trackStrokePaint.setColor(Ui.withAlpha(Ui.SWITCH_OFF_BORDER, 1f - f));
                canvas.drawRoundRect(trackLeft + 0.5f, trackTop + 0.5f,
                        trackLeft + trackW - 0.5f, trackTop + trackH - 0.5f,
                        trackRadius, trackRadius, trackStrokePaint);
            }
            thumbPaint.setColor(Ui.blend(Ui.SWITCH_THUMB_OFF, Ui.SLIDER_THUMB, f));
        } else {
            trackPaint.setColor(Ui.DISABLED_SURFACE);
            canvas.drawRoundRect(trackLeft, trackTop, trackLeft + trackW, trackTop + trackH,
                    trackRadius, trackRadius, trackPaint);
            trackStrokePaint.setColor(Ui.DISABLED_BORDER);
            canvas.drawRoundRect(trackLeft + 0.5f, trackTop + 0.5f,
                    trackLeft + trackW - 0.5f, trackTop + trackH - 0.5f,
                    trackRadius, trackRadius, trackStrokePaint);
            thumbPaint.setColor(Ui.DISABLED_TEXT);
        }
        float thumbRadius = Ui.dp(10f);
        float inset = Ui.dp(3f);
        float leftCx = trackLeft + inset + thumbRadius;
        float rightCx = trackLeft + trackW - inset - thumbRadius;
        float thumbCx = leftCx + (rightCx - leftCx) * f;
        canvas.drawCircle(thumbCx, cy, thumbRadius, thumbPaint);

        canvas.drawRect(0f, h - Ui.dp(1f), w, h, dividerPaint);
        drawState(canvas, 0f, 6f);
    }

    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClassName("android.widget.Switch");
        info.setCheckable(true);
        info.setChecked(checked);
    }

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        if (animator != null) {
            animator.cancel();
            animator = null;
        }
    }
}
