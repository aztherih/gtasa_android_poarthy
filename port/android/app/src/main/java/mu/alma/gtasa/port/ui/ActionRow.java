package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;

/** Full-width action row with leading icon, title/subtitle and trailing chevron. */
public final class ActionRow extends PressView {
    private final Paint titlePaint = Ui.textPaint(16.5f, Ui.TEXT_PRIMARY, Ui.SANS_SEMIBOLD);
    private final Paint subtitlePaint = Ui.textPaint(13f, Ui.TEXT_MUTED, Ui.SANS_REGULAR);
    private final Paint dividerPaint = Ui.fillPaint(Ui.DIVIDER);
    private final Icons.Icon icon;
    private final String title;
    private final String subtitle;
    private String drawnTitle;
    private String drawnSubtitle;

    public ActionRow(Context context, Icons.Icon icon, String title, String subtitle) {
        super(context);
        this.icon = icon;
        this.title = title;
        this.subtitle = subtitle;
        setContentDescription(subtitle == null || subtitle.isEmpty() ? title
                : title + ", " + subtitle);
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
        float padH = Ui.dp(18f);
        float iconSize = Ui.dp(22f);
        float chevronSize = Ui.dp(14f);
        float maxWidth = getWidth() - padH * 2f - iconSize - Ui.dp(18f) - chevronSize - Ui.dp(12f);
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
        float padH = Ui.dp(18f);
        float iconSize = Ui.dp(22f);
        float chevronSize = Ui.dp(14f);
        float cy = rowH * 0.5f;

        Icons.draw(canvas, icon, padH + iconSize * 0.5f, cy, iconSize, Ui.ICON_PRIMARY, 1.7f);

        float textX = padH + iconSize + Ui.dp(18f);
        boolean hasSubtitle = drawnSubtitle != null && !drawnSubtitle.isEmpty();
        if (hasSubtitle) {
            float titleH = titlePaint.descent() - titlePaint.ascent();
            float subtitleH = subtitlePaint.descent() - subtitlePaint.ascent();
            float gap = Ui.dp(3f);
            float total = titleH + gap + subtitleH;
            float top = (rowH - total) * 0.5f;
            float titleBaseline = top - titlePaint.ascent();
            float subtitleBaseline = top + titleH + gap - subtitlePaint.ascent();
            Ui.drawSpaced(canvas, drawnTitle, textX, titleBaseline, titlePaint, 0f);
            Ui.drawSpaced(canvas, drawnSubtitle, textX, subtitleBaseline, subtitlePaint, 0f);
        } else {
            float titleBaseline = Ui.baselineForCenter(cy, titlePaint);
            Ui.drawSpaced(canvas, drawnTitle, textX, titleBaseline, titlePaint, 0f);
        }

        float chevronCx = w - padH - chevronSize * 0.5f;
        Icons.draw(canvas, Icons.Icon.CHEVRON, chevronCx, cy, chevronSize, Ui.ICON_CHEVRON, 1.7f);

        canvas.drawRect(0f, h - Ui.dp(1f), w, h, dividerPaint);
        drawState(canvas, 0f, 6f);
    }
}
