# SA-MP client work memory

## Goal
Keep the Android SA-MP client strictly aligned with standard SA-MP behavior.
Remote NPC death and fall must come only from the server, like the stock client.

## Findings
- Server hit check in `samp_npc_car.pwn` used 2D center distance `< 3.0`, which is
  about 1.73 m radius, not 3 m. Commit `196936cee` silently reverted the `< 9.0`
  radius from `07f74a8c6`.
- Our client has a local go-to walk for remote peds. The drawn walker can drift
  from the server NPC position, so the server can hit the NPC off screen.
- open.mp sends RPC 166 `PlayerDeath` / `WorldPlayerDeath` (UINT16 PlayerID) to
  other clients when a player or NPC dies. It also sends it on stream-in of a
  dead player. open.mp issue #1219 confirms the dead stream-in expectation.
- Standard SA-MP mobile client (kuzia15/SAMP-Mobile GTA-2.11):
  - RPC 166 calls `CRemotePlayer::HandleDeath()`.
  - `HandleDeath` does `SetKeys(0, 0, 0)`, `GetPlayerPed()->SetDead()`,
    `SetState(PLAYER_STATE_WASTED)`, `ResetAllSyncAttributes()`.
  - `CPlayerPed::SetDead()` resets tasks at the same position, sets health 0,
    and runs the GTA `kill_actor` script command.
  - GTA `kill_actor` uses `CTaskComplexDie(WEAPONTYPE_UNARMED, ANIM_STD_PED,
    ANIM_STD_KO_FRONT, ...)`, which falls forward. The GTA death event then
    switches the ped to `CTaskSimpleDead` (PED_DEAD).
- Our client had no RPC 166 handler, so it ignored the server death message.
- RPC 137 `PlayerJoin` sends `isNpc`, but is never sent for the joining client
  itself. `HandlePlayerJoin` was overwriting `playerId_` on every join (bug).
  `playerId_` comes from RPC 139 `PlayerInit`.
- Our client blocks local damage and event responses on remote peds
  (`PortSampIsRemotePed`), so the death task must be added directly and the
  dead corpse state must be set by us, without local damage logic.

## Plan
1. Handle RPC 166 in the client core: mark the remote player dead, log it.
2. On the game side, start the GTA fall task once on the death flag, then set
   the corpse state. Reset when the server streams the player in alive again.
3. Store `isNpc` from RPC 137 and fix `playerId_` overwrite.
4. For remote NPCs on foot, use the server position as the walk target so the
   drawn NPC stays close to the server NPC.
5. Add debug output: 1 Hz per-ped log with server pos, drawn pos, error, health,
   isNpc, dead; list all remote players in the sync debug dialog.
6. Server gamemode: restore 3 m hit radius (`< 9.0`), log hit distance and both
   positions. Keep the 30 s kill text limit.
7. Do not add two NPC types yet (user said only after confirmation).
8. Push to `samp-client` on the token URL, cancel push CI, build by hand, test.

## Status
- [x] RPC 166 handler (`samp_protocol.h`, `samp_client.h/.cpp`, `samp_bridge.h/.cpp`)
- [x] Game-side fall and corpse state (`osw_linux.cpp`)
- [x] isNpc storage and playerId_ fix (`samp_client.cpp`)
- [x] NPC walk target and debug log (`osw_linux.cpp`)
- [x] Server hit radius and hit log (`samp_npc_car.pwn`)
- [x] Android CI build run `51583274046` passed (commit `b8c3f32a9`)
- [x] APK copied to `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-98.apk`
- [x] Test server run `51583287336` at `100.116.202.2:7777` ended
- [x] New test server run `51589017704` at `100.118.78.94:7777`
  (started 2026-12-24T12:53:54Z, 30 minutes)
- [ ] Device check: install APK 98, join the server, watch the walker and
  read the in-app Log / `rped debug` lines for RPC 166 and fall.

## Next
- Commit, push to `samp-client` on the token URL, cancel push CI.
- Manual Android build with `app_id_suffix=samp`.
- Start `samp_npc_car` test server run.
- Check logcat for RPC 166 and `rped debug` lines, then device video.
- Open point: dead remote ped in a vehicle does not fall while it stays in the car.
- Open point: two NPC types (killable vs never killed) are not added yet.
