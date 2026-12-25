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
#define SAMP_MAX_TEXT_LABELS 128
#define SAMP_MAX_TEXT_DRAWS 128
#define SAMP_MAX_OBJECTS 256
#define SAMP_MAX_PICKUPS 128
#define SAMP_MAX_MAP_ICONS 64
#define SAMP_MAX_SCORES 256
#define SAMP_MAX_WEAPON_SLOTS 13
#define SAMP_MAX_ATTACHED 10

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
    SAMP_RPC_WorldPlayerDeath = 166,
    SAMP_RPC_WorldVehicleAdd = 164,
    SAMP_RPC_WorldVehicleRemove = 165,
    SAMP_RPC_ShowActor = 171,
    SAMP_RPC_HideActor = 172,
    SAMP_RPC_SetActorFacingAngle = 175,
    SAMP_RPC_SetActorPos = 176,
    SAMP_RPC_DeathMessage = 55,

    SAMP_RPC_ShowDialog = 61,
    SAMP_RPC_DialogResponse = 62,
    SAMP_RPC_ShowTextLabel = 36,
    SAMP_RPC_HideTextLabel = 58,
    SAMP_RPC_SetCheckpoint = 107,
    SAMP_RPC_DisableCheckpoint = 37,
    SAMP_RPC_SetRaceCheckpoint = 38,
    SAMP_RPC_DisableRaceCheckpoint = 39,
    SAMP_RPC_SetPlayerMapIcon = 56,
    SAMP_RPC_RemovePlayerMapIcon = 144,
    SAMP_RPC_GivePlayerWeapon = 22,
    SAMP_RPC_ResetPlayerWeapons = 21,
    SAMP_RPC_SetPlayerArmedWeapon = 67,
    SAMP_RPC_ApplyPlayerAnimation = 86,
    SAMP_RPC_ClearPlayerTasks = 87,
    SAMP_RPC_TogglePlayerControllable = 15,
    SAMP_RPC_CreatePickup = 95,
    SAMP_RPC_DestroyPickup = 63,
    SAMP_RPC_OnPlayerPickUpPickup = 131,
    SAMP_RPC_SetPlayerWantedLevel = 133,
    SAMP_RPC_CreateObject = 44,
    SAMP_RPC_DestroyObject = 47,
    SAMP_RPC_MoveObject = 99,
    SAMP_RPC_StopObject = 122,
    SAMP_RPC_SetObjectPos = 45,
    SAMP_RPC_SetObjectRot = 46,
    SAMP_RPC_SetPlayerAttachedObject = 113,
    SAMP_RPC_ShowTextDraw = 134,
    SAMP_RPC_HideTextDraw = 135,
    SAMP_RPC_SetTextDrawString = 105,
    SAMP_RPC_SetVehicleHealth = 147,
    SAMP_RPC_SetVehicleParams = 24,
    SAMP_RPC_SetVehiclePos = 159,
    SAMP_RPC_SetVehicleZAngle = 160,
    SAMP_RPC_SetVehicleColours = 151,
    SAMP_RPC_EnterVehicle = 26,
    SAMP_RPC_ExitVehicle = 154,
    SAMP_RPC_SetPlayerTeam = 69,
    SAMP_RPC_SetPlayerGravity = 146,
    SAMP_RPC_SetPlayerVelocity = 90,
    SAMP_RPC_SetPlayerChatBubble = 59,
    SAMP_RPC_RemoveBuilding = 43,
    SAMP_RPC_PlayerGiveTakeDamage = 115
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
