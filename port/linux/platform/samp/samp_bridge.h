// C bridge between the game/Android UI and the SA-MP client core.
#ifndef SAMP_BRIDGE_H
#define SAMP_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

#define SAMP_BRIDGE_MAX_ATTACHED 10
#define SAMP_BRIDGE_MAX_TEXT_LABELS 128
#define SAMP_BRIDGE_MAX_SCREEN_LABELS 228
#define SAMP_BRIDGE_MAX_TEXT_DRAWS 128
#define SAMP_BRIDGE_MAX_OBJECTS 256
#define SAMP_BRIDGE_MAX_PICKUPS 128
#define SAMP_BRIDGE_MAX_MAP_ICONS 64
#define SAMP_BRIDGE_MAX_SCORES 256
#define SAMP_BRIDGE_MAX_WEAPON_SLOTS 13

// Optional: tell the bridge where to write samp.log (the player's user folder).
void PortSampInit(const char* userDir);
void PortSampConnect(const char* host, int port, const char* nickname);
void PortSampConnectEx(const char* host, int port, const char* nickname, const char* password);
void PortSampDisconnect(void);
int PortSampSendChat(const char* message);
// Pump the network once. Called from the port's frame loop.
void PortSampProcess(void);
void PortSampGetStatus(char* out, int outSize);
// Pops one queued chat line; returns 1 when a line was written to out.
int PortSampPopChat(char* out, int outSize);
// Pops one queued debug log line; returns 1 when a line was written to out.
int PortSampPopLog(char* out, int outSize);

// ---- Phase / class select / spawn ----
int PortSampGetPhase(void);
int PortSampGetClassCount(void);
int PortSampGetSelectedClass(void);
int PortSampHasSpawnInfo(void);
int PortSampIsSpawned(void);
int PortSampIsConnected(void);
int PortSampRequestClass(int classId);
int PortSampRequestSpawn(void);

// ---- Game loop snapshot ----
typedef struct SampGameUpdate
{
    int connected;
    int spawned;
    int spectating;
    int hasSpawnInfo;
    float spawnPos[3];
    float spawnAngle;
    int playerId;
    int skin;
    float health;
    float armour;
    int interior;
    int vehicleId;
    float pos[3];
    float angle;
    float velocity[3];
    unsigned int spawnSerial;
    unsigned int teleportSerial;
    unsigned int skinSerial;
    unsigned int cameraSerial;
    int cameraMode;
    float cameraPos[3];
    float cameraLookAt[3];
    int cameraCut;
    int hour;
    int minute;
    unsigned int timeSerial;
    int weather;
    unsigned int weatherSerial;
    unsigned int interiorSerial;
    unsigned int remotePlayerEpoch;
    unsigned int remoteVehicleEpoch;
    unsigned int remoteActorEpoch;
    unsigned int healthSerial;
    unsigned int armourSerial;
    int wantedLevel;
    unsigned int wantedSerial;
    unsigned int velocitySerial;
    unsigned int controllableSerial;
    int controllable;
    unsigned int gravitySerial;
    float gravity;
    unsigned int animationSerial;
    unsigned int weaponSerial;
    unsigned int dialogSerial;
    unsigned int gameTextSerial;
    unsigned int textLabelEpoch;
    unsigned int textDrawEpoch;
    unsigned int checkpointSerial;
    unsigned int mapIconEpoch;
    unsigned int objectEpoch;
    unsigned int pickupEpoch;
    unsigned int team;
} SampGameUpdate;

typedef struct SampAttachedInfo
{
    int active;
    int model;
    int bone;
    float offset[3];
    float rotation[3];
    float scale[3];
    unsigned int colour1;
    unsigned int colour2;
} SampAttachedInfo;

typedef struct SampRemotePlayerInfo
{
    int active;
    int id;
    int skin;
    float pos[3];
    float vel[3];
    float angle;
    unsigned int colour;
    unsigned int serial;
    float health;
    float armour;
    int weapon;
    unsigned short keys;
    unsigned short leftRight;
    unsigned short upDown;
    int special;
    char name[25];
    int vehicleId;
    int seat;
    int animId;
    int animFlags;
    int isNpc;
    int dead;
    int aimValid;
    float aimPos[3];
    float aimFront[3];
    SampAttachedInfo attached[SAMP_BRIDGE_MAX_ATTACHED];
} SampRemotePlayerInfo;

typedef struct SampBulletSyncInfo
{
    int shooterId;
    int hitType;
    int hitId;
    float origin[3];
    float hitPos[3];
    int weapon;
} SampBulletSyncInfo;

typedef struct SampRemoteVehicleInfo
{
    int active;
    int id;
    int model;
    float pos[3];
    float vel[3];
    float rot[4];  // quaternion w, x, y, z from packet 200
    unsigned short keys;
    unsigned short leftRight;
    unsigned short upDown;
    unsigned int syncSerial;
    unsigned int syncCount;
    unsigned int lastSyncMs;
    float angle;
    int colour1;
    int colour2;
    float health;
    int interior;
    int engine;
    int lights;
    int alarm;
    int doors;
    int bonnet;
    int boot;
    int objective;
    int siren;
    unsigned int serial;
} SampRemoteVehicleInfo;

typedef struct SampRemoteActorInfo
{
    int active;
    int id;
    int skin;
    float pos[3];
    float angle;
    float health;
    int invulnerable;
} SampRemoteActorInfo;

typedef struct SampDialogInfo
{
    int active;
    int id;
    int style;
    char title[256];
    char button1[64];
    char button2[64];
    char body[4096];
    unsigned int serial;
} SampDialogInfo;

typedef struct SampGameTextInfo
{
    int active;
    char text[512];
    int style;
    int durationMs;
    unsigned int serial;
} SampGameTextInfo;

typedef struct SampTextLabelInfo
{
    int active;
    int id;
    unsigned int colour;
    float pos[3];
    float drawDistance;
    int los;
    int playerAttach;
    int vehicleAttach;
    char text[512];
    unsigned int serial;
} SampTextLabelInfo;

typedef struct SampScreenLabel
{
    int active;
    int id;
    float screenX;
    float screenY;
    unsigned int colour;
    float health;
    float armour;
    char text[512];
    unsigned int serial;
} SampScreenLabel;

typedef struct SampTextDrawInfo
{
    int active;
    int id;
    int flags;
    float letterSizeX;
    float letterSizeY;
    unsigned int letterColour;
    float textSizeX;
    float textSizeY;
    unsigned int boxColour;
    int shadow;
    int outline;
    unsigned int backgroundColour;
    int style;
    int selectable;
    float posX;
    float posY;
    int model;
    float rotation[3];
    float zoom;
    int colour1;
    int colour2;
    char text[512];
    unsigned int serial;
} SampTextDrawInfo;

typedef struct SampCheckpointInfo
{
    int active;
    int type;
    float pos[3];
    float nextPos[3];
    float size;
    unsigned int serial;
} SampCheckpointInfo;

typedef struct SampMapIconInfo
{
    int active;
    int id;
    float pos[3];
    int type;
    unsigned int colour;
    int style;
} SampMapIconInfo;

typedef struct SampPickupInfo
{
    int active;
    int id;
    int model;
    int type;
    float pos[3];
} SampPickupInfo;

typedef struct SampObjectInfo
{
    int active;
    int id;
    int model;
    float pos[3];
    float rotation[3];
    float drawDistance;
    int cameraCollision;
    float moveSpeed;
    float targetPos[3];
    float targetRotation[3];
    unsigned int serial;
} SampObjectInfo;

typedef struct SampAnimationInfo
{
    int active;
    char lib[64];
    char name[64];
    float delta;
    int loop;
    int lockX;
    int lockY;
    int freeze;
    int time;
    unsigned int serial;
} SampAnimationInfo;

typedef struct SampScoreInfo
{
    int id;
    int score;
    int ping;
} SampScoreInfo;

void PortSampGetGameUpdate(SampGameUpdate* out);
int PortSampSendOnFootSync(const float pos[3], float heading, int health, int armour, const float velocity[3],
                           int keys, int leftRight, int upDown, int weapon, int special);
int PortSampGetShowNametags(void);
int PortSampGetNametagLOS(void);
float PortSampGetNametagDrawDistance(void);
int PortSampSendBulletSync(int hitType, int hitId, const float origin[3], const float hitPos[3], int weapon);
int PortSampSendAimSync(int camMode, const float front[3], const float camPos[3], float aimZ, int zoomWepState,
                        int aspect);
int PortSampSendGiveTakeDamage(int taking, int playerId, float damage, int weapon, int bodyPart);
int PortSampPopBulletSync(SampBulletSyncInfo* out);
int PortSampSendVehicleSync(int vehicleId, const float pos[3], const float rotation[4], const float velocity[3],
                            float vehicleHealth, int health, int armour, int keys, int leftRight, int upDown,
                            int weapon, int siren, int landingGear);
int PortSampSendPassengerSync(int vehicleId, int seat, const float pos[3], int health, int armour, int keys,
                              int leftRight, int upDown, int weapon, int driveBy);
int PortSampSendEnterVehicleNotify(int vehicleId, int passenger);
int PortSampSendExitVehicleNotify(int vehicleId);
int PortSampGetRemotePlayerCount(void);
int PortSampGetRemoteVehicleCount(void);
int PortSampGetRemoteActorCount(void);
int PortSampGetRemotePlayer(int index, SampRemotePlayerInfo* out);
int PortSampGetRemoteVehicle(int index, SampRemoteVehicleInfo* out);
int PortSampGetRemoteActor(int index, SampRemoteActorInfo* out);
int PortSampGetSyncDebug(char* out, int outSize);
void PortSampAppendLog(const char* message);

int PortSampSendDialogResponse(int dialogId, int response, int listItem, const char* text);
int PortSampRequestScores(void);
int PortSampSendPickupPickedUp(int pickupId);
int PortSampSendPlayerDeath(int killerId, int weapon);
void PortSampGetDialog(SampDialogInfo* out);
void PortSampGetGameText(SampGameTextInfo* out);
int PortSampGetTextLabels(SampTextLabelInfo* out, int maxCount);
int PortSampGetTextDraws(SampTextDrawInfo* out, int maxCount);
int PortSampGetScores(SampScoreInfo* out, int maxCount);
int PortSampGetWeaponSlots(int* weapons, int* ammo, int maxCount);
int PortSampGetArmedWeapon(void);
int PortSampGetLocalAttached(SampAttachedInfo* out, int maxCount);
void PortSampGetLocalAnimation(SampAnimationInfo* out);
int PortSampGetObjects(SampObjectInfo* out, int maxCount);
int PortSampGetPickups(SampPickupInfo* out, int maxCount);
int PortSampGetMapIcons(SampMapIconInfo* out, int maxCount);
void PortSampGetCheckpoint(SampCheckpointInfo* out);
void PortSampSetScreenLabels(const SampScreenLabel* labels, int count);
int PortSampGetScreenLabels(SampScreenLabel* out, int maxCount);

#ifdef __cplusplus
}
#endif

#endif
