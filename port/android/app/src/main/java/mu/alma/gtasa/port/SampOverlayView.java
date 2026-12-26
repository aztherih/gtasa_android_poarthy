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
            String[] p = raw.split(SEP, 16);
            if (p.length < 16)
                continue;
            try {
                float posX = Float.parseFloat(p[2]);
                float posY = Float.parseFloat(p[3]);
                float letterX = Float.parseFloat(p[4]);
                float letterY = Float.parseFloat(p[5]);
                long colour = Long.parseLong(p[6]);
                int flags = Integer.parseInt(p[8]);
                long boxColour = Long.parseLong(p[9]);
                long bgColour = Long.parseLong(p[10]);
                int shadow = Integer.parseInt(p[11]);
                int outline = Integer.parseInt(p[12]);
                float textSizeX = Float.parseFloat(p[13]);
                float textSizeY = Float.parseFloat(p[14]);
                String text = p[15];
                if (text.isEmpty())
                    continue;
                // SA-MP positions and letter sizes use the 640x448 grid.
                float x = (posX / 640f) * width;
                float y = (posY / 448f) * height;
                if ((flags & 1) != 0) {
                    float bw = Math.max(1f, (textSizeX / 640f) * width);
                    float bh = Math.max(1f, (textSizeY / 448f) * height);
                    rectPaint.setColor(abgrToArgb(boxColour));
                    canvas.drawRect(x, y, x + bw, y + bh, rectPaint);
                    rectPaint.setColor(abgrToArgb(bgColour));
                    canvas.drawRect(x, y, x + bw, y + bh, rectPaint);
                }
                // Mobile SA-MP scale: glyph cell is 40 px tall, scaled by
                // (height/448) * letterY * 0.5. Width per glyph uses letterX.
                float glyphH = 20f * (height / 448f) * letterY;
                float glyphW = 32f * (width / 640f) * letterX;
                if (glyphH < 4f)
                    glyphH = 4f;
                if (glyphW < 1f)
                    glyphW = 1f;
                float size = glyphH / 0.72f;
                if (size > height * 1.5f)
                    size = height * 1.5f;
                int argb = abgrToArgb(colour);
                if ((argb & 0xFF000000) == 0)
                    argb |= 0xFF000000;
                textPaint.setColor(argb);
                textPaint.setTextSize(size);
                textPaint.setLetterSpacing(0f);
                float baseScaleX = textPaint.getTextScaleX();
                float adv = textPaint.measureText("A");
                float scaleX = adv > 0.01f ? glyphW / adv : baseScaleX;
                if (scaleX < 0.05f)
                    scaleX = 0.05f;
                if (scaleX > 8f)
                    scaleX = 8f;
                textPaint.setTextScaleX(scaleX);
                shadowPaint.setColor(Color.BLACK);
                shadowPaint.setTextSize(size);
                shadowPaint.setTextScaleX(scaleX);
                float baseY = y + glyphH;
                String[] lines = text.split("\n", -1);
                for (int li = 0; li < lines.length; li++) {
                    float ly = baseY + li * glyphH * 1.25f;
                    if (shadow != 0 || outline != 0) {
                        float d = outline != 0 ? Math.max(1f, 1.0f * density) : shadowDx;
                        if (shadow == 2 || outline == 2)
                            d *= 2f;
                        canvas.drawText(lines[li], x + d, ly + d, shadowPaint);
                        if (outline != 0) {
                            canvas.drawText(lines[li], x - d, ly, shadowPaint);
                            canvas.drawText(lines[li], x + d, ly, shadowPaint);
                            canvas.drawText(lines[li], x, ly - d, shadowPaint);
                            canvas.drawText(lines[li], x, ly + d, shadowPaint);
                        }
                    }
                    canvas.drawText(lines[li], x, ly, textPaint);
                }
                textPaint.setTextScaleX(baseScaleX);
            } catch (NumberFormatException ignored) {
            }
        }

        // Textdraws scale their paint horizontally; reset both paints so the
        // label shadow matches the fill (was drawn at the last textdraw scale).
        textPaint.setTextScaleX(1f);
        textPaint.setLetterSpacing(0f);
        shadowPaint.setTextScaleX(1f);
        shadowPaint.setLetterSpacing(0f);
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
                // Native sends projected positions as 0..1 view fractions.
                float x = Float.parseFloat(p[0]) * width;
                float y = Float.parseFloat(p[1]) * height;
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
