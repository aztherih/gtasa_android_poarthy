// C bridge between the game/Android UI and the SA-MP client core.
// The UI thread calls Connect/SendChat/GetStatus/PopChat/PopLog; the frame loop
// calls Process. Each lock has a fixed order: g_mutex first, then g_logMutex.
//
// Log lines go four places: stderr (which the Android port copies into port.log
// and logcat), <user folder>/samp.log, and a ring buffer that the SA-MP log
// dialog in the game can read (PortSampPopLog).
#include "samp_bridge.h"
#include "samp_client.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

extern "C" void PortTraceEvent(const char *tag, const char *text);

namespace
{

SampClient g_client;
pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

struct PendingChat
{
    int playerId;
    char text[257];
};

const int PENDING_MAX = 128;
PendingChat g_pending[PENDING_MAX];
int g_pendingRead = 0;
int g_pendingCount = 0;

pthread_mutex_t g_logMutex = PTHREAD_MUTEX_INITIALIZER;
char g_logPath[1024];
FILE* g_logFile = NULL;
const int LOG_RING_MAX = 400;
const int LOG_LINE_MAX = 300;
char g_logRing[LOG_RING_MAX][LOG_LINE_MAX];
int g_logRead = 0;
int g_logCount = 0;

void BridgeLog(const char* format, ...)
{
    char message[512];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm local;
    time_t seconds = tv.tv_sec;
    localtime_r(&seconds, &local);
    char line[LOG_LINE_MAX];
    snprintf(line, sizeof(line), "%02d:%02d:%02d.%03d [samp] %s", local.tm_hour, local.tm_min, local.tm_sec,
             (int)(tv.tv_usec / 1000), message);

    pthread_mutex_lock(&g_logMutex);
    if (g_logCount >= LOG_RING_MAX)
    {
        g_logRead = (g_logRead + 1) % LOG_RING_MAX;
        g_logCount--;
    }
    int index = (g_logRead + g_logCount) % LOG_RING_MAX;
    snprintf(g_logRing[index], LOG_LINE_MAX, "%s", line);
    g_logCount++;
    if (g_logPath[0] != 0)
    {
        if (g_logFile == NULL)
            g_logFile = fopen(g_logPath, "a");
        if (g_logFile != NULL)
        {
            fprintf(g_logFile, "%s\n", line);
            fflush(g_logFile);
        }
    }
    pthread_mutex_unlock(&g_logMutex);

    fprintf(stderr, "%s\n", line);
    fflush(stderr);
    PortTraceEvent("samp", message);
}

void OnChatLine(void* user, const SampChatLine* line)
{
    (void)user;
    if (g_pendingCount >= PENDING_MAX)
    {
        g_pendingRead = (g_pendingRead + 1) % PENDING_MAX;
        g_pendingCount--;
    }
    int index = (g_pendingRead + g_pendingCount) % PENDING_MAX;
    g_pending[index].playerId = line->playerId;
    snprintf(g_pending[index].text, sizeof(g_pending[index].text), "%s", line->text);
    g_pendingCount++;
}

void OnClientLog(void* user, const char* message)
{
    (void)user;
    BridgeLog("client: %s", message);
}

void ClearPending()
{
    g_pendingRead = 0;
    g_pendingCount = 0;
}

}  // namespace

extern "C" {

void PortSampInit(const char* userDir)
{
    pthread_mutex_lock(&g_mutex);
    g_client.SetChatCallback(&OnChatLine, NULL);
    g_client.SetLogCallback(&OnClientLog, NULL);
    pthread_mutex_unlock(&g_mutex);

    if (userDir != NULL && *userDir != 0)
    {
        pthread_mutex_lock(&g_logMutex);
        snprintf(g_logPath, sizeof(g_logPath), "%s/samp.log", userDir);
        pthread_mutex_unlock(&g_logMutex);
        BridgeLog("==== SA-MP client log opened ====");
    }
}

void PortSampConnect(const char* host, int port, const char* nickname)
{
    pthread_mutex_lock(&g_mutex);
    g_client.Disconnect();
    ClearPending();
    g_client.SetChatCallback(&OnChatLine, NULL);
    g_client.SetLogCallback(&OnClientLog, NULL);
    BridgeLog("connect requested: host=%s port=%d nick='%s'", host ? host : "(null)", port,
              nickname ? nickname : "(null)");
    g_client.Connect(host, (unsigned short)port, nickname);
    pthread_mutex_unlock(&g_mutex);
}

void PortSampDisconnect(void)
{
    pthread_mutex_lock(&g_mutex);
    BridgeLog("disconnect requested");
    g_client.Disconnect();
    pthread_mutex_unlock(&g_mutex);
}

int PortSampSendChat(const char* message)
{
    pthread_mutex_lock(&g_mutex);
    BridgeLog("send chat requested: '%s'", message ? message : "(null)");
    int ok = g_client.SendChat(message) ? 1 : 0;
    if (!ok)
        BridgeLog("send chat refused (not connected or empty message)");
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

void PortSampProcess(void)
{
    pthread_mutex_lock(&g_mutex);
    g_client.Process();
    pthread_mutex_unlock(&g_mutex);
}

void PortSampGetStatus(char* out, int outSize)
{
    if (out == NULL || outSize <= 0)
        return;
    pthread_mutex_lock(&g_mutex);
    switch (g_client.GetState())
    {
    case SAMP_STATE_DISCONNECTED:
        snprintf(out, (size_t)outSize, "SA-MP: disconnected");
        break;
    case SAMP_STATE_CONNECTING:
        snprintf(out, (size_t)outSize, "SA-MP: connecting...");
        break;
    case SAMP_STATE_JOINING:
        snprintf(out, (size_t)outSize, "SA-MP: joining...");
        break;
    case SAMP_STATE_JOINED:
        snprintf(out, (size_t)outSize, "SA-MP: joined, waiting for the server");
        break;
    case SAMP_STATE_INITIALIZED:
        snprintf(out, (size_t)outSize,
                 "SA-MP: connected (id %d, '%s', time %d, weather %d, ping %d ms) classes=%d class=%d spawn=%d",
                 g_client.GetPlayerId(), g_client.GetServerName(), g_client.GetWorldTime(), g_client.GetWeather(),
                 g_client.GetPing(), g_client.GetClassCount(), g_client.GetSelectedClass(),
                 g_client.IsSpawned() ? 1 : 0);
        break;
    case SAMP_STATE_REJECTED:
    default:
        snprintf(out, (size_t)outSize, "SA-MP: %s", g_client.GetLastError());
        break;
    }
    pthread_mutex_unlock(&g_mutex);
}

int PortSampPopChat(char* out, int outSize)
{
    if (out == NULL || outSize <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    if (g_pendingCount == 0)
    {
        pthread_mutex_unlock(&g_mutex);
        return 0;
    }
    PendingChat line = g_pending[g_pendingRead];
    g_pendingRead = (g_pendingRead + 1) % PENDING_MAX;
    g_pendingCount--;
    pthread_mutex_unlock(&g_mutex);

    if (line.playerId >= 0)
        snprintf(out, (size_t)outSize, "[%d] %s", line.playerId, line.text);
    else
        snprintf(out, (size_t)outSize, "%s", line.text);
    return 1;
}

int PortSampPopLog(char* out, int outSize)
{
    if (out == NULL || outSize <= 0)
        return 0;
    pthread_mutex_lock(&g_logMutex);
    if (g_logCount == 0)
    {
        pthread_mutex_unlock(&g_logMutex);
        return 0;
    }
    snprintf(out, (size_t)outSize, "%s", g_logRing[g_logRead]);
    g_logRead = (g_logRead + 1) % LOG_RING_MAX;
    g_logCount--;
    pthread_mutex_unlock(&g_logMutex);
    return 1;
}

int PortSampGetPhase(void)
{
    pthread_mutex_lock(&g_mutex);
    SampState state = g_client.GetState();
    int result;
    if (state == SAMP_STATE_INITIALIZED)
        result = g_client.IsSpawned() ? 3 : 2;
    else if (state == SAMP_STATE_DISCONNECTED || state == SAMP_STATE_REJECTED)
        result = 0;
    else
        result = 1;
    pthread_mutex_unlock(&g_mutex);
    return result;
}

int PortSampGetClassCount(void)
{
    pthread_mutex_lock(&g_mutex);
    int result = g_client.GetClassCount();
    pthread_mutex_unlock(&g_mutex);
    return result;
}

int PortSampGetSelectedClass(void)
{
    pthread_mutex_lock(&g_mutex);
    int result = g_client.GetSelectedClass();
    pthread_mutex_unlock(&g_mutex);
    return result;
}

int PortSampHasSpawnInfo(void)
{
    pthread_mutex_lock(&g_mutex);
    int result = g_client.HasSpawnInfo() ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return result;
}

int PortSampIsSpawned(void)
{
    pthread_mutex_lock(&g_mutex);
    int result = g_client.IsSpawned() ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return result;
}

int PortSampIsConnected(void)
{
    pthread_mutex_lock(&g_mutex);
    int result = g_client.GetState() >= SAMP_STATE_INITIALIZED && g_client.GetState() < SAMP_STATE_REJECTED ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return result;
}

int PortSampRequestClass(int classId)
{
    pthread_mutex_lock(&g_mutex);
    BridgeLog("request class %d", classId);
    int ok = g_client.RequestClass(classId) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampRequestSpawn(void)
{
    pthread_mutex_lock(&g_mutex);
    BridgeLog("request spawn");
    int ok = g_client.RequestSpawn() ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

void PortSampGetGameUpdate(SampGameUpdate* out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_mutex);
    out->connected = g_client.GetState() == SAMP_STATE_INITIALIZED ? 1 : 0;
    out->spawned = g_client.IsSpawned() ? 1 : 0;
    out->spectating = g_client.IsSpectating() ? 1 : 0;
    out->hasSpawnInfo = g_client.HasSpawnInfo() ? 1 : 0;
    if (out->hasSpawnInfo)
    {
        const SampSpawnInfo& info = g_client.GetSpawnInfo();
        out->spawnPos[0] = info.pos[0];
        out->spawnPos[1] = info.pos[1];
        out->spawnPos[2] = info.pos[2];
        out->spawnAngle = info.rotation;
    }
    out->playerId = g_client.GetPlayerId();
    out->skin = g_client.GetSkin();
    out->health = g_client.GetLocalHealth();
    out->armour = g_client.GetLocalArmour();
    out->interior = g_client.GetInterior();
    out->vehicleId = g_client.GetVehicleId();
    g_client.GetLocalPos(out->pos);
    out->angle = g_client.GetLocalAngle();
    out->spawnSerial = g_client.GetSpawnSerial();
    out->teleportSerial = g_client.GetTeleportSerial();
    out->skinSerial = g_client.GetSkinSerial();
    out->cameraSerial = g_client.GetCameraSerial();
    out->cameraMode = g_client.GetCameraMode();
    g_client.GetCameraPos(out->cameraPos);
    g_client.GetCameraLookAt(out->cameraLookAt);
    out->cameraCut = g_client.GetCameraCut();
    out->hour = g_client.GetWorldTime();
    out->minute = g_client.GetWorldMinute();
    out->timeSerial = g_client.GetTimeSerial();
    out->weather = g_client.GetWeather();
    out->weatherSerial = g_client.GetWeatherSerial();
    out->interiorSerial = g_client.GetInteriorSerial();
    out->remotePlayerEpoch = g_client.GetRemotePlayerEpoch();
    out->remoteVehicleEpoch = g_client.GetRemoteVehicleEpoch();
    out->remoteActorEpoch = g_client.GetRemoteActorEpoch();
    pthread_mutex_unlock(&g_mutex);
}

int PortSampSendOnFootSync(const float pos[3], float heading, int health, int armour, const float velocity[3],
                           int keys)
{
    if (pos == NULL || velocity == NULL)
        return 0;
    if (health < 0)
        health = 0;
    if (health > 255)
        health = 255;
    if (armour < 0)
        armour = 0;
    if (armour > 255)
        armour = 255;
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendOnFootSync(pos, heading, (unsigned char)health, (unsigned char)armour, velocity,
                                     (unsigned short)keys)
                 ? 1
                 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampGetRemotePlayerCount(void)
{
    return SAMP_MAX_PLAYERS;
}

int PortSampGetRemoteVehicleCount(void)
{
    return SAMP_MAX_VEHICLES;
}

int PortSampGetRemoteActorCount(void)
{
    return SAMP_MAX_ACTORS;
}

int PortSampGetRemotePlayer(int index, SampRemotePlayerInfo* out)
{
    if (out == NULL || index < 0 || index >= SAMP_MAX_PLAYERS)
        return 0;
    pthread_mutex_lock(&g_mutex);
    const SampRemotePlayer& p = g_client.GetRemotePlayers()[index];
    out->active = p.active ? 1 : 0;
    out->id = p.id;
    out->skin = p.skin;
    out->pos[0] = p.pos[0];
    out->pos[1] = p.pos[1];
    out->pos[2] = p.pos[2];
    out->vel[0] = p.vel[0];
    out->vel[1] = p.vel[1];
    out->vel[2] = p.vel[2];
    out->angle = p.angle;
    out->colour = p.colour;
    out->serial = p.serial;
    int active = out->active;
    pthread_mutex_unlock(&g_mutex);
    return active;
}

int PortSampGetRemoteVehicle(int index, SampRemoteVehicleInfo* out)
{
    if (out == NULL || index < 0 || index >= SAMP_MAX_VEHICLES)
        return 0;
    pthread_mutex_lock(&g_mutex);
    const SampRemoteVehicle& v = g_client.GetRemoteVehicles()[index];
    out->active = v.active ? 1 : 0;
    out->id = v.id;
    out->model = v.model;
    out->pos[0] = v.pos[0];
    out->pos[1] = v.pos[1];
    out->pos[2] = v.pos[2];
    out->angle = v.angle;
    out->colour1 = v.colour1;
    out->colour2 = v.colour2;
    out->health = v.health;
    out->interior = v.interior;
    int active = out->active;
    pthread_mutex_unlock(&g_mutex);
    return active;
}

int PortSampGetRemoteActor(int index, SampRemoteActorInfo* out)
{
    if (out == NULL || index < 0 || index >= SAMP_MAX_ACTORS)
        return 0;
    pthread_mutex_lock(&g_mutex);
    const SampRemoteActor& a = g_client.GetRemoteActors()[index];
    out->active = a.active ? 1 : 0;
    out->id = a.id;
    out->skin = a.skin;
    out->pos[0] = a.pos[0];
    out->pos[1] = a.pos[1];
    out->pos[2] = a.pos[2];
    out->angle = a.angle;
    out->health = a.health;
    out->invulnerable = a.invulnerable;
    int active = out->active;
    pthread_mutex_unlock(&g_mutex);
    return active;
}

}  // extern "C"
