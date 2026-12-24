package mu.alma.gtasa.port.ui;

import android.graphics.Canvas;
import android.graphics.CornerPathEffect;
import android.graphics.Paint;
import android.graphics.Path;

/** Outline glyphs drawn from 24-unit paths so icons match the concept art across devices. */
public final class Icons {
    public enum Icon {
        FOLDER, SEARCH, REFRESH, DOWNLOAD, UPLOAD, PLUS, CHECK, CROSS, WARNING, CHEVRON, CHAT,
        FILE_TEXT, PLAY
    }

    private static final Path[] PATHS = new Path[Icon.values().length];
    private static final boolean[] FILLED = new boolean[Icon.values().length];
    private static final Paint PAINT = new Paint(Paint.ANTI_ALIAS_FLAG);
    private static final CornerPathEffect PLAY_CORNER = new CornerPathEffect(1.2f);

    static {
        PAINT.setStrokeCap(Paint.Cap.ROUND);
        PAINT.setStrokeJoin(Paint.Join.ROUND);
        build();
    }

    private Icons() {
    }

    public static void draw(Canvas canvas, Icon icon, float cx, float cy, float size, int color,
                            float strokeDp) {
        Path path = PATHS[icon.ordinal()];
        boolean filled = FILLED[icon.ordinal()];
        PAINT.setStyle(filled ? Paint.Style.FILL : Paint.Style.STROKE);
        PAINT.setColor(color);
        PAINT.setPathEffect(filled ? PLAY_CORNER : null);
        float scale = size / 24f;
        if (!filled)
            PAINT.setStrokeWidth(Ui.dp(strokeDp) / scale);
        canvas.save();
        canvas.translate(cx - size * 0.5f, cy - size * 0.5f);
        canvas.scale(scale, scale);
        canvas.drawPath(path, PAINT);
        canvas.restore();
    }

    private static void set(Icon icon, Path path) {
        PATHS[icon.ordinal()] = path;
    }

    private static Path path() {
        return new Path();
    }

    private static void line(Path p, float x1, float y1, float x2, float y2) {
        p.moveTo(x1, y1);
        p.lineTo(x2, y2);
    }

    private static void arc(Path p, float cx, float cy, float r, float start, float sweep) {
        p.arcTo(cx - r, cy - r, cx + r, cy + r, start, sweep, true);
    }

    private static void build() {
        Path p = path();
        p.moveTo(3f, 9f);
        p.lineTo(3f, 7f);
        p.quadTo(3f, 5.5f, 4.5f, 5.5f);
        p.lineTo(9.2f, 5.5f);
        p.lineTo(11.2f, 8f);
        p.lineTo(19.5f, 8f);
        p.quadTo(21f, 8f, 21f, 9.5f);
        p.lineTo(21f, 18.5f);
        p.quadTo(21f, 20f, 19.5f, 20f);
        p.lineTo(4.5f, 20f);
        p.quadTo(3f, 20f, 3f, 18.5f);
        p.close();
        set(Icon.FOLDER, p);

        p = path();
        p.addCircle(10.8f, 10.8f, 6.4f, Path.Direction.CW);
        line(p, 15.6f, 15.6f, 20.5f, 20.5f);
        set(Icon.SEARCH, p);

        p = path();
        arc(p, 12f, 12f, 8.8f, 0f, 315f);
        line(p, 18.3f, 5.8f, 21f, 8.4f);
        p.moveTo(21f, 3.5f);
        p.lineTo(21f, 8.4f);
        p.lineTo(16.1f, 8.4f);
        set(Icon.REFRESH, p);

        p = path();
        line(p, 12f, 3.5f, 12f, 15f);
        p.moveTo(7.5f, 10.5f);
        p.lineTo(12f, 15f);
        p.lineTo(16.5f, 10.5f);
        line(p, 4.5f, 20f, 19.5f, 20f);
        set(Icon.DOWNLOAD, p);

        p = path();
        line(p, 12f, 15f, 12f, 3.5f);
        p.moveTo(7.5f, 8f);
        p.lineTo(12f, 3.5f);
        p.lineTo(16.5f, 8f);
        line(p, 4.5f, 20f, 19.5f, 20f);
        set(Icon.UPLOAD, p);

        p = path();
        line(p, 12f, 5f, 12f, 19f);
        line(p, 5f, 12f, 19f, 12f);
        set(Icon.PLUS, p);

        p = path();
        p.moveTo(4.5f, 12.5f);
        p.lineTo(9.5f, 17.5f);
        p.lineTo(19.5f, 7f);
        set(Icon.CHECK, p);

        p = path();
        line(p, 6f, 6f, 18f, 18f);
        line(p, 18f, 6f, 6f, 18f);
        set(Icon.CROSS, p);

        p = path();
        p.moveTo(12f, 3.8f);
        p.lineTo(21.2f, 19.8f);
        p.lineTo(2.8f, 19.8f);
        p.close();
        line(p, 12f, 9.6f, 12f, 14.2f);
        line(p, 12f, 16.9f, 12f, 17.1f);
        set(Icon.WARNING, p);

        p = path();
        p.moveTo(9f, 6f);
        p.lineTo(15f, 12f);
        p.lineTo(9f, 18f);
        set(Icon.CHEVRON, p);

        p = path();
        p.addRoundRect(3f, 4f, 21f, 16.5f, 4f, 4f, Path.Direction.CW);
        p.moveTo(8.5f, 16.5f);
        p.lineTo(6.5f, 20.5f);
        p.lineTo(12f, 16.5f);
        line(p, 8.5f, 9f, 15.5f, 9f);
        line(p, 8.5f, 12f, 13f, 12f);
        set(Icon.CHAT, p);

        p = path();
        p.moveTo(14f, 3f);
        p.lineTo(6.5f, 3f);
        p.quadTo(5f, 3f, 5f, 4.5f);
        p.lineTo(5f, 19.5f);
        p.quadTo(5f, 21f, 6.5f, 21f);
        p.lineTo(17.5f, 21f);
        p.quadTo(19f, 21f, 19f, 19.5f);
        p.lineTo(19f, 8f);
        p.close();
        p.moveTo(14f, 3f);
        p.lineTo(14f, 8f);
        p.lineTo(19f, 8f);
        line(p, 8.5f, 12.5f, 15.5f, 12.5f);
        line(p, 8.5f, 16f, 13.5f, 16f);
        set(Icon.FILE_TEXT, p);

        p = path();
        p.moveTo(5f, 3.2f);
        p.lineTo(21.2f, 12f);
        p.lineTo(5f, 20.8f);
        p.close();
        set(Icon.PLAY, p);
        FILLED[Icon.PLAY.ordinal()] = true;
    }
}
