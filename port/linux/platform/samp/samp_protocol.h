// SA-MP 0.3.7 protocol constants shared by the client core and the Linux test client.
// RPC ids follow SA-MP 0.3.7 / open.mp's Shared/NetCode.
#ifndef SAMP_PROTOCOL_H
#define SAMP_PROTOCOL_H

#define SAMP_NETGAME_VERSION 4057
#define SAMP_CLIENT_VERSION_STRING "0.3.7"
#define SAMP_MAX_PLAYER_NAME 24
#define SAMP_MAX_CHAT_TEXT 255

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
    SAMP_RPC_SendClientMessage = 93,
    SAMP_RPC_UpdateScoresPingsIPs = 155
};

#endif
