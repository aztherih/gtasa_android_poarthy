// NPC-in-car and server-authoritative hit test.
// The server puts one NPC in a car and drives it. A second NPC stands on the
// sand. When a player drives a vehicle into a standing NPC, the server applies
// the damage and the death; the client only displays the server state.

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "
#define CAR_NPC 0
#define TARGET_NPC 1

// Face south toward the open sand: the old lane at x=-1290 crossed the stone
// wall north of y=2514, so the car and the walker now use open sand south of it.
new const Float:gSpawnPos[4] = {-1291.6622, 2513.7566, 87.0500, 180.0};

new gCar;
new gNpcs[3];
new gNpcSpawned[3];
new gWalkNpcForward = 1;

// Closed oval on the open sand, inside the old safe lane (x=-1280,
// y=2504..2512). The car drives around it without stopping at the corners, so
// the client sees gradual turns instead of a 180 degree heading flip.
new const Float:gCarLoop[8][3] = {
    {-1277.0, 2500.5, 87.05},
    {-1272.0, 2502.0, 87.05},
    {-1270.0, 2505.5, 87.05},
    {-1272.0, 2509.5, 87.05},
    {-1277.0, 2511.0, 87.05},
    {-1281.0, 2509.5, 87.05},
    {-1282.5, 2505.5, 87.05},
    {-1280.5, 2501.5, 87.05}
};
new gCarWaypoint = 0;
new gTargetHealth = 100;
new gHitCooldown[3];
new gNpcCarLastAnnounce = 0;

public OnGameModeInit()
{
    print(LOG_TAG "OnGameModeInit: start (samp_npc_car)");
    SetGameModeText("SA-MP NPC Car Test");
    AddPlayerClass(0, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);

    gCar = AddStaticVehicleEx(411, -1280.0, 2512.0, 87.05, 180.0, 126, 126, -1);
    printf(LOG_TAG "vehicle created: %d", gCar);

    gNpcs[CAR_NPC] = NPC_Create("CarDriver");
    gNpcs[TARGET_NPC] = NPC_Create("TargetNpc");
    gNpcs[2] = NPC_Create("WalkingNpc");
    if (gNpcs[CAR_NPC] != INVALID_NPC_ID)
        printf(LOG_TAG "NPC car driver created: %d", gNpcs[CAR_NPC]);
    if (gNpcs[TARGET_NPC] != INVALID_NPC_ID)
        printf(LOG_TAG "NPC target created: %d", gNpcs[TARGET_NPC]);
    if (gNpcs[2] != INVALID_NPC_ID)
        printf(LOG_TAG "NPC walker created: %d", gNpcs[2]);

    SetTimer("NpcCarTick", 250, true);
    SetTimer("NpcWalkTick", 500, true);
    SetTimer("TargetTimer", 2000, true);
    // Server-side truth for the client vehicle trace: same data the NPC sends.
    SetTimer("NpcCarLog", 100, true);
    printf(LOG_TAG "OnGameModeInit: done (vehicles=1 npcs=3)");
    return 1;
}

public OnGameModeExit()
{
    for (new i = 0; i < 3; i++)
    {
        if (gNpcs[i] != INVALID_NPC_ID && NPC_IsValid(gNpcs[i]))
            NPC_Destroy(gNpcs[i]);
    }
    if (gCar != INVALID_VEHICLE_ID)
        DestroyVehicle(gCar);
    return 1;
}

public OnNPCCreate(npcid)
{
    SetTimerEx("SpawnTestNpc", 100, false, "i", npcid);
    return 1;
}

forward SpawnTestNpc(npcid);
public SpawnTestNpc(npcid)
{
    if (npcid == gNpcs[CAR_NPC])
        NPC_SetPos(npcid, -1280.0, 2512.0, 87.05);
    else if (npcid == gNpcs[TARGET_NPC])
        NPC_SetPos(npcid, -1296.0, 2510.0, 87.05);
    else
        NPC_SetPos(npcid, -1278.2, 2504.0, 87.05);
    NPC_SetFacingAngle(npcid, 0.0);
    NPC_Spawn(npcid);
    return 1;
}

public OnNPCSpawn(npcid)
{
    if (npcid == gNpcs[CAR_NPC])
    {
        gNpcSpawned[CAR_NPC] = 1;
        NPC_SetSkin(npcid, 29);
        SetPlayerColor(npcid, 0xFF6347FF);
        if (gCar != INVALID_VEHICLE_ID)
        {
            NPC_PutInVehicle(npcid, gCar, 0);
            gCarWaypoint = 0;
            // Drive at about 4.5 m/s so a real car can follow the 6 m oval
            // without huge sliding, and the player can match this speed.
            NPC_Move(npcid, gCarLoop[gCarWaypoint][0], gCarLoop[gCarWaypoint][1], gCarLoop[gCarWaypoint][2],
                NPC_MOVE_TYPE_DRIVE, 0.45, 1.0);
            printf(LOG_TAG "car NPC %d put in vehicle %d and told to drive to loop point %d", npcid, gCar,
                gCarWaypoint);
        }
    }
    else if (npcid == gNpcs[TARGET_NPC])
    {
        gNpcSpawned[TARGET_NPC] = 1;
        NPC_SetSkin(npcid, 29);
        NPC_SetHealth(npcid, 100.0);
        SetPlayerColor(npcid, 0xFF6347FF);
        printf(LOG_TAG "target NPC %d spawned with 100 health", npcid);
    }
    else
    {
        gNpcSpawned[2] = 1;
        NPC_SetSkin(npcid, 7);
        SetPlayerColor(npcid, 0xFF6347FF);
        NPC_Move(npcid, -1278.2, 2512.0, 87.05, NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
    }
    return 1;
}

forward NpcCarHitCheck();
forward NpcCarTick();
public NpcCarTick()
{
    if (gNpcs[CAR_NPC] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[CAR_NPC]) || !gNpcSpawned[CAR_NPC])
        return 1;
    NpcCarHitCheck();
    new Float:x, Float:y, Float:z;
    NPC_GetPos(gNpcs[CAR_NPC], x, y, z);
    new Float:dx = x - gCarLoop[gCarWaypoint][0];
    new Float:dy = y - gCarLoop[gCarWaypoint][1];
    // Pick the next loop point before arrival. This keeps the car moving
    // through the corners, so the heading turns gradually and never flips
    // 180 degrees at a waypoint.
    if (dx * dx + dy * dy > 16.0)
        return 1;
    gCarWaypoint = (gCarWaypoint + 1) % 8;
    printf(LOG_TAG "npc-car route -> loop point %d (%.1f,%.1f,%.1f)", gCarWaypoint,
        gCarLoop[gCarWaypoint][0], gCarLoop[gCarWaypoint][1], gCarLoop[gCarWaypoint][2]);
    NPC_Move(gNpcs[CAR_NPC], gCarLoop[gCarWaypoint][0], gCarLoop[gCarWaypoint][1],
        gCarLoop[gCarWaypoint][2], NPC_MOVE_TYPE_DRIVE, 0.45, 1.0);
    return 1;
}

// The walking NPC is the visible proof that on-foot NPC sync works. The old
// gamemode moved it once and never sent it back, so it stood still after the
// first walk.
forward NpcWalkTick();
public NpcWalkTick()
{
    if (gNpcs[2] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[2]) || !gNpcSpawned[2])
        return 1;
    if (NPC_IsMoving(gNpcs[2]))
        return 1;
    if (gWalkNpcForward)
    {
        gWalkNpcForward = 0;
        printf(LOG_TAG "walk-npc route -> (%.1f,%.1f,%.1f) forward=%d", -1278.2, 2504.0, 87.05, gWalkNpcForward);
        NPC_Move(gNpcs[2], -1278.2, 2504.0, 87.05, NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
    }
    else
    {
        gWalkNpcForward = 1;
        printf(LOG_TAG "walk-npc route -> (%.1f,%.1f,%.1f) forward=%d", -1278.2, 2512.0, 87.05, gWalkNpcForward);
        NPC_Move(gNpcs[2], -1278.2, 2512.0, 87.05, NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
    }
    return 1;
}

forward NpcCarLog();
public NpcCarLog()
{
    if (gCar == INVALID_VEHICLE_ID)
        return 1;
    new Float:x, Float:y, Float:z, Float:ang, Float:vx, Float:vy, Float:vz;
    GetVehiclePos(gCar, x, y, z);
    GetVehicleZAngle(gCar, ang);
    GetVehicleVelocity(gCar, vx, vy, vz);
    new moving = 0;
    if (gNpcs[CAR_NPC] != INVALID_NPC_ID && NPC_IsValid(gNpcs[CAR_NPC]))
        moving = NPC_IsMoving(gNpcs[CAR_NPC]) ? 1 : 0;
    printf(LOG_TAG "npc-car pos=%.3f,%.3f,%.3f angle=%.2f vel=%.4f,%.4f,%.4f moving=%d waypoint=%d",
        x, y, z, ang, vx, vy, vz, moving, gCarWaypoint);
    return 1;
}

// Server-side hit check. The client does not decide NPC damage.
public OnPlayerUpdate(playerid)
{
    if (playerid == gNpcs[CAR_NPC])
        return 1;
    if (GetPlayerState(playerid) != PLAYER_STATE_DRIVER)
        return 1;
    new vehicleid = GetPlayerVehicleID(playerid);
    if (vehicleid == INVALID_VEHICLE_ID)
        return 1;
    new Float:vx, Float:vy, Float:vz;
    GetVehiclePos(vehicleid, vx, vy, vz);
    for (new i = 0; i < 3; i++)
    {
        if (i == CAR_NPC || gNpcs[i] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[i]) || !gNpcSpawned[i])
            continue;
        if (gHitCooldown[i] > 0)
            continue;
        new Float:nx, Float:ny, Float:nz;
        NPC_GetPos(gNpcs[i], nx, ny, nz);
        new Float:dx = vx - nx;
        new Float:dy = vy - ny;
        new Float:dist = floatsqroot(dx * dx + dy * dy);
        // Hit radius is 3 m between the vehicle center and the NPC center.
        if (dist < 3.0)
        {
            new Float:oldHealth = NPC_GetHealth(gNpcs[i]);
            new Float:health = oldHealth - 34.0;
            gHitCooldown[i] = 1;
            SetTimerEx("ClearHitCooldown", 700, false, "i", i);
            printf(LOG_TAG "server hit: player=%d vehicle=%d npc=%d dist=%.2f veh=(%.2f,%.2f,%.2f) npc=(%.2f,%.2f,%.2f) health %.0f -> %.0f",
                playerid, vehicleid, i, dist, vx, vy, vz, nx, ny, nz, oldHealth, health);
            if (health <= 0.0)
            {
                NPC_Kill(gNpcs[i], playerid, WEAPON_VEHICLE);
                GameTextForAll("Server: NPC hit by vehicle and died", 3000, 3);
                SendClientMessageToAll(0xFFD700FF, "Server: vehicle hit killed the NPC.");
            }
            else
            {
                NPC_SetHealth(gNpcs[i], health);
            }
        }
    }
    return 1;
}

// Server-side hit check for the NPC-driven car against other NPCs.
public NpcCarHitCheck()
{
    if (gCar == INVALID_VEHICLE_ID)
        return 0;
    new Float:cx, Float:cy, Float:cz;
    GetVehiclePos(gCar, cx, cy, cz);
    for (new i = 0; i < 3; i++)
    {
        if (i == CAR_NPC || gNpcs[i] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[i]) || !gNpcSpawned[i])
            continue;
        if (gHitCooldown[i] > 0 || NPC_IsDead(gNpcs[i]))
            continue;
        new Float:nx, Float:ny, Float:nz;
        NPC_GetPos(gNpcs[i], nx, ny, nz);
        new Float:dx = cx - nx;
        new Float:dy = cy - ny;
        new Float:dist = floatsqroot(dx * dx + dy * dy);
        // Hit radius is 3 m between the car center and the NPC center.
        if (dist < 3.0)
        {
            new Float:oldHealth = NPC_GetHealth(gNpcs[i]);
            new Float:health = oldHealth - 34.0;
            gHitCooldown[i] = 1;
            SetTimerEx("ClearHitCooldown", 700, false, "i", i);
            printf(LOG_TAG "npc-car hit: vehicle=%d npc=%d dist=%.2f car=(%.2f,%.2f,%.2f) npc=(%.2f,%.2f,%.2f) health %.0f -> %.0f",
                gCar, i, dist, cx, cy, cz, nx, ny, nz, oldHealth, health);
            if (health <= 0.0)
            {
                NPC_Kill(gNpcs[i], INVALID_PLAYER_ID, WEAPON_VEHICLE);
                // The loop kills the respawned walker again every lap. Announce
                // at most once per 30 s so the chat and GameText do not repeat.
                if (gNpcCarLastAnnounce == 0 || GetTickCount() - gNpcCarLastAnnounce >= 30000)
                {
                    gNpcCarLastAnnounce = GetTickCount();
                    GameTextForAll("Server: NPC car killed the NPC", 3000, 3);
                    SendClientMessageToAll(0xFFD700FF, "Server: NPC car killed the NPC.");
                }
            }
            else
            {
                NPC_SetHealth(gNpcs[i], health);
            }
        }
    }
    return 1;
}

forward ClearHitCooldown(i);
public ClearHitCooldown(i)
{
    gHitCooldown[i] = 0;
    return 1;
}

public OnNPCDeath(npcid, killerid, WEAPON:reason)
{
    new idx = -1;
    for (new i = 0; i < 3; i++)
    {
        if (gNpcs[i] == npcid)
            idx = i;
    }
    printf(LOG_TAG "OnNPCDeath: npc=%d idx=%d killer=%d reason=%d", npcid, idx, killerid, reason);
    return 1;
}

forward TargetTimer();
public TargetTimer()
{
    if (gNpcs[TARGET_NPC] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[TARGET_NPC]) || !gNpcSpawned[TARGET_NPC])
        return 1;
    if (NPC_IsDead(gNpcs[TARGET_NPC]))
    {
        NPC_Spawn(gNpcs[TARGET_NPC]);
        gNpcSpawned[TARGET_NPC] = 1;
        NPC_SetPos(gNpcs[TARGET_NPC], -1296.0, 2510.0, 87.05);
        NPC_SetSkin(gNpcs[TARGET_NPC], 29);
        NPC_SetHealth(gNpcs[TARGET_NPC], 100.0);
        printf(LOG_TAG "target NPC respawned by server");
    }
    if (gNpcs[2] != INVALID_NPC_ID && NPC_IsValid(gNpcs[2]) && gNpcSpawned[2] && NPC_IsDead(gNpcs[2]))
    {
        NPC_Spawn(gNpcs[2]);
        gNpcSpawned[2] = 1;
        NPC_SetPos(gNpcs[2], -1278.2, 2504.0, 87.05);
        NPC_SetSkin(gNpcs[2], 7);
        NPC_SetHealth(gNpcs[2], 100.0);
        printf(LOG_TAG "walk NPC respawned by server");
    }
    return 1;
}

public OnPlayerConnect(playerid)
{
    new name[MAX_PLAYER_NAME + 1];
    GetPlayerName(playerid, name, sizeof(name));
    if (strcmp(name, "poarthy", true) == 0)
    {
        printf(LOG_TAG "wanted: player %d '%s' gets 3 stars in 30 s", playerid, name);
        SetTimerEx("GivePoarthyWanted", 30000, false, "i", playerid);
    }
    SendClientMessage(playerid, 0xFFD700FF, "NPC car test: the server drives a car with an NPC.");
    SendClientMessage(playerid, 0xFFFFFFFF, "Drive a vehicle into a standing NPC. The server applies the damage.");
    SendClientMessage(playerid, 0xFFFFFFFF, "The server-driven NPC car can now hit NPCs too.");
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

public OnPlayerRequestClass(playerid, classid)
{
    SetSpawnInfo(playerid, 0, 0, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    SetPlayerPos(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[3]);
    SetPlayerCameraPos(playerid, gSpawnPos[0] + 6.0, gSpawnPos[1] + 6.0, gSpawnPos[2] + 4.0);
    SetPlayerCameraLookAt(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    return 1;
}

public OnPlayerSpawn(playerid)
{
    SetPlayerPos(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[3]);
    SetPlayerHealth(playerid, 100.0);
    SetCameraBehindPlayer(playerid);
    SendClientMessage(playerid, 0xFFFFFFFF, "Spawned. Use /nearest to get the coordinates of the target NPC.");
    return 1;
}

public OnPlayerStateChange(playerid, PLAYER_STATE:newstate, PLAYER_STATE:oldstate)
{
    printf(LOG_TAG "state change: player=%d %d -> %d", playerid, _:oldstate, _:newstate);
    return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
    if (strcmp(cmdtext, "/help", true) == 0)
    {
        SendClientMessage(playerid, 0xFFFFFFFF, "NPC car test. Enter a car and hit a standing NPC.");
        SendClientMessage(playerid, 0xFFFFFFFF, "/nearest = target NPC position");
        return 1;
    }
    if (strcmp(cmdtext, "/nearest", true) == 0)
    {
        if (gNpcs[TARGET_NPC] != INVALID_NPC_ID && NPC_IsValid(gNpcs[TARGET_NPC]))
        {
            new Float:x, Float:y, Float:z;
            NPC_GetPos(gNpcs[TARGET_NPC], x, y, z);
            SendClientMessage(playerid, 0xFFD700FF, "Target NPC at %.2f, %.2f, %.2f health %.0f", x, y, z,
                NPC_GetHealth(gNpcs[TARGET_NPC]));
        }
        return 1;
    }
    return 0;
}
