// C bridge between the game/Android UI and the SA-MP client core.
// The UI thread calls Connect/SendChat/GetStatus/PopChat; the frame loop calls Process.
// One mutex guards the SampClient and the pending chat queue.
#include "samp_bridge.h"
#include "samp_client.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

namespace
{

SampClient g_client;
pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

struct PendingChat
{
    int playerId;
    char text[257];
};

const int PENDING_MAX = 128;
PendingChat g_pending[PENDING_MAX];
int g_pendingRead = 0;
int g_pendingCount = 0;

void OnChatLine(void* user, const SampChatLine* line)
{
    (void)user;
    if (g_pendingCount >= PENDING_MAX)
    {
        g_pendingRead = (g_pendingRead + 1) % PENDING_MAX;
        g_pendingCount--;
    }
    int index = (g_pendingRead + g_pendingCount) % PENDING_MAX;
    g_pending[index].playerId = line->playerId;
    snprintf(g_pending[index].text, sizeof(g_pending[index].text), "%s", line->text);
    g_pendingCount++;
}

void ClearPending()
{
    g_pendingRead = 0;
    g_pendingCount = 0;
}

}  // namespace

extern "C" {

void PortSampConnect(const char* host, int port, const char* nickname)
{
    pthread_mutex_lock(&g_mutex);
    g_client.Disconnect();
    ClearPending();
    g_client.SetChatCallback(&OnChatLine, NULL);
    g_client.Connect(host, (unsigned short)port, nickname);
    pthread_mutex_unlock(&g_mutex);
}

void PortSampDisconnect(void)
{
    pthread_mutex_lock(&g_mutex);
    g_client.Disconnect();
    pthread_mutex_unlock(&g_mutex);
}

int PortSampSendChat(const char* message)
{
    pthread_mutex_lock(&g_mutex);
    int ok = g_client.SendChat(message) ? 1 : 0;
    pthread_mutex_unlock(&g_mutex);
    return ok;
}

void PortSampProcess(void)
{
    pthread_mutex_lock(&g_mutex);
    g_client.Process();
    pthread_mutex_unlock(&g_mutex);
}

void PortSampGetStatus(char* out, int outSize)
{
    if (out == NULL || outSize <= 0)
        return;
    pthread_mutex_lock(&g_mutex);
    switch (g_client.GetState())
    {
    case SAMP_STATE_DISCONNECTED:
        snprintf(out, (size_t)outSize, "SA-MP: disconnected");
        break;
    case SAMP_STATE_CONNECTING:
        snprintf(out, (size_t)outSize, "SA-MP: connecting...");
        break;
    case SAMP_STATE_JOINING:
        snprintf(out, (size_t)outSize, "SA-MP: joining...");
        break;
    case SAMP_STATE_JOINED:
        snprintf(out, (size_t)outSize, "SA-MP: joined, waiting for the server");
        break;
    case SAMP_STATE_INITIALIZED:
        snprintf(out, (size_t)outSize, "SA-MP: connected (id %d, '%s', time %d, weather %d, ping %d ms)",
                 g_client.GetPlayerId(), g_client.GetServerName(), g_client.GetWorldTime(), g_client.GetWeather(),
                 g_client.GetPing());
        break;
    case SAMP_STATE_REJECTED:
    default:
        snprintf(out, (size_t)outSize, "SA-MP: %s", g_client.GetLastError());
        break;
    }
    pthread_mutex_unlock(&g_mutex);
}

int PortSampPopChat(char* out, int outSize)
{
    if (out == NULL || outSize <= 0)
        return 0;
    pthread_mutex_lock(&g_mutex);
    if (g_pendingCount == 0)
    {
        pthread_mutex_unlock(&g_mutex);
        return 0;
    }
    PendingChat line = g_pending[g_pendingRead];
    g_pendingRead = (g_pendingRead + 1) % PENDING_MAX;
    g_pendingCount--;
    pthread_mutex_unlock(&g_mutex);

    if (line.playerId >= 0)
        snprintf(out, (size_t)outSize, "[%d] %s", line.playerId, line.text);
    else
        snprintf(out, (size_t)outSize, "%s", line.text);
    return 1;
}

}  // extern "C"
