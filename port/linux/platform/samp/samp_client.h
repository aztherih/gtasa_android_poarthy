// SA-MP 0.3.7 client core: RakNet transport, connection handshake, join and chat.
#ifndef SAMP_CLIENT_H
#define SAMP_CLIENT_H

#include <stdint.h>
#include "samp_protocol.h"

namespace RakNet
{
class RakClientInterface;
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

    SampState GetState() const { return state_; }
    int GetPlayerId() const { return playerId_; }
    int GetPing() const;
    const char* GetLastError() const { return lastError_; }
    const char* GetServerName() const { return serverName_; }
    int GetWorldTime() const { return worldTime_; }
    int GetWeather() const { return weather_; }
    unsigned int GetJoinCount() const { return joinCount_; }
    unsigned int GetInitCount() const { return initCount_; }
    unsigned int GetChatCount() const { return chatCount_; }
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

    void HandlePlayerJoin(RakNet::RPCParameters* params);
    void HandlePlayerInit(RakNet::RPCParameters* params);
    void HandleSendClientMessage(RakNet::RPCParameters* params);
    void HandleChat(RakNet::RPCParameters* params);
    void HandleConnectionRejected(RakNet::RPCParameters* params);
    void HandleConnectionAccepted(const unsigned char* data, int length);

    void SendClientJoin(uint32_t challenge);
    void PushChat(int playerId, const char* text);
    void Fail(const char* reason);
    unsigned int Now() const;

    RakNet::RakClientInterface* rak_;
    SampState state_;
    char nickname_[SAMP_MAX_PLAYER_NAME + 1];
    char lastError_[128];
    char serverName_[65];
    int playerId_;
    int worldTime_;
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
};

#endif
