package mu.alma.gtasa.port;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Freeze diagnostics for the UI thread. It keeps three files next to port.log in the
 * game folder (or the app's files folder when that folder is not writable):
 *   samp-trace.log  timestamped connect / reject / teardown events and the ANR exit
 *                   reason and trace that Android saved for the previous process
 *   freeze.log      all Java thread stacks plus the native thread stacks when the UI
 *                   thread makes no progress for 3.5 s, written before Android's ANR
 *                   dialog appears
 * The files are flushed on every write, so they survive a force close.
 */
final class Diagnostics {
    private static final String TAG = "gtasa-diag";
    private static final String WATCHDOG_PREFS = "diagnostics";
    private static final String KEY_LAST_EXIT_TS = "last_exit_ts";
    private static final long STALL_MS = 3500L;
    private static final long BEAT_MS = 250L;

    private static volatile long lastBeatNs;
    private static boolean watchdogStarted;

    private Diagnostics() {
    }

    static synchronized File logFile(Context context, String name) {
        SharedPreferences prefs = context.getSharedPreferences(LauncherSettings.PREFS, Context.MODE_PRIVATE);
        String dir = prefs.getString(LauncherSettings.KEY_DIR, LauncherSettings.DEFAULT_DIR);
        File first = new File(dir != null ? dir : LauncherSettings.DEFAULT_DIR, name);
        File parent = first.getParentFile();
        if (parent != null && parent.isDirectory() && parent.canWrite())
            return first;
        File second = new File(LauncherSettings.DEFAULT_DIR, name);
        parent = second.getParentFile();
        if (parent != null && parent.isDirectory() && parent.canWrite())
            return second;
        return new File(context.getFilesDir(), name);
    }

    static synchronized void appendText(File file, String text) {
        try (FileOutputStream stream = new FileOutputStream(file, true)) {
            stream.write(text.getBytes(StandardCharsets.UTF_8));
        } catch (Exception e) {
            Log.e(TAG, "could not write " + file, e);
        }
    }

    static synchronized void logEvent(Context context, String category, String message) {
        try {
            String stamp = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US).format(new Date());
            appendText(logFile(context, "samp-trace.log"),
                    stamp + " [" + category + "] " + message + "\n");
        } catch (Throwable ignored) {
            // diagnostics must never break the game
        }
    }

    /** Starts the process-wide UI thread watchdog once. Must be called on the main thread. */
    static synchronized void startWatchdog(Context context) {
        if (watchdogStarted)
            return;
        watchdogStarted = true;
        final Context app = context.getApplicationContext();
        final Handler handler = new Handler(Looper.getMainLooper());
        lastBeatNs = System.nanoTime();
        final Runnable beat = new Runnable() {
            @Override
            public void run() {
                lastBeatNs = System.nanoTime();
                handler.postDelayed(this, BEAT_MS);
            }
        };
        handler.postDelayed(beat, BEAT_MS);
        Thread thread = new Thread(() -> {
            boolean reported = false;
            long stallStart = 0;
            while (true) {
                try {
                    Thread.sleep(BEAT_MS);
                } catch (InterruptedException e) {
                    return;
                }
                long now = System.nanoTime();
                long last = lastBeatNs;
                if (now - last >= STALL_MS * 1000000L) {
                    if (!reported) {
                        reported = true;
                        stallStart = last;
                        writeFreezeReport(app, (now - last) / 1000000L);
                    }
                } else if (reported && last > stallStart) {
                    reported = false;
                    logEvent(app, "watchdog", "main thread resumed after "
                            + ((last - stallStart) / 1000000L) + " ms");
                }
            }
        }, "UiWatchdog");
        thread.setDaemon(true);
        thread.start();
    }

    private static void writeFreezeReport(Context context, long stallMs) {
        try {
            StringBuilder out = new StringBuilder();
            String stamp = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US).format(new Date());
            out.append("\n*** UI THREAD STALL: ").append(stallMs).append(" ms at ").append(stamp).append(" ***\n");
            out.append("process: pid ").append(Process.myPid())
                    .append(", build ").append(versionName(context)).append('\n');
            out.append("java threads:\n");
            Map<Thread, StackTraceElement[]> traces = Thread.getAllStackTraces();
            Thread main = Looper.getMainLooper().getThread();
            appendThread(out, main, traces.get(main));
            for (Map.Entry<Thread, StackTraceElement[]> entry : traces.entrySet()) {
                if (entry.getKey() == main)
                    continue;
                appendThread(out, entry.getKey(), entry.getValue());
            }
            out.append("*** END JAVA THREADS ***\n");
            File file = logFile(context, "freeze.log");
            appendText(file, out.toString());
            try {
                nativeDumpThreads("UI thread stalled " + stallMs + " ms", file.getAbsolutePath());
            } catch (Throwable error) {
                appendText(file, "native thread dump unavailable: " + error + "\n");
            }
            Log.e(TAG, "UI thread stall report written to " + file);
        } catch (Throwable error) {
            Log.e(TAG, "could not write the stall report", error);
        }
    }

    private static void appendThread(StringBuilder out, Thread thread, StackTraceElement[] stack) {
        if (thread == null)
            return;
        out.append("thread \"").append(thread.getName()).append("\" state=").append(thread.getState())
                .append(" daemon=").append(thread.isDaemon()).append(" id=").append(thread.getId()).append('\n');
        if (stack != null) {
            for (StackTraceElement frame : stack)
                out.append("    at ").append(frame).append('\n');
        }
    }

    /** Reads the exit reason and the ANR trace Android saved for the previous process, API 30+. */
    static synchronized void capturePreviousExitInfo(Context context) {
        if (Build.VERSION.SDK_INT < 30)
            return;
        try {
            captureExitInfo30(context);
        } catch (Throwable error) {
            Log.e(TAG, "exit info failed", error);
        }
    }

    private static void captureExitInfo30(Context context) throws Exception {
        ActivityManager manager = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
        if (manager == null)
            return;
        SharedPreferences prefs = context.getSharedPreferences(WATCHDOG_PREFS, Context.MODE_PRIVATE);
        long lastTs = prefs.getLong(KEY_LAST_EXIT_TS, 0);
        List<ApplicationExitInfo> reasons =
                new ArrayList<>(manager.getHistoricalProcessExitReasons(context.getPackageName(), 0, 8));
        if (reasons.isEmpty())
            return;
        Collections.sort(reasons, new Comparator<ApplicationExitInfo>() {
            @Override
            public int compare(ApplicationExitInfo a, ApplicationExitInfo b) {
                return Long.compare(a.getTimestamp(), b.getTimestamp());
            }
        });
        long newest = lastTs;
        for (ApplicationExitInfo info : reasons) {
            long ts = info.getTimestamp();
            if (ts <= lastTs)
                continue;
            if (ts > newest)
                newest = ts;
            StringBuilder out = new StringBuilder();
            out.append("\n*** PREVIOUS PROCESS EXIT: ").append(formatTime(ts)).append(" ***\n");
            out.append("reason: ").append(reasonName(info.getReason()))
                    .append(" (").append(info.getReason()).append(")\n");
            out.append("process: ").append(info.getProcessName()).append(", pid ").append(info.getPid())
                    .append(", status ").append(info.getStatus())
                    .append(", importance ").append(info.getImportance()).append('\n');
            if (info.getDescription() != null)
                out.append("description: ").append(info.getDescription()).append('\n');
            InputStream trace = null;
            try {
                trace = info.getTraceInputStream();
            } catch (Throwable ignored) {
                // no trace stream for this exit reason
            }
            if (trace != null) {
                try {
                    byte[] buffer = new byte[8192];
                    int total = 0;
                    int read;
                    while (total < 524288 && (read = trace.read(buffer)) > 0) {
                        out.append(new String(buffer, 0, read, StandardCharsets.UTF_8));
                        total += read;
                    }
                    out.append("\n*** END EXIT TRACE ***\n");
                } catch (Throwable error) {
                    out.append("(trace read failed: ").append(error).append(")\n");
                } finally {
                    try {
                        trace.close();
                    } catch (IOException ignored) {
                    }
                }
            } else {
                out.append("(no trace stream)\n");
            }
            appendText(logFile(context, "samp-trace.log"), out.toString());
        }
        if (newest > lastTs)
            prefs.edit().putLong(KEY_LAST_EXIT_TS, newest).apply();
    }

    private static String formatTime(long ms) {
        return new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US).format(new Date(ms));
    }

    private static String reasonName(int reason) {
        switch (reason) {
            case ApplicationExitInfo.REASON_EXIT_SELF:
                return "EXIT_SELF";
            case ApplicationExitInfo.REASON_SIGNALED:
                return "SIGNALED";
            case ApplicationExitInfo.REASON_LOW_MEMORY:
                return "LOW_MEMORY";
            case ApplicationExitInfo.REASON_CRASH:
                return "CRASH";
            case ApplicationExitInfo.REASON_CRASH_NATIVE:
                return "CRASH_NATIVE";
            case ApplicationExitInfo.REASON_ANR:
                return "ANR";
            case ApplicationExitInfo.REASON_INITIALIZATION_FAILURE:
                return "INITIALIZATION_FAILURE";
            case ApplicationExitInfo.REASON_PERMISSION_CHANGE:
                return "PERMISSION_CHANGE";
            case ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE:
                return "EXCESSIVE_RESOURCE_USAGE";
            case ApplicationExitInfo.REASON_USER_REQUESTED:
                return "USER_REQUESTED";
            case ApplicationExitInfo.REASON_USER_STOPPED:
                return "USER_STOPPED";
            case ApplicationExitInfo.REASON_DEPENDENCY_DIED:
                return "DEPENDENCY_DIED";
            case ApplicationExitInfo.REASON_OTHER:
                return "OTHER";
            default:
                return "UNKNOWN";
        }
    }

    private static String versionName(Context context) {
        try {
            PackageInfo info = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            return info.versionName + " (" + info.versionCode + ")";
        } catch (Exception e) {
            return "unknown";
        }
    }

    private static native void nativeDumpThreads(String why, String path);
}
