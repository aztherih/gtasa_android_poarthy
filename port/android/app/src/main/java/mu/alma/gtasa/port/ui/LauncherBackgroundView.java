package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.View;

import mu.alma.gtasa.port.R;

/** Full-bleed skyline artwork with the two legibility scrims from the design. */
public final class LauncherBackgroundView extends View {
    private final Paint bitmapPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Paint scrimPaint = new Paint();
    private final RectF dest = new RectF();
    private final Bitmap bitmap;
    private Shader verticalScrim;
    private Shader horizontalScrim;

    public LauncherBackgroundView(Context context) {
        super(context);
        setWillNotDraw(false);
        setLayerType(LAYER_TYPE_HARDWARE, null);
        Bitmap decoded = null;
        try {
            decoded = BitmapFactory.decodeResource(context.getResources(), R.drawable.launcher_background);
        } catch (OutOfMemoryError ignored) {
            // the base color still renders
        }
        bitmap = decoded;
        scrimPaint.setStyle(Paint.Style.FILL);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        if (w <= 0 || h <= 0)
            return;
        if (bitmap != null && bitmap.getWidth() > 0 && bitmap.getHeight() > 0) {
            float scale = Math.max((float) w / bitmap.getWidth(), (float) h / bitmap.getHeight());
            float dw = bitmap.getWidth() * scale;
            float dh = bitmap.getHeight() * scale;
            float left = (w - dw) * 0.5f;
            float top = h - dh;
            dest.set(left, top, left + dw, top + dh);
        }
        verticalScrim = new LinearGradient(0f, 0f, 0f, h, new int[]{
                0xD60A0705, 0xD60A0705, 0x730C0806, 0x800A0705, 0xC7060403
        }, new float[]{0f, 0.26f, 0.45f, 0.75f, 1f}, Shader.TileMode.CLAMP);
        horizontalScrim = new LinearGradient(0f, 0f, w, 0f, new int[]{
                0x850C0806, 0x850C0806, 0x330C0806, 0x1F0C0806
        }, new float[]{0f, 0.55f, 0.72f, 1f}, Shader.TileMode.CLAMP);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        canvas.drawColor(Ui.BG_BASE);
        if (bitmap != null && !bitmap.isRecycled())
            canvas.drawBitmap(bitmap, null, dest, bitmapPaint);
        int w = getWidth();
        int h = getHeight();
        if (w <= 0 || h <= 0)
            return;
        if (verticalScrim != null) {
            scrimPaint.setShader(verticalScrim);
            canvas.drawRect(0f, 0f, w, h, scrimPaint);
        }
        if (horizontalScrim != null) {
            scrimPaint.setShader(horizontalScrim);
            canvas.drawRect(0f, 0f, w, h, scrimPaint);
        }
    }
}
