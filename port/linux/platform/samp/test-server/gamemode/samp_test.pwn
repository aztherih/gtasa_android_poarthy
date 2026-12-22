// Test gamemode for the GTASA Android SA-MP client work.
//
// Several modes, static vehicles for physics/sync checks, walking actors and
// NPC-driven trains. Mode is chosen in class selection or with /mode <0-3>.
// Every callback and mode switch is written to the server log with the
// [SAMPTEST] prefix so behavior can be read from log.txt.

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "

#define MODE_COUNT 4
#define MODE_VEHICLES 0
#define MODE_NPC 1
#define MODE_DM 2
#define MODE_FREEROAM 3

#define TEST_ACTOR_COUNT 10
#define MAX_TRAINS 5
#define TRAIN_MODEL 538
#define TRAIN_NPC_SKIN 7

new const gModeNames[MODE_COUNT][] = {
    "Vehicle Playground",
    "NPC Showcase",
    "Deathmatch",
    "Free Roam"
};

// Spawn point and facing angle of each mode.
new const Float:gSpawnPos[MODE_COUNT][4] = {
    {-1291.6622, 2513.7566, 87.0500, 355.0},   // Red County hill (Vehicle Playground)
    {1700.7551, -1953.6531, 14.8756, 190.0},   // Unity Station platform (NPC Showcase)
    {2495.2000, -1695.2000, 13.5000, 180.0},   // Grove Street (Deathmatch)
    {2495.2000, -1695.2000, 13.5000, 0.0}      // Grove Street (Free Roam)
};

// ---- static vehicles -------------------------------------------------------

new const gVehModel[] = {
    // Vehicle Playground (Red County): sports cars, bikes, big vehicles, a plane.
    411, 451, 415, 429, 522, 468, 444, 406, 495, 424, 520, 513,
    // Deathmatch (Grove Street)
    492, 405,
    // Free Roam (Grove Street)
    411, 451, 522, 468, 444, 424,
    // NPC Showcase: train locomotives (driven by NPCs)
    538, 538, 538, 538, 538
};

new const Float:gVehPos[][4] = {
    // Mode 0: -1291.. area, two rows along the road.
    {-1283.0, 2521.0, 87.05, 0.0},
    {-1283.0, 2527.0, 87.05, 0.0},
    {-1290.0, 2521.0, 87.05, 0.0},
    {-1290.0, 2527.0, 87.05, 0.0},
    {-1297.0, 2521.0, 87.05, 0.0},
    {-1297.0, 2527.0, 87.05, 0.0},
    {-1304.0, 2521.0, 87.05, 0.0},
    {-1304.0, 2527.0, 87.05, 0.0},
    {-1311.0, 2521.0, 87.05, 0.0},
    {-1311.0, 2527.0, 87.05, 0.0},
    {-1318.0, 2521.0, 87.05, 0.0},
    {-1318.0, 2527.0, 87.05, 0.0},
    // Mode 2: Grove Street
    {2502.0, -1698.0, 13.5, 90.0},
    {2502.0, -1690.0, 13.5, 90.0},
    // Mode 3: Grove Street
    {2509.0, -1698.0, 13.5, 90.0},
    {2509.0, -1690.0, 13.5, 90.0},
    {2516.0, -1694.0, 13.5, 90.0},
    {2516.0, -1700.0, 13.5, 90.0},
    {2523.0, -1694.0, 13.5, 90.0},
    {2523.0, -1701.0, 13.5, 90.0},
    // Train stations: Unity, Market, Cranberry, Yellow Bell, Linden.
    {1700.7551, -1953.6531, 14.8756, 190.0},
    {814.6358, -1361.7816, -0.2226, 190.0},
    {-1942.7950, 168.4164, 27.0006, 190.0},
    {1462.0745, 2630.8787, 10.8203, 190.0},
    {2853.2910, 1348.4590, 11.1272, 190.0}
};

new const gVehColours[][2] = {
    {126, 126}, {3, 3}, {6, 6}, {25, 25}, {29, 29}, {36, 36},
    {44, 44}, {52, 52}, {60, 60}, {73, 73}, {79, 79}, {86, 86},
    {30, 30}, {0, 0},
    {1, 1}, {3, 3}, {6, 6}, {29, 29}, {36, 36}, {79, 79},
    {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}
};

new gVehicles[sizeof(gVehModel)];
new gVehicleCount = 0;

// ---- walking actors (NPC Showcase, Unity Station) --------------------------

new const Float:gActorPos[TEST_ACTOR_COUNT][4] = {
    {1704.0, -1952.0, 14.8756, 190.0},
    {1705.5, -1954.0, 14.8756, 190.0},
    {1703.0, -1956.0, 14.8756, 170.0},
    {1698.0, -1951.0, 14.8756, 190.0},
    {1696.0, -1954.5, 14.8756, 190.0},
    {1708.0, -1950.0, 14.8756, 200.0},
    {1709.0, -1956.5, 14.8756, 180.0},
    {1692.0, -1950.0, 14.8756, 190.0},
    {1700.0, -1958.5, 14.8756, 170.0},
    {1706.5, -1959.0, 14.8756, 180.0}
};

new const gActorSkin[TEST_ACTOR_COUNT] = {7, 10, 23, 29, 60, 86, 101, 121, 162, 264};

new gActors[TEST_ACTOR_COUNT];
new gActorCount = 0;

// ---- NPC-driven trains -----------------------------------------------------

new const gTrainNames[MAX_TRAINS][] = {
    "TrainDriverUnity",
    "TrainDriverMarket",
    "TrainDriverCranberry",
    "TrainDriverYellowBell",
    "TrainDriverLinden"
};

new const gTrainRecordings[MAX_TRAINS][] = {
    "TRAIN_UNITY_TO_MARKET",
    "TRAIN_MARKET_TO_CRANBERRY",
    "TRAIN_CRANBERRY_TO_YELLOW_BELL",
    "TRAIN_YELLOW_BELL_TO_LINDEN",
    "TRAIN_LINDEN_TO_UNITY"
};

new gTrainNPC[MAX_TRAINS];
new gTrainVehicle[MAX_TRAINS];
new gTrainCycle[MAX_TRAINS];
new gTrainStarted[MAX_TRAINS];
new gNpcCount = 0;

// ---- players ---------------------------------------------------------------

new gPlayerMode[MAX_PLAYERS];
new gPlayerCount = 0;

// ---- helpers ---------------------------------------------------------------

stock GetTrainIndexByNPC(npcid)
{
    for (new i = 0; i < MAX_TRAINS; i++)
    {
        if (gTrainNPC[i] == npcid)
            return i;
    }
    return -1;
}

stock SetPlayerMode(playerid, mode)
{
    if (mode < 0 || mode >= MODE_COUNT)
        return 0;
    gPlayerMode[playerid] = mode;
    SetSpawnInfo(playerid, 0, 0,
        gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2], gSpawnPos[mode][3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    SpawnPlayer(playerid);
    printf(LOG_TAG "mode selected: player=%d mode=%d (%s)", playerid, mode, gModeNames[mode]);
    return 1;
}

stock SendModeList(playerid)
{
    SendClientMessage(playerid, 0xFFFFFFFF, "Type /mode <0-3> to change mode:");
    SendClientMessage(playerid, 0xFFFFFFFF, "0 = Vehicle Playground (Red County)");
    SendClientMessage(playerid, 0xFFFFFFFF, "1 = NPC Showcase (Unity Station: actors + NPC trains)");
    SendClientMessage(playerid, 0xFFFFFFFF, "2 = Deathmatch (Grove Street)");
    SendClientMessage(playerid, 0xFFFFFFFF, "3 = Free Roam (Grove Street)");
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

    for (new m = 0; m < MODE_COUNT; m++)
    {
        AddPlayerClass(0, gSpawnPos[m][0], gSpawnPos[m][1], gSpawnPos[m][2], gSpawnPos[m][3],
            WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    }

    // static vehicles
    gVehicleCount = 0;
    for (new i = 0; i < sizeof(gVehModel); i++)
    {
        gVehicles[gVehicleCount] = AddStaticVehicleEx(gVehModel[i],
            gVehPos[i][0], gVehPos[i][1], gVehPos[i][2], gVehPos[i][3],
            gVehColours[i][0], gVehColours[i][1], -1);
        if (gVehicles[gVehicleCount] != INVALID_VEHICLE_ID)
            gVehicleCount++;
        else
            printf(LOG_TAG "vehicle %d (model %d) failed to spawn", i, gVehModel[i]);
    }
    printf(LOG_TAG "vehicles created: %d of %d", gVehicleCount, sizeof(gVehModel));

    // actors
    gActorCount = 0;
    for (new i = 0; i < TEST_ACTOR_COUNT; i++)
    {
        gActors[i] = CreateActor(gActorSkin[i], gActorPos[i][0], gActorPos[i][1], gActorPos[i][2], gActorPos[i][3]);
        if (gActors[i] != INVALID_ACTOR_ID)
        {
            ApplyActorAnimation(gActors[i], "PED", "IDLE_STANCE", 4.1, true, true, true, true, 1000);
            gActorCount++;
        }
        else
        {
            printf(LOG_TAG "actor %d (skin %d) failed to create", i, gActorSkin[i]);
        }
    }
    printf(LOG_TAG "actors created: %d of %d", gActorCount, TEST_ACTOR_COUNT);

    // trains: one vehicle + one NPC driver each
    gNpcCount = 0;
    for (new i = 0; i < MAX_TRAINS; i++)
    {
        gTrainVehicle[i] = AddStaticVehicleEx(TRAIN_MODEL,
            gVehPos[20 + i][0], gVehPos[20 + i][1], gVehPos[20 + i][2], gVehPos[20 + i][3],
            -1, -1, -1);
        gTrainNPC[i] = NPC_Create(gTrainNames[i]);
        gTrainCycle[i] = 0;
        gTrainStarted[i] = 0;
        if (gTrainNPC[i] != INVALID_NPC_ID)
        {
            gNpcCount++;
            printf(LOG_TAG "train NPC %d created: name=%s npc=%d vehicle=%d", i, gTrainNames[i], gTrainNPC[i], gTrainVehicle[i]);
        }
        else
        {
            printf(LOG_TAG "train NPC %d (%s) failed to create", i, gTrainNames[i]);
        }
    }
    printf(LOG_TAG "npc trains created: %d of %d", gNpcCount, MAX_TRAINS);

    SetTimer("SampStatusLog", 30000, true);
    printf(LOG_TAG "OnGameModeInit: done (vehicles=%d actors=%d npcs=%d)", gVehicleCount, gActorCount, gNpcCount);
    return 1;
}

public OnGameModeExit()
{
    print(LOG_TAG "OnGameModeExit");
    for (new i = 0; i < gActorCount; i++)
    {
        if (gActors[i] != INVALID_ACTOR_ID)
            DestroyActor(gActors[i]);
    }
    for (new i = 0; i < MAX_TRAINS; i++)
    {
        if (gTrainNPC[i] != INVALID_NPC_ID && NPC_IsValid(gTrainNPC[i]))
            NPC_Destroy(gTrainNPC[i]);
    }
    for (new i = 0; i < gVehicleCount; i++)
    {
        if (gVehicles[i] != INVALID_VEHICLE_ID)
            DestroyVehicle(gVehicles[i]);
    }
    return 1;
}

forward SampStatusLog();
public SampStatusLog()
{
    printf(LOG_TAG "status: players=%d vehicles=%d actors=%d npcs=%d", gPlayerCount, gVehicleCount, gActorCount, gNpcCount);
    return 1;
}

public OnPlayerConnect(playerid)
{
    new name[MAX_PLAYER_NAME + 1];
    GetPlayerName(playerid, name, sizeof(name));
    gPlayerCount++;
    gPlayerMode[playerid] = MODE_VEHICLES;
    printf(LOG_TAG "OnPlayerConnect: player=%d name='%s' players=%d", playerid, name, gPlayerCount);

    SendClientMessage(playerid, 0xFFD700FF, "Welcome to the GTASA SA-MP test server!");
    SendClientMessage(playerid, 0xFFFFFFFF, "Pick a class in class selection to choose a mode, or type /mode <0-3> after spawning.");
    SendModeList(playerid);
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
    new mode = classid;
    if (mode < 0 || mode >= MODE_COUNT)
        mode = 0;
    gPlayerMode[playerid] = mode;
    SetSpawnInfo(playerid, 0, 0,
        gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2], gSpawnPos[mode][3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    SetPlayerPos(playerid, gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[mode][3]);
    SetPlayerCameraPos(playerid, gSpawnPos[mode][0] + 6.0, gSpawnPos[mode][1] + 6.0, gSpawnPos[mode][2] + 4.0);
    SetPlayerCameraLookAt(playerid, gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2]);
    GameTextForPlayer(playerid, gModeNames[mode], 3000, 3);
    printf(LOG_TAG "OnPlayerRequestClass: player=%d classid=%d mode=%d (%s)", playerid, classid, mode, gModeNames[mode]);
    return 1;
}

public OnPlayerRequestSpawn(playerid)
{
    printf(LOG_TAG "OnPlayerRequestSpawn: player=%d mode=%d", playerid, gPlayerMode[playerid]);
    return 1;
}

public OnPlayerSpawn(playerid)
{
    new mode = gPlayerMode[playerid];
    if (mode < 0 || mode >= MODE_COUNT)
        mode = 0;

    SetPlayerPos(playerid, gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[mode][3]);
    SetPlayerHealth(playerid, 100.0);
    SetPlayerArmour(playerid, 0.0);
    SetCameraBehindPlayer(playerid);
    ResetPlayerWeapons(playerid);
    GivePlayerWeapon(playerid, WEAPON_FIST, 0);

    switch (mode)
    {
        case MODE_VEHICLES:
        {
            GivePlayerWeapon(playerid, WEAPON_COLT45, 200);
        }
        case MODE_NPC:
        {
            GivePlayerWeapon(playerid, WEAPON_COLT45, 200);
        }
        case MODE_DM:
        {
            GivePlayerWeapon(playerid, WEAPON_AK47, 300);
            GivePlayerWeapon(playerid, WEAPON_DEAGLE, 100);
            GivePlayerWeapon(playerid, WEAPON_KATANA, 1);
        }
        case MODE_FREEROAM:
        {
            GivePlayerWeapon(playerid, WEAPON_MP5, 200);
            GivePlayerWeapon(playerid, WEAPON_SHOTGUN, 100);
        }
    }

    SendClientMessage(playerid, 0xFFD700FF, "Mode: %s", gModeNames[mode]);
    printf(LOG_TAG "OnPlayerSpawn: player=%d mode=%d (%s) pos=%.2f,%.2f,%.2f", playerid, mode, gModeNames[mode],
        gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2]);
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
    new mode = gPlayerMode[playerid];
    if (mode < 0 || mode >= MODE_COUNT)
        mode = 0;
    printf(LOG_TAG "RespawnPlayer: player=%d mode=%d (%s) pos=%.2f,%.2f,%.2f", playerid, mode, gModeNames[mode],
        gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2]);
    SetSpawnInfo(playerid, 0, 0,
        gSpawnPos[mode][0], gSpawnPos[mode][1], gSpawnPos[mode][2], gSpawnPos[mode][3],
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

    if (strcmp(cmdtext, "/mode 0", true) == 0 || strcmp(cmdtext, "/vehicles", true) == 0)
        return SetPlayerMode(playerid, MODE_VEHICLES);
    if (strcmp(cmdtext, "/mode 1", true) == 0 || strcmp(cmdtext, "/npc", true) == 0)
        return SetPlayerMode(playerid, MODE_NPC);
    if (strcmp(cmdtext, "/mode 2", true) == 0 || strcmp(cmdtext, "/dm", true) == 0)
        return SetPlayerMode(playerid, MODE_DM);
    if (strcmp(cmdtext, "/mode 3", true) == 0 || strcmp(cmdtext, "/freeroam", true) == 0)
        return SetPlayerMode(playerid, MODE_FREEROAM);

    if (strcmp(cmdtext, "/help", true) == 0)
    {
        SendModeList(playerid);
        SendClientMessage(playerid, 0xFFFFFFFF, "/pos = show your coordinates in chat and the server log");
        return 1;
    }
    if (strcmp(cmdtext, "/pos", true) == 0)
    {
        new Float:x, Float:y, Float:z;
        GetPlayerPos(playerid, x, y, z);
        printf(LOG_TAG "position: player=%d mode=%d x=%.3f y=%.3f z=%.3f", playerid, gPlayerMode[playerid], x, y, z);
        SendClientMessage(playerid, 0xFFD700FF, "Position: %.3f, %.3f, %.3f", x, y, z);
        return 1;
    }
    return 0;
}

// ---- NPC train callbacks ---------------------------------------------------

public OnNPCCreate(npcid)
{
    printf(LOG_TAG "OnNPCCreate: npc=%d", npcid);
    SetTimerEx("TrainSpawnNPC", 100, false, "i", npcid);
    return 1;
}

forward TrainSpawnNPC(npcid);
public TrainSpawnNPC(npcid)
{
    new idx = GetTrainIndexByNPC(npcid);
    if (idx == -1)
        return 0;
    NPC_SetPos(npcid, gVehPos[20 + idx][0], gVehPos[20 + idx][1], gVehPos[20 + idx][2]);
    NPC_SetFacingAngle(npcid, gVehPos[20 + idx][3]);
    NPC_SetSkin(npcid, TRAIN_NPC_SKIN);
    NPC_Spawn(npcid);
    printf(LOG_TAG "TrainSpawnNPC: npc=%d train=%d", npcid, idx);
    return 1;
}

public OnNPCSpawn(npcid)
{
    new idx = GetTrainIndexByNPC(npcid);
    if (idx == -1)
        return 1;
    if (gTrainVehicle[idx] != INVALID_VEHICLE_ID)
        NPC_PutInVehicle(npcid, gTrainVehicle[idx], 0);
    SetPlayerColor(npcid, 0xFF6347FF);
    SetTimerEx("TrainStartPlayback", 1000, false, "i", npcid);
    printf(LOG_TAG "OnNPCSpawn: npc=%d train=%d vehicle=%d", npcid, idx, gTrainVehicle[idx]);
    return 1;
}

forward TrainStartPlayback(npcid);
public TrainStartPlayback(npcid)
{
    new idx = GetTrainIndexByNPC(npcid);
    if (idx == -1 || gTrainStarted[idx])
        return 0;
    NPC_StartPlayback(npcid, gTrainRecordings[idx], false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    gTrainCycle[idx] = 1;
    gTrainStarted[idx] = 1;
    printf(LOG_TAG "TrainStartPlayback: npc=%d train=%d recording=%s", npcid, idx, gTrainRecordings[idx]);
    return 1;
}

public OnNPCPlaybackEnd(npcid, recordid)
{
    new idx = GetTrainIndexByNPC(npcid);
    if (idx == -1)
        return 1;
    if (gTrainCycle[idx] >= MAX_TRAINS)
        gTrainCycle[idx] = 0;
    new recordingIdx = (idx + gTrainCycle[idx]) % MAX_TRAINS;
    NPC_StartPlayback(npcid, gTrainRecordings[recordingIdx], false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    printf(LOG_TAG "OnNPCPlaybackEnd: npc=%d train=%d recordid=%d next=%s", npcid, idx, recordid,
        gTrainRecordings[recordingIdx]);
    gTrainCycle[idx]++;
    return 1;
}
