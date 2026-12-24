package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.LinearLayout;

/** Inline 2-4 option segmented selector styled like a compact tab bar. */
public final class SegmentedSelector extends LinearLayout {
    public interface OnSelectedListener {
        void onSelected(int index);
    }

    private final SegmentButton[] buttons;
    private OnSelectedListener listener;
    private int selectedIndex;

    public SegmentedSelector(Context context, String[] labels, int selectedIndex) {
        super(context);
        Ui.init(context);
        setOrientation(HORIZONTAL);
        setClipChildren(false);
        setClipToPadding(false);
        int pad = Ui.dpi(6f);
        setPadding(0, pad, 0, pad);
        this.selectedIndex = Math.max(0, Math.min(labels.length - 1, selectedIndex));
        buttons = new SegmentButton[labels.length];
        for (int i = 0; i < labels.length; i++) {
            final int index = i;
            SegmentButton button = new SegmentButton(context, labels[i], i == this.selectedIndex);
            button.setOnClickListener(v -> select(index, true));
            LayoutParams params = new LayoutParams(0, Ui.dpi(36f), 1f);
            if (i > 0)
                params.setMarginStart(Ui.dpi(6f));
            addView(button, params);
            buttons[i] = button;
        }
    }

    public void setOnSelectedListener(OnSelectedListener listener) {
        this.listener = listener;
    }

    public void select(int index, boolean notify) {
        if (index < 0 || index >= buttons.length)
            return;
        boolean changed = selectedIndex != index;
        selectedIndex = index;
        for (int i = 0; i < buttons.length; i++)
            buttons[i].setSelectedState(i == index);
        if (notify && changed && listener != null)
            listener.onSelected(index);
    }

    private static final class SegmentButton extends PressView {
        private final Paint textPaint = Ui.textPaint(11f, Ui.TEXT_TAB_INACTIVE, Ui.SANS_BOLD);
        private final Paint fillPaint = Ui.fillPaint(Ui.TAB_INACTIVE);
        private final Paint strokePaint = Ui.strokePaint(1f, Ui.BORDER_SUBTLE);
        private final String label;
        private final float textWidth;
        private final float radius;
        private boolean selected;
        private boolean hovered;

        SegmentButton(Context context, String label, boolean selected) {
            super(context);
            this.label = label;
            this.selected = selected;
            radius = Ui.dp(6f);
            textWidth = Ui.measureSpaced(textPaint, label, 0.05f);
            setContentDescription(label);
        }

        void setSelectedState(boolean value) {
            if (selected == value)
                return;
            selected = value;
            invalidate();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int desiredWidth = (int) Math.ceil(textWidth + Ui.dp(16f));
            setMeasuredDimension(resolveSize(desiredWidth, widthMeasureSpec),
                    resolveSize(Ui.dpi(36f), heightMeasureSpec));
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
            Ui.drawCentered(canvas, label, w * 0.5f, h * 0.5f, textPaint, 0.05f);
            drawState(canvas, 6f, 6f, false);
        }

        @Override
        public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
            super.onInitializeAccessibilityNodeInfo(info);
            info.setSelected(selected);
        }
    }
}
