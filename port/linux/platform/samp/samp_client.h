// SA-MP 0.3.7 client core: connection, class select, spawn, world state and sync.
#ifndef SAMP_CLIENT_H
#define SAMP_CLIENT_H

#include <stddef.h>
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
    unsigned int colour;  // SA-MP colour, 0xRRGGBBAA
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

struct SampAnimation
{
    bool active;
    char lib[64];
    char name[64];
    float delta;
    int loop;
    int lockX;
    int lockY;
    int freeze;
    int time;
    unsigned int serial;
};

struct SampAttachedObject
{
    bool active;
    int model;
    int bone;
    float offset[3];
    float rotation[3];
    float scale[3];
    unsigned int colour1;
    unsigned int colour2;
};

struct SampBulletSync
{
    int shooterId;
    int hitType;
    int hitId;
    float origin[3];
    float hitPos[3];
    int weapon;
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
    float health;
    float armour;
    int weapon;
    unsigned short keys;
    unsigned short leftRight;
    unsigned short upDown;
    unsigned char special;
    int animId;
    int animFlags;
    int vehicleId;
    int seat;  // -1 on foot, 0 driver, 1.. passenger seat
    bool isNpc;
    bool dead;  // server sent RPC 166; cleared on a new stream-in
    bool aimValid;
    float aimPos[3];
    float aimFront[3];
    unsigned int aimSerial;
    char name[SAMP_MAX_PLAYER_NAME + 1];
    SampAttachedObject attached[SAMP_MAX_ATTACHED];
};

struct SampRemoteVehicle
{
    bool active;
    int id;
    int model;
    float pos[3];
    float vel[3];
    float quat[4];  // w, x, y, z
    unsigned short keys;
    unsigned short leftRight;
    unsigned short upDown;
    float angle;
    unsigned char colour1;
    unsigned char colour2;
    float health;
    unsigned char interior;
    unsigned char engine;
    unsigned char lights;
    unsigned char alarm;
    unsigned char doors;
    unsigned char bonnet;
    unsigned char boot;
    unsigned char objective;
    unsigned char siren;
    unsigned int serial;
    // Sync-only state for the remote vehicle debugger and the game-side
    // remote vehicle follower. syncSerial changes only on a packet 200.
    unsigned int syncSerial;
    unsigned int syncCount;
    unsigned int lastSyncTick;
    unsigned int lastDebugLogTick;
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

struct SampDialog
{
    bool active;
    int id;
    int style;
    char title[256];
    char button1[64];
    char button2[64];
    char body[4096];
    unsigned int serial;
};

struct SampGameText
{
    bool active;
    char text[512];
    int style;
    int durationMs;
    unsigned int serial;
};

struct SampTextLabel
{
    bool active;
    int id;
    unsigned int colour;
    float pos[3];
    float drawDistance;
    int los;
    int playerAttach;
    int vehicleAttach;
    char text[512];
    unsigned int serial;
};

struct SampCheckpoint
{
    bool active;
    int type;  // 0 normal, 1/2 race checkpoint
    float pos[3];
    float nextPos[3];
    float size;
    unsigned int serial;
};

struct SampMapIcon
{
    bool active;
    int id;
    float pos[3];
    int type;
    unsigned int colour;
    int style;
};

struct SampPickup
{
    bool active;
    int id;
    int model;
    int type;
    float pos[3];
};

struct SampObject
{
    bool active;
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
};

struct SampTextDraw
{
    bool active;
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
};

struct SampWeaponSlot
{
    int weapon;
    int ammo;
};

struct SampScoreEntry
{
    int id;
    int score;
    int ping;
};

typedef void (*SampChatCallback)(void* user, const SampChatLine* line);
typedef void (*SampLogCallback)(void* user, const char* message);

class SampClient
{
public:
    SampClient();
    ~SampClient();

    bool Connect(const char* host, unsigned short port, const char* nickname, const char* password = NULL);
    void Disconnect();
    // Pump received packets. Call this every frame or every few milliseconds.
    void Process();

    bool SendChat(const char* message);
    bool RequestClass(int classId);
    bool RequestSpawn();
    bool SendDialogResponse(int dialogId, int response, int listItem, const char* text);
    bool RequestScores();
    // Client-to-server on-foot sync (packet 207) in SA-MP 0.3.7 layout.
    bool SendOnFootSync(const float pos[3], float heading, unsigned char health, unsigned char armour,
                        const float velocity[3], unsigned short keys, unsigned short leftRight, unsigned short upDown,
                        unsigned char weapon = 0, unsigned char special = 0);
    // Client-to-server driver sync (packet 200) in SA-MP 0.3.7 layout.
    bool SendVehicleSync(int vehicleId, const float pos[3], const float rotation[4], const float velocity[3],
                         float vehicleHealth, unsigned char health, unsigned char armour, unsigned short keys,
                         unsigned short leftRight, unsigned short upDown, unsigned char weapon = 0,
                         unsigned char siren = 0, unsigned char landingGear = 0);
    // Client-to-server passenger sync (packet 211). seat is the 1-based seat id.
    bool SendPassengerSync(int vehicleId, int seat, const float pos[3], unsigned char health, unsigned char armour,
                           unsigned short keys, unsigned short leftRight, unsigned short upDown, unsigned char weapon,
                           bool driveBy);
    // Enter/exit vehicle notifications (RPC 26 and RPC 154).
    bool SendEnterVehicleNotify(int vehicleId, bool passenger);
    bool SendExitVehicleNotify(int vehicleId);
    // Pickup pickup notification (RPC 131).
    bool SendPickupPickedUp(int pickupId);
    // Player death notification (RPC 53). The server still owns respawn.
    bool SendPlayerDeath(int killerId, int weapon);
    // Bullet sync (packet 206) and aim sync (packet 203), SA-MP 0.3.7 layout.
    bool SendBulletSync(int hitType, int hitId, const float origin[3], const float hitPos[3], int weapon);
    bool SendAimSync(unsigned char camMode, const float front[3], const float camPos[3], float aimZ,
                     unsigned char zoomWepState, unsigned char aspect);
    // Damage report (RPC 115): taking=1 for OnPlayerTakeDamage, 0 for OnPlayerGiveDamage.
    bool SendGiveTakeDamage(bool taking, int playerId, float damage, int weapon, int bodyPart);
    // Pops one received bullet sync event; returns false when the queue is empty.
    bool PopBulletSync(SampBulletSync* out);

    SampState GetState() const { return state_; }
    int GetPlayerId() const { return playerId_; }
    int GetPing() const;
    const char* GetLastError() const { return lastError_; }
    const char* GetServerName() const { return serverName_; }
    int GetWorldTime() const { return worldHour_; }
    int GetWorldMinute() const { return worldMinute_; }
    int GetWeather() const { return weather_; }
    bool ShowNametags() const { return showNametags_; }
    float GetNametagDrawDistance() const { return nametagDrawDistance_; }
    bool NametagLOS() const { return nametagLOS_; }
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
    int GetLocalWantedLevel() const { return localWantedLevel_; }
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
    bool IsControllable() const { return controllable_; }
    float GetGravity() const { return gravity_; }
    int GetTeam() const { return team_; }
    // Change counters: the game compares these with the values it last applied.
    unsigned int GetTeleportSerial() const { return teleportSerial_; }
    unsigned int GetCameraSerial() const { return cameraSerial_; }
    unsigned int GetSkinSerial() const { return skinSerial_; }
    unsigned int GetTimeSerial() const { return timeSerial_; }
    unsigned int GetWeatherSerial() const { return weatherSerial_; }
    unsigned int GetInteriorSerial() const { return interiorSerial_; }
    unsigned int GetAnimationSerial() const { return animation_.serial; }
    unsigned int GetSpawnSerial() const { return spawnSerial_; }
    unsigned int GetHealthSerial() const { return healthSerial_; }
    unsigned int GetArmourSerial() const { return armourSerial_; }
    unsigned int GetWantedSerial() const { return wantedSerial_; }
    unsigned int GetControllableSerial() const { return controllableSerial_; }
    unsigned int GetGravitySerial() const { return gravitySerial_; }
    unsigned int GetVelocitySerial() const { return velocitySerial_; }
    void GetLocalVelocity(float out[3]) const
    {
        out[0] = velocity_[0];
        out[1] = velocity_[1];
        out[2] = velocity_[2];
    }
    const SampAnimation& GetLocalAnimation() const { return animation_; }
    unsigned int GetWeaponSerial() const { return weaponSerial_; }
    unsigned int GetGameTextSerial() const { return gameText_.serial; }
    unsigned int GetDialogSerial() const { return dialog_.serial; }
    unsigned int GetTextLabelEpoch() const { return textLabelEpoch_; }
    unsigned int GetTextDrawEpoch() const { return textDrawEpoch_; }
    unsigned int GetCheckpointSerial() const { return checkpoint_.serial; }
    unsigned int GetMapIconEpoch() const { return mapIconEpoch_; }
    unsigned int GetObjectEpoch() const { return objectEpoch_; }
    unsigned int GetPickupEpoch() const { return pickupEpoch_; }
    bool IsSpectating() const { return spectating_; }
    unsigned int GetRemotePlayerEpoch() const { return remotePlayerEpoch_; }
    unsigned int GetRemoteVehicleEpoch() const { return remoteVehicleEpoch_; }
    unsigned int GetRemoteActorEpoch() const { return remoteActorEpoch_; }
    unsigned int GetPacketTotal(int id) const { return (id >= 0 && id < 256) ? packetTotals_[id] : 0; }
    unsigned int GetVehicleSyncOk() const { return vehicleSyncOk_; }
    unsigned int GetVehicleSyncBad() const { return vehicleSyncBad_; }
    unsigned int GetVehicleSyncSent() const { return vehicleSyncSent_; }
    unsigned int GetTickMs() const { return Now(); }
    const char* GetVehicleSyncError() const { return vehicleSyncError_; }

    const SampRemotePlayer* GetRemotePlayers() const { return remotePlayers_; }
    const SampRemoteVehicle* GetRemoteVehicles() const { return remoteVehicles_; }
    const SampRemoteActor* GetRemoteActors() const { return remoteActors_; }
    const SampDialog& GetDialog() const { return dialog_; }
    const SampGameText& GetGameText() const { return gameText_; }
    const SampTextLabel* GetTextLabels() const { return textLabels_; }
    const SampTextDraw* GetTextDraws() const { return textDraws_; }
    const SampCheckpoint& GetCheckpoint() const { return checkpoint_; }
    const SampMapIcon* GetMapIcons() const { return mapIcons_; }
    const SampObject* GetObjects() const { return objects_; }
    const SampPickup* GetPickups() const { return pickups_; }
    const SampAttachedObject* GetLocalAttached() const { return localAttached_; }
    const SampWeaponSlot* GetWeapons() const { return weapons_; }
    int GetArmedWeapon() const { return armedWeapon_; }
    const SampScoreEntry* GetScores() const { return scores_; }
    int GetScoreCount() const { return scoreCount_; }
    unsigned int GetScoreSerial() const { return scoreSerial_; }
    void ClearScoreboard() { scoreCount_ = 0; scoreSerial_++; }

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
    static void OnRpcSetPlayerWantedLevel(RakNet::RPCParameters* params, void* extra);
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
    static void OnRpcWorldPlayerDeath(RakNet::RPCParameters* params, void* extra);
    static void OnRpcVehicleStreamIn(RakNet::RPCParameters* params, void* extra);
    static void OnRpcVehicleStreamOut(RakNet::RPCParameters* params, void* extra);
    static void OnRpcShowActor(RakNet::RPCParameters* params, void* extra);
    static void OnRpcHideActor(RakNet::RPCParameters* params, void* extra);
    static void OnRpcActorFacing(RakNet::RPCParameters* params, void* extra);
    static void OnRpcActorPos(RakNet::RPCParameters* params, void* extra);
    static void OnRpcActorHealth(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerColor(RakNet::RPCParameters* params, void* extra);

    static void OnRpcShowDialog(RakNet::RPCParameters* params, void* extra);
    static void OnRpcShowTextLabel(RakNet::RPCParameters* params, void* extra);
    static void OnRpcHideTextLabel(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetCheckpoint(RakNet::RPCParameters* params, void* extra);
    static void OnRpcDisableCheckpoint(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetRaceCheckpoint(RakNet::RPCParameters* params, void* extra);
    static void OnRpcDisableRaceCheckpoint(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetMapIcon(RakNet::RPCParameters* params, void* extra);
    static void OnRpcRemoveMapIcon(RakNet::RPCParameters* params, void* extra);
    static void OnRpcGiveWeapon(RakNet::RPCParameters* params, void* extra);
    static void OnRpcResetWeapons(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetArmedWeapon(RakNet::RPCParameters* params, void* extra);
    static void OnRpcApplyAnimation(RakNet::RPCParameters* params, void* extra);
    static void OnRpcClearTasks(RakNet::RPCParameters* params, void* extra);
    static void OnRpcToggleControllable(RakNet::RPCParameters* params, void* extra);
    static void OnRpcCreatePickup(RakNet::RPCParameters* params, void* extra);
    static void OnRpcDestroyPickup(RakNet::RPCParameters* params, void* extra);
    static void OnRpcCreateObject(RakNet::RPCParameters* params, void* extra);
    static void OnRpcDestroyObject(RakNet::RPCParameters* params, void* extra);
    static void OnRpcMoveObject(RakNet::RPCParameters* params, void* extra);
    static void OnRpcStopObject(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetObjectPos(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetObjectRot(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetAttachedObject(RakNet::RPCParameters* params, void* extra);
    static void OnRpcShowTextDraw(RakNet::RPCParameters* params, void* extra);
    static void OnRpcHideTextDraw(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetTextDrawString(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetVehicleHealth(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetVehicleParams(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetVehiclePos(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetVehicleZAngle(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetVehicleColours(RakNet::RPCParameters* params, void* extra);
    static void OnRpcEnterVehicle(RakNet::RPCParameters* params, void* extra);
    static void OnRpcExitVehicle(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerTeam(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerGravity(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerVelocity(RakNet::RPCParameters* params, void* extra);
    static void OnRpcSetPlayerChatBubble(RakNet::RPCParameters* params, void* extra);
    static void OnRpcScoresPings(RakNet::RPCParameters* params, void* extra);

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
    void HandleSetPlayerWantedLevel(RakNet::RPCParameters* params);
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
    void HandleWorldPlayerDeath(RakNet::RPCParameters* params);
    void HandleVehicleStreamIn(RakNet::RPCParameters* params);
    void HandleVehicleStreamOut(RakNet::RPCParameters* params);
    void HandleShowActor(RakNet::RPCParameters* params);
    void HandleHideActor(RakNet::RPCParameters* params);
    void HandleActorFacing(RakNet::RPCParameters* params);
    void HandleActorPos(RakNet::RPCParameters* params);
    void HandleActorHealth(RakNet::RPCParameters* params);
    void HandleSetPlayerColor(RakNet::RPCParameters* params);

    void HandleShowDialog(RakNet::RPCParameters* params);
    void HandleShowTextLabel(RakNet::RPCParameters* params);
    void HandleHideTextLabel(RakNet::RPCParameters* params);
    void HandleSetCheckpoint(RakNet::RPCParameters* params);
    void HandleDisableCheckpoint(RakNet::RPCParameters* params);
    void HandleSetRaceCheckpoint(RakNet::RPCParameters* params);
    void HandleDisableRaceCheckpoint(RakNet::RPCParameters* params);
    void HandleSetMapIcon(RakNet::RPCParameters* params);
    void HandleRemoveMapIcon(RakNet::RPCParameters* params);
    void HandleGiveWeapon(RakNet::RPCParameters* params);
    void HandleResetWeapons(RakNet::RPCParameters* params);
    void HandleSetArmedWeapon(RakNet::RPCParameters* params);
    void HandleApplyAnimation(RakNet::RPCParameters* params);
    void HandleClearTasks(RakNet::RPCParameters* params);
    void HandleToggleControllable(RakNet::RPCParameters* params);
    void HandleCreatePickup(RakNet::RPCParameters* params);
    void HandleDestroyPickup(RakNet::RPCParameters* params);
    void HandleCreateObject(RakNet::RPCParameters* params);
    void HandleDestroyObject(RakNet::RPCParameters* params);
    void HandleMoveObject(RakNet::RPCParameters* params);
    void HandleStopObject(RakNet::RPCParameters* params);
    void HandleSetObjectPos(RakNet::RPCParameters* params);
    void HandleSetObjectRot(RakNet::RPCParameters* params);
    void HandleSetAttachedObject(RakNet::RPCParameters* params);
    void HandleShowTextDraw(RakNet::RPCParameters* params);
    void HandleHideTextDraw(RakNet::RPCParameters* params);
    void HandleSetTextDrawString(RakNet::RPCParameters* params);
    void HandleSetVehicleHealth(RakNet::RPCParameters* params);
    void HandleSetVehicleParams(RakNet::RPCParameters* params);
    void HandleSetVehiclePos(RakNet::RPCParameters* params);
    void HandleSetVehicleZAngle(RakNet::RPCParameters* params);
    void HandleSetVehicleColours(RakNet::RPCParameters* params);
    void HandleEnterVehicle(RakNet::RPCParameters* params);
    void HandleExitVehicle(RakNet::RPCParameters* params);
    void HandleSetPlayerTeam(RakNet::RPCParameters* params);
    void HandleSetPlayerGravity(RakNet::RPCParameters* params);
    void HandleSetPlayerVelocity(RakNet::RPCParameters* params);
    void HandleSetPlayerChatBubble(RakNet::RPCParameters* params);
    void HandleScoresPings(RakNet::RPCParameters* params);

    void HandleConnectionAccepted(const unsigned char* data, int length);
    void HandleFootSyncPacket(RakNet::BitStream& bs);
    void HandlePassengerSyncPacket(RakNet::BitStream& bs);
    void HandleVehicleSyncPacket(RakNet::BitStream& bs);
    void HandleAimSyncPacket(RakNet::BitStream& bs);
    void HandleBulletSyncPacket(RakNet::BitStream& bs);
    void HandleEnterVehiclePacket(RakNet::BitStream& bs);
    void SendClientJoin(uint32_t challenge);
    void PushChat(int playerId, const char* text, unsigned int colour = 0xFFFFFFFFu);
    void Fail(const char* reason);
    void ResetWorldState();
    unsigned int Now() const;

    RakNet::RakClientInterface* rak_;
    SampState state_;
    bool passwordSent_;
    char nickname_[SAMP_MAX_PLAYER_NAME + 1];
    char lastError_[128];
    char serverName_[65];
    bool showNametags_;
    bool nametagLOS_;
    float nametagDrawDistance_;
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
    SampBulletSync bulletQueue_[32];
    int bulletHead_;
    int bulletCount_;
    unsigned int packetCounts_[256];
    unsigned int packetTotals_[256];
    unsigned int vehicleSyncOk_;
    unsigned int vehicleSyncBad_;
    unsigned int vehicleSyncSent_;
    char vehicleSyncError_[128];
    unsigned int lastStatsTick_;
    SampState lastLoggedState_;

    int classCount_;
    int selectedClass_;
    bool hasSpawnInfo_;
    SampSpawnInfo spawnInfo_;
    bool spawnRequested_;
    bool spawned_;
    char connectHost_[64];
    unsigned short connectPort_;
    char connectNick_[32];
    char connectPassword_[64];
    unsigned long long retryAtMs_;
    int retryCount_;
    bool spectating_;
    int localSkin_;
    float localPos_[3];
    float localAngle_;
    float localHealth_;
    float localArmour_;
    int localWantedLevel_;
    int localInterior_;
    int cameraMode_;
    float cameraPos_[3];
    float cameraLookAt_[3];
    int cameraCut_;
    int vehicleId_;
    int vehicleSeat_;
    bool controllable_;
    float gravity_;
    float velocity_[3];
    unsigned int velocitySerial_;
    SampAnimation animation_;
    int team_;
    unsigned int teleportSerial_;
    unsigned int cameraSerial_;
    unsigned int skinSerial_;
    unsigned int timeSerial_;
    unsigned int weatherSerial_;
    unsigned int interiorSerial_;
    unsigned int spawnSerial_;
    unsigned int healthSerial_;
    unsigned int armourSerial_;
    unsigned int wantedSerial_;
    unsigned int controllableSerial_;
    unsigned int gravitySerial_;
    unsigned int weaponSerial_;
    unsigned int remotePlayerEpoch_;
    unsigned int remoteVehicleEpoch_;
    unsigned int remoteActorEpoch_;
    unsigned int textLabelEpoch_;
    unsigned int textDrawEpoch_;
    unsigned int mapIconEpoch_;
    unsigned int objectEpoch_;
    unsigned int pickupEpoch_;
    unsigned int scoreSerial_;
    SampRemotePlayer remotePlayers_[SAMP_MAX_PLAYERS];
    SampRemoteVehicle remoteVehicles_[SAMP_MAX_VEHICLES];
    SampRemoteActor remoteActors_[SAMP_MAX_ACTORS];
    SampDialog dialog_;
    SampGameText gameText_;
    SampTextLabel textLabels_[SAMP_MAX_TEXT_LABELS];
    SampTextDraw textDraws_[SAMP_MAX_TEXT_DRAWS];
    SampCheckpoint checkpoint_;
    SampMapIcon mapIcons_[SAMP_MAX_MAP_ICONS];
    SampObject objects_[SAMP_MAX_OBJECTS];
    SampPickup pickups_[SAMP_MAX_PICKUPS];
    SampAttachedObject localAttached_[SAMP_MAX_ATTACHED];
    SampWeaponSlot weapons_[SAMP_MAX_WEAPON_SLOTS];
    int armedWeapon_;
    SampScoreEntry scores_[SAMP_MAX_SCORES];
    int scoreCount_;
};

#endif
