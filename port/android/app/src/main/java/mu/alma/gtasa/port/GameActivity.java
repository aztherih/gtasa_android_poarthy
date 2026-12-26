package mu.alma.gtasa.port;

import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;
import android.os.Handler;
import android.os.Looper;
import android.app.AlertDialog;
import android.view.Choreographer;
import android.view.Display;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.Surface;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.RelativeLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;

import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * SDL's activity with the on-screen gamepad on top. The launcher (GateActivity)
 * writes the player's settings to SharedPreferences and to launcher.conf, which
 * the native entry point reads before starting the game.
 */
public class GameActivity extends SDLActivity implements SensorEventListener {

    private static final float GYRO_MOUSE_PER_RADIAN = 180f;
    private static final float GYRO_DEADZONE = 0.008f;
    private static final int GYRO_SENSOR_PERIOD_US = 10000;
    private static final long GYRO_ROTATION_CHECK_NS = 100000000L;

    private TouchControlsView controls;
    private TextView fpsView;
    private AlertDialog missionDialog;
    private boolean missionDialogAnswered;
    private boolean gyroEnabled;
    private float gyroSensitivityX;
    private float gyroSensitivityY;
    private boolean gyroInvertX;
    private boolean gyroInvertY;
    private SensorManager gyroSensorManager;
    private Sensor gyroSensor;
    private boolean gyroRegistered;
    private AlertDialog sampDialog;
    private TextView sampStatusView;
    private TextView sampChatView;
    private EditText sampHostView;
    private EditText sampPortView;
    private EditText sampNickView;
    private EditText sampPasswordView;
    private EditText sampMessageView;
    private boolean sampJoinPasswordReturned;
    private boolean sampPolling;
    private String sampLastLoggedStatus = "";
    private AlertDialog sampLogDialog;
    private TextView sampLogView;
    private boolean sampLogPolling;
    private AlertDialog sampDebugDialog;
    private TextView sampDebugView;
    private boolean sampDebugPolling;
    private TextView sampStatusBadge;
    private TextView sampChatOverlay;
    private LinearLayout sampClassBar;
    private int sampClassBarPhase = -1;
    private int sampClassBarCount = -1;
    private int sampClassBarSelected = -2;
    private Button sampTopButton;
    private LinearLayout sampChatBar;
    private HorizontalScrollView sampChatSuggestScroll;
    private LinearLayout sampChatSuggestRow;
    private EditText sampChatInput;
    private TextView sampChatCounter;
    private boolean sampChatBarOpen;
    private int sampImeBottomPx;
    private int sampRootBaseHeight;
    private int sampChatHistoryIndex = -1;
    private String sampChatDraft = "";
    private final List<String> sampSentMessages = new ArrayList<>();
    private final Set<String> sampKnownCommands = new LinkedHashSet<>();
    private static final Pattern SAMP_COMMAND_PATTERN = Pattern.compile("/([A-Za-z0-9_]{1,20})");
    private static final int SAMP_CHAT_MAX = 128;
    private boolean sampAutoConnected;
    private SampOverlayView sampOverlay;
    private TextView sampGameTextOverlay;
    private long sampGameTextSerial = -1;
    private long sampGameTextHideToken = 0;
    private AlertDialog sampServerDialog;
    private long sampServerDialogSerial = -1;
    private boolean sampServerDialogAnswered;
    private AlertDialog sampScoreDialog;
    private TextView sampScoreView;
    private final StringBuilder sampLogHistory = new StringBuilder();
    private final Runnable sampLogPoll = new Runnable() {
        @Override
        public void run() {
            if (!sampLogPolling)
                return;
            String line;
            boolean added = false;
            while ((line = nativeSampPopLog()) != null) {
                if (sampLogHistory.length() > 8000)
                    sampLogHistory.delete(0, sampLogHistory.length() - 6000);
                sampLogHistory.append(line).append('\n');
                added = true;
            }
            if (added && sampLogView != null)
                sampLogView.setText(sampLogHistory);
            sampHandler.postDelayed(this, 250);
        }
    };
    private final Runnable sampDebugPoll = new Runnable() {
        @Override
        public void run() {
            if (!sampDebugPolling)
                return;
            if (sampDebugView != null)
                sampDebugView.setText(nativeSampGetSyncDebug());
            sampHandler.postDelayed(this, 500);
        }
    };
    private final StringBuilder sampHistory = new StringBuilder();
    private final Handler sampHandler = new Handler(Looper.getMainLooper());
    private final Runnable sampOverlayTick = new Runnable() {
        @Override
        public void run() {
            if (!sampPolling)
                return;
            if (sampOverlay != null)
                sampOverlay.setData(nativeSampGetScreenLabels(), nativeSampGetTextDraws());
            pollSampGameText();
            pollSampDialog();
            sampHandler.postDelayed(this, 16);
        }
    };
    private final Runnable sampPoll = new Runnable() {
        @Override
        public void run() {
            if (!sampPolling)
                return;
            int phase = nativeSampGetPhase();
            String status = nativeSampGetStatus();
            if (status != null && !status.equals(sampLastLoggedStatus)) {
                sampLastLoggedStatus = status;
                Diagnostics.logEvent(GameActivity.this, "samp-poll", "phase=" + phase + " status=" + status);
            }
            if (sampStatusView != null)
                sampStatusView.setText(status);
            if (("SA-MP: server join password required".equals(status)
                    || "SA-MP: server join password rejected".equals(status))
                    && !sampJoinPasswordReturned) {
                sampJoinPasswordReturned = true;
                boolean rejected = "SA-MP: server join password rejected".equals(status);
                Diagnostics.logEvent(GameActivity.this, "samp-poll", "join-password error status=" + status
                        + " -> finish()");
                Toast.makeText(GameActivity.this, rejected
                        ? "Join password rejected. The launcher field is only for servers that require a join password. Leave it empty for open servers; the in-game login dialog asks for its own password."
                        : "This server needs a join password. Enter it in the launcher.",
                        Toast.LENGTH_LONG).show();
                finish();
                Diagnostics.logEvent(GameActivity.this, "samp-poll", "finish() returned");
            }
            if (sampStatusBadge != null) {
                String badge = phase == 0 ? "SA-MP: offline"
                        : phase == 1 ? "SA-MP: connecting..."
                        : phase == 2 ? "SA-MP: pick a class, then Spawn"
                        : "SA-MP: in game";
                if (!badge.contentEquals(sampStatusBadge.getText()))
                    sampStatusBadge.setText(badge);
            }
            // Keep the top-centre area free for server textdraws in game.
            boolean inGame = phase >= 3;
            if (sampTopButton != null)
                sampTopButton.setVisibility(inGame ? View.GONE : View.VISIBLE);
            if (sampStatusBadge != null)
                sampStatusBadge.setVisibility(inGame ? View.GONE : View.VISIBLE);
            String line;
            boolean added = false;
            while ((line = nativeSampPopChat()) != null) {
                if (sampHistory.length() > 6000)
                    sampHistory.delete(0, sampHistory.length() - 4000);
                sampHistory.append(line).append('\n');
                recordSampCommands(line);
                added = true;
            }
            if (added && sampChatView != null)
                sampChatView.setText(formatChatHistory(sampHistory, 0));
            if (added && sampChatOverlay != null)
                sampChatOverlay.setText(formatChatHistory(sampHistory, 4));
            updateSampClassBar(phase);
            sampHandler.postDelayed(this, 250);
        }
    };
    private boolean aiming;
    private boolean resumed;
    private boolean gyroFramePosted;
    private Choreographer gyroChoreographer;
    private Display gyroDisplay;
    private float gyroPitch, gyroYaw;
    private long gyroLastTimestamp;
    private long gyroRotationChecked;
    private int gyroRotation = Surface.ROTATION_0;
    private float gyroRemX, gyroRemY;
    private final Choreographer.FrameCallback gyroFrame = new Choreographer.FrameCallback() {
        @Override
        public void doFrame(long frameTimeNanos) {
            gyroFramePosted = false;
            sendGyroTurn();
        }
    };

    private final Handler fpsHandler = new Handler(Looper.getMainLooper());
    private final Runnable fpsTick = new Runnable() {
        @Override
        public void run() {
            if (fpsView != null) {
                int fps = nativeFrameRate();
                if (fps > 0) {
                    String text = fps + " FPS";
                    if (!text.contentEquals(fpsView.getText()))
                        fpsView.setText(text);
                }
            }
            fpsHandler.postDelayed(this, 1000);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        Diagnostics.startWatchdog(this);
        Diagnostics.logEvent(this, "game", "onCreate begin");
        super.onCreate(savedInstanceState);
        CrashReporter.install(this);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        SharedPreferences prefs = getSharedPreferences(LauncherSettings.PREFS, MODE_PRIVATE);
        gyroEnabled = prefs.getBoolean(LauncherSettings.KEY_GYRO, false);
        gyroSensitivityX = clampSensitivity(
                prefs.getInt(LauncherSettings.KEY_GYRO_SENSITIVITY_X, 100)) / 100f;
        gyroSensitivityY = clampSensitivity(
                prefs.getInt(LauncherSettings.KEY_GYRO_SENSITIVITY_Y, 100)) / 100f;
        gyroInvertX = prefs.getBoolean(LauncherSettings.KEY_GYRO_INVERT_X, false);
        gyroInvertY = prefs.getBoolean(LauncherSettings.KEY_GYRO_INVERT_Y, false);
        gyroChoreographer = Choreographer.getInstance();
        gyroDisplay = getWindowManager().getDefaultDisplay();
        gyroSensorManager = (SensorManager) getSystemService(SENSOR_SERVICE);
        if (gyroSensorManager != null)
            gyroSensor = gyroSensorManager.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
        if (mLayout != null && prefs.getBoolean(LauncherSettings.KEY_CONTROLS, true)) {
            controls = new TouchControlsView(this, TouchLayout.load(prefs),
                    prefs.getInt(LauncherSettings.KEY_LOOK_SENSITIVITY, 100) / 100f,
                    prefs.getBoolean(LauncherSettings.KEY_LOOK_INVERT_X, false),
                    prefs.getBoolean(LauncherSettings.KEY_LOOK_INVERT_Y, false));
            mLayout.addView(controls,
                    new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                            ViewGroup.LayoutParams.MATCH_PARENT));
        }

        // the frame rate, in the corner the game keeps free (the money is top right,
        // the radar bottom left)
        if (mLayout != null && prefs.getBoolean(LauncherSettings.KEY_FPS, true)) {
            float density = getResources().getDisplayMetrics().density;
            fpsView = new TextView(this);
            fpsView.setText("-- FPS");
            fpsView.setTextColor(0xFFF3D27A);
            fpsView.setTextSize(12);
            fpsView.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
            fpsView.setShadowLayer(2f, 0f, 0f, Color.BLACK);
            fpsView.setPadding((int) (7 * density), (int) (2 * density),
                    (int) (7 * density), (int) (2 * density));
            GradientDrawable fpsBackground = new GradientDrawable();
            fpsBackground.setColor(0x99101418);
            fpsBackground.setCornerRadius(5 * density);
            fpsBackground.setStroke((int) Math.max(1, density), 0x66F3D27A);
            fpsView.setBackground(fpsBackground);
            RelativeLayout.LayoutParams params = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            params.addRule(RelativeLayout.ALIGN_PARENT_TOP);
            params.addRule(RelativeLayout.ALIGN_PARENT_LEFT);
            params.leftMargin = (int) (8 * density);
            params.topMargin = (int) (6 * density);
            fpsView.setGravity(Gravity.START);
            mLayout.addView(fpsView, params);
        }

        if (mLayout != null) {
            float density = getResources().getDisplayMetrics().density;
            Button sampButton = new Button(this);
            sampButton.setText("SA-MP");
            sampButton.setTextSize(12);
            sampButton.setAllCaps(false);
            sampButton.setTextColor(0xFFF3D27A);
            sampButton.setBackgroundColor(0x99101418);
            sampButton.setPadding((int) (12 * density), (int) (6 * density),
                    (int) (12 * density), (int) (6 * density));
            RelativeLayout.LayoutParams sampParams = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            sampParams.addRule(RelativeLayout.ALIGN_PARENT_TOP);
            sampParams.addRule(RelativeLayout.CENTER_HORIZONTAL);
            sampParams.topMargin = (int) (6 * density);
            sampButton.setOnClickListener(v -> showSampDialog());
            sampTopButton = sampButton;
            mLayout.addView(sampButton, sampParams);

            Button chatButton = new Button(this);
            chatButton.setText("Chat");
            chatButton.setTextSize(12);
            chatButton.setAllCaps(false);
            chatButton.setTextColor(0xFFF3D27A);
            chatButton.setBackgroundColor(0x99101418);
            chatButton.setPadding((int) (12 * density), (int) (6 * density),
                    (int) (12 * density), (int) (6 * density));
            RelativeLayout.LayoutParams chatButtonParams = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            chatButtonParams.addRule(RelativeLayout.ALIGN_PARENT_TOP);
            chatButtonParams.addRule(RelativeLayout.ALIGN_PARENT_RIGHT);
            chatButtonParams.rightMargin = (int) (8 * density);
            chatButtonParams.topMargin = (int) (6 * density);
            chatButton.setOnClickListener(v -> showSampChatInput());
            mLayout.addView(chatButton, chatButtonParams);

            sampStatusBadge = new TextView(this);
            sampStatusBadge.setText("SA-MP: offline");
            sampStatusBadge.setTextColor(0xFFF3D27A);
            sampStatusBadge.setTextSize(11);
            sampStatusBadge.setShadowLayer(2f, 0f, 0f, Color.BLACK);
            RelativeLayout.LayoutParams badgeParams = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            badgeParams.addRule(RelativeLayout.ALIGN_PARENT_TOP);
            badgeParams.addRule(RelativeLayout.CENTER_HORIZONTAL);
            badgeParams.topMargin = (int) (38 * density);
            mLayout.addView(sampStatusBadge, badgeParams);

            sampChatOverlay = new TextView(this);
            sampChatOverlay.setTextColor(Color.WHITE);
            sampChatOverlay.setTextSize(11);
            sampChatOverlay.setShadowLayer(2f, 0f, 0f, Color.BLACK);
            sampChatOverlay.setPadding((int) (6 * density), (int) (4 * density),
                    (int) (6 * density), (int) (4 * density));
            sampChatOverlay.setBackgroundColor(0xCC101418);
            RelativeLayout.LayoutParams overlayParams = new RelativeLayout.LayoutParams(
                    (int) (300 * density), ViewGroup.LayoutParams.WRAP_CONTENT);
            overlayParams.addRule(RelativeLayout.ALIGN_PARENT_BOTTOM);
            overlayParams.addRule(RelativeLayout.ALIGN_PARENT_LEFT);
            overlayParams.leftMargin = (int) (8 * density);
            overlayParams.bottomMargin = (int) (96 * density);
            mLayout.addView(sampChatOverlay, overlayParams);

            sampClassBar = new LinearLayout(this);
            sampClassBar.setOrientation(LinearLayout.HORIZONTAL);
            sampClassBar.setGravity(Gravity.CENTER);
            sampClassBar.setBackgroundColor(0xAA101418);
            sampClassBar.setPadding((int) (6 * density), (int) (4 * density),
                    (int) (6 * density), (int) (4 * density));
            sampClassBar.setVisibility(View.GONE);
            RelativeLayout.LayoutParams barParams = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            barParams.addRule(RelativeLayout.ALIGN_PARENT_BOTTOM);
            barParams.addRule(RelativeLayout.CENTER_HORIZONTAL);
            barParams.bottomMargin = (int) (14 * density);
            mLayout.addView(sampClassBar, barParams);

            // Above the SDL surface (child 0) and below the Android HUD controls,
            // so textdraws and nametags show over the game.
            sampOverlay = new SampOverlayView(this);
            mLayout.addView(sampOverlay, Math.min(1, mLayout.getChildCount()), new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

            sampGameTextOverlay = new TextView(this);
            sampGameTextOverlay.setTextSize(20);
            sampGameTextOverlay.setTextColor(0xFFF3D27A);
            sampGameTextOverlay.setTypeface(Typeface.DEFAULT_BOLD);
            sampGameTextOverlay.setShadowLayer(3f, 1f, 1f, Color.BLACK);
            sampGameTextOverlay.setGravity(Gravity.CENTER);
            sampGameTextOverlay.setPadding((int) (12 * density), (int) (8 * density),
                    (int) (12 * density), (int) (8 * density));
            GradientDrawable gameTextBackground = new GradientDrawable();
            gameTextBackground.setColor(0x99101418);
            gameTextBackground.setCornerRadius(8 * density);
            gameTextBackground.setStroke((int) Math.max(1, density), 0x66F3D27A);
            sampGameTextOverlay.setBackground(gameTextBackground);
            sampGameTextOverlay.setVisibility(View.GONE);
            RelativeLayout.LayoutParams gameTextParams = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            gameTextParams.addRule(RelativeLayout.CENTER_HORIZONTAL);
            gameTextParams.addRule(RelativeLayout.ALIGN_PARENT_TOP);
            // Below the SELECT/START buttons so the box does not cover them.
            gameTextParams.topMargin = (int) (100 * density);
            gameTextParams.leftMargin = (int) (16 * density);
            gameTextParams.rightMargin = (int) (16 * density);
            mLayout.addView(sampGameTextOverlay, gameTextParams);

            Button scoresButton = new Button(this);
            scoresButton.setText("Scores");
            scoresButton.setTextSize(12);
            scoresButton.setAllCaps(false);
            scoresButton.setTextColor(0xFFF3D27A);
            scoresButton.setBackgroundColor(0x99101418);
            scoresButton.setMinHeight((int) (44 * density));
            scoresButton.setPadding((int) (10 * density), (int) (6 * density),
                    (int) (10 * density), (int) (6 * density));
            RelativeLayout.LayoutParams scoresParams = new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            scoresParams.addRule(RelativeLayout.ALIGN_PARENT_TOP);
            scoresParams.addRule(RelativeLayout.ALIGN_PARENT_LEFT);
            scoresParams.leftMargin = (int) (66 * density);
            scoresParams.topMargin = (int) (6 * density);
            scoresButton.setOnClickListener(v -> showSampScoreboard(true));
            mLayout.addView(scoresButton, scoresParams);

            createSampChatBar();
        }

        // connect to the server chosen in the launcher
        if (!sampAutoConnected && getIntent() != null) {
            final String host = getIntent().getStringExtra("samp_host");
            final String nick = getIntent().getStringExtra("samp_nick");
            String intentPassword = getIntent().getStringExtra("samp_password");
            final String password = intentPassword != null ? intentPassword : "";
            final int port = getIntent().getIntExtra("samp_port", 7777);
            if (host != null && nick != null && !host.isEmpty() && !nick.isEmpty()) {
                sampAutoConnected = true;
                Diagnostics.logEvent(this, "samp", "connect scheduled host=" + host + " port=" + port
                        + " nick=" + nick + " joinPassword=" + (password.isEmpty() ? "none" : "set"));
                sampHandler.postDelayed(() -> {
                    Diagnostics.logEvent(this, "samp", "nativeSampConnect");
                    nativeSampConnect(host, port, nick, password);
                }, 2000);
            }
        }
        startSampPolling();
        Diagnostics.logEvent(this, "game", "onCreate end");
    }

    private static final char CHAT_SEP = '\u001f';

    // Each chat line from native code starts with 8 hex digits of the SA-MP
    // colour and a separator. The text can also contain {RRGGBB} codes.
    private static void appendColoredChatLine(SpannableStringBuilder out, String raw) {
        int color = 0xFFFFFFFF;
        String body = raw;
        if (raw.length() > 8 && raw.charAt(8) == CHAT_SEP) {
            try {
                long c = Long.parseLong(raw.substring(0, 8), 16);
                int r = (int) ((c >> 24) & 0xFF);
                int g = (int) ((c >> 16) & 0xFF);
                int b = (int) ((c >> 8) & 0xFF);
                int a = (int) (c & 0xFF);
                if (a == 0)
                    a = 0xFF;
                color = (a << 24) | (r << 16) | (g << 8) | b;
                body = raw.substring(9);
            } catch (NumberFormatException ignored) {
            }
        }
        int current = color;
        int segStart = out.length();
        int i = 0;
        while (i < body.length()) {
            if (body.charAt(i) == '{' && i + 7 < body.length() && body.charAt(i + 7) == '}') {
                boolean hex = true;
                for (int k = 1; k < 7; k++) {
                    char ch = body.charAt(i + k);
                    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'))) {
                        hex = false;
                        break;
                    }
                }
                if (hex) {
                    if (out.length() > segStart)
                        out.setSpan(new ForegroundColorSpan(current), segStart, out.length(),
                                Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
                    current = 0xFF000000 | Integer.parseInt(body.substring(i + 1, i + 7), 16);
                    i += 8;
                    segStart = out.length();
                    continue;
                }
            }
            out.append(body.charAt(i));
            i++;
        }
        if (out.length() > segStart)
            out.setSpan(new ForegroundColorSpan(current), segStart, out.length(),
                    Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
    }

    private static CharSequence formatChatHistory(StringBuilder history, int maxLines) {
        String[] lines = history.toString().split("\n");
        int start = maxLines > 0 ? Math.max(0, lines.length - maxLines) : 0;
        SpannableStringBuilder out = new SpannableStringBuilder();
        for (int i = start; i < lines.length; i++) {
            if (lines[i].isEmpty())
                continue;
            if (out.length() > 0)
                out.append('\n');
            appendColoredChatLine(out, lines[i]);
        }
        return out;
    }

    private void updateSampClassBar(int phase) {
        if (sampClassBar == null)
            return;
        int count = nativeSampGetClassCount();
        int selected = nativeSampGetSelectedClass();
        if (phase != 2 || count <= 0) {
            sampClassBar.setVisibility(View.GONE);
            sampClassBarPhase = -1;
            return;
        }
        if (sampClassBarPhase == phase && sampClassBarCount == count && sampClassBarSelected == selected
                && sampClassBar.getChildCount() > 0) {
            sampClassBar.setVisibility(View.VISIBLE);
            return;
        }
        sampClassBarPhase = phase;
        sampClassBarCount = count;
        sampClassBarSelected = selected;
        sampClassBar.removeAllViews();
        float density = getResources().getDisplayMetrics().density;
        int shown = Math.min(count, 16);
        for (int i = 0; i < shown; i++) {
            final int classId = i;
            Button button = new Button(this);
            button.setText("Class " + (i + 1));
            button.setTextSize(11);
            button.setAllCaps(false);
            button.setTextColor(i == selected ? 0xFF101418 : 0xFFF3D27A);
            button.setBackgroundColor(i == selected ? 0xFFF3D27A : 0xCC1A2228);
            button.setPadding((int) (8 * density), (int) (2 * density),
                    (int) (8 * density), (int) (2 * density));
            button.setMinimumWidth(0);
            button.setMinimumHeight(0);
            button.setOnClickListener(v -> {
                nativeSampRequestClass(classId);
                sampClassBarSelected = -2;
            });
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            params.leftMargin = (int) (2 * density);
            params.rightMargin = (int) (2 * density);
            sampClassBar.addView(button, params);
        }
        Button spawnButton = new Button(this);
        spawnButton.setText("Spawn");
        spawnButton.setTextSize(12);
        spawnButton.setAllCaps(false);
        spawnButton.setTextColor(0xFF101418);
        spawnButton.setBackgroundColor(0xFF7ED957);
        spawnButton.setPadding((int) (10 * density), (int) (2 * density),
                (int) (10 * density), (int) (2 * density));
        spawnButton.setMinimumWidth(0);
        spawnButton.setMinimumHeight(0);
        spawnButton.setOnClickListener(v -> nativeSampRequestSpawn());
        LinearLayout.LayoutParams spawnParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        spawnParams.leftMargin = (int) (6 * density);
        sampClassBar.addView(spawnButton, spawnParams);
        sampClassBar.setVisibility(View.VISIBLE);
    }

    private void recordSampCommands(String raw) {
        if (raw == null || raw.length() < 2)
            return;
        String body = raw;
        if (raw.length() > 9 && raw.charAt(8) == CHAT_SEP)
            body = raw.substring(9);
        Matcher m = SAMP_COMMAND_PATTERN.matcher(body);
        while (m.find() && sampKnownCommands.size() < 48)
            sampKnownCommands.add("/" + m.group(1));
    }

    private TextView sampChatChip(String text, Runnable onClick) {
        float density = getResources().getDisplayMetrics().density;
        TextView chip = new TextView(this);
        chip.setText(text);
        chip.setTextColor(0xFFF3B73A);
        chip.setTextSize(12);
        chip.setPadding((int) (9 * density), (int) (4 * density),
                (int) (9 * density), (int) (4 * density));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0x33101418);
        bg.setCornerRadius(6 * density);
        bg.setStroke((int) Math.max(1, density), 0x66F3B73A);
        chip.setBackground(bg);
        chip.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = (int) (5 * density);
        chip.setLayoutParams(lp);
        return chip;
    }

    private void createSampChatBar() {
        if (mLayout == null || sampChatBar != null)
            return;
        final float density = getResources().getDisplayMetrics().density;
        GradientDrawable barBg = new GradientDrawable();
        barBg.setColor(0xE61A2228);
        barBg.setCornerRadius(10 * density);
        barBg.setStroke((int) Math.max(1, 1.5f * density), 0xFFF3B73A);
        sampChatBar = new LinearLayout(this);
        sampChatBar.setOrientation(LinearLayout.VERTICAL);
        sampChatBar.setBackground(barBg);
        sampChatBar.setPadding((int) (6 * density), (int) (4 * density),
                (int) (6 * density), (int) (4 * density));
        sampChatBar.setVisibility(View.GONE);

        sampChatSuggestRow = new LinearLayout(this);
        sampChatSuggestRow.setOrientation(LinearLayout.HORIZONTAL);
        sampChatSuggestRow.setGravity(Gravity.CENTER_VERTICAL);
        sampChatSuggestRow.setPadding(0, 0, 0, (int) (3 * density));
        sampChatSuggestScroll = new HorizontalScrollView(this);
        sampChatSuggestScroll.setHorizontalScrollBarEnabled(false);
        sampChatSuggestScroll.addView(sampChatSuggestRow);
        sampChatSuggestScroll.setVisibility(View.GONE);
        sampChatBar.addView(sampChatSuggestScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);

        row.addView(sampChatChip("\u2715", this::closeSampChatInput));
        row.addView(sampChatChip("\u25C0", this::showOlderSampMessage));
        row.addView(sampChatChip("\u25B6", this::showNewerSampMessage));

        sampChatInput = new EditText(this);
        sampChatInput.setHint("Message or /command");
        sampChatInput.setHintTextColor(0x99FFFFFF);
        sampChatInput.setTextColor(Color.WHITE);
        sampChatInput.setTextSize(13);
        sampChatInput.setSingleLine(true);
        sampChatInput.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        sampChatInput.setImeOptions(EditorInfo.IME_ACTION_SEND | EditorInfo.IME_FLAG_NO_EXTRACT_UI
                | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        sampChatInput.setFilters(new InputFilter[] { new InputFilter.LengthFilter(SAMP_CHAT_MAX) });
        sampChatInput.setBackgroundColor(Color.TRANSPARENT);
        sampChatInput.setPadding((int) (6 * density), (int) (4 * density),
                (int) (6 * density), (int) (4 * density));
        LinearLayout.LayoutParams inputParams = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        inputParams.leftMargin = (int) (4 * density);
        inputParams.rightMargin = (int) (4 * density);
        row.addView(sampChatInput, inputParams);

        sampChatCounter = new TextView(this);
        sampChatCounter.setText("0/" + SAMP_CHAT_MAX);
        sampChatCounter.setTextColor(0x99FFFFFF);
        sampChatCounter.setTextSize(10);
        row.addView(sampChatCounter);

        TextView send = sampChatChip("Send", this::sendSampChatInput);
        LinearLayout.LayoutParams sendParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sendParams.leftMargin = (int) (4 * density);
        send.setLayoutParams(sendParams);
        send.setTextColor(0xFF101418);
        GradientDrawable sendBg = new GradientDrawable();
        sendBg.setColor(0xFFF3B73A);
        sendBg.setCornerRadius(6 * density);
        send.setBackground(sendBg);
        row.addView(send);

        sampChatBar.addView(row, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        RelativeLayout.LayoutParams lp = new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.addRule(RelativeLayout.ALIGN_PARENT_BOTTOM);
        lp.leftMargin = (int) (6 * density);
        lp.rightMargin = (int) (6 * density);
        lp.bottomMargin = (int) (6 * density);
        mLayout.addView(sampChatBar, lp);

        sampChatInput.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {
            }

            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) {
            }

            @Override
            public void afterTextChanged(Editable s) {
                updateSampChatSuggestions(s != null ? s.toString() : "");
            }
        });
        sampChatInput.setOnEditorActionListener((v, actionId, event) -> {
            if (actionId == EditorInfo.IME_ACTION_SEND || actionId == EditorInfo.IME_ACTION_DONE
                    || actionId == EditorInfo.IME_ACTION_GO
                    || (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER
                    && event.getAction() == KeyEvent.ACTION_DOWN)) {
                sendSampChatInput();
                return true;
            }
            return false;
        });
        sampChatInput.setOnKeyListener((v, keyCode, event) -> {
            if (keyCode == KeyEvent.KEYCODE_BACK) {
                if (event.getAction() == KeyEvent.ACTION_UP)
                    closeSampChatInput();
                return true;
            }
            return false;
        });

        mLayout.setOnApplyWindowInsetsListener((v, insets) -> {
            int ime;
            if (Build.VERSION.SDK_INT >= 30)
                ime = insets.getInsets(WindowInsets.Type.ime()).bottom;
            else
                ime = insets.getSystemWindowInsetBottom();
            final int imeInset = Math.max(0, ime);
            v.post(() -> {
                sampImeBottomPx = imeInset;
                updateSampChatBarMargin();
            });
            return v.onApplyWindowInsets(insets);
        });
    }

    private void updateSampChatBarMargin() {
        if (sampChatBar == null)
            return;
        float density = getResources().getDisplayMetrics().density;
        ViewGroup.LayoutParams raw = sampChatBar.getLayoutParams();
        if (raw instanceof RelativeLayout.LayoutParams) {
            RelativeLayout.LayoutParams lp = (RelativeLayout.LayoutParams) raw;
            // adjustResize may already shrink the root view to above the
            // keyboard; only add the part of the IME inset the resize did not
            // account for.
            int shrink = Math.max(0, sampRootBaseHeight - mLayout.getHeight());
            int extra = Math.max(0, sampImeBottomPx - shrink);
            lp.bottomMargin = (int) (6 * density) + extra;
            sampChatBar.setLayoutParams(lp);
        }
    }

    private void updateSampChatSuggestions(String text) {
        if (sampChatInput == null || sampChatCounter == null)
            return;
        sampChatCounter.setText(text.length() + "/" + SAMP_CHAT_MAX);
        if (sampChatSuggestRow == null || sampChatSuggestScroll == null)
            return;
        sampChatSuggestRow.removeAllViews();
        String query = text.trim().toLowerCase(Locale.ROOT);
        if (query.startsWith("/") && !query.contains(" ")) {
            for (String cmd : sampKnownCommands) {
                if (sampChatSuggestRow.getChildCount() >= 8)
                    break;
                if (cmd.toLowerCase(Locale.ROOT).startsWith(query)) {
                    final String pick = cmd;
                    sampChatSuggestRow.addView(sampChatChip(pick, () -> {
                        sampChatInput.setText(pick + " ");
                        sampChatInput.setSelection(sampChatInput.getText().length());
                    }));
                }
            }
        }
        sampChatSuggestScroll.setVisibility(sampChatSuggestRow.getChildCount() > 0 ? View.VISIBLE : View.GONE);
    }

    private void showOlderSampMessage() {
        if (sampChatInput == null || sampSentMessages.isEmpty())
            return;
        if (sampChatHistoryIndex == -1) {
            sampChatDraft = sampChatInput.getText().toString();
            sampChatHistoryIndex = sampSentMessages.size() - 1;
        } else if (sampChatHistoryIndex > 0) {
            sampChatHistoryIndex--;
        }
        sampChatInput.setText(sampSentMessages.get(sampChatHistoryIndex));
        sampChatInput.setSelection(sampChatInput.getText().length());
        sampChatInput.requestFocus();
    }

    private void showNewerSampMessage() {
        if (sampChatInput == null || sampChatHistoryIndex == -1)
            return;
        sampChatHistoryIndex++;
        if (sampChatHistoryIndex >= sampSentMessages.size()) {
            sampChatHistoryIndex = -1;
            sampChatInput.setText(sampChatDraft);
        } else {
            sampChatInput.setText(sampSentMessages.get(sampChatHistoryIndex));
        }
        sampChatInput.setSelection(sampChatInput.getText().length());
        sampChatInput.requestFocus();
    }

    private void showSampChatInput() {
        if (mLayout == null)
            return;
        if (sampChatBar == null)
            createSampChatBar();
        if (sampChatBar == null)
            return;
        sampChatBarOpen = true;
        sampChatHistoryIndex = -1;
        sampRootBaseHeight = mLayout.getHeight();
        if (controls != null)
            controls.setVisibility(View.INVISIBLE);
        sampChatBar.setVisibility(View.VISIBLE);
        sampChatBar.bringToFront();
        updateSampChatBarMargin();
        sampChatInput.setText("");
        updateSampChatSuggestions("");
        sampChatInput.requestFocus();
        final InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
        if (imm != null)
            sampChatInput.post(() -> imm.showSoftInput(sampChatInput, InputMethodManager.SHOW_IMPLICIT));
    }

    private void closeSampChatInput() {
        if (sampChatBar == null)
            return;
        sampChatBarOpen = false;
        InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
        if (imm != null && sampChatInput != null)
            imm.hideSoftInputFromWindow(sampChatInput.getWindowToken(), 0);
        if (sampChatInput != null)
            sampChatInput.clearFocus();
        sampChatBar.setVisibility(View.GONE);
        if (sampChatSuggestScroll != null)
            sampChatSuggestScroll.setVisibility(View.GONE);
        if (controls != null)
            controls.setVisibility(View.VISIBLE);
    }

    private void sendSampChatInput() {
        if (sampChatInput == null)
            return;
        String text = sampChatInput.getText().toString().trim();
        if (!text.isEmpty()) {
            nativeSampSendChat(text);
            if (sampSentMessages.isEmpty() || !sampSentMessages.get(sampSentMessages.size() - 1).equals(text)) {
                sampSentMessages.add(text);
                if (sampSentMessages.size() > 30)
                    sampSentMessages.remove(0);
            }
        }
        sampChatHistoryIndex = -1;
        closeSampChatInput();
    }

    private void showSampDialog() {
        if (sampDialog != null && sampDialog.isShowing())
            return;
        SharedPreferences prefs = getSharedPreferences(LauncherSettings.PREFS, MODE_PRIVATE);
        float density = getResources().getDisplayMetrics().density;
        int pad = (int) (12 * density);

        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(pad, pad, pad, pad);

        LinearLayout serverRow = new LinearLayout(this);
        serverRow.setOrientation(LinearLayout.HORIZONTAL);
        sampHostView = new EditText(this);
        sampHostView.setHint("Server IP");
        sampHostView.setSingleLine(true);
        sampHostView.setText(prefs.getString(LauncherSettings.KEY_SAMP_HOST, ""));
        sampPortView = new EditText(this);
        sampPortView.setHint("Port");
        sampPortView.setSingleLine(true);
        sampPortView.setInputType(InputType.TYPE_CLASS_NUMBER);
        sampPortView.setText(String.valueOf(prefs.getInt(LauncherSettings.KEY_SAMP_PORT, 7777)));
        serverRow.addView(sampHostView, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        serverRow.addView(sampPortView, new LinearLayout.LayoutParams((int) (90 * density),
                ViewGroup.LayoutParams.WRAP_CONTENT));
        box.addView(serverRow);

        sampNickView = new EditText(this);
        sampNickView.setHint("Nickname");
        sampNickView.setSingleLine(true);
        sampNickView.setText(prefs.getString(LauncherSettings.KEY_SAMP_NICK, "Player"));
        box.addView(sampNickView);

        sampPasswordView = new EditText(this);
        sampPasswordView.setHint("Join password (locked servers only; empty for open servers)");
        sampPasswordView.setSingleLine(true);
        sampPasswordView.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        sampPasswordView.setText("");
        box.addView(sampPasswordView);

        sampStatusView = new TextView(this);
        sampStatusView.setTextSize(12);
        sampStatusView.setText(nativeSampGetStatus());
        box.addView(sampStatusView);

        LinearLayout connectRow = new LinearLayout(this);
        connectRow.setOrientation(LinearLayout.HORIZONTAL);
        Button connectButton = new Button(this);
        connectButton.setText("Connect");
        connectButton.setAllCaps(false);
        connectButton.setOnClickListener(v -> {
            String host = sampHostView.getText().toString().trim();
            String nick = sampNickView.getText().toString().trim();
            String password = sampPasswordView != null ? sampPasswordView.getText().toString() : "";
            int port = 7777;
            try {
                port = Integer.parseInt(sampPortView.getText().toString().trim());
            } catch (NumberFormatException ignored) {
            }
            if (host.isEmpty() || nick.isEmpty()) {
                sampStatusView.setText("Enter the server address and a nickname");
                return;
            }
            prefs.edit()
                    .putString(LauncherSettings.KEY_SAMP_HOST, host)
                    .putInt(LauncherSettings.KEY_SAMP_PORT, port)
                    .putString(LauncherSettings.KEY_SAMP_NICK, nick)
                    .remove(LauncherSettings.KEY_SAMP_PASSWORD)
                    .apply();
            nativeSampConnect(host, port, nick, password);
            sampStatusView.setText(nativeSampGetStatus());
        });
        Button disconnectButton = new Button(this);
        disconnectButton.setText("Disconnect");
        disconnectButton.setAllCaps(false);
        disconnectButton.setOnClickListener(v -> {
            nativeSampDisconnect();
            sampStatusView.setText(nativeSampGetStatus());
        });
        connectRow.addView(connectButton, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        connectRow.addView(disconnectButton, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        Button logButton = new Button(this);
        logButton.setText("Log");
        logButton.setAllCaps(false);
        logButton.setOnClickListener(v -> showSampLogDialog());
        connectRow.addView(logButton, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        Button debugButton = new Button(this);
        debugButton.setText("Sync debug");
        debugButton.setAllCaps(false);
        debugButton.setOnClickListener(v -> showSampDebugDialog());
        connectRow.addView(debugButton, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        box.addView(connectRow);

        sampChatView = new TextView(this);
        sampChatView.setTextSize(12);
        sampChatView.setTextColor(Color.WHITE);
        sampChatView.setText(formatChatHistory(sampHistory, 0));
        ScrollView chatScroll = new ScrollView(this);
        chatScroll.addView(sampChatView);
        box.addView(chatScroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                (int) (160 * density)));

        LinearLayout messageRow = new LinearLayout(this);
        messageRow.setOrientation(LinearLayout.HORIZONTAL);
        sampMessageView = new EditText(this);
        sampMessageView.setHint("Message");
        sampMessageView.setSingleLine(true);
        Button sendButton = new Button(this);
        sendButton.setText("Send");
        sendButton.setAllCaps(false);
        sendButton.setOnClickListener(v -> {
            String text = sampMessageView.getText().toString();
            if (text.isEmpty())
                return;
            if (nativeSampSendChat(text)) {
                sampMessageView.setText("");
            } else if (sampStatusView != null) {
                sampStatusView.setText("Not connected");
            }
        });
        messageRow.addView(sampMessageView, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        messageRow.addView(sendButton, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        box.addView(messageRow);

        sampDialog = new AlertDialog.Builder(this)
                .setTitle("SA-MP")
                .setView(box)
                .setNegativeButton("Close", null)
                .create();
        sampDialog.setOnDismissListener(dialog -> sampDialog = null);
        sampDialog.show();
        startSampPolling();
    }

    private void startSampPolling() {
        if (sampPolling)
            return;
        sampPolling = true;
        sampHandler.post(sampPoll);
        sampHandler.post(sampOverlayTick);
    }

    private void stopSampPolling() {
        sampPolling = false;
        sampHandler.removeCallbacks(sampPoll);
        sampHandler.removeCallbacks(sampOverlayTick);
    }

    private void pollSampGameText() {
        String raw = nativeSampGetGameText();
        if (raw == null)
            return;
        String[] p = raw.split("\u001f", 4);
        if (p.length < 4)
            return;
        long serial;
        int style;
        int duration;
        try {
            serial = Long.parseLong(p[0]);
            style = Integer.parseInt(p[1]);
            duration = Integer.parseInt(p[2]);
        } catch (NumberFormatException e) {
            return;
        }
        if (serial == sampGameTextSerial)
            return;
        sampGameTextSerial = serial;
        if (sampGameTextOverlay != null) {
            sampGameTextOverlay.setText(p[3]);
            boolean big = style == 3 || style == 4 || style == 5 || style == 6;
            sampGameTextOverlay.setTextSize(big ? 24f : 19f);
            sampGameTextOverlay.setVisibility(View.VISIBLE);
        }
        final long token = ++sampGameTextHideToken;
        sampHandler.postDelayed(() -> {
            if (token == sampGameTextHideToken && sampGameTextOverlay != null)
                sampGameTextOverlay.setVisibility(View.GONE);
        }, Math.max(500, duration));
    }

    private void pollSampDialog() {
        String raw = nativeSampGetDialog();
        if (raw == null) {
            if (sampServerDialog != null) {
                sampServerDialogAnswered = true;
                sampServerDialog.dismiss();
                sampServerDialog = null;
            }
            sampServerDialogSerial = -1;
            return;
        }
        String[] p = raw.split("\u001f", 7);
        if (p.length < 7)
            return;
        long serial;
        int id;
        int style;
        try {
            serial = Long.parseLong(p[0]);
            id = Integer.parseInt(p[1]);
            style = Integer.parseInt(p[2]);
        } catch (NumberFormatException e) {
            return;
        }
        if (serial == sampServerDialogSerial && sampServerDialog != null)
            return;
        showServerDialog(serial, id, style, p[3], p[4], p[5], p[6]);
    }

    private Button makeDialogButton(String text, View.OnClickListener listener) {
        float density = getResources().getDisplayMetrics().density;
        Button button = new Button(this);
        button.setText(text);
        button.setAllCaps(false);
        button.setTextColor(0xFFF3D27A);
        button.setTextSize(13);
        button.setMinHeight((int) (44 * density));
        button.setPadding((int) (12 * density), (int) (4 * density), (int) (12 * density), (int) (4 * density));
        button.setBackgroundColor(0x33F3D27A);
        button.setOnClickListener(listener);
        return button;
    }

    private void showServerDialog(long serial, int dialogId, int style, String title, String button1,
                                   String button2, String body) {
        if (sampServerDialog != null) {
            sampServerDialogAnswered = true;
            sampServerDialog.dismiss();
            sampServerDialog = null;
        }
        sampServerDialogSerial = serial;
        sampServerDialogAnswered = false;
        float density = getResources().getDisplayMetrics().density;
        int pad = (int) (14 * density);

        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(pad, pad, pad, pad);
        GradientDrawable background = new GradientDrawable();
        background.setColor(0xFF101418);
        background.setCornerRadius(8 * density);
        background.setStroke((int) Math.max(1, density), 0x66F3D27A);
        box.setBackground(background);

        TextView titleView = new TextView(this);
        titleView.setText(title);
        titleView.setTextColor(0xFFF3D27A);
        titleView.setTextSize(17);
        titleView.setTypeface(Typeface.DEFAULT_BOLD);
        titleView.setPadding(0, 0, 0, (int) (8 * density));
        box.addView(titleView);

        final EditText input;
        if (style == 1 || style == 3) {
            input = new EditText(this);
            input.setHint(style == 3 ? "Password" : "Text");
            input.setSingleLine(true);
            input.setTextColor(Color.WHITE);
            input.setHintTextColor(0xFF7C8A94);
            if (style == 3)
                input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
            box.addView(input);
        } else {
            input = null;
        }

        if (style == 2 || style == 4 || style == 5) {
            LinearLayout rows = new LinearLayout(this);
            rows.setOrientation(LinearLayout.VERTICAL);
            String[] items = body.split("\n", -1);
            for (int i = 0; i < items.length; i++) {
                final int index = i;
                String label = items[i].replace('\t', ' ').trim();
                if (label.isEmpty())
                    label = " ";
                TextView row = new TextView(this);
                row.setText(label);
                row.setTextColor(Color.WHITE);
                row.setTextSize(14);
                row.setMinHeight((int) (44 * density));
                row.setPadding((int) (8 * density), (int) (8 * density), (int) (8 * density), (int) (8 * density));
                row.setBackgroundColor(0x19FFFFFF);
                row.setOnClickListener(v -> {
                    sampServerDialogAnswered = true;
                    nativeSampSendDialogResponse(dialogId, 1, index, "");
                    if (sampServerDialog != null)
                        sampServerDialog.dismiss();
                });
                rows.addView(row, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT));
            }
            ScrollView scroll = new ScrollView(this);
            scroll.addView(rows);
            box.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    (int) (240 * density)));
        } else {
            TextView bodyView = new TextView(this);
            bodyView.setText(body);
            bodyView.setTextColor(Color.WHITE);
            bodyView.setTextSize(14);
            bodyView.setPadding((int) (2 * density), 0, (int) (2 * density), (int) (8 * density));
            if (body.length() > 240 || body.split("\n").length > 8) {
                ScrollView scroll = new ScrollView(this);
                scroll.addView(bodyView);
                box.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                        (int) (220 * density)));
            } else {
                box.addView(bodyView);
            }
        }

        LinearLayout buttonRow = new LinearLayout(this);
        buttonRow.setOrientation(LinearLayout.HORIZONTAL);
        buttonRow.setGravity(Gravity.END);
        final String first = button1 == null || button1.isEmpty() ? "OK" : button1;
        final String second = button2 == null || button2.isEmpty() ? "" : button2;
        // open.mp expects listitem -1 for input, password and message dialogs.
        final int defaultListItem = (style == 2 || style == 4 || style == 5) ? 0 : -1;
        if (!second.isEmpty()) {
            Button cancel = makeDialogButton(second, v -> {
                sampServerDialogAnswered = true;
                nativeSampSendDialogResponse(dialogId, 0, defaultListItem,
                        input != null ? input.getText().toString() : "");
                if (sampServerDialog != null)
                    sampServerDialog.dismiss();
            });
            buttonRow.addView(cancel, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }
        Button ok = makeDialogButton(first, v -> {
            sampServerDialogAnswered = true;
            nativeSampSendDialogResponse(dialogId, 1, defaultListItem,
                    input != null ? input.getText().toString() : "");
            if (sampServerDialog != null)
                sampServerDialog.dismiss();
        });
        buttonRow.addView(ok, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        box.addView(buttonRow, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        sampServerDialog = new AlertDialog.Builder(this)
                .setView(box)
                .setCancelable(false)
                .create();
        sampServerDialog.setOnShowListener(dialog -> {
            if (sampServerDialog != null && sampServerDialog.getWindow() != null)
                sampServerDialog.getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        });
        sampServerDialog.setOnDismissListener(dialog -> {
            if (!sampServerDialogAnswered)
                nativeSampSendDialogResponse(dialogId, 0, defaultListItem, "");
            sampServerDialog = null;
        });
        sampServerDialog.show();
    }

    private void refreshScoreView(TextView view) {
        if (view == null)
            return;
        String[] rows = nativeSampGetScores();
        StringBuilder out = new StringBuilder();
        out.append("ID     Score     Ping\n");
        if (rows == null || rows.length == 0) {
            out.append("No score data yet.\nWait for the server, then press Refresh.");
        } else {
            for (String row : rows) {
                if (row == null)
                    continue;
                String[] p = row.split("\u001f", 3);
                if (p.length < 3)
                    continue;
                try {
                    out.append(String.format(Locale.US, "%3d %8d %7d ms\n", Integer.parseInt(p[0]),
                            Integer.parseInt(p[1]), Integer.parseInt(p[2])));
                } catch (NumberFormatException ignored) {
                }
            }
        }
        view.setText(out.toString());
    }

    private void showSampScoreboard(boolean request) {
        if (request)
            nativeSampRequestScores();
        if (sampScoreDialog != null && sampScoreDialog.isShowing()) {
            refreshScoreView(sampScoreView);
            return;
        }
        float density = getResources().getDisplayMetrics().density;
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding((int) (12 * density), (int) (8 * density), (int) (12 * density), (int) (8 * density));
        sampScoreView = new TextView(this);
        sampScoreView.setTextSize(13);
        sampScoreView.setTypeface(Typeface.MONOSPACE);
        sampScoreView.setTextColor(Color.WHITE);
        refreshScoreView(sampScoreView);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(sampScoreView);
        box.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                (int) (260 * density)));
        Button refresh = makeDialogButton("Refresh", v -> {
            nativeSampRequestScores();
            sampHandler.postDelayed(() -> refreshScoreView(sampScoreView), 500);
        });
        box.addView(refresh, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        sampScoreDialog = new AlertDialog.Builder(this)
                .setTitle("Players")
                .setView(box)
                .setNegativeButton("Close", null)
                .create();
        sampScoreDialog.setOnDismissListener(d -> {
            sampScoreDialog = null;
            sampScoreView = null;
        });
        sampScoreDialog.show();
        sampHandler.postDelayed(() -> {
            if (sampScoreDialog != null && sampScoreView != null)
                refreshScoreView(sampScoreView);
        }, 600);
    }

    private void showSampLogDialog() {
        if (sampLogDialog != null && sampLogDialog.isShowing())
            return;
        float density = getResources().getDisplayMetrics().density;
        sampLogView = new TextView(this);
        sampLogView.setTextSize(10);
        sampLogView.setTypeface(Typeface.MONOSPACE);
        sampLogView.setTextColor(Color.WHITE);
        sampLogView.setText(sampLogHistory);
        sampLogView.setPadding((int) (8 * density), (int) (6 * density),
                (int) (8 * density), (int) (6 * density));
        ScrollView scroll = new ScrollView(this);
        scroll.addView(sampLogView);
        sampLogDialog = new AlertDialog.Builder(this)
                .setTitle("SA-MP log (also in samp.log and port.log)")
                .setView(scroll)
                .setNegativeButton("Close", null)
                .create();
        sampLogDialog.setOnDismissListener(dialog -> {
            stopSampLogPolling();
            sampLogDialog = null;
        });
        sampLogDialog.show();
        startSampLogPolling();
    }

    private void showSampDebugDialog() {
        if (sampDebugDialog != null && sampDebugDialog.isShowing())
            return;
        float density = getResources().getDisplayMetrics().density;
        sampDebugView = new TextView(this);
        sampDebugView.setTextSize(10);
        sampDebugView.setTypeface(Typeface.MONOSPACE);
        sampDebugView.setTextColor(Color.WHITE);
        sampDebugView.setText(nativeSampGetSyncDebug());
        sampDebugView.setPadding((int) (8 * density), (int) (6 * density),
                (int) (8 * density), (int) (6 * density));
        ScrollView scroll = new ScrollView(this);
        scroll.addView(sampDebugView);
        sampDebugDialog = new AlertDialog.Builder(this)
                .setTitle("SA-MP sync debug (use Log for game-side veh debug)")
                .setView(scroll)
                .setNegativeButton("Close", null)
                .create();
        sampDebugDialog.setOnDismissListener(dialog -> {
            stopSampDebugPolling();
            sampDebugDialog = null;
        });
        sampDebugDialog.show();
        startSampDebugPolling();
    }

    private void startSampDebugPolling() {
        if (sampDebugPolling)
            return;
        sampDebugPolling = true;
        sampHandler.post(sampDebugPoll);
    }

    private void stopSampDebugPolling() {
        sampDebugPolling = false;
        sampHandler.removeCallbacks(sampDebugPoll);
    }

    private void startSampLogPolling() {
        if (sampLogPolling)
            return;
        sampLogPolling = true;
        sampHandler.post(sampLogPoll);
    }

    private void stopSampLogPolling() {
        sampLogPolling = false;
        sampHandler.removeCallbacks(sampLogPoll);
    }

    private static int clampSensitivity(int value) {
        return Math.max(30, Math.min(250, value));
    }

    private void startGyro() {
        if (!resumed || !gyroEnabled || gyroSensorManager == null || gyroSensor == null || gyroRegistered)
            return;
        gyroPitch = gyroYaw = 0f;
        gyroLastTimestamp = 0;
        gyroRotationChecked = 0;
        gyroRotation = displayRotation();
        gyroRemX = gyroRemY = 0f;
        gyroRegistered = gyroSensorManager.registerListener(this, gyroSensor,
                GYRO_SENSOR_PERIOD_US, fpsHandler);
        if (gyroRegistered) {
            gyroFramePosted = false;
            gyroChoreographer.removeFrameCallback(gyroFrame);
        }
    }

    private void stopGyro() {
        if (gyroRegistered) {
            gyroSensorManager.unregisterListener(this);
            gyroRegistered = false;
        }
        gyroFramePosted = false;
        if (gyroChoreographer != null)
            gyroChoreographer.removeFrameCallback(gyroFrame);
        gyroPitch = gyroYaw = 0f;
        gyroRemX = gyroRemY = 0f;
    }

    private void setAiming(boolean value) {
        aiming = value;
        if (value)
            startGyro();
        else
            stopGyro();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        gyroRotation = displayRotation();
        gyroPitch = gyroYaw = 0f;
        gyroRemX = gyroRemY = 0f;
    }

    @SuppressWarnings("deprecation")
    private int displayRotation() {
        return gyroDisplay == null ? Surface.ROTATION_0 : gyroDisplay.getRotation();
    }

    @Override
    public void onSensorChanged(SensorEvent event) {
        if (!aiming || !gyroRegistered || event.sensor.getType() != Sensor.TYPE_GYROSCOPE)
            return;
        if (event.timestamp - gyroRotationChecked > GYRO_ROTATION_CHECK_NS) {
            gyroRotationChecked = event.timestamp;
            int rotation = displayRotation();
            if (rotation != gyroRotation) {
                gyroRotation = rotation;
                gyroPitch = gyroYaw = 0f;
                gyroRemX = gyroRemY = 0f;
            }
        }
        long last = gyroLastTimestamp;
        gyroLastTimestamp = event.timestamp;
        float seconds = (event.timestamp - last) * 1e-9f;
        if (last == 0 || seconds <= 0f || seconds > 0.1f)
            return;
        float turnScreenX, turnScreenY;
        switch (gyroRotation) {
            case Surface.ROTATION_90:
                turnScreenX = -event.values[1];
                turnScreenY = event.values[0];
                break;
            case Surface.ROTATION_270:
                turnScreenX = event.values[1];
                turnScreenY = -event.values[0];
                break;
            case Surface.ROTATION_180:
                turnScreenX = -event.values[0];
                turnScreenY = -event.values[1];
                break;
            case Surface.ROTATION_0:
            default:
                turnScreenX = event.values[0];
                turnScreenY = event.values[1];
                break;
        }
        if (Math.abs(turnScreenX) < GYRO_DEADZONE)
            turnScreenX = 0f;
        if (Math.abs(turnScreenY) < GYRO_DEADZONE)
            turnScreenY = 0f;
        if (turnScreenX == 0f && turnScreenY == 0f)
            return;
        gyroPitch += turnScreenX * seconds;
        gyroYaw += turnScreenY * seconds;
        if (!gyroFramePosted && gyroChoreographer != null) {
            gyroFramePosted = true;
            gyroChoreographer.postFrameCallback(gyroFrame);
        }
    }

    private void sendGyroTurn() {
        float pitch = gyroPitch;
        float yaw = gyroYaw;
        gyroPitch = gyroYaw = 0f;
        float dx = yaw * GYRO_MOUSE_PER_RADIAN * gyroSensitivityX;
        float dy = pitch * GYRO_MOUSE_PER_RADIAN * gyroSensitivityY;
        if (gyroInvertX)
            dx = -dx;
        if (gyroInvertY)
            dy = -dy;
        dx += gyroRemX;
        dy += gyroRemY;
        int ix = (int) dx;
        int iy = (int) dy;
        gyroRemX = dx - ix;
        gyroRemY = dy - iy;
        if (ix != 0 || iy != 0)
            SDLActivity.onNativeMouse(0, 2, ix, iy, true);
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {
    }

    @Override
    protected void onPause() {
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onPause begin finishing=" + isFinishing());
        resumed = false;
        stopSampPolling();
        stopSampLogPolling();
        stopSampDebugPolling();
        if (controls != null)
            controls.releaseAll();
        stopGyro();
        // A finishing activity pauses and then destroys: tell the native side first,
        // so a game thread already waiting on the paused render queue can be released
        // before onDestroy joins SDLThread.
        if (isFinishing()) {
            Diagnostics.logEvent(this, "lifecycle", "GameActivity.onPause finishing -> nativeSetFinishing");
            nativeSetFinishing();
        }
        // Before Android destroys the window's surface: the render thread lets go of
        // the GL context here, and takes the new surface back in onResume. A context
        // still bound to the destroyed surface is what made the game come back black.
        nativeSetPaused(true);
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onPause nativeSetPaused(true) returned");
        fpsHandler.removeCallbacks(fpsTick);
        super.onPause();
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onPause end");
    }

    @Override
    protected void onStop() {
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onStop begin");
        super.onStop();
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onStop end");
    }

    @Override
    protected void onResume() {
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onResume begin");
        super.onResume();
        resumed = true;
        nativeSetPaused(false);
        startSampPolling();
        if (sampLogDialog != null && sampLogDialog.isShowing())
            startSampLogPolling();
        if (sampDebugDialog != null && sampDebugDialog.isShowing())
            startSampDebugPolling();
        if (aiming)
            startGyro();
        if (fpsView != null) {
            fpsHandler.removeCallbacks(fpsTick);
            fpsHandler.postDelayed(fpsTick, 1000);
        }
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onResume end");
    }

    @Override
    protected void onDestroy() {
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onDestroy begin");
        stopGyro();
        fpsHandler.removeCallbacks(fpsTick);
        // Also covers a destroy that did not come from finish() in onPause.
        nativeSetFinishing();
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onDestroy before super.onDestroy()");
        super.onDestroy();
        Diagnostics.logEvent(this, "lifecycle", "GameActivity.onDestroy end");
    }

    /**
     * The game reports where the player is (on foot, driving, in a menu) through
     * SDL_AndroidSendMessage from the port's frame loop, so the on-screen pad can
     * change with it. The constant is SDLActivity's COMMAND_USER + 1.
     */
    @Override
    protected boolean onUnhandledMessage(int command, Object param) {
        if (command == COMMAND_USER + 1 && param instanceof Integer) {
            int state = (Integer) param;
            if (controls != null)
                controls.setGameState((state & 1) != 0, (state & 64) != 0, (state & 2) != 0,
                        (state & 4) != 0, (state & 8) != 0, (state & 16) != 0, (state & 32) != 0);
            setAiming((state & 128) != 0);
            return true;
        }
        // The game reports a failed mission: (failures << 1) | skipAvailable, or
        // 0 when the prompt must go away. See platform/mission_tools.cpp.
        if (command == COMMAND_USER + 2 && param instanceof Integer) {
            int value = (Integer) param;
            if (value == 0)
                dismissMissionDialog();
            else
                showMissionDialog(value >> 1, (value & 1) != 0);
            return true;
        }
        return super.onUnhandledMessage(command, param);
    }

    private void showMissionDialog(int failures, boolean canSkip) {
        dismissMissionDialog();
        if (isFinishing() || isDestroyed())
            return;

        missionDialogAnswered = false;
        String message = failures <= 1
                ? "Retry the mission from its start?"
                : "Failed " + failures + " times. Retry the mission from its start?";

        AlertDialog.Builder builder = new AlertDialog.Builder(this)
                .setTitle("Mission failed")
                .setMessage(message)
                .setCancelable(true)
                .setPositiveButton("Retry", (dialog, which) -> {
                    missionDialogAnswered = true;
                    nativeMissionRetry();
                })
                .setNegativeButton("Not now", (dialog, which) -> {
                    missionDialogAnswered = true;
                    nativeMissionDismiss();
                });
        if (canSkip)
            builder.setNeutralButton("Skip mission", (dialog, which) -> {
                missionDialogAnswered = true;
                nativeMissionSkip();
            });

        missionDialog = builder.create();
        missionDialog.setOnDismissListener(dialog -> {
            if (!missionDialogAnswered)
                nativeMissionDismiss();
            missionDialog = null;
        });
        missionDialog.show();
    }

    private void dismissMissionDialog() {
        if (missionDialog != null) {
            missionDialogAnswered = true;
            missionDialog.dismiss();
            missionDialog = null;
        }
    }

    private static native void nativeSetPaused(boolean paused);

    private static native void nativeSetFinishing();

    private static native int nativeFrameRate();

    private static native void nativeMissionRetry();

    private static native void nativeMissionSkip();

    private static native void nativeMissionDismiss();

    private static native void nativeSampConnect(String host, int port, String nickname, String password);

    private static native void nativeSampDisconnect();

    private static native boolean nativeSampSendChat(String message);

    private static native String nativeSampGetStatus();

    private static native String nativeSampPopChat();

    private static native String nativeSampPopLog();

    private static native String nativeSampGetSyncDebug();

    private static native int nativeSampGetPhase();

    private static native int nativeSampGetClassCount();

    private static native int nativeSampGetSelectedClass();

    private static native boolean nativeSampHasSpawnInfo();

    private static native boolean nativeSampIsSpawned();

    private static native boolean nativeSampRequestClass(int classId);

    private static native boolean nativeSampRequestSpawn();

    private static native boolean nativeSampSendDialogResponse(int dialogId, int response, int listItem, String text);

    private static native boolean nativeSampRequestScores();

    private static native String nativeSampGetDialog();

    private static native String nativeSampGetGameText();

    private static native String[] nativeSampGetTextDraws();

    private static native String[] nativeSampGetScreenLabels();

    private static native String[] nativeSampGetScores();

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (!hasFocus && controls != null)
            controls.releaseAll();
    }

    /**
     * Back pauses the game (Escape, as on the PC) instead of killing it on a
     * stray press; the game's own menu quits it.
     */
    @Override
    public void onBackPressed() {
        if (sampChatBarOpen) {
            closeSampChatInput();
            return;
        }
        SDLActivity.onNativeKeyDown(KeyEvent.KEYCODE_ESCAPE);
        SDLActivity.onNativeKeyUp(KeyEvent.KEYCODE_ESCAPE);
    }
}
