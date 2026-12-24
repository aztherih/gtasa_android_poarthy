package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.view.View;
import android.view.ViewParent;
import android.widget.FrameLayout;

/** Root layout that skips drawing the backdrop underneath an opaque dialog panel. */
public final class BackdropFrameLayout extends FrameLayout {
    private View backdrop;
    private View exclusion;
    private final Rect hole = new Rect();

    public BackdropFrameLayout(Context context) {
        super(context);
    }

    public void setBackdrop(View backdrop) {
        this.backdrop = backdrop;
    }

    public void setExclusion(View exclusion) {
        this.exclusion = exclusion;
        invalidate();
    }

    private boolean isDescendant(View view) {
        ViewParent parent = view.getParent();
        while (parent != null) {
            if (parent == this)
                return true;
            if (!(parent instanceof View))
                return false;
            parent = parent.getParent();
        }
        return false;
    }

    private boolean drawStrip(Canvas canvas, View child, long drawingTime,
                              int left, int top, int right, int bottom) {
        if (right <= left || bottom <= top)
            return false;
        canvas.save();
        canvas.clipRect(left, top, right, bottom);
        boolean drew = super.drawChild(canvas, child, drawingTime);
        canvas.restore();
        return drew;
    }

    @Override
    protected boolean drawChild(Canvas canvas, View child, long drawingTime) {
        if (child != backdrop || exclusion == null || !exclusion.isAttachedToWindow()
                || !isDescendant(exclusion))
            return super.drawChild(canvas, child, drawingTime);

        hole.set(0, 0, exclusion.getWidth(), exclusion.getHeight());
        offsetDescendantRectToMyCoords(exclusion, hole);
        int inset = Ui.dpi(14f);
        hole.inset(inset, inset);
        int w = getWidth();
        int h = getHeight();
        int left = Math.max(0, Math.min(w, hole.left));
        int right = Math.max(0, Math.min(w, hole.right));
        int top = Math.max(0, Math.min(h, hole.top));
        int bottom = Math.max(0, Math.min(h, hole.bottom));
        if (right <= left || bottom <= top)
            return super.drawChild(canvas, child, drawingTime);

        boolean drew = false;
        drew |= drawStrip(canvas, child, drawingTime, 0, 0, w, top);
        drew |= drawStrip(canvas, child, drawingTime, 0, bottom, w, h);
        drew |= drawStrip(canvas, child, drawingTime, 0, top, left, bottom);
        drew |= drawStrip(canvas, child, drawingTime, right, top, w, bottom);
        return drew;
    }
}
