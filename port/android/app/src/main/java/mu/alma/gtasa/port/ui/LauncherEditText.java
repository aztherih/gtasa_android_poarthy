package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.view.View;
import android.widget.EditText;

/** Rounded dark text field used inside dialogs. */
public final class LauncherEditText extends EditText {
    public LauncherEditText(Context context) {
        super(context);
        Ui.init(context);
        setSingleLine(true);
        setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, Ui.sp(15f));
        setTypeface(Ui.SANS_REGULAR);
        setTextColor(Ui.TEXT_PRIMARY);
        setHintTextColor(Ui.TEXT_MUTED);
        setHighlightColor(Ui.withAlpha(Ui.ACCENT, 0.35f));
        setBackground(Ui.rounded(Ui.INPUT_SURFACE, Ui.BORDER_SUBTLE, 8f, 1f));
        int padH = Ui.dpi(16f);
        int padV = Ui.dpi(12f);
        setPadding(padH, padV, padH, padV);
        setIncludeFontPadding(false);
        setMinimumHeight(Ui.dpi(48f));
        setElevation(0f);
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int width = resolveSize(Ui.dpi(240f), widthMeasureSpec);
        int height = resolveSize(Ui.dpi(48f), heightMeasureSpec);
        super.onMeasure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.AT_MOST));
    }
}
