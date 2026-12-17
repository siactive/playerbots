#include "playerbot/playerbot.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/triggers/PvpTriggers.h"
#include "playerbot/ServerFacade.h"
#include "BattleGround/BattleGround.h"
#include "BattleGround/BattleGroundAV.h"
#include "BattleGroundTactics.h"
#include "Entities/Corpse.h"
#include "Entities/GossipDef.h"
#include "Entities/Item.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Spells/Spell.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

static std::tuple<uint32, uint32, std::string> AV_HordeAttackObjectives[] =
{
    // Attack
#ifndef MANGOSBOT_TWO
    { BG_AV_NODES_STONEHEART_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STONEHEART_BUNKER"},
    { BG_AV_NODES_STONEHEART_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODES_STONEHEART_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODES_ICEWING_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_ICEWING_BUNKER" },
    { BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODES_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_DUNBALDAR_SOUTH" },
    { BG_AV_NODES_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_DUNBALDAR_NORTH" },
    { BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_STORMPIKE_AID_STATION" },
    { BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STORMPIKE_AID_STATION" },
#else
    { BG_AV_NODE_STONEHEART_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STONEHEART_BUNKER" },
    { BG_AV_NODE_GY_STONEHEARTH, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODE_GY_STONEHEARTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODE_ICEWING_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_ICEWING_BUNKER" },
    { BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODE_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_DUNBALDAR_SOUTH" },
    { BG_AV_NODE_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_DUNBALDAR_NORTH" },
    { BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_STORMPIKE_AID_STATION" },
    { BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_STORMPIKE_AID_STATION" },
#endif
};

static std::tuple<uint32, uint32, std::string> AV_HordeDefendObjectives[] =
{
    // Defend (ordered from home base outward)
#ifndef MANGOSBOT_TWO
    { BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_FROSTWOLF_RELIEF_HUT" },
    { BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_FROSTWOLF_RELIEF_HUT" },
    { BG_AV_NODES_FROSTWOLF_ETOWER, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_EAST_FROSTWOLF_TOWER" },
    { BG_AV_NODES_FROSTWOLF_WTOWER, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_WEST_FROSTWOLF_TOWER" },
    { BG_AV_NODES_FROSTWOLF_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODES_FROSTWOLF_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODES_TOWER_POINT, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_TOWERPOINT" },
    { BG_AV_NODES_ICEBLOOD_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODES_ICEBLOOD_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODES_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_ICEBLOOD_TOWER" },
#else
    { BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_FROSTWOLF_RELIEF_HUT" },
    { BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_FROSTWOLF_RELIEF_HUT" },
    { BG_AV_NODE_FROSTWOLF_EAST, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_EAST_FROSTWOLF_TOWER" },
    { BG_AV_NODE_FROSTWOLF_WEST, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_WEST_FROSTWOLF_TOWER" },
    { BG_AV_NODE_GY_FROSTWOLF, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODE_GY_FROSTWOLF, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODE_TOWER_POINT, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_TOWERPOINT" },
    { BG_AV_NODE_GY_ICEBLOOD, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODE_GY_ICEBLOOD, BG_AV_NODE_STATUS_ALLY_OCCUPIED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODE_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_ALLY_CONTESTED, "AV_ICEBLOOD_TOWER" },
#endif
};

static std::tuple<uint32, uint32, std::string> AV_AllianceAttackObjectives[] =
{
    // Attack
#ifndef MANGOSBOT_TWO
    { BG_AV_NODES_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_ICEBLOOD_TOWER" },
    { BG_AV_NODES_ICEBLOOD_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODES_ICEBLOOD_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODES_TOWER_POINT, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_TOWERPOINT" },
    { BG_AV_NODES_FROSTWOLF_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODES_FROSTWOLF_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODES_FROSTWOLF_ETOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_EAST_FROSTWOLF_TOWER" },
    { BG_AV_NODES_FROSTWOLF_WTOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_WEST_FROSTWOLF_TOWER" },
    { BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_FROSTWOLF_RELIEF_HUT" },
    { BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_FROSTWOLF_RELIEF_HUT" },
#else
    { BG_AV_NODE_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_ICEBLOOD_TOWER" },
    { BG_AV_NODE_GY_ICEBLOOD, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODE_GY_ICEBLOOD, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_ICEBLOOD_GRAVEYARD" },
    { BG_AV_NODE_TOWER_POINT, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_TOWERPOINT" },
    { BG_AV_NODE_GY_FROSTWOLF, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODE_GY_FROSTWOLF, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_FROSTWOLF_GRAVEYARD" },
    { BG_AV_NODE_FROSTWOLF_EAST, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_EAST_FROSTWOLF_TOWER" },
    { BG_AV_NODE_FROSTWOLF_WEST, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_WEST_FROSTWOLF_TOWER" },
    { BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_FROSTWOLF_RELIEF_HUT" },
    { BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_FROSTWOLF_RELIEF_HUT" },
#endif
};

static std::tuple<uint32, uint32, std::string> AV_AllianceDefendObjectives[] =
{
    // Defend (ordered from home base outward)
#ifndef MANGOSBOT_TWO
    { BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STORMPIKE_AID_STATION" },
    { BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_STORMPIKE_AID_STATION" },
    { BG_AV_NODES_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_DUNBALDAR_SOUTH" },
    { BG_AV_NODES_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_DUNBALDAR_NORTH" },
    { BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODES_ICEWING_BUNKER, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_ICEWING_BUNKER" },
    { BG_AV_NODES_STONEHEART_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODES_STONEHEART_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODES_STONEHEART_BUNKER, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STONEHEART_BUNKER" },
#else
    { BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STORMPIKE_AID_STATION" },
    { BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_STORMPIKE_AID_STATION" },
    { BG_AV_NODE_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_DUNBALDAR_SOUTH" },
    { BG_AV_NODE_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_DUNBALDAR_NORTH" },
    { BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_STORMPIKE_GRAVEYARD" },
    { BG_AV_NODE_ICEWING_BUNKER, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_ICEWING_BUNKER" },
    { BG_AV_NODE_GY_STONEHEARTH, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODE_GY_STONEHEARTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED, "AV_STONEHEART_GRAVEYARD" },
    { BG_AV_NODE_STONEHEART_BUNKER, BG_AV_NODE_STATUS_HORDE_CONTESTED, "AV_STONEHEART_BUNKER" },
#endif
};

static float const AV_NEARBY_DEFEND_DISTANCE = 150.0f;
static float const AV_BASE_EMERGENCY_DEFEND_DISTANCE = 350.0f;
static float const AV_FORWARD_DEFEND_DISTANCE = 175.0f;
static float const AV_DEFEND_BANNER_RANGE = 20.0f;
static uint32 const AV_MAX_RESPONDING_DEFENDERS = 3;

namespace
{
    constexpr uint32 AV_SPELL_REMOVE_INSIGNIA = 22027;
    constexpr uint32 AV_SPELL_RITUAL_CHANNEL  = 11206;
    constexpr uint32 AV_SPELL_CALL_IVUS       = 21648;
    constexpr uint32 AV_SPELL_CALL_LOKHOLAR   = 21249;
    constexpr uint32 AV_GO_CIRCLE_OF_CALLING  = 178670;
    constexpr uint32 AV_GO_ALTAR_OF_SUMMONING = 178465;

    // AV war-chest items
    constexpr uint32 AV_ITEM_ARMOR_SCRAPS       = 17422;
    constexpr uint32 AV_ITEM_STORM_CRYSTAL      = 17423;
    constexpr uint32 AV_ITEM_STORMPIKE_BLOOD    = 17306;
    constexpr uint32 AV_ITEM_FLESH_SOLDIER      = 17326;
    constexpr uint32 AV_ITEM_FLESH_LIEUTENANT   = 17327;
    constexpr uint32 AV_ITEM_FLESH_COMMANDER    = 17328;
    constexpr uint32 AV_ITEM_MEDAL_SOLDIER      = 17502;
    constexpr uint32 AV_ITEM_MEDAL_LIEUTENANT   = 17503;
    constexpr uint32 AV_ITEM_MEDAL_COMMANDER    = 17504;
    constexpr uint32 AV_ITEM_IRONDEEP_SUPPLIES  = 17522;
    constexpr uint32 AV_ITEM_COLDTOOTH_SUPPLIES = 17542;
    constexpr uint32 AV_ITEM_RAM_HIDE           = 17642;
    constexpr uint32 AV_ITEM_FROSTWOLF_HIDE     = 17643;

    // AV turn-in NPC entries
    constexpr uint32 AV_NPC_MURGOT_DEEPFORGE    = 13257;
    constexpr uint32 AV_NPC_SMITH_REGZAR        = 13176;
    constexpr uint32 AV_NPC_RENFERAL            = 13442;
    constexpr uint32 AV_NPC_THURLOGA            = 13236;
    constexpr uint32 AV_NPC_STORMPIKE_QM        = 12096;
    constexpr uint32 AV_NPC_FROSTWOLF_QM        = 12097;
    constexpr uint32 AV_NPC_RAM_COMMANDER       = 13577;
    constexpr uint32 AV_NPC_WOLF_COMMANDER      = 13441;
    constexpr uint32 AV_NPC_WC_SLIDORE          = 13438;
    constexpr uint32 AV_NPC_WC_VIPORE           = 13439;
    constexpr uint32 AV_NPC_WC_ICHMAN           = 13437;
    constexpr uint32 AV_NPC_WC_GUSE             = 13179;
    constexpr uint32 AV_NPC_WC_JEZTOR           = 13180;
    constexpr uint32 AV_NPC_WC_MULVERICK        = 13181;

    // Verified ClassicDB base anchors & turn-in NPC coordinates (Map 30)
    Position const AV_BASE_ANCHOR_ALLIANCE  = { 647.6f, -61.2f, 41.7f, 0.0f };
    Position const AV_BASE_ANCHOR_HORDE     = { -1251.5f, -316.3f, 62.7f, 0.0f };

    Position const AV_POS_MURGOT            = { 647.6f, -61.2f, 41.7f, 0.0f };
    Position const AV_POS_REGZAR            = { -1251.5f, -316.3f, 62.7f, 0.0f };
    Position const AV_POS_RENFERAL          = { 729.2f, -78.8f, 51.6f, 0.0f };
    Position const AV_POS_THURLOGA          = { -1319.6f, -342.7f, 60.3f, 0.0f };
    Position const AV_POS_STORMPIKE_QM      = { 587.6f, -46.0f, 37.5f, 0.0f };
    Position const AV_POS_FROSTWOLF_QM      = { -1293.8f, -194.4f, 72.4f, 0.0f };
    Position const AV_POS_RAM_COMMANDER     = { 600.0f, -2.9f, 42.1f, 0.0f };
    Position const AV_POS_WOLF_COMMANDER    = { -1248.8f, -636.0f, 52.6f, 0.0f };

    // Verified Map 30 Field of Strife Elemental Summoning Circle fallback coordinates
    Position const AV_POS_RITUAL_ALLIANCE   = { -206.645f, -264.661f, 6.668f, 0.0f };
    Position const AV_POS_RITUAL_HORDE      = { -360.257f, -299.908f, 9.757f, 0.0f };

    // Verified interior mine patrol waypoints (from vPath_AV_*_Mine_Entrance_to_*_Mine_Boss)
    Position const AV_IRONDEEP_PATROL_WPS[4] =
    {
        { 789.429f, -308.122f, 54.883f, 0.0f },
        { 831.603f, -351.672f, 47.041f, 0.0f },
        { 842.166f, -413.971f, 47.832f, 0.0f },
        { 870.832f, -436.016f, 51.130f, 0.0f }
    };

    Position const AV_COLDTOOTH_PATROL_WPS[4] =
    {
        { -948.614f, -182.609f, 65.192f, 0.0f },
        { -899.206f, -154.360f, 61.618f, 0.0f },
        { -871.995f, -131.877f, 62.660f, 0.0f },
        { -853.671f, -91.427f, 68.569f, 0.0f }
    };

    constexpr float AV_INSIGNIA_SCAN_RANGE      = 18.0f;
    constexpr float AV_MINE_CRATE_SCAN_RANGE    = 35.0f;
    constexpr float AV_TURNIN_BASE_RADIUS       = 260.0f;
    constexpr float AV_RECALL_MIN_BASE_DIST     = 250.0f;
    constexpr uint32 AV_RECALL_MAX_SIMULTANEOUS = 8;
    constexpr time_t AV_INSIGNIA_COOLDOWN_SEC   = 3;
    constexpr time_t AV_INSIGNIA_IGNORE_SEC     = 30;
    constexpr time_t AV_TURNIN_COOLDOWN_SEC     = 5;
    constexpr time_t AV_TURNIN_RETRY_FAIL_SEC   = 15;
    constexpr time_t AV_MINE_LOOT_COOLDOWN_SEC  = 3;
    constexpr time_t AV_RECALL_COOLDOWN_SEC     = 20;

    // Phase 2 Elemental Escort / 10-Bot Ritual / Boss Vanguard & Counter tuning
    constexpr float  AV_ELEM_ESCORT_RALLY_RANGE    = 900.0f;
    constexpr float  AV_ELEM_RITUAL_RALLY_RANGE    = 1500.0f;
    constexpr float  AV_ELEM_RITUAL_ACTION_RANGE   = 65.0f;
    constexpr float  AV_ELEM_RITUAL_CLICK_RANGE    = 4.5f;
    constexpr float  AV_ELEM_RITUAL_SCREEN_DIST    = 10.0f;
    constexpr float  AV_ELEM_VANGUARD_RALLY_RANGE  = 1200.0f;
    constexpr float  AV_ELEM_COUNTER_STAGING_RANGE = 900.0f;
    constexpr float  AV_ELEM_COUNTER_MARCH_RANGE   = 1200.0f;
    constexpr float  AV_ELEM_DISRUPT_RANGE         = 120.0f;
    constexpr float  AV_ELEM_ENGAGE_RANGE          = 35.0f;
    constexpr uint32 AV_ELEM_ESCORT_COUNT          = 6;
    constexpr uint32 AV_ELEM_ESCORT_HEALERS        = 2;
    constexpr uint32 AV_ELEM_RITUAL_RALLY_COUNT    = 14;
    constexpr uint32 AV_ELEM_RITUAL_SCREEN_COUNT   = 4;
    constexpr uint32 AV_ELEM_VANGUARD_COUNT        = 12;
    constexpr uint32 AV_ELEM_VANGUARD_HEALERS      = 4;
    constexpr uint32 AV_ELEM_COUNTER_STAGING_COUNT = 10;
    constexpr uint32 AV_ELEM_COUNTER_MARCH_COUNT   = 12;
    constexpr uint32 AV_ELEM_COUNTER_HEALERS       = 2;
    constexpr uint32 AV_ELEM_DISRUPT_COUNT         = 8;

    bool IsValidAvCoord(float x, float y, float z)
    {
        return (x != 0.0f || y != 0.0f || z != 0.0f) && MaNGOS::IsValidMapCoord(x, y, z);
    }

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    bool GetAvElementalSummonerLocation(Player const* bot, BattleGroundAV const* avBg, PvpTeamIndex teamIdx, float& x, float& y, float& z)
    {
        x = y = z = 0.0f;
        if (!bot || !avBg)
            return false;

        avBg->GetElementalSummonerPos(teamIdx, x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        ObjectGuid const guid = avBg->GetElementalSummonerGuid(teamIdx);
        if (!guid.IsEmpty())
        {
            if (Creature const* npc = bot->GetMap()->GetCreature(guid))
            {
                if (npc->IsInWorld() && npc->IsAlive())
                {
                    x = npc->GetPositionX();
                    y = npc->GetPositionY();
                    z = npc->GetPositionZ();
                    return true;
                }
            }
        }

        if (avBg->GetElementalState(teamIdx) == ELEM_ESCORT_READY)
        {
            Position const& homePos = (teamIdx == TEAM_INDEX_ALLIANCE) ? AV_POS_RENFERAL : AV_POS_THURLOGA;
            x = homePos.x;
            y = homePos.y;
            z = homePos.z;
            return true;
        }

        return false;
    }

    bool GetAvElementalRitualLocation(Player const* bot, BattleGroundAV const* avBg, PvpTeamIndex teamIdx, float& x, float& y, float& z, GameObject*& outAltar)
    {
        x = y = z = 0.0f;
        outAltar = nullptr;
        if (!bot || !avBg)
            return false;

        ObjectGuid const altarGuid = avBg->GetElementalAltarGuid(teamIdx);
        if (!altarGuid.IsEmpty())
        {
            GameObject* go = bot->GetMap()->GetGameObject(altarGuid);
            if (go && go->IsInWorld() &&
                (go->GetEntry() == AV_GO_CIRCLE_OF_CALLING || go->GetEntry() == AV_GO_ALTAR_OF_SUMMONING))
            {
                outAltar = go;
            }
        }

        if (outAltar && outAltar->IsSpawned())
        {
            x = outAltar->GetPositionX();
            y = outAltar->GetPositionY();
            z = outAltar->GetPositionZ();
            return true;
        }

        avBg->GetElementalRitualPos(teamIdx, x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        Position const& fallback = (teamIdx == TEAM_INDEX_ALLIANCE) ? AV_POS_RITUAL_ALLIANCE : AV_POS_RITUAL_HORDE;
        x = fallback.x;
        y = fallback.y;
        z = fallback.z;
        return true;
    }

    bool GetAvElementalBossLocation(Player const* bot, BattleGroundAV const* avBg, PvpTeamIndex teamIdx, float& x, float& y, float& z)
    {
        x = y = z = 0.0f;
        if (!bot || !avBg)
            return false;

        avBg->GetElementalBossPos(teamIdx, x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        ObjectGuid const bossGuid = avBg->GetElementalBossGuid(teamIdx);
        if (!bossGuid.IsEmpty())
        {
            if (Creature const* boss = bot->GetMap()->GetCreature(bossGuid))
            {
                if (boss->IsInWorld() && boss->IsAlive())
                {
                    x = boss->GetPositionX();
                    y = boss->GetPositionY();
                    z = boss->GetPositionZ();
                    return true;
                }
            }
        }

        return false;
    }

    // Pure read-only check whether a player is actively channeling the AV summoning ritual (SenseThreads-safe)
    bool IsPlayerChannelingAvAltar(Player const* plr, float rx, float ry, float channelRange)
    {
        if (!plr || !plr->IsInWorld() || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
            return false;

        if (sServerFacade.GetDistance2d(const_cast<Player*>(plr), rx, ry) > channelRange)
            return false;

        if (plr->GetCurrentSpell(CURRENT_CHANNELED_SPELL) != nullptr)
            return true;

        if (Spell const* gen = plr->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (gen->m_spellInfo &&
                (gen->m_spellInfo->Id == AV_SPELL_RITUAL_CHANNEL ||
                 gen->m_spellInfo->Id == AV_SPELL_CALL_IVUS ||
                 gen->m_spellInfo->Id == AV_SPELL_CALL_LOKHOLAR))
            {
                return true;
            }
        }

        return false;
    }

    enum class AvRitualRole : uint8
    {
        NONE = 0,
        HOLD_CHANNEL,
        CLICKER,
        SCREENER
    };

    // Team-wide AV summoning ritual coordinator adapted from DungeonStrategy::IsAssignedToSummoningRitual.
    // 100% read-only and SenseThreads-safe (zero cross-bot AiObjectContext access).
    AvRitualRole EvaluateAvSummoningRitualRole(Player* bot, BattleGroundAV const* avBg, float& outRx, float& outRy, float& outRz, GameObject*& outAltar, uint32& outScreenSlot)
    {
        outRx = outRy = outRz = 0.0f;
        outAltar = nullptr;
        outScreenSlot = 0;

        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return AvRitualRole::NONE;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        if (avBg->GetElementalState(teamIdx) != ELEM_RITUAL_READY)
            return AvRitualRole::NONE;

        if (!GetAvElementalRitualLocation(bot, avBg, teamIdx, outRx, outRy, outRz, outAltar))
            return AvRitualRole::NONE;

        float const channelRange = outAltar ? (outAltar->GetInteractionDistance() + 5.0f) : 10.0f;

        // O(1) fast-path: if this bot is already channeling at the Altar, hold undisturbed!
        if (IsPlayerChannelingAvAltar(bot, outRx, outRy, channelRange))
            return AvRitualRole::HOLD_CHANNEL;

        if (sServerFacade.GetDistance2d(bot, outRx, outRy) > AV_ELEM_RITUAL_RALLY_RANGE)
            return AvRitualRole::NONE;

        uint32 required = 10u;
        if (outAltar && outAltar->GetGoType() == GAMEOBJECT_TYPE_SUMMONING_RITUAL)
            required = std::max<uint32>(1u, outAltar->GetGOInfo()->summoningRitual.reqParticipants);

        struct RitualCandidate
        {
            Player const* plr;
            float dist;
            bool isOoc;
            bool isHeal;
        };

        uint32 alreadyChanneling = 0;
        std::vector<RitualCandidate> rallyPool;
        rallyPool.reserve(40);
        Team const myTeam = bot->GetTeam();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            // Count ALL same-team players & bots currently channeling at the Altar
            if (IsPlayerChannelingAvAltar(plr, outRx, outRy, channelRange))
            {
                ++alreadyChanneling;
                continue;
            }

            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), outRx, outRy);
            if (d > AV_ELEM_RITUAL_RALLY_RANGE)
                continue;

            bool const isOoc = !sServerFacade.IsInCombat(const_cast<Player*>(plr));
            bool const isHeal = PlayerbotAI::IsHeal(const_cast<Player*>(plr));
            rallyPool.push_back({ plr, d, isOoc, isHeal });
        }

        std::sort(rallyPool.begin(), rallyPool.end(), [](RitualCandidate const& a, RitualCandidate const& b)
        {
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        uint32 const slotsNeeded = (alreadyChanneling < required) ? (required - alreadyChanneling) : 0u;
        size_t const primaryCap = (alreadyChanneling < AV_ELEM_RITUAL_RALLY_COUNT)
            ? static_cast<size_t>(AV_ELEM_RITUAL_RALLY_COUNT - alreadyChanneling)
            : static_cast<size_t>(AV_ELEM_RITUAL_SCREEN_COUNT);
        size_t const primaryCount = std::min(rallyPool.size(), primaryCap);

        // Build OOC clicker candidates from the primary 14-bot rally squad (expanding within 350y if combat shrinks OOC count)
        std::vector<RitualCandidate> oocClickers;
        oocClickers.reserve(primaryCount);
        for (size_t i = 0; i < primaryCount; ++i)
        {
            if (rallyPool[i].isOoc)
                oocClickers.push_back(rallyPool[i]);
        }
        if (oocClickers.size() < slotsNeeded)
        {
            for (size_t i = primaryCount; i < rallyPool.size() && oocClickers.size() < slotsNeeded; ++i)
            {
                if (rallyPool[i].isOoc)
                    oocClickers.push_back(rallyPool[i]);
            }
        }

        // Deterministic clicker selection: prioritize bots already close to the Altar (<= 100y) so nearby
        // clickers never wait on a lower-GUID teammate riding from afar, then non-healers, then GUID order.
        std::sort(oocClickers.begin(), oocClickers.end(), [](RitualCandidate const& a, RitualCandidate const& b)
        {
            bool const aNear = (a.dist <= 100.0f);
            bool const bNear = (b.dist <= 100.0f);
            if (aNear != bNear)
                return aNear;
            if (a.isHeal != b.isHeal)
                return !a.isHeal;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        std::vector<ObjectGuid> clickerGuids;
        clickerGuids.reserve(slotsNeeded);
        for (size_t i = 0; i < oocClickers.size() && i < slotsNeeded; ++i)
        {
            if (oocClickers[i].plr == bot)
                return AvRitualRole::CLICKER;
            clickerGuids.push_back(oocClickers[i].plr->GetObjectGuid());
        }

        // Remaining up to 4 bots from the primary rally squad screen the perimeter (preferring healers first)
        std::vector<RitualCandidate> screeners;
        screeners.reserve(primaryCount);
        for (size_t i = 0; i < primaryCount; ++i)
        {
            ObjectGuid const g = rallyPool[i].plr->GetObjectGuid();
            if (std::find(clickerGuids.begin(), clickerGuids.end(), g) != clickerGuids.end())
                continue;
            screeners.push_back(rallyPool[i]);
        }

        std::sort(screeners.begin(), screeners.end(), [](RitualCandidate const& a, RitualCandidate const& b)
        {
            if (a.isHeal != b.isHeal)
                return a.isHeal;
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        for (size_t i = 0; i < screeners.size() && i < AV_ELEM_RITUAL_SCREEN_COUNT; ++i)
        {
            if (screeners[i].plr == bot)
            {
                outScreenSlot = static_cast<uint32>(i);
                return AvRitualRole::SCREENER;
            }
        }

        return AvRitualRole::NONE;
    }

    // Pure read-only deterministic 6-bot escort selection for ELEM_ESCORTING (preferring roles 2-3 + up to 2 healers)
    bool IsBotAssignedToAvElementalEscort(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        if (avBg->GetElementalState(teamIdx) != ELEM_ESCORTING)
            return false;

        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        if (!GetAvElementalSummonerLocation(bot, avBg, teamIdx, sx, sy, sz))
            return false;

        if (sServerFacade.GetDistance2d(bot, sx, sy) > AV_ELEM_ESCORT_RALLY_RANGE)
            return false;

        struct EscortCand
        {
            Player const* plr;
            float dist;
            bool isHeal;
            bool isSpecialist;
        };

        std::vector<EscortCand> cands;
        cands.reserve(40);
        Team const myTeam = bot->GetTeam();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), sx, sy);
            if (d > AV_ELEM_ESCORT_RALLY_RANGE)
                continue;

            bool const isHeal = PlayerbotAI::IsHeal(const_cast<Player*>(plr));
            uint32 const bucket = plr->GetGUIDLow() % 10;
            bool const isSpecialist = (bucket == 2 || bucket == 3);
            cands.push_back({ plr, d, isHeal, isSpecialist });
        }

        std::sort(cands.begin(), cands.end(), [](EscortCand const& a, EscortCand const& b)
        {
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        std::vector<Player const*> selected;
        selected.reserve(AV_ELEM_ESCORT_COUNT);
        auto tryAdd = [&](Player const* p)
        {
            if (selected.size() < AV_ELEM_ESCORT_COUNT &&
                std::find(selected.begin(), selected.end(), p) == selected.end())
            {
                selected.push_back(p);
            }
        };

        // 1. Up to 2 closest healers
        uint32 healersPicked = 0;
        for (EscortCand const& c : cands)
        {
            if (c.isHeal && healersPicked < AV_ELEM_ESCORT_HEALERS)
            {
                tryAdd(c.plr);
                ++healersPicked;
            }
        }
        // 2. Prefer roles 2-3 specialists
        for (EscortCand const& c : cands)
        {
            if (selected.size() >= AV_ELEM_ESCORT_COUNT)
                break;
            if (c.isSpecialist)
                tryAdd(c.plr);
        }
        // 3. Fill remaining slots up to 6 with closest alive teammates
        for (EscortCand const& c : cands)
        {
            if (selected.size() >= AV_ELEM_ESCORT_COUNT)
                break;
            tryAdd(c.plr);
        }

        if (std::find(selected.begin(), selected.end(), bot) != selected.end())
        {
            outLoc = WorldLocation(bot->GetMapId(), sx, sy, sz, 0.0f);
            return true;
        }

        return false;
    }

    // Pure read-only deterministic 12-bot vanguard (>= 3 healers) behind friendly Ivus / Lokholar
    bool IsBotAssignedToAvElementalVanguard(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        AVElementalState const state = avBg->GetElementalState(teamIdx);
        if (state != ELEM_SUMMONED_STAGING && state != ELEM_MARCHING)
            return false;

        float bx = 0.0f, by = 0.0f, bz = 0.0f;
        if (!GetAvElementalBossLocation(bot, avBg, teamIdx, bx, by, bz))
            return false;

        if (sServerFacade.GetDistance2d(bot, bx, by) > AV_ELEM_VANGUARD_RALLY_RANGE)
            return false;

        struct VanguardCand
        {
            Player const* plr;
            float dist;
            bool isHeal;
            bool isFortressGuard;
        };

        std::vector<VanguardCand> cands;
        cands.reserve(40);
        Team const myTeam = bot->GetTeam();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), bx, by);
            if (d > AV_ELEM_VANGUARD_RALLY_RANGE)
                continue;

            bool const isHeal = PlayerbotAI::IsHeal(const_cast<Player*>(plr));
            bool const isFortressGuard = ((plr->GetGUIDLow() % 10) == 0);
            cands.push_back({ plr, d, isHeal, isFortressGuard });
        }

        std::sort(cands.begin(), cands.end(), [](VanguardCand const& a, VanguardCand const& b)
        {
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        std::vector<Player const*> selected;
        selected.reserve(AV_ELEM_VANGUARD_COUNT);
        auto tryAdd = [&](Player const* p)
        {
            if (selected.size() < AV_ELEM_VANGUARD_COUNT &&
                std::find(selected.begin(), selected.end(), p) == selected.end())
            {
                selected.push_back(p);
            }
        };

        // 1. Pick up to 4 closest healers (guarantees >= 3 healers whenever available)
        uint32 healersPicked = 0;
        for (VanguardCand const& c : cands)
        {
            if (c.isHeal && healersPicked < AV_ELEM_VANGUARD_HEALERS)
            {
                tryAdd(c.plr);
                ++healersPicked;
            }
        }
        // 2. Fill with closest non-fortress-guard frontliners/specialists
        for (VanguardCand const& c : cands)
        {
            if (selected.size() >= AV_ELEM_VANGUARD_COUNT)
                break;
            if (!c.isFortressGuard)
                tryAdd(c.plr);
        }
        // 3. Fallback to remaining closest if needed
        for (VanguardCand const& c : cands)
        {
            if (selected.size() >= AV_ELEM_VANGUARD_COUNT)
                break;
            tryAdd(c.plr);
        }

        if (std::find(selected.begin(), selected.end(), bot) != selected.end())
        {
            outLoc = WorldLocation(bot->GetMapId(), bx, by, bz, 0.0f);
            return true;
        }

        return false;
    }

    // Pure read-only deterministic 10-12 bot counter-squad to focus-fire & slow/CC enemy Ivus / Lokholar
    bool IsBotAssignedToCounterEnemyElemental(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        PvpTeamIndex const enemyTeamIdx = (bot->GetTeam() == ALLIANCE) ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
        AVElementalState const enemyState = avBg->GetElementalState(enemyTeamIdx);
        if (enemyState != ELEM_SUMMONED_STAGING && enemyState != ELEM_MARCHING)
            return false;

        if (avBg->GetElementalBossGuid(enemyTeamIdx).IsEmpty())
            return false;

        float ebx = 0.0f, eby = 0.0f, ebz = 0.0f;
        if (!GetAvElementalBossLocation(bot, avBg, enemyTeamIdx, ebx, eby, ebz))
            return false;

        float const maxRange = (enemyState == ELEM_MARCHING) ? AV_ELEM_COUNTER_MARCH_RANGE : AV_ELEM_COUNTER_STAGING_RANGE;
        if (sServerFacade.GetDistance2d(bot, ebx, eby) > maxRange)
            return false;

        uint32 const targetCount = (enemyState == ELEM_MARCHING) ? AV_ELEM_COUNTER_MARCH_COUNT : AV_ELEM_COUNTER_STAGING_COUNT;

        struct CounterCand
        {
            Player const* plr;
            float dist;
            bool isHeal;
        };

        std::vector<CounterCand> cands;
        cands.reserve(40);
        Team const myTeam = bot->GetTeam();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), ebx, eby);
            if (d > maxRange)
                continue;

            bool const isHeal = PlayerbotAI::IsHeal(const_cast<Player*>(plr));
            cands.push_back({ plr, d, isHeal });
        }

        std::sort(cands.begin(), cands.end(), [](CounterCand const& a, CounterCand const& b)
        {
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        std::vector<Player const*> selected;
        selected.reserve(targetCount);
        auto tryAdd = [&](Player const* p)
        {
            if (selected.size() < targetCount &&
                std::find(selected.begin(), selected.end(), p) == selected.end())
            {
                selected.push_back(p);
            }
        };

        uint32 healersPicked = 0;
        for (CounterCand const& c : cands)
        {
            if (c.isHeal && healersPicked < AV_ELEM_COUNTER_HEALERS)
            {
                tryAdd(c.plr);
                ++healersPicked;
            }
        }
        for (CounterCand const& c : cands)
        {
            if (selected.size() >= targetCount)
                break;
            if (!c.isHeal)
                tryAdd(c.plr);
        }
        for (CounterCand const& c : cands)
        {
            if (selected.size() >= targetCount)
                break;
            tryAdd(c.plr);
        }

        if (std::find(selected.begin(), selected.end(), bot) != selected.end())
        {
            outLoc = WorldLocation(bot->GetMapId(), ebx, eby, ebz, 0.0f);
            return true;
        }

        return false;
    }

    // Pure read-only check biasing nearby attackers (<= 120y) to disrupt enemy escort or summoning ritual
    bool IsBotAssignedToDisruptEnemyElemental(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        PvpTeamIndex const enemyTeamIdx = (bot->GetTeam() == ALLIANCE) ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
        AVElementalState const enemyState = avBg->GetElementalState(enemyTeamIdx);
        if (enemyState != ELEM_ESCORTING && enemyState != ELEM_RITUAL_READY)
            return false;

        float ex = 0.0f, ey = 0.0f, ez = 0.0f;
        GameObject* dummyAltar = nullptr;
        bool const hasPos = (enemyState == ELEM_ESCORTING)
            ? GetAvElementalSummonerLocation(bot, avBg, enemyTeamIdx, ex, ey, ez)
            : GetAvElementalRitualLocation(bot, avBg, enemyTeamIdx, ex, ey, ez, dummyAltar);

        if (!hasPos || sServerFacade.GetDistance2d(bot, ex, ey) > AV_ELEM_DISRUPT_RANGE)
            return false;

        std::vector<std::pair<float, Player const*>> disruptors;
        disruptors.reserve(20);
        Team const myTeam = bot->GetTeam();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), ex, ey);
            if (d <= AV_ELEM_DISRUPT_RANGE)
                disruptors.emplace_back(d, plr);
        }

        std::sort(disruptors.begin(), disruptors.end(), [](auto const& a, auto const& b)
        {
            if (a.first != b.first)
                return a.first < b.first;
            return a.second->GetObjectGuid() < b.second->GetObjectGuid();
        });

        for (size_t i = 0; i < disruptors.size() && i < AV_ELEM_DISRUPT_COUNT; ++i)
        {
            if (disruptors[i].second == bot)
            {
                outLoc = WorldLocation(bot->GetMapId(), ex, ey, ez, 0.0f);
                return true;
            }
        }

        return false;
    }

    // Pure read-only lookup for an attackable hostile enemy Elemental Boss or Summoner within engage range
    Creature* FindAvElementalHostileTarget(PlayerbotAI* ai, Player* bot, BattleGroundAV const* avBg)
    {
        if (!ai || !bot || !avBg || !sServerFacade.IsAlive(bot))
            return nullptr;

        if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL) && !ai->HasStrategy("offdps", BotState::BOT_STATE_COMBAT))
            return nullptr;

        PvpTeamIndex const enemyTeamIdx = (bot->GetTeam() == ALLIANCE) ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
        AVElementalState const enemyState = avBg->GetElementalState(enemyTeamIdx);

        auto validateHostile = [&](ObjectGuid const& guid) -> Creature*
        {
            if (guid.IsEmpty())
                return nullptr;

            Creature* c = bot->GetMap()->GetCreature(guid);
            if (!c || !c->IsInWorld() || !sServerFacade.IsAlive(c))
                return nullptr;

            if (sServerFacade.IsFriendlyTo(bot, c) ||
                c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_ATTACKABLE_1) ||
                c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNTARGETABLE) ||
                c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) ||
                !bot->CanAttack(c))
                return nullptr;

            if (!bot->IsWithinCombatDistInMap(c, AV_ELEM_ENGAGE_RANGE))
                return nullptr;

            if (!sServerFacade.IsWithinLOSInMap(bot, c))
                return nullptr;

            return c;
        };

        if (enemyState == ELEM_SUMMONED_STAGING || enemyState == ELEM_MARCHING)
        {
            if (Creature* enemyBoss = validateHostile(avBg->GetElementalBossGuid(enemyTeamIdx)))
                return enemyBoss;
        }
        else if (enemyState == ELEM_ESCORTING || enemyState == ELEM_RITUAL_READY)
        {
            if (Creature* enemySummoner = validateHostile(avBg->GetElementalSummonerGuid(enemyTeamIdx)))
                return enemySummoner;
        }

        return nullptr;
    }

    // Serial Execute-thread only: click launch gossip option 0 on Renferal (13442) / Thurloga (13236)
    bool SendAvElementalLaunchGossip(Player* bot, Creature* npc)
    {
        if (!bot || !npc || !bot->GetSession())
            return false;

        if (bot->GetPlayerMenu())
            bot->GetPlayerMenu()->ClearMenus();

        WorldPacket helloPkt(CMSG_GOSSIP_HELLO, 8);
        helloPkt << npc->GetObjectGuid();
        helloPkt.rpos(0);
        bot->GetSession()->HandleGossipHelloOpcode(helloPkt);

        bool sent = false;
        if (bot->GetPlayerMenu() && bot->GetPlayerMenu()->GetGossipMenu().MenuItemCount() > 0)
        {
            WorldPacket selectPkt(CMSG_GOSSIP_SELECT_OPTION, 8 + 4);
            selectPkt << npc->GetObjectGuid() << uint32(0);
            selectPkt.rpos(0);
            bot->GetSession()->HandleGossipSelectOptionOpcode(selectPkt);
            sent = true;
        }

        if (bot->GetPlayerMenu())
            bot->GetPlayerMenu()->ClearMenus();

        return sent;
    }
#endif

    BattleGroundAV const* GetActiveAvBgConst(Player const* bot)
    {
        if (!bot || !bot->InBattleGround())
            return nullptr;

        BattleGround* bg = bot->GetBattleGround();
        if (!bg || bg->GetStatus() != STATUS_IN_PROGRESS)
            return nullptr;

        BattleGroundTypeId bgType = bg->GetTypeId();
#ifdef MANGOSBOT_TWO
        if (bgType == BATTLEGROUND_RB)
            bgType = bg->GetTypeId(true);
#endif
        if (bgType != BATTLEGROUND_AV)
            return nullptr;

        return static_cast<BattleGroundAV const*>(bg);
    }

    bool IsAvBaseNode(uint32 nodeId)
    {
#ifndef MANGOSBOT_TWO
        return nodeId == BG_AV_NODES_FIRSTAID_STATION ||
               nodeId == BG_AV_NODES_DUNBALDAR_SOUTH ||
               nodeId == BG_AV_NODES_DUNBALDAR_NORTH ||
               nodeId == BG_AV_NODES_FROSTWOLF_HUT ||
               nodeId == BG_AV_NODES_FROSTWOLF_ETOWER ||
               nodeId == BG_AV_NODES_FROSTWOLF_WTOWER;
#else
        return nodeId == BG_AV_NODE_GY_DUN_BALDAR ||
               nodeId == BG_AV_NODE_DUNBALDAR_SOUTH ||
               nodeId == BG_AV_NODE_DUNBALDAR_NORTH ||
               nodeId == BG_AV_NODE_GY_FROSTWOLF_KEEP ||
               nodeId == BG_AV_NODE_FROSTWOLF_EAST ||
               nodeId == BG_AV_NODE_FROSTWOLF_WEST;
#endif
    }

    bool IsAvSnowfallNode(uint32 nodeId)
    {
#ifndef MANGOSBOT_TWO
        return nodeId == BG_AV_NODES_SNOWFALL_GRAVE;
#else
        return nodeId == BG_AV_NODE_GY_SNOWFALL;
#endif
    }

    uint32 GetAvMaxDefendersForNode(uint32 nodeId)
    {
        if (IsAvBaseNode(nodeId))
            return 6;
        if (IsAvSnowfallNode(nodeId))
            return 3;
        return 4;
    }

    float GetAvDefendRadiusForNode(uint32 nodeId)
    {
        if (IsAvBaseNode(nodeId))
            return AV_BASE_EMERGENCY_DEFEND_DISTANCE;
        if (IsAvSnowfallNode(nodeId))
            return AV_NEARBY_DEFEND_DISTANCE;
        return AV_FORWARD_DEFEND_DISTANCE;
    }

    uint8 GetAvDefendUrgencyForNode(uint32 nodeId)
    {
        if (IsAvBaseNode(nodeId))
            return 0;
        if (IsAvSnowfallNode(nodeId))
            return 2;
        return 1;
    }

    // Read-only count of alive friendly players within range of a 2D point (SenseThreads-safe)
    uint32 CountFriendlyPlayersNear(BattleGround const* bg, Team team, float x, float y, float range, bool includeInCombat = true)
    {
        if (!bg || !bg->GetBgMap())
            return 0;

        uint32 count = 0;
        for (auto const& ref : bg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            if (plr->GetTeam() != team)
                continue;

            if (!includeInCombat && sServerFacade.IsInCombat(const_cast<Player*>(plr)))
                continue;

            if (sServerFacade.GetDistance2d(const_cast<Player*>(plr), x, y) < range)
                ++count;
        }
        return count;
    }

    // Read-only check if bot is actively defending a contested friendly node right nearby (100% const, SenseThreads-safe)
    bool IsBotNearContestedFriendlyNode(Player* bot, BattleGroundAV const* avBg, float radius)
    {
        if (!bot || !avBg)
            return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        PvpTeamIndex const enemyTeamIdx = (bot->GetTeam() == ALLIANCE) ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
        auto const& table = (bot->GetTeam() == ALLIANCE) ? AV_AllianceDefendObjectives : AV_HordeDefendObjectives;
        for (auto const& [nodeId, nodeStatus, locationName] : table)
        {
            (void)nodeStatus;
            AVNodeIds const avNode = static_cast<AVNodeIds>(nodeId);
            if (avBg->GetNodeOwner(avNode) != enemyTeamIdx || avBg->GetNodeState(avNode) != POINT_ASSAULTED)
                continue;

            WorldLocation loc;
            if (!sRandomPlayerbotMgr.GetNamedLocation(locationName, loc))
                continue;

            if (sServerFacade.GetDistance2d(bot, loc.coord_x, loc.coord_y) <= radius)
                return true;
        }
#else
        (void)radius;
#endif
        return false;
    }

    struct AvInsigniaTarget
    {
        Player* deadPlayer = nullptr;
        Corpse* corpse = nullptr;
        ObjectGuid guid;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        bool IsValid() const { return deadPlayer != nullptr || corpse != nullptr; }
    };

    // Pure read-only scan over BG map players & their corpses (100% SenseThreads-safe)
    AvInsigniaTarget FindAvInsigniaTarget(PlayerbotAI* ai, AiObjectContext* context, Player* bot, BattleGroundAV const* avBg)
    {
        AvInsigniaTarget best;
        if (!ai || !context || !bot || !avBg || !avBg->GetBgMap())
            return best;

        time_t const now = time(nullptr);
        if (AI_VALUE2_EXISTS(time_t, "manual time", "av loot insignia", 0) > now)
            return best;

        float bestDistSq = AV_INSIGNIA_SCAN_RANGE * AV_INSIGNIA_SCAN_RANGE;
        Team const myTeam = bot->GetTeam();
        uint32 const mapId = bot->GetMapId();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player* plr = ref.getSource();
            if (!plr || plr == bot || !plr->IsInWorld() || plr->GetMapId() != mapId)
                continue;

            if (plr->GetTeam() == myTeam)
                continue;

            // Case 1: Dead enemy player who has not released spirit yet
            if (!plr->IsAlive() && plr->GetDeathState() == CORPSE && plr->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SKINNABLE))
            {
                float const distSq = bot->GetDistance(plr, true, DIST_CALC_NONE);
                if (distSq <= bestDistSq)
                {
                    ObjectGuid const guid = plr->GetObjectGuid();
                    std::string const ignoreKey = "av ignore insignia " + std::to_string(guid.GetRawValue());
                    if (AI_VALUE2_EXISTS(time_t, "manual time", ignoreKey, 0) <= now)
                    {
                        bestDistSq = distSq;
                        best.deadPlayer = plr;
                        best.corpse = nullptr;
                        best.guid = guid;
                        best.x = plr->GetPositionX();
                        best.y = plr->GetPositionY();
                        best.z = plr->GetPositionZ();
                    }
                }
                continue;
            }

            // Case 2: Released enemy player's lootable PvP corpse
            if (Corpse* corpse = plr->GetCorpse())
            {
                if (!corpse->IsInWorld() || corpse->GetMapId() != mapId)
                    continue;

                if (corpse->GetType() == CORPSE_BONES || corpse->lootForBody)
                    continue;

                if (!corpse->HasFlag(CORPSE_FIELD_FLAGS, CORPSE_FLAG_LOOTABLE))
                    continue;

                float const distSq = bot->GetDistance(corpse, true, DIST_CALC_NONE);
                if (distSq <= bestDistSq)
                {
                    ObjectGuid const guid = corpse->GetObjectGuid();
                    std::string const ignoreKey = "av ignore insignia " + std::to_string(guid.GetRawValue());
                    if (AI_VALUE2_EXISTS(time_t, "manual time", ignoreKey, 0) <= now)
                    {
                        bestDistSq = distSq;
                        best.deadPlayer = nullptr;
                        best.corpse = corpse;
                        best.guid = guid;
                        best.x = corpse->GetPositionX();
                        best.y = corpse->GetPositionY();
                        best.z = corpse->GetPositionZ();
                    }
                }
            }
        }

        return best;
    }

    struct AvTurnInCandidate
    {
        uint32 npcEntry = 0;
        ObjectGuid npcGuid; // populated for dynamic Wing Commanders / Summoners
        uint32 questId = 0;
        uint32 itemId = 0;
        uint32 itemCountReq = 0;
        Position npcPos = { 0.0f, 0.0f, 0.0f, 0.0f };
        bool requiresAccept = false; // Method = 2 quests (7223/7224, 5892/6982/5893/6985)
        bool isGossipLaunch = false; // Phase 2 ELEM_ESCORT_READY launch gossip on Renferal / Thurloga

        bool IsValid() const { return npcEntry != 0 && (isGossipLaunch || (questId != 0 && itemId != 0)); }
    };

    bool CanBotCompleteMethod2Quest(Player const* bot, uint32 questId)
    {
        Quest const* qTemplate = sObjectMgr.GetQuestTemplate(questId);
        if (!qTemplate)
            return false;

        QuestStatus const status = bot->GetQuestStatus(questId);
        if (status == QUEST_STATUS_COMPLETE)
            return bot->CanRewardQuest(qTemplate, false);

        if (status == QUEST_STATUS_INCOMPLETE)
            return bot->CanCompleteQuest(questId);

        if (status == QUEST_STATUS_NONE)
            return bot->CanTakeQuest(qTemplate, false) && bot->CanAddQuest(qTemplate, false);

        return false;
    }

    bool CanBotCompleteAutoQuest(Player const* bot, uint32 questId)
    {
        Quest const* qTemplate = sObjectMgr.GetQuestTemplate(questId);
        if (!qTemplate)
            return false;

        return bot->CanRewardQuest(qTemplate, false);
    }

    // Pure read-only check of actionable AV turn-ins (SenseThreads-safe)
    AvTurnInCandidate FindAvTurnInCandidate(Player* bot, BattleGroundAV const* avBg, bool requireBaseProximity)
    {
        AvTurnInCandidate candidate;
        if (!bot || !avBg)
            return candidate;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        Position const& baseAnchor = isAlliance ? AV_BASE_ANCHOR_ALLIANCE : AV_BASE_ANCHOR_HORDE;
        float const distToBase = sServerFacade.GetDistance2d(bot, baseAnchor.x, baseAnchor.y);

        auto isNearEnough = [&](Position const& npcPos) -> bool
        {
            if (!requireBaseProximity)
                return true;
            return distToBase <= AV_TURNIN_BASE_RADIUS ||
                   sServerFacade.GetDistance2d(bot, npcPos.x, npcPos.y) <= AV_TURNIN_BASE_RADIUS;
        };

        // 0. Elemental Escort Ready (ELEM_ESCORT_READY) -> click launch gossip option 0 on Renferal (13442) / Thurloga (13236)
        if (avBg->GetElementalState(teamIdx) == ELEM_ESCORT_READY)
        {
            float sx = 0.0f, sy = 0.0f, sz = 0.0f;
            Position npcPos = isAlliance ? AV_POS_RENFERAL : AV_POS_THURLOGA;
            if (GetAvElementalSummonerLocation(bot, avBg, teamIdx, sx, sy, sz))
                npcPos = { sx, sy, sz, 0.0f };

            if (isNearEnough(npcPos))
            {
                bool assignedLauncher = (sServerFacade.GetDistance2d(bot, npcPos.x, npcPos.y) <= 15.0f);
                if (!assignedLauncher && avBg->GetBgMap())
                {
                    std::vector<std::pair<float, Player const*>> launchers;
                    for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                    {
                        Player const* plr = ref.getSource();
                        if (!plr || !plr->IsInWorld() || plr->GetTeam() != bot->GetTeam() ||
                            !sServerFacade.IsAlive(const_cast<Player*>(plr)) || sServerFacade.IsInCombat(const_cast<Player*>(plr)))
                            continue;

                        PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                        if (!plrAi || plrAi->IsRealPlayer())
                            continue;

                        float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), npcPos.x, npcPos.y);
                        if (d <= AV_TURNIN_BASE_RADIUS)
                            launchers.emplace_back(d, plr);
                    }

                    std::sort(launchers.begin(), launchers.end(), [](auto const& a, auto const& b)
                    {
                        if (a.first != b.first)
                            return a.first < b.first;
                        return a.second->GetObjectGuid() < b.second->GetObjectGuid();
                    });

                    for (size_t i = 0; i < launchers.size() && i < 2; ++i)
                    {
                        if (launchers[i].second == bot)
                        {
                            assignedLauncher = true;
                            break;
                        }
                    }
                }

                if (assignedLauncher)
                {
                    candidate.npcEntry = isAlliance ? AV_NPC_RENFERAL : AV_NPC_THURLOGA;
                    candidate.npcGuid = avBg->GetElementalSummonerGuid(teamIdx);
                    candidate.npcPos = npcPos;
                    candidate.isGossipLaunch = true;
                    return candidate;
                }
            }
        }

        // 1. Armor Scraps (20x 17422) -> Murgot (13257) / Regzar (13176)
        {
            Position const& npcPos = isAlliance ? AV_POS_MURGOT : AV_POS_REGZAR;
            if (isNearEnough(npcPos) &&
                avBg->GetTeamQuestProgress(teamIdx, 0) < avBg->GetTeamQuestQuota(0) &&
                bot->GetItemCount(AV_ITEM_ARMOR_SCRAPS) >= 20)
            {
                uint32 const firstQuestId = isAlliance ? BG_AV_QUEST_ARMOR_SCRAPS_A : BG_AV_QUEST_ARMOR_SCRAPS_H;
                uint32 const repeatQuestId = isAlliance ? BG_AV_QUEST_ARMOR_SCRAPS_A_REPEAT : BG_AV_QUEST_ARMOR_SCRAPS_H_REPEAT;

                // First-time Armor Scraps (7223/7224) is Method=2; fall back to repeatable (6781/6741, Method=0) if already done or quest log full.
                if (!bot->GetQuestRewardStatus(firstQuestId) && CanBotCompleteMethod2Quest(bot, firstQuestId))
                {
                    candidate.npcEntry = isAlliance ? AV_NPC_MURGOT_DEEPFORGE : AV_NPC_SMITH_REGZAR;
                    candidate.questId = firstQuestId;
                    candidate.itemId = AV_ITEM_ARMOR_SCRAPS;
                    candidate.itemCountReq = 20;
                    candidate.npcPos = npcPos;
                    candidate.requiresAccept = true;
                    return candidate;
                }
                if (CanBotCompleteAutoQuest(bot, repeatQuestId))
                {
                    candidate.npcEntry = isAlliance ? AV_NPC_MURGOT_DEEPFORGE : AV_NPC_SMITH_REGZAR;
                    candidate.questId = repeatQuestId;
                    candidate.itemId = AV_ITEM_ARMOR_SCRAPS;
                    candidate.itemCountReq = 20;
                    candidate.npcPos = npcPos;
                    candidate.requiresAccept = false;
                    return candidate;
                }
            }
        }

        // 2. Storm Crystals (17423) / Stormpike Blood (17306) -> Renferal (13442) / Thurloga (13236)
        if (avBg->GetElementalState(teamIdx) == ELEM_COLLECTING)
        {
            uint32 const progress = avBg->GetTeamQuestProgress(teamIdx, 4);
            uint32 const quota = avBg->GetTeamQuestQuota(4);
            Position const& npcPos = isAlliance ? AV_POS_RENFERAL : AV_POS_THURLOGA;
            uint32 const itemId = isAlliance ? AV_ITEM_STORM_CRYSTAL : AV_ITEM_STORMPIKE_BLOOD;
            uint32 const count = bot->GetItemCount(itemId);

            if (isNearEnough(npcPos) && progress < quota)
            {
                if (count >= 5)
                {
                    uint32 const q5 = isAlliance ? BG_AV_QUEST_CRYSTAL_CLUSTER : BG_AV_QUEST_GALLON_OF_BLOOD;
                    if (CanBotCompleteAutoQuest(bot, q5))
                    {
                        candidate.npcEntry = isAlliance ? AV_NPC_RENFERAL : AV_NPC_THURLOGA;
                        candidate.questId = q5;
                        candidate.itemId = itemId;
                        candidate.itemCountReq = 5;
                        candidate.npcPos = npcPos;
                        candidate.requiresAccept = false;
                        return candidate;
                    }
                }
                // At home base drain any 1-4 Crystals/Blood cleanly; from afar only return with a heavy stack (>= 15)
                if (requireBaseProximity ? (count >= 1) : (count >= 15))
                {
                    uint32 const q1 = isAlliance ? BG_AV_QUEST_IVUS_FOREST_LORD : BG_AV_QUEST_LOKHOLAR_ICE_LORD;
                    if (CanBotCompleteAutoQuest(bot, q1))
                    {
                        candidate.npcEntry = isAlliance ? AV_NPC_RENFERAL : AV_NPC_THURLOGA;
                        candidate.questId = q1;
                        candidate.itemId = itemId;
                        candidate.itemCountReq = 1;
                        candidate.npcPos = npcPos;
                        candidate.requiresAccept = false;
                        return candidate;
                    }
                }
            }
        }

        // 3. Wing Commander Fleet Turn-Ins (>= 3 Flesh/Medals when WC_AT_BASE; Phase 3 ready)
        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_AT_BASE)
                continue;

            if (avBg->GetTeamQuestProgress(teamIdx, 1 + wcIdx) >= avBg->GetTeamQuestQuota(1 + wcIdx))
                continue;

            static uint32 const allyWcEntries[3] = { AV_NPC_WC_SLIDORE, AV_NPC_WC_VIPORE, AV_NPC_WC_ICHMAN };
            static uint32 const allyWcItems[3]   = { AV_ITEM_MEDAL_SOLDIER, AV_ITEM_MEDAL_LIEUTENANT, AV_ITEM_MEDAL_COMMANDER };
            static uint32 const allyWcQuests[3]  = { BG_AV_QUEST_SLIDORES_FLEET, BG_AV_QUEST_VIPORES_FLEET, BG_AV_QUEST_ICHMANS_FLEET };

            static uint32 const hordeWcEntries[3] = { AV_NPC_WC_GUSE, AV_NPC_WC_JEZTOR, AV_NPC_WC_MULVERICK };
            static uint32 const hordeWcItems[3]   = { AV_ITEM_FLESH_SOLDIER, AV_ITEM_FLESH_LIEUTENANT, AV_ITEM_FLESH_COMMANDER };
            static uint32 const hordeWcQuests[3]  = { BG_AV_QUEST_GUSES_FLEET, BG_AV_QUEST_JEZTORS_FLEET, BG_AV_QUEST_MULVERICKS_FLEET };

            uint32 const itemId = isAlliance ? allyWcItems[wcIdx] : hordeWcItems[wcIdx];
            uint32 const questId = isAlliance ? allyWcQuests[wcIdx] : hordeWcQuests[wcIdx];
            if (bot->GetItemCount(itemId) < 3 || !CanBotCompleteAutoQuest(bot, questId))
                continue;

            ObjectGuid const wcGuid = avBg->GetWingCommanderGuid(teamIdx, wcIdx);
            Position wcPos = baseAnchor;
            if (!wcGuid.IsEmpty())
            {
                if (Creature const* wc = bot->GetMap()->GetCreature(wcGuid))
                {
                    if (!wc->IsAlive())
                        continue;
                    wcPos = wc->GetPosition();
                }
            }

            if (!isNearEnough(wcPos))
                continue;

            candidate.npcEntry = isAlliance ? allyWcEntries[wcIdx] : hordeWcEntries[wcIdx];
            candidate.npcGuid = wcGuid;
            candidate.questId = questId;
            candidate.itemId = itemId;
            candidate.itemCountReq = 1;
            candidate.npcPos = wcPos;
            candidate.requiresAccept = false;
            return candidate;
        }

        // 4. Mine Supplies (10x 17522/17542) -> Quartermaster (12096 / 12097), Method=2 quests
        if (avBg->GetGroundAssaultState(teamIdx) == GA_COLLECTING)
        {
            Position const& qmPos = isAlliance ? AV_POS_STORMPIKE_QM : AV_POS_FROSTWOLF_QM;
            if (isNearEnough(qmPos))
            {
                uint32 const homeItem = isAlliance ? AV_ITEM_IRONDEEP_SUPPLIES : AV_ITEM_COLDTOOTH_SUPPLIES;
                uint32 const enemyItem = isAlliance ? AV_ITEM_COLDTOOTH_SUPPLIES : AV_ITEM_IRONDEEP_SUPPLIES;
                uint32 const homeQuest = isAlliance ? BG_AV_QUEST_IRONDEEP_SUPPLIES_A : BG_AV_QUEST_COLDTOOTH_SUPPLIES_H;
                uint32 const enemyQuest = isAlliance ? BG_AV_QUEST_COLDTOOTH_SUPPLIES_A : BG_AV_QUEST_IRONDEEP_SUPPLIES_H;

                if (avBg->GetTeamQuestProgress(teamIdx, 6) < avBg->GetTeamQuestQuota(6) &&
                    bot->GetItemCount(enemyItem) >= 10 &&
                    CanBotCompleteMethod2Quest(bot, enemyQuest))
                {
                    candidate.npcEntry = isAlliance ? AV_NPC_STORMPIKE_QM : AV_NPC_FROSTWOLF_QM;
                    candidate.questId = enemyQuest;
                    candidate.itemId = enemyItem;
                    candidate.itemCountReq = 10;
                    candidate.npcPos = qmPos;
                    candidate.requiresAccept = true;
                    return candidate;
                }

                if (avBg->GetTeamQuestProgress(teamIdx, 5) < avBg->GetTeamQuestQuota(5) &&
                    bot->GetItemCount(homeItem) >= 10 &&
                    CanBotCompleteMethod2Quest(bot, homeQuest))
                {
                    candidate.npcEntry = isAlliance ? AV_NPC_STORMPIKE_QM : AV_NPC_FROSTWOLF_QM;
                    candidate.questId = homeQuest;
                    candidate.itemId = homeItem;
                    candidate.itemCountReq = 10;
                    candidate.npcPos = qmPos;
                    candidate.requiresAccept = true;
                    return candidate;
                }
            }
        }

        // 5. Cavalry Enemy Hide (1x 17643 A / 17642 H) -> Ram/Wolf Rider Commander (13577 / 13441)
        if (avBg->GetCavalryState(teamIdx) == CAV_COLLECTING &&
            avBg->GetTeamQuestProgress(teamIdx, 7) < avBg->GetTeamQuestQuota(7))
        {
            Position const& cavPos = isAlliance ? AV_POS_RAM_COMMANDER : AV_POS_WOLF_COMMANDER;
            uint32 const hideItem = isAlliance ? AV_ITEM_FROSTWOLF_HIDE : AV_ITEM_RAM_HIDE;
            uint32 const hideQuest = isAlliance ? BG_AV_QUEST_RAM_RIDING : BG_AV_QUEST_RAM_HIDE;

            if (isNearEnough(cavPos) && bot->GetItemCount(hideItem) >= 1 && CanBotCompleteAutoQuest(bot, hideQuest))
            {
                candidate.npcEntry = isAlliance ? AV_NPC_RAM_COMMANDER : AV_NPC_WOLF_COMMANDER;
                candidate.questId = hideQuest;
                candidate.itemId = hideItem;
                candidate.itemCountReq = 1;
                candidate.npcPos = cavPos;
                candidate.requiresAccept = false;
                return candidate;
            }
        }
#else
        (void)requireBaseProximity;
#endif
        return candidate;
    }

    // Read-only lookup for an off-cooldown AV Recall Insignia trinket (equipped first, then bags)
    Item* FindReadyAvRecallTrinket(Player* bot, uint8& outSpellIndex)
    {
        if (!bot)
            return nullptr;

        auto checkItem = [&](Item* item) -> bool
        {
            if (!item || item->IsInTrade())
                return false;

            ItemPrototype const* proto = item->GetProto();
            if (!proto || !ItemUsageValue::IsAvRecallTrinket(proto->ItemId))
                return false;

            if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
                return false;

            for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
            {
                if ((proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_USE ||
                     proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_NO_DELAY_USE) &&
                    proto->Spells[i].SpellId > 0)
                {
                    if (bot->IsSpellReady(proto->Spells[i].SpellId, proto))
                    {
                        outSpellIndex = i;
                        return true;
                    }
                }
            }
            return false;
        };

        if (Item* t1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET1))
            if (checkItem(t1))
                return t1;

        if (Item* t2 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET2))
            if (checkItem(t2))
                return t2;

        static uint32 const allyTrinkets[]  = { 17904, 17903, 17902, 17901, 17900, 17691 };
        static uint32 const hordeTrinkets[] = { 17909, 17908, 17907, 17906, 17905, 17690 };

        auto const& list = (bot->GetTeam() == ALLIANCE) ? allyTrinkets : hordeTrinkets;
        for (uint32 itemId : list)
        {
            if (Item* bagItem = bot->GetItemByEntry(itemId))
                if (checkItem(bagItem))
                    return bagItem;
        }

        return nullptr;
    }

    enum class AvRecallReason : uint8
    {
        NONE = 0,
        EMERGENCY_BASE_DEFENSE,
        WAR_CHEST_DELIVERY
    };

    // Pure read-only evaluation of whether bot should recall via AV insignia (SenseThreads-safe)
    AvRecallReason EvaluateAvRecallReason(Player* bot, BattleGroundAV const* avBg)
    {
        if (!bot || !avBg || !avBg->GetBgMap())
            return AvRecallReason::NONE;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        Position const& baseAnchor = isAlliance ? AV_BASE_ANCHOR_ALLIANCE : AV_BASE_ANCHOR_HORDE;

        if (sServerFacade.GetDistance2d(bot, baseAnchor.x, baseAnchor.y) <= AV_RECALL_MIN_BASE_DIST)
            return AvRecallReason::NONE;

        // Reason 1: Emergency home Base GY defense (read-only POD node snapshot getters)
        AVNodeIds const baseGyNode = isAlliance ? BG_AV_NODES_FIRSTAID_STATION : BG_AV_NODES_FROSTWOLF_HUT;
        PvpTeamIndex const enemyTeamIdx = isAlliance ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
        if (avBg->GetNodeOwner(baseGyNode) == enemyTeamIdx && avBg->GetNodeState(baseGyNode) == POINT_ASSAULTED)
        {
            WorldLocation baseGyLoc;
            char const* baseGyName = isAlliance ? "AV_STORMPIKE_AID_STATION" : "AV_FROSTWOLF_RELIEF_HUT";
            if (sRandomPlayerbotMgr.GetNamedLocation(baseGyName, baseGyLoc))
            {
                uint32 const defendersNearBase = CountFriendlyPlayersNear(avBg, bot->GetTeam(), baseGyLoc.coord_x, baseGyLoc.coord_y, 100.0f, true);
                if (defendersNearBase < 6)
                {
                    uint32 castingRecall = 0;
                    for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                    {
                        Player const* plr = ref.getSource();
                        if (!plr || plr->GetTeam() != bot->GetTeam() || !plr->IsAlive())
                            continue;

                        if (Spell const* spell = plr->GetCurrentSpell(CURRENT_GENERIC_SPELL))
                        {
                            if (spell->m_spellInfo && spell->m_spellInfo->Effect[EFFECT_INDEX_0] == SPELL_EFFECT_TELEPORT_UNITS)
                                ++castingRecall;
                        }
                    }

                    if (castingRecall < AV_RECALL_MAX_SIMULTANEOUS)
                        return AvRecallReason::EMERGENCY_BASE_DEFENSE;
                }
            }
        }

        // Reason 2: War-chest delivery (>= 40 Armor Scraps OR >= 15 Crystals/Blood while incomplete and not actively defending)
        bool const heavyScraps = bot->GetItemCount(AV_ITEM_ARMOR_SCRAPS) >= 40 &&
                                 avBg->GetTeamQuestProgress(teamIdx, 0) < avBg->GetTeamQuestQuota(0);
        uint32 const elemItem = isAlliance ? AV_ITEM_STORM_CRYSTAL : AV_ITEM_STORMPIKE_BLOOD;
        bool const heavyElem = bot->GetItemCount(elemItem) >= 15 &&
                               avBg->GetElementalState(teamIdx) == ELEM_COLLECTING &&
                               avBg->GetTeamQuestProgress(teamIdx, 4) < avBg->GetTeamQuestQuota(4);

        if ((heavyScraps || heavyElem) && !IsBotNearContestedFriendlyNode(bot, avBg, 50.0f))
        {
            // Do not abandon an active summoning ritual, escort, or Elemental Lord vanguard for routine war-chest delivery
            float rx = 0.0f, ry = 0.0f, rz = 0.0f;
            GameObject* altarGo = nullptr;
            uint32 screenSlot = 0;
            WorldLocation dummyLoc;
            if (EvaluateAvSummoningRitualRole(bot, avBg, rx, ry, rz, altarGo, screenSlot) == AvRitualRole::NONE &&
                !IsBotAssignedToAvElementalEscort(bot, avBg, dummyLoc) &&
                !IsBotAssignedToAvElementalVanguard(bot, avBg, dummyLoc))
            {
                return AvRecallReason::WAR_CHEST_DELIVERY;
            }
        }
#endif
        return AvRecallReason::NONE;
    }

    // Pure read-only lookup for an interactable owned mine supply crate near the bot (SenseThreads-safe)
    GameObject* FindNearbyAvMineCrate(PlayerbotAI* ai, AiObjectContext* context, Player* bot, BattleGroundAV const* avBg, float maxRange)
    {
        if (!ai || !context || !bot || !avBg)
            return nullptr;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        if (avBg->GetGroundAssaultState(teamIdx) != GA_COLLECTING)
            return nullptr;

        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        uint8 const irondeepSlot = isAlliance ? 5 : 6;
        uint8 const coldtoothSlot = isAlliance ? 6 : 5;

        bool const wantIrondeep = (avBg->GetMineOwner(BG_AV_IRONDEEP_MINE_ID) == teamIdx) &&
                                  (avBg->GetTeamQuestProgress(teamIdx, irondeepSlot) < avBg->GetTeamQuestQuota(irondeepSlot)) &&
                                  (bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) < 10) &&
                                  (sServerFacade.GetDistance2d(bot, AV_IRONDEEP_PATROL_WPS[1].x, AV_IRONDEEP_PATROL_WPS[1].y) <= 220.0f);

        bool const wantColdtooth = (avBg->GetMineOwner(BG_AV_COLDTOOTH_MINE_ID) == teamIdx) &&
                                   (avBg->GetTeamQuestProgress(teamIdx, coldtoothSlot) < avBg->GetTeamQuestQuota(coldtoothSlot)) &&
                                   (bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) < 10) &&
                                   (sServerFacade.GetDistance2d(bot, AV_COLDTOOTH_PATROL_WPS[1].x, AV_COLDTOOTH_PATROL_WPS[1].y) <= 220.0f);

        if (!wantIrondeep && !wantColdtooth)
            return nullptr;

        std::list<ObjectGuid> nearGos = AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");
        GameObject* bestCrate = nullptr;
        float bestDistSq = maxRange * maxRange;

        for (ObjectGuid const& goGuid : nearGos)
        {
            GameObject* go = ai->GetGameObject(goGuid);
            if (!go)
                continue;

            uint32 const entry = go->GetEntry();
            bool const validEntry = (wantIrondeep && entry == BG_AV_GO_IRONDEEP_SUPPLIES) ||
                                    (wantColdtooth && entry == BG_AV_GO_COLDTOOTH_SUPPLIES);
            if (!validEntry)
                continue;

            if (!sServerFacade.isSpawned(go) || go->IsInUse() || go->GetLootState() != GO_READY)
                continue;

            float const distSq = bot->GetDistance(go, true, DIST_CALC_NONE);
            if (distSq < bestDistSq)
            {
                bestDistSq = distSq;
                bestCrate = go;
            }
        }

        return bestCrate;
#else
        (void)ai; (void)context; (void)maxRange;
        return nullptr;
#endif
    }

    struct AvCreatureEntryRangeCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;

        bool operator()(Creature* creature) const
        {
            if (!creature || creature->GetEntry() != entry || !creature->IsAlive())
                return false;
            return center->IsWithinDistInMap(creature, range);
        }
    };

    // Serial-only helper (Action Execute only — never called during SenseParallel!)
    Creature* FindNearestAliveCreatureByEntry(Player* bot, uint32 entry, float maxRange)
    {
        if (!bot || !entry)
            return nullptr;

        CreatureList creatures;
        AvCreatureEntryRangeCheck check{ bot, entry, maxRange };
        MaNGOS::CreatureListSearcher<AvCreatureEntryRangeCheck> searcher(creatures, check);
        Cell::VisitAllObjects(bot, searcher, maxRange);

        Creature* best = nullptr;
        float bestDistSq = maxRange * maxRange;
        for (Creature* c : creatures)
        {
            float const distSq = bot->GetDistance(c, true, DIST_CALC_NONE);
            if (distSq < bestDistSq)
            {
                bestDistSq = distSq;
                best = c;
            }
        }
        return best;
    }

    // Serial-only rate limiter for emergency base recalls (strictly Execute-thread only)
    bool TryConsumeEmergencyRecallSlot(uint32 bgInstanceId, PvpTeamIndex teamIdx)
    {
        static std::unordered_map<uint64, std::vector<time_t>> s_recentRecalls;
        uint64 const key = (static_cast<uint64>(bgInstanceId) << 2) | static_cast<uint64>(teamIdx);
        time_t const now = time(nullptr);
        auto& stamps = s_recentRecalls[key];
        stamps.erase(std::remove_if(stamps.begin(), stamps.end(), [now](time_t t) { return now - t > 15; }), stamps.end());

        if (stamps.size() >= AV_RECALL_MAX_SIMULTANEOUS)
            return false;

        stamps.push_back(now);
        return true;
    }
}

bool BGTactics::SelectAvElementalObjective(WorldLocation& objectiveLocation)
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg || !bot->IsAlive())
        return false;

    uint32 const mapId = bot->GetMapId();

    // 1. Friendly Summoning Ritual (ELEM_RITUAL_READY): 14 closest bots (10 clickers + 4 perimeter screeners)
    {
        float rx = 0.0f, ry = 0.0f, rz = 0.0f;
        GameObject* altarGo = nullptr;
        uint32 screenSlot = 0;
        AvRitualRole const rRole = EvaluateAvSummoningRitualRole(bot, avBg, rx, ry, rz, altarGo, screenSlot);
        if (rRole == AvRitualRole::HOLD_CHANNEL)
            return false; // never move while actively channeling
        if (rRole == AvRitualRole::CLICKER)
        {
            objectiveLocation = WorldLocation(mapId, rx, ry, rz, 0.0f);
            return true;
        }
        if (rRole == AvRitualRole::SCREENER)
        {
            float const angle = static_cast<float>(screenSlot) * (M_PI_F * 0.5f);
            float const ox = rx + std::cos(angle) * AV_ELEM_RITUAL_SCREEN_DIST;
            float const oy = ry + std::sin(angle) * AV_ELEM_RITUAL_SCREEN_DIST;
            objectiveLocation = WorldLocation(mapId, ox, oy, rz, 0.0f);
            return true;
        }
    }

    // 2. Friendly Summoner Escort (ELEM_ESCORTING): up to 6 closest bots (preferring roles 2-3 + up to 2 healers)
    if (IsBotAssignedToAvElementalEscort(bot, avBg, objectiveLocation))
        return true;

    // 3. Friendly Elemental Boss Vanguard (ELEM_SUMMONED_STAGING / ELEM_MARCHING): 12 bots (>= 3 healers)
    if (IsBotAssignedToAvElementalVanguard(bot, avBg, objectiveLocation))
        return true;

    // 4. Counter Enemy Elemental Boss (ELEM_SUMMONED_STAGING / ELEM_MARCHING): 10-12 nearby defenders/frontliners
    if (IsBotAssignedToCounterEnemyElemental(bot, avBg, objectiveLocation))
        return true;

    // 5. Disrupt Enemy Summoner / Ritual (ELEM_ESCORTING / ELEM_RITUAL_READY): up to 8 nearby attackers within 120y
    if (IsBotAssignedToDisruptEnemyElemental(bot, avBg, objectiveLocation))
        return true;
#else
    (void)objectiveLocation;
#endif
    return false;
}

bool BGTactics::SelectAvNearbyDefendObjective(WorldLocation& objectiveLocation)
{
    BattleGround* bg = bot->GetBattleGround();
    if (!bg || bg->GetStatus() != STATUS_IN_PROGRESS || !bot->IsAlive())
        return false;

    std::vector<std::tuple<uint32, uint32, std::string>> defendObjectives;
    if (bot->GetTeam() == ALLIANCE)
        defendObjectives.assign(std::begin(AV_AllianceDefendObjectives), std::end(AV_AllianceDefendObjectives));
    else
        defendObjectives.assign(std::begin(AV_HordeDefendObjectives), std::end(AV_HordeDefendObjectives));

    if (!sPlayerbotAIConfig.avEpicTactics)
    {
        bool found = false;
        float closest = AV_NEARBY_DEFEND_DISTANCE;
        for (auto const& [nodeId, nodeStatus, locationName] : defendObjectives)
        {
            if (!bg->IsActiveEvent(nodeId, nodeStatus))
                continue;

            WorldLocation location;
            if (!sRandomPlayerbotMgr.GetNamedLocation(locationName, location))
                continue;

            float distance = bot->GetDistance(location.coord_x, location.coord_y, location.coord_z);
            if (distance >= closest)
                continue;

            if (distance > AV_DEFEND_BANNER_RANGE && getDefendersCount(Position(location.coord_x, location.coord_y, 0.0f, 0.0f), AV_DEFEND_BANNER_RANGE) >= AV_MAX_RESPONDING_DEFENDERS)
                continue;

            closest = distance;
            objectiveLocation = location;
            found = true;
        }

        return found;
    }

    // Epic AV Phase 2: Keep active Elemental escort/ritual/vanguard/counter objectives refreshed dynamically
    // (unless home Base GY is under direct emergency assault for fortress defenders).
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    {
        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        uint32 const role = context->GetValue<uint32>("bg role")->Get();
        AVNodeIds const baseGyNode = isAlliance ? BG_AV_NODES_FIRSTAID_STATION : BG_AV_NODES_FROSTWOLF_HUT;
        uint32 const enemyCont = isAlliance ? BG_AV_NODE_STATUS_HORDE_CONTESTED : BG_AV_NODE_STATUS_ALLY_CONTESTED;
        uint32 const enemyOcc  = isAlliance ? BG_AV_NODE_STATUS_HORDE_OCCUPIED  : BG_AV_NODE_STATUS_ALLY_OCCUPIED;
        bool const baseGyEmergencyForDefender = (role <= 1) && (bg->IsActiveEvent(baseGyNode, enemyCont) || bg->IsActiveEvent(baseGyNode, enemyOcc));
        if (!baseGyEmergencyForDefender && SelectAvElementalObjective(objectiveLocation))
            return true;
    }
#endif

    // Epic AV mode: also defend friendly Snowfall GY if enemy contests it
#ifndef MANGOSBOT_TWO
    defendObjectives.emplace_back(
        BG_AV_NODES_SNOWFALL_GRAVE,
        bot->GetTeam() == ALLIANCE ? BG_AV_NODE_STATUS_HORDE_CONTESTED : BG_AV_NODE_STATUS_ALLY_CONTESTED,
        "AV_SNOWFALL_GRAVEYARD");
#else
    defendObjectives.emplace_back(
        BG_AV_NODE_GY_SNOWFALL,
        bot->GetTeam() == ALLIANCE ? BG_AV_NODE_STATUS_HORDE_CONTESTED : BG_AV_NODE_STATUS_ALLY_CONTESTED,
        "AV_SNOWFALL_GRAVEYARD");
#endif

    bool found = false;
    uint8 bestUrgency = 255;
    float bestDistance = FLT_MAX;

    for (auto const& [nodeId, nodeStatus, locationName] : defendObjectives)
    {
        if (!bg->IsActiveEvent(nodeId, nodeStatus))
            continue;

        WorldLocation location;
        if (!sRandomPlayerbotMgr.GetNamedLocation(locationName, location))
            continue;

        float const maxRadius = GetAvDefendRadiusForNode(nodeId);
        float const distance = bot->GetDistance(location.coord_x, location.coord_y, location.coord_z);
        if (distance > maxRadius)
            continue;

        uint32 const maxDefenders = GetAvMaxDefendersForNode(nodeId);
        if (distance > AV_DEFEND_BANNER_RANGE &&
            getDefendersCount(Position(location.coord_x, location.coord_y, 0.0f, 0.0f), AV_DEFEND_BANNER_RANGE) >= maxDefenders)
            continue;

        uint8 const urgency = GetAvDefendUrgencyForNode(nodeId);
        if (!found || urgency < bestUrgency || (urgency == bestUrgency && distance < bestDistance))
        {
            bestUrgency = urgency;
            bestDistance = distance;
            objectiveLocation = location;
            found = true;
        }
    }

    return found;
}

bool BGTactics::SetAvNearbyDefendObjective(WorldLocation const& defendLocation)
{
    ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
    ai::PositionEntry pos = posMap["bg objective"];

    if (pos.isSet())
    {
        float dx = pos.x - defendLocation.coord_x;
        float dy = pos.y - defendLocation.coord_y;
        float dz = pos.z - defendLocation.coord_z;
        if (dx * dx + dy * dy + dz * dz < 25.0f)
            return false;
    }

    pos.Set(defendLocation.coord_x, defendLocation.coord_y, defendLocation.coord_z, bot->GetMapId());
    posMap["bg objective"] = pos;
    return true;
}

bool BGTactics::SelectAvObjectiveAlliance(WorldLocation& objectiveLocation)
{
    BattleGround* bg = bot->GetBattleGround();
    if (!bg)
        return false;

    if (sPlayerbotAIConfig.avEpicTactics)
    {
        BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
        uint32 const role = context->GetValue<uint32>("bg role")->Get();
        uint32 const mapId = bot->GetMapId();

        // Count destroyed Horde towers (Alliance-occupied = burned)
        uint32 destroyedEnemyTowers = 0;
#ifndef MANGOSBOT_TWO
        if (bg->IsActiveEvent(BG_AV_NODES_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODES_TOWER_POINT, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_ETOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_WTOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        bool const enemyBaseGySecured = bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
        bool const homeBaseGyEmergency = bg->IsActiveEvent(BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_HORDE_CONTESTED) ||
                                         bg->IsActiveEvent(BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#else
        if (bg->IsActiveEvent(BG_AV_NODE_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODE_TOWER_POINT, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_EAST, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_WEST, BG_AV_NODE_STATUS_ALLY_OCCUPIED)) ++destroyedEnemyTowers;
        bool const enemyBaseGySecured = bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
        bool const homeBaseGyEmergency = bg->IsActiveEvent(BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_HORDE_CONTESTED) ||
                                         bg->IsActiveEvent(BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#endif

        // Home Base GY emergency save for defenders (roles 0-1) and half of specialists/frontline (roles 2-5) when under-defended
        if (homeBaseGyEmergency)
        {
            WorldLocation aidStation;
            if (sRandomPlayerbotMgr.GetNamedLocation("AV_STORMPIKE_AID_STATION", aidStation))
            {
                uint32 const defCount = getDefendersCount(Position(aidStation.coord_x, aidStation.coord_y, aidStation.coord_z, 0.0f), 100.0f, true);
                if (role <= 1 || (role <= 5 && defCount < 6))
                {
                    objectiveLocation = aidStation;
                    return true;
                }
            }
        }

        // Phase 2 Elemental Boss Escort / 10-Bot Ritual / Vanguard / Counter / Disruption
        if (SelectAvElementalObjective(objectiveLocation))
            return true;

        // War-chest delivery return for bots carrying a heavy war-chest (so fresh bots without recall trinkets still fuel upgrades!)
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        if (avBg && !IsBotNearContestedFriendlyNode(bot, avBg, 60.0f))
        {
            bool const heavyScraps = bot->GetItemCount(AV_ITEM_ARMOR_SCRAPS) >= 40 &&
                                     avBg->GetTeamQuestProgress(TEAM_INDEX_ALLIANCE, 0) < avBg->GetTeamQuestQuota(0);
            bool const heavyCrystals = bot->GetItemCount(AV_ITEM_STORM_CRYSTAL) >= 15 &&
                                       avBg->GetElementalState(TEAM_INDEX_ALLIANCE) == ELEM_COLLECTING &&
                                       avBg->GetTeamQuestProgress(TEAM_INDEX_ALLIANCE, 4) < avBg->GetTeamQuestQuota(4);
            bool const fullSupplies = (bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) >= 10 || bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) >= 10) &&
                                      avBg->GetGroundAssaultState(TEAM_INDEX_ALLIANCE) == GA_COLLECTING;

            if (heavyScraps || heavyCrystals || fullSupplies)
            {
                AvTurnInCandidate turnIn = FindAvTurnInCandidate(bot, avBg, false);
                if (turnIn.IsValid())
                {
                    objectiveLocation = WorldLocation(mapId, turnIn.npcPos.x, turnIn.npcPos.y, turnIn.npcPos.z, 0.0f);
                    return true;
                }
            }
        }
#endif

        // =========================================================================
        // ROLES 0-1 (~20%): Fortress & Choke Defenders
        // =========================================================================
        if (role <= 1)
        {
            // Respond first to contested/lost home objectives, prioritizing inner/base nodes first (table is ordered base -> forward)
            for (auto const& [nodeId, nodeStatus, locationName] : AV_AllianceDefendObjectives)
            {
                if (!bg->IsActiveEvent(nodeId, nodeStatus))
                    continue;

                WorldLocation loc;
                if (!sRandomPlayerbotMgr.GetNamedLocation(locationName, loc))
                    continue;

                uint32 const cap = GetAvMaxDefendersForNode(nodeId);
                if (getDefendersCount(Position(loc.coord_x, loc.coord_y, loc.coord_z, 0.0f), 35.0f, true) < cap)
                {
                    objectiveLocation = loc;
                    return true;
                }
            }

            // Hold Dun Baldar Bridge / Aid Station (role 0) or forward Stonehearth/Icewing choke (role 1)
            char const* holdLocations[] =
            {
                (role == 0) ? "AV_DUNBALDAR_SOUTH" : "AV_STONEHEART_GRAVEYARD",
                (role == 0) ? "AV_STORMPIKE_AID_STATION" : "AV_ICEWING_BUNKER",
                "AV_STORMPIKE_GRAVEYARD"
            };
            for (char const* locName : holdLocations)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation(locName, loc))
                {
                    objectiveLocation = loc;
                    return true;
                }
            }
        }

        // =========================================================================
        // ROLES 2-3 (~20%): Snowfall & Mine/War-Machine Specialists
        // =========================================================================
        if (role == 2 || role == 3)
        {
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
            bool const ownMineOwned = avBg && (avBg->GetMineOwner(BG_AV_IRONDEEP_MINE_ID) == TEAM_INDEX_ALLIANCE);
            bool const needOwnSupplies = avBg && ownMineOwned &&
                                         avBg->GetGroundAssaultState(TEAM_INDEX_ALLIANCE) == GA_COLLECTING &&
                                         avBg->GetTeamQuestProgress(TEAM_INDEX_ALLIANCE, 5) < avBg->GetTeamQuestQuota(5);
#else
            bool const ownMineOwned = bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_ALLIANCE);
            bool const needOwnSupplies = false;
#endif

            // Role 2: Capture Irondeep Mine -> harvest Irondeep supply crates -> turn in at Quartermaster
            if (role == 2)
            {
                if (!ownMineOwned)
                {
                    if (Creature* neutralBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_NEUTRAL)))
                    {
                        if (neutralBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_NEUTRAL))
                        {
                            objectiveLocation = WorldLocation(neutralBoss->GetMapId(), neutralBoss->GetPosition());
                            return true;
                        }
                    }
                    if (Creature* hordeBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_HORDE)))
                    {
                        if (hordeBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_HORDE))
                        {
                            objectiveLocation = WorldLocation(hordeBoss->GetMapId(), hordeBoss->GetPosition());
                            return true;
                        }
                    }
                    // Route to Irondeep Mine boss chamber via vPaths_AllyMine even when boss isn't in cell visibility yet
                    Position const& bossWp = AV_IRONDEEP_PATROL_WPS[3];
                    objectiveLocation = WorldLocation(mapId, bossWp.x, bossWp.y, bossWp.z, 0.0f);
                    return true;
                }

                if (needOwnSupplies)
                {
                    if (bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) >= 10 && CanBotCompleteMethod2Quest(bot, BG_AV_QUEST_IRONDEEP_SUPPLIES_A))
                    {
                        objectiveLocation = WorldLocation(mapId, AV_POS_STORMPIKE_QM.x, AV_POS_STORMPIKE_QM.y, AV_POS_STORMPIKE_QM.z, 0.0f);
                        return true;
                    }

                    if (GameObject* crate = FindNearbyAvMineCrate(ai, context, bot, avBg, 80.0f))
                    {
                        objectiveLocation = WorldLocation(crate->GetMapId(), crate->GetPositionX(), crate->GetPositionY(), crate->GetPositionZ(), 0.0f);
                        return true;
                    }

                    Position const& patrolWp = AV_IRONDEEP_PATROL_WPS[urand(0, 3)];
                    objectiveLocation = WorldLocation(mapId, patrolWp.x, patrolWp.y, patrolWp.z, 0.0f);
                    return true;
                }
            }

            // Role 3 (or Role 2 once mine & supplies are complete): Contest & hold Snowfall GY
#ifndef MANGOSBOT_TWO
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#else
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#endif
            if (snowfallNotOwned)
            {
                if (WorldLocation snowfall; sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", snowfall))
                {
                    objectiveLocation = snowfall;
                    return true;
                }
            }

            // Role 3 secondary: help capture Irondeep Mine if still unowned
            if (role == 3 && !ownMineOwned)
            {
                Position const& bossWp = AV_IRONDEEP_PATROL_WPS[3];
                objectiveLocation = WorldLocation(mapId, bossWp.x, bossWp.y, bossWp.z, 0.0f);
                return true;
            }
        }

        // =========================================================================
        // ROLES 4-9 (~60%, plus overflow from 2-3): Tier-by-Tier Front-to-Back Push
        // =========================================================================

        // Tier 4: General Drek'Thar ONLY once Frostwolf Relief Hut secured AND >= 3 Horde towers destroyed
        if (enemyBaseGySecured && destroyedEnemyTowers >= 3)
        {
            if (Creature* pDrek = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_BOSS_H, 0)))
            {
                objectiveLocation = WorldLocation(pDrek->GetMapId(), pDrek->GetPosition());
                return true;
            }
            if (WorldLocation drekFallback; sRandomPlayerbotMgr.GetNamedLocation("AV_FROSTWOLF_RELIEF_HUT", drekFallback))
            {
                objectiveLocation = drekFallback;
                return true;
            }
        }

        // Tier 1: Field of Strife + Snowfall + Iceblood GY/Tower + Captain Galvangar (when >= 10 bots staging)
        {
#ifndef MANGOSBOT_TWO
            bool const sfNeedsContest = bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED);
            bool const ibGyEnemy = bg->IsActiveEvent(BG_AV_NODES_ICEBLOOD_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODES_ICEBLOOD_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED);
            bool const ibTowerEnemy = bg->IsActiveEvent(BG_AV_NODES_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#else
            bool const sfNeedsContest = bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_HORDE_CONTESTED);
            bool const ibGyEnemy = bg->IsActiveEvent(BG_AV_NODE_GY_ICEBLOOD, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODE_GY_ICEBLOOD, BG_AV_NODE_STATUS_HORDE_CONTESTED);
            bool const ibTowerEnemy = bg->IsActiveEvent(BG_AV_NODE_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#endif
            // Early Snowfall / Field of Strife brawl (roles 4-5)
            if (sfNeedsContest && (role == 4 || role == 5))
            {
                if (WorldLocation snowfall; sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", snowfall))
                {
                    objectiveLocation = snowfall;
                    return true;
                }
            }

            // Captain Galvangar assault only once match has developed (>= 3m or forward contested) AND >= 10 bots staging (roles 6-7)
            if ((role == 6 || role == 7) &&
                !bg->IsActiveEvent(BG_AV_NODE_CAPTAIN_DEAD_H, 0) &&
                (bg->GetStartTime() >= (uint32)(3 * MINUTE * IN_MILLISECONDS) || !ibGyEnemy))
            {
                WorldLocation icebloodStaging;
                if (sRandomPlayerbotMgr.GetNamedLocation("AV_ICEBLOOD_GARRISON_WAITING_ALLIANCE", icebloodStaging))
                {
                    Creature* pGalvangar = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_CAPTAIN_H, 0));
                    if (!pGalvangar)
                    {
                        objectiveLocation = icebloodStaging;
                        return true;
                    }
                    if (pGalvangar->GetHealth() > 0)
                    {
                        uint32 const stagedCount = getDefendersCount(
                            Position(icebloodStaging.coord_x, icebloodStaging.coord_y, icebloodStaging.coord_z, 0.0f),
                            30.0f, true);

                        if (stagedCount < 10 && !sServerFacade.IsInCombat(pGalvangar))
                            objectiveLocation = icebloodStaging;
                        else
                            objectiveLocation = WorldLocation(pGalvangar->GetMapId(), pGalvangar->GetPosition());

                        return true;
                    }
                }
            }

            // Strictly finish Tier 1 forward GY + forward Tower before advancing to Tier 2
            if (ibGyEnemy || ibTowerEnemy)
            {
                std::vector<WorldLocation> tier1;
                if (ibGyEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_ICEBLOOD_GRAVEYARD", loc))
                        tier1.push_back(loc);
                }
                if (ibTowerEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_ICEBLOOD_TOWER", loc))
                        tier1.push_back(loc);
                }
                if (!tier1.empty())
                {
                    objectiveLocation = tier1[role % tier1.size()];
                    return true;
                }
            }
        }

        // Tier 2: Tower Point + Frostwolf GY
        {
#ifndef MANGOSBOT_TWO
            bool const tpEnemy = bg->IsActiveEvent(BG_AV_NODES_TOWER_POINT, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
            bool const fwGyEnemy = bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED);
#else
            bool const tpEnemy = bg->IsActiveEvent(BG_AV_NODE_TOWER_POINT, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
            bool const fwGyEnemy = bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF, BG_AV_NODE_STATUS_HORDE_CONTESTED);
#endif
            if (tpEnemy || fwGyEnemy)
            {
                std::vector<WorldLocation> tier2;
                if (fwGyEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_FROSTWOLF_GRAVEYARD", loc))
                        tier2.push_back(loc);
                }
                if (tpEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_TOWERPOINT", loc))
                        tier2.push_back(loc);
                }
                if (!tier2.empty())
                {
                    objectiveLocation = tier2[role % tier2.size()];
                    return true;
                }
            }
        }

        // Tier 3: Frostwolf Relief Hut + East/West Frostwolf Towers (and hold while burning/capping before Tier 4)
        {
#ifndef MANGOSBOT_TWO
            bool const hutEnemy = bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                  bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_HORDE_CONTESTED);
            bool const eTowerEnemy = bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_ETOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
            bool const wTowerEnemy = bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_WTOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#else
            bool const hutEnemy = bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_HORDE_OCCUPIED) ||
                                  bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_HORDE_CONTESTED);
            bool const eTowerEnemy = bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_EAST, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
            bool const wTowerEnemy = bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_WEST, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#endif
            std::vector<WorldLocation> tier3;
            if (hutEnemy)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_FROSTWOLF_RELIEF_HUT", loc))
                    tier3.push_back(loc);
            }
            if (eTowerEnemy)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_EAST_FROSTWOLF_TOWER", loc))
                    tier3.push_back(loc);
            }
            if (wTowerEnemy)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_WEST_FROSTWOLF_TOWER", loc))
                    tier3.push_back(loc);
            }
            if (!tier3.empty())
            {
                objectiveLocation = tier3[role % tier3.size()];
                return true;
            }

            // All enemy base targets assaulted but still capping/burning: guard our contested base GY or burning towers!
            if (WorldLocation hut; sRandomPlayerbotMgr.GetNamedLocation("AV_FROSTWOLF_RELIEF_HUT", hut))
            {
                objectiveLocation = hut;
                return true;
            }
        }

        return false;
    }

    // Legacy upstream behavior (AvEpicTactics = 0)
    // End boss
#ifndef MANGOSBOT_TWO
    if (bg->IsActiveEvent(BG_AV_NODES_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODES_TOWER_POINT, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_ETOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_WTOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        !bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_HORDE_OCCUPIED))
#else
    if (bg->IsActiveEvent(BG_AV_NODE_ICEBLOOD_TOWER, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODE_TOWER_POINT, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_EAST, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_WEST, BG_AV_NODE_STATUS_ALLY_OCCUPIED) &&
        !bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_HORDE_OCCUPIED))
#endif
    {
        if (Creature* pDrek = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_BOSS_H, 0)))
        {
            objectiveLocation = WorldLocation(pDrek->GetMapId(), pDrek->GetPosition());
            return true;
        }
        if (WorldLocation drekFallback; sRandomPlayerbotMgr.GetNamedLocation("AV_FROSTWOLF_RELIEF_HUT", drekFallback))
        {
            objectiveLocation = drekFallback;
            return true;
        }
    }

    bool strifeTime = bg->GetStartTime() < (uint32)(10 * MINUTE * IN_MILLISECONDS);
    uint32 role = context->GetValue<uint32>("bg role")->Get();
    bool supporter = role < (uint32)(strifeTime ? 4 : 2);

    // Only go to Snowfall Graveyard if already close to it.
#ifndef MANGOSBOT_TWO
    if (supporter && (bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_HORDE_CONTESTED) || bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED) || bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED)))
    {
#else
    if (supporter && (bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_HORDE_CONTESTED) || bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_HORDE_OCCUPIED) || bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED)))
    {
#endif
        if (WorldLocation snowfallGraveyard; sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", snowfallGraveyard))
        {
            if (WorldPosition(bot).IsWithinDist(WorldPosition(snowfallGraveyard), VISIBILITY_DISTANCE_LARGE))
            {
                objectiveLocation = snowfallGraveyard;
                return true;
            }
        }
    }

    // Galv
    if (!supporter && !bg->IsActiveEvent(BG_AV_NODE_CAPTAIN_DEAD_H, 0))
    {
        WorldLocation icebloodGarrison;
        if (sRandomPlayerbotMgr.GetNamedLocation("AV_ICEBLOOD_GARRISON_WAITING_ALLIANCE", icebloodGarrison))
        {
            Creature* pGalvangar = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_CAPTAIN_H, 0));
            if (!pGalvangar)
            {
                objectiveLocation = icebloodGarrison;
                return true;
            }
            if (pGalvangar->GetHealth() > 0)
            {
                uint32 attackCount = getDefendersCount(Position(icebloodGarrison.coord_x, icebloodGarrison.coord_y, icebloodGarrison.coord_z, icebloodGarrison.orientation), 10.0f, false);

                // Prepare to attack Captain
                if (attackCount < 5 && !sServerFacade.IsInCombat(pGalvangar))
                {
                    objectiveLocation = icebloodGarrison;
                }
                else
                {
                    objectiveLocation = WorldLocation(pGalvangar->GetMapId(), pGalvangar->GetPosition());
                }

                return true;
            }
        }
    }

    // Chance to defend
    if (supporter)
    {
        std::vector<WorldLocation> objectiveLocations;

        for (auto const& [nodeId, nodeStatus, locationName] : AV_AllianceDefendObjectives)
        {
            if (!bg->IsActiveEvent(nodeId, nodeStatus))
            {
                continue;
            }

            if (WorldLocation location; sRandomPlayerbotMgr.GetNamedLocation(locationName, location))
            {
                objectiveLocations.push_back(location);
            }
        }

        if (!objectiveLocations.empty())
        {
            objectiveLocation = objectiveLocations[urand(0, objectiveLocations.size() - 1)];
            return true;
        }
    }

    // Mine capture
    if (!supporter && (bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_HORDE) || bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_NEUTRAL)))
    {
        if (Creature* neutralMineBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_NEUTRAL)))
        {
            if (bot->IsWithinDist(neutralMineBoss, VISIBILITY_DISTANCE_LARGE) && neutralMineBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_NEUTRAL))
            {
                objectiveLocation = WorldLocation(neutralMineBoss->GetMapId(), neutralMineBoss->GetPosition());
                return true;
            }
        }

        if (Creature* hordeMineBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_HORDE)))
        {
            if (bot->IsWithinDist(hordeMineBoss, VISIBILITY_DISTANCE_LARGE) && hordeMineBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_HORDE))
            {
                objectiveLocation = WorldLocation(hordeMineBoss->GetMapId(), hordeMineBoss->GetPosition());
                return true;
            }
        }
    }

    // Block without condition
    {
        std::vector<WorldLocation> objectiveLocations;

        for (auto const& [nodeId, nodeStatus, locationName] : AV_AllianceAttackObjectives)
        {
            if (!bg->IsActiveEvent(nodeId, nodeStatus))
            {
                continue;
            }

            // Split team to capture 2 towers at same time
#ifndef MANGOSBOT_TWO
            if (urand(0, 1) && nodeId == BG_AV_NODES_FROSTWOLF_ETOWER && bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_WTOWER, BG_AV_NODE_STATUS_HORDE_OCCUPIED))
#else
            if (urand(0, 1) && nodeId == BG_AV_NODE_FROSTWOLF_EAST && bg->IsActiveEvent(BG_AV_NODE_FROSTWOLF_WEST, BG_AV_NODE_STATUS_HORDE_OCCUPIED))
#endif
                continue;

            if (WorldLocation location; sRandomPlayerbotMgr.GetNamedLocation(locationName, location))
            {
                objectiveLocations.push_back(location);
            }
        }

        if (!objectiveLocations.empty())
        {
            objectiveLocation = objectiveLocations[urand(0, objectiveLocations.size() - 1)];
            return true;
        }
    }

    return false;
}

bool BGTactics::SelectAvObjectiveHorde(WorldLocation& objectiveLocation)
{
    BattleGround* bg = bot->GetBattleGround();
    if (!bg)
        return false;

    if (sPlayerbotAIConfig.avEpicTactics)
    {
        BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
        uint32 const role = context->GetValue<uint32>("bg role")->Get();
        uint32 const mapId = bot->GetMapId();

        // Count destroyed Alliance bunkers (Horde-occupied = burned)
        uint32 destroyedEnemyTowers = 0;
#ifndef MANGOSBOT_TWO
        if (bg->IsActiveEvent(BG_AV_NODES_STONEHEART_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODES_ICEWING_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        bool const enemyBaseGySecured = bg->IsActiveEvent(BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
        bool const homeBaseGyEmergency = bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_ALLY_CONTESTED) ||
                                         bg->IsActiveEvent(BG_AV_NODES_FROSTWOLF_HUT, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#else
        if (bg->IsActiveEvent(BG_AV_NODE_STONEHEART_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODE_ICEWING_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        if (bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED)) ++destroyedEnemyTowers;
        bool const enemyBaseGySecured = bg->IsActiveEvent(BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
        bool const homeBaseGyEmergency = bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_ALLY_CONTESTED) ||
                                         bg->IsActiveEvent(BG_AV_NODE_GY_FROSTWOLF_KEEP, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#endif

        // Home Base GY emergency save for defenders (roles 0-1) and half of specialists/frontline (roles 2-5) when under-defended
        if (homeBaseGyEmergency)
        {
            WorldLocation reliefHut;
            if (sRandomPlayerbotMgr.GetNamedLocation("AV_FROSTWOLF_RELIEF_HUT", reliefHut))
            {
                uint32 const defCount = getDefendersCount(Position(reliefHut.coord_x, reliefHut.coord_y, reliefHut.coord_z, 0.0f), 100.0f, true);
                if (role <= 1 || (role <= 5 && defCount < 6))
                {
                    objectiveLocation = reliefHut;
                    return true;
                }
            }
        }

        // Phase 2 Elemental Boss Escort / 10-Bot Ritual / Vanguard / Counter / Disruption
        if (SelectAvElementalObjective(objectiveLocation))
            return true;

        // War-chest delivery return for bots carrying a heavy war-chest
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        if (avBg && !IsBotNearContestedFriendlyNode(bot, avBg, 60.0f))
        {
            bool const heavyScraps = bot->GetItemCount(AV_ITEM_ARMOR_SCRAPS) >= 40 &&
                                     avBg->GetTeamQuestProgress(TEAM_INDEX_HORDE, 0) < avBg->GetTeamQuestQuota(0);
            bool const heavyBlood = bot->GetItemCount(AV_ITEM_STORMPIKE_BLOOD) >= 15 &&
                                    avBg->GetElementalState(TEAM_INDEX_HORDE) == ELEM_COLLECTING &&
                                    avBg->GetTeamQuestProgress(TEAM_INDEX_HORDE, 4) < avBg->GetTeamQuestQuota(4);
            bool const fullSupplies = (bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) >= 10 || bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) >= 10) &&
                                      avBg->GetGroundAssaultState(TEAM_INDEX_HORDE) == GA_COLLECTING;

            if (heavyScraps || heavyBlood || fullSupplies)
            {
                AvTurnInCandidate turnIn = FindAvTurnInCandidate(bot, avBg, false);
                if (turnIn.IsValid())
                {
                    objectiveLocation = WorldLocation(mapId, turnIn.npcPos.x, turnIn.npcPos.y, turnIn.npcPos.z, 0.0f);
                    return true;
                }
            }
        }
#endif

        // =========================================================================
        // ROLES 0-1 (~20%): Fortress & Choke Defenders
        // =========================================================================
        if (role <= 1)
        {
            for (auto const& [nodeId, nodeStatus, locationName] : AV_HordeDefendObjectives)
            {
                if (!bg->IsActiveEvent(nodeId, nodeStatus))
                    continue;

                WorldLocation loc;
                if (!sRandomPlayerbotMgr.GetNamedLocation(locationName, loc))
                    continue;

                uint32 const cap = GetAvMaxDefendersForNode(nodeId);
                if (getDefendersCount(Position(loc.coord_x, loc.coord_y, loc.coord_z, 0.0f), 35.0f, true) < cap)
                {
                    objectiveLocation = loc;
                    return true;
                }
            }

            // Hold Frostwolf Relief Hut / Towers (role 0) or forward Iceblood Garrison choke (role 1)
            char const* holdLocations[] =
            {
                (role == 0) ? "AV_EAST_FROSTWOLF_TOWER" : "AV_ICEBLOOD_GRAVEYARD",
                (role == 0) ? "AV_FROSTWOLF_RELIEF_HUT" : "AV_TOWERPOINT",
                "AV_FROSTWOLF_GRAVEYARD"
            };
            for (char const* locName : holdLocations)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation(locName, loc))
                {
                    objectiveLocation = loc;
                    return true;
                }
            }
        }

        // =========================================================================
        // ROLES 2-3 (~20%): Snowfall & Mine/War-Machine Specialists
        // =========================================================================
        if (role == 2 || role == 3)
        {
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
            bool const ownMineOwned = avBg && (avBg->GetMineOwner(BG_AV_COLDTOOTH_MINE_ID) == TEAM_INDEX_HORDE);
            bool const needOwnSupplies = avBg && ownMineOwned &&
                                         avBg->GetGroundAssaultState(TEAM_INDEX_HORDE) == GA_COLLECTING &&
                                         avBg->GetTeamQuestProgress(TEAM_INDEX_HORDE, 5) < avBg->GetTeamQuestQuota(5);
#else
            bool const ownMineOwned = bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_HORDE);
            bool const needOwnSupplies = false;
#endif

            // Role 2: Capture Coldtooth Mine -> harvest Coldtooth supply crates -> turn in at Quartermaster
            if (role == 2)
            {
                if (!ownMineOwned)
                {
                    if (Creature* neutralBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_NEUTRAL)))
                    {
                        if (neutralBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_NEUTRAL))
                        {
                            objectiveLocation = WorldLocation(neutralBoss->GetMapId(), neutralBoss->GetPosition());
                            return true;
                        }
                    }
                    if (Creature* allyBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_ALLIANCE)))
                    {
                        if (allyBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_ALLIANCE))
                        {
                            objectiveLocation = WorldLocation(allyBoss->GetMapId(), allyBoss->GetPosition());
                            return true;
                        }
                    }
                    Position const& bossWp = AV_COLDTOOTH_PATROL_WPS[3];
                    objectiveLocation = WorldLocation(mapId, bossWp.x, bossWp.y, bossWp.z, 0.0f);
                    return true;
                }

                if (needOwnSupplies)
                {
                    if (bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) >= 10 && CanBotCompleteMethod2Quest(bot, BG_AV_QUEST_COLDTOOTH_SUPPLIES_H))
                    {
                        objectiveLocation = WorldLocation(mapId, AV_POS_FROSTWOLF_QM.x, AV_POS_FROSTWOLF_QM.y, AV_POS_FROSTWOLF_QM.z, 0.0f);
                        return true;
                    }

                    if (GameObject* crate = FindNearbyAvMineCrate(ai, context, bot, avBg, 80.0f))
                    {
                        objectiveLocation = WorldLocation(crate->GetMapId(), crate->GetPositionX(), crate->GetPositionY(), crate->GetPositionZ(), 0.0f);
                        return true;
                    }

                    Position const& patrolWp = AV_COLDTOOTH_PATROL_WPS[urand(0, 3)];
                    objectiveLocation = WorldLocation(mapId, patrolWp.x, patrolWp.y, patrolWp.z, 0.0f);
                    return true;
                }
            }

            // Role 3 (or Role 2 once mine & supplies are complete): Contest & hold Snowfall GY
#ifndef MANGOSBOT_TWO
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#else
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#endif
            if (snowfallNotOwned)
            {
                if (WorldLocation snowfall; sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", snowfall))
                {
                    objectiveLocation = snowfall;
                    return true;
                }
            }

            if (role == 3 && !ownMineOwned)
            {
                Position const& bossWp = AV_COLDTOOTH_PATROL_WPS[3];
                objectiveLocation = WorldLocation(mapId, bossWp.x, bossWp.y, bossWp.z, 0.0f);
                return true;
            }
        }

        // =========================================================================
        // ROLES 4-9 (~60%, plus overflow from 2-3): Tier-by-Tier Front-to-Back Push
        // =========================================================================

        // Tier 4: Vanndar Stormpike ONLY once Stormpike Aid Station secured AND >= 3 Alliance bunkers destroyed
        if (enemyBaseGySecured && destroyedEnemyTowers >= 3)
        {
            if (Creature* pVanndar = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_BOSS_A, 0)))
            {
                objectiveLocation = WorldLocation(pVanndar->GetMapId(), pVanndar->GetPosition());
                return true;
            }
            if (WorldLocation vanndarFallback; sRandomPlayerbotMgr.GetNamedLocation("AV_STORMPIKE_AID_STATION", vanndarFallback))
            {
                objectiveLocation = vanndarFallback;
                return true;
            }
        }

        // Tier 1: Field of Strife + Snowfall + Stonehearth GY/Bunker + Captain Balinda (when >= 10 bots staging)
        {
#ifndef MANGOSBOT_TWO
            bool const sfNeedsContest = bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED);
            bool const shGyEnemy = bg->IsActiveEvent(BG_AV_NODES_STONEHEART_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODES_STONEHEART_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED);
            bool const shBunkerEnemy = bg->IsActiveEvent(BG_AV_NODES_STONEHEART_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#else
            bool const sfNeedsContest = bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                        bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_ALLY_CONTESTED);
            bool const shGyEnemy = bg->IsActiveEvent(BG_AV_NODE_GY_STONEHEARTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODE_GY_STONEHEARTH, BG_AV_NODE_STATUS_ALLY_CONTESTED);
            bool const shBunkerEnemy = bg->IsActiveEvent(BG_AV_NODE_STONEHEART_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#endif
            if (sfNeedsContest && (role == 4 || role == 5))
            {
                if (WorldLocation snowfall; sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", snowfall))
                {
                    objectiveLocation = snowfall;
                    return true;
                }
            }

            if ((role == 6 || role == 7) &&
                !bg->IsActiveEvent(BG_AV_NODE_CAPTAIN_DEAD_A, 0) &&
                (bg->GetStartTime() >= (uint32)(3 * MINUTE * IN_MILLISECONDS) || !shGyEnemy))
            {
                WorldLocation stonehearthStaging;
                if (sRandomPlayerbotMgr.GetNamedLocation("AV_STONEHEART_OUTPOST_WAITING_HORDE", stonehearthStaging))
                {
                    Creature* pBalinda = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_CAPTAIN_A, 0));
                    if (!pBalinda)
                    {
                        objectiveLocation = stonehearthStaging;
                        return true;
                    }
                    if (pBalinda->GetHealth() > 0)
                    {
                        uint32 const stagedCount = getDefendersCount(
                            Position(stonehearthStaging.coord_x, stonehearthStaging.coord_y, stonehearthStaging.coord_z, 0.0f),
                            30.0f, true);

                        if (stagedCount < 10 && !sServerFacade.IsInCombat(pBalinda))
                            objectiveLocation = stonehearthStaging;
                        else
                            objectiveLocation = WorldLocation(pBalinda->GetMapId(), pBalinda->GetPosition());

                        return true;
                    }
                }
            }

            if (shGyEnemy || shBunkerEnemy)
            {
                std::vector<WorldLocation> tier1;
                if (shGyEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_STONEHEART_GRAVEYARD", loc))
                        tier1.push_back(loc);
                }
                if (shBunkerEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_STONEHEART_BUNKER", loc))
                        tier1.push_back(loc);
                }
                if (!tier1.empty())
                {
                    objectiveLocation = tier1[role % tier1.size()];
                    return true;
                }
            }
        }

        // Tier 2: Icewing Bunker + Stormpike GY
        {
#ifndef MANGOSBOT_TWO
            bool const iwEnemy = bg->IsActiveEvent(BG_AV_NODES_ICEWING_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
            bool const spGyEnemy = bg->IsActiveEvent(BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED);
#else
            bool const iwEnemy = bg->IsActiveEvent(BG_AV_NODE_ICEWING_BUNKER, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
            bool const spGyEnemy = bg->IsActiveEvent(BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                   bg->IsActiveEvent(BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_ALLY_CONTESTED);
#endif
            if (iwEnemy || spGyEnemy)
            {
                std::vector<WorldLocation> tier2;
                if (spGyEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_STORMPIKE_GRAVEYARD", loc))
                        tier2.push_back(loc);
                }
                if (iwEnemy)
                {
                    if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_ICEWING_BUNKER", loc))
                        tier2.push_back(loc);
                }
                if (!tier2.empty())
                {
                    objectiveLocation = tier2[role % tier2.size()];
                    return true;
                }
            }
        }

        // Tier 3: Stormpike Aid Station + Dun Baldar North/South Bunkers
        {
#ifndef MANGOSBOT_TWO
            bool const aidEnemy = bg->IsActiveEvent(BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                  bg->IsActiveEvent(BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_ALLY_CONTESTED);
            bool const southEnemy = bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
            bool const northEnemy = bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#else
            bool const aidEnemy = bg->IsActiveEvent(BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_ALLY_OCCUPIED) ||
                                  bg->IsActiveEvent(BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_ALLY_CONTESTED);
            bool const southEnemy = bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
            bool const northEnemy = bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#endif
            std::vector<WorldLocation> tier3;
            if (aidEnemy)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_STORMPIKE_AID_STATION", loc))
                    tier3.push_back(loc);
            }
            if (southEnemy)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_DUNBALDAR_SOUTH", loc))
                    tier3.push_back(loc);
            }
            if (northEnemy)
            {
                if (WorldLocation loc; sRandomPlayerbotMgr.GetNamedLocation("AV_DUNBALDAR_NORTH", loc))
                    tier3.push_back(loc);
            }
            if (!tier3.empty())
            {
                objectiveLocation = tier3[role % tier3.size()];
                return true;
            }

            if (WorldLocation aid; sRandomPlayerbotMgr.GetNamedLocation("AV_STORMPIKE_AID_STATION", aid))
            {
                objectiveLocation = aid;
                return true;
            }
        }

        return false;
    }

    // Legacy upstream behavior (AvEpicTactics = 0)
    // End Boss
#ifndef MANGOSBOT_TWO
    if (bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODES_ICEWING_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODES_STONEHEART_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        !bg->IsActiveEvent(BG_AV_NODES_FIRSTAID_STATION, BG_AV_NODE_STATUS_ALLY_OCCUPIED))
#else
    if (bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_SOUTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODE_ICEWING_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        bg->IsActiveEvent(BG_AV_NODE_STONEHEART_BUNKER, BG_AV_NODE_STATUS_HORDE_OCCUPIED) &&
        !bg->IsActiveEvent(BG_AV_NODE_GY_DUN_BALDAR, BG_AV_NODE_STATUS_ALLY_OCCUPIED))
#endif
    {
        if (Creature* pVanndar = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_BOSS_A, 0)))
        {
            objectiveLocation = WorldLocation(pVanndar->GetMapId(), pVanndar->GetPosition());
            return true;
        }
        if (WorldLocation vanndarFallback; sRandomPlayerbotMgr.GetNamedLocation("AV_STORMPIKE_AID_STATION", vanndarFallback))
        {
            objectiveLocation = vanndarFallback;
            return true;
        }
    }

    bool strifeTime = bg->GetStartTime() < (uint32)(10 * MINUTE * IN_MILLISECONDS);
    uint32 role = context->GetValue<uint32>("bg role")->Get();
    bool supporter = role < (uint32)(strifeTime ? 4 : 2); // first bunker strike team

    // Only go to Snowfall Graveyard if already close to it.
#ifndef MANGOSBOT_TWO
    if (supporter && (bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_ALLY_CONTESTED) || bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED) || bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED)))
    {
#else
    if (supporter && (bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_ALLY_CONTESTED) || bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_ALLY_OCCUPIED) || bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_NEUTRAL_OCCUPIED)))
    {
#endif
        if (WorldLocation snowfallGraveyard; sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", snowfallGraveyard))
        {
            if (WorldPosition(bot).IsWithinDist(WorldPosition(snowfallGraveyard), VISIBILITY_DISTANCE_LARGE))
            {
                objectiveLocation = snowfallGraveyard;
                return true;
            }
        }
    }

    // Balinda
    if (!supporter && !bg->IsActiveEvent(BG_AV_NODE_CAPTAIN_DEAD_A, 0))
    {
        WorldLocation stoneheartOutpost;
        if (sRandomPlayerbotMgr.GetNamedLocation("AV_STONEHEART_OUTPOST_WAITING_HORDE", stoneheartOutpost))
        {
            Creature* pBalinda = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_CAPTAIN_A, 0));
            if (!pBalinda)
            {
                objectiveLocation = stoneheartOutpost;
                return true;
            }
            if (pBalinda->GetHealth() > 0)
            {
                uint32 attackCount = getDefendersCount(Position(stoneheartOutpost.coord_x, stoneheartOutpost.coord_y, stoneheartOutpost.coord_z, stoneheartOutpost.orientation), 10.0f, false);

                // Prepare to attack Captain
                if (attackCount < 5 && !sServerFacade.IsInCombat(pBalinda))
                {
                    objectiveLocation = stoneheartOutpost;
                }
                else
                {
                    objectiveLocation = WorldLocation(pBalinda->GetMapId(), pBalinda->GetPosition());
                }

                return true;
            }
        }
    }

    // Chance to defend
    if (supporter)
    {
        std::vector<WorldLocation> objectiveLocations;

        for (auto const& [nodeId, nodeStatus, locationName] : AV_HordeDefendObjectives)
        {
            if (!bg->IsActiveEvent(nodeId, nodeStatus))
            {
                continue;
            }

            if (WorldLocation location; sRandomPlayerbotMgr.GetNamedLocation(locationName, location))
            {
                objectiveLocations.push_back(location);
            }
        }

        if (!objectiveLocations.empty())
        {
            objectiveLocation = objectiveLocations[urand(0, objectiveLocations.size() - 1)];
            return true;
        }
    }

    // Mine capture (need paths & script fix)
#ifndef MANGOSBOT_TWO
    if (!supporter && (bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_ALLIANCE) || bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_NEUTRAL)) &&
        !bg->IsActiveEvent(BG_AV_NODES_STORMPIKE_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED))
#else
    if (!supporter && (bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_ALLIANCE) || bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_NEUTRAL)) &&
        !bg->IsActiveEvent(BG_AV_NODE_GY_STORMPIKE, BG_AV_NODE_STATUS_ALLY_OCCUPIED))
#endif
    {
        if (Creature* neutralMineBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_NEUTRAL)))
        {
            if (bot->IsWithinDist(neutralMineBoss, VISIBILITY_DISTANCE_GIGANTIC) && neutralMineBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_NEUTRAL))
            {
                objectiveLocation = WorldLocation(neutralMineBoss->GetMapId(), neutralMineBoss->GetPosition());
                return true;
            }
        }

        if (Creature* allianceMineBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_ALLIANCE)))
        {
            if (bot->IsWithinDist(allianceMineBoss, VISIBILITY_DISTANCE_GIGANTIC) && allianceMineBoss->GetDeathState() != DEAD && bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_ALLIANCE))
            {
                objectiveLocation = WorldLocation(allianceMineBoss->GetMapId(), allianceMineBoss->GetPosition());
                return true;
            }
        }
    }

    // Block without condition
    {
        std::vector<WorldLocation> objectiveLocations;

        for (auto const& [nodeId, nodeStatus, locationName] : AV_HordeAttackObjectives)
        {
            if (!bg->IsActiveEvent(nodeId, nodeStatus))
            {
                continue;
            }

            // Split team to capture 2 towers at same time
#ifndef MANGOSBOT_TWO
            if (urand(0, 1) && nodeId == BG_AV_NODES_DUNBALDAR_SOUTH && bg->IsActiveEvent(BG_AV_NODES_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED))
#else
            if (urand(0, 1) && nodeId == BG_AV_NODE_DUNBALDAR_SOUTH && bg->IsActiveEvent(BG_AV_NODE_DUNBALDAR_NORTH, BG_AV_NODE_STATUS_ALLY_OCCUPIED))
#endif
                continue;

            if (WorldLocation location; sRandomPlayerbotMgr.GetNamedLocation(locationName, location))
            {
                objectiveLocations.push_back(location);
            }
        }

        if (!objectiveLocations.empty())
        {
            objectiveLocation = objectiveLocations[urand(0, objectiveLocations.size() - 1)];
            return true;
        }
    }

    return false;
}

std::vector<uint32> const FlagEntries =
{
    BG_AV_GO_BANNER_ALLIANCE,
    BG_AV_GO_BANNER_ALLIANCE_CONT,
    BG_AV_GO_BANNER_HORDE,
    BG_AV_GO_BANNER_HORDE_CONT,
    BG_AV_GO_GY_BANNER_ALLIANCE,
    BG_AV_GO_GY_BANNER_ALLIANCE_CONT,
    BG_AV_GO_GY_BANNER_HORDE,
    BG_AV_GO_GY_BANNER_HORDE_CONT,
    BG_AV_GO_GY_BANNER_SNOWFALL,
};

bool BGTactics::CheckFlagAv()
{
    BattleGround* bg = bot->GetBattleGround();
    if (!bg)
    {
        return false;
    }

    BattleGroundTypeId bgType = bg->GetTypeId();
#ifdef MANGOSBOT_TWO
    if (bgType == BATTLEGROUND_RB)
        bgType = bg->GetTypeId(true);
#endif

    if (bgType != BATTLEGROUND_AV)
    {
        return false;
    }

    for (auto closeGameObjectGuid : (*context->GetValue<std::list<ObjectGuid>>("closest game objects static los")).Get())
    {
        GameObject* go = ai->GetGameObject(closeGameObjectGuid);
        if (!go)
            continue;

        std::vector<uint32>::const_iterator f = std::find(FlagEntries.begin(), FlagEntries.end(), go->GetEntry());
        if (f == FlagEntries.end())
            continue;

        if (!sServerFacade.isSpawned(go) || go->IsInUse() || go->GetGoState() != GO_STATE_READY)
            continue;

        if (!bot->CanInteract(go))
            continue;

        if (!bot->IsWithinDistInMap(go, INTERACTION_DISTANCE))
            continue;

        if (bot->IsMounted())
            bot->RemoveSpellsCausingAura(SPELL_AURA_MOUNTED);

        if (bot->IsInDisallowedMountForm())
            bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

        // cast banner spell
        ai->StopMoving();

        SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(SPELL_CAPTURE_BANNER);
        if (!spellInfo)
            return false;

        Spell* spell = new Spell(bot, spellInfo, false);
        spell->m_targets.setGOTarget(go);
        spell->SpellStart(&spell->m_targets);
        ai->WaitForSpellCast(spell);

        resetObjective();

        return true;
    }

    return false;
}

// =============================================================================
// Epic AV OOC Triggers (100% read-only & SenseThreads-safe!)
// =============================================================================

bool AvLootInsigniaTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    return FindAvInsigniaTarget(ai, context, bot, avBg).IsValid();
}

bool AvLootMineCrateTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    time_t const now = time(nullptr);
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av loot mine", 0) > now)
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    uint32 const role = context->GetValue<uint32>("bg role")->Get();
    float const scanRange = (role == 2 || role == 3) ? AV_MINE_CRATE_SCAN_RANGE : 18.0f;
    return FindNearbyAvMineCrate(ai, context, bot, avBg, scanRange) != nullptr;
}

bool AvTurnInTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    time_t const now = time(nullptr);
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av turnin", 0) > now)
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    return FindAvTurnInCandidate(bot, avBg, true).IsValid();
}

bool AvRecallTrinketTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics || !sPlayerbotAIConfig.avAllowTrinketRecall)
        return false;

    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    time_t const now = time(nullptr);
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av recall trinket", 0) > now)
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    uint8 spellIndex = 0;
    if (!FindReadyAvRecallTrinket(bot, spellIndex))
        return false;

    return EvaluateAvRecallReason(bot, avBg) != AvRecallReason::NONE;
}

bool AvElementalRitualHoldTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

    if (!bot->IsNonMeleeSpellCasted(true))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
    if (avBg->GetElementalState(teamIdx) != ELEM_RITUAL_READY)
        return false;

    float rx = 0.0f, ry = 0.0f, rz = 0.0f;
    GameObject* altarGo = nullptr;
    if (!GetAvElementalRitualLocation(bot, avBg, teamIdx, rx, ry, rz, altarGo))
        return false;

    float const channelRange = altarGo ? (altarGo->GetInteractionDistance() + 5.0f) : 10.0f;
    return IsPlayerChannelingAvAltar(bot, rx, ry, channelRange);
#else
    return false;
#endif
}

bool AvElementalRitualTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    float rx = 0.0f, ry = 0.0f, rz = 0.0f;
    GameObject* altarGo = nullptr;
    uint32 screenSlot = 0;
    AvRitualRole const rRole = EvaluateAvSummoningRitualRole(bot, avBg, rx, ry, rz, altarGo, screenSlot);
    if (rRole != AvRitualRole::CLICKER)
        return false;

    // Farther clickers ride mounted via BGTactics waypoints; take direct high-priority control within 65y
    return sServerFacade.GetDistance2d(bot, rx, ry) <= AV_ELEM_RITUAL_ACTION_RANGE;
#else
    return false;
#endif
}

bool AvElementalEngageTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    return FindAvElementalHostileTarget(ai, bot, avBg) != nullptr;
#else
    return false;
#endif
}

// =============================================================================
// Epic AV OOC Actions (Apply/Execute thread only)
// =============================================================================

bool AvLootInsigniaAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    AvInsigniaTarget target = FindAvInsigniaTarget(ai, context, bot, avBg);
    if (!target.IsValid())
    {
        SET_AI_VALUE2(time_t, "manual time", "av loot insignia", time(nullptr) + AV_INSIGNIA_COOLDOWN_SEC);
        return false;
    }

    time_t const now = time(nullptr);
    std::string const ignoreKey = "av ignore insignia " + std::to_string(target.guid.GetRawValue());

    if (!bot->IsWithinDist3d(target.x, target.y, target.z, INTERACTION_DISTANCE))
    {
        if (!MoveTo(bot->GetMapId(), target.x, target.y, target.z))
        {
            SET_AI_VALUE2(time_t, "manual time", ignoreKey, now + AV_INSIGNIA_IGNORE_SEC);
            SET_AI_VALUE2(time_t, "manual time", "av loot insignia", now + AV_INSIGNIA_COOLDOWN_SEC);
            return false;
        }
        return true;
    }

    if (bot->IsMounted())
        ai->Unmount();

    if (bot->IsShapeShifted())
        bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

    ai->StopMoving();

    WorldObject const* faceObj = target.deadPlayer ? static_cast<WorldObject const*>(target.deadPlayer)
                                                   : static_cast<WorldObject const*>(target.corpse);
    if (faceObj)
        sServerFacade.SetFacingTo(bot, const_cast<WorldObject*>(faceObj));

    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(AV_SPELL_REMOVE_INSIGNIA);
    if (!spellInfo)
    {
        SET_AI_VALUE2(time_t, "manual time", ignoreKey, now + AV_INSIGNIA_IGNORE_SEC);
        SET_AI_VALUE2(time_t, "manual time", "av loot insignia", now + AV_INSIGNIA_COOLDOWN_SEC);
        return false;
    }

    Spell* spell = new Spell(bot, spellInfo, TRIGGERED_NONE);
    if (target.deadPlayer)
    {
        spell->m_targets.setUnitTarget(target.deadPlayer);
    }
    else
    {
        spell->m_targets.setCorpseTarget(target.corpse);
        spell->m_targets.m_targetMask = TARGET_FLAG_CORPSE_ENEMY;
    }

    SpellCastResult const res = spell->SpellStart(&spell->m_targets);
    SET_AI_VALUE2(time_t, "manual time", ignoreKey, now + AV_INSIGNIA_IGNORE_SEC);
    SET_AI_VALUE2(time_t, "manual time", "av loot insignia", now + AV_INSIGNIA_COOLDOWN_SEC);

    if (res == SPELL_CAST_OK)
    {
        ai->WaitForSpellCast(spell);
        return true;
    }

    return false;
}

bool AvLootMineCrateAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    time_t const now = time(nullptr);
    uint32 const role = context->GetValue<uint32>("bg role")->Get();
    float const scanRange = (role == 2 || role == 3) ? AV_MINE_CRATE_SCAN_RANGE : 18.0f;

    GameObject* crate = FindNearbyAvMineCrate(ai, context, bot, avBg, scanRange);
    if (!crate)
    {
        SET_AI_VALUE2(time_t, "manual time", "av loot mine", now + AV_MINE_LOOT_COOLDOWN_SEC);
        return false;
    }

    if (!bot->IsWithinDistInMap(crate, INTERACTION_DISTANCE))
    {
        if (!MoveTo(crate->GetMapId(), crate->GetPositionX(), crate->GetPositionY(), crate->GetPositionZ()))
        {
            SET_AI_VALUE2(time_t, "manual time", "av loot mine", now + 6);
            return false;
        }
        return true;
    }

    if (bot->IsMounted())
        ai->Unmount();

    if (bot->IsShapeShifted())
        bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

    ai->StopMoving();
    sServerFacade.SetFacingTo(bot, crate);

    if (SpellEntry const* lockSpell = crate->GetSpellForLock(bot))
    {
        Spell* spell = new Spell(bot, lockSpell, TRIGGERED_NONE);
        spell->m_targets.setGOTarget(crate);
        SpellCastResult const res = spell->SpellStart(&spell->m_targets);
        SET_AI_VALUE2(time_t, "manual time", "av loot mine", now + AV_MINE_LOOT_COOLDOWN_SEC);
        if (res != SPELL_CAST_OK)
            return false;

        ai->WaitForSpellCast(spell);
    }
    else
    {
        WorldPacket data(CMSG_GAMEOBJ_USE, 8);
        data << crate->GetObjectGuid();
        data.rpos(0);
        bot->GetSession()->HandleGameObjectUseOpcode(data);

        SET_AI_VALUE2(time_t, "manual time", "av loot mine", now + AV_MINE_LOOT_COOLDOWN_SEC);
    }

    // If bot is at or reaching a full load (>= 9 before/after crate loot), clear bg objective so next tick heads back to Quartermaster
    if (bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) >= 9 || bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) >= 9)
    {
        ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
        ai::PositionEntry pos = posMap["bg objective"];
        pos.Reset();
        posMap["bg objective"] = pos;
    }

    return true;
}

bool AvTurnInAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    time_t const now = time(nullptr);
    AvTurnInCandidate turnIn = FindAvTurnInCandidate(bot, avBg, true);
    if (!turnIn.IsValid())
    {
        SET_AI_VALUE2(time_t, "manual time", "av turnin", now + AV_TURNIN_COOLDOWN_SEC);
        return false;
    }

    Creature* npc = nullptr;
    if (!turnIn.npcGuid.IsEmpty())
        npc = bot->GetMap()->GetCreature(turnIn.npcGuid);
    if (!npc)
        npc = FindNearestAliveCreatureByEntry(bot, turnIn.npcEntry, 150.0f);

    if (!npc)
    {
        // Walk toward static base anchor if NPC is slightly outside current visibility range
        if (sServerFacade.GetDistance2d(bot, turnIn.npcPos.x, turnIn.npcPos.y) > 25.0f)
        {
            if (MoveTo(bot->GetMapId(), turnIn.npcPos.x, turnIn.npcPos.y, turnIn.npcPos.z))
                return true;
        }
        SET_AI_VALUE2(time_t, "manual time", "av turnin", now + AV_TURNIN_RETRY_FAIL_SEC);
        return false;
    }

    if (!bot->IsWithinDistInMap(npc, INTERACTION_DISTANCE))
    {
        if (!MoveTo(npc->GetMapId(), npc->GetPositionX(), npc->GetPositionY(), npc->GetPositionZ()))
        {
            SET_AI_VALUE2(time_t, "manual time", "av turnin", now + AV_TURNIN_RETRY_FAIL_SEC);
            return false;
        }
        return true;
    }

    if (bot->IsMounted())
        ai->Unmount();

    ai->StopMoving();
    sServerFacade.SetFacingTo(bot, npc);

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    // Phase 2: Direct escort launch gossip when ELEM_ESCORT_READY
    if (turnIn.isGossipLaunch)
    {
        bool const launched = SendAvElementalLaunchGossip(bot, npc);
        SET_AI_VALUE2(time_t, "manual time", "av turnin", now + (launched ? AV_TURNIN_COOLDOWN_SEC : AV_TURNIN_RETRY_FAIL_SEC));
        if (launched)
        {
            ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
            ai::PositionEntry pos = posMap["bg objective"];
            pos.Reset();
            posMap["bg objective"] = pos;

            sLog.outDetail("AV Elemental Launch: Bot <%s> (%s) clicked escort launch gossip on NPC %u",
                bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", npc->GetEntry());
            return true;
        }
        return false;
    }
#endif

    uint32 completedCount = 0;
    for (uint32 iter = 0; iter < 5; ++iter)
    {
        AvTurnInCandidate cur = (iter == 0) ? turnIn : FindAvTurnInCandidate(bot, avBg, true);
        if (!cur.IsValid() || cur.isGossipLaunch || cur.npcEntry != npc->GetEntry())
            break;

        Quest const* quest = sObjectMgr.GetQuestTemplate(cur.questId);
        if (!quest)
            break;

        uint32 const countBefore = bot->GetItemCount(cur.itemId);
        if (countBefore < cur.itemCountReq)
            break;

        // Method = 2 quests (7223/7224, 5892/6982/5893/6985) must be accepted before CMSG_QUESTGIVER_CHOOSE_REWARD
        if (!quest->IsAutoComplete())
        {
            if (bot->GetQuestStatus(cur.questId) == QUEST_STATUS_NONE)
            {
                WorldPacket acceptPkt(CMSG_QUESTGIVER_ACCEPT_QUEST, 8 + 4);
                acceptPkt << npc->GetObjectGuid() << uint32(cur.questId);
                acceptPkt.rpos(0);
                bot->GetSession()->HandleQuestgiverAcceptQuestOpcode(acceptPkt);
            }

            if (bot->GetQuestStatus(cur.questId) == QUEST_STATUS_INCOMPLETE && bot->CanCompleteQuest(cur.questId))
                bot->CompleteQuest(cur.questId);
        }

        WorldPacket rewardPkt(CMSG_QUESTGIVER_CHOOSE_REWARD, 8 + 4 + 4);
        rewardPkt << npc->GetObjectGuid() << uint32(cur.questId) << uint32(0);
        rewardPkt.rpos(0);
        bot->GetSession()->HandleQuestgiverChooseRewardOpcode(rewardPkt);

        uint32 const countAfter = bot->GetItemCount(cur.itemId);
        if (countAfter >= countBefore)
            break;

        ++completedCount;
        sLog.outDetail("AV TurnIn: Bot <%s> (%s) turned in quest %u (item %u: %u -> %u) at NPC %u",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H",
            cur.questId, cur.itemId, countBefore, countAfter, npc->GetEntry());
    }

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    // If our Crystal/Blood turn-in just flipped Elemental state to ELEM_ESCORT_READY, launch escort immediately!
    if ((npc->GetEntry() == AV_NPC_RENFERAL || npc->GetEntry() == AV_NPC_THURLOGA) &&
        avBg->GetElementalState(GetTeamIndexByTeamId(bot->GetTeam())) == ELEM_ESCORT_READY)
    {
        if (SendAvElementalLaunchGossip(bot, npc))
        {
            ++completedCount;
            sLog.outDetail("AV Elemental Launch: Bot <%s> (%s) launched escort immediately after turn-in at NPC %u",
                bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", npc->GetEntry());
        }
    }
#endif

    if (completedCount > 0)
    {
        SET_AI_VALUE2(time_t, "manual time", "av turnin", now + AV_TURNIN_COOLDOWN_SEC);

        // Reset objective so war-chest-returning bots immediately return to the battlefield
        ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
        ai::PositionEntry pos = posMap["bg objective"];
        pos.Reset();
        posMap["bg objective"] = pos;
        return true;
    }

    SET_AI_VALUE2(time_t, "manual time", "av turnin", now + AV_TURNIN_RETRY_FAIL_SEC);
    return false;
}

bool AvRecallTrinketAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !sPlayerbotAIConfig.avAllowTrinketRecall)
        return false;

    if (!bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    time_t const now = time(nullptr);
    AvRecallReason const reason = EvaluateAvRecallReason(bot, avBg);
    if (reason == AvRecallReason::NONE)
    {
        SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + 10);
        return false;
    }

    uint8 spellIndex = 0;
    Item* trinket = FindReadyAvRecallTrinket(bot, spellIndex);
    if (!trinket)
    {
        SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + AV_RECALL_COOLDOWN_SEC);
        return false;
    }

    // Enforce global BG-wide cap of 8 simultaneous emergency recallers (serial Execute thread)
    if (reason == AvRecallReason::EMERGENCY_BASE_DEFENSE)
    {
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        if (!TryConsumeEmergencyRecallSlot(avBg->GetInstanceId(), teamIdx))
        {
            SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + 15);
            return false;
        }
    }

    // HandleUseItemOpcode requires INVTYPE_TRINKET to be equipped before use
    if (!trinket->IsEquipped())
    {
        uint16 dest = 0;
        if (bot->CanEquipItem(EQUIPMENT_SLOT_TRINKET2, dest, trinket, true) != EQUIP_ERR_OK)
        {
            SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + AV_RECALL_COOLDOWN_SEC);
            return false;
        }

        bot->SwapItem(trinket->GetPos(), dest);
        trinket = bot->GetItemByPos(dest);
        if (!trinket)
        {
            SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + AV_RECALL_COOLDOWN_SEC);
            return false;
        }

        // If equipping imposed a 30s equip cooldown, wait cleanly and recall once ready
        ItemPrototype const* proto = trinket->GetProto();
        uint32 const spellId = proto->Spells[spellIndex].SpellId;
        if (!bot->IsSpellReady(spellId, proto))
        {
            SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + 31);
            return true;
        }
    }

    if (bot->IsMounted())
        ai->Unmount();

    if (bot->IsShapeShifted())
        bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

    ai->StopMoving();

    WorldPacket usePkt(CMSG_USE_ITEM, 1 + 1 + 1 + 2);
    usePkt << uint8(trinket->GetBagSlot()) << uint8(trinket->GetSlot()) << uint8(spellIndex) << uint16(TARGET_FLAG_SELF);
    usePkt.rpos(0);
    bot->GetSession()->HandleUseItemOpcode(usePkt);

    SET_AI_VALUE2(time_t, "manual time", "av recall trinket", now + AV_RECALL_COOLDOWN_SEC);

    // Clear objective so upon arriving at home base bot immediately defends or turns in
    ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
    ai::PositionEntry pos = posMap["bg objective"];
    pos.Reset();
    posMap["bg objective"] = pos;

    if (Spell* curSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        ai->WaitForSpellCast(curSpell);

    sLog.outDetail("AV Recall: Bot <%s> (%s) using insignia %u (reason=%u)",
        bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H",
        trinket->GetEntry(), static_cast<uint32>(reason));

    return true;
}

bool AvElementalRitualHoldAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot->IsNonMeleeSpellCasted(true))
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg || avBg->GetElementalState(GetTeamIndexByTeamId(bot->GetTeam())) != ELEM_RITUAL_READY)
        return false;

    // Hold summoning channel undisturbed until all 10 clickers complete the ritual or combat interrupts
    SetDuration(1000);
    return true;
#else
    return false;
#endif
}

bool AvElementalRitualAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    float rx = 0.0f, ry = 0.0f, rz = 0.0f;
    GameObject* altarGo = nullptr;
    uint32 screenSlot = 0;
    AvRitualRole const rRole = EvaluateAvSummoningRitualRole(bot, avBg, rx, ry, rz, altarGo, screenSlot);

    if (rRole == AvRitualRole::HOLD_CHANNEL)
    {
        SetDuration(1000);
        return true;
    }

    if (rRole != AvRitualRole::CLICKER)
        return false;

    if (!altarGo || !altarGo->IsSpawned())
    {
        if (sServerFacade.GetDistance2d(bot, rx, ry) > 6.0f)
        {
            if (MoveTo(bot->GetMapId(), rx, ry, rz))
                return true;
        }
        SetDuration(1000);
        return true;
    }

    float const clickRange = std::min(AV_ELEM_RITUAL_CLICK_RANGE, altarGo->GetInteractionDistance());
    if (!altarGo->IsWithinDistInMap(bot, clickRange))
    {
        if (!MoveTo(altarGo->GetMapId(), altarGo->GetPositionX(), altarGo->GetPositionY(), altarGo->GetPositionZ()))
        {
            SetDuration(1000);
            return false;
        }
        return true;
    }

    if (bot->IsMoving())
    {
        ai->StopMoving();
        bot->StopMoving();
    }

    if (bot->IsMounted())
        ai->Unmount();

    if (bot->IsShapeShifted())
        bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

    sServerFacade.SetFacingTo(bot, altarGo);

    if (altarGo->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_IN_USE) ||
        altarGo->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_NO_INTERACT) ||
        altarGo->GetSpellForLock(bot) ||
        !altarGo->CanUseNow(bot))
    {
        SetDuration(1500);
        return false;
    }

    WorldPacket data(CMSG_GAMEOBJ_USE, 8);
    data << altarGo->GetObjectGuid();
    data.rpos(0);
    bot->GetSession()->HandleGameObjectUseOpcode(data);

    SetDuration(2000);
    sLog.outDetail("AV Elemental Ritual: Bot <%s> (%s) channeling altar %u",
        bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", altarGo->GetEntry());
    return true;
#else
    return false;
#endif
}

bool AvElementalEngageAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    Creature* target = FindAvElementalHostileTarget(ai, bot, avBg);
    if (!target)
        return false;

    if (Attack(bot, target))
    {
        SET_AI_VALUE(ObjectGuid, "attack target", target->GetObjectGuid());
        ai->StopMoving();
        return true;
    }
#endif
    return false;
}
