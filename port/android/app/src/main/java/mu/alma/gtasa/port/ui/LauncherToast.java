package mu.alma.gtasa.port.ui;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.animation.DecelerateInterpolator;
import android.widget.TextView;

/** Compact bottom-left overlay pill replacing system toasts. */
public final class LauncherToast extends TextView {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable hideRunnable = new Runnable() {
        @Override
        public void run() {
            hide();
        }
    };

    public LauncherToast(Context context) {
        super(context);
        Ui.init(context);
        setBackground(Ui.rounded(0xFF1C1917, Ui.BORDER_SUBTLE, 8f, 1f));
        setTextColor(Ui.TEXT_PRIMARY);
        setTypeface(Ui.SANS_MEDIUM);
        setTextSize(TypedValue.COMPLEX_UNIT_PX, Ui.sp(13f));
        setIncludeFontPadding(false);
        setLineSpacing(Ui.dp(2f), 1.15f);
        setPadding(Ui.dpi(14f), Ui.dpi(10f), Ui.dpi(14f), Ui.dpi(10f));
        setGravity(Gravity.CENTER_VERTICAL);
        setMaxLines(4);
        setEllipsize(android.text.TextUtils.TruncateAt.END);
        setMaxWidth(Math.round(context.getResources().getDisplayMetrics().widthPixels * 0.52f));
        setElevation(0f);
        setClickable(false);
        setFocusable(false);
        setFocusableInTouchMode(false);
        setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        setAlpha(0f);
        setTranslationY(Ui.dp(10f));
        setVisibility(View.GONE);
    }

    public void show(String message, boolean longDuration) {
        if (message == null || message.isEmpty())
            return;
        setText(message);
        handler.removeCallbacks(hideRunnable);
        boolean wasHidden = getVisibility() != View.VISIBLE;
        animate().cancel();
        if (wasHidden) {
            setVisibility(View.VISIBLE);
            setAlpha(0f);
            setTranslationY(Ui.dp(10f));
            animate().alpha(1f).translationY(0f).setDuration(170L)
                    .setInterpolator(new DecelerateInterpolator()).start();
        } else {
            animate().alpha(1f).translationY(0f).setDuration(100L).start();
        }
        handler.postDelayed(hideRunnable, longDuration ? 3600L : 2300L);
        announceForAccessibility(message);
    }

    private void hide() {
        animate().cancel();
        animate().alpha(0f).translationY(Ui.dp(8f)).setDuration(160L)
                .withEndAction(new Runnable() {
                    @Override
                    public void run() {
                        if (getAlpha() == 0f)
                            setVisibility(View.GONE);
                    }
                }).start();
    }

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        handler.removeCallbacks(hideRunnable);
        animate().cancel();
    }
}
