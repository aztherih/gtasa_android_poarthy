// SA-MP 0.3.7 client core: connection, class select, spawn, world state and sync.
#ifndef SAMP_CLIENT_H
#define SAMP_CLIENT_H

#include <stdint.h>
#include "samp_protocol.h"

namespace RakNet
{
class RakClientInterface;
class BitStream;
struct RPCParameters;
}

enum SampState
{
    SAMP_STATE_DISCONNECTED = 0,
    SAMP_STATE_CONNECTING,
    SAMP_STATE_JOINING,
    SAMP_STATE_JOINED,
    SAMP_STATE_INITIALIZED,
    SAMP_STATE_REJECTED
};

struct SampChatLine
{
    int playerId;  // -1 for server messages
    char text[257];
};

struct SampSpawnInfo
{
    int selectable;
    int team;
    int skin;
    float pos[3];
    float rotation;
    int weapons[3];
    int ammo[3];
};

struct SampRemotePlayer
{
    bool active;
    int id;
    int skin;
    float pos[3];
    float vel[3];
    float angle;
    unsigned int colour;
    unsigned int serial;
};

struct SampRemoteVehicle
{
    bool active;
    int id;
    int model;
    float pos[3];
    float angle;
    unsigned char colour1;
    unsigned char colour2;
    float health;
    unsigned char interior;
};

struct SampRemoteActor
{
    bool active;
    int id;
    int skin;
    float pos[3];
    float angle;
    float health;
    int invulnerable;
};

typedef void (*SampChatCallback)(void* user, const SampChatLine* line);
typedef void (*SampLogCallback)(void* user, const char* message);

class SampClient
{
public:
    SampClient();
    ~SampClient();

    bool Connect(const char* host, unsigned short port, const char* nickname);
    void Disconnect();
    // Pump received packets. Call this every frame or every few milliseconds.
    void Process();

    bool SendChat(const char* message);
    bool RequestClass(int classId);
    bool RequestSpawn();
    // Client-to-server on-foot sync (packet 207) in SA-MP 0.3.7 layout.
    bool SendOnFootSync(const float pos[3], float heading, unsigned char health, unsigned char armour,
                        const float velocity[3], unsigned short keys);

    SampState GetState() const { return state_; }
    int GetPlayerId() const { return playerId_; }
    int GetPing() const;
    const char* GetLastError() const { return lastError_; }
    const char* GetServerName() const { return serverName_; }
    int GetWorldTime() const { return worldHour_; }
    int GetWorldMinute() const { return worldMinute_; }
    int GetWeather() const { return weather_; }
    unsigned int GetJoinCount() const { return joinCount_; }
    unsigned int GetInitCount() const { return initCount_; }
    unsigned int GetChatCount() const { return chatCount_; }

    // Class select / spawn.
    int GetClassCount() const { return classCount_; }
    int GetSelectedClass() const { return selectedClass_; }
    bool HasSpawnInfo() const { return hasSpawnInfo_; }
    const SampSpawnInfo& GetSpawnInfo() const { return spawnInfo_; }
    bool IsSpawned() const { return spawned_; }
    bool IsSpawnRequested() const { return spawnRequested_; }
    int GetSkin() const { return localSkin_; }
    void GetLocalPos(float out[3]) const
    {
        out[0] = localPos_[0];
        out[1] = localPos_[1];
        out[2] = localPos_[2];
    }
    float GetLocalAngle() const { return localAngle_; }
    float GetLocalHealth() const { return localHealth_; }
    float GetLocalArmour() const { return localArmour_; }
    int GetInterior() const { return localInterior_; }
    int GetCameraMode() const { return cameraMode_; }  // 0 none, 1 fixed, 2 behind
    void GetCameraPos(float out[3]) const
    {
        out[0] = cameraPos_[0];
        out[1] = cameraPos_[1];
        out[2] = cameraPos_[2];
    }
    void GetCameraLookAt(float out[3]) const
    {
        out[0] = cameraLookAt_[0];
        out[1] = cameraLookAt_[1];
        out[2] = cameraLookAt_[2];
    }
    int GetCameraCut() const { return cameraCut_; }
    int GetVehicleId() const { return vehicleId_; }
    int GetVehicleSeat() const { return vehicleSeat_; }
    // Change counters: the game compares these with the values it last applied.
    unsigned int GetTeleportSerial() const { return teleportSerial_; }
    unsigned int GetCameraSerial() const { return cameraSerial_; }
    unsigned int GetSkinSerial() const { return skinSerial_; }
    unsigned int GetTimeSerial() const { return timeSerial_; }
    unsigned int GetWeatherSerial() const { return weatherSerial_; }
    unsigned int GetInteriorSerial() const { return interiorSerial_; }
    unsigned int GetSpawnSerial() const { return spawnSerial_; }
    bool IsSpectating() const { return spectating_; }
    unsigned int GetRemotePlayerEpoch() const { return remotePlayerEpoch_; }
    unsigned int GetRemoteVehicleEpoch() const { return remoteVehicleEpoch_; }
    unsigned int GetRemoteActorEpoch() const { return remoteActorEpoch_; }

    const SampRemotePlayer* GetRemotePlayers() const { return remotePlayers_; }
    const SampRemoteVehicle* GetRemoteVehicles() const { return remoteVehicles_; }
    const SampRemoteActor* GetRemoteActors() const { return remoteActors_; }

    void SetChatCallback(SampChatCallback callback, void* user)
    {
        chatCallback_ = callback;
        chatUser_ = user;
    }
    void SetLogCallback(SampLogCallback callback, void* user)
    {
        logCallback_ = callback;
        logUser_ = user;
    }
    void Log(const char* format, ...);

private:
    static void OnRpcPlayerJoin(RakNet::RPCParameters* params, void* extra);
    static void OnRpcPlayerInit(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSendClientMessage(RakNet::RPCParameters* params, void* extra);
    static void OnRpcChat(RakNet::RPCParameters* params, void* extra);
    static void OnRpcConnectionRejected(RakNet::RPCParameters* params, void* extra);
    static void OnRpcRequestClass(RakNet::RPCParameters* params, void* extra);
    static void OnRpcRequestSpawn(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetSpawnInfo(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerPos(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerFacingAngle(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerHealth(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerArmour(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerSkin(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerInterior(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetCameraPos(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetCameraLookAt(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetCameraBehind(RakNet::RPCParameters* params, void* extra);
    static void OnRpcWorldTime(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerTime(RakNet::RPCParameters* params, void* extra);
    static void OnRpcWeather(RakNet::RPCParameters* params, void* extra);
    static void OnRpcGameText(RakNet::RPCParameters* params, void* extra);
    static void OnRpcPutPlayerInVehicle(RakNet::RPCParameters* params, void* extra);
    static void OnRpcRemovePlayerFromVehicle(RakNet::RPCParameters* params, void* extra);
    static void OnRpcToggleSpectating(RakNet::RPCParameters* params, void* extra);
    static void OnRpcForceClassSelection(RakNet::RPCParameters* params, void* extra);
    static void OnRpcPlayerStreamIn(RakNet::RPCParameters* params, void* extra);
    static void OnRpcPlayerStreamOut(RakNet::RPCParameters* params, void* extra);
    static void OnRpcVehicleStreamIn(RakNet::RPCParameters* params, void* extra);
    static void OnRpcVehicleStreamOut(RakNet::RPCParameters* params, void* extra);
    static void OnRpcShowActor(RakNet::RPCParameters* params, void* extra);
    static void OnRpcHideActor(RakNet::RPCParameters* params, void* extra);
    static void OnRpcActorFacing(RakNet::RPCParameters* params, void* extra);
    static void OnRpcActorPos(RakNet::RPCParameters* params, void* extra);
    static void OnRpcActorHealth(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerColor(RakNet::RPCParameters* params, void* extra);

    void HandlePlayerJoin(RakNet::RPCParameters* params);
    void HandlePlayerInit(RakNet::RPCParameters* params);
    void HandleSendClientMessage(RakNet::RPCParameters* params);
    void HandleChat(RakNet::RPCParameters* params);
    void HandleConnectionRejected(RakNet::RPCParameters* params);
    void HandleRequestClass(RakNet::RPCParameters* params);
    void HandleRequestSpawn(RakNet::RPCParameters* params);
    void HandleSetSpawnInfo(RakNet::RPCParameters* params);
    void HandleSetPlayerPos(RakNet::RPCParameters* params);
    void HandleSetPlayerFacingAngle(RakNet::RPCParameters* params);
    void HandleSetPlayerHealth(RakNet::RPCParameters* params);
    void HandleSetPlayerArmour(RakNet::RPCParameters* params);
    void HandleSetPlayerSkin(RakNet::RPCParameters* params);
    void HandleSetPlayerInterior(RakNet::RPCParameters* params);
    void HandleSetCameraPos(RakNet::RPCParameters* params);
    void HandleSetCameraLookAt(RakNet::RPCParameters* params);
    void HandleSetCameraBehind(RakNet::RPCParameters* params);
    void HandleWorldTime(RakNet::RPCParameters* params);
    void HandleSetPlayerTime(RakNet::RPCParameters* params);
    void HandleWeather(RakNet::RPCParameters* params);
    void HandleGameText(RakNet::RPCParameters* params);
    void HandlePutPlayerInVehicle(RakNet::RPCParameters* params);
    void HandleRemovePlayerFromVehicle(RakNet::RPCParameters* params);
    void HandleToggleSpectating(RakNet::RPCParameters* params);
    void HandleForceClassSelection(RakNet::RPCParameters* params);
    void HandlePlayerStreamIn(RakNet::RPCParameters* params);
    void HandlePlayerStreamOut(RakNet::RPCParameters* params);
    void HandleVehicleStreamIn(RakNet::RPCParameters* params);
    void HandleVehicleStreamOut(RakNet::RPCParameters* params);
    void HandleShowActor(RakNet::RPCParameters* params);
    void HandleHideActor(RakNet::RPCParameters* params);
    void HandleActorFacing(RakNet::RPCParameters* params);
    void HandleActorPos(RakNet::RPCParameters* params);
    void HandleActorHealth(RakNet::RPCParameters* params);
    void HandleSetPlayerColor(RakNet::RPCParameters* params);
    void HandleConnectionAccepted(const unsigned char* data, int length);

    void HandleFootSyncPacket(RakNet::BitStream& bs);
    void SendClientJoin(uint32_t challenge);
    void PushChat(int playerId, const char* text);
    void Fail(const char* reason);
    void ResetWorldState();
    unsigned int Now() const;

    RakNet::RakClientInterface* rak_;
    SampState state_;
    char nickname_[SAMP_MAX_PLAYER_NAME + 1];
    char lastError_[128];
    char serverName_[65];
    int playerId_;
    int worldHour_;
    int worldMinute_;
    int weather_;
    unsigned int joinCount_;
    unsigned int initCount_;
    unsigned int chatCount_;
    unsigned int connectTick_;
    SampChatCallback chatCallback_;
    void* chatUser_;
    SampLogCallback logCallback_;
    void* logUser_;
    unsigned int packetCounts_[256];
    unsigned int lastStatsTick_;
    SampState lastLoggedState_;

    int classCount_;
    int selectedClass_;
    bool hasSpawnInfo_;
    SampSpawnInfo spawnInfo_;
    bool spawnRequested_;
    bool spawned_;
    bool spectating_;
    int localSkin_;
    float localPos_[3];
    float localAngle_;
    float localHealth_;
    float localArmour_;
    int localInterior_;
    int cameraMode_;
    float cameraPos_[3];
    float cameraLookAt_[3];
    int cameraCut_;
    int vehicleId_;
    int vehicleSeat_;
    unsigned int teleportSerial_;
    unsigned int cameraSerial_;
    unsigned int skinSerial_;
    unsigned int timeSerial_;
    unsigned int weatherSerial_;
    unsigned int interiorSerial_;
    unsigned int spawnSerial_;
    unsigned int remotePlayerEpoch_;
    unsigned int remoteVehicleEpoch_;
    unsigned int remoteActorEpoch_;
    SampRemotePlayer remotePlayers_[SAMP_MAX_PLAYERS];
    SampRemoteVehicle remoteVehicles_[SAMP_MAX_VEHICLES];
    SampRemoteActor remoteActors_[SAMP_MAX_ACTORS];
};

#endif
