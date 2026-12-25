package mu.alma.gtasa.port;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.view.View;

/** Draws SA-MP textdraws and projected 3D text labels over the game view. */
public class SampOverlayView extends View {
    private static final String SEP = "\u001f";
    private volatile String[] textDraws = new String[0];
    private volatile String[] labels = new String[0];
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint shadowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint rectPaint = new Paint();
    private final float density;

    public SampOverlayView(Context context) {
        super(context);
        density = context.getResources().getDisplayMetrics().density;
        setWillNotDraw(false);
        setClickable(false);
        setFocusable(false);
        textPaint.setTypeface(Typeface.DEFAULT_BOLD);
        shadowPaint.setColor(Color.BLACK);
        shadowPaint.setTypeface(Typeface.DEFAULT_BOLD);
    }

    public void setData(String[] newLabels, String[] newTextDraws) {
        labels = newLabels != null ? newLabels : new String[0];
        textDraws = newTextDraws != null ? newTextDraws : new String[0];
        invalidate();
    }

    private static int abgrToArgb(long c) {
        int a = (int) ((c >> 24) & 0xFF);
        int b = (int) ((c >> 16) & 0xFF);
        int g = (int) ((c >> 8) & 0xFF);
        int r = (int) (c & 0xFF);
        return (a << 24) | (r << 16) | (g << 8) | b;
    }

    private static int rgbaToArgb(long c) {
        int r = (int) ((c >> 24) & 0xFF);
        int g = (int) ((c >> 16) & 0xFF);
        int b = (int) ((c >> 8) & 0xFF);
        int a = (int) (c & 0xFF);
        return (a << 24) | (r << 16) | (g << 8) | b;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int width = getWidth();
        int height = getHeight();
        if (width <= 0 || height <= 0)
            return;

        float shadowDx = Math.max(1f, 1.2f * density);
        float shadowDy = Math.max(1f, 1.2f * density);

        for (String raw : textDraws) {
            if (raw == null || raw.isEmpty())
                continue;
            String[] p = raw.split(SEP, 9);
            if (p.length < 9)
                continue;
            try {
                float posX = Float.parseFloat(p[2]);
                float posY = Float.parseFloat(p[3]);
                float letterX = Float.parseFloat(p[4]);
                float letterY = Float.parseFloat(p[5]);
                long colour = Long.parseLong(p[6]);
                String text = p[8];
                if (text.isEmpty())
                    continue;
                float x = (posX <= 1.5f && posY <= 1.5f) ? posX * width : (posX / 640f) * width;
                float y = (posX <= 1.5f && posY <= 1.5f) ? posY * height : (posY / 448f) * height;
                float size = Math.max(10f * density, letterY * Math.min(width, height) * 0.75f);
                if (size > 96f * density)
                    size = 96f * density;
                if (letterX > 0.001f)
                    size = Math.max(10f * density, letterY * width * 0.6f);
                int argb = abgrToArgb(colour);
                if ((argb & 0xFF000000) == 0)
                    argb |= 0xFF000000;
                textPaint.setColor(argb);
                textPaint.setTextSize(size);
                shadowPaint.setTextSize(size);
                canvas.drawText(text, x + shadowDx, y + size + shadowDy, shadowPaint);
                canvas.drawText(text, x, y + size, textPaint);
            } catch (NumberFormatException ignored) {
            }
        }

        float labelSize = Math.max(11f * density, 13f * density);
        textPaint.setTextSize(labelSize);
        textPaint.setTypeface(Typeface.DEFAULT_BOLD);
        shadowPaint.setTextSize(labelSize);
        float outline = Math.max(1.5f, 1.4f * density);
        float barW = labelSize * 2.4f;
        float barH = labelSize * 0.32f;
        float barGap = labelSize * 0.45f;
        for (String raw : labels) {
            if (raw == null || raw.isEmpty())
                continue;
            String[] p = raw.split(SEP, 6);
            if (p.length < 6)
                continue;
            try {
                float x = Float.parseFloat(p[0]);
                float y = Float.parseFloat(p[1]);
                long colour = Long.parseLong(p[2]);
                float health = Float.parseFloat(p[3]);
                float armour = Float.parseFloat(p[4]);
                String text = p[5];
                if (text.isEmpty())
                    continue;
                int argb = rgbaToArgb(colour);
                if ((argb & 0xFF000000) == 0)
                    argb |= 0xFF000000;
                textPaint.setColor(argb);
                float half = textPaint.measureText(text) * 0.5f;
                float base = y + labelSize * 0.35f;
                canvas.drawText(text, x - half + shadowDx, base + shadowDy, shadowPaint);
                canvas.drawText(text, x - half, base, textPaint);
                if (health < 0f)
                    continue;
                float top = base + labelSize * 0.35f;
                if (armour > 0f) {
                    drawBar(canvas, x, top, barW, barH, outline, armour, 0xFF282828, 0xFFC8C8C8);
                    top += barGap;
                }
                drawBar(canvas, x, top, barW, barH, outline, health, 0xFF4B0B14, 0xFFB92228);
            } catch (NumberFormatException ignored) {
            }
        }
    }

    private void drawBar(Canvas canvas, float cx, float top, float width, float height, float outline,
                         float value, int bgColor, int fillColor) {
        float left = cx - width * 0.5f;
        rectPaint.setColor(Color.BLACK);
        canvas.drawRect(left - outline, top - outline, left + width + outline, top + height + outline, rectPaint);
        rectPaint.setColor(bgColor);
        canvas.drawRect(left, top, left + width, top + height, rectPaint);
        if (value > 100f)
            value = 100f;
        if (value > 0f) {
            rectPaint.setColor(fillColor);
            canvas.drawRect(left, top, left + width * (value / 100f), top + height, rectPaint);
        }
    }
}
