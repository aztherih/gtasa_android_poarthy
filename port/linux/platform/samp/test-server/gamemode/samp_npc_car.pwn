// NPC vehicles and server-authoritative hit test.
// The server drives one NPC in an Infernus loop, one NPC on an NRG-500 circle
// and leaves an empty Turismo near the spawn for the player. A fourth NPC
// walks on foot. When a moving vehicle body touches a standing NPC, the server
// applies the damage and the death; the client only displays the server state.
//
// Two NPC types:
//   killable     - takes vehicle damage and can die (the standing target NPC).
//   never-killed - invulnerable, takes no vehicle damage and never dies
//                  (the walker and the vehicle NPCs).

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "
#define CAR_NPC 0
#define TARGET_NPC 1
#define WALK_NPC 2
#define BIKE_NPC 3
#define NPC_COUNT 4

#define NPC_TYPE_KILLABLE 0
#define NPC_TYPE_NEVER_KILLED 1

new const gNpcType[NPC_COUNT] = {
    NPC_TYPE_NEVER_KILLED, // CAR_NPC: driver
    NPC_TYPE_KILLABLE,     // TARGET_NPC: standing target
    NPC_TYPE_NEVER_KILLED, // WALK_NPC: walker
    NPC_TYPE_NEVER_KILLED  // BIKE_NPC: rider
};
new const gNpcTypeName[NPC_COUNT][] = {
    "never-killed",
    "killable",
    "never-killed",
    "never-killed"
};

// Face south toward the open sand: the old lane at x=-1290 crossed the stone
// wall north of y=2514, so the vehicles and the walker use open sand south of it.
new const Float:gSpawnPos[4] = {-1291.6622, 2513.7566, 87.0500, 180.0};

new gCar;
new gTurismo;
new gBike;
new gNpcs[NPC_COUNT];
new gNpcSpawned[NPC_COUNT];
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

// NRG-500 circle on the open sand west of the car loop. Center (-1294, 2504),
// radius 4 m. The circle stays clear of the car loop, the walker lane and the
// target NPC at (-1296, 2510).
new const Float:gBikeLoop[8][3] = {
    {-1290.0, 2504.0, 87.05},
    {-1291.17, 2506.83, 87.05},
    {-1294.0, 2508.0, 87.05},
    {-1296.83, 2506.83, 87.05},
    {-1298.0, 2504.0, 87.05},
    {-1296.83, 2501.17, 87.05},
    {-1294.0, 2500.0, 87.05},
    {-1291.17, 2501.17, 87.05}
};
new gBikeWaypoint = 0;

// Walker lane on open sand between the bike circle and the car loop. It stays
// away from both vehicle paths, so the walker is not hit unless a player drives
// into it on purpose.
new const Float:gWalkSouth[3] = {-1286.5, 2501.0, 87.05};
new const Float:gWalkNorth[3] = {-1286.5, 2507.0, 87.05};

new gHitCooldown[NPC_COUNT];
new gNpcCarLastAnnounce = 0;

public OnGameModeInit()
{
    print(LOG_TAG "OnGameModeInit: start (samp_npc_car)");
    SetGameModeText("SA-MP NPC Car Test");
    AddPlayerClass(0, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);

    gCar = AddStaticVehicleEx(411, -1280.0, 2512.0, 87.05, 180.0, 126, 126, -1);
    printf(LOG_TAG "vehicle created: %d (Infernus, NPC driver)", gCar);
    gTurismo = AddStaticVehicleEx(451, -1288.0, 2512.0, 87.05, 180.0, 3, 3, -1);
    printf(LOG_TAG "vehicle created: %d (Turismo, empty)", gTurismo);
    gBike = AddStaticVehicleEx(522, gBikeLoop[0][0], gBikeLoop[0][1], gBikeLoop[0][2], 337.5, 0, 0, -1);
    printf(LOG_TAG "vehicle created: %d (NRG-500, NPC rider)", gBike);

    gNpcs[CAR_NPC] = NPC_Create("CarDriver");
    gNpcs[TARGET_NPC] = NPC_Create("TargetNpc");
    gNpcs[WALK_NPC] = NPC_Create("WalkingNpc");
    gNpcs[BIKE_NPC] = NPC_Create("BikeRider");
    for (new i = 0; i < NPC_COUNT; i++)
    {
        if (gNpcs[i] != INVALID_NPC_ID)
            printf(LOG_TAG "NPC %d created: %d", i, gNpcs[i]);
    }

    SetTimer("NpcCarTick", 250, true);
    SetTimer("NpcBikeTick", 250, true);
    SetTimer("NpcWalkTick", 500, true);
    SetTimer("TargetTimer", 2000, true);
    // Server-side truth for the client vehicle trace: same data the NPC sends.
    SetTimer("NpcCarLog", 100, true);
    printf(LOG_TAG "OnGameModeInit: done (vehicles=3 npcs=%d)", NPC_COUNT);
    return 1;
}

public OnGameModeExit()
{
    for (new i = 0; i < NPC_COUNT; i++)
    {
        if (gNpcs[i] != INVALID_NPC_ID && NPC_IsValid(gNpcs[i]))
            NPC_Destroy(gNpcs[i]);
    }
    if (gCar != INVALID_VEHICLE_ID)
        DestroyVehicle(gCar);
    if (gTurismo != INVALID_VEHICLE_ID)
        DestroyVehicle(gTurismo);
    if (gBike != INVALID_VEHICLE_ID)
        DestroyVehicle(gBike);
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
    else if (npcid == gNpcs[BIKE_NPC])
        NPC_SetPos(npcid, gBikeLoop[0][0], gBikeLoop[0][1], gBikeLoop[0][2]);
    else
        NPC_SetPos(npcid, gWalkSouth[0], gWalkSouth[1], gWalkSouth[2]);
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
        NPC_SetInvulnerable(npcid, gNpcType[CAR_NPC] == NPC_TYPE_NEVER_KILLED);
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
        NPC_SetInvulnerable(npcid, gNpcType[TARGET_NPC] == NPC_TYPE_NEVER_KILLED);
        SetPlayerColor(npcid, 0xFF6347FF);
        printf(LOG_TAG "target NPC %d spawned with 100 health (type=%s)", npcid, gNpcTypeName[TARGET_NPC]);
    }
    else if (npcid == gNpcs[BIKE_NPC])
    {
        gNpcSpawned[BIKE_NPC] = 1;
        NPC_SetSkin(npcid, 29);
        NPC_SetInvulnerable(npcid, gNpcType[BIKE_NPC] == NPC_TYPE_NEVER_KILLED);
        SetPlayerColor(npcid, 0xFF6347FF);
        if (gBike != INVALID_VEHICLE_ID)
        {
            NPC_PutInVehicle(npcid, gBike, 0);
            gBikeWaypoint = 0;
            // Slow speed so the player can watch the bike physics up close.
            NPC_Move(npcid, gBikeLoop[gBikeWaypoint][0], gBikeLoop[gBikeWaypoint][1], gBikeLoop[gBikeWaypoint][2],
                NPC_MOVE_TYPE_DRIVE, 0.35, 1.0);
            printf(LOG_TAG "bike NPC %d put in vehicle %d and told to drive to circle point %d", npcid, gBike,
                gBikeWaypoint);
        }
    }
    else
    {
        gNpcSpawned[WALK_NPC] = 1;
        NPC_SetSkin(npcid, 7);
        NPC_SetHealth(npcid, 100.0);
        NPC_SetInvulnerable(npcid, gNpcType[WALK_NPC] == NPC_TYPE_NEVER_KILLED);
        SetPlayerColor(npcid, 0xFF6347FF);
        printf(LOG_TAG "walk NPC %d spawned (type=%s)", npcid, gNpcTypeName[WALK_NPC]);
        NPC_Move(npcid, gWalkNorth[0], gWalkNorth[1], gWalkNorth[2], NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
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

forward NpcBikeTick();
public NpcBikeTick()
{
    if (gNpcs[BIKE_NPC] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[BIKE_NPC]) || !gNpcSpawned[BIKE_NPC])
        return 1;
    new Float:x, Float:y, Float:z;
    NPC_GetPos(gNpcs[BIKE_NPC], x, y, z);
    new Float:dx = x - gBikeLoop[gBikeWaypoint][0];
    new Float:dy = y - gBikeLoop[gBikeWaypoint][1];
    // Advance 2.5 m before the circle point so the bike turns smoothly around
    // the circle and never stops at a point.
    if (dx * dx + dy * dy > 6.25)
        return 1;
    gBikeWaypoint = (gBikeWaypoint + 1) % 8;
    printf(LOG_TAG "npc-bike route -> circle point %d (%.1f,%.1f,%.1f)", gBikeWaypoint,
        gBikeLoop[gBikeWaypoint][0], gBikeLoop[gBikeWaypoint][1], gBikeLoop[gBikeWaypoint][2]);
    NPC_Move(gNpcs[BIKE_NPC], gBikeLoop[gBikeWaypoint][0], gBikeLoop[gBikeWaypoint][1],
        gBikeLoop[gBikeWaypoint][2], NPC_MOVE_TYPE_DRIVE, 0.35, 1.0);
    return 1;
}

// The walking NPC is the visible proof that on-foot NPC sync works. The old
// gamemode moved it once and never sent it back, so it stood still after the
// first walk.
forward NpcWalkTick();
public NpcWalkTick()
{
    if (gNpcs[WALK_NPC] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[WALK_NPC]) || !gNpcSpawned[WALK_NPC])
        return 1;
    if (NPC_IsMoving(gNpcs[WALK_NPC]))
        return 1;
    if (gWalkNpcForward)
    {
        gWalkNpcForward = 0;
        printf(LOG_TAG "walk-npc route -> (%.1f,%.1f,%.1f) forward=%d", gWalkSouth[0], gWalkSouth[1], gWalkSouth[2], gWalkNpcForward);
        NPC_Move(gNpcs[WALK_NPC], gWalkSouth[0], gWalkSouth[1], gWalkSouth[2], NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
    }
    else
    {
        gWalkNpcForward = 1;
        printf(LOG_TAG "walk-npc route -> (%.1f,%.1f,%.1f) forward=%d", gWalkNorth[0], gWalkNorth[1], gWalkNorth[2], gWalkNpcForward);
        NPC_Move(gNpcs[WALK_NPC], gWalkNorth[0], gWalkNorth[1], gWalkNorth[2], NPC_MOVE_TYPE_WALK, NPC_MOVE_SPEED_AUTO, 0.3);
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

// ---- vehicle body hit test --------------------------------------------------

// Body half sizes (length, width) in metres for the models used here.
stock GetVehicleBodyHalfSize(model, &Float:halfLen, &Float:halfWid)
{
    switch (model)
    {
        case 411: halfLen = 2.25, halfWid = 0.95; // Infernus
        case 451: halfLen = 2.15, halfWid = 0.95; // Turismo
        case 522: halfLen = 1.05, halfWid = 0.42; // NRG-500
        default: halfLen = 2.20, halfWid = 1.00;
    }
    return 1;
}

// True when the point (ped center) is inside the vehicle body rectangle, with
// a 0.35 m margin for the ped body. A car that only passes near the ped does
// not touch it.
stock IsPointInVehicleBody(vehicleid, Float:px, Float:py)
{
    new Float:vx, Float:vy, Float:vz, Float:ang;
    GetVehiclePos(vehicleid, vx, vy, vz);
    GetVehicleZAngle(vehicleid, ang);
    // SA-MP angle: 0 = north (+Y), 90 = east (+X).
    new Float:rad = ang * 3.14159265 / 180.0;
    new Float:s = floatsin(rad);
    new Float:c = floatcos(rad);
    new Float:dx = px - vx;
    new Float:dy = py - vy;
    new Float:fwd = dx * s + dy * c;
    new Float:side = dx * c - dy * s;
    new Float:halfLen, Float:halfWid;
    GetVehicleBodyHalfSize(GetVehicleModel(vehicleid), halfLen, halfWid);
    if (floatabs(fwd) > halfLen + 0.35)
        return 0;
    if (floatabs(side) > halfWid + 0.35)
        return 0;
    return 1;
}

stock Float:GetVehiclePlanarSpeed(vehicleid)
{
    new Float:vx, Float:vy, Float:vz;
    GetVehicleVelocity(vehicleid, vx, vy, vz);
    // GetVehicleVelocity returns GTA units per 50 Hz step. Multiply by 50 to
    // get metres per second.
    return floatsqroot(vx * vx + vy * vy) * 50.0;
}

// Server-side hit check. The client does not decide NPC damage.
public OnPlayerUpdate(playerid)
{
    if (playerid == gNpcs[CAR_NPC] || playerid == gNpcs[BIKE_NPC])
        return 1;
    if (GetPlayerState(playerid) != PLAYER_STATE_DRIVER)
        return 1;
    new vehicleid = GetPlayerVehicleID(playerid);
    if (vehicleid == INVALID_VEHICLE_ID)
        return 1;
    // A parked or creeping car does not hurt a ped, as in normal SA-MP.
    if (GetVehiclePlanarSpeed(vehicleid) < 1.0)
        return 1;
    for (new i = 0; i < NPC_COUNT; i++)
    {
        if (i == CAR_NPC || i == BIKE_NPC || gNpcs[i] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[i]) || !gNpcSpawned[i])
            continue;
        if (gHitCooldown[i] > 0 || NPC_IsDead(gNpcs[i]))
            continue;
        new Float:nx, Float:ny, Float:nz;
        NPC_GetPos(gNpcs[i], nx, ny, nz);
        if (!IsPointInVehicleBody(vehicleid, nx, ny))
            continue;
        if (gNpcType[i] == NPC_TYPE_NEVER_KILLED)
        {
            // Never-killed NPCs take no vehicle damage. Log the contact only.
            gHitCooldown[i] = 1;
            SetTimerEx("ClearHitCooldown", 700, false, "i", i);
            printf(LOG_TAG "server hit ignored: player=%d vehicle=%d npc=%d type=never-killed pos=(%.2f,%.2f,%.2f)",
                playerid, vehicleid, i, nx, ny, nz);
            continue;
        }
        new Float:vx, Float:vy, Float:vz;
        GetVehiclePos(vehicleid, vx, vy, vz);
        new Float:dx = vx - nx;
        new Float:dy = vy - ny;
        new Float:dist = floatsqroot(dx * dx + dy * dy);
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
    return 1;
}

// Server-side hit check for the NPC-driven car against other NPCs. A hit needs
// real body contact: the ped center must be inside the car body rectangle.
public NpcCarHitCheck()
{
    if (gCar == INVALID_VEHICLE_ID)
        return 0;
    if (GetVehiclePlanarSpeed(gCar) < 1.0)
        return 1;
    for (new i = 0; i < NPC_COUNT; i++)
    {
        if (i == CAR_NPC || i == BIKE_NPC || gNpcs[i] == INVALID_NPC_ID || !NPC_IsValid(gNpcs[i]) || !gNpcSpawned[i])
            continue;
        if (gHitCooldown[i] > 0 || NPC_IsDead(gNpcs[i]))
            continue;
        new Float:nx, Float:ny, Float:nz;
        NPC_GetPos(gNpcs[i], nx, ny, nz);
        if (!IsPointInVehicleBody(gCar, nx, ny))
            continue;
        if (gNpcType[i] == NPC_TYPE_NEVER_KILLED)
        {
            // Never-killed NPCs take no vehicle damage. Log the contact only.
            gHitCooldown[i] = 1;
            SetTimerEx("ClearHitCooldown", 700, false, "i", i);
            printf(LOG_TAG "npc-car hit ignored: vehicle=%d npc=%d type=never-killed pos=(%.2f,%.2f,%.2f)",
                gCar, i, nx, ny, nz);
            continue;
        }
        new Float:cx, Float:cy, Float:cz;
        GetVehiclePos(gCar, cx, cy, cz);
        new Float:dx = cx - nx;
        new Float:dy = cy - ny;
        new Float:dist = floatsqroot(dx * dx + dy * dy);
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
    for (new i = 0; i < NPC_COUNT; i++)
    {
        if (gNpcs[i] == npcid)
            idx = i;
    }
    printf(LOG_TAG "OnNPCDeath: npc=%d idx=%d type=%s killer=%d reason=%d", npcid, idx,
        idx >= 0 ? gNpcTypeName[idx] : "unknown", killerid, reason);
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
        NPC_SetInvulnerable(gNpcs[TARGET_NPC], gNpcType[TARGET_NPC] == NPC_TYPE_NEVER_KILLED);
        printf(LOG_TAG "target NPC respawned by server (type=%s)", gNpcTypeName[TARGET_NPC]);
    }
    if (gNpcs[WALK_NPC] != INVALID_NPC_ID && NPC_IsValid(gNpcs[WALK_NPC]) && gNpcSpawned[WALK_NPC] && NPC_IsDead(gNpcs[WALK_NPC]))
    {
        NPC_Spawn(gNpcs[WALK_NPC]);
        gNpcSpawned[WALK_NPC] = 1;
        NPC_SetPos(gNpcs[WALK_NPC], gWalkSouth[0], gWalkSouth[1], gWalkSouth[2]);
        NPC_SetSkin(gNpcs[WALK_NPC], 7);
        NPC_SetHealth(gNpcs[WALK_NPC], 100.0);
        NPC_SetInvulnerable(gNpcs[WALK_NPC], gNpcType[WALK_NPC] == NPC_TYPE_NEVER_KILLED);
        printf(LOG_TAG "walk NPC respawned by server (type=%s)", gNpcTypeName[WALK_NPC]);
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
    SendClientMessage(playerid, 0xFFD700FF, "NPC test: a car and an NRG-500 are driven by NPCs.");
    SendClientMessage(playerid, 0xFFD700FF, "An empty Turismo is near your spawn. Enter it and drive.");
    SendClientMessage(playerid, 0xFFFFFFFF, "Drive a vehicle into a standing NPC. The server applies the damage.");
    SendClientMessage(playerid, 0xFFFFFFFF, "Vehicle hits need real body contact now, as in normal SA-MP.");
    SendClientMessage(playerid, 0xFFD700FF, "Two NPC types: the standing target NPC can die. The walker is never killed.");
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
        SendClientMessage(playerid, 0xFFFFFFFF, "NPC test. Enter the Turismo near spawn and hit a standing NPC.");
        SendClientMessage(playerid, 0xFFFFFFFF, "/nearest = target NPC position");
        return 1;
    }
    if (strcmp(cmdtext, "/nearest", true) == 0)
    {
        if (gNpcs[TARGET_NPC] != INVALID_NPC_ID && NPC_IsValid(gNpcs[TARGET_NPC]))
        {
            new Float:x, Float:y, Float:z;
            NPC_GetPos(gNpcs[TARGET_NPC], x, y, z);
            SendClientMessage(playerid, 0xFFD700FF, "Target NPC at %.2f, %.2f, %.2f health %.0f type=%s", x, y, z,
                NPC_GetHealth(gNpcs[TARGET_NPC]), gNpcTypeName[TARGET_NPC]);
        }
        return 1;
    }
    return 0;
}
