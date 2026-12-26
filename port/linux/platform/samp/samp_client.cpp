// SA-MP 0.3.7 client core: RakNet transport, connection handshake, join and chat.
//
// Connection sequence (SA-MP 0.3.7, as open.mp accepts it):
//   ID_CONNECTION_REQUEST_ACCEPTED with a token -> RPC_PlayerConnect (25) ->
//   RPC_PlayerJoin (137) -> RPC_PlayerInit (139) -> RPC_SendClientMessage (93).
// The open.mp server sends an ID_AUTH_KEY challenge first; the RakNet client build
// answers it in RakPeer::HandleAuthKey.
//
// The serial generator (GenerateSerial) is derived from bssth/opensamp
// (native/sampraknet_bridge.cpp, GPL-3.0).
#include "samp_client.h"
#include "samp_protocol.h"

#include <RakClientInterface.h>
#include <RakNetworkFactory.h>
#include <BitStream.h>
#include <PacketEnumerations.h>
#include <GetTime.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

using namespace RakNet;

namespace
{

uint32_t Bswap32(uint32_t v)
{
    return (v >> 24) | ((v >> 8) & 0x0000FF00u) | ((v << 8) & 0x00FF0000u) | (v << 24);
}

// 24 random characters read as a big-endian number, multiplied by factor, printed
// in upper-case hex. open.mp requires the hex serial to divide by 1001 (0x3e9).
int GenerateSerial(char* buf, uint32_t factor)
{
    static const char alphanum[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (factor == 0)
    {
        buf[0] = '0';
        buf[1] = 0;
        return 1;
    }

    uint8_t raw[24];
    for (int i = 0; i < 24; ++i)
        raw[i] = (uint8_t)alphanum[rand() % (int)(sizeof(alphanum) - 1)];

    uint32_t src[5];
    for (int i = 0; i < 5; ++i)
    {
        int o = i * 4;
        uint32_t word = (uint32_t)raw[o] | ((uint32_t)raw[o + 1] << 8) | ((uint32_t)raw[o + 2] << 16) |
                        ((uint32_t)raw[o + 3] << 24);
        src[i] = Bswap32(word);
    }

    uint32_t out[6];
    uint64_t carry = 0;
    for (int i = 0; i < 6; ++i)
    {
        uint64_t tmp = (i < 5 ? (uint64_t)src[i] * (uint64_t)factor : 0) + carry;
        out[i] = (uint32_t)(tmp & 0xFFFFFFFFu);
        carry = tmp >> 32;
    }

    uint8_t bytes[24];
    for (int i = 0; i < 6; ++i)
    {
        bytes[i * 4 + 0] = (uint8_t)(out[i] & 0xFF);
        bytes[i * 4 + 1] = (uint8_t)((out[i] >> 8) & 0xFF);
        bytes[i * 4 + 2] = (uint8_t)((out[i] >> 16) & 0xFF);
        bytes[i * 4 + 3] = (uint8_t)((out[i] >> 24) & 0xFF);
    }
    for (int i = 0; i < 12; ++i)
    {
        uint8_t tmp = bytes[i];
        bytes[i] = bytes[23 - i];
        bytes[23 - i] = tmp;
    }

    int pos = 0;
    bool notZero = false;
    for (int i = 0; i < 24 && pos < 63; ++i)
    {
        uint8_t hi = bytes[i] >> 4;
        uint8_t lo = bytes[i] & 0x0F;
        if (notZero || hi)
        {
            buf[pos++] = (char)(hi > 9 ? hi + 55 : hi + 48);
            notZero = true;
        }
        if (notZero || lo)
        {
            buf[pos++] = (char)(lo > 9 ? lo + 55 : lo + 48);
            notZero = true;
        }
    }
    if (!notZero)
    {
        buf[pos++] = '0';
    }
    buf[pos] = 0;
    return pos;
}

bool ReadDynStr8(BitStream& bs, char* out, size_t outSize)
{
    uint8_t len = 0;
    if (!bs.Read(len))
        return false;
    if ((size_t)len + 1 > outSize)
        return false;
    out[len] = 0;
    if (len == 0)
        return true;
    return bs.Read(out, (int)len);
}

bool ReadDynStr32(BitStream& bs, char* out, size_t outSize)
{
    uint32_t len = 0;
    if (!bs.Read(len) || len >= outSize)
        return false;
    out[len] = 0;
    if (len == 0)
        return true;
    return bs.Read(out, (int)len);
}

void WriteDynStr32(BitStream& bs, const char* text, size_t len)
{
    bs.Write((uint32_t)len);
    if (len > 0)
        bs.Write(text, (int)len);
}

}  // namespace

SampClient::SampClient()
    : rak_(NULL)
    , state_(SAMP_STATE_DISCONNECTED)
    , passwordSent_(false)
    , showNametags_(true)
    , nametagLOS_(false)
    , nametagDrawDistance_(70.0f)
    , playerId_(-1)
    , worldHour_(0)
    , worldMinute_(0)
    , weather_(0)
    , joinCount_(0)
    , initCount_(0)
    , chatCount_(0)
    , connectTick_(0)
    , chatCallback_(NULL)
    , chatUser_(NULL)
    , logCallback_(NULL)
    , logUser_(NULL)
    , lastStatsTick_(0)
    , lastLoggedState_(SAMP_STATE_DISCONNECTED)
{
    nickname_[0] = 0;
    lastError_[0] = 0;
    serverName_[0] = 0;
    vehicleSyncError_[0] = 0;
    memset(packetCounts_, 0, sizeof(packetCounts_));
    memset(packetTotals_, 0, sizeof(packetTotals_));
    vehicleSyncOk_ = 0;
    vehicleSyncBad_ = 0;
    vehicleSyncSent_ = 0;
    ResetWorldState();
}

void SampClient::ResetWorldState()
{
    classCount_ = 0;
    selectedClass_ = -1;
    hasSpawnInfo_ = false;
    memset(&spawnInfo_, 0, sizeof(spawnInfo_));
    spawnRequested_ = false;
    spawned_ = false;
    spectating_ = false;
    localSkin_ = 0;
    localPos_[0] = localPos_[1] = localPos_[2] = 0.0f;
    localAngle_ = 0.0f;
    localHealth_ = 100.0f;
    localArmour_ = 0.0f;
    localWantedLevel_ = 0;
    localInterior_ = 0;
    cameraMode_ = 0;
    cameraPos_[0] = cameraPos_[1] = cameraPos_[2] = 0.0f;
    cameraLookAt_[0] = cameraLookAt_[1] = cameraLookAt_[2] = 0.0f;
    cameraCut_ = 0;
    vehicleId_ = -1;
    vehicleSeat_ = -1;
    teleportSerial_ = 0;
    cameraSerial_ = 0;
    skinSerial_ = 0;
    timeSerial_ = 0;
    weatherSerial_ = 0;
    interiorSerial_ = 0;
    spawnSerial_ = 0;
    controllable_ = true;
    gravity_ = 0.008f;
    velocitySerial_ = 0;
    velocity_[0] = velocity_[1] = velocity_[2] = 0.0f;
    memset(&animation_, 0, sizeof(animation_));
    team_ = 0;
    healthSerial_ = 0;
    armourSerial_ = 0;
    wantedSerial_ = 0;
    controllableSerial_ = 0;
    gravitySerial_ = 0;
    weaponSerial_ = 0;
    remotePlayerEpoch_ = 0;
    remoteVehicleEpoch_ = 0;
    remoteActorEpoch_ = 0;
    textLabelEpoch_ = 0;
    textDrawEpoch_ = 0;
    mapIconEpoch_ = 0;
    objectEpoch_ = 0;
    pickupEpoch_ = 0;
    scoreSerial_ = 0;
    scoreCount_ = 0;
    armedWeapon_ = 0;
    showNametags_ = true;
    nametagLOS_ = false;
    nametagDrawDistance_ = 70.0f;
    bulletHead_ = 0;
    bulletCount_ = 0;
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        remotePlayers_[i].active = false;
        remotePlayers_[i].serial = 0;
        remotePlayers_[i].health = 100.0f;
        remotePlayers_[i].armour = 0.0f;
        remotePlayers_[i].weapon = 0;
        remotePlayers_[i].keys = 0;
        remotePlayers_[i].leftRight = 0;
        remotePlayers_[i].upDown = 0;
        remotePlayers_[i].special = 0;
        remotePlayers_[i].animId = 0;
        remotePlayers_[i].animFlags = 0;
        remotePlayers_[i].vehicleId = -1;
        remotePlayers_[i].seat = -1;
        remotePlayers_[i].isNpc = false;
        remotePlayers_[i].dead = false;
        remotePlayers_[i].aimValid = false;
        remotePlayers_[i].aimPos[0] = remotePlayers_[i].aimPos[1] = remotePlayers_[i].aimPos[2] = 0.0f;
        remotePlayers_[i].aimFront[0] = remotePlayers_[i].aimFront[1] = remotePlayers_[i].aimFront[2] = 0.0f;
        remotePlayers_[i].aimSerial = 0;
        remotePlayers_[i].name[0] = 0;
        memset(remotePlayers_[i].attached, 0, sizeof(remotePlayers_[i].attached));
    }
    for (int i = 0; i < SAMP_MAX_VEHICLES; ++i)
    {
        remoteVehicles_[i].active = false;
        remoteVehicles_[i].serial = 0;
        remoteVehicles_[i].engine = 1;
        remoteVehicles_[i].lights = 0;
        remoteVehicles_[i].alarm = 0;
        remoteVehicles_[i].doors = 0;
        remoteVehicles_[i].bonnet = 0;
        remoteVehicles_[i].boot = 0;
        remoteVehicles_[i].objective = 0;
        remoteVehicles_[i].siren = 0;
        remoteVehicles_[i].syncSerial = 0;
        remoteVehicles_[i].syncCount = 0;
        remoteVehicles_[i].lastSyncTick = 0;
        remoteVehicles_[i].lastDebugLogTick = 0;
        remoteVehicles_[i].vel[0] = remoteVehicles_[i].vel[1] = remoteVehicles_[i].vel[2] = 0.0f;
        remoteVehicles_[i].quat[0] = 1.0f;  // w
        remoteVehicles_[i].quat[1] = remoteVehicles_[i].quat[2] = remoteVehicles_[i].quat[3] = 0.0f;
        remoteVehicles_[i].keys = remoteVehicles_[i].leftRight = remoteVehicles_[i].upDown = 0;
    }
    for (int i = 0; i < SAMP_MAX_ACTORS; ++i)
        remoteActors_[i].active = false;
    memset(&dialog_, 0, sizeof(dialog_));
    memset(&gameText_, 0, sizeof(gameText_));
    memset(textLabels_, 0, sizeof(textLabels_));
    for (int i = 0; i < SAMP_MAX_TEXT_LABELS; ++i)
        textLabels_[i].id = i;
    memset(textDraws_, 0, sizeof(textDraws_));
    for (int i = 0; i < SAMP_MAX_TEXT_DRAWS; ++i)
        textDraws_[i].id = i;
    memset(&checkpoint_, 0, sizeof(checkpoint_));
    memset(mapIcons_, 0, sizeof(mapIcons_));
    memset(objects_, 0, sizeof(objects_));
    memset(pickups_, 0, sizeof(pickups_));
    memset(localAttached_, 0, sizeof(localAttached_));
    memset(weapons_, 0, sizeof(weapons_));
    memset(scores_, 0, sizeof(scores_));
}

void SampClient::Log(const char* format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (logCallback_ != NULL)
        logCallback_(logUser_, buffer);
    else
        fprintf(stderr, "[samp] %s\n", buffer);
}

SampClient::~SampClient()
{
    Disconnect();
}

unsigned int SampClient::Now() const
{
    return (unsigned int)GetTime();
}

bool SampClient::Connect(const char* host, unsigned short port, const char* nickname, const char* password)
{
    Disconnect();
    Log("connect: host=%s port=%u nickname='%s' password=%s", host ? host : "(null)", (unsigned)port,
        nickname ? nickname : "(null)", (password != NULL && *password != 0) ? "set" : "none");

    if (host == NULL || *host == 0 || nickname == NULL || *nickname == 0)
    {
        Fail("missing host or nickname");
        return false;
    }
    if (strlen(nickname) > SAMP_MAX_PLAYER_NAME)
    {
        Fail("nickname is longer than 24 characters");
        return false;
    }

    snprintf(nickname_, sizeof(nickname_), "%s", nickname);
    snprintf(connectHost_, sizeof(connectHost_), "%s", host);
    connectPort_ = port;
    snprintf(connectNick_, sizeof(connectNick_), "%s", nickname);
    snprintf(connectPassword_, sizeof(connectPassword_), "%s", password != NULL ? password : "");
    retryAtMs_ = 0;
    retryCount_ = 0;
    srand((unsigned int)time(NULL) ^ (unsigned int)getpid());

    rak_ = RakNetworkFactory::GetRakClientInterface();
    if (rak_ == NULL)
    {
        Fail("could not create the RakNet client");
        return false;
    }

    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_PlayerJoin, &SampClient::OnRpcPlayerJoin, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_PlayerInit, &SampClient::OnRpcPlayerInit, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SendClientMessage, &SampClient::OnRpcSendClientMessage, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_PlayerChat, &SampClient::OnRpcChat, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ConnectionRejected, &SampClient::OnRpcConnectionRejected,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_RequestClass, &SampClient::OnRpcRequestClass, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_RequestSpawn, &SampClient::OnRpcRequestSpawn, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetSpawnInfo, &SampClient::OnRpcSetSpawnInfo, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerPos, &SampClient::OnRpcSetPlayerPos, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerPosFindZ, &SampClient::OnRpcSetPlayerPos, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerFacingAngle, &SampClient::OnRpcSetPlayerFacingAngle,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerHealth, &SampClient::OnRpcSetPlayerHealth, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerArmour, &SampClient::OnRpcSetPlayerArmour, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerWantedLevel, &SampClient::OnRpcSetPlayerWantedLevel,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerSkin, &SampClient::OnRpcSetPlayerSkin, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerInterior, &SampClient::OnRpcSetPlayerInterior, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetCameraPos, &SampClient::OnRpcSetCameraPos, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetCameraLookAt, &SampClient::OnRpcSetCameraLookAt, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetCameraBehindPlayer, &SampClient::OnRpcSetCameraBehind,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_WorldTime, &SampClient::OnRpcWorldTime, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)29, &SampClient::OnRpcSetPlayerTime, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_Weather, &SampClient::OnRpcWeather, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_DisplayGameText, &SampClient::OnRpcGameText, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_PutPlayerInVehicle, &SampClient::OnRpcPutPlayerInVehicle,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_RemovePlayerFromVehicle,
                                        &SampClient::OnRpcRemovePlayerFromVehicle, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_TogglePlayerSpectating, &SampClient::OnRpcToggleSpectating,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ForceClassSelection, &SampClient::OnRpcForceClassSelection,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_WorldPlayerAdd, &SampClient::OnRpcPlayerStreamIn, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_WorldPlayerRemove, &SampClient::OnRpcPlayerStreamOut, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_WorldPlayerDeath, &SampClient::OnRpcWorldPlayerDeath, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_WorldVehicleAdd, &SampClient::OnRpcVehicleStreamIn, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_WorldVehicleRemove, &SampClient::OnRpcVehicleStreamOut, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ShowActor, &SampClient::OnRpcShowActor, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_HideActor, &SampClient::OnRpcHideActor, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetActorFacingAngle, &SampClient::OnRpcActorFacing, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetActorPos, &SampClient::OnRpcActorPos, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)178, &SampClient::OnRpcActorHealth, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)72, &SampClient::OnRpcSetPlayerColor, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ShowDialog, &SampClient::OnRpcShowDialog, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ShowTextLabel, &SampClient::OnRpcShowTextLabel, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_HideTextLabel, &SampClient::OnRpcHideTextLabel, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetCheckpoint, &SampClient::OnRpcSetCheckpoint, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_DisableCheckpoint, &SampClient::OnRpcDisableCheckpoint, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetRaceCheckpoint, &SampClient::OnRpcSetRaceCheckpoint, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_DisableRaceCheckpoint, &SampClient::OnRpcDisableRaceCheckpoint,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerMapIcon, &SampClient::OnRpcSetMapIcon, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_RemovePlayerMapIcon, &SampClient::OnRpcRemoveMapIcon, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_GivePlayerWeapon, &SampClient::OnRpcGiveWeapon, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ResetPlayerWeapons, &SampClient::OnRpcResetWeapons, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerArmedWeapon, &SampClient::OnRpcSetArmedWeapon, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ApplyPlayerAnimation, &SampClient::OnRpcApplyAnimation, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ClearPlayerTasks, &SampClient::OnRpcClearTasks, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_TogglePlayerControllable, &SampClient::OnRpcToggleControllable,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_CreatePickup, &SampClient::OnRpcCreatePickup, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_DestroyPickup, &SampClient::OnRpcDestroyPickup, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_CreateObject, &SampClient::OnRpcCreateObject, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_DestroyObject, &SampClient::OnRpcDestroyObject, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_MoveObject, &SampClient::OnRpcMoveObject, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_StopObject, &SampClient::OnRpcStopObject, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetObjectPos, &SampClient::OnRpcSetObjectPos, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetObjectRot, &SampClient::OnRpcSetObjectRot, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerAttachedObject, &SampClient::OnRpcSetAttachedObject,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ShowTextDraw, &SampClient::OnRpcShowTextDraw, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_HideTextDraw, &SampClient::OnRpcHideTextDraw, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetTextDrawString, &SampClient::OnRpcSetTextDrawString, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetVehicleHealth, &SampClient::OnRpcSetVehicleHealth, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetVehicleParams, &SampClient::OnRpcSetVehicleParams, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetVehiclePos, &SampClient::OnRpcSetVehiclePos, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetVehicleZAngle, &SampClient::OnRpcSetVehicleZAngle, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetVehicleColours, &SampClient::OnRpcSetVehicleColours, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_EnterVehicle, &SampClient::OnRpcEnterVehicle, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_ExitVehicle, &SampClient::OnRpcExitVehicle, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerTeam, &SampClient::OnRpcSetPlayerTeam, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerGravity, &SampClient::OnRpcSetPlayerGravity, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerVelocity, &SampClient::OnRpcSetPlayerVelocity, this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_SetPlayerChatBubble, &SampClient::OnRpcSetPlayerChatBubble,
                                        this);
    rak_->RegisterAsRemoteProcedureCall((RPCID)SAMP_RPC_UpdateScoresPingsIPs, &SampClient::OnRpcScoresPings, this);

    passwordSent_ = password != NULL && *password != 0;
    if (passwordSent_)
        rak_->SetPassword(password);

    ResetWorldState();
    state_ = SAMP_STATE_CONNECTING;
    connectTick_ = Now();
    lastStatsTick_ = 0;
    lastError_[0] = 0;
    playerId_ = -1;
    memset(packetCounts_, 0, sizeof(packetCounts_));
    if (!rak_->Connect(host, port, 0, 0, 5))
    {
        Fail("Connect() failed");
        return false;
    }
    Log("RakNet connect started (state=CONNECTING)");
    return true;
}

void SampClient::Disconnect()
{
    if (rak_ != NULL || state_ != SAMP_STATE_DISCONNECTED)
        Log("disconnect (state=%d, rak=%s)", (int)state_, rak_ != NULL ? "yes" : "no");
    if (rak_ != NULL)
    {
        rak_->Disconnect(50);
        RakNetworkFactory::DestroyRakClientInterface(rak_);
        rak_ = NULL;
    }
    state_ = SAMP_STATE_DISCONNECTED;
    lastLoggedState_ = SAMP_STATE_DISCONNECTED;
    retryAtMs_ = 0;
}

void SampClient::Fail(const char* reason)
{
    snprintf(lastError_, sizeof(lastError_), "%s", reason ? reason : "unknown error");
    state_ = SAMP_STATE_REJECTED;
    Log("FAILED: %s", lastError_);
}

int SampClient::GetPing() const
{
    return rak_ != NULL ? rak_->GetAveragePing() : -1;
}

void SampClient::Process()
{
    if (rak_ == NULL)
        return;
    if (state_ == SAMP_STATE_REJECTED && retryAtMs_ != 0 && Now() >= retryAtMs_)
    {
        char host[64];
        char nick[32];
        char password[64];
        snprintf(host, sizeof(host), "%s", connectHost_);
        snprintf(nick, sizeof(nick), "%s", connectNick_);
        snprintf(password, sizeof(password), "%s", connectPassword_);
        unsigned short port = connectPort_;
        int retry = retryCount_;
        retryAtMs_ = 0;
        Log("auto reconnect attempt %d to %s:%u", retry + 1, host, (unsigned)port);
        Disconnect();
        if (Connect(host, port, nick, password[0] != 0 ? password : NULL))
        {
            retryCount_ = retry + 1;
            if (retryCount_ >= 15)
            {
                retryAtMs_ = 0;
                Log("auto reconnect stopped after %d attempts", retryCount_);
            }
        }
        return;
    }

    Packet* packet;
    while ((packet = rak_->Receive()) != NULL)
    {
        unsigned char id = packet->data[0];
        packetCounts_[id]++;
        packetTotals_[id]++;
        switch (id)
        {
        case ID_CONNECTION_REQUEST_ACCEPTED:
            Log("packet: ID_CONNECTION_REQUEST_ACCEPTED (%d bytes)", packet->length);
            HandleConnectionAccepted(packet->data, packet->length);
            break;
        case ID_DISCONNECTION_NOTIFICATION:
            Log("packet: ID_DISCONNECTION_NOTIFICATION");
            if (state_ != SAMP_STATE_DISCONNECTED && state_ != SAMP_STATE_REJECTED)
            {
                spawned_ = false;
                Fail("server closed the connection");
            }
            break;
        case ID_CONNECTION_LOST:
            Log("packet: ID_CONNECTION_LOST");
            if (state_ != SAMP_STATE_DISCONNECTED && state_ != SAMP_STATE_REJECTED)
                Fail("connection lost");
            break;
        case ID_CONNECTION_ATTEMPT_FAILED:
            Log("packet: ID_CONNECTION_ATTEMPT_FAILED");
            Fail("connection attempt failed");
            break;
        case ID_NO_FREE_INCOMING_CONNECTIONS:
            Log("packet: ID_NO_FREE_INCOMING_CONNECTIONS");
            Fail("server is full");
            break;
        case ID_CONNECTION_BANNED:
            Log("packet: ID_CONNECTION_BANNED");
            Fail("banned from the server");
            break;
        case ID_INVALID_PASSWORD:
            Log("packet: ID_INVALID_PASSWORD (password sent=%s)", passwordSent_ ? "yes" : "no");
            Fail(passwordSent_ ? "server join password rejected" : "server join password required");
            break;
        case SAMP_PACKET_PlayerSync:
        {
            BitStream bs(packet->data, packet->length, false);
            bs.IgnoreBits(8);
            HandleFootSyncPacket(bs);
            break;
        }
        case SAMP_PACKET_VehicleSync:
        {
            BitStream bs(packet->data, packet->length, false);
            bs.IgnoreBits(8);
            HandleVehicleSyncPacket(bs);
            break;
        }
        case SAMP_PACKET_PassengerSync:
        {
            BitStream bs(packet->data, packet->length, false);
            bs.IgnoreBits(8);
            HandlePassengerSyncPacket(bs);
            break;
        }
        case SAMP_PACKET_AimSync:
        {
            BitStream bs(packet->data, packet->length, false);
            bs.IgnoreBits(8);
            HandleAimSyncPacket(bs);
            break;
        }
        case SAMP_PACKET_BulletSync:
        {
            BitStream bs(packet->data, packet->length, false);
            bs.IgnoreBits(8);
            HandleBulletSyncPacket(bs);
            break;
        }
        default:
            // Other packets (RPCs are handled by their callbacks; sync and other
            // game packets are counted and reported in the periodic stats line).
            break;
        }
        rak_->DeallocatePacket(packet);
    }

    if (state_ != lastLoggedState_)
    {
        Log("state: %d -> %d (playerId=%d, ping=%d ms)", (int)lastLoggedState_, (int)state_, playerId_, GetPing());
        lastLoggedState_ = state_;
    }

    unsigned int now = Now();
    if (now - lastStatsTick_ >= 5000)
    {
        if (lastStatsTick_ != 0 && state_ >= SAMP_STATE_JOINED)
        {
            char stats[400];
            int pos = snprintf(stats, sizeof(stats), "stats: state=%d playerId=%d ping=%d ms packets:", (int)state_,
                               playerId_, GetPing());
            for (int i = 0; i < 256; ++i)
            {
                if (packetCounts_[i] != 0 && pos < (int)sizeof(stats) - 16)
                    pos += snprintf(stats + pos, sizeof(stats) - (size_t)pos, " %d=%u", i, packetCounts_[i]);
            }
            Log("%s", stats);
        }
        memset(packetCounts_, 0, sizeof(packetCounts_));
        lastStatsTick_ = now;
    }

    if ((state_ == SAMP_STATE_CONNECTING || state_ == SAMP_STATE_JOINING) && Now() - connectTick_ > 15000)
        Fail(state_ == SAMP_STATE_CONNECTING ? "connection timed out" : "join timed out");
}

void SampClient::HandleConnectionAccepted(const unsigned char* data, int length)
{
    if (state_ != SAMP_STATE_CONNECTING)
        return;
    if (length < 1 + 4 + 2 + 2 + 4)
    {
        Fail("short connection-accepted packet");
        return;
    }

    BitStream bs((unsigned char*)data, (unsigned int)length, false);
    uint32_t binaryAddress = 0;
    uint16_t port = 0;
    uint16_t playerIndex = 0;
    uint32_t challenge = 0;
    bs.IgnoreBits(8);
    bs.Read(binaryAddress);
    bs.Read(port);
    bs.Read(playerIndex);
    bs.Read(challenge);

    playerId_ = playerIndex;
    Log("connection accepted: address=0x%08X port=%u playerIndex=%u challenge=0x%08X", binaryAddress,
        (unsigned)port, (unsigned)playerIndex, challenge);
    state_ = SAMP_STATE_JOINING;
    SendClientJoin(challenge);
}

void SampClient::SendClientJoin(uint32_t challenge)
{
    char serial[64];
    GenerateSerial(serial, 0x3e9);

    const uint32_t version = SAMP_NETGAME_VERSION;
    const uint8_t modded = 1;
    const uint8_t nameLen = (uint8_t)strlen(nickname_);
    const uint32_t challengeResponse = challenge ^ version;
    const uint8_t serialLen = (uint8_t)strlen(serial);
    const uint8_t versionLen = (uint8_t)strlen(SAMP_CLIENT_VERSION_STRING);

    BitStream bs;
    bs.Write(version);
    bs.Write(modded);
    bs.Write(nameLen);
    bs.Write(nickname_, nameLen);
    bs.Write(challengeResponse);
    bs.Write(serialLen);
    bs.Write(serial, serialLen);
    bs.Write(versionLen);
    bs.Write(SAMP_CLIENT_VERSION_STRING, versionLen);

    bool sent = rak_->RPC((RPCID)SAMP_RPC_PlayerConnect, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    Log("sent RPC_PlayerConnect (25): version=%u modded=%u nick='%s' serialLen=%u client='%s' -> %s", version,
        (unsigned)modded, nickname_, (unsigned)serialLen, SAMP_CLIENT_VERSION_STRING, sent ? "queued" : "FAILED");
}

bool SampClient::SendChat(const char* message)
{
    if (rak_ == NULL || state_ < SAMP_STATE_JOINED || message == NULL || *message == 0)
        return false;

    size_t len = strlen(message);
    if (len > SAMP_MAX_CHAT_TEXT)
        len = SAMP_MAX_CHAT_TEXT;

    BitStream bs;
    if (message[0] == '/')
    {
        WriteDynStr32(bs, message, len);
        bool sent = rak_->RPC((RPCID)SAMP_RPC_PlayerCommand, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                              UNASSIGNED_NETWORK_ID, NULL);
        Log("sent RPC_PlayerCommand (50): '%s' -> %s", message, sent ? "queued" : "FAILED");
        return sent;
    }
    bs.Write((uint8_t)len);
    bs.Write(message, (int)len);
    bool sent = rak_->RPC((RPCID)SAMP_RPC_PlayerChat, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    Log("sent RPC_PlayerChat (101): %u bytes -> %s", (unsigned)len, sent ? "queued" : "FAILED");
    return sent;
}

bool SampClient::RequestClass(int classId)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED)
        return false;
    if (classId < 0 || (classCount_ > 0 && classId >= classCount_))
    {
        Log("RequestClass refused: class %d out of range (count=%d)", classId, classCount_);
        return false;
    }
    selectedClass_ = classId;
    BitStream bs;
    bs.Write((uint16_t)classId);
    bool sent = rak_->RPC((RPCID)SAMP_RPC_RequestClass, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    Log("sent RPC_PlayerRequestClass (128): class=%d -> %s", classId, sent ? "queued" : "FAILED");
    return sent;
}

bool SampClient::RequestSpawn()
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED)
        return false;
    if (spawnRequested_ || spawned_)
    {
        Log("RequestSpawn ignored: spawn already requested=%d spawned=%d", spawnRequested_ ? 1 : 0,
            spawned_ ? 1 : 0);
        return true;
    }
    spawnRequested_ = true;
    BitStream bs;
    bool sent = rak_->RPC((RPCID)SAMP_RPC_RequestSpawn, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    Log("sent RPC_PlayerRequestSpawn (129) -> %s", sent ? "queued" : "FAILED");
    return sent;
}

bool SampClient::SendOnFootSync(const float pos[3], float heading, unsigned char health, unsigned char armour,
                                const float velocity[3], unsigned short keys, unsigned short leftRight,
                                unsigned short upDown, unsigned char weapon, unsigned char special)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_)
        return false;

    BitStream bs;
    bs.Write((uint8_t)SAMP_PACKET_PlayerSync);
    bs.Write(leftRight);  // left/right analog
    bs.Write(upDown);     // up/down analog
    bs.Write(keys);
    bs.Write(pos[0]);
    bs.Write(pos[1]);
    bs.Write(pos[2]);
    // Quaternion about the Z axis from the heading angle (degrees). The server
    // reads this as 4 raw floats (open.mp NetworkBitStream::Read raw layout).
    // Stock quaternions have z = -sin(half) for GTA heading H.
    const float half = heading * 0.5f * 0.017453292519943295f;
    bs.Write(cosf(half));
    bs.Write(0.0f);
    bs.Write(0.0f);
    bs.Write(-sinf(half));
    bs.Write(health);
    bs.Write(armour);
    bs.Write(weapon);  // weapon / additional key
    bs.Write(special);  // special action
    bs.Write(velocity[0]);
    bs.Write(velocity[1]);
    bs.Write(velocity[2]);
    bs.Write(0.0f);
    bs.Write(0.0f);
    bs.Write(0.0f);
    bs.Write((uint16_t)0);  // surfing id
    bs.Write((uint16_t)0);  // animation id
    bs.Write((uint16_t)0);  // animation flags
    bool sent = rak_->Send(&bs, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0);
    return sent;
}

bool SampClient::SendBulletSync(int hitType, int hitId, const float origin[3], const float hitPos[3], int weapon)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_ || origin == NULL || hitPos == NULL)
        return false;
    BitStream bs;
    bs.Write((uint8_t)SAMP_PACKET_BulletSync);
    bs.Write((uint8_t)hitType);
    bs.Write((uint16_t)hitId);
    bs.Write(origin[0]);
    bs.Write(origin[1]);
    bs.Write(origin[2]);
    bs.Write(hitPos[0]);
    bs.Write(hitPos[1]);
    bs.Write(hitPos[2]);
    bs.Write(0.0f);
    bs.Write(0.0f);
    bs.Write(0.0f);
    bs.Write((uint8_t)weapon);
    return rak_->Send(&bs, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0);
}

bool SampClient::SendAimSync(unsigned char camMode, const float front[3], const float camPos[3], float aimZ,
                             unsigned char zoomWepState, unsigned char aspect)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_ || front == NULL || camPos == NULL)
        return false;
    BitStream bs;
    bs.Write((uint8_t)SAMP_PACKET_AimSync);
    bs.Write((uint8_t)camMode);
    bs.Write(front[0]);
    bs.Write(front[1]);
    bs.Write(front[2]);
    bs.Write(camPos[0]);
    bs.Write(camPos[1]);
    bs.Write(camPos[2]);
    bs.Write(aimZ);
    bs.Write((uint8_t)zoomWepState);
    bs.Write((uint8_t)aspect);
    return rak_->Send(&bs, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 1);
}

bool SampClient::SendGiveTakeDamage(bool taking, int playerId, float damage, int weapon, int bodyPart)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_)
        return false;
    BitStream bs;
    bs.Write((bool)taking);
    bs.Write((uint16_t)playerId);
    bs.Write((float)damage);
    bs.Write((uint32_t)weapon);
    bs.Write((uint32_t)bodyPart);
    bool sent = rak_->RPC((RPCID)SAMP_RPC_PlayerGiveTakeDamage, &bs, HIGH_PRIORITY, RELIABLE_ORDERED, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    return sent;
}

bool SampClient::PopBulletSync(SampBulletSync* out)
{
    if (out == NULL || bulletCount_ <= 0)
        return false;
    *out = bulletQueue_[bulletHead_];
    bulletHead_ = (bulletHead_ + 1) % 32;
    bulletCount_--;
    return true;
}

void SampClient::PushChat(int playerId, const char* text, unsigned int colour)
{
    SampChatLine line;
    line.playerId = playerId;
    line.colour = colour | 0xFFu;
    snprintf(line.text, sizeof(line.text), "%s", text ? text : "");
    chatCount_++;
    Log("chat: %s '%s'", playerId < 0 ? "server" : "player", line.text);
    if (chatCallback_ != NULL)
        chatCallback_(chatUser_, &line);
}

void SampClient::OnRpcPlayerJoin(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandlePlayerJoin(params);
}

void SampClient::OnRpcPlayerInit(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandlePlayerInit(params);
}

void SampClient::OnRpcSendClientMessage(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSendClientMessage(params);
}

void SampClient::OnRpcChat(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleChat(params);
}

void SampClient::OnRpcConnectionRejected(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleConnectionRejected(params);
}

void SampClient::HandlePlayerJoin(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t playerId = 0;
    uint32_t colour = 0;
    uint8_t isNpc = 0;
    char name[SAMP_MAX_PLAYER_NAME + 1];
    name[0] = 0;
    bs.Read(playerId);
    bs.Read(colour);
    bs.Read(isNpc);
    ReadDynStr8(bs, name, sizeof(name));

    // open.mp sends PlayerJoin for other players and for existing players to
    // the joining client. It is not sent for the client itself: the own id
    // comes from RPC 139 PlayerInit. Do not overwrite playerId_ here.
    if (playerId < SAMP_MAX_PLAYERS)
    {
        remotePlayers_[playerId].isNpc = isNpc != 0;
        snprintf(remotePlayers_[playerId].name, sizeof(remotePlayers_[playerId].name), "%s", name);
    }
    joinCount_++;
    Log("RPC_PlayerJoin (137): playerId=%u colour=0x%08X isNpc=%u name='%s'", (unsigned)playerId, colour,
        (unsigned)isNpc, name);
    if (state_ < SAMP_STATE_JOINED)
        state_ = SAMP_STATE_JOINED;
}

void SampClient::HandlePlayerInit(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    bool flag = false;
    bool showNametags = false;
    uint32_t u32 = 0;
    uint16_t playerId = 0;
    uint8_t u8 = 0;

    // Layout from open.mp Shared/NetCode/core.hpp, RPC::PlayerInit (139).
    float chatRadius = 0.0f;
    float nametagDrawDistance = 0.0f;
    float gravity = 0.0f;
    uint32_t spawnInfoCount = 0;
    bool disableNametagLOS = false;

    bs.ReadCompressed(flag);  // zone names
    bs.ReadCompressed(flag);  // player ped anims
    bs.ReadCompressed(flag);  // interior weapons
    bs.ReadCompressed(flag);  // limit global chat radius
    bs.Read(chatRadius);      // chat radius
    bs.ReadCompressed(flag);  // stunt bonus
    bs.Read(nametagDrawDistance);  // nametag draw distance
    bs.ReadCompressed(flag);  // interior exits
    bs.ReadCompressed(disableNametagLOS);  // DisableNameTagLOS
    bs.ReadCompressed(flag);  // manual engine and lights
    bs.Read(spawnInfoCount);  // spawn info count
    bs.Read(playerId);
    bs.ReadCompressed(showNametags);  // show nametags
    bs.Read(u32);             // player marker mode
    bs.Read(u8);
    worldHour_ = u8;
    bs.Read(u8);
    weather_ = u8;
    bs.Read(gravity);         // gravity
    bs.ReadCompressed(flag);  // LAN mode
    bs.Read(u32);             // death drop amount
    bs.ReadCompressed(flag);  // instagib
    bs.Read(u32);             // on-foot rate
    bs.Read(u32);             // in-car rate
    bs.Read(u32);             // weapon rate
    bs.Read(u32);             // multiplier
    bs.Read(u32);             // lag compensation
    ReadDynStr8(bs, serverName_, sizeof(serverName_));

    playerId_ = playerId;
    initCount_++;
    // open.mp sends PlayerJoin before PlayerInit, so keep the isNpc flags the
    // join messages set while the rest of the world state is reset.
    bool npcFlags[SAMP_MAX_PLAYERS];
    char names[SAMP_MAX_PLAYERS][SAMP_MAX_PLAYER_NAME + 1];
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        npcFlags[i] = remotePlayers_[i].isNpc;
        snprintf(names[i], sizeof(names[i]), "%s", remotePlayers_[i].name);
    }
    ResetWorldState();
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        remotePlayers_[i].isNpc = npcFlags[i];
        snprintf(remotePlayers_[i].name, sizeof(remotePlayers_[i].name), "%s", names[i]);
    }
    showNametags_ = showNametags;
    nametagLOS_ = !disableNametagLOS;
    nametagDrawDistance_ = nametagDrawDistance;
    classCount_ = (int)spawnInfoCount;
    if (classCount_ > 256)
        classCount_ = 256;
    state_ = SAMP_STATE_INITIALIZED;
    Log("RPC_PlayerInit (139): playerId=%u server='%s' time=%u weather=%u gravity=%.4f nametagDraw=%.1f chatRadius=%.1f spawnInfos=%u",
        (unsigned)playerId, serverName_, (unsigned)worldHour_, (unsigned)weather_, gravity, nametagDrawDistance,
        chatRadius, (unsigned)spawnInfoCount);
}

void SampClient::HandleSendClientMessage(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t colour = 0;
    uint32_t len = 0;
    char text[257];
    if (!bs.Read(colour) || !bs.Read(len) || len > 256)
        return;
    if (len > 0 && !bs.Read(text, (int)len))
        return;
    text[len] = 0;
    PushChat(-1, text, colour);
}

void SampClient::HandleChat(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t sender = 0;
    uint8_t len = 0;
    char text[257];
    if (!bs.Read(sender) || !bs.Read(len))
        return;
    if (len > 0 && !bs.Read(text, (int)len))
        return;
    text[len] = 0;
    PushChat(sender, text);
}

void SampClient::HandleConnectionRejected(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t reason = 0;
    bs.Read(reason);
    char message[96];
    const char* why = "unknown";
    switch (reason)
    {
    case 0: why = "server is full"; break;
    case 1: why = "wrong server password"; break;
    case 2: why = "name already in use"; break;
    case 3: why = "banned from the server"; break;
    default: break;
    }
    snprintf(message, sizeof(message), "connection rejected (reason %u: %s)", (unsigned)reason, why);
    Log("RPC_ConnectionRejected (130): reason=%u (%s)", (unsigned)reason, why);
    Fail(message);
    if (reason == 2 && connectHost_[0] != 0)
    {
        retryAtMs_ = Now() + 5000;
        char line[160];
        snprintf(line, sizeof(line), "* %s. Retrying in 5 seconds... (attempt %d)", why, retryCount_ + 1);
        PushChat(-1, line);
    }
}

// ---- Class selection, spawn and RPC handlers ----

void SampClient::OnRpcRequestClass(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleRequestClass(params);
}
void SampClient::OnRpcRequestSpawn(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleRequestSpawn(params);
}
void SampClient::OnRpcSetSpawnInfo(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetSpawnInfo(params);
}
void SampClient::OnRpcSetPlayerPos(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerPos(params);
}
void SampClient::OnRpcSetPlayerFacingAngle(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerFacingAngle(params);
}
void SampClient::OnRpcSetPlayerHealth(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerHealth(params);
}
void SampClient::OnRpcSetPlayerArmour(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerArmour(params);
}
void SampClient::OnRpcSetPlayerWantedLevel(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerWantedLevel(params);
}
void SampClient::OnRpcSetPlayerSkin(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerSkin(params);
}
void SampClient::OnRpcSetPlayerInterior(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerInterior(params);
}
void SampClient::OnRpcSetCameraPos(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetCameraPos(params);
}
void SampClient::OnRpcSetCameraLookAt(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetCameraLookAt(params);
}
void SampClient::OnRpcSetCameraBehind(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetCameraBehind(params);
}
void SampClient::OnRpcWorldTime(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleWorldTime(params);
}
void SampClient::OnRpcSetPlayerTime(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerTime(params);
}
void SampClient::OnRpcWeather(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleWeather(params);
}
void SampClient::OnRpcGameText(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleGameText(params);
}
void SampClient::OnRpcPutPlayerInVehicle(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandlePutPlayerInVehicle(params);
}
void SampClient::OnRpcRemovePlayerFromVehicle(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleRemovePlayerFromVehicle(params);
}
void SampClient::OnRpcToggleSpectating(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleToggleSpectating(params);
}
void SampClient::OnRpcForceClassSelection(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleForceClassSelection(params);
}
void SampClient::OnRpcPlayerStreamIn(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandlePlayerStreamIn(params);
}
void SampClient::OnRpcPlayerStreamOut(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandlePlayerStreamOut(params);
}
void SampClient::OnRpcWorldPlayerDeath(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleWorldPlayerDeath(params);
}
void SampClient::OnRpcVehicleStreamIn(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleVehicleStreamIn(params);
}
void SampClient::OnRpcVehicleStreamOut(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleVehicleStreamOut(params);
}
void SampClient::OnRpcShowActor(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleShowActor(params);
}
void SampClient::OnRpcHideActor(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleHideActor(params);
}
void SampClient::OnRpcActorFacing(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleActorFacing(params);
}
void SampClient::OnRpcActorPos(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleActorPos(params);
}
void SampClient::OnRpcActorHealth(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleActorHealth(params);
}
void SampClient::OnRpcSetPlayerColor(RPCParameters* params, void* extra)
{
    static_cast<SampClient*>(extra)->HandleSetPlayerColor(params);
}

void SampClient::HandleRequestClass(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t selectable = 0, team = 0, unk = 0;
    uint32_t skin = 0, weapons[3] = {0, 0, 0}, ammos[3] = {0, 0, 0};
    float pos[3] = {0, 0, 0}, angle = 0.0f;
    if (!bs.Read(selectable) || !bs.Read(team) || !bs.Read(skin) || !bs.Read(unk) || !bs.Read(pos[0]) ||
        !bs.Read(pos[1]) || !bs.Read(pos[2]) || !bs.Read(angle))
    {
        Log("RPC_PlayerRequestClassResponse (128): short packet");
        return;
    }
    for (int i = 0; i < 3; ++i)
        bs.Read(weapons[i]);
    for (int i = 0; i < 3; ++i)
        bs.Read(ammos[i]);

    spawnInfo_.selectable = selectable;
    spawnInfo_.team = team;
    spawnInfo_.skin = (int)skin;
    spawnInfo_.pos[0] = pos[0];
    spawnInfo_.pos[1] = pos[1];
    spawnInfo_.pos[2] = pos[2];
    spawnInfo_.rotation = angle;
    for (int i = 0; i < 3; ++i)
    {
        spawnInfo_.weapons[i] = (int)weapons[i];
        spawnInfo_.ammo[i] = (int)ammos[i];
    }
    hasSpawnInfo_ = true;
    if (selectedClass_ >= 0 && selectedClass_ + 1 > classCount_)
        classCount_ = selectedClass_ + 1;
    localSkin_ = (int)skin;
    for (int i = 0; i < 3; ++i)
        localPos_[i] = pos[i];
    localAngle_ = angle;
    skinSerial_++;
    teleportSerial_++;
    Log("RPC_PlayerRequestClassResponse (128): class=%d selectable=%u team=%u skin=%u pos=%.2f,%.2f,%.2f angle=%.1f weapons=%u,%u,%u",
        selectedClass_, (unsigned)selectable, (unsigned)team, (unsigned)skin, pos[0], pos[1], pos[2], angle,
        (unsigned)weapons[0], (unsigned)weapons[1], (unsigned)weapons[2]);
    PushChat(-1, "* Class selected. Press Spawn to play.");
}

void SampClient::HandleSetSpawnInfo(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t team = 0, unk = 0;
    uint32_t skin = 0, weapons[3] = {0, 0, 0}, ammos[3] = {0, 0, 0};
    float pos[3] = {0, 0, 0}, angle = 0.0f;
    if (!bs.Read(team) || !bs.Read(skin) || !bs.Read(unk) || !bs.Read(pos[0]) || !bs.Read(pos[1]) ||
        !bs.Read(pos[2]) || !bs.Read(angle))
        return;
    for (int i = 0; i < 3; ++i)
        bs.Read(weapons[i]);
    for (int i = 0; i < 3; ++i)
        bs.Read(ammos[i]);

    spawnInfo_.selectable = 1;
    spawnInfo_.team = team;
    spawnInfo_.skin = (int)skin;
    spawnInfo_.pos[0] = pos[0];
    spawnInfo_.pos[1] = pos[1];
    spawnInfo_.pos[2] = pos[2];
    spawnInfo_.rotation = angle;
    for (int i = 0; i < 3; ++i)
    {
        spawnInfo_.weapons[i] = (int)weapons[i];
        spawnInfo_.ammo[i] = (int)ammos[i];
    }
    hasSpawnInfo_ = true;
    for (int i = 0; i < 3; ++i)
        localPos_[i] = pos[i];
    localAngle_ = angle;
    localSkin_ = (int)skin;
    skinSerial_++;
    teleportSerial_++;
    Log("RPC_SetSpawnInfo (68): team=%u skin=%u pos=%.2f,%.2f,%.2f angle=%.1f", (unsigned)team, (unsigned)skin,
        pos[0], pos[1], pos[2], angle);
}

void SampClient::HandleRequestSpawn(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t allow = 0;
    bs.Read(allow);
    Log("RPC_PlayerRequestSpawnResponse (129): allow=%u", (unsigned)allow);
    if (allow == 0)
    {
        spawnRequested_ = false;
        PushChat(-1, "* The server did not allow the spawn yet. Select a class first.");
        return;
    }

    BitStream out;
    bool sent = rak_->RPC((RPCID)SAMP_RPC_Spawn, &out, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID,
                          NULL);
    Log("sent RPC_Spawn (52) -> %s", sent ? "queued" : "FAILED");

    spawned_ = true;
    spawnRequested_ = false;
    if (hasSpawnInfo_)
    {
        localSkin_ = spawnInfo_.skin;
        for (int i = 0; i < 3; ++i)
            localPos_[i] = spawnInfo_.pos[i];
        localAngle_ = spawnInfo_.rotation;
    }
    localHealth_ = 100.0f;
    localArmour_ = 0.0f;
    localInterior_ = 0;
    skinSerial_++;
    teleportSerial_++;
    healthSerial_++;
    armourSerial_++;
    cameraMode_ = 2;
    cameraSerial_++;
    spawnSerial_++;
    controllable_ = true;
    controllableSerial_++;
}

void SampClient::HandleSetPlayerPos(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float pos[3];
    if (!bs.Read(pos[0]) || !bs.Read(pos[1]) || !bs.Read(pos[2]))
        return;
    for (int i = 0; i < 3; ++i)
        localPos_[i] = pos[i];
    if (spawned_)
        teleportSerial_++;
    Log("RPC_SetPlayerPos: %.2f,%.2f,%.2f", pos[0], pos[1], pos[2]);
}

void SampClient::HandleSetPlayerFacingAngle(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float angle = 0.0f;
    if (!bs.Read(angle))
        return;
    localAngle_ = angle;
    if (spawned_)
        teleportSerial_++;
}

void SampClient::HandleSetPlayerHealth(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float health = 0.0f;
    if (!bs.Read(health))
        return;
    localHealth_ = health;
    healthSerial_++;
    Log("RPC_SetPlayerHealth: %.1f", health);
}

void SampClient::HandleSetPlayerWantedLevel(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t level = 0;
    if (!bs.Read(level))
        return;
    if (level > 6)
        level = 6;
    localWantedLevel_ = (int)level;
    wantedSerial_++;
    Log("RPC_SetPlayerWantedLevel: %u", (unsigned)level);
}

void SampClient::HandleSetPlayerArmour(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float armour = 0.0f;
    if (!bs.Read(armour))
        return;
    localArmour_ = armour;
    armourSerial_++;
    Log("RPC_SetPlayerArmour: %.1f", armour);
}

void SampClient::HandleSetPlayerSkin(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t id = 0, skin = 0;
    if (!bs.Read(id) || !bs.Read(skin))
        return;
    if (id == (uint32_t)playerId_)
    {
        localSkin_ = (int)skin;
        skinSerial_++;
    }
    else if (id < SAMP_MAX_PLAYERS)
    {
        remotePlayers_[id].skin = (int)skin;
        remotePlayerEpoch_++;
    }
    Log("RPC_SetPlayerSkin: player=%u skin=%u", (unsigned)id, (unsigned)skin);
}

void SampClient::HandleSetPlayerInterior(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t interior = 0;
    if (!bs.Read(interior))
        return;
    localInterior_ = interior;
    interiorSerial_++;
}

void SampClient::HandleSetCameraPos(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float pos[3];
    if (!bs.Read(pos[0]) || !bs.Read(pos[1]) || !bs.Read(pos[2]))
        return;
    for (int i = 0; i < 3; ++i)
        cameraPos_[i] = pos[i];
    cameraMode_ = 1;
    cameraSerial_++;
    Log("RPC_SetCameraPos: %.2f,%.2f,%.2f", pos[0], pos[1], pos[2]);
}

void SampClient::HandleSetCameraLookAt(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float pos[3];
    uint8_t cut = 0;
    if (!bs.Read(pos[0]) || !bs.Read(pos[1]) || !bs.Read(pos[2]) || !bs.Read(cut))
        return;
    for (int i = 0; i < 3; ++i)
        cameraLookAt_[i] = pos[i];
    cameraCut_ = cut;
    cameraMode_ = 1;
    cameraSerial_++;
    Log("RPC_SetCameraLookAt: %.2f,%.2f,%.2f cut=%u", pos[0], pos[1], pos[2], (unsigned)cut);
}

void SampClient::HandleSetCameraBehind(RPCParameters* params)
{
    (void)params;
    cameraMode_ = 2;
    cameraSerial_++;
    Log("RPC_SetCameraBehindPlayer (162)");
}

void SampClient::HandleWorldTime(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t hour = 0;
    if (!bs.Read(hour))
        return;
    worldHour_ = hour;
    timeSerial_++;
    Log("RPC_WorldTime (94): hour=%u", (unsigned)hour);
}

void SampClient::HandleSetPlayerTime(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t hour = 0, minute = 0;
    if (!bs.Read(hour) || !bs.Read(minute))
        return;
    worldHour_ = hour;
    worldMinute_ = minute;
    timeSerial_++;
    Log("RPC_SetPlayerTime (29): %02u:%02u", (unsigned)hour, (unsigned)minute);
}

void SampClient::HandleWeather(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t weather = 0;
    if (!bs.Read(weather))
        return;
    weather_ = weather;
    weatherSerial_++;
    Log("RPC_SetPlayerWeather (152): weather=%u", (unsigned)weather);
}

void SampClient::HandleGameText(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t style = 0, time = 0;
    char text[512];
    text[0] = 0;
    if (!bs.Read(style) || !bs.Read(time) || !ReadDynStr32(bs, text, sizeof(text)))
        return;
    gameText_.active = true;
    snprintf(gameText_.text, sizeof(gameText_.text), "%s", text);
    gameText_.style = (int)style;
    gameText_.durationMs = (int)time;
    gameText_.serial++;
    Log("RPC_DisplayGameText (73): style=%u time=%u text='%s'", (unsigned)style, (unsigned)time, text);
}

void SampClient::HandlePutPlayerInVehicle(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t vehicle = 0;
    uint8_t seat = 0;
    if (!bs.Read(vehicle) || !bs.Read(seat))
        return;
    vehicleId_ = vehicle;
    vehicleSeat_ = seat;
    Log("RPC_PutPlayerInVehicle (70): vehicle=%u seat=%u", (unsigned)vehicle, (unsigned)seat);
}

void SampClient::HandleRemovePlayerFromVehicle(RPCParameters* params)
{
    (void)params;
    vehicleId_ = -1;
    vehicleSeat_ = -1;
    Log("RPC_RemovePlayerFromVehicle (71)");
}

void SampClient::HandleToggleSpectating(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t enable = 0;
    if (!bs.Read(enable))
        return;
    spectating_ = enable != 0;
    Log("RPC_TogglePlayerSpectating (124): enable=%u", (unsigned)enable);
}

void SampClient::HandleForceClassSelection(RPCParameters* params)
{
    (void)params;
    spawned_ = false;
    spawnRequested_ = false;
    cameraMode_ = 0;
    cameraSerial_++;
    Log("RPC_ForceClassSelection (74)");
}

void SampClient::HandlePlayerStreamIn(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint8_t team = 0;
    uint32_t skin = 0;
    float pos[3], angle = 0.0f;
    uint32_t colour = 0;
    uint8_t fighting = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS || !bs.Read(team) || !bs.Read(skin) || !bs.Read(pos[0]) ||
        !bs.Read(pos[1]) || !bs.Read(pos[2]) || !bs.Read(angle) || !bs.Read(colour) || !bs.Read(fighting))
        return;
    SampRemotePlayer& p = remotePlayers_[id];
    p.active = true;
    p.id = id;
    p.skin = (int)skin;
    p.pos[0] = pos[0];
    p.pos[1] = pos[1];
    p.pos[2] = pos[2];
    p.vel[0] = 0.0f;
    p.vel[1] = 0.0f;
    p.vel[2] = 0.0f;
    p.angle = angle;
    p.colour = colour;
    p.dead = false;  // a new stream-in starts alive; a dead ped gets RPC 166 after it
    p.serial++;
    remotePlayerEpoch_++;
    Log("RPC_PlayerStreamIn (32): id=%u team=%u skin=%u pos=%.1f,%.1f,%.1f npc=%d", (unsigned)id,
        (unsigned)team, (unsigned)skin, pos[0], pos[1], pos[2], p.isNpc ? 1 : 0);
}

void SampClient::HandlePlayerStreamOut(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS)
        return;
    remotePlayers_[id].active = false;
    remotePlayers_[id].dead = false;
    remotePlayerEpoch_++;
    Log("RPC_PlayerStreamOut (163): id=%u", (unsigned)id);
}

void SampClient::HandleWorldPlayerDeath(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS)
        return;
    if ((int)id == playerId_)
        return;
    remotePlayers_[id].dead = true;
    Log("RPC_WorldPlayerDeath (166): id=%u npc=%d", (unsigned)id, remotePlayers_[id].isNpc ? 1 : 0);
}

void SampClient::HandleVehicleStreamIn(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint32_t model = 0;
    float pos[3], angle = 0.0f, health = 0.0f;
    uint8_t colour1 = 0, colour2 = 0, interior = 0, light = 0, tyre = 0, siren = 0, paintjob = 0;
    uint32_t door = 0, panel = 0, body1 = 0, body2 = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_VEHICLES || !bs.Read(model) || !bs.Read(pos[0]) || !bs.Read(pos[1]) ||
        !bs.Read(pos[2]) || !bs.Read(angle) || !bs.Read(colour1) || !bs.Read(colour2) || !bs.Read(health) ||
        !bs.Read(interior) || !bs.Read(door) || !bs.Read(panel) || !bs.Read(light) || !bs.Read(tyre) ||
        !bs.Read(siren))
        return;
    uint8_t mods[SAMP_VEHICLE_MOD_MAX];
    for (int i = 0; i < SAMP_VEHICLE_MOD_MAX; ++i)
        bs.Read(mods[i]);
    bs.Read(paintjob);
    bs.Read(body1);
    bs.Read(body2);

    SampRemoteVehicle& v = remoteVehicles_[id];
    v.active = true;
    v.id = id;
    v.model = (int)model;
    v.pos[0] = pos[0];
    v.pos[1] = pos[1];
    v.pos[2] = pos[2];
    v.angle = angle;
    v.colour1 = colour1;
    v.colour2 = colour2;
    v.health = health;
    v.interior = interior;
    v.vel[0] = v.vel[1] = v.vel[2] = 0.0f;
    float inHalf = angle * 0.5f * 0.017453292519943295f;
    v.quat[0] = cosf(inHalf);
    v.quat[1] = 0.0f;
    v.quat[2] = 0.0f;
    v.quat[3] = sinf(inHalf);
    v.syncSerial++;
    v.syncCount++;
    v.lastSyncTick = Now();
    remoteVehicleEpoch_++;
    Log("RPC_VehicleStreamIn (164): id=%u model=%u pos=%.1f,%.1f,%.1f angle=%.1f colours=%u,%u health=%.0f",
        (unsigned)id, (unsigned)model, pos[0], pos[1], pos[2], angle, (unsigned)colour1, (unsigned)colour2, health);
}

void SampClient::HandleVehicleStreamOut(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_VEHICLES)
        return;
    remoteVehicles_[id].active = false;
    remoteVehicleEpoch_++;
    Log("RPC_VehicleStreamOut (165): id=%u", (unsigned)id);
}

void SampClient::HandleShowActor(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint32_t skin = 0;
    float pos[3], angle = 0.0f, health = 0.0f;
    uint8_t invulnerable = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_ACTORS || !bs.Read(skin) || !bs.Read(pos[0]) || !bs.Read(pos[1]) ||
        !bs.Read(pos[2]) || !bs.Read(angle) || !bs.Read(health) || !bs.Read(invulnerable))
        return;
    SampRemoteActor& a = remoteActors_[id];
    a.active = true;
    a.id = id;
    a.skin = (int)skin;
    a.pos[0] = pos[0];
    a.pos[1] = pos[1];
    a.pos[2] = pos[2];
    a.angle = angle;
    a.health = health;
    a.invulnerable = invulnerable;
    remoteActorEpoch_++;
    Log("RPC_ShowActor (171): id=%u skin=%u pos=%.1f,%.1f,%.1f angle=%.1f health=%.0f invuln=%u", (unsigned)id,
        (unsigned)skin, pos[0], pos[1], pos[2], angle, health, (unsigned)invulnerable);
}

void SampClient::HandleHideActor(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_ACTORS)
        return;
    remoteActors_[id].active = false;
    remoteActorEpoch_++;
    Log("RPC_HideActor (172): id=%u", (unsigned)id);
}

void SampClient::HandleActorFacing(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float angle = 0.0f;
    if (!bs.Read(id) || id >= SAMP_MAX_ACTORS || !bs.Read(angle))
        return;
    remoteActors_[id].angle = angle;
}

void SampClient::HandleActorPos(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float pos[3];
    if (!bs.Read(id) || id >= SAMP_MAX_ACTORS || !bs.Read(pos[0]) || !bs.Read(pos[1]) || !bs.Read(pos[2]))
        return;
    for (int i = 0; i < 3; ++i)
        remoteActors_[id].pos[i] = pos[i];
}

void SampClient::HandleActorHealth(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float health = 0.0f;
    if (!bs.Read(id) || id >= SAMP_MAX_ACTORS || !bs.Read(health))
        return;
    remoteActors_[id].health = health;
}

void SampClient::HandleSetPlayerColor(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint32_t colour = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS || !bs.Read(colour))
        return;
    remotePlayers_[id].colour = colour;
    remotePlayerEpoch_++;
}

void SampClient::HandleFootSyncPacket(BitStream& bs)
{
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS || id == (uint16_t)playerId_)
        return;
    // Only streamed-in players exist locally, like the stock client. Position
    // and skin come from RPC 32 PlayerStreamIn; skin 0 is the valid CJ skin.
    if (!remotePlayers_[id].active)
        return;
    uint16_t leftRight = 0, upDown = 0, keys = 0;
    bool has = false;
    if (!bs.Read(has))
        return;
    if (has)
        bs.Read(leftRight);
    if (!bs.Read(has))
        return;
    if (has)
        bs.Read(upDown);
    if (!bs.Read(keys))
        return;
    float pos[3];
    if (!bs.Read(pos[0]) || !bs.Read(pos[1]) || !bs.Read(pos[2]))
        return;
    float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;
    if (!bs.ReadNormQuat(qw, qx, qy, qz))
        return;
    // open.mp writes health and armour together as one compressed byte, then
    // weapon and special action bytes (PlayerFootSync::write).
    uint8_t healthArmour = 0, weapon = 0, special = 0;
    if (!bs.Read(healthArmour) || !bs.Read(weapon) || !bs.Read(special))
        return;
    float remoteHealth = (float)((healthArmour >> 4) & 0x0F) * 7.0f;
    float remoteArmour = (float)(healthArmour & 0x0F) * 7.0f;
    if (remoteHealth > 100.0f)
        remoteHealth = 100.0f;
    if (remoteArmour > 100.0f)
        remoteArmour = 100.0f;
    float vel[3] = {0.0f, 0.0f, 0.0f};
    float magnitude = 0.0f;
    if (bs.Read(magnitude) && magnitude > 0.00001f)
    {
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        if (bs.ReadCompressed(cx) && bs.ReadCompressed(cy) && bs.ReadCompressed(cz))
        {
            vel[0] = cx * magnitude;
            vel[1] = cy * magnitude;
            vel[2] = cz * magnitude;
        }
    }
    bool sendSurfing = false;
    if (bs.Read(sendSurfing) && sendSurfing)
    {
        uint16_t surfId = 0;
        float off[3];
        bs.Read(surfId);
        bs.Read(off[0]);
        bs.Read(off[1]);
        bs.Read(off[2]);
    }
    bool hasAnim = false;
    if (bs.Read(hasAnim) && hasAnim)
    {
        uint16_t animId = 0, animFlags = 0;
        bs.Read(animId);
        bs.Read(animFlags);
    }

    SampRemotePlayer& p = remotePlayers_[id];
    p.pos[0] = pos[0];
    p.pos[1] = pos[1];
    p.pos[2] = pos[2];
    p.vel[0] = vel[0];
    p.vel[1] = vel[1];
    p.vel[2] = vel[2];
    p.health = remoteHealth;
    p.armour = remoteArmour;
    p.weapon = weapon & 0x3F;
    p.keys = keys;
    p.leftRight = leftRight;
    p.upDown = upDown;
    p.special = special & 0x3F;
    if (p.vehicleId >= 0)
        p.vehicleId = -1;
    p.seat = -1;
    p.serial++;
    const float heading =
        -(float)(atan2(qx * qy + qz * qw, 0.5f - qx * qx - qz * qz) * 57.29577951308232);
    p.angle = heading;
    remotePlayerEpoch_++;
}
