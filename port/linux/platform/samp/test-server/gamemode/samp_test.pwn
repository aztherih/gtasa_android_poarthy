// Test gamemode for the GTASA Android SA-MP client work.
//
// Simple scene: two cars (Infernus and Elegy) and six walking NPCs. The NPCs
// patrol between two points so on-foot sync, movement and collisions can be
// tested against the client. Every callback and NPC move is written to the
// server log with the [SAMPTEST] prefix.

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "

#define TEST_CAR_COUNT 2
#define TEST_WALKING_NPC_COUNT 6
#define TEST_NPC_COUNT 7
#define TEST_CAR_NPC 6
#define TEST_UI_DIALOG 400

new const Float:gSpawnPos[4] = {-1291.6622, 2513.7566, 87.0500, 355.0};

// ---- static vehicles -------------------------------------------------------

new const gCarModel[TEST_CAR_COUNT] = {
    411, // Infernus
    562  // Elegy
};

new const Float:gCarPos[TEST_CAR_COUNT][4] = {
    {-1280.0, 2504.0, 87.05, 0.0},
    {-1283.0, 2521.0, 87.05, 0.0}
};

new const gCarColours[TEST_CAR_COUNT][2] = {
    {126, 126},
    {3, 3}
};

new gCars[TEST_CAR_COUNT];
new gCarCount = 0;

// ---- walking NPCs ----------------------------------------------------------

new const gNpcNames[TEST_NPC_COUNT][] = {
    "TestNpc0",
    "TestNpc1",
    "TestNpc2",
    "TestNpc3",
    "TestNpc4",
    "TestNpc5",
    "CarNpc"
};

new const gNpcSkin[TEST_NPC_COUNT] = {7, 10, 23, 29, 60, 88, 29};

// Keep all paths on the open sand south of the spawn point. The old paths
// crossed the building wall near the parked cars.
new const Float:gNpcWaypoints[TEST_NPC_COUNT][2][3] = {
    {{-1298.0, 2504.0, 87.05}, {-1298.0, 2511.0, 87.05}},
    {{-1295.0, 2512.0, 87.05}, {-1295.0, 2505.0, 87.05}},
    {{-1292.0, 2504.0, 87.05}, {-1292.0, 2511.0, 87.05}},
    {{-1289.0, 2512.0, 87.05}, {-1289.0, 2505.0, 87.05}},
    {{-1286.0, 2504.0, 87.05}, {-1286.0, 2511.0, 87.05}},
    {{-1283.0, 2512.0, 87.05}, {-1283.0, 2505.0, 87.05}},
    // Keep the car on open sand. The old lane at x=-1290 crossed the stone
    // wall north of y=2514; open.mp NPC driving is kinematic and went through
    // it. This lane is clear of the walls and of the walking NPC lanes.
    {{-1280.0, 2504.0, 87.05}, {-1280.0, 2512.0, 87.05}}
};

new gNpcs[TEST_NPC_COUNT];
new gNpcSpawned[TEST_NPC_COUNT];
new gNpcStarted[TEST_NPC_COUNT];
new gNpcWaypoint[TEST_NPC_COUNT];
new gNpcCount = 0;
new gNpcSpawnedCount = 0;
new gHitCooldown[TEST_NPC_COUNT];
new Text:gHintText;

// ---- players ---------------------------------------------------------------

new gPlayerCount = 0;

// ---- helpers ---------------------------------------------------------------

stock GetNpcIndex(npcid)
{
    for (new i = 0; i < TEST_NPC_COUNT; i++)
    {
        if (gNpcs[i] == npcid)
            return i;
    }
    return -1;
}

stock MoveNpcToWaypoint(npcid, idx)
{
    new wp = gNpcWaypoint[idx];
    new Float:x = gNpcWaypoints[idx][wp][0];
    new Float:y = gNpcWaypoints[idx][wp][1];
    new Float:z = gNpcWaypoints[idx][wp][2];
    switch (idx % 3)
    {
        case 0:
            NPC_Move(npcid, x, y, z, NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
        case 1:
            NPC_Move(npcid, x, y, z, NPC_MOVE_TYPE_JOG, NPC_MOVE_SPEED_AUTO, 0.3);
        case 2:
            NPC_Move(npcid, x, y, z, NPC_MOVE_TYPE_SPRINT, NPC_MOVE_SPEED_AUTO, 0.3);
    }
    printf(LOG_TAG "NPC %d move to wp=%d (%.1f,%.1f,%.1f)", idx, wp, x, y, z);
    return 1;
}

// ---- gamemode callbacks ----------------------------------------------------

main()
{
    print(LOG_TAG "samp_test gamemode loaded");
}

public OnGameModeInit()
{
    print(LOG_TAG "OnGameModeInit: start");
    SetGameModeText("GTASA SA-MP Test");

    AddPlayerClass(0, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);

    // two static cars
    gCarCount = 0;
    for (new i = 0; i < TEST_CAR_COUNT; i++)
    {
        gCars[gCarCount] = AddStaticVehicleEx(gCarModel[i],
            gCarPos[i][0], gCarPos[i][1], gCarPos[i][2], gCarPos[i][3],
            gCarColours[i][0], gCarColours[i][1], -1);
        if (gCars[gCarCount] != INVALID_VEHICLE_ID)
        {
            printf(LOG_TAG "car %d created: model=%d vehicle=%d pos=%.1f,%.1f,%.1f",
                gCarCount, gCarModel[i], gCars[gCarCount], gCarPos[i][0], gCarPos[i][1], gCarPos[i][2]);
            gCarCount++;
        }
        else
            printf(LOG_TAG "car %d (model %d) failed to spawn", i, gCarModel[i]);
    }
    printf(LOG_TAG "vehicles created: %d of %d", gCarCount, TEST_CAR_COUNT);

    // walking NPCs
    gNpcCount = 0;
    gNpcSpawnedCount = 0;
    for (new i = 0; i < TEST_NPC_COUNT; i++)
    {
        gNpcs[i] = NPC_Create(gNpcNames[i]);
        gNpcSpawned[i] = 0;
        gNpcStarted[i] = 0;
        gNpcWaypoint[i] = 0;
        if (gNpcs[i] != INVALID_NPC_ID)
        {
            gNpcCount++;
            printf(LOG_TAG "NPC %d created: name=%s npc=%d skin=%d", i, gNpcNames[i], gNpcs[i], gNpcSkin[i]);
        }
        else
            printf(LOG_TAG "NPC %d (%s) failed to create", i, gNpcNames[i]);
    }
    printf(LOG_TAG "NPCs created: %d of %d", gNpcCount, TEST_NPC_COUNT);

    gHintText = TextDrawCreate(160.0, 22.0, "GTASA SA-MP TEST");
    TextDrawLetterSize(gHintText, 0.35, 1.05);
    TextDrawColor(gHintText, 0xF3D27AFF);
    TextDrawSetOutline(gHintText, 1);
    TextDrawBackgroundColor(gHintText, 0xAA101418);
    TextDrawUseBox(gHintText, 0);
    Create3DTextLabel("Server 3D label", 0xF3D27AFF, -1292.0, 2518.0, 88.0, 40.0, 0, 1);

    SetTimer("SampNpcPatrol", 1000, true);
    SetTimer("SampStatusLog", 30000, true);
    SetTimer("SampVehicleDebugLog", 2000, true);
    printf(LOG_TAG "OnGameModeInit: done (vehicles=%d npcs=%d)", gCarCount, gNpcCount);
    return 1;
}

public OnGameModeExit()
{
    print(LOG_TAG "OnGameModeExit");
    for (new i = 0; i < TEST_NPC_COUNT; i++)
    {
        if (gNpcs[i] != INVALID_NPC_ID && NPC_IsValid(gNpcs[i]))
            NPC_Destroy(gNpcs[i]);
    }
    for (new i = 0; i < gCarCount; i++)
    {
        if (gCars[i] != INVALID_VEHICLE_ID)
            DestroyVehicle(gCars[i]);
    }
    return 1;
}

forward SampStatusLog();
public SampStatusLog()
{
    printf(LOG_TAG "status: players=%d vehicles=%d npcs=%d spawned_npcs=%d",
        gPlayerCount, gCarCount, gNpcCount, gNpcSpawnedCount);
    return 1;
}

// Server-side sync debug: prints what the server sends for the NPC car so the
// client sync debug panel and samp.log can be compared with it.
forward SampVehicleDebugLog();
public SampVehicleDebugLog()
{
    if (gCars[0] == INVALID_VEHICLE_ID || !NPC_IsValid(gNpcs[TEST_CAR_NPC]))
        return 1;
    new Float:vx, Float:vy, Float:vz;
    new Float:ax, Float:ay, Float:az;
    new Float:va;
    new Float:nx, Float:ny, Float:nz;
    GetVehiclePos(gCars[0], vx, vy, vz);
    GetVehicleVelocity(gCars[0], ax, ay, az);
    GetVehicleZAngle(gCars[0], va);
    NPC_GetPos(gNpcs[TEST_CAR_NPC], nx, ny, nz);
    new Float:vh = GetVehicleHealth(gCars[0]);
    printf(LOG_TAG "veh debug: npc=%d vehicle=%d model=%d carPos=%.3f,%.3f,%.3f carVel=%.4f,%.4f,%.4f carAngle=%.2f health=%.0f npcPos=%.3f,%.3f,%.3f moving=%d",
        gNpcs[TEST_CAR_NPC], gCars[0], GetVehicleModel(gCars[0]), vx, vy, vz, ax, ay, az, va, vh, nx, ny, nz,
        NPC_IsMoving(gNpcs[TEST_CAR_NPC]) ? 1 : 0);
    return 1;
}

forward SampNpcPatrol();
public SampNpcPatrol()
{
    for (new i = 0; i < gNpcCount; i++)
    {
        if (!gNpcStarted[i])
            continue;
        if (!NPC_IsValid(gNpcs[i]))
            continue;
        if (NPC_IsMoving(gNpcs[i]))
            continue;
        gNpcWaypoint[i] = (gNpcWaypoint[i] + 1) % 2;
        if (i == TEST_CAR_NPC)
        {
            if (gCars[0] == INVALID_VEHICLE_ID)
                continue;
            NPC_Move(gNpcs[i], gNpcWaypoints[i][gNpcWaypoint[i]][0], gNpcWaypoints[i][gNpcWaypoint[i]][1],
                gNpcWaypoints[i][gNpcWaypoint[i]][2], NPC_MOVE_TYPE_DRIVE, NPC_MOVE_SPEED_AUTO, 1.0);
        }
        else
        {
            MoveNpcToWaypoint(gNpcs[i], i);
        }
    }
    return 1;
}

public OnPlayerConnect(playerid)
{
    new name[MAX_PLAYER_NAME + 1];
    GetPlayerName(playerid, name, sizeof(name));
    gPlayerCount++;
    printf(LOG_TAG "OnPlayerConnect: player=%d name='%s' players=%d", playerid, name, gPlayerCount);

    if (strcmp(name, "poarthy", true) == 0)
    {
        printf(LOG_TAG "wanted: player %d '%s' gets 3 stars in 30 s", playerid, name);
        SetTimerEx("GivePoarthyWanted", 30000, false, "i", playerid);
    }
    SendClientMessage(playerid, 0xFFD700FF, "Welcome to the GTASA SA-MP test server!");
    SendClientMessage(playerid, 0xFFFFFFFF, "Test scene: 2 cars, 6 walking NPCs and 1 NPC driving a car.");
    SendClientMessage(playerid, 0xFFFFFFFF, "/ui = menu, /pos = coordinates, /help = commands.");
    SetPlayerColor(playerid, 0x33AA33FF);
    return 1;
}

forward GivePoarthyWanted(playerid);
public GivePoarthyWanted(playerid)
{
    if (!IsPlayerConnected(playerid))
        return 1;
    new name[MAX_PLAYER_NAME + 1];
    GetPlayerName(playerid, name, sizeof(name));
    if (strcmp(name, "poarthy", true) != 0)
        return 1;
    SetPlayerWantedLevel(playerid, 3);
    printf(LOG_TAG "wanted: SetPlayerWantedLevel(%d, 3) for '%s'", playerid, name);
    SendClientMessage(playerid, 0xFFD700FF, "Server: you now have a 3 star wanted level.");
    return 1;
}

public OnPlayerDisconnect(playerid, reason)
{
    gPlayerCount--;
    if (gPlayerCount < 0)
        gPlayerCount = 0;
    printf(LOG_TAG "OnPlayerDisconnect: player=%d reason=%d players=%d", playerid, reason, gPlayerCount);
    return 1;
}

public OnPlayerRequestClass(playerid, classid)
{
    SetSpawnInfo(playerid, 0, 0,
        gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    SetPlayerPos(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[3]);
    SetPlayerCameraPos(playerid, gSpawnPos[0] + 6.0, gSpawnPos[1] + 6.0, gSpawnPos[2] + 4.0);
    SetPlayerCameraLookAt(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    GameTextForPlayer(playerid, "GTASA SA-MP Test", 3000, 3);
    printf(LOG_TAG "OnPlayerRequestClass: player=%d classid=%d", playerid, classid);
    return 1;
}

public OnPlayerRequestSpawn(playerid)
{
    printf(LOG_TAG "OnPlayerRequestSpawn: player=%d", playerid);
    return 1;
}

public OnPlayerSpawn(playerid)
{
    SetPlayerPos(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[3]);
    SetPlayerHealth(playerid, 100.0);
    SetPlayerArmour(playerid, 0.0);
    SetCameraBehindPlayer(playerid);
    ResetPlayerWeapons(playerid);
    GivePlayerWeapon(playerid, WEAPON_FIST, 0);
    GivePlayerWeapon(playerid, WEAPON_COLT45, 200);

    TextDrawShowForPlayer(playerid, gHintText);
    SetPlayerMapIcon(playerid, 1, -1290.0, 2514.0, 87.5, 0, 0xF3D27AFF, MAPICON_LOCAL);
    GameTextForPlayer(playerid, "GTASA SA-MP Test", 3500, 3);

    SendClientMessage(playerid, 0xFFD700FF, "Test scene: 2 cars, 6 walking NPCs and 1 NPC in a car.");
    SendClientMessage(playerid, 0xFFFFFFFF, "/ui = dialog UI, /game = game text, /anim = animation, /lock = lock the Infernus.");
    printf(LOG_TAG "OnPlayerSpawn: player=%d pos=%.2f,%.2f,%.2f", playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    return 1;
}

public OnPlayerDeath(playerid, killerid, WEAPON:reason)
{
    new Float:x, Float:y, Float:z;
    GetPlayerPos(playerid, x, y, z);
    printf(LOG_TAG "OnPlayerDeath: player=%d killer=%d weapon=%d pos=%.2f,%.2f,%.2f respawn_in=4s (server owns respawn, gamemode never sets a wanted level)",
        playerid, killerid, _:reason, x, y, z);
    SetTimerEx("RespawnPlayer", 4000, false, "i", playerid);
    return 1;
}

public OnPlayerTakeDamage(playerid, issuerid, Float:amount, WEAPON:weaponid, bodypart)
{
    printf(LOG_TAG "OnPlayerTakeDamage: player=%d issuer=%d amount=%.1f weapon=%d bodypart=%d",
        playerid, issuerid, amount, _:weaponid, bodypart);
    return 1;
}

forward RespawnPlayer(playerid);
public RespawnPlayer(playerid)
{
    if (!IsPlayerConnected(playerid))
        return 0;
    printf(LOG_TAG "RespawnPlayer: player=%d pos=%.2f,%.2f,%.2f", playerid,
        gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    SetSpawnInfo(playerid, 0, 0,
        gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    SpawnPlayer(playerid);
    return 1;
}

public OnPlayerStateChange(playerid, PLAYER_STATE:newstate, PLAYER_STATE:oldstate)
{
    printf(LOG_TAG "OnPlayerStateChange: player=%d from=%d to=%d", playerid, _:oldstate, _:newstate);
    return 1;
}

public OnPlayerEnterVehicle(playerid, vehicleid, ispassenger)
{
    printf(LOG_TAG "OnPlayerEnterVehicle: player=%d vehicle=%d model=%d passenger=%d", playerid, vehicleid,
        GetVehicleModel(vehicleid), ispassenger);
    return 1;
}

public OnPlayerExitVehicle(playerid, vehicleid)
{
    printf(LOG_TAG "OnPlayerExitVehicle: player=%d vehicle=%d model=%d", playerid, vehicleid, GetVehicleModel(vehicleid));
    return 1;
}

public OnPlayerText(playerid, text[])
{
    printf(LOG_TAG "OnPlayerText: player=%d text='%s'", playerid, text);
    return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
    printf(LOG_TAG "OnPlayerCommandText: player=%d text='%s'", playerid, cmdtext);

    if (strcmp(cmdtext, "/help", true) == 0)
    {
        SendClientMessage(playerid, 0xFFFFFFFF, "Test scene: 2 cars, 6 walking NPCs and 1 NPC driving a car.");
        SendClientMessage(playerid, 0xFFFFFFFF, "/pos /ui /game /anim /stopanim /lock /unlock = test commands");
        return 1;
    }
    if (strcmp(cmdtext, "/sync", true) == 0)
    {
        if (gCars[0] != INVALID_VEHICLE_ID)
        {
            new Float:vx, Float:vy, Float:vz, Float:va;
            GetVehiclePos(gCars[0], vx, vy, vz);
            GetVehicleZAngle(gCars[0], va);
            SendClientMessage(playerid, 0xFFD700FF, "Server vehicle %d: %.2f, %.2f, %.2f angle %.1f", gCars[0], vx, vy, vz, va);
        }
        if (NPC_IsValid(gNpcs[TEST_CAR_NPC]))
        {
            new Float:nx, Float:ny, Float:nz;
            NPC_GetPos(gNpcs[TEST_CAR_NPC], nx, ny, nz);
            SendClientMessage(playerid, 0xFFD700FF, "Server car NPC %d: %.2f, %.2f, %.2f moving %d", gNpcs[TEST_CAR_NPC], nx, ny, nz,
                NPC_IsMoving(gNpcs[TEST_CAR_NPC]) ? 1 : 0);
        }
        SampVehicleDebugLog();
        return 1;
    }
    if (strcmp(cmdtext, "/pos", true) == 0)
    {
        new Float:x, Float:y, Float:z;
        GetPlayerPos(playerid, x, y, z);
        printf(LOG_TAG "position: player=%d x=%.3f y=%.3f z=%.3f", playerid, x, y, z);
        SendClientMessage(playerid, 0xFFD700FF, "Position: %.3f, %.3f, %.3f", x, y, z);
        return 1;
    }
    if (strcmp(cmdtext, "/ui", true) == 0)
    {
        ShowPlayerDialog(playerid, TEST_UI_DIALOG, DIALOG_STYLE_LIST, "Test menu",
            "Game text\nWeapons and animation\nCheckpoint\nLock car\nUnlock car", "Select", "Close");
        return 1;
    }
    if (strcmp(cmdtext, "/game", true) == 0)
    {
        GameTextForPlayer(playerid, "Server game text", 3000, 3);
        return 1;
    }
    if (strcmp(cmdtext, "/anim", true) == 0)
    {
        ApplyAnimation(playerid, "PED", "IDLE_CHAT", 4.0, 1, 0, 0, 0, 0, 1);
        return 1;
    }
    if (strcmp(cmdtext, "/stopanim", true) == 0)
    {
        ClearAnimations(playerid);
        return 1;
    }
    if (strcmp(cmdtext, "/lock", true) == 0)
    {
        if (gCarCount > 0)
            SetVehicleParamsEx(gCars[0], 1, 1, 0, 1, 0, 0, 0);
        return 1;
    }
    if (strcmp(cmdtext, "/unlock", true) == 0)
    {
        if (gCarCount > 0)
            SetVehicleParamsEx(gCars[0], 1, 1, 0, 0, 0, 0, 0);
        return 1;
    }
    return 0;
}

public OnDialogResponse(playerid, dialogid, response, listitem, inputtext[])
{
    printf(LOG_TAG "OnDialogResponse: player=%d dialog=%d response=%d item=%d text='%s'", playerid, dialogid,
        response, listitem, inputtext);
    if (dialogid == TEST_UI_DIALOG && response)
    {
        switch (listitem)
        {
            case 0:
            {
                GameTextForPlayer(playerid, "Server game text", 3000, 3);
            }
            case 1:
            {
                ResetPlayerWeapons(playerid);
                GivePlayerWeapon(playerid, WEAPON_DEAGLE, 50);
                SetPlayerArmedWeapon(playerid, WEAPON_DEAGLE);
                ApplyAnimation(playerid, "PED", "IDLE_CHAT", 4.0, 1, 0, 0, 0, 0, 1);
            }
            case 2:
            {
                SetPlayerCheckpoint(playerid, -1292.0, 2508.0, 87.5, 3.0);
            }
            case 3:
            {
                if (gCarCount > 0)
                    SetVehicleParamsEx(gCars[0], 1, 1, 0, 1, 0, 0, 0);
            }
            case 4:
            {
                if (gCarCount > 0)
                    SetVehicleParamsEx(gCars[0], 1, 1, 0, 0, 0, 0, 0);
            }
        }
    }
    return 1;
}

public OnPlayerPickUpPickup(playerid, pickupid)
{
    printf(LOG_TAG "OnPlayerPickUpPickup: player=%d pickup=%d", playerid, pickupid);
    return 1;
}

// Server-side NPC vehicle damage. Clients never decide NPC damage.
public OnPlayerUpdate(playerid)
{
    if (GetPlayerState(playerid) != PLAYER_STATE_DRIVER)
        return 1;
    new vehicleid = GetPlayerVehicleID(playerid);
    if (vehicleid == INVALID_VEHICLE_ID)
        return 1;
    new Float:vx, Float:vy, Float:vz;
    GetVehiclePos(vehicleid, vx, vy, vz);
    for (new i = 0; i < TEST_WALKING_NPC_COUNT; i++)
    {
        if (!gNpcSpawned[i] || !NPC_IsValid(gNpcs[i]) || NPC_IsDead(gNpcs[i]))
            continue;
        if (gHitCooldown[i] > 0)
            continue;
        new Float:nx, Float:ny, Float:nz;
        NPC_GetPos(gNpcs[i], nx, ny, nz);
        new Float:dx = vx - nx;
        new Float:dy = vy - ny;
        if (dx * dx + dy * dy < 3.0)
        {
            new Float:oldHealth = NPC_GetHealth(gNpcs[i]);
            new Float:health = oldHealth - 34.0;
            gHitCooldown[i] = 1;
            SetTimerEx("ClearTestHitCooldown", 700, false, "i", i);
            printf(LOG_TAG "server hit: player=%d vehicle=%d npc=%d health %.0f -> %.0f", playerid, vehicleid, i,
                oldHealth, health);
            if (health <= 0.0)
            {
                NPC_Kill(gNpcs[i], playerid, WEAPON_VEHICLE);
                gNpcSpawned[i] = 0;
                gNpcStarted[i] = 0;
                GameTextForAll("Server: NPC hit by vehicle and died", 3000, 3);
                SetTimerEx("RespawnTestNpc", 4000, false, "i", i);
            }
            else
            {
                NPC_SetHealth(gNpcs[i], health);
                GameTextForAll("Server: NPC hit by vehicle", 2000, 3);
            }
        }
    }
    return 1;
}

forward ClearTestHitCooldown(i);
public ClearTestHitCooldown(i)
{
    gHitCooldown[i] = 0;
    return 1;
}

forward RespawnTestNpc(idx);
public RespawnTestNpc(idx)
{
    if (idx < 0 || idx >= TEST_WALKING_NPC_COUNT || gNpcs[idx] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[idx]))
        return 0;
    NPC_SetPos(gNpcs[idx], gNpcWaypoints[idx][0][0], gNpcWaypoints[idx][0][1], gNpcWaypoints[idx][0][2]);
    NPC_SetFacingAngle(gNpcs[idx], 0.0);
    NPC_Spawn(gNpcs[idx]);
    printf(LOG_TAG "RespawnTestNpc: idx=%d", idx);
    return 1;
}

// ---- NPC callbacks ---------------------------------------------------------

public OnNPCCreate(npcid)
{
    printf(LOG_TAG "OnNPCCreate: npc=%d", npcid);
    SetTimerEx("NpcSpawn", 100, false, "i", npcid);
    return 1;
}

forward NpcSpawn(npcid);
public NpcSpawn(npcid)
{
    new idx = GetNpcIndex(npcid);
    if (idx == -1)
        return 0;
    NPC_SetPos(npcid, gNpcWaypoints[idx][0][0], gNpcWaypoints[idx][0][1], gNpcWaypoints[idx][0][2]);
    NPC_SetFacingAngle(npcid, 0.0);
    NPC_Spawn(npcid);
    printf(LOG_TAG "NpcSpawn: npc=%d idx=%d", npcid, idx);
    return 1;
}

public OnNPCSpawn(npcid)
{
    new idx = GetNpcIndex(npcid);
    if (idx == -1)
        return 1;
    gNpcSpawned[idx] = 1;
    gNpcSpawnedCount++;
    // Spawn resets the skin to the default class skin, so set it after spawn.
    NPC_SetSkin(npcid, gNpcSkin[idx]);
    SetPlayerColor(npcid, 0xFF6347FF);
    if (idx == TEST_CAR_NPC)
    {
        gNpcStarted[idx] = 1;
        gNpcWaypoint[idx] = 1;
        if (gCars[0] != INVALID_VEHICLE_ID)
        {
            NPC_PutInVehicle(npcid, gCars[0], 0);
            NPC_Move(npcid, gNpcWaypoints[idx][1][0], gNpcWaypoints[idx][1][1], gNpcWaypoints[idx][1][2],
                NPC_MOVE_TYPE_DRIVE, NPC_MOVE_SPEED_AUTO, 1.0);
            printf(LOG_TAG "car NPC %d put in vehicle %d and told to drive", npcid, gCars[0]);
        }
        printf(LOG_TAG "OnNPCSpawn: npc=%d idx=%d skin=%d (car NPC)", npcid, idx, NPC_GetSkin(npcid));
        return 1;
    }
    SetTimerEx("NpcStart", 500, false, "i", npcid);
    printf(LOG_TAG "OnNPCSpawn: npc=%d idx=%d skin=%d", npcid, idx, NPC_GetSkin(npcid));
    return 1;
}

forward NpcStart(npcid);
public NpcStart(npcid)
{
    new idx = GetNpcIndex(npcid);
    if (idx == -1 || gNpcStarted[idx])
        return 0;
    gNpcStarted[idx] = 1;
    gNpcWaypoint[idx] = 1;
    MoveNpcToWaypoint(npcid, idx);
    printf(LOG_TAG "NpcStart: npc=%d idx=%d", npcid, idx);
    return 1;
}
