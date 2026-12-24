package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.view.accessibility.AccessibilityNodeInfo;

/** Seven-tab navigation strip styled as crisp rounded rectangles. */
public final class TabBar extends ViewGroup {
    public interface OnTabSelectedListener {
        void onTabSelected(int index);
    }

    private final float gap;
    private final int tabHeight;
    private OnTabSelectedListener listener;
    private int selectedIndex = 0;

    public TabBar(Context context) {
        super(context);
        Ui.init(context);
        gap = Ui.dp(8f);
        tabHeight = Ui.dpi(48f);
        setClipChildren(false);
        setClipToPadding(false);
    }

    public void addTab(String label) {
        final int index = getChildCount();
        TabButton button = new TabButton(getContext(), label);
        button.setSelectedState(index == selectedIndex);
        button.setOnClickListener(v -> {
            if (selectedIndex == index)
                return;
            selectTab(index, true);
        });
        addView(button, new LayoutParams(LayoutParams.WRAP_CONTENT, tabHeight));
    }

    public void setOnTabSelectedListener(OnTabSelectedListener listener) {
        this.listener = listener;
    }

    public void selectTab(int index, boolean notify) {
        if (index < 0 || index >= getChildCount())
            return;
        selectedIndex = index;
        for (int i = 0; i < getChildCount(); i++) {
            TabButton button = (TabButton) getChildAt(i);
            button.setSelectedState(i == index);
        }
        if (notify && listener != null)
            listener.onTabSelected(index);
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int count = getChildCount();
        int heightSpec = MeasureSpec.makeMeasureSpec(tabHeight, MeasureSpec.EXACTLY);
        int[] desired = new int[count];
        int desiredTotal = 0;
        for (int i = 0; i < count; i++) {
            TabButton child = (TabButton) getChildAt(i);
            child.measure(MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED), heightSpec);
            desired[i] = child.getMeasuredWidth();
            desiredTotal += desired[i];
            if (i > 0)
                desiredTotal += Math.round(gap);
        }
        int widthMode = MeasureSpec.getMode(widthMeasureSpec);
        int widthSize = MeasureSpec.getSize(widthMeasureSpec);
        int measuredWidth = desiredTotal;
        if ((widthMode == MeasureSpec.EXACTLY || widthMode == MeasureSpec.AT_MOST)
                && widthSize >= desiredTotal) {
            int extra = Math.round(widthSize - desiredTotal);
            int perTab = extra / count;
            int remainder = extra % count;
            for (int i = 0; i < count; i++) {
                int width = desired[i] + perTab + (i < remainder ? 1 : 0);
                getChildAt(i).measure(MeasureSpec.makeMeasureSpec(width, MeasureSpec.EXACTLY),
                        heightSpec);
            }
            measuredWidth = widthSize;
        }
        int measuredHeight = resolveSize(tabHeight, heightMeasureSpec);
        setMeasuredDimension(measuredWidth, measuredHeight);
    }

    @Override
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        int x = 0;
        int gapPx = Math.round(gap);
        for (int i = 0; i < getChildCount(); i++) {
            TabButton child = (TabButton) getChildAt(i);
            int width = child.getMeasuredWidth();
            int height = child.getMeasuredHeight();
            child.layout(x, 0, x + width, height);
            x += width + gapPx;
        }
    }

    @Override
    protected LayoutParams generateDefaultLayoutParams() {
        return new LayoutParams(LayoutParams.WRAP_CONTENT, tabHeight);
    }

    @Override
    protected LayoutParams generateLayoutParams(LayoutParams p) {
        return p;
    }

    private static final class TabButton extends PressView {
        private final Paint textPaint = Ui.textPaint(12.5f, Ui.TEXT_TAB_INACTIVE, Ui.SANS_BOLD);
        private final Paint fillPaint = Ui.fillPaint(Ui.TAB_INACTIVE);
        private final Paint strokePaint = Ui.strokePaint(1f, Ui.BORDER_SUBTLE);
        private final String label;
        private final float textWidth;
        private final float radius;
        private boolean selected;
        private boolean hovered;

        TabButton(Context context, String label) {
            super(context);
            this.label = label;
            radius = Ui.dp(8f);
            textWidth = Ui.measureSpaced(textPaint, label, 0.06f);
            setContentDescription(label);
            setRippleColor(0xFFFFF0E1);
        }

        void setSelectedState(boolean selected) {
            if (this.selected == selected)
                return;
            this.selected = selected;
            invalidate();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int desiredWidth = (int) Math.ceil(textWidth + Ui.dp(24f));
            int desiredHeight = Ui.dpi(48f);
            setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                    resolveSize(desiredHeight, heightMeasureSpec));
        }

        @Override
        public boolean onHoverEvent(MotionEvent event) {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_HOVER_ENTER)
                hovered = true;
            else if (action == MotionEvent.ACTION_HOVER_EXIT)
                hovered = false;
            invalidate();
            return super.onHoverEvent(event);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float w = getWidth();
            float h = getHeight();
            if (selected) {
                fillPaint.setColor(isPressed() ? 0xFFEFE9E2 : Ui.TAB_ACTIVE);
                canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);
                textPaint.setColor(Ui.TEXT_ON_LIGHT);
            } else {
                if (!isEnabled())
                    fillPaint.setColor(Ui.TAB_INACTIVE);
                else if (isPressed())
                    fillPaint.setColor(Ui.TAB_PRESSED);
                else if (hovered)
                    fillPaint.setColor(Ui.TAB_HOVER);
                else
                    fillPaint.setColor(Ui.TAB_INACTIVE);
                canvas.drawRoundRect(0f, 0f, w, h, radius, radius, fillPaint);
                canvas.drawRoundRect(0.5f, 0.5f, w - 0.5f, h - 0.5f, radius, radius, strokePaint);
                textPaint.setColor(Ui.TEXT_TAB_INACTIVE);
            }
            Ui.drawCentered(canvas, label, w * 0.5f, h * 0.5f, textPaint, 0.06f);
            drawState(canvas, 8f, 8f, false);
        }

        @Override
        public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
            super.onInitializeAccessibilityNodeInfo(info);
            info.setSelected(selected);
            info.setClassName("android.widget.TabWidget");
        }
    }
}
