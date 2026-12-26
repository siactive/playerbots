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
#include <mutex>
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
    constexpr uint32 AV_ITEM_TRAINING_COLLAR    = 17689;
    constexpr uint32 AV_ITEM_FROSTWOLF_MUZZLE   = 17626;
    constexpr uint32 AV_ITEM_SP_ATTACK_ORDERS   = 17353;
    constexpr uint32 AV_ITEM_FW_ATTACK_ORDERS   = 17442;
    // Phase 4 Patch 1.5 Racial Trophies & Skull of Korrak
    constexpr uint32 AV_ITEM_TROPHY_NE_HEAD     = 18142;
    constexpr uint32 AV_ITEM_TROPHY_GNOME_HAIR  = 18143;
    constexpr uint32 AV_ITEM_TROPHY_HUMAN_BONE  = 18144;
    constexpr uint32 AV_ITEM_TROPHY_TAUREN_HOOF = 18145;
    constexpr uint32 AV_ITEM_TROPHY_TROLL_MOJO  = 18146;
    constexpr uint32 AV_ITEM_TROPHY_UNDEAD_HRT  = 18147;
    constexpr uint32 AV_ITEM_SKULL_OF_KORRAK    = 18148;
    constexpr uint32 AV_ITEM_TROPHY_DWARF_SPINE = 18206;
    constexpr uint32 AV_ITEM_TROPHY_ORC_TOOTH   = 18207;

    // Phase 3 War-Machine quests & tame auras (SPELL_AURA_DUMMY 600s)
    constexpr uint32 AV_QUEST_BEGIN_ATTACK_A    = 6846;
    constexpr uint32 AV_QUEST_LAUNCH_ATTACK_H   = 6901;
    constexpr uint32 AV_AURA_RAM_TAMED          = 21863;
    constexpr uint32 AV_AURA_WOLF_TAMED         = 21827;

    // AV turn-in & war-machine NPC entries
    constexpr uint32 AV_NPC_MURGOT_DEEPFORGE    = 13257;
    constexpr uint32 AV_NPC_SMITH_REGZAR        = 13176;
    constexpr uint32 AV_NPC_RENFERAL            = 13442;
    constexpr uint32 AV_NPC_THURLOGA            = 13236;
    constexpr uint32 AV_NPC_STORMPIKE_QM        = 12096;
    constexpr uint32 AV_NPC_FROSTWOLF_QM        = 12097;
    constexpr uint32 AV_NPC_RAM_COMMANDER       = 13577;
    constexpr uint32 AV_NPC_WOLF_COMMANDER      = 13441;
    constexpr uint32 AV_NPC_SP_STABLE_MASTER    = 13617;
    constexpr uint32 AV_NPC_FW_STABLE_MASTER    = 13616;
    constexpr uint32 AV_NPC_ALTERAC_RAM         = 10990;
    constexpr uint32 AV_NPC_FROSTWOLF           = 10981;
    constexpr uint32 AV_NPC_TERAVAINE           = 13446;
    constexpr uint32 AV_NPC_GARRICK             = 13449;
    constexpr uint32 AV_NPC_WC_SLIDORE          = 13438;
    constexpr uint32 AV_NPC_WC_VIPORE           = 13439;
    constexpr uint32 AV_NPC_WC_ICHMAN           = 13437;
    constexpr uint32 AV_NPC_WC_GUSE             = 13179;
    constexpr uint32 AV_NPC_WC_JEZTOR           = 13180;
    constexpr uint32 AV_NPC_WC_MULVERICK        = 13181;

    // Phase 4 Patch 1.5 NPCs (Korrak, Winterax, Mine Layers/Experts, Zinfizzlex & Shredders)
    constexpr uint32 AV_NPC_KORRAK              = 12159;
    constexpr uint32 AV_NPC_WINTERAX_BERSERKER  = 10984;
    constexpr uint32 AV_NPC_WINTERAX_WITCH_DOC  = 11679;
    constexpr uint32 AV_NPC_WINTERAX_AXE_THROW  = 12156;
    constexpr uint32 AV_NPC_WINTERAX_SHAD_HUNT  = 12157;
    constexpr uint32 AV_NPC_WINTERAX_MYSTIC     = 13956;
    constexpr uint32 AV_NPC_WINTERAX_WARRIOR    = 13957;
    constexpr uint32 AV_NPC_MINE_LAYER_A        = 13356;
    constexpr uint32 AV_NPC_MINE_LAYER_H        = 13357;
    constexpr uint32 AV_NPC_EXPLOSIVES_EXPERT_H = 13597;
    constexpr uint32 AV_NPC_EXPLOSIVES_EXPERT_A = 13598;
    constexpr uint32 AV_NPC_ZINFIZZLEX          = 13377;
    constexpr uint32 AV_NPC_NAJAK_HEXXEN        = 14185;
    constexpr uint32 AV_NPC_RAVAK_GRIMTOTEM     = 14186;
    constexpr uint32 AV_NPC_ATHRAMANIS          = 14187;
    constexpr uint32 AV_NPC_DIRK_SWINDLE        = 14188;
    constexpr uint32 AV_NPC_NOREG_STORMPIKE     = 13447;
    constexpr uint32 AV_NPC_YAZRA_BLOODSNARL    = 13448;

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
    Position const AV_POS_SP_STABLE_MASTER  = { 610.24f, -21.85f, 43.27f, 0.0f };
    Position const AV_POS_FW_STABLE_MASTER  = { -1244.96f, -638.00f, 52.64f, 0.0f };
    Position const AV_POS_TERAVAINE         = { -256.50f, -415.49f, 17.63f, 0.0f };
    Position const AV_POS_GARRICK           = { -499.53f, -204.61f, 57.45f, 0.0f };

    // Verified Phase 3 Wing Commander home-base & Spell Focus fallback coordinates (Map 30)
    Position const AV_POS_WC_HOME_ALLY[3] =
    {
        { 641.50f, -54.00f, 42.30f, 0.0f }, // Slidore
        { 644.50f, -49.50f, 42.80f, 0.0f }, // Vipore
        { 638.50f, -49.00f, 42.60f, 0.0f }  // Ichman
    };
    Position const AV_POS_WC_HOME_HORDE[3] =
    {
        { -1244.00f, -323.00f, 61.50f, 0.0f }, // Guse
        { -1247.50f, -320.00f, 62.00f, 0.0f }, // Jeztor
        { -1242.00f, -327.00f, 60.80f, 0.0f }  // Mulverick
    };
    Position const AV_POS_BEACON_FOCUS_ALLY[3] =
    {
        { -244.919f, -272.520f, 6.668f, 0.0f },  // Slidore
        { -273.738f, -342.925f, 6.669f, 0.0f },  // Vipore
        { -205.464f, -114.337f, 78.617f, 0.0f }  // Ichman (Snowfall)
    };
    Position const AV_POS_BEACON_FOCUS_HORDE[3] =
    {
        { -294.669f, -283.616f, 6.668f, 0.0f },  // Guse
        { -307.056f, -315.782f, 6.668f, 0.0f },  // Jeztor
        { -196.784f, -127.119f, 78.107f, 0.0f }  // Mulverick (Snowfall)
    };
    Position const AV_POS_RAM_PASTURE[3] =
    {
        { 517.3f, -297.7f, -9.5f, 0.0f },
        { 491.3f, -169.3f, 17.5f, 0.0f },
        { 460.6f, -192.4f, -4.1f, 0.0f }
    };
    Position const AV_POS_WOLF_PASTURE[3] =
    {
        { -1251.7f, -476.1f, 50.0f, 0.0f },
        { -1223.2f, -556.9f, 52.3f, 0.0f },
        { -1254.0f, -587.4f, 55.4f, 0.0f }
    };
    // Verified forward enemy mount hunting spawns (reachable without crossing deep fortress chokes)
    Position const AV_POS_HUNT_WOLVES_ALLY[3] =
    {
        { -558.5f, -198.8f, 58.2f, 0.0f },
        { -558.2f, -490.6f, 77.7f, 0.0f },
        { -843.4f, -307.4f, 54.6f, 0.0f }
    };
    Position const AV_POS_HUNT_RAMS_HORDE[3] =
    {
        {  -62.4f, -186.8f, 21.4f, 0.0f },
        { -120.1f, -381.8f, 12.8f, 0.0f },
        {  105.5f, -328.9f, 38.7f, 0.0f }
    };

    // Verified Map 30 Field of Strife Elemental Summoning Circle fallback coordinates
    Position const AV_POS_RITUAL_ALLIANCE   = { -206.645f, -264.661f, 6.668f, 0.0f };
    Position const AV_POS_RITUAL_HORDE      = { -360.257f, -299.908f, 9.757f, 0.0f };

    // Phase 4 Patch 1.5 Korrak Snowfall staging (verified BattleBotPath waypoints), Zinfizzlex & Bounty Hunter coords
    Position const AV_POS_KORRAK_FALLBACK     = { -207.50f, -120.50f, 78.65f, 0.0f };
    Position const AV_POS_KORRAK_STAGE_A      = { -164.039f, -186.720f, 36.931f, 0.0f };
    Position const AV_POS_KORRAK_STAGE_H      = { -274.446f, -97.128f, 40.378f, 0.0f };
    Position const AV_POS_ZINFIZZLEX_FALLBACK = { -154.95f, -220.11f, 16.62f, 0.0f };
    Position const AV_POS_NAJAK_HEXXEN        = { -1271.2f, -335.6f, 62.4f, 0.0f };
    Position const AV_POS_RAVAK_GRIMTOTEM     = { -1268.6f, -332.7f, 62.7f, 0.0f };
    Position const AV_POS_YAZRA_BLOODSNARL    = { -1212.1f, -261.8f, 73.4f, 0.0f };
    Position const AV_POS_ATHRAMANIS          = { 648.4f, -65.2f, 41.7f, 0.0f };
    Position const AV_POS_DIRK_SWINDLE        = { 648.2f, -67.9f, 41.7f, 0.0f };
    Position const AV_POS_NOREG_STORMPIKE     = { 596.7f, -83.1f, 39.0f, 0.0f };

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

    // Phase 3 War-Machine (Wing Commanders, Beacons, Cavalry Taming/Charge, Ground Assault) tuning
    constexpr float  AV_WC_RESCUE_SCAN_RANGE       = 45.0f;
    constexpr float  AV_WC_RESCUE_COMBAT_RANGE     = 25.0f;
    constexpr float  AV_WC_RESCUE_PROACTIVE_RANGE  = 320.0f;
    constexpr float  AV_WC_RESCUE_Z_TOLERANCE      = 6.0f;
    constexpr uint32 AV_WC_RESCUE_SQUAD_COUNT      = 5;
    constexpr float  AV_WC_ESCORT_RALLY_RANGE      = 180.0f;
    constexpr uint32 AV_WC_ESCORT_COUNT            = 4;
    constexpr uint32 AV_WC_ESCORT_HEALERS          = 2;
    constexpr float  AV_BEACON_PLANT_ACTION_RANGE  = 55.0f;
    constexpr float  AV_BEACON_PLANT_DIST          = 10.0f;
    constexpr float  AV_BEACON_DEFEND_RALLY_RANGE  = 350.0f;
    constexpr uint32 AV_BEACON_DEFEND_COUNT        = 4;
    constexpr float  AV_BEACON_DISARM_SCAN_RANGE   = 60.0f;
    constexpr uint32 AV_CAV_TAME_COUNT             = 3;
    constexpr uint32 AV_CAV_HIDE_HUNTER_COUNT      = 4;
    constexpr float  AV_CAV_TAME_SCAN_RANGE        = 65.0f;
    constexpr float  AV_CAV_TAME_USE_RANGE         = 8.0f;
    constexpr uint32 AV_MINE_CAPTURE_SQUAD_COUNT   = 4;
    constexpr uint32 AV_MINE_HARVESTER_COUNT       = 2;
    constexpr float  AV_CAV_PUSH_RALLY_RANGE       = 500.0f;
    constexpr uint32 AV_CAV_PUSH_COUNT             = 6;
    constexpr float  AV_GA_PUSH_RALLY_RANGE        = 500.0f;
    constexpr uint32 AV_GA_PUSH_COUNT              = 6;
    constexpr float  AV_MOUNT_HUNT_ENGAGE_RANGE    = 30.0f;

    // Phase 4 Patch 1.5 tuning (Korrak strike squad, Mine Layers, Shredders)
    constexpr uint32 AV_KORRAK_STRIKE_COUNT        = 8;
    constexpr uint32 AV_KORRAK_STRIKE_TANKS        = 1;
    constexpr uint32 AV_KORRAK_STRIKE_HEALERS      = 2;
    constexpr float  AV_KORRAK_STRIKE_RALLY_RANGE  = 450.0f;
    constexpr uint32 AV_KORRAK_STAGE_MIN_ALLIES    = 5;
    constexpr float  AV_KORRAK_ENGAGE_RANGE        = 40.0f;
    constexpr float  AV_WINTERAX_ENGAGE_RANGE      = 30.0f;
    constexpr float  AV_MINE_LAYER_SPEC_RANGE      = 35.0f;
    constexpr float  AV_MINE_LAYER_OPP_RANGE       = 20.0f;
    constexpr float  AV_SHREDDER_RUNNER_RANGE      = 400.0f;
    constexpr float  AV_SHREDDER_ENGAGE_RANGE      = 40.0f;
    constexpr float  AV_SHREDDER_PUSH_RALLY_RANGE  = 450.0f;
    constexpr uint32 AV_SHREDDER_PUSH_COUNT        = 4;

    bool IsValidAvCoord(float x, float y, float z)
    {
        return (x != 0.0f || y != 0.0f || z != 0.0f) && MaNGOS::IsValidMapCoord(x, y, z);
    }

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    bool IsAvWinteraxTrollEntry(uint32 entry)
    {
        switch (entry)
        {
            case AV_NPC_WINTERAX_BERSERKER:
            case AV_NPC_WINTERAX_WITCH_DOC:
            case AV_NPC_WINTERAX_AXE_THROW:
            case AV_NPC_WINTERAX_SHAD_HUNT:
            case AV_NPC_WINTERAX_MYSTIC:
            case AV_NPC_WINTERAX_WARRIOR:
                return true;
            default:
                return false;
        }
    }

    bool IsEnemyAvMineLayerEntry(Team myTeam, uint32 entry)
    {
        if (myTeam == ALLIANCE)
            return entry == AV_NPC_MINE_LAYER_H || entry == AV_NPC_EXPLOSIVES_EXPERT_H;
        return entry == AV_NPC_MINE_LAYER_A || entry == AV_NPC_EXPLOSIVES_EXPERT_A;
    }

    bool IsAvKorrakAlive(Player const* bot, BattleGroundAV const* avBg)
    {
        if (!bot || !avBg || !avBg->IsKorrakEnabled())
            return false;

        ObjectGuid const guid = avBg->GetKorrakGuid();
        if (guid.IsEmpty())
            return false;

        if (Creature const* korrak = bot->GetMap()->GetCreature(guid))
            return korrak->IsInWorld() && sServerFacade.IsAlive(const_cast<Creature*>(korrak));

        return true;
    }

    bool GetAvKorrakLocation(Player const* bot, BattleGroundAV const* avBg, float& x, float& y, float& z)
    {
        x = y = z = 0.0f;
        if (!bot || !avBg)
            return false;

        avBg->GetKorrakPos(x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        ObjectGuid const guid = avBg->GetKorrakGuid();
        if (!guid.IsEmpty())
        {
            if (Creature const* korrak = bot->GetMap()->GetCreature(guid))
            {
                if (korrak->IsInWorld() && korrak->IsAlive())
                {
                    x = korrak->GetPositionX();
                    y = korrak->GetPositionY();
                    z = korrak->GetPositionZ();
                    return true;
                }
            }
        }

        x = AV_POS_KORRAK_FALLBACK.x;
        y = AV_POS_KORRAK_FALLBACK.y;
        z = AV_POS_KORRAK_FALLBACK.z;
        return true;
    }

    bool GetAvZinfizzlexLocation(BattleGroundAV const* avBg, float& x, float& y, float& z)
    {
        x = y = z = 0.0f;
        if (!avBg)
            return false;

        avBg->GetZinfizzlexPos(x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        x = AV_POS_ZINFIZZLEX_FALLBACK.x;
        y = AV_POS_ZINFIZZLEX_FALLBACK.y;
        z = AV_POS_ZINFIZZLEX_FALLBACK.z;
        return true;
    }

    bool BotCanLaunchAvShredder(Player const* bot)
    {
        if (!bot)
            return false;
        return bot->GetItemCount(AV_ITEM_ARMOR_SCRAPS) >= 20 ||
               bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) >= 10 ||
               bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) >= 10;
    }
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

    // Pure read-only lookup for an attackable hostile Elemental Boss/Summoner, Shredder, Korrak, Winterax, Mine Layer, or Cavalry Hide mount
    Creature* FindAvElementalHostileTarget(PlayerbotAI* ai, AiObjectContext* context, Player* bot, BattleGroundAV const* avBg)
    {
        if (!ai || !context || !bot || !avBg || !sServerFacade.IsAlive(bot))
            return nullptr;

        if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL) && !ai->HasStrategy("offdps", BotState::BOT_STATE_COMBAT))
            return nullptr;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        PvpTeamIndex const enemyTeamIdx = (bot->GetTeam() == ALLIANCE) ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
        AVElementalState const enemyState = avBg->GetElementalState(enemyTeamIdx);

        auto validateHostile = [&](ObjectGuid const& guid, float maxRange) -> Creature*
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

            if (!bot->IsWithinCombatDistInMap(c, maxRange))
                return nullptr;

            if (!sServerFacade.IsWithinLOSInMap(bot, c))
                return nullptr;

            return c;
        };

        if (enemyState == ELEM_SUMMONED_STAGING || enemyState == ELEM_MARCHING)
        {
            if (Creature* enemyBoss = validateHostile(avBg->GetElementalBossGuid(enemyTeamIdx), AV_ELEM_ENGAGE_RANGE))
                return enemyBoss;
        }
        else if (enemyState == ELEM_ESCORTING || enemyState == ELEM_RITUAL_READY)
        {
            if (Creature* enemySummoner = validateHostile(avBg->GetElementalSummonerGuid(enemyTeamIdx), AV_ELEM_ENGAGE_RANGE))
                return enemySummoner;
        }

        // Phase 4: Engage active hostile Shredder (13378/13416) within 40y
        if (avBg->IsShreddersEnabled() && avBg->GetShredderState(enemyTeamIdx) == SHREDDER_ACTIVE)
        {
            if (Creature* enemyShredder = validateHostile(avBg->GetShredderGuid(enemyTeamIdx), AV_SHREDDER_ENGAGE_RANGE))
                return enemyShredder;
        }

        // Phase 4: Engage Korrak (12159) at Snowfall within 40y
        if (avBg->IsKorrakEnabled() && !avBg->GetKorrakGuid().IsEmpty())
        {
            if (Creature* korrak = validateHostile(avBg->GetKorrakGuid(), AV_KORRAK_ENGAGE_RANGE))
                return korrak;
        }

        // Phase 4: Engage nearby hostile Mine Layers/Explosives Experts (35y Role 2-3, 20y opportunistic) & Snowfall Winterax Trolls (30y)
        bool const checkMineLayers = avBg->IsLandminesEnabled();
        bool checkWinterax = false;
        if (avBg->IsKorrakEnabled())
        {
            float kx = 0.0f, ky = 0.0f, kz = 0.0f;
            if (GetAvKorrakLocation(bot, avBg, kx, ky, kz) && sServerFacade.GetDistance2d(bot, kx, ky) <= 60.0f)
                checkWinterax = true;
        }

        if (checkMineLayers || checkWinterax)
        {
            uint32 const bucket = bot->GetGUIDLow() % 10;
            float const mineLayerRange = (bucket == 2 || bucket == 3) ? AV_MINE_LAYER_SPEC_RANGE : AV_MINE_LAYER_OPP_RANGE;
            float const mineLayerRangeSq = mineLayerRange * mineLayerRange;
            float const winteraxRangeSq = AV_WINTERAX_ENGAGE_RANGE * AV_WINTERAX_ENGAGE_RANGE;

            Creature* bestMineLayer = nullptr;
            float bestMineLayerDistSq = mineLayerRangeSq;
            Creature* bestWinterax = nullptr;
            float bestWinteraxDistSq = winteraxRangeSq;

            auto scanPhase4Npcs = [&](std::list<ObjectGuid> const& guids)
            {
                for (ObjectGuid const& g : guids)
                {
                    if (!g.IsCreature())
                        continue;
                    Creature* c = bot->GetMap()->GetCreature(g);
                    if (!c || !c->IsInWorld() || !sServerFacade.IsAlive(c))
                        continue;

                    uint32 const entry = c->GetEntry();
                    bool const isMineLayer = checkMineLayers && IsEnemyAvMineLayerEntry(bot->GetTeam(), entry);
                    bool const isWinterax = checkWinterax && IsAvWinteraxTrollEntry(entry);
                    if (!isMineLayer && !isWinterax)
                        continue;

                    if (sServerFacade.IsFriendlyTo(bot, c) ||
                        c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_ATTACKABLE_1) ||
                        c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNTARGETABLE) ||
                        c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) ||
                        !bot->CanAttack(c))
                        continue;

                    float const dSq = bot->GetDistance(c, true, DIST_CALC_NONE);
                    if (isMineLayer && dSq < bestMineLayerDistSq && sServerFacade.IsWithinLOSInMap(bot, c))
                    {
                        bestMineLayerDistSq = dSq;
                        bestMineLayer = c;
                    }
                    else if (isWinterax && dSq < bestWinteraxDistSq && sServerFacade.IsWithinLOSInMap(bot, c))
                    {
                        bestWinteraxDistSq = dSq;
                        bestWinterax = c;
                    }
                }
            };

            scanPhase4Npcs(AI_VALUE(std::list<ObjectGuid>, "possible targets no los"));
            scanPhase4Npcs(AI_VALUE(std::list<ObjectGuid>, "nearest npcs no los"));

            if (bestMineLayer)
                return bestMineLayer;
            if (bestWinterax)
                return bestWinterax;
        }

        // Phase 3: Engage nearby hostile enemy Rams (10990 for Horde) / Frostwolves (10981 for Alliance) for Hides
        if (avBg->GetCavalryState(teamIdx) == CAV_COLLECTING &&
            avBg->GetTeamQuestProgress(teamIdx, 7) < avBg->GetTeamQuestQuota(7))
        {
            bool const isAlliance = (bot->GetTeam() == ALLIANCE);
            uint32 const targetMountEntry = isAlliance ? AV_NPC_FROSTWOLF : AV_NPC_ALTERAC_RAM;
            uint32 const hideItem = isAlliance ? AV_ITEM_FROSTWOLF_HIDE : AV_ITEM_RAM_HIDE;
            uint32 const bucket = bot->GetGUIDLow() % 10;
            if ((bucket == 2 || bucket == 3 || bot->GetItemCount(hideItem) < 3) && bot->GetItemCount(hideItem) < 5)
            {
                Creature* bestMount = nullptr;
                float bestDistSq = AV_MOUNT_HUNT_ENGAGE_RANGE * AV_MOUNT_HUNT_ENGAGE_RANGE;
                auto scanMounts = [&](std::list<ObjectGuid> const& guids)
                {
                    for (ObjectGuid const& g : guids)
                    {
                        if (!g.IsCreature())
                            continue;
                        Creature* c = bot->GetMap()->GetCreature(g);
                        if (!c || c->GetEntry() != targetMountEntry || !c->IsInWorld() || !sServerFacade.IsAlive(c))
                            continue;
                        if (sServerFacade.IsFriendlyTo(bot, c) ||
                            c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_ATTACKABLE_1) ||
                            c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNTARGETABLE) ||
                            c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) ||
                            !bot->CanAttack(c))
                            continue;
                        float const dSq = bot->GetDistance(c, true, DIST_CALC_NONE);
                        if (dSq < bestDistSq && sServerFacade.IsWithinLOSInMap(bot, c))
                        {
                            bestDistSq = dSq;
                            bestMount = c;
                        }
                    }
                };
                scanMounts(AI_VALUE(std::list<ObjectGuid>, "possible targets no los"));
                scanMounts(AI_VALUE(std::list<ObjectGuid>, "nearest npcs no los"));
                if (bestMount)
                    return bestMount;
            }
        }

        return nullptr;
    }

    // Serial Execute-thread only: click gossip option 0 on any AV war-machine NPC
    bool SendAvGossipOption0(Player* bot, Creature* npc)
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

    // Pure read-only check whether bot satisfies AV war-machine launch rep gate (SenseThreads-safe)
    bool CanBotLaunchAvWarMachine(Player const* bot)
    {
        if (!bot)
            return false;
        if (sPlayerbotAIConfig.avBotBypassRepGates)
            return true;
        uint32 const factionId = (bot->GetTeam() == ALLIANCE) ? BG_AV_FACTION_ID_STORMPIKE : BG_AV_FACTION_ID_FROSTWOLF;
        return bot->GetReputationRank(factionId) >= REP_REVERED;
    }

    // Pure read-only count of alive same-team bots holding a given AV war-machine item (SenseThreads-safe)
    uint32 CountFriendlyBotsWithItem(BattleGroundAV const* avBg, Team team, uint32 itemId)
    {
        if (!avBg || !avBg->GetBgMap() || !itemId)
            return 0;

        uint32 count = 0;
        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != team || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            if (plr->HasItemCount(itemId, 1))
                ++count;
        }
        return count;
    }

    bool GetAvWingCommanderLocation(Player const* bot, BattleGroundAV const* avBg, PvpTeamIndex teamIdx, uint8 wcIdx, float& x, float& y, float& z)
    {
        x = y = z = 0.0f;
        if (!bot || !avBg || wcIdx >= 3)
            return false;

        avBg->GetWingCommanderPos(teamIdx, wcIdx, x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        ObjectGuid const guid = avBg->GetWingCommanderGuid(teamIdx, wcIdx);
        if (!guid.IsEmpty())
        {
            if (Creature const* wc = bot->GetMap()->GetCreature(guid))
            {
                if (wc->IsInWorld() && wc->IsAlive())
                {
                    x = wc->GetPositionX();
                    y = wc->GetPositionY();
                    z = wc->GetPositionZ();
                    return true;
                }
            }
        }

        AVWingCmdrState const st = avBg->GetWingCommanderState(teamIdx, wcIdx);
        if (st == WC_AT_BASE || st == WC_AIRSTRIKE_READY)
        {
            Position const& homePos = (teamIdx == TEAM_INDEX_ALLIANCE) ? AV_POS_WC_HOME_ALLY[wcIdx] : AV_POS_WC_HOME_HORDE[wcIdx];
            x = homePos.x;
            y = homePos.y;
            z = homePos.z;
            return true;
        }

        return false;
    }

    bool GetAvBeaconFocusLocation(BattleGroundAV const* avBg, PvpTeamIndex teamIdx, uint8 wcIdx, float& x, float& y, float& z)
    {
        x = y = z = 0.0f;
        if (!avBg || wcIdx >= 3)
            return false;

        avBg->GetBeaconFocusPos(teamIdx, wcIdx, x, y, z);
        if (IsValidAvCoord(x, y, z))
            return true;

        Position const& fallback = (teamIdx == TEAM_INDEX_ALLIANCE) ? AV_POS_BEACON_FOCUS_ALLY[wcIdx] : AV_POS_BEACON_FOCUS_HORDE[wcIdx];
        x = fallback.x;
        y = fallback.y;
        z = fallback.z;
        return true;
    }

    bool GetAvActiveBeaconLocation(Player const* bot, BattleGroundAV const* avBg, PvpTeamIndex teamIdx, uint8 wcIdx, float& x, float& y, float& z, GameObject*& outGo)
    {
        x = y = z = 0.0f;
        outGo = nullptr;
        if (!bot || !avBg || wcIdx >= 3)
            return false;

        ObjectGuid const bGuid = avBg->GetActiveBeaconGuid(teamIdx, wcIdx);
        if (!bGuid.IsEmpty())
        {
            GameObject* go = bot->GetMap()->GetGameObject(bGuid);
            if (go && go->IsInWorld() && go->IsSpawned())
            {
                outGo = go;
                x = go->GetPositionX();
                y = go->GetPositionY();
                z = go->GetPositionZ();
                return true;
            }
        }

        avBg->GetActiveBeaconPos(teamIdx, wcIdx, x, y, z);
        return IsValidAvCoord(x, y, z);
    }

    // Pure read-only lookup for an off-cooldown on-use item by entry in bot's bags (SenseThreads-safe)
    Item* FindReadyBagUseItem(Player* bot, uint32 itemId, uint8& outSpellIndex)
    {
        outSpellIndex = 0;
        if (!bot || !itemId)
            return nullptr;

        Item* item = bot->GetItemByEntry(itemId);
        if (!item || item->IsInTrade())
            return nullptr;

        ItemPrototype const* proto = item->GetProto();
        if (!proto || bot->CanUseItem(proto) != EQUIP_ERR_OK)
            return nullptr;

        for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            if ((proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_USE ||
                 proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_NO_DELAY_USE) &&
                proto->Spells[i].SpellId > 0)
            {
                if (bot->IsSpellReady(proto->Spells[i].SpellId, proto))
                {
                    outSpellIndex = i;
                    return item;
                }
            }
        }
        return nullptr;
    }

    struct AvWcRescueCandidate
    {
        uint8 wcIdx = 0;
        uint32 npcEntry = 0;
        ObjectGuid npcGuid;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        bool IsValid() const { return npcEntry != 0; }
    };

    // Pure read-only check whether bot is the closest rescuer on the same floor of a captive friendly Wing Commander
    // Allows OOC within 45y 3D OR in-combat within 25y 3D (since captive WCs stand beside bunker/tower guards)
    AvWcRescueCandidate FindAvWcRescueCandidate(Player* bot, BattleGroundAV const* avBg)
    {
        AvWcRescueCandidate cand;
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return cand;

        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        bool const myInCombat = sServerFacade.IsInCombat(bot);
        float const myMaxRange = myInCombat ? AV_WC_RESCUE_COMBAT_RANGE : AV_WC_RESCUE_SCAN_RANGE;
        static uint32 const allyEntries[3]  = { AV_NPC_WC_SLIDORE, AV_NPC_WC_VIPORE, AV_NPC_WC_ICHMAN };
        static uint32 const hordeEntries[3] = { AV_NPC_WC_GUSE, AV_NPC_WC_JEZTOR, AV_NPC_WC_MULVERICK };

        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_CAPTIVE)
                continue;

            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            if (!GetAvWingCommanderLocation(bot, avBg, teamIdx, wcIdx, wx, wy, wz))
                continue;

            // Require same bunker/tower floor (|dz| <= 6y) + 3D range so moveToObjective climbs spiral ramps first!
            if (std::fabs(bot->GetPositionZ() - wz) > AV_WC_RESCUE_Z_TOLERANCE)
                continue;

            float const myDist = std::sqrt(bot->GetDistance(wx, wy, wz, DIST_CALC_NONE));
            if (myDist > myMaxRange)
                continue;

            // Deterministic closest alive friendly bot on the same floor rescues (preferring OOC if tied/nearby, else closest in combat <= 25y)
            Player const* bestBot = bot;
            float bestDist = myDist;
            for (auto const& ref : avBg->GetBgMap()->GetPlayers())
            {
                Player const* plr = ref.getSource();
                if (!plr || !plr->IsInWorld() || plr->GetTeam() != bot->GetTeam() ||
                    !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                    continue;
                PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                if (!plrAi || plrAi->IsRealPlayer())
                    continue;

                if (std::fabs(plr->GetPositionZ() - wz) > AV_WC_RESCUE_Z_TOLERANCE)
                    continue;

                float const plrMaxRange = sServerFacade.IsInCombat(const_cast<Player*>(plr)) ? AV_WC_RESCUE_COMBAT_RANGE : AV_WC_RESCUE_SCAN_RANGE;
                float const d = std::sqrt(plr->GetDistance(wx, wy, wz, DIST_CALC_NONE));
                if (d > plrMaxRange)
                    continue;
                if (d < bestDist || (d == bestDist && plr->GetObjectGuid() < bestBot->GetObjectGuid()))
                {
                    bestDist = d;
                    bestBot = plr;
                }
            }

            if (bestBot == bot)
            {
                cand.wcIdx = wcIdx;
                cand.npcEntry = isAlliance ? allyEntries[wcIdx] : hordeEntries[wcIdx];
                cand.npcGuid = avBg->GetWingCommanderGuid(teamIdx, wcIdx);
                cand.x = wx;
                cand.y = wy;
                cand.z = wz;
                return cand;
            }
        }

        return cand;
    }

    enum class AvBeaconTaskType : uint8
    {
        NONE = 0,
        DISARM_ENEMY,
        PLANT_FRIENDLY
    };

    struct AvBeaconTask
    {
        AvBeaconTaskType type = AvBeaconTaskType::NONE;
        uint8 wcIdx = 0;
        uint32 itemId = 0;
        uint8 spellIndex = 0;
        GameObject* enemyBeaconGo = nullptr;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        bool IsValid() const { return type != AvBeaconTaskType::NONE; }
    };

    // Pure read-only evaluation of enemy Beacon disarm (<= 60y) or friendly Beacon planting (SenseThreads-safe)
    AvBeaconTask FindAvBeaconTask(Player* bot, BattleGroundAV const* avBg, bool requirePlantProximity)
    {
        AvBeaconTask task;
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return task;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        PvpTeamIndex const enemyTeamIdx = (bot->GetTeam() == ALLIANCE) ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;

        // 1. Enemy Beacon Disarm: closest alive OOC friendly bot within 60y clicks arming enemy Beacon GO
        if (!sServerFacade.IsInCombat(bot))
        {
            for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
            {
                if (avBg->GetWingCommanderState(enemyTeamIdx, wcIdx) != WC_BEACON_ARMING)
                    continue;

                float bx = 0.0f, by = 0.0f, bz = 0.0f;
                GameObject* beaconGo = nullptr;
                if (!GetAvActiveBeaconLocation(bot, avBg, enemyTeamIdx, wcIdx, bx, by, bz, beaconGo))
                    continue;

                float const myDist = sServerFacade.GetDistance2d(bot, bx, by);
                if (myDist > AV_BEACON_DISARM_SCAN_RANGE)
                    continue;

                Player const* bestBot = bot;
                float bestDist = myDist;
                for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                {
                    Player const* plr = ref.getSource();
                    if (!plr || !plr->IsInWorld() || plr->GetTeam() != bot->GetTeam() ||
                        !sServerFacade.IsAlive(const_cast<Player*>(plr)) || sServerFacade.IsInCombat(const_cast<Player*>(plr)))
                        continue;
                    PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                    if (!plrAi || plrAi->IsRealPlayer())
                        continue;
                    float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), bx, by);
                    if (d > AV_BEACON_DISARM_SCAN_RANGE)
                        continue;
                    if (d < bestDist || (d == bestDist && plr->GetObjectGuid() < bestBot->GetObjectGuid()))
                    {
                        bestDist = d;
                        bestBot = plr;
                    }
                }

                if (bestBot == bot)
                {
                    task.type = AvBeaconTaskType::DISARM_ENEMY;
                    task.wcIdx = wcIdx;
                    task.enemyBeaconGo = beaconGo;
                    task.x = bx;
                    task.y = by;
                    task.z = bz;
                    return task;
                }
            }
        }

        // 2. Friendly Beacon Carrier Planting: carry off-cooldown Beacon item while WC_AIRSTRIKE_READY
        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_AIRSTRIKE_READY)
                continue;

            uint32 const beaconItemId = avBg->GetBeaconItemId(teamIdx, wcIdx);
            if (!beaconItemId)
                continue;

            uint8 spellIdx = 0;
            if (!FindReadyBagUseItem(bot, beaconItemId, spellIdx))
                continue;

            float fx = 0.0f, fy = 0.0f, fz = 0.0f;
            if (!GetAvBeaconFocusLocation(avBg, teamIdx, wcIdx, fx, fy, fz))
                continue;

            if (requirePlantProximity && sServerFacade.GetDistance2d(bot, fx, fy) > AV_BEACON_PLANT_ACTION_RANGE)
                continue;

            task.type = AvBeaconTaskType::PLANT_FRIENDLY;
            task.wcIdx = wcIdx;
            task.itemId = beaconItemId;
            task.spellIndex = spellIdx;
            task.x = fx;
            task.y = fy;
            task.z = fz;
            return task;
        }

        return task;
    }

    // Pure read-only scan for nearest alive untamed wild Ram (10990) or Frostwolf (10981) using cached values (SenseThreads-safe)
    Creature* FindNearbyUntamedAvMount(PlayerbotAI* ai, AiObjectContext* context, Player* bot, uint32 entry, uint32 tameAura, float maxRange)
    {
        if (!ai || !context || !bot || !entry)
            return nullptr;

        Creature* best = nullptr;
        float bestDistSq = maxRange * maxRange;

        auto scanList = [&](std::list<ObjectGuid> const& guids)
        {
            for (ObjectGuid const& g : guids)
            {
                if (!g.IsCreature())
                    continue;
                Creature* c = bot->GetMap()->GetCreature(g);
                if (!c || c->GetEntry() != entry || !c->IsInWorld() || !sServerFacade.IsAlive(c))
                    continue;
                if (c->HasAura(tameAura) || sServerFacade.IsInCombat(c))
                    continue;

                float const dSq = bot->GetDistance(c, true, DIST_CALC_NONE);
                if (dSq < bestDistSq)
                {
                    bestDistSq = dSq;
                    best = c;
                }
            }
        };

        scanList(AI_VALUE(std::list<ObjectGuid>, "nearest npcs no los"));
        scanList(AI_VALUE(std::list<ObjectGuid>, "possible targets no los"));
        return best;
    }

    // Pure read-only check whether any tamed wild mount with tameAura is currently following near bot (SenseThreads-safe)
    bool HasNearbyTamedAvMount(PlayerbotAI* ai, AiObjectContext* context, Player* bot, uint32 entry, uint32 tameAura, float maxRange)
    {
        if (!ai || !context || !bot || !entry)
            return false;

        float const maxDistSq = maxRange * maxRange;
        auto checkList = [&](std::list<ObjectGuid> const& guids) -> bool
        {
            for (ObjectGuid const& g : guids)
            {
                if (!g.IsCreature())
                    continue;
                Creature* c = bot->GetMap()->GetCreature(g);
                if (!c || c->GetEntry() != entry || !c->IsInWorld() || !sServerFacade.IsAlive(c))
                    continue;
                if (c->HasAura(tameAura) && bot->GetDistance(c, true, DIST_CALC_NONE) <= maxDistSq)
                    return true;
            }
            return false;
        };

        return checkList(AI_VALUE(std::list<ObjectGuid>, "nearest npcs no los")) ||
               checkList(AI_VALUE(std::list<ObjectGuid>, "possible targets no los"));
    }

    enum class AvCavalryTameStep : uint8
    {
        NONE = 0,
        TURNIN_QUEST,
        ESCORT_MOUNT,
        ACCEPT_QUEST,
        USE_TOOL_ON_MOUNT,
        SEARCH_PASTURE
    };

    struct AvCavalryTameTask
    {
        AvCavalryTameStep step = AvCavalryTameStep::NONE;
        uint32 questId = 0;
        uint32 stableEntry = 0;
        uint32 toolItemId = 0;
        uint8 toolSpellIndex = 0;
        uint32 mountEntry = 0;
        uint32 tameAura = 0;
        Position stablePos = { 0.0f, 0.0f, 0.0f, 0.0f };
        Creature* targetMount = nullptr;

        bool IsValid() const { return step != AvCavalryTameStep::NONE; }
    };

    bool ContainsAvGuid(std::vector<ObjectGuid> const& guids, ObjectGuid const& g)
    {
        return std::find(guids.begin(), guids.end(), g) != guids.end();
    }

    // Single-pass O(N) read-only collection of <= AV_CAV_TAME_COUNT (3) Cavalry Tamer GUIDs (SenseThreads-safe)
    void CollectAvCavalryTamerGuids(BattleGroundAV const* avBg, Team team, std::vector<ObjectGuid>& outGuids)
    {
        outGuids.clear();
        if (!avBg || !avBg->GetBgMap())
            return;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(team);
        if (avBg->GetCavalryState(teamIdx) != CAV_COLLECTING ||
            avBg->GetTeamQuestProgress(teamIdx, 8) >= avBg->GetTeamQuestQuota(8))
            return;

        bool const isAlliance = (team == ALLIANCE);
        uint32 const questId = isAlliance ? BG_AV_QUEST_EMPTY_STABLES_A : BG_AV_QUEST_EMPTY_STABLES_H;
        uint32 const toolItemId = isAlliance ? AV_ITEM_TRAINING_COLLAR : AV_ITEM_FROSTWOLF_MUZZLE;
        Quest const* qTemplate = sObjectMgr.GetQuestTemplate(questId);
        if (!qTemplate)
            return;

        struct TamerCand
        {
            ObjectGuid guid;
            bool inCave;
            uint8 tier; // 0 = bucket 3, 1 = bucket 2, 2 = other
            bool hasQuestOrTool;
        };

        std::vector<TamerCand> cands;
        cands.reserve(24);

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != team || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            uint32 const bucket = plr->GetGUIDLow() % 10;
            QuestStatus const st = plr->GetQuestStatus(questId);
            bool const hasQuest = (st == QUEST_STATUS_INCOMPLETE || st == QUEST_STATUS_COMPLETE);
            bool const hasTool = plr->HasItemCount(toolItemId, 1);

            if (!hasQuest && !hasTool)
            {
                if (bucket != 3 && bucket != 2)
                    continue;
                if (!plr->CanTakeQuest(qTemplate, false) || !plr->CanAddQuest(qTemplate, false))
                    continue;
            }

            bool const inCave = (plr->GetPositionZ() >= 90.0f);
            uint8 const tier = (bucket == 3) ? 0 : ((bucket == 2) ? 1 : 2);
            cands.push_back({ plr->GetObjectGuid(), inCave, tier, (hasQuest || hasTool) });
        }

        // Strict respawn-stable sort preferring out-of-cave Role 3/2 specialists so stuck bots never hog tamer slots
        std::sort(cands.begin(), cands.end(), [](TamerCand const& a, TamerCand const& b)
        {
            if (a.inCave != b.inCave)
                return !a.inCave;
            if (a.tier != b.tier)
                return a.tier < b.tier;
            if (a.hasQuestOrTool != b.hasQuestOrTool)
                return a.hasQuestOrTool;
            return a.guid < b.guid;
        });

        for (size_t i = 0; i < cands.size() && i < AV_CAV_TAME_COUNT; ++i)
            outGuids.push_back(cands[i].guid);
    }

    // Pure read-only O(N) check whether bot is one of the 3 assigned Cavalry Tamers (SenseThreads-safe)
    bool IsBotAssignedAvCavalryTamer(Player const* bot, BattleGroundAV const* avBg)
    {
        if (!bot || !avBg || !sServerFacade.IsAlive(const_cast<Player*>(bot)))
            return false;

        std::vector<ObjectGuid> tamerGuids;
        tamerGuids.reserve(AV_CAV_TAME_COUNT);
        CollectAvCavalryTamerGuids(avBg, bot->GetTeam(), tamerGuids);
        return ContainsAvGuid(tamerGuids, bot->GetObjectGuid());
    }

    // Single-pass O(N) read-only collection of <= AV_MINE_HARVESTER_COUNT (2) Mine Supply Harvester GUIDs (SenseThreads-safe)
    // Falls back to bucket 4/5 non-tamer bots when bucket 2/3 are occupied taming mounts so BOTH 2 harvesters farm concurrently
    void CollectAvMineHarvesterGuids(BattleGroundAV const* avBg, Team team, uint32 supplyItemId,
                                     std::vector<ObjectGuid> const& tamerGuids, std::vector<ObjectGuid>& outGuids)
    {
        outGuids.clear();
        if (!avBg || !avBg->GetBgMap() || !supplyItemId)
            return;

        struct MineCand
        {
            ObjectGuid guid;
            uint32 supplies;
            uint8 tier; // 0 = bucket 2, 1 = bucket 3, 2 = bucket 4/5 fallback, 3 = other carrying supplies
        };

        std::vector<MineCand> cands;
        cands.reserve(24);

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != team || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            uint32 const supplies = plr->GetItemCount(supplyItemId);
            if (supplies >= 10)
                continue; // Full carrier is turning in, not looting more crates

            ObjectGuid const guid = plr->GetObjectGuid();
            uint32 const bucket = plr->GetGUIDLow() % 10;
            bool const isTamer = ContainsAvGuid(tamerGuids, guid);

            if (supplies == 0)
            {
                if (isTamer)
                    continue;
                if (bucket != 2 && bucket != 3 && bucket != 4 && bucket != 5)
                    continue;
            }
            else if (isTamer)
            {
                continue; // Keep active tamers focused on taming mounts (step 8 > step 10)
            }

            uint8 tier = 3;
            if (bucket == 2)
                tier = 0;
            else if (bucket == 3)
                tier = 1;
            else if (bucket == 4 || bucket == 5)
                tier = 2;

            cands.push_back({ guid, supplies, tier });
        }

        std::sort(cands.begin(), cands.end(), [](MineCand const& a, MineCand const& b)
        {
            if (a.supplies != b.supplies)
                return a.supplies > b.supplies;
            if (a.tier != b.tier)
                return a.tier < b.tier;
            return a.guid < b.guid;
        });

        for (size_t i = 0; i < cands.size() && i < AV_MINE_HARVESTER_COUNT; ++i)
            outGuids.push_back(cands[i].guid);
    }

    // Pure read-only O(N) check whether bot is one of the 2 assigned Mine Supply Harvesters (SenseThreads-safe)
    bool IsBotAssignedAvMineHarvester(Player const* bot, BattleGroundAV const* avBg, uint32 supplyItemId)
    {
        if (!bot || !avBg || !supplyItemId || !sServerFacade.IsAlive(const_cast<Player*>(bot)))
            return false;

        std::vector<ObjectGuid> tamerGuids;
        tamerGuids.reserve(AV_CAV_TAME_COUNT);
        CollectAvCavalryTamerGuids(avBg, bot->GetTeam(), tamerGuids);

        std::vector<ObjectGuid> harvesterGuids;
        harvesterGuids.reserve(AV_MINE_HARVESTER_COUNT);
        CollectAvMineHarvesterGuids(avBg, bot->GetTeam(), supplyItemId, tamerGuids, harvesterGuids);
        return ContainsAvGuid(harvesterGuids, bot->GetObjectGuid());
    }

    // Pure read-only O(N) 4-bot Owned-Mine Capture Squad (3 DPS + 1 healer from bucket 2/1/5 non-tamers, SenseThreads-safe)
    bool IsBotAssignedAvMineCaptureSquad(Player const* bot, BattleGroundAV const* avBg)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(const_cast<Player*>(bot)))
            return false;

        Team const myTeam = bot->GetTeam();
        std::vector<ObjectGuid> tamerGuids;
        tamerGuids.reserve(AV_CAV_TAME_COUNT);
        CollectAvCavalryTamerGuids(avBg, myTeam, tamerGuids);
        if (ContainsAvGuid(tamerGuids, bot->GetObjectGuid()))
            return false;

        struct CaptureCand
        {
            ObjectGuid guid;
            uint8 tier; // 0 = bucket 2, 1 = bucket 1, 2 = bucket 5
            bool isHeal;
        };

        std::vector<CaptureCand> cands;
        cands.reserve(24);
        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            ObjectGuid const guid = plr->GetObjectGuid();
            if (ContainsAvGuid(tamerGuids, guid))
                continue;

            uint32 const bucket = plr->GetGUIDLow() % 10;
            if (bucket != 2 && bucket != 1 && bucket != 5)
                continue;

            uint8 const tier = (bucket == 2) ? 0 : ((bucket == 1) ? 1 : 2);
            cands.push_back({ guid, tier, PlayerbotAI::IsHeal(const_cast<Player*>(plr)) });
        }

        std::sort(cands.begin(), cands.end(), [](CaptureCand const& a, CaptureCand const& b)
        {
            if (a.tier != b.tier)
                return a.tier < b.tier;
            return a.guid < b.guid;
        });

        std::vector<ObjectGuid> squad;
        squad.reserve(AV_MINE_CAPTURE_SQUAD_COUNT);
        // Pick 1 healer first so the 4-bot squad easily clears Morloch (11657) / Taskmaster Snivvle (11677)
        for (CaptureCand const& c : cands)
        {
            if (c.isHeal)
            {
                squad.push_back(c.guid);
                break;
            }
        }
        for (CaptureCand const& c : cands)
        {
            if (squad.size() >= AV_MINE_CAPTURE_SQUAD_COUNT)
                break;
            if (!c.isHeal && !ContainsAvGuid(squad, c.guid))
                squad.push_back(c.guid);
        }
        for (CaptureCand const& c : cands)
        {
            if (squad.size() >= AV_MINE_CAPTURE_SQUAD_COUNT)
                break;
            if (!ContainsAvGuid(squad, c.guid))
                squad.push_back(c.guid);
        }

        return ContainsAvGuid(squad, bot->GetObjectGuid());
    }

    // Pure read-only O(N) 4-bot Cavalry Hide Hunter assignment once mounts >= quota (bucket 3/2 non-harvesters, SenseThreads-safe)
    bool IsBotAssignedAvHideHunter(Player const* bot, BattleGroundAV const* avBg, uint32 ownSupplyItem)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(const_cast<Player*>(bot)))
            return false;

        Team const myTeam = bot->GetTeam();
        std::vector<ObjectGuid> emptyTamers;
        std::vector<ObjectGuid> harvesterGuids;
        harvesterGuids.reserve(AV_MINE_HARVESTER_COUNT);
        CollectAvMineHarvesterGuids(avBg, myTeam, ownSupplyItem, emptyTamers, harvesterGuids);
        if (ContainsAvGuid(harvesterGuids, bot->GetObjectGuid()))
            return false;

        struct HuntCand
        {
            ObjectGuid guid;
            uint8 tier; // 0 = bucket 3, 1 = bucket 2
        };

        std::vector<HuntCand> cands;
        cands.reserve(16);
        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;
            ObjectGuid const guid = plr->GetObjectGuid();
            if (ContainsAvGuid(harvesterGuids, guid))
                continue;
            uint32 const bucket = plr->GetGUIDLow() % 10;
            if (bucket != 3 && bucket != 2)
                continue;
            cands.push_back({ guid, (bucket == 3) ? uint8(0) : uint8(1) });
        }

        std::sort(cands.begin(), cands.end(), [](HuntCand const& a, HuntCand const& b)
        {
            if (a.tier != b.tier)
                return a.tier < b.tier;
            return a.guid < b.guid;
        });

        for (size_t i = 0; i < cands.size() && i < AV_CAV_HIDE_HUNTER_COUNT; ++i)
        {
            if (cands[i].guid == bot->GetObjectGuid())
                return true;
        }
        return false;
    }

    // Pure read-only O(N) Wing Commander rescue squad assignment:
    //   1) Up to 5 closest non-tamer alive bots within 220y of any WC_CAPTIVE
    //   2) Once match elapsed >= 5m, if forward wcIdx 0 (Slidore / Guse) is still WC_CAPTIVE with < 5 bots within 220y,
    //      dispatch remaining slots from bucket 3/4/5 non-tamer non-harvesters (up to 4 DPS + 1 healer)
    bool IsBotAssignedToRescueAvWingCmdr(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        bool anyCaptive = false;
        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) == WC_CAPTIVE)
            {
                anyCaptive = true;
                break;
            }
        }
        if (!anyCaptive)
            return false;

        Team const myTeam = bot->GetTeam();
        uint32 const mapId = bot->GetMapId();

        // Single O(N) pass outside all loops (eliminates O(N^3) nesting)
        std::vector<ObjectGuid> tamerGuids;
        tamerGuids.reserve(AV_CAV_TAME_COUNT);
        CollectAvCavalryTamerGuids(avBg, myTeam, tamerGuids);
        if (ContainsAvGuid(tamerGuids, bot->GetObjectGuid()))
            return false;

        // Pass 1: Up to 5 closest non-tamer alive friendly bots within 220y of any WC_CAPTIVE
        std::vector<ObjectGuid> forwardSquadGuids;
        forwardSquadGuids.reserve(AV_WC_RESCUE_SQUAD_COUNT);
        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_CAPTIVE)
                continue;

            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            if (!GetAvWingCommanderLocation(bot, avBg, teamIdx, wcIdx, wx, wy, wz))
                continue;

            std::vector<std::pair<float, Player const*>> nearBots;
            nearBots.reserve(20);
            for (auto const& ref : avBg->GetBgMap()->GetPlayers())
            {
                Player const* plr = ref.getSource();
                if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                    continue;
                PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                if (!plrAi || plrAi->IsRealPlayer() || ContainsAvGuid(tamerGuids, plr->GetObjectGuid()))
                    continue;

                float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), wx, wy);
                if (d <= AV_WC_RESCUE_PROACTIVE_RANGE)
                    nearBots.emplace_back(d, plr);
            }

            if (nearBots.empty())
                continue;

            std::sort(nearBots.begin(), nearBots.end(), [](auto const& a, auto const& b)
            {
                if (a.first != b.first) return a.first < b.first;
                return a.second->GetObjectGuid() < b.second->GetObjectGuid();
            });

            for (size_t i = 0; i < nearBots.size() && i < AV_WC_RESCUE_SQUAD_COUNT; ++i)
            {
                if (wcIdx == 0)
                    forwardSquadGuids.push_back(nearBots[i].second->GetObjectGuid());
                if (nearBots[i].second == bot)
                {
                    outLoc = WorldLocation(mapId, wx, wy, wz, 0.0f);
                    return true;
                }
            }
        }

        // Pass 2: >= 5m match breakout squad for forward wcIdx 0 (Slidore / Guse) if still WC_CAPTIVE with < 5 nearby
        if (forwardSquadGuids.size() < AV_WC_RESCUE_SQUAD_COUNT &&
            avBg->GetStartTime() >= 5u * MINUTE * IN_MILLISECONDS &&
            avBg->GetWingCommanderState(teamIdx, 0) == WC_CAPTIVE)
        {
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            if (GetAvWingCommanderLocation(bot, avBg, teamIdx, 0, wx, wy, wz))
            {
                uint32 const ownSupplyItem = (myTeam == ALLIANCE) ? AV_ITEM_IRONDEEP_SUPPLIES : AV_ITEM_COLDTOOTH_SUPPLIES;
                std::vector<ObjectGuid> harvesterGuids;
                harvesterGuids.reserve(AV_MINE_HARVESTER_COUNT);
                CollectAvMineHarvesterGuids(avBg, myTeam, ownSupplyItem, tamerGuids, harvesterGuids);

                struct BreakoutCand { Player const* plr; bool isHeal; };
                std::vector<BreakoutCand> cands;
                cands.reserve(24);

                for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                {
                    Player const* plr = ref.getSource();
                    if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                        continue;
                    PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                    if (!plrAi || plrAi->IsRealPlayer())
                        continue;
                    uint32 const bucket = plr->GetGUIDLow() % 10;
                    if (bucket != 3 && bucket != 4 && bucket != 5)
                        continue;
                    ObjectGuid const guid = plr->GetObjectGuid();
                    if (ContainsAvGuid(tamerGuids, guid) || ContainsAvGuid(harvesterGuids, guid) || ContainsAvGuid(forwardSquadGuids, guid))
                        continue;
                    cands.push_back({ plr, PlayerbotAI::IsHeal(const_cast<Player*>(plr)) });
                }

                std::sort(cands.begin(), cands.end(), [](BreakoutCand const& a, BreakoutCand const& b)
                {
                    return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
                });

                uint32 const needed = AV_WC_RESCUE_SQUAD_COUNT - static_cast<uint32>(forwardSquadGuids.size());
                std::vector<Player const*> squad;
                squad.reserve(needed);

                // Pick 1 healer first (if available) so the 5-bot squad survives bunker/tower guards
                for (BreakoutCand const& c : cands)
                {
                    if (c.isHeal)
                    {
                        squad.push_back(c.plr);
                        break;
                    }
                }
                // Fill remaining slots with DPS (up to 4 DPS)
                for (BreakoutCand const& c : cands)
                {
                    if (squad.size() >= needed)
                        break;
                    if (!c.isHeal && std::find(squad.begin(), squad.end(), c.plr) == squad.end())
                        squad.push_back(c.plr);
                }
                // Fallback if fewer DPS than needed
                for (BreakoutCand const& c : cands)
                {
                    if (squad.size() >= needed)
                        break;
                    if (std::find(squad.begin(), squad.end(), c.plr) == squad.end())
                        squad.push_back(c.plr);
                }

                if (std::find(squad.begin(), squad.end(), bot) != squad.end())
                {
                    outLoc = WorldLocation(mapId, wx, wy, wz, 0.0f);
                    return true;
                }
            }
        }

        return false;
    }

    // Pure read-only deterministic 3-bot Cavalry Tamer evaluation (SenseThreads-safe)
    AvCavalryTameTask EvaluateAvCavalryTameTask(PlayerbotAI* ai, AiObjectContext* context, Player* bot, BattleGroundAV const* avBg)
    {
        AvCavalryTameTask task;
        if (!ai || !context || !bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return task;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        if (avBg->GetCavalryState(teamIdx) != CAV_COLLECTING ||
            avBg->GetTeamQuestProgress(teamIdx, 8) >= avBg->GetTeamQuestQuota(8))
            return task;

        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        uint32 const questId = isAlliance ? BG_AV_QUEST_EMPTY_STABLES_A : BG_AV_QUEST_EMPTY_STABLES_H;
        uint32 const stableEntry = isAlliance ? AV_NPC_SP_STABLE_MASTER : AV_NPC_FW_STABLE_MASTER;
        uint32 const toolItemId = isAlliance ? AV_ITEM_TRAINING_COLLAR : AV_ITEM_FROSTWOLF_MUZZLE;
        uint32 const mountEntry = isAlliance ? AV_NPC_ALTERAC_RAM : AV_NPC_FROSTWOLF;
        uint32 const tameAura = isAlliance ? AV_AURA_RAM_TAMED : AV_AURA_WOLF_TAMED;
        Position const& stablePos = isAlliance ? AV_POS_SP_STABLE_MASTER : AV_POS_FW_STABLE_MASTER;

        Quest const* qTemplate = sObjectMgr.GetQuestTemplate(questId);
        if (!qTemplate)
            return task;

        // Always let a bot that already completed 7027/7001 or is actively escorting a tamed mount finish!
        QuestStatus const myStatus = bot->GetQuestStatus(questId);
        time_t const now = time(nullptr);
        bool const isEscortingNow = (AI_VALUE2_EXISTS(time_t, "manual time", "av escorting mount", 0) > now);

        bool const assignedTamer = (myStatus == QUEST_STATUS_COMPLETE || isEscortingNow || IsBotAssignedAvCavalryTamer(bot, avBg));
        if (!assignedTamer)
            return task;

        task.questId = questId;
        task.stableEntry = stableEntry;
        task.toolItemId = toolItemId;
        task.mountEntry = mountEntry;
        task.tameAura = tameAura;
        task.stablePos = stablePos;

        // State 1: Quest complete -> walk to Stable Master & turn in 7027/7001
        if (myStatus == QUEST_STATUS_COMPLETE && bot->CanRewardQuest(qTemplate, false))
        {
            task.step = AvCavalryTameStep::TURNIN_QUEST;
            return task;
        }

        // State 2: Actively escorting a tamed mount back to Stable Master (stay unmounted!)
        if (isEscortingNow)
        {
            task.step = AvCavalryTameStep::ESCORT_MOUNT;
            return task;
        }

        // State 3: Needs quest 7027/7001 or Collar/Muzzle from Stable Master
        if (myStatus == QUEST_STATUS_NONE || !bot->HasItemCount(toolItemId, 1))
        {
            if (myStatus == QUEST_STATUS_NONE && (!bot->CanTakeQuest(qTemplate, false) || !bot->CanAddQuest(qTemplate, false)))
                return {};
            task.step = AvCavalryTameStep::ACCEPT_QUEST;
            return task;
        }

        // State 4: Holding Collar/Muzzle + quest incomplete -> tame nearby wild mount or search pasture
        uint8 spellIdx = 0;
        if (FindReadyBagUseItem(bot, toolItemId, spellIdx))
        {
            if (Creature* wildMount = FindNearbyUntamedAvMount(ai, context, bot, mountEntry, tameAura, AV_CAV_TAME_SCAN_RANGE))
            {
                task.step = AvCavalryTameStep::USE_TOOL_ON_MOUNT;
                task.toolSpellIndex = spellIdx;
                task.targetMount = wildMount;
                return task;
            }
        }

        task.step = AvCavalryTameStep::SEARCH_PASTURE;
        return task;
    }

    // Pure read-only check whether bot is assigned to defend a friendly WC_BEACON_ARMING Beacon (4 bots within 350y)
    bool IsBotAssignedToDefendAvBeacon(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        Team const myTeam = bot->GetTeam();

        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_BEACON_ARMING)
                continue;

            float bx = 0.0f, by = 0.0f, bz = 0.0f;
            GameObject* dummyGo = nullptr;
            if (!GetAvActiveBeaconLocation(bot, avBg, teamIdx, wcIdx, bx, by, bz, dummyGo))
                continue;

            if (sServerFacade.GetDistance2d(bot, bx, by) > AV_BEACON_DEFEND_RALLY_RANGE)
                continue;

            std::vector<std::pair<float, Player const*>> defenders;
            defenders.reserve(20);
            for (auto const& ref : avBg->GetBgMap()->GetPlayers())
            {
                Player const* plr = ref.getSource();
                if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                    continue;
                PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                if (!plrAi || plrAi->IsRealPlayer())
                    continue;
                float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), bx, by);
                if (d <= AV_BEACON_DEFEND_RALLY_RANGE)
                    defenders.emplace_back(d, plr);
            }

            std::sort(defenders.begin(), defenders.end(), [](auto const& a, auto const& b)
            {
                if (a.first != b.first) return a.first < b.first;
                return a.second->GetObjectGuid() < b.second->GetObjectGuid();
            });

            for (size_t i = 0; i < defenders.size() && i < AV_BEACON_DEFEND_COUNT; ++i)
            {
                if (defenders[i].second == bot)
                {
                    outLoc = WorldLocation(bot->GetMapId(), bx, by, bz, 0.0f);
                    return true;
                }
            }
        }

        return false;
    }

    // Pure read-only check whether bot is assigned to escort an escaping friendly Wing Commander (4 bots within 180y, preferring up to 2 healers)
    bool IsBotAssignedToEscortAvWingCmdr(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        Position const& homeAnchor = isAlliance ? AV_BASE_ANCHOR_ALLIANCE : AV_BASE_ANCHOR_HORDE;
        Team const myTeam = bot->GetTeam();

        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_ESCORTING)
                continue;

            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            if (!GetAvWingCommanderLocation(bot, avBg, teamIdx, wcIdx, wx, wy, wz))
                continue;

            // Escort while in enemy half / still > 200y from home base
            float const dxHome = wx - homeAnchor.x;
            float const dyHome = wy - homeAnchor.y;
            if (dxHome * dxHome + dyHome * dyHome <= 200.0f * 200.0f)
                continue;

            if (sServerFacade.GetDistance2d(bot, wx, wy) > AV_WC_ESCORT_RALLY_RANGE)
                continue;

            struct WcEscortCand { Player const* plr; float dist; bool isHeal; };
            std::vector<WcEscortCand> cands;
            for (auto const& ref : avBg->GetBgMap()->GetPlayers())
            {
                Player const* plr = ref.getSource();
                if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                    continue;
                PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                if (!plrAi || plrAi->IsRealPlayer())
                    continue;
                float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), wx, wy);
                if (d <= AV_WC_ESCORT_RALLY_RANGE)
                    cands.push_back({ plr, d, PlayerbotAI::IsHeal(const_cast<Player*>(plr)) });
            }

            std::sort(cands.begin(), cands.end(), [](WcEscortCand const& a, WcEscortCand const& b)
            {
                if (a.dist != b.dist) return a.dist < b.dist;
                return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
            });

            std::vector<Player const*> selected;
            selected.reserve(AV_WC_ESCORT_COUNT);
            uint32 healersPicked = 0;
            for (WcEscortCand const& c : cands)
            {
                if (c.isHeal)
                {
                    selected.push_back(c.plr);
                    if (++healersPicked >= AV_WC_ESCORT_HEALERS || selected.size() >= AV_WC_ESCORT_COUNT)
                        break;
                }
            }
            for (WcEscortCand const& c : cands)
            {
                if (selected.size() >= AV_WC_ESCORT_COUNT)
                    break;
                if (std::find(selected.begin(), selected.end(), c.plr) == selected.end())
                    selected.push_back(c.plr);
            }

            if (std::find(selected.begin(), selected.end(), bot) != selected.end())
            {
                outLoc = WorldLocation(bot->GetMapId(), wx, wy, wz, 0.0f);
                return true;
            }
        }

        return false;
    }

    // Pure read-only rally for frontline push behind active Cavalry Charge (CAV_CHARGING) or Ground Assault (GA_MARCHING)
    bool IsBotAssignedToPushAvWave(Player* bot, BattleGroundAV const* avBg, float wx, float wy, float wz, float maxRange, uint32 maxCount, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot) || !IsValidAvCoord(wx, wy, wz))
            return false;

        if (sServerFacade.GetDistance2d(bot, wx, wy) > maxRange)
            return false;

        struct WaveCand { Player const* plr; float dist; bool isFrontline; };
        std::vector<WaveCand> cands;
        cands.reserve(24);
        Team const myTeam = bot->GetTeam();

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;
            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), wx, wy);
            if (d > maxRange)
                continue;
            uint32 const bucket = plr->GetGUIDLow() % 10;
            cands.push_back({ plr, d, (bucket >= 4) });
        }

        std::sort(cands.begin(), cands.end(), [](WaveCand const& a, WaveCand const& b)
        {
            if (a.isFrontline != b.isFrontline) return a.isFrontline;
            if (a.dist != b.dist) return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        for (size_t i = 0; i < cands.size() && i < maxCount; ++i)
        {
            if (cands[i].plr == bot)
            {
                outLoc = WorldLocation(bot->GetMapId(), wx, wy, wz, 0.0f);
                return true;
            }
        }
        return false;
    }

    // Phase 4: Pure read-only O(N) 8-bot Korrak Strike Squad (1 Tank + 2 Healers + 5 DPS, Snowfall ramp staging)
    bool IsBotAssignedToAvKorrakStrike(Player* bot, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        if (!avBg->IsKorrakEnabled() || !IsAvKorrakAlive(bot, avBg))
            return false;

        if (avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE) != TEAM_INDEX_NEUTRAL)
            return false;

        float kx = 0.0f, ky = 0.0f, kz = 0.0f;
        if (!GetAvKorrakLocation(bot, avBg, kx, ky, kz))
            return false;

        if (sServerFacade.GetDistance2d(bot, kx, ky) > AV_KORRAK_STRIKE_RALLY_RANGE)
            return false;

        // Exclude bucket 0 (fortress defenders), active Cavalry Tamers & active Mine Harvesters
        uint32 const myBucket = bot->GetGUIDLow() % 10;
        if (myBucket == 0)
            return false;

        Team const myTeam = bot->GetTeam();
        bool const isAlliance = (myTeam == ALLIANCE);
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(myTeam);

        std::vector<ObjectGuid> tamerGuids;
        tamerGuids.reserve(AV_CAV_TAME_COUNT);
        CollectAvCavalryTamerGuids(avBg, myTeam, tamerGuids);
        if (ContainsAvGuid(tamerGuids, bot->GetObjectGuid()))
            return false;

        std::vector<ObjectGuid> harvesterGuids;
        if (avBg->GetGroundAssaultState(teamIdx) == GA_COLLECTING &&
            avBg->GetTeamQuestProgress(teamIdx, 5) < avBg->GetTeamQuestQuota(5))
        {
            uint32 const ownSupplyItem = isAlliance ? AV_ITEM_IRONDEEP_SUPPLIES : AV_ITEM_COLDTOOTH_SUPPLIES;
            harvesterGuids.reserve(AV_MINE_HARVESTER_COUNT);
            CollectAvMineHarvesterGuids(avBg, myTeam, ownSupplyItem, tamerGuids, harvesterGuids);
            if (ContainsAvGuid(harvesterGuids, bot->GetObjectGuid()))
                return false;
        }

        Position const& stagePos = isAlliance ? AV_POS_KORRAK_STAGE_A : AV_POS_KORRAK_STAGE_H;

        struct KorrakCand
        {
            Player const* plr;
            bool preferredRole; // buckets 2-5
            float dist;
            bool isTank;
            bool isHeal;
        };

        std::vector<KorrakCand> cands;
        cands.reserve(32);
        uint32 alliesNearSnowfall = 0;

        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;

            float const dKorrak = sServerFacade.GetDistance2d(const_cast<Player*>(plr), kx, ky);
            float const dStage = sServerFacade.GetDistance2d(const_cast<Player*>(plr), stagePos.x, stagePos.y);
            if (dKorrak <= 45.0f || dStage <= 45.0f)
                ++alliesNearSnowfall;

            if (dKorrak > AV_KORRAK_STRIKE_RALLY_RANGE)
                continue;

            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;

            uint32 const bucket = plr->GetGUIDLow() % 10;
            if (bucket == 0)
                continue;

            ObjectGuid const guid = plr->GetObjectGuid();
            if (ContainsAvGuid(tamerGuids, guid) || ContainsAvGuid(harvesterGuids, guid))
                continue;

            bool const isTank = PlayerbotAI::IsTank(const_cast<Player*>(plr));
            bool const isHeal = !isTank && PlayerbotAI::IsHeal(const_cast<Player*>(plr));
            cands.push_back({ plr, (bucket >= 2 && bucket <= 5), dKorrak, isTank, isHeal });
        }

        std::sort(cands.begin(), cands.end(), [](KorrakCand const& a, KorrakCand const& b)
        {
            if (a.preferredRole != b.preferredRole)
                return a.preferredRole;
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        std::vector<Player const*> squad;
        squad.reserve(AV_KORRAK_STRIKE_COUNT);
        uint32 tanksPicked = 0;
        uint32 healersPicked = 0;

        for (KorrakCand const& c : cands)
        {
            if (c.isTank && tanksPicked < AV_KORRAK_STRIKE_TANKS && squad.size() < AV_KORRAK_STRIKE_COUNT)
            {
                squad.push_back(c.plr);
                ++tanksPicked;
            }
        }
        for (KorrakCand const& c : cands)
        {
            if (c.isHeal && healersPicked < AV_KORRAK_STRIKE_HEALERS && squad.size() < AV_KORRAK_STRIKE_COUNT)
            {
                squad.push_back(c.plr);
                ++healersPicked;
            }
        }
        for (KorrakCand const& c : cands)
        {
            if (squad.size() >= AV_KORRAK_STRIKE_COUNT)
                break;
            if (!c.isTank && !c.isHeal && std::find(squad.begin(), squad.end(), c.plr) == squad.end())
                squad.push_back(c.plr);
        }
        for (KorrakCand const& c : cands)
        {
            if (squad.size() >= AV_KORRAK_STRIKE_COUNT)
                break;
            if (std::find(squad.begin(), squad.end(), c.plr) == squad.end())
                squad.push_back(c.plr);
        }

        if (std::find(squad.begin(), squad.end(), bot) == squad.end())
            return false;

        Creature const* korrak = bot->GetMap()->GetCreature(avBg->GetKorrakGuid());
        bool const korrakInCombat = korrak && sServerFacade.IsAlive(const_cast<Creature*>(korrak)) && sServerFacade.IsInCombat(const_cast<Creature*>(korrak));

        if (!korrakInCombat && alliesNearSnowfall < AV_KORRAK_STAGE_MIN_ALLIES)
            outLoc = WorldLocation(bot->GetMapId(), stagePos.x, stagePos.y, stagePos.z, 0.0f);
        else
            outLoc = WorldLocation(bot->GetMapId(), kx, ky, kz, 0.0f);

        return true;
    }

    // Phase 4: Pure read-only O(N) deterministic 1-bot Zinfizzlex Shredder runner (Role 2-3 preferred, non-tamer/harvester)
    bool IsBotAssignedAvShredderRunner(Player const* bot, BattleGroundAV const* avBg, float zx, float zy)
    {
        if (!bot || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(const_cast<Player*>(bot)))
            return false;

        Team const myTeam = bot->GetTeam();
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(myTeam);
        if (!avBg->IsShreddersEnabled() || avBg->GetShredderState(teamIdx) != SHREDDER_READY)
            return false;

        if (!BotCanLaunchAvShredder(bot))
            return false;

        if (sServerFacade.GetDistance2d(const_cast<Player*>(bot), zx, zy) > AV_SHREDDER_RUNNER_RANGE)
            return false;

        std::vector<ObjectGuid> tamerGuids;
        tamerGuids.reserve(AV_CAV_TAME_COUNT);
        CollectAvCavalryTamerGuids(avBg, myTeam, tamerGuids);
        if (ContainsAvGuid(tamerGuids, bot->GetObjectGuid()))
            return false;

        std::vector<ObjectGuid> harvesterGuids;
        if (avBg->GetGroundAssaultState(teamIdx) == GA_COLLECTING &&
            avBg->GetTeamQuestProgress(teamIdx, 5) < avBg->GetTeamQuestQuota(5))
        {
            uint32 const ownSupplyItem = (myTeam == ALLIANCE) ? AV_ITEM_IRONDEEP_SUPPLIES : AV_ITEM_COLDTOOTH_SUPPLIES;
            harvesterGuids.reserve(AV_MINE_HARVESTER_COUNT);
            CollectAvMineHarvesterGuids(avBg, myTeam, ownSupplyItem, tamerGuids, harvesterGuids);
            if (ContainsAvGuid(harvesterGuids, bot->GetObjectGuid()))
                return false;
        }

        struct ShredderCand
        {
            Player const* plr;
            bool isSpec; // buckets 2-3
            float dist;
        };

        std::vector<ShredderCand> cands;
        cands.reserve(24);
        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer() || !BotCanLaunchAvShredder(plr))
                continue;
            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), zx, zy);
            if (d > AV_SHREDDER_RUNNER_RANGE)
                continue;
            ObjectGuid const guid = plr->GetObjectGuid();
            if (ContainsAvGuid(tamerGuids, guid) || ContainsAvGuid(harvesterGuids, guid))
                continue;
            uint32 const bucket = plr->GetGUIDLow() % 10;
            if (bucket == 0)
                continue;
            cands.push_back({ plr, (bucket == 2 || bucket == 3), d });
        }

        std::sort(cands.begin(), cands.end(), [](ShredderCand const& a, ShredderCand const& b)
        {
            if (a.isSpec != b.isSpec)
                return a.isSpec;
            if (a.dist != b.dist)
                return a.dist < b.dist;
            return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
        });

        return !cands.empty() && cands[0].plr == bot;
    }

    // Phase 5: Pure read-only O(N) real-player /bg & /rw tactical nudge bias (6-8 closest eligible bots, SenseThreads-safe)
    bool IsBotAssignedToAvTacticalNudge(Player* bot, AiObjectContext* context, BattleGroundAV const* avBg, WorldLocation& outLoc)
    {
        if (!bot || !context || !avBg || !avBg->GetBgMap() || !sServerFacade.IsAlive(bot))
            return false;

        BattleGround* bg = bot->GetBattleGround();
        if (!bg)
            return false;

        Team const myTeam = bot->GetTeam();
        bool const isAlliance = (myTeam == ALLIANCE);
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(myTeam);
        PvpTeamIndex const enemyTeamIdx = isAlliance ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;

        AVTacticalNudgeType const nudge = avBg->GetTeamTacticalNudge(teamIdx);
        if (nudge == NUDGE_NONE || nudge == NUDGE_TRINKET_RECALL)
            return false;

        // Never pull a bot actively escorting a tamed Cavalry mount back to the stables
        if (AI_VALUE2_EXISTS(time_t, "manual time", "av escorting mount", 0) > time(nullptr))
            return false;

        AVNodeIds const baseGyNode = isAlliance ? BG_AV_NODES_FIRSTAID_STATION : BG_AV_NODES_FROSTWOLF_HUT;
        bool const homeBaseGyEmergency = (avBg->GetNodeOwner(baseGyNode) == enemyTeamIdx) &&
                                         (avBg->GetNodeState(baseGyNode) == POINT_ASSAULTED ||
                                          avBg->GetNodeState(baseGyNode) == POINT_CONTROLLED);
        if (homeBaseGyEmergency && (bot->GetGUIDLow() % 10) == 0 && nudge != NUDGE_DEFEND_BASE)
            return false;

        uint32 const mapId = bot->GetMapId();
        WorldLocation targetLoc;
        bool hasTarget = false;
        float maxRange = 500.0f;
        uint32 maxBots = 8;

        switch (nudge)
        {
            case NUDGE_DEFEND_BASE:
            {
                maxRange = 500.0f;
                maxBots = 8;
                auto const& defTable = isAlliance ? AV_AllianceDefendObjectives : AV_HordeDefendObjectives;
                for (auto const& [nodeId, nodeStatus, locationName] : defTable)
                {
                    if (!bg->IsActiveEvent(nodeId, nodeStatus))
                        continue;
                    if (sRandomPlayerbotMgr.GetNamedLocation(locationName, targetLoc))
                    {
                        hasTarget = true;
                        break;
                    }
                }
                if (!hasTarget)
                {
                    char const* baseGyName = isAlliance ? "AV_STORMPIKE_AID_STATION" : "AV_FROSTWOLF_RELIEF_HUT";
                    hasTarget = sRandomPlayerbotMgr.GetNamedLocation(baseGyName, targetLoc);
                }
                break;
            }
            case NUDGE_SNOWFALL_KORRAK:
            {
                maxRange = 500.0f;
                maxBots = 8;
                if (IsAvKorrakAlive(bot, avBg) && avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE) == TEAM_INDEX_NEUTRAL)
                {
                    float kx = 0.0f, ky = 0.0f, kz = 0.0f;
                    if (GetAvKorrakLocation(bot, avBg, kx, ky, kz))
                    {
                        Position const& stagePos = isAlliance ? AV_POS_KORRAK_STAGE_A : AV_POS_KORRAK_STAGE_H;
                        Creature const* korrak = bot->GetMap()->GetCreature(avBg->GetKorrakGuid());
                        bool const korrakInCombat = korrak && sServerFacade.IsAlive(const_cast<Creature*>(korrak)) && sServerFacade.IsInCombat(const_cast<Creature*>(korrak));
                        uint32 alliesNear = 0;
                        if (!korrakInCombat)
                        {
                            for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                            {
                                Player const* plr = ref.getSource();
                                if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                                    continue;
                                if (sServerFacade.GetDistance2d(const_cast<Player*>(plr), kx, ky) <= 45.0f ||
                                    sServerFacade.GetDistance2d(const_cast<Player*>(plr), stagePos.x, stagePos.y) <= 45.0f)
                                    ++alliesNear;
                            }
                        }
                        if (!korrakInCombat && alliesNear < AV_KORRAK_STAGE_MIN_ALLIES)
                            targetLoc = WorldLocation(mapId, stagePos.x, stagePos.y, stagePos.z, 0.0f);
                        else
                            targetLoc = WorldLocation(mapId, kx, ky, kz, 0.0f);
                        hasTarget = true;
                    }
                }
                if (!hasTarget)
                    hasTarget = sRandomPlayerbotMgr.GetNamedLocation("AV_SNOWFALL_GRAVEYARD", targetLoc);
                break;
            }
            case NUDGE_ELEMENTAL:
            {
                maxRange = 600.0f;
                maxBots = 8;
                AVElementalState const myElem = avBg->GetElementalState(teamIdx);
                AVElementalState const enemyElem = avBg->GetElementalState(enemyTeamIdx);
                float ex = 0.0f, ey = 0.0f, ez = 0.0f;
                if ((myElem == ELEM_SUMMONED_STAGING || myElem == ELEM_MARCHING) &&
                    GetAvElementalBossLocation(bot, avBg, teamIdx, ex, ey, ez))
                {
                    targetLoc = WorldLocation(mapId, ex, ey, ez, 0.0f);
                    hasTarget = true;
                }
                else if (myElem == ELEM_RITUAL_READY)
                {
                    GameObject* dummyAltar = nullptr;
                    if (GetAvElementalRitualLocation(bot, avBg, teamIdx, ex, ey, ez, dummyAltar))
                    {
                        targetLoc = WorldLocation(mapId, ex, ey, ez, 0.0f);
                        hasTarget = true;
                    }
                }
                else if ((myElem == ELEM_ESCORT_READY || myElem == ELEM_ESCORTING) &&
                         GetAvElementalSummonerLocation(bot, avBg, teamIdx, ex, ey, ez))
                {
                    targetLoc = WorldLocation(mapId, ex, ey, ez, 0.0f);
                    hasTarget = true;
                }
                else if (myElem == ELEM_COLLECTING &&
                         bot->GetItemCount(isAlliance ? AV_ITEM_STORM_CRYSTAL : AV_ITEM_STORMPIKE_BLOOD) >= 1)
                {
                    Position const& sumPos = isAlliance ? AV_POS_RENFERAL : AV_POS_THURLOGA;
                    targetLoc = WorldLocation(mapId, sumPos.x, sumPos.y, sumPos.z, 0.0f);
                    hasTarget = true;
                }
                else if ((enemyElem == ELEM_SUMMONED_STAGING || enemyElem == ELEM_MARCHING) &&
                         GetAvElementalBossLocation(bot, avBg, enemyTeamIdx, ex, ey, ez))
                {
                    targetLoc = WorldLocation(mapId, ex, ey, ez, 0.0f);
                    hasTarget = true;
                }
                else
                {
                    Position const& fosPos = isAlliance ? AV_POS_RITUAL_ALLIANCE : AV_POS_RITUAL_HORDE;
                    targetLoc = WorldLocation(mapId, fosPos.x, fosPos.y, fosPos.z, 0.0f);
                    hasTarget = true;
                }
                break;
            }
            case NUDGE_CAVALRY:
            {
                maxRange = 500.0f;
                maxBots = 6;
                AVCavalryState const cavState = avBg->GetCavalryState(teamIdx);
                if (cavState == CAV_CHARGING)
                {
                    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
                    avBg->GetCavalryPos(teamIdx, cx, cy, cz);
                    if (IsValidAvCoord(cx, cy, cz))
                    {
                        targetLoc = WorldLocation(mapId, cx, cy, cz, 0.0f);
                        hasTarget = true;
                    }
                }
                if (!hasTarget)
                {
                    Position const& cavPos = (cavState == CAV_READY)
                        ? (isAlliance ? AV_POS_RAM_COMMANDER : AV_POS_WOLF_COMMANDER)
                        : (isAlliance ? AV_POS_SP_STABLE_MASTER : AV_POS_FW_STABLE_MASTER);
                    targetLoc = WorldLocation(mapId, cavPos.x, cavPos.y, cavPos.z, 0.0f);
                    hasTarget = true;
                }
                break;
            }
            case NUDGE_MINES:
            {
                maxRange = 600.0f;
                maxBots = 6;
                AVMineIds const ownMine = isAlliance ? BG_AV_IRONDEEP_MINE_ID : BG_AV_COLDTOOTH_MINE_ID;
                Position const* mineWps = isAlliance ? AV_IRONDEEP_PATROL_WPS : AV_COLDTOOTH_PATROL_WPS;
                uint32 const wpIdx = (avBg->GetMineOwner(ownMine) == teamIdx)
                    ? ((static_cast<uint32>(time(nullptr) / 20) + bot->GetGUIDLow()) % 4)
                    : 3u;
                targetLoc = WorldLocation(mapId, mineWps[wpIdx].x, mineWps[wpIdx].y, mineWps[wpIdx].z, 0.0f);
                hasTarget = true;
                break;
            }
            case NUDGE_SHREDDER:
            {
                maxRange = 500.0f;
                maxBots = 6;
                if (!avBg->IsShreddersEnabled())
                    return false;
                if (avBg->GetShredderState(teamIdx) == SHREDDER_ACTIVE)
                {
                    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
                    avBg->GetShredderPos(teamIdx, sx, sy, sz);
                    if (IsValidAvCoord(sx, sy, sz))
                    {
                        targetLoc = WorldLocation(mapId, sx, sy, sz, 0.0f);
                        hasTarget = true;
                    }
                }
                else if (avBg->GetShredderState(teamIdx) == SHREDDER_READY)
                {
                    float zx = 0.0f, zy = 0.0f, zz = 0.0f;
                    if (GetAvZinfizzlexLocation(avBg, zx, zy, zz))
                    {
                        targetLoc = WorldLocation(mapId, zx, zy, zz, 0.0f);
                        hasTarget = true;
                    }
                }
                else if (avBg->GetShredderState(enemyTeamIdx) == SHREDDER_ACTIVE)
                {
                    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
                    avBg->GetShredderPos(enemyTeamIdx, sx, sy, sz);
                    if (IsValidAvCoord(sx, sy, sz))
                    {
                        targetLoc = WorldLocation(mapId, sx, sy, sz, 0.0f);
                        hasTarget = true;
                    }
                }
                break;
            }
            case NUDGE_PUSH_OFFENSE:
            {
                maxRange = 600.0f;
                maxBots = 8;
                auto const& atkTable = isAlliance ? AV_AllianceAttackObjectives : AV_HordeAttackObjectives;
                for (auto const& [nodeId, nodeStatus, locationName] : atkTable)
                {
                    if (!bg->IsActiveEvent(nodeId, nodeStatus))
                        continue;
                    if (sRandomPlayerbotMgr.GetNamedLocation(locationName, targetLoc))
                    {
                        hasTarget = true;
                        break;
                    }
                }
                if (!hasTarget && !avBg->IsEarlyRushProtected())
                {
                    if (Creature* pBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(isAlliance ? BG_AV_BOSS_H : BG_AV_BOSS_A, 0)))
                    {
                        targetLoc = WorldLocation(pBoss->GetMapId(), pBoss->GetPosition());
                        hasTarget = true;
                    }
                }
                break;
            }
            default:
                return false;
        }

        if (!hasTarget)
            return false;

        if (sServerFacade.GetDistance2d(bot, targetLoc.coord_x, targetLoc.coord_y) > maxRange)
            return false;

        std::vector<ObjectGuid> tamerGuids;
        if (nudge != NUDGE_CAVALRY)
        {
            tamerGuids.reserve(AV_CAV_TAME_COUNT);
            CollectAvCavalryTamerGuids(avBg, myTeam, tamerGuids);
            if (ContainsAvGuid(tamerGuids, bot->GetObjectGuid()))
                return false;
        }

        std::vector<std::pair<float, Player const*>> cands;
        cands.reserve(28);
        for (auto const& ref : avBg->GetBgMap()->GetPlayers())
        {
            Player const* plr = ref.getSource();
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != myTeam || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                continue;
            PlayerbotAI* plrAi = plr->GetPlayerbotAI();
            if (!plrAi || plrAi->IsRealPlayer())
                continue;
            if (homeBaseGyEmergency && (plr->GetGUIDLow() % 10) == 0 && nudge != NUDGE_DEFEND_BASE)
                continue;
            if (!tamerGuids.empty() && ContainsAvGuid(tamerGuids, plr->GetObjectGuid()))
                continue;
            float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), targetLoc.coord_x, targetLoc.coord_y);
            if (d <= maxRange)
                cands.emplace_back(d, plr);
        }

        std::sort(cands.begin(), cands.end(), [](auto const& a, auto const& b)
        {
            if (a.first != b.first)
                return a.first < b.first;
            return a.second->GetObjectGuid() < b.second->GetObjectGuid();
        });

        for (size_t i = 0; i < cands.size() && i < maxBots; ++i)
        {
            if (cands[i].second == bot)
            {
                outLoc = targetLoc;
                return true;
            }
        }

        return false;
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
        Creature* hideCreature = nullptr; // Phase 3: dead lootable enemy 10990 Ram / 10981 Frostwolf
        ObjectGuid guid;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        bool IsValid() const { return deadPlayer != nullptr || corpse != nullptr || hideCreature != nullptr; }
    };

    // Pure read-only scan over BG map players, their corpses, and dead enemy Ram/Wolf hide corpses (100% SenseThreads-safe)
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
                        best.hideCreature = nullptr;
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
                        best.hideCreature = nullptr;
                        best.guid = guid;
                        best.x = corpse->GetPositionX();
                        best.y = corpse->GetPositionY();
                        best.z = corpse->GetPositionZ();
                    }
                }
            }
        }

        // Case 3 (Phase 3 & 4): Dead lootable enemy 10990 Ram / 10981 Frostwolf (Hides) or Korrak 12159 (Skull of Korrak 18148)
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(myTeam);
        bool const wantHideLoot = avBg->GetCavalryState(teamIdx) == CAV_COLLECTING &&
                                  avBg->GetTeamQuestProgress(teamIdx, 7) < avBg->GetTeamQuestQuota(7);
        bool const wantKorrakLoot = avBg->IsKorrakEnabled() && !bot->HasItemCount(AV_ITEM_SKULL_OF_KORRAK, 1);
        if (wantHideLoot || wantKorrakLoot)
        {
            uint32 const targetMountEntry = (myTeam == ALLIANCE) ? AV_NPC_FROSTWOLF : AV_NPC_ALTERAC_RAM;
            std::list<ObjectGuid> corpses = AI_VALUE(std::list<ObjectGuid>, "nearest corpses");
            for (ObjectGuid const& guid : corpses)
            {
                if (!guid.IsCreature())
                    continue;
                Creature* c = bot->GetMap()->GetCreature(guid);
                if (!c || !c->IsInWorld() || c->IsAlive())
                    continue;
                uint32 const entry = c->GetEntry();
                bool const validTarget = (wantHideLoot && entry == targetMountEntry) ||
                                         (wantKorrakLoot && entry == AV_NPC_KORRAK);
                if (!validTarget)
                    continue;
                if (!c->HasFlag(UNIT_DYNAMIC_FLAGS, UNIT_DYNFLAG_LOOTABLE))
                    continue;
                if (!c->IsTappedBy(bot))
                    continue;

                float const distSq = bot->GetDistance(c, true, DIST_CALC_NONE);
                if (distSq <= bestDistSq)
                {
                    std::string const ignoreKey = "av ignore insignia " + std::to_string(guid.GetRawValue());
                    if (AI_VALUE2_EXISTS(time_t, "manual time", ignoreKey, 0) <= now)
                    {
                        bestDistSq = distSq;
                        best.deadPlayer = nullptr;
                        best.corpse = nullptr;
                        best.hideCreature = c;
                        best.guid = guid;
                        best.x = c->GetPositionX();
                        best.y = c->GetPositionY();
                        best.z = c->GetPositionZ();
                    }
                }
            }
        }
#endif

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

        // 0b. Phase 3 Wing Commander Air Strike Ready (WC_AIRSTRIKE_READY) -> 1 base-area OOC bot grabs Beacon via gossip option 0
        if (CanBotLaunchAvWarMachine(bot))
        {
            static uint32 const allyWcEntries[3]  = { AV_NPC_WC_SLIDORE, AV_NPC_WC_VIPORE, AV_NPC_WC_ICHMAN };
            static uint32 const hordeWcEntries[3] = { AV_NPC_WC_GUSE, AV_NPC_WC_JEZTOR, AV_NPC_WC_MULVERICK };
            for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
            {
                if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_AIRSTRIKE_READY)
                    continue;

                uint32 const beaconItemId = avBg->GetBeaconItemId(teamIdx, wcIdx);
                if (!beaconItemId || CountFriendlyBotsWithItem(avBg, bot->GetTeam(), beaconItemId) > 0)
                    continue;

                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                if (!GetAvWingCommanderLocation(bot, avBg, teamIdx, wcIdx, wx, wy, wz))
                    continue;
                Position const wcPos = { wx, wy, wz, 0.0f };
                if (!isNearEnough(wcPos))
                    continue;

                bool assignedGrabber = (sServerFacade.GetDistance2d(bot, wcPos.x, wcPos.y) <= 10.0f);
                if (!assignedGrabber && avBg->GetBgMap())
                {
                    struct GrabCand { Player const* plr; bool isSpec; float dist; };
                    std::vector<GrabCand> cands;
                    for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                    {
                        Player const* plr = ref.getSource();
                        if (!plr || !plr->IsInWorld() || plr->GetTeam() != bot->GetTeam() ||
                            !sServerFacade.IsAlive(const_cast<Player*>(plr)) || sServerFacade.IsInCombat(const_cast<Player*>(plr)))
                            continue;
                        PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                        if (!plrAi || plrAi->IsRealPlayer() || !CanBotLaunchAvWarMachine(plr))
                            continue;
                        float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), wcPos.x, wcPos.y);
                        if (d <= AV_TURNIN_BASE_RADIUS)
                        {
                            uint32 const b = plr->GetGUIDLow() % 10;
                            cands.push_back({ plr, (b == 2 || b == 3), d });
                        }
                    }
                    std::sort(cands.begin(), cands.end(), [](GrabCand const& a, GrabCand const& b)
                    {
                        if (a.isSpec != b.isSpec) return a.isSpec;
                        if (a.dist != b.dist) return a.dist < b.dist;
                        return a.plr->GetObjectGuid() < b.plr->GetObjectGuid();
                    });
                    if (!cands.empty() && cands[0].plr == bot)
                        assignedGrabber = true;
                }

                if (assignedGrabber)
                {
                    candidate.npcEntry = isAlliance ? allyWcEntries[wcIdx] : hordeWcEntries[wcIdx];
                    candidate.npcGuid = avBg->GetWingCommanderGuid(teamIdx, wcIdx);
                    candidate.npcPos = wcPos;
                    candidate.isGossipLaunch = true;
                    return candidate;
                }
            }
        }

        // 0c. Phase 3 Cavalry Ready (CAV_READY) -> nearest 1-2 nearby OOC bots launch Cavalry Charge on 13577 / 13441
        if (avBg->GetCavalryState(teamIdx) == CAV_READY)
        {
            Position const& cavPos = isAlliance ? AV_POS_RAM_COMMANDER : AV_POS_WOLF_COMMANDER;
            // Horde 13441 is 322y south of Frostwolf Village: require <= 120y so moveToObjective rides the stables road first
            bool const nearCavCmdr = isAlliance
                ? isNearEnough(cavPos)
                : (!requireBaseProximity || sServerFacade.GetDistance2d(bot, cavPos.x, cavPos.y) <= 120.0f);
            float const cavScanRadius = isAlliance ? AV_TURNIN_BASE_RADIUS : 120.0f;
            if (nearCavCmdr)
            {
                bool assignedLauncher = (sServerFacade.GetDistance2d(bot, cavPos.x, cavPos.y) <= 15.0f);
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
                        float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), cavPos.x, cavPos.y);
                        if (d <= cavScanRadius)
                            launchers.emplace_back(d, plr);
                    }
                    std::sort(launchers.begin(), launchers.end(), [](auto const& a, auto const& b)
                    {
                        if (a.first != b.first) return a.first < b.first;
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
                    candidate.npcEntry = isAlliance ? AV_NPC_RAM_COMMANDER : AV_NPC_WOLF_COMMANDER;
                    candidate.npcPos = cavPos;
                    candidate.isGossipLaunch = true;
                    return candidate;
                }
            }
        }

        // 0d. Phase 3 Ground Assault Ready (GA_READY) -> Attack Orders from QM (12096/12097) + 6846/6901 or gossip at Teravaine (13446) / Garrick (13449)
        if (avBg->GetGroundAssaultState(teamIdx) == GA_READY)
        {
            uint32 const ordersItem = isAlliance ? AV_ITEM_SP_ATTACK_ORDERS : AV_ITEM_FW_ATTACK_ORDERS;
            uint32 const ordersQuest = isAlliance ? AV_QUEST_BEGIN_ATTACK_A : AV_QUEST_LAUNCH_ATTACK_H;
            uint32 const marshalEntry = isAlliance ? AV_NPC_TERAVAINE : AV_NPC_GARRICK;
            Position const& marshalPos = isAlliance ? AV_POS_TERAVAINE : AV_POS_GARRICK;
            Position const& qmPos = isAlliance ? AV_POS_STORMPIKE_QM : AV_POS_FROSTWOLF_QM;

            if (bot->HasItemCount(ordersItem, 1))
            {
                if (!requireBaseProximity || sServerFacade.GetDistance2d(bot, marshalPos.x, marshalPos.y) <= AV_TURNIN_BASE_RADIUS)
                {
                    candidate.npcEntry = marshalEntry;
                    candidate.npcPos = marshalPos;
                    if (CanBotCompleteAutoQuest(bot, ordersQuest))
                    {
                        candidate.questId = ordersQuest;
                        candidate.itemId = ordersItem;
                        candidate.itemCountReq = 1;
                        candidate.requiresAccept = false;
                        candidate.isGossipLaunch = false;
                    }
                    else
                    {
                        candidate.isGossipLaunch = true;
                    }
                    return candidate;
                }
            }
            else if (sServerFacade.GetDistance2d(bot, marshalPos.x, marshalPos.y) <= 60.0f)
            {
                // Passing right by Teravaine / Garrick while GA_READY -> direct gossip launch!
                candidate.npcEntry = marshalEntry;
                candidate.npcPos = marshalPos;
                candidate.isGossipLaunch = true;
                return candidate;
            }
            else if (CountFriendlyBotsWithItem(avBg, bot->GetTeam(), ordersItem) == 0 && isNearEnough(qmPos))
            {
                // Closest base-area OOC bot grabs Attack Orders from Quartermaster (12096/12097)
                bool assignedOrderRunner = (sServerFacade.GetDistance2d(bot, qmPos.x, qmPos.y) <= 15.0f);
                if (!assignedOrderRunner && avBg->GetBgMap())
                {
                    std::vector<std::pair<float, Player const*>> runners;
                    for (auto const& ref : avBg->GetBgMap()->GetPlayers())
                    {
                        Player const* plr = ref.getSource();
                        if (!plr || !plr->IsInWorld() || plr->GetTeam() != bot->GetTeam() ||
                            !sServerFacade.IsAlive(const_cast<Player*>(plr)) || sServerFacade.IsInCombat(const_cast<Player*>(plr)))
                            continue;
                        PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                        if (!plrAi || plrAi->IsRealPlayer())
                            continue;
                        float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), qmPos.x, qmPos.y);
                        if (d <= AV_TURNIN_BASE_RADIUS)
                            runners.emplace_back(d, plr);
                    }
                    std::sort(runners.begin(), runners.end(), [](auto const& a, auto const& b)
                    {
                        if (a.first != b.first) return a.first < b.first;
                        return a.second->GetObjectGuid() < b.second->GetObjectGuid();
                    });
                    if (!runners.empty() && runners[0].second == bot)
                        assignedOrderRunner = true;
                }
                if (assignedOrderRunner)
                {
                    candidate.npcEntry = isAlliance ? AV_NPC_STORMPIKE_QM : AV_NPC_FROSTWOLF_QM;
                    candidate.npcPos = qmPos;
                    candidate.isGossipLaunch = true;
                    return candidate;
                }
            }
        }

        // 0e. Phase 4 Zinfizzlex Autonomous Shredder Launch (SHREDDER_READY) -> option 0 consuming 20 Scraps or 10 Mine Supplies
        if (avBg->IsShreddersEnabled() &&
            avBg->GetShredderState(teamIdx) == SHREDDER_READY &&
            BotCanLaunchAvShredder(bot))
        {
            float zx = 0.0f, zy = 0.0f, zz = 0.0f;
            if (GetAvZinfizzlexLocation(avBg, zx, zy, zz))
            {
                float const distToZin = sServerFacade.GetDistance2d(bot, zx, zy);
                if (!requireBaseProximity || distToZin <= 120.0f)
                {
                    if (distToZin <= 15.0f || IsBotAssignedAvShredderRunner(bot, avBg, zx, zy))
                    {
                        candidate.npcEntry = AV_NPC_ZINFIZZLEX;
                        candidate.npcPos = { zx, zy, zz, 0.0f };
                        candidate.isGossipLaunch = true;
                        return candidate;
                    }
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

        // 3. Wing Commander Fleet Turn-Ins (>= 1 Flesh/Medals at base, >= 3 from afar when WC_AT_BASE)
        for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
        {
            if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_AT_BASE)
                continue;

            uint32 const fleetProg = avBg->GetTeamQuestProgress(teamIdx, 1 + wcIdx);
            uint32 const fleetQuota = avBg->GetTeamQuestQuota(1 + wcIdx);
            if (fleetProg >= fleetQuota)
                continue;

            static uint32 const allyWcEntries[3] = { AV_NPC_WC_SLIDORE, AV_NPC_WC_VIPORE, AV_NPC_WC_ICHMAN };
            static uint32 const allyWcItems[3]   = { AV_ITEM_MEDAL_SOLDIER, AV_ITEM_MEDAL_LIEUTENANT, AV_ITEM_MEDAL_COMMANDER };
            static uint32 const allyWcQuests[3]  = { BG_AV_QUEST_SLIDORES_FLEET, BG_AV_QUEST_VIPORES_FLEET, BG_AV_QUEST_ICHMANS_FLEET };

            static uint32 const hordeWcEntries[3] = { AV_NPC_WC_GUSE, AV_NPC_WC_JEZTOR, AV_NPC_WC_MULVERICK };
            static uint32 const hordeWcItems[3]   = { AV_ITEM_FLESH_SOLDIER, AV_ITEM_FLESH_LIEUTENANT, AV_ITEM_FLESH_COMMANDER };
            static uint32 const hordeWcQuests[3]  = { BG_AV_QUEST_GUSES_FLEET, BG_AV_QUEST_JEZTORS_FLEET, BG_AV_QUEST_MULVERICKS_FLEET };

            uint32 const itemId = isAlliance ? allyWcItems[wcIdx] : hordeWcItems[wcIdx];
            uint32 const questId = isAlliance ? allyWcQuests[wcIdx] : hordeWcQuests[wcIdx];
            uint32 const minCount = requireBaseProximity ? 1u : std::min<uint32>(3u, std::max<uint32>(1u, fleetQuota - fleetProg));
            if (bot->GetItemCount(itemId) < minCount || !CanBotCompleteAutoQuest(bot, questId))
                continue;

            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            Position wcPos = isAlliance ? AV_POS_WC_HOME_ALLY[wcIdx] : AV_POS_WC_HOME_HORDE[wcIdx];
            if (GetAvWingCommanderLocation(bot, avBg, teamIdx, wcIdx, wx, wy, wz))
                wcPos = { wx, wy, wz, 0.0f };

            if (!isNearEnough(wcPos))
                continue;

            candidate.npcEntry = isAlliance ? allyWcEntries[wcIdx] : hordeWcEntries[wcIdx];
            candidate.npcGuid = avBg->GetWingCommanderGuid(teamIdx, wcIdx);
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
            // Horde 13441 is 322y south of Frostwolf Village: require <= 120y so moveToObjective rides the stables road first
            bool const nearCavCmdr = isAlliance
                ? isNearEnough(cavPos)
                : (!requireBaseProximity || sServerFacade.GetDistance2d(bot, cavPos.x, cavPos.y) <= 120.0f);

            if (nearCavCmdr && bot->GetItemCount(hideItem) >= 1 && CanBotCompleteAutoQuest(bot, hideQuest))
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

        // 6. Phase 4 Base-Transit ONLY: 8 Racial Trophies (18142..18147, 18206, 18207) & Skull of Korrak (18148)
        if (requireBaseProximity)
        {
            if (avBg->IsRacialTrophiesEnabled())
            {
                struct AvTrophyTurnIn
                {
                    uint32 itemId;
                    uint32 introQuest;
                    uint32 repeatQuest;
                    uint32 npcEntry;
                    Position npcPos;
                };

                static AvTrophyTurnIn const allyTrophies[4] =
                {
                    { AV_ITEM_TROPHY_TROLL_MOJO,  7365, 7425, AV_NPC_ATHRAMANIS,      AV_POS_ATHRAMANIS },
                    { AV_ITEM_TROPHY_UNDEAD_HRT,  7366, 7426, AV_NPC_ATHRAMANIS,      AV_POS_ATHRAMANIS },
                    { AV_ITEM_TROPHY_TAUREN_HOOF, 7364, 7424, AV_NPC_DIRK_SWINDLE,    AV_POS_DIRK_SWINDLE },
                    { AV_ITEM_TROPHY_ORC_TOOTH,   7402, 7428, AV_NPC_NOREG_STORMPIKE, AV_POS_NOREG_STORMPIKE }
                };
                static AvTrophyTurnIn const hordeTrophies[4] =
                {
                    { AV_ITEM_TROPHY_NE_HEAD,     7361, 7421, AV_NPC_NAJAK_HEXXEN,     AV_POS_NAJAK_HEXXEN },
                    { AV_ITEM_TROPHY_HUMAN_BONE,  7363, 7423, AV_NPC_NAJAK_HEXXEN,     AV_POS_NAJAK_HEXXEN },
                    { AV_ITEM_TROPHY_GNOME_HAIR,  7362, 7422, AV_NPC_RAVAK_GRIMTOTEM,  AV_POS_RAVAK_GRIMTOTEM },
                    { AV_ITEM_TROPHY_DWARF_SPINE, 7401, 7427, AV_NPC_YAZRA_BLOODSNARL, AV_POS_YAZRA_BLOODSNARL }
                };

                AvTrophyTurnIn const* table = isAlliance ? allyTrophies : hordeTrophies;
                for (uint32 i = 0; i < 4; ++i)
                {
                    AvTrophyTurnIn const& t = table[i];
                    if (bot->GetItemCount(t.itemId) < 1 || !isNearEnough(t.npcPos))
                        continue;

                    // Try Method=2 intro quest first (also unlocks PrevQuestId=7401/7402 for 7427/7428)
                    if (t.introQuest && !bot->GetQuestRewardStatus(t.introQuest) && CanBotCompleteMethod2Quest(bot, t.introQuest))
                    {
                        candidate.npcEntry = t.npcEntry;
                        candidate.questId = t.introQuest;
                        candidate.itemId = t.itemId;
                        candidate.itemCountReq = 1;
                        candidate.npcPos = t.npcPos;
                        candidate.requiresAccept = true;
                        return candidate;
                    }

                    if (Quest const* repQ = sObjectMgr.GetQuestTemplate(t.repeatQuest))
                    {
                        if (bot->CanTakeQuest(repQ, false) && bot->CanRewardQuest(repQ, false))
                        {
                            candidate.npcEntry = t.npcEntry;
                            candidate.questId = t.repeatQuest;
                            candidate.itemId = t.itemId;
                            candidate.itemCountReq = 1;
                            candidate.npcPos = t.npcPos;
                            candidate.requiresAccept = false;
                            return candidate;
                        }
                    }
                }
            }

            if (avBg->IsKorrakEnabled() && bot->GetItemCount(AV_ITEM_SKULL_OF_KORRAK) >= 1)
            {
                uint32 const korrakQuest = isAlliance ? 7382 : 7381;
                uint32 const korrakNpc = isAlliance ? AV_NPC_NOREG_STORMPIKE : AV_NPC_YAZRA_BLOODSNARL;
                Position const& korrakNpcPos = isAlliance ? AV_POS_NOREG_STORMPIKE : AV_POS_YAZRA_BLOODSNARL;
                if (isNearEnough(korrakNpcPos))
                {
                    if (Quest const* repQ = sObjectMgr.GetQuestTemplate(korrakQuest))
                    {
                        if (bot->CanTakeQuest(repQ, false) && bot->CanRewardQuest(repQ, false))
                        {
                            candidate.npcEntry = korrakNpc;
                            candidate.questId = korrakQuest;
                            candidate.itemId = AV_ITEM_SKULL_OF_KORRAK;
                            candidate.itemCountReq = 1;
                            candidate.npcPos = korrakNpcPos;
                            candidate.requiresAccept = false;
                            return candidate;
                        }
                    }
                }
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

        // Reason 1b (Phase 5): Real-player /bg "trinket" / "recall" tactical nudge (capped <= AV_RECALL_MAX_SIMULTANEOUS = 8)
        if (avBg->GetTeamTacticalNudge(teamIdx) == NUDGE_TRINKET_RECALL)
        {
            float rx = 0.0f, ry = 0.0f, rz = 0.0f;
            GameObject* altarGo = nullptr;
            uint32 screenSlot = 0;
            WorldLocation dummyLoc;
            uint32 const ordersItem = isAlliance ? AV_ITEM_SP_ATTACK_ORDERS : AV_ITEM_FW_ATTACK_ORDERS;
            if (EvaluateAvSummoningRitualRole(bot, avBg, rx, ry, rz, altarGo, screenSlot) == AvRitualRole::NONE &&
                !IsBotAssignedToAvElementalEscort(bot, avBg, dummyLoc) &&
                !IsBotAssignedToAvElementalVanguard(bot, avBg, dummyLoc) &&
                FindAvBeaconTask(bot, avBg, false).type != AvBeaconTaskType::PLANT_FRIENDLY &&
                !(avBg->GetGroundAssaultState(teamIdx) == GA_READY && bot->HasItemCount(ordersItem, 1)))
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

        // Reason 2: War-chest delivery (>= 40 Armor Scraps OR >= 15 Crystals/Blood OR actionable Flesh/Medals for WC_AT_BASE)
        bool const heavyScraps = bot->GetItemCount(AV_ITEM_ARMOR_SCRAPS) >= 40 &&
                                 avBg->GetTeamQuestProgress(teamIdx, 0) < avBg->GetTeamQuestQuota(0);
        uint32 const elemItem = isAlliance ? AV_ITEM_STORM_CRYSTAL : AV_ITEM_STORMPIKE_BLOOD;
        bool const heavyElem = bot->GetItemCount(elemItem) >= 15 &&
                               avBg->GetElementalState(teamIdx) == ELEM_COLLECTING &&
                               avBg->GetTeamQuestProgress(teamIdx, 4) < avBg->GetTeamQuestQuota(4);
        bool heavyFleet = false;
        {
            static uint32 const allyFleetItems[3]  = { AV_ITEM_MEDAL_SOLDIER, AV_ITEM_MEDAL_LIEUTENANT, AV_ITEM_MEDAL_COMMANDER };
            static uint32 const hordeFleetItems[3] = { AV_ITEM_FLESH_SOLDIER, AV_ITEM_FLESH_LIEUTENANT, AV_ITEM_FLESH_COMMANDER };
            uint32 const* fleetItems = isAlliance ? allyFleetItems : hordeFleetItems;
            for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
            {
                if (avBg->GetWingCommanderState(teamIdx, wcIdx) != WC_AT_BASE)
                    continue;
                uint32 const prog = avBg->GetTeamQuestProgress(teamIdx, 1 + wcIdx);
                uint32 const quota = avBg->GetTeamQuestQuota(1 + wcIdx);
                if (prog >= quota)
                    continue;
                uint32 const minRecall = std::min<uint32>(5u, std::max<uint32>(1u, quota - prog));
                if (bot->GetItemCount(fleetItems[wcIdx]) >= minRecall)
                {
                    heavyFleet = true;
                    break;
                }
            }
        }

        if ((heavyScraps || heavyElem || heavyFleet) && !IsBotNearContestedFriendlyNode(bot, avBg, 50.0f))
        {
            // Do not abandon an active summoning ritual, escort, Elemental vanguard, Beacon run, Attack Orders run, or Shredder run
            float rx = 0.0f, ry = 0.0f, rz = 0.0f;
            GameObject* altarGo = nullptr;
            uint32 screenSlot = 0;
            WorldLocation dummyLoc;
            uint32 const ordersItem = isAlliance ? AV_ITEM_SP_ATTACK_ORDERS : AV_ITEM_FW_ATTACK_ORDERS;
            bool isShredderRunner = false;
            if (avBg->IsShreddersEnabled() && avBg->GetShredderState(teamIdx) == SHREDDER_READY && BotCanLaunchAvShredder(bot))
            {
                float zx = 0.0f, zy = 0.0f, zz = 0.0f;
                if (GetAvZinfizzlexLocation(avBg, zx, zy, zz))
                    isShredderRunner = IsBotAssignedAvShredderRunner(bot, avBg, zx, zy);
            }
            if (!isShredderRunner &&
                EvaluateAvSummoningRitualRole(bot, avBg, rx, ry, rz, altarGo, screenSlot) == AvRitualRole::NONE &&
                !IsBotAssignedToAvElementalEscort(bot, avBg, dummyLoc) &&
                !IsBotAssignedToAvElementalVanguard(bot, avBg, dummyLoc) &&
                FindAvBeaconTask(bot, avBg, false).type != AvBeaconTaskType::PLANT_FRIENDLY &&
                !(avBg->GetGroundAssaultState(teamIdx) == GA_READY && bot->HasItemCount(ordersItem, 1)))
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
                                  (bot->GetItemCount(AV_ITEM_IRONDEEP_SUPPLIES) >= 1 || IsBotAssignedAvMineHarvester(bot, avBg, AV_ITEM_IRONDEEP_SUPPLIES)) &&
                                  (sServerFacade.GetDistance2d(bot, AV_IRONDEEP_PATROL_WPS[1].x, AV_IRONDEEP_PATROL_WPS[1].y) <= 220.0f);

        bool const wantColdtooth = (avBg->GetMineOwner(BG_AV_COLDTOOTH_MINE_ID) == teamIdx) &&
                                   (avBg->GetTeamQuestProgress(teamIdx, coldtoothSlot) < avBg->GetTeamQuestQuota(coldtoothSlot)) &&
                                   (bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) < 10) &&
                                   (bot->GetItemCount(AV_ITEM_COLDTOOTH_SUPPLIES) >= 1 || IsBotAssignedAvMineHarvester(bot, avBg, AV_ITEM_COLDTOOTH_SUPPLIES)) &&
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
        static std::mutex s_recentRecallsMutex;
        std::lock_guard<std::mutex> lock(s_recentRecallsMutex);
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

bool BGTactics::SelectAvWarMachineObjective(WorldLocation& objectiveLocation)
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg || !bot->IsAlive())
        return false;

    bool const isAlliance = (bot->GetTeam() == ALLIANCE);
    PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
    uint32 const mapId = bot->GetMapId();

    // 1. Friendly Beacon Carrier -> ride to Spell Focus GO to plant Beacon
    {
        AvBeaconTask beaconTask = FindAvBeaconTask(bot, avBg, false);
        if (beaconTask.type == AvBeaconTaskType::PLANT_FRIENDLY)
        {
            objectiveLocation = WorldLocation(mapId, beaconTask.x, beaconTask.y, beaconTask.z, 0.0f);
            return true;
        }
    }

    // 2. Friendly Attack Orders Carrier (GA_READY) -> ride to Field Marshal Teravaine (13446) / Warmaster Garrick (13449)
    if (avBg->GetGroundAssaultState(teamIdx) == GA_READY)
    {
        uint32 const ordersItem = isAlliance ? AV_ITEM_SP_ATTACK_ORDERS : AV_ITEM_FW_ATTACK_ORDERS;
        if (bot->HasItemCount(ordersItem, 1))
        {
            Position const& marshalPos = isAlliance ? AV_POS_TERAVAINE : AV_POS_GARRICK;
            objectiveLocation = WorldLocation(mapId, marshalPos.x, marshalPos.y, marshalPos.z, 0.0f);
            return true;
        }
    }

    // 3. Friendly Arming Beacon Defense (WC_BEACON_ARMING): 4 closest bots within 350y guard Beacon for 60s
    if (IsBotAssignedToDefendAvBeacon(bot, avBg, objectiveLocation))
        return true;

    // 4. Friendly Escaping Wing Commander Escort (WC_ESCORTING): 2 closest bots (preferring 1 healer) within 120y
    if (IsBotAssignedToEscortAvWingCmdr(bot, avBg, objectiveLocation))
        return true;

    // 4b. Phase 5 Real-Player /bg & /rw Tactical Nudge (6-8 closest eligible bots, never overrides ritual/beacon/orders/escorts)
    if (IsBotAssignedToAvTacticalNudge(bot, context, avBg, objectiveLocation))
        return true;

    // 5. Wing Commander Rescue: 2 closest non-tamer bots within 180y of any WC_CAPTIVE, or >= 5m 2-bot breakout squad for forward wcIdx 0
    if (IsBotAssignedToRescueAvWingCmdr(bot, avBg, objectiveLocation))
        return true;

    // 5b. Cavalry Ready Launch Runner: send closest 1 bot within 400y to Ram/Wolf Commander (13577 / 13441)
    if (avBg->GetCavalryState(teamIdx) == CAV_READY && avBg->GetBgMap())
    {
        Position const& cavPos = isAlliance ? AV_POS_RAM_COMMANDER : AV_POS_WOLF_COMMANDER;
        if (sServerFacade.GetDistance2d(bot, cavPos.x, cavPos.y) <= 400.0f)
        {
            Player const* bestRunner = nullptr;
            float bestDist = 400.0f;
            for (auto const& ref : avBg->GetBgMap()->GetPlayers())
            {
                Player const* plr = ref.getSource();
                if (!plr || !plr->IsInWorld() || plr->GetTeam() != bot->GetTeam() || !sServerFacade.IsAlive(const_cast<Player*>(plr)))
                    continue;
                PlayerbotAI* plrAi = plr->GetPlayerbotAI();
                if (!plrAi || plrAi->IsRealPlayer())
                    continue;
                float const d = sServerFacade.GetDistance2d(const_cast<Player*>(plr), cavPos.x, cavPos.y);
                if (d < bestDist || (d == bestDist && (!bestRunner || plr->GetObjectGuid() < bestRunner->GetObjectGuid())))
                {
                    bestDist = d;
                    bestRunner = plr;
                }
            }
            if (bestRunner == bot)
            {
                objectiveLocation = WorldLocation(mapId, cavPos.x, cavPos.y, cavPos.z, 0.0f);
                return true;
            }
        }
    }

    // 6. Cavalry Charge Frontline Push (CAV_CHARGING): 6 frontline bots within 500y push behind 8x Ram/Wolf Riders
    if (avBg->GetCavalryState(teamIdx) == CAV_CHARGING)
    {
        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
        avBg->GetCavalryPos(teamIdx, cx, cy, cz);
        if (IsBotAssignedToPushAvWave(bot, avBg, cx, cy, cz, AV_CAV_PUSH_RALLY_RANGE, AV_CAV_PUSH_COUNT, objectiveLocation))
            return true;
    }

    // 7. Ground Assault Infantry Push (GA_MARCHING): 6 frontline bots within 500y push behind Commandos/Reavers
    if (avBg->GetGroundAssaultState(teamIdx) == GA_MARCHING)
    {
        float gx = 0.0f, gy = 0.0f, gz = 0.0f;
        avBg->GetGroundAssaultPos(teamIdx, gx, gy, gz);
        if (IsBotAssignedToPushAvWave(bot, avBg, gx, gy, gz, AV_GA_PUSH_RALLY_RANGE, AV_GA_PUSH_COUNT, objectiveLocation))
            return true;
    }

    // 7b. Phase 4 Friendly Autonomous Shredder Push (SHREDDER_ACTIVE): 4 frontline bots within 450y push behind Shredder
    if (avBg->IsShreddersEnabled() && avBg->GetShredderState(teamIdx) == SHREDDER_ACTIVE)
    {
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        avBg->GetShredderPos(teamIdx, sx, sy, sz);
        if (IsBotAssignedToPushAvWave(bot, avBg, sx, sy, sz, AV_SHREDDER_PUSH_RALLY_RANGE, AV_SHREDDER_PUSH_COUNT, objectiveLocation))
            return true;
    }

    // 7c. Phase 4 Zinfizzlex Shredder Launch Runner (SHREDDER_READY): 1 deterministic Role 2-3 bot with 20 Scraps or 10 Supplies
    if (avBg->IsShreddersEnabled() && avBg->GetShredderState(teamIdx) == SHREDDER_READY)
    {
        float zx = 0.0f, zy = 0.0f, zz = 0.0f;
        if (GetAvZinfizzlexLocation(avBg, zx, zy, zz) && IsBotAssignedAvShredderRunner(bot, avBg, zx, zy))
        {
            objectiveLocation = WorldLocation(mapId, zx, zy, zz, 0.0f);
            return true;
        }
    }

    // 7d. Phase 4 Korrak 8-Bot Strike Squad at Snowfall GY (1 Tank + 2 Healers + 5 DPS with Snowfall ramp staging)
    if (IsBotAssignedToAvKorrakStrike(bot, avBg, objectiveLocation))
        return true;

    // 8. Cavalry Mount Taming (CAV_COLLECTING && mounts < quota): 2 assigned Role 3/2 tamers
    {
        AvCavalryTameTask tameTask = EvaluateAvCavalryTameTask(ai, context, bot, avBg);
        if (tameTask.IsValid())
        {
            if (tameTask.step == AvCavalryTameStep::TURNIN_QUEST ||
                tameTask.step == AvCavalryTameStep::ESCORT_MOUNT ||
                tameTask.step == AvCavalryTameStep::ACCEPT_QUEST)
            {
                objectiveLocation = WorldLocation(mapId, tameTask.stablePos.x, tameTask.stablePos.y, tameTask.stablePos.z, 0.0f);
                return true;
            }
            if (tameTask.step == AvCavalryTameStep::USE_TOOL_ON_MOUNT && tameTask.targetMount)
            {
                objectiveLocation = WorldLocation(mapId, tameTask.targetMount->GetPositionX(), tameTask.targetMount->GetPositionY(), tameTask.targetMount->GetPositionZ(), 0.0f);
                return true;
            }
            if (tameTask.step == AvCavalryTameStep::SEARCH_PASTURE)
            {
                Position const* pasture = isAlliance ? AV_POS_RAM_PASTURE : AV_POS_WOLF_PASTURE;
                uint32 const wpIdx = (static_cast<uint32>(time(nullptr) / 25) + bot->GetGUIDLow()) % 3;
                objectiveLocation = WorldLocation(mapId, pasture[wpIdx].x, pasture[wpIdx].y, pasture[wpIdx].z, 0.0f);
                return true;
            }
        }
    }

    // 9. Cavalry Hide Return / Hunting (CAV_COLLECTING && hides < quota)
    if (avBg->GetCavalryState(teamIdx) == CAV_COLLECTING &&
        avBg->GetTeamQuestProgress(teamIdx, 7) < avBg->GetTeamQuestQuota(7))
    {
        uint32 const hideItem = isAlliance ? AV_ITEM_FROSTWOLF_HIDE : AV_ITEM_RAM_HIDE;
        uint32 const hideProgress = avBg->GetTeamQuestProgress(teamIdx, 7);
        uint32 const hideQuota = avBg->GetTeamQuestQuota(7);
        bool const mountsComplete = (avBg->GetTeamQuestProgress(teamIdx, 8) >= avBg->GetTeamQuestQuota(8));
        uint32 const hideReturnMin = mountsComplete ? 1u : std::min<uint32>(2u, std::max<uint32>(1u, hideQuota - hideProgress));
        if (bot->GetItemCount(hideItem) >= hideReturnMin && !IsBotNearContestedFriendlyNode(bot, avBg, 60.0f))
        {
            Position const& cavPos = isAlliance ? AV_POS_RAM_COMMANDER : AV_POS_WOLF_COMMANDER;
            objectiveLocation = WorldLocation(mapId, cavPos.x, cavPos.y, cavPos.z, 0.0f);
            return true;
        }

        // If mounts are already full and only Hides remain, send up to 4 bucket 3/2 hunters to forward enemy Rams/Wolves
        uint32 const ownSupplyItem = isAlliance ? AV_ITEM_IRONDEEP_SUPPLIES : AV_ITEM_COLDTOOTH_SUPPLIES;
        if (mountsComplete && IsBotAssignedAvHideHunter(bot, avBg, ownSupplyItem))
        {
            Position const* huntSpots = isAlliance ? AV_POS_HUNT_WOLVES_ALLY : AV_POS_HUNT_RAMS_HORDE;
            uint32 const wpIdx = (static_cast<uint32>(time(nullptr) / 30) + bot->GetGUIDLow()) % 3;
            objectiveLocation = WorldLocation(mapId, huntSpots[wpIdx].x, huntSpots[wpIdx].y, huntSpots[wpIdx].z, 0.0f);
            return true;
        }
    }

    // 10. Deterministic 4-Bot Owned-Mine Capture Squad + 2-Bot Supply Harvesters (GA_COLLECTING)
    if (avBg->GetGroundAssaultState(teamIdx) == GA_COLLECTING &&
        avBg->GetTeamQuestProgress(teamIdx, 5) < avBg->GetTeamQuestQuota(5))
    {
        AVMineIds const ownMine = isAlliance ? BG_AV_IRONDEEP_MINE_ID : BG_AV_COLDTOOTH_MINE_ID;
        uint32 const ownSupplyItem = isAlliance ? AV_ITEM_IRONDEEP_SUPPLIES : AV_ITEM_COLDTOOTH_SUPPLIES;
        uint32 const ownSupplyQuest = isAlliance ? BG_AV_QUEST_IRONDEEP_SUPPLIES_A : BG_AV_QUEST_COLDTOOTH_SUPPLIES_H;
        Position const& qmPos = isAlliance ? AV_POS_STORMPIKE_QM : AV_POS_FROSTWOLF_QM;
        Position const* mineWps = isAlliance ? AV_IRONDEEP_PATROL_WPS : AV_COLDTOOTH_PATROL_WPS;

        if (bot->GetItemCount(ownSupplyItem) >= 10 && CanBotCompleteMethod2Quest(bot, ownSupplyQuest))
        {
            objectiveLocation = WorldLocation(mapId, qmPos.x, qmPos.y, qmPos.z, 0.0f);
            return true;
        }

        if (avBg->GetMineOwner(ownMine) != teamIdx)
        {
            if (IsBotAssignedAvMineCaptureSquad(bot, avBg))
            {
                BattleGround* bg = bot->GetBattleGround();
                uint32 const mineBossEvent = isAlliance ? BG_AV_MINE_BOSSES_NORTH : BG_AV_MINE_BOSSES_SOUTH;
                PvpTeamIndex const enemyTeamIdx = isAlliance ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;
                if (bg)
                {
                    if (Creature* neutralBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(mineBossEvent, TEAM_INDEX_NEUTRAL)))
                    {
                        if (neutralBoss->GetDeathState() != DEAD && bg->IsActiveEvent(mineBossEvent, TEAM_INDEX_NEUTRAL))
                        {
                            objectiveLocation = WorldLocation(neutralBoss->GetMapId(), neutralBoss->GetPosition());
                            return true;
                        }
                    }
                    if (Creature* enemyBoss = bot->GetMap()->GetCreature(bg->GetSingleCreatureGuid(mineBossEvent, enemyTeamIdx)))
                    {
                        if (enemyBoss->GetDeathState() != DEAD && bg->IsActiveEvent(mineBossEvent, enemyTeamIdx))
                        {
                            objectiveLocation = WorldLocation(enemyBoss->GetMapId(), enemyBoss->GetPosition());
                            return true;
                        }
                    }
                }
                Position const& bossWp = mineWps[3];
                objectiveLocation = WorldLocation(mapId, bossWp.x, bossWp.y, bossWp.z, 0.0f);
                return true;
            }
        }
        else if (IsBotAssignedAvMineHarvester(bot, avBg, ownSupplyItem))
        {
            if (GameObject* crate = FindNearbyAvMineCrate(ai, context, bot, avBg, 80.0f))
            {
                objectiveLocation = WorldLocation(crate->GetMapId(), crate->GetPositionX(), crate->GetPositionY(), crate->GetPositionZ(), 0.0f);
                return true;
            }

            uint32 const wpIdx = (static_cast<uint32>(time(nullptr) / 20) + bot->GetGUIDLow()) % 4;
            objectiveLocation = WorldLocation(mapId, mineWps[wpIdx].x, mineWps[wpIdx].y, mineWps[wpIdx].z, 0.0f);
            return true;
        }
    }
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
        if (!baseGyEmergencyForDefender)
        {
            if (SelectAvElementalObjective(objectiveLocation))
                return true;
            if (SelectAvWarMachineObjective(objectiveLocation))
                return true;
        }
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

        // Phase 3 War-Machine (Beacons, Wing Commander Escort, Cavalry Taming/Charge, Ground Assault)
        if (SelectAvWarMachineObjective(objectiveLocation))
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
            bool heavyFleet = false;
            {
                static uint32 const allyFleetItems[3] = { AV_ITEM_MEDAL_SOLDIER, AV_ITEM_MEDAL_LIEUTENANT, AV_ITEM_MEDAL_COMMANDER };
                for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
                {
                    if (avBg->GetWingCommanderState(TEAM_INDEX_ALLIANCE, wcIdx) != WC_AT_BASE)
                        continue;
                    uint32 const prog = avBg->GetTeamQuestProgress(TEAM_INDEX_ALLIANCE, 1 + wcIdx);
                    uint32 const quota = avBg->GetTeamQuestQuota(1 + wcIdx);
                    if (prog >= quota)
                        continue;
                    uint32 const minReturn = std::min<uint32>(3u, std::max<uint32>(1u, quota - prog));
                    if (bot->GetItemCount(allyFleetItems[wcIdx]) >= minReturn)
                    {
                        heavyFleet = true;
                        break;
                    }
                }
            }

            if (heavyScraps || heavyCrystals || fullSupplies || heavyFleet)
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
#else
            bool const ownMineOwned = bg->IsActiveEvent(BG_AV_MINE_BOSSES_NORTH, TEAM_INDEX_ALLIANCE);
#endif

            // Role 2: Capture Irondeep Mine (once owned, 2 deterministic harvesters handle crates in SelectAvWarMachineObjective)
            if (role == 2 && !ownMineOwned)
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

            // Role 3 (or Role 2 once mine & supplies are complete): Contest & hold Snowfall GY
            // Phase 4: while Korrak lives at neutral Snowfall, non-squad bots skip solo Snowfall pushes (8-bot strike squad handles it)
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
            bool const korrakBlocksSoloSnowfall = avBg && IsAvKorrakAlive(bot, avBg) &&
                                                  avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE) == TEAM_INDEX_NEUTRAL;
#else
            bool const korrakBlocksSoloSnowfall = false;
#endif
#ifndef MANGOSBOT_TWO
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#else
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_ALLY_OCCUPIED);
#endif
            if (snowfallNotOwned && !korrakBlocksSoloSnowfall)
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

        // Tier 4: General Drek'Thar ONLY once Frostwolf Relief Hut secured, >= 3 Horde towers destroyed, and early-rush guard clear
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        bool const earlyRushBlocked = avBg && avBg->IsEarlyRushProtected();
#else
        bool const earlyRushBlocked = false;
#endif
        if (enemyBaseGySecured && destroyedEnemyTowers >= 3 && !earlyRushBlocked)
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
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
            bool const korrakBlocksSoloSnowfallT1 = avBg && IsAvKorrakAlive(bot, avBg) &&
                                                    avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE) == TEAM_INDEX_NEUTRAL;
#else
            bool const korrakBlocksSoloSnowfallT1 = false;
#endif
            if (sfNeedsContest && !korrakBlocksSoloSnowfallT1 && (role == 4 || role == 5))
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

        // Phase 3 War-Machine (Beacons, Wing Commander Escort, Cavalry Taming/Charge, Ground Assault)
        if (SelectAvWarMachineObjective(objectiveLocation))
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
            bool heavyFleet = false;
            {
                static uint32 const hordeFleetItems[3] = { AV_ITEM_FLESH_SOLDIER, AV_ITEM_FLESH_LIEUTENANT, AV_ITEM_FLESH_COMMANDER };
                for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
                {
                    if (avBg->GetWingCommanderState(TEAM_INDEX_HORDE, wcIdx) != WC_AT_BASE)
                        continue;
                    uint32 const prog = avBg->GetTeamQuestProgress(TEAM_INDEX_HORDE, 1 + wcIdx);
                    uint32 const quota = avBg->GetTeamQuestQuota(1 + wcIdx);
                    if (prog >= quota)
                        continue;
                    uint32 const minReturn = std::min<uint32>(3u, std::max<uint32>(1u, quota - prog));
                    if (bot->GetItemCount(hordeFleetItems[wcIdx]) >= minReturn)
                    {
                        heavyFleet = true;
                        break;
                    }
                }
            }

            if (heavyScraps || heavyBlood || fullSupplies || heavyFleet)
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
#else
            bool const ownMineOwned = bg->IsActiveEvent(BG_AV_MINE_BOSSES_SOUTH, TEAM_INDEX_HORDE);
#endif

            // Role 2: Capture Coldtooth Mine (once owned, 2 deterministic harvesters handle crates in SelectAvWarMachineObjective)
            if (role == 2 && !ownMineOwned)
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

            // Role 3 (or Role 2 once mine & supplies are complete): Contest & hold Snowfall GY
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
            bool const korrakBlocksSoloSnowfall = avBg && IsAvKorrakAlive(bot, avBg) &&
                                                  avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE) == TEAM_INDEX_NEUTRAL;
#else
            bool const korrakBlocksSoloSnowfall = false;
#endif
#ifndef MANGOSBOT_TWO
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODES_SNOWFALL_GRAVE, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#else
            bool const snowfallNotOwned = !bg->IsActiveEvent(BG_AV_NODE_GY_SNOWFALL, BG_AV_NODE_STATUS_HORDE_OCCUPIED);
#endif
            if (snowfallNotOwned && !korrakBlocksSoloSnowfall)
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

        // Tier 4: Vanndar Stormpike ONLY once Stormpike Aid Station secured, >= 3 Alliance bunkers destroyed, and early-rush guard clear
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        bool const earlyRushBlocked = avBg && avBg->IsEarlyRushProtected();
#else
        bool const earlyRushBlocked = false;
#endif
        if (enemyBaseGySecured && destroyedEnemyTowers >= 3 && !earlyRushBlocked)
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
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
            bool const korrakBlocksSoloSnowfallT1 = avBg && IsAvKorrakAlive(bot, avBg) &&
                                                    avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE) == TEAM_INDEX_NEUTRAL;
#else
            bool const korrakBlocksSoloSnowfallT1 = false;
#endif
            if (sfNeedsContest && !korrakBlocksSoloSnowfallT1 && (role == 4 || role == 5))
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

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
        // Phase 4: Do not ninja-click Snowfall banner while Korrak (12159) is alive on the plateau
        if (sPlayerbotAIConfig.avEpicTactics && go->GetEntry() == BG_AV_GO_GY_BANNER_SNOWFALL)
        {
            if (BattleGroundAV const* avBg = GetActiveAvBgConst(bot))
            {
                if (IsAvKorrakAlive(bot, avBg))
                    continue;
            }
        }
#endif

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

    if (AI_VALUE2_EXISTS(time_t, "manual time", "av escorting mount", 0) > now)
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

    return FindAvElementalHostileTarget(ai, context, bot, avBg) != nullptr;
#else
    return false;
#endif
}

bool AvBeaconTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    time_t const now = time(nullptr);
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av beacon", 0) > now)
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    return FindAvBeaconTask(bot, avBg, true).IsValid();
#else
    return false;
#endif
}

bool AvWcRescueTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot || !bot->IsAlive() || bot->IsNonMeleeSpellCasted(true) || bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST))
        return false;

    time_t const now = time(nullptr);
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av wc rescue", 0) > now)
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    return FindAvWcRescueCandidate(bot, avBg).IsValid();
#else
    return false;
#endif
}

bool AvCavalryTameTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.avEpicTactics)
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!bot || !bot->IsAlive() || sServerFacade.IsInCombat(bot) || bot->IsNonMeleeSpellCasted(true))
        return false;

    time_t const now = time(nullptr);
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av cavalry tame", 0) > now)
        return false;

    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    AvCavalryTameTask task = EvaluateAvCavalryTameTask(ai, context, bot, avBg);
    if (!task.IsValid() || task.step == AvCavalryTameStep::SEARCH_PASTURE)
        return false;

    if (task.step == AvCavalryTameStep::ACCEPT_QUEST || task.step == AvCavalryTameStep::TURNIN_QUEST)
        return sServerFacade.GetDistance2d(bot, task.stablePos.x, task.stablePos.y) <= 120.0f;

    // ESCORT_MOUNT (unmounted walk back) & USE_TOOL_ON_MOUNT (<= 65y) execute immediately
    return true;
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
                                                   : (target.corpse ? static_cast<WorldObject const*>(target.corpse)
                                                                    : static_cast<WorldObject const*>(target.hideCreature));
    if (faceObj)
        sServerFacade.SetFacingTo(bot, const_cast<WorldObject*>(faceObj));

    // Phase 3: Standard creature corpse loot (CMSG_LOOT) for dead enemy 10990 Rams / 10981 Frostwolves (Hides)
    if (target.hideCreature)
    {
        WorldPacket lootPkt(CMSG_LOOT, 8);
        lootPkt << target.hideCreature->GetObjectGuid();
        lootPkt.rpos(0);
        bot->GetSession()->HandleLootOpcode(lootPkt);
        SET_AI_VALUE2(time_t, "manual time", ignoreKey, now + AV_INSIGNIA_IGNORE_SEC);
        SET_AI_VALUE2(time_t, "manual time", "av loot insignia", now + AV_INSIGNIA_COOLDOWN_SEC);
        return true;
    }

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
    // Phase 2 & 3: Direct launch / Beacon / Attack Orders gossip option 0
    if (turnIn.isGossipLaunch)
    {
        bool const launched = SendAvGossipOption0(bot, npc);
        SET_AI_VALUE2(time_t, "manual time", "av turnin", now + (launched ? AV_TURNIN_COOLDOWN_SEC : AV_TURNIN_RETRY_FAIL_SEC));
        if (launched)
        {
            ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
            ai::PositionEntry pos = posMap["bg objective"];
            pos.Reset();
            posMap["bg objective"] = pos;

            sLog.outDetail("AV WarMachine Gossip: Bot <%s> (%s) clicked option 0 on NPC %u",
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
    // Immediate same-tick launch / item grab gossip when our turn-in just crossed a Phase 2/3 war-machine quota!
    {
        PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
        uint32 const entry = npc->GetEntry();
        bool triggerPostGossip = false;

        if ((entry == AV_NPC_RENFERAL || entry == AV_NPC_THURLOGA) &&
            avBg->GetElementalState(teamIdx) == ELEM_ESCORT_READY)
        {
            triggerPostGossip = true;
        }
        else if ((entry == AV_NPC_RAM_COMMANDER || entry == AV_NPC_WOLF_COMMANDER) &&
                 avBg->GetCavalryState(teamIdx) == CAV_READY)
        {
            triggerPostGossip = true;
        }
        else if ((entry == AV_NPC_STORMPIKE_QM || entry == AV_NPC_FROSTWOLF_QM) &&
                 avBg->GetGroundAssaultState(teamIdx) == GA_READY)
        {
            uint32 const ordersItem = (bot->GetTeam() == ALLIANCE) ? AV_ITEM_SP_ATTACK_ORDERS : AV_ITEM_FW_ATTACK_ORDERS;
            if (!bot->HasItemCount(ordersItem, 1))
                triggerPostGossip = true;
        }
        else if (CanBotLaunchAvWarMachine(bot))
        {
            static uint32 const allyWcEntries[3]  = { AV_NPC_WC_SLIDORE, AV_NPC_WC_VIPORE, AV_NPC_WC_ICHMAN };
            static uint32 const hordeWcEntries[3] = { AV_NPC_WC_GUSE, AV_NPC_WC_JEZTOR, AV_NPC_WC_MULVERICK };
            for (uint8 wcIdx = 0; wcIdx < 3; ++wcIdx)
            {
                if ((entry == allyWcEntries[wcIdx] || entry == hordeWcEntries[wcIdx]) &&
                    avBg->GetWingCommanderState(teamIdx, wcIdx) == WC_AIRSTRIKE_READY)
                {
                    uint32 const beaconItem = avBg->GetBeaconItemId(teamIdx, wcIdx);
                    if (beaconItem && !bot->HasItemCount(beaconItem, 1))
                        triggerPostGossip = true;
                    break;
                }
            }
        }

        if (triggerPostGossip && SendAvGossipOption0(bot, npc))
        {
            ++completedCount;
            sLog.outDetail("AV WarMachine Post-TurnIn Gossip: Bot <%s> (%s) triggered option 0 on NPC %u",
                bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", entry);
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
    if (AI_VALUE2_EXISTS(time_t, "manual time", "av escorting mount", 0) > now)
        return false;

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

    Creature* target = FindAvElementalHostileTarget(ai, context, bot, avBg);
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

bool AvBeaconAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    time_t const now = time(nullptr);
    AvBeaconTask task = FindAvBeaconTask(bot, avBg, true);
    if (!task.IsValid())
    {
        SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 2);
        return false;
    }

    if (task.type == AvBeaconTaskType::DISARM_ENEMY)
    {
        GameObject* beaconGo = task.enemyBeaconGo;
        if (!beaconGo || !beaconGo->IsSpawned())
        {
            if (sServerFacade.GetDistance2d(bot, task.x, task.y) > 5.0f)
            {
                if (MoveTo(bot->GetMapId(), task.x, task.y, task.z))
                    return true;
            }
            SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 3);
            return false;
        }

        float const clickRange = std::min(4.5f, beaconGo->GetInteractionDistance());
        if (!beaconGo->IsWithinDistInMap(bot, clickRange))
        {
            if (!MoveTo(beaconGo->GetMapId(), beaconGo->GetPositionX(), beaconGo->GetPositionY(), beaconGo->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 3);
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

        sServerFacade.SetFacingTo(bot, beaconGo);

        if (SpellEntry const* lockSpell = beaconGo->GetSpellForLock(bot))
        {
            Spell* spell = new Spell(bot, lockSpell, TRIGGERED_NONE);
            spell->m_targets.setGOTarget(beaconGo);
            SpellCastResult const res = spell->SpellStart(&spell->m_targets);
            SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 3);
            if (res == SPELL_CAST_OK)
            {
                ai->WaitForSpellCast(spell);
                return true;
            }
            return false;
        }

        if (beaconGo->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_IN_USE) ||
            beaconGo->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_NO_INTERACT) ||
            !beaconGo->CanUseNow(bot))
        {
            SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 3);
            return false;
        }

        WorldPacket data(CMSG_GAMEOBJ_USE, 8);
        data << beaconGo->GetObjectGuid();
        data.rpos(0);
        bot->GetSession()->HandleGameObjectUseOpcode(data);
        SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 3);

        sLog.outDetail("AV Beacon Disarm: Bot <%s> (%s) clicked enemy beacon %u (wcIdx=%u)",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", beaconGo->GetEntry(), task.wcIdx);
        return true;
    }

    if (task.type == AvBeaconTaskType::PLANT_FRIENDLY)
    {
        if (sServerFacade.GetDistance2d(bot, task.x, task.y) > AV_BEACON_PLANT_DIST)
        {
            if (!MoveTo(bot->GetMapId(), task.x, task.y, task.z))
            {
                SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 3);
                return false;
            }
            return true;
        }

        uint8 spellIdx = 0;
        Item* beaconItem = FindReadyBagUseItem(bot, task.itemId, spellIdx);
        if (!beaconItem)
        {
            SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 5);
            return false;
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

        WorldPacket usePkt(CMSG_USE_ITEM, 1 + 1 + 1 + 2);
        usePkt << uint8(beaconItem->GetBagSlot()) << uint8(beaconItem->GetSlot()) << uint8(spellIdx) << uint16(TARGET_FLAG_SELF);
        usePkt.rpos(0);
        bot->GetSession()->HandleUseItemOpcode(usePkt);

        SET_AI_VALUE2(time_t, "manual time", "av beacon", now + 6);
        if (Spell* curSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            ai->WaitForSpellCast(curSpell);
        else if (Spell* chanSpell = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            ai->WaitForSpellCast(chanSpell);
        else
            SetDuration(2000);

        sLog.outDetail("AV Beacon Plant: Bot <%s> (%s) planting beacon item %u (wcIdx=%u) at (%.1f, %.1f, %.1f)",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", task.itemId, task.wcIdx, task.x, task.y, task.z);
        return true;
    }
#endif
    return false;
}

bool AvWcRescueAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST))
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    time_t const now = time(nullptr);
    AvWcRescueCandidate cand = FindAvWcRescueCandidate(bot, avBg);
    if (!cand.IsValid())
    {
        SET_AI_VALUE2(time_t, "manual time", "av wc rescue", now + 3);
        return false;
    }

    Creature* wc = !cand.npcGuid.IsEmpty() ? bot->GetMap()->GetCreature(cand.npcGuid) : nullptr;
    if (!wc)
        wc = FindNearestAliveCreatureByEntry(bot, cand.npcEntry, 50.0f);

    if (!wc || !wc->IsAlive())
    {
        SET_AI_VALUE2(time_t, "manual time", "av wc rescue", now + 5);
        return false;
    }

    if (std::fabs(bot->GetPositionZ() - wc->GetPositionZ()) > AV_WC_RESCUE_Z_TOLERANCE)
    {
        SET_AI_VALUE2(time_t, "manual time", "av wc rescue", now + 2);
        return false;
    }

    if (!bot->IsWithinDistInMap(wc, INTERACTION_DISTANCE))
    {
        if (!MoveTo(wc->GetMapId(), wc->GetPositionX(), wc->GetPositionY(), wc->GetPositionZ()))
        {
            SET_AI_VALUE2(time_t, "manual time", "av wc rescue", now + 5);
            return false;
        }
        return true;
    }

    if (bot->IsMounted())
        ai->Unmount();
    ai->StopMoving();
    sServerFacade.SetFacingTo(bot, wc);

    bool const rescued = SendAvGossipOption0(bot, wc);
    SET_AI_VALUE2(time_t, "manual time", "av wc rescue", now + 5);
    if (rescued)
    {
        sLog.outDetail("AV WingCmdr Rescue: Bot <%s> (%s) triggered rescue gossip on WC idx=%u (NPC %u)",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", cand.wcIdx, wc->GetEntry());
        return true;
    }
#endif
    return false;
}

bool AvCavalryTameAction::Execute(Event& /*event*/)
{
    if (!sPlayerbotAIConfig.avEpicTactics || !bot->IsAlive() || sServerFacade.IsInCombat(bot))
        return false;

#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    BattleGroundAV const* avBg = GetActiveAvBgConst(bot);
    if (!avBg)
        return false;

    time_t const now = time(nullptr);
    AvCavalryTameTask task = EvaluateAvCavalryTameTask(ai, context, bot, avBg);
    if (!task.IsValid() || task.step == AvCavalryTameStep::SEARCH_PASTURE)
    {
        SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 3);
        return false;
    }

    // State 1: Turn in completed Empty Stables (7027 / 7001) at Stable Master (13617 / 13616)
    if (task.step == AvCavalryTameStep::TURNIN_QUEST)
    {
        Creature* stableNpc = FindNearestAliveCreatureByEntry(bot, task.stableEntry, 150.0f);
        if (!stableNpc)
        {
            if (sServerFacade.GetDistance2d(bot, task.stablePos.x, task.stablePos.y) > 15.0f &&
                MoveTo(bot->GetMapId(), task.stablePos.x, task.stablePos.y, task.stablePos.z))
                return true;
            SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 5);
            return false;
        }

        if (!bot->IsWithinDistInMap(stableNpc, INTERACTION_DISTANCE))
        {
            if (!MoveTo(stableNpc->GetMapId(), stableNpc->GetPositionX(), stableNpc->GetPositionY(), stableNpc->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 5);
                return false;
            }
            return true;
        }

        if (bot->IsMounted())
            ai->Unmount();
        ai->StopMoving();
        sServerFacade.SetFacingTo(bot, stableNpc);

        WorldPacket rewardPkt(CMSG_QUESTGIVER_CHOOSE_REWARD, 8 + 4 + 4);
        rewardPkt << stableNpc->GetObjectGuid() << uint32(task.questId) << uint32(0);
        rewardPkt.rpos(0);
        bot->GetSession()->HandleQuestgiverChooseRewardOpcode(rewardPkt);

        SET_AI_VALUE2(time_t, "manual time", "av escorting mount", 0);
        SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 2);
        sLog.outDetail("AV Cavalry Tame: Bot <%s> (%s) turned in Empty Stables (%u) at Stable Master %u",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", task.questId, stableNpc->GetEntry());
        return true;
    }

    // State 2: Walk UNMOUNTED back to Stable Master so following tamed Ram/Frostwolf stays inside 60y leash
    if (task.step == AvCavalryTameStep::ESCORT_MOUNT)
    {
        if (bot->IsMounted())
            ai->Unmount();

        time_t const startStamp = AI_VALUE2_EXISTS(time_t, "manual time", "av escorting mount start", 0);
        if (startStamp > 0 && (now - startStamp) >= 6 &&
            !HasNearbyTamedAvMount(ai, context, bot, task.mountEntry, task.tameAura, 58.0f))
        {
            // Tamed mount was killed or lost leash -> clear escort state immediately so bot tames another
            SET_AI_VALUE2(time_t, "manual time", "av escorting mount", 0);
            SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 2);
            return false;
        }

        float const distToStable = sServerFacade.GetDistance2d(bot, task.stablePos.x, task.stablePos.y);
        if (distToStable <= 10.0f)
        {
            // Wait briefly for the following mount to close inside 15y and fire AreaExploredOrEventHappens
            ai->StopMoving();
            SetDuration(2000);
            return true;
        }

        // Direct move when already close on the same elevation; otherwise walk unmounted step-by-step along verified road
        if (distToStable <= 70.0f && std::fabs(bot->GetPositionZ() - task.stablePos.z) <= 15.0f)
        {
            if (MoveTo(bot->GetMapId(), task.stablePos.x, task.stablePos.y, task.stablePos.z))
                return true;
        }

        static Position const allyReturnChain[] =
        {
            { 509.6f,  -204.6f,   2.8f,  0.0f },
            { 517.3f,  -297.7f,  -9.5f,  0.0f },
            { 517.58f, -324.73f, -1.04f, 0.0f },
            { 557.53f, -324.37f, 15.73f, 0.0f },
            { 597.59f, -336.74f, 30.29f, 0.0f },
            { 638.09f, -287.84f, 30.15f, 0.0f },
            { 633.78f, -257.85f, 33.11f, 0.0f },
            { 625.31f, -191.93f, 38.78f, 0.0f },
            { 629.78f,  -99.92f, 40.65f, 0.0f },
            { 610.24f,  -21.85f, 43.27f, 0.0f }
        };
        static Position const hordeReturnChain[] =
        {
            { -1213.9f,  -370.6f, 56.4f,  0.0f },
            { -1251.7f,  -476.1f, 50.0f,  0.0f },
            { -1229.15f, -511.43f, 50.74f, 0.0f },
            { -1223.2f,  -556.9f, 52.3f,  0.0f },
            { -1254.0f,  -587.4f, 55.4f,  0.0f },
            { -1244.96f, -638.0f, 52.64f, 0.0f }
        };

        bool const isAlly = (bot->GetTeam() == ALLIANCE);
        Position const* chain = isAlly ? allyReturnChain : hordeReturnChain;
        size_t const chainLen = isAlly ? (sizeof(allyReturnChain) / sizeof(allyReturnChain[0]))
                                       : (sizeof(hordeReturnChain) / sizeof(hordeReturnChain[0]));

        // Monotonic forward selection: pick the farthest-along chain waypoint within 95y 2D and 20y elevation
        size_t targetIdx = chainLen;
        for (size_t i = chainLen; i-- > 0;)
        {
            float const d2d = sServerFacade.GetDistance2d(bot, chain[i].x, chain[i].y);
            float const dz = std::fabs(bot->GetPositionZ() - chain[i].z);
            if (d2d <= 95.0f && dz <= 20.0f)
            {
                targetIdx = (d2d <= 15.0f && i + 1 < chainLen) ? (i + 1) : i;
                break;
            }
        }

        if (targetIdx >= chainLen)
        {
            // Fallback: nearest waypoint weighted heavily by Z so valley tamers never target the overhead bridge
            float bestScore = FLT_MAX;
            targetIdx = 0;
            for (size_t i = 0; i < chainLen; ++i)
            {
                float const d2d = sServerFacade.GetDistance2d(bot, chain[i].x, chain[i].y);
                float const dz = std::fabs(bot->GetPositionZ() - chain[i].z);
                float const score = d2d + dz * 3.0f;
                if (score < bestScore)
                {
                    bestScore = score;
                    targetIdx = i;
                }
            }
        }

        if (MoveTo(bot->GetMapId(), chain[targetIdx].x, chain[targetIdx].y, chain[targetIdx].z))
            return true;

        if (targetIdx + 1 < chainLen && MoveTo(bot->GetMapId(), chain[targetIdx + 1].x, chain[targetIdx + 1].y, chain[targetIdx + 1].z))
            return true;

        SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 3);
        return false;
    }

    // State 3: Accept Empty Stables (7027 / 7001) at Stable Master to obtain Collar (17689) / Muzzle (17626)
    if (task.step == AvCavalryTameStep::ACCEPT_QUEST)
    {
        Creature* stableNpc = FindNearestAliveCreatureByEntry(bot, task.stableEntry, 150.0f);
        if (!stableNpc)
        {
            if (sServerFacade.GetDistance2d(bot, task.stablePos.x, task.stablePos.y) > 15.0f &&
                MoveTo(bot->GetMapId(), task.stablePos.x, task.stablePos.y, task.stablePos.z))
                return true;
            SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 5);
            return false;
        }

        if (!bot->IsWithinDistInMap(stableNpc, INTERACTION_DISTANCE))
        {
            if (!MoveTo(stableNpc->GetMapId(), stableNpc->GetPositionX(), stableNpc->GetPositionY(), stableNpc->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 5);
                return false;
            }
            return true;
        }

        if (bot->IsMounted())
            ai->Unmount();
        ai->StopMoving();
        sServerFacade.SetFacingTo(bot, stableNpc);

        // If quest was in log without tool (e.g. tool lost), abandon & re-accept cleanly
        if (bot->GetQuestStatus(task.questId) == QUEST_STATUS_INCOMPLETE && !bot->HasItemCount(task.toolItemId, 1))
        {
            uint16 const slot = bot->FindQuestSlot(task.questId);
            if (slot < MAX_QUEST_LOG_SIZE)
            {
                WorldPacket dropPkt(CMSG_QUESTLOG_REMOVE_QUEST, 1);
                dropPkt << uint8(slot);
                dropPkt.rpos(0);
                bot->GetSession()->HandleQuestLogRemoveQuest(dropPkt);
            }
        }

        WorldPacket acceptPkt(CMSG_QUESTGIVER_ACCEPT_QUEST, 8 + 4);
        acceptPkt << stableNpc->GetObjectGuid() << uint32(task.questId);
        acceptPkt.rpos(0);
        bot->GetSession()->HandleQuestgiverAcceptQuestOpcode(acceptPkt);

        SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 3);

        // Reset objective so bot rides straight out to the Ram / Frostwolf pasture
        ai::PositionMap& posMap = context->GetValue<ai::PositionMap&>("position")->Get();
        ai::PositionEntry pos = posMap["bg objective"];
        pos.Reset();
        posMap["bg objective"] = pos;

        sLog.outDetail("AV Cavalry Tame: Bot <%s> (%s) accepted quest %u (hasTool=%u)",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", task.questId, bot->HasItemCount(task.toolItemId, 1) ? 1u : 0u);
        return true;
    }

    // State 4: Use Collar (17689) / Muzzle (17626) on nearest untamed wild Ram (10990) / Frostwolf (10981)
    if (task.step == AvCavalryTameStep::USE_TOOL_ON_MOUNT && task.targetMount)
    {
        Creature* wildMount = task.targetMount;
        if (!wildMount->IsInWorld() || !sServerFacade.IsAlive(wildMount) || wildMount->HasAura(task.tameAura))
        {
            SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 2);
            return false;
        }

        if (!bot->IsWithinDistInMap(wildMount, AV_CAV_TAME_USE_RANGE))
        {
            if (!MoveTo(wildMount->GetMapId(), wildMount->GetPositionX(), wildMount->GetPositionY(), wildMount->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 4);
                return false;
            }
            return true;
        }

        uint8 spellIdx = 0;
        Item* toolItem = FindReadyBagUseItem(bot, task.toolItemId, spellIdx);
        if (!toolItem)
        {
            SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 4);
            return false;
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

        sServerFacade.SetFacingTo(bot, wildMount);
        bot->SetSelectionGuid(wildMount->GetObjectGuid());

        WorldPacket usePkt(CMSG_USE_ITEM, 1 + 1 + 1 + 2 + 9);
        usePkt << uint8(toolItem->GetBagSlot()) << uint8(toolItem->GetSlot()) << uint8(spellIdx)
               << uint16(TARGET_FLAG_UNIT) << wildMount->GetObjectGuid().WriteAsPacked();
        usePkt.rpos(0);
        bot->GetSession()->HandleUseItemOpcode(usePkt);

        if (!wildMount->IsInWorld() || !wildMount->HasAura(task.tameAura))
        {
            SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 2);
            return false;
        }

        SET_AI_VALUE2(time_t, "manual time", "av escorting mount start", now);
        SET_AI_VALUE2(time_t, "manual time", "av escorting mount", now + 150);
        SET_AI_VALUE2(time_t, "manual time", "av cavalry tame", now + 1);
        SetDuration(1500);

        sLog.outDetail("AV Cavalry Tame: Bot <%s> (%s) tamed mount %u with tool %u (aura %u active)",
            bot->GetName(), bot->GetTeam() == ALLIANCE ? "A" : "H", wildMount->GetEntry(), task.toolItemId, task.tameAura);
        return true;
    }
#endif
    return false;
}
