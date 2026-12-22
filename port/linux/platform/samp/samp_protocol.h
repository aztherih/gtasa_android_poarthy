// SA-MP 0.3.7 protocol constants shared by the client core and the Linux test client.
// RPC ids follow SA-MP 0.3.7 / open.mp's Shared/NetCode.
#ifndef SAMP_PROTOCOL_H
#define SAMP_PROTOCOL_H

#define SAMP_NETGAME_VERSION 4057
#define SAMP_CLIENT_VERSION_STRING "0.3.7"
#define SAMP_MAX_PLAYER_NAME 24
#define SAMP_MAX_CHAT_TEXT 255
#define SAMP_MAX_PLAYERS 256
#define SAMP_MAX_VEHICLES 512
#define SAMP_MAX_ACTORS 128
#define SAMP_VEHICLE_MOD_MAX 14

enum SampRpcId
{
    SAMP_RPC_PlayerConnect = 25,
    SAMP_RPC_PlayerChat = 101,
    SAMP_RPC_PlayerCommand = 50,
    SAMP_RPC_PlayerJoin = 137,
    SAMP_RPC_PlayerQuit = 138,
    SAMP_RPC_PlayerInit = 139,
    SAMP_RPC_ConnectionRejected = 130,
    SAMP_RPC_RequestClass = 128,
    SAMP_RPC_RequestSpawn = 129,
    SAMP_RPC_Spawn = 52,
    SAMP_RPC_SetSpawnInfo = 68,
    SAMP_RPC_SendClientMessage = 93,
    SAMP_RPC_UpdateScoresPingsIPs = 155,
    SAMP_RPC_SetPlayerPos = 12,
    SAMP_RPC_SetPlayerPosFindZ = 13,
    SAMP_RPC_SetPlayerFacingAngle = 19,
    SAMP_RPC_SetPlayerHealth = 14,
    SAMP_RPC_SetPlayerArmour = 66,
    SAMP_RPC_SetPlayerSkin = 153,
    SAMP_RPC_SetPlayerInterior = 156,
    SAMP_RPC_SetCameraPos = 157,
    SAMP_RPC_SetCameraLookAt = 158,
    SAMP_RPC_SetCameraBehindPlayer = 162,
    SAMP_RPC_WorldTime = 94,
    SAMP_RPC_Weather = 152,
    SAMP_RPC_SetTimeEx = 255,
    SAMP_RPC_DisplayGameText = 73,
    SAMP_RPC_PutPlayerInVehicle = 70,
    SAMP_RPC_RemovePlayerFromVehicle = 71,
    SAMP_RPC_TogglePlayerSpectating = 124,
    SAMP_RPC_ForceClassSelection = 74,
    SAMP_RPC_WorldPlayerAdd = 32,
    SAMP_RPC_WorldPlayerRemove = 163,
    SAMP_RPC_WorldVehicleAdd = 164,
    SAMP_RPC_WorldVehicleRemove = 165,
    SAMP_RPC_ShowActor = 171,
    SAMP_RPC_HideActor = 172,
    SAMP_RPC_SetActorFacingAngle = 175,
    SAMP_RPC_SetActorPos = 176,
    SAMP_RPC_DeathMessage = 55
};

enum SampPacketId
{
    SAMP_PACKET_VehicleSync = 200,
    SAMP_PACKET_AimSync = 203,
    SAMP_PACKET_BulletSync = 206,
    SAMP_PACKET_PlayerSync = 207,
    SAMP_PACKET_UnoccupiedSync = 209,
    SAMP_PACKET_TrailerSync = 210,
    SAMP_PACKET_PassengerSync = 211,
    SAMP_PACKET_SpectatorSync = 212
};

#endif
