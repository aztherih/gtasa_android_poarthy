package mu.alma.gtasa.port;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * SA-MP-only launcher. The game data lives in its own folder,
 * /storage/emulated/0/GTASA-SAMP, apart from the offline folder (GTA-SA).
 * "Prepare SA-MP folder" copies only the base folders the SA-MP client needs
 * (data, models, audio, text, anim and SAMP) into the clean folder.
 */
public class SampLauncherActivity extends Activity {
    private static final String SAMP_DIR = LauncherSettings.DEFAULT_DIR;
    private static final String DEFAULT_SOURCE = "/storage/emulated/0/GTA-SA";
    private static final String[] BASE_DIRS = {"data", "models", "audio", "text", "anim"};
    private static final String[] ROOT_FILES = {"stream.ini"};
    private static final String[] SKIP_DIRS = {"movies", "saves", "save", "user", "userfiles", "modloader", "backup"};
    private static final String[] SKIP_EXTS = {".exe", ".dll", ".asi", ".set", ".b", ".cs", ".log", ".zip", ".rar", ".7z"};
    private static final int REQUEST_STORAGE = 10;

    private SharedPreferences prefs;
    private EditText sourceView;
    private EditText hostView;
    private EditText portView;
    private EditText nickView;
    private EditText passwordView;
    private TextView statusView;
    private TextView progressView;
    private Button playButton;
    private Button prepareButton;
    private volatile boolean copying;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        prefs = getSharedPreferences(LauncherSettings.PREFS, MODE_PRIVATE);
        buildUi();
        Diagnostics.startWatchdog(this);
        Diagnostics.capturePreviousExitInfo(this);
        Diagnostics.logEvent(this, "launcher", "onCreate");
    }

    @Override
    protected void onResume() {
        super.onResume();
        Diagnostics.logEvent(this, "launcher", "onResume");
        refreshState();
    }

    private void buildUi() {
        float density = getResources().getDisplayMetrics().density;
        int pad = (int) (16 * density);

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(0xFF101418);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad, pad, pad);
        scroll.addView(root, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView title = new TextView(this);
        title.setText("GTA SA-MP");
        title.setTextColor(0xFFF3D27A);
        title.setTextSize(26);
        title.setGravity(Gravity.CENTER_HORIZONTAL);
        root.addView(title);

        TextView folder = new TextView(this);
        folder.setText("SA-MP data folder: " + SAMP_DIR);
        folder.setTextColor(0xFFB8C4CC);
        folder.setTextSize(13);
        folder.setGravity(Gravity.CENTER_HORIZONTAL);
        folder.setPadding(0, (int) (4 * density), 0, pad);
        root.addView(folder);

        root.addView(label("Server address"));
        LinearLayout serverRow = new LinearLayout(this);
        serverRow.setOrientation(LinearLayout.HORIZONTAL);
        hostView = edit(prefs.getString(LauncherSettings.KEY_SAMP_HOST, ""), "Server IP", false);
        portView = edit(String.valueOf(prefs.getInt(LauncherSettings.KEY_SAMP_PORT, 7777)), "Port", true);
        serverRow.addView(hostView, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        serverRow.addView(portView, new LinearLayout.LayoutParams((int) (100 * density),
                ViewGroup.LayoutParams.WRAP_CONTENT));
        root.addView(serverRow);

        root.addView(label("Nickname"));
        nickView = edit(prefs.getString(LauncherSettings.KEY_SAMP_NICK, "Player"), "Nickname", false);
        root.addView(nickView);

        root.addView(label("Server join password (optional, leave empty for open servers)"));
        // Not saved: a password kept from an earlier server would be sent to the
        // next server too, and an open server rejects a join password.
        passwordView = edit("", "Leave empty for open servers", false);
        passwordView.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        root.addView(passwordView);
        TextView joinNote = new TextView(this);
        joinNote.setText("Only for a server that has a join password before you connect. This is not the in-game login dialog password (for example, the test server asks for 'test' after you join).");
        joinNote.setTextColor(0xFF9CC4E4);
        joinNote.setTextSize(11);
        joinNote.setPadding(0, (int) (2 * density), 0, 0);
        root.addView(joinNote);

        root.addView(label("Source game folder (for the first setup)"));
        sourceView = edit(prefs.getString(LauncherSettings.KEY_DIR, DEFAULT_SOURCE), "GTA-SA folder", false);
        root.addView(sourceView);

        statusView = new TextView(this);
        statusView.setTextColor(0xFFFFFFFF);
        statusView.setTextSize(13);
        statusView.setPadding(0, pad, 0, (int) (4 * density));
        root.addView(statusView);

        progressView = new TextView(this);
        progressView.setTextColor(0xFF9CC4E4);
        progressView.setTextSize(12);
        progressView.setPadding(0, 0, 0, (int) (8 * density));
        root.addView(progressView);

        final Button storageButton = new Button(this);
        storageButton.setText("Allow storage access");
        storageButton.setAllCaps(false);
        storageButton.setOnClickListener(v -> requestStorageAccess());
        root.addView(storageButton, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        prepareButton = new Button(this);
        prepareButton.setText("Prepare clean SA-MP folder");
        prepareButton.setAllCaps(false);
        prepareButton.setOnClickListener(v -> confirmPrepare());
        root.addView(prepareButton, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        playButton = new Button(this);
        playButton.setText("Play SA-MP");
        playButton.setAllCaps(false);
        playButton.setTextSize(18);
        playButton.setOnClickListener(v -> play());
        LinearLayout.LayoutParams playParams = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                (int) (56 * density));
        playParams.topMargin = (int) (8 * density);
        root.addView(playButton, playParams);

        TextView note = new TextView(this);
        note.setText("The clean folder is separate from the offline GTA-SA folder. "
                + "It gets data, models, audio, text, anim and SAMP only; movies, saves, user files "
                + "and PC program files are left out.");
        note.setTextColor(0xFF9AA7B0);
        note.setTextSize(11);
        note.setPadding(0, pad, 0, 0);
        root.addView(note);

        setContentView(scroll);
    }

    private TextView label(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(0xFFB8C4CC);
        view.setTextSize(12);
        view.setPadding(0, (int) (8 * getResources().getDisplayMetrics().density), 0, 0);
        return view;
    }

    private EditText edit(String value, String hint, boolean number) {
        EditText view = new EditText(this);
        view.setText(value);
        view.setHint(hint);
        view.setSingleLine(true);
        view.setTextColor(0xFFFFFFFF);
        view.setHintTextColor(0xFF77838C);
        if (number)
            view.setInputType(InputType.TYPE_CLASS_NUMBER);
        return view;
    }

    private boolean hasStorageAccess() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
            return Environment.isExternalStorageManager();
        return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private void requestStorageAccess() {
        if (hasStorageAccess())
            return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivity(intent);
            } catch (Exception e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        } else {
            requestPermissions(new String[]{Manifest.permission.WRITE_EXTERNAL_STORAGE,
                    Manifest.permission.READ_EXTERNAL_STORAGE}, REQUEST_STORAGE);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        refreshState();
    }

    private File sampFolder() {
        return new File(SAMP_DIR);
    }

    private boolean fileOk(File dir, String name) {
        File file = new File(dir, name);
        return file.exists();
    }

    private void refreshState() {
        boolean storage = hasStorageAccess();
        File dir = sampFolder();
        boolean base = fileOk(dir, "data/gta.dat") && fileOk(dir, "models/gta3.img");
        boolean samp = fileOk(dir, "SAMP/SAMP.IMG") || fileOk(dir, "SAMP/SAMP.IDE");
        StringBuilder text = new StringBuilder();
        text.append(storage ? "[OK] Storage access" : "[NEEDED] Storage access").append('\n');
        text.append(base ? "[OK] Base game files in " + dir : "[NEEDED] Base game files in " + dir).append('\n');
        text.append(samp ? "[OK] SA-MP files in " + new File(dir, "SAMP")
                : "[NEEDED] SA-MP files in " + new File(dir, "SAMP")).append('\n');
        statusView.setText(text);
        boolean ready = storage && base && samp;
        playButton.setEnabled(ready && !copying);
        prepareButton.setEnabled(storage && !copying);
    }

    private void confirmPrepare() {
        if (!hasStorageAccess()) {
            requestStorageAccess();
            return;
        }
        if (copying)
            return;
        final String source = sourceView.getText().toString().trim();
        if (source.isEmpty()) {
            Toast.makeText(this, "Enter the source game folder", Toast.LENGTH_SHORT).show();
            return;
        }
        new AlertDialog.Builder(this)
                .setTitle("Prepare clean SA-MP folder")
                .setMessage("This deletes " + SAMP_DIR + " and copies the SA-MP files from:\n" + source
                        + "\n\nOnly data, models, audio, text, anim and SAMP are copied.")
                .setPositiveButton("Prepare", (dialog, which) -> startPrepare(source))
                .setNegativeButton("Cancel", null)
                .show();
    }

    private void startPrepare(final String source) {
        prefs.edit().putString(LauncherSettings.KEY_DIR, source).apply();
        copying = true;
        refreshState();
        progressView.setText("Starting...");
        new Thread(() -> {
            final StringBuilder log = new StringBuilder();
            boolean ok = prepareFolder(new File(source), sampFolder(), log);
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed())
                    return;
                copying = false;
                progressView.setText(ok ? "Setup finished." : "Setup failed.\n" + log);
                refreshState();
            });
        }, "samp-setup").start();
    }

    private boolean prepareFolder(File source, File target, final StringBuilder log) {
        if (!source.isDirectory()) {
            log.append("Source folder not found: ").append(source);
            return false;
        }
        try {
            deleteRecursive(target);
            if (!target.mkdirs() && !target.isDirectory())
                throw new IOException("cannot create " + target);
            for (String name : BASE_DIRS) {
                File from = new File(source, name);
                if (from.isDirectory()) {
                    postProgress("Copying " + name + "...");
                    copyTree(from, new File(target, name), log);
                }
            }
            for (String name : ROOT_FILES) {
                File from = new File(source, name);
                if (from.isFile())
                    copyFile(from, new File(target, name));
            }
            File samp = new File(source, "SAMP");
            if (!samp.isDirectory())
                samp = new File(source, "samp");
            if (samp.isDirectory()) {
                postProgress("Copying SAMP...");
                copyTree(samp, new File(target, "SAMP"), log);
            } else {
                log.append("No SAMP folder in the source (SAMP.IMG/SAMP.IDE missing). ");
            }
        } catch (IOException e) {
            log.append(e.getMessage());
            return false;
        }
        return true;
    }

    private void postProgress(final String message) {
        runOnUiThread(() -> {
            if (!isFinishing() && !isDestroyed())
                progressView.setText(message);
        });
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
        return text == null ? "" : text.toLowerCase(java.util.Locale.US);
    }

    private static boolean skipDir(String name) {
        String l = lower(name);
        for (String skip : SKIP_DIRS) {
            if (l.equals(skip) || l.startsWith("modloader"))
                return true;
        }
        return false;
    }

    private static boolean skipFile(String name) {
        String l = lower(name);
        for (String ext : SKIP_EXTS) {
            if (l.endsWith(ext))
                return true;
        }
        return false;
    }

    private static void copyTree(File from, File to, StringBuilder log) throws IOException {
        if (from.isDirectory()) {
            if (skipDir(from.getName()))
                return;
            if (!to.exists() && !to.mkdirs())
                throw new IOException("cannot create " + to);
            File[] children = from.listFiles();
            if (children != null) {
                for (File child : children)
                    copyTree(child, new File(to, child.getName()), log);
            }
            return;
        }
        if (skipFile(from.getName()) || !from.isFile())
            return;
        copyFile(from, to);
    }

    private static void copyFile(File from, File to) throws IOException {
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

    private boolean writeLauncherConf() {
        StringBuilder out = new StringBuilder();
        out.append("datadir=").append(SAMP_DIR).append('\n');
        out.append("renderer=").append(prefs.getString(LauncherSettings.KEY_RENDERER, LauncherSettings.RENDERER))
                .append('\n');
        out.append("fullscreen=1\n");
        out.append("audio=").append(prefs.getBoolean(LauncherSettings.KEY_AUDIO, true) ? "on" : "off").append('\n');
        out.append("shadows=").append(prefs.getString(LauncherSettings.KEY_SHADOWS,
                LauncherSettings.DEFAULT_SHADOWS)).append('\n');
        try (java.io.FileWriter writer = new java.io.FileWriter(new File(getFilesDir(), "launcher.conf"))) {
            writer.write(out.toString());
            return true;
        } catch (IOException e) {
            Toast.makeText(this, "Could not write settings: " + e.getMessage(), Toast.LENGTH_LONG).show();
            return false;
        }
    }

    private void play() {
        if (!hasStorageAccess()) {
            requestStorageAccess();
            return;
        }
        String host = hostView.getText().toString().trim();
        String nick = nickView.getText().toString().trim();
        String password = passwordView != null ? passwordView.getText().toString() : "";
        int port = 7777;
        try {
            port = Integer.parseInt(portView.getText().toString().trim());
        } catch (NumberFormatException ignored) {
        }
        if (host.isEmpty() || nick.isEmpty()) {
            Toast.makeText(this, "Enter the server address and a nickname", Toast.LENGTH_SHORT).show();
            return;
        }
        if (port <= 0 || port > 65535)
            port = 7777;
        Diagnostics.logEvent(this, "launcher", "play host=" + host + " port=" + port + " nick=" + nick
                + " joinPassword=" + (password.isEmpty() ? "none" : "set"));
        if (!writeLauncherConf())
            return;
        prefs.edit()
                .putString(LauncherSettings.KEY_DIR, SAMP_DIR)
                .putString(LauncherSettings.KEY_SAMP_HOST, host)
                .putInt(LauncherSettings.KEY_SAMP_PORT, port)
                .putString(LauncherSettings.KEY_SAMP_NICK, nick)
                .remove(LauncherSettings.KEY_SAMP_PASSWORD)
                .apply();
        Intent intent = new Intent(this, GameActivity.class);
        intent.putExtra("samp_host", host);
        intent.putExtra("samp_port", port);
        intent.putExtra("samp_nick", nick);
        intent.putExtra("samp_password", password);
        startActivity(intent);
        Diagnostics.logEvent(this, "launcher", "GameActivity started");
    }
}
