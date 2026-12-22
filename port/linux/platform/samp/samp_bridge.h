// C bridge between the game/Android UI and the SA-MP client core.
#ifndef SAMP_BRIDGE_H
#define SAMP_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

// Optional: tell the bridge where to write samp.log (the player's user folder).
void PortSampInit(const char* userDir);
void PortSampConnect(const char* host, int port, const char* nickname);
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
// 0 = offline, 1 = connecting or joining, 2 = class select, 3 = spawned.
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
    unsigned int spawnSerial;
    unsigned int teleportSerial;
    unsigned int skinSerial;
    unsigned int cameraSerial;
    int cameraMode;  // 0 none, 1 fixed (cameraPos + cameraLookAt), 2 behind player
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
} SampGameUpdate;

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
} SampRemotePlayerInfo;

typedef struct SampRemoteVehicleInfo
{
    int active;
    int id;
    int model;
    float pos[3];
    float angle;
    int colour1;
    int colour2;
    float health;
    int interior;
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

void PortSampGetGameUpdate(SampGameUpdate* out);
int PortSampSendOnFootSync(const float pos[3], float heading, int health, int armour, const float velocity[3],
                           int keys);
int PortSampGetRemotePlayerCount(void);
int PortSampGetRemoteVehicleCount(void);
int PortSampGetRemoteActorCount(void);
int PortSampGetRemotePlayer(int index, SampRemotePlayerInfo* out);
int PortSampGetRemoteVehicle(int index, SampRemoteVehicleInfo* out);
int PortSampGetRemoteActor(int index, SampRemoteActorInfo* out);

#ifdef __cplusplus
}
#endif

#endif
