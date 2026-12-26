// win/osw.cpp for Linux: the game's platform layer (skeleton/platform.h's ps* functions, osw.h's and win.h's), its
// entry point and its main loop, on the port's window layer (platform.h: SDL2, or headless).
//
// It follows osw.cpp's logic where that is the game's: WinMain's state machine (start-up splashes, the two movies,
// the front end, the game), psSelectDevice's choice of a video mode, MainWndProc's handling of focus, keys and the
// mouse, gtaTranslateShiftKey, InitUserDirectories' folders and CGamma. What is Windows' only has no counterpart: the
// single-instance event, sticky keys, the multi-monitor dialog, the CPU, OS, DirectX and memory checks, the code
// checksum and the DVD drive search. The movies are osw.cpp's own code (CreateVideoPlayer and the rest, the movie
// states, their pause on focus) on movie/dshow_ffmpeg.cpp's DirectShow (FFmpeg). DirectInput's mouse and pads are
// osw.cpp's own code, on platform/dinput_port.cpp's DirectInput (the window layer's mouse and pads).
#include "platform.h"
#include "asi_loader.h"

#include <windows.h>
#include <d3d9.h>
#include <prerelease/dinput.h>
#include <prerelease/dshow.h>

#include <rwcore.h>
#include <rwplcore.h>

#if defined(__ANDROID__)
#include <SDL_system.h>
#endif

#include <execinfo.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#if defined(__ANDROID__)
#include <dlfcn.h>
#include <ucontext.h>
#endif

#ifdef GTASA_PORT_SAMP
extern "C" void PortSampProcess(void);
#endif

#include "Animation/CutsceneMgr.h"
#include "Core/Camera.h"
#include "Core/ModelIds.h"
#include "ModelInfo/ModelInfo.h"
#include "ModelInfo/VehicleModelInfo.h"
#include "Vehicles/Vehicle.h"
#include "win/GameState.h"
#include "win/osw.h"
#include "win/win.h"
#include "skeleton/skeleton.h"
#include "skeleton/platform.h"
#include "Core/controllerconfig.h"
#include "Core/Pad.h"
#include "Core/Main.h"
#include "Core/player.h"
#include "FrontEnd/Frontend.h"
#include "FrontEnd/hud.h"
#include "FrontEnd/Radar.h"
#include "Control/script.h"
#include "Core/dma.h"
#include "FrontEnd/loadingscreen.h"
#include "RwStuff/MemoryMgr.h"
#include "RwStuff/setup.h"
#include "SaveLoad/pcsave.h"
#include "Text/text.h"
#include "Core/FileMgr.h"
#include "Core/Game.h"
#include "Core/Timer.h"
#include "Control/cheat.h"
#include "Control/conversations.h"
#include "Control/replay.h"
#include "Audio/AudioEngine.h"
#include "Audio/PC/GameAudioEvents.h"
#include "Renderer/PostEffects.h"

#ifdef GTASA_PORT_SAMP
#include <strings.h>
#include "samp/samp_bridge.h"
#include "samp/samp_protocol.h"
#include "Core/Clock.h"
#include "Core/Wanted.h"
#include "Core/FileLoader.h"
#include "Core/World.h"
#include "Renderer/Streaming.h"
#include "Renderer/weather.h"
#include "Peds/Ped.h"
#include "Peds/CivilianPed.h"
#include "Peds/PedType.h"
#include "Peds/PlayerPed.h"
#include "Peds/PedIntelligence.h"
#include "Task/TaskBasic.h"
#include "Task/TaskGoTo.h"
#include "Task/TaskAttack.h"
#include "Task/TaskJumpFall.h"
#include "Task/TaskSecondary.h"
#include "Task/TaskPlayer.h"
#include "Control/carctrl.h"
#include "Clothes/clothes.h"
#include "Objects/Object.h"
#include "Control/pickups.h"
#include "Renderer/Sprite.h"
#include "Renderer/specialfx.h"
#include "Event/Events.h"
#include "Event/EventGroup.h"
#include "Weapons/Weapon.h"
#include "Weapons/WeaponInfo.h"
#include "Animation/AnimManager.h"
#include "Task/TaskAnims.h"
#include "Task/TaskCar.h"
#include "Task/TaskCarUtils.h"
#include "Vehicles/Automobile.h"
#include "Vehicles/Bike.h"

// ---- SA-MP-only mode ----
// The app boots straight into SA-MP: no start-up movies, no frontend menu and no
// missions. The server drives the local player, camera, clock and weather.
static bool SampFileExists(const char *name)
{
    FILE *file = fopen(name, "rb");
    if (file == NULL)
        return false;
    fclose(file);
    return true;
}

static void SampLog(const char *message)
{
    fprintf(stderr, "samp: %s\n", message);
    fflush(stderr);
    PortTraceEvent("samp", message);
}

// Also copy the remote vehicle sync trace into the SA-MP log ring so the
// in-app Log and Sync debug dialogs can show the game-side state.
static void SampSyncLog(const char *message)
{
    SampLog(message);
    PortSampAppendLog(message);
}

// Per-packet remote vehicle trace for comparing the server sync data with the
// pose the game actually applies. Written to <user>/veh_trace.log with a wall
// clock time, so it can be compared with the server log and the video.
static void SampVehTrace(const char *line)
{
    const char *userDir = getenv("GTASA_USER_DIR");
    if (!userDir || !*userDir)
        return;
    char path[1200];
    snprintf(path, sizeof(path), "%s/veh_trace.log", userDir);
    static FILE *file = NULL;
    static int fileSize = 0;
    if (file == NULL)
    {
        file = fopen(path, "a");
        if (file != NULL)
        {
            fseek(file, 0, SEEK_END);
            fileSize = (int)ftell(file);
        }
    }
    if (file == NULL)
        return;
    if (fileSize > 4 * 1024 * 1024)
    {
        fclose(file);
        char old[1260];
        snprintf(old, sizeof(old), "%s/veh_trace.prev.log", userDir);
        remove(old);
        rename(path, old);
        file = fopen(path, "a");
        fileSize = 0;
        if (file == NULL)
            return;
    }
    struct timespec wall;
    clock_gettime(CLOCK_REALTIME, &wall);
    unsigned long long wallMs = (unsigned long long)wall.tv_sec * 1000ULL + (unsigned long long)(wall.tv_nsec / 1000000L);
    int written = fprintf(file, "%llu %s\n", wallMs, line);
    fflush(file);
    if (written > 0)
        fileSize += written;
}

// Last SA-MP state seen by the frame loop, kept for the crash report. The crash
// handler reads these without locks (the SA-MP bridge lock must not be taken
// from a signal handler).
static volatile int sampCrashConnected = 0;
static volatile int sampCrashSpawned = 0;
static volatile int sampCrashHasSpawnInfo = 0;
static volatile int sampCrashSpectating = 0;
static volatile int sampCrashSkin = 0;
static volatile int sampCrashPhase = 0;
static volatile int sampCrashPlayerId = -1;
static volatile float sampCrashPos[3] = {0.0f, 0.0f, 0.0f};
static volatile float sampCrashHealth = 0.0f;
static bool sampPedActive = false;
static bool sampSpawnHoldActive = false;
static CVector sampSpawnHoldPos;
static unsigned long long sampSpawnHoldUntilMs = 0;

extern "C" int PortSampOnlyMode(void)
{
    return getenv("GTASA_SAMP_ONLY") != NULL ? 1 : 0;
}

// Add the SA-MP IMG archives to the streaming list before the directory is read.
extern "C" void PortSampPrepareWorldAssets(void)
{
    if (!PortSampOnlyMode())
        return;
    if (SampFileExists("SAMP\\CUSTOM.IMG"))
    {
        CStreaming::AddImageToList("SAMP\\CUSTOM.IMG", true);
        SampLog("added image SAMP\\CUSTOM.IMG");
    }
    if (SampFileExists("SAMP\\SAMP.IMG"))
    {
        CStreaming::AddImageToList("SAMP\\SAMP.IMG", true);
        SampLog("added image SAMP\\SAMP.IMG");
    }
}

// Load the SA-MP object definitions before the first IPL starts streaming.
extern "C" void PortSampLoadWorldObjectTypes(void)
{
    if (!PortSampOnlyMode())
        return;
    if (SampFileExists("SAMP\\CUSTOM.IDE"))
    {
        CFileLoader::LoadObjectTypes("SAMP\\CUSTOM.IDE");
        SampLog("loaded SAMP\\CUSTOM.IDE");
    }
    if (SampFileExists("SAMP\\SAMP.IDE"))
    {
        CFileLoader::LoadObjectTypes("SAMP\\SAMP.IDE");
        SampLog("loaded SAMP\\SAMP.IDE");
    }
}

// Load the SA-MP object placements and the aggregate SA-MP collision file.
// SAMPCOL.IMG is a VER2 IMG that holds one aggregate file, AllSAMPCOLs.col.
// It must run before SAMP.IPL: the IPL objects get added to the world at once and
// need their collision model (the bounding box comes from it).
static void SampLoadCustomCollision(void)
{
    FILE *file = fopen("SAMP\\SAMPCOL.IMG", "rb");
    if (file == NULL)
    {
        SampLog("no SAMP\\SAMPCOL.IMG (custom collision skipped)");
        return;
    }
    char tag[4];
    int32 entries = 0;
    if (fread(tag, 1, 4, file) != 4 || fread(&entries, 1, 4, file) != 4 || entries <= 0 || entries > 4096)
    {
        fclose(file);
        SampLog("SAMP\\SAMPCOL.IMG has a bad header");
        return;
    }
    struct SampImgEntry
    {
        uint32 posn;
        uint16 size;
        uint16 realSize;
        char name[24];
    };
    bool found = false;
    SampImgEntry colEntry;
    memset(&colEntry, 0, sizeof(colEntry));
    for (int32 i = 0; i < entries; ++i)
    {
        SampImgEntry entry;
        if (fread(&entry, sizeof(entry), 1, file) != 1)
            break;
        entry.name[23] = 0;
        if (strncasecmp(entry.name, "allsampcols.col", 15) == 0)
        {
            colEntry = entry;
            found = true;
            break;
        }
    }
    if (!found)
    {
        fclose(file);
        SampLog("SAMP\\SAMPCOL.IMG has no AllSAMPCOLs.col");
        return;
    }
    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    long offset = (long)colEntry.posn * 2048L;
    uint32 sectors = colEntry.realSize != 0 ? colEntry.realSize : colEntry.size;
    long length = (long)sectors * 2048L;
    if (offset < 0 || offset >= fileSize)
    {
        fclose(file);
        SampLog("SAMP\\SAMPCOL.IMG has a bad collision offset");
        return;
    }
    if (length <= 0 || offset + length > fileSize)
        length = fileSize - offset;
    uint8 *buffer = (uint8 *)malloc((size_t)length);
    if (buffer == NULL)
    {
        fclose(file);
        return;
    }
    fseek(file, offset, SEEK_SET);
    size_t got = fread(buffer, 1, (size_t)length, file);
    fclose(file);
    if (got > 0)
    {
        CFileLoader::LoadCollisionFileFirstTime(buffer, (uint32)got, LEVEL_GENERIC);
        char line[128];
        snprintf(line, sizeof(line), "loaded SAMP\\SAMPCOL.IMG collision (%u bytes)", (unsigned)got);
        SampLog(line);
    }
    free(buffer);
}

extern "C" void PortSampLoadWorldScene(void)
{
    if (!PortSampOnlyMode())
        return;
    SampLoadCustomCollision();

    if (SampFileExists("SAMP\\SAMP.IPL"))
    {
        CFileLoader::LoadScene("SAMP\\SAMP.IPL");
        SampLog("loaded SAMP\\SAMP.IPL");
    }
}

// A model id is safe for CStreaming::RequestModel only when its model info exists.
// RequestModel reads CModelInfo::GetModelInfo(index) without a null check, so an id
// that is missing from peds.ide or vehicles.ide would crash the game.
static bool SampHasModelInfo(int model)
{
    if (model < 0 || model >= NUM_MODEL_INFOS)
        return false;
    return CModelInfo::GetModelInfo(model) != NULL;
}

// Swap the local player's skin (model 0 is the special CJ player model).
static void SampApplySkin(CPlayerPed *ped, int skin)
{
    if (ped == NULL)
        return;
    if (skin < 0)
        skin = 0;
    int32 model = (int32)skin;
    char line[192];
    if (model == 0)
    {
        CStreaming::RequestSpecialModel(0, "player",
                                        STRFLAG_DONTDELETE | STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
        CStreaming::LoadAllRequestedModels(true);
        if (!CStreaming::HasModelLoaded(0))
        {
            SampLog("skin model 0 (CJ) did not load");
            return;
        }
        // Model 0 is the CJ player skeleton. Its visible skinned model is built
        // from player.img clothes by CClothes. The single-player script runs
        // COMMAND_BUILD_PLAYER_MODEL after creating the ped; do the same here.
        // The new ped has no clothes set, so give CJ his starting outfit first.
        if (ped->GetPlayerData() != NULL && ped->GetPlayerData()->m_pClothes != NULL)
        {
            CPedClothesDesc *clothes = ped->GetPlayerData()->m_pClothes;
            if (clothes->GetModel(CLOTHES_SHIRT) == 0 && clothes->GetModel(CLOTHES_TROUSERS) == 0 &&
                clothes->GetModel(CLOTHES_SHOES) == 0)
            {
                clothes->SetTextureAndModel("vest", "vest", CLOTHES_TEX_SHIRT);
                clothes->SetTextureAndModel("player_face", "head", CLOTHES_TEX_HEAD);
                clothes->SetTextureAndModel("jeansdenim", "jeans", CLOTHES_TEX_TROUSERS);
                clothes->SetTextureAndModel("sneakerbincblk", "sneaker", CLOTHES_TEX_SHOES);
            }
        }
        CClothes::RebuildPlayer(ped, false);
        snprintf(line, sizeof(line), "skin 0: rebuilt CJ clothes model (model=%d rw=%p)", (int)ped->m_nModelIndex,
                 (void *)ped->GetRwObject());
        SampLog(line);
        return;
    }
    if (!SampHasModelInfo(model))
    {
        snprintf(line, sizeof(line), "skin model %d has no model info (peds.ide); keeping current skin", (int)model);
        SampLog(line);
        return;
    }
    CStreaming::RequestModel(model, STRFLAG_DONTDELETE | STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
    CStreaming::LoadAllRequestedModels(true);
    if (!CStreaming::HasModelLoaded(model))
    {
        snprintf(line, sizeof(line), "skin model %d did not load", (int)model);
        SampLog(line);
        return;
    }
    int32 animGroup = ped->m_motionAnimGroup;
    ped->DeleteRwObject();
    ped->m_nModelIndex = -1;
    ped->SetModelIndex(model);
    ped->m_motionAnimGroup = (AssocGroupId)animGroup;
    snprintf(line, sizeof(line), "skin %d applied (model=%d rw=%p)", (int)model, (int)ped->m_nModelIndex,
             (void *)ped->GetRwObject());
    SampLog(line);
}

static CPlayerPed *SampCreateLocalPed(int skin)
{
    CPlayerPed *ped = CWorld::Players[0].pPed;
    if (ped != NULL)
        return ped;
    if (!CStreaming::HasModelLoaded(0))
    {
        CStreaming::RequestSpecialModel(0, "player",
                                        STRFLAG_DONTDELETE | STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
        CStreaming::LoadAllRequestedModels(true);
    }
    CPlayerPed::SetupPlayerPed(0);
    ped = CWorld::Players[0].pPed;
    if (ped == NULL)
        return NULL;
    sampPedActive = true;  // SetupPlayerPed adds the ped to the world
    ped->m_nPedFlags.bAllowMedicsToReviveMe = false;
    ped->SetCharCreatedBy(MISSION_CHAR);
    ped->GetPedIntelligence()->AddTaskDefault(new CTaskSimplePlayerOnFoot(), false);
    SampLog("created local player ped");
    SampApplySkin(ped, skin);
    return ped;
}

// Called from CGame::Initialise in SA-MP-only mode, where the single-player
// script would create the player. The camera, the wanted level and streaming
// all expect a local player ped from the first frame.
extern "C" void PortSampCreateLocalPlayerPed(void)
{
    if (!PortSampOnlyMode())
        return;
    SampCreateLocalPed(0);
}

static unsigned long long SampMillis()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000ULL + (unsigned long long)(ts.tv_nsec / 1000000L);
}

// ---- Remote players, vehicles and actors ----
static CVehicle *sampVehicles[SAMP_MAX_VEHICLES];
static int sampLocalPlayerId = -1;
static CPed *sampPlayers[SAMP_MAX_PLAYERS];
static CPed *sampActors[SAMP_MAX_ACTORS];
static float sampVehicleAngle[SAMP_MAX_VEHICLES];
static float sampVehicleSteerAngle[SAMP_MAX_VEHICLES];
static float sampPlayerPos[SAMP_MAX_PLAYERS][3];
static float sampPlayerAngle[SAMP_MAX_PLAYERS];
static float sampActorPos[SAMP_MAX_ACTORS][3];
static float sampActorAngle[SAMP_MAX_ACTORS];
static int sampPlayerMoveState[SAMP_MAX_PLAYERS];
static float sampPlayerGroundZ[SAMP_MAX_PLAYERS];
static unsigned int sampPlayerLastSerial[SAMP_MAX_PLAYERS];
static unsigned long long sampPlayerLastSyncMs[SAMP_MAX_PLAYERS];
static unsigned long long sampPlayerLastMotionMs[SAMP_MAX_PLAYERS];
static float sampPlayerLastMotionPos[SAMP_MAX_PLAYERS][3];
static float sampPlayerMotionSpeed[SAMP_MAX_PLAYERS];
static float sampPlayerMoveDir[SAMP_MAX_PLAYERS][2];
static float sampPlayerLastValidSpeed[SAMP_MAX_PLAYERS];
static float sampPlayerLastValidDir[SAMP_MAX_PLAYERS][2];
static unsigned long long sampPlayerLastValidMs[SAMP_MAX_PLAYERS];
static int sampPlayerZeroMotionCount[SAMP_MAX_PLAYERS];
static bool sampPlayerTeleportPending[SAMP_MAX_PLAYERS];
static float sampPlayerAnimSpeed[SAMP_MAX_PLAYERS];
static float sampPlayerPrevPedPos[SAMP_MAX_PLAYERS][3];
static bool sampPlayerHasRender[SAMP_MAX_PLAYERS];
static int sampPlayerModel[SAMP_MAX_PLAYERS];
static int sampPlayerWeapon[SAMP_MAX_PLAYERS];
static int sampPlayerDeathPhase[SAMP_MAX_PLAYERS];  // 0 alive, 1 falling, 2 corpse
static unsigned long long sampPlayerDeathMs[SAMP_MAX_PLAYERS];
static unsigned short sampPlayerPrevKeys[SAMP_MAX_PLAYERS];
static unsigned long long sampPlayerLastMeleeMs[SAMP_MAX_PLAYERS];
static unsigned long long sampPlayerLastDebugMs[SAMP_MAX_PLAYERS];
static unsigned long long sampPlayerShootUntilMs[SAMP_MAX_PLAYERS];
static unsigned long long sampPlayerLastJumpMs[SAMP_MAX_PLAYERS];
static bool sampPlayerShootPending[SAMP_MAX_PLAYERS];
static float sampPlayerShotTarget[SAMP_MAX_PLAYERS][3];
static bool sampInManualBulletDamage = false;
static int sampLocalVehicleNotifyId = -1;
static int sampLocalVehicleNotifySeat = -1;
static unsigned int sampVehicleLastSerial[SAMP_MAX_VEHICLES];
static unsigned int sampVehicleSyncSerial[SAMP_MAX_VEHICLES];
static float sampVehicleTargetPos[SAMP_MAX_VEHICLES][3];
static float sampVehicleTargetVel[SAMP_MAX_VEHICLES][3];
static float sampVehicleZOffset[SAMP_MAX_VEHICLES];
static unsigned long long sampVehicleLastSyncMs[SAMP_MAX_VEHICLES];
static unsigned long long sampVehicleLastDebugMs[SAMP_MAX_VEHICLES];
static float sampVehicleDebugRate[SAMP_MAX_VEHICLES];
static unsigned int sampVehicleDebugCount[SAMP_MAX_VEHICLES];
static unsigned long long sampVehicleDebugWindowMs[SAMP_MAX_VEHICLES];
static unsigned long long sampVehicleTraceNextMs[SAMP_MAX_VEHICLES];
static unsigned int sampLocalHealthSerial = 0;
static unsigned int sampLocalArmourSerial = 0;
static unsigned int sampLocalWeaponSerial = 0;
static unsigned int sampLocalAnimSerial = 0;
static unsigned int sampLocalVelocitySerial = 0;
static unsigned int sampLocalControllableSerial = 0;
static int sampLastWeaponSlot[SAMP_MAX_WEAPON_SLOTS];
static unsigned int sampCheckpointSerial = 0;
static int sampCheckpointActive = 0;
static unsigned int sampMapIconEpoch = 0;
static int sampMapIconBlip[SAMP_MAX_MAP_ICONS];
static unsigned int sampObjectEpoch = 0;
static CObject *sampObjects[SAMP_MAX_OBJECTS];
static unsigned int sampObjectLastSerial[SAMP_MAX_OBJECTS];
static float sampObjectPos[SAMP_MAX_OBJECTS][3];
static float sampObjectRot[SAMP_MAX_OBJECTS][3];
static int sampObjectModel[SAMP_MAX_OBJECTS];
static unsigned int sampPickupEpoch = 0;
static int sampPickupLocal[SAMP_MAX_PICKUPS];
static int sampPickupServerId[SAMP_MAX_PICKUPS];
static bool sampPickupNotified[SAMP_MAX_PICKUPS];

static int SampFindPlayerIdForPed(CPed *ped)
{
    if (ped == NULL)
        return -1;
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        if (sampPlayers[i] == ped)
            return i;
    }
    return -1;
}

static int SampFindActorIdForPed(CPed *ped)
{
    if (ped == NULL)
        return -1;
    for (int i = 0; i < SAMP_MAX_ACTORS; ++i)
    {
        if (sampActors[i] == ped)
            return i;
    }
    return -1;
}

static int SampFindVehicleServerId(CVehicle *vehicle)
{
    if (vehicle == NULL)
        return -1;
    for (int i = 0; i < SAMP_MAX_VEHICLES; ++i)
    {
        if (sampVehicles[i] == vehicle)
            return i;
    }
    return -1;
}

static void SampSnapRemoteVehicle(CVehicle *vehicle, float x, float y, float z, float angle)
{
    vehicle->SetMoveSpeed(0.0f, 0.0f, 0.0f);
    vehicle->SetTurnSpeed(0.0f, 0.0f, 0.0f);
    vehicle->SetSteerAngle(0.0f);
    vehicle->SetHeading(angle * 0.017453292519943295f);
    vehicle->SetPosition(CVector(x, y, z));
}

static bool SampLoadPedModel(int skin)
{
    static int lastWarnedSkin = -1;
    if (skin < 0)
        skin = 0;
    if (skin == 0)
        CStreaming::RequestSpecialModel(0, "player",
                                        STRFLAG_DONTDELETE | STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
    else
    {
        if (!SampHasModelInfo(skin))
        {
            if (skin != lastWarnedSkin)
            {
                char line[160];
                snprintf(line, sizeof(line), "remote ped skin %d has no model info (peds.ide); skipping this ped",
                         skin);
                SampLog(line);
                lastWarnedSkin = skin;
            }
            return false;
        }
        lastWarnedSkin = -1;
        CStreaming::RequestModel(skin, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
    }
    CStreaming::LoadAllRequestedModels(false);
    return CStreaming::HasModelLoaded(skin);
}

// Skin 0 is CJ. His visible model is built from player.img clothes, so the
// shared model 0 clump must be dressed before a remote ped can use it. The
// local player's clothes are the default look, as on the stock client.
extern CPedClothesDesc gOldClothesState;
static bool sampModel0ClothesBuilt = false;

static void SampEnsureModel0Clothes(void)
{
    if (sampModel0ClothesBuilt)
        return;
    CPlayerPed *local = FindPlayerPed();
    if (local == NULL || local->GetPlayerData() == NULL || local->GetPlayerData()->m_pClothes == NULL)
        return;
    CPedClothesDesc *clothes = local->GetPlayerData()->m_pClothes;
    if (clothes->GetModel(CLOTHES_SHIRT) == 0 && clothes->GetModel(CLOTHES_TROUSERS) == 0 &&
        clothes->GetModel(CLOTHES_SHOES) == 0)
    {
        clothes->SetTextureAndModel("vest", "vest", CLOTHES_TEX_SHIRT);
        clothes->SetTextureAndModel("player_face", "head", CLOTHES_TEX_HEAD);
        clothes->SetTextureAndModel("jeansdenim", "jeans", CLOTHES_TEX_TROUSERS);
        clothes->SetTextureAndModel("sneakerbincblk", "sneaker", CLOTHES_TEX_SHOES);
    }
    if (local->m_nModelIndex != 0)
        CClothes::ConstructPedModel(0, *clothes, &gOldClothesState, false);
    sampModel0ClothesBuilt = true;
}

// SA-MP on-foot and in-car sync carries the pad keys, like the stock client.
// The remote clients use them to play the walk, run and action animations.
static void SampReadLocalSyncInput(int inVehicle, int *leftRight, int *upDown, int *keys)
{
    int lr = 0, ud = 0;
    unsigned short k = 0;
    CPad *pad = CPad::GetPad(0);
    if (pad != NULL)
    {
        if (inVehicle)
        {
            lr = pad->GetSteeringLeftRight();
            ud = pad->GetSteeringUpDown();
            if (pad->GetAccelerate() > 0)
                k |= 8;  // KEY_SPRINT = accelerate
            if (pad->GetBrake() > 0)
                k |= 32;  // KEY_JUMP = brake
            if (pad->GetHandBrake() > 0)
                k |= 128;  // KEY_HANDBRAKE
            if (pad->GetWeapon(NULL) != 0)
                k |= 4;  // KEY_FIRE
            if (pad->GetHorn())
                k |= 2;  // KEY_CROUCH = horn
            if (pad->GetLookRight())
                k |= 64;  // KEY_LOOK_RIGHT
            if (pad->GetLookLeft())
                k |= 256;  // KEY_LOOK_LEFT
            if (pad->GetLookBehindForCar())
                k |= 512;  // KEY_LOOK_BEHIND
            if (pad->GetExitVehicle())
                k |= 16;  // KEY_SECONDARY_ATTACK = enter/exit
        }
        else
        {
            lr = pad->GetPedWalkLeftRight();
            ud = pad->GetPedWalkUpDown();
            if (pad->GetWeapon(NULL) != 0 || pad->GetMeleeAttack() != 0)
                k |= 4;  // KEY_FIRE
            if (pad->GetSprint())
                k |= 8;  // KEY_SPRINT
            if (pad->GetJump())
                k |= 32;  // KEY_JUMP
            if (pad->GetDuck())
                k |= 2;  // KEY_CROUCH
            if (pad->GetTarget())
                k |= 128;  // KEY_HANDBRAKE / aim
            if (pad->GetExitVehicle())
                k |= 16;  // KEY_SECONDARY_ATTACK = enter/exit
            if (pad->GetPedWalk())
                k |= 1024;  // KEY_WALK
        }
    }
    *leftRight = (int)(int16)lr;
    *upDown = (int)(int16)ud;
    *keys = (int)k;
}


// CVehicle::SetDriver(NULL) calls REGREF(NULL), which faults in RegisterReference.
// Detach the old driver reference directly instead.
static void SampClearVehicleDriver(CVehicle *vehicle)
{
    if (vehicle == NULL || vehicle->pDriver == NULL)
        return;
    CPed *oldDriver = vehicle->pDriver;
    oldDriver->CleanUpOldReference((CEntity **)&vehicle->pDriver);
    vehicle->pDriver = NULL;
}

static void SampTickRemoteVehicles(unsigned long long now)
{
    const float degToRad = 0.017453292519943295f;
    static unsigned long long lastFrameMs = 0;
    float dt = lastFrameMs == 0 ? 0.02f : (float)(now - lastFrameMs) * 0.001f;
    lastFrameMs = now;
    if (dt < 0.001f)
        dt = 0.001f;
    if (dt > 0.1f)
        dt = 0.1f;
    SampRemoteVehicleInfo info;
    CVehicle *localDrivenVehicle = FindPlayerVehicle(0);
    if (localDrivenVehicle != NULL && localDrivenVehicle->pDriver != FindPlayerPed())
        localDrivenVehicle = NULL;
    for (int i = 0; i < SAMP_MAX_VEHICLES; ++i)
    {
        int active = PortSampGetRemoteVehicle(i, &info);
        CVehicle *vehicle = sampVehicles[i];
        if (!active)
        {
            if (vehicle != NULL)
            {
                // Detach a remote ped that is still seated in this vehicle
                // before the vehicle is deleted.
                for (int p = 0; p < SAMP_MAX_PLAYERS; ++p)
                {
                    CPed *driver = sampPlayers[p];
                    if (driver != NULL && driver->m_pMyVehicle == vehicle)
                    {
                        if (vehicle->pDriver == driver)
                            SampClearVehicleDriver(vehicle);
                        vehicle->RemovePassenger(driver);
                        CCarEnterExit::RemoveCarSitAnim(*driver);
                        driver->m_pMyVehicle = NULL;
                        driver->m_nPedFlags.bInVehicle = false;
                        driver->SetUsesCollision(true);
                    }
                }
                CWorld::Remove(vehicle);
                CWorld::RemoveReferencesToDeletedObject(vehicle);
                delete vehicle;
                sampVehicles[i] = NULL;
            }
            sampVehicleSyncSerial[i] = 0;
            sampVehicleLastSerial[i] = 0;
            sampVehicleSteerAngle[i] = 0.0f;
            sampVehicleZOffset[i] = 0.0f;
            sampVehicleLastSyncMs[i] = 0;
            sampVehicleLastDebugMs[i] = 0;
            sampVehicleDebugRate[i] = 0.0f;
            sampVehicleDebugCount[i] = 0;
            sampVehicleDebugWindowMs[i] = 0;
            continue;
        }
        if (vehicle == NULL)
        {
            static int lastWarnedVehicleModel = -1;
            if (!SampHasModelInfo(info.model))
            {
                if (info.model != lastWarnedVehicleModel)
                {
                    char line[160];
                    snprintf(line, sizeof(line),
                             "remote vehicle id=%d model=%d has no model info (vehicles.ide); skipping", i,
                             info.model);
                    SampLog(line);
                    lastWarnedVehicleModel = info.model;
                }
                continue;
            }
            lastWarnedVehicleModel = -1;
            CStreaming::RequestModel(info.model, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
            CStreaming::LoadAllRequestedModels(false);
            if (!CStreaming::HasModelLoaded(info.model))
                continue;
            vehicle = CCarCtrl::CreateCarForScript(info.model, CVector(info.pos[0], info.pos[1], info.pos[2]), false);
            if (vehicle == NULL)
                continue;
            // CreateCarForScript adds the model centre offset and places the
            // car on the road. Remember the difference between local ground
            // contact Z and the server Z, then keep that offset under the car.
            vehicle->SetHeading(info.angle * degToRad);
            // Use the server position directly. Placing the car on the road at
            // creation and keeping that offset made it sit below the terrain
            // (body in the ground, wheels inside the arches) on other ground.
            sampVehicleZOffset[i] = 0.0f;
            // Remote vehicles use normal GTA physics. Do not freeze the car:
            // frozen physics removes wheels, suspension and gravity, so the car
            // can only slide. Drive it with the same gas, brake and steering
            // inputs as a local player so the car itself turns, leans and
            // rolls its wheels.
            vehicle->SetMoveSpeed(0.0f, 0.0f, 0.0f);
            vehicle->SetTurnSpeed(0.0f, 0.0f, 0.0f);
            vehicle->SetSteerAngle(0.0f);
            vehicle->SetGasPedal(0.0f);
            vehicle->SetBrakePedal(0.0f);
            vehicle->SetIsHandbrakeOn(false);
            vehicle->SetStatus(STATUS_PLAYER);
            vehicle->SetPosition(CVector(info.pos[0], info.pos[1], info.pos[2] + sampVehicleZOffset[i]));
            vehicle->m_colour1 = (uint8)info.colour1;
            vehicle->m_colour2 = (uint8)info.colour2;
            vehicle->m_nHealth = info.health > 0.0f ? info.health : 1000.0f;
            vehicle->m_nVehicleFlags.bEngineOn = info.engine ? true : false;
            vehicle->m_nVehicleFlags.bLightsOn = info.lights ? true : false;
            vehicle->m_nVehicleFlags.bIsLocked = info.doors ? true : false;
            vehicle->m_nVehicleFlags.bSirenOrAlarm = (info.siren || info.alarm) ? true : false;
            sampVehicles[i] = vehicle;
            sampVehicleLastSerial[i] = info.serial;
            sampVehicleSyncSerial[i] = info.syncSerial;
            sampVehicleSteerAngle[i] = 0.0f;
            sampVehicleLastSyncMs[i] = now;
            sampVehicleLastDebugMs[i] = now;
            sampVehicleDebugWindowMs[i] = now;
            sampVehicleDebugCount[i] = info.syncCount;
            sampVehicleDebugRate[i] = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                sampVehicleTargetPos[i][k] = info.pos[k];
                sampVehicleTargetVel[i][k] = info.vel[k];
            }
            sampVehicleAngle[i] = info.angle;
            char line[192];
            snprintf(line, sizeof(line), "created remote vehicle id=%d model=%d pos=%.2f,%.2f,%.2f angle=%.1f vel=%.2f,%.2f,%.2f",
                     i, info.model, info.pos[0], info.pos[1], info.pos[2], info.angle, info.vel[0], info.vel[1],
                     info.vel[2]);
            SampSyncLog(line);
            SampVehTrace(line);
        }
        else
        {
            if (info.serial != sampVehicleLastSerial[i])
            {
                sampVehicleLastSerial[i] = info.serial;
                vehicle->m_colour1 = (uint8)info.colour1;
                vehicle->m_colour2 = (uint8)info.colour2;
                vehicle->m_nHealth = info.health > 0.0f ? info.health : 1000.0f;
                vehicle->m_nVehicleFlags.bEngineOn = info.engine ? true : false;
                vehicle->m_nVehicleFlags.bLightsOn = info.lights ? true : false;
                vehicle->m_nVehicleFlags.bIsLocked = info.doors ? true : false;
                vehicle->m_nVehicleFlags.bSirenOrAlarm = (info.siren || info.alarm) ? true : false;
            }
        }

        const char *traceSnap = "none";
        // When the local player drives this server vehicle, local input and
        // physics own its movement. Do not steer it toward the last server
        // stream position. Keep the remote target on the car so that after the
        // player leaves it, it stays at the last local position.
        if (localDrivenVehicle == vehicle)
        {
            CVector lp = vehicle->GetPosition();
            sampVehicleTargetPos[i][0] = lp.x;
            sampVehicleTargetPos[i][1] = lp.y;
            sampVehicleTargetPos[i][2] = lp.z - sampVehicleZOffset[i];
            sampVehicleTargetVel[i][0] = 0.0f;
            sampVehicleTargetVel[i][1] = 0.0f;
            sampVehicleTargetVel[i][2] = 0.0f;
            sampVehicleAngle[i] = vehicle->GetHeading() / degToRad;
            sampVehicleLastSyncMs[i] = now;
            continue;
        }
        bool newSync = info.syncSerial != sampVehicleSyncSerial[i];
        if (newSync)
        {
            float jumpX = info.pos[0] - sampVehicleTargetPos[i][0];
            float jumpY = info.pos[1] - sampVehicleTargetPos[i][1];
            float jumpZ = info.pos[2] - sampVehicleTargetPos[i][2];
            float jump = sqrtf(jumpX * jumpX + jumpY * jumpY + jumpZ * jumpZ);
            bool first = sampVehicleSyncSerial[i] == 0;
            sampVehicleSyncSerial[i] = info.syncSerial;
            sampVehicleLastSyncMs[i] = now;
            for (int k = 0; k < 3; ++k)
            {
                sampVehicleTargetPos[i][k] = info.pos[k];
                sampVehicleTargetVel[i][k] = info.vel[k];
            }
            sampVehicleAngle[i] = info.angle;
            {
                char line[520];
                snprintf(line, sizeof(line),
                         "veh-recv t=%llu id=%d model=%d sync=%u count=%u pos=(%.4f,%.4f,%.4f) "
                         "rot=(%.4f,%.4f,%.4f,%.4f) angle=%.2f vel=(%.4f,%.4f,%.4f) keys=%u lr=%u ud=%u serial=%u",
                         now, i, info.model, info.syncSerial, info.syncCount, info.pos[0], info.pos[1], info.pos[2],
                         info.rot[0], info.rot[1], info.rot[2], info.rot[3], info.angle, info.vel[0], info.vel[1],
                         info.vel[2], (unsigned)info.keys, (unsigned)info.leftRight, (unsigned)info.upDown,
                         info.serial);
                SampVehTrace(line);
            }
            if (now > sampVehicleDebugWindowMs[i])
            {
                unsigned int packets = info.syncCount - sampVehicleDebugCount[i];
                sampVehicleDebugRate[i] =
                    (float)packets * 1000.0f / (float)(now - sampVehicleDebugWindowMs[i]);
                sampVehicleDebugCount[i] = info.syncCount;
                sampVehicleDebugWindowMs[i] = now;
            }
            if (!first && jump > 10.0f)
            {
                traceSnap = "jump";
                SampSnapRemoteVehicle(vehicle, info.pos[0], info.pos[1], info.pos[2] + sampVehicleZOffset[i],
                                      info.angle);
                sampVehicleSteerAngle[i] = 0.0f;
                vehicle->SetGasPedal(0.0f);
                vehicle->SetBrakePedal(0.0f);
                char line[224];
                snprintf(line, sizeof(line), "remote vehicle id=%d teleport jump=%.2f to %.2f,%.2f,%.2f", i, jump,
                         info.pos[0], info.pos[1], info.pos[2]);
                SampSyncLog(line);
            }
        }

        // Remote vehicles follow the server position and heading directly,
        // like the stock SA-MP client. Local physics cannot steer or block
        // the car, so it stays on the server path at all times. Interpolate
        // to the extrapolated server state to smooth the packet steps.
        unsigned long long ageMs = now > sampVehicleLastSyncMs[i] ? now - sampVehicleLastSyncMs[i] : 0;
        if (ageMs > 500)
            ageMs = 500;
        float ageSteps = (float)ageMs / 20.0f;
        if (ageSteps > 6.0f)
            ageSteps = 6.0f;
        float tgtX = sampVehicleTargetPos[i][0] + sampVehicleTargetVel[i][0] * ageSteps;
        float tgtY = sampVehicleTargetPos[i][1] + sampVehicleTargetVel[i][1] * ageSteps;
        float tgtZ = sampVehicleTargetPos[i][2] + sampVehicleTargetVel[i][2] * ageSteps + sampVehicleZOffset[i];
        float targetHeading = sampVehicleAngle[i] * degToRad;
        CVector localPos = vehicle->GetPosition();
        CVector up = vehicle->GetMatrix().GetUp();
        float errX = tgtX - localPos.x;
        float errY = tgtY - localPos.y;
        float errZ = tgtZ - localPos.z;
        float errH = sqrtf(errX * errX + errY * errY);
        bool flipped = up.z < 0.2f;
        bool snapped = false;
        if (errH > 6.0f || fabsf(errZ) > 4.0f || flipped)
        {
            traceSnap = errH > 6.0f ? "errH" : flipped ? "flipped" : "errZ";
            SampSnapRemoteVehicle(vehicle, tgtX, tgtY, tgtZ, sampVehicleAngle[i]);
            sampVehicleSteerAngle[i] = 0.0f;
            snapped = true;
        }
        else
        {
            float k = dt * 15.0f;
            if (k > 1.0f)
                k = 1.0f;
            vehicle->SetPosition(CVector(localPos.x + errX * k, localPos.y + errY * k, localPos.z + errZ * k));
        }
        if (!snapped)
        {
            float curHeading = vehicle->GetHeading();
            float diff = targetHeading - curHeading;
            while (diff > 3.14159265f)
                diff -= 6.2831853f;
            while (diff < -3.14159265f)
                diff += 6.2831853f;
            float turnK = 1.0f - expf(-dt * 25.0f);
            vehicle->SetHeading(curHeading + diff * turnK);
        }
        // Keep the remote car off the car AI and out of player input code.
        vehicle->SetStatus(STATUS_PLAYER);
        vehicle->SetSteerAngle(0.0f);
        vehicle->SetGasPedal(0.0f);
        vehicle->SetBrakePedal(0.0f);
        vehicle->SetIsHandbrakeOn(false);
        vehicle->SetMoveSpeed(0.0f, 0.0f, 0.0f);
        vehicle->SetTurnSpeed(0.0f, 0.0f, 0.0f);

        if (newSync || now >= sampVehicleTraceNextMs[i])
        {
            sampVehicleTraceNextMs[i] = now + 100;
            CVector appliedPos = vehicle->GetPosition();
            float appliedHeading = vehicle->GetHeading();
            char line[560];
            snprintf(line, sizeof(line),
                     "veh-apply t=%llu id=%d snap=%s tgt=(%.4f,%.4f,%.4f) tgtHdg=%.2f localPos=(%.4f,%.4f,%.4f) "
                     "localHdg=%.2f err=%.3f keys=%u sync=%u",
                     now, i, traceSnap, tgtX, tgtY, tgtZ, sampVehicleAngle[i], appliedPos.x, appliedPos.y, appliedPos.z,
                     appliedHeading / degToRad, errH, (unsigned)info.keys, info.syncCount);
            SampVehTrace(line);
        }

        if (now - sampVehicleLastDebugMs[i] >= 1000)
        {
            sampVehicleLastDebugMs[i] = now;
            CVector lp = vehicle->GetPosition();
            float appliedHeading = vehicle->GetHeading();
            float aerrX = tgtX - lp.x;
            float aerrY = tgtY - lp.y;
            float aerrH = sqrtf(aerrX * aerrX + aerrY * aerrY);
            char line[420];
            snprintf(line, sizeof(line),
                     "veh debug id=%d model=%d srv=(%.2f,%.2f,%.2f) tgt=(%.2f,%.2f,%.2f) loc=(%.2f,%.2f,%.2f) "
                     "err=%.2f srvVel=(%.3f,%.3f,%.3f) hdg=%.1f/%.1f syncs=%u rate=%.1f/s keys=%u serial=%u",
                     i, info.model, sampVehicleTargetPos[i][0], sampVehicleTargetPos[i][1], sampVehicleTargetPos[i][2],
                     tgtX, tgtY, tgtZ, lp.x, lp.y, lp.z, aerrH, sampVehicleTargetVel[i][0], sampVehicleTargetVel[i][1],
                     sampVehicleTargetVel[i][2], appliedHeading / degToRad, sampVehicleAngle[i], info.syncCount,
                     sampVehicleDebugRate[i], (unsigned)info.keys, info.serial);
            SampSyncLog(line);
        }
    }
}

// Remote peds follow the server position and state, like the stock client.
static void SampStopRemotePedActions(CPed *ped)
{
    if (ped == NULL)
        return;
    CPedIntelligence *ai = ped->GetPedIntelligence();
    if (ai == NULL)
        return;
    if (ped->m_nPedFlags.bIsDucking || ai->GetTaskDuck(true))
    {
        ped->m_nPedFlags.bIsDucking = false;
        ai->ClearTaskDuckSecondary();
    }
    CTask *sec = ai->GetTaskSecondaryAttack();
    if (sec != NULL && sec->GetTaskType() == CTaskTypes::TASK_SIMPLE_USE_GUN)
        ((CTaskSimpleUseGun *)sec)->ControlGun(ped, NULL, GCOMMAND_END_NOW);
}

static void SampApplyRemotePedActions(CPed *ped, int weapon, int special, int keys, int index,
                                       const float aimPos[3], bool aimValid, unsigned long long now)
{
    CPedIntelligence *ai = ped->GetPedIntelligence();
    if (ai == NULL)
        return;
    weapon &= 0x3F;
    if (weapon <= 0 || weapon > 46)
        weapon = 0;
    int current = (int)ped->GetWeapon()->GetWeaponType();
    if (sampPlayerWeapon[index] != weapon || current != weapon)
    {
        if (weapon > 0)
        {
            ped->GiveWeapon((eWeaponType)weapon, 9999, false);
            ped->SetCurrentWeapon((eWeaponType)weapon);
        }
        else if (current != WEAPONTYPE_UNARMED)
        {
            ped->SetCurrentWeapon(WEAPONTYPE_UNARMED);
        }
        sampPlayerWeapon[index] = weapon;
    }
    bool wantCrouch = (special & 0x3F) == 1;
    bool ducking = ped->m_nPedFlags.bIsDucking;
    CTaskSimpleDuck *duckTask = ai->GetTaskDuck(true);
    if (wantCrouch)
    {
        if (!ducking && duckTask == NULL)
        {
            ai->SetTaskDuckSecondary(0);
            duckTask = ai->GetTaskDuck(true);
        }
        // A remote ped has no player pad to keep the duck task in control.
        if (duckTask != NULL)
            duckTask->ControlDuckMove(CVector2D(0.0f, 0.0f));
    }
    else if (ducking || duckTask != NULL)
    {
        ped->m_nPedFlags.bIsDucking = false;
        ai->ClearTaskDuckSecondary();
    }
    bool fireRecent = now < sampPlayerShootUntilMs[index];
    bool wantAim = weapon > 0 && ((keys & 0x80) != 0 || (keys & 4) != 0 || fireRecent);
    CTask *sec = ai->GetTaskSecondaryAttack();
    bool hasGunTask = sec != NULL && sec->GetTaskType() == CTaskTypes::TASK_SIMPLE_USE_GUN;
    if (wantAim)
    {
        CVector target;
        bool useAim = aimValid && aimPos != NULL;
        if (fireRecent)
        {
            aimPos = sampPlayerShotTarget[index];
            useAim = true;
        }
        if (useAim)
        {
            float ax = aimPos[0] - ped->GetPosition().x;
            float ay = aimPos[1] - ped->GetPosition().y;
            if (ax * ax + ay * ay < 0.04f || ax * ax + ay * ay > 3600.0f)
                useAim = false;
        }
        if (useAim)
            target = CVector(aimPos[0], aimPos[1], aimPos[2]);
        else
        {
            target = ped->GetPosition() + ped->GetForward() * 10.0f;
            target.z += 0.4f;
        }
        CTaskSimpleUseGun *gunTask = NULL;
        if (!hasGunTask)
        {
            gunTask = new CTaskSimpleUseGun(NULL, target, GCOMMAND_AIM, 1, false);
            ai->AddTaskSecondaryAttack(gunTask);
            gunTask->ControlGun(ped, NULL, GCOMMAND_AIM);
        }
        else
        {
            gunTask = (CTaskSimpleUseGun *)sec;
            gunTask->SetTargetCoords(target);
            gunTask->ControlGun(ped, NULL, GCOMMAND_AIM);
        }
        if (sampPlayerShootPending[index] && gunTask != NULL && now < sampPlayerShootUntilMs[index])
        {
            // Let the gun task fire once: it plays the fire anim, muzzle flash
            // and gunshot sound. Manual damage stays in SampApplyBulletSyncs.
            gunTask->ControlGun(ped, NULL, GCOMMAND_FIRE);
            sampPlayerShootPending[index] = false;
        }
    }
    else if (hasGunTask)
    {
        ((CTaskSimpleUseGun *)sec)->ControlGun(ped, NULL, GCOMMAND_END_NOW);
    }
}

static void SampTickRemotePeds(bool actors, unsigned long long now)
{
    const float degToRad = 0.017453292519943295f;
    int count = actors ? SAMP_MAX_ACTORS : SAMP_MAX_PLAYERS;
    static unsigned long long lastPlayerFrameMs = 0;
    float frameDt = 0.033f;
    if (!actors)
    {
        unsigned long long delta = now - lastPlayerFrameMs;
        lastPlayerFrameMs = now;
        if (delta > 0 && delta < 500)
            frameDt = (float)delta * 0.001f;
    }
    for (int i = 0; i < count; ++i)
    {
        CPed *&slot = actors ? sampActors[i] : sampPlayers[i];
        float pos[3];
        float vel[3] = {0.0f, 0.0f, 0.0f};
        float angle = 0.0f;
        int skin = 0;
        unsigned int serial = 0;
        int vehicleId = -1;
        int seat = -1;
        int isNpc = 0;
        int serverDead = 0;
        float health = 0.0f;
        int weapon = 0;
        int special = 0;
        int keys = 0;
        float aimPos[3] = {0.0f, 0.0f, 0.0f};
        bool aimValid = false;
        bool active;
        if (actors)
        {
            SampRemoteActorInfo a;
            active = PortSampGetRemoteActor(i, &a) != 0;
            for (int k = 0; k < 3; ++k)
                pos[k] = a.pos[k];
            angle = a.angle;
            skin = a.skin;
        }
        else
        {
            SampRemotePlayerInfo p;
            active = PortSampGetRemotePlayer(i, &p) != 0;
            for (int k = 0; k < 3; ++k)
            {
                pos[k] = p.pos[k];
                vel[k] = p.vel[k];
            }
            angle = p.angle;
            skin = p.skin;
            serial = p.serial;
            vehicleId = p.vehicleId;
            seat = p.seat;
            isNpc = p.isNpc;
            serverDead = p.dead;
            health = p.health;
            weapon = p.weapon;
            special = p.special;
            keys = p.keys;
            aimValid = p.aimValid != 0;
            for (int k = 0; k < 3; ++k)
                aimPos[k] = p.aimPos[k];
        }
        if (!active)
        {
            if (!actors)
            {
                sampPlayerHasRender[i] = false;
                sampPlayerDeathPhase[i] = 0;
                sampPlayerLastDebugMs[i] = 0;
                sampPlayerModel[i] = -1;
                sampPlayerWeapon[i] = -1;
            }
            if (slot != NULL)
            {
                if (!actors && slot->m_nPedFlags.bInVehicle && slot->m_pMyVehicle != NULL)
                {
                    CVehicle *oldVehicle = slot->m_pMyVehicle;
                    if (oldVehicle->pDriver == slot)
                        SampClearVehicleDriver(oldVehicle);
                    oldVehicle->RemovePassenger(slot);
                    if (!actors)
                        CCarEnterExit::RemoveCarSitAnim(*slot);
                    slot->m_pMyVehicle = NULL;
                    slot->m_nPedFlags.bInVehicle = false;
                }
                CWorld::Remove(slot);
                CWorld::RemoveReferencesToDeletedObject(slot);
                delete slot;
                slot = NULL;
            }
            continue;
        }
        if (!actors && slot != NULL && sampPlayerModel[i] != skin)
        {
            // The server changed this player's skin: rebuild the ped.
            if (slot->m_nPedFlags.bInVehicle && slot->m_pMyVehicle != NULL)
            {
                CVehicle *oldVehicle = slot->m_pMyVehicle;
                if (oldVehicle->pDriver == slot)
                    SampClearVehicleDriver(oldVehicle);
                oldVehicle->RemovePassenger(slot);
                CCarEnterExit::RemoveCarSitAnim(*slot);
                slot->m_pMyVehicle = NULL;
                slot->m_nPedFlags.bInVehicle = false;
            }
            CWorld::Remove(slot);
            CWorld::RemoveReferencesToDeletedObject(slot);
            delete slot;
            slot = NULL;
            sampPlayerHasRender[i] = false;
            sampPlayerDeathPhase[i] = 0;
            sampPlayerModel[i] = -1;
            sampPlayerWeapon[i] = -1;
        }
        float *lastPos = actors ? sampActorPos[i] : sampPlayerPos[i];
        float &lastAngle = actors ? sampActorAngle[i] : sampPlayerAngle[i];
        float headingRad = angle * degToRad;
        if (slot == NULL)
        {
            if (!SampLoadPedModel(skin))
                continue;
            if (skin == 0)
                SampEnsureModel0Clothes();
            float groundZ = pos[2];
            CCivilianPed *ped = new CCivilianPed(PEDTYPE_CIVMALE, (UInt32)skin);
            ped->SetPosition(CVector(pos[0], pos[1], groundZ));
            ped->SetHeading(headingRad);
            ped->SetCharCreatedBy(MISSION_CHAR);
            ped->SetUsesCollision(true);
            ped->GetPedIntelligence()->AddTaskDefault(
                new CTaskSimpleStandStill(SCRIPT_STAND_STILL_FOREVER, true, false, 8.0f), false);
            CWorld::Add(ped);
            slot = ped;
            for (int k = 0; k < 3; ++k)
                lastPos[k] = pos[k];
            lastAngle = angle;
            if (!actors)
            {
                sampPlayerGroundZ[i] = groundZ;
                sampPlayerLastSerial[i] = serial;
                sampPlayerLastSyncMs[i] = now;
                sampPlayerLastMotionMs[i] = now;
                for (int k = 0; k < 3; ++k)
                {
                    sampPlayerLastMotionPos[i][k] = pos[k];
                    sampPlayerPrevPedPos[i][k] = pos[k];
                }
                sampPlayerPrevPedPos[i][2] = groundZ;
                sampPlayerMotionSpeed[i] = 0.0f;
                sampPlayerMoveDir[i][0] = 0.0f;
                sampPlayerMoveDir[i][1] = 0.0f;
                sampPlayerLastValidSpeed[i] = 0.0f;
                sampPlayerLastValidDir[i][0] = 0.0f;
                sampPlayerLastValidDir[i][1] = 0.0f;
                sampPlayerLastValidMs[i] = 0;
                sampPlayerZeroMotionCount[i] = 0;
                sampPlayerTeleportPending[i] = false;
                sampPlayerAnimSpeed[i] = 1.0f;
                sampPlayerHasRender[i] = true;
                sampPlayerMoveState[i] = PEDMOVE_STILL;
                sampPlayerDeathPhase[i] = 0;
                sampPlayerLastDebugMs[i] = 0;
                sampPlayerModel[i] = skin;
                sampPlayerWeapon[i] = -1;
            }
            char line[128];
            snprintf(line, sizeof(line), "created remote %s id=%d skin=%d z=%.2f", actors ? "actor" : "player", i,
                     skin, groundZ);
            SampLog(line);
            continue;
        }
        if (actors)
        {
            bool moved = false;
            for (int k = 0; k < 3; ++k)
            {
                if (fabsf(lastPos[k] - pos[k]) > 0.05f)
                    moved = true;
            }
            if (fabsf(lastAngle - angle) > 1.0f)
                moved = true;
            if (moved)
            {
                slot->SetPosition(CVector(pos[0], pos[1], pos[2]));
                slot->SetHeading(headingRad);
                for (int k = 0; k < 3; ++k)
                    lastPos[k] = pos[k];
                lastAngle = angle;
            }
            continue;
        }

        if (!actors && vehicleId >= 0 && vehicleId < SAMP_MAX_VEHICLES && sampVehicles[vehicleId] != NULL)
        {
            CVehicle *veh = sampVehicles[vehicleId];
            int useSeat = seat < 0 ? 0 : seat;  // 0 driver, 1..3 passenger seat
            bool isDriver = useSeat == 0;
            int passIdx = useSeat - 1;
            if (!isDriver && (passIdx < 0 || passIdx >= (int)veh->m_nMaxPassengers))
                passIdx = 0;
            bool inPlace = slot->m_nPedFlags.bInVehicle && slot->m_pMyVehicle == veh &&
                           (isDriver ? veh->pDriver == slot
                                     : (passIdx >= 0 && passIdx < MAX_PASSENGERS && veh->pPassengers[passIdx] == slot));
            if (!inPlace)
            {
                if (slot->m_nPedFlags.bInVehicle && slot->m_pMyVehicle != NULL)
                {
                    if (slot->m_pMyVehicle->pDriver == slot)
                        SampClearVehicleDriver(slot->m_pMyVehicle);
                    slot->m_pMyVehicle->RemovePassenger(slot);
                    CCarEnterExit::RemoveCarSitAnim(*slot);
                }
                SampStopRemotePedActions(slot);
                slot->GetPedIntelligence()->GetTaskManager().SetTask(NULL, TASK_PRIORITY_DEFAULT, false);
                if (isDriver)
                {
                    veh->SetDriver(slot);
                }
                else
                {
                    if (passIdx < 0 || passIdx >= MAX_PASSENGERS || !veh->AddPassenger(slot, (uint8)passIdx))
                        veh->AddPassenger(slot);
                }
                slot->m_pMyVehicle = veh;
                slot->m_nPedFlags.bInVehicle = true;
                slot->SetPedState(isDriver ? PED_DRIVING : PED_PASSENGER);
                slot->SetUsesCollision(false);
                // Put the ped in the sitting pose. Without this the ped keeps
                // the standing pose and its head pokes through the car roof.
                CCarEnterExit::AddInCarAnim(*veh, slot, isDriver);
                slot->m_nPedFlags.bRenderPedInCar = true;
                if (isDriver)
                    slot->GetPedIntelligence()->AddTaskDefault(new CTaskSimpleCarDrive(veh, NULL, true), true);
            }
            // Let the car task place the ped on the seat and play the cabin
            // animation. Do not move the ped to the vehicle centre.
            slot->SetPedPositionInCar();
            sampPlayerHasRender[i] = true;
            continue;
        }
        if (!actors && slot->m_nPedFlags.bInVehicle &&
            (vehicleId < 0 || vehicleId >= SAMP_MAX_VEHICLES || sampVehicles[vehicleId] == NULL))
        {
            if (slot->m_pMyVehicle != NULL)
            {
                if (slot->m_pMyVehicle->pDriver == slot)
                    SampClearVehicleDriver(slot->m_pMyVehicle);
                slot->m_pMyVehicle->RemovePassenger(slot);
                slot->m_pMyVehicle = NULL;
            }
            slot->m_nPedFlags.bInVehicle = false;
            CCarEnterExit::RemoveCarSitAnim(*slot);
            slot->SetPedState(PED_IDLE);
            slot->SetUsesCollision(true);
            slot->GetPedIntelligence()->AddTaskDefault(
                new CTaskSimpleStandStill(SCRIPT_STAND_STILL_FOREVER, true, false, 8.0f), true);
        }

        // RPC 166 from the server is the only trigger for a remote death.
        // It uses the same GTA death path as the stock client's SetDead
        // (kill_actor): CTaskComplexDie with ANIM_STD_KO_FRONT, then the dead
        // state after the fall finishes.
        if (sampPlayerDeathPhase[i] == 0 && serverDead)
        {
            SampStopRemotePedActions(slot);
            sampPlayerDeathPhase[i] = 1;
            sampPlayerDeathMs[i] = now;
            sampPlayerMotionSpeed[i] = 0.0f;
            sampPlayerMoveDir[i][0] = 0.0f;
            sampPlayerMoveDir[i][1] = 0.0f;
            sampPlayerLastValidSpeed[i] = 0.0f;
            slot->GetPedIntelligence()->AddTaskDefault(
                new CTaskComplexDie(WEAPONTYPE_UNARMED, ANIM_STD_PED, ANIM_STD_KO_FRONT, 4.0f, 0.0f, false, false, 0,
                                    false),
                true);
            char line[160];
            snprintf(line, sizeof(line), "remote ped id=%d npc=%d server death (RPC 166): start fall", i,
                     isNpc);
            SampSyncLog(line);
        }
        if (sampPlayerDeathPhase[i] != 0)
        {
            if (!serverDead)
            {
                // The server ended the dead state without a new stream-in.
                slot->SetPedState(PED_IDLE);
                slot->SetUsesCollision(true);
                slot->m_nHealth = health > 0.0f ? health : 100.0f;
                sampPlayerDeathPhase[i] = 0;
                sampPlayerTeleportPending[i] = true;
                sampPlayerHasRender[i] = true;
                continue;
            }
            if (sampPlayerDeathPhase[i] == 1 && now - sampPlayerDeathMs[i] >= 2500)
            {
                // The GTA death event switches the ped to the dead state after
                // the fall animation. Remote peds skip local event responses,
                // so set it here. Do not use CTaskSimpleDead: for non-player
                // peds it also drops money and weapon pickups.
                slot->SetPedState(PED_DEAD);
                slot->SetUsesCollision(false);
                sampPlayerDeathPhase[i] = 2;
            }
            slot->SetPosition(CVector(pos[0], pos[1], pos[2]));
            slot->SetHeading(headingRad);
            sampPlayerLastSerial[i] = serial;
            sampPlayerTeleportPending[i] = true;
            for (int k = 0; k < 3; ++k)
                lastPos[k] = pos[k];
            lastAngle = angle;
            if (now - sampPlayerLastDebugMs[i] >= 1000)
            {
                sampPlayerLastDebugMs[i] = now;
                CVector dp = slot->GetPosition();
                float dx = pos[0] - dp.x;
                float dy = pos[1] - dp.y;
                char line[320];
                snprintf(line, sizeof(line),
                         "rped debug id=%d npc=%d dead=%d srv=(%.2f,%.2f,%.2f) draw=(%.2f,%.2f,%.2f) "
                         "err=%.2f health=%.0f",
                         i, isNpc, sampPlayerDeathPhase[i], pos[0], pos[1], pos[2], dp.x, dp.y, dp.z,
                         sqrtf(dx * dx + dy * dy), health);
                SampSyncLog(line);
            }
            sampPlayerHasRender[i] = true;
            continue;
        }

        // Remote players run normal ped physics, hit reactions and a go-to
        // task, like the stock client. Health is pinned high so local car hits
        // make the ped fall and react but never kill it; death comes only from
        // the server. Use the server velocity for speed and direction; packet
        // arrival time jitters on a high latency link.
        unsigned short prevKeys = sampPlayerPrevKeys[i];
        SampApplyRemotePedActions(slot, weapon, special, keys, i, aimPos, aimValid, now);
        if (!actors)
        {
            CPlayerPed *localPed = FindPlayerPed();
            bool fireDown = (keys & 4) != 0;
            bool fireEdge = fireDown && (prevKeys & 4) == 0;
            bool jumpDown = (keys & 0x20) != 0;
            bool jumpEdge = jumpDown && (prevKeys & 0x20) == 0;
            sampPlayerPrevKeys[i] = (unsigned short)keys;
            if (jumpEdge && serverDead == 0 && slot->GetIsStanding() && now - sampPlayerLastJumpMs[i] >= 400 &&
                now - sampPlayerLastJumpMs[i] > 0)
            {
                sampPlayerLastJumpMs[i] = now;
                CTaskSimpleJump *jump = new CTaskSimpleJump(false);
                jump->SetUsePlayerLaunchForce(true);
                slot->GetPedIntelligence()->AddTaskDefault(jump, true);
                char line[128];
                snprintf(line, sizeof(line), "remote ped id=%d npc=%d jump task", i, isNpc);
                SampLog(line);
            }
            if ((fireDown || fireEdge) && weapon == 0 && localPed != NULL && localPed->IsAlive() && serverDead == 0 &&
                slot->GetIsStanding() && now - sampPlayerLastMeleeMs[i] >= 550)
            {
                CVector lp = localPed->GetPosition();
                CVector pp = slot->GetPosition();
                float dx = lp.x - pp.x;
                float dy = lp.y - pp.y;
                if (dx * dx + dy * dy < 2.2f * 2.2f)
                {
                    sampPlayerLastMeleeMs[i] = now;
                    slot->SetHeading(atan2f(dx, dy));
                    CAnimManager::BlendAnimation((RpClump *)slot->m_pRwObject, ANIM_MELEE_UNARMED_1,
                                                 ANIM_MELEE_ATTACK_1, 4.0f);
                    CWeapon::GenerateDamageEvent(localPed, slot, WEAPONTYPE_UNARMED, 5, PED_SPHERE_CHEST, 0);
                    char line[192];
                    snprintf(line, sizeof(line), "remote melee id=%d npc=%d hit local player (dist %.2f)", i, isNpc,
                             sqrtf(dx * dx + dy * dy));
                    SampLog(line);
                }
            }
        }
        slot->m_nHealth = 1000.0f;
        float serverVx = 0.0f, serverVy = 0.0f, serverSpeed = 0.0f;
        // open.mp NPC sync sends velocity in m/ms (walk 1.55, jog 5.64,
        // sprint 9.27 m/s after scaling). Our own local sync sends GTA's
        // per-step speed. Detect the scale from the raw magnitude.
        float rawSpeed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
        if (rawSpeed > 0.00005f)
        {
            float scale = rawSpeed < 0.012f ? 1000.0f : 50.0f;
            serverVx = vel[0] * scale;
            serverVy = vel[1] * scale;
            serverSpeed = sqrtf(serverVx * serverVx + serverVy * serverVy);
        }
        bool hasServerVel = serverSpeed > 0.2f && serverSpeed < 15.0f;
        if (serial != sampPlayerLastSerial[i])
        {
            unsigned long long syncDtMs = now - sampPlayerLastSyncMs[i];
            if (syncDtMs < 5)
                syncDtMs = 5;
            if (syncDtMs > 500)
                syncDtMs = 500;
            float syncDt = (float)syncDtMs * 0.001f;
            // Detect a real server teleport (respawn or SetPlayerPos).
            float expectedX = lastPos[0] + sampPlayerLastValidDir[i][0] * sampPlayerLastValidSpeed[i] * syncDt;
            float expectedY = lastPos[1] + sampPlayerLastValidDir[i][1] * sampPlayerLastValidSpeed[i] * syncDt;
            float jumpX = pos[0] - expectedX;
            float jumpY = pos[1] - expectedY;
            if (sampPlayerHasRender[i] && sqrtf(jumpX * jumpX + jumpY * jumpY) > 8.0f)
                sampPlayerTeleportPending[i] = true;
            float dxm = pos[0] - sampPlayerLastMotionPos[i][0];
            float dym = pos[1] - sampPlayerLastMotionPos[i][1];
            float distm = sqrtf(dxm * dxm + dym * dym);
            if (hasServerVel)
            {
                sampPlayerMotionSpeed[i] = serverSpeed;
                sampPlayerMoveDir[i][0] = serverVx / serverSpeed;
                sampPlayerMoveDir[i][1] = serverVy / serverSpeed;
                sampPlayerLastValidSpeed[i] = serverSpeed;
                sampPlayerLastValidDir[i][0] = serverVx / serverSpeed;
                sampPlayerLastValidDir[i][1] = serverVy / serverSpeed;
                sampPlayerLastValidMs[i] = now;
                sampPlayerZeroMotionCount[i] = 0;
                for (int k = 0; k < 3; ++k)
                    sampPlayerLastMotionPos[i][k] = pos[k];
                sampPlayerLastMotionMs[i] = now;
            }
            else if (distm > 0.015f)
            {
                float dirx = dxm / distm;
                float diry = dym / distm;
                if (sampPlayerLastValidSpeed[i] > 0.2f && now - sampPlayerLastValidMs[i] < 1500)
                {
                    sampPlayerMotionSpeed[i] = sampPlayerLastValidSpeed[i];
                    dirx = sampPlayerLastValidDir[i][0];
                    diry = sampPlayerLastValidDir[i][1];
                }
                else
                {
                    unsigned long long dtm = now - sampPlayerLastMotionMs[i];
                    if (dtm > 500)
                        dtm = syncDtMs;
                    if (dtm < 5)
                        dtm = 5;
                    float inst = distm * 1000.0f / (float)dtm;
                    if (inst > 15.0f)
                        inst = 15.0f;
                    sampPlayerMotionSpeed[i] = inst;
                }
                sampPlayerMoveDir[i][0] = dirx;
                sampPlayerMoveDir[i][1] = diry;
                sampPlayerLastValidSpeed[i] = sampPlayerMotionSpeed[i];
                sampPlayerLastValidDir[i][0] = dirx;
                sampPlayerLastValidDir[i][1] = diry;
                sampPlayerLastValidMs[i] = now;
                sampPlayerZeroMotionCount[i] = 0;
                for (int k = 0; k < 3; ++k)
                    sampPlayerLastMotionPos[i][k] = pos[k];
                sampPlayerLastMotionMs[i] = now;
            }
            else
            {
                sampPlayerZeroMotionCount[i]++;
                if (sampPlayerZeroMotionCount[i] >= 2 || now - sampPlayerLastMotionMs[i] > 350)
                {
                    sampPlayerMotionSpeed[i] = 0.0f;
                    sampPlayerMoveDir[i][0] = 0.0f;
                    sampPlayerMoveDir[i][1] = 0.0f;
                    sampPlayerLastValidSpeed[i] = 0.0f;
                }
            }
            if (sampPlayerTeleportPending[i])
            {
                sampPlayerMotionSpeed[i] = 0.0f;
                sampPlayerMoveDir[i][0] = 0.0f;
                sampPlayerMoveDir[i][1] = 0.0f;
                sampPlayerLastValidSpeed[i] = 0.0f;
            }
            sampPlayerLastSerial[i] = serial;
            sampPlayerLastSyncMs[i] = now;
            for (int k = 0; k < 3; ++k)
                lastPos[k] = pos[k];
            lastAngle = angle;
        }
        float speed = sampPlayerMotionSpeed[i];
        int moveState;
        if (speed < 0.3f)
            moveState = PEDMOVE_STILL;
        else if (speed < 3.0f)
            moveState = PEDMOVE_WALK;
        else if (speed < 7.5f)
            moveState = PEDMOVE_RUN;
        else
            moveState = PEDMOVE_SPRINT;
        if (moveState != sampPlayerMoveState[i])
        {
            char line[160];
            snprintf(line, sizeof(line), "remote ped id=%d move state %d -> %d (speed %.2f m/s)", i,
                     sampPlayerMoveState[i], moveState, speed);
            SampLog(line);
        }
        sampPlayerMoveState[i] = moveState;

        CVector pedPos = slot->GetPosition();
        float groundZ = pos[2];
        sampPlayerGroundZ[i] = groundZ;
        float errX = pos[0] - pedPos.x;
        float errY = pos[1] - pedPos.y;
        float err = sqrtf(errX * errX + errY * errY);
        CTask *curDefault = slot->GetPedIntelligence()->GetTaskDefault();
        bool jumping = curDefault != NULL && curDefault->GetTaskType() == CTaskTypes::TASK_SIMPLE_JUMP;
        bool standing = slot->GetIsStanding() && !jumping;
        bool snapped = false;
        float zErr = fabsf(pedPos.z - groundZ);
        bool zSnap = standing ? zErr > 1.0f : zErr > 3.0f;
        if (sampPlayerTeleportPending[i] || zSnap ||
            (standing && (err > 2.0f || (moveState == PEDMOVE_STILL && err > 0.35f))))
        {
            slot->SetPosition(CVector(pos[0], pos[1], groundZ));
            slot->SetHeading(headingRad);
            pedPos = CVector(pos[0], pos[1], groundZ);
            for (int k = 0; k < 3; ++k)
                sampPlayerPrevPedPos[i][k] = k == 2 ? groundZ : pos[k];
            sampPlayerAnimSpeed[i] = 1.0f;
            sampPlayerTeleportPending[i] = false;
            snapped = true;
        }
        else if (!standing)
        {
            CTask *task = slot->GetPedIntelligence()->GetTaskDefault();
            if (task != NULL && task->GetTaskType() == CTaskTypes::TASK_SIMPLE_GO_TO_POINT)
                slot->GetPedIntelligence()->GetTaskManager().SetTask(NULL, TASK_PRIORITY_DEFAULT, false);
        }

        if (standing)
        {
            CTask *task = slot->GetPedIntelligence()->GetTaskDefault();
            if (moveState == PEDMOVE_STILL)
            {
                if (task == NULL || task->GetTaskType() != CTaskTypes::TASK_SIMPLE_STAND_STILL)
                {
                    slot->GetPedIntelligence()->AddTaskDefault(
                        new CTaskSimpleStandStill(SCRIPT_STAND_STILL_FOREVER, true, false, 8.0f), true);
                }
                slot->SetHeading(headingRad);
                sampPlayerAnimSpeed[i] = 1.0f;
            }
            else
            {
                float dirx = sampPlayerMoveDir[i][0];
                float diry = sampPlayerMoveDir[i][1];
                float dirLen = sqrtf(dirx * dirx + diry * diry);
                if (dirLen < 0.05f)
                {
                    if (hasServerVel)
                    {
                        dirx = serverVx / serverSpeed;
                        diry = serverVy / serverSpeed;
                    }
                    else
                    {
                        dirx = -errX;
                        diry = -errY;
                        dirLen = err;
                    }
                    if (dirLen > 0.05f)
                    {
                        dirx /= dirLen;
                        diry /= dirLen;
                    }
                    else
                    {
                        dirx = sinf(headingRad);
                        diry = cosf(headingRad);
                    }
                }
                // A server NPC runs to the server position so the drawn ped
                // stays near the server hit check, like the stock client.
                // Other remote players keep the server direction walk with a
                // small, capped pull toward the server to fix drift.
                CVector target(pos[0], pos[1], groundZ);
                float stopRadius = 0.2f;
                if (task != NULL && task->GetTaskType() == CTaskTypes::TASK_SIMPLE_GO_TO_POINT)
                {
                    CTaskSimpleGoToPoint *goTo = (CTaskSimpleGoToPoint *)task;
                    goTo->SetMoveState(moveState);
                    goTo->SetTarget(target, stopRadius, false);
                }
                else
                {
                    slot->GetPedIntelligence()->AddTaskDefault(
                        new CTaskSimpleGoToPoint(moveState, target, stopRadius, false, false), true);
                }
                if (!snapped)
                {
                    float frameSpeed = 0.0f;
                    if (frameDt > 0.001f)
                    {
                        float pdx = pedPos.x - sampPlayerPrevPedPos[i][0];
                        float pdy = pedPos.y - sampPlayerPrevPedPos[i][1];
                        frameSpeed = sqrtf(pdx * pdx + pdy * pdy) / frameDt;
                    }
                    float factor = sampPlayerAnimSpeed[i];
                    if (frameSpeed > 0.3f && frameSpeed < 12.0f && speed > 0.3f)
                    {
                        float ratio = speed / frameSpeed;
                        if (ratio < 0.7f)
                            ratio = 0.7f;
                        if (ratio > 1.5f)
                            ratio = 1.5f;
                        factor *= 1.0f + (ratio - 1.0f) * 0.08f;
                    }
                    if (factor < 0.6f)
                        factor = 0.6f;
                    if (factor > 1.6f)
                        factor = 1.6f;
                    sampPlayerAnimSpeed[i] = factor;
                }
            }
        }
        for (int k = 0; k < 3; ++k)
            sampPlayerPrevPedPos[i][k] = k == 2 ? pedPos.z : (k == 0 ? pedPos.x : pedPos.y);
        if (now - sampPlayerLastDebugMs[i] >= 1000)
        {
            sampPlayerLastDebugMs[i] = now;
            CVector dp = slot->GetPosition();
            float dx = pos[0] - dp.x;
            float dy = pos[1] - dp.y;
            char line[320];
            snprintf(line, sizeof(line),
                     "rped debug id=%d npc=%d dead=0 srv=(%.2f,%.2f,%.2f) draw=(%.2f,%.2f,%.2f) "
                     "err=%.2f health=%.0f",
                     i, isNpc, pos[0], pos[1], pos[2], dp.x, dp.y, dp.z, sqrtf(dx * dx + dy * dy), health);
            SampSyncLog(line);
        }
        sampPlayerHasRender[i] = true;
    }
}

extern "C" void PortSampGameOnWeaponFire(void *pShooter, const float *origin, const float *hitPos, void *pHitEntity,
                                         int weapon)
{
    if (CTimer::m_UserPause || CTimer::m_CodePause)
        return;
    CPed *local = FindPlayerPed();
    if (local == NULL || origin == NULL || hitPos == NULL || sampLocalPlayerId < 0)
        return;
    CEntity *shooter = (CEntity *)pShooter;
    CVehicle *localVeh = FindPlayerVehicle(0);
    if (shooter != local && shooter != localVeh)
        return;
    if (weapon < 22 || weapon > 46)
        return;
    int hitType = 0;
    int hitId = 0;
    CEntity *hit = (CEntity *)pHitEntity;
    if (hit != NULL)
    {
        if (hit->GetIsTypePed())
        {
            CPed *hped = (CPed *)hit;
            if (hped == local)
                return;
            int id = SampFindPlayerIdForPed(hped);
            if (id >= 0)
            {
                hitType = 1;
                hitId = id;
            }
        }
        else if (hit->GetIsTypeVehicle())
        {
            int vid = SampFindVehicleServerId((CVehicle *)hit);
            if (vid >= 0)
            {
                hitType = 2;
                hitId = vid;
            }
        }
    }
    PortSampSendBulletSync(hitType, hitId, origin, hitPos, weapon);
}

extern "C" int PortSampGameOnDamageResponse(void *pVictim, void *pInflictor, float damageFactor, int weapon, int piece)
{
    if (CTimer::m_UserPause || CTimer::m_CodePause || sampLocalPlayerId < 0)
        return 0;
    CPed *local = FindPlayerPed();
    CPed *victim = (CPed *)pVictim;
    CEntity *inflictor = (CEntity *)pInflictor;
    if (local == NULL || victim == NULL)
        return 0;
    // A remote ped's local fire task plays the shot for us. Drop the damage it
    // finds; bullet sync applies and reports the one real hit below.
    if (!sampInManualBulletDamage && inflictor != NULL && inflictor->GetIsTypePed())
    {
        CPed *infPed = (CPed *)inflictor;
        if (infPed != local && SampFindPlayerIdForPed(infPed) >= 0)
            return 1;
    }
    if (victim == local)
    {
        if (inflictor != NULL && inflictor->GetIsTypePed())
        {
            int id = SampFindPlayerIdForPed((CPed *)inflictor);
            if (id >= 0)
            {
                PortSampSendGiveTakeDamage(1, id, damageFactor * 0.33f, weapon, piece);
                char line[160];
                snprintf(line, sizeof(line), "take damage rpc: from=%d weapon=%d raw=%.1f body=%d", id, weapon,
                         damageFactor, piece);
                SampLog(line);
            }
        }
        return 0;
    }
    int victimPlayer = SampFindPlayerIdForPed(victim);
    int victimActor = victimPlayer >= 0 ? -1 : SampFindActorIdForPed(victim);
    if (victimPlayer < 0 && victimActor < 0)
        return 0;
    CVehicle *localVeh = FindPlayerVehicle(0);
    if (inflictor == local || (localVeh != NULL && inflictor == localVeh))
    {
        if (victimPlayer >= 0)
        {
            PortSampSendGiveTakeDamage(0, victimPlayer, damageFactor * 0.33f, weapon, piece);
            char line[160];
            snprintf(line, sizeof(line), "give damage rpc: to=%d weapon=%d raw=%.1f body=%d npc=%d", victimPlayer,
                     weapon, damageFactor, piece, sampPlayers[victimPlayer] != NULL ? 0 : 0);
            SampLog(line);
            bool isNpc = false;
            SampRemotePlayerInfo info;
            if (PortSampGetRemotePlayer(victimPlayer, &info))
                isNpc = info.isNpc != 0;
            if (isNpc)
                return 1;
        }
        return 0;
    }
    return 0;
}

static void SampApplyBulletSyncs(CPlayerPed *localPed, const SampGameUpdate &u)
{
    unsigned long long now = SampMillis();
    SampBulletSyncInfo ev;
    while (PortSampPopBulletSync(&ev))
    {
        CPed *shooter = NULL;
        if (ev.shooterId >= 0 && ev.shooterId < SAMP_MAX_PLAYERS)
            shooter = sampPlayers[ev.shooterId];
        if (shooter == NULL)
            continue;
        if (ev.shooterId >= 0 && ev.shooterId < SAMP_MAX_PLAYERS)
        {
            sampPlayerShootUntilMs[ev.shooterId] = now + 1200;
            sampPlayerShootPending[ev.shooterId] = true;
            for (int k = 0; k < 3; ++k)
                sampPlayerShotTarget[ev.shooterId][k] = ev.hitPos[k];
        }
        CVector origin(ev.origin[0], ev.origin[1], ev.origin[2]);
        CVector hit(ev.hitPos[0], ev.hitPos[1], ev.hitPos[2]);
        if (ev.hitType == 1 && localPed != NULL && ev.hitId == u.playerId)
        {
            eWeaponType w = (ev.weapon >= 22 && ev.weapon <= 46) ? (eWeaponType)ev.weapon : WEAPONTYPE_PISTOL;
            int wd = CWeaponInfo::GetWeaponInfo(w, WEAPONSKILL_STD)->GetWeaponDamage();
            if (localPed->IsAlive() && wd > 0)
            {
                // The remote ped's fire task also calls the weapon code. The
                // guard lets just this bullet sync apply its one manual hit.
                sampInManualBulletDamage = true;
                CWeapon::GenerateDamageEvent(localPed, shooter, w, wd, PED_SPHERE_CHEST, 0);
                sampInManualBulletDamage = false;
                char line[192];
                snprintf(line, sizeof(line), "remote bullet hit local player: from=%d weapon=%d dmg=%d health=%.0f",
                         ev.shooterId, (int)w, wd, localPed->m_nHealth);
                SampLog(line);
            }
        }
    }
}

static void SampTickRemote(unsigned long long now)
{
    static unsigned long long lastRemote = 0;
    if (now - lastRemote < 150)
        return;
    lastRemote = now;
    SampTickRemotePeds(true, now);
}

static const u_native SAMP_CHECKPOINT_IDENTIFIER = (u_native)0x53414D50;

static void SampTickMapIcons(void)
{
    unsigned int epoch = 0;
    {
        SampGameUpdate u;
        PortSampGetGameUpdate(&u);
        epoch = u.mapIconEpoch;
    }
    if (epoch == sampMapIconEpoch)
        return;
    sampMapIconEpoch = epoch;
    for (int i = 0; i < SAMP_MAX_MAP_ICONS; ++i)
    {
        if (sampMapIconBlip[i] >= 0)
        {
            CRadar::ClearBlip(sampMapIconBlip[i]);
            sampMapIconBlip[i] = -1;
        }
    }
    SampMapIconInfo icons[SAMP_MAX_MAP_ICONS];
    int count = PortSampGetMapIcons(icons, SAMP_MAX_MAP_ICONS);
    for (int i = 0; i < count && i < SAMP_MAX_MAP_ICONS; ++i)
    {
        if (!icons[i].active)
            continue;
        int blip = CRadar::SetCoordBlip(BLIPTYPE_COORDS,
                                        CVector(icons[i].pos[0], icons[i].pos[1], icons[i].pos[2]), BLIP_COLOUR_YELLOW,
                                        BLIPDISPLAY_BOTH, NULL);
        sampMapIconBlip[i] = blip;
    }
}

static void SampTickCheckpoint(void)
{
    SampCheckpointInfo cp;
    PortSampGetCheckpoint(&cp);
    if (cp.serial == sampCheckpointSerial)
        return;
    sampCheckpointSerial = cp.serial;
    sampCheckpointActive = cp.active;
    CVector pos(0.0f, 0.0f, -1000.0f);
    float size = 0.01f;
    uint8 alpha = 0;
    if (cp.active)
    {
        pos = CVector(cp.pos[0], cp.pos[1], cp.pos[2]);
        size = cp.size > 0.1f ? cp.size : 4.0f;
        alpha = 255;
    }
    C3dMarkers::PlaceMarkerSet(SAMP_CHECKPOINT_IDENTIFIER, MARKER3D_CYLINDER2, pos, size, 255, 215, 0, alpha, 1024,
                               0.2f, 0);
}

static void SampTickObjects(unsigned long long now)
{
    static unsigned long long last = 0;
    static float lastDt = 0.033f;
    float dt = last == 0 ? 0.033f : (float)(now - last) * 0.001f;
    last = now;
    if (dt < 0.001f || dt > 0.5f)
        dt = lastDt;
    lastDt = dt;

    SampObjectInfo list[SAMP_MAX_OBJECTS];
    int count = PortSampGetObjects(list, SAMP_MAX_OBJECTS);
    bool active[SAMP_MAX_OBJECTS];
    memset(active, 0, sizeof(active));
    for (int n = 0; n < count; ++n)
    {
        SampObjectInfo &info = list[n];
        if (!info.active || info.id < 0 || info.id >= SAMP_MAX_OBJECTS)
            continue;
        int id = info.id;
        active[id] = true;
        if (sampObjects[id] != NULL && sampObjectModel[id] != info.model)
        {
            CWorld::Remove(sampObjects[id]);
            CWorld::RemoveReferencesToDeletedObject(sampObjects[id]);
            delete sampObjects[id];
            sampObjects[id] = NULL;
        }
        if (sampObjects[id] == NULL)
        {
            if (!SampHasModelInfo(info.model))
                continue;
            CStreaming::RequestModel(info.model, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
            CStreaming::LoadAllRequestedModels(false);
            if (!CStreaming::HasModelLoaded(info.model))
                continue;
            CObject *obj = CObject::Create(info.model, true);
            if (obj == NULL)
                continue;
            CWorld::Add(obj);
            sampObjects[id] = obj;
            sampObjectModel[id] = info.model;
            sampObjectLastSerial[id] = info.serial - 1;
            for (int k = 0; k < 3; ++k)
            {
                sampObjectPos[id][k] = info.pos[k];
                sampObjectRot[id][k] = info.rotation[k];
            }
        }
        if (info.serial != sampObjectLastSerial[id])
        {
            sampObjectLastSerial[id] = info.serial;
            for (int k = 0; k < 3; ++k)
            {
                sampObjectPos[id][k] = info.pos[k];
                sampObjectRot[id][k] = info.rotation[k];
            }
        }
        if (info.moveSpeed > 0.01f)
        {
            float step = info.moveSpeed * dt;
            bool done = true;
            for (int k = 0; k < 3; ++k)
            {
                float delta = info.targetPos[k] - sampObjectPos[id][k];
                if (fabsf(delta) > 0.001f)
                {
                    done = false;
                    float move = delta;
                    if (move > step)
                        move = step;
                    if (move < -step)
                        move = -step;
                    sampObjectPos[id][k] += move;
                }
                float rdelta = info.targetRotation[k] - sampObjectRot[id][k];
                if (fabsf(rdelta) > 0.05f)
                {
                    float rmove = rdelta;
                    if (rmove > 90.0f * dt)
                        rmove = 90.0f * dt;
                    if (rmove < -90.0f * dt)
                        rmove = -90.0f * dt;
                    sampObjectRot[id][k] += rmove;
                }
            }
            if (done)
            {
                for (int k = 0; k < 3; ++k)
                    sampObjectRot[id][k] = info.targetRotation[k];
            }
        }
        else
        {
            for (int k = 0; k < 3; ++k)
            {
                sampObjectPos[id][k] = info.pos[k];
                sampObjectRot[id][k] = info.rotation[k];
            }
        }
        CObject *obj = sampObjects[id];
        obj->SetPosition(CVector(sampObjectPos[id][0], sampObjectPos[id][1], sampObjectPos[id][2]));
        const float degToRad = 0.017453292519943295f;
        obj->SetOrientation(sampObjectRot[id][0] * degToRad, sampObjectRot[id][1] * degToRad,
                            sampObjectRot[id][2] * degToRad);
    }
    for (int id = 0; id < SAMP_MAX_OBJECTS; ++id)
    {
        if (!active[id] && sampObjects[id] != NULL)
        {
            CWorld::Remove(sampObjects[id]);
            CWorld::RemoveReferencesToDeletedObject(sampObjects[id]);
            delete sampObjects[id];
            sampObjects[id] = NULL;
            sampObjectModel[id] = 0;
            sampObjectLastSerial[id] = 0;
        }
    }
}

static void SampTickPickups(unsigned long long now)
{
    static unsigned long long last = 0;
    if (now - last < 100)
        return;
    last = now;
    SampPickupInfo list[SAMP_MAX_PICKUPS];
    int count = PortSampGetPickups(list, SAMP_MAX_PICKUPS);
    bool seen[SAMP_MAX_PICKUPS];
    memset(seen, 0, sizeof(seen));
    for (int n = 0; n < count; ++n)
    {
        SampPickupInfo &info = list[n];
        if (!info.active)
            continue;
        int slot = -1;
        for (int i = 0; i < SAMP_MAX_PICKUPS; ++i)
        {
            if (sampPickupLocal[i] >= 0 && sampPickupServerId[i] == info.id)
            {
                slot = i;
                break;
            }
        }
        if (slot < 0)
        {
            for (int i = 0; i < SAMP_MAX_PICKUPS; ++i)
            {
                if (sampPickupLocal[i] < 0)
                {
                    slot = i;
                    break;
                }
            }
        }
        if (slot < 0)
            continue;
        seen[slot] = true;
        if (sampPickupLocal[slot] < 0)
        {
            int local = CPickups::GenerateNewOne(CVector(info.pos[0], info.pos[1], info.pos[2]), (UInt32)info.model,
                                                 (UInt8)info.type, 0, 0, false, NULL);
            if (local < 0)
                continue;
            sampPickupLocal[slot] = local;
            sampPickupServerId[slot] = info.id;
            sampPickupNotified[slot] = false;
        }
    }
    for (int i = 0; i < SAMP_MAX_PICKUPS; ++i)
    {
        if (sampPickupLocal[i] < 0)
            continue;
        if (!seen[i])
        {
            CPickups::RemovePickUp(sampPickupLocal[i]);
            sampPickupLocal[i] = -1;
            sampPickupServerId[i] = -1;
            sampPickupNotified[i] = false;
            continue;
        }
        if (!sampPickupNotified[i] && CPickups::IsPickUpPickedUp(sampPickupLocal[i]))
        {
            sampPickupNotified[i] = true;
            PortSampSendPickupPickedUp(sampPickupServerId[i]);
        }
    }
}

static void SampTickScreenLabels(void)
{
    SampTextLabelInfo labels[SAMP_MAX_TEXT_LABELS];
    SampScreenLabel out[SAMP_BRIDGE_MAX_SCREEN_LABELS];
    int outCount = 0;
    if (PortSampGetShowNametags())
    {
        float tagDraw = PortSampGetNametagDrawDistance();
        if (tagDraw <= 0.0f)
            tagDraw = 70.0f;
        CVector camPos = TheCamera.GetMatrix().GetTranslate();
        for (int i = 0; i < SAMP_MAX_PLAYERS && outCount < SAMP_BRIDGE_MAX_SCREEN_LABELS; ++i)
        {
            CPed *ped = sampPlayers[i];
            if (ped == NULL)
                continue;
            SampRemotePlayerInfo p;
            if (!PortSampGetRemotePlayer(i, &p) || p.isNpc || p.dead || p.name[0] == 0)
                continue;
            RwV3d head;
            ped->GetBonePosition(head, BONETAG_HEAD, false);
            float dx = head.x - camPos.x;
            float dy = head.y - camPos.y;
            float dz = head.z - camPos.z;
            float dist = sqrtf(dx * dx + dy * dy + dz * dz);
            if (dist > tagDraw)
                continue;
            if (PortSampGetNametagLOS() && dist > 3.0f)
            {
                CVector headPos(head.x, head.y, head.z + 0.6f);
                if (!CWorld::GetIsLineOfSightClear(camPos, headPos, true, true, false, true, true, false, false))
                    continue;
            }
            RwV3d in;
            in.x = head.x;
            in.y = head.y;
            in.z = head.z + 0.25f + dist * 0.0475f;
            RwV3d screen;
            float sx = 0.0f, sy = 0.0f;
            if (!CSprite::CalcScreenCoors(in, &screen, &sx, &sy, true, true))
                continue;
            if (screen.z < 1.0f || screen.x < -500.0f || screen.y < -500.0f || screen.x > 6000.0f ||
                screen.y > 6000.0f)
                continue;
            SampScreenLabel &o = out[outCount++];
            memset(&o, 0, sizeof(o));
            o.active = 1;
            o.id = p.id;
            o.screenX = screen.x / (float)RsGlobal.screenWidth;
            o.screenY = screen.y / (float)RsGlobal.screenHeight;
            o.colour = p.colour | 0xFFu;
            o.health = p.health;
            o.armour = p.armour;
            o.serial = p.serial;
            snprintf(o.text, sizeof(o.text), "%s (%d)", p.name, p.id);
        }
    }
    int count = PortSampGetTextLabels(labels, SAMP_MAX_TEXT_LABELS);
    CVector playerPos = FindPlayerCentreOfWorld(0);
    for (int i = 0; i < count && outCount < SAMP_BRIDGE_MAX_SCREEN_LABELS; ++i)
    {
        SampTextLabelInfo &l = labels[i];
        if (!l.active || l.text[0] == 0)
            continue;
        float dx = l.pos[0] - playerPos.x;
        float dy = l.pos[1] - playerPos.y;
        float dz = l.pos[2] - (playerPos.z + 1.0f);
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (l.drawDistance > 0.0f && dist > l.drawDistance)
            continue;
        RwV3d in;
        in.x = l.pos[0];
        in.y = l.pos[1];
        in.z = l.pos[2] + 1.0f;
        RwV3d screen;
        float sx = 0.0f, sy = 0.0f;
        if (!CSprite::CalcScreenCoors(in, &screen, &sx, &sy, true, true))
            continue;
        if (screen.x < -500.0f || screen.y < -500.0f || screen.x > 6000.0f || screen.y > 6000.0f)
            continue;
        SampScreenLabel &o = out[outCount++];
        memset(&o, 0, sizeof(o));
        o.active = 1;
        o.id = l.id;
        o.screenX = screen.x / (float)RsGlobal.screenWidth;
        o.screenY = screen.y / (float)RsGlobal.screenHeight;
        o.colour = l.colour;
        o.health = -1.0f;
        o.armour = 0.0f;
        o.serial = l.serial;
        snprintf(o.text, sizeof(o.text), "%s", l.text);
    }
    PortSampSetScreenLabels(out, outCount);
}

static void SampTickLocalFeatures(CPlayerPed *ped, const SampGameUpdate &u)
{
    static unsigned long long lastLabels = 0;
    static unsigned long long lastAimSync = 0;
    unsigned long long now = SampMillis();
    sampLocalPlayerId = u.playerId;
    SampApplyBulletSyncs(ped, u);
    if (ped != NULL && u.spawned && now - lastAimSync >= 500)
    {
        lastAimSync = now;
        CVector front = TheCamera.Cams[TheCamera.ActiveCam].Front;
        if (front.MagnitudeSqr() < 0.01f)
            front = CVector(sinf(ped->GetHeading()), cosf(ped->GetHeading()), 0.0f);
        CVector camPos = TheCamera.GetMatrix().GetTranslate();
        const float f[3] = {front.x, front.y, front.z};
        const float c[3] = {camPos.x, camPos.y, camPos.z};
        PortSampSendAimSync((int)TheCamera.Cams[TheCamera.ActiveCam].Mode, f, c, 0.5f, 0, 128);
    }
    if (now - lastLabels >= 16)
    {
        lastLabels = now;
        SampTickMapIcons();
        SampTickCheckpoint();
        SampTickObjects(now);
        SampTickPickups(now);
        SampTickScreenLabels();
    }

    if (ped == NULL)
        return;
    if (u.healthSerial != sampLocalHealthSerial || u.armourSerial != sampLocalArmourSerial)
    {
        bool healthChanged = u.healthSerial != sampLocalHealthSerial;
        bool armourChanged = u.armourSerial != sampLocalArmourSerial;
        sampLocalHealthSerial = u.healthSerial;
        sampLocalArmourSerial = u.armourSerial;
        if (ped->IsAlive())
        {
            if (healthChanged)
                ped->m_nHealth = u.health;
            if (armourChanged)
                ped->m_nArmour = u.armour;
        }
    }
    if (u.weaponSerial != sampLocalWeaponSerial)
    {
        sampLocalWeaponSerial = u.weaponSerial;
        int weapons[SAMP_MAX_WEAPON_SLOTS];
        int ammo[SAMP_MAX_WEAPON_SLOTS];
        int count = PortSampGetWeaponSlots(weapons, ammo, SAMP_MAX_WEAPON_SLOTS);
        bool any = false;
        for (int i = 0; i < count; ++i)
        {
            if (weapons[i] > 0)
                any = true;
        }
        if (!any)
        {
            ped->ClearWeapons();
            for (int i = 0; i < SAMP_MAX_WEAPON_SLOTS; ++i)
                sampLastWeaponSlot[i] = 0;
        }
        else
        {
            for (int i = 0; i < count; ++i)
            {
                if (weapons[i] > 0 && weapons[i] != sampLastWeaponSlot[i])
                {
                    ped->GiveWeapon((eWeaponType)weapons[i], (UInt32)ammo[i], false);
                    sampLastWeaponSlot[i] = weapons[i];
                }
            }
            int armed = PortSampGetArmedWeapon();
            if (armed > 0)
                ped->SetCurrentWeapon((eWeaponType)armed);
        }
    }
    if (u.animationSerial != sampLocalAnimSerial)
    {
        sampLocalAnimSerial = u.animationSerial;
        SampAnimationInfo anim;
        PortSampGetLocalAnimation(&anim);
        if (anim.active)
        {
            int block = CAnimManager::GetAnimationBlockIndex(anim.lib);
            if (block >= 0)
            {
                CStreaming::RequestAnimations(block, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
                CStreaming::LoadAllRequestedModels(false);
                if (CStreaming::HasModelLoaded(block + RESOURCE_ID_IFP))
                {
                    CAnimManager::AddAnimBlockRef(block);
                    ped->GetPedIntelligence()->AddTaskDefault(
                        new CTaskSimpleRunNamedAnim(anim.name, anim.lib, 0, anim.delta, anim.time, false, false, false,
                                                    anim.freeze != 0),
                        true);
                }
            }
        }
    }
    if (u.velocitySerial != sampLocalVelocitySerial)
    {
        sampLocalVelocitySerial = u.velocitySerial;
        ped->SetMoveSpeed(CVector(u.velocity[0], u.velocity[1], u.velocity[2]));
    }
    if (u.controllableSerial != sampLocalControllableSerial)
    {
        sampLocalControllableSerial = u.controllableSerial;
        CPad *pad = CPad::GetPad(0);
        if (pad != NULL)
        {
            if (u.controllable)
                pad->EnableControlsScript();
            else
                pad->DisableControlsScript();
        }
    }
}

// Apply the SA-MP state to the game and send the local on-foot sync.
// Called from CWorld::ProcessPedsAfterPreRender, after the game has moved the
// vehicles for this frame. Remote passengers have no drive task, so they must be
// put on their seat again here; otherwise they stay at the vehicle matrix from
// before the physics step and lag behind the car.
extern "C" void PortSampPostPreRender(void)
{
    if (!PortSampOnlyMode())
        return;
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        CPed *ped = sampPlayers[i];
        if (ped == NULL || !ped->m_nPedFlags.bInVehicle || ped->m_pMyVehicle == NULL)
            continue;
        if (ped->m_pMyVehicle->pDriver == ped)
            continue;
        if (ped->GetPedState() == PED_PASSENGER)
            ped->SetPedPositionInCar();
    }
}

static void PortSampTick(void)
{
    static unsigned int lastTeleport = 0;
    static unsigned int lastSkin = 0;
    static unsigned int lastCamera = 0;
    static unsigned int lastTime = 0;
    static unsigned int lastWeather = 0;
    static unsigned int lastInterior = 0;
    static unsigned int lastSpawn = 0;
    static unsigned long long lastSync = 0;
    static int loggedPhase = -1;
    static bool loggedPolicy = false;
    static int lastWantedLevel = 0;
    static unsigned int lastWantedSerial = 0;
    static int lastPedState = -1;
    static int lastAlive = -1;
    static unsigned long long lastDiag = 0;

    PortTraceStage("SAMP/PortSampTick");
    static bool featureInit = false;
    if (!featureInit)
    {
        featureInit = true;
        for (int i = 0; i < SAMP_MAX_MAP_ICONS; ++i)
            sampMapIconBlip[i] = -1;
        for (int i = 0; i < SAMP_MAX_PICKUPS; ++i)
        {
            sampPickupLocal[i] = -1;
            sampPickupServerId[i] = -1;
            sampPickupNotified[i] = false;
        }
        for (int i = 0; i < SAMP_MAX_WEAPON_SLOTS; ++i)
            sampLastWeaponSlot[i] = 0;
    }
    if (!loggedPolicy)
    {
        loggedPolicy = true;
        SampLog("policy: single-player wanted/crime/death logic is off; the SA-MP server owns wanted and respawn");
    }
    SampGameUpdate u;
    PortSampGetGameUpdate(&u);
    int phase = !u.connected ? 0 : (u.spawned ? 3 : (u.hasSpawnInfo ? 2 : 1));
    if (phase != loggedPhase)
    {
        char line[96];
        snprintf(line, sizeof(line), "game phase -> %d (spawned=%d hasSpawnInfo=%d skin=%d)", phase, u.spawned,
                 u.hasSpawnInfo, u.skin);
        SampLog(line);
        loggedPhase = phase;
    }
    sampCrashConnected = u.connected;
    sampCrashSpawned = u.spawned;
    sampCrashHasSpawnInfo = u.hasSpawnInfo;
    sampCrashSpectating = u.spectating;
    sampCrashSkin = u.skin;
    sampCrashPhase = phase;
    sampCrashPlayerId = u.playerId;
    sampCrashPos[0] = u.pos[0];
    sampCrashPos[1] = u.pos[1];
    sampCrashPos[2] = u.pos[2];
    sampCrashHealth = u.health;

    bool wantPed = u.connected && !u.spectating && (u.spawned || u.hasSpawnInfo);
    bool justActivated = false;
    CPlayerPed *ped = CWorld::Players[0].pPed;
    if (wantPed)
    {
        if (ped == NULL)
        {
            ped = SampCreateLocalPed(u.skin);
            if (ped != NULL)
            {
                lastTeleport = 0;
                lastSkin = u.skinSerial;
                lastSpawn = u.spawnSerial;
            }
        }
        if (ped != NULL && !sampPedActive)
        {
            CPlayerPed::ReactivatePlayerPed(0);
            sampPedActive = true;
            justActivated = true;
            SampLog("activated local player ped");
        }
        if (ped != NULL)
        {
            if (u.teleportSerial != lastTeleport || (justActivated && u.hasSpawnInfo))
            {
                char line[192];
                CVector dest(u.pos[0], u.pos[1], u.pos[2]);
                bool wasDead = ped->m_nHealth <= 0.0f || ped->GetPedState() == PED_DEAD || !ped->IsAlive();
                if (wasDead)
                {
                    SampLog("local ped was dead; reviving it for the server respawn");
                    ped->m_nHealth = u.health < 1.0f ? 100.0f : u.health;
                    ped->m_nArmour = u.armour;
                    ped->SetIsVisible(true);
                    ped->m_nTimeOfDeath = 0;
                    ped->SetInitialState(false);
                    ped->SetPosition(dest);
                    ped->SetHeading(u.angle * 0.017453292519943295f);
                    snprintf(line, sizeof(line), "respawn local ped at %.2f,%.2f,%.2f heading %.1f (health %.0f)",
                             u.pos[0], u.pos[1], u.pos[2], u.angle, ped->m_nHealth);
                    SampLog(line);
                }
                else
                {
                    ped->SetPosition(dest);
                    ped->SetHeading(u.angle * 0.017453292519943295f);
                    ped->m_nHealth = u.health < 1.0f ? 1.0f : u.health;
                    ped->m_nArmour = u.armour;
                    snprintf(line, sizeof(line), "teleport local ped to %.2f,%.2f,%.2f heading %.1f", u.pos[0],
                             u.pos[1], u.pos[2], u.angle);
                    SampLog(line);
                }
                // Hold the ped at the spawn point until the ground collision
                // around it has streamed in; otherwise the player falls through
                // the unloaded world for a moment.
                sampSpawnHoldActive = true;
                sampSpawnHoldPos = dest;
                sampSpawnHoldUntilMs = SampMillis() + 1200;
                lastTeleport = u.teleportSerial;
            }
            if (sampSpawnHoldActive)
            {
                if (SampMillis() >= sampSpawnHoldUntilMs)
                    sampSpawnHoldActive = false;
                else
                {
                    ped->SetPosition(sampSpawnHoldPos);
                    ped->SetMoveSpeed(0.0f, 0.0f, 0.0f);
                }
            }
            if (u.skinSerial != lastSkin)
            {
                SampApplySkin(ped, u.skin);
                lastSkin = u.skinSerial;
            }
            if (u.interiorSerial != lastInterior)
            {
                CGame::currArea = u.interior;
                CStreaming::RemoveBuildingsNotInArea(u.interior);
                ped->SetAreaCode((uint8)u.interior);
                lastInterior = u.interiorSerial;
            }
            if (u.spawnSerial != lastSpawn && u.spawned)
            {
                lastSpawn = u.spawnSerial;
                ped->m_nHealth = 100.0f;
            }

            SampTickLocalFeatures(ped, u);

            if (u.wantedSerial != lastWantedSerial)
            {
                lastWantedSerial = u.wantedSerial;
                ped->GetPlayerWanted()->SetWantedLevelFromServer(u.wantedLevel);
                char line[128];
                snprintf(line, sizeof(line), "server wanted level -> %d", u.wantedLevel);
                SampLog(line);
            }

            int wantedLevel = (int)ped->GetWantedLevel();
            if (wantedLevel != lastWantedLevel)
            {
                char line[160];
                snprintf(line, sizeof(line), "wanted level: %d -> %d", lastWantedLevel, wantedLevel);
                SampLog(line);
                lastWantedLevel = wantedLevel;
            }
            int state = (int)ped->GetPedState();
            if (state != lastPedState)
            {
                char line[160];
                snprintf(line, sizeof(line), "local ped state: %d -> %d (health %.0f, alive %d)", lastPedState, state,
                         ped->m_nHealth, ped->IsAlive() ? 1 : 0);
                SampLog(line);
                lastPedState = state;
            }
            int alive = ped->IsAlive() ? 1 : 0;
            if (alive != lastAlive)
            {
                char line[160];
                snprintf(line, sizeof(line), "local player %s (health %.0f, wanted %d)", alive ? "is alive" : "died",
                         ped->m_nHealth, wantedLevel);
                SampLog(line);
                if (alive == 0 && lastAlive == 1 && u.spawned)
                {
                    int killerId = -1;
                    int deathWeapon = (int)ped->LastDamagedWeaponType;
                    if (ped->pLastDamageEntity != NULL && ped->pLastDamageEntity->GetIsTypePed())
                        killerId = SampFindPlayerIdForPed((CPed *)ped->pLastDamageEntity);
                    PortSampSendPlayerDeath(killerId, deathWeapon);
                }
                lastAlive = alive;
            }

            unsigned long long now = SampMillis();
            if (u.spawned && now - lastSync >= 50)
            {
                lastSync = now;
                int health = (int)(ped->m_nHealth + 0.5f);
                int armour = (int)(ped->m_nArmour + 0.5f);
                int weapon = (int)ped->GetWeapon()->GetWeaponType();
                CVehicle *localVehicle = FindPlayerVehicle(0);
                int serverVehicleId = SampFindVehicleServerId(localVehicle);
                int keys = 0, leftRight = 0, upDown = 0;
                if (localVehicle != NULL && serverVehicleId >= 0)
                {
                    bool passenger = localVehicle->pDriver != ped;
                    int seat = 0;
                    if (passenger)
                    {
                        for (int pi = 0; pi < MAX_PASSENGERS; ++pi)
                        {
                            if (localVehicle->pPassengers[pi] == ped)
                            {
                                seat = pi + 1;
                                break;
                            }
                        }
                        if (seat <= 0)
                            seat = 1;
                    }
                    if (sampLocalVehicleNotifyId != serverVehicleId || sampLocalVehicleNotifySeat != seat)
                    {
                        PortSampSendEnterVehicleNotify(serverVehicleId, passenger ? 1 : 0);
                        sampLocalVehicleNotifyId = serverVehicleId;
                        sampLocalVehicleNotifySeat = seat;
                    }
                    SampReadLocalSyncInput(1, &leftRight, &upDown, &keys);
                    if (passenger)
                    {
                        CVector pos = ped->GetPosition();
                        const float p[3] = {pos.x, pos.y, pos.z};
                        bool driveBy = (keys & 4) != 0 && weapon >= 22 && weapon <= 46;
                        PortSampSendPassengerSync(serverVehicleId, seat, p, health, armour, keys, leftRight, upDown,
                                                  weapon, driveBy ? 1 : 0);
                    }
                    else
                    {
                        CVector pos = localVehicle->GetPosition();
                        CVector &vel = localVehicle->GetMoveSpeed();
                        const float p[3] = {pos.x, pos.y, pos.z};
                        const float v[3] = {vel.x, vel.y, vel.z};
                        float heading = localVehicle->GetHeading();
                        float half = heading * 0.5f;
                        const float rot[4] = {cosf(half), 0.0f, 0.0f, -sinf(half)};
                        PortSampSendVehicleSync(serverVehicleId, p, rot, v, localVehicle->m_nHealth, health, armour,
                                                keys, leftRight, upDown, weapon,
                                                localVehicle->m_nVehicleFlags.bSirenOrAlarm ? 1 : 0, 0);
                    }
                }
                else
                {
                    if (localVehicle == NULL && sampLocalVehicleNotifyId >= 0)
                    {
                        PortSampSendExitVehicleNotify(sampLocalVehicleNotifyId);
                        sampLocalVehicleNotifyId = -1;
                        sampLocalVehicleNotifySeat = -1;
                    }
                    CVector pos = ped->GetPosition();
                    CVector &vel = ped->GetMoveSpeed();
                    const float p[3] = {pos.x, pos.y, pos.z};
                    const float v[3] = {vel.x, vel.y, vel.z};
                    SampReadLocalSyncInput(0, &leftRight, &upDown, &keys);
                    int special = ped->m_nPedFlags.bIsDucking ? 1 : 0;
                    PortSampSendOnFootSync(p, ped->GetHeading() * 57.29577951308232f, health, armour, v, keys,
                                           leftRight, upDown, weapon, special);
                }
            }
            if (now - lastDiag >= 2000)
            {
                lastDiag = now;
                CVector dpos = ped->GetPosition();
                char line[320];
                snprintf(line, sizeof(line),
                         "diag: model=%d rw=%p health=%.0f armour=%.0f pedState=%d alive=%d wanted=%d pos=%.2f,%.2f,%.2f active=%d skin=%d connected=%d spawned=%d",
                         (int)ped->m_nModelIndex, (void *)ped->GetRwObject(), ped->m_nHealth, ped->m_nArmour, state,
                         alive, wantedLevel, dpos.x, dpos.y, dpos.z, sampPedActive ? 1 : 0, u.skin, u.connected,
                         u.spawned);
                SampLog(line);
            }
        }
    }
    else if (sampPedActive && ped != NULL)
    {
        // Keep the ped allocated: the game loop always needs a local player
        // (wanted level, streaming, camera). Hide it until the server sets it.
        CPlayerPed::DeactivatePlayerPed(0);
        sampPedActive = false;
        lastWantedSerial = 0;
        lastTeleport = 0;
        lastSkin = 0;
        lastPedState = -1;
        lastAlive = -1;
        SampLog("deactivated local player ped");
    }

    if (u.cameraSerial != lastCamera)
    {
        lastCamera = u.cameraSerial;
        if (u.cameraMode == 1)
        {
            TheCamera.SetCamPositionForFixedMode(CVector(u.cameraPos[0], u.cameraPos[1], u.cameraPos[2]),
                                                 CVector(0.0f, 0.0f, 1.0f));
            TheCamera.TakeControlNoEntity(CVector(u.cameraLookAt[0], u.cameraLookAt[1], u.cameraLookAt[2]),
                                          u.cameraCut ? 2 : 0, 1);
        }
        else if (u.cameraMode == 2)
        {
            TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();
        }
    }
    if (u.timeSerial != lastTime && u.timeSerial != 0)
    {
        lastTime = u.timeSerial;
        CClock::SetGameClock((uint8)u.hour, (uint8)u.minute, 0);
    }
    if (u.weatherSerial != lastWeather && u.weatherSerial != 0)
    {
        lastWeather = u.weatherSerial;
        CWeather::ForceWeatherNow((int16)u.weather);
    }
    if (u.connected)
    {
        unsigned long long nowMs = SampMillis();
        SampTickRemoteVehicles(nowMs);
        SampTickRemote(nowMs);
        SampTickRemotePeds(false, nowMs);
    }
}
#endif  // GTASA_PORT_SAMP

// Server-driven remote peds use a playback speed that matches their real
// movement speed. Return 0 for all other peds so normal game code is unchanged.
extern "C" float PortSampGetPedAnimSpeed(void *ped)
{
#ifdef GTASA_PORT_SAMP
    for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
    {
        if (sampPlayers[i] == ped && sampPlayerAnimSpeed[i] > 0.01f)
            return sampPlayerAnimSpeed[i];
    }
#endif
    (void)ped;
    return 0.0f;
}

// Remote SA-MP players and NPCs are controlled by the server. Local AI event
// responses must not run on them; damage responses stay on for car hits.
extern "C" int PortSampIsRemotePed(const void *ped)
{
#ifdef GTASA_PORT_SAMP
    if (ped != NULL)
    {
        for (int i = 0; i < SAMP_MAX_PLAYERS; ++i)
        {
            if (sampPlayers[i] == ped)
                return 1;
        }
        for (int i = 0; i < SAMP_MAX_ACTORS; ++i)
        {
            if (sampActors[i] == ped)
                return 1;
        }
    }
#else
    (void)ped;
#endif
    return 0;
}

// ---- osw.cpp's globals that other units read (osw.h, win.h) ----

extern "C" {
char **arrayOfVideomode;
D3DGAMMARAMP gammaTable;
D3DGAMMARAMP savedGamma;
}
RwBool dontCreateVideoPlayer;
IUnknown *videoFilter;
IVideoWindow *videoWindow;
IMediaEventEx *mediaEvent;
IMediaControl *mediaControl;
IUnknown *graphBuilder;
bool8 bGammaSaved;
int32 PC_Scratch[4096];
uint32 gGameState;
psGlobalType PsGlobal;
RwUInt32 dwTotalVideoMemory = 256u << 20;  // what GetVideoModeStringArray_ weighs a mode against
RwBool bWindowActive;
RwBool bRWInitialised;
RwBool videoModeNotSelected = TRUE;
RwBool ForegroundApp = TRUE;
static RwBool windowMinimised;
static RwInt32 GcurSelVM = -1;
static RwInt32 nVideoModeListSubSystem = -1;
RwMemoryFunctions memFuncs = {CMemoryMgr::Malloc, CMemoryMgr::Free, CMemoryMgr::Realloc, CMemoryMgr::Calloc};
CGamma gamma;
CJoySticks AllValidWinJoys;
float padY1;
float padX1;
float padY2;
float padX2;

#define PSDINPUT ((LPDIRECTINPUT8A)PSGLOBAL(m_field18))
#define PSMOUSE ((LPDIRECTINPUTDEVICE8A)PSGLOBAL(m_field1c))

CGamma::CGamma() {}
CGamma::~CGamma() {}

// osw.cpp's, on the renderer's D3D9 device (stubs/render_null.cpp): the GL ES 2 renderer's takes a gamma ramp, which
// its swap applies (docs/linux-port.md#gamma); the null renderer has no device, as an adapter with no gamma caps
void CGamma::init()
{
    m_field0 = 1;
    m_field4 = 0.5f;
    m_field8 = -1000.0f;
    m_fieldc = 1000.0f;

    // PC D3D9: GetDeviceCaps' D3DCAPS2_FULLSCREENGAMMA and D3DCAPS2_CANCALIBRATEGAMMA, and RwD3D9GetCaps' DeclTypes
    // without D3DDTCAPS_DEC3N: RWMBR has no packed normals to drop
    int count = RwD3D9GetCurrentD3DDevice() != NULL ? 1 : 0;

    if (!count)
    {
        m_field0 = count;
    }
}

void CGamma::setGamma(float fGamma, bool bApply)
{
    fGamma *= 0.7f;

    if (m_field0)
    {
        m_fieldc = fGamma;

        if (fGamma != m_field8)
        {
            m_field8 = fGamma;
        }
        else if (!bApply)
        {
            return;
        }

        IDirect3DDevice9 *device = (IDirect3DDevice9 *)RwD3D9GetCurrentD3DDevice();

        if (device)
        {
            float exponent = 1.0f - fGamma + 0.2f;

            if (!bGammaSaved)
            {
                bGammaSaved = true;
                ((IDirect3DDevice9 *)RwD3D9GetCurrentD3DDevice())->GetGammaRamp(0, &savedGamma);
            }

            for (int i = 0; i < 256; i++)
            {
                WORD value = (WORD)(pow((i + 1) * (1.0f / 256.0f), exponent) * 65535.0);

                gammaTable.blue[i] = value;
                gammaTable.green[i] = value;
                gammaTable.red[i] = value;
            }

            device->SetGammaRamp(0, D3DSGR_CALIBRATE, &gammaTable);
        }
    }
}

void CJoySticks::ClearJoyInfo(int JoyNumber)
{
    JoyStickNum[JoyNumber].wDeviceID = 0;
    JoyStickNum[JoyNumber].bJoyAttachedToPort = false;
    JoyStickNum[JoyNumber].bZAxisPresent = false;
    JoyStickNum[JoyNumber].bZRotPresent = false;
}

CJoySticks::CJoySticks()
{
    for (int JoyNumber = 0; JoyNumber < 2; JoyNumber++)
        ClearJoyInfo(JoyNumber);
}

// ---- the user's folders: "GTA San Andreas User Files" is the port's user folder (paths.cpp) ----

char *InitUserDirectories()
{
    static char gUserFilesDir[256];
    static char gGalleryDir[256];
    static char gUserTracksDir[256];
    snprintf(gUserFilesDir, sizeof(gUserFilesDir), "%s", PortGameUserDirectory());
    snprintf(gGalleryDir, sizeof(gGalleryDir), "%s/Gallery", gUserFilesDir);
    snprintf(gUserTracksDir, sizeof(gUserTracksDir), "%s/User Tracks", gUserFilesDir);
    mkdir(gGalleryDir, 0755);
    mkdir(gUserTracksDir, 0755);
    return gUserFilesDir;
}

// osw.cpp's registry helpers, on settings.ini's [GTA:San Andreas] (the frame limit's FrameLimit under GTA_FIXES, #4932)
LONG ReadRegistryValue(const char *name, void *data, DWORD *type, DWORD size)
{
    if (!PortSettingsGetString("GTA:San Andreas", name, (char *)data, size))
        return -1;
    if (type)
        *type = 1;  // REG_SZ
    return 0;
}

LONG WriteRegistryString(const char *name, const char *value)
{
    PortSettingsSetString("GTA:San Andreas", name, value);
    return 0;
}

LONG WriteRegistryDword(const char *name, DWORD value)
{
    PortSettingsSetInt("GTA:San Andreas", name, (int)value);
    return 0;
}

// ---- skeleton/platform.h ----

void psWindowSetText(const RwChar *text) { PortWindowSetTitle(text); }
void psErrorMessage(const RwChar *message) { PortWindowMessageBox(true, RsGlobal.appName, message); }
void psWarningMessage(const RwChar *message) { PortWindowMessageBox(false, RsGlobal.appName, message); }

RwBool psCameraBeginUpdate(RwCamera *pCamera)
{
    if (!RwCameraBeginUpdate(Scene.camera)) {
        RsEventHandler(rsACTIVATE, (void *)FALSE);
        return FALSE;
    }
    return TRUE;
}

#if defined(GTA_FIXES)
int32 GetFrameLimit();  // Frontend_PC.cpp's: the menu's frame limit, 0 uncapped (#4932)

// osw.cpp's WaitForFrameLimit (#4932, GTA_FIXES), on CLOCK_MONOTONIC: each frame starts 1000 / limit ms after the one
// before, sleeping to the last millisecond or two and spinning through those; a frame late by more than a frame
// starts the count again; uncapped, no wait; a replay's playback or a beat keeps PC's 30 at most
static void WaitForFrameLimit()
{
    static unsigned long long next;
    int32 limit = GetFrameLimit();

    if ((limit == 0 || limit > RsGlobal.maxFPS) &&
        (CReplay::Mode == REPLAY_MODE_PLAYBACK || AudioEngine.IsBeatInfoPresent()))
        limit = RsGlobal.maxFPS;
    if (limit <= 0) {
        next = 0;
        return;
    }
    unsigned long long period = 1000000000ull / limit;
    unsigned long long now = PortNanoseconds();
    if (next == 0 || (long long)(now - next) > (long long)period)
        next = now;
    for (;;) {
        now = PortNanoseconds();
        long long left = (long long)(next - now);
        if (left <= 0)
            break;
        if (left >= 2000000)
            usleep((useconds_t)((left - 1000000) / 1000));
    }
    next += period;
}
#endif

void psCameraShowRaster(RwCamera *camera)
{
    // the port's: the window system's events read at a frame's present if none were for 100 ms. PC's title fades and
    // loading screens (CLoadingScreen's, GS_START_UP's ten seconds and more at vsync) draw with no message loop, and
    // a Wayland compositor calls a window that doesn't answer its pings for a few seconds not responding (#4742);
    // what was read waits in SDL's queue for MessageLoop, as Windows' messages wait for PeekMessage
    PortWindowKeepAlive("a frame's present");
    PortHangBeat();
#if defined(GTA_FIXES)
    // the limit is kept by WaitForFrameLimit (#4932): vsync only for the loading screens, as with PC's limiter off
    if (CLoadingScreen::IsActive())
#else
    if (FrontEndMenuManager.m_PrefsFrameLimiter || CLoadingScreen::IsActive())
#endif
        RwCameraShowRaster(camera, PSGLOBAL(m_field0), rwRASTERFLIPWAITVSYNC);
    else
        RwCameraShowRaster(camera, PSGLOBAL(m_field0), 0);
}

RwUInt32 psTimer() { return GetTickCount(); }

// PC's (osw.cpp) reads the D3D9 front buffer into a 32-bit image. Here it's the camera raster's, through RenderWare
// (the driver's camera lock reads the back buffer, as D3D9's X8R8G8B8, #4579); the null renderer has none (NULL, as
// before: the gallery's JPegCompressScreen and RwGrabScreen need an image)
RwImage *psGrabScreen(RwCamera *camera)
{
    RwRaster *raster = camera ? RwCameraGetRaster(camera) : NULL;
    RwImage *image;

    if (raster == NULL || RwRasterGetWidth(raster) <= 0 || RwRasterGetHeight(raster) <= 0)
        return NULL;
    image = RwImageCreate(RwRasterGetWidth(raster), RwRasterGetHeight(raster), 32);
    if (image == NULL)
        return NULL;
    RwImageAllocatePixels(image);
    if (!RwImageSetFromRaster(image, raster)) {
        RwImageDestroy(image);
        return NULL;
    }
    return image;
}

void psMouseSetVisibility(RwBool visible) { PortWindowShowCursor(visible != FALSE); }

void psMouseSetPos(RwV2d *pos)
{
    PortWindowWarpMouse((int)pos->x, (int)pos->y);
    PSGLOBAL(lastMousePos).x = (RwReal)(LONG)pos->x;
    PSGLOBAL(lastMousePos).y = (RwReal)(LONG)pos->y;
}

RwChar *psPathnameCreate(const RwChar *srcBuffer)
{
    // the game's paths keep Windows' separator: the file calls resolve it (win32.cpp)
    RwChar *dstBuffer = (RwChar *)CMemoryMgr::Malloc(rwstrlen(srcBuffer) + 1, 0);
    if (dstBuffer) {
        RwChar *charToConvert;
        rwstrcpy(dstBuffer, srcBuffer);
        while ((charToConvert = rwstrchr(dstBuffer, '/')))
            *charToConvert = '\\';
    }
    return dstBuffer;
}

void psPathnameDestroy(RwChar *buffer)
{
    if (buffer)
        RwFree(buffer);
}

RwChar psPathGetSeparator() { return '\\'; }
RwMemoryFunctions *psGetMemoryFunctions() { return &memFuncs; }
RwBool psInstallFileSystem() { return TRUE; }
RwBool psNativeTextureSupport() { return RwD3D9DeviceSupportsDXTTexture(); }
void psTerminate() {}
RwBool psAlwaysOnTop(RwBool) { return TRUE; }

// InitialiseLanguage: the locale's language where Windows' gives the user's and the keyboard layout's
static void InitialiseLanguage()
{
    const char *names[] = {getenv("LC_ALL"), getenv("LC_MESSAGES"), getenv("LANG")};
    const char *locale = "";
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (names[i] && *names[i]) {
            locale = names[i];
            break;
        }
    }
    LANGUAGE keyboard = LANGUAGE_ENGLISH;
    if (!strncmp(locale, "fr", 2))
        keyboard = LANGUAGE_FRENCH;
    else if (!strncmp(locale, "de", 2))
        keyboard = LANGUAGE_GERMAN;
    else if (!strncmp(locale, "it", 2))
        keyboard = LANGUAGE_ITALIAN;
    else if (!strncmp(locale, "es", 2))
        keyboard = LANGUAGE_SPANISH;
    // Windows' LANG_ codes, which the movies' choice reads (LANG_FRENCH 0x0c, LANG_GERMAN 0x07, else LANG_ENGLISH 9)
    FrontEndMenuManager.OS_Language = keyboard == LANGUAGE_FRENCH ? 0x0c : keyboard == LANGUAGE_GERMAN ? 0x07 : 0x09;
    FrontEndMenuManager.m_PrefsKeyboardLanguage = keyboard;
    FrontEndMenuManager.m_PrefsLanguage = keyboard == LANGUAGE_SPANISH ? LANGUAGE_SPANISH : LANGUAGE_ENGLISH;
    TheText.Unload(false);
    TheText.Load(false);
}

RwBool psInitialize()
{
    PsGlobal.lastMousePos.y = 0.0f;
    PsGlobal.lastMousePos.x = 0.0f;
    PsGlobal.fullScreen = FALSE;
    PsGlobal.m_field18 = NULL;
    PsGlobal.m_field1c = NULL;
    PsGlobal.m_field20 = NULL;
    PsGlobal.m_field24 = NULL;
    RsGlobal.ps = &PsGlobal;

    CFileMgr::Initialise();
    C_PcSave::SetSaveDirectory(InitUserDirectories());
    InitialiseLanguage();

    gGameState = GS_START_UP;

    FrontEndMenuManager.LoadSettings();
    TheText.Unload(false);
    return TRUE;
}

// ---- video modes ----

RwInt32 j__RwEngineGetNumVideoModes() { return RwEngineGetNumVideoModes(); }

static RwBool FreeVideoModeList()
{
    RwInt32 numModes = RwEngineGetNumVideoModes();
    if (arrayOfVideomode) {
        for (RwInt32 i = 0; i < numModes; i++)
            RwFree(arrayOfVideomode[i]);
        RwFree(arrayOfVideomode);
        arrayOfVideomode = NULL;
    }
    return TRUE;
}

extern "C" char **GetVideoModeStringArray_()
{
    RwVideoMode vm;
    if (arrayOfVideomode) {
        if (nVideoModeListSubSystem == RwEngineGetCurrentSubSystem())
            return arrayOfVideomode;
        FreeVideoModeList();
    }
    nVideoModeListSubSystem = RwEngineGetCurrentSubSystem();
    RwInt32 numModes = RwEngineGetNumVideoModes();
    arrayOfVideomode = (char **)CMemoryMgr::Calloc(numModes, sizeof(char *), 0);
    for (RwInt32 i = 0; i < numModes; i++) {
        RwEngineGetVideoModeInfo(&vm, i);
        // PC lists 4:3, 5:4 and 16:10 modes only; the port lists every full-screen mode of 640x480 and up
        if ((vm.flags & rwVIDEOMODEEXCLUSIVE) && vm.width >= 640 && vm.height >= 480) {
            char *text = (char *)CMemoryMgr::Calloc(100, 1, 0);
            arrayOfVideomode[i] = text;
            rwsprintf(text, "%lu X %lu X %lu", (unsigned long)vm.width, (unsigned long)vm.height,
                      (unsigned long)vm.depth);
        } else
            arrayOfVideomode[i] = NULL;
    }
    return arrayOfVideomode;
}

// PC's RwD3D9ChangeVideoMode resizes the window with SetWindowPos, whose WM_SIZE (sent at once) resizes the camera
// (rsCAMERASIZE) to the mode's size before SetupBackBufferVertex sizes the post effects' front buffer from it. SDL's
// resize comes at the next message loop, and never while full screen, so the camera's resize is done here, as the
// WM_SIZE would; a windowed resize event of the same size then changes nothing. Without it the front buffer kept the
// old mode's size under a larger camera (#4637)
extern "C" void CSettings__SetCurrentVideoMode(RwInt32 Mode)
{
    RwD3D9ChangeVideoMode(Mode);
    RwVideoMode vm;
    if (bRWInitialised && RwEngineGetVideoModeInfo(&vm, RwEngineGetCurrentVideoMode())) {
        RwRect rect = {0, 0, vm.width, vm.height};
        RsEventHandler(rsCAMERASIZE, &rect);
    }
#if defined(GTA_FIXES)
    // Fix from SilentPatch (MIT, by Silent): the heat haze is set up again for the new resolution. PC sets up the post
    // effects before the screen's new size is in RsGlobal, and HeatHazeFXInit, which sizes the haze's scan and render
    // squares by the HUD scale, does nothing while the haze's type is the one it last set up, so after a change of
    // resolution the haze kept the old one's sizes. Here the size comes first and the type is forgotten
    RsGlobal.screenWidth = RwRasterGetWidth(RwCameraGetRaster(Scene.camera));
    RsGlobal.screenHeight = RwRasterGetHeight(RwCameraGetRaster(Scene.camera));
    CPostEffects::m_HeatHazeFXTypeLast = -1;
    CPostEffects::SetupBackBufferVertex();
#else
    CPostEffects::SetupBackBufferVertex();
    RsGlobal.screenWidth = RwRasterGetWidth(RwCameraGetRaster(Scene.camera));
    RsGlobal.screenHeight = RwRasterGetHeight(RwCameraGetRaster(Scene.camera));
#endif
}

RwUInt8 isCurrentModeFullscreen()
{
    RwVideoMode vm;
    RwEngineGetVideoModeInfo(&vm, GcurSelVM);
    return (vm.flags & rwVIDEOMODEEXCLUSIVE) != 0;
}

// osw.cpp's single-monitor path: the front end's resolution if it's a mode, else the first 800x600x32 one
// ---- the start-up selection window (#4686) ----
//
// PC's psSelectDevice shows its device selection dialog (resource 104) only when there's more than one adapter; the
// non-matching builds show it on every start, with the renderer as a third choice. Here it comes before the game's
// window opens, as the window is made for the renderer (GL or Vulkan): PortSelectDevice, from main. The choices are
// saved where osw.cpp keeps its registry values (settings.ini's [GTA:San Andreas]: Renderer, Display), and the mode
// is the menu's resolution (gta_sa.set's, FrontEndMenuManager.m_PrefsResolution), so the next start offers them again.

// stubs/render_null.cpp: the render queue's backends linked in (rq/RQBackend.h, #4685)
bool PortRenderBackendLinked(const char *name);
bool PortRenderBackendSelect(const char *name);

namespace {

// the renderers the Linux port offers (no D3D9: user, 2026-12-01), by the render queue backend's name
const struct
{
    const char *backend;
    const char *label;
} rendererOptions[] = {
#if defined(__APPLE__)
    // macOS: Metal's (#4680); it has no GL ES, and Vulkan only through MoltenVK
    {"metal", "Metal"},
#else
    {"gles2", "OpenGL"},
    {"vulkan", "Vulkan"},
#endif
};

const char SETTINGS_SECTION[] = "GTA:San Andreas";

// the dialog's mode, or -1 when it didn't run: psSelectDevice takes it
RwInt32 dialogMode = -1;
// psSelectDevice changed the menu's resolution to the dialog's: gta_sa.set is saved once WinMain has read the controls
// back from it, since SaveSettings writes the controls too and before that they're still the defaults
bool dialogModeToSave;

// a display's modes, labelled as Resolutions (osw.cpp) labels PC's, with the menu's resolution selected (else 800x600)
void ListDialogModes(PortSelectionDialog *dialog)
{
    PortVideoMode modes[PortSelectionDialog::MAX_ITEMS];
    dialog->numModes = PortWindowGetVideoModes(modes, PortSelectionDialog::MAX_ITEMS);
    dialog->mode = 0;
    for (int i = 0; i < dialog->numModes; i++) {
        float aspect = (float)modes[i].height / modes[i].width;
        const char *kind = aspect == 0.75f || aspect == 0.8f                                 ? " (FULLSCREEN)"
                           : aspect == 0.6f || aspect == 0.625f || aspect == 0.5625f ? " (WIDESCREEN)"
                                                                                       : "";
        snprintf(dialog->modes[i].label, sizeof(dialog->modes[i].label), "%d x %d x %d%s", modes[i].width,
                 modes[i].height, modes[i].depth, kind);
        dialog->modes[i].enabled = true;
        if (modes[i].width == 800 && modes[i].height == 600 && dialog->mode == 0)
            dialog->mode = i;
    }
    if (FrontEndMenuManager.m_PrefsResolutionDisp > 0 && FrontEndMenuManager.m_PrefsResolutionDisp < dialog->numModes)
        dialog->mode = FrontEndMenuManager.m_PrefsResolutionDisp;
}

}  // namespace

// From main, before the game's window: the display, the mode and the renderer, from the window or (headless, one
// renderer as on macOS, or $GTASA_PORT_SELECT=skip) the saved ones. $GTASA_RENDERER names a renderer to select first
// ("gles2", "vulkan"). False for EXIT
bool PortSelectDevice()
{
    static PortSelectionDialog dialog;
    memset(&dialog, 0, sizeof(dialog));
    dialog.listModes = ListDialogModes;

    int display = 0;
    PortSettingsGetInt(SETTINGS_SECTION, "Display", &display);
    dialog.numDisplays = PortWindowGetNumDisplays();
    if (dialog.numDisplays > PortSelectionDialog::MAX_ITEMS)
        dialog.numDisplays = PortSelectionDialog::MAX_ITEMS;
    for (int i = 0; i < dialog.numDisplays; i++) {
        PortWindowGetDisplayName(i, dialog.displays[i].label, sizeof(dialog.displays[i].label));
        dialog.displays[i].enabled = true;
    }
    dialog.display = display >= 0 && display < dialog.numDisplays ? display : 0;
    PortWindowSetDisplay(dialog.display);
    ListDialogModes(&dialog);

    // the launcher's resolution ($GTASA_PORT_VIDEOMODE, "WxH", set by the Android app) picks the mode of that size;
    // without one, an Android build takes the display's largest mode, so the game fills the phone instead of starting
    // at PC's 800x600 in a box on a 20:9 screen
    {
        PortVideoMode modes[PortSelectionDialog::MAX_ITEMS];
        int modeCount = PortWindowGetVideoModes(modes, PortSelectionDialog::MAX_ITEMS);
        const char *wanted = getenv("GTASA_PORT_VIDEOMODE");
        bool found = false;
        if (wanted && *wanted) {
            int width = 0, height = 0;
            if (sscanf(wanted, "%dx%d", &width, &height) == 2) {
                for (int i = 0; i < modeCount && i < dialog.numModes; i++)
                    if (modes[i].width == width && modes[i].height == height) {
                        dialog.mode = i;
                        found = true;
                        break;
                    }
            }
            if (!found)
                fprintf(stderr, "selection: no %s in the display's modes\n", wanted);
        }
#if defined(__ANDROID__)
        if (!found && dialog.numModes > 0)
            dialog.mode = dialog.numModes - 1;
#endif
    }

    char saved[32] = "";
    PortSettingsGetString(SETTINGS_SECTION, "Renderer", saved, sizeof(saved));
    if (getenv("GTASA_RENDERER"))
        snprintf(saved, sizeof(saved), "%s", getenv("GTASA_RENDERER"));
    dialog.renderer = -1;
    dialog.numRenderers = sizeof(rendererOptions) / sizeof(rendererOptions[0]);
    int linkedRenderers = 0;
    for (int i = 0; i < dialog.numRenderers; i++) {
        PortSelectionItem &item = dialog.renderers[i];
        item.enabled = PortRenderBackendLinked(rendererOptions[i].backend);
        if (item.enabled)
            linkedRenderers++;
        snprintf(item.label, sizeof(item.label), "%s%s", rendererOptions[i].label,
                 item.enabled ? "" : " (not in this build)");
        if (item.enabled && (dialog.renderer < 0 || strcmp(saved, rendererOptions[i].backend) == 0))
            dialog.renderer = i;
    }

    // what the last start's renderer said (#4745), or that it never finished starting: RendererStarting still names
    // it, so it stopped the game (a crash in its driver, say)
    PortSettingsGetString(SETTINGS_SECTION, "RendererNote", dialog.note, sizeof(dialog.note));
    char starting[32] = "";
    PortSettingsGetString(SETTINGS_SECTION, "RendererStarting", starting, sizeof(starting));
    for (int i = 0; i < dialog.numRenderers; i++)
        if (strcmp(starting, rendererOptions[i].backend) == 0)
            snprintf(dialog.note, sizeof(dialog.note), "%s stopped the game while starting (a crash in its driver?)",
                     rendererOptions[i].label);

    // a build with one renderer has nothing to choose: macOS, whose only one is Metal, starts directly (user,
    // 2026-12-04, #4682), with the choices the window would have preselected: the saved display, the menu's resolution
    // (gta_sa.set's) else 800x600, full screen on the desktop as every mode is. The menu's Display Setup still changes
    // them. Linux and Windows, with several renderers, keep the window
    const char *select = getenv("GTASA_PORT_SELECT");
    bool skip = (select && strcmp(select, "skip") == 0) || linkedRenderers <= 1;
    if (!skip) {
        // the window waits for the user, which the hang watchdog doesn't count
        PortHangWaitForUser(true);
        bool chosen = PortWindowSelectionDialog(&dialog);
        PortHangWaitForUser(false);
        if (!chosen)
            return false;
    } else if (linkedRenderers <= 1 && getenv("GTASA_PORT_TRACE")) {
        fprintf(stderr, "selection: one renderer linked, no window\n");
    }

    PortSettingsSetInt(SETTINGS_SECTION, "Display", dialog.display);
    PortWindowSetDisplay(dialog.display);
    dialogMode = dialog.numModes > 0 ? dialog.mode : -1;
    if (dialog.renderer >= 0) {
        PortSettingsSetString(SETTINGS_SECTION, "Renderer", rendererOptions[dialog.renderer].backend);
        PortRenderBackendSelect(rendererOptions[dialog.renderer].backend);
    }
    // until the renderer started or said why not (PortRendererStarted, PortRendererStartFailed)
    PortSettingsSetString(SETTINGS_SECTION, "RendererStarting", PortRenderSelected());
    if (getenv("GTASA_PORT_TRACE"))
        fprintf(stderr, "selection: display %d, mode %d, renderer %s\n", dialog.display, dialogMode,
                dialog.renderer >= 0 ? rendererOptions[dialog.renderer].backend : "none");
    return true;
}

// ---- the renderer's start, said (#4745) ----

// The renderer didn't start: what failed, on stderr and in a message box (no black window), with the diagnostics line;
// the game then ends. No other renderer is taken in its place (user, 2026-12-01): the reason is kept for the next
// start's selection window (settings.ini's RendererNote), where the saved renderer stays chosen and the player picks
static void PortRendererStartFailed(const char *why)
{
    PortDiagnosticsPrintLine();
    const char *renderer = strcmp(PortRenderSelected(), "vulkan") == 0  ? "Vulkan"
                           : strcmp(PortRenderSelected(), "metal") == 0 ? "Metal"
                                                                        : "OpenGL";
    char note[256];
    snprintf(note, sizeof(note), "%s didn't start: %s", renderer, why && *why ? why : "(no reason given)");
    PortSettingsSetString(SETTINGS_SECTION, "RendererNote", note);
    PortSettingsSetString(SETTINGS_SECTION, "RendererStarting", "");
    char text[2048];
    snprintf(text, sizeof(text),
             "The %s renderer could not start.\n\n%s\n\nThe graphics drivers for this %d-bit build may be missing "
             "(docs/linux-port.md, Troubleshooting). `gta_sa --diagnose` prints a full report of the system's OpenGL "
             "and Vulkan.",
             renderer, why && *why ? why : "(no reason given)", (int)sizeof(void *) * 8);
    PortWindowMessageBox(true, "GTA: San Andreas", text);
}

// The renderer started: the diagnostics line, and what the selection window says next time (settings.ini's
// RendererNote): that GL ran in software; nothing once the chosen one runs on a GPU
static void PortRendererStarted()
{
    PortDiagnosticsPrintLine();
    char note[256] = "";
    if (strcmp(PortRenderSelected(), "gles2") == 0 && PortDiagnosticsSoftwareGL())
        snprintf(note, sizeof(note), "OpenGL ran in software (%s): no GPU driver?", PortDiagnosticsSoftwareGL());
    PortSettingsSetString(SETTINGS_SECTION, "RendererNote", note);
    PortSettingsSetString(SETTINGS_SECTION, "RendererStarting", "");
}

RwBool psSelectDevice()
{
    RwVideoMode vm;
    if (!RwEngineGetNumSubSystems() || !RwEngineSetSubSystem(RwEngineGetCurrentSubSystem()))
        return FALSE;

    char **modes = GetVideoModeStringArray_();
    RwInt32 numModes = RwEngineGetNumVideoModes();
    if (dialogMode >= 0 && dialogMode < numModes) {
        // the selection window's (#4686), which the menu's resolution then keeps (gta_sa.set)
        GcurSelVM = dialogMode;
        if (FrontEndMenuManager.m_PrefsResolution != dialogMode || FrontEndMenuManager.m_PrefsResolutionDisp != dialogMode) {
            FrontEndMenuManager.m_PrefsResolution = FrontEndMenuManager.m_PrefsResolutionDisp = dialogMode;
            dialogModeToSave = true;
        }
    } else if (FrontEndMenuManager.m_PrefsResolutionDisp > 0 && FrontEndMenuManager.m_PrefsResolutionDisp < numModes &&
        modes[FrontEndMenuManager.m_PrefsResolutionDisp]) {
        FrontEndMenuManager.m_PrefsResolution = FrontEndMenuManager.m_PrefsResolutionDisp;
        GcurSelVM = FrontEndMenuManager.m_PrefsResolutionDisp;
    } else {
        GcurSelVM = -1;
        for (RwInt32 i = 0; i < numModes && GcurSelVM < 0; i++) {
            RwEngineGetVideoModeInfo(&vm, i);
            if (vm.width == 800 && vm.height == 600 && vm.depth == 32 && (vm.flags & rwVIDEOMODEEXCLUSIVE))
                GcurSelVM = i;
        }
        if (GcurSelVM < 0) {
            PortWindowMessageBox(true, "GTA: San Andreas", "Cannot find 800x600x32 video mode");
            return FALSE;
        }
    }
    RwEngineGetVideoModeInfo(&vm, GcurSelVM);
    FrontEndMenuManager.CurrentOption = 0;
    if (!RwEngineSetVideoMode(GcurSelVM))
        return FALSE;
    if (vm.flags & rwVIDEOMODEEXCLUSIVE) {
        RsGlobal.screenWidth = vm.width;
        RsGlobal.screenHeight = vm.height;
        PSGLOBAL(fullScreen) = TRUE;
    }
    RwD3D9EngineSetMultiSamplingLevels(FrontEndMenuManager.m_PrefsAntiAliasing);
    return TRUE;
}

// ---- the movies: osw.cpp's player as it is, on movie/dshow_ffmpeg.cpp's DirectShow ----

RwCamera *PortMainCamera() { return Scene.camera; }

void videoPlayerWaitState(OAFilterState state)
{
    OAFilterState current;

    do
    {
        mediaControl->GetState(10, &current);
    } while (state != current);
}

HRESULT videoPlayerEvent()
{
    long code;
    LONG_PTR param1;
    LONG_PTR param2;
    HRESULT hr = S_OK;

    while (SUCCEEDED(mediaEvent->GetEvent(&code, &param1, &param2, 0)))
    {
        hr = mediaEvent->FreeEventParams(code, param1, param2);

        if (code == EC_COMPLETE)
        {
            switch (gGameState)
            {
            case GS_LOGO_MPEG:
                gGameState = GS_INIT_INTRO_MPEG;
                break;

            case GS_INTRO_MPEG:
                gGameState = GS_INIT_ONCE;
                break;
            }

            mediaEvent->SetNotifyWindow(NULL, 0, 0);
        }
    }

    return hr;
}

HRESULT videoPlayerShow()
{
    RECT rect;
    HRESULT hr;

    GetClientRect((HWND)PSGLOBAL(m_field0), &rect);

    hr = videoWindow->SetWindowPosition(rect.left, rect.top, rect.right, rect.bottom);

    if (SUCCEEDED(hr))
    {
        hr = videoWindow->put_MessageDrain((OAHWND)PSGLOBAL(m_field0));
        SetFocus((HWND)PSGLOBAL(m_field0));
    }

    return hr;
}

void ReleaseVideoPlayer()
{
    if (mediaEvent)
    {
        mediaEvent->Release();
    }

    mediaEvent = NULL;

    if (videoFilter)
    {
        videoFilter->Release();
    }

    videoFilter = NULL;

    if (mediaControl)
    {
        mediaControl->Release();
    }

    mediaControl = NULL;

    if (videoWindow)
    {
        videoWindow->Release();
    }

    videoWindow = NULL;

    if (graphBuilder)
    {
        graphBuilder->Release();
    }

    graphBuilder = NULL;
}

void StopVideoPlayer()
{
    if (mediaControl)
    {
        mediaControl->Stop();
    }

    ReleaseVideoPlayer();
}

void CreateVideoPlayer(int cmdShow, const char *file)
{
    WCHAR wideFile[256];
    HRESULT hr;

    UpdateWindow((HWND)PSGLOBAL(m_field0));

    MultiByteToWideChar(CP_ACP, 0, file, -1, wideFile, 255);

    hr = CoInitialize(NULL);

    if (FAILED(hr))
    {
        return;
    }

    hr = CoCreateInstance(CLSID_FilterGraph, NULL, CLSCTX_INPROC, IID_IGraphBuilder, (void **)&graphBuilder);

    if (FAILED(hr))
    {
        return;
    }

    // osw.cpp calls RenderFile through a slot table of its own (IGraphBuilderSlots), for the original's vtable offset
    hr = ((IGraphBuilder *)graphBuilder)->RenderFile(wideFile, NULL);

    if (FAILED(hr))
    {
        return;
    }

    hr = graphBuilder->QueryInterface(IID_IMediaControl, (void **)&mediaControl);

    if (FAILED(hr))
    {
        return;
    }

    hr = graphBuilder->QueryInterface(IID_IMediaEventEx, (void **)&mediaEvent);

    if (FAILED(hr))
    {
        return;
    }

    hr = graphBuilder->QueryInterface(IID_IMediaSeeking, (void **)&videoFilter);

    if (FAILED(hr))
    {
        return;
    }

    hr = graphBuilder->QueryInterface(IID_IVideoWindow, (void **)&videoWindow);

    if (FAILED(hr))
    {
        return;
    }

    hr = videoWindow->put_Owner((OAHWND)PSGLOBAL(m_field0));

    if (FAILED(hr))
    {
        return;
    }

    hr = videoWindow->put_WindowStyle(WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);

    if (FAILED(hr))
    {
        return;
    }

    hr = mediaEvent->SetNotifyWindow((OAHWND)PSGLOBAL(m_field0), WM_USER + 13, 0);

    if (FAILED(hr))
    {
        return;
    }

    videoPlayerShow();

    hr = mediaControl->Run();

    if (FAILED(hr))
    {
        return;
    }

    SetFocus((HWND)PSGLOBAL(m_field0));
}

// user32's window calls the player makes: the window layer's window is the screen, and has the focus while it plays
extern "C" BOOL WINAPI UpdateWindow(HWND) { return TRUE; }

extern "C" BOOL WINAPI GetClientRect(HWND, LPRECT rect)
{
    rect->left = 0;
    rect->top = 0;
    PortWindowGetDrawableSize((int *)&rect->right, (int *)&rect->bottom);
    return TRUE;
}

extern "C" HWND WINAPI SetFocus(HWND window) { return window; }

// MainWndProc's WM_ACTIVATEAPP, its movie part: a movie pauses while the window is away and plays on when it's back;
// going away while full screen at start-up means no movies
static void ActivateMovie(bool active)
{
    switch (gGameState)
    {
    case GS_START_UP:
        if (!active && PSGLOBAL(fullScreen))
        {
            dontCreateVideoPlayer = TRUE;
        }

        break;

    case GS_LOGO_MPEG:
    case GS_INTRO_MPEG:
    {
        OAFilterState state;

        // the port's: osw.cpp asks a graph that couldn't be made (mediaControl NULL) too
        if (!mediaControl)
        {
            break;
        }

        mediaControl->GetState(10, &state);

        if (!active)
        {
            if (state == 2 && mediaControl)
            {
                if (mediaControl->Pause())
                {
                    OutputDebugStringA("Failed to pause the MPEG");
                }
                else
                {
                    videoPlayerWaitState(1);
                }
            }
        }
        else
        {
            videoPlayerShow();

            if (state != 2 && mediaControl)
            {
                if (mediaControl->Run())
                {
                    OutputDebugStringA("Failed to run the MPEG");
                }
                else
                {
                    videoPlayerWaitState(2);
                    SetFocus((HWND)PSGLOBAL(m_field0));
                }
            }
        }

        break;
    }
    }
}

// ---- focus, input ----

bool IsForeground() { return ForegroundApp != FALSE; }
bool isForegroundWindow() { return ForegroundApp != FALSE; }

// ---- DirectInput: osw.cpp's, as it is, on platform/dinput_port.cpp ----

HRESULT unused_DiCreate8()
{
    HRESULT hr;

    if (!PSGLOBAL(m_field18))
    {
        hr = DirectInput8Create(NULL, DIRECTINPUT_VERSION, IID_IDirectInput8A, &PSGLOBAL(m_field18), NULL);

        if (FAILED(hr))
        {
            return hr;
        }
    }

    return S_OK;
}

long DInput_InitMouseDevice(bool exclusive)
{
    HRESULT hr;
    DWORD flags;

    if (exclusive)
    {
        flags = DISCL_FOREGROUND | DISCL_EXCLUSIVE;
    }
    else
    {
        flags = DISCL_FOREGROUND | DISCL_NONEXCLUSIVE;
    }

    hr = PSDINPUT->CreateDevice(GUID_SysMouse, (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field1c), NULL);

    if (FAILED(hr))
    {
        return hr;
    }

    hr = PSMOUSE->SetDataFormat(&c_dfDIMouse2);

    if (FAILED(hr))
    {
        return hr;
    }

    hr = PSMOUSE->SetCooperativeLevel((HWND)PSGLOBAL(m_field0), flags);

    if (FAILED(hr))
    {
        return hr;
    }

    PSMOUSE->Acquire();

    return S_OK;
}

int CapturePad(unsigned int padID)
{
    DIJOYSTATE2 state;
    LPDIRECTINPUTDEVICE8A *pad = NULL;
    HRESULT hr;

    if (padID == 0)
    {
        pad = (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field20);
    }
    else if (padID == 1)
    {
        pad = (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field24);
    }

    if (!*pad)
    {
        return 0;
    }

    hr = (*pad)->Poll();

    if (FAILED(hr))
    {
        hr = (*pad)->Acquire();

        while (hr == DIERR_INPUTLOST)
        {
            hr = (*pad)->Acquire();
        }

        if (FAILED(hr))
        {
            return hr;
        }

        hr = (*pad)->Poll();

        if (FAILED(hr))
        {
            return hr;
        }
    }

    hr = (*pad)->GetDeviceState(sizeof(DIJOYSTATE2), &state);

    if (FAILED(hr))
    {
        return hr;
    }

    if (ControlsManager.m_bJoyJustInitialised == true)
    {
        ControlsManager.m_OldJoyState = state;
        ControlsManager.m_NewJoyState = state;
        ControlsManager.m_bJoyJustInitialised = false;
    }
    else
    {
        ControlsManager.m_OldJoyState = ControlsManager.m_NewJoyState;
        ControlsManager.m_NewJoyState = state;
    }

    RsPadEventHandler(rsPADBUTTONUP, &padID);

    if (*pad)
    {
        padX1 = state.lX * 0.0005f;
        padY1 = state.lY * 0.0005f;

        DWORD pov = state.rgdwPOV[0];

        if (LOWORD(pov) != 0xffff)
        {
            float degrees = pov * 0.01f;
            float angle = degrees * 0.017453292f;

            padX1 = sinf(angle);
            padY1 = cosf(angle) * -1.0f;
        }

        if (AllValidWinJoys.JoyStickNum[padID].bZRotPresent && AllValidWinJoys.JoyStickNum[padID].bZAxisPresent)
        {
            padX2 = state.lZ * 0.0005f;
            padY2 = state.lRz * 0.0005f;
        }
    }

    padID = CPad::GetMapPadOneToPadTwo() != 0;

    RsPadEventHandler(rsPADBUTTONUP, &padID);
    RsPadEventHandler(rsPADBUTTONDOWN, &padID);

    padID = CPad::GetMapPadOneToPadTwo() != 0;

    CPad *pPad = CPad::GetPad(padID);

    if (fabs(padX1) > 0.3f)
    {
        if (FrontEndMenuManager.m_PrefsJoyLeftXInvert)
        {
            padX1 = -padX1;
        }

        if (!FrontEndMenuManager.m_PrefsJoyLeftAxisInvert)
        {
            pPad->PCTempJoyState.LeftStickX = padX1 * PAD_STICK_RANGE;
        }
        else
        {
            pPad->PCTempJoyState.LeftStickY = padX1 * PAD_STICK_RANGE;
        }
    }

    if (fabs(padY1) > 0.3f)
    {
        if (FrontEndMenuManager.m_PrefsJoyLeftYInvert)
        {
            padY1 = -padY1;
        }

        if (!FrontEndMenuManager.m_PrefsJoyLeftAxisInvert)
        {
            pPad->PCTempJoyState.LeftStickY = padY1 * PAD_STICK_RANGE;
        }
        else
        {
            pPad->PCTempJoyState.LeftStickX = padY1 * PAD_STICK_RANGE;
        }
    }

    if (fabs(padX2) > 0.3f)
    {
        if (FrontEndMenuManager.m_PrefsJoyRightXInvert)
        {
            padX2 = -padX2;
        }

        if (!FrontEndMenuManager.m_PrefsJoyRightAxisInvert)
        {
            pPad->PCTempJoyState.RightStickX = padX2 * PAD_STICK_RANGE;
        }
        else
        {
            pPad->PCTempJoyState.RightStickY = padX2 * PAD_STICK_RANGE;
        }
    }

    if (fabs(padY2) > 0.3f)
    {
        if (FrontEndMenuManager.m_PrefsJoyRightYInvert)
        {
            padY2 = -padY2;
        }

        if (!FrontEndMenuManager.m_PrefsJoyRightAxisInvert)
        {
            pPad->PCTempJoyState.RightStickY = padY2 * PAD_STICK_RANGE;
        }
        else
        {
            pPad->PCTempJoyState.RightStickX = padY2 * PAD_STICK_RANGE;
        }
    }

    return 0;
}

HRESULT diPadSetRanges(LPDIRECTINPUTDEVICE8A pad, DWORD padNum)
{
    DIPROPRANGE range;
    DIDEVICEOBJECTINSTANCEA instance;

    instance.dwSize = sizeof(instance);
    range.diph.dwSize = sizeof(DIPROPRANGE);
    range.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    range.diph.dwHow = DIPH_BYOFFSET;
    range.diph.dwObj = DIJOFS_X;
    range.lMin = -2000;
    range.lMax = 2000;

    if (pad && SUCCEEDED(pad->GetObjectInfo(&instance, DIJOFS_X, DIPH_BYOFFSET)))
    {
        if (FAILED(pad->SetProperty(DIPROP_RANGE, &range.diph)))
        {
            return 1;
        }
    }

    range.diph.dwObj = DIJOFS_Y;

    if (pad && SUCCEEDED(pad->GetObjectInfo(&instance, DIJOFS_Y, DIPH_BYOFFSET)))
    {
        if (FAILED(pad->SetProperty(DIPROP_RANGE, &range.diph)))
        {
            return 1;
        }
    }

    range.diph.dwObj = DIJOFS_Z;

    if (pad && SUCCEEDED(pad->GetObjectInfo(&instance, DIJOFS_Z, DIPH_BYOFFSET)))
    {
        if (FAILED(pad->SetProperty(DIPROP_RANGE, &range.diph)))
        {
            return 1;
        }

        AllValidWinJoys.JoyStickNum[padNum].bZAxisPresent = true;
    }

    range.diph.dwObj = DIJOFS_RZ;

    if (pad && SUCCEEDED(pad->GetObjectInfo(&instance, DIJOFS_RZ, DIPH_BYOFFSET)))
    {
        if (FAILED(pad->SetProperty(DIPROP_RANGE, &range.diph)))
        {
            return 1;
        }

        AllValidWinJoys.JoyStickNum[padNum].bZRotPresent = true;
    }

    return 0;
}

long DInput8_GetMouseState(DIMOUSESTATE2 *state)
{
    HRESULT hr;

    if (!PSMOUSE)
    {
        return 1;
    }

    ZeroMemory(state, 20);

    hr = PSMOUSE->GetDeviceState(20, state);

    if (FAILED(hr))
    {
        hr = PSMOUSE->Acquire();

        while (hr == DIERR_INPUTLOST)
        {
            hr = PSMOUSE->Acquire();
        }

        ZeroMemory(state, 20);

        return PSMOUSE->GetDeviceState(20, state);
    }

    return S_OK;
}

void DIReleaseMouse()
{
    if (PSMOUSE)
    {
        PSMOUSE->Unacquire();
        PSMOUSE->Release();
        PSGLOBAL(m_field1c) = NULL;
    }
}

// osw.cpp has it as diPadEnum's static; the port keeps it at file scope so that a hot-plug's enumeration
// (ReenumeratePads) starts again from pad 0
static RwInt32 nPadsEnumerated; // real name unknown: named from its use in diPadEnum (was unk_c92468)

BOOL CALLBACK diPadEnum(LPCDIDEVICEINSTANCEA instance, LPVOID context)
{
    LPDIRECTINPUTDEVICE8A *pad = NULL;

    if (nPadsEnumerated == 0)
    {
        pad = (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field20);
    }
    else if (nPadsEnumerated == 1)
    {
        pad = (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field24);
    }

    if (!PSDINPUT->CreateDevice(instance->guidInstance, pad, NULL))
    {
        if ((*pad)->SetDataFormat(&c_dfDIJoystick2))
        {
            (*pad)->Release();
            return DIENUM_CONTINUE;
        }

        nPadsEnumerated++;

        if ((*pad)->SetCooperativeLevel((HWND)PSGLOBAL(m_field0), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE))
        {
            (*pad)->Release();
            return DIENUM_CONTINUE;
        }

        return nPadsEnumerated != 2;
    }

    return DIENUM_CONTINUE;
}

HRESULT initPads()
{
    HRESULT hr;

    hr = PSDINPUT->EnumDevices(DI8DEVCLASS_GAMECTRL, diPadEnum, NULL, DIEDFL_ATTACHEDONLY);

    if (hr)
    {
        return hr;
    }

    if (PSGLOBAL(m_field20))
    {
        hr = diPadSetRanges((LPDIRECTINPUTDEVICE8A)PSGLOBAL(m_field20), 0);

        if (PSGLOBAL(m_field24))
        {
            hr = diPadSetRanges((LPDIRECTINPUTDEVICE8A)PSGLOBAL(m_field24), 1);
        }

        return 0;
    }

    return 1;
}

void diPadInit()
{
    DIPROPDWORD property;
    DIDEVCAPS caps;

    int i = 0;
    while (i < 2)
    {
        AllValidWinJoys.ClearJoyInfo(i);
        i++;
    }

    initPads();

    if (PSGLOBAL(m_field20))
    {
        AllValidWinJoys.JoyStickNum[0].bJoyAttachedToPort = true;

        caps.dwSize = sizeof(caps);
        ((LPDIRECTINPUTDEVICE8A)PSGLOBAL(m_field20))->GetCapabilities(&caps);

        property.diph.dwSize = sizeof(DIPROPDWORD);
        property.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        property.diph.dwObj = 0;
        property.diph.dwHow = 0;

        ((LPDIRECTINPUTDEVICE8A)PSGLOBAL(m_field20))->GetProperty(DIPROP_VIDPID, &property.diph);

        AllValidWinJoys.JoyStickNum[0].wVendorID = LOWORD(property.dwData);
        AllValidWinJoys.JoyStickNum[0].wProductID = HIWORD(property.dwData);

        ControlsManager.InitDefaultControlConfigJoyPad(32);
    }

    if (PSGLOBAL(m_field24))
    {
        ((LPDIRECTINPUTDEVICE8A)PSGLOBAL(m_field24))->GetProperty(DIPROP_VIDPID, &property.diph);

        AllValidWinJoys.JoyStickNum[1].wVendorID = LOWORD(property.dwData);
        AllValidWinJoys.JoyStickNum[1].wProductID = HIWORD(property.dwData);
        AllValidWinJoys.JoyStickNum[1].bJoyAttachedToPort = true;
    }
}

// ---- hot-plug (#4641; the port's: PC finds its pads once, in WinMain) ----

// What WinMain does after diPadInit, for the joypad's bindings: gta_sa.set's, as ControlsManager.LoadSettings reads
// them. Only the JOY_STICK column is taken from the file (the keys and the mouse stay as they are now); a file with
// no joypad binding at all (saved while no pad was plugged in) leaves InitDefaultControlConfigJoyPad's defaults.
#if defined(__ANDROID__)
static void EnsureTouchDPadBindings();
#endif
static void ReloadSavedPadBindings()
{
    static CControllerConfig now[NUM_OF_CONTROLLER_ACTIONS][MAX_WAYS_OF_CONTROL];
    memcpy(now, ControlsManager.ConfigurationForAction, sizeof(now));

    bool loaded = false;
    CFileMgr::SetDirMyDocuments();
    s_native file = CFileMgr::OpenFile("gta_sa.set", "rb");
    if (file) {
        loaded = ControlsManager.LoadSettings(file);
        CFileMgr::CloseFile(file);
    }
    CFileMgr::SetDir("");

    int saved = 0;
    for (int action = 0; action < NUM_OF_CONTROLLER_ACTIONS; action++) {
        if (ControlsManager.ConfigurationForAction[action][JOY_STICK].m_uiActionInitiator != NO_JOYBUTTONS)
            saved++;
    }
    if (!loaded || !saved) {
        memcpy(ControlsManager.ConfigurationForAction, now, sizeof(now));
    } else {
        for (int action = 0; action < NUM_OF_CONTROLLER_ACTIONS; action++) {
            for (int type = KEYBOARD; type < MAX_WAYS_OF_CONTROL; type++) {
                if (type != JOY_STICK)
                    ControlsManager.ConfigurationForAction[action][type] = now[action][type];
            }
        }
    }
    fprintf(stderr, "pads: %s\n",
            saved && loaded ? "the joypad bindings saved in gta_sa.set" : "the default joypad bindings");
#if defined(__ANDROID__)
    EnsureTouchDPadBindings();
#endif
}

#if defined(__ANDROID__)
// The phone's overlay has a D-pad and no keyboard, so its right and left arrows are
// the only way to answer a conversation (a girlfriend's invitation, a story prompt):
// the game's CONVERSATION_YES/NO actions. A gta_sa.set copied from a PC may bind the
// pad differently or not at all, or restore the mouse's bindings, so the D-pad's own
// bindings are put back after every settings load and pad re-enumeration.
static void EnsureTouchDPadBindings()
{
    ControlsManager.SetControllerKeyAssociatedWithAction(CONVERSATION_YES, JOYBUTTON_FOURTEEN, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(CONVERSATION_NO, JOYBUTTON_SIXTEEN, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(GROUP_CONTROL_FWD, JOYBUTTON_THIRTEEN, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(GROUP_CONTROL_BWD, JOYBUTTON_FIFTHTEEN, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(VEHICLE_RADIO_STATION_UP, JOYBUTTON_THIRTEEN, JOY_STICK);
    ControlsManager.SetControllerKeyAssociatedWithAction(VEHICLE_RADIO_STATION_DOWN, JOYBUTTON_FIFTHTEEN, JOY_STICK);
}
#endif

// SDL saw a pad plugged in or unplugged: PC's pads are found again as WinMain finds them (diPadInit, which gives a
// new pad 0 InitDefaultControlConfigJoyPad's defaults), then the saved bindings are put back over the defaults
static void ReenumeratePads()
{
    if (!PSDINPUT)
        return;
    LPDIRECTINPUTDEVICE8A *slots[] = {(LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field20),
                                      (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(m_field24)};
    for (int i = 0; i < 2; i++) {
        if (*slots[i]) {
            (*slots[i])->Unacquire();
            (*slots[i])->Release();
            *slots[i] = NULL;
        }
    }
    nPadsEnumerated = 0;
    diPadInit();
    ReloadSavedPadBindings();

    // nothing held over from a pad that's gone: its buttons as released, its POV centred
    memset(&ControlsManager.m_OldJoyState, 0, sizeof(ControlsManager.m_OldJoyState));
    memset(&ControlsManager.m_NewJoyState, 0, sizeof(ControlsManager.m_NewJoyState));
    for (int i = 0; i < 4; i++)
        ControlsManager.m_OldJoyState.rgdwPOV[i] = ControlsManager.m_NewJoyState.rgdwPOV[i] = 0xffffffff;
    CPad::GetPad(0)->Clear(false, true);
    CPad::GetPad(1)->Clear(false, true);
    fprintf(stderr, "pads: %d attached\n", (PSGLOBAL(m_field20) != NULL) + (PSGLOBAL(m_field24) != NULL));
}

char *getDvdGamePath() { return NULL; }

extern "C" void gtaTranslateShiftKey(RsKeyCodes *ck, int down)
{
    (void)down;
    *ck = PortWindowIsShiftDown(false) ? rsLSHIFT : rsNULL;
    if (*ck != rsNULL)
        RsKeyboardEventHandler(rsKEYDOWN, ck);
    *ck = PortWindowIsShiftDown(true) ? rsRSHIFT : rsNULL;
    if (*ck != rsNULL)
        RsKeyboardEventHandler(rsKEYDOWN, ck);
    *ck = !PortWindowIsShiftDown(false) ? rsLSHIFT : rsNULL;
    if (*ck != rsNULL)
        RsKeyboardEventHandler(rsKEYUP, ck);
    *ck = !PortWindowIsShiftDown(true) ? rsRSHIFT : rsNULL;
    if (*ck != rsNULL)
        RsKeyboardEventHandler(rsKEYUP, ck);
}

// MainWndProc's cases, for the window layer's events
static void HandleEvent(const PortEvent &event)
{
    switch (event.type) {
    case PORT_EVENT_QUIT:
        RsGlobal.quit = TRUE;
        break;
    case PORT_EVENT_FOCUS:
        if (getenv("GTASA_PORT_TRACE"))
            fprintf(stderr, "SDL2: focus %s\n", event.down ? "gained" : "lost");  // #4681
        if (!event.down) {
            AudioEngine.PauseAllSounds();
            ForegroundApp = FALSE;
            RsEventHandler(rsACTIVATE, (void *)FALSE);
        } else {
            AudioEngine.ResumeAllSounds();
            PortWindowShowCursor(false);
            RsEventHandler(rsACTIVATE, (void *)TRUE);
            CGame::InitAfterLostFocus();
            ForegroundApp = TRUE;
        }
        CPad::GetPad(0)->Clear(false, true);
        CPad::GetPad(1)->Clear(false, true);
        ActivateMovie(event.down);
        break;
    case PORT_EVENT_MINIMISED:
        windowMinimised = event.down;
        break;
    case PORT_EVENT_RESIZE:
        if (bRWInitialised && event.x > 0 && event.y > 0) {
            RwRect rect = {0, 0, event.x, event.y};
            RsEventHandler(rsCAMERASIZE, &rect);
        }
        break;
    case PORT_EVENT_KEY: {
        RsKeyCodes ck = (RsKeyCodes)event.key;
        if (ck != rsNULL)
            RsKeyboardEventHandler(event.down ? rsKEYDOWN : rsKEYUP, &ck);
        else
            gtaTranslateShiftKey(&ck, event.down);
        break;
    }
    case PORT_EVENT_MOUSE_MOVE:
        FrontEndMenuManager.WinMousePosX = event.x;
        FrontEndMenuManager.WinMousePosY = event.y;
        break;
    case PORT_EVENT_PADS_CHANGED:
        ReenumeratePads();
        break;
    default:
        break;
    }
}

void MessageLoop()
{
    PortEvent event;
    PortHangBeat();
#ifdef GTASA_PORT_SAMP
    PortSampProcess();
#endif
    while (PortWindowPollEvent(&event))
        HandleEvent(event);

    // what DirectShow's threads do while a movie plays, and their message to the notify window: MainWndProc's
    // WM_USER + 13
    if (PortDirectShowPump() == WM_USER + 13)
    {
        if (gGameState == GS_INTRO_MPEG || gGameState == GS_LOGO_MPEG)
        {
            videoPlayerEvent();
        }
    }
}

// user32's cursor calls (windows.h's subset): the window's client area is the screen
extern "C" BOOL WINAPI ClientToScreen(HWND, LPPOINT) { return TRUE; }

extern "C" BOOL WINAPI SetCursorPos(int x, int y)
{
    PortWindowWarpMouse(x, y);
    return TRUE;
}

extern "C" int WINAPI ShowCursor(BOOL show)
{
    PortWindowShowCursor(show != FALSE);
    return show ? 0 : -1;
}

#if defined(__ANDROID__)
static bool PortVehicleUsesSideJobR3(int32 model)
{
    switch (model)
    {
    case MODEL_TAXI:
    case MODEL_CABBIE:
    case MODEL_AMBULAN:
    case MODEL_FIRETRUK:
    case MODEL_HUNTER:
    case MODEL_ENFORCER:
    case MODEL_RHINO:
    case MODEL_BARRACKS:
    case MODEL_FBIRANCH:
    case MODEL_COPBIKE:
    case MODEL_FBITRUCK:
    case MODEL_COPCARLA:
    case MODEL_COPCARSF:
    case MODEL_COPCARVG:
    case MODEL_COPCARRU:
    case MODEL_SWATVAN:
    case MODEL_BOXBURG:
    case MODEL_FREIGHT:
    case MODEL_STREAK:
    case MODEL_BROADWAY:
    case MODEL_BMX:
    case MODEL_FAGGIO:
    case MODEL_FREEWAY:
        return true;
    default:
        return false;
    }
}

static bool PortVehicleUsesR3(CVehicle *pVehicle)
{
    if (pVehicle == NULL || pVehicle->GetStatus() != STATUS_PLAYER)
        return false;

    int32 model = pVehicle->GetModelIndex();
    if (PortVehicleUsesSideJobR3(model))
        return true;

    if (pVehicle->GetVehicleType() == VEHICLE_TYPE_PLANE)
    {
        if (model == MODEL_CROPDUST || model == MODEL_STUNT)
            return true;
        return model != MODEL_RCBARON && pVehicle->pFlyingHandling != NULL &&
               pVehicle->pFlyingHandling->fGearUpResMult < 1.0f;
    }

    if (pVehicle->GetBaseVehicleType() != VEHICLE_TYPE_CAR ||
        !(pVehicle->hFlagsLocal & HF_HYDRAULICS_INSTALLED) ||
        (pVehicle->hFlagsLocal & HF_HYDRAULICS_NOT_AVAILABLE) || pVehicle->m_nSpecialColModel < 0)
        return false;

    switch (model)
    {
    case MODEL_RCTIGER:
    case MODEL_PACKER:
    case MODEL_DOZER:
    case MODEL_DUMPER:
    case MODEL_CEMENT:
    case MODEL_ANDROM:
    case MODEL_FORKLIFT:
    case MODEL_TOWTRUCK:
    case MODEL_TRACTOR:
    case MODEL_FIRELA:
        return false;
    default:
        return true;
    }
}
#endif

// The map screen, noted by its input handler (Frontend.cpp's SCR_MAP case) so the
// touch overlay can give Circle its waypoint meaning there: the screen itself is
// private to CMenuManager, and the handler runs once a frame while it is open.
static unsigned long long s_mapScreenTime;

extern "C" void PortNoteMapScreen(void) { __atomic_store_n(&s_mapScreenTime, PortNanoseconds(), __ATOMIC_RELAXED); }

static bool PortIsMapScreen(void)
{
    unsigned long long noted = __atomic_load_n(&s_mapScreenTime, __ATOMIC_RELAXED);
    return noted != 0 && PortNanoseconds() - noted < 250000000ULL;
}

// Whether the game is waiting for the player's yes/no answer to a conversation.
// The PC pad answers it with D-pad right (yes) and left (no); the touch overlay
// shows those two arrows as YES/NO while this is true.
static bool PortConversationPrompt()
{
    for (int i = 0; i < NUM_CONVERSATIONS; i++) {
        CConversationForPed &conversation = CConversations::m_aConversations[i];
        if (!conversation.m_pPed || !conversation.m_bEnabled)
            continue;
        if (conversation.m_Status != CConversationForPed::STATUS_PED_SPEAKING &&
            conversation.m_Status != CConversationForPed::STATUS_WAITINGFORINPUT)
            continue;
        if (conversation.m_CurrentNode < 0 || conversation.m_CurrentNode >= NUM_CONVERSATION_NODES)
            continue;
        const CConversationNode &node = CConversations::m_aNodes[conversation.m_CurrentNode];
        if (node.m_NodeYes >= 0 || node.m_NodeNo >= 0)
            return true;
    }
    return false;
}

#if defined(__ANDROID__)
// GameActivity's onPause and onResume (main.c's JNI), on the UI thread. The render
// queue's thread must let go of the GL context before Android destroys the window's
// surface, and take the new surface when the activity comes back: a context left
// bound to the destroyed surface draws into nothing, and the game shows black.
extern "C" int IsAndroidPaused;
extern "C" int AndroidPausedAck;
extern "C" int skipFrame;
// the render queue (glue/rwmbr_os.cpp): wakes its thread from its wait
void PortRenderQueueWake();

extern "C" void PortAndroidActivityPaused(int paused)
{
    if (paused)
    {
        __atomic_store_n(&IsAndroidPaused, 1, __ATOMIC_SEQ_CST);
        PortRenderQueueWake();
        // wait (bounded) for the render queue's thread to release the context: Android
        // destroys the surface on the UI thread once this returns
        for (int i = 0; i < 100; i++)
        {
            if (__atomic_load_n(&AndroidPausedAck, __ATOMIC_SEQ_CST))
                break;
            usleep(5000);
        }
        if (getenv("GTASA_PORT_TRACE"))
            fprintf(stderr, "android: paused, context %s\n",
                    __atomic_load_n(&AndroidPausedAck, __ATOMIC_SEQ_CST) ? "released" : "still bound");
    }
    else
    {
        // the game itself is foreground again even if the window's focus event is late:
        // the loop draws only while ForegroundApp is set
        ForegroundApp = TRUE;
        __atomic_store_n(&IsAndroidPaused, 0, __ATOMIC_SEQ_CST);
        // the first frame back is not presented (the surface was just recreated)
        skipFrame = 1;
        PortRenderQueueWake();
        if (getenv("GTASA_PORT_TRACE"))
            fprintf(stderr, "android: resumed\n");
    }
}
#endif

// ---- the entry point: osw.cpp's WinMain ----

// $GTASA_PORT_RATE: once a real second in play, the frames drawn and how far the game's clock went in that second
// (CTimer::m_snTimeInMilliseconds, clipped as the world sees it, and the unclipped one), to tell a low frame rate from
// a clock that runs slow (#4645)
bool portRateTrace;
unsigned long long portRateQueueWait, portRateCdWait, portRateCdBytes;
unsigned portRateQueueFlushes, portRateQueueFinishes, portRateCdReads;

unsigned long long PortNanoseconds()
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1000000000ull + now.tv_nsec;
}

// a frame of 100 ms or longer, real time (the time step can't tell: it's 0 in the menu, clipped in play): what the
// main thread waited on in it, the render queue's thread and the CD stream, and how much it read (#4681)
static void TraceLongFrame(bool afterAway)
{
    static unsigned long long frameStart, queueWait, cdWait, cdBytes;
    static unsigned queueFlushes, queueFinishes, cdReads;
    unsigned long long now = PortNanoseconds();
    if (frameStart && !afterAway && now - frameStart >= 100000000ull)
        fprintf(stderr,
                "rate: long frame %.0f ms%s: waited %.0f ms on the render queue (%u flushes, %u finishes), %.0f ms on "
                "the CD stream (%u reads, %.0f KB)\n",
                (now - frameStart) / 1e6, FrontEndMenuManager.m_field5c ? " in the menu" : "",
                (portRateQueueWait - queueWait) / 1e6, portRateQueueFlushes - queueFlushes,
                portRateQueueFinishes - queueFinishes, (portRateCdWait - cdWait) / 1e6, portRateCdReads - cdReads,
                (portRateCdBytes - cdBytes) / 1024.0);
    frameStart = now;
    queueWait = portRateQueueWait;
    queueFlushes = portRateQueueFlushes;
    queueFinishes = portRateQueueFinishes;
    cdWait = portRateCdWait;
    cdReads = portRateCdReads;
    cdBytes = portRateCdBytes;
}

// the rate trace's time with the window away (unfocused): since when (0 while it's there), and how long it was away
// in all since the last rate line
static unsigned long long windowAwaySince, windowAway;

static void TraceGameRate()
{
    static uint64 start;
    static uint32 frames, gameStart, nonClippedStart;
    // while the window is away osw.cpp's loop draws nothing (WinMain sleeps 100 ms a turn), and the game opens its
    // menu when it's back (CGame::InitAfterLostFocus): said as such, and the second it fell in started again, rather
    // than counted as a second of a few frames (the user's single-digit "fps" in the menu, #4681)
    bool afterAway = windowAway != 0;
    if (afterAway) {
        if (start)
            fprintf(stderr, "rate: the window was away %.1f s (no frames drawn while it is, as on PC)\n",
                    windowAway / 1e9);
        windowAway = 0;
        start = 0;
    }
    // each frame's length (its unclipped time step) by Idle's MIN_FRAME_TIME of 14 ms: under 2 ms, 2-14 ms, 14 ms or
    // longer (#4654)
    static uint32 lastFrame, shortFrames, midFrames, longFrames;
    if (CTimer::m_FrameCounter != lastFrame) {
        lastFrame = CTimer::m_FrameCounter;
        TraceLongFrame(afterAway);
        float frameMs = CTimer::ms_fTimeStepNonClipped * 20.0f;
        if (frameMs < 2.0f)
            shortFrames++;
        else if (frameMs < 14.0f)
            midFrames++;
        else
            longFrames++;
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!start) {
        start = now.QuadPart;
        gameStart = CTimer::m_snTimeInMilliseconds;
        nonClippedStart = CTimer::m_snTimeInMillisecondsNonClipped;
        frames = CTimer::m_FrameCounter;
        return;
    }
    double real = (now.QuadPart - start) / 1e9;
    if (real < 1.0)
        return;
    fprintf(stderr, "rate: %.1f fps, game clock %.0f ms (unclipped %.0f) a real second, timestep %.3f\n",
            (CTimer::m_FrameCounter - frames) / real, (CTimer::m_snTimeInMilliseconds - gameStart) / real,
            (CTimer::m_snTimeInMillisecondsNonClipped - nonClippedStart) / real, CTimer::ms_fTimeStep);
    fprintf(stderr, "rate: frames under 2 ms %u, 2-14 ms %u, 14 ms or longer %u\n", shortFrames, midFrames,
            longFrames);
    shortFrames = midFrames = longFrames = 0;
    start = now.QuadPart;
    gameStart = CTimer::m_snTimeInMilliseconds;
    nonClippedStart = CTimer::m_snTimeInMillisecondsNonClipped;
    frames = CTimer::m_FrameCounter;
}

// The frame rate the on-screen counter shows (GameActivity): the frames drawn in the
// last real second, sampled by the loop. 0 until a second has passed.
static int frameRate;

extern "C" int PortFrameRate(void) { return __atomic_load_n(&frameRate, __ATOMIC_RELAXED); }

static void SampleFrameRate()
{
    static uint64 start;
    static uint32 frames;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!start) {
        start = now.QuadPart;
        frames = CTimer::m_FrameCounter;
        return;
    }
    double real = (now.QuadPart - start) / 1e9;
    if (real < 1.0)
        return;
    __atomic_store_n(&frameRate, (int)((CTimer::m_FrameCounter - frames) / real + 0.5), __ATOMIC_RELAXED);
    start = now.QuadPart;
    frames = CTimer::m_FrameCounter;
}

// the hang watchdog's line on the game (hang_watchdog.cpp, #4843)
static void DescribeGameForHang(char *text, unsigned size)
{
    snprintf(text, size, "game state %u, frame %u, game time %u ms%s%s", (unsigned)gGameState,
             (unsigned)CTimer::m_FrameCounter, (unsigned)CTimer::m_snTimeInMilliseconds,
             FrontEndMenuManager.m_field5c ? ", in the menu" : "", CLoadingScreen::IsActive() ? ", loading" : "");
}

// A crash writes the full report (crash_report.cpp): on Android straight to port.log, on the desktop to
// stderr and crash.log. The report carries the signal, fault address, device and hardware details, runtime
// state, registers, a stack trace with module offsets and the executable mappings.
#if defined(__linux__)
static void CrashHandler(int signal, siginfo_t *info, void *context)
{
    char game[256];
    char details[1024];
    DescribeGameForHang(game, sizeof(game));
    const char *requested = getenv("GTASA_RENDERER");
    const char *description = PortRenderDescription();
    const char *failure = PortRenderFailure();
    int used = snprintf(details, sizeof(details), "game: %s\nrenderer: requested %s%s%s%s%s\n", game,
                        requested ? requested : "default", description && description[0] ? ", " : "",
                        description && description[0] ? description : "",
                        failure && failure[0] ? ", failure: " : "", failure && failure[0] ? failure : "");
#ifdef GTASA_PORT_SAMP
    if (used > 0 && used < (int)sizeof(details))
    {
        void *localPed = (void *)CWorld::Players[0].pPed;
        void *wanted = (void *)CWorld::Players[0].PlayerPedData.m_Wanted;
        snprintf(details + used, sizeof(details) - (size_t)used,
                 "samp: phase=%d connected=%d spawned=%d hasSpawnInfo=%d spectating=%d skin=%d playerId=%d "
                 "pos=%.2f,%.2f,%.2f health=%.0f localPed=%p wanted=%p pedActive=%d\n",
                 (int)sampCrashPhase, (int)sampCrashConnected, (int)sampCrashSpawned, (int)sampCrashHasSpawnInfo,
                 (int)sampCrashSpectating, (int)sampCrashSkin, (int)sampCrashPlayerId, (double)sampCrashPos[0],
                 (double)sampCrashPos[1], (double)sampCrashPos[2], (double)sampCrashHealth, localPed, wanted,
                 sampPedActive ? 1 : 0);
    }
#endif
    PortCrashReport(signal, info, context, details);
    _exit(128 + signal);
}
#else
static void CrashWrite(const char *text)
{
    if (write(2, text, strlen(text)) < 0) {
    }
}

static void CrashHandler(int signal, siginfo_t *info, void *context)
{
    void *frames[64];
    char text[512];
    uintptr_t pc = 0;
    int length, i, count;

#if defined(__aarch64__)
    if (context)
        pc = (uintptr_t)((ucontext_t *)context)->uc_mcontext.pc;
#endif

    length = snprintf(text, sizeof(text), "\n*** CRASH: signal %d code %d fault %p pc %p state %u frame %u\n",
                      signal, info ? info->si_code : 0, info ? info->si_addr : NULL, (void *)pc,
                      (unsigned)gGameState, (unsigned)CTimer::m_FrameCounter);
    CrashWrite(text);

    count = backtrace(frames, 64);
    for (i = 0; i < count; i++) {
        length = snprintf(text, sizeof(text), "  #%02d %p\n", i, frames[i]);
        CrashWrite(text);
    }

    length = snprintf(text, sizeof(text), "*** CRASH END\n");
    CrashWrite(text);
    _exit(128 + signal);
}
#endif

static void InstallCrashHandler()
{
    static bool installed;
    if (installed)
        return;
    installed = true;
    PortCrashPrepare(NULL);
    // on a stack of its own, as a crash may be the stack's
    static char crashStack[65536];
    stack_t alternate;
    alternate.ss_sp = crashStack;
    alternate.ss_size = sizeof(crashStack);
    alternate.ss_flags = 0;
    sigaltstack(&alternate, NULL);
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = CrashHandler;
    action.sa_flags = SA_ONSTACK | SA_RESETHAND | SA_SIGINFO;
    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGFPE, &action, NULL);
    sigaction(SIGABRT, &action, NULL);
    sigaction(SIGILL, &action, NULL);
}

#if !defined(__APPLE__) && !defined(__ANDROID__)  // Mach-O and Android have no __executable_start
// a hardened toolchain's stack protector names the function whose frame was overrun, which glibc's doesn't
extern "C" char __executable_start;
extern "C" void __stack_chk_fail(void)
{
    char text[128];
    int length = snprintf(text, sizeof(text), "stack overrun in the function at %p (base %p, game state %u)\n",
                          __builtin_return_address(0), (void *)&__executable_start, (unsigned)gGameState);
    if (write(2, text, length) < 0) {
    }
    _exit(134);
}
#endif

#if defined(__ANDROID__)
// SDL2's Android activity calls SDL_main, which calls this (port/android/app/src/main/cpp/main.c)
extern "C" int gtasa_main(int argc, char **argv)
#else
int main(int argc, char **argv)
#endif
{
    bool8 firstRun = true;
    RwV2d pos;
    uint32 lastState = ~0u;
    bool trace = getenv("GTASA_PORT_TRACE") != NULL;
    bool rateTrace = portRateTrace = getenv("GTASA_PORT_RATE") != NULL;
    int cmdShow = 1;  // WinMain's (SW_SHOWNORMAL): CreateVideoPlayer takes it and doesn't use it

#if !defined(__ANDROID__)
    PortCrashSetVersion("desktop port");
#endif
    InstallCrashHandler();

    // the window and GL context only, then out (CI's check of the renderer's start with no game files)
    if (getenv("GTASA_PORT_RENDER_CHECK"))
        return PortWindowRenderCheck();
    // the system's GL, EGL and Vulkan, reported and out (#4745): no game files needed
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "--diagnose") == 0)
            return PortDiagnose();

    // the game's folder, before anything reads it (CFileMgr::Initialise takes the working directory)
    if (!PortSelectDataDirectory(&argc, argv))
        return 1;
    // the desktop crash log goes in the game folder (the working directory); Android writes to port.log
    PortCrashPrepare("crash.log");

    // The Android build is unmodded: the modloader is not initialised, so nothing
    // in GTA-SA/modloader/ can replace a game file. The desktop builds keep it.
#if !defined(__ANDROID__)
    PortModLoaderInitialise();
#endif
    // the player's arm64 plugins, from the folders and global.ini rules of
    // Ultimate ASI Loader (platform/asi_loader.cpp): after the modloader, before
    // the game opens anything
    PortAsiLoaderInitialise();

    PortHangWatchdogStart(DescribeGameForHang);

    if (!PortWindowInitialise())
        return 1;

    if (RsEventHandler(rsINITIALIZE, NULL) == rsEVENTERROR)
        return 1;

    for (int i = 1; i < argc; i++)
        RsEventHandler(rsPREINITCOMMANDLINE, argv[i]);

    // the non-matching builds' selection window, on every start (#4686; none on macOS, which has one renderer):
    // EXIT ends the game here, as PC's dialog's does in psSelectDevice
    if (!PortSelectDevice()) {
        RsEventHandler(rsTERMINATE, NULL);
        return 0;
    }

    PSGLOBAL(m_field0) = PortWindowCreate(RsGlobal.appName, RsGlobal.screenWidth, RsGlobal.screenHeight, false);
    // no window for the renderer (no GL path worked, or SDL can't make a Vulkan window): said, and out (#4745)
    if (!PSGLOBAL(m_field0)) {
        PortRendererStartFailed(PortWindowLastError());
        RsEventHandler(rsTERMINATE, NULL);
        return 1;
    }
    // the window class's WM_SETCURSOR: no system cursor over the window (the menus draw their own)
    PortWindowShowCursor(false);

    ControlsManager.MakeControllerActionsBlank();
    ControlsManager.InitDefaultControlConfiguration();
    if (SUCCEEDED(unused_DiCreate8())) {
        DInput_InitMouseDevice(false);
        diPadInit();
    }
#if defined(__ANDROID__)
    // On Android the on-screen pad is a real game controller, so the game runs in its
    // console (joypad) mode from the first frame. Activities and missions that ask
    // IS_PC_USING_JOYPAD then take their controller path instead of waiting for a mouse
    // or keyboard that a phone does not have.
    FrontEndMenuManager.m_ControlMethod = CONTROL_METHOD_JOYPAD;
    // The camera is the mouse's, though: the touch overlay drags the view by sending
    // relative mouse motion (window_sdl2.cpp's PortWindowGetMouseState feeds it to
    // DirectInput), and PC's third-person camera only reads the mouse when this is set.
    // Mouse steering and flying would turn the car from the same drag, so they stay off.
    CCamera::m_bUseMouse3rdPerson = true;
    CVehicle::m_bEnableMouseSteering = false;
    CVehicle::m_bEnableMouseFlying = false;
#endif
    ControlsManager.InitDefaultControlConfigMouse(MousePointerStateHelper.GetMouseSetUp(),
                                                  FrontEndMenuManager.m_ControlMethod == 0);

    if (!RsEventHandler(rsRWINITIALIZE, PSGLOBAL(m_field0))) {
        PortWindowDestroy();
        PortRendererStartFailed(PortRenderFailure());
        RsEventHandler(rsTERMINATE, NULL);
        return 1;
    }
    PortRendererStarted();

    for (int i = 1; i < argc; i++)
        RsEventHandler(rsCOMMANDLINE, argv[i]);

    {
        RwRect rect = {0, 0, RsGlobal.screenWidth, RsGlobal.screenHeight};
        RsEventHandler(rsCAMERASIZE, &rect);
    }

    PortWindowShow();

    CFileMgr::SetDirMyDocuments();
    s_native file = CFileMgr::OpenFile("gta_sa.set", "rb");
    if (file) {
        if (!ControlsManager.LoadSettings(file))
            ControlsManager.ReinitControls();
        CFileMgr::CloseFile(file);
    }
    CFileMgr::SetDir("");
#if defined(__ANDROID__)
    // gta_sa.set may remember the mouse from a file copied off a PC: the phone's pad
    // is still the controller the game has to see.
    FrontEndMenuManager.m_ControlMethod = CONTROL_METHOD_JOYPAD;
    // but the camera is the touch drag's, sent as relative mouse motion
    CCamera::m_bUseMouse3rdPerson = true;
    CVehicle::m_bEnableMouseSteering = false;
    CVehicle::m_bEnableMouseFlying = false;
    // and its D-pad still answers conversations: right = yes, left = no
    EnsureTouchDPadBindings();
#endif
    // the selection window's resolution, now that the controls in memory are the file's (see dialogModeToSave)
    if (dialogModeToSave) {
        dialogModeToSave = false;
        FrontEndMenuManager.SaveSettings();
    }

    while (true) {
        pos.x = RsGlobal.screenWidth * 0.5f;
        pos.y = RsGlobal.screenHeight * 0.5f;
        bRWInitialised = TRUE;
        RsMouseSetPos(&pos);
        gamma.init();

        while (!RsGlobal.quit && !FrontEndMenuManager.m_WantsToRestartGame) {
            MessageLoop();
            if (RsGlobal.quit)
                break;
            if (!ForegroundApp) {
                if (rateTrace && !windowAwaySince)
                    windowAwaySince = PortNanoseconds();
                bWindowActive = FALSE;
                Sleep(100);
                continue;
            }
            if (windowAwaySince) {
                windowAway += PortNanoseconds() - windowAwaySince;
                windowAwaySince = 0;
            }

            if (trace && gGameState != lastState)
                fprintf(stderr, "game state %u\n", (unsigned)(lastState = gGameState));
#if defined(__ANDROID__)
            // The on-screen pad follows the game: on foot, in a vehicle, in a menu or map, in a cutscene, or while a
            // conversation waits for yes/no. Only changes cross into Java; SDL_AndroidSendMessage posts them to
            // GameActivity.onUnhandledMessage.
            {
                // Keep the phone in console mode even if a copied gta_sa.set or the game's
                // own menu says mouse: the overlay only speaks the pad's language. The
                // camera still reads the mouse, which is how the drag reaches it; mouse
                // steering and flying are off so a drag turns the head, not the car.
                if (FrontEndMenuManager.m_ControlMethod != CONTROL_METHOD_JOYPAD ||
                    !CCamera::m_bUseMouse3rdPerson || CVehicle::m_bEnableMouseSteering ||
                    CVehicle::m_bEnableMouseFlying) {
                    FrontEndMenuManager.m_ControlMethod = CONTROL_METHOD_JOYPAD;
                    CCamera::m_bUseMouse3rdPerson = true;
                    CVehicle::m_bEnableMouseSteering = false;
                    CVehicle::m_bEnableMouseFlying = false;
                }
                static int padState = -1;
                int now = 0;
                CVehicle *pPlayerVehicle = gGameState == GS_PLAYING_GAME ? FindPlayerVehicle(0) : NULL;
                if (pPlayerVehicle)
                    now |= 1;
                if (gGameState == GS_FRONTEND || FrontEndMenuManager.m_field5c)
                    now |= 2;
                // the map screen: Circle marks the waypoint there, as on the pad
                if ((gGameState == GS_FRONTEND || FrontEndMenuManager.m_field5c) && PortIsMapScreen())
                    now |= 4;
                if (gGameState == GS_PLAYING_GAME)
                    now |= 16;
                if (CCutsceneMgr::IsCutsceneRunning())
                    now |= 32;
                // a conversation is waiting for D-pad right (yes) or left (no)
                if (gGameState == GS_PLAYING_GAME && PortConversationPrompt())
                    now |= 8;
                if (pPlayerVehicle && PortVehicleUsesR3(pPlayerVehicle))
                    now |= 64;
                // the camera the player asked for while aiming: on foot, in a car, or a scoped/first-person weapon
                if (gGameState == GS_PLAYING_GAME && !FrontEndMenuManager.m_field5c &&
                    !CCutsceneMgr::IsCutsceneRunning() &&
                    TheCamera.PlayerWeaponMode.Mode != CCam::MODE_NONE)
                    now |= 128;
                if (now != padState) {
                    padState = now;
                    SDL_AndroidSendMessage(0x8001, now);
                }
            }
#endif
            SampleFrameRate();
            switch (gGameState) {
            case GS_START_UP:
#ifdef GTASA_PORT_SAMP
                if (PortSampOnlyMode())
                {
                    // SA-MP-only app: skip the offline splash screens and movies.
                    gGameState = GS_INIT_ONCE;
                    break;
                }
#endif
                CLoadingScreen::LoadSplashes(true, false);
                CLoadingScreen::Init(true, true);
                CLoadingScreen::DoPCTitleFadeIn();
                CLoadingScreen::DoPCTitleFadeOut();
                CLoadingScreen::Shutdown(false);
                CLoadingScreen::LoadSplashes(true, true);
                CLoadingScreen::Init(true, true);
                CLoadingScreen::DoPCTitleFadeIn();
                CLoadingScreen::DoPCTitleFadeOut();
                CLoadingScreen::Shutdown(false);
                gGameState = GS_INIT_LOGO_MPEG;
                break;
            case GS_INIT_LOGO_MPEG:
                if (!dontCreateVideoPlayer)
                {
                    CreateVideoPlayer(cmdShow, "movies\\Logo.mpg");
                }

                gGameState = GS_LOGO_MPEG;
                break;

            // osw.cpp's skip test, one copy per state as there. The port's addition: a movie whose graph couldn't
            // be made (no file, no decoder, the null build's DirectShow) is skipped; osw.cpp waits for a key there
            case GS_LOGO_MPEG:
                CPad::UpdatePads();

                if (dontCreateVideoPlayer || !mediaControl || ControlsManager.GetJoyButtonJustDown() ||
                    CPad::GetPad(0)->NewState.CheckForInput() || CPad::GetPad(0)->GetLeftMouseButtonJustDown() ||
                    CPad::GetPad(0)->GetReturnJustDown() || CPad::GetPad(0)->GetKeyJustDown(' ') ||
                    CPad::GetPad(0)->GetAltJustDown() || CPad::GetPad(0)->GetTabJustDown())
                {
                    gGameState++;
                }

                break;

            case GS_INTRO_MPEG:
                CPad::UpdatePads();

                if (dontCreateVideoPlayer || !mediaControl || ControlsManager.GetJoyButtonJustDown() ||
                    CPad::GetPad(0)->NewState.CheckForInput() || CPad::GetPad(0)->GetLeftMouseButtonJustDown() ||
                    CPad::GetPad(0)->GetReturnJustDown() || CPad::GetPad(0)->GetKeyJustDown(' ') ||
                    CPad::GetPad(0)->GetAltJustDown() || CPad::GetPad(0)->GetTabJustDown())
                {
                    gGameState++;
                }

                break;

            case GS_INIT_INTRO_MPEG:
                if (mediaControl)
                {
                    mediaControl->Stop();
                }

                ReleaseVideoPlayer();

                if (FrontEndMenuManager.OS_Language == 0x0c || FrontEndMenuManager.OS_Language == 0x07)
                {
                    CreateVideoPlayer(cmdShow, "movies\\GTAtitlesGER.mpg");
                }
                else
                {
                    CreateVideoPlayer(cmdShow, "movies\\GTAtitles.mpg");
                }

                gGameState = GS_INTRO_MPEG;
                break;

            case GS_INIT_ONCE:
                if (mediaControl)
                {
                    mediaControl->Stop();
                }

                ReleaseVideoPlayer();

#ifdef GTASA_PORT_SAMP
                if (PortSampOnlyMode())
                {
                    if (!CGame::InitialiseEssentialsAfterRW())
                        RsGlobal.quit = TRUE;
                    CGame::InitialiseCoreDataAfterRW();
                    gGameState = GS_INIT_PLAYING_GAME;
                    break;
                }
#endif
                CLoadingScreen::Init(true, false);
                CLoadingScreen::DoPCTitleFadeIn();
                if (!CGame::InitialiseEssentialsAfterRW())
                    RsGlobal.quit = TRUE;
                CGame::InitialiseCoreDataAfterRW();
                gGameState = GS_INIT_FRONTEND;
                break;
            case GS_INIT_FRONTEND:
                FrontEndMenuManager.m_field33 = true;
                FrontEndMenuManager.m_MainMenu = true;
                if (videoModeNotSelected) {
                    FrontEndMenuManager.m_PrefsResolution = GcurSelVM;
                    FrontEndMenuManager.m_PrefsResolutionDisp = GcurSelVM;
                    videoModeNotSelected = FALSE;
                }
                gGameState = GS_FRONTEND;
                CLoadingScreen::DoPCTitleFadeOut();
                break;
            case GS_FRONTEND:
                if (!windowMinimised)
                    RsEventHandler(rsFRONTENDIDLE, NULL);
                // a test run (no input): $GTASA_PORT_PLAY leaves the menu at once, as "start game" does. The menu
                // also ends the user pause its opening started (CMenuManager's exit, Frontend.cpp), or the game's
                // timer stays paused: no fade in (DoFade returns), and a dark screen over the last loading screen.
                // The exit also sets the brightness's gamma ramp
                if (getenv("GTASA_PORT_PLAY") && FrontEndMenuManager.m_field5c) {
                    FrontEndMenuManager.m_field5c = false;
                    CTimer::EndUserPause();
                    gamma.setGamma(FrontEndMenuManager.m_field3c / BRIGHTNESS_GAMMA_SCALE, true);
                }
                if (FrontEndMenuManager.m_field5c && !FrontEndMenuManager.WantsToLoad)
                    break;
                gGameState = GS_INIT_PLAYING_GAME;
                if (!FrontEndMenuManager.WantsToLoad)
                    break;
                // fall through, as osw.cpp's does
            case GS_INIT_PLAYING_GAME:
#ifdef GTASA_PORT_SAMP
                if (PortSampOnlyMode())
                {
                    InitialiseGame();
                    gGameState = GS_PLAYING_GAME;
                    FrontEndMenuManager.m_MainMenu = false;
                    AudioEngine.InitialisePostLoading();
                    SampLog("world loaded, entering SA-MP play state");
                    break;
                }
#endif
                AudioEngine.StartLoadingTune();
                InitialiseGame();
                gGameState = GS_PLAYING_GAME;
                FrontEndMenuManager.m_MainMenu = false;
                AudioEngine.InitialisePostLoading();
                // a test run's: $GTASA_PORT_FRAMELIMITER=0 or 1 sets the menu's frame limiter whatever the settings
                // say, to measure with it off (#4654)
                if (const char *limiter = getenv("GTASA_PORT_FRAMELIMITER"))
                    FrontEndMenuManager.m_PrefsFrameLimiter = atoi(limiter) != 0;
                break;
            case GS_PLAYING_GAME: {
#ifdef GTASA_PORT_SAMP
                if (PortSampOnlyMode())
                    PortSampTick();
#endif
#if defined(GTA_FIXES)
                if (bRWInitialised) {  // the frame limit (#4932)
                    WaitForFrameLimit();
                    RsEventHandler(rsIDLE, (void *)TRUE);
                }
#else
                float cycles = (float)CTimer::GetCurrentTimeInCycles();
                float ms = cycles / (float)CTimer::GetCyclesPerMillisecond();
                if (bRWInitialised &&
                    ((!FrontEndMenuManager.m_PrefsFrameLimiter && CReplay::Mode != REPLAY_MODE_PLAYBACK &&
                      !AudioEngine.IsBeatInfoPresent()) ||
                     1000.0f / RsGlobal.maxFPS < ms))
                    RsEventHandler(rsIDLE, (void *)TRUE);
                // the port's: osw.cpp spins through the frame limiter's wait (a core at 100% for the 25 fps of
                // RsGlobal.maxFPS); this sleeps through it but its last millisecond, so the frame starts when it
                // did (#4654)
                else if (bRWInitialised && 1000.0f / RsGlobal.maxFPS - ms > 2.0f)
                    usleep((useconds_t)((1000.0f / RsGlobal.maxFPS - ms - 1.0f) * 1000.0f));
#endif
                if (rateTrace)
                    TraceGameRate();
                // a test pad file's "mode <n>": the menu's resolution change (Frontend_PC.cpp's), for tests of the
                // renderers' mode changes in play (#4719)
                int testMode = PortTakeTestModeRequest();
                if (testMode >= 0 && testMode < RwEngineGetNumVideoModes()) {
                    FrontEndMenuManager.m_PrefsResolution = FrontEndMenuManager.m_PrefsResolutionDisp = testMode;
                    CSettings__SetCurrentVideoMode(testMode);
                    CPostEffects::DoScreenModeDependentInitializations();
                }
                break;
            }
            }
            bWindowActive = TRUE;
        }

        bRWInitialised = FALSE;
        FrontEndMenuManager.UnloadTextures();
        if (!FrontEndMenuManager.m_WantsToRestartGame)
            break;

        CCheat::ResetCheats();
        CPad::StopPadsShaking();
        CTimer::Stop();
        if (FrontEndMenuManager.WantsToLoad) {
            CGame::ShutDownForRestart();
            CGame::InitialiseWhenRestarting();
            FrontEndMenuManager.WantsToLoad = false;
        } else if (firstRun) {
            CTimer::Stop();
            gGameState = FrontEndMenuManager.m_field5e == 1 ? GS_INIT_FRONTEND : GS_INIT_PLAYING_GAME;
        } else {
            CCheat::ResetCheats();
            CGame::ShutDownForRestart();
            CTimer::Stop();
            CGame::InitialiseWhenRestarting();
        }
        firstRun = false;
        FrontEndMenuManager.m_field5e = false;
        FrontEndMenuManager.m_WantsToRestartGame = false;
    }

    if (gGameState == GS_PLAYING_GAME)
        CGame::Shutdown();
    // osw.cpp shuts the audio engine down whatever the state, but it is only initialised in GS_INIT_ONCE
    // (CGame::InitialiseCoreDataAfterRW). Quitting during the start-up movies would reach Shutdown's
    // ReportFrontendAudioEvent, which reads CAEAudioEntity::m_pAudioEventVolumes while it is still NULL: a crash
    // in the original too (AddAudioEvent at 0x4dd5a3). The port skips it until the engine has been set up (#4563).
    if (gGameState > GS_INIT_ONCE)
        AudioEngine.Shutdown();
    FreeVideoModeList();
    RsEventHandler(rsRWTERMINATE, NULL);
    PortWindowDestroy();
    RsEventHandler(rsTERMINATE, NULL);
    PortWindowShutdown();
    CMemoryMgr::Shutdown();
    return 0;
}
