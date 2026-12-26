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

## Video review 2026-12-24 (Screenrecorder-2026-12-24-16-27-33-490.mp4)
- Full video is 37.9 s; covers server time 12:57:34Z to 12:58:10Z.
- The walking NPC (idx 2) dies every 4 to 6 s, once per NPC car lap.
  Server log kills: killer=65535 (INVALID_PLAYER_ID, the NPC car),
  reason=49 (WEAPON_VEHICLE), hit dist 1.06 to 2.89 m.
- Walker respawns in 0 to 2 s at (-1278.2, 2504.0), which is on the car
  loop. North end (-1278.2, 2512.0) is also near loop point (-1277.0, 2511.0).
- Target NPC at (-1296.0, 2510.0) is never hit.
- Hit check uses a 3 m radius from the car center. Many kills trigger at
  2.7 to 2.9 m from the side, outside the car body, so no visual contact.
- At 14.5 s the car is off screen while the walker falls.
- Kill text is throttled to once per 30 s, so it shows twice while deaths
  happen every ~5 s.
- Wanted stars at ~10 s come from GivePoarthyWanted (30 s after connect).
- Death animation plays (fall, body on ground), then respawn cuts it short.
- Body looks horizontal in the air for a moment at fall start (14.5 s);
  likely the KO_FRONT animation, not confirmed as a bug.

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

## Changes 2026-12-24 (user approved)
- `samp_npc_car.pwn` hit test now uses real vehicle body contact:
  `IsPointInVehicleBody` checks the ped center inside the car body rectangle
  (model half sizes plus 0.35 m ped margin), same test for the player-driven
  car (`OnPlayerUpdate`) and the NPC car (`NpcCarHitCheck`).
- A vehicle must move at 1.0 m/s or more to deal damage (parked car = no hit).
- Walker lane moved to x=-1286.5, y=2501..2507 (spawn and respawn at
  -1286.5, 2501.0), clear of the NPC car loop and the bike circle.
- Added NRG-500 (model 522) with NPC rider `BikeRider` (idx 3): circle on the
  open sand, center (-1294, 2504), radius 4 m, speed 0.35, waypoint timer
  `NpcBikeTick`. Not part of any hit check.
- Added empty Turismo (model 451) at (-1288.0, 2512.0, 87.05, 180.0) near the
  player spawn. Player can enter it.
- Client code is unchanged, so APK 98 still matches the new server script.
- Gamemode compiles clean with the open.mp Pawn compiler (local check).
- Server script only. No client edit needed.

## Next
- Previous run `51612365544` ended with 0 `npc-car hit` lines and 0 walker
  deaths. Walker loop logs and bike circle logs look normal.
- Server run `51621412600` started 2026-12-24T16:07:36Z, `samp_npc_car`,
  30 min. Probe step passed.
- [x] Pushed commit `acccb4813` to `samp-client` on token URL; push CI cancelled.
- [x] Server run `51612365544` started at `100.126.225.20:7777`,
  `samp_npc_car`, 30 min, started 2026-12-24T15:14:45Z.
- Client code is unchanged, so the device needs no new APK (use APK 98).
- User to test: Turismo entry, bike circles in view, walker stays alive on the
  NPC car loop, real-contact kill with the Turismo, and no kill at 2.9 m.
- Open point: dead remote ped in a vehicle does not fall while it stays in the car.
- Open point: two NPC types (killable vs never killed) are not added yet.
- Run `51621412600` ended with 0 `npc-car hit` lines, 0 death lines, 451 walk
  route logs, 2888 bike route logs.
- Server run `51628349854` started 2026-12-24T16:49:43Z, `samp_npc_car`,
  30 min, address `100.68.47.92:7777` (new Tailscale IP per run). Probe step passed.
- Device test 2026-12-24: bike circle looks good, Turismo enters fine, walker
  stays alive. Driving a car past the map edge teleports the player back. The
  gamemode script has no boundary or teleport code and calls `SetPlayerPos` only
  at class select and spawn, so this is the GTA SA world boundary, not the
  server script. No fix needed.

## Changes 2026-12-24 (user approved): launcher restore and two NPC types
- Restored the previous warm-dusk `GateActivity` launcher from
  `96e3c0744^`, with `TouchLayoutEditorView` and the `ui/*` helper classes.
  The manifest now starts `GateActivity` again with `Theme.Port.Launcher`.
  `SampLauncherActivity` is removed.
- Added a `MULTIPLAYER` tab as the first tab. It has server address, port,
  nickname and join password fields (the join password is not saved), plus
  the SA-MP folder status and a Prepare clean SA-MP folder action. Prepare
  copies data, models, audio, text, anim, SAMP and stream.ini from the
  GTA-SA source into the current game folder, and skips movies, saves,
  user files and PC program files.
- `PLAY` now checks the base files, SA-MP files, server address and nickname,
  saves the settings to `launcher.conf` and prefs, and starts `GameActivity`
  with the `samp_host`, `samp_port`, `samp_nick` and `samp_password` extras.
- Restored original features: FILES, SAVES & MUSIC, DISPLAY, GRAPHICS, AUDIO,
  TOUCH CONTROLS (gyro aim, sliders, layout editor), and COMMUNITY.
- `samp_npc_car.pwn`: added the two NPC types. The standing target NPC
  (`TARGET_NPC`) is killable. The walker and the vehicle NPCs are never-killed
  (`NPC_SetInvulnerable`). Vehicle hit checks skip never-killed NPCs and log
  `server hit ignored` / `npc-car hit ignored` on contact.
- Gamemode compiles clean with the open.mp Pawn compiler (local check).
- Android code not compiled locally (no Android SDK on this machine).
- [x] Pushed commit `81eb3c305` to `samp-client` on token URL; push CI runs
  `51638034633` and `51638034585` cancelled.
- [x] Manual Android build run `51638144032` passed. APK:
  `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-101.apk` (artifact
  `GTA-SA-Port-poarthy-26.1.6-samp-101.apk`).
- [x] Server run `51638158531` started 2026-12-24T17:52:51Z, `samp_npc_car`,
  30 min, address `100.126.63.86:7777` (new Tailscale IP). Probe passed.
- Open point: launcher UI not tested on device yet. User to test: install APK 101,
  check restored launcher tabs and gyro/layout editor, set server address and
  nickname in MULTIPLAYER, prepare folder if needed, connect. Hit the standing
  target (killable, dies and respawns) and the walker (never killed).
- Open point: dead remote ped in a vehicle does not fall while it stays in the car.
- [x] Server run `51682145013` started 2026-12-24T22:57:24Z, `samp_npc_car`,
  30 min, address `100.115.94.1:7777` (new Tailscale IP). Probe passed. User asked
  to open the server again.

## Fix 2026-12-25: remote NPC sync and collision
- Root cause found for "car hit does not kill NPC":
  - RPC 137 PlayerJoin sets isNpc=1, but RPC 139 PlayerInit then calls
    ResetWorldState(), which cleared isNpc back to 0. The isNpc snap branch
    never ran.
  - Remote NPC peds were created with SetUsesCollision(true) and a local go-to
    task; the player car pushed the drawn target NPC 7.3 m north of the server
    NPC at (-1296, 2510). The server hit test uses the server NPC position, so
    no hit was logged.
- Client fix (commit to follow):
  - samp_client.cpp: keep isNpc flags across ResetWorldState in HandlePlayerInit.
  - osw_linux.cpp: remote NPCs use SetUsesCollision(false). Each tick the NPC
    ped is pinned to the server sync position and heading. The go-to task still
    runs 2 m ahead in the server move direction only to play the walk anim.
  - Non-NPC remote players keep the old collision and go-to behavior.
- Server script unchanged: open.mp core rejects RPC 115 give-damage with
  vehicle weapon 49/50 (WeaponSlotData slot check), so car hits on an open.mp
  NPC stay a server-side body contact test.
- Not compiled or device tested yet.
- [x] Pushed commit `9a39969d1` to `samp-client` on token URL. Push CI runs
  `51697506031` and `51697506022` cancelled.
- [x] Manual Android build run `51697598976` passed. APK:
  `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-103.apk` (artifact
  `GTA-SA-Port-poarthy-26.1.6-samp-103.apk`).
- [x] Server run `51697656066` started 2026-12-25T00:56:31Z, `samp_npc_car`,
  30 min, address `100.69.148.77:7777` (new Tailscale IP). Probe passed.
- [ ] Device check: install APK 103, join the server, drive the Turismo into
  the standing target NPC (must die, fall, and respawn) and into the walker
  (must not die). Check `rped debug` lines show `npc=1` and `err` near 0.

## Fix 2026-12-25 (second): ghost NPCs, no animations, no server hit
- Video `Screenrecorder-2026-12-25-04-31-42-74.mp4` review:
  - Target NPC stands on the car hood and roof with no animation and clips
    through the car. Cause: previous commit `9a39969d1` pinned the ped to the
    server position every tick and set `SetUsesCollision(false)`.
  - The draw error was `err=0.00` and `npc=1`, but the server logged 0
    `server hit` lines for the whole run (51697656066).
  - Cause of 0 server hits: `GetVehiclePlanarSpeed` in `samp_npc_car.pwn`
    returned raw `GetVehicleVelocity` units (GTA units per 50 Hz step, about
    0.09 at 4.5 m/s) and the test compared `< 1.0`. Every normal car speed
    was below 1.0, so both hit checks returned before the body test.
  - Also found: `SampTickRemoteVehicles` steered every server vehicle,
    including the Turismo the local player drives, toward the last server
    stream position (-1288, 2512). It reset gas/brake/steer every frame and
    could snap the local car when the error passed 25 m.
- Client fix:
  - Reverted the per-tick pin and collision-off change. Remote NPCs use
    collision again and keep the go-to walk (target = server position, snap
    at 2 m). The `isNpc` keep fix from `9a39969d1` stays.
  - `SampTickRemoteVehicles` now skips the vehicle driven by the local player
    and keeps its remote target at the local position.
- Server fix: `GetVehiclePlanarSpeed` now multiplies by 50 to return m/s.
  The gamemode compiles clean with the local open.mp Pawn compiler.
- Build/test steps:
- [x] Pushed commit `0d9440859` to `samp-client` on token URL. Push CI runs
  `51701872108` and `51701872224` cancelled.
- [x] Manual Android build run `51701926857` passed. APK:
  `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-105.apk`.
- [x] Server run `51701933117` started 2026-12-25T01:29:37Z, `samp_npc_car`,
  30 min, address `100.111.28.52:7777` (new Tailscale IP). Probe passed.
- [x] Confirmed from run `51697656066` logs (ended 01:26Z): 0 `server hit`
  lines, player state 0 1 -> 2 at 01:01:11Z (driver accepted). The speed
  threshold was the cause of the missing hit.
- [ ] Device check: install APK 105, join `100.111.28.52:7777`. Drive the
  Turismo into the standing target NPC and the walker. Target must die, fall,
  respawn; walker must not die. Check NPC walk animation is back and the car
  does not pass through the NPC.
- [x] Device check 2026-12-25 05:13 local (video
  `Screenrecorder-2026-12-25-05-13-11-99.mp4`, APK 105): driving the Turismo
  into the standing target NPC kills it. RPC 166 arrives (`id=30 npc=1`), the
  fall/death animation plays, the body falls, and the server respawns the
  target at (-1296, 2510). `rped debug` shows `npc=1`, target `err=0.00`,
  walker `err` about 0.5 to 1.3 m while walking, walker health stays 100.

## playit.gg tunnel for the test server (in place of Tailscale)
- Repository secret `PLAYIT_SECRET_KEY` is set (source copy at
  `/root/.playit_key`, never commit or echo it). Agent id:
  `bc9a70a2-11cc-454b-86d5-d3b555b369e9`. This is a normal (assignable) agent
  key, so the API is read-only. The tunnel must be created in the playit.gg
  dashboard: UDP, local address `127.0.0.1`, local port `7777`.
- `.github/workflows/samp-server.yml` now starts
  `playit-linux-amd64` (v2.1.1) on the runner with
  `--secret "$PLAYIT_SECRET_KEY"`, then reads `/v1/agents/rundata` with the
  same key to find the enabled UDP tunnel for local port 7777 and its
  `display_address`.
- The workflow probes the server on `127.0.0.1:7777` and then through the
  playit.gg address. Tailscale steps are removed. Logs artifact is now
  `samp-server-logs` (also holds `playit.log` and `playit.out`).
- [x] User created the tunnel in the dashboard: name `GTASA SA-MP test
  server`, UDP, local `127.0.0.1:7777`, display address
  `lotion-ep.tun.ply.gg:58915` (IPv4 `147.185.221.220:58915`).
- [x] Why playit failed before (found from the packet capture in run
  `51720818652`): playit forwarded the public probe to `127.0.0.1:7777`
  from a `127.x.x.x` source, and the server did not answer. The cause is
  open.mp's port-keyed packet encryption: the client encrypts every packet
  with the destination port, and the server decrypts with its configured
  `network.port`. The client sent to port 58915 but the server used 7777, so
  the server dropped every packet. It was not a playit or firewall issue.
- [x] Fix in `.github/workflows/samp-server.yml`: resolve the playit.gg
  address and port before the server starts, set `network.port` to that
  public port, and add `sudo iptables -t nat -A OUTPUT -p udp -d 127.0.0.1
  --dport 7777 -j REDIRECT --to-ports "$PLAYIT_PORT"` so the tunnel's
  forward to local 7777 reaches the server on the public port. The local
  probe now connects to `127.0.0.1:$PLAYIT_PORT`.
- [x] Verified in run `51750071164` (5 min, `samp_test`): local probe passed,
  and PlayitProbe joined through `147.185.221.220:58915` (server log line
  `PlayitProbe has joined the server (0:127.82.0.36)`), received InitGame
  and chat echo. The tunnel takes about 10 to 60 s to start forwarding, so
  early probe attempts can fail before the tunnel is ready.
- [ ] Device check: join `lotion-ep.tun.ply.gg:58915` (or
  `147.185.221.220:58915`) from the Android client. Run `51751040969`
  (`samp_test`, 20 min) ended without a reported device result. New run
  `51771876559` (`samp_test`, 30 min) started 2026-12-25T10:40:31Z, live
  until 11:10:31Z, same address and port.

## Fix 2026-12-25: remote vehicle position drifts off the server path
- Device check 2026-12-25 14:25 local (screenshot
  `Screenshot_2026-12-25-14-25-31-163_com.alyn.resamp.jpg`, run `51771876559`)
  joined through playit.gg. The Infernus NPC car was not where the stock
  client shows it.
- Client log `veh_trace.prev.log` shows the cause: the pure-pursuit
  physics driver lost the server car. Infernus target `(-1280.0, 2508.0)`,
  local car stuck at `(-1288.9, 2520.3)`, error about 14.5 m, gas 1.0,
  speed 0.125 m/s. The static Elegy also rolled about 8.5 m downhill
  (`tgt (-1283.0, 2521.0)`, local `(-1291.2, 2523.4)`) because its gas,
  brake and handbrake were all off. Snap only ran above 25 m error, so the
  car stayed on the wrong spot.
- Fix in `port/linux/platform/osw_linux.cpp`: remote vehicles now follow
  the server position and heading directly, like the stock SA-MP client.
  Extrapolate from the last sync, interpolate position in about 66 ms,
  turn heading smoothly, zero move and turn speed, gas, brake and steer,
  snap when the error is over 6 m, 4 m in Z, or the car is flipped.
- [x] Pushed commit `4166b1449` to `samp-client` on token URL. Push CI run
  `51775181345` cancelled.
- [x] Manual Android build run `51775232759` passed. APK copied to
  `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-107.apk`.
- [x] Server run `51775870470` (`samp_test`, 30 min) started
  2026-12-25T11:12:54Z, live until 11:42:54Z, address
  `lotion-ep.tun.ply.gg:58915` (port 58915, password none).
- [x] Device check APK 107: the user confirmed the remote Infernus now stays
  on the server path (car issue fixed).

## Fix 2026-12-25: invisible real player, walk animation, car hits on NPCs
- Device check 2026-12-25 14:53 local (video
  `Screenrecorder-2026-12-25-14-53-34-279.mp4`, run `51775870470`):
  - Real player id 1 (`poarthy_28`, stock client) was never drawn on our
    client. Log shows `RPC_PlayerStreamIn (32): id=1 skin=0`; our tick skipped
    every remote player with `skin <= 0`. Skin 0 is the valid CJ skin. Also
    `HandleFootSyncPacket` created players on sync without a stream-in.
  - The stock client saw our player at the right place, but with no walk
    animation. Our sync sent `keys=0`, left/right analog 0 and up/down analog
    0. The stock client drives remote peds with those fields.
  - A car hitting a remote NPC did not knock it down or damage it. The four
    `PortSampIsRemotePed` hooks blocked local collision events and damage
    responses for remote peds.
- Client fix:
  - `samp_client.cpp`: `HandleFootSyncPacket` ignores players that are not
    streamed in (no more auto-create with skin 0).
  - `osw_linux.cpp`: remote players with skin 0 are allowed. Model 0 (CJ) gets
    the dressed player clump (`SampEnsureModel0Clothes`). A skin change
    rebuilds the ped.
  - `osw_linux.cpp`, `samp_client.cpp`, `samp_features.cpp`,
    `samp_bridge.*`: on-foot (207) and in-car (200) sync now send the real
    pad keys (fire, sprint, jump, crouch, walk, aim, enter/exit, vehicle
    controls) and the signed stick values, like the stock client.
  - Removed `PortSampIsRemotePed` and its four hooks (`Events.cpp`,
    `EventHandler.cpp`, `PedIntelligence.cpp`, `osw_linux.cpp`). Remote peds
    now run normal GTA hit and collision reactions. Alive remote ped health is
    pinned to 1000 each tick like the stock client, so local hits make the
    ped fall/react but death stays server-owned (RPC 166). NPC snap is skipped
    while the ped is not standing, so a knocked-down ped is not pulled up.
- Server script unchanged.
- [x] Android CI build run `51795470494` passed (commit `48c99ae46`).
- [x] APK copied to `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-109.apk`.
- [x] Test server run `51795536497` at `lotion-ep.tun.ply.gg:58915`
  (started 2026-12-25T13:55:21Z, 30 minutes).
- [ ] Device check: see the stock player on our client, see our
  walk/run/jump animation on the stock client, and hit an NPC with a car to
  see it fall, get run over and get up (or die only on the server kill).

## Fix 2026-12-25: sync, crouch/aim/weapon, dead body height, nametags
- User report from two videos (run `51795536497`): remote peds step back
  near our player/NPC, our player walks wrong on the stock client, dead
  bodies float or sit on walls, the stock player's gun/crouch/aim is not
  shown, and player nametags/health bars are missing.
- Root causes and fixes:
  - Outgoing on-foot (207) and in-car (200) sync wrote `+sin(H/2)` for the
    quaternion. Stock writes `-sin(H/2)`, so stock clients saw our ped facing
    the reflected heading and sliding sideways. Now both send `-sin`.
  - Restored `PortSampIsRemotePed` and guard `ComputeEventResponseTask` for
    every event except `EVENT_DAMAGE`. Remote peds no longer run AI
    collision/avoidance responses (no stepping back); car-hit fall stays.
  - Remote ped z now uses the server sync z directly (creation, snap, move
    target, dead body). Removed the local ground raycast (`SampPedGroundZ`)
    that put corpses on wall tops. z snap threshold is 1.0 m, like stock.
  - Foot sync now stores and exposes `keys`, special action, and name.
    Outgoing foot sync sends special action 1 when our ped is ducking.
    Remote peds get their synced weapon (`GiveWeapon` + `SetCurrentWeapon`),
    crouch while the special action is DUCK (`SetTaskDuckSecondary` and
    keep the duck task controlled), and aim while key HANDBRAKE is set
    (`CTaskSimpleUseGun` again at the ped's forward point). Removed the
    gun aim task when not aiming; stopped actions on death/vehicle entry.
  - Player names are kept from RPC 137 across RPC 139 reset. Nametags draw
    through the existing screen label overlay: `Name (ID)` in player colour
    with stock red health bar and grey armour bar, for real (non-NPC) alive
    streamed players, within the server nametag draw distance. Show-nametags
    and draw distance now come from RPC 139.
- [ ] Build, APK and device check pending.

## Fix 2026-12-25: sync/damage packets, remote tracking, melee, knockdown, overlay
- User report from build 111 on open.mp test server: remote player drawn in
  the wrong place, stock punches/shots not seen or damaging us, car-hit NPC
  walks while lying, nametags/health bars missing. Videos and logs analyzed.
- Root causes and fixes:
  - `SampOverlayView` was added at child index 0 of the RelativeLayout, which
    is behind the SDL surface (child 0 shifted to 1). Nametags and textdraws
    never drew. Now inserted at index 1 (above surface, below HUD controls).
  - Remote players only sent/received 207 and 200. Added packet 206 bullet
    sync (send on local gun fire, receive queue, gunshot event and damage to
    local player when hitId is our id), packet 203 aim sync (send camera aim
    every 500 ms, receive and use aimPos for remote gun task), and RPC 115
    give/take damage from `CPedDamageResponseCalculator::ComputeDamageResponse`
    (take when local victim, give when local inflictor; NPC victim damage is
    skipped locally like stock). Player death RPC now sends killer id/weapon.
  - Remote ped movement now targets the server position for all players,
    snaps when standing still and error > 0.35 m, or error > 2 m / z > 1 m.
    Removed the 2 m-ahead target and 1 m-capped pull that froze peds 4.6 m
    away when the server stopped.
  - Local on-foot sync sets KEY_FIRE when `GetMeleeAttack()` is active, so
    stock clients see our punches. Remote unarmed KEY_FIRE near us (2.2 m)
    plays ANIM_MELEE_UNARMED_1/ANIM_MELEE_ATTACK_1 and applies unarmed damage.
  - Knocked-down remote peds clear the default GoTo task and are not snapped
    to the moving server position while not standing.
  - Nametag LOS flag from RPC 139 (`DisableNameTagLOS`) stored and used for
    the overlay line-of-sight check.
- Missing SA-MP client data found by research (ReSA AL API docs, stock mobile
  source, open.mp NetCode): outgoing passenger sync 211, unoccupied sync 209,
  trailer sync 210, weapons update 204, stats sync 205, marker sync 208,
  spectate 212, enter/exit/interior/damage-vehicle RPCs, client check 103;
  incoming weapons 204, stats 205 (money/drunk), markers 208, spectator 212,
  RPC 88 special action, 80 per-player nametags, 79 explosion, 16 sound,
  41/42 audio stream, 81/82 camera, 126/127 spectate, 55 death message,
  18/20 money, 35 drunk level, 43 remove building, 48 virtual world,
  145 ammo, 168 camera target.
- [x] Android CI run `51843826593` passed (commit `228708e9e`).
- [x] APK copied to `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-117.apk`.
- [x] Test server run `51844764300` started.
- [ ] Device check: nametag/health bar over stock player, close remote
  position, stock shots/punches hurt us, our shots/punches hurt stock, NPC
  car-hit knockdown recovers without walking while lying.

## Round 2026-12-26 (video: giant textdraw, health bar, remote shoot/jump, passengers)
- Video: giant cream letters are textdraw id 0 "GTASA SA-MP TEST" from
  `samp_test.pwn` (letterSize 0.35, 1.05). `SampOverlayView` sized glyphs as
  `letterY * min(w,h) * 0.75`; now uses stock mobile scale: glyph height
  20 * (H/448) * letterY, glyph width 32 * (W/640) * letterX on the 640x448
  grid, with flags (box), box/background colours, shadow and outline now
  passed from `nativeSampGetTextDraws` (16 fields).
- Screen labels now sent as 0..1 view fractions (divide by RsGlobal width and
  height); overlay scales to its own size. Overlay tick 50 -> 16 ms, native
  label refresh 60 -> 16 ms to stop nametag/health-bar lag.
- Remote shooting: bullet sync marks shooter `shootUntil = now + 1200`,
  stores hit target; `SampApplyRemotePedActions` aims when keys has aim/fire
  or a shot is recent, calls `ControlGun(GCOMMAND_FIRE)` once so the gun task
  plays the fire anim, muzzle flash and gunshot. Removed manual CEventGunShot.
  `PortSampGameOnDamageResponse` cancels damage from remote ped fire tasks
  except around the manual bullet hit (flag `sampInManualBulletDamage`).
- Remote jump: key 0x20 edge adds `CTaskSimpleJump(false)` with player launch
  force; jump task default is not replaced by StandStill/GoTo; z snap is 1 m
  when standing, 3 m when airborne.
- Passenger sync: outgoing packet 211 when local player is a passenger
  (`veh->pDriver != ped`, seat = pPassengers index + 1, 2 health bytes,
  flags = seat | driveBy<<6 | weapon<<8); incoming 211 handler
  (`HandlePassengerSyncPacket`, reads 2 health bytes as open.mp writes) sets
  seat/vehicle/flags; remote ped vehicle branch adds the ped at seat via
  `AddPassenger(slot, seat-1)`, PED_PASSENGER, AddInCarAnim(false),
  SetPedPositionInCar. Enter/exit RPC 26/154 notifications sent on local
  vehicle/seat changes. RPC 26/154 handlers set remote seat.
- Local `samp_test_client` build passed. First Android CI run `51872699277`
  failed: `CTaskSimpleJump` header missing; added `Task/TaskJumpFall.h`. Run
  `51873659254` passed (commit `0f883cd3b`).
- [x] APK copied to `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-121.apk`.
- [x] Test server run `51874037638` started at `lotion-ep.tun.ply.gg:58915`.
- [ ] Device check: textdraw size at top, nametag/health bar stays on ped,
  remote shooting anim/stance/sound, remote jump anim, passenger sync 211 on
  both sides and remote passenger seated correctly.

## Round 2026-12-26 (BUGS.md clips + standard-client video)
- Crash 01/03: `CVehicle::SetDriver(NULL)` -> `RegisterReference(NULL)` SIGSEGV;
  all 5 calls in `osw_linux.cpp` now use `SampClearVehicleDriver` (clean up
  reference, then clear `pDriver`).
- Crash 02: `Camera.cpp` `GetTaskActive()` NULL check before
  `TASK_COMPLEX_ENTER_CAR_AS_DRIVER` branch.
- Double text (09): reset `textPaint`/`shadowPaint` textScaleX and letterSpacing
  before labels in `SampOverlayView`.
- Remote car sinking/wheels (06/07): removed creation Z offset and
  `PlaceOnRoadProperly` snaps; remote car uses server position directly.
- Remote passenger lag (12): `PortSampPostPreRender` called from
  `CWorld::ProcessPedsAfterPreRender` repositions remote `PED_PASSENGER` peds
  after physics.
- Spawn: hold local ped at spawn pos for 1.2 s until collision streams (void
  fall); `RequestSpawn` ignores repeat calls while requested/spawned; single
  player stat messages (Respect etc.) suppressed in SA-MP mode.
- Reconnect (04): reason 2 prints "name already in use. Retrying in 5 seconds"
  and auto reconnects every 5 s up to 15 attempts; rejection reasons mapped.
- Chat (08): replaced AlertDialog with in-window dark rounded bar (orange
  accent) above keyboard: close/prev/next/Send, "/" command suggestions from
  server chat, 128-char counter, hides touch controls, input limited to 128,
  IME no-extract/no-fullscreen + SEND action, Back closes chat instead of ESC
  pause.
- Layout: SA-MP button/status hidden in game; chat overlay moved bottom-left
  above radar, 300 dp wide.
- Standard-client video `VID___1.mp4` reviewed: stock client as passenger in
  Poarthy's red car; nametag over car; passenger door sticks open at ~35 s.
- `samp_test_client` local build passed. Android CI run `51886279445` passed
  (commit `1ef9c1997`). APK copied to
  `/sdcard/GTA-SA-Port-poarthy-26.1.6-samp-123.apk`.
- [x] Test server run `51886704601` started at `lotion-ep.tun.ply.gg:58915`.
- [ ] Device check: all run-time fixes in this round.
