// SA-MP 0.3.7 / open.mp RPC handlers and outbound sync that extend SampClient.
#include "samp_client.h"

#include <RakClientInterface.h>
#include <BitStream.h>
#include <StringCompressor.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace RakNet;

namespace
{
bool ReadDynStr8(BitStream& bs, char* out, int outSize)
{
    uint8_t len = 0;
    if (!bs.Read(len) || len >= outSize)
        return false;
    out[len] = 0;
    if (len == 0)
        return true;
    return bs.Read(out, (int)len);
}

bool ReadDynStr16(BitStream& bs, char* out, int outSize)
{
    uint16_t len = 0;
    if (!bs.Read(len) || len >= outSize)
        return false;
    out[len] = 0;
    if (len == 0)
        return true;
    return bs.Read(out, (int)len);
}

bool ReadCompressedStr(BitStream& bs, char* out, int outSize)
{
    if (outSize <= 0)
        return false;
    out[0] = 0;
    StringCompressor* c = StringCompressor::Instance();
    if (c == NULL)
        return false;
    return c->DecodeString(out, outSize, &bs);
}

bool ReadVec3(BitStream& bs, float out[3])
{
    return bs.Read(out[0]) && bs.Read(out[1]) && bs.Read(out[2]);
}

void WriteDynStr8(BitStream& bs, const char* text)
{
    size_t len = text ? strlen(text) : 0;
    if (len > 255)
        len = 255;
    bs.Write((uint8_t)len);
    if (len > 0)
        bs.Write(text, (int)len);
}

float HeadingFromQuat(float qw, float qx, float qy, float qz)
{
    return -(float)(atan2(qx * qy + qz * qw, 0.5f - qx * qx - qz * qz) * 57.29577951308232);
}

int WeaponSlot(int weapon)
{
    if (weapon <= 0)
        return 0;
    if (weapon <= 15)
        return 1;
    if (weapon >= 22 && weapon <= 27)
        return 2;
    if (weapon >= 28 && weapon <= 32)
        return 3;
    if (weapon == 33 || weapon == 34)
        return 4;
    if (weapon >= 35 && weapon <= 38)
        return 5;
    if (weapon >= 39 && weapon <= 43)
        return 6;
    if (weapon >= 44 && weapon <= 46)
        return 7;
    if (weapon == 47)
        return 8;
    if (weapon >= 48 && weapon <= 54)
        return 9;
    if (weapon == 55)
        return 10;
    if (weapon >= 56 && weapon <= 57)
        return 11;
    if (weapon == 58)
        return 12;
    return 0;
}
}  // namespace

// ---- outbound -------------------------------------------------------------

bool SampClient::SendDialogResponse(int dialogId, int response, int listItem, const char* text)
{
    if (rak_ == NULL || state_ < SAMP_STATE_JOINED)
        return false;
    BitStream bs;
    bs.Write((int16_t)dialogId);
    bs.Write((uint8_t)response);
    bs.Write((int16_t)listItem);
    WriteDynStr8(bs, text ? text : "");
    bool sent = rak_->RPC((RPCID)SAMP_RPC_DialogResponse, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                          UNASSIGNED_NETWORK_ID, NULL);
    dialog_.active = false;
    dialog_.serial++;
    Log("sent RPC_OnPlayerDialogResponse (62): id=%d response=%d item=%d textLen=%u -> %s", dialogId, response,
        listItem, (unsigned)(text ? strlen(text) : 0), sent ? "queued" : "FAILED");
    return sent;
}

bool SampClient::RequestScores()
{
    if (rak_ == NULL || state_ < SAMP_STATE_JOINED)
        return false;
    BitStream bs;
    return rak_->RPC((RPCID)SAMP_RPC_UpdateScoresPingsIPs, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                     UNASSIGNED_NETWORK_ID, NULL);
}

bool SampClient::SendPickupPickedUp(int pickupId)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_)
        return false;
    BitStream bs;
    bs.Write((int32_t)pickupId);
    return rak_->RPC((RPCID)SAMP_RPC_OnPlayerPickUpPickup, &bs, HIGH_PRIORITY, RELIABLE, 0, false,
                     UNASSIGNED_NETWORK_ID, NULL);
}

bool SampClient::SendPlayerDeath(int killerId, int weapon)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED)
        return false;
    BitStream bs;
    bs.Write((uint8_t)(weapon & 0xFF));
    bs.Write((uint16_t)(killerId < 0 ? 0xFFFF : killerId));
    return rak_->RPC((RPCID)53, &bs, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID, NULL);
}

bool SampClient::SendVehicleSync(int vehicleId, const float pos[3], const float rotation[4], const float velocity[3],
                                 float vehicleHealth, unsigned char health, unsigned char armour, unsigned short keys,
                                 unsigned short leftRight, unsigned short upDown, unsigned char weapon, unsigned char siren,
                                 unsigned char landingGear)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_)
        return false;
    BitStream bs;
    bs.Write((uint8_t)SAMP_PACKET_VehicleSync);
    bs.Write((uint16_t)vehicleId);
    bs.Write(leftRight);  // left/right analog
    bs.Write(upDown);     // up/down analog
    bs.Write((uint16_t)keys);
    bs.Write(rotation[0]);
    bs.Write(rotation[1]);
    bs.Write(rotation[2]);
    bs.Write(rotation[3]);
    bs.Write(pos[0]);
    bs.Write(pos[1]);
    bs.Write(pos[2]);
    bs.Write(velocity[0]);
    bs.Write(velocity[1]);
    bs.Write(velocity[2]);
    bs.Write(vehicleHealth);
    bs.Write(health);
    bs.Write(armour);
    bs.Write(weapon);
    bs.Write(siren);
    bs.Write(landingGear);
    bs.Write((uint16_t)0);  // no trailer
    bs.Write((uint32_t)0);  // hydra thrust
    bool sent = rak_->Send(&bs, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0);
    if (sent)
        vehicleSyncSent_++;
    return sent;
}

bool SampClient::SendPassengerSync(int vehicleId, int seat, const float pos[3], unsigned char health, unsigned char armour,
                                   unsigned short keys, unsigned short leftRight, unsigned short upDown,
                                   unsigned char weapon, bool driveBy)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_ || pos == NULL)
        return false;
    if (seat < 1)
        seat = 1;
    if (seat > 3)
        seat = 3;
    unsigned short seatFlags = (unsigned short)(seat & 0x3F);
    if (driveBy)
        seatFlags |= 0x40;
    seatFlags |= (unsigned short)(((unsigned)weapon & 0x3F) << 8);
    BitStream bs;
    bs.Write((uint8_t)SAMP_PACKET_PassengerSync);
    bs.Write((uint16_t)vehicleId);
    bs.Write(seatFlags);
    bs.Write(health);
    bs.Write(armour);
    bs.Write(leftRight);
    bs.Write(upDown);
    bs.Write(keys);
    bs.Write(pos[0]);
    bs.Write(pos[1]);
    bs.Write(pos[2]);
    return rak_->Send(&bs, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0);
}

bool SampClient::SendEnterVehicleNotify(int vehicleId, bool passenger)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_)
        return false;
    BitStream bs;
    bs.Write((uint16_t)vehicleId);
    bs.Write((uint8_t)(passenger ? 1 : 0));
    bool sent = rak_->RPC((RPCID)SAMP_RPC_EnterVehicle, &bs, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID,
                          NULL);
    Log("sent RPC_EnterVehicle (26): vehicle=%d passenger=%d -> %s", vehicleId, passenger ? 1 : 0,
        sent ? "queued" : "FAILED");
    return sent;
}

bool SampClient::SendExitVehicleNotify(int vehicleId)
{
    if (rak_ == NULL || state_ < SAMP_STATE_INITIALIZED || !spawned_)
        return false;
    BitStream bs;
    bs.Write((uint16_t)vehicleId);
    bool sent = rak_->RPC((RPCID)SAMP_RPC_ExitVehicle, &bs, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID,
                          NULL);
    Log("sent RPC_ExitVehicle (154): vehicle=%d -> %s", vehicleId, sent ? "queued" : "FAILED");
    return sent;
}

// ---- RPC dispatch ---------------------------------------------------------

#define FORWARD_RPC(name, handler)                                                 \
    void SampClient::OnRpc##name(RPCParameters* params, void* extra)               \
    {                                                                              \
        static_cast<SampClient*>(extra)->handler(params);                          \
    }

FORWARD_RPC(ShowDialog, HandleShowDialog)
FORWARD_RPC(ShowTextLabel, HandleShowTextLabel)
FORWARD_RPC(HideTextLabel, HandleHideTextLabel)
FORWARD_RPC(SetCheckpoint, HandleSetCheckpoint)
FORWARD_RPC(DisableCheckpoint, HandleDisableCheckpoint)
FORWARD_RPC(SetRaceCheckpoint, HandleSetRaceCheckpoint)
FORWARD_RPC(DisableRaceCheckpoint, HandleDisableRaceCheckpoint)
FORWARD_RPC(SetMapIcon, HandleSetMapIcon)
FORWARD_RPC(RemoveMapIcon, HandleRemoveMapIcon)
FORWARD_RPC(GiveWeapon, HandleGiveWeapon)
FORWARD_RPC(ResetWeapons, HandleResetWeapons)
FORWARD_RPC(SetArmedWeapon, HandleSetArmedWeapon)
FORWARD_RPC(ApplyAnimation, HandleApplyAnimation)
FORWARD_RPC(ClearTasks, HandleClearTasks)
FORWARD_RPC(ToggleControllable, HandleToggleControllable)
FORWARD_RPC(CreatePickup, HandleCreatePickup)
FORWARD_RPC(DestroyPickup, HandleDestroyPickup)
FORWARD_RPC(CreateObject, HandleCreateObject)
FORWARD_RPC(DestroyObject, HandleDestroyObject)
FORWARD_RPC(MoveObject, HandleMoveObject)
FORWARD_RPC(StopObject, HandleStopObject)
FORWARD_RPC(SetObjectPos, HandleSetObjectPos)
FORWARD_RPC(SetObjectRot, HandleSetObjectRot)
FORWARD_RPC(SetAttachedObject, HandleSetAttachedObject)
FORWARD_RPC(ShowTextDraw, HandleShowTextDraw)
FORWARD_RPC(HideTextDraw, HandleHideTextDraw)
FORWARD_RPC(SetTextDrawString, HandleSetTextDrawString)
FORWARD_RPC(SetVehicleHealth, HandleSetVehicleHealth)
FORWARD_RPC(SetVehicleParams, HandleSetVehicleParams)
FORWARD_RPC(SetVehiclePos, HandleSetVehiclePos)
FORWARD_RPC(SetVehicleZAngle, HandleSetVehicleZAngle)
FORWARD_RPC(SetVehicleColours, HandleSetVehicleColours)
FORWARD_RPC(EnterVehicle, HandleEnterVehicle)
FORWARD_RPC(ExitVehicle, HandleExitVehicle)
FORWARD_RPC(SetPlayerTeam, HandleSetPlayerTeam)
FORWARD_RPC(SetPlayerGravity, HandleSetPlayerGravity)
FORWARD_RPC(SetPlayerVelocity, HandleSetPlayerVelocity)
FORWARD_RPC(SetPlayerChatBubble, HandleSetPlayerChatBubble)
FORWARD_RPC(ScoresPings, HandleScoresPings)

#undef FORWARD_RPC

// ---- RPC handlers ---------------------------------------------------------

void SampClient::HandleShowDialog(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    int16_t id = 0;
    uint8_t style = 0;
    char title[256], button1[64], button2[64], body[4096];
    title[0] = button1[0] = button2[0] = body[0] = 0;
    if (!bs.Read(id) || !bs.Read(style) || !ReadDynStr8(bs, title, sizeof(title)) ||
        !ReadDynStr8(bs, button1, sizeof(button1)) || !ReadDynStr8(bs, button2, sizeof(button2)) ||
        !ReadCompressedStr(bs, body, sizeof(body)))
    {
        Log("RPC_ShowDialog (61): short packet");
        return;
    }
    dialog_.active = true;
    dialog_.id = id;
    dialog_.style = style;
    snprintf(dialog_.title, sizeof(dialog_.title), "%s", title);
    snprintf(dialog_.button1, sizeof(dialog_.button1), "%s", button1);
    snprintf(dialog_.button2, sizeof(dialog_.button2), "%s", button2);
    snprintf(dialog_.body, sizeof(dialog_.body), "%s", body);
    dialog_.serial++;
    Log("RPC_ShowDialog (61): id=%d style=%u title='%s' bodyLen=%u", (int)id, (unsigned)style, title,
        (unsigned)strlen(body));
}

void SampClient::HandleShowTextLabel(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint32_t colour = 0;
    float pos[3] = {0, 0, 0}, drawDistance = 0.0f;
    uint8_t los = 0;
    uint16_t playerAttach = 0, vehicleAttach = 0;
    char text[512];
    text[0] = 0;
    if (!bs.Read(id) || !bs.Read(colour) || !ReadVec3(bs, pos) || !bs.Read(drawDistance) || !bs.Read(los) ||
        !bs.Read(playerAttach) || !bs.Read(vehicleAttach) || !ReadCompressedStr(bs, text, sizeof(text)))
    {
        Log("RPC_PlayerShowTextLabel (36): parse failed");
        return;
    }
    if (id >= SAMP_MAX_TEXT_LABELS)
    {
        Log("RPC_PlayerShowTextLabel (36): id=%u exceeds limit", (unsigned)id);
        return;
    }
    SampTextLabel& l = textLabels_[id];
    l.active = true;
    l.id = id;
    l.colour = colour;
    l.pos[0] = pos[0];
    l.pos[1] = pos[1];
    l.pos[2] = pos[2];
    l.drawDistance = drawDistance;
    l.los = los;
    l.playerAttach = playerAttach;
    l.vehicleAttach = vehicleAttach;
    snprintf(l.text, sizeof(l.text), "%s", text);
    l.serial++;
    textLabelEpoch_++;
    Log("RPC_PlayerShowTextLabel (36): id=%u pos=%.2f,%.2f,%.2f text='%s'", (unsigned)id, pos[0], pos[1], pos[2],
        text);
}

void SampClient::HandleHideTextLabel(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_TEXT_LABELS)
        return;
    textLabels_[id].active = false;
    textLabels_[id].serial++;
    textLabelEpoch_++;
}

void SampClient::HandleSetCheckpoint(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float pos[3], size = 4.0f;
    if (!ReadVec3(bs, pos) || !bs.Read(size))
        return;
    checkpoint_.active = true;
    checkpoint_.type = 0;
    checkpoint_.pos[0] = pos[0];
    checkpoint_.pos[1] = pos[1];
    checkpoint_.pos[2] = pos[2];
    checkpoint_.size = size;
    checkpoint_.serial++;
    Log("RPC_SetPlayerCheckpoint (107): %.2f,%.2f,%.2f size=%.1f", pos[0], pos[1], pos[2], size);
}

void SampClient::HandleDisableCheckpoint(RPCParameters* params)
{
    (void)params;
    checkpoint_.active = false;
    checkpoint_.serial++;
    Log("RPC_DisablePlayerCheckpoint (37)");
}

void SampClient::HandleSetRaceCheckpoint(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t type = 0;
    float pos[3], next[3], size = 4.0f;
    if (!bs.Read(type) || !ReadVec3(bs, pos) || !ReadVec3(bs, next) || !bs.Read(size))
        return;
    checkpoint_.active = true;
    checkpoint_.type = type;
    checkpoint_.pos[0] = pos[0];
    checkpoint_.pos[1] = pos[1];
    checkpoint_.pos[2] = pos[2];
    checkpoint_.nextPos[0] = next[0];
    checkpoint_.nextPos[1] = next[1];
    checkpoint_.nextPos[2] = next[2];
    checkpoint_.size = size;
    checkpoint_.serial++;
    Log("RPC_SetPlayerRaceCheckpoint (38): type=%u pos=%.2f,%.2f,%.2f", (unsigned)type, pos[0], pos[1], pos[2]);
}

void SampClient::HandleDisableRaceCheckpoint(RPCParameters* params)
{
    (void)params;
    checkpoint_.active = false;
    checkpoint_.serial++;
    Log("RPC_DisableRaceCheckpoint (39)");
}

void SampClient::HandleSetMapIcon(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t id = 0, type = 0, style = 0;
    float pos[3];
    uint32_t colour = 0;
    if (!bs.Read(id) || !ReadVec3(bs, pos) || !bs.Read(type) || !bs.Read(colour) || !bs.Read(style))
        return;
    if (id >= SAMP_MAX_MAP_ICONS)
        return;
    SampMapIcon& m = mapIcons_[id];
    m.active = true;
    m.id = id;
    m.pos[0] = pos[0];
    m.pos[1] = pos[1];
    m.pos[2] = pos[2];
    m.type = type;
    m.colour = colour;
    m.style = style;
    mapIconEpoch_++;
    Log("RPC_SetPlayerMapIcon (56): id=%u type=%u pos=%.1f,%.1f,%.1f", (unsigned)id, (unsigned)type, pos[0], pos[1],
        pos[2]);
}

void SampClient::HandleRemoveMapIcon(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_MAP_ICONS)
        return;
    mapIcons_[id].active = false;
    mapIconEpoch_++;
}

void SampClient::HandleGiveWeapon(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t weapon = 0, ammo = 0;
    if (!bs.Read(weapon) || !bs.Read(ammo))
        return;
    int slot = WeaponSlot((int)weapon);
    weapons_[slot].weapon = (int)weapon;
    weapons_[slot].ammo = (int)ammo;
    weaponSerial_++;
    Log("RPC_GivePlayerWeapon (22): weapon=%u ammo=%u slot=%d", (unsigned)weapon, (unsigned)ammo, slot);
}

void SampClient::HandleResetWeapons(RPCParameters* params)
{
    (void)params;
    memset(weapons_, 0, sizeof(weapons_));
    armedWeapon_ = 0;
    weaponSerial_++;
    Log("RPC_ResetPlayerWeapons (21)");
}

void SampClient::HandleSetArmedWeapon(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint32_t weapon = 0;
    if (!bs.Read(weapon))
        return;
    armedWeapon_ = (int)weapon;
    weaponSerial_++;
    Log("RPC_SetPlayerArmedWeapon (67): weapon=%u", (unsigned)weapon);
}

void SampClient::HandleApplyAnimation(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0;
    char lib[64], name[64];
    lib[0] = name[0] = 0;
    float delta = 0.0f;
    bool loop = false, lockX = false, lockY = false, freeze = false;
    uint32_t time = 0;
    if (!bs.Read(player) || !ReadDynStr8(bs, lib, sizeof(lib)) || !ReadDynStr8(bs, name, sizeof(name)) ||
        !bs.Read(delta) || !bs.Read(loop) || !bs.Read(lockX) || !bs.Read(lockY) || !bs.Read(freeze) ||
        !bs.Read(time))
        return;
    if (player == (uint16_t)playerId_ || player == 0xFFFF)
    {
        animation_.active = true;
        snprintf(animation_.lib, sizeof(animation_.lib), "%s", lib);
        snprintf(animation_.name, sizeof(animation_.name), "%s", name);
        animation_.delta = delta;
        animation_.loop = loop ? 1 : 0;
        animation_.lockX = lockX ? 1 : 0;
        animation_.lockY = lockY ? 1 : 0;
        animation_.freeze = freeze ? 1 : 0;
        animation_.time = (int)time;
        animation_.serial++;
    }
    else if (player < SAMP_MAX_PLAYERS)
    {
        remotePlayers_[player].animId = (int)time;
        remotePlayers_[player].animFlags = (loop ? 1 : 0) | (lockX ? 2 : 0) | (lockY ? 4 : 0) | (freeze ? 8 : 0);
        remotePlayers_[player].serial++;
    }
    Log("RPC_ApplyPlayerAnimation (86): player=%u lib='%s' name='%s'", (unsigned)player, lib, name);
}

void SampClient::HandleClearTasks(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0;
    if (!bs.Read(player))
        return;
    if (player == (uint16_t)playerId_ || player == 0xFFFF)
    {
        animation_.active = false;
        animation_.serial++;
    }
}

void SampClient::HandleToggleControllable(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint8_t enable = 0;
    if (!bs.Read(enable))
        return;
    controllable_ = enable != 0;
    controllableSerial_++;
    Log("RPC_TogglePlayerControllable (15): enable=%u", (unsigned)enable);
}

void SampClient::HandleCreatePickup(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    int32_t id = 0, model = 0, type = 0;
    float pos[3];
    if (!bs.Read(id) || !bs.Read(model) || !bs.Read(type) || !ReadVec3(bs, pos))
        return;
    int slot = -1;
    for (int i = 0; i < SAMP_MAX_PICKUPS; ++i)
    {
        if (pickups_[i].active && pickups_[i].id == id)
        {
            slot = i;
            break;
        }
    }
    if (slot < 0 && id >= 0 && id < SAMP_MAX_PICKUPS && !pickups_[id].active)
        slot = id;
    for (int i = 0; slot < 0 && i < SAMP_MAX_PICKUPS; ++i)
    {
        if (!pickups_[i].active)
            slot = i;
    }
    if (slot < 0)
        return;
    SampPickup& p = pickups_[slot];
    p.active = true;
    p.id = (int)id;
    p.model = (int)model;
    p.type = (int)type;
    p.pos[0] = pos[0];
    p.pos[1] = pos[1];
    p.pos[2] = pos[2];
    pickupEpoch_++;
    Log("RPC_CreatePickup (95): id=%d model=%d type=%d pos=%.2f,%.2f,%.2f", (int)id, (int)model, (int)type, pos[0],
        pos[1], pos[2]);
}

void SampClient::HandleDestroyPickup(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    int32_t id = 0;
    if (!bs.Read(id))
        return;
    for (int i = 0; i < SAMP_MAX_PICKUPS; ++i)
    {
        if (pickups_[i].active && pickups_[i].id == id)
        {
            pickups_[i].active = false;
            pickupEpoch_++;
            break;
        }
    }
}

void SampClient::HandleCreateObject(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    int32_t model = 0;
    float pos[3], rot[3], drawDistance = 0.0f;
    uint8_t camCol = 0;
    if (!bs.Read(id) || !bs.Read(model) || !ReadVec3(bs, pos) || !ReadVec3(bs, rot) || !bs.Read(drawDistance) ||
        !bs.Read(camCol))
        return;
    uint16_t attachVehicle = 0, attachObject = 0;
    if (!bs.Read(attachVehicle) || !bs.Read(attachObject))
        return;
    if (attachVehicle != 0xFFFF || attachObject != 0xFFFF)
    {
        float off[3], arot[3];
        uint8_t syncRot = 0;
        if (!ReadVec3(bs, off) || !ReadVec3(bs, arot) || !bs.Read(syncRot))
            return;
    }
    uint8_t materialsCount = 0;
    if (!bs.Read(materialsCount))
        return;
    for (int i = 0; i < (int)materialsCount; ++i)
    {
        uint8_t mtype = 0, midx = 0;
        if (!bs.Read(mtype) || !bs.Read(midx))
            return;
        if (mtype == 0)
        {
            uint16_t mmodel = 0;
            uint32_t mcolour = 0;
            char a[128], b[128];
            if (!bs.Read(mmodel) || !ReadDynStr8(bs, a, sizeof(a)) || !ReadDynStr8(bs, b, sizeof(b)) ||
                !bs.Read(mcolour))
                return;
        }
        else if (mtype == 1)
        {
            uint8_t msize = 0, fsize = 0, bold = 0, align = 0;
            uint32_t fcol = 0, bcol = 0;
            char font[128], text[512];
            if (!bs.Read(msize) || !ReadDynStr8(bs, font, sizeof(font)) || !bs.Read(fsize) || !bs.Read(bold) ||
                !bs.Read(fcol) || !bs.Read(bcol) || !bs.Read(align) || !ReadCompressedStr(bs, text, sizeof(text)))
                return;
        }
    }
    if (id >= SAMP_MAX_OBJECTS)
        return;
    SampObject& o = objects_[id];
    o.active = true;
    o.id = id;
    o.model = (int)model;
    o.pos[0] = pos[0];
    o.pos[1] = pos[1];
    o.pos[2] = pos[2];
    o.rotation[0] = rot[0];
    o.rotation[1] = rot[1];
    o.rotation[2] = rot[2];
    o.drawDistance = drawDistance;
    o.cameraCollision = camCol ? 0 : 1;
    o.moveSpeed = 0.0f;
    o.targetPos[0] = pos[0];
    o.targetPos[1] = pos[1];
    o.targetPos[2] = pos[2];
    o.targetRotation[0] = rot[0];
    o.targetRotation[1] = rot[1];
    o.targetRotation[2] = rot[2];
    o.serial++;
    objectEpoch_++;
    Log("RPC_CreateObject (44): id=%u model=%d pos=%.2f,%.2f,%.2f", (unsigned)id, (int)model, pos[0], pos[1],
        pos[2]);
}

void SampClient::HandleDestroyObject(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_OBJECTS)
        return;
    objects_[id].active = false;
    objects_[id].serial++;
    objectEpoch_++;
}

void SampClient::HandleMoveObject(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float currentPos[3], targetPos[3], speed = 0.0f, targetRot[3];
    if (!bs.Read(id) || !ReadVec3(bs, currentPos) || !ReadVec3(bs, targetPos) || !bs.Read(speed) ||
        !ReadVec3(bs, targetRot))
        return;
    if (id >= SAMP_MAX_OBJECTS || !objects_[id].active)
        return;
    SampObject& o = objects_[id];
    o.pos[0] = currentPos[0];
    o.pos[1] = currentPos[1];
    o.pos[2] = currentPos[2];
    o.targetPos[0] = targetPos[0];
    o.targetPos[1] = targetPos[1];
    o.targetPos[2] = targetPos[2];
    o.moveSpeed = speed;
    o.targetRotation[0] = targetRot[0];
    o.targetRotation[1] = targetRot[1];
    o.targetRotation[2] = targetRot[2];
    o.serial++;
    objectEpoch_++;
}

void SampClient::HandleStopObject(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_OBJECTS)
        return;
    objects_[id].moveSpeed = 0.0f;
    objects_[id].serial++;
    objectEpoch_++;
}

void SampClient::HandleSetObjectPos(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float pos[3];
    if (!bs.Read(id) || !ReadVec3(bs, pos) || id >= SAMP_MAX_OBJECTS)
        return;
    SampObject& o = objects_[id];
    for (int i = 0; i < 3; ++i)
    {
        o.pos[i] = pos[i];
        o.targetPos[i] = pos[i];
    }
    o.moveSpeed = 0.0f;
    o.serial++;
    objectEpoch_++;
}

void SampClient::HandleSetObjectRot(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float rot[3];
    if (!bs.Read(id) || !ReadVec3(bs, rot) || id >= SAMP_MAX_OBJECTS)
        return;
    SampObject& o = objects_[id];
    for (int i = 0; i < 3; ++i)
    {
        o.rotation[i] = rot[i];
        o.targetRotation[i] = rot[i];
    }
    o.serial++;
    objectEpoch_++;
}

void SampClient::HandleSetAttachedObject(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0;
    uint32_t index = 0;
    bool create = false;
    if (!bs.Read(player) || !bs.Read(index) || !bs.Read(create))
        return;
    SampAttachedObject tmp;
    memset(&tmp, 0, sizeof(tmp));
    if (create)
    {
        uint32_t model = 0, bone = 0, c1 = 0, c2 = 0;
        if (!bs.Read(model) || !bs.Read(bone) || !ReadVec3(bs, tmp.offset) || !ReadVec3(bs, tmp.rotation) ||
            !ReadVec3(bs, tmp.scale) || !bs.Read(c1) || !bs.Read(c2))
            return;
        tmp.active = true;
        tmp.model = (int)model;
        tmp.bone = (int)bone;
        tmp.colour1 = c1;
        tmp.colour2 = c2;
    }
    if (index >= SAMP_MAX_ATTACHED)
        return;
    if (player == (uint16_t)playerId_ || player == 0xFFFF)
    {
        localAttached_[index] = tmp;
        weaponSerial_++;  // reuse as local appearance serial
    }
    else if (player < SAMP_MAX_PLAYERS)
    {
        remotePlayers_[player].attached[index] = tmp;
        remotePlayers_[player].serial++;
    }
}

void SampClient::HandleShowTextDraw(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint8_t flags = 0;
    float letterSize[2], textSize[2], pos[2], rot[3], zoom = 0.0f;
    uint32_t letterColour = 0, boxColour = 0, backgroundColour = 0;
    uint8_t shadow = 0, outline = 0, style = 0, selectable = 0;
    uint16_t model = 0;
    int16_t colour1 = 0, colour2 = 0;
    char text[512];
    text[0] = 0;
    if (!bs.Read(id) || !bs.Read(flags) || !bs.Read(letterSize[0]) || !bs.Read(letterSize[1]) ||
        !bs.Read(letterColour) || !bs.Read(textSize[0]) || !bs.Read(textSize[1]) || !bs.Read(boxColour) ||
        !bs.Read(shadow) || !bs.Read(outline) || !bs.Read(backgroundColour) || !bs.Read(style) ||
        !bs.Read(selectable) || !bs.Read(pos[0]) || !bs.Read(pos[1]) || !bs.Read(model) || !ReadVec3(bs, rot) ||
        !bs.Read(zoom) || !bs.Read(colour1) || !bs.Read(colour2) || !ReadDynStr16(bs, text, sizeof(text)))
    {
        Log("RPC_PlayerShowTextDraw (134): parse failed");
        return;
    }
    if (id >= SAMP_MAX_TEXT_DRAWS)
        return;
    SampTextDraw& t = textDraws_[id];
    t.active = true;
    t.id = id;
    t.flags = flags;
    t.letterSizeX = letterSize[0];
    t.letterSizeY = letterSize[1];
    t.letterColour = letterColour;
    t.textSizeX = textSize[0];
    t.textSizeY = textSize[1];
    t.boxColour = boxColour;
    t.shadow = shadow;
    t.outline = outline;
    t.backgroundColour = backgroundColour;
    t.style = style;
    t.selectable = selectable;
    t.posX = pos[0];
    t.posY = pos[1];
    t.model = model;
    t.rotation[0] = rot[0];
    t.rotation[1] = rot[1];
    t.rotation[2] = rot[2];
    t.zoom = zoom;
    t.colour1 = colour1;
    t.colour2 = colour2;
    snprintf(t.text, sizeof(t.text), "%s", text);
    t.serial++;
    textDrawEpoch_++;
    Log("RPC_PlayerShowTextDraw (134): id=%u style=%u text='%s'", (unsigned)id, (unsigned)style, text);
}

void SampClient::HandleHideTextDraw(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_TEXT_DRAWS)
        return;
    textDraws_[id].active = false;
    textDraws_[id].serial++;
    textDrawEpoch_++;
}

void SampClient::HandleSetTextDrawString(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    char text[512];
    text[0] = 0;
    if (!bs.Read(id) || !ReadDynStr16(bs, text, sizeof(text)) || id >= SAMP_MAX_TEXT_DRAWS)
        return;
    snprintf(textDraws_[id].text, sizeof(textDraws_[id].text), "%s", text);
    textDraws_[id].serial++;
    textDrawEpoch_++;
}

void SampClient::HandleSetVehicleHealth(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float health = 0.0f;
    if (!bs.Read(id) || !bs.Read(health) || id >= SAMP_MAX_VEHICLES)
        return;
    SampRemoteVehicle& v = remoteVehicles_[id];
    v.health = health;
    v.serial++;
    remoteVehicleEpoch_++;
}

void SampClient::HandleSetVehicleParams(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint8_t p[16];
    if (!bs.Read(id) || id >= SAMP_MAX_VEHICLES)
        return;
    for (int i = 0; i < 16; ++i)
    {
        if (!bs.Read(p[i]))
            return;
    }
    SampRemoteVehicle& v = remoteVehicles_[id];
    v.engine = p[0];
    v.lights = p[1];
    v.alarm = p[2];
    v.doors = p[3];
    v.bonnet = p[4];
    v.boot = p[5];
    v.objective = p[6];
    v.siren = p[7];
    v.serial++;
    remoteVehicleEpoch_++;
}

void SampClient::HandleSetVehiclePos(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float pos[3];
    if (!bs.Read(id) || !ReadVec3(bs, pos) || id >= SAMP_MAX_VEHICLES)
        return;
    SampRemoteVehicle& v = remoteVehicles_[id];
    for (int i = 0; i < 3; ++i)
        v.pos[i] = pos[i];
    v.vel[0] = v.vel[1] = v.vel[2] = 0.0f;
    v.syncSerial++;
    v.syncCount++;
    v.lastSyncTick = Now();
    v.serial++;
    remoteVehicleEpoch_++;
}

void SampClient::HandleSetVehicleZAngle(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    float angle = 0.0f;
    if (!bs.Read(id) || !bs.Read(angle) || id >= SAMP_MAX_VEHICLES)
        return;
    SampRemoteVehicle& v = remoteVehicles_[id];
    v.angle = angle;
    float half = angle * 0.5f * 0.017453292519943295f;
    v.quat[0] = cosf(half);
    v.quat[1] = 0.0f;
    v.quat[2] = 0.0f;
    v.quat[3] = sinf(half);
    v.syncSerial++;
    v.syncCount++;
    v.lastSyncTick = Now();
    v.serial++;
    remoteVehicleEpoch_++;
}

void SampClient::HandleSetVehicleColours(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t id = 0;
    uint8_t c1 = 0, c2 = 0;
    if (!bs.Read(id) || !bs.Read(c1) || !bs.Read(c2) || id >= SAMP_MAX_VEHICLES)
        return;
    SampRemoteVehicle& v = remoteVehicles_[id];
    v.colour1 = c1;
    v.colour2 = c2;
    v.serial++;
    remoteVehicleEpoch_++;
}

void SampClient::HandleEnterVehicle(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0, vehicle = 0;
    uint8_t passenger = 0;
    if (!bs.Read(player) || !bs.Read(vehicle) || !bs.Read(passenger))
        return;
    if (player == (uint16_t)playerId_)
    {
        vehicleId_ = vehicle;
        vehicleSeat_ = passenger;
        return;
    }
    if (player < SAMP_MAX_PLAYERS)
    {
        remotePlayers_[player].vehicleId = vehicle;
        remotePlayers_[player].seat = passenger ? 1 : 0;
        remotePlayers_[player].serial++;
        remotePlayerEpoch_++;
    }
    Log("RPC_EnterVehicle (26): player=%u vehicle=%u passenger=%u", (unsigned)player, (unsigned)vehicle,
        (unsigned)passenger);
}

void SampClient::HandleExitVehicle(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0, vehicle = 0;
    if (!bs.Read(player) || !bs.Read(vehicle))
        return;
    if (player == (uint16_t)playerId_)
    {
        vehicleId_ = -1;
        vehicleSeat_ = -1;
        return;
    }
    if (player < SAMP_MAX_PLAYERS)
    {
        remotePlayers_[player].vehicleId = -1;
        remotePlayers_[player].seat = -1;
        remotePlayers_[player].serial++;
        remotePlayerEpoch_++;
    }
}

void SampClient::HandleSetPlayerTeam(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0;
    uint8_t team = 0;
    if (!bs.Read(player) || !bs.Read(team))
        return;
    if (player == (uint16_t)playerId_)
        team_ = team;
}

void SampClient::HandleSetPlayerGravity(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float gravity = 0.0f;
    if (!bs.Read(gravity))
        return;
    gravity_ = gravity;
    gravitySerial_++;
}

void SampClient::HandleSetPlayerVelocity(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    float vel[3];
    if (!ReadVec3(bs, vel))
        return;
    velocity_[0] = vel[0];
    velocity_[1] = vel[1];
    velocity_[2] = vel[2];
    velocitySerial_++;
}

void SampClient::HandleSetPlayerChatBubble(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    uint16_t player = 0;
    uint32_t colour = 0, expire = 0;
    float distance = 0.0f;
    char text[128];
    text[0] = 0;
    if (!bs.Read(player) || !bs.Read(colour) || !bs.Read(distance) || !bs.Read(expire) ||
        !ReadDynStr8(bs, text, sizeof(text)))
        return;
    Log("RPC_SetPlayerChatBubble (59): player=%u text='%s'", (unsigned)player, text);
}

void SampClient::HandleScoresPings(RPCParameters* params)
{
    BitStream bs(params->input, (params->numberOfBitsOfData + 7) / 8, false);
    scoreCount_ = 0;
    while (bs.GetNumberOfUnreadBits() >= 80 && scoreCount_ < SAMP_MAX_SCORES)
    {
        uint16_t id = 0;
        int32_t score = 0;
        uint32_t ping = 0;
        if (!bs.Read(id) || !bs.Read(score) || !bs.Read(ping))
            break;
        scores_[scoreCount_].id = id;
        scores_[scoreCount_].score = score;
        scores_[scoreCount_].ping = (int)ping;
        scoreCount_++;
    }
    scoreSerial_++;
    Log("RPC_SendPlayerScoresAndPings (155): %d players", scoreCount_);
}

void SampClient::HandleAimSyncPacket(BitStream& bs)
{
    uint16_t id = 0;
    uint8_t camMode = 0;
    float front[3], pos[3], aimZ = 0.0f;
    uint8_t zoomWep = 0, aspect = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS || id == (uint16_t)playerId_)
        return;
    if (!bs.Read(camMode) || !bs.Read(front[0]) || !bs.Read(front[1]) || !bs.Read(front[2]) || !bs.Read(pos[0]) ||
        !bs.Read(pos[1]) || !bs.Read(pos[2]) || !bs.Read(aimZ) || !bs.Read(zoomWep) || !bs.Read(aspect))
        return;
    SampRemotePlayer& p = remotePlayers_[id];
    if (!p.active)
        return;
    p.aimValid = true;
    for (int k = 0; k < 3; ++k)
    {
        p.aimFront[k] = front[k];
        p.aimPos[k] = pos[k];
    }
    p.aimPos[2] += aimZ;
    p.aimSerial++;
}

void SampClient::HandleBulletSyncPacket(BitStream& bs)
{
    uint16_t id = 0;
    uint8_t hitType = 0;
    uint16_t hitId = 0;
    float origin[3], hitPos[3], offset[3];
    uint8_t weapon = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS)
        return;
    if (!bs.Read(hitType) || !bs.Read(hitId) || !bs.Read(origin[0]) || !bs.Read(origin[1]) || !bs.Read(origin[2]) ||
        !bs.Read(hitPos[0]) || !bs.Read(hitPos[1]) || !bs.Read(hitPos[2]) || !bs.Read(offset[0]) ||
        !bs.Read(offset[1]) || !bs.Read(offset[2]) || !bs.Read(weapon))
        return;
    if (!remotePlayers_[id].active)
        return;
    if ((weapon & 0x3F) > 0 && (weapon & 0x3F) <= 46)
        remotePlayers_[id].weapon = weapon & 0x3F;
    SampBulletSync ev;
    ev.shooterId = id;
    ev.hitType = hitType;
    ev.hitId = hitId;
    for (int k = 0; k < 3; ++k)
    {
        ev.origin[k] = origin[k];
        ev.hitPos[k] = hitPos[k];
    }
    ev.weapon = weapon;
    if (bulletCount_ < 32)
    {
        int idx = (bulletHead_ + bulletCount_) % 32;
        bulletQueue_[idx] = ev;
        bulletCount_++;
    }
    Log("pkt206 bullet sync from=%u hitType=%u hitId=%u weapon=%u origin=(%.2f,%.2f,%.2f) hit=(%.2f,%.2f,%.2f)",
        (unsigned)id, (unsigned)hitType, (unsigned)hitId, (unsigned)weapon, origin[0], origin[1], origin[2], hitPos[0],
        hitPos[1], hitPos[2]);
}

// ---- server packets -------------------------------------------------------

void SampClient::HandlePassengerSyncPacket(BitStream& bs)
{
    uint16_t id = 0;
    if (!bs.Read(id) || id >= SAMP_MAX_PLAYERS || id == (uint16_t)playerId_)
        return;
    if (!remotePlayers_[id].active)
        return;
    uint16_t vehicle = 0, flags = 0, leftRight = 0, upDown = 0, keys = 0;
    uint8_t healthByte = 0, armourByte = 0;
    float pos[3];
    if (!bs.Read(vehicle) || !bs.Read(flags) || !bs.Read(healthByte) || !bs.Read(armourByte) ||
        !bs.Read(leftRight) || !bs.Read(upDown) || !bs.Read(keys) || !bs.Read(pos[0]) || !bs.Read(pos[1]) ||
        !bs.Read(pos[2]))
        return;
    if (vehicle >= SAMP_MAX_VEHICLES)
        return;
    SampRemotePlayer& p = remotePlayers_[id];
    int seat = (int)(flags & 0x3F);
    int weapon = (int)((flags >> 8) & 0x3F);
    p.vehicleId = (int)vehicle;
    p.seat = seat > 0 ? seat : 1;
    if (weapon > 0 && weapon <= 46)
        p.weapon = weapon;
    p.health = healthByte > 100 ? 100.0f : (float)healthByte;
    p.armour = armourByte > 100 ? 100.0f : (float)armourByte;
    p.leftRight = leftRight;
    p.upDown = upDown;
    p.keys = keys;
    p.pos[0] = pos[0];
    p.pos[1] = pos[1];
    p.pos[2] = pos[2];
    p.serial++;
    remotePlayerEpoch_++;
    static unsigned int lastLogTick = 0;
    unsigned int now = GetTickMs();
    if (now - lastLogTick >= 1000)
    {
        lastLogTick = now;
        Log("pkt211 ok: player=%u veh=%u seat=%d flags=0x%04X health=%.0f armour=%.0f keys=%u pos=(%.2f,%.2f,%.2f)",
            (unsigned)id, (unsigned)vehicle, p.seat, (unsigned)flags, p.health, p.armour, (unsigned)keys, pos[0], pos[1],
            pos[2]);
    }
}

void SampClient::HandleVehicleSyncPacket(BitStream& bs)
{
    const int packetBits = (int)bs.GetNumberOfBitsUsed();
    auto fail = [this, packetBits](const char* why) {
        vehicleSyncBad_++;
        snprintf(vehicleSyncError_, sizeof(vehicleSyncError_), "%s (packet %d bits)", why, packetBits);
        if (vehicleSyncBad_ <= 5 || (vehicleSyncBad_ % 100) == 0)
            Log("packet 200 parse FAILED: %s (bad=%u ok=%u)", why, vehicleSyncBad_, vehicleSyncOk_);
    };
    uint16_t player = 0;
    if (!bs.Read(player))
    {
        fail("short player id");
        return;
    }
    if (player >= SAMP_MAX_PLAYERS || player == (uint16_t)playerId_)
        return;
    uint16_t vehicle = 0, leftRight = 0, upDown = 0, keys = 0;
    if (!bs.Read(vehicle) || !bs.Read(leftRight) || !bs.Read(upDown) || !bs.Read(keys))
    {
        fail("short vehicle/keys");
        return;
    }
    if (vehicle >= SAMP_MAX_VEHICLES)
    {
        fail("vehicle id out of range");
        return;
    }
    float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;
    if (!bs.ReadNormQuat(qw, qx, qy, qz))
    {
        fail("short quaternion");
        return;
    }
    float pos[3], vel[3] = {0, 0, 0};
    if (!ReadVec3(bs, pos))
    {
        fail("short position");
        return;
    }
    if (!(pos[0] > -20000.0f && pos[0] < 20000.0f && pos[1] > -20000.0f && pos[1] < 20000.0f && pos[2] > -1000.0f &&
          pos[2] < 200000.0f))
    {
        fail("position out of range");
        return;
    }
    float magnitude = 0.0f;
    if (bs.Read(magnitude) && magnitude > 0.00001f)
    {
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        if (bs.ReadCompressed(cx) && bs.ReadCompressed(cy) && bs.ReadCompressed(cz))
        {
            vel[0] = cx * magnitude;
            vel[1] = cy * magnitude;
            vel[2] = cz * magnitude;
        }
    }
    uint16_t health = 1000;
    uint8_t ha = 0, addKey = 0;
    if (!bs.Read(health) || !bs.Read(ha) || !bs.Read(addKey))
    {
        fail("short health/weapon");
        return;
    }
    bool siren = false, landing = false, hasHydra = false, hasTrailer = false;
    if (!bs.Read(siren) || !bs.Read(landing))
    {
        fail("short siren/landing");
        return;
    }
    if (bs.Read(hasHydra) && hasHydra)
    {
        uint32_t hydra = 0;
        bs.Read(hydra);
    }
    if (bs.Read(hasTrailer) && hasTrailer)
    {
        uint16_t trailer = 0;
        bs.Read(trailer);
    }

    const float angle = HeadingFromQuat(qw, qx, qy, qz);
    SampRemoteVehicle& v = remoteVehicles_[vehicle];
    if (!v.active)
    {
        v.active = true;
        v.id = (int)vehicle;
        v.model = 0;
    }
    float dtMoveX = pos[0] - v.pos[0];
    float dtMoveY = pos[1] - v.pos[1];
    float dtMoveZ = pos[2] - v.pos[2];
    const unsigned int now = Now();
    v.pos[0] = pos[0];
    v.pos[1] = pos[1];
    v.pos[2] = pos[2];
    v.vel[0] = vel[0];
    v.vel[1] = vel[1];
    v.vel[2] = vel[2];
    v.quat[0] = qw;
    v.quat[1] = qx;
    v.quat[2] = qy;
    v.quat[3] = qz;
    v.keys = keys;
    v.leftRight = leftRight;
    v.upDown = upDown;
    v.angle = angle;
    v.health = (float)health;
    if (siren)
        v.siren = 1;
    v.serial++;
    v.syncSerial++;
    v.syncCount++;
    v.lastSyncTick = now;
    vehicleSyncOk_++;
    remoteVehicleEpoch_++;
    if (v.lastDebugLogTick == 0 || now - v.lastDebugLogTick >= 1000 || v.syncCount <= 3)
    {
        v.lastDebugLogTick = now;
        Log("pkt200 ok: player=%u veh=%u sync=%u pos=(%.3f,%.3f,%.3f) vel=(%.3f,%.3f,%.3f) "
            "q=(%.3f,%.3f,%.3f,%.3f) angle=%.1f keys=%u lr=%u ud=%u health=%.0f healthArmour=%u weapon=%u "
            "siren=%d landing=%d delta=(%.3f,%.3f,%.3f) ok=%u bad=%u",
            (unsigned)player, (unsigned)vehicle, v.syncCount, pos[0], pos[1], pos[2], vel[0], vel[1], vel[2], qw, qx, qy,
            qz, angle, (unsigned)keys, (unsigned)leftRight, (unsigned)upDown, (float)health, (unsigned)ha,
            (unsigned)addKey, siren ? 1 : 0, landing ? 1 : 0, dtMoveX, dtMoveY, dtMoveZ, vehicleSyncOk_, vehicleSyncBad_);
    }

    SampRemotePlayer& p = remotePlayers_[player];
    if (!p.active)
    {
        p.active = true;
        p.id = (int)player;
        p.skin = 0;
        p.colour = 0xFFFFFFFFu;
    }
    p.vehicleId = (int)vehicle;
    p.seat = 0;
    p.pos[0] = pos[0];
    p.pos[1] = pos[1];
    p.pos[2] = pos[2];
    p.vel[0] = vel[0];
    p.vel[1] = vel[1];
    p.vel[2] = vel[2];
    p.angle = angle;
    p.health = (float)((ha >> 4) & 0x0F) * 7.0f;
    p.armour = (float)(ha & 0x0F) * 7.0f;
    if (p.health > 100.0f)
        p.health = 100.0f;
    if (p.armour > 100.0f)
        p.armour = 100.0f;
    p.serial++;
    remotePlayerEpoch_++;
}
