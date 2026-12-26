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
    unsigned int colour;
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

SampScreenLabel g_screenLabels[SAMP_BRIDGE_MAX_SCREEN_LABELS];
int g_screenLabelCount = 0;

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
    g_pending[index].colour = line->colour;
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
    PortSampConnectEx(host, port, nickname, NULL);
}

void PortSampConnectEx(const char* host, int port, const char* nickname, const char* password)
{
    pthread_mutex_lock(&g_mutex);
    g_client.Disconnect();
    ClearPending();
    g_client.SetChatCallback(&OnChatLine, NULL);
    g_client.SetLogCallback(&OnClientLog, NULL);
    BridgeLog("connect requested: host=%s port=%d nick='%s' password=%s", host ? host : "(null)", port,
              nickname ? nickname : "(null)", (password != NULL && *password != 0) ? "set" : "none");
    g_client.Connect(host, (unsigned short)port, nickname, password);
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

    // Colour prefix: 8 hex digits of the SA-MP colour (0xRRGGBBAA) and a unit
    // separator, then the visible line. The Android UI turns it into a span.
    if (line.playerId >= 0)
        snprintf(out, (size_t)outSize, "%08X%c[%d] %s", line.colour, '\x1f', line.playerId, line.text);
    else
        snprintf(out, (size_t)outSize, "%08X%c%s", line.colour, '\x1f', line.text);
    return 1;
}

void PortSampAppendLog(const char* message)
{
    if (message != NULL && message[0] != 0)
        BridgeLog("%s", message);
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
    out->healthSerial = g_client.GetHealthSerial();
    out->armourSerial = g_client.GetArmourSerial();
    out->wantedLevel = g_client.GetLocalWantedLevel();
    out->wantedSerial = g_client.GetWantedSerial();
    g_client.GetLocalVelocity(out->velocity);
    out->velocitySerial = g_client.GetVelocitySerial();
    out->controllable = g_client.IsControllable() ? 1 : 0;
    out->controllableSerial = g_client.GetControllableSerial();
    out->gravity = g_client.GetGravity();
    out->gravitySerial = g_client.GetGravitySerial();
    out->animationSerial = g_client.GetAnimationSerial();
    out->weaponSerial = g_client.GetWeaponSerial();
    out->dialogSerial = g_client.GetDialogSerial();
    out->gameTextSerial = g_client.GetGameTextSerial();
    out->textLabelEpoch = g_client.GetTextLabelEpoch();
    out->textDrawEpoch = g_client.GetTextDrawEpoch();
    out->checkpointSerial = g_client.GetCheckpointSerial();
    out->mapIconEpoch = g_client.GetMapIconEpoch();
    out->objectEpoch = g_client.GetObjectEpoch();
    out->pickupEpoch = g_client.GetPickupEpoch();
    out->team = g_client.GetTeam();
    pthread_mutex_unlock(&g_mutex);
}

int PortSampSendOnFootSync(const float pos[3], float heading, int health, int armour, const float velocity[3],
                           int keys, int leftRight, int upDown, int weapon, int special)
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
                                     (unsigned short)keys, (unsigned short)leftRight, (unsigned short)upDown,
                                     (unsigned char)(weapon & 0xFF), (unsigned char)(special & 0xFF))
                 ? 1
                 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampGetShowNametags(void)
{
    pthread_mutex_lock(&g_mutex);
    int show = g_client.ShowNametags() ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return show;
}

float PortSampGetNametagDrawDistance(void)
{
    pthread_mutex_lock(&g_mutex);
    float dist = g_client.GetNametagDrawDistance();
    pthread_mutex_unlock(&g_mutex);
    return dist;
}

int PortSampGetNametagLOS(void)
{
    pthread_mutex_lock(&g_mutex);
    int los = g_client.NametagLOS() ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return los;
}

int PortSampSendBulletSync(int hitType, int hitId, const float origin[3], const float hitPos[3], int weapon)
{
    if (origin == NULL || hitPos == NULL)
        return 0;
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendBulletSync(hitType, hitId, origin, hitPos, weapon) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendAimSync(int camMode, const float front[3], const float camPos[3], float aimZ, int zoomWepState,
                        int aspect)
{
    if (front == NULL || camPos == NULL)
        return 0;
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendAimSync((unsigned char)camMode, front, camPos, aimZ, (unsigned char)zoomWepState,
                                  (unsigned char)aspect)
                 ? 1
                 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendGiveTakeDamage(int taking, int playerId, float damage, int weapon, int bodyPart)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendGiveTakeDamage(taking != 0, playerId, damage, weapon, bodyPart) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampPopBulletSync(SampBulletSyncInfo* out)
{
    if (out == NULL)
        return 0;
    SampBulletSync ev;
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.PopBulletSync(&ev) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    if (!ok)
        return 0;
    out->shooterId = ev.shooterId;
    out->hitType = ev.hitType;
    out->hitId = ev.hitId;
    out->weapon = ev.weapon;
    for (int k = 0; k < 3; ++k)
    {
        out->origin[k] = ev.origin[k];
        out->hitPos[k] = ev.hitPos[k];
    }
    return 1;
}

int PortSampSendVehicleSync(int vehicleId, const float pos[3], const float rotation[4], const float velocity[3],
                            float vehicleHealth, int health, int armour, int keys, int leftRight, int upDown,
                            int weapon, int siren, int landingGear)
{
    if (pos == NULL || rotation == NULL || velocity == NULL)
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
    int ok = g_client.SendVehicleSync(vehicleId, pos, rotation, velocity, vehicleHealth, (unsigned char)health,
                                      (unsigned char)armour, (unsigned short)keys, (unsigned short)leftRight,
                                      (unsigned short)upDown, (unsigned char)(weapon & 0xFF),
                                      (unsigned char)(siren & 0xFF), (unsigned char)(landingGear & 0xFF))
                 ? 1
                 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendPassengerSync(int vehicleId, int seat, const float pos[3], int health, int armour, int keys,
                              int leftRight, int upDown, int weapon, int driveBy)
{
    if (pos == NULL)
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
    int ok = g_client
                 .SendPassengerSync(vehicleId, seat, pos, (unsigned char)health, (unsigned char)armour,
                                    (unsigned short)keys, (unsigned short)leftRight, (unsigned short)upDown,
                                    (unsigned char)(weapon & 0xFF), driveBy != 0)
                 ? 1
                 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendEnterVehicleNotify(int vehicleId, int passenger)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendEnterVehicleNotify(vehicleId, passenger != 0) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendExitVehicleNotify(int vehicleId)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendExitVehicleNotify(vehicleId) ? 1 : 0;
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
    out->health = p.health;
    out->armour = p.armour;
    out->weapon = p.weapon;
    out->keys = p.keys;
    out->leftRight = p.leftRight;
    out->upDown = p.upDown;
    out->special = p.special;
    out->name[0] = 0;
    if (p.name[0] != 0)
        snprintf(out->name, sizeof(out->name), "%s", p.name);
    out->vehicleId = p.vehicleId;
    out->seat = p.seat;
    out->animId = p.animId;
    out->animFlags = p.animFlags;
    out->isNpc = p.isNpc ? 1 : 0;
    out->dead = p.dead ? 1 : 0;
    out->aimValid = p.aimValid ? 1 : 0;
    for (int k = 0; k < 3; ++k)
    {
        out->aimPos[k] = p.aimPos[k];
        out->aimFront[k] = p.aimFront[k];
    }
    for (int i = 0; i < SAMP_BRIDGE_MAX_ATTACHED; ++i)
    {
        const SampAttachedObject& a = p.attached[i];
        out->attached[i].active = a.active ? 1 : 0;
        out->attached[i].model = a.model;
        out->attached[i].bone = a.bone;
        for (int j = 0; j < 3; ++j)
        {
            out->attached[i].offset[j] = a.offset[j];
            out->attached[i].rotation[j] = a.rotation[j];
            out->attached[i].scale[j] = a.scale[j];
        }
        out->attached[i].colour1 = a.colour1;
        out->attached[i].colour2 = a.colour2;
    }
    int active = out->active;
    pthread_mutex_unlock(&g_mutex);
    return active;
}

int PortSampGetSyncDebug(char* out, int outSize)
{
    if (out == NULL || outSize <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    char* p = out;
    int left = outSize;
    auto add = [&p, &left](const char* fmt, ...) {
        if (left <= 1)
            return;
        va_list args;
        va_start(args, fmt);
        int n = vsnprintf(p, (size_t)left, fmt, args);
        va_end(args);
        if (n < 0)
            return;
        if (n >= left)
            n = left - 1;
        p += n;
        left -= n;
    };
    const unsigned int now = g_client.GetTickMs();
    add("state=%d spawned=%d server='%s' error='%s'\n", (int)g_client.GetState(), g_client.IsSpawned() ? 1 : 0,
        g_client.GetServerName(), g_client.GetLastError());
    add("playerId=%d ping=%d tick=%u\n", g_client.GetPlayerId(), g_client.GetPing(), now);
    add("rx total: p200(veh)=%u p207(foot)=%u p209(unocc)=%u p211(pass)=%u\n",
        g_client.GetPacketTotal(200), g_client.GetPacketTotal(207), g_client.GetPacketTotal(209),
        g_client.GetPacketTotal(211));
    add("p200 parse: ok=%u bad=%u txVeh=%u\n", g_client.GetVehicleSyncOk(), g_client.GetVehicleSyncBad(),
        g_client.GetVehicleSyncSent());
    if (g_client.GetVehicleSyncError()[0] != 0)
        add("last p200 error: %s\n", g_client.GetVehicleSyncError());
    int activeVehicles = 0;
    const SampRemoteVehicle* vehicles = g_client.GetRemoteVehicles();
    for (int i = 0; i < SAMP_MAX_VEHICLES; ++i)
    {
        if (vehicles[i].active)
            activeVehicles++;
    }
    add("remote vehicles active=%d localVeh=%d seat=%d\n", activeVehicles, g_client.GetVehicleId(),
        g_client.GetVehicleSeat());
    for (int i = 0; i < SAMP_MAX_VEHICLES && left > 120; ++i)
    {
        const SampRemoteVehicle& v = vehicles[i];
        if (!v.active)
            continue;
        unsigned int age = v.lastSyncTick == 0 ? 0 : now - v.lastSyncTick;
        add(" veh %d: model=%d sync=%u age=%ums\n", i, v.model, v.syncCount, age);
        add("  pos=(%.3f,%.3f,%.3f) vel=(%.3f,%.3f,%.3f) angle=%.1f\n", v.pos[0], v.pos[1], v.pos[2],
            v.vel[0], v.vel[1], v.vel[2], v.angle);
        add("  quat=(%.3f,%.3f,%.3f,%.3f) keys=%u lr=%u ud=%u health=%.0f\n", v.quat[0], v.quat[1], v.quat[2],
            v.quat[3], (unsigned)v.keys, (unsigned)v.leftRight, (unsigned)v.upDown, v.health);
    }
    const SampRemotePlayer* players = g_client.GetRemotePlayers();
    int remoteInVehicle = 0;
    int remoteOnFoot = 0;
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        if (players[i].active && players[i].vehicleId >= 0)
            remoteInVehicle++;
        if (players[i].active && players[i].vehicleId < 0)
            remoteOnFoot++;
    }
    add("remote players on foot=%d in vehicle=%d\n", remoteOnFoot, remoteInVehicle);
    for (int i = 0; i < SAMP_MAX_PLAYERS && left > 140; ++i)
    {
        const SampRemotePlayer& rp = players[i];
        if (!rp.active)
            continue;
        add(" rped %d: npc=%d dead=%d skin=%d veh=%d health=%.0f pos=(%.3f,%.3f,%.3f) angle=%.1f\n", i,
            rp.isNpc ? 1 : 0, rp.dead ? 1 : 0, rp.skin, rp.vehicleId, rp.health, rp.pos[0], rp.pos[1],
            rp.pos[2], rp.angle);
    }
    pthread_mutex_unlock(&g_mutex);
    return 1;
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
    out->vel[0] = v.vel[0];
    out->vel[1] = v.vel[1];
    out->vel[2] = v.vel[2];
    out->rot[0] = v.quat[0];
    out->rot[1] = v.quat[1];
    out->rot[2] = v.quat[2];
    out->rot[3] = v.quat[3];
    out->keys = v.keys;
    out->leftRight = v.leftRight;
    out->upDown = v.upDown;
    out->syncSerial = v.syncSerial;
    out->syncCount = v.syncCount;
    out->lastSyncMs = v.lastSyncTick;
    out->angle = v.angle;
    out->colour1 = v.colour1;
    out->colour2 = v.colour2;
    out->health = v.health;
    out->interior = v.interior;
    out->engine = v.engine;
    out->lights = v.lights;
    out->alarm = v.alarm;
    out->doors = v.doors;
    out->bonnet = v.bonnet;
    out->boot = v.boot;
    out->objective = v.objective;
    out->siren = v.siren;
    out->serial = v.serial;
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

int PortSampSendDialogResponse(int dialogId, int response, int listItem, const char* text)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendDialogResponse(dialogId, response, listItem, text ? text : "") ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampRequestScores(void)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.RequestScores() ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendPickupPickedUp(int pickupId)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendPickupPickedUp(pickupId) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

int PortSampSendPlayerDeath(int killerId, int weapon)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendPlayerDeath(killerId, weapon) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

void PortSampGetDialog(SampDialogInfo* out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_mutex);
    const SampDialog& d = g_client.GetDialog();
    out->active = d.active ? 1 : 0;
    out->id = d.id;
    out->style = d.style;
    snprintf(out->title, sizeof(out->title), "%s", d.title);
    snprintf(out->button1, sizeof(out->button1), "%s", d.button1);
    snprintf(out->button2, sizeof(out->button2), "%s", d.button2);
    snprintf(out->body, sizeof(out->body), "%s", d.body);
    out->serial = d.serial;
    pthread_mutex_unlock(&g_mutex);
}

void PortSampGetGameText(SampGameTextInfo* out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_mutex);
    const SampGameText& t = g_client.GetGameText();
    out->active = t.active ? 1 : 0;
    snprintf(out->text, sizeof(out->text), "%s", t.text);
    out->style = t.style;
    out->durationMs = t.durationMs;
    out->serial = t.serial;
    pthread_mutex_unlock(&g_mutex);
}

int PortSampGetTextLabels(SampTextLabelInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    int count = 0;
    pthread_mutex_lock(&g_mutex);
    const SampTextLabel* labels = g_client.GetTextLabels();
    for (int i = 0; i < SAMP_MAX_TEXT_LABELS && count < maxCount; ++i)
    {
        const SampTextLabel& l = labels[i];
        if (!l.active)
            continue;
        SampTextLabelInfo& o = out[count++];
        memset(&o, 0, sizeof(o));
        o.active = 1;
        o.id = l.id;
        o.colour = l.colour;
        for (int j = 0; j < 3; ++j)
            o.pos[j] = l.pos[j];
        o.drawDistance = l.drawDistance;
        o.los = l.los;
        o.playerAttach = l.playerAttach;
        o.vehicleAttach = l.vehicleAttach;
        snprintf(o.text, sizeof(o.text), "%s", l.text);
        o.serial = l.serial;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

int PortSampGetTextDraws(SampTextDrawInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    int count = 0;
    pthread_mutex_lock(&g_mutex);
    const SampTextDraw* draws = g_client.GetTextDraws();
    for (int i = 0; i < SAMP_MAX_TEXT_DRAWS && count < maxCount; ++i)
    {
        const SampTextDraw& t = draws[i];
        if (!t.active)
            continue;
        SampTextDrawInfo& o = out[count++];
        memset(&o, 0, sizeof(o));
        o.active = 1;
        o.id = t.id;
        o.flags = t.flags;
        o.letterSizeX = t.letterSizeX;
        o.letterSizeY = t.letterSizeY;
        o.letterColour = t.letterColour;
        o.textSizeX = t.textSizeX;
        o.textSizeY = t.textSizeY;
        o.boxColour = t.boxColour;
        o.shadow = t.shadow;
        o.outline = t.outline;
        o.backgroundColour = t.backgroundColour;
        o.style = t.style;
        o.selectable = t.selectable;
        o.posX = t.posX;
        o.posY = t.posY;
        o.model = t.model;
        for (int j = 0; j < 3; ++j)
            o.rotation[j] = t.rotation[j];
        o.zoom = t.zoom;
        o.colour1 = t.colour1;
        o.colour2 = t.colour2;
        snprintf(o.text, sizeof(o.text), "%s", t.text);
        o.serial = t.serial;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

int PortSampGetScores(SampScoreInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    int count = g_client.GetScoreCount();
    if (count > maxCount)
        count = maxCount;
    const SampScoreEntry* entries = g_client.GetScores();
    for (int i = 0; i < count; ++i)
    {
        out[i].id = entries[i].id;
        out[i].score = entries[i].score;
        out[i].ping = entries[i].ping;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

int PortSampGetWeaponSlots(int* weapons, int* ammo, int maxCount)
{
    if (weapons == NULL || ammo == NULL || maxCount <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    int count = maxCount < SAMP_MAX_WEAPON_SLOTS ? maxCount : SAMP_MAX_WEAPON_SLOTS;
    const SampWeaponSlot* slots = g_client.GetWeapons();
    for (int i = 0; i < count; ++i)
    {
        weapons[i] = slots[i].weapon;
        ammo[i] = slots[i].ammo;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

int PortSampGetArmedWeapon(void)
{
    pthread_mutex_lock(&g_mutex);
    int w = g_client.GetArmedWeapon();
    pthread_mutex_unlock(&g_mutex);
    return w;
}

int PortSampGetLocalAttached(SampAttachedInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    int count = maxCount < SAMP_MAX_ATTACHED ? maxCount : SAMP_MAX_ATTACHED;
    const SampAttachedObject* src = g_client.GetLocalAttached();
    for (int i = 0; i < count; ++i)
    {
        const SampAttachedObject& a = src[i];
        out[i].active = a.active ? 1 : 0;
        out[i].model = a.model;
        out[i].bone = a.bone;
        for (int j = 0; j < 3; ++j)
        {
            out[i].offset[j] = a.offset[j];
            out[i].rotation[j] = a.rotation[j];
            out[i].scale[j] = a.scale[j];
        }
        out[i].colour1 = a.colour1;
        out[i].colour2 = a.colour2;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

void PortSampGetLocalAnimation(SampAnimationInfo* out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_mutex);
    const SampAnimation& a = g_client.GetLocalAnimation();
    out->active = a.active ? 1 : 0;
    snprintf(out->lib, sizeof(out->lib), "%s", a.lib);
    snprintf(out->name, sizeof(out->name), "%s", a.name);
    out->delta = a.delta;
    out->loop = a.loop;
    out->lockX = a.lockX;
    out->lockY = a.lockY;
    out->freeze = a.freeze;
    out->time = a.time;
    out->serial = a.serial;
    pthread_mutex_unlock(&g_mutex);
}

int PortSampGetObjects(SampObjectInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    int count = 0;
    pthread_mutex_lock(&g_mutex);
    const SampObject* objects = g_client.GetObjects();
    for (int i = 0; i < SAMP_MAX_OBJECTS && count < maxCount; ++i)
    {
        const SampObject& s = objects[i];
        if (!s.active)
            continue;
        SampObjectInfo& o = out[count++];
        memset(&o, 0, sizeof(o));
        o.active = 1;
        o.id = s.id;
        o.model = s.model;
        for (int j = 0; j < 3; ++j)
        {
            o.pos[j] = s.pos[j];
            o.rotation[j] = s.rotation[j];
            o.targetPos[j] = s.targetPos[j];
            o.targetRotation[j] = s.targetRotation[j];
        }
        o.drawDistance = s.drawDistance;
        o.cameraCollision = s.cameraCollision;
        o.moveSpeed = s.moveSpeed;
        o.serial = s.serial;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

int PortSampGetPickups(SampPickupInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    int count = 0;
    pthread_mutex_lock(&g_mutex);
    const SampPickup* pickups = g_client.GetPickups();
    for (int i = 0; i < SAMP_MAX_PICKUPS && count < maxCount; ++i)
    {
        const SampPickup& p = pickups[i];
        if (!p.active)
            continue;
        SampPickupInfo& o = out[count++];
        memset(&o, 0, sizeof(o));
        o.active = 1;
        o.id = p.id;
        o.model = p.model;
        o.type = p.type;
        for (int j = 0; j < 3; ++j)
            o.pos[j] = p.pos[j];
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

int PortSampGetMapIcons(SampMapIconInfo* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    int count = 0;
    pthread_mutex_lock(&g_mutex);
    const SampMapIcon* icons = g_client.GetMapIcons();
    for (int i = 0; i < SAMP_MAX_MAP_ICONS && count < maxCount; ++i)
    {
        const SampMapIcon& m = icons[i];
        if (!m.active)
            continue;
        SampMapIconInfo& o = out[count++];
        memset(&o, 0, sizeof(o));
        o.active = 1;
        o.id = m.id;
        for (int j = 0; j < 3; ++j)
            o.pos[j] = m.pos[j];
        o.type = m.type;
        o.colour = m.colour;
        o.style = m.style;
    }
    pthread_mutex_unlock(&g_mutex);
    return count;
}

void PortSampGetCheckpoint(SampCheckpointInfo* out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_mutex);
    const SampCheckpoint& c = g_client.GetCheckpoint();
    out->active = c.active ? 1 : 0;
    out->type = c.type;
    for (int j = 0; j < 3; ++j)
    {
        out->pos[j] = c.pos[j];
        out->nextPos[j] = c.nextPos[j];
    }
    out->size = c.size;
    out->serial = c.serial;
    pthread_mutex_unlock(&g_mutex);
}

void PortSampSetScreenLabels(const SampScreenLabel* labels, int count)
{
    if (count < 0)
        count = 0;
    if (count > SAMP_BRIDGE_MAX_SCREEN_LABELS)
        count = SAMP_BRIDGE_MAX_SCREEN_LABELS;
    pthread_mutex_lock(&g_mutex);
    g_screenLabelCount = count;
    if (labels != NULL && count > 0)
        memcpy(g_screenLabels, labels, sizeof(SampScreenLabel) * (size_t)count);
    pthread_mutex_unlock(&g_mutex);
}

int PortSampGetScreenLabels(SampScreenLabel* out, int maxCount)
{
    if (out == NULL || maxCount <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    int count = g_screenLabelCount;
    if (count > maxCount)
        count = maxCount;
    if (count > 0)
        memcpy(out, g_screenLabels, sizeof(SampScreenLabel) * (size_t)count);
    pthread_mutex_unlock(&g_mutex);
    return count;
}

}  // extern "C"
