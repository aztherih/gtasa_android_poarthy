// Linux protocol test client for CI: connects to an open.mp server, waits for join
// and InitGame, sends a chat line and waits for the server to echo it back.
//
// Usage: samp_test_client <host> <port> <nickname> [chat message]
#include "samp_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace
{

struct TestContext
{
    char expected[256];
    bool echoSeen;
    bool welcomeSeen;
};

void OnChatLine(void* user, const SampChatLine* line)
{
    TestContext* ctx = static_cast<TestContext*>(user);
    if (line->playerId < 0)
    {
        printf("[server] %s\n", line->text);
        if (strstr(line->text, "Welcome") != NULL)
            ctx->welcomeSeen = true;
    }
    else
    {
        printf("[chat %d] %s\n", line->playerId, line->text);
    }
    fflush(stdout);
    if (ctx->expected[0] != 0 && strstr(line->text, ctx->expected) != NULL)
        ctx->echoSeen = true;
}

long long NowMs()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 4)
    {
        fprintf(stderr, "usage: %s <host> <port> <nickname> [chat message]\n", argv[0]);
        return 2;
    }

    const char* host = argv[1];
    unsigned short port = (unsigned short)atoi(argv[2]);
    const char* nickname = argv[3];

    TestContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    if (argc > 4)
        snprintf(ctx.expected, sizeof(ctx.expected), "%s", argv[4]);
    else
        snprintf(ctx.expected, sizeof(ctx.expected), "phase0-ping-%ld", (long)time(NULL));

    SampClient client;
    client.SetChatCallback(&OnChatLine, &ctx);

    printf("connecting to %s:%u as %s\n", host, (unsigned)port, nickname);
    fflush(stdout);
    if (!client.Connect(host, port, nickname))
    {
        printf("RESULT FAIL connect: %s\n", client.GetLastError());
        return 1;
    }

    long long deadline = NowMs() + 20000;
    SampState lastState = SAMP_STATE_DISCONNECTED;
    while (NowMs() < deadline)
    {
        client.Process();
        SampState state = client.GetState();
        if (state != lastState)
        {
            printf("state %d\n", (int)state);
            fflush(stdout);
            lastState = state;
        }
        if (state == SAMP_STATE_INITIALIZED || state == SAMP_STATE_REJECTED)
            break;
        usleep(5000);
    }

    if (client.GetState() != SAMP_STATE_INITIALIZED)
    {
        printf("RESULT FAIL did not reach InitGame: %s (state %d)\n", client.GetLastError(), (int)client.GetState());
        client.Disconnect();
        return 1;
    }
    printf("RESULT OK join: player id %d, joins %u\n", client.GetPlayerId(), client.GetJoinCount());
    printf("RESULT OK init: server '%s', time %d, weather %d, inits %u\n", client.GetServerName(), client.GetWorldTime(),
           client.GetWeather(), client.GetInitCount());

    // Collect the gamemode's OnPlayerConnect messages, then send chat.
    long long collectUntil = NowMs() + 1000;
    while (NowMs() < collectUntil)
    {
        client.Process();
        usleep(5000);
    }

    if (!client.SendChat(ctx.expected))
    {
        printf("RESULT FAIL could not send chat\n");
        client.Disconnect();
        return 1;
    }
    printf("sent chat: %s\n", ctx.expected);
    fflush(stdout);

    deadline = NowMs() + 10000;
    while (NowMs() < deadline && !ctx.echoSeen)
    {
        client.Process();
        usleep(5000);
    }

    client.Process();
    client.Disconnect();

    if (!ctx.echoSeen)
    {
        printf("RESULT FAIL chat echo not received\n");
        return 1;
    }
    printf("RESULT OK chat echo received\n");
    printf("RESULT OK all stages passed\n");
    return 0;
}
