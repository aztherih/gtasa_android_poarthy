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

}  // namespace

SampClient::SampClient()
    : rak_(NULL)
    , state_(SAMP_STATE_DISCONNECTED)
    , playerId_(-1)
    , worldTime_(0)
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
    memset(packetCounts_, 0, sizeof(packetCounts_));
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

bool SampClient::Connect(const char* host, unsigned short port, const char* nickname)
{
    Disconnect();
    Log("connect: host=%s port=%u nickname='%s'", host ? host : "(null)", (unsigned)port,
        nickname ? nickname : "(null)");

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

    Packet* packet;
    while ((packet = rak_->Receive()) != NULL)
    {
        unsigned char id = packet->data[0];
        packetCounts_[id]++;
        switch (id)
        {
        case ID_CONNECTION_REQUEST_ACCEPTED:
            Log("packet: ID_CONNECTION_REQUEST_ACCEPTED (%d bytes)", packet->length);
            HandleConnectionAccepted(packet->data, packet->length);
            break;
        case ID_DISCONNECTION_NOTIFICATION:
            Log("packet: ID_DISCONNECTION_NOTIFICATION");
            if (state_ != SAMP_STATE_DISCONNECTED && state_ != SAMP_STATE_REJECTED)
                Fail("server closed the connection");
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
            Log("packet: ID_INVALID_PASSWORD");
            Fail("wrong server password");
            break;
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
    bs.Write((uint8_t)len);
    bs.Write(message, (int)len);
    bool sent = rak_->RPC((RPCID)SAMP_RPC_PlayerChat, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    Log("sent RPC_PlayerChat (101): %u bytes -> %s", (unsigned)len, sent ? "queued" : "FAILED");
    return sent;
}

void SampClient::PushChat(int playerId, const char* text)
{
    SampChatLine line;
    line.playerId = playerId;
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

    playerId_ = playerId;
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
    uint32_t u32 = 0;
    uint16_t playerId = 0;
    uint8_t u8 = 0;

    // Layout from open.mp Shared/NetCode/core.hpp, RPC::PlayerInit (139).
    float chatRadius = 0.0f;
    float nametagDrawDistance = 0.0f;
    float gravity = 0.0f;
    uint32_t spawnInfoCount = 0;

    bs.ReadCompressed(flag);  // zone names
    bs.ReadCompressed(flag);  // player ped anims
    bs.ReadCompressed(flag);  // interior weapons
    bs.ReadCompressed(flag);  // limit global chat radius
    bs.Read(chatRadius);      // chat radius
    bs.ReadCompressed(flag);  // stunt bonus
    bs.Read(nametagDrawDistance);  // nametag draw distance
    bs.ReadCompressed(flag);  // interior exits
    bs.ReadCompressed(flag);  // nametag LOS
    bs.ReadCompressed(flag);  // manual engine and lights
    bs.Read(spawnInfoCount);  // spawn info count
    bs.Read(playerId);
    bs.ReadCompressed(flag);  // show nametags
    bs.Read(u32);             // player marker mode
    bs.Read(u8);
    worldTime_ = u8;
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
    state_ = SAMP_STATE_INITIALIZED;
    Log("RPC_PlayerInit (139): playerId=%u server='%s' time=%u weather=%u gravity=%.4f nametagDraw=%.1f chatRadius=%.1f spawnInfos=%u",
        (unsigned)playerId, serverName_, (unsigned)worldTime_, (unsigned)weather_, gravity, nametagDrawDistance,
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
    PushChat(-1, text);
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
    char message[64];
    snprintf(message, sizeof(message), "connection rejected (reason %u)", (unsigned)reason);
    Log("RPC_ConnectionRejected (130): reason=%u", (unsigned)reason);
    Fail(message);
}
