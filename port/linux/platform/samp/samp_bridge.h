// C bridge between the game/Android UI and the SA-MP client core.
#ifndef SAMP_BRIDGE_H
#define SAMP_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

// Optional: tell the bridge where to write samp.log (the player's user folder).
void PortSampInit(const char* userDir);
void PortSampConnect(const char* host, int port, const char* nickname);
void PortSampDisconnect(void);
int PortSampSendChat(const char* message);
// Pump the network once. Called from the port's frame loop.
void PortSampProcess(void);
void PortSampGetStatus(char* out, int outSize);
// Pops one queued chat line; returns 1 when a line was written to out.
int PortSampPopChat(char* out, int outSize);
// Pops one queued debug log line; returns 1 when a line was written to out.
int PortSampPopLog(char* out, int outSize);

#ifdef __cplusplus
}
#endif

#endif
