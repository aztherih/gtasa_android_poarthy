// Login dialog test: password input dialog, error message, list menu and msgbox.

#include <open.mp>

#define LOG_TAG "[SAMPTEST] "
#define DIALOG_LOGIN 300
#define DIALOG_MENU 301
#define DIALOG_INFO 302

new const Float:gSpawnPos[4] = {-1291.6622, 2513.7566, 87.0500, 355.0};
new gLogged[32];

public OnGameModeInit()
{
    print(LOG_TAG "OnGameModeInit: start (samp_login)");
    SetGameModeText("SA-MP Login Test");
    AddPlayerClass(0, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2], gSpawnPos[3],
        WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);
    printf(LOG_TAG "OnGameModeInit: done (vehicles=0 npcs=0)");
    return 1;
}

public OnPlayerConnect(playerid)
{
    gLogged[playerid] = 0;
    SendClientMessage(playerid, 0xFFD700FF, "Login test. Password is: test");
    ShowLogin(playerid);
    return 1;
}

ShowLogin(playerid)
{
    ShowPlayerDialog(playerid, DIALOG_LOGIN, DIALOG_STYLE_PASSWORD, "Server login",
        "Enter the server password.", "Login", "Cancel");
    return 1;
}

public OnPlayerSpawn(playerid)
{
    SetPlayerPos(playerid, gSpawnPos[0], gSpawnPos[1], gSpawnPos[2]);
    SetPlayerFacingAngle(playerid, gSpawnPos[3]);
    SetCameraBehindPlayer(playerid);
    if (!gLogged[playerid])
        ShowLogin(playerid);
    else
        GameTextForPlayer(playerid, "Welcome back", 3000, 3);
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

public OnDialogResponse(playerid, dialogid, response, listitem, inputtext[])
{
    printf(LOG_TAG "OnDialogResponse: player=%d dialog=%d response=%d item=%d text='%s'", playerid, dialogid,
        response, listitem, inputtext);
    if (dialogid == DIALOG_LOGIN)
    {
        if (response && strcmp(inputtext, "test", true) == 0)
        {
            gLogged[playerid] = 1;
            SendClientMessage(playerid, 0xFFD700FF, "Login OK.");
            ShowPlayerDialog(playerid, DIALOG_MENU, DIALOG_STYLE_LIST, "Main menu",
                "Show info\nOpen login again\nClose", "Select", "Close");
        }
        else
        {
            GameTextForPlayer(playerid, "Wrong password. Try test", 3000, 3);
            ShowLogin(playerid);
        }
    }
    else if (dialogid == DIALOG_MENU)
    {
        if (!response)
            return 1;
        switch (listitem)
        {
            case 0:
                ShowPlayerDialog(playerid, DIALOG_INFO, DIALOG_STYLE_MSGBOX, "Info",
                    "You are logged in to the login test server.", "OK", "");
            case 1:
            {
                gLogged[playerid] = 0;
                ShowLogin(playerid);
            }
            case 2:
                SendClientMessage(playerid, 0xFFFFFFFF, "Menu closed.");
        }
    }
    return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
    if (strcmp(cmdtext, "/login", true) == 0)
    {
        ShowLogin(playerid);
        return 1;
    }
    if (strcmp(cmdtext, "/menu", true) == 0)
    {
        ShowPlayerDialog(playerid, DIALOG_MENU, DIALOG_STYLE_LIST, "Main menu",
            "Show info\nOpen login again\nClose", "Select", "Close");
        return 1;
    }
    return 0;
}
