# SA-MP / open.mp client on the Android port — feasibility study

Date: 2026-12-21
Branch: `samp-client` (from `crash-diagnostics` at `dfc082e2f`)
Status: Phase 0 done (see section 8). Client code: `port/linux/platform/samp/`.

## 1. Verdict

**Yes, a native arm64 SA-MP/open.mp client can be built for this port, but it is a new
multiplayer subsystem, not a plugin that can be dropped in.**

What is feasible now:

- The port is a full source build of the PC GTA San Andreas 1.0 decompilation. We can add
  network code, game hooks, HUD/input and launcher screens directly to the arm64 build.
- open.mp is open source (`openmultiplayer/open.mp`, MPL-2.0) and its
  `Shared/NetCode/` headers document the server-side RPC/packet wire format. Its Linux
  server can be run headless for tests.
- `openmultiplayer/RakNet` is the RakNet 2.52 fork used by open.mp. A client build
  (`-DOPENMP_CLIENT_BUILD=ON`) was added in December 2026 and is POSIX-capable. It can be
  the transport layer for an Android arm64 client.
- `bssth/opensamp` is a clean-room, GPL-3.0 SA-MP 0.3.7 client (early alpha). Its
  protocol/bridge code is a usable reference or, after porting off Windows, a source under
  the same GPL family as this repository (GPL-3.0-or-later). Its game hooks target the x86
  Windows executable and are not reusable here.

What is **not** available:

- There is no SA-MP or open.mp client binary for arm64 Android that can run in this port.
  `samp.dll` and `omp-client.dll` are x86 Windows DLLs. The open.mp client source is not
  public; `omp-ipa-base` is only a bare GTA SA iOS app template (Flutter/RockstarMobile).
- `.asi` / `samp.dll` / `omp-client.dll` cannot be loaded: the port is arm64, has no
  Windows compatibility layer, and only loads arm64 ELF plugins.
- Other Android SA-MP clients (`kuzia15/SAMP-Mobile` and similar) hook Rockstar's mobile
  `libGTASA.so` with ShadowHook/GlossHook, carry no OSI license, and per open.mp's blog
  the older SA-MP Android clients used leaked code. They are not reusable.

The real work is in the client game logic: entity sync, interpolation, rendering, UI and
input. The network handshake and protocol are the smaller and better-documented part.

## 2. What this repository already gives us

| Area | Current state | What it means for SA-MP |
| --- | --- | --- |
| Game code | `src/Game` is the full matching PC 1.0 decompilation; Android compiles it from source (`port/android/game/CMakeLists.txt`) with `GTA_PORT`, `PLATFORM_LINUX`, `NONMATCHING`, `GTA_FIXES`. | We can modify game loop, entity creation, rendering and input with real source, not binary hooks. |
| Android shell | `port/android/app/src/main/cpp/main.c` starts `gtasa_main`; Java `GameActivity` (extends `SDLActivity`) overlays `TouchControlsView` and FPS text; `GateActivity` is the launcher. | We can add chat input, scoreboard, dialogs and server-browser screens in Java, plus native in-world/HUD rendering. |
| Networking | `src/Game/Network/NetworkPC.cpp` is excluded in `port/linux/platform-units.cmake` ("Winsock, never used"). No socket code is linked into the game today. | A new POSIX-socket/RakNet subsystem is needed. Do not revive `NetworkPC`; add a separate module. |
| Manifest | `port/android/app/src/main/AndroidManifest.xml` has `MANAGE_EXTERNAL_STORAGE` and `READ_EXTERNAL_STORAGE` only. **No `INTERNET` permission.** | Without `android.permission.INTERNET` Android blocks socket creation. This is a required APK change before any network test. |
| Symbols | The shipped `26.1.6` APK's `libmain.so` was inspected: **21,509 dynamic symbols** are exported, including `CGame`, `CPed`, `CPlayerPed`, `CVehicle` methods. | Arm64 plugins can call game symbols via `dlsym`, and the existing loader (`PortAsiLoaderInitialise`, `port/linux/platform/asi_loader.cpp`) already loads arm64 `.so`/ELF `.asi` files from the game folder and `plugins/`. |
| Renderer | RWMBR GL ES 2 backend only (no Vulkan compiled on Android). | Textdraws, nametags, chat/HUD can use the existing `CFont`/`CSprite2d` and `Render2dStuff` path, or a vendored GL ES 2 UI renderer (e.g. ImGui, MIT). |
| Input | SDL2's Android activity already contains the soft-keyboard/text-input path (`SDLActivity` `ShowTextInputTask` / `SDLInputConnection`). Touch overlay is a Java `View`. | Chat input can use a Java `EditText` (IME) or SDL text input; touch-only buttons like Enter/chat can be added to the existing layout. |
| Loop hooks | `port/linux/platform/osw_linux.cpp` runs `gtasa_main`; `src/Game/Core/Main.cpp` calls `CGame::Process()` and draws `CHud::Draw()`, `CMessages::Display()`, `Render2dStuffAfterFade()`. | Per-frame client tick can go in/around `CGame::Process()`, and 2D drawing in `Render2dStuff*()`. Guard edits with `GTA_PORT` so the matching PC build is untouched. |
| Builds | `.github/workflows/android.yml` builds the signed arm64 APK on GitHub Actions (needs `SIGNING_*` secrets; falls back to the checked-in sideload key only if using Gradle directly). | Use a public fork and adjust signing for CI. No local builds are needed. |
| World systems | `CPools::ms_pPedPool` / `ms_pVehiclePool`, `CPed`, `CPlayerPed`, `CVehicle`, `CPopulation`, `CWorld`, `CPad`, `TheCamera`, `CHud`, `CMessages`, `CCamera`, `C3dMarkers`, `CPickups`, `CRadar` are all present in source. | Remote peds/vehicles/objects and sync can be driven with the game's own pool and streaming APIs. |

### 2.1 Data supplied by the user

- `/storage/emulated/0/GTASA.z2p` is a GTA SA 1.0 data folder (not the `GTA-SA` default name).
  It contains a `SAMP/` folder with SA-MP 0.3.7 data: `SAMP.img` (47 MB), `SAMPCOL.img`
  (3.3 MB), `SAMP.ide`, `SAMP.ipl`, `samaps.txd`, `blanktex.txd`, `custom.img`.
  `data/gta.dat` and `data/default.dat` do **not** reference these files, so the client
  must mount `SAMP/` itself (IDE/IPL/COL/IMG/TXD) if SA-MP objects and GUI sprites are needed.
- `/storage/emulated/0/Download/ADM/GTA-SA-OMP.rar` is a Windows GTA SA 1.0 + modloader +
  `omp-launcher.exe` + CEF package. It has no `samp.dll` / `omp-client.dll`; the launcher
  downloads the Windows x86 `omp-client.dll` from `assets.open.mp` at runtime (the
  launcher's `api.open.mp/launcher` response names the download). It is useful as a
  reference for the Windows setup and server list, not as client code.
- The offline data contains `gta_sa.exe` and x86 DLLs (`dinput8.DLL`, etc.). None of those
  can be loaded by this arm64 port.

## 3. Upstreams reviewed

| Repository | What it is | Reusable for us? |
| --- | --- | --- |
| `openmultiplayer/open.mp` | Open-source SA-MP-compatible server (MPL-2.0). `Shared/NetCode/` has about 92 packet/RPC structures (85 RPC IDs, 7 packet IDs) with read/write bitstream code. Latest release `v1.6.7.3218` has Linux x86 tarballs; server accepts SA-MP 0.3.7 clients. | Protocol reference; test server for CI. Not a client. |
| `openmultiplayer/RakNet` | Modified RakNet 2.52 used by open.mp, with SA-MP datagram handling, encryption and auth helpers. December 2026 commits added a client build (`-DOPENMP_CLIENT_BUILD=ON`) with POSIX `Threads::Threads`. | Best candidate for the transport layer on Android/arm64, after a small port/test. |
| `openmultiplayer/launcher` | Tauri/React Windows launcher. Server list: `GET https://api.open.mp/servers/full`; UDP SA-MP query packets (`i`, `c`, `r`, `p`); injects x86 `samp.dll` / `omp-client.dll` with Win32 APIs. | Reference for server query/API and UX; no client logic; Windows-only injection. |
| `bssth/opensamp` | Clean-room GPL-3.0 SA-MP 0.3.7 client, early alpha, Windows x86 + D3D9 + ImGui. Has handshake, chat, dialogs, RPC handlers and 20 Hz on-foot sync; vehicle driver path partial; passengers/unoccupied/trailers missing. Its `sampraknet_bridge.cpp` is ~3,200 lines with Win32 pieces, but the RPC handlers are a good protocol map. | Protocol layer/RPC logic can be ported under GPL-3.0 (compatible with this repo); GTA x86 hooks and Win32 UI are not reusable. |
| `openmultiplayer/omp-ipa-base` | Bare GTA SA iOS app template (Flutter + RockstarMobile framework), no open.mp client code. | No. |
| `kuzia15/SAMP-Mobile` (branches `GTA-2.10`, `GTA-2.11`) | Android arm64 SA-MP 2.x client source; hooks Rockstar's mobile GTA SA with ShadowHook/GlossHook; has its own netcode, pools, ImGui GUI, vendored RakNet. No OSI license ("educational and research purposes only"). | Not reusable: different binary, no clear license, and provenance concerns (open.mp's 2021 blog says the older SA-MP Android app used stolen source). Useful only as a feature checklist. |
| `SA-MP-Android/App` | README/assets only. | No. |
| `omp-client.dll` (open.mp client) | Closed-source x86 Windows client, downloaded by the launcher; a private decompilation project exists but is not public. | No (no arm64 source). |

## 4. Architecture that fits this port

Put the new client in a port-only module (for example `port/linux/platform/samp/`, compiled
into `libmain.so` by `port/android/game/CMakeLists.txt`) and add only guarded hooks to
`src/Game` where necessary. This keeps the PC matching build unchanged.

1. **Transport and protocol**
   - Build `openmultiplayer/RakNet` (or a GPL-compatible `sampraknet` copy) for arm64
     Android with `OPENMP_CLIENT_BUILD=ON`; replace any remaining Win32 bits with POSIX
     sockets/condition variables.
   - Implement SA-MP 0.3.7-compatible handshake (challenge/response, `RPC_ClientJoin`,
     `RPC_ServerJoin`, `RPC_InitGame`) using `Shared/NetCode` structures as the reference.
   - Keep a small UART/loopback test client for Linux CI so protocol tests run without an
     Android device.

2. **Game state and sync**
   - Create remote entities with the game's pools and classes: `CPed` /
     `CPopulation::AddPed` and vehicle creation paths, tracking them by SA-MP player/vehicle
     ID with interpolation between sync packets.
   - Tick from `CGame::Process()` / the port main loop; send on-foot, aim, vehicle,
     passenger, unoccupied, trailer and bullet sync at the server's rates.
   - Bridge local player state through `FindPlayerPed()` / `CPlayerInfo`, camera through
     `TheCamera`, and map/radar through `CRadar`/`C3dMarkers`/`CPickups`.
   - Handle interior/world/time/weather resets, checkpoints, race checkpoints, pickups,
     attached objects, text labels, 3D labels and textdraws.

3. **UI and input**
   - Java layer (`GateActivity`): server browser using `HttpURLConnection` against
     `https://api.open.mp/servers/full`, connect dialog with nickname/password/IP:port,
     recent/favorite servers.
   - In-game Java overlay (`GameActivity`): chat input (`EditText`/IME), scoreboard (TAB),
     SA-MP dialogs, class selection list, connection/loading screens, chat history.
   - Native 2D rendering in `Render2dStuff*()` (or vendored ImGui on GL ES 2) for
     textdraws, 3D labels, nametags and HUD elements. The GL ES 2 renderer is already the
     only Android renderer, so use its draw path rather than adding a new graphics API.
   - Add `INTERNET` (and optionally `ACCESS_NETWORK_STATE`) to `AndroidManifest.xml`.

4. **Server assets and advanced features**
   - Mount the user's `SAMP/` folder: add `SAMP.ide`, `SAMP.ipl`, `SAMP.img`,
     `SAMPCOL.img`, `samaps.txd`, `blanktex.txd` to the game's data/streaming lists, or use
     a dedicated loader. Do not commit any game/SAMP assets.
   - Later phases: audio streams (`RPC_PlayAudioStream` with minimp3/libvorbis over HTTP(S)),
     custom models/DLC caching, gangzones/menus, textdraw click RPCs, server browser
     paging/extra info, reconnect/timeout behavior.

## 5. Feature scope and rough phasing

"Supports SA-MP features" should be split into testable phases:

- **Phase 0 — Project plumbing and protocol proof (CI only)**
  - Fork/public repo, adjustable CI signing, add `INTERNET`.
  - Build RakNet client for arm64 and Linux.
  - Run open.mp server in a GitHub Actions job; a small Linux test client completes
    connect → join → init → chat → disconnect against localhost.
  - Exit criterion: logs prove SA-MP 0.3.7 handshake and `InitGame` against a real open.mp
    server.
- **Phase 1 — Minimal playable client**
  - Android UI: connect screen, chat, dialogs, scoreboard, spawn/class selection.
  - Local spawn, on-foot sync, remote on-foot players with interpolation, server
    time/weather/world changes, death/respawn, `/commands`.
  - Exit criterion: two clients (user + test runner/bot) see each other on a test server.
- **Phase 2 — Vehicles and combat**
  - Vehicle sync (driver, passenger, unoccupied, trailers), entering/exiting, vehicle
    damage/respawn/destroy.
  - Aim/fire/bullet sync, health/armour/weapons, checkpoints, pickups, animations/skins.
  - Exit criterion: driving and basic combat stay stable on-device.
- **Phase 3 — Full SA-MP surface**
  - Objects, actors, textdraws, 3D labels, gangzones, menus, object edit/attach, map
    icons, server commands, server info/rules, server browser polish.
  - Audio streams and custom models/cache as a separate, larger track.
  - Performance pass for mid-range phones (Adreno 610 is the known target from the
    Vulkan research).

This is a multi-week, multi-phase project even with strong AI assistance. The protocol is
well documented, but gameplay integration and device testing dominate the effort.

## 6. Constraints, risks and decisions

- **No local heavy builds.** All APK/protocol builds and server runs go to GitHub Actions
  on a public repository/fork. Local work stays to edits, git, API queries and light
  inspection (for example, unzipping the existing APK took seconds and is not a build).
- **Test server on GitHub Actions.** GitHub-hosted runners have no inbound public ports
  and are ephemeral. Two usable modes:
  1. **Self-test inside one job:** start open.mp on `127.0.0.1`, run the Linux protocol
     client in the same job, collect logs/artifacts. This proves compatibility without
     exposing anything.
  2. **Server the user can join via Tailscale:** run open.mp in a workflow and join the
     runner to a tailnet with `tailscale/github-action` (or a similar step). This needs a
     **Tailscale auth key** stored as a repository secret (`TS_AUTHKEY`) and a server
     exposed on the tailnet IP; the job stops when the workflow ends. A public tunnel
     (Cloudflare/playit/ngrok) would also need credentials.
- **CI signing on the public repo.** `.github/workflows/android.yml` currently fails
  without `SIGNING_KEYSTORE_BASE64`; on the public fork either store the existing
  signing secrets or change the workflow/use `assembleDebug`/sideload key so APKs install
  over existing builds. This needs care because Android only accepts updates signed with
  the same key as the installed app.
- **Protocol/version compatibility.** Target SA-MP 0.3.7 clients first (open.mp accepts
  them). open.mp-specific extensions (0.3.DL custom models, open.mp auth checks) are
  server-dependent and should come after the 0.3.7 baseline works.
- **Licensing.** Use clean-room sources: open.mp headers (MPL-2.0) for protocol
  structures and openmultiplayer/RakNet or GPL-compatible sampraknet. Avoid unlicensed
  mobile client code and closed binaries. This repository is GPL-3.0-or-later, so
  GPL-2.0-or-later RakNet code is compatible when its notices and the GPL election are kept.
- **Game data.** The user supplies GTA SA 1.0 data and SA-MP assets. The APK must ship
  none of them.
- **Performance and stability.** Many players, vehicles, textdraws and custom models are
  heavy on phone GPUs/CPUs; streaming and culling are needed. The port has a crash
  reporter and `port.log`; keep them working.
- **Input and UI.** Phone keyboards, touch controls and SA-MP's dense UI must be designed
  for touch; desktop-style SA-MP dialogs and chat are hard to use unmodified.

## 7. Recommended next step

Proceed in this order:

1. Create/confirm the public GitHub repository (fork of this repository) and push
   `samp-client`; adjust the Android workflow so a debug/sideload APK can be built without
   the release signing secrets.
2. Add a small `samp` protocol prototype (RakNet client build + handshake/join/init) and a
   CI job that starts the open.mp Linux server on localhost and verifies the exchange.
3. Add the Android `INTERNET` permission, a minimal connect/chat/dialog UI, and run a
   first device APK for the user to join a test server.
4. Expand game integration in the phase order above, testing on the device after each
   phase.

Open questions for the user before implementation:

- Whether `samp-client` should stay on this fork under the existing package/version
  scheme or become a separate app/release.
- Priority order for Phase 2/3 features after minimal playable sync.

## 8. Phase 0 result (2026-12-22)

Branch `samp-client`, fork `aztherih/gtasa_android_poarthy` (default branch set to
`samp-client` so manual workflows can be dispatched).

What is in place:

- `port/linux/platform/samp/`: `samp_protocol.h` (SA-MP 0.3.7 RPC ids and version),
  `samp_client.{h,cpp}` (RakNet client build, open.mp auth key, connection handshake,
  `RPC_PlayerConnect`, `RPC_PlayerJoin`, `RPC_PlayerInit` parse, `RPC_SendClientMessage`,
  chat send/receive), `samp_test_client.cpp` (Linux CLI test), `CMakeLists.txt`,
  `fetch-raknet.sh` (pins openmultiplayer/RakNet `b4d5d68`), and `test-server/config.json`
  (open.mp v1.6.7.3218, `announce: false`, 0.3.7 clients allowed, gungame gamemode).
- `port/android/app/src/main/AndroidManifest.xml`: adds `INTERNET` and
  `ACCESS_NETWORK_STATE`.
- `.github/workflows/android.yml`: builds on `samp-client` too; if `SIGNING_KEYSTORE_BASE64`
  is absent it signs with the repository sideload key instead of failing.
- `.github/workflows/samp-ci.yml`: downloads open.mp v1.6.7.3218, builds the Linux test
  client, starts open.mp on localhost, runs the client; second job builds RakNet for
  Android arm64-v8a with NDK 26.1.
- `.github/workflows/samp-server.yml`: manual workflow (input `duration_minutes`, 1-120).
  Joins the tailnet with the `TS_AUTHKEY` secret, starts open.mp, probes it over the
  tailnet IP with the test client, prints the address in the job summary, then keeps the
  server up for the requested time.

Verified on GitHub Actions (run 50936328951 and run 50936784505):

- Localhost against open.mp v1.6.7.3218: connect, auth key, `PlayerConnect`, `PlayerInit`
  (server name, time 12, weather 10), five `SendClientMessage` welcome lines, chat echo
  via RPC 101, disconnect. Server log shows join, chat and part lines.
- RakNet client library builds for arm64-v8a.
- Tailscale test server: probe connected over the tailnet interface (100.x IP), joined,
  chatted and left; run finished with success after the hold time.
- Android APK workflow succeeded on the fork using the sideload key fallback.

The SAMP module is not linked into `libmain.so` yet. Phase 1 next: show connect/chat UI
from the game, link `samp_client.cpp` and `libraknet.a` into the Android build, and drive
local player sync from the port.

## 9. Phase 1a result: Android connect/chat panel (2026-12-22)

- `port/linux/platform/samp/samp_bridge.{h,cpp}`: C bridge around `SampClient` with one
  mutex (UI thread and frame loop share the client), a pending chat queue (128 lines),
  `PortSampConnect/Disconnect/SendChat/Process/GetStatus/PopChat`.
- `port/android/app/src/main/cpp/main.c`: JNI `nativeSamp*` methods on `GameActivity`.
- `port/linux/platform/osw_linux.cpp`: `MessageLoop` pumps `PortSampProcess()` when
  `GTASA_PORT_SAMP` is defined (Android build only).
- `port/android/app/src/main/cpp/CMakeLists.txt`: builds openmultiplayer RakNet from
  `deps/raknet` (`OPENMP_CLIENT_BUILD=ON`) and a `gtasa_samp` static library, linked into
  `libmain.so`. `.github/workflows/android.yml` caches and fetches `deps/raknet`.
- `GameActivity.java`: a small `SA-MP` button at top centre opens a dialog with server IP,
  port, nickname, Connect/Disconnect, a status line, chat history and a message field
  with Send. Settings are saved in the launcher preferences.

Verified on GitHub Actions (run 50938865939): APK build succeeded, and `libmain.so` from
`gtasa-android-unstripped` exports `Java_mu_alma_gtasa_port_GameActivity_nativeSamp*`,
`PortSampConnect/Disconnect/SendChat/Process/GetStatus/PopChat`. Not yet checked on a
phone: the panel itself, a real device connecting to the Tailscale test server, and
anything after chat (class selection, spawn, player sync).

## 10. Logging, test gamemode, update fixes (2026-12-22)

- Client logging: `SampClient::Log` reports connect/state changes, every connection
  packet, `PlayerConnect`/`PlayerJoin`/`PlayerInit` fields, chat in/out, RPC send
  results, timeouts and a 5-second stats line with ping and packet-id counts. The bridge
  (`samp_bridge.cpp`) adds timestamps and writes each line to stderr (-> `port.log` and
  logcat), `<user folder>/samp.log`, and a 400-line ring buffer. The in-game SA-MP dialog
  has a `Log` button that shows those lines live (`nativeSampPopLog`).
- Test gamemode `test-server/gamemode/samp_test.pwn`: 4 modes chosen by class or
  `/mode 0-3` (0 Vehicle Playground, 1 NPC Showcase, 2 Deathmatch, 3 Free Roam), 25
  static vehicles, 10 animated actors at Unity Station, 5 NPC-driven trains using the
  package recordings. Every callback and command is logged with the `[SAMPTEST]` prefix.
  `test-server/build-gamemode.sh` compiles it with the package's `qawno/pawncc`.
  Server config turns on `log_deaths` and `log_queries` too; `max_bots` is 8.
- `samp-server.yml`: duration up to 360 minutes, compiles and starts `samp_test`,
  uploads `samp-server-address` (address file) right after the probe so the address can
  be read while the run is still going (GitHub issues are disabled on the fork).
- APK updates: `versionCode = 26010505 + BUILD_NUMBER` (the Actions run number) so every
  build is newer than the last. Signing is still the fork's sideload key
  (`CN=GTA SA Port`, SHA-256
  `04b620fb5b86cc6dee722bacb01437ceb4e8317eaf8e3283503d4065fe97e81d`) because the fork
  has no `SIGNING_*` secrets; the upstream release 26.1.2 is signed with
  `CN=GTA SA Port Touch, O=Morethy` (SHA-256
  `ceef78e52d8532c6be6d0d782af3780978faef6f9119f0aedffea49c45c41587`), so a sideload
  build cannot update an upstream install in place. Setting the four `SIGNING_*` secrets
  on the fork fixes that. `workflow_dispatch` also accepts `app_id_suffix` (e.g. `samp`)
  to build `mu.alma.gtasa.port.samp`, which installs next to the existing app.

Verified on GitHub Actions: run 50948620709 (APK build success with the bumped
versionCode; APK file `GTA-SA-Port-poarthy-26.1.6-samp-7.apk`), run 50948620578
(gamemode compiles; open.mp starts `samp_test` with 25 vehicles, 10 actors and 5 NPC
trains; the protocol probe joins, chats and gets the echo). Tailscale test server run
50949128936 published address `100.111.42.16:7777` for 300 minutes. The APK was not run
on a phone; the log dialog and a device join are still unverified.

## 11. SA-MP-first app: clean data folder, boot, class select, spawn (2026-12-22)

- App start: `SampLauncherActivity` replaces `GateActivity` (offline tabs, saves,
  music, community, layout editor and the old `ui/*` widgets are removed). It asks
  for storage access, copies `data`, `models`, `audio`, `text`, `anim` and `SAMP`
  from a source folder into the separate clean folder
  `/storage/emulated/0/GTASA-SAMP` (deletes the old folder first; leaves out
  movies, saves, user files, modloader and PC program files), writes
  `launcher.conf` (`datadir=...`) and starts `GameActivity` with the server address.
- Native boot (`GTASA_PORT_SAMP`): `GTASA_SAMP_ONLY=1` and
  `GTASA_SAMP_DATA=<dir>/SAMP` are set in `main.c`. `osw_linux.cpp` skips the
  splash, logo and intro movies and the frontend; `CGame::Initialise` runs with
  `CTheScripts`/missions skipped. `PortSampPrepareWorldAssets` adds `SAMP\CUSTOM.IMG`
  and `SAMP\SAMP.IMG` before the streaming directory is read,
  `PortSampLoadWorldObjectTypes` loads `SAMP\SAMP.IDE`/`CUSTOM.IDE`, and
  `PortSampLoadWorldScene` loads `SAMP\SAMP.IPL` (if present) and extracts
  `AllSAMPCOLs.col` from `SAMP\SAMPCOL.IMG` into `LoadCollisionFileFirstTime`.
  Ambient population, car generators and script processing are off.
- Protocol client (`samp_client.*`): stores the class count from `RPC_PlayerInit`,
  sends class requests (`RPC 128`, uint16), spawn requests (`RPC 129`) and spawn
  confirmation (`RPC 52`), sends `/commands` through `RPC_PlayerCommand` (50) and
  normal text through `RPC_PlayerChat` (101), and sends on-foot sync (packet 207,
  raw SA-MP 0.3.7 layout). It parses spawn info (68), class response (128), spawn
  response (129), position/facing/health/armour/skin/interior, camera pos/lookat/
  behind, world time/weather, game text, put/remove from vehicle, spectating,
  force class selection, stream in/out for players (32/163), vehicles (164/165)
  and actors (171-178), plus server foot-sync packets. `samp_bridge` exposes
  phases, class/spawn calls and a `SampGameUpdate` snapshot with change counters.
- Game loop (`PortSampTick` in `osw_linux.cpp`): creates the local ped from the
  spawn/class info (skin, position, heading), applies teleport/health/armour/skin/
  interior changes, fixed or behind camera, clock and weather, and sends on-foot
  sync every 50 ms. Remote players, vehicles and actors from the stream-in RPCs
  are created in the world (vehicles through `CCarCtrl::CreateCarForScript`,
  players/actors as `CCivilianPed`) and updated every 150 ms from server sync;
  stream-out removes them again.
- Java: `GameActivity` connects automatically to the server passed by the launcher,
  shows a status badge, a chat overlay, a Chat button/dialog, the SA-MP settings/log
  dialog and a class bar (`Class 1..N` plus `Spawn`) while the server waits for a
  class.

Not yet verified on a phone or by a CI run at the time of writing: the new
launcher UI, clean folder copy on device, SA-MP asset loading on device, class
select and spawn against the test server.
