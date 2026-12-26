/*
 * The Android entry point.
 *
 * SDLActivity loads libSDL2.so and libmain.so and calls SDL_main (SDL.h renames
 * main() to it). This sets up the folders the game expects, redirects the
 * game's stdout/stderr to logcat, and runs the Linux port's entry point
 * (port/linux/platform/osw_linux.cpp, gtasa_main).
 *
 * The game files are the player's own: /storage/emulated/0/GTA-SA must hold
 * models/, data/, audio/ ... (models/gta3.img and data/gta.dat are checked by
 * PortSelectDataDirectory). Nothing of the game ships in the APK.
 */

#include <SDL.h>

#include <android/log.h>
#include <jni.h>

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LOG_TAG "gtasa-android"

/* Bumped with build.gradle's versionName: the launcher shows the same string, so a
 * report can tell a new build from an old one at a glance. */
#ifndef PORT_VERSION
#define PORT_VERSION "26.1.5-touch"
#endif

/* The SA-MP-only app uses its own data folder, separate from the offline game. */
#define GAME_DIR "/storage/emulated/0/GTASA-SAMP"

extern int gtasa_main(int argc, char **argv);

/* crash_report.cpp (the Linux port's platform layer): names the build and snapshots device details. */
extern void PortCrashSetVersion(const char *version);
extern void PortCrashPrepare(const char *logPath);

/* The touch overlay's virtual game controller (platform/window_sdl2.cpp). The pad is
 * attached when the window starts; these two calls move its sticks and press its
 * buttons, so the game runs in its console mode without a physical controller. */
extern void PortVirtualPadAxis(int axis, int value);
extern void PortVirtualPadButton(int button, int down);

/* The activity's pause and resume (platform/osw_linux.cpp): the render thread lets go
 * of the GL context before Android destroys the surface, and takes it back on return. */
extern void PortAndroidActivityPaused(int paused);

/* The frame rate the game drew in the last second (platform/osw_linux.cpp). */
extern int PortFrameRate(void);

/* Mission retry/skip (platform/mission_tools.cpp). The failure dialog calls these. */
extern void PortMissionRetry(void);
extern void PortMissionSkip(void);
extern void PortMissionDismissPrompt(void);

/* All native thread stacks appended to a file by the Java UI watchdog (hang_watchdog.cpp). */
extern void PortHangDumpToFile(const char *why, const char *path);

/* Unblock the game thread's render queue wait when the activity finishes (rq/RenderQueue.cpp). */
extern void PortRenderQueueSetFinishing(void);

/* SA-MP client bridge (port/linux/platform/samp/samp_bridge.cpp). */
#include "samp_bridge.h"
extern void PortSampInit(const char *userDir);
extern void PortSampDisconnect(void);
extern int PortSampSendChat(const char *message);
extern void PortSampGetStatus(char *out, int outSize);
extern int PortSampPopChat(char *out, int outSize);
extern int PortSampPopLog(char *out, int outSize);
extern int PortSampGetSyncDebug(char *out, int outSize);
extern int PortSampGetPhase(void);
extern int PortSampGetClassCount(void);
extern int PortSampGetSelectedClass(void);
extern int PortSampHasSpawnInfo(void);
extern int PortSampIsSpawned(void);
extern int PortSampRequestClass(int classId);
extern int PortSampRequestSpawn(void);

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSetPaused(JNIEnv *env, jclass clazz, jboolean paused)
{
    (void)env;
    (void)clazz;
    PortAndroidActivityPaused(paused ? 1 : 0);
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSetFinishing(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    PortRenderQueueSetFinishing();
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_Diagnostics_nativeDumpThreads(JNIEnv *env, jclass clazz, jstring why,
                                                                             jstring path)
{
    (void)clazz;
    const char *whyChars = why ? (*env)->GetStringUTFChars(env, why, NULL) : NULL;
    const char *pathChars = path ? (*env)->GetStringUTFChars(env, path, NULL) : NULL;
    PortHangDumpToFile(whyChars ? whyChars : "UI thread stall", pathChars ? pathChars : "");
    if (whyChars)
        (*env)->ReleaseStringUTFChars(env, why, whyChars);
    if (pathChars)
        (*env)->ReleaseStringUTFChars(env, path, pathChars);
}

JNIEXPORT jint JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeFrameRate(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortFrameRate();
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeMissionRetry(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    PortMissionRetry();
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeMissionSkip(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    PortMissionSkip();
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeMissionDismiss(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    PortMissionDismissPrompt();
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampConnect(JNIEnv *env, jclass clazz, jstring host,
                                                                            jint port, jstring nickname,
                                                                            jstring password)
{
    (void)clazz;
    const char *hostChars = host ? (*env)->GetStringUTFChars(env, host, NULL) : NULL;
    const char *nickChars = nickname ? (*env)->GetStringUTFChars(env, nickname, NULL) : NULL;
    const char *passChars = password ? (*env)->GetStringUTFChars(env, password, NULL) : NULL;
    PortSampConnectEx(hostChars ? hostChars : "", (int)port, nickChars ? nickChars : "",
                      passChars ? passChars : "");
    if (hostChars)
        (*env)->ReleaseStringUTFChars(env, host, hostChars);
    if (nickChars)
        (*env)->ReleaseStringUTFChars(env, nickname, nickChars);
    if (passChars)
        (*env)->ReleaseStringUTFChars(env, password, passChars);
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampDisconnect(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    PortSampDisconnect();
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampSendChat(JNIEnv *env, jclass clazz,
                                                                                  jstring message)
{
    (void)clazz;
    if (!message)
        return JNI_FALSE;
    const char *chars = (*env)->GetStringUTFChars(env, message, NULL);
    int ok = chars ? PortSampSendChat(chars) : 0;
    if (chars)
        (*env)->ReleaseStringUTFChars(env, message, chars);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetStatus(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    char buffer[512];
    buffer[0] = 0;
    PortSampGetStatus(buffer, (int)sizeof(buffer));
    return (*env)->NewStringUTF(env, buffer);
}

JNIEXPORT jstring JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampPopChat(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    char buffer[600];
    if (!PortSampPopChat(buffer, (int)sizeof(buffer)))
        return NULL;
    return (*env)->NewStringUTF(env, buffer);
}

JNIEXPORT jstring JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampPopLog(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    char buffer[600];
    if (!PortSampPopLog(buffer, (int)sizeof(buffer)))
        return NULL;
    return (*env)->NewStringUTF(env, buffer);
}

JNIEXPORT jstring JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetSyncDebug(JNIEnv *env, jclass clazz)
{
    char buffer[16384];
    buffer[0] = 0;
    PortSampGetSyncDebug(buffer, (int)sizeof(buffer));
    return (*env)->NewStringUTF(env, buffer);
}

JNIEXPORT jint JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetPhase(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampGetPhase();
}

JNIEXPORT jint JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetClassCount(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampGetClassCount();
}

JNIEXPORT jint JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetSelectedClass(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampGetSelectedClass();
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampHasSpawnInfo(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampHasSpawnInfo() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampIsSpawned(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampIsSpawned() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampRequestClass(JNIEnv *env, jclass clazz,
                                                                                      jint classId)
{
    (void)env;
    (void)clazz;
    return PortSampRequestClass((int)classId) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampRequestSpawn(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampRequestSpawn() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampSendDialogResponse(
    JNIEnv *env, jclass clazz, jint dialogId, jint response, jint listItem, jstring text)
{
    (void)clazz;
    const char *chars = text ? (*env)->GetStringUTFChars(env, text, NULL) : NULL;
    int ok = PortSampSendDialogResponse((int)dialogId, (int)response, (int)listItem, chars ? chars : "");
    if (chars)
        (*env)->ReleaseStringUTFChars(env, text, chars);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampRequestScores(JNIEnv *env, jclass clazz)
{
    (void)env;
    (void)clazz;
    return PortSampRequestScores() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetDialog(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    SampDialogInfo d;
    PortSampGetDialog(&d);
    if (!d.active)
        return NULL;
    char buffer[5000];
    snprintf(buffer, sizeof(buffer), "%u\x1f%d\x1f%d\x1f%s\x1f%s\x1f%s\x1f%s", d.serial, d.id, d.style, d.title,
             d.button1, d.button2, d.body);
    return (*env)->NewStringUTF(env, buffer);
}

JNIEXPORT jstring JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetGameText(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    SampGameTextInfo t;
    PortSampGetGameText(&t);
    if (!t.active || t.text[0] == 0)
        return NULL;
    char buffer[700];
    snprintf(buffer, sizeof(buffer), "%u\x1f%d\x1f%d\x1f%s", t.serial, t.style, t.durationMs, t.text);
    return (*env)->NewStringUTF(env, buffer);
}

JNIEXPORT jobjectArray JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetTextDraws(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    static SampTextDrawInfo draws[SAMP_BRIDGE_MAX_TEXT_DRAWS];
    int count = PortSampGetTextDraws(draws, SAMP_BRIDGE_MAX_TEXT_DRAWS);
    jclass strClass = (*env)->FindClass(env, "java/lang/String");
    jobjectArray array = (*env)->NewObjectArray(env, count, strClass, NULL);
    for (int i = 0; i < count; ++i)
    {
        char buffer[1024];
        snprintf(buffer, sizeof(buffer), "%u\x1f%d\x1f%.5f\x1f%.5f\x1f%.5f\x1f%.5f\x1f%u\x1f%d\x1f%d\x1f%u\x1f%u\x1f%d\x1f%d\x1f%.5f\x1f%.5f\x1f%s",
                 draws[i].serial, draws[i].id, draws[i].posX, draws[i].posY, draws[i].letterSizeX,
                 draws[i].letterSizeY, draws[i].letterColour, draws[i].style, draws[i].flags, draws[i].boxColour,
                 draws[i].backgroundColour, draws[i].shadow, draws[i].outline, draws[i].textSizeX,
                 draws[i].textSizeY, draws[i].text);
        jstring s = (*env)->NewStringUTF(env, buffer);
        (*env)->SetObjectArrayElement(env, array, i, s);
        (*env)->DeleteLocalRef(env, s);
    }
    return array;
}

JNIEXPORT jobjectArray JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetScreenLabels(JNIEnv *env,
                                                                                             jclass clazz)
{
    (void)clazz;
    static SampScreenLabel labels[SAMP_BRIDGE_MAX_SCREEN_LABELS];
    int count = PortSampGetScreenLabels(labels, SAMP_BRIDGE_MAX_SCREEN_LABELS);
    jclass strClass = (*env)->FindClass(env, "java/lang/String");
    jobjectArray array = (*env)->NewObjectArray(env, count, strClass, NULL);
    for (int i = 0; i < count; ++i)
    {
        if (!labels[i].active)
            continue;
        char buffer[700];
        snprintf(buffer, sizeof(buffer), "%.2f\x1f%.2f\x1f%u\x1f%.2f\x1f%.2f\x1f%s", labels[i].screenX, labels[i].screenY,
                 labels[i].colour, labels[i].health, labels[i].armour, labels[i].text);
        jstring s = (*env)->NewStringUTF(env, buffer);
        (*env)->SetObjectArrayElement(env, array, i, s);
        (*env)->DeleteLocalRef(env, s);
    }
    return array;
}

JNIEXPORT jobjectArray JNICALL Java_mu_alma_gtasa_port_GameActivity_nativeSampGetScores(JNIEnv *env, jclass clazz)
{
    (void)clazz;
    static SampScoreInfo scores[SAMP_BRIDGE_MAX_SCORES];
    int count = PortSampGetScores(scores, SAMP_BRIDGE_MAX_SCORES);
    jclass strClass = (*env)->FindClass(env, "java/lang/String");
    jobjectArray array = (*env)->NewObjectArray(env, count, strClass, NULL);
    for (int i = 0; i < count; ++i)
    {
        char buffer[128];
        snprintf(buffer, sizeof(buffer), "%d\x1f%d\x1f%d", scores[i].id, scores[i].score, scores[i].ping);
        jstring s = (*env)->NewStringUTF(env, buffer);
        (*env)->SetObjectArrayElement(env, array, i, s);
        (*env)->DeleteLocalRef(env, s);
    }
    return array;
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_TouchControlsView_nativePadAxis(JNIEnv *env, jclass clazz, jint axis,
                                                                               jint value)
{
    (void)env;
    (void)clazz;
    PortVirtualPadAxis((int)axis, (int)value);
}

JNIEXPORT void JNICALL Java_mu_alma_gtasa_port_TouchControlsView_nativePadButton(JNIEnv *env, jclass clazz, jint button,
                                                                                 jboolean down)
{
    (void)env;
    (void)clazz;
    PortVirtualPadButton((int)button, down ? 1 : 0);
}

/* ---- the game's stdout/stderr into logcat and a file --------------------- */

/* The same output, in the player's game folder: the launcher's Copy log action
 * reads it, so a freeze or a silent game can be diagnosed without adb. */
static FILE *port_log;
static int port_log_fd = -1;

static void port_log_open(const char *dir)
{
    char path[1024];
    time_t now;
    struct tm when;
    char stamp[64];

    if (port_log)
        return;
    snprintf(path, sizeof(path), "%s/port.log", dir);
    port_log = fopen(path, "a");
    if (!port_log)
        return;  /* no storage access, or a folder that is not there: logcat only */
    port_log_fd = fileno(port_log);
    now = time(NULL);
    localtime_r(&now, &when);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &when);
    fprintf(port_log, "\n==== GTA SA Port %s, %s ====\n", PORT_VERSION, stamp);
    fprintf(port_log, "game folder: %s\n", dir);
    fflush(port_log);
}

/* Written straight to port.log from a signal handler (osw_linux.cpp's CrashHandler):
 * the reader thread below dies with the process, so a line sent through the pipe at
 * crash time can be lost. Async-signal-safe: write and fsync only, no stdio. */
void PortLogDirect(const char *text, int length)
{
    int fd = port_log_fd;
    if (fd >= 0) {
        int offset = 0;
        while (offset < length) {
            ssize_t n = write(fd, text + offset, (size_t)(length - offset));
            if (n <= 0)
                break;
            offset += (int)n;
        }
        fsync(fd);
    }
    int offset = 0;
    while (offset < length) {
        ssize_t n = write(STDERR_FILENO, text + offset, (size_t)(length - offset));
        if (n <= 0)
            break;
        offset += (int)n;
    }
}

static void *logcat_reader(void *arg)
{
    int fd = (int)(intptr_t)arg;
    char buffer[1024];

    for (;;) {
        ssize_t n = read(fd, buffer, sizeof(buffer) - 1);
        if (n <= 0)
            break;
        buffer[n] = 0;
        __android_log_write(ANDROID_LOG_INFO, LOG_TAG, buffer);
        if (port_log) {
            fwrite(buffer, 1, (size_t)n, port_log);
            fflush(port_log);
        }
    }
    return NULL;
}

static void logcat_start(void)
{
    int fds[2];
    pthread_t thread;

    if (pipe(fds) != 0)
        return;
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    close(fds[1]);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    if (pthread_create(&thread, NULL, logcat_reader, (void *)(intptr_t)fds[0]) == 0)
        pthread_detach(thread);
}

/* ---- the folders --------------------------------------------------------- */

static int game_files_at(const char *dir)
{
    char path[1024];

    snprintf(path, sizeof(path), "%s/models/gta3.img", dir);
    if (access(path, R_OK) != 0)
        return 0;
    snprintf(path, sizeof(path), "%s/data/gta.dat", dir);
    return access(path, R_OK) == 0;
}

/* Copies a file when the destination is missing: the saves and settings made while the port
 * kept the user folder in the app's private storage. */
static void copy_if_missing(const char *from, const char *to)
{
    FILE *in;
    FILE *out;
    char buffer[16384];
    size_t count;

    if (access(to, F_OK) == 0 || access(from, R_OK) != 0)
        return;
    in = fopen(from, "rb");
    if (!in)
        return;
    out = fopen(to, "wb");
    if (!out) {
        fclose(in);
        return;
    }
    while ((count = fread(buffer, 1, sizeof(buffer), in)) > 0)
        fwrite(buffer, 1, count, out);
    fclose(out);
    fclose(in);
}

/* One-time move of the saves and settings from the old private user folder to the new visible one. */
static void copy_old_user_files(const char *old_dir, const char *new_dir)
{
    static const char *names[] = {"GTASAsf1.b", "GTASAsf2.b", "GTASAsf3.b", "GTASAsf4.b",
                                  "GTASAsf5.b", "GTASAsf6.b", "GTASAsf7.b", "GTASAsf8.b",
                                  "gta_sa.set", "settings.ini", NULL};
    char from[1200];
    char to[1200];
    char marker[1200];
    FILE *done;
    int i;

    snprintf(marker, sizeof(marker), "%s/.migrated", new_dir);
    if (access(marker, F_OK) == 0)
        return;
    for (i = 0; names[i]; i++) {
        snprintf(from, sizeof(from), "%s/%s", old_dir, names[i]);
        snprintf(to, sizeof(to), "%s/%s", new_dir, names[i]);
        copy_if_missing(from, to);
    }
    done = fopen(marker, "wb");
    if (done)
        fclose(done);
}

/* The user's files (saves, gta_sa.set, settings, gallery) live in <game folder>/user, so a downloaded
 * GTASAsf1.b can be dropped in with a file manager, the way modloader folders used to be dropped into
 * the game folder. If that folder cannot be written (the all-files access was not granted), the app's
 * own private user folder is kept instead. */
static void choose_user_folder(const char *game_dir, const char *internal, char *user, unsigned size)
{
    char candidate[1024];

    snprintf(candidate, sizeof(candidate), "%s/user", game_dir);
    mkdir(candidate, 0770);
    if (access(candidate, W_OK) == 0) {
        if (internal && *internal) {
            char old[1024];
            snprintf(old, sizeof(old), "%s/user", internal);
            copy_old_user_files(old, candidate);
        }
        snprintf(user, size, "%s", candidate);
        return;
    }
    if (internal && *internal)
        snprintf(user, size, "%s/user", internal);
    else
        snprintf(user, size, "/data/data/mu.alma.gtasa.port/files/user");
}

/* The launcher's settings (GateActivity writes launcher.conf into the app's files
 * folder): the game folder, the video mode and fullscreen. The native port reads
 * these as the environment variables it already knows. */
static void read_launcher_conf(const char *internal, char *game_dir, size_t game_size)
{
    char path[1024];
    char line[2048];
    FILE *file;

    /* the process outlives the game (SDL unloads libmain.so, then starts it again for
     * the next session), so a setting the launcher no longer wants must not linger */
    unsetenv("GTASA_PORT_VIDEOMODE");
    unsetenv("GTASA_PORT_WINDOWED");
    unsetenv("GTASA_RENDERER");
    unsetenv("GTASA_PORT_AUDIO");
    unsetenv("GTASA_PORT_SHADOWS");

    snprintf(path, sizeof(path), "%s/launcher.conf", internal);
    file = fopen(path, "r");
    if (!file)
        return;
    while (fgets(line, sizeof(line), file)) {
        char *newline = strchr(line, '\n');
        char *equals;
        char *key;
        char *value;
        size_t length;

        if (newline)
            *newline = 0;
        equals = strchr(line, '=');
        if (!equals)
            continue;
        *equals = 0;
        key = line;
        value = equals + 1;
        length = strlen(value);
        while (length > 0 && (value[length - 1] == '\r' || value[length - 1] == ' '))
            value[--length] = 0;

        if (!strcmp(key, "datadir") && *value)
            snprintf(game_dir, game_size, "%s", value);
        else if (!strcmp(key, "resolution") && *value)
            setenv("GTASA_PORT_VIDEOMODE", value, 1);
        else if (!strcmp(key, "fullscreen") && strcmp(value, "0") == 0)
            setenv("GTASA_PORT_WINDOWED", "1", 1);
        else if (!strcmp(key, "renderer") && *value)
            setenv("GTASA_RENDERER", value, 1);
        else if (!strcmp(key, "audio") && !strcmp(value, "off"))
            setenv("GTASA_PORT_AUDIO", "off", 1);
        else if (!strcmp(key, "shadows") && *value)
            setenv("GTASA_PORT_SHADOWS", value, 1);
    }
    fclose(file);
}

int main(int argc, char **argv)
{
    static char game[1024];
    static char fallback[1024];
    static char user[1024];
    const char *dir;
    const char *external, *internal;
    char *args[2];
    int result;

    (void)argc;
    (void)argv;

    PortCrashSetVersion(PORT_VERSION);
    port_log_open(GAME_DIR);
    logcat_start();
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "GTA SA Port %s", PORT_VERSION);

    /* the launcher's settings, then the folders the game expects */
    internal = SDL_AndroidGetInternalStoragePath();
    game[0] = 0;
    if (internal) {
        read_launcher_conf(internal, game, sizeof(game));
        snprintf(user, sizeof(user), "%s/user", internal);
    } else {
        snprintf(user, sizeof(user), "/data/data/mu.alma.gtasa.port/files/user");
    }
    mkdir(user, 0770);

    dir = game[0] ? game : GAME_DIR;
    port_log_open(dir);  /* when the player keeps the game somewhere else */

    /* the player's folder, else the app's own external/internal folders (kept apart from
     * the launcher's path, which a fallback must not overwrite) */
    if (!game_files_at(dir)) {
        external = SDL_AndroidGetExternalStoragePath();
        if (external) {
            snprintf(fallback, sizeof(fallback), "%s/game", external);
            if (game_files_at(fallback)) {
                dir = fallback;
                __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "no game files at %s, using %s", game[0] ? game : GAME_DIR,
                                    dir);
            }
        }
    }
    if (!game_files_at(dir)) {
        internal = SDL_AndroidGetInternalStoragePath();
        if (internal) {
            snprintf(fallback, sizeof(fallback), "%s/game", internal);
            if (game_files_at(fallback)) {
                dir = fallback;
                __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "no game files at %s, using %s", game[0] ? game : GAME_DIR,
                                    dir);
            }
        }
    }

    setenv("GTASA_DATA", dir, 1);
    /* the user's files where a file manager can reach them: <game folder>/user */
    choose_user_folder(dir, internal, user, sizeof(user));
    mkdir(user, 0770);
    setenv("GTASA_USER_DIR", user, 1);
    /* SA-MP client: log to <user>/samp.log and queue debug lines for the game UI */
    PortSampInit(user);

    /* SA-MP-only mode: skip the offline intro, menu, missions and saves, and mount
     * the SA-MP assets from <game folder>/SAMP. */
    setenv("GTASA_SAMP_ONLY", "1", 1);
    {
        char sampDir[1200];
        snprintf(sampDir, sizeof(sampDir), "%s/SAMP", dir);
        setenv("GTASA_SAMP_DATA", sampDir, 1);
        __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "SA-MP data %s", sampDir);
    }

    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "game data %s", dir);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "user files %s", user);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "video mode %s%s",
                        getenv("GTASA_PORT_VIDEOMODE") ? getenv("GTASA_PORT_VIDEOMODE") : "native",
                        getenv("GTASA_PORT_WINDOWED") ? " (windowed)" : " (fullscreen)");
    fprintf(stderr, "GTA SA Port %s, audio %s\n", PORT_VERSION,
            getenv("GTASA_PORT_AUDIO") ? getenv("GTASA_PORT_AUDIO") : "on");

    if (chdir(dir) != 0)
        __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, "chdir %s failed", dir);

    PortCrashPrepare(NULL);

    /* the game reads argc/argv for --data and friends; the folders are set above */
    args[0] = (char *)"gta_sa";
    args[1] = NULL;
    result = gtasa_main(1, args);

    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "gtasa_main returned %d", result);
    return result;
}
