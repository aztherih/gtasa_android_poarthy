// UI and world feature test: dialog styles, game text, textdraw, 3D label,
// object, pickup, checkpoint, map icon, weapons, animation and vehicle params.

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "
#define DIALOG_MAIN 100
#define DIALOG_INPUT 101
#define DIALOG_LIST 102

new const Float:gSpawnPos[4] = {-1291.6622, 2513.7566, 87.0500, 355.0};

new gCar;
new gObject;
new gPickup;
new gPickupCount = 0;
new Text:gTextDraw;
new gCheckpointActive = 0;
new gVehicleLocked = 0;

public OnGameModeInit()
{
    print(LOG_TAG "OnGameModeInit: start (samp_ui)");
    SetGameModeText("SA-MP UI Test");
    AddPlayerClass(0, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);

    gCar = AddStaticVehicleEx(411, -1290.0, 2521.0, 87.05, 0.0, 126, 126, -1);
    gObject = CreateObject(1225, -1294.0, 2518.0, 88.0, 0.0, 0.0, 0.0, 60.0);
    gPickup = CreatePickup(1240, 1, -1292.0, 2515.0, 87.5, -1);
    if (gPickup != INVALID_PICKUP)
        gPickupCount++;

    gTextDraw = TextDrawCreate(20.0, 20.0, "SA-MP UI TEST");
    TextDrawLetterSize(gTextDraw, 0.35, 1.1);
    TextDrawColor(gTextDraw, 0xF3D27AFF);
    TextDrawSetOutline(gTextDraw, 1);
    TextDrawBackgroundColor(gTextDraw, 0xAA101418);
    TextDrawUseBox(gTextDraw, 0);

    Create3DTextLabel("Server 3D label", 0xF3D27AFF, -1292.0, 2518.0, 88.0, 40.0, 0, 1);

    printf(LOG_TAG "OnGameModeInit: done (vehicles=1 objects=1 pickups=%d)", gPickupCount);
    return 1;
}

public OnGameModeExit()
{
    if (gCar != INVALID_VEHICLE_ID)
        DestroyVehicle(gCar);
    if (gObject != INVALID_OBJECT_ID)
        DestroyObject(gObject);
    TextDrawDestroy(gTextDraw);
    return 1;
}

public OnPlayerConnect(playerid)
{
    SendClientMessage(playerid, 0xFFD700FF, "UI test server. Use /menu for the dialog menu.");
    SendClientMessage(playerid, 0xFFFFFFFF, "/info, /text, /anim, /lock, /unlock, /checkpoint, /game.");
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
    SetPlayerArmour(playerid, 50.0);
    SetCameraBehindPlayer(playerid);
    ResetPlayerWeapons(playerid);
    GivePlayerWeapon(playerid, WEAPON_COLT45, 100);
    SetPlayerArmedWeapon(playerid, WEAPON_COLT45);

    TextDrawShowForPlayer(playerid, gTextDraw);
    SetPlayerMapIcon(playerid, 1, -1296.0, 2510.0, 87.5, 0, 0xF3D27AFF, MAPICON_LOCAL);
    GameTextForPlayer(playerid, "Welcome to the UI test", 4000, 3);

    ShowPlayerDialog(playerid, DIALOG_MAIN, DIALOG_STYLE_LIST, "SA-MP menu",
        "Game text\nDialog input\nWeapons and animation\nDialog list\nCheckpoint\nVehicle lock", "Select", "Close");
    return 1;
}

public OnDialogResponse(playerid, dialogid, response, listitem, inputtext[])
{
    printf(LOG_TAG "OnDialogResponse: player=%d dialog=%d response=%d item=%d text='%s'", playerid, dialogid,
        response, listitem, inputtext);
    if (dialogid == DIALOG_MAIN)
    {
        if (!response)
            return 1;
        switch (listitem)
        {
            case 0:
            {
                GameTextForPlayer(playerid, "Server game text", 3000, 3);
            }
            case 1:
            {
                ShowPlayerDialog(playerid, DIALOG_INPUT, DIALOG_STYLE_INPUT, "Server input",
                    "Type a short message.", "Send", "Cancel");
            }
            case 2:
            {
                ResetPlayerWeapons(playerid);
                GivePlayerWeapon(playerid, WEAPON_DEAGLE, 50);
                GivePlayerWeapon(playerid, WEAPON_SHOTGUN, 30);
                SetPlayerArmedWeapon(playerid, WEAPON_DEAGLE);
                ApplyAnimation(playerid, "PED", "IDLE_CHAT", 4.0, 1, 0, 0, 0, 0, 1);
                GameTextForPlayer(playerid, "Weapons and animation", 2500, 3);
            }
            case 3:
            {
                ShowPlayerDialog(playerid, DIALOG_LIST, DIALOG_STYLE_LIST, "Server list",
                    "First item\nSecond item\nThird item", "Choose", "Back");
            }
            case 4:
            {
                SetPlayerCheckpoint(playerid, -1290.0, 2508.0, 87.5, 3.0);
                gCheckpointActive = 1;
                SendClientMessage(playerid, 0xFFFFFFFF, "Checkpoint set at the sand.");
            }
            case 5:
            {
                gVehicleLocked = !gVehicleLocked;
                SetVehicleParamsEx(gCar, 1, 1, 0, gVehicleLocked, 0, 0, 0);
                GameTextForPlayer(playerid, gVehicleLocked ? "Car locked" : "Car unlocked", 2500, 3);
            }
        }
    }
    else if (dialogid == DIALOG_INPUT)
    {
        if (response)
            SendClientMessageToAll(0xFFD700FF, "Server says: %s", inputtext);
    }
    else if (dialogid == DIALOG_LIST)
    {
        if (!response)
        {
            ShowPlayerDialog(playerid, DIALOG_MAIN, DIALOG_STYLE_LIST, "SA-MP menu",
                "Game text\nDialog input\nWeapons and animation\nDialog list\nCheckpoint\nVehicle lock", "Select",
                "Close");
        }
        else
            SendClientMessage(playerid, 0xFFFFFFFF, "Server list item %d selected.", listitem);
    }
    return 1;
}

public OnPlayerPickUpPickup(playerid, pickupid)
{
    printf(LOG_TAG "OnPlayerPickUpPickup: player=%d pickup=%d", playerid, pickupid);
    SendClientMessage(playerid, 0xFFD700FF, "Server: pickup %d picked up by player %d.", pickupid, playerid);
    DestroyPickup(pickupid);
    gPickupCount = 0;
    SetTimer("RespawnPickup", 5000, false);
    return 1;
}

forward RespawnPickup();
public RespawnPickup()
{
    gPickup = CreatePickup(1240, 1, -1292.0, 2515.0, 87.5, -1);
    if (gPickup != INVALID_PICKUP)
        gPickupCount = 1;
    return 1;
}

public OnPlayerEnterCheckpoint(playerid)
{
    DisablePlayerCheckpoint(playerid);
    gCheckpointActive = 0;
    GameTextForPlayer(playerid, "Server checkpoint reached", 3000, 3);
    return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
    if (strcmp(cmdtext, "/menu", true) == 0)
    {
        ShowPlayerDialog(playerid, DIALOG_MAIN, DIALOG_STYLE_LIST, "SA-MP menu",
            "Game text\nDialog input\nWeapons and animation\nDialog list\nCheckpoint\nVehicle lock", "Select", "Close");
        return 1;
    }
    if (strcmp(cmdtext, "/text", true) == 0)
    {
        ShowPlayerDialog(playerid, DIALOG_INPUT, DIALOG_STYLE_INPUT, "Server input",
            "Type a short message.", "Send", "Cancel");
        return 1;
    }
    if (strcmp(cmdtext, "/msgbox", true) == 0)
    {
        ShowPlayerDialog(playerid, 200, DIALOG_STYLE_MSGBOX, "Server message",
            "This is a server message box.", "OK", "");
        return 1;
    }
    if (strcmp(cmdtext, "/anon", true) == 0)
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
        SetVehicleParamsEx(gCar, 1, 1, 0, 1, 0, 0, 0);
        return 1;
    }
    if (strcmp(cmdtext, "/unlock", true) == 0)
    {
        SetVehicleParamsEx(gCar, 1, 1, 0, 0, 0, 0, 0);
        return 1;
    }
    if (strcmp(cmdtext, "/checkpoint", true) == 0)
    {
        SetPlayerCheckpoint(playerid, -1290.0, 2508.0, 87.5, 3.0);
        return 1;
    }
    if (strcmp(cmdtext, "/textdraw", true) == 0)
    {
        TextDrawShowForPlayer(playerid, gTextDraw);
        TextDrawSetString(gTextDraw, "SA-MP UI TEST 2");
        return 1;
    }
    if (strcmp(cmdtext, "/game", true) == 0)
    {
        GameTextForPlayer(playerid, "Server game text", 3000, 3);
        return 1;
    }
    if (strcmp(cmdtext, "/object", true) == 0)
    {
        MoveObject(gObject, -1294.0, 2512.0, 89.0, 2.0, 0.0, 0.0, 0.0);
        return 1;
    }
    if (strcmp(cmdtext, "/info", true) == 0)
    {
        SendClientMessage(playerid, 0xFFFFFFFF, "/menu /text /msgbox /anon /stopanim /lock /unlock /checkpoint /textdraw /game /object");
        return 1;
    }
    return 0;
}
