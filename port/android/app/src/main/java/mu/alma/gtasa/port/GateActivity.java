package mu.alma.gtasa.port;

import android.Manifest;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.text.InputType;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Display;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

import mu.alma.gtasa.port.ui.ActionRow;
import mu.alma.gtasa.port.ui.BackdropFrameLayout;
import mu.alma.gtasa.port.ui.ChecklistRow;
import mu.alma.gtasa.port.ui.Icons;
import mu.alma.gtasa.port.ui.InfoRow;
import mu.alma.gtasa.port.ui.LauncherBackgroundView;
import mu.alma.gtasa.port.ui.LauncherButton;
import mu.alma.gtasa.port.ui.LauncherDialog;
import mu.alma.gtasa.port.ui.LauncherEditText;
import mu.alma.gtasa.port.ui.LauncherToast;
import mu.alma.gtasa.port.ui.OptionRow;
import mu.alma.gtasa.port.ui.PathBoxView;
import mu.alma.gtasa.port.ui.PlayButton;
import mu.alma.gtasa.port.ui.SegmentedSelector;
import mu.alma.gtasa.port.ui.SliderView;
import mu.alma.gtasa.port.ui.TabBar;
import mu.alma.gtasa.port.ui.ToggleRow;
import mu.alma.gtasa.port.ui.Ui;
import mu.alma.gtasa.port.ui.ValueRow;

/**
 * The launcher. It checks the player's own game files and storage access, and
 * offers the settings the game cannot show before it starts: the game folder,
 * the resolution, fullscreen, the graphics driver and the on-screen controls.
 * PLAY writes those settings to launcher.conf and starts GameActivity.
 */
public class GateActivity extends Activity {

    private static final int REQUEST_STORAGE = 1;
    private static final int REQUEST_IMPORT_SAVES = 2;
    private static final int REQUEST_ADD_MUSIC = 3;
    private static final String DISCORD_URL = "https://discord.gg/q7F2nTwqey";

    private static final int TAB_MULTIPLAYER = 0;
    private static final int TAB_FILES = 1;
    private static final int TAB_SAVES_MUSIC = 2;
    private static final int TAB_DISPLAY = 3;
    private static final int TAB_GRAPHICS = 4;
    private static final int TAB_AUDIO = 5;
    private static final int TAB_TOUCH = 6;
    private static final int TAB_COMMUNITY = 7;
    private static final int TAB_COUNT = 8;

    private static final String DEFAULT_SAMP_SOURCE = "/storage/emulated/0/GTA-SA";
    private static final String[] SAMP_BASE_DIRS = {"data", "models", "audio", "text", "anim"};
    private static final String[] SAMP_ROOT_FILES = {"stream.ini"};
    private static final String[] SAMP_SKIP_DIRS = {"movies", "saves", "save", "user", "userfiles",
            "modloader", "backup"};
    private static final String[] SAMP_SKIP_EXTS = {".exe", ".dll", ".asi", ".set", ".b", ".cs", ".log",
            ".zip", ".rar", ".7z"};

    private SharedPreferences prefs;

    private String gameFolderPath;
    private int resolutionIndex;
    private boolean fullscreen;
    private boolean fpsCounter;
    private boolean showControls;
    private boolean audio;
    private boolean invertX;
    private boolean invertY;
    private int lookSensitivity;
    private boolean gyroAim;
    private boolean gyroInvertX;
    private boolean gyroInvertY;
    private int gyroSensitivityX;
    private int gyroSensitivityY;
    private int shadowsIndex;

    private boolean filesReady;
    private boolean accessGranted;
    private boolean launching;
    private int currentTab = -1;

    private final List<int[]> resolutions = new ArrayList<int[]>();
    private final List<String> resolutionLabels = new ArrayList<String>();
    private int nativeWidth, nativeHeight;

    private BackdropFrameLayout rootFrame;
    private FrameLayout launcherBackdrop;
    private View backdropScrim;
    private FrameLayout shellHost;
    private TabBar tabBar;
    private HorizontalScrollView tabScroll;
    private FrameLayout leftHost;
    private FrameLayout rightHost;
    private View leftContent;
    private View rightContent;
    private int contentGeneration;
    private PlayButton playButton;
    private LauncherToast toast;

    private PathBoxView pathBox;
    private TextView filesReadyHeader;
    private ChecklistRow checkFiles;
    private ChecklistRow checkStorage;
    private ChecklistRow checkUnmodded;
    private ValueRow resolutionRow;
    private PathBoxView sampPathBox;

    private String sampHost;
    private String sampPortText;
    private String sampNick;
    private String sampPassword;
    private String sampSourcePath;
    private boolean sampFilesReady;
    private boolean preparing;
    private EditText sampHostField;
    private EditText sampPortField;
    private EditText sampNickField;
    private EditText sampPasswordField;
    private ChecklistRow checkSampFiles;
    private ChecklistRow checkSampStorage;
    private TextView sampSetupStatus;
    private LauncherButton prepareButton;

    private final List<LauncherDialog> openDialogs = new ArrayList<LauncherDialog>();

    private TouchLayoutEditorView layoutEditor;
    private FrameLayout editorToolbarHost;
    private LinearLayout editorToolbar;
    private LauncherButton undoButton;
    private LauncherButton redoButton;
    private LauncherButton propsButton;

    private int insetLeft;
    private int insetTop;
    private int insetRight;
    private int insetBottom;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        CrashReporter.install(this);
        Ui.init(this);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setupWindow();

        prefs = getSharedPreferences(LauncherSettings.PREFS, MODE_PRIVATE);
        loadState();
        buildResolutions();
        resolutionIndex = clampResolutionIndex(savedResolutionIndex());

        rootFrame = new BackdropFrameLayout(this);

        launcherBackdrop = new FrameLayout(this);
        rootFrame.addView(launcherBackdrop, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        rootFrame.setBackdrop(launcherBackdrop);

        LauncherBackgroundView background = new LauncherBackgroundView(this);
        launcherBackdrop.addView(background, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        shellHost = new FrameLayout(this);
        launcherBackdrop.addView(shellHost, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        buildShell();

        backdropScrim = new View(this);
        backdropScrim.setBackgroundColor(LauncherDialog.SCRIM);
        backdropScrim.setVisibility(View.GONE);
        launcherBackdrop.addView(backdropScrim, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        toast = new LauncherToast(this);
        FrameLayout.LayoutParams toastLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.START);
        rootFrame.addView(toast, toastLp);

        rootFrame.setOnApplyWindowInsetsListener((v, insets) -> {
            readInsets(insets);
            applyChromeInsets();
            return insets;
        });
        rootFrame.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (r - l != or - ol || b - t != ob - ot)
                applyChromeInsets();
        });

        setContentView(rootFrame);
        getWindow().setBackgroundDrawable(null);
        applyChromeInsets();
        autoDetectGameFolder();
        rootFrame.requestApplyInsets();
        updateStatus();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (launching)
            launching = false;
        Ui.hideSystemBars(getWindow());
        updateStatus();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus)
            Ui.hideSystemBars(getWindow());
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        Ui.hideSystemBars(getWindow());
        if (rootFrame != null)
            rootFrame.requestApplyInsets();
    }

    @Override
    protected void onPause() {
        super.onPause();
        saveSettings();
        if (layoutEditor != null)
            layoutEditor.layout().save(prefs);
        dismissDialogs();
    }

    @Override
    public void onBackPressed() {
        if (!openDialogs.isEmpty()) {
            openDialogs.get(openDialogs.size() - 1).dismiss();
            return;
        }
        if (layoutEditor != null) {
            saveLayoutAndClose();
            return;
        }
        super.onBackPressed();
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (layoutEditor == null && openDialogs.isEmpty()
                && event.getRepeatCount() == 0
                && (keyCode == KeyEvent.KEYCODE_BUTTON_L1
                || keyCode == KeyEvent.KEYCODE_BUTTON_R1)) {
            int direction = keyCode == KeyEvent.KEYCODE_BUTTON_R1 ? 1 : -1;
            int next = Math.max(0, Math.min(TAB_COUNT - 1, currentTab + direction));
            if (next != currentTab)
                tabBar.selectTab(next, true);
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    // ---- window, insets and state ---------------------------------------

    private void setupWindow() {
        Ui.configureFullscreenWindow(getWindow());
    }

    private void readInsets(WindowInsets insets) {
        if (Build.VERSION.SDK_INT >= 30) {
            android.graphics.Insets bars = insets.getInsets(
                    WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            insetLeft = bars.left;
            insetTop = bars.top;
            insetRight = bars.right;
            insetBottom = bars.bottom;
        } else {
            insetLeft = insets.getSystemWindowInsetLeft();
            insetTop = insets.getSystemWindowInsetTop();
            insetRight = insets.getSystemWindowInsetRight();
            insetBottom = insets.getSystemWindowInsetBottom();
            if (Build.VERSION.SDK_INT >= 28) {
                DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout != null) {
                    insetLeft = Math.max(insetLeft, cutout.getSafeInsetLeft());
                    insetTop = Math.max(insetTop, cutout.getSafeInsetTop());
                    insetRight = Math.max(insetRight, cutout.getSafeInsetRight());
                    insetBottom = Math.max(insetBottom, cutout.getSafeInsetBottom());
                }
            }
        }
    }

    private void applyChromeInsets() {
        if (shellHost == null)
            return;
        int width = rootFrame != null ? rootFrame.getWidth() : 0;
        if (width <= 0)
            width = getResources().getDisplayMetrics().widthPixels;
        float density = getResources().getDisplayMetrics().density;
        float widthDp = density > 0f ? width / density : 800f;
        int sideDp = widthDp >= 1200f ? 32 : (widthDp >= 900f ? 28 : 24);
        int side = Ui.dpi(sideDp);
        int maxContent = Ui.dpi(1100f);
        int available = Math.max(0, width - insetLeft - insetRight - side * 2);
        int contentWidth = Math.min(available, maxContent);
        int extra = Math.max(0, available - maxContent) / 2;
        int padLeft = insetLeft + side + extra;
        int padRight = insetRight + side + extra;
        int padTop = insetTop + Ui.dpi(16f);
        int padBottom = insetBottom + Ui.dpi(20f);
        shellHost.setPadding(padLeft, padTop, padRight, padBottom);
        if (editorToolbarHost != null)
            editorToolbarHost.setPadding(padLeft, insetTop + Ui.dpi(8f), padRight, insetBottom);
        if (toast != null) {
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) toast.getLayoutParams();
            lp.leftMargin = padLeft;
            lp.rightMargin = padRight;
            lp.bottomMargin = padBottom;
            lp.gravity = Gravity.BOTTOM | Gravity.START;
            toast.setLayoutParams(lp);
            toast.setMaxWidth(Math.max(Ui.dpi(160f),
                    Math.round(contentWidth * 0.55f)));
        }
    }

    private void loadState() {
        gameFolderPath = prefs.getString(LauncherSettings.KEY_DIR, LauncherSettings.DEFAULT_DIR);
        if (gameFolderPath == null || gameFolderPath.trim().isEmpty())
            gameFolderPath = LauncherSettings.DEFAULT_DIR;
        fullscreen = prefs.getBoolean(LauncherSettings.KEY_FULLSCREEN, true);
        fpsCounter = prefs.getBoolean(LauncherSettings.KEY_FPS, true);
        showControls = prefs.getBoolean(LauncherSettings.KEY_CONTROLS, true);
        audio = prefs.getBoolean(LauncherSettings.KEY_AUDIO, true);
        invertX = prefs.getBoolean(LauncherSettings.KEY_LOOK_INVERT_X, false);
        invertY = prefs.getBoolean(LauncherSettings.KEY_LOOK_INVERT_Y, false);
        lookSensitivity = Math.max(30, Math.min(250,
                prefs.getInt(LauncherSettings.KEY_LOOK_SENSITIVITY, 100)));
        gyroAim = prefs.getBoolean(LauncherSettings.KEY_GYRO, false);
        gyroInvertX = prefs.getBoolean(LauncherSettings.KEY_GYRO_INVERT_X, false);
        gyroInvertY = prefs.getBoolean(LauncherSettings.KEY_GYRO_INVERT_Y, false);
        gyroSensitivityX = Math.max(30, Math.min(250,
                prefs.getInt(LauncherSettings.KEY_GYRO_SENSITIVITY_X, 100)));
        gyroSensitivityY = Math.max(30, Math.min(250,
                prefs.getInt(LauncherSettings.KEY_GYRO_SENSITIVITY_Y, 100)));
        shadowsIndex = shadowsIndex(prefs.getString(LauncherSettings.KEY_SHADOWS,
                LauncherSettings.DEFAULT_SHADOWS));
        sampHost = prefs.getString(LauncherSettings.KEY_SAMP_HOST, "");
        sampPortText = String.valueOf(prefs.getInt(LauncherSettings.KEY_SAMP_PORT, 7777));
        sampNick = prefs.getString(LauncherSettings.KEY_SAMP_NICK, "Player");
        sampPassword = "";
        sampSourcePath = prefs.getString(LauncherSettings.KEY_SAMP_SOURCE, DEFAULT_SAMP_SOURCE);
        if (sampSourcePath == null || sampSourcePath.trim().isEmpty())
            sampSourcePath = DEFAULT_SAMP_SOURCE;
    }

    private void refreshStateFields() {
        filesReady = gameFilesPresent(currentDir());
        sampFilesReady = sampFilesPresent(currentDir());
        accessGranted = hasStorageAccess();
    }

    private void updateStatus() {
        refreshStateFields();
        updateFilesUi();
        updatePlayState();
    }

    private void updateFilesUi() {
        if (pathBox != null)
            pathBox.setPath(currentDir().getAbsolutePath());
        if (sampPathBox != null)
            sampPathBox.setPath(currentDir().getAbsolutePath());
        if (prepareButton != null)
            prepareButton.setEnabled(accessGranted && !preparing);
        boolean ready = filesReady && accessGranted;
        if (filesReadyHeader != null) {
            filesReadyHeader.setText(ready ? "READY TO PLAY" : "SETUP REQUIRED");
            filesReadyHeader.setTextColor(ready ? Ui.ACCENT_HEADER
                    : (!filesReady ? Ui.STATUS_ERROR : Ui.STATUS_WARNING));
        }
        if (checkFiles != null) {
            checkFiles.setState(filesReady ? ChecklistRow.STATE_SUCCESS : ChecklistRow.STATE_ERROR,
                    filesReady ? "Game files found" : "Game files not found");
            checkFiles.setActionable(!filesReady);
        }
        if (checkStorage != null) {
            checkStorage.setState(accessGranted ? ChecklistRow.STATE_SUCCESS
                            : ChecklistRow.STATE_ERROR,
                    accessGranted ? "Storage access granted" : "Storage access needed");
            checkStorage.setActionable(!accessGranted);
        }
        if (checkUnmodded != null) {
            checkUnmodded.setState(ChecklistRow.STATE_SUCCESS, "Unmodded, modloader removed");
            checkUnmodded.setActionable(false);
        }
        if (checkSampFiles != null) {
            checkSampFiles.setState(sampFilesReady ? ChecklistRow.STATE_SUCCESS
                            : ChecklistRow.STATE_ERROR,
                    sampFilesReady ? "SA-MP files found" : "SA-MP files not found");
            checkSampFiles.setActionable(!sampFilesReady);
        }
        if (checkSampStorage != null) {
            checkSampStorage.setState(accessGranted ? ChecklistRow.STATE_SUCCESS
                            : ChecklistRow.STATE_ERROR,
                    accessGranted ? "Storage access granted" : "Storage access needed");
            checkSampStorage.setActionable(!accessGranted);
        }
        if (sampSetupStatus != null && !preparing)
            sampSetupStatus.setText(sampSetupStatusText());
    }

    private String sampSetupStatusText() {
        if (!accessGranted)
            return "Storage access is needed first.";
        if (!filesReady)
            return "Game files are needed. Prepare the clean SA-MP folder.";
        if (!sampFilesReady)
            return "SA-MP files are missing in " + new File(currentDir(), "SAMP").getAbsolutePath();
        return "Ready: SA-MP files are in " + new File(currentDir(), "SAMP").getAbsolutePath();
    }

    private void updatePlayState() {
        if (playButton == null)
            return;
        if (launching) {
            playButton.setEnabled(true);
            playButton.setLoading(true);
        } else {
            playButton.setLoading(false);
            playButton.setEnabled(filesReady && accessGranted && sampFilesReady);
        }
    }

    private void toast(String message) {
        if (toast != null)
            toast.show(message, false);
    }

    private void toastLong(String message) {
        if (toast != null)
            toast.show(message, true);
    }

    private void showDialog(LauncherDialog dialog) {
        openDialogs.add(dialog);
        boolean bakeScrim = layoutEditor == null || layoutEditor.getParent() == null;
        dialog.setScrimBaked(bakeScrim);
        if (bakeScrim) {
            backdropScrim.setVisibility(View.VISIBLE);
            launcherBackdrop.setLayerType(View.LAYER_TYPE_HARDWARE, null);
        }
        dialog.setOnDismissListener(() -> {
            openDialogs.remove(dialog);
            rootFrame.setExclusion(openDialogs.isEmpty()
                    ? null : openDialogs.get(openDialogs.size() - 1).getPanel());
            if (openDialogs.isEmpty() && bakeScrim) {
                backdropScrim.setVisibility(View.GONE);
                launcherBackdrop.setLayerType(View.LAYER_TYPE_NONE, null);
            }
            Ui.hideSystemBars(getWindow());
            if (resolutionRow != null) {
                resolutionRow.setPressed(false);
                resolutionRow.clearFocus();
                resolutionRow.invalidate();
                resolutionRow.postInvalidateOnAnimation();
            }
            if (rootFrame != null) {
                rootFrame.invalidate();
                rootFrame.postInvalidateOnAnimation();
            }
        });
        dialog.setOverlayHost(rootFrame);
        dialog.show();
        rootFrame.setExclusion(dialog.getPanel());
    }

    private void dismissDialogs() {
        List<LauncherDialog> copy = new ArrayList<LauncherDialog>(openDialogs);
        openDialogs.clear();
        for (LauncherDialog dialog : copy)
            dialog.dismiss();
    }

    // ---- shell and tabs --------------------------------------------------

    private void buildShell() {
        LinearLayout shell = new LinearLayout(this);
        shell.setOrientation(LinearLayout.VERTICAL);
        shellHost.addView(shell, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        tabBar = new TabBar(this);
        tabBar.addTab("MULTIPLAYER");
        tabBar.addTab("FILES");
        tabBar.addTab("SAVES & MUSIC");
        tabBar.addTab("DISPLAY");
        tabBar.addTab("GRAPHICS");
        tabBar.addTab("AUDIO");
        tabBar.addTab("TOUCH CONTROLS");
        tabBar.addTab("COMMUNITY");
        tabScroll = new HorizontalScrollView(this);
        tabScroll.setHorizontalScrollBarEnabled(false);
        tabScroll.setVerticalScrollBarEnabled(false);
        tabScroll.setFillViewport(true);
        tabScroll.setOverScrollMode(View.OVER_SCROLL_NEVER);
        tabScroll.setClipToPadding(false);
        tabScroll.addView(tabBar, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        shell.addView(tabScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Ui.dpi(48f)));

        View horizontalDivider = new View(this);
        horizontalDivider.setBackgroundColor(Ui.DIVIDER);
        LinearLayout.LayoutParams hdLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, Ui.dpi(1f)));
        hdLp.topMargin = Ui.dpi(12f);
        shell.addView(horizontalDivider, hdLp);

        LinearLayout bodyRow = new LinearLayout(this);
        bodyRow.setOrientation(LinearLayout.HORIZONTAL);
        shell.addView(bodyRow, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        FrameLayout leftColumn = new FrameLayout(this);
        LinearLayout.LayoutParams leftLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.61f);
        leftLp.setMarginEnd(Ui.dpi(20f));
        bodyRow.addView(leftColumn, leftLp);
        leftHost = new FrameLayout(this);
        leftColumn.addView(leftHost, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        View verticalDivider = new View(this);
        verticalDivider.setBackgroundColor(Ui.DIVIDER);
        LinearLayout.LayoutParams vdLp = new LinearLayout.LayoutParams(
                Math.max(1, Ui.dpi(1f)), ViewGroup.LayoutParams.MATCH_PARENT);
        vdLp.topMargin = Ui.dpi(12f);
        bodyRow.addView(verticalDivider, vdLp);

        LinearLayout rightColumn = new LinearLayout(this);
        rightColumn.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams rightLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.39f);
        rightLp.setMarginStart(Ui.dpi(20f));
        bodyRow.addView(rightColumn, rightLp);

        rightHost = new FrameLayout(this);
        rightColumn.addView(rightHost, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        playButton = new PlayButton(this);
        playButton.setOnClickListener(v -> startGame());
        LinearLayout.LayoutParams playLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.round(Ui.playHeight()));
        playLp.topMargin = Ui.dpi(16f);
        rightColumn.addView(playButton, playLp);

        tabBar.setOnTabSelectedListener(this::switchTab);
        tabBar.selectTab(TAB_MULTIPLAYER, false);
        installTab(TAB_MULTIPLAYER, false);
    }

    private void switchTab(int index) {
        if (index == currentTab)
            return;
        installTab(index, true);
    }

    private void installTab(int tab, boolean animate) {
        readSampFields();
        currentTab = tab;
        clearTabFields();
        refreshStateFields();
        View newLeft = buildLeftContent(tab);
        View newRight = buildRightContent(tab);
        final int generation = ++contentGeneration;
        if (animate) {
            transitionContent(leftHost, newLeft, tab, generation);
            transitionContent(rightHost, newRight, tab, generation);
        } else {
            replaceContentImmediately(leftHost, newLeft);
            replaceContentImmediately(rightHost, newRight);
        }
        leftContent = newLeft;
        rightContent = newRight;
        updateFilesUi();
        updatePlayState();
        if (tabBar != null)
            tabBar.selectTab(tab, false);
    }

    private void clearTabFields() {
        pathBox = null;
        filesReadyHeader = null;
        checkFiles = null;
        checkStorage = null;
        checkUnmodded = null;
        resolutionRow = null;
        sampPathBox = null;
        sampHostField = null;
        sampPortField = null;
        sampNickField = null;
        sampPasswordField = null;
        checkSampFiles = null;
        checkSampStorage = null;
        sampSetupStatus = null;
        prepareButton = null;
    }

    private FrameLayout.LayoutParams fill() {
        return new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }

    private void replaceContentImmediately(FrameLayout host, View newView) {
        for (int i = 0; i < host.getChildCount(); i++)
            host.getChildAt(i).animate().cancel();
        host.removeAllViews();
        newView.setAlpha(1f);
        host.addView(newView, fill());
    }

    private void transitionContent(final FrameLayout host, final View newView, final int tab,
                                   final int generation) {
        View oldView = host.getChildCount() > 0 ? host.getChildAt(0) : null;
        for (int i = host.getChildCount() - 1; i >= 1; i--) {
            View extra = host.getChildAt(i);
            extra.animate().cancel();
            host.removeViewAt(i);
        }
        if (oldView == null) {
            newView.setAlpha(1f);
            host.addView(newView, fill());
            return;
        }
        oldView.animate().cancel();
        final float startAlpha = Math.max(0.05f, oldView.getAlpha());
        oldView.setLayerType(View.LAYER_TYPE_HARDWARE, null);
        oldView.setAlpha(startAlpha);
        oldView.animate().alpha(0f).setDuration(16L).withEndAction(new Runnable() {
            @Override
            public void run() {
                if (generation != contentGeneration)
                    return;
                host.removeView(oldView);
                newView.setLayerType(View.LAYER_TYPE_HARDWARE, null);
                newView.setAlpha(0f);
                host.addView(newView, fill());
                newView.animate().alpha(1f).setDuration(42L).withEndAction(new Runnable() {
                    @Override
                    public void run() {
                        if (generation != contentGeneration)
                            return;
                        newView.setAlpha(1f);
                        newView.setLayerType(View.LAYER_TYPE_NONE, null);
                    }
                }).start();
            }
        }).start();
    }

    private LinearLayout newColumnContent() {
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(0, Ui.dpi(14f), 0, Ui.dpi(16f));
        return content;
    }

    private View wrapInScroll(LinearLayout content) {
        ScrollView scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        scroll.setOverScrollMode(View.OVER_SCROLL_NEVER);
        scroll.setFillViewport(false);
        scroll.setClipToPadding(false);
        scroll.addView(content, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return scroll;
    }

    private LinearLayout.LayoutParams matchWrap() {
        return new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    private TextView sectionLabel(String text, int color) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(color);
        view.setTypeface(Ui.SANS_BOLD);
        view.setTextSize(TypedValue.COMPLEX_UNIT_PX, Ui.sp(13.5f));
        view.setLetterSpacing(0.06f);
        view.setIncludeFontPadding(false);
        return view;
    }

    private void addSectionHeader(LinearLayout parent, String title, int topDp, int bottomDp,
                                  int color) {
        TextView view = sectionLabel(title, color);
        LinearLayout.LayoutParams lp = matchWrap();
        lp.topMargin = Ui.dpi(topDp);
        lp.bottomMargin = Ui.dpi(bottomDp);
        parent.addView(view, lp);
    }

    private TextView rowTitle(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(Ui.TEXT_PRIMARY);
        view.setTypeface(Ui.SANS_SEMIBOLD);
        view.setTextSize(TypedValue.COMPLEX_UNIT_PX, Ui.sp(16.5f));
        view.setIncludeFontPadding(false);
        return view;
    }

    private TextView rowSubtitle(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(Ui.TEXT_MUTED);
        view.setTypeface(Ui.SANS_REGULAR);
        view.setTextSize(TypedValue.COMPLEX_UNIT_PX, Ui.sp(13f));
        view.setIncludeFontPadding(false);
        return view;
    }

    private TextView footnote(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(Ui.TEXT_FOOTNOTE);
        view.setTypeface(Ui.SANS_REGULAR);
        view.setTextSize(TypedValue.COMPLEX_UNIT_PX, Ui.sp(12.5f));
        view.setIncludeFontPadding(false);
        view.setLineSpacing(Ui.dp(2f), 1.22f);
        return view;
    }

    private void addActionRow(LinearLayout parent, Icons.Icon icon, String title, String subtitle,
                              Runnable action) {
        ActionRow row = new ActionRow(this, icon, title, subtitle);
        row.setOnClickListener(v -> action.run());
        parent.addView(row, matchWrap());
    }

    private void addToggleRow(LinearLayout parent, String title, String subtitle, boolean checked,
                              ToggleRow.OnCheckedChangeListener listener) {
        ToggleRow row = new ToggleRow(this, title, subtitle, checked);
        row.setOnCheckedChangeListener(listener);
        parent.addView(row, matchWrap());
    }

    private View buildLeftContent(int tab) {
        LinearLayout content = newColumnContent();
        switch (tab) {
            case TAB_MULTIPLAYER:
                buildMultiplayerLeft(content);
                break;
            case TAB_FILES:
                buildFilesLeft(content);
                break;
            case TAB_SAVES_MUSIC:
                buildSavesLeft(content);
                break;
            case TAB_DISPLAY:
                buildDisplayLeft(content);
                break;
            case TAB_GRAPHICS:
                buildGraphicsLeft(content);
                break;
            case TAB_AUDIO:
                buildAudioLeft(content);
                break;
            case TAB_TOUCH:
                buildTouchLeft(content);
                break;
            case TAB_COMMUNITY:
                buildCommunityLeft(content);
                break;
            default:
                break;
        }
        return wrapInScroll(content);
    }

    private View buildRightContent(int tab) {
        LinearLayout content = newColumnContent();
        switch (tab) {
            case TAB_MULTIPLAYER:
                buildMultiplayerRight(content);
                break;
            case TAB_FILES:
                buildFilesRight(content);
                break;
            case TAB_SAVES_MUSIC:
                buildSavesRight(content);
                break;
            case TAB_DISPLAY:
                buildDisplayRight(content);
                break;
            case TAB_GRAPHICS:
                buildGraphicsRight(content);
                break;
            case TAB_AUDIO:
                buildAudioRight(content);
                break;
            case TAB_TOUCH:
                buildTouchRight(content);
                break;
            case TAB_COMMUNITY:
                buildCommunityRight(content);
                break;
            default:
                break;
        }
        return wrapInScroll(content);
    }

    // ---- tab: MULTIPLAYER ------------------------------------------------

    private void readSampFields() {
        if (sampHostField != null)
            sampHost = sampHostField.getText().toString().trim();
        if (sampPortField != null)
            sampPortText = sampPortField.getText().toString().trim();
        if (sampNickField != null)
            sampNick = sampNickField.getText().toString().trim();
        if (sampPasswordField != null)
            sampPassword = sampPasswordField.getText().toString();
    }

    private EditText addSampField(LinearLayout content, String label, String value, String hint,
                                  int inputType) {
        TextView caption = rowSubtitle(label);
        LinearLayout.LayoutParams captionLp = matchWrap();
        captionLp.topMargin = Ui.dpi(12f);
        captionLp.bottomMargin = Ui.dpi(5f);
        content.addView(caption, captionLp);

        LauncherEditText field = new LauncherEditText(this);
        field.setHint(hint);
        field.setText(value == null ? "" : value);
        field.setInputType(inputType);
        content.addView(field, matchWrap());
        return field;
    }

    private void buildMultiplayerLeft(LinearLayout content) {
        addSectionHeader(content, "SA-MP SERVER", 0, 8, Ui.ACCENT_HEADER);
        sampHostField = addSampField(content, "Server address", sampHost, "IP or host name",
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        sampPortField = addSampField(content, "Port", sampPortText, "7777",
                InputType.TYPE_CLASS_NUMBER);
        sampNickField = addSampField(content, "Nickname", sampNick, "Player",
                InputType.TYPE_CLASS_TEXT);
        sampPasswordField = addSampField(content, "Join password (optional)", "",
                "Leave empty for open servers",
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);

        TextView note = footnote(
                "The join password is only for a server that asks for a password before you connect. "
                        + "It is not saved. The in-game login dialog asks for its own password "
                        + "(for example, the test server asks for 'test' after you join).");
        LinearLayout.LayoutParams lp = matchWrap();
        lp.topMargin = Ui.dpi(10f);
        content.addView(note, lp);

        TextView startNote = footnote("Tap PLAY to start the game and join this server.");
        LinearLayout.LayoutParams sp = matchWrap();
        sp.topMargin = Ui.dpi(16f);
        content.addView(startNote, sp);
    }

    private void buildMultiplayerRight(LinearLayout content) {
        addSectionHeader(content, "SA-MP FOLDER", 0, 12, Ui.ACCENT_HEADER);
        sampPathBox = new PathBoxView(this);
        sampPathBox.setPath(currentDir().getAbsolutePath());
        sampPathBox.setOnClickListener(v -> showPathDialog());
        LinearLayout.LayoutParams pathLp = matchWrap();
        pathLp.bottomMargin = Ui.dpi(12f);
        content.addView(sampPathBox, pathLp);

        checkSampFiles = new ChecklistRow(this, "SA-MP files found");
        checkSampFiles.setOnClickListener(v -> {
            if (!sampFilesReady)
                confirmPrepareSamp();
        });
        content.addView(checkSampFiles, matchWrap());

        checkSampStorage = new ChecklistRow(this, "Storage access granted");
        checkSampStorage.setOnClickListener(v -> {
            if (!accessGranted)
                requestStorageAccess();
        });
        LinearLayout.LayoutParams sp = matchWrap();
        sp.topMargin = Ui.dpi(12f);
        content.addView(checkSampStorage, sp);

        prepareButton = new LauncherButton(this);
        prepareButton.setStyle(LauncherButton.STYLE_SECONDARY);
        prepareButton.setLabel("Prepare clean SA-MP folder");
        prepareButton.setOnClickListener(v -> confirmPrepareSamp());
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Ui.dpi(48f));
        bp.topMargin = Ui.dpi(16f);
        content.addView(prepareButton, bp);

        sampSetupStatus = footnote(sampSetupStatusText());
        LinearLayout.LayoutParams stp = matchWrap();
        stp.topMargin = Ui.dpi(10f);
        content.addView(sampSetupStatus, stp);

        TextView note = footnote(
                "Prepare copies the base files from your GTA-SA folder into the clean folder "
                        + "above. It copies data, models, audio, text, anim, SAMP and stream.ini only. "
                        + "Movies, saves, user files and PC program files are left out.");
        LinearLayout.LayoutParams lp = matchWrap();
        lp.topMargin = Ui.dpi(16f);
        content.addView(note, lp);
    }

    // ---- tab: FILES ------------------------------------------------------

    private void buildFilesLeft(LinearLayout content) {
        addSectionHeader(content, "GAME FOLDER", 0, 12, Ui.ACCENT_HEADER);
        pathBox = new PathBoxView(this);
        pathBox.setPath(currentDir().getAbsolutePath());
        pathBox.setOnClickListener(v -> showPathDialog());
        LinearLayout.LayoutParams pathLp = matchWrap();
        pathLp.bottomMargin = Ui.dpi(14f);
        content.addView(pathBox, pathLp);

        addActionRow(content, Icons.Icon.FOLDER, "Choose folder",
                "Pick the game folder yourself", this::showFolderPicker);
        addActionRow(content, Icons.Icon.SEARCH, "Find automatically",
                "Search this phone for the game files", () -> {
                    if (!autoDetectGameFolder())
                        toastLong("No game folder found. Tap Choose folder and pick the folder "
                                + "that contains models/ and data/.");
                    updateStatus();
                });
        addActionRow(content, Icons.Icon.REFRESH, "Recheck files",
                "Scan the current folder again", this::updateStatus);
    }

    private void buildFilesRight(LinearLayout content) {
        filesReadyHeader = sectionLabel("READY TO PLAY", Ui.ACCENT_HEADER);
        LinearLayout.LayoutParams hp = matchWrap();
        hp.bottomMargin = Ui.dpi(12f);
        content.addView(filesReadyHeader, hp);

        checkFiles = new ChecklistRow(this, "Game files found");
        checkFiles.setOnClickListener(v -> {
            if (!filesReady)
                showFolderPicker();
        });
        content.addView(checkFiles, matchWrap());

        checkStorage = new ChecklistRow(this, "Storage access granted");
        checkStorage.setOnClickListener(v -> {
            if (!accessGranted)
                requestStorageAccess();
        });
        LinearLayout.LayoutParams sp = matchWrap();
        sp.topMargin = Ui.dpi(12f);
        content.addView(checkStorage, sp);

        checkUnmodded = new ChecklistRow(this, "Unmodded, modloader removed");
        checkUnmodded.setActionable(false);
        LinearLayout.LayoutParams up = matchWrap();
        up.topMargin = Ui.dpi(12f);
        content.addView(checkUnmodded, up);

        TextView footnote = footnote(
                "Uses your own copy of GTA San Andreas v1.0.\nThe APK ships no game files.");
        LinearLayout.LayoutParams fp = matchWrap();
        fp.topMargin = Ui.dpi(24f);
        content.addView(footnote, fp);
    }

    // ---- tab: SAVES & MUSIC ----------------------------------------------

    private void buildSavesLeft(LinearLayout content) {
        addSectionHeader(content, "SAVE FILES", 0, 8, Ui.ACCENT_HEADER);
        addActionRow(content, Icons.Icon.FOLDER, "Save folder",
                "Open the folder that holds your saves", this::showSaveFolder);
        addActionRow(content, Icons.Icon.DOWNLOAD, "Import saves",
                "Bring saves into the game", this::importSaves);
        addActionRow(content, Icons.Icon.UPLOAD, "Export saves",
                "Copy your saves out as a backup", this::exportSaves);
    }

    private void buildSavesRight(LinearLayout content) {
        addSectionHeader(content, "MUSIC (USER TRACKS)", 0, 8, Ui.ACCENT_HEADER);
        addActionRow(content, Icons.Icon.PLUS, "Add music",
                "Add your own tracks", this::addMusic);
        addActionRow(content, Icons.Icon.FOLDER, "Music folder",
                "Open your user tracks", this::showMusicFolder);
    }

    // ---- tab: DISPLAY ----------------------------------------------------

    private void buildDisplayLeft(LinearLayout content) {
        addSectionHeader(content, "DISPLAY", 0, 8, Ui.ACCENT_HEADER);
        resolutionRow = new ValueRow(this, "Resolution",
                "Output size for the next launch", resolutionSizeText());
        resolutionRow.setOnClickListener(v -> showResolutionDialog());
        content.addView(resolutionRow, matchWrap());
        addToggleRow(content, "Fullscreen", "Fill the display when the game starts", fullscreen,
                (row, checked) -> fullscreen = checked);
        addToggleRow(content, "FPS counter", "Show frame rate while playing", fpsCounter,
                (row, checked) -> fpsCounter = checked);
    }

    private void buildDisplayRight(LinearLayout content) {
        addSectionHeader(content, "DISPLAY INFO", 0, 8, Ui.ACCENT_HEADER);
        content.addView(new InfoRow(this, "Native display", "Physical screen size",
                nativeWidth + " x " + nativeHeight), matchWrap());
        content.addView(new InfoRow(this, "Graphics driver",
                "System driver, no Vulkan", "OpenGL ES 2"), matchWrap());
        TextView note = footnote(
                "Resolution and fullscreen changes are applied the next time you tap Play.");
        LinearLayout.LayoutParams lp = matchWrap();
        lp.topMargin = Ui.dpi(20f);
        content.addView(note, lp);
    }

    // ---- tab: GRAPHICS ---------------------------------------------------

    private void buildGraphicsLeft(LinearLayout content) {
        addSectionHeader(content, "GRAPHICS", 0, 8, Ui.ACCENT_HEADER);
        content.addView(new InfoRow(this, "Driver", "OpenGL ES 2 (system driver)", "GLES2"),
                matchWrap());

        LinearLayout segmentBox = new LinearLayout(this);
        segmentBox.setOrientation(LinearLayout.VERTICAL);
        int padH = Ui.dpi(16f);
        segmentBox.setPadding(padH, Ui.dpi(12f), padH, Ui.dpi(12f));
        segmentBox.addView(rowTitle("Shadows"), matchWrap());
        TextView subtitle = rowSubtitle("Ground shadow quality and update rate");
        LinearLayout.LayoutParams subtitleLp = matchWrap();
        subtitleLp.topMargin = Ui.dpi(3f);
        segmentBox.addView(subtitle, subtitleLp);
        String[] labels = {"LOW (DEFAULT)", "OFF", "HIGH"};
        SegmentedSelector selector = new SegmentedSelector(this, labels, shadowsIndex);
        LinearLayout.LayoutParams selectorLp = matchWrap();
        selectorLp.topMargin = Ui.dpi(10f);
        segmentBox.addView(selector, selectorLp);
        selector.setOnSelectedListener(index -> shadowsIndex = index);
        content.addView(segmentBox, matchWrap());

        View divider = new View(this);
        divider.setBackgroundColor(Ui.DIVIDER);
        content.addView(divider, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, Ui.dpi(1f))));
    }

    private void buildGraphicsRight(LinearLayout content) {
        addSectionHeader(content, "RENDERER", 0, 8, Ui.ACCENT_HEADER);
        content.addView(footnote(
                "This build carries the GL ES 2 renderer. Vulkan is not compiled in."),
                matchWrap());
        addSectionHeader(content, "SHADOWS", 22, 8, Ui.ACCENT_HEADER);
        content.addView(footnote(
                "Low draws the object, tree and light shadows but skips the map's baked ones, "
                        + "keeps 8 real-time casters instead of 16 and updates them every other "
                        + "frame. Off removes ground shadows entirely for the most frames; High "
                        + "is the PC path."), matchWrap());
    }

    // ---- tab: AUDIO ------------------------------------------------------

    private void buildAudioLeft(LinearLayout content) {
        addSectionHeader(content, "AUDIO", 0, 8, Ui.ACCENT_HEADER);
        addToggleRow(content, "Sound", "Game audio output", audio,
                (row, checked) -> audio = checked);
    }

    private void buildAudioRight(LinearLayout content) {
        addSectionHeader(content, "TROUBLESHOOTING", 0, 8, Ui.ACCENT_HEADER);
        content.addView(footnote(
                "Turn Sound off if the game freezes while a cutscene or the radio loads: the "
                        + "audio engine then runs silently instead of waiting on the output."),
                matchWrap());
    }

    // ---- tab: TOUCH CONTROLS ---------------------------------------------

    private void buildTouchLeft(LinearLayout content) {
        addSectionHeader(content, "TOUCH CONTROLS", 0, 8, Ui.ACCENT_HEADER);
        addToggleRow(content, "On-screen controls", "Draw touch controls over the game",
                showControls, (row, checked) -> showControls = checked);
        SliderView sensitivity = new SliderView(this, "Screen touch sensitivity",
                "Camera drag speed when touching the screen", 30, 250, lookSensitivity, 1, "%");
        sensitivity.setOnValueChangedListener((view, value) -> lookSensitivity = value);
        content.addView(sensitivity, matchWrap());
        addToggleRow(content, "Invert camera left/right", "Reverse horizontal camera drag",
                invertX, (row, checked) -> invertX = checked);
        addToggleRow(content, "Invert camera up/down", "Reverse vertical camera drag",
                invertY, (row, checked) -> invertY = checked);

        addSectionHeader(content, "GYROSCOPE AIM", 20, 8, Ui.ACCENT_HEADER);
        addToggleRow(content, "Gyro aiming", "Tilt the phone to aim while holding aim",
                gyroAim, (row, checked) -> gyroAim = checked);
        SliderView gyroX = new SliderView(this, "Gyro horizontal sensitivity",
                "Turn speed for tilting left or right", 30, 250, gyroSensitivityX, 1, "%");
        gyroX.setOnValueChangedListener((view, value) -> gyroSensitivityX = value);
        content.addView(gyroX, matchWrap());
        SliderView gyroY = new SliderView(this, "Gyro vertical sensitivity",
                "Turn speed for tilting up or down", 30, 250, gyroSensitivityY, 1, "%");
        gyroY.setOnValueChangedListener((view, value) -> gyroSensitivityY = value);
        content.addView(gyroY, matchWrap());
        addToggleRow(content, "Invert gyro left/right", "Reverse horizontal gyro aim",
                gyroInvertX, (row, checked) -> gyroInvertX = checked);
        addToggleRow(content, "Invert gyro up/down", "Reverse vertical gyro aim",
                gyroInvertY, (row, checked) -> gyroInvertY = checked);
    }

    private void buildTouchRight(LinearLayout content) {
        addSectionHeader(content, "LAYOUT EDITOR", 0, 10, Ui.ACCENT_HEADER);
        LauncherButton editLayout = new LauncherButton(this);
        editLayout.setStyle(LauncherButton.STYLE_SECONDARY);
        editLayout.setLabel("Edit Layout");
        editLayout.setOnClickListener(v -> showLayoutEditor());
        content.addView(editLayout, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Ui.dpi(48f)));

        TextView layoutNote = footnote(
                "Open the layout editor to drag, resize, fade or hide each control, and to add "
                        + "the optional D-pad. The saved layout is used by the game the next time "
                        + "it starts.");
        LinearLayout.LayoutParams lp = matchWrap();
        lp.topMargin = Ui.dpi(12f);
        content.addView(layoutNote, lp);

        addSectionHeader(content, "CONTROLS", 20, 8, Ui.ACCENT_HEADER);
        content.addView(footnote(
                "Touch the joystick's half of the screen to move. Drag on the other half to "
                        + "turn the camera. Cross fires or accelerates, Square sprints or brakes, "
                        + "Triangle jumps or pulls the handbrake, Circle enters or exits. L1/L2 "
                        + "and R1/R2 are the shoulders, Start pauses, Select changes the camera. "
                        + "The joystick also navigates menus and answers conversations (right = "
                        + "yes, left = no). Move buttons with Edit Layout; the optional D-pad "
                        + "can be added there. A paired controller works too."), matchWrap());
    }

    // ---- tab: COMMUNITY --------------------------------------------------

    private void buildCommunityLeft(LinearLayout content) {
        addSectionHeader(content, "COMMUNITY", 0, 8, Ui.ACCENT_HEADER);
        addActionRow(content, Icons.Icon.CHAT, "Join the official Discord",
                "Updates, new builds and support", this::openDiscord);
        addActionRow(content, Icons.Icon.FILE_TEXT, "Copy log (port.log)",
                "Copy the latest game log to the clipboard", this::copyLog);
    }

    private void buildCommunityRight(LinearLayout content) {
        addSectionHeader(content, "ABOUT", 0, 8, Ui.ACCENT_HEADER);
        content.addView(new InfoRow(this, "Build", null, installedVersion()), matchWrap());
        content.addView(new InfoRow(this, "Renderer", null, "OpenGL ES 2"), matchWrap());
        TextView about = footnote(
                "Uses your own copy of GTA San Andreas v1.0. The APK ships no game files."
                        + "\n\nSupport and updates: discord.gg/q7F2nTwqey");
        LinearLayout.LayoutParams lp = matchWrap();
        lp.topMargin = Ui.dpi(20f);
        content.addView(about, lp);
    }

    // ---- resolutions and dialogs ----------------------------------------

    private void buildResolutions() {
        Display display = getWindowManager().getDefaultDisplay();
        DisplayMetrics metrics = new DisplayMetrics();
        display.getRealMetrics(metrics);
        nativeWidth = Math.max(metrics.widthPixels, metrics.heightPixels);
        nativeHeight = Math.min(metrics.widthPixels, metrics.heightPixels);

        Set<String> seen = new HashSet<String>();
        addResolution(nativeWidth, nativeHeight, "Native", seen);

        List<int[]> extra = new ArrayList<int[]>();
        if (Build.VERSION.SDK_INT >= 23) {
            try {
                for (Display.Mode mode : display.getSupportedModes()) {
                    int w = Math.max(mode.getPhysicalWidth(), mode.getPhysicalHeight());
                    int h = Math.min(mode.getPhysicalWidth(), mode.getPhysicalHeight());
                    extra.add(new int[]{w, h});
                }
            } catch (Exception ignored) {
                // some drivers report none
            }
        }
        int[][] common = {
                {1920, 1080}, {1600, 900}, {1366, 768}, {1280, 720}, {1280, 800},
                {1024, 768}, {960, 540}, {800, 600},
        };
        for (int[] size : common)
            extra.add(size);

        Collections.sort(extra, (a, b) -> {
            if (a[0] != b[0])
                return b[0] - a[0];
            return b[1] - a[1];
        });
        for (int[] size : extra)
            addResolution(size[0], size[1], null, seen);

        if (resolutions.isEmpty()) {
            resolutions.add(new int[]{nativeWidth, nativeHeight});
            resolutionLabels.add("Native (" + nativeWidth + " x " + nativeHeight + ")");
        }
    }

    private void addResolution(int w, int h, String prefix, Set<String> seen) {
        if (w < 640 || h < 480 || w > nativeWidth || h > nativeHeight)
            return;
        String value = w + "x" + h;
        if (!seen.add(value))
            return;
        resolutions.add(new int[]{w, h});
        resolutionLabels.add(prefix == null ? w + " x " + h : prefix + " (" + w + " x " + h + ")");
    }

    private int savedResolutionIndex() {
        String saved = prefs.getString(LauncherSettings.KEY_RESOLUTION, "");
        for (int i = 0; i < resolutions.size(); i++) {
            int[] size = resolutions.get(i);
            if (saved.equals(size[0] + "x" + size[1]))
                return i;
        }
        return 0;
    }

    private int clampResolutionIndex(int index) {
        if (resolutions.isEmpty())
            return 0;
        return Math.max(0, Math.min(resolutions.size() - 1, index));
    }

    private int[] selectedResolution() {
        if (resolutions.isEmpty() || resolutionIndex < 0)
            return new int[]{nativeWidth, nativeHeight};
        return resolutions.get(Math.min(resolutions.size() - 1, resolutionIndex));
    }

    private String resolutionSizeText() {
        int[] size = selectedResolution();
        return size[0] + " x " + size[1];
    }

    private int parseSampPort() {
        try {
            int port = Integer.parseInt(sampPortText);
            if (port > 0 && port <= 65535)
                return port;
        } catch (NumberFormatException ignored) {
        }
        return 7777;
    }

    private static int shadowsIndex(String value) {
        if ("off".equals(value))
            return 1;
        if ("high".equals(value))
            return 2;
        return 0;
    }

    private String selectedShadows() {
        if (shadowsIndex == 1)
            return "off";
        if (shadowsIndex == 2)
            return "high";
        return "low";
    }

    private void showPathDialog() {
        final LauncherEditText input = new LauncherEditText(this);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        input.setHint(LauncherSettings.DEFAULT_DIR);
        input.setText(currentDir().getAbsolutePath());
        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle("Game folder")
                .setMessage("Enter the folder that contains models/ and data/.")
                .setContentView(input)
                .addAction("Cancel", LauncherButton.STYLE_GHOST, null)
                .addAction("Save", LauncherButton.STYLE_PRIMARY, () -> {
                    String value = input.getText().toString().trim();
                    gameFolderPath = value.isEmpty() ? LauncherSettings.DEFAULT_DIR : value;
                    updateStatus();
                })
                .setInitialFocus(input, true);
        showDialog(dialog);
    }

    private void showResolutionDialog() {
        final LauncherDialog dialog = new LauncherDialog(this).setTitle("Resolution");
        LinearLayout list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < resolutionLabels.size(); i++) {
            final int index = i;
            OptionRow row = new OptionRow(this, resolutionLabels.get(i));
            row.setSelected(i == resolutionIndex);
            row.setShowDivider(i < resolutionLabels.size() - 1);
            row.setOnClickListener(v -> {
                resolutionIndex = clampResolutionIndex(index);
                if (resolutionRow != null)
                    resolutionRow.setValue(resolutionSizeText());
                dialog.dismiss();
            });
            list.addView(row, matchWrap());
        }
        dialog.setContentView(list);
        dialog.addAction("Close", LauncherButton.STYLE_GHOST, null);
        showDialog(dialog);
    }

    private void showSaveFolder() {
        final String path = saveFolder().getAbsolutePath();
        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle("Save files")
                .setMessage(path + "\n\n"
                        + "The game reads GTASAsf1.b \u2026 GTASAsf8.b from this folder when "
                        + "LOAD GAME opens, and writes your saves here. Copy a PC save into it "
                        + "with any file manager, or tap Import saves.")
                .addAction("Close", LauncherButton.STYLE_GHOST, null)
                .addAction("Import", LauncherButton.STYLE_SECONDARY, this::importSaves)
                .addAction("Copy path", LauncherButton.STYLE_PRIMARY, () -> {
                    ClipboardManager clipboard =
                            (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                    if (clipboard != null)
                        clipboard.setPrimaryClip(ClipData.newPlainText(
                                "GTA SA Port saves", path));
                    toast("Save folder path copied");
                });
        showDialog(dialog);
    }

    private void showMusicFolder() {
        final String path = musicFolder().getAbsolutePath();
        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle("User tracks")
                .setMessage(path + "\n\n"
                        + "Put MP3, OGG or WAV files here (or tap Add music). In the game, "
                        + "choose the User Track Player radio station. The list is rebuilt every "
                        + "time the game starts.")
                .addAction("Close", LauncherButton.STYLE_GHOST, null)
                .addAction("Copy path", LauncherButton.STYLE_PRIMARY, () -> {
                    ClipboardManager clipboard =
                            (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                    if (clipboard != null)
                        clipboard.setPrimaryClip(ClipData.newPlainText(
                                "GTA SA Port user tracks", path));
                    toast("Music folder path copied");
                });
        showDialog(dialog);
    }

    private void showStorageDialog() {
        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle("Storage access")
                .setMessage("GTA SA Port reads your own game files from:\n\n"
                        + currentDir().getAbsolutePath()
                        + "\n\nAndroid needs \"All files access\" for that folder.")
                .addAction("Not now", LauncherButton.STYLE_GHOST, null)
                .addAction("Grant", LauncherButton.STYLE_PRIMARY, this::requestStorageAccess);
        showDialog(dialog);
    }

    private void showFilesDialog(File dir) {
        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle("Game files needed")
                .setMessage("GTA SA Port does not include the game.\n\n"
                        + "Copy your own GTA San Andreas PC v1.0 files into any folder you "
                        + "like, then point the port at it. The default is:\n\n"
                        + dir.getAbsolutePath()
                        + "\n\nThe folder must contain models/, data/, audio/, anim/, text/ and "
                        + "movies/ (at least models/gta3.img and data/gta.dat).\n\n"
                        + "Use a USB cable from a PC or a file manager to copy them, then tap "
                        + "Recheck. If you already put them somewhere else, tap Choose folder.")
                .addAction("Close", LauncherButton.STYLE_GHOST, null)
                .addAction("Choose folder", LauncherButton.STYLE_SECONDARY,
                        this::showFolderPicker)
                .addAction("Recheck", LauncherButton.STYLE_PRIMARY, this::updateStatus);
        showDialog(dialog);
    }

    // ---- touch layout editor --------------------------------------------

    private void showLayoutEditor() {
        if (layoutEditor != null)
            return;
        saveSettings();
        final TouchLayoutEditorView editor =
                new TouchLayoutEditorView(this, TouchLayout.load(prefs));
        layoutEditor = editor;
        editor.setListener(this::updateEditorButtons);
        rootFrame.addView(editor, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        editorToolbarHost = new FrameLayout(this);
        editorToolbar = new LinearLayout(this);
        editorToolbar.setOrientation(LinearLayout.HORIZONTAL);
        editorToolbar.setGravity(Gravity.CENTER_VERTICAL);
        editorToolbar.setPadding(Ui.dpi(4f), Ui.dpi(4f), Ui.dpi(4f), Ui.dpi(4f));
        editorToolbar.setBackground(Ui.rounded(0xF2161210, Ui.BORDER_SUBTLE, 10f, 1f));
        editorToolbar.setClipChildren(false);
        editorToolbar.setClipToPadding(false);

        undoButton = makeToolbarButton("Undo", LauncherButton.STYLE_SECONDARY,
                () -> editor.undo());
        redoButton = makeToolbarButton("Redo", LauncherButton.STYLE_SECONDARY,
                () -> editor.redo());
        propsButton = makeToolbarButton("Props", LauncherButton.STYLE_SECONDARY,
                this::showPropsDialog);
        LauncherButton addButton = makeToolbarButton("+ Add", LauncherButton.STYLE_SECONDARY,
                this::showAddDialog);
        LauncherButton saveButton = makeToolbarButton("Save", LauncherButton.STYLE_PRIMARY,
                this::saveLayoutAndClose);
        addToolbarButton(undoButton);
        addToolbarButton(redoButton);
        addToolbarButton(propsButton);
        addToolbarButton(addButton);
        addToolbarButton(saveButton);

        FrameLayout.LayoutParams toolbarLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Ui.dpi(56f), Gravity.TOP);
        editorToolbarHost.addView(editorToolbar, toolbarLp);
        rootFrame.addView(editorToolbarHost, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        applyChromeInsets();
        updateEditorButtons();
        if (toast != null)
            toast.bringToFront();
        editor.requestFocus();
    }

    private LauncherButton makeToolbarButton(String label, int style, Runnable action) {
        LauncherButton button = new LauncherButton(this);
        button.setStyle(style);
        button.setLabel(label);
        button.setOnClickListener(v -> action.run());
        return button;
    }

    private void addToolbarButton(LauncherButton button) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 1f);
        lp.setMarginStart(Ui.dpi(3f));
        lp.setMarginEnd(Ui.dpi(3f));
        editorToolbar.addView(button, lp);
    }

    private void updateEditorButtons() {
        if (layoutEditor == null)
            return;
        if (undoButton != null)
            undoButton.setEnabled(layoutEditor.canUndo());
        if (redoButton != null)
            redoButton.setEnabled(layoutEditor.canRedo());
        if (propsButton != null)
            propsButton.setEnabled(layoutEditor.hasSelection());
    }

    private void saveLayoutAndClose() {
        if (layoutEditor == null)
            return;
        layoutEditor.layout().save(prefs);
        closeLayoutEditor();
        toast("Touch layout saved");
    }

    private void closeLayoutEditor() {
        if (layoutEditor == null)
            return;
        if (editorToolbarHost != null)
            rootFrame.removeView(editorToolbarHost);
        rootFrame.removeView(layoutEditor);
        layoutEditor = null;
        editorToolbarHost = null;
        editorToolbar = null;
        undoButton = null;
        redoButton = null;
        propsButton = null;
        if (toast != null)
            toast.bringToFront();
    }

    private void showAddDialog() {
        if (layoutEditor == null)
            return;
        final List<String> ids = new ArrayList<String>();
        final List<String> labels = new ArrayList<String>();
        for (String id : TouchLayoutEditorView.ALL_IDS) {
            if (layoutEditor.layout().find(id) != null)
                continue;
            TouchLayout.Item item = TouchLayout.defaultItem(id);
            if (item == null)
                continue;
            ids.add(id);
            labels.add(item.isStick() ? "Joystick" : item.label);
        }
        if (ids.isEmpty()) {
            toast("Every control is already on the layout");
            return;
        }
        final LauncherDialog dialog = new LauncherDialog(this).setTitle("Add control");
        LinearLayout list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < ids.size(); i++) {
            final int index = i;
            OptionRow row = new OptionRow(this, labels.get(i));
            row.setShowDivider(i < ids.size() - 1);
            row.setOnClickListener(v -> {
                dialog.dismiss();
                if (layoutEditor != null && layoutEditor.addItem(ids.get(index)))
                    updateEditorButtons();
            });
            list.addView(row, matchWrap());
        }
        dialog.setContentView(list);
        dialog.addAction("Cancel", LauncherButton.STYLE_GHOST, null);
        showDialog(dialog);
    }

    private void showPropsDialog() {
        if (layoutEditor == null)
            return;
        final TouchLayout.Item item = layoutEditor.selectedItem();
        if (item == null) {
            toast("Select a control first");
            return;
        }
        final boolean stick = item.isStick();
        final int[] opacity = {Math.round(item.opacity * 100f)};
        final int[] width = {Math.round(item.w * 100f)};
        final int[] height = {Math.round(item.h * 100f)};
        final boolean[] visible = {item.visible};

        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);

        SliderView opacitySlider = new SliderView(this, "Opacity", "", 10, 100,
                opacity[0], 1, "%");
        opacitySlider.setOnValueChangedListener((view, value) -> opacity[0] = value);
        content.addView(opacitySlider, matchWrap());

        SliderView widthSlider = new SliderView(this, stick ? "Size" : "Width", "",
                4, 60, width[0], 1, "%");
        widthSlider.setOnValueChangedListener((view, value) -> width[0] = value);
        content.addView(widthSlider, matchWrap());

        if (!stick) {
            SliderView heightSlider = new SliderView(this, "Height", "", 4, 60,
                    height[0], 1, "%");
            heightSlider.setOnValueChangedListener((view, value) -> height[0] = value);
            content.addView(heightSlider, matchWrap());
        }

        ToggleRow visibleRow = new ToggleRow(this, "Visible", "", item.visible);
        visibleRow.setOnCheckedChangeListener((row, checked) -> visible[0] = checked);
        content.addView(visibleRow, matchWrap());

        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle(item.label)
                .setContentView(content)
                .addAction("Remove", LauncherButton.STYLE_DESTRUCTIVE, () -> {
                    if (layoutEditor != null) {
                        layoutEditor.removeSelected();
                        updateEditorButtons();
                    }
                })
                .addAction("Cancel", LauncherButton.STYLE_GHOST, null)
                .addAction("Apply", LauncherButton.STYLE_PRIMARY, () -> {
                    if (layoutEditor != null) {
                        int w = width[0];
                        int h = stick ? w : height[0];
                        layoutEditor.updateSelected(opacity[0], w, h, visible[0]);
                        updateEditorButtons();
                    }
                });
        showDialog(dialog);
    }

    // ---- game files and access -------------------------------------------

    private File currentDir() {
        String path = gameFolderPath != null ? gameFolderPath.trim() : "";
        if (path.isEmpty())
            path = LauncherSettings.DEFAULT_DIR;
        return new File(path);
    }

    private boolean gameFilesPresent(File dir) {
        return new File(dir, "models/gta3.img").isFile()
                && new File(dir, "data/gta.dat").isFile();
    }

    private boolean sampFilesPresent(File dir) {
        return new File(dir, "SAMP/SAMP.IMG").isFile()
                || new File(dir, "SAMP/SAMP.IDE").isFile();
    }

    // ---- prepare the clean SA-MP folder ----------------------------------

    private void confirmPrepareSamp() {
        if (preparing)
            return;
        if (!hasStorageAccess()) {
            updateStatus();
            showStorageDialog();
            return;
        }
        final LauncherEditText input = new LauncherEditText(this);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        input.setHint(DEFAULT_SAMP_SOURCE);
        input.setText(sampSourcePath);
        final File target = currentDir();
        LauncherDialog dialog = new LauncherDialog(this)
                .setTitle("Prepare clean SA-MP folder")
                .setMessage("This deletes " + target.getAbsolutePath()
                        + " and copies the SA-MP files from the source folder below. "
                        + "Only data, models, audio, text, anim, SAMP and stream.ini are copied.")
                .setContentView(input)
                .addAction("Cancel", LauncherButton.STYLE_GHOST, null)
                .addAction("Prepare", LauncherButton.STYLE_PRIMARY, () -> {
                    String source = input.getText().toString().trim();
                    if (source.isEmpty())
                        source = DEFAULT_SAMP_SOURCE;
                    sampSourcePath = source;
                    startPrepareSamp(source, target);
                })
                .setInitialFocus(input, false);
        showDialog(dialog);
    }

    private void startPrepareSamp(final String source, final File target) {
        if (preparing)
            return;
        prefs.edit().putString(LauncherSettings.KEY_SAMP_SOURCE, source).apply();
        preparing = true;
        if (sampSetupStatus != null)
            sampSetupStatus.setText("Starting...");
        updateStatus();
        new Thread(() -> {
            final StringBuilder log = new StringBuilder();
            boolean ok = prepareSampFolder(new File(source), target, log);
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed())
                    return;
                preparing = false;
                updateStatus();
                if (ok) {
                    toast("Clean SA-MP folder is ready");
                } else {
                    toastLong("Setup failed: " + log);
                }
            });
        }, "samp-setup").start();
    }

    private void postSampProgress(final String message) {
        runOnUiThread(() -> {
            if (!isFinishing() && !isDestroyed() && sampSetupStatus != null)
                sampSetupStatus.setText(message);
        });
    }

    private boolean prepareSampFolder(File source, File target, final StringBuilder log) {
        if (!source.isDirectory()) {
            log.append("Source folder not found: ").append(source);
            return false;
        }
        try {
            if (source.getCanonicalFile().equals(target.getCanonicalFile())) {
                log.append("Source and target folder are the same: ").append(source);
                return false;
            }
            deleteRecursive(target);
            if (!target.mkdirs() && !target.isDirectory())
                throw new IOException("cannot create " + target);
            for (String name : SAMP_BASE_DIRS) {
                File from = new File(source, name);
                if (from.isDirectory()) {
                    postSampProgress("Copying " + name + "...");
                    copySampTree(from, new File(target, name));
                }
            }
            for (String name : SAMP_ROOT_FILES) {
                File from = new File(source, name);
                if (from.isFile())
                    copySampFile(from, new File(target, name));
            }
            File samp = new File(source, "SAMP");
            if (!samp.isDirectory())
                samp = new File(source, "samp");
            if (samp.isDirectory()) {
                postSampProgress("Copying SAMP...");
                copySampTree(samp, new File(target, "SAMP"));
            } else {
                log.append("No SAMP folder in the source (SAMP.IMG/SAMP.IDE missing). ");
            }
        } catch (IOException e) {
            log.append(e.getMessage());
            return false;
        }
        return true;
    }

    private static void deleteRecursive(File file) throws IOException {
        if (!file.exists())
            return;
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children != null) {
                for (File child : children)
                    deleteRecursive(child);
            }
        }
        if (!file.delete() && file.exists())
            throw new IOException("cannot delete " + file);
    }

    private static String lower(String text) {
        return text == null ? "" : text.toLowerCase(Locale.US);
    }

    private static boolean skipSampDir(String name) {
        String l = lower(name);
        for (String skip : SAMP_SKIP_DIRS) {
            if (l.equals(skip) || l.startsWith("modloader"))
                return true;
        }
        return false;
    }

    private static boolean skipSampFile(String name) {
        String l = lower(name);
        for (String ext : SAMP_SKIP_EXTS) {
            if (l.endsWith(ext))
                return true;
        }
        return false;
    }

    private static void copySampTree(File from, File to) throws IOException {
        if (from.isDirectory()) {
            if (skipSampDir(from.getName()))
                return;
            if (!to.exists() && !to.mkdirs())
                throw new IOException("cannot create " + to);
            File[] children = from.listFiles();
            if (children != null) {
                for (File child : children)
                    copySampTree(child, new File(to, child.getName()));
            }
            return;
        }
        if (skipSampFile(from.getName()) || !from.isFile())
            return;
        copySampFile(from, to);
    }

    private static void copySampFile(File from, File to) throws IOException {
        File parent = to.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs())
            throw new IOException("cannot create " + parent);
        try (InputStream in = new FileInputStream(from); OutputStream out = new FileOutputStream(to)) {
            byte[] buffer = new byte[64 * 1024];
            int read;
            while ((read = in.read(buffer)) > 0)
                out.write(buffer, 0, read);
        }
    }

    private boolean hasStorageAccess() {
        if (Build.VERSION.SDK_INT >= 30)
            return Environment.isExternalStorageManager();
        return checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                == PackageManager.PERMISSION_GRANTED;
    }

    private void startGame() {
        if (launching)
            return;
        readSampFields();
        saveSettings();
        File dir = currentDir();
        if (!hasStorageAccess()) {
            updateStatus();
            showStorageDialog();
            return;
        }
        if (!gameFilesPresent(dir)) {
            updateStatus();
            showFilesDialog(dir);
            return;
        }
        if (!sampFilesPresent(dir)) {
            updateStatus();
            if (currentTab != TAB_MULTIPLAYER)
                tabBar.selectTab(TAB_MULTIPLAYER, true);
            toastLong("SA-MP files are missing. In MULTIPLAYER, tap Prepare clean SA-MP folder.");
            return;
        }
        if (sampHost.isEmpty() || sampNick.isEmpty()) {
            if (currentTab != TAB_MULTIPLAYER)
                tabBar.selectTab(TAB_MULTIPLAYER, true);
            toastLong("Enter the server address and a nickname in MULTIPLAYER.");
            return;
        }
        int port = 7777;
        try {
            port = Integer.parseInt(sampPortText);
        } catch (NumberFormatException ignored) {
            port = 7777;
        }
        if (port <= 0 || port > 65535)
            port = 7777;
        if (!writeLauncherConf(dir))
            return;
        prefs.edit()
                .putString(LauncherSettings.KEY_SAMP_HOST, sampHost)
                .putInt(LauncherSettings.KEY_SAMP_PORT, port)
                .putString(LauncherSettings.KEY_SAMP_NICK, sampNick)
                .remove(LauncherSettings.KEY_SAMP_PASSWORD)
                .apply();
        launching = true;
        updatePlayState();
        Intent intent = new Intent(this, GameActivity.class);
        intent.putExtra("samp_host", sampHost);
        intent.putExtra("samp_port", port);
        intent.putExtra("samp_nick", sampNick);
        intent.putExtra("samp_password", sampPassword);
        startActivity(intent);
    }

    private void saveSettings() {
        if (prefs == null)
            return;
        readSampFields();
        int[] size = selectedResolution();
        prefs.edit()
                .putString(LauncherSettings.KEY_DIR, currentDir().getAbsolutePath())
                .putString(LauncherSettings.KEY_SAMP_HOST, sampHost)
                .putInt(LauncherSettings.KEY_SAMP_PORT, parseSampPort())
                .putString(LauncherSettings.KEY_SAMP_NICK, sampNick)
                .putString(LauncherSettings.KEY_SAMP_SOURCE, sampSourcePath)
                .putString(LauncherSettings.KEY_RESOLUTION, size[0] + "x" + size[1])
                .putBoolean(LauncherSettings.KEY_FULLSCREEN, fullscreen)
                .putString(LauncherSettings.KEY_RENDERER, LauncherSettings.RENDERER)
                .putBoolean(LauncherSettings.KEY_FPS, fpsCounter)
                .putBoolean(LauncherSettings.KEY_CONTROLS, showControls)
                .putBoolean(LauncherSettings.KEY_AUDIO, audio)
                .putInt(LauncherSettings.KEY_LOOK_SENSITIVITY, lookSensitivity)
                .putBoolean(LauncherSettings.KEY_LOOK_INVERT_X, invertX)
                .putBoolean(LauncherSettings.KEY_LOOK_INVERT_Y, invertY)
                .putBoolean(LauncherSettings.KEY_GYRO, gyroAim)
                .putInt(LauncherSettings.KEY_GYRO_SENSITIVITY_X, gyroSensitivityX)
                .putInt(LauncherSettings.KEY_GYRO_SENSITIVITY_Y, gyroSensitivityY)
                .putBoolean(LauncherSettings.KEY_GYRO_INVERT_X, gyroInvertX)
                .putBoolean(LauncherSettings.KEY_GYRO_INVERT_Y, gyroInvertY)
                .putString(LauncherSettings.KEY_SHADOWS, selectedShadows())
                .apply();
    }

    /** The native entry point (main.c) reads these before starting the game. */
    private boolean writeLauncherConf(File dir) {
        int[] size = selectedResolution();
        StringBuilder out = new StringBuilder();
        out.append("datadir=").append(dir.getAbsolutePath()).append('\n');
        out.append("resolution=").append(size[0]).append('x').append(size[1]).append('\n');
        out.append("fullscreen=").append(fullscreen ? 1 : 0).append('\n');
        out.append("renderer=").append(LauncherSettings.RENDERER).append('\n');
        out.append("audio=").append(audio ? "on" : "off").append('\n');
        out.append("shadows=").append(selectedShadows()).append('\n');
        try (FileWriter writer = new FileWriter(new File(getFilesDir(), "launcher.conf"))) {
            writer.write(out.toString());
            return true;
        } catch (IOException e) {
            toastLong("Could not write the launcher settings: " + e.getMessage());
            return false;
        }
    }

    // ---- the community server ---------------------------------------------

    private void openDiscord() {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(DISCORD_URL)));
        } catch (ActivityNotFoundException e) {
            toastLong("No browser or Discord app found. The invite is discord.gg/q7F2nTwqey");
        }
    }

    // ---- save files ---------------------------------------------------------

    private File saveFolder() {
        return new File(currentDir(), "user");
    }

    private void importSaves() {
        if (!hasStorageAccess()) {
            updateStatus();
            showStorageDialog();
            return;
        }
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        try {
            startActivityForResult(intent, REQUEST_IMPORT_SAVES);
        } catch (ActivityNotFoundException e) {
            toastLong("No file picker found on this device");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode != REQUEST_IMPORT_SAVES && requestCode != REQUEST_ADD_MUSIC)
                || resultCode != RESULT_OK || data == null)
            return;
        List<Uri> uris = new ArrayList<Uri>();
        ClipData clip = data.getClipData();
        if (clip != null) {
            for (int i = 0; i < clip.getItemCount(); i++)
                uris.add(clip.getItemAt(i).getUri());
        } else if (data.getData() != null) {
            uris.add(data.getData());
        }
        if (requestCode == REQUEST_IMPORT_SAVES) {
            int copied = copySaves(uris);
            if (copied > 0)
                toastLong("Imported " + copied + " save" + (copied == 1 ? "" : "s")
                        + " into " + saveFolder().getAbsolutePath());
        } else {
            int[] copied = copyMusic(uris);
            String text = copied[0] == 0 ? "No music added"
                    : "Added " + copied[0] + " track" + (copied[0] == 1 ? "" : "s");
            if (copied[1] > 0)
                text += " \u00b7 skipped " + copied[1] + " file"
                        + (copied[1] == 1 ? "" : "s") + " (only MP3, OGG and WAV play)";
            toastLong(text);
        }
    }

    /** Copies picked files into the save folder as GTASAsf1.b … GTASAsf8.b. */
    private int copySaves(List<Uri> uris) {
        File folder = saveFolder();
        if (!folder.isDirectory() && !folder.mkdirs()) {
            toastLong("Could not create " + folder.getAbsolutePath()
                    + ". Grant storage access.");
            return 0;
        }
        int copied = 0;
        for (Uri uri : uris) {
            String name = displayName(uri);
            int slot = saveSlot(name);
            if (slot < 0)
                slot = firstFreeSlot(folder);
            if (slot < 0) {
                toastLong("All eight save slots are full. Delete one first.");
                break;
            }
            File target = new File(folder, "GTASAsf" + slot + ".b");
            InputStream in = null;
            OutputStream out = null;
            try {
                in = getContentResolver().openInputStream(uri);
                if (in == null)
                    throw new IOException("no stream");
                out = new FileOutputStream(target);
                byte[] buffer = new byte[16384];
                int count;
                while ((count = in.read(buffer)) > 0)
                    out.write(buffer, 0, count);
                copied++;
            } catch (IOException e) {
                toastLong("Could not read " + name + ": " + e.getMessage());
            } finally {
                closeQuietly(in);
                closeQuietly(out);
            }
        }
        return copied;
    }

    private void exportSaves() {
        File folder = saveFolder();
        File outDir = new File(Environment.getExternalStoragePublicDirectory(
                Environment.DIRECTORY_DOWNLOADS), "GTA-SA-Port/saves");
        if (!outDir.isDirectory() && !outDir.mkdirs()) {
            toastLong("Could not create " + outDir.getAbsolutePath());
            return;
        }
        File[] files = folder.listFiles();
        int copied = 0;
        if (files != null) {
            for (File file : files) {
                if (!file.isFile() || saveSlot(file.getName()) < 0)
                    continue;
                InputStream in = null;
                OutputStream out = null;
                try {
                    in = new FileInputStream(file);
                    out = new FileOutputStream(new File(outDir, file.getName()));
                    byte[] buffer = new byte[16384];
                    int count;
                    while ((count = in.read(buffer)) > 0)
                        out.write(buffer, 0, count);
                    copied++;
                } catch (IOException e) {
                    // one unreadable save must not stop the rest
                } finally {
                    closeQuietly(in);
                    closeQuietly(out);
                }
            }
        }
        toastLong(copied == 0 ? "No saves to export yet"
                : "Exported " + copied + " save" + (copied == 1 ? "" : "s") + " to "
                        + outDir.getAbsolutePath());
    }

    // ---- music (the PC's User Track Player) ---------------------------------

    private File musicFolder() {
        return new File(saveFolder(), "User Tracks");
    }

    private void addMusic() {
        if (!hasStorageAccess()) {
            updateStatus();
            showStorageDialog();
            return;
        }
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("audio/*");
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[]{
                "audio/mpeg", "audio/mp3", "audio/ogg", "application/ogg",
                "audio/wav", "audio/wave", "audio/x-wav"});
        try {
            startActivityForResult(intent, REQUEST_ADD_MUSIC);
        } catch (ActivityNotFoundException e) {
            toastLong("No file picker found on this device");
        }
    }

    /** Copies picked audio files into User Tracks: {added, skipped}. */
    private int[] copyMusic(List<Uri> uris) {
        File folder = musicFolder();
        if (!folder.isDirectory() && !folder.mkdirs()) {
            toastLong("Could not create " + folder.getAbsolutePath()
                    + ". Grant storage access.");
            return new int[]{0, uris.size()};
        }
        int copied = 0;
        int skipped = 0;
        for (Uri uri : uris) {
            String name = displayName(uri);
            if (!isMusicFile(name)) {
                skipped++;
                continue;
            }
            String clean = new File(name).getName().replace('\\', '_');
            if (clean.isEmpty() || clean.equals(".") || clean.equals(".."))
                clean = "track" + (copied + 1) + ".mp3";
            File target = uniqueMusicFile(folder, clean);
            InputStream in = null;
            OutputStream out = null;
            try {
                in = getContentResolver().openInputStream(uri);
                if (in == null)
                    throw new IOException("no stream");
                out = new FileOutputStream(target);
                byte[] buffer = new byte[16384];
                int count;
                while ((count = in.read(buffer)) > 0)
                    out.write(buffer, 0, count);
                copied++;
            } catch (IOException e) {
                skipped++;
                if (target.isFile())
                    target.delete();
                toastLong("Could not read " + name + ": " + e.getMessage());
            } finally {
                closeQuietly(in);
                closeQuietly(out);
            }
        }
        return new int[]{copied, skipped};
    }

    private static boolean isMusicFile(String name) {
        if (name == null)
            return false;
        String lower = name.toLowerCase(Locale.US);
        return lower.endsWith(".mp3") || lower.endsWith(".ogg") || lower.endsWith(".wav");
    }

    /** "song.mp3", then "song (2).mp3" if it is already there. */
    private static File uniqueMusicFile(File folder, String name) {
        File target = new File(folder, name);
        if (!target.exists())
            return target;
        int dot = name.lastIndexOf('.');
        String base = dot > 0 ? name.substring(0, dot) : name;
        String extension = dot > 0 ? name.substring(dot) : "";
        for (int i = 2; i < 1000; i++) {
            target = new File(folder, base + " (" + i + ")" + extension);
            if (!target.exists())
                return target;
        }
        return new File(folder, base + " (new)" + extension);
    }

    /** GTASAsfN.b (any case) -> N, though GTASA's own are 1…8; -1 for anything else. */
    private static int saveSlot(String name) {
        if (name == null)
            return -1;
        String lower = name.toLowerCase(Locale.US);
        if (!lower.startsWith("gtasasf") || !lower.endsWith(".b"))
            return -1;
        String digits = lower.substring(7, lower.length() - 2);
        if (digits.length() != 1)
            return -1;
        char digit = digits.charAt(0);
        if (digit < '1' || digit > '8')
            return -1;
        return digit - '0';
    }

    private static int firstFreeSlot(File folder) {
        for (int slot = 1; slot <= 8; slot++) {
            if (!new File(folder, "GTASAsf" + slot + ".b").exists())
                return slot;
        }
        return -1;
    }

    private String displayName(Uri uri) {
        String name = null;
        android.database.Cursor cursor = null;
        try {
            cursor = getContentResolver().query(uri, null, null, null, null);
            if (cursor != null && cursor.moveToFirst()) {
                int column = cursor.getColumnIndex(android.provider.OpenableColumns.DISPLAY_NAME);
                if (column >= 0)
                    name = cursor.getString(column);
            }
        } catch (Exception e) {
            // fall through to the URI's own name
        } finally {
            if (cursor != null)
                cursor.close();
        }
        return name != null ? name : uri.getLastPathSegment();
    }

    private static void closeQuietly(java.io.Closeable stream) {
        if (stream != null) {
            try {
                stream.close();
            } catch (IOException e) {
                // nothing to do
            }
        }
    }

    // ---- the installed build and the log ----------------------------------

    private String installedVersion() {
        try {
            PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
            return info.versionName + " (" + info.versionCode + ")";
        } catch (Exception e) {
            return "unknown";
        }
    }

    private File logFile() {
        File inGame = new File(currentDir(), "port.log");
        File fallback = new File(LauncherSettings.DEFAULT_DIR, "port.log");
        if (inGame.isFile() && (!fallback.isFile() || inGame.length() >= fallback.length()))
            return inGame;
        return fallback.isFile() ? fallback : inGame;
    }

    private void copyLog() {
        File file = logFile();
        if (!file.isFile() || file.length() == 0) {
            toastLong("No log yet. Start the game once, then copy it.");
            return;
        }
        StringBuilder out = new StringBuilder();
        try (BufferedReader reader = new BufferedReader(new FileReader(file))) {
            char[] buffer = new char[8192];
            int n;
            while ((n = reader.read(buffer)) > 0)
                out.append(buffer, 0, n);
        } catch (IOException e) {
            toastLong("Could not read " + file + ": " + e.getMessage());
            return;
        }
        if (out.length() > 200000)
            out.delete(0, out.length() - 200000);
        ClipboardManager clipboard = (ClipboardManager) getSystemService(
                Context.CLIPBOARD_SERVICE);
        if (clipboard != null)
            clipboard.setPrimaryClip(ClipData.newPlainText("GTA SA Port log", out.toString()));
        toastLong("Log copied (" + out.length() + " chars) from " + file.getAbsolutePath());
    }

    // ---- storage access --------------------------------------------------

    private void requestStorageAccess() {
        if (Build.VERSION.SDK_INT >= 30) {
            Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
            intent.setData(Uri.parse("package:" + getPackageName()));
            try {
                startActivity(intent);
            } catch (Exception e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        } else {
            requestPermissions(new String[]{Manifest.permission.READ_EXTERNAL_STORAGE},
                    REQUEST_STORAGE);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions,
                                           int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        if (requestCode == REQUEST_STORAGE)
            updateStatus();
    }

    // ---- choosing the game folder ----------------------------------------

    private File pickerStart() {
        File dir = currentDir();
        while (dir != null && !dir.isDirectory())
            dir = dir.getParentFile();
        if (dir == null)
            dir = Environment.getExternalStorageDirectory();
        return dir;
    }

    private void showFolderPicker() {
        dismissDialogs();
        new FolderPicker().show(pickerStart());
    }

    /**
     * The game folder if it is already somewhere obvious, so a player who
     * extracted the files into Download or made "GTA San Andreas" does not have
     * to type the path. Looks at the usual names first, then one level deep.
     */
    private File findGameFolder() {
        File ext = Environment.getExternalStorageDirectory();
        String[] names = {"GTA-SA", "GTA SA", "GTA San Andreas", "GTASA", "gta-sa",
                "gta sa", "GTA_SA", "San Andreas", "GTA", "gtasa"};
        List<File> candidates = new ArrayList<File>();
        candidates.add(ext);
        for (String name : names)
            candidates.add(new File(ext, name));
        for (String parent : new String[]{"Download", "Documents", "Games", "GTA"}) {
            File dir = new File(ext, parent);
            candidates.add(dir);
            for (String name : names)
                candidates.add(new File(dir, name));
        }
        for (File dir : candidates) {
            if (dir.isDirectory() && gameFilesPresent(dir))
                return dir;
        }
        int[] budget = {300};
        for (String parent : new String[]{"", "Download", "Documents"}) {
            File found = scanForGameFolder(parent.isEmpty() ? ext : new File(ext, parent),
                    1, budget);
            if (found != null)
                return found;
        }
        return null;
    }

    private static boolean skipWhenScanning(String name) {
        return name.startsWith(".") || name.equals("Android") || name.equals("DCIM")
                || name.equals("Music") || name.equals("Movies") || name.equals("Pictures")
                || name.equals("Podcasts") || name.equals("Ringtones") || name.equals("Alarms")
                || name.equals("Notifications") || name.equals("Recordings");
    }

    private File scanForGameFolder(File dir, int depth, int[] budget) {
        File[] entries = dir.listFiles();
        if (entries == null)
            return null;
        for (File entry : entries) {
            if (budget[0]-- <= 0)
                return null;
            String name = entry.getName();
            if (!entry.isDirectory() || skipWhenScanning(name))
                continue;
            if (gameFilesPresent(entry))
                return entry;
            if (depth > 0) {
                File found = scanForGameFolder(entry, depth - 1, budget);
                if (found != null)
                    return found;
            }
        }
        return null;
    }

    /** Prefills the current folder when the saved folder is wrong but the files are obvious. */
    private boolean autoDetectGameFolder() {
        if (gameFilesPresent(currentDir()))
            return true;
        File found = findGameFolder();
        if (found == null)
            return false;
        gameFolderPath = found.getAbsolutePath();
        toastLong("Found the game files in " + found.getAbsolutePath());
        return true;
    }

    /** A simple in-app folder browser, so nobody has to type a path by hand. */
    private final class FolderPicker {
        private final File[] dir = new File[1];
        private PathBoxView pathView;
        private ChecklistRow stateView;
        private LauncherButton upButton;
        private LinearLayout listView;
        private LauncherDialog dialog;

        void show(File start) {
            dir[0] = start;

            LinearLayout content = new LinearLayout(GateActivity.this);
            content.setOrientation(LinearLayout.VERTICAL);

            LinearLayout topRow = new LinearLayout(GateActivity.this);
            topRow.setOrientation(LinearLayout.HORIZONTAL);
            topRow.setGravity(Gravity.CENTER_VERTICAL);
            pathView = new PathBoxView(GateActivity.this);
            pathView.setClickable(false);
            pathView.setFocusable(false);
            LinearLayout.LayoutParams pathLp = new LinearLayout.LayoutParams(
                    0, Ui.dpi(54f), 1f);
            pathLp.setMarginEnd(Ui.dpi(8f));
            topRow.addView(pathView, pathLp);

            upButton = new LauncherButton(GateActivity.this);
            upButton.setStyle(LauncherButton.STYLE_SECONDARY);
            upButton.setLabel("Up");
            upButton.setOnClickListener(v -> {
                File parent = dir[0].getParentFile();
                if (parent != null) {
                    dir[0] = parent;
                    refresh();
                }
            });
            LinearLayout.LayoutParams upLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, Ui.dpi(54f));
            upLp.setMarginEnd(Ui.dpi(8f));
            topRow.addView(upButton, upLp);
            LauncherButton newFolder = new LauncherButton(GateActivity.this);
            newFolder.setStyle(LauncherButton.STYLE_SECONDARY);
            newFolder.setLabel("New folder");
            newFolder.setOnClickListener(v -> newFolderDialog());
            topRow.addView(newFolder, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, Ui.dpi(54f)));
            content.addView(topRow, matchWrap());

            stateView = new ChecklistRow(GateActivity.this, "");
            stateView.setActionable(false);
            LinearLayout.LayoutParams stateLp = matchWrap();
            stateLp.topMargin = Ui.dpi(8f);
            stateLp.bottomMargin = Ui.dpi(8f);
            content.addView(stateView, stateLp);

            listView = new LinearLayout(GateActivity.this);
            listView.setOrientation(LinearLayout.VERTICAL);
            content.addView(listView, matchWrap());

            dialog = new LauncherDialog(GateActivity.this)
                    .setTitle("Choose the game folder")
                    .setContentView(content)
                    .addAction("Cancel", LauncherButton.STYLE_GHOST, null)
                    .addAction("Use this folder", LauncherButton.STYLE_PRIMARY, () -> {
                        gameFolderPath = dir[0].getAbsolutePath();
                        updateStatus();
                    });
            refresh();
            showDialog(dialog);
        }

        void refresh() {
            pathView.setPath(dir[0].getAbsolutePath());
            pathView.setContentDescription("Current folder: " + dir[0].getAbsolutePath());
            boolean valid = gameFilesPresent(dir[0]);
            stateView.setState(valid ? ChecklistRow.STATE_SUCCESS : ChecklistRow.STATE_WARNING,
                    valid ? "Game files found here"
                            : "No models/gta3.img and data/gta.dat here yet");
            upButton.setEnabled(dir[0].getParentFile() != null);
            listView.removeAllViews();
            if (dialog != null)
                dialog.scrollToTop();

            File[] entries = dir[0].listFiles();
            if (entries == null) {
                addMessage("Cannot read this folder \u2014 grant storage access first");
                return;
            }
            List<File> dirs = new ArrayList<File>();
            for (File entry : entries) {
                if (entry.isDirectory() && !entry.getName().startsWith("."))
                    dirs.add(entry);
            }
            Collections.sort(dirs, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));
            if (dirs.size() > 300)
                dirs = new ArrayList<File>(dirs.subList(0, 300));
            if (dirs.isEmpty()) {
                addMessage("No subfolders here");
                return;
            }
            for (final File entry : dirs) {
                OptionRow row = new OptionRow(GateActivity.this, entry.getName());
                if (gameFilesPresent(entry)) {
                    row.setCaption("GAME FILES");
                    row.setTrailingCheck(Ui.STATUS_SUCCESS);
                }
                row.setOnClickListener(v -> {
                    dir[0] = entry;
                    refresh();
                });
                listView.addView(row, matchWrap());
            }
        }

        private void addMessage(String message) {
            OptionRow row = new OptionRow(GateActivity.this, message);
            row.setActionable(false);
            row.setShowDivider(false);
            listView.addView(row, matchWrap());
        }

        void newFolderDialog() {
            final File parent = dir[0];
            final LauncherEditText input = new LauncherEditText(GateActivity.this);
            input.setHint("Folder name, e.g. GTA-SA");
            LauncherDialog create = new LauncherDialog(GateActivity.this)
                    .setTitle("New folder")
                    .setMessage("Create a folder in\n" + parent.getAbsolutePath())
                    .setContentView(input)
                    .addAction("Cancel", LauncherButton.STYLE_GHOST, null)
                    .addAction("Create", LauncherButton.STYLE_PRIMARY, () -> {
                        String name = input.getText().toString().trim();
                        if (name.isEmpty()) {
                            showCreateError("Enter a folder name.");
                            return;
                        }
                        if (name.contains("/") || name.contains("\\") || name.equals(".")
                                || name.equals("..")) {
                            showCreateError("Use a plain folder name without slashes.");
                            return;
                        }
                        File created = new File(parent, name);
                        if (created.isDirectory() || created.mkdir()) {
                            dir[0] = created;
                            refresh();
                        } else {
                            showCreateError("Could not create the folder here. Grant storage "
                                    + "access or pick another place.");
                        }
                    })
                    .setInitialFocus(input, true);
            showDialog(create);
        }

        private void showCreateError(String message) {
            LauncherDialog error = new LauncherDialog(GateActivity.this)
                    .setTitle("Could not create folder")
                    .setMessage(message)
                    .addAction("OK", LauncherButton.STYLE_PRIMARY, null);
            showDialog(error);
        }
    }
}
