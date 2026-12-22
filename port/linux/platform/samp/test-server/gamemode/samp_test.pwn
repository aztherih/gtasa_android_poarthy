// Test gamemode for the GTASA Android SA-MP client work.
//
// Simple scene: two cars (Infernus and Elegy) and six walking NPCs. The NPCs
// patrol between two points so on-foot sync, movement and collisions can be
// tested against the client. Every callback and NPC move is written to the
// server log with the [SAMPTEST] prefix.

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "

#define TEST_CAR_COUNT 2
#define TEST_NPC_COUNT 6

new const Float:gSpawnPos[4] = {-1291.6622, 2513.7566, 87.0500, 355.0};

// ---- static vehicles -------------------------------------------------------

new const gCarModel[TEST_CAR_COUNT] = {
    411, // Infernus
    562  // Elegy
};

new const Float:gCarPos[TEST_CAR_COUNT][4] = {
    {-1290.0, 2521.0, 87.05, 0.0},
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
    "TestNpc5"
};

new const gNpcSkin[TEST_NPC_COUNT] = {7, 10, 23, 29, 60, 88};

// Keep all paths on the open sand south of the spawn point. The old paths
// crossed the building wall near the parked cars.
new const Float:gNpcWaypoints[TEST_NPC_COUNT][2][3] = {
    {{-1298.0, 2504.0, 87.05}, {-1298.0, 2511.0, 87.05}},
    {{-1295.0, 2512.0, 87.05}, {-1295.0, 2505.0, 87.05}},
    {{-1292.0, 2504.0, 87.05}, {-1292.0, 2511.0, 87.05}},
    {{-1289.0, 2512.0, 87.05}, {-1289.0, 2505.0, 87.05}},
    {{-1286.0, 2504.0, 87.05}, {-1286.0, 2511.0, 87.05}},
    {{-1283.0, 2512.0, 87.05}, {-1283.0, 2505.0, 87.05}}
};

new gNpcs[TEST_NPC_COUNT];
new gNpcSpawned[TEST_NPC_COUNT];
new gNpcStarted[TEST_NPC_COUNT];
new gNpcWaypoint[TEST_NPC_COUNT];
new gNpcCount = 0;
new gNpcSpawnedCount = 0;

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

    SetTimer("SampNpcPatrol", 1000, true);
    SetTimer("SampStatusLog", 30000, true);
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
        MoveNpcToWaypoint(gNpcs[i], i);
    }
    return 1;
}

public OnPlayerConnect(playerid)
{
    new name[MAX_PLAYER_NAME + 1];
    GetPlayerName(playerid, name, sizeof(name));
    gPlayerCount++;
    printf(LOG_TAG "OnPlayerConnect: player=%d name='%s' players=%d", playerid, name, gPlayerCount);

    SendClientMessage(playerid, 0xFFD700FF, "Welcome to the GTASA SA-MP test server!");
    SendClientMessage(playerid, 0xFFFFFFFF, "Test scene: 2 cars (Infernus, Elegy) and 6 walking NPCs.");
    SendClientMessage(playerid, 0xFFFFFFFF, "/pos = show your coordinates, /help = commands.");
    SetPlayerColor(playerid, 0x33AA33FF);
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

    SendClientMessage(playerid, 0xFFD700FF, "Test scene: 2 cars (Infernus, Elegy) and 6 walking NPCs.");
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
        SendClientMessage(playerid, 0xFFFFFFFF, "Test scene: 2 cars (Infernus, Elegy) and 6 walking NPCs.");
        SendClientMessage(playerid, 0xFFFFFFFF, "/pos = show your coordinates in chat and the server log");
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
    return 0;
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
