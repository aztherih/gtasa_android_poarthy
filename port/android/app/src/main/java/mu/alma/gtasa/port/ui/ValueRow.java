package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;

/** Setting row that opens a picker; shows the current value before a chevron. */
public final class ValueRow extends PressView {
    private final Paint titlePaint = Ui.textPaint(16.5f, Ui.TEXT_PRIMARY, Ui.SANS_SEMIBOLD);
    private final Paint subtitlePaint = Ui.textPaint(13f, Ui.TEXT_MUTED, Ui.SANS_REGULAR);
    private final Paint valuePaint = Ui.textPaint(12.5f, Ui.TEXT_SECONDARY, Ui.MONO_MEDIUM);
    private final Paint dividerPaint = Ui.fillPaint(Ui.DIVIDER);
    private final String title;
    private final String subtitle;
    private String value;
    private String drawnTitle;
    private String drawnSubtitle;
    private String drawnValue;

    public ValueRow(Context context, String title, String subtitle, String value) {
        super(context);
        this.title = title;
        this.subtitle = subtitle;
        this.value = value == null ? "" : value;
        updateDescription();
    }

    public void setValue(String value) {
        this.value = value == null ? "" : value;
        updateDescription();
        recompute();
        invalidate();
    }

    private void updateDescription() {
        setContentDescription(title + (subtitle == null || subtitle.isEmpty() ? "" : ", " + subtitle)
                + ", " + value);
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
        float chevronSize = Ui.dp(14f);
        float available = getWidth() - padH * 2f - chevronSize - Ui.dp(10f);
        if (available <= 0f) {
            drawnTitle = title;
            drawnSubtitle = subtitle;
            drawnValue = value;
            return;
        }
        float maxValue = available * 0.55f;
        drawnValue = Ui.ellipsize(value, valuePaint, maxValue, TextUtils.TruncateAt.END);
        float valueWidth = valuePaint.measureText(drawnValue);
        float textMax = available - valueWidth - Ui.dp(12f);
        if (textMax <= 0f) {
            drawnTitle = title;
            drawnSubtitle = subtitle;
            return;
        }
        drawnTitle = Ui.ellipsize(title, titlePaint, textMax, TextUtils.TruncateAt.END);
        drawnSubtitle = subtitle == null ? null
                : Ui.ellipsize(subtitle, subtitlePaint, textMax, TextUtils.TruncateAt.END);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth();
        float h = getHeight();
        float rowH = h - Ui.dp(1f);
        float padH = Ui.dp(16f);
        float cy = rowH * 0.5f;
        boolean hasSubtitle = drawnSubtitle != null && !drawnSubtitle.isEmpty();
        titlePaint.setColor(isEnabled() ? Ui.TEXT_PRIMARY : Ui.DISABLED_TEXT);
        subtitlePaint.setColor(isEnabled() ? Ui.TEXT_MUTED : Ui.DISABLED_TEXT);
        valuePaint.setColor(isEnabled() ? Ui.TEXT_SECONDARY : Ui.DISABLED_TEXT);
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

        float chevronSize = Ui.dp(14f);
        float valueRight = w - padH - chevronSize - Ui.dp(10f);
        float valueBaseline = Ui.baselineForCenter(cy, valuePaint);
        float valueWidth = valuePaint.measureText(drawnValue);
        Ui.drawSpaced(canvas, drawnValue, valueRight - valueWidth, valueBaseline, valuePaint, 0f);
        float chevronCx = w - padH - chevronSize * 0.5f;
        Icons.draw(canvas, Icons.Icon.CHEVRON, chevronCx, cy, chevronSize, Ui.ICON_CHEVRON, 1.7f);

        canvas.drawRect(0f, h - Ui.dp(1f), w, h, dividerPaint);
        drawState(canvas, 0f, 6f);
    }
}
