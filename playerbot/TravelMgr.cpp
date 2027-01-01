#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/generic/RuinsOfAhnqirajDungeonStrategies.h"
#include <sstream>
#include <ctime>
#include <cstdio>
#include <numeric>
#include <iomanip>

#include "playerbot/strategy/values/SharedValueContext.h"
#include "playerbot/strategy/values/TravelValues.h"
#include "MotionGenerators/PathFinder.h"
#include "TravelNode.h"
#include "PlayerbotAI.h"
#include "RandomPlayerbotMgr.h"
#include "CapitalDungeonLfmMgr.h"
#include "CapitalRaidLfmMgr.h"
#include "AiFactory.h"
#include "BotTests.h"
#include "Globals/ObjectAccessor.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Maps/BotSenseState.h"
#include "Chat/Channel.h"
#include "Maps/MapManager.h"
#include "Maps/SpawnGroupDefines.h"
#include "Maps/SpawnManager.h"
#include "Maps/MapPersistentStateMgr.h"
#include "Maps/InstanceData.h"
#include "GameEvents/GameEventMgr.h"
#include <atomic>

using namespace ai;
using namespace MaNGOS;

namespace
{
    std::atomic<bool> s_kazzakAlive{ true };
    constexpr uint32 KAZZAK_ENTRY = 12397u;
    constexpr uint32 KAZZAK_DB_GUID = 156950u;
    constexpr float KAZZAK_POS_X = -12226.763f;
    constexpr float KAZZAK_POS_Y = -2433.5713f;
    constexpr float KAZZAK_AVOID_RADIUS_SQ = 120.0f * 120.0f;
    struct TravelGoEntryRangeCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;

        bool operator()(GameObject* go) const
        {
            if (!go || go->GetEntry() != entry || !sServerFacade.isSpawned(go))
                return false;

            return center->IsWithinDistInMap(go, range);
        }
    };

    bool HasClosedGameObjectInInstance(Player const* bot, uint32 entry, float range)
    {
        if (!bot || !entry || ai::IsInParallelBotSense())
            return false;

        GameObjectList gos;
        TravelGoEntryRangeCheck check{ bot, entry, range };
        MaNGOS::GameObjectListSearcher<TravelGoEntryRangeCheck> searcher(gos, check);
        Cell::VisitAllObjects(bot, searcher, range);
        for (GameObject* go : gos)
        {
            if (go && go->GetGoState() != GO_STATE_ACTIVE)
                return true;
        }
        return false;
    }

    bool IsDungeonProgressionEntryLocked(Player* bot, uint32 closestMapId, int32 entry)
    {
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !bot->GetMap() ||
            !bot->GetMap()->IsDungeon() || closestMapId != bot->GetMapId())
            return false;

        InstanceData* inst = bot->GetMap()->GetInstanceData();
        if (!inst)
            return false;

        constexpr uint32 kEncNotStarted = 0; // NOT_STARTED
        constexpr uint32 kEncDone = 3;       // DONE
        constexpr uint32 kEncSpecial = 4;    // SPECIAL
        uint32 const mapId = bot->GetMapId();

        if (mapId == 36) // The Deadmines
        {
            // Exclude non-boss single-spawn patrol/trash elites so squads never backtrack to
            // post-Gilnid Mast Room spawns (4418) or target ship-deck trash separately from bosses.
            if (entry == 4418 /*Defias Wizard*/ || entry == 657 /*Defias Pirate*/ || entry == 1732 /*Defias Squallshaper*/)
                return true;
            if ((entry == 642 || entry == 3586 /*Miner Johnson*/) &&
                inst->GetData(0 /*TYPE_RHAHKZOR*/) != kEncDone)
                return true;
            if (entry == 1763 && inst->GetData(1 /*TYPE_SNEED*/) != kEncDone)
                return true;
            if ((entry == 646 || entry == 647 || entry == 639 || entry == 645) &&
                inst->GetData(3 /*TYPE_IRON_CLAD_DOOR*/) != kEncDone)
                return true;
        }
        else if (mapId == 33) // Shadowfang Keep
        {
            // Never pick prison-event NPCs (opposite-faction prisoner) or the untargetable Arugal intro NPC as boss targets.
            if (entry == 3849 || entry == 3850 || entry == 10000)
                return true;

            if ((entry == 3854 /*Shadowfang Wolfguard*/ || entry == 3872 /*Deathsworn Captain*/ || entry == 14682 /*Sever*/ ||
                 entry == 3886 || entry == 3887 || entry == 4278 || entry == 4279 ||
                 entry == 4274 || entry == 3927 || entry == 4275 ||
                 entry == -36738 /*GO Book of Ur*/ || entry == -91138 /*GO Jordan's Hammer*/) &&
                inst->GetData(1 /*TYPE_FREE_NPC*/) != kEncDone)
                return true;

            if ((entry == 3927 || entry == 4275) &&
                (inst->GetData(3 /*TYPE_FENRUS*/) != kEncDone || inst->GetData(6 /*TYPE_VOIDWALKER*/) < 4))
                return true;

            if (entry == 4275 && inst->GetData(4 /*TYPE_NANDOS*/) != kEncDone)
                return true;
        }
        else if (mapId == 48) // Blackfathom Deeps
        {
            if (entry == 4829 /*Aku'mai*/ && inst->GetData(2 /*TYPE_SHRINE*/) != kEncDone)
                return true;
        }
        else if (mapId == 47) // Razorfen Kraul
        {
            if (entry == 4422 /*Agathelos the Raging*/ && inst->GetData(1 /*TYPE_AGATHELOS*/) != kEncDone)
                return true;
        }
        else if (mapId == 189) // Scarlet Monastery
        {
            if (entry == 3977 /*High Inquisitor Whitemane*/ &&
                inst->GetData(1 /*TYPE_MOGRAINE_AND_WHITE_EVENT*/) == kEncNotStarted)
                return true;
        }
        else if (mapId == 70) // Uldaman
        {
            if (entry == 2748 /*Archaedas*/ && inst->GetData(1 /*TYPE_ALTAR_EVENT*/) != kEncDone)
                return true;
        }
        else if (mapId == 209) // Zul'Farrak
        {
            if (entry == 7267 /*Chief Ukorz Sandscalp*/ || entry == 7797 /*Ruuzlu*/)
            {
                if (inst->GetData(8 /*TYPE_PYRAMID_EVENT*/) != kEncDone)
                    return true;
                if (HasClosedGameObjectInInstance(bot, 146084 /*GO_END_DOOR*/, 250.0f))
                    return true;
            }
        }
        else if (mapId == 109) // Sunken Temple
        {
            if ((entry == 5710 /*Jammal'an*/ || entry == 5711 /*Ogom*/) &&
                inst->GetData(1 /*TYPE_PROTECTORS*/) != kEncDone)
                return true;
            if (entry == 5709 /*Shade of Eranikus*/ &&
                inst->GetData(2 /*TYPE_JAMMALAN*/) != kEncDone)
                return true;
        }
        else if (mapId == 230) // Blackrock Depths
        {
            if (entry == 9938 /*Magmus*/ && inst->GetData(5 /*TYPE_LYCEUM*/) != kEncDone)
                return true;
            if ((entry == 9019 /*Emperor Dagran Thaurissan*/ || entry == 8929 /*Moira*/ || entry == 10076 /*High Priestess*/) &&
                inst->GetData(6 /*TYPE_IRON_HALL*/) != kEncDone)
                return true;
        }
        else if (mapId == 229) // Blackrock Spire
        {
            if (entry == 9816 /*Pyroguard Emberseer*/ && inst->GetData(0 /*TYPE_ROOM_EVENT*/) != kEncDone)
                return true;
            if ((entry == 10430 /*The Beast*/ || entry == 10363 /*General Drakkisath*/) &&
                (inst->GetData(1 /*TYPE_EMBERSEER*/) != kEncDone || inst->GetData(3 /*TYPE_STADIUM*/) != kEncDone))
                return true;
        }
        else if (mapId == 429) // Dire Maul
        {
            if (entry == 11492 /*Alzzin the Wildshaper*/ && inst->GetData(2 /*TYPE_IRONBARK*/) != kEncDone)
                return true;
            if (entry == 11496 /*Immol'thar*/ &&
                (inst->GetData(6 /*TYPE_PYLON_1*/) != kEncDone ||
                 inst->GetData(7 /*TYPE_PYLON_2*/) != kEncDone ||
                 inst->GetData(8 /*TYPE_PYLON_3*/) != kEncDone ||
                 inst->GetData(9 /*TYPE_PYLON_4*/) != kEncDone ||
                 inst->GetData(10 /*TYPE_PYLON_5*/) != kEncDone))
                return true;
            if (entry == 11486 /*Prince Tortheldrin*/ && inst->GetData(4 /*TYPE_IMMOLTHAR*/) != kEncDone)
                return true;
        }
        else if (mapId == 289) // Scholomance
        {
            if ((entry == 10508 /*Ras Frostwhisper*/ ||
                 entry == 10502 /*Lady Illucia Barov*/ || entry == 10504 /*Lord Alexei Barov*/ ||
                 entry == 10505 /*Instructor Malicia*/ || entry == 10507 /*The Ravenian*/ ||
                 entry == 10901 /*Lorekeeper Polkelt*/ || entry == 11261 /*Doctor Theolen Krastinov*/) &&
                inst->GetData(1 /*TYPE_RATTLEGORE*/) != kEncDone)
                return true;
            if (entry == 1853 /*Darkmaster Gandling*/ &&
                (inst->GetData(3 /*TYPE_MALICIA*/) != kEncDone ||
                 inst->GetData(4 /*TYPE_THEOLEN*/) != kEncDone ||
                 inst->GetData(5 /*TYPE_POLKELT*/) != kEncDone ||
                 inst->GetData(6 /*TYPE_RAVENIAN*/) != kEncDone ||
                 inst->GetData(7 /*TYPE_ALEXEI_BAROV*/) != kEncDone ||
                 inst->GetData(8 /*TYPE_ILLUCIA_BAROV*/) != kEncDone))
                return true;
        }
        else if (mapId == 329) // Stratholme
        {
            if (entry == 10440 /*Baron Rivendare*/ &&
                (inst->GetData(1 /*TYPE_BARONESS*/) != kEncSpecial ||
                 inst->GetData(2 /*TYPE_NERUB*/) != kEncSpecial ||
                 inst->GetData(3 /*TYPE_PALLID*/) != kEncSpecial ||
                 inst->GetData(4 /*TYPE_RAMSTEIN*/) != kEncDone ||
                 inst->GetData(8 /*TYPE_BLACK_GUARDS*/) != kEncDone))
                return true;
        }
        else if (mapId == 469 && sPlayerbotAIConfig.classicRaidMechanics) // Blackwing Lair
        {
            if (entry == 13020 /*Vaelastrasz*/ && inst->GetData(0 /*TYPE_RAZORGORE*/) != kEncDone)
                return true;
            if (entry == 12017 /*Broodlord Lashlayer*/ && inst->GetData(1 /*TYPE_VAELASTRASZ*/) != kEncDone)
                return true;
            if ((entry == 11983 /*Firemaw*/ || entry == 14601 /*Ebonroc*/ || entry == 11981 /*Flamegor*/) &&
                inst->GetData(2 /*TYPE_LASHLAYER*/) != kEncDone)
                return true;
            if (entry == 14020 /*Chromaggus*/ &&
                (inst->GetData(3 /*TYPE_FIREMAW*/) != kEncDone ||
                 inst->GetData(4 /*TYPE_EBONROC*/) != kEncDone ||
                 inst->GetData(5 /*TYPE_FLAMEGOR*/) != kEncDone))
                return true;
            if ((entry == 10162 /*Lord Victor Nefarius*/ || entry == 11583 /*Nefarian*/) &&
                inst->GetData(6 /*TYPE_CHROMAGGUS*/) != kEncDone)
                return true;
        }
        else if (mapId == 309 && sPlayerbotAIConfig.classicRaidMechanics) // Zul'Gurub
        {
            if (entry == 14834 /*Hakkar*/ &&
                (inst->GetData(0 /*TYPE_JEKLIK*/) != kEncDone ||
                 inst->GetData(1 /*TYPE_VENOXIS*/) != kEncDone ||
                 inst->GetData(2 /*TYPE_MARLI*/) != kEncDone ||
                 inst->GetData(3 /*TYPE_THEKAL*/) != kEncDone ||
                 inst->GetData(4 /*TYPE_ARLOKK*/) != kEncDone))
                return true;

            if (entry == 11382 /*Bloodlord Mandokir*/ &&
                bot->IsWithinDist3d(-12196.3f, -1948.4f, 130.4f, 120.0f))
            {
                std::list<Unit*> speakerList;
                MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 11391 /*Vilebranch Speaker*/, 80.0f);
                MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(speakerList, u_check);
                Cell::VisitAllObjects(bot, searcher, 80.0f, ai::IsInParallelBotSense());
                for (Unit* u : speakerList)
                {
                    if (u && u->IsAlive())
                        return true;
                }
            }
        }
        else if (mapId == 509 && sPlayerbotAIConfig.classicRaidMechanics) // Ruins of Ahn'Qiraj
        {
            if (entry > 0 && ai::RuinsOfAhnqiraj::IsAq20ProgressionEntryLocked(static_cast<uint32>(entry), inst))
                return true;
        }
        else if (mapId == 531 && sPlayerbotAIConfig.classicRaidMechanics) // Temple of Ahn'Qiraj
        {
            if (entry == 15378 || entry == 15379 || entry == 15380 || entry == 15963)
                return true;

            if (entry == 15516 /*Battleguard Sartura*/ && inst->GetData(0 /*TYPE_SKERAM*/) != kEncDone)
                return true;
            if (entry == 15510 /*Fankriss the Unyielding*/ && inst->GetData(2 /*TYPE_SARTURA*/) != kEncDone)
                return true;
            if (entry == 15509 /*Princess Huhuran*/ && inst->GetData(3 /*TYPE_FANKRISS*/) != kEncDone)
                return true;
            if ((entry == 15275 /*Emperor Vek'nilash*/ || entry == 15276 /*Emperor Vek'lor*/) &&
                inst->GetData(5 /*TYPE_HUHURAN*/) != kEncDone)
                return true;
            if ((entry == 15517 /*Ouro*/ || entry == 15957 /*Ouro Spawner*/ ||
                 entry == 15589 /*Eye of C'Thun*/ || entry == 15727 /*C'Thun*/) &&
                inst->GetData(6 /*TYPE_TWINS*/) != kEncDone)
                return true;
            if (entry == 15957 /*Ouro Spawner*/ &&
                (inst->GetData(7 /*TYPE_OURO*/) == 1 /*IN_PROGRESS*/ || inst->GetData(7 /*TYPE_OURO*/) == kEncDone))
                return true;
            if (entry == 15727 /*C'Thun*/)
            {
                if (inst->GetData(8 /*TYPE_CTHUN*/) != 1 /*IN_PROGRESS*/)
                    return true;
                std::list<Unit*> eyeList;
                MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 15589 /*Eye of C'Thun*/, 250.0f);
                MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(eyeList, u_check);
                Cell::VisitAllObjects(bot, searcher, 250.0f, ai::IsInParallelBotSense());
                for (Unit* u : eyeList)
                {
                    if (u && u->IsAlive())
                        return true;
                }
            }
            if (entry == 15589 /*Eye of C'Thun*/ && inst->GetData(8 /*TYPE_CTHUN*/) == 1 /*IN_PROGRESS*/)
            {
                std::list<Unit*> cthunList;
                MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 15727 /*C'Thun*/, 250.0f);
                MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(cthunList, u_check);
                Cell::VisitAllObjects(bot, searcher, 250.0f, ai::IsInParallelBotSense());
                for (Unit* u : cthunList)
                {
                    if (u && u->IsAlive() && !u->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
                        return true;
                }
            }
        }
        else if (mapId == 533 && sPlayerbotAIConfig.classicRaidMechanics) // Naxxramas
        {
            if (entry == 15953 /*Grand Widow Faerlina*/ && inst->GetData(0 /*TYPE_ANUB_REKHAN*/) != kEncDone)
                return true;
            if (entry == 15952 /*Maexxna*/ && inst->GetData(1 /*TYPE_FAERLINA*/) != kEncDone)
                return true;
            if (entry == 15936 /*Heigan the Unclean*/ && inst->GetData(3 /*TYPE_NOTH*/) != kEncDone)
                return true;
            if (entry == 16011 /*Loatheb*/ && inst->GetData(4 /*TYPE_HEIGAN*/) != kEncDone)
                return true;
            if (entry == 16060 /*Gothik the Harvester*/ && inst->GetData(6 /*TYPE_RAZUVIOUS*/) != kEncDone)
                return true;
            if ((entry == 16062 /*Mograine*/ || entry == 16063 /*Zeliek*/ ||
                 entry == 16064 /*Thane Korth'azz*/ || entry == 16065 /*Blaumeux*/) &&
                inst->GetData(7 /*TYPE_GOTHIK*/) != kEncDone)
                return true;
            if ((entry == 15931 /*Grobbulus*/ || entry == 15932 /*Gluth*/) &&
                inst->GetData(9 /*TYPE_PATCHWERK*/) != kEncDone)
                return true;
            if ((entry == 15928 /*Thaddius*/ || entry == 15929 /*Stalagg*/ || entry == 15930 /*Feugen*/) &&
                inst->GetData(11 /*TYPE_GLUTH*/) != kEncDone)
                return true;

            bool const allWingsDone =
                inst->GetData(2 /*TYPE_MAEXXNA*/) == kEncDone &&
                inst->GetData(5 /*TYPE_LOATHEB*/) == kEncDone &&
                inst->GetData(8 /*TYPE_FOUR_HORSEMEN*/) == kEncDone &&
                inst->GetData(12 /*TYPE_THADDIUS*/) == kEncDone;
            if ((entry == -181356 /*GO Sapphiron Birth*/ || entry == 15989 /*Sapphiron*/) && !allWingsDone)
                return true;
            if (entry == 15989 /*Sapphiron*/ && inst->GetData(13 /*TYPE_SAPPHIRON*/) == kEncNotStarted)
                return true;
            if (entry == 15990 /*Kel'Thuzad*/ && inst->GetData(13 /*TYPE_SAPPHIRON*/) != kEncDone)
                return true;
        }

        return false;
    }
}

PlayerTravelInfo::PlayerTravelInfo(Player* player)
{
    PlayerbotAI* ai = player->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    position = player;

    team = player->GetTeam();
    level = player->GetLevel();
    currentSkill[SKILL_MINING] = player->GetSkillValue(SKILL_MINING);
    currentSkill[SKILL_HERBALISM] = player->GetSkillValue(SKILL_HERBALISM);
    currentSkill[SKILL_FISHING] = player->GetSkillValue(SKILL_FISHING);
    currentSkill[SKILL_SKINNING] = player->GetSkillValue(SKILL_SKINNING);

    skillMax[SKILL_MINING] = player->GetSkillMax(SKILL_MINING);
    skillMax[SKILL_HERBALISM] = player->GetSkillMax(SKILL_HERBALISM);
    skillMax[SKILL_FISHING] = player->GetSkillMax(SKILL_FISHING);
    skillMax[SKILL_SKINNING] = player->GetSkillMax(SKILL_SKINNING);

    money = player->GetMoney();

    if (Group* grp = player->GetGroup())
    {
        groupSize = grp->GetMembersCount();
        isRaid = grp->IsRaidGroup();

        uint32 flexTankOnly = 0;
        uint32 flexHealOnly = 0;
        uint32 flexBoth = 0;
        bool matchedDedTank = false;
        bool matchedDedHeal = false;

        for (auto const& slot : grp->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member)
                continue;

            if (member->isRealPlayer())
                hasRealPlayer = true;

            bool memberIsTank = false;
            bool memberIsHealer = false;
            if (member->GetMapId() == player->GetMapId())
            {
                if (PlayerbotAI::IsTank(member, false))
                {
                    hasTank = true;
                    memberIsTank = true;
                }
                if (PlayerbotAI::IsHeal(member, false))
                {
                    hasHealer = true;
                    memberIsHealer = true;
                }
            }
            else
            {
                BotRoles const roles = AiFactory::GetPlayerRoles(member->getClass(), AiFactory::GetPlayerSpecTab(member));
                if (roles & BOT_ROLE_TANK)
                {
                    hasTank = true;
                    memberIsTank = true;
                }
                if (roles & BOT_ROLE_HEALER)
                {
                    hasHealer = true;
                    memberIsHealer = true;
                }
            }

            if (memberIsTank && !matchedDedTank)
            {
                matchedDedTank = true;
            }
            else if (memberIsHealer && !matchedDedHeal)
            {
                matchedDedHeal = true;
            }
            else
            {
                uint8 const cls = member->getClass();
                bool const canFT = (cls == CLASS_WARRIOR ||
                    (cls == CLASS_DRUID && member->HasSpell(5487)) ||
                    (cls == CLASS_PALADIN && member->HasSpell(25780)));
                bool const canFH = (!memberIsTank &&
                    (cls == CLASS_PRIEST || cls == CLASS_PALADIN || cls == CLASS_SHAMAN || cls == CLASS_DRUID));
                if (canFT)
                    hasFlexTank = true;
                if (canFT && canFH)
                    ++flexBoth;
                else if (canFT)
                    ++flexTankOnly;
                else if (canFH)
                    ++flexHealOnly;
            }
        }

        bool okTank = matchedDedTank;
        bool okHeal = matchedDedHeal;
        if (!okTank)
        {
            if (flexTankOnly > 0)
            {
                --flexTankOnly;
                okTank = true;
            }
            else if (flexBoth > 0)
            {
                --flexBoth;
                okTank = true;
            }
        }
        if (!okHeal)
        {
            if (flexHealOnly > 0)
            {
                --flexHealOnly;
                okHeal = true;
            }
            else if (flexBoth > 0)
            {
                --flexBoth;
                okHeal = true;
            }
        }
        hasFlexDungeonRoles = (okTank && okHeal);
    }

    focusList = AI_VALUE(focusQuestTravelList, "focus travel target");

    {
        std::string dummyOrderName;
        sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().GetActiveDungeonOrder(
            player->GetGUIDLow(), activeDungeonOrderMapId, dummyOrderName, &activeDungeonOrderWingId);
        sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetActiveRaidOrder(
            player->GetGUIDLow(), activeRaidOrderMapId, dummyOrderName);
    }

    for (auto& [valueName, value] : boolValues)
        value = AI_VALUE(bool, valueName);

    for (auto& [valueName, value] : uint8Values)
        value = AI_VALUE(uint8, valueName);

    for (auto& [valueName, value] : uint32Values)
        value = AI_VALUE(uint32, valueName);
}

std::string EntryTravelDestination::GetShortName() const
{
    switch (purpose)
    {
    case TravelDestinationPurpose::QuestGiver:
        return "questgiver";
    case TravelDestinationPurpose::QuestObjective1:
    case TravelDestinationPurpose::QuestObjective2:
    case TravelDestinationPurpose::QuestObjective3:
    case TravelDestinationPurpose::QuestObjective4:
        return "questobjective";
    case TravelDestinationPurpose::QuestTaker:
        return "questtaker";
    case TravelDestinationPurpose::Vendor:
        return "vendor";
    case TravelDestinationPurpose::AH:
        return "ah";
    case TravelDestinationPurpose::Repair:
        return "repair";
    case TravelDestinationPurpose::Mail:
        return "mail";
    case TravelDestinationPurpose::Bank:
        return "bank";
    case TravelDestinationPurpose::Trainer:
        return "trainer";
    case TravelDestinationPurpose::Explore:
        return "explore";
    case TravelDestinationPurpose::GenericRpg:
        return "rpg";
    case TravelDestinationPurpose::Grind:
        return "grind";
    case TravelDestinationPurpose::Boss:
        return  "boss";
    case TravelDestinationPurpose::GatherFishing:
    case TravelDestinationPurpose::GatherHerbalism:
    case TravelDestinationPurpose::GatherMining:
    case TravelDestinationPurpose::GatherSkinning:
        return "gather";
    default:
        return "unknown";
    }
    return "none";
};

void TravelDestination::RecordPointEvent(int16 eventId)
{
    if (eventId == 0)
    {
        m_hasNonEventPoint = true;
        return;
    }

    if (std::find(m_eventIds.begin(), m_eventIds.end(), eventId) == m_eventIds.end())
        m_eventIds.push_back(eventId);
}

bool TravelDestination::HasActiveEventPoint() const
{
    if (m_hasNonEventPoint || m_eventIds.empty())
        return true;

    for (int16 eventId : m_eventIds)
    {
        if (eventId > 0 && sGameEventMgr.IsActiveEvent(static_cast<uint16>(eventId)))
            return true;
        if (eventId < 0 && !sGameEventMgr.IsActiveEvent(static_cast<uint16>(-eventId)))
            return true;
    }

    return false;
}

std::string QuestTravelDestination::GetTitle() const {
    return ChatHelper::formatQuest(GetQuestTemplate());
}

bool QuestRelationTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{
    if (!info.GetBoolValue2("has strategy", "rpg quest"))
        return false;

    bool forceThisQuest = info.HasFocusQuest();

    if (forceThisQuest && !info.IsFocusQuest(GetQuestId()))
        return false;

    const Quest* quest = GetQuestTemplate();

    if (GetRelation() == 0)
    {
        int32 const maxQuestAbove = (sPlayerbotAIConfig.safeTravelAndGraduation && info.GetLevel() < 57) ? 4 : 5;
        if (!forceThisQuest && (int32)quest->GetQuestLevel() >= (int32)info.GetLevel() + maxQuestAbove)
            return false;

        if ((int32)info.GetLevel() < quest->GetMinLevel() || (int32)info.GetLevel() > quest->GetMaxLevel())
            return false;

        if (OnMap(info.GetPosition())) //CanTakeQuest will check required conditions which will fail on a different map.
            if (quest->GetRequiredCondition())          //So we skip this quest for now.
                return false;

        if (!info.HasFocusQuest())
        {
            if (info.GetBoolValue("can fight equal"))
            {
                uint8 const minFreeSlots = sPlayerbotAIConfig.safeTravelAndGraduation ? 4 : 5;
                if (info.GetUint8Value("free quest log slots") < minFreeSlots)
                    return false;
            }
            else
            {
                if (info.GetUint8Value("free quest log slots") < 10)
                    return false;
            }

            //Do not try to pick up dungeon/elite quests in instances without a group.
            if ((quest->GetType() == QUEST_TYPE_ELITE || quest->GetType() == QUEST_TYPE_DUNGEON) && !info.GetBoolValue("can fight boss"))
                return false;
        }
    }
    else
    {
        //Do not try to hand-in dungeon/elite quests in instances without a group.
        if ((quest->GetType() == QUEST_TYPE_ELITE || quest->GetType() == QUEST_TYPE_DUNGEON) && !info.GetBoolValue("can fight boss"))
        {
            if (IsOverWorld(info.GetPosition()))
                return false;
        }
    }

    return true;
}

bool QuestRelationTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const {
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    if(!IsPossible(info))
        return false;

    bool forceThisQuest = info.HasFocusQuest(); //Checked in IsPossible if it's 'this' quest.

    if (GetRelation() == 0)
    {
        if (!bot->GetMap()->IsContinent() && (GetClosestPoint(bot)->getMapId() != bot->GetMapId())) //This gives issues for bot->CanTakeQuest so stop here.
            return false;

        if (forceThisQuest)
        {
            if (!AI_VALUE2(bool, "group or", "following party,can accept quest npc::" + std::to_string(GetEntry()))) //Noone has yellow exclamation mark.
                if (!AI_VALUE2(bool, "group or", "following party,can accept quest low level npc::" + std::to_string(GetEntry()))) //Noone can do this quest.
                    return false;
        }
        else
        {
            if (info.GetBoolValue("can fight equal"))
            {
                if (!AI_VALUE2(bool, "group or", "following party,can accept quest npc::" + std::to_string(GetEntry()))) //Noone has yellow exclamation mark.
                    if (!AI_VALUE2(bool, "group or", "following party,can accept quest low level npc::" + std::to_string(GetEntry()) + ",need quest reward::" + std::to_string(GetQuestId()))) //Noone can do this quest for a usefull reward.
                        return false;
            }
            else
            {
                if (sPlayerbotAIConfig.safeTravelAndGraduation && !ai->HasRealPlayerMaster())
                {
                    if (info.GetBoolValue("can repair") ||
                        (bot->GetLevel() >= 10 && TravelMgr::IsStarterNurseryLocation(WorldPosition(bot))))
                        return false;
                }

                if (!AI_VALUE2(bool, "group or", "following party,can accept quest low level npc::" + std::to_string(GetEntry()))) //Noone can pick up this quest for money.
                    return false;
            }
        }
    }
    else
    {
        if (!AI_VALUE2(bool, "group or", "following party,can turn in quest npc::" + std::to_string(GetEntry())))
            return false;
    }

    if (GetEntry() > 0)
    {
        return !GuidPosition(HIGHGUID_UNIT, GetEntry()).IsHostileTo(bot);
    }

    return true;
}

std::string QuestRelationTravelDestination::GetTitle() const {
    std::ostringstream out;

    out << "talk to ";

    if (GetRelation() == 0)
        out << "questgiver ";
    else
        out << "questtaker ";

    out << ChatHelper::formatWorldEntry(GetEntry());
    return out.str();
}

bool QuestObjectiveTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{
    if (!info.GetBoolValue2("has strategy", "rpg quest"))
        return false;

    bool forceThisQuest = info.HasFocusQuest();

    if (forceThisQuest && !info.IsFocusQuest(GetQuestId()))
        return false;

    bool skipShouldGrindCheck = false;

    //Check mob level
    if (GetEntry() > 0)
    {
    }

    if (IsOverWorld(info.GetPosition()) &&
        info.GetBoolValue("should repair") &&
        info.GetBoolValue("can repair") &&
        (info.GetUint8Value("durability") <= 20 ||
         (sPlayerbotAIConfig.livingEconomyOverhaul && !info.GetBoolValue("can fight equal"))))
    {
        return false;
    }

    if (!forceThisQuest)
    {
        if ((int32)GetQuestTemplate()->GetQuestLevel() > (int32)info.GetLevel() + (int32)1)
            return false;

        if (!skipShouldGrindCheck && GetQuestTemplate()->GetQuestLevel() + 5 > (int)info.GetLevel() && !info.GetBoolValue("can fight equal"))
            return false;
    }

    if (info.IsInRaid() != (GetQuestTemplate()->GetType() == QUEST_TYPE_RAID))
        return false;


    bool skipKillableCheck = false;

    //Check mob level
    if (GetEntry() > 0)
    {

        CreatureInfo const* cInfo = GetCreatureInfo();

        if (cInfo->NpcFlags & UNIT_NPC_FLAG_VENDOR && GetQuestTemplate()->ReqItemId[GetObjective()])
        {
            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(GetQuestTemplate()->ReqItemId[GetObjective()]);
            if (GetQuestTemplate()->ReqItemCount[GetObjective()] * proto->BuyPrice > info.GetMoney()) //Need more money.
                return false;

            skipKillableCheck = true;
        }

        if (!skipKillableCheck && !forceThisQuest)
        {
            if (cInfo && (int)cInfo->MaxLevel - (int)info.GetLevel() > 4)
                return false;

            //Do not try to hand-in dungeon/elite quests in instances without a group.
            if (cInfo->Rank > CREATURE_ELITE_NORMAL)
            {
                if (!IsOverWorld(info.GetPosition()) && info.GetPosition().getMapId() != 609 && !info.GetBoolValue("can fight boss"))
                    return false;
                else if (!info.GetBoolValue("can fight elite"))
                    return false;
            }
        }
    }

    if (!forceThisQuest)
    {
        if (!skipKillableCheck && GetQuestTemplate()->GetType() == QUEST_TYPE_ELITE && !info.GetBoolValue("can fight elite"))
            return false;

        //Do not try to do dungeon/elite quests in instances without a group.
        if ((GetQuestTemplate()->GetType() == QUEST_TYPE_ELITE || GetQuestTemplate()->GetType() == QUEST_TYPE_DUNGEON || GetQuestTemplate()->GetType() == QUEST_TYPE_RAID) && !info.GetBoolValue("can fight boss"))
        {
            if (!IsOverWorld(info.GetPosition()))
                return false;
        }

        //Do not try to do pvp quests in bg's (no way to travel there). 
        if (GetQuestTemplate()->GetType() == QUEST_TYPE_PVP)
        {
            if (!IsOverWorld(info.GetPosition()))
                return false;
        }
    }

    return true;
}

bool QuestObjectiveTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const {
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    if (!IsPossible(info))
        return false;

    bool forceThisQuest = info.HasFocusQuest();

    bool skipKillableCheck = false;

    if (GetEntry() > 0)
    {

        CreatureInfo const* cInfo = GetCreatureInfo();

        if (!skipKillableCheck && cInfo->NpcFlags & UNIT_NPC_FLAG_VENDOR && GetQuestTemplate()->ReqItemId[GetObjective()] &&
            !GuidPosition(HIGHGUID_UNIT, GetEntry()).IsHostileTo(bot))
        {
            skipKillableCheck = true;
        }
    }

    if (!skipKillableCheck)
        skipKillableCheck = ai->CanSpellClick(bot, GetEntry());

    std::vector<std::string> qualifier = { std::to_string(GetQuestTemplate()->GetQuestId()), std::to_string(GetObjective()) };

    if (!AI_VALUE2(bool, "group or", "following party,need quest objective::" + Qualified::MultiQualify(qualifier, ","))) //Noone needs the quest objective.
        return false;

    WorldPosition botPos(bot);

    if (IsDungeonProgressionEntryLocked(bot, ClosestMapId(botPos), GetEntry()))
        return false;

    if (!skipKillableCheck && GetEntry() > 0 && !IsOut(botPos))
    {
        TravelTarget* target = AI_VALUE(TravelTarget*, "travel target");

        //Only look for the target if it is unique or if we are currently working on it.
        if (IsUnique() || (target->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK && target->GetEntry() == GetEntry()))
        {
            std::list<ObjectGuid> targets = AI_VALUE(std::list<ObjectGuid>, "possible targets");

            for (auto& target : targets)
                if (target.GetEntry() == GetEntry() && target.IsCreature() && ai->GetCreature(target) && ai->GetCreature(target)->IsAlive())
                    return true;

            return false;
        }
    }

    return true;
}

std::string QuestObjectiveTravelDestination::GetTitle() const {
    std::ostringstream out;

    if (GetQuestTemplate()->ReqItemCount[GetObjective()] > 0)
        out << "loot " << ChatHelper::formatItem(sObjectMgr.GetItemPrototype(GetQuestTemplate()->ReqItemId[GetObjective()]), 0, 0) << " from";
    else if (GetEntry() > 0)
        out << "kill";
    else
        out << "use";

    out << " " << ChatHelper::formatWorldEntry(GetEntry());

    out << " (objective " << (GetObjective() + 1) << ")";

    return out.str();
}

uint8 QuestObjectiveTravelDestination::GetObjective() const
{
    switch (GetPurpose())
    {
    case TravelDestinationPurpose::QuestObjective1:
        return 0;
    case TravelDestinationPurpose::QuestObjective2:
        return 1;
    case TravelDestinationPurpose::QuestObjective3:
        return 2;
    case TravelDestinationPurpose::QuestObjective4:
        return 3;
    default:
        return 0;
    }
    return 0;
}

bool RpgTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{   
    //Horde pvp baracks
    if (ClosestMapId(info.GetPosition()) == 450 && info.GetTeam() == ALLIANCE)
        return false;

    //Alliance pvp baracks
    if (ClosestMapId(info.GetPosition()) == 449 && info.GetTeam() == HORDE)
        return false;

    // Keep random bots off neutral goblin AHs (Booty Bay / Gadgetzan / Everlook) while faction AHs are separate.
    if (GetPurpose() == TravelDestinationPurpose::AH && !sWorld.getConfig(CONFIG_BOOL_ALLOW_TWO_SIDE_INTERACTION_AUCTION))
    {
        CreatureInfo const* cInfo = GetCreatureInfo();
        FactionTemplateEntry const* fte = cInfo ? sFactionTemplateStore.LookupEntry(cInfo->Faction) : nullptr;
        const uint32 teamMask = info.GetTeam() == ALLIANCE ? FACTION_GROUP_MASK_ALLIANCE : FACTION_GROUP_MASK_HORDE;
        if (!fte || !(fte->factionGroupMask & teamMask))
            return false;
    }

    return true;
}

bool RpgTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    if (!IsPossible(info))
        return false;   

    // Champions' Hall (449) and Hall of Legends (450) require CURRENT visualRank >= ENTER_HALL_RANK (6).
    const uint32 closestMap = ClosestMapId(info.GetPosition());
    if ((closestMap == 449 || closestMap == 450) && bot->GetHonorRankInfo().visualRank < ENTER_HALL_RANK)
        return false;

    //Once the target rpged with it is added to the ignore list. We can now move on.
    std::set<ObjectGuid>& ignoreList = AI_VALUE(std::set<ObjectGuid>&,"ignore rpg target");

    for (auto& i : ignoreList)
    {
        const int32 ignoredEntry = i.IsGameObject() ? -static_cast<int32>(i.GetEntry()) : static_cast<int32>(i.GetEntry());
        if (ignoredEntry == GetEntry())
        {
            return false;
        }
    }    

    if (GetEntry() <= 0)
        return true;

    return !GuidPosition(HIGHGUID_UNIT, GetEntry()).IsHostileTo(bot);
}

std::string RpgTravelDestination::GetTitle() const 
{
    std::ostringstream out;

    switch (GetPurpose())
    {    
    case TravelDestinationPurpose::Vendor:
        out << "sell items to";
        break;
    case TravelDestinationPurpose::AH:
        out << "put items on auction at";
        break;
    case TravelDestinationPurpose::Repair:
        out << "repair at";
        break;
    case TravelDestinationPurpose::Mail:
        out << "receive mail from";
        break;
    case TravelDestinationPurpose::Trainer:
        out << "train a skill at";
        break;
    case TravelDestinationPurpose::GenericRpg: 
        out << "find"; //Named travel purpose.
        break;
    default:
        out << "";
        break;
    }

    /*
    out << " " << GetShortName();

    if (GetEntry() > 0)
        out << " npc ";
    else
        out << " object ";

    */

    out << " ";

    out << ChatHelper::formatWorldEntry(GetEntry());

    return out.str();
}

AreaTableEntry const* ZoneTravelDestination::GetArea() const
{
    for (uint32 areaid = 0; areaid <= sAreaStore.GetNumRows(); ++areaid)
    {
        AreaTableEntry const* areaEntry = sAreaStore.LookupEntry(areaid);
        if (areaEntry && areaEntry->ID == GetEntry())
        {
            return areaEntry;
        }
    }

    return nullptr;
}

bool ExploreTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{
    if (info.GetPosition().isOverworld() &&
        info.GetBoolValue("should repair") &&
        info.GetBoolValue("can repair") &&
        info.GetUint8Value("durability") <= 20)
    {
        return false;
    }

    AreaTableEntry const* area = GetArea();

    if (GetLevel() && (uint32)GetLevel() > info.GetLevel() && info.GetLevel() < DEFAULT_MAX_LEVEL)
        return false;

    return true;
}

bool ExploreTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const
{
    if (!IsPossible(info))
        return false;

    AreaTableEntry const* area = GetArea();

    if (area->exploreFlag == 0xffff)
        return false;
    int offset = area->exploreFlag / 32;

    uint32 val = (uint32)(1 << (area->exploreFlag % 32));
    uint32 currFields = bot->GetUInt32Value(PLAYER_EXPLORED_ZONES_1 + offset);

    return !(currFields & val);    
}

bool GrindTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{
    if (info.GetBoolValue("should repair") && info.GetBoolValue("can repair"))
        return false;

    if (info.GetBoolValue("should sell") && (info.GetBoolValue("can sell") || info.GetBoolValue("can ah sell")))
        return false;

    CreatureInfo const* cInfo = GetCreatureInfo();


    int32 botLevel = info.GetLevel();

    uint8 botPowerLevel = info.GetUint8Value("durability");
    float levelMod = botPowerLevel / 500.0f; //(0-0.2f)
    float levelBoost = botPowerLevel / 50.0f; //(0-2.0f)

    int32 maxLevel = std::max(botLevel * (0.5f + levelMod), botLevel - 5.0f + levelBoost);
    int32 minLevel = std::max(botLevel * (0.4f + levelMod), botLevel - 12.0f + levelBoost);

    if (sPlayerbotAIConfig.safeTravelAndGraduation &&
        botLevel >= 8 &&
        botLevel < DEFAULT_MAX_LEVEL &&
        info.GetBoolValue("can fight equal") &&
        botPowerLevel >= 60)
    {
        int32 const durPenalty = (botPowerLevel < 80) ? 1 : 0;
        int32 const targetMaxLevel = (botPowerLevel >= 80) ? botLevel : std::max<int32>(1, botLevel - 1 - durPenalty);
        maxLevel = std::max<int32>(maxLevel, targetMaxLevel);
        minLevel = std::max<int32>(minLevel, std::max<int32>(1, botLevel - 4 - durPenalty));
    }

    if (botLevel >= DEFAULT_MAX_LEVEL)
    {
        maxLevel = (botPowerLevel >= 80) ? 59 : 58;
        minLevel = 52;
    }

    if ((int32)cInfo->MaxLevel > maxLevel) //@lvl5 max = 3, @lvl60 max = 59
        return false;

    if ((int32)cInfo->MaxLevel < minLevel) //@lvl5 min = 3, @lvl60 min = 52
        return false;

    const bool isEndgameFarmMob = (cInfo->MinLootGold == 0 &&
        cInfo->MaxLevel >= 50 &&
        cInfo->Rank == CREATURE_ELITE_NORMAL &&
        cInfo->LootId > 0 &&
        cInfo->NpcFlags == 0 &&
        (cInfo->CreatureType == CREATURE_TYPE_ELEMENTAL ||
         cInfo->CreatureType == CREATURE_TYPE_DEMON ||
         cInfo->CreatureType == CREATURE_TYPE_UNDEAD ||
         cInfo->CreatureType == CREATURE_TYPE_DRAGONKIN));

    const bool isLevelingBeast = (sPlayerbotAIConfig.safeTravelAndGraduation &&
        botLevel < DEFAULT_MAX_LEVEL &&
        cInfo->MinLootGold == 0 &&
        cInfo->MaxLevel >= 10 &&
        cInfo->Rank == CREATURE_ELITE_NORMAL &&
        cInfo->LootId > 0 &&
        cInfo->NpcFlags == 0 &&
        cInfo->CreatureType == CREATURE_TYPE_BEAST &&
        !info.GetBoolValue("should get money"));

    if (cInfo->MinLootGold == 0 && !isEndgameFarmMob && !isLevelingBeast)
        return false;

    if (cInfo->Rank > CREATURE_ELITE_NORMAL && !info.GetBoolValue("can fight elite"))
        return false;

    return true;
}

bool GrindTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    if (!IsPossible(info))
        return false;

    return GuidPosition(bot).IsHostileTo(GuidPosition(HIGHGUID_UNIT, GetEntry()), bot->GetInstanceId());
}

std::string GrindTravelDestination::GetTitle() const
{
    std::ostringstream out;

    out << "get xp or gold from killing ";

    out << ChatHelper::formatWorldEntry(GetEntry());

    return out.str();
}

bool BossTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{
    if (!info.GetBoolValue("can fight boss"))
        return false;

    const MapEntry* mapEntry = ClosetMapEntry(info.GetPosition());
    bool const inSameDungeon = mapEntry && mapEntry->IsDungeon() && info.GetPosition().getMapId() == mapEntry->MapID;

    if (GetEntry() < 0)
    {
        GameObjectInfo const* goInfo = ObjectMgr::GetGameObjectInfo(static_cast<uint32>(-GetEntry()));
        if (!goInfo || info.GetLevel() < 55)
            return false;
    }
    else
    {
        CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(GetEntry());
        if (!cInfo)
            return false;

        int32 const maxLevelDelta = inSameDungeon ? 6 : 3;

        if ((int32)cInfo->MaxLevel > info.GetLevel() + maxLevelDelta)
            return false;
    }
    
    if (mapEntry)
    {
        if (mapEntry->MapID == 229 && !info.IsInRaid() && info.GetActiveDungeonOrderWingId() != 2 &&
            CapitalDungeonLfmMgr::IsUbrsBoss(GetEntry()))
            return false;

        if (inSameDungeon)
        {
            uint8 const physWing = CapitalDungeonLfmMgr::InferPhysicalDungeonWing(
                mapEntry->MapID, info.GetPosition().getX(), info.GetPosition().getY());
            if (physWing != 0 && !CapitalDungeonLfmMgr::IsBossInDungeonWing(mapEntry->MapID, physWing, GetEntry()))
                return false;
        }

        if (info.GetActiveDungeonOrderMapId() == mapEntry->MapID && info.GetActiveDungeonOrderWingId() != 0 &&
            !CapitalDungeonLfmMgr::IsBossInDungeonWing(mapEntry->MapID, info.GetActiveDungeonOrderWingId(), GetEntry()))
            return false;

        if (info.GetActiveRaidOrderMapId() != 0 && mapEntry->MapID != info.GetActiveRaidOrderMapId())
            return false;

        if (info.IsInRaid())
        {
            const bool isUbrs10 = (mapEntry->MapID == 229 && info.GetGroupSize() <= 10);
            if (mapEntry->IsNonRaidDungeon() && !isUbrs10)
                return false;

            if (mapEntry->IsRaid())
            {
                uint32 minRaidSize = 15;
                if (InstanceTemplate const* instTpl = ObjectMgr::GetInstanceTemplate(mapEntry->MapID))
                {
                    if (instTpl->maxPlayers >= 40)
                        minRaidSize = 25;
                    else if (instTpl->maxPlayers >= 20)
                        minRaidSize = 15;
                    else if (instTpl->maxPlayers > 0)
                        minRaidSize = std::max<uint32>(5, (instTpl->maxPlayers * 3) / 4);
                }

                if (info.GetGroupSize() < minRaidSize)
                    return false;
            }
        }
        else if (mapEntry->IsRaid())
        {
            return false;
        }
    }

    //Ragefire casm
    if (ClosestMapId(info.GetPosition()) == 389 && info.GetTeam() == ALLIANCE)
        return false;

    //Stockades
    if (ClosestMapId(info.GetPosition()) == 34 && info.GetTeam() == HORDE)
        return false;

    //Do not move to overworld bosses/uniques that are far away.
    if (mapEntry && mapEntry->IsContinent() && DistanceTo(info.GetPosition()) > 2000.0f)
        return false;

    return true;
}

WorldPosition* TravelMgr::FindPoint(uint64 rawGuid)
{
    auto itr = pointsMap.find(rawGuid);
    return itr != pointsMap.end() ? &itr->second : nullptr;
}

WorldPosition* BossTravelDestination::ResolveInstancePoint(Player* bot, WorldPosition* candidatePoint) const
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !bot->GetMap()->IsDungeon() || GetEntry() <= 0 || !candidatePoint || ai::IsInParallelBotSense())
        return candidatePoint;

    GuidPosition const* gp = static_cast<GuidPosition const*>(candidatePoint);
    if (!gp->IsCreature() || gp->getMapId() != bot->GetMapId())
        return candidatePoint;

    SpawnGroupEntry* sgEntry = bot->GetMap()->GetMapDataContainer().GetSpawnGroupByGuid(gp->GetCounter(), TYPEID_UNIT);
    if (!sgEntry)
        return candidatePoint;

    SpawnGroup* sg = bot->GetMap()->GetSpawnManager().GetSpawnGroup(sgEntry->Id);
    if (!sg)
        return candidatePoint;

    uint32 const bossEntry = static_cast<uint32>(GetEntry());
    if (sg->GetGuidEntry(gp->GetCounter()) == bossEntry)
        return candidatePoint;

    bool anyLive = false;
    bool allOnRespawn = !sgEntry->DbGuids.empty();
    time_t const now = time(nullptr);
    MapPersistentState* pState = bot->GetMap()->GetPersistentState();

    for (SpawnGroupDbGuids const& dbInfo : sgEntry->DbGuids)
    {
        uint32 const liveEntry = sg->GetGuidEntry(dbInfo.DbGuid);
        if (liveEntry == bossEntry)
        {
            if (WorldPosition* exact = sTravelMgr.FindPoint(ObjectGuid(HIGHGUID_UNIT, bossEntry, dbInfo.DbGuid).GetRawValue()))
                return exact;
        }

        if (liveEntry != 0)
            anyLive = true;

        if (!pState || pState->GetCreatureRespawnTime(dbInfo.DbGuid) <= now)
            allOnRespawn = false;
    }

    if (anyLive || allOnRespawn)
        return nullptr;

    return candidatePoint;
}

bool BossTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    if (!IsPossible(info))
        return false;

    if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
    {
        if (travelTarget->IsBossOnCooldown(GetEntry()))
            return false;
    }

    // Enforce physical wing scoping if bot's live position is inside SM (189) or Dire Maul (429).
    if (bot->IsInWorld() && !bot->IsBeingTeleported() &&
        (bot->GetMapId() == 189 || bot->GetMapId() == 429) &&
        ClosestMapId(WorldPosition(bot)) == bot->GetMapId())
    {
        uint8 const livePhysWing = CapitalDungeonLfmMgr::InferPhysicalDungeonWing(
            bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY());
        if (livePhysWing != 0 && !CapitalDungeonLfmMgr::IsBossInDungeonWing(bot->GetMapId(), livePhysWing, GetEntry()))
            return false;
    }

    // Enforce in-dungeon door/progression order across Classic dungeons so squads unlock
    // progression doors and clear prerequisite bosses before targeting locked/immune bosses.
    if (IsDungeonProgressionEntryLocked(bot, ClosestMapId(WorldPosition(bot)), GetEntry()))
        return false;

    if (GetEntry() < 0)
    {
        if (!sPlayerbotAIConfig.classicRaidMechanics)
            return false;

        if (GetEntry() == -180526 && bot->IsInWorld() && !bot->IsBeingTeleported() &&
            bot->GetMapId() == 309 && ClosestMapId(WorldPosition(bot)) == 309)
        {
            InstanceData* inst = bot->GetMap() ? bot->GetMap()->GetInstanceData() : nullptr;
            if (inst && inst->GetData(4 /*TYPE_ARLOKK*/) == 3 /*DONE*/)
                return false;

            std::list<Unit*> arlokkList;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 14515, 120.0f);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(arlokkList, u_check);
            Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
            for (Unit* u : arlokkList)
            {
                if (u && u->IsAlive())
                    return false;
            }

            return !bot->IsWithinDist3d(-11569.2f, -1627.9f, 41.3f, 25.0f);
        }

        if (GetEntry() == -181356)
        {
            if (!bot->IsInWorld() || bot->IsBeingTeleported() ||
                bot->GetMapId() != 533 || ClosestMapId(WorldPosition(bot)) != 533)
                return false;

            InstanceData* inst = bot->GetMap() ? bot->GetMap()->GetInstanceData() : nullptr;
            if (!inst)
                return false;

            uint32 const sapphState = inst->GetData(13 /*TYPE_SAPPHIRON*/);
            if (sapphState != 0 /*NOT_STARTED*/ && sapphState != 2 /*FAIL*/)
                return false;

            std::list<Unit*> sapphList;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 15989, 150.0f);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(sapphList, u_check);
            Cell::VisitAllObjects(bot, searcher, 150.0f, ai::IsInParallelBotSense());
            for (Unit* u : sapphList)
            {
                if (u && u->IsAlive())
                    return false;
            }

            return !bot->IsWithinDist3d(3522.6f, -5236.8f, 137.6f, 25.0f);
        }

        if (bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMap() && bot->GetMap()->IsDungeon() &&
            ClosestMapId(WorldPosition(bot)) == bot->GetMapId())
            return false;

        return bot->GetGroup() && bot->GetGroup()->GetMembersCount() >= 4 && AI_VALUE(bool, "can fight boss");
    }

    GuidPosition const bossGp(HIGHGUID_UNIT, GetEntry());
    ReputationRank const reaction = GuidPosition(bot).GetReactionTo(bossGp, bot->GetInstanceId());
    if (reaction >= REP_NEUTRAL)
    {
        bool allowNeutralDungeonBoss = false;
        MapEntry const* bossMap = ClosetMapEntry(WorldPosition(bot));
        int32 const bossEntry = GetEntry();
        if (bossMap && bossMap->IsDungeon())
        {
            // Explicitly allow triggered/scripted dungeon bosses whose template faction is friendly/neutral-gossip:
            // - Witch Doctor Zum'rah (7271, ZF): turns hostile at < 9y LOS
            // - Prince Tortheldrin (11486, DM West): turns hostile once Immol'thar (TYPE_IMMOLTHAR == DONE) dies
            // - Vectus (10432) & Marduk Blackpool (10433, Scholomance): neutral fac=15 with NpcFlags=1
            // - Vaelastrasz (13020) & Lord Victor Nefarius (10162, BWL): friendly gossip triggers
            if ((bossMap->MapID == 209 && bossEntry == 7271) ||
                (bossMap->MapID == 289 && (bossEntry == 10432 || bossEntry == 10433)))
            {
                allowNeutralDungeonBoss = true;
            }
            else if (sPlayerbotAIConfig.classicRaidMechanics && bossMap->MapID == 469 &&
                     (bossEntry == 13020 || bossEntry == 10162))
            {
                InstanceData* inst = (bot->IsInWorld() && bot->GetMapId() == 469 && bot->GetMap()) ? bot->GetMap()->GetInstanceData() : nullptr;
                uint32 const encIdx = (bossEntry == 13020) ? 1u /*TYPE_VAELASTRASZ*/ : 7u /*TYPE_NEFARIAN*/;
                if (!inst || inst->GetData(encIdx) != 3 /*DONE*/)
                    allowNeutralDungeonBoss = true;
            }
            else if (bossMap->MapID == 429 && bossEntry == 11486 &&
                     bot->IsInWorld() && bot->GetMapId() == 429 &&
                     bot->GetMap() && bot->GetMap()->GetInstanceData() &&
                     bot->GetMap()->GetInstanceData()->GetData(4 /*TYPE_IMMOLTHAR*/) == 3 /*DONE*/)
            {
                allowNeutralDungeonBoss = true;
            }
            else if (reaction == REP_NEUTRAL)
            {
                CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(bossEntry);
                if (cInfo && cInfo->NpcFlags == 0 && cInfo->LootId > 0 &&
                    (cInfo->UnitFlags & (UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_NOT_ATTACKABLE_1 | UNIT_FLAG_UNTARGETABLE | UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE)) == 0)
                {
                    allowNeutralDungeonBoss = true;
                }
            }
        }

        if (!allowNeutralDungeonBoss)
            return false;
    }

    WorldPosition botPos(bot);

    if (!IsOut(botPos))
    {
        if (!botPos.isOverworld())
        {
            WorldPosition* livePoint = ResolveInstancePoint(bot, GetClosestPoint(botPos));
            if (!livePoint)
                return false;

            bool sawDead = false;
            bool sawBlocked = false;
            auto checkTargets = [&](const std::string& valueName) -> int
            {
                std::list<ObjectGuid> targets = AI_VALUE(std::list<ObjectGuid>, valueName);
                for (auto& target : targets)
                {
                    if (target.GetEntry() != GetEntry() || !target.IsCreature())
                        continue;

                    if (Creature* creature = ai->GetCreature(target))
                    {
                        if (creature->IsAlive())
                        {
                            bool const isApproachTriggerBoss = (GetEntry() == 7271 /*Witch Doctor Zum'rah*/ &&
                                !creature->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SPAWNING | UNIT_FLAG_UNTARGETABLE | UNIT_FLAG_UNINTERACTIBLE));
                            bool const isOuroSpawnerTrigger = (sPlayerbotAIConfig.classicRaidMechanics &&
                                GetEntry() == 15957 && bot->GetMapId() == 531 &&
                                bot->GetMap() && bot->GetMap()->GetInstanceData() &&
                                bot->GetMap()->GetInstanceData()->GetData(7 /*TYPE_OURO*/) != 3 /*DONE*/);
                            bool const isKtTriggerBoss = (sPlayerbotAIConfig.classicRaidMechanics &&
                                GetEntry() == 15990 && bot->GetMapId() == 533 &&
                                bot->GetMap() && bot->GetMap()->GetInstanceData() &&
                                bot->GetMap()->GetInstanceData()->GetData(13 /*TYPE_SAPPHIRON*/) == 3 /*DONE*/ &&
                                bot->GetMap()->GetInstanceData()->GetData(14 /*TYPE_KELTHUZAD*/) != 3 /*DONE*/ &&
                                !bot->IsWithinDist3d(3716.4f, -5106.5f, 141.3f, 35.0f));
                            bool const isAttackable = isApproachTriggerBoss || isOuroSpawnerTrigger || isKtTriggerBoss ||
                                (!creature->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING | UNIT_FLAG_NOT_ATTACKABLE_1 | UNIT_FLAG_UNTARGETABLE | UNIT_FLAG_UNINTERACTIBLE)
                                && bot->CanAttack(creature));
                            if (isAttackable)
                                return 1;

                            if (sPlayerbotAIConfig.classicRaidMechanics && (GetEntry() == 13020 || GetEntry() == 10162) &&
                                creature->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP) &&
                                !bot->IsWithinDistInMap(creature, 25.0f))
                                return 1;

                            sawBlocked = true;
                            continue;
                        }
                        sawDead = true;
                    }
                }
                return 0;
            };

            if (checkTargets("possible targets no los") > 0 || checkTargets("nearest npcs") > 0)
                return true;

            if (sawBlocked)
                return false;

            checkTargets("nearest corpses");
            if (sawDead)
                return false;

            if (livePoint->getMapId() == botPos.getMapId() && botPos.distance(*livePoint) > 25.0f)
                return true;

            return false;
        }

        std::list<ObjectGuid> targets = AI_VALUE(std::list<ObjectGuid>, "possible targets");

        for (auto& target : targets)
            if (target.GetEntry() == GetEntry() && target.IsCreature() && ai->GetCreature(target) && ai->GetCreature(target)->IsAlive())
                return true;

        return false;
    }

    if (bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMap()->IsDungeon() &&
        ClosestMapId(botPos) == botPos.getMapId() &&
        !ResolveInstancePoint(bot, GetClosestPoint(botPos)))
    {
        return false;
    }

    if (AI_VALUE2(bool, "has upgrade", GetEntry()))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !ai->IsSafe(member))
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi)
                continue;

            if (AiObjectContext* memberContext = memberAi->GetAiObjectContext())
            {
                if (auto* hasUpgrade = memberContext->GetValue<bool>("has upgrade", GetEntry()))
                {
                    if (hasUpgrade->Get())
                        return true;
                }
            }
        }
    }

    // Inside a dungeon with a squad (3+ for leveling dungeons if a member dropped mid-run, 4+ otherwise),
    // clear every uncleared boss in the current instance even if it has no direct class-matched equippable drop (e.g. Oggleflint, Bazzalan).
    uint32 const minInDungeonSquad = (bot->GetMap() && bot->GetMap()->IsDungeon() && !bot->GetMap()->IsRaid() && bot->GetLevel() < 50) ? 3u : 4u;
    if (bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMap()->IsDungeon() &&
        ClosestMapId(botPos) == botPos.getMapId() &&
        bot->GetGroup() &&
        bot->GetGroup()->GetMembersCount() >= minInDungeonSquad &&
        AI_VALUE(bool, "can fight boss"))
    {
        return true;
    }

    return false;
}

std::string BossTravelDestination::GetTitle() const
{
    std::ostringstream out;

    out << "get loot from ";

    out << ChatHelper::formatWorldEntry(GetEntry());

    return out.str();
}

bool GatherTravelDestination::IsPossible(const PlayerTravelInfo& info) const
{
    if (info.GetPosition().isOverworld() &&
        info.GetBoolValue("should repair") &&
        info.GetBoolValue("can repair") &&
        info.GetUint8Value("durability") <= 20)
    {
        return false;
    }

    uint32 skillId = SKILL_NONE;
    uint32 reqSkillValue = 0;

    if (GetPurpose() == TravelDestinationPurpose::GatherFishing)
    {
        skillId = SKILL_FISHING;

        int32 fishBaseSkill = sObjectMgr.GetFishingBaseSkillLevel(GetEntry());

        if (!fishBaseSkill) //no fishable zone or area should be 0
            return false;

        reqSkillValue = sPlayerbotAIConfig.livingEconomyOverhaul
            ? (fishBaseSkill > 0 ? uint32(fishBaseSkill) : 0u)
            : (fishBaseSkill > 5 ? uint32(fishBaseSkill - 5) : 0u); //Give chance to levelup.
    }
    else if (GetEntry() > 0)
    {
        CreatureInfo const* cInfo = GetCreatureInfo();

        if (!cInfo)
            return false;

        skillId = cInfo->GetRequiredLootSkill();
        uint32 targetLevel = cInfo->MaxLevel;
        reqSkillValue = targetLevel < 10 ? 1 : targetLevel < 20 ? (targetLevel - 10) * 10 : targetLevel * 5;
    }
    else
    {
        GameObjectInfo const* goInfo = GetGoInfo();

        if (!goInfo)
            return false;

        uint32 lockId = goInfo->GetLockId();
        LockEntry const* lockInfo = sLockStore.LookupEntry(lockId);
        if (!lockInfo)
            return false;

        for (int i = 0; i < 8; ++i)
        {
            if (lockInfo->Type[i] == LOCK_KEY_SKILL)
                if (SkillByLockType(LockType(lockInfo->Index[i])) > 0)
                {
                    skillId = SkillByLockType(LockType(lockInfo->Index[i]));
                    reqSkillValue = std::max((uint32)1, lockInfo->Skill[i]);
                    break;
                }
        }
    }

    if (!info.GetCurrentSkill((SkillType)skillId))
        return false;

    uint32 skillValue = uint32(info.GetCurrentSkill((SkillType)skillId));
    if (reqSkillValue > skillValue)
        return false;

    const uint32 skillMax = uint32(info.GetSkillMax((SkillType)skillId));
    if (skillMax <= skillValue) //At cap: only keep targeting endgame nodes at 300/300.
    {
        if (skillValue < 300)
            return false;

        if (GetPurpose() == TravelDestinationPurpose::GatherFishing)
        {
            if (reqSkillValue < 200)
                return false;
        }
        else if (GetPurpose() == TravelDestinationPurpose::GatherSkinning)
        {
            if (reqSkillValue < 250)
                return false;
        }
        else
        {
            if (reqSkillValue < 230)
                return false;
        }

        return true;
    }

    if (GetPurpose() != TravelDestinationPurpose::GatherFishing && reqSkillValue + 100 < skillValue) //Gray level = no skillup
        return false;

    return true;
}

bool GatherTravelDestination::IsActive(Player* bot, const PlayerTravelInfo& info) const
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    if (!IsPossible(info))
        return false;   


    if (GetPurpose() != TravelDestinationPurpose::GatherFishing)
    {
        if (!IsOut(bot))
        {
            if (this->GetEntry() > 0)
            {
                std::list<ObjectGuid> targets = AI_VALUE(std::list<ObjectGuid>, "possible targets");

                for (auto& target : targets)
                    if (target.GetEntry() == GetEntry() && target.IsCreature() && ai->GetCreature(target) && ai->GetCreature(target)->IsAlive())
                        return true;
            }
            else if (this->GetEntry() < 0)
            {
                std::list<ObjectGuid> targets = AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");
                const uint32 goEntry = static_cast<uint32>(-GetEntry());

                for (auto& target : targets)
                    if (target.IsGameObject() && target.GetEntry() == goEntry)
                        return true;
            }

            return false;
        }
    }

    return true;
}

std::string GatherTravelDestination::GetTitle() const {
    std::ostringstream out;

    if (GetPurpose() == TravelDestinationPurpose::GatherFishing)
    {
        out << "fish";
    }
    else
    {   
        switch (GetPurpose())
        {
            case TravelDestinationPurpose::GatherSkinning:
                out << "skin ";
                break;
            case TravelDestinationPurpose::GatherMining:
                out << "mine ";
                break;
            case TravelDestinationPurpose::GatherHerbalism:
                out << "gather from ";
                break;
        }

        out << ChatHelper::formatWorldEntry(GetEntry());
    }

    return out.str();
}

TravelTarget::TravelTarget(PlayerbotAI* ai) : AiObject(ai)
{
    sTravelMgr.SetNullTravelTarget(this);
    SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
}

void TravelTarget::SetTarget(TravelDestination* tDestination1, WorldPosition* wPosition1) {
    //A temporary destination lives until the last target using it moves on: group members copy the pointer.
    std::shared_ptr<TemporaryTravelDestination> ownership;
    if (TemporaryTravelDestination* temporary = dynamic_cast<TemporaryTravelDestination*>(tDestination1))
        ownership = temporary->weak_from_this().lock();

    SetTargetOwned(tDestination1, wPosition1, std::move(ownership));
}

void TravelTarget::SetTarget(std::shared_ptr<TemporaryTravelDestination> temporary) {
    TemporaryTravelDestination* destination = temporary.get();
    WorldPosition* position = temporary ? temporary->GetPosition() : nullptr;

    SetTargetOwned(destination, position, std::move(temporary));
}

void TravelTarget::SetTargetOwned(TravelDestination* tDestination1, WorldPosition* wPosition1, std::shared_ptr<TemporaryTravelDestination> ownership) {
    std::shared_ptr<TemporaryTravelDestination> previous = std::move(ownedDestination);
    ownedDestination = std::move(ownership);

    wPosition = wPosition1;
    tDestination = tDestination1;

    SetStatus(TravelStatus::TRAVEL_STATUS_TRAVEL);
}

void TravelTarget::SetBossCooldown(int32 entry, uint32 durationSeconds)
{
    time_t const now = time(nullptr);
    for (auto it = bossCooldowns.begin(); it != bossCooldowns.end(); )
    {
        if (it->second <= now)
            it = bossCooldowns.erase(it);
        else
            ++it;
    }

    bossCooldowns[entry] = now + static_cast<time_t>(durationSeconds);
}

bool TravelTarget::IsBossOnCooldown(int32 entry) const
{
    auto const it = bossCooldowns.find(entry);
    return it != bossCooldowns.end() && it->second > time(nullptr);
}

void TravelTarget::RefreshDungeonProgressTimer()
{
    if (!bot || !bot->GetMap() || !bot->GetMap()->IsDungeon())
        return;

    if (!tDestination || !wPosition || wPosition->getMapId() != bot->GetMapId())
        return;

    if (!dynamic_cast<BossTravelDestination*>(tDestination))
        return;

    if (m_status == TravelStatus::TRAVEL_STATUS_TRAVEL)
    {
        constexpr uint32 kDungeonBossTravelRefreshMs = 20 * MINUTE * IN_MILLISECONDS;
        if (GetTimeLeft() < static_cast<int32>(kDungeonBossTravelRefreshMs))
            SetExpireIn(kDungeonBossTravelRefreshMs);
    }
    else if (m_status == TravelStatus::TRAVEL_STATUS_WORK)
    {
        constexpr uint32 kDungeonBossWorkRefreshMs = 10 * MINUTE * IN_MILLISECONDS;
        if (GetTimeLeft() < static_cast<int32>(kDungeonBossWorkRefreshMs))
            SetExpireIn(kDungeonBossWorkRefreshMs);
    }
}

void TravelTarget::CopyTarget(TravelTarget* const target) {
    SetTarget(target->tDestination, target->wPosition);
    groupMember = target->groupMember;
    forced = target->forced;
    relevance = target->relevance;
    extendRetryCount = target->extendRetryCount;
}

void TravelTarget::SetStatus(TravelStatus status) {
    m_status = status;
    startTime = WorldTimer::getMSTime();

    switch (m_status) {
    case TravelStatus::TRAVEL_STATUS_NONE:
    case TravelStatus::TRAVEL_STATUS_PREPARE:
    case TravelStatus::TRAVEL_STATUS_EXPIRED:
        statusTime = 1;
        break;
    case TravelStatus::TRAVEL_STATUS_READY:
        statusTime = HOUR *  1000;
        break;
    case TravelStatus::TRAVEL_STATUS_TRAVEL:
        statusTime = GetMaxTravelTime() * 2 + sPlayerbotAIConfig.maxWaitForMove;
        if (dynamic_cast<BossTravelDestination*>(tDestination) || (wPosition && !wPosition->isOverworld()))
        {
            uint32 const minBossTravelMs = (bot && bot->GetMap() && bot->GetMap()->IsDungeon() &&
                wPosition && wPosition->getMapId() == bot->GetMapId())
                ? (20 * MINUTE * IN_MILLISECONDS)
                : (10 * MINUTE * IN_MILLISECONDS);
            statusTime = std::max<uint32>(statusTime, minBossTravelMs);
        }
        break;
    case TravelStatus::TRAVEL_STATUS_WORK:
        statusTime = tDestination->GetExpireDelay();
        if (bot && bot->GetMap() && bot->GetMap()->IsDungeon() &&
            dynamic_cast<BossTravelDestination*>(tDestination) &&
            wPosition && wPosition->getMapId() == bot->GetMapId())
            statusTime = std::max<uint32>(statusTime, 10 * MINUTE * IN_MILLISECONDS);
        break;
    case TravelStatus::TRAVEL_STATUS_COOLDOWN:
        statusTime = tDestination->GetCooldownDelay();
    default: break;
    }

    if ((m_status == TravelStatus::TRAVEL_STATUS_NONE ||
         m_status == TravelStatus::TRAVEL_STATUS_EXPIRED ||
         m_status == TravelStatus::TRAVEL_STATUS_COOLDOWN) &&
        ai && !ai::IsInParallelBotSense())
    {
        GoalLease const& lease = ai->GetGoalLease();
        if (!lease.IsEmpty() && TravelMgr::IsTravelOwnedGoalKind(lease.kind))
        {
            if ((lease.kind != GoalKind::TownErrandPlan && lease.kind != GoalKind::UrgentRepair) ||
                !ai->GetTownErrandPlan().IsActive())
            {
                ai->ReleaseGoalLeaseByKind(lease.kind);
            }
        }
    }
}

bool TravelTarget::IsDestinationActive()
{
    Player* player = bot;
    if (groupMember)
    {
        Player* member = groupMember.GetPlayer();
        if (!ai->IsSafe(member)) //unknown
            return true;
        else
            player = member;
    }

    if (!player->GetPlayerbotAI()) //No ai so clear target.
        return false;

    if (!tDestination->HasActiveEventPoint())
        return false;

    return tDestination->IsActive(player, PlayerTravelInfo(player));
}

bool TravelTarget::IsConditionsActive(bool clear)
{
    Player* player = bot;
    if (groupMember)
    {
        Player* member = groupMember.GetPlayer();
        if (!ai->IsSafe(member)) //unknown
            return true;
        else
            player = member;
    }

    if (!player || !player->GetPlayerbotAI()) //No ai so clear target.
        return false;
        
    AiObjectContext* playerContext = player->GetPlayerbotAI()->GetAiObjectContext();

    if (!playerContext)
        return false;

    if (clear)
        for (auto& condition : travelConditions)
            playerContext->ClearValues(condition);

    for (auto& condition : travelConditions)
    {
        auto* value = playerContext->GetValue<bool>(condition);
        if (!value || !value->Get())
            return false;
    }

    return true;
}

void TravelTarget::CheckStatus()
{
    if (!IsActive())
        return;

    if (groupMember)
    {
        Player* member = groupMember.GetPlayer();
        if (!member || (ai->IsSafe(member) && member->GetGroup() != bot->GetGroup()))
        {
            ai->TellDebug(ai->GetMaster(), "Travel target expired because it was from a player that is no longer in the group.", "debug travel");
            SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
            return;
        }
    }

    if (!ai->HasStrategy("travel", BotState::BOT_STATE_NON_COMBAT) && !ai->HasStrategy("travel once", BotState::BOT_STATE_NON_COMBAT))
    {
        ai->TellDebug(ai->GetMaster(), "The target is clearing because it was a travel once destination.", "debug travel");
        sTravelMgr.SetNullTravelTarget(this);
        return;
    }

    if (statusTime != 0 && GetTimeLeft() <= 0 && !IsForced())
    {
        if (GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL &&
            dynamic_cast<BossTravelDestination*>(tDestination) &&
            bot->GetMap() && bot->GetMap()->IsDungeon())
        {
            ai->TellDebug(ai->GetMaster(), "Boss travel target timed out inside instance; cooling down for 10 minutes.", "debug travel");
            SetBossCooldown(tDestination->GetEntry(), 10 * MINUTE);
            SetStatus(TravelStatus::TRAVEL_STATUS_COOLDOWN);
            ai->GetAiObjectContext()->ClearValues("no active travel destinations");
            return;
        }

        ai->TellDebug(ai->GetMaster(), "Travel target expired because the status time was exceeded.", "debug travel");
        SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
        ai->GetAiObjectContext()->ClearValues("no active travel destinations");
        return;
    }

    if (GetStatus() != TravelStatus::TRAVEL_STATUS_COOLDOWN && (bot->GetGroup() || bot->InBattleGround()))
    {
        for (auto const& cond : travelConditions)
        {
            if (cond == "should travel named::pvp vendor")
            {
                SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                return;
            }
        }
    }

    if (GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL)
    {
        bool HasArrived = tDestination->IsIn(bot);

        if (HasArrived)
        {
            if (ai->HasStrategy("travel once", BotState::BOT_STATE_NON_COMBAT))
            {
                ai->TellDebug(ai->GetMaster(), "The target is clearing because it was a travel once destination.", "debug travel");
                ai->ChangeStrategy("nc -travel once", BotState::BOT_STATE_NON_COMBAT);
                sTravelMgr.SetNullTravelTarget(this);
                return;
            }

            ai->TellDebug(ai->GetMaster(), "The target is starting to work because the destination has been reached.", "debug travel");
            SetStatus(TravelStatus::TRAVEL_STATUS_WORK);
            return;
        }
        else
        {
            if (IsForced())
            {
                bool const needUrgentRepair =
                    ((sPlayerbotAIConfig.livingEconomyOverhaul && !AI_VALUE(bool, "can fight equal")) ||
                     AI_VALUE(uint8, "durability") <= 15) &&
                    AI_VALUE(bool, "can repair");
                for (auto const& cond : travelConditions)
                {
                    if (cond == "should travel named::pvp" || cond == "should travel named::pvp defense")
                    {
                        if (bot->GetGroup() || bot->InBattleGround() || needUrgentRepair)
                        {
                            forced = false;
                            SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                            if (cond == "should travel named::pvp defense" && !ai::IsInParallelBotSense() && ai->HasGoalLease(GoalKind::WorldPvpDefense))
                                ai->ReleaseAllGoalLeases(needUrgentRepair ? GoalKind::UrgentRepair : GoalKind::IdleWander);
                            return;
                        }
                    }
                    else if (cond == "should travel named::guild order" || cond == "should travel named::guild meeting")
                    {
                        if (needUrgentRepair && !ai->HasRealPlayerMaster())
                        {
                            forced = false;
                            SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                            return;
                        }
                    }
                    else if (cond == "should travel named::world event" || cond == "should travel named::duel gate" ||
                             cond == "should travel named::living crowd" || cond == "should travel named::dock crowd")
                    {
                        if (bot->GetGroup() || bot->InBattleGround() || ai->HasRealPlayerMaster() || needUrgentRepair || (statusTime != 0 && GetTimeLeft() <= 0))
                        {
                            forced = false;
                            SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                            if (!ai::IsInParallelBotSense())
                            {
                                GoalKind const dirKind = (cond == "should travel named::world event") ? GoalKind::WorldEvent
                                    : (cond == "should travel named::duel gate") ? GoalKind::DuelGate
                                    : GoalKind::AmbientCrowd;
                                if (ai->HasGoalLease(dirKind))
                                    ai->ReleaseAllGoalLeases(needUrgentRepair ? GoalKind::UrgentRepair : GoalKind::IdleWander);
                            }
                            return;
                        }
                    }
                    else if (cond == "should travel named::dungeon lfm")
                    {
                        bool const inDungeon = bot->GetMap() && bot->GetMap()->IsDungeon();
                        Group* group = bot->GetGroup();
                        bool const lostSquad = !group || !group->IsLeader(bot->GetObjectGuid()) ||
                            group->GetMembersCount() < 4 || bot->InBattleGround() ||
                            ai->HasRealPlayerMaster() ||
                            (sPlayerbotAIConfig.intentLeaseAndMacroRoute && !inDungeon && needUrgentRepair) ||
                            !sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot);
                        if (inDungeon || lostSquad)
                        {
                            forced = false;
                            SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                            ai->GetAiObjectContext()->ClearValues("no active travel destinations");
                            return;
                        }
                    }
                    else if (cond == "should travel named::raid lfm")
                    {
                        bool const inRaid = bot->GetMap() && bot->GetMap()->IsRaid();
                        Group* group = bot->GetGroup();
                        bool const lostSquad = !group || !group->IsLeader(bot->GetObjectGuid()) ||
                            !group->IsRaidGroup() || bot->InBattleGround() ||
                            ai->HasRealPlayerMaster() ||
                            (sPlayerbotAIConfig.intentLeaseAndMacroRoute && !inRaid && needUrgentRepair) ||
                            !sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot);
                        if (inRaid || lostSquad)
                        {
                            forced = false;
                            SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                            ai->GetAiObjectContext()->ClearValues("no active travel destinations");
                            return;
                        }
                    }
                }

                return; //While traveling do not go into cooldown
            }
        }
    }

    if (GetStatus() != TravelStatus::TRAVEL_STATUS_COOLDOWN)
    {
        if (GetStatus() == TravelStatus::TRAVEL_STATUS_WORK && ai->GetTownErrandPlan().IsActive())
        {
            if (ai->GetTownErrandPlan().mapId == bot->GetMapId())
                return;
            if (!ai::IsInParallelBotSense())
                ai->GetTownErrandPlan().Clear();
        }

        bool destinationInactive = !IsDestinationActive() && !IsForced();
        bool conditionsInactive = !destinationInactive && !IsConditionsActive(); // Only check conditions if destination is still active

        if (destinationInactive || conditionsInactive)
        {
            if (destinationInactive &&
                dynamic_cast<BossTravelDestination*>(tDestination) &&
                bot->GetMap() && bot->GetMap()->IsDungeon())
            {
                SetBossCooldown(tDestination->GetEntry(), 45 * MINUTE);
                ai->GetAiObjectContext()->ClearValues("no active travel destinations");
            }

            ai->TellDebug(ai->GetMaster(), "The target is cooling down because the destination was no longer active or the conditions are no longer true.", "debug travel");
            forced = false;
            SetStatus(TravelStatus::TRAVEL_STATUS_COOLDOWN);
            return;
        }
    }
}

bool TravelTarget::IsActive() {
    if (m_status == TravelStatus::TRAVEL_STATUS_NONE || m_status == TravelStatus::TRAVEL_STATUS_EXPIRED || m_status == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    return true;
};

TravelState TravelTarget::GetTravelState() {
    if (!tDestination || typeid(*tDestination) == typeid(NullTravelDestination))
        return TravelState::TRAVEL_STATE_IDLE;

    if (typeid(*tDestination) == typeid(QuestRelationTravelDestination))
    {
        if (((QuestRelationTravelDestination*)tDestination)->GetRelation() == 0)
        {
            if (GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL || GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
                return TravelState::TRAVEL_STATE_TRAVEL_PICK_UP_QUEST;
            if (GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
                return TravelState::TRAVEL_STATE_WORK_PICK_UP_QUEST;
        }
        else
        {
            if (GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL || GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
                return TravelState::TRAVEL_STATE_TRAVEL_HAND_IN_QUEST;
            if (GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
                return TravelState::TRAVEL_STATE_WORK_HAND_IN_QUEST;
        }
    }
    else if (typeid(*tDestination) == typeid(QuestObjectiveTravelDestination))
    {
        if (GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL || GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
            return TravelState::TRAVEL_STATE_TRAVEL_DO_QUEST;
        if (GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
            return TravelState::TRAVEL_STATE_WORK_DO_QUEST;
    }
    else if (typeid(*tDestination) == typeid(RpgTravelDestination))
    {
        return TravelState::TRAVEL_STATE_TRAVEL_RPG;
    }
    else if (typeid(*tDestination) == typeid(ExploreTravelDestination))
    {
        return TravelState::TRAVEL_STATE_TRAVEL_EXPLORE;
    }

    return TravelState::TRAVEL_STATE_IDLE;
}

void TravelMgr::Clear()
{
    HashMapHolder<Player>::ReadGuard g(HashMapHolder<Player>::GetLock());
    HashMapHolder<Player>::MapType& m = sObjectAccessor.GetPlayers();
    for (HashMapHolder<Player>::MapType::iterator itr = m.begin(); itr != m.end(); ++itr)
        TravelMgr::SetNullTravelTarget(itr->second);
    for (auto& [purpose, entries] : destinationMap)
        for (auto& [id, dests] : entries)
            for (auto& dest : dests)
                delete dest;
    destinationMap.clear();
    pointsMap.clear();
    fishPoints.clear();
}

int32 TravelMgr::GetAreaLevel(uint32 area_id)
{
    {
        std::shared_lock<std::shared_mutex> readLock(m_areaLevelsMutex);
        auto lev = areaLevels.find(area_id);
        if (lev != areaLevels.end())
            return lev->second;
    }

    std::unique_lock<std::shared_mutex> writeLock(m_areaLevelsMutex);
    return GetAreaLevelUnlocked(area_id);
}

int32 TravelMgr::GetMapLevel(uint32 mapId)
{
    {
        std::shared_lock<std::shared_mutex> readLock(m_areaLevelsMutex);
        auto it = mapLevels.find(mapId);
        if (it != mapLevels.end())
            return it->second;
    }

    std::unique_lock<std::shared_mutex> writeLock(m_areaLevelsMutex);
    return GetMapLevelUnlocked(mapId);
}

int32 TravelMgr::GetMapLevelUnlocked(uint32 mapId)
{
    auto it = mapLevels.find(mapId);
    if (it != mapLevels.end())
        return it->second;

    FactionTemplateEntry const* humanFaction = sFactionTemplateStore.LookupEntry(1);
    FactionTemplateEntry const* orcFaction = sFactionTemplateStore.LookupEntry(2);

    struct MapLevelAccumulator
    {
        uint32 targetMapId;
        FactionTemplateEntry const* humanFaction;
        FactionTemplateEntry const* orcFaction;
        int64 levelSum = 0;
        uint32 cnt = 0;

        bool operator()(CreatureDataPair const& dataPair)
        {
            if (dataPair.second.mapid != targetMapId)
                return false;

            CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(dataPair.second.id);
            if (!cInfo || cInfo->NpcFlags != 0 || cInfo->MaxLevel <= 1)
                return false;

            if (cInfo->CreatureType == CREATURE_TYPE_CRITTER || (cInfo->ExtraFlags & CREATURE_EXTRA_FLAG_INVISIBLE))
                return false;

            FactionTemplateEntry const* factionEntry = sFactionTemplateStore.LookupEntry(cInfo->Faction);
            ReputationRank reactionHum = PlayerbotAI::GetFactionReaction(humanFaction, factionEntry);
            ReputationRank reactionOrc = PlayerbotAI::GetFactionReaction(orcFaction, factionEntry);

            if (reactionHum > REP_NEUTRAL || reactionOrc > REP_NEUTRAL)
                return false;

            levelSum += cInfo->MaxLevel;
            ++cnt;
            return false;
        }
    };

    MapLevelAccumulator worker{ mapId, humanFaction, orcFaction };
    sObjectMgr.DoCreatureData(worker);

    int32 const avgLevel = worker.cnt ? static_cast<int32>(std::max<int64>(1, worker.levelSum / worker.cnt)) : 0;
    mapLevels[mapId] = avgLevel;
    return avgLevel;
}

int32 TravelMgr::GetAreaLevelUnlocked(uint32 area_id)
{
    auto lev = areaLevels.find(area_id);

    if (lev != areaLevels.end())
        return lev->second;

    AreaTableEntry const* area = GetAreaEntryByAreaID(area_id);

    if (!area)
    {
        areaLevels[area_id] = -2;
        return -2;
    }

    //Get exploration level
    if (area->area_level) 
    {
        areaLevels[area_id] = area->area_level;
        return area->area_level;
    }


    int32 level = 0;
    uint32 cnt = 0;

    //Get sub-area's
    for (uint32 i = 0; i <= sAreaStore.GetNumRows(); i++)
    {
        AreaTableEntry const* subArea = GetAreaEntryByAreaID(i);

        if (!subArea || subArea->zone != area->ID)
            continue;

        int32 subLevel = GetAreaLevelUnlocked(subArea->ID);

        if (subLevel <= 0)
            continue;

        level += subLevel;

        cnt++;
    }

    if (cnt)
    {
        areaLevels[area_id] = std::max<int32>(1, level / static_cast<int32>(cnt));
        return areaLevels[area_id];
    }

    //Get units avarage
    FactionTemplateEntry const* humanFaction = sFactionTemplateStore.LookupEntry(1);
    FactionTemplateEntry const* orcFaction = sFactionTemplateStore.LookupEntry(2);

    for (auto& creaturePair : WorldPosition().getCreaturesNear())
    {
        if (creaturePair->second.mapid != area->mapid)
            continue;

        if (WorldPosition(creaturePair).GetArea() != area)
            continue;

        CreatureData const cData = creaturePair->second;
        CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(cData.id);

        if (!cInfo)
            continue;

        FactionTemplateEntry const* factionEntry = sFactionTemplateStore.LookupEntry(cInfo->Faction);
        ReputationRank reactionHum = PlayerbotAI::GetFactionReaction(humanFaction, factionEntry);
        ReputationRank reactionOrc = PlayerbotAI::GetFactionReaction(orcFaction, factionEntry);

        if (reactionHum > REP_NEUTRAL || reactionOrc > REP_NEUTRAL)
            continue;

        level += cInfo->MaxLevel;
        cnt++;
    }

    if (cnt)
    {
        areaLevels[area_id] = std::max<int32>(1, level / static_cast<int32>(cnt));
        return areaLevels[area_id];
    }

    // For dungeon/raid areas with no WMO-matched spawns, fall back to the map's hostile spawn average.
    if (MapEntry const* mapEntry = sMapStore.LookupEntry(area->mapid))
    {
        if (mapEntry->IsDungeon() || mapEntry->IsRaid())
        {
            int32 const mapLevel = GetMapLevelUnlocked(area->mapid);
            if (mapLevel > 0)
            {
                areaLevels[area_id] = mapLevel;
                return mapLevel;
            }
        }
    }

    //Use parent zone value.
    if (area->zone)
    {
        areaLevels[area_id] = 0; //Set a temporary value so it wont be counted.
        level = GetAreaLevelUnlocked(area->zone);
        areaLevels[area_id] = level;        
        return areaLevels[area_id];
    }

    areaLevels[area_id] = -1;

    return areaLevels[area_id];
}

void TravelMgr::LoadAreaLevels()
{
    if (!areaLevels.empty())
        return;

    WorldDatabase.PExecute("CREATE TABLE IF NOT EXISTS `ai_playerbot_zone_level` (`id` bigint(20) NOT NULL ,`level` bigint(20) NOT NULL,PRIMARY KEY(`id`))");

    std::string query = "SELECT id, level FROM ai_playerbot_zone_level";

    {
        auto result = WorldDatabase.PQuery("%s", query.c_str());

        std::vector<uint32> loadedAreas;

        if (result)
        {
            BarGoLink bar(result->GetRowCount());            

            do
            {
                Field* fields = result->Fetch();
                bar.step();

                areaLevels[fields[0].GetUInt32()] = fields[1].GetInt32();

                loadedAreas.push_back(fields[0].GetUInt32());
            } while (result->NextRow());

            sLog.outString(">> Loaded " SIZEFMTD " area levels.", areaLevels.size());
        }

        // Self-heal stale <= 0 dungeon/raid rows before computing missing areas so parent/sub-area recursion never sees -1.
        std::vector<uint32> staleDungeonAreas;
        for (uint32 i = 0; i < sAreaStore.GetNumRows(); ++i)
        {
            AreaTableEntry const* area = sAreaStore.LookupEntry(i);
            if (!area)
                continue;

            MapEntry const* mapEntry = sMapStore.LookupEntry(area->mapid);
            if (!mapEntry || (!mapEntry->IsDungeon() && !mapEntry->IsRaid()))
                continue;

            auto it = areaLevels.find(area->ID);
            if (it != areaLevels.end() && it->second <= 0)
                staleDungeonAreas.push_back(area->ID);
        }

        for (uint32 staleId : staleDungeonAreas)
            areaLevels.erase(staleId);

        BarGoLink bar(sAreaStore.GetNumRows());
        uint32 repairedCount = 0;
        WorldDatabase.BeginTransaction();
        for (uint32 i = 0; i < sAreaStore.GetNumRows(); ++i)    // areaflag numbered from 0
        {
            bar.step();
            if (AreaTableEntry const* area = sAreaStore.LookupEntry(i))
            {
                if (std::find(loadedAreas.begin(), loadedAreas.end(), area->ID) == loadedAreas.end())
                {
                    int32 level = sTravelMgr.GetAreaLevel(area->ID);

                    WorldDatabase.PExecute("INSERT INTO `ai_playerbot_zone_level` (`id`, `level`) VALUES ('%d', '%d')", area->ID, level);
                }
            }
        }
        for (uint32 staleId : staleDungeonAreas)
        {
            int32 const level = sTravelMgr.GetAreaLevel(staleId);
            if (level > 0)
            {
                WorldDatabase.PExecute("REPLACE INTO `ai_playerbot_zone_level` (`id`, `level`) VALUES ('%u', '%d')", staleId, level);
                ++repairedCount;
            }
        }
        WorldDatabase.CommitTransaction();
        if (repairedCount > 0)
            sLog.outString(">> Repaired %u dungeon/raid area levels.", repairedCount);
        if(areaLevels.size() > loadedAreas.size())
            sLog.outString(">> Generated " SIZEFMTD " areas.", areaLevels.size()- loadedAreas.size());
    }
}

void TravelMgr::SetMobAvoidArea()
{
    sLog.outString("-Apply mob avoidance maps");

    std::vector<std::future<void>> calculations;

    BarGoLink bar(sMapStore.GetNumRows());

    for (uint32 i = 0; i < sMapStore.GetNumRows(); ++i)
    {
        if (!sMapStore.LookupEntry(i))
            continue;
        
        uint32 mapId = sMapStore.LookupEntry(i)->MapID;
        calculations.push_back(std::async([this, mapId] { SetMobAvoidAreaMap(mapId); }));
        bar.step();
    }

    BarGoLink bar2(calculations.size());
    for (uint32 i = 0; i < calculations.size(); i++)
    {
        calculations[i].wait();
        bar2.step();
    }

    sLog.outString(">> Modified navmap areas for %d maps.", sMapStore.GetNumRows());
}

void TravelMgr::SetMobAvoidAreaMap(uint32 mapId) 
{
    PathFinder path(mapId, 0);
    FactionTemplateEntry const* humanFaction = sFactionTemplateStore.LookupEntry(1);
    FactionTemplateEntry const* orcFaction = sFactionTemplateStore.LookupEntry(2);

    std::vector<CreatureDataPair const*> creatures = WorldPosition(mapId, 1,1).getCreaturesNear();

    for (auto& creaturePair : creatures)
    {
        CreatureData const cData = creaturePair->second;
        CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(cData.id);

        if (!cInfo)
            continue;

        WorldPosition point = WorldPosition(cData.mapid, cData.posX, cData.posY, cData.posZ, cData.orientation);

        if (cInfo->NpcFlags > 0)
            continue;

        FactionTemplateEntry const* factionEntry = sFactionTemplateStore.LookupEntry(cInfo->Faction);
        ReputationRank reactionHum = PlayerbotAI::GetFactionReaction(humanFaction, factionEntry);
        ReputationRank reactionOrc = PlayerbotAI::GetFactionReaction(orcFaction, factionEntry);

        if (reactionHum >= REP_NEUTRAL || reactionOrc >= REP_NEUTRAL)
            continue;

        if (!point.getTerrain())
            continue;

        if (!point.loadMapAndVMap(0))
            continue;

        path.setArea(point.getMapId(), point.getX(), point.getY(), point.getZ(), 12, 50.0f);
        path.setArea(point.getMapId(), point.getX(), point.getY(), point.getZ(), 13, 20.0f);
    }
}

void TravelMgr::LoadQuestTravelTable()
{
    if (!sTravelMgr.destinationMap.empty())
        return;

    // Clearing store (for reloading case)
    Clear();

    sLog.outString("Loading trainable spells.");
    GAI_VALUE(trainableSpellMap*, "trainable spell map");
    GAI_VALUE(std::vector<MountValue>, "full mount list");
    
    sLog.outString("Loading object locations.");

    EntryGuidps guidpMap = GAI_VALUE(EntryGuidps, "entry guidps");

    sLog.outString("Finding possible travel destinations.");

    EntryQuestRelationMap eMap = GAI_VALUE(EntryQuestRelationMap, "entry quest relation");

    sLog.outString("Creating travel destinations.");

    BarGoLink bar(eMap.size());

    for (auto& [entry, relation] : eMap)
    {


        bar.step();
        for (auto& [questId, flag] : relation)
        {
            if (guidpMap.find(entry) == guidpMap.end())
            {
                sLog.outDebug("Entry %d for quest %d has no valid location.", entry, questId);
                continue;
            }

            std::vector<QuestTravelDestination*> locs;

            for (uint32 purposeFlagNr = 0; purposeFlagNr < 6; purposeFlagNr++)
            {
                TravelDestinationPurpose purposeFlag = (TravelDestinationPurpose)(1 << purposeFlagNr);
                if (flag & (uint32)purposeFlag)
                {
                    QuestTravelDestination* loc = nullptr;

                    if (purposeFlag == TravelDestinationPurpose::QuestGiver || purposeFlag == TravelDestinationPurpose::QuestTaker)
                        loc = AddDestination<QuestRelationTravelDestination>(entry, purposeFlag, questId);
                    else
                        loc = AddDestination<QuestObjectiveTravelDestination>(entry, purposeFlag, questId);

                    locs.push_back(loc);
                }
            }

            if (!locs.empty())
            {
                for (auto& guidP : guidpMap.at(entry))
                {
                    pointsMap.insert(std::make_pair(guidP.GetRawValue(), guidP));

                    for (auto tLoc : locs)
                    {
                        tLoc->AddPoint(&pointsMap.at(guidP.GetRawValue()));
                        tLoc->RecordPointEvent(guidP.GetCachedGameEventId());
                    }
                }
            }
        }
    }       

    sLog.outString("Loading all travel locations.");

    for (auto& [entry, purpose] : GAI_VALUE(EntryTravelPurposeMap, "entry travel purpose"))
    {
        std::vector<TravelDestination*> dests;

        if (guidpMap.find(entry) == guidpMap.end())
            continue;

        static uint32 maxPurposeFlag = std::countr_zero((uint32)TravelDestinationPurpose::MaxFlag); 

        for (uint32 purposeFlagNr = 0; purposeFlagNr < maxPurposeFlag; purposeFlagNr++)
        {
            TravelDestinationPurpose purposeFlag = (TravelDestinationPurpose)(1 << purposeFlagNr);
            if (purpose & (uint32)purposeFlag)
            {
                switch (purposeFlag) {
                case TravelDestinationPurpose::GenericRpg:
                case TravelDestinationPurpose::Trainer:
                case TravelDestinationPurpose::Repair:
                case TravelDestinationPurpose::Vendor:
                case TravelDestinationPurpose::AH:
                case TravelDestinationPurpose::Mail:
                case TravelDestinationPurpose::Bank:
                    dests.push_back(AddDestination<RpgTravelDestination>(entry, purposeFlag));
                    break;
                case TravelDestinationPurpose::GatherSkinning:
                case TravelDestinationPurpose::GatherMining:
                case TravelDestinationPurpose::GatherHerbalism:
                    dests.push_back(AddDestination<GatherTravelDestination>(entry, purposeFlag));
                    break;
                case TravelDestinationPurpose::Grind:
                    dests.push_back(AddDestination<GrindTravelDestination>(entry, purposeFlag));
                    break;
                case TravelDestinationPurpose::Boss:
                    dests.push_back(AddDestination<BossTravelDestination>(entry, purposeFlag));
                    break;
                default:
                    break;
                };
            }
        }

        if (dests.empty())
            continue;

        for (auto& guidP : guidpMap.at(entry))
        {
            pointsMap.insert(std::make_pair(guidP.GetRawValue(), guidP));

            for (auto tLoc : dests)
            {
                tLoc->AddPoint(&pointsMap.at(guidP.GetRawValue()));
                tLoc->RecordPointEvent(guidP.GetCachedGameEventId());
            }
        }       
    }     

    sLog.outString("Loading Explore locations.");

    //Explore points
    for (auto& creatureDataPair : WorldPosition().getCreaturesNear())
    {
        ExploreTravelDestination* loc;

        AsyncGuidPosition point(creatureDataPair);

        if (!point.isValid())
            continue;

        AreaTableEntry const* area = point.GetArea();
       
        if (!area)
            continue;

        if (!area->exploreFlag)
            continue;

        point.FetchArea();

        pointsMap.insert_or_assign(point.GetRawValue(), point);

        loc = AddDestination<ExploreTravelDestination>(area->ID, TravelDestinationPurpose::Explore);
        loc->AddPoint(&pointsMap.at(point.GetRawValue()));
    }

    GetPopulatedGrids();

    //Analyse log files
    if (sPlayerbotAIConfig.hasLog("log_analysis.csv"))
    {
        sLog.outString("Running analysis.");
        LogAnalysis::RunAnalysis();
    }

    sLog.outString("Clearing log files.");

     //Clear these logs files
    sPlayerbotAIConfig.openLog("zones.csv", "w");
    sPlayerbotAIConfig.openLog("creatures.csv", "w");
    sPlayerbotAIConfig.openLog("gos.csv", "w");
    sPlayerbotAIConfig.openLog("map_offsets.csv", "w");
    sPlayerbotAIConfig.openLog("bot_movement.csv", "w");
    sPlayerbotAIConfig.openLog("bot_pathfinding.csv", "w");
    sPlayerbotAIConfig.openLog("pathfind_attempt.csv", "w");
    sPlayerbotAIConfig.openLog("pathfind_attempt_point.csv", "w");
    sPlayerbotAIConfig.openLog("pathfind_result.csv", "w");
    sPlayerbotAIConfig.openLog("load_map_grid.csv", "w");
    sPlayerbotAIConfig.openLog("strategy.csv", "w");

    sPlayerbotAIConfig.openLog("unload_grid.csv", "w");
    sPlayerbotAIConfig.openLog("unload_obj.csv", "w");
    sPlayerbotAIConfig.openBootLog("bot_events.csv");
    sPlayerbotAIConfig.openBootLog("bot_heartbeat.csv");
    sPlayerbotAIConfig.openBootLog("bot_reactions.csv");
    sPlayerbotAIConfig.openBootLog("travel_map.csv");
    sPlayerbotAIConfig.openBootLog("activity_pid.csv");
    sPlayerbotAIConfig.openBootLog("deaths.csv");
    sPlayerbotAIConfig.openBootLog("player_paths.csv");
    if (sPlayerbotAIConfig.logArchiveOnBoot)
        sPlayerbotAIConfig.openBootLog("bot_states.csv");
    sPlayerbotAIConfig.openBootLog("bot_positions.csv", "ts,epoch,guid,name,isBot,mapId,instanceId,x,y,z,guidLow,wmoRootId,wmoGroupId,o,zoneId,areaId,level,hpPct,powerPct,flags,leaderGuid,money");
    sPlayerbotAIConfig.openBootLog("bot_transport.csv", "ts,epoch,bot,guid,state,event,reason,mode,transportEntry,transportGuid,transportMapId,mapId,wx,wy,wz,lx,ly,lz,tx,ty,tz,tSpeed,tPathProgress,isPassenger,hasTransport,geomOnTrans,distToDock,distToExit");
    sPlayerbotAIConfig.openBootLog("bot_test_runs.csv", "ts,epoch,kind,guid,name,test,verdict,elapsedMs,mapId,instanceId,x,y,z,guidLow,msg,lastAction,travelTarget");
    sPlayerbotAIConfig.openLog("travel_destinations.csv", "w");
    sPlayerbotAIConfig.openLog("deadzone.csv", "w"); 
    std::string logsDir = sConfig.GetStringDefault("LogsDir");
    if (!logsDir.empty() && logsDir.back() != '/' && logsDir.back() != '\\')
        logsDir.append("/");
    time_t t = time(nullptr);
    tm* aTm = localtime(&t);
    char stamp[24];
    std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", aTm);
    std::rename((logsDir + "bot_test_results.log").c_str(),
                (logsDir + "bot_test_results_" + stamp + ".log").c_str());
    sPlayerbotAIConfig.openLog("bot_test_results.log", "w", true);
    

    if (sPlayerbotAIConfig.hasLog("activity_pid.csv"))
    {
        std::ostringstream out;
        out << "Timestamp,";

        out << "sWorld.GetCurrentDiff(),";
        out << "sWorld.GetAverageDiff(),";
        out << "sWorld.GetMaxDiff(),";
        out << "virtualMemUsedByMe" << ",";
        out << "activityPercentage,";
        out << "activityPercentageMod,";
        out << "activeBots,";
        out << "playerBots.size(),";
        out << "totalLevel,";
        out << "avarageLevel1-9,";
        out << "avarageLevel10-19,";
        out << "avarageLevel20-29,";
        out << "avarageLevel30-39,";
        out << "avarageLevel40-49,";
        out << "avarageLevel50-59,";
        out << "avarageLevel60,";

        out << "totalGold,";
        out << "avarageGold,";
        out << "totalavarageGearScore,";
        out << "avarageGearScore";

        sPlayerbotAIConfig.logRaw("activity_pid.csv", out.str());
    }

    sLog.outString("Loading travel nodes.");

    sTravelNodeMap.loadNodeStore();

    sTravelNodeMap.generateAll();

    sTravelNodeMap.printMap();
    sTravelNodeMap.printNodeStore();
    sTravelNodeMap.saveNodeStore();

    LoadFishLocations();

    if (sPlayerbotAIConfig.hasLog("map_offsets.csv"))
    {
        std::vector<uint32> mapIds;
        auto addMapId = [&mapIds](uint32 mapId)
        {
            for (uint32 seen : mapIds)
                if (seen == mapId)
                    return;
            mapIds.push_back(mapId);
        };

        addMapId(0);
        addMapId(1);
        addMapId(530);
        addMapId(571);

        for (auto& node : sTravelNodeMap.getNodes())
            if (!node->getPosition()->isOverworld())
                addMapId(node->getMapId());

        std::ostringstream out;
        out << "mapId,offsetX,offsetY\n";
        out << std::fixed << std::setprecision(4);
        for (uint32 mapId : mapIds)
        {
            WorldPosition offset = sTravelNodeMap.getMapOffset(mapId);
            out << mapId << "," << offset.getX() << "," << offset.getY() << "\n";
        }

        sPlayerbotAIConfig.logRaw("map_offsets.csv", out.str());
    }

    if (sPlayerbotAIConfig.hasLog("livemap_manifest.json"))
    {
        std::vector<uint32> mapIds = { 0, 1, 530, 571 };
        for (auto& node : sTravelNodeMap.getNodes())
            if (std::find(mapIds.begin(), mapIds.end(), node->getMapId()) == mapIds.end())
                mapIds.push_back(node->getMapId());

        time_t now = time(nullptr);
        tm localTm = *localtime(&now);
        tm utcTm = *gmtime(&now);
        utcTm.tm_isdst = localTm.tm_isdst;
        int32 utcOffsetMin = int32(difftime(mktime(&localTm), mktime(&utcTm)) / 60);

        std::string core = "vanilla";
#ifdef GenerateBotTests
        bool testBuild = true;
#else
        bool testBuild = false;
#endif

        std::ostringstream out;
        out << "{\n";
        out << "  \"contract\": 1,\n";
        out << "  \"core\": \"" << core << "\",\n";
        out << "  \"bootStamp\": \"" << sPlayerbotAIConfig.GetBootStamp() << "\",\n";
        out << "  \"bootEpoch\": " << now << ",\n";
        out << "  \"utcOffsetMin\": " << utcOffsetMin << ",\n";
        out << "  \"timestampsAreLocal\": true,\n";
        out << "  \"maxLevel\": " << sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL) << ",\n";
        out << "  \"testBuild\": " << (testBuild ? "true" : "false") << ",\n";
        out << "  \"logArchiveOnBoot\": " << (sPlayerbotAIConfig.logArchiveOnBoot ? "true" : "false") << ",\n";
        out << "  \"logArchiveKeepBoots\": " << sPlayerbotAIConfig.logArchiveKeepBoots << ",\n";
        out << "  \"liveMapSampleSec\": " << sPlayerbotAIConfig.liveMapSampleSec << ",\n";
        out << "  \"appendedLocationColumns\": [\"mapId\", \"instanceId\", \"x\", \"y\", \"z\", \"guidLow\"],\n";
        out << "  \"appendedLocationStreams\": {\"bot_events.csv\": 9, \"bot_states.csv\": 8, \"bot_heartbeat.csv\": 7},\n";
        out << "  \"heartbeatWmoColumns\": [\"wmoRootId\", \"wmoGroupId\"],\n";
        out << "  \"mapOffsets\": [";
        out << std::fixed << std::setprecision(4);
        for (size_t i = 0; i < mapIds.size(); ++i)
        {
            WorldPosition offset = sTravelNodeMap.getMapOffset(mapIds[i]);
            out << (i ? ", " : "") << "{\"mapId\": " << mapIds[i] << ", \"offX\": " << offset.getX() << ", \"offY\": " << offset.getY() << "}";
        }
        out << "],\n";
        out << "  \"allowedLogFiles\": [";
        bool first = true;
        for (auto& name : sPlayerbotAIConfig.allowedLogFiles)
        {
            out << (first ? "" : ", ") << "\"" << name << "\"";
            first = false;
        }
        out << "]\n}";

        sPlayerbotAIConfig.openBootLog("livemap_manifest.json");
        sPlayerbotAIConfig.logRaw("livemap_manifest.json", out.str());
    }

    //Creature/gos/zone export.
    if (sPlayerbotAIConfig.hasLog("creatures.csv"))
    {
        sLog.outString("Create creature overlay exports.");

        for (auto& creaturePair : WorldPosition().getCreaturesNear())
        {
            CreatureData const cData = creaturePair->second;
            CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(cData.id);

            if (!cInfo)
                continue;

            WorldPosition point = WorldPosition(cData.mapid, cData.posX, cData.posY, cData.posZ, cData.orientation);

            std::string name = cInfo->Name;
            name.erase(remove(name.begin(), name.end(), ','), name.end());
            name.erase(remove(name.begin(), name.end(), '\"'), name.end());

            std::ostringstream out;
            out << name << ",";
            point.printWKT(out);
            out << cInfo->MaxLevel << ",";
            out << cInfo->Rank << ",";
            out << cInfo->Faction << ",";
            out << cInfo->NpcFlags << ",";
            out << point.getAreaName() << ",";
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("creatures.csv", out.str());
        }
    }

    if (sPlayerbotAIConfig.hasLog("vmangoslines.csv"))
    {

        uint32 mapId = 0;
        std::vector<WorldPosition> pos;

            static float const topNorthSouthLimit[] = {
                2032.048340f, -6927.750000f,
                1634.863403f, -6157.505371f,
                1109.519775f, -5181.036133f,
                1315.204712f, -4096.020508f,
                1073.089233f, -3372.571533f,
                 825.833191f, -3125.778809f,
                 657.343994f, -2314.813232f,
                 424.736145f, -1888.283691f,
                 744.395813f, -1647.935425f,
                1424.160645f,  -654.948181f,
                1447.065308f,  -169.751358f,
                1208.715454f,   189.748703f,
                1596.240356f,   998.616699f,
                1577.923706f,  1293.419922f,
                1458.520264f,  1727.373291f,
                1591.916138f,  3728.139404f
            };

            pos.clear();

# define my_sizeof(type) ((char *)(&type+1)-(char*)(&type))

            int size = my_sizeof(topNorthSouthLimit) / my_sizeof(topNorthSouthLimit[0]);

            for (int32 i = 0; i < size-1; i=i+2)
            {
                if (topNorthSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, topNorthSouthLimit[i], topNorthSouthLimit[i + 1], 0));
            }

            std::ostringstream out;
            out << "topNorthSouthLimit" << ",";
            WorldPosition().printWKT(pos,out,1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const ironforgeAreaSouthLimit[] = {
                -7491.33f,  3093.74f,
                -7472.04f,  -391.88f,
                -6366.68f,  -730.10f,
                -6063.96f, -1411.76f,
                -6087.62f, -2190.21f,
                -6349.54f, -2533.66f,
                -6308.63f, -3049.32f,
                -6107.82f, -3345.30f,
                -6008.49f, -3590.52f,
                -5989.37f, -4312.29f,
                -5806.26f, -5864.11f
            };

            pos.clear();

            size = my_sizeof(ironforgeAreaSouthLimit) / my_sizeof(ironforgeAreaSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (ironforgeAreaSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, ironforgeAreaSouthLimit[i], ironforgeAreaSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();
            
            out << "ironforgeAreaSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const stormwindAreaNorthLimit[] = {
                 -8004.25f,  3714.11f,
                 -8075.00f, -179.00f,
                 -8638.00f, 169.00f,
                 -9044.00f, 35.00f,
                 -9068.00f, -125.00f,
                 -9094.00f, -147.00f,
                 -9206.00f, -290.00f,
                 -9097.00f, -510.00f,
                 -8739.00f, -501.00f,
                 -8725.50f, -1618.45f,
                 -9810.40f, -1698.41f,
                -10049.60f, -1740.40f,
                -10670.61f, -1692.51f,
                -10908.48f, -1563.87f,
                -13006.40f, -1622.80f,
                -12863.23f, -4798.42f
            };

            pos.clear();

            size = my_sizeof(stormwindAreaNorthLimit) / my_sizeof(stormwindAreaNorthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (stormwindAreaNorthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, stormwindAreaNorthLimit[i], stormwindAreaNorthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "stormwindAreaNorthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const stormwindAreaSouthLimit[] = {
                 -8725.337891f,  3535.624023f,
                 -9525.699219f,   910.132568f,
                 -9796.953125f,   839.069580f,
                 -9946.341797f,   743.102844f,
                -10287.361328f,   760.076477f,
                -10083.828125f,   380.389893f,
                -10148.072266f,    80.056450f,
                -10014.583984f,  -161.638519f,
                 -9978.146484f,  -361.638031f,
                 -9877.489258f,  -563.304871f,
                 -9980.967773f, -1128.510498f,
                 -9991.717773f, -1428.793213f,
                 -9887.579102f, -1618.514038f,
                -10169.600586f, -1801.582031f,
                 -9966.274414f, -2227.197754f,
                 -9861.309570f, -2989.841064f,
                 -9944.026367f, -3205.886963f,
                 -9610.209961f, -3648.369385f,
                 -7949.329590f, -4081.389404f,
                 -7910.859375f, -5855.578125f
            };

            pos.clear();

            size = my_sizeof(stormwindAreaSouthLimit) / my_sizeof(stormwindAreaSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (stormwindAreaSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, stormwindAreaSouthLimit[i], stormwindAreaSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "stormwindAreaSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());
            
            mapId = 1;

            static float const teldrassilSouthLimit[] = {
            7916.0f,   3475.0f,
            7916.0f,   1000.0f,
            8283.0f,   -501.0f,
            8804.0f,   -1098.0f
            };

            pos.clear();

            size = my_sizeof(teldrassilSouthLimit) / my_sizeof(teldrassilSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (teldrassilSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, teldrassilSouthLimit[i], teldrassilSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "teldrassilSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());
       
            static float const northMiddleLimit[] = {
                  -2280.00f,  4054.00f,
                  -2401.00f,  2365.00f,
                  -2432.00f,  1338.00f,
                  -2286.00f,   769.00f,
                  -2137.00f,   662.00f,
                  -2044.54f,   489.86f,
                  -1808.52f,   436.39f,
                  -1754.85f,   504.55f,
                  -1094.55f,   651.75f,
                   -747.46f,   647.73f,
                   -685.55f,   408.43f,
                   -311.38f,   114.43f,
                   -358.40f,  -587.42f,
                   -377.92f,  -748.70f,
                   -512.57f,  -919.49f,
                   -280.65f, -1008.87f,
                    -81.29f,  -930.89f,
                    284.31f, -1105.39f,
                    568.86f,  -892.28f,
                   1211.09f, -1135.55f,
                    879.60f, -2110.18f,
                    788.96f, -2276.02f,
                    899.68f, -2625.56f,
                   1281.54f, -2689.42f,
                   1521.82f, -3047.85f,
                   1424.22f, -3365.69f,
                   1694.11f, -3615.20f,
                   2373.78f, -4019.96f,
                   2388.13f, -5124.35f,
                   2193.79f, -5484.38f,
                   1703.57f, -5510.53f,
                   1497.59f, -6376.56f,
                   1368.00f, -8530.00f
            };

            pos.clear();

            size = my_sizeof(northMiddleLimit) / my_sizeof(northMiddleLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (northMiddleLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, northMiddleLimit[i], northMiddleLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "northMiddleLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const durotarSouthLimit[] = {
                    2755.00f, -3766.00f,
                    2225.00f, -3596.00f,
                    1762.00f, -3746.00f,
                    1564.00f, -3943.00f,
                    1184.00f, -3915.00f,
                     737.00f, -3782.00f,
                     -75.00f, -3742.00f,
                    -263.00f, -3836.00f,
                    -173.00f, -4064.00f,
                     -81.00f, -4091.00f,
                     -49.00f, -4089.00f,
                     -16.00f, -4187.00f,
                      -5.00f, -4192.00f,
                     -14.00f, -4551.00f,
                    -397.00f, -4601.00f,
                    -522.00f, -4583.00f,
                    -668.00f, -4539.00f,
                    -790.00f, -4502.00f,
                   -1176.00f, -4213.00f,
                   -1387.00f, -4674.00f,
                   -2243.00f, -6046.00f
            };

            pos.clear();

            size = my_sizeof(durotarSouthLimit) / my_sizeof(durotarSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (durotarSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, durotarSouthLimit[i], durotarSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "durotarSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const valleyoftrialsSouthLimit[] = {
                    -324.00f, -3869.00f,
                    -774.00f, -3992.00f,
                    -965.00f, -4290.00f,
                    -932.00f, -4349.00f,
                    -828.00f, -4414.00f,
                    -661.00f, -4541.00f,
                    -521.00f, -4582.00f
            };

            pos.clear();

            size = my_sizeof(valleyoftrialsSouthLimit) / my_sizeof(valleyoftrialsSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (valleyoftrialsSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, valleyoftrialsSouthLimit[i], valleyoftrialsSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "valleyoftrialsSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const middleToSouthLimit[] = {
                        -2402.01f,      4255.70f,
                    -2475.933105f,  3199.568359f, // Desolace
                    -2344.124023f,  1756.164307f,
                    -2826.438965f,   403.824738f, // Mulgore
                    -3472.819580f,   182.522476f, // Feralas
                    -4365.006836f, -1602.575439f, // the Barrens
                    -4515.219727f, -1681.356079f,
                    -4543.093750f, -1882.869385f, // Thousand Needles
                        -4824.16f,     -2310.11f,
                    -5102.913574f, -2647.062744f,
                    -5248.286621f, -3034.536377f,
                    -5246.920898f, -3339.139893f,
                    -5459.449707f, -4920.155273f, // Tanaris
                        -5437.00f,     -5863.00f
            };

            pos.clear();

            size = my_sizeof(middleToSouthLimit) / my_sizeof(middleToSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (middleToSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, middleToSouthLimit[i], middleToSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "middleToSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const orgrimmarSouthLimit[] = {
                    2132.5076f, -3912.2478f,
                    1944.4298f, -3855.2583f,
                    1735.6906f, -3834.2417f,
                    1654.3671f, -3380.9902f,
                    1593.9861f, -3975.5413f,
                    1439.2548f, -4249.6923f,
                    1436.3106f, -4007.8950f,
                    1393.3199f, -4196.0625f,
                    1445.2428f, -4373.9052f,
                    1407.2349f, -4429.4145f,
                    1464.7142f, -4545.2875f,
                    1584.1331f, -4596.8764f,
                    1716.8065f, -4601.1323f,
                    1875.8312f, -4788.7187f,
                    1979.7647f, -4883.4585f,
                    2219.1562f, -4854.3330f
            };

            pos.clear();

            size = my_sizeof(orgrimmarSouthLimit) / my_sizeof(orgrimmarSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (orgrimmarSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, orgrimmarSouthLimit[i], orgrimmarSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "orgrimmarSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const feralasThousandNeedlesSouthLimit[] = {
                    -6495.4995f, -4711.981f,
                    -6674.9995f, -4515.0019f,
                    -6769.5717f, -4122.4272f,
                    -6838.2651f, -3874.2792f,
                    -6851.1314f, -3659.1179f,
                    -6624.6845f, -3063.3843f,
                    -6416.9067f, -2570.1301f,
                    -5959.8466f, -2287.2634f,
                    -5947.9135f, -1866.5028f,
                    -5947.9135f,  -820.4881f,
                    -5876.7114f,    -3.5138f,
                    -5876.7114f,   917.6407f,
                    -6099.3603f,  1153.2884f,
                    -6021.8989f,  1638.1809f,
                    -6091.6176f,  2335.8892f,
                    -6744.9946f,  2393.4855f,
                    -6973.8608f,  3077.0281f,
                    -7068.7241f,  4376.2304f,
                    -7142.1211f,  4808.4331f
            };


            pos.clear();

            size = my_sizeof(feralasThousandNeedlesSouthLimit) / my_sizeof(feralasThousandNeedlesSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (feralasThousandNeedlesSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, feralasThousandNeedlesSouthLimit[i], feralasThousandNeedlesSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "feralasThousandNeedlesSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            mapId = 530;

            static float const ShattrathAreaSouthLimit[] = {
            -2493.8823f,  5761.6894f,
            -2593.7438f,  4768.7978f,
            -1831.5280f,  3383.5705f
            };

            pos.clear();

            size = my_sizeof(ShattrathAreaSouthLimit) / my_sizeof(ShattrathAreaSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (ShattrathAreaSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, ShattrathAreaSouthLimit[i], ShattrathAreaSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "ShattrathAreaSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const HellfireZangarSouthLimit[] = {

            -531.47265f,  8697.5830f,
            -514.56945f,  7291.2763f,
            -404.92804f,  6976.7958f,
            -593.56475f,  6646.0634f,
            -856.75695f,  6318.5507f,
            -1166.2729f,  5799.7817f,
            -1007.9321f,  4761.1352f,
            -1831.5280f,  3383.5705f,
            -2135.1586f,  2335.4426f,
            -2179.3974f,  896.0285f,
            };

            pos.clear();

            size = my_sizeof(HellfireZangarSouthLimit) / my_sizeof(HellfireZangarSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (HellfireZangarSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, HellfireZangarSouthLimit[i], HellfireZangarSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "HellfireZangarSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());

            static float const BladeEdgeNetherSouthLimit[] = {
            2074.6831f,  8216.6113f,
            1248.3884f,  7472.7592f,
            1118.4877f,  6972.6821f,
            1212.2004f,  6106.2861f,
            1175.4729f,  5633.375f,
            1543.8314f,  3961.8886f,
            };

            pos.clear();

            size = my_sizeof(BladeEdgeNetherSouthLimit) / my_sizeof(BladeEdgeNetherSouthLimit[0]);

            for (int32 i = 0; i < size - 1; i = i + 2)
            {
                if (BladeEdgeNetherSouthLimit[i] == 0)
                    break;
                pos.push_back(WorldPosition(mapId, BladeEdgeNetherSouthLimit[i], BladeEdgeNetherSouthLimit[i + 1], 0));
            }

            out.str("");
            out.clear();

            out << "BladeEdgeNetherSouthLimit" << ",";
            WorldPosition().printWKT(pos, out, 1);
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("vmangoslines.csv", out.str());
    }

    if (sPlayerbotAIConfig.hasLog("gos.csv"))
    {
        sLog.outString("Create go overlay exports.");
        for (auto& gameObjectPair : WorldPosition().getGameObjectsNear())
        {
            GameObjectData const gData = gameObjectPair->second;
            auto data = sGOStorage.LookupEntry<GameObjectInfo>(gData.id);

            if (!data)
                continue;

            WorldPosition point = WorldPosition(gData.mapid, gData.posX, gData.posY, gData.posZ, gData.orientation);

            std::string name = data->name;
            name.erase(remove(name.begin(), name.end(), ','), name.end());
            name.erase(remove(name.begin(), name.end(), '\"'), name.end());

            std::ostringstream out;
            out << name << ",";
            point.printWKT(out);
            out << data->type << ",";
            out << point.getAreaName() << ",";
            out << std::fixed;

            sPlayerbotAIConfig.logRaw("gos.csv", out.str());
        }
    }

    if (sPlayerbotAIConfig.hasLog("zones.csv"))
    {
        sLog.outString("Create zone overlay exports.");

        std::unordered_map<std::string, std::vector<WorldPosition>> zoneLocs;

        std::vector<WorldPosition> Locs = {};
        
        for (auto& cdp : WorldPosition().getCreaturesNear())
        {
            WorldPosition point(cdp);
            std::string name = std::to_string(point.getMapId()) + point.getAreaName();

            if (zoneLocs.find(name) == zoneLocs.end())
                zoneLocs.insert_or_assign(name, Locs);

            zoneLocs.at(name).push_back(point);            
        }        

        for (auto& loc : zoneLocs)
        {
            if (loc.second.empty())
                continue;

            if (!sTravelNodeMap.getMapOffset(loc.second.front().getMapId()) && loc.second.front().getMapId() != 0)
                continue;

            std::vector<WorldPosition> points = loc.second;;
           
            std::ostringstream out; 

            WorldPosition pos = WorldPosition(points, WP_MEAN_CENTROID);

            out << "\"center\"" << ",";
            out << points.begin()->getMapId() << ",";
            out << points.begin()->getAreaName() << ",";
            out << points.begin()->getAreaName(true, true) << ",";

            pos.printWKT(out);

            if(points.begin()->GetArea())
                out << std::to_string(points.begin()->getAreaLevel());
            else
                out << std::to_string(-1);

            out << "\n";
            
            out << "\"area\"" << ",";
            out << points.begin()->getMapId() << ",";
            out << points.begin()->getAreaName() << ",";
            out << points.begin()->getAreaName(true, true) << ",";

            WorldPosition().printWKT(points, out, 0);

            if (points.begin()->GetArea())
                out << std::to_string(points.begin()->getAreaLevel());
            else
                out << std::to_string(-1);

            sPlayerbotAIConfig.logRaw("zones.csv", out.str());
        }
    }    

    if (sPlayerbotAIConfig.hasLog("telecache.csv"))
    {
        sLog.outString("Create telecache overlay exports.");

        sRandomPlayerbotMgr.PrintTeleportCache();
    }

    if (sPlayerbotAIConfig.hasLog("travel_destinations.csv"))
    {
        sLog.outString("Create travel destinations export.");

        for (auto& [purpose, entryDestinations] : destinationMap)
        {
            for (auto& [entry, destinations] : entryDestinations)
            {
                for (auto& destination : destinations)
                {
                    std::ostringstream out;

                    out << TravelDestinationPurposeName.at(purpose) << ",";
                    out << entry << ",";
                    out << destination->GetShortName() << ",";
                    out << "\"" << destination->GetTitle() << "\",";
                    out << destination->GetSize() << ",";
                    out << "\"MultiPoint(";
                    destination->printWKT(out, false);
                    out.seekp(-1, out.cur);
                    out << ")\"";
                    sPlayerbotAIConfig.logRaw("travel_destinations.csv", out.str());
                }
            }
        }
    }

    sTerrainMgr.Update(60 * 60 * 24);
}

void TravelMgr::GetPopulatedGrids()
{
    sLog.outString("Finding populated grids.");

    BarGoLink bar(sMapStore.GetNumRows());      

    for (uint32 i = 0; i < sMapStore.GetNumRows(); ++i)
    {
        bar.step();

        if (!sMapStore.LookupEntry(i))
            continue;

        uint32 mapId = sMapStore.LookupEntry(i)->MapID;

        GetPopulatedGrids(mapId);
    }
}

void TravelMgr::GetPopulatedGrids(uint32 mapId)
{
    EntryGuidps guidpMap = GAI_VALUE(EntryGuidps, "entry guidps");

    for (auto& [entry, guidPs] : guidpMap)
    {
        for (auto& guidP : guidPs)
        {
            if (guidP.getMapId() == mapId)
            {
                populatedGrids[guidP.getMapId()][guidP.getGridPair().x_coord][guidP.getGridPair().y_coord] = true;
            }
        }
    }
}

uint32 TravelMgr::GetFishZone(const AsyncGuidPosition& pos) const
{
    uint32 zone, subzone;
    int32 areaFlag = pos.getAreaFlag();

    TerrainManager::GetZoneAndAreaIdByAreaFlag(zone, subzone, areaFlag, pos.getMapId());

    if (sObjectMgr.GetFishingBaseSkillLevel(subzone))
        return subzone;

    if (sObjectMgr.GetFishingBaseSkillLevel(zone))
        return zone;

    return 0;
}

void TravelMgr::LoadFishLocations()
{
    sLog.outString("Loading Fish locations.");

    fishPoints.clear();
    fishMap.clear();
    destinationMap[TravelDestinationPurpose::GatherFishing].clear();

    auto result = WorldDatabase.Query("SELECT `name`, `map_id`, `position_x`, `position_y`, `position_z`, `orientation`, `description` FROM `ai_playerbot_named_location` WHERE `name` LIKE 'FISH_LOCATION%'");

    if (!result)
    {
        sTravelNodeMap.setHasToGen();
        GetFishLocations();
        sTravelNodeMap.setHasToGen(false);
        SaveFishLocations();
        return;
    }

    uint32 count = 0;
    do
    {
        ++count;

        Field* fields = result->Fetch();

        std::string name = fields[0].GetCppString();
        uint32 mapId = fields[1].GetUInt32();
        float positionX = fields[2].GetFloat();
        float positionY = fields[3].GetFloat();
        float positionZ = fields[4].GetFloat();
        float orientation = fields[5].GetFloat();
        std::string description = fields[6].GetCppString();

        AsyncGuidPosition* point = &fishPoints.emplace_back(GuidPosition(0, WorldPosition(mapId, positionX, positionY, positionZ, orientation)));

        int32 areaFlag = stoi(description);
        point->setAreaFlag(areaFlag);
        uint32 zone = GetFishZone(*point);

        if (!zone)
            continue;

        TravelDestination* dest = AddDestination<GatherTravelDestination>(zone, TravelDestinationPurpose::GatherFishing);                

        dest->AddPoint(point);
        fishMap.AddPoint(point);

    } while (result->NextRow());

    sLog.outString(">> Loaded %u fish locations", count);
    sLog.outString();
}

void TravelMgr::GetFishLocations()
{
    sLog.outString("Generating Fish locations.");

    BarGoLink bar(1000);

    std::vector<std::future<void>> calculations;

    for (int32 mapId = 1000; mapId >= 0; mapId--)
    {       
        bool hashFishing = false;
        for (uint32 i = 0; i < sAreaStore.GetNumRows(); ++i)    // areaflag numbered from 0
        {
            AreaTableEntry const* area = sAreaStore.LookupEntry(i);

            if (!area)
                continue;

            if (area->mapid != mapId)
                continue;

            if (!sObjectMgr.GetFishingBaseSkillLevel(area->ID))
                continue;

            hashFishing = true;
            break;
        }

        if (!hashFishing)
            continue;

        calculations.push_back(std::async([this, mapId] { GetFishLocations(mapId); }));

        bar.step();
    }

    BarGoLink bar1(calculations.size());   

    for (uint32 i = 0; i < calculations.size(); i++)
    {
        calculations[i].wait();
        bar1.step();
    }
}

void TravelMgr::GetFishLocations(uint32 mapId)
{
    WorldPosition ironForge(0, -4832.27, -1069.64, 502.268);
    TravelNode* ironForgeNode = sTravelNodeMap.getNode(ironForge);
    WorldPosition orgrimmar(1, 1845.49, -4395.95, 5.19264);

    PathFinder path(mapId,0);

    const int8 subCellPerGrid = 64;
    const float sizeOfSubCell = SIZE_OF_GRIDS / subCellPerGrid;

    std::unordered_map<uint32, std::vector<AsyncGuidPosition>> fishSpots;

    for (uint8 gridx = 0; gridx < 64; ++gridx)
    {
        for (uint8 gridy = 0; gridy < 64; ++gridy)
        {
            if (!populatedGrids[mapId][gridx][gridy])
                continue;

            GridPair grid(gridx, gridy);

            WorldPosition gridPos(mapId, grid);

            for (uint8 cellx = 0; cellx < subCellPerGrid; cellx++)
            {
                for (uint8 celly = 0; celly < subCellPerGrid; celly++)
                {
                    //Get spot in water.
                    WorldPosition waterSpot = gridPos + WorldPosition(mapId, sizeOfSubCell * cellx, sizeOfSubCell * celly);

                    waterSpot.setZ(waterSpot.getHeight(true));

                    if (!waterSpot.isInWater())
                        continue;

                    //Get nearby location on ground.
                    WorldPosition fishSpot;
                    float botAngle = urand(0, 360);
                    bool inWater = true;
                    for (float angle = 0.0f; angle < 360.0f; angle += 45.0f)
                    {
                        fishSpot = waterSpot + WorldPosition(mapId, cos((angle + botAngle) / 180.0f * M_PI_F) * 10, sin((angle + botAngle) / 180.0f * M_PI_F) * 10);

                        fishSpot.setZ(fishSpot.getHeight(false));

                        if (!fishSpot.getTerrain())
                            continue;

                        if (fabs(fishSpot.getZ() - waterSpot.getZ()) > 10.0f)
                            continue;

                        uint32 area = path.getArea(mapId, fishSpot.getX(), fishSpot.getY(), fishSpot.getZ());

                        if (!area || area == NAV_AREA_GROUND_STEEP)
                        {
                        //    sLog.outError("no area %d %f %f %f", mapId, fishSpot.getX(), fishSpot.getY(), fishSpot.getZ());
                            continue;
                        }
                   
                        inWater = fishSpot.isInWater();

                        if (!inWater)
                            break;
                    }

                    if (inWater)
                        continue;

                    AsyncGuidPosition fishPos(GuidPosition(0, fishSpot));
                    fishPos.setO(fishPos.getAngleTo(waterSpot));

                    fishPos.FetchArea();
                    uint32 zone = GetFishZone(fishPos);

                    if (!zone)
                        continue;

                    std::vector<WorldPosition> startPath;
                    std::vector<WorldPosition> endPath;

                    if (fishPos.getMapId() == 0 && sTravelNodeMap.getRoute(ironForge, fishPos, startPath, endPath, nullptr).isEmpty())
                        continue;

                    if (fishPos.getMapId() == 1 && sTravelNodeMap.getRoute(orgrimmar, fishPos, startPath, endPath, nullptr).isEmpty())
                        continue;

                    if (fishPos.getMapId() > 1)
                    {
                        bool noPath = true;
                        for (auto& node : sTravelNodeMap.getNodes(fishPos))
                        {
                            if (!node->hasRouteTo(ironForgeNode))
                                continue;

                            if (!sTravelNodeMap.getFullPath(*node->getPosition(), fishPos).empty())
                            {
                                noPath = false;
                                break;
                            }
                        }

                        if (noPath)
                            continue;
                    }

                    fishSpots[zone].push_back(fishPos);                    
                }
            }
        }
    }

    getDestinationMutex.lock();
    for (auto& [zone, spots] : fishSpots)
    {
        TravelDestination* dest = AddDestination<GatherTravelDestination>(zone, TravelDestinationPurpose::GatherFishing);

        for (auto& spot : spots)
        {
            WorldPosition* point = &fishPoints.emplace_back(spot);
            dest->AddPoint(point);
            fishMap.AddPoint(point);
        }
    }
    getDestinationMutex.unlock();
}

void TravelMgr::SaveFishLocations()
{
    sLog.outString("Saving Fish locations.");

    //Save fishpoints sorted by mapId, areaFlag, X, Y.
    fishPoints.sort([](AsyncGuidPosition i, AsyncGuidPosition j) {
        if (i.getMapId() != j.getMapId()) return i.getMapId() > j.getMapId();
        if (i.getAreaFlag() != j.getAreaFlag()) return i.getAreaFlag() > j.getAreaFlag();
        if (i.getX() != j.getX()) return i.getX() > j.getX();
        return i.getY() > j.getY(); });

    WorldDatabase.BeginTransaction();

    BarGoLink bar(fishPoints.size());

    uint32 count = 0;    

    for (auto& fishPoint : fishPoints)
    {
        std::string name = "FISH_LOCATION_" + std::to_string(fishPoint.getMapId()) + "_" + std::to_string(fishPoint.getAreaFlag()) + "_" + std::to_string(count);
        std::string description = std::to_string(fishPoint.getAreaFlag());
        name.erase(remove(name.begin(), name.end(), '\''), name.end());

        WorldDatabase.PExecute("INSERT INTO `ai_playerbot_named_location` (`name`, `map_id`, `position_x`, `position_y`, `position_z`, `orientation`, `description`) VALUES ('%s', '%d', '%f', '%f', '%f', '%f', '%s')"
            , name.c_str(), fishPoint.getMapId(), fishPoint.getX(), fishPoint.getY(), fishPoint.getZ(), fishPoint.getO(), description.c_str());

        bar.step();
        count++;
    }

    WorldDatabase.CommitTransaction();
}

WorldPosition* TravelMgr::GetFishSpot(WorldPosition start, bool onlyNearestGrid)
{
    //0% Different map, 25% different grid, 25% different cell, 100% different point (inside cell)
    std::list<uint8> chances = { 0, 25, 25, 100 };

    if (onlyNearestGrid)
        chances = { 0, 0, 0, 100 };

    return fishMap.GetNextPoint(start, chances);
}

DestinationList TravelMgr::GetDestinations(const PlayerTravelInfo& info, uint32 purposeFlag, const std::vector<int32>& entries, bool onlyPossible, float maxDistance) const
{
    const WorldPosition& center = info.GetPosition();
    DestinationList retDests;

    auto appendDestinations = [&](const DestinationList& destinations)
    {
        for (TravelDestination* dest : destinations)
        {
            if (!dest->HasActiveEventPoint())
                continue;

            if (onlyPossible && !dest->IsPossible(info))
                continue;

            if (!World::IsMapUnlockedByContentPhase(dest->ClosestMapId(center)))
                continue;

            float distance = dest->DistanceTo(center);
            if (distance == FLT_MAX || (maxDistance > 0 && distance > maxDistance))
                continue;

            retDests.push_back(dest);
        }
    };

    std::vector<int32> uniqueEntries;
    if (entries.size() > 1)
    {
        uniqueEntries = entries;
        std::sort(uniqueEntries.begin(), uniqueEntries.end());
        uniqueEntries.erase(std::unique(uniqueEntries.begin(), uniqueEntries.end()), uniqueEntries.end());
    }

    const auto& requestedEntries = entries.size() > 1 ? uniqueEntries : entries;
    for (const auto& [purpose, entryDests] : destinationMap)
    {
        if (purposeFlag != (uint32)TravelDestinationPurpose::None && !((uint32)purpose & (uint32)purposeFlag))
            continue;

        if (requestedEntries.empty())
        {
            for (const auto& entry : entryDests)
                appendDestinations(entry.second);
        }
        else
        {
            for (int32 entry : requestedEntries)
            {
                auto destinations = entryDests.find(entry);
                if (destinations != entryDests.end())
                    appendDestinations(destinations->second);
            }
        }
    }

    return retDests;
}

void TravelMgr::GetPartitionsLock(bool getLock)
{
    std::unique_lock<std::mutex> lock(sTravelMgr.getDestinationMutex);
    if (getLock)
    {
        sTravelMgr.getDestinationVar.wait(lock, [&] { return sTravelMgr.availableDestinationWorkers; });
        sTravelMgr.availableDestinationWorkers--;

        return;
    }
    
    sTravelMgr.availableDestinationWorkers++;
    sTravelMgr.getDestinationVar.notify_one();
}

bool TravelMgr::IsOppositeFactionHomeZone(uint32 areaOrZoneId, Team team)
{
    if (!areaOrZoneId)
        return false;

    AreaTableEntry const* area = GetAreaEntryByAreaID(areaOrZoneId);
    if (!area)
        return false;

    // Only filter overworld continents (dungeons like SM/SFK/WC/RFK/RFD/DM also carry faction flags in AreaTable.dbc).
    if (area->mapid != 0 && area->mapid != 1)
        return false;

    if (area->team == AREATEAM_NONE && area->zone)
    {
        if (AreaTableEntry const* zoneArea = GetAreaEntryByAreaID(area->zone))
            area = zoneArea;
    }

    if (team == ALLIANCE && area->team == AREATEAM_HORDE)
        return true;

    if (team == HORDE && area->team == AREATEAM_ALLY)
        return true;

    return false;
}

bool TravelMgr::IsOppositeFactionHomeZone(const WorldPosition& position, Team team)
{
    if (!position.isOverworld())
        return false;

    AreaTableEntry const* area = position.GetArea();
    if (!area)
        return false;

    return IsOppositeFactionHomeZone(area->ID, team);
}

bool TravelMgr::IsOwnFactionHomeZone(uint32 areaOrZoneId, Team team)
{
    if (!areaOrZoneId)
        return false;

    AreaTableEntry const* area = GetAreaEntryByAreaID(areaOrZoneId);
    if (!area)
        return false;

    // Only consider overworld continents (Eastern Kingdoms = 0, Kalimdor = 1).
    if (area->mapid != 0 && area->mapid != 1)
        return false;

    if (area->team == AREATEAM_NONE && area->zone)
    {
        if (AreaTableEntry const* zoneArea = GetAreaEntryByAreaID(area->zone))
            area = zoneArea;
    }

    if (team == ALLIANCE && area->team == AREATEAM_ALLY)
        return true;

    if (team == HORDE && area->team == AREATEAM_HORDE)
        return true;

    return false;
}

bool TravelMgr::IsOwnFactionHomeZone(const WorldPosition& position, Team team)
{
    if (!position.isOverworld())
        return false;

    AreaTableEntry const* area = position.GetArea();
    if (!area)
        return false;

    return IsOwnFactionHomeZone(area->ID, team);
}

bool TravelMgr::IsStarterNurseryLocation(const WorldPosition& position)
{
    if (!position.isOverworld())
        return false;

    uint32 const mapId = position.getMapId();
    if (mapId != 0 && mapId != 1)
        return false;

    float const x = position.getX();
    float const y = position.getY();

    // Fast coordinate bounding boxes matching BotHealth starter-spawn stranding monitors:
    if (mapId == 0)
    {
        if ((x >= -9050.0f && x <= -8800.0f && y >= -250.0f && y <= -50.0f) ||   // Northshire
            (x >= -6350.0f && x <= -6050.0f && y >= 250.0f  && y <= 550.0f) ||   // Coldridge
            (x >= 1600.0f  && x <= 1950.0f  && y >= 1550.0f && y <= 1800.0f))    // Deathknell
            return true;
    }
    else
    {
        if ((x >= 10200.0f && x <= 10500.0f && y >= 700.0f   && y <= 950.0f)   || // Shadowglen
            (x >= -700.0f  && x <= -450.0f  && y >= -4400.0f && y <= -4100.0f) || // Valley of Trials
            (x >= -3050.0f && x <= -2800.0f && y >= -350.0f  && y <= -150.0f))    // Camp Narache / Red Cloud Mesa
            return true;
    }

    if (AreaTableEntry const* area = position.GetArea())
    {
        switch (area->ID)
        {
            // Human: Northshire Valley, River, Abbey, Echo Ridge Mine, Vineyards
            case 9: case 23: case 24: case 34: case 59:
            // Dwarf/Gnome: Anvilmar, Coldridge Valley, Coldridge Pass
            case 77: case 132: case 800:
            // Undead: Deathknell, Night Web's Hollow, Shadow Grave
            case 154: case 155: case 2117:
            // Night Elf: Shadowglen, Aldrassil, Shadowthread Cave
            case 188: case 256: case 257:
            // Tauren: Red Cloud Mesa, Camp Narache, Brambleblade Ravine
            case 220: case 221: case 358:
            // Orc/Troll: Valley of Trials, The Den, Burning Blade Coven
            case 363: case 364: case 365:
                return true;
            default:
                break;
        }
    }

    return false;
}

bool TravelMgr::IsLocationLevelValid(const WorldPosition& position, const PlayerTravelInfo& info)
{
    bool canFightElite = info.GetBoolValue("can fight elite");
    int32 botLevel = static_cast<int32>(info.GetLevel());

    if (position.getMapId() == 530 && info.GetLevel() < 58) //Outland
        return false;

    if (position.getMapId() == 571 && info.GetLevel() < 68) //Northrend
        return false;

    // Champions' Hall (449) and Hall of Legends (450) are safe capital PvP barracks whose AreaTable entries
    // have no mob-derived area level (-1 / 0); rank and faction access are gated separately.
    if (position.getMapId() == 449 || position.getMapId() == 450)
        return true;

    if (position.isOverworld() || info.HasRealPlayer())
    {
        if (info.GetBoolValue("can fight boss"))
            botLevel += 5;
        else if (canFightElite)
            botLevel += 2;
        else if (!info.GetBoolValue("can fight equal"))
        {
            botLevel -= static_cast<int32>(2 + std::min<uint32>(info.GetUint32Value("death count"), 10u));
        }

        if (botLevel < 6)
            botLevel = 6;
    }

    int32 areaLevel = position.getAreaLevel();
    MapEntry const* posMapEntry = position.getMapEntry();
    if (posMapEntry && posMapEntry->IsRaid())
    {
        // Onyxia's Lair (zone 2159) has AreaLevel = -1; Molten Core (zone 2717) has AreaLevel = 61.
        if (areaLevel <= 0 || areaLevel > DEFAULT_MAX_LEVEL)
            areaLevel = DEFAULT_MAX_LEVEL;
    }

    if (areaLevel <= 0)
        return false;

    // Scarlet Monastery (189) shares one AreaTable zone (796, level 35) across 4 wings starting at lvl 30 (SM GY/Lib);
    // per-boss MaxLevel deltas in BossTravelDestination::IsPossible still gate higher wings (Armory/Cathedral).
    if (position.getMapId() == 189 && areaLevel > 30)
        areaLevel = 30;

    // Stranglethorn Vale (zone 33) averages Lvl 40-47 Southern Cape mobs into parent area_level = 39,
    // blocking Lvl 30-35 EK graduation into Northern STV (Rebel Camp, Kurzen's, Nesingwary's, Lake Nazferiti).
    // Split parent/high-stamped STV points by Eastern Kingdoms North-South X-coordinate while preserving
    // explicit lower sub-area levels (e.g. Rebel Camp = 30, Nesingwary's = 31).
    if (sPlayerbotAIConfig.safeTravelAndGraduation && position.getMapId() == 0 && areaLevel >= 38)
    {
        if (AreaTableEntry const* area = position.GetArea())
        {
            if (area->ID == 33 || area->zone == 33)
            {
                float const x = position.getX();
                if (x >= -12300.0f)
                    areaLevel = std::min(areaLevel, 30);
                else if (x >= -12800.0f)
                    areaLevel = std::min(areaLevel, 34);
            }
        }
    }

    if (!position.isOverworld() && !info.HasRealPlayer())
    {
        bool const alreadyInThisInstance = (info.GetPosition().getMapId() == position.getMapId());

        if (posMapEntry && posMapEntry->IsRaid())
        {
            if (!info.IsInRaid())
                return false;
            if (!alreadyInThisInstance && !info.HasDungeonRoles(false) &&
                info.GetActiveRaidOrderMapId() != position.getMapId())
                return false;
            return static_cast<int32>(info.GetLevel()) >= areaLevel;
        }

        // Autonomous bot-only dungeon travel requires a balanced 4-5 man squad (Tank + Healer;
        // leveling dungeons < 50 allow Warrior / Bear Druid / RF Paladin flex-tanks)
        // and tight level appropriateness (no +5 boss-slack letting underleveled/tankless parties flood dungeons).
        if (!alreadyInThisInstance)
        {
            bool const allowFlexTank = (areaLevel < 50);
            if (info.GetGroupSize() < 4 || !info.HasDungeonRoles(allowFlexTank))
                return false;
        }
        else if (info.GetGroupSize() < 4)
        {
            return false;
        }

        int32 const orderGrace = (info.GetActiveDungeonOrderMapId() == position.getMapId())
            ? static_cast<int32>(sPlayerbotAIConfig.capitalDungeonLfmPreformedLevelGrace)
            : 0;
        int32 const eliteSlack = 0;
        int32 dungeonBotLevel = static_cast<int32>(info.GetLevel()) + (canFightElite ? eliteSlack : 0) + orderGrace;
        if (!canFightElite)
            areaLevel += 10;

        if (dungeonBotLevel < areaLevel)
            return false;

        return true;
    }

    if (sPlayerbotAIConfig.safeTravelAndGraduation &&
        position.isOverworld() &&
        areaLevel <= 18 &&
        info.GetLevel() >= 10 &&
        info.GetBoolValue("can fight equal") &&
        IsOwnFactionHomeZone(position, info.GetTeam()))
    {
        botLevel += 4;
    }

    if (!position.isOverworld() && !canFightElite)
        areaLevel += 10;

    if (static_cast<int32>(botLevel) < areaLevel) //Skip points that are in a area that is too high level.
        return false;

    return true;
}

namespace
{
    struct ScopedPartitionsLock
    {
        ScopedPartitionsLock() { sTravelMgr.GetPartitionsLock(true); }
        ~ScopedPartitionsLock() { sTravelMgr.GetPartitionsLock(false); }
        ScopedPartitionsLock(const ScopedPartitionsLock&) = delete;
        ScopedPartitionsLock& operator=(const ScopedPartitionsLock&) = delete;
    };
}

bool TravelMgr::IsLordKazzakAlive()
{
    return s_kazzakAlive.load(std::memory_order_relaxed);
}

bool TravelMgr::IsWithinLordKazzakAvoidance(const WorldPosition& pos)
{
    if (pos.getMapId() != 0)
        return false;

    float const dx = pos.getX() - KAZZAK_POS_X;
    float const dy = pos.getY() - KAZZAK_POS_Y;
    return (dx * dx + dy * dy) <= KAZZAK_AVOID_RADIUS_SQ;
}

void TravelMgr::UpdateLordKazzakAliveState()
{
    Map* map0 = sMapMgr.FindMap(0);
    if (!map0)
        return;

    if (Creature* kazzak = map0->GetCreature(ObjectGuid(HIGHGUID_UNIT, KAZZAK_ENTRY, KAZZAK_DB_GUID)))
    {
        s_kazzakAlive.store(kazzak->IsAlive(), std::memory_order_relaxed);
        return;
    }

    MapPersistentState* pState = map0->GetPersistentState();
    s_kazzakAlive.store(!pState || pState->GetCreatureRespawnTime(KAZZAK_DB_GUID) <= time(nullptr), std::memory_order_relaxed);
}

PartitionedTravelList TravelMgr::GetPartitions(const WorldPosition& center, const std::vector<uint32>& distancePartitions, const PlayerTravelInfo& info, uint32 purposeFlag, const std::vector<int32>& entries, bool onlyPossible, float maxDistance) const
{
    ScopedPartitionsLock partitionsGuard;

    PartitionedTravelList pointMap;
    DestinationList destinations = GetDestinations(info, purposeFlag, entries, onlyPossible, maxDistance);



    unsigned seed = std::chrono::system_clock::now().time_since_epoch().count();
    std::shuffle(destinations.begin(), destinations.end(), std::default_random_engine(seed));

    constexpr uint32 kRoutineHomeZoneFilteredPurposes =
        static_cast<uint32>(TravelDestinationPurpose::Grind) |
        static_cast<uint32>(TravelDestinationPurpose::Explore) |
        static_cast<uint32>(TravelDestinationPurpose::GenericRpg) |
        static_cast<uint32>(TravelDestinationPurpose::GatherSkinning) |
        static_cast<uint32>(TravelDestinationPurpose::GatherHerbalism) |
        static_cast<uint32>(TravelDestinationPurpose::GatherMining) |
        static_cast<uint32>(TravelDestinationPurpose::GatherFishing);

    constexpr uint32 kKazzakAvoidedPurposes =
        kRoutineHomeZoneFilteredPurposes |
        static_cast<uint32>(TravelDestinationPurpose::QuestAllObjective) |
        static_cast<uint32>(TravelDestinationPurpose::QuestGiver) |
        static_cast<uint32>(TravelDestinationPurpose::QuestTaker) |
        static_cast<uint32>(TravelDestinationPurpose::Boss);

    constexpr uint32 kSub40QuestHomeZoneFilteredPurposes =
        static_cast<uint32>(TravelDestinationPurpose::QuestGiver) |
        static_cast<uint32>(TravelDestinationPurpose::QuestAllObjective);

    const bool filterOppositeHomeZones = sPlayerbotAIConfig.avoidOppositeFactionHomeZones && entries.empty();
    const bool filterSub40OppositeHomeQuests = sPlayerbotAIConfig.avoidOppositeFactionHomeZones &&
        !info.HasRealPlayer() &&
        info.GetLevel() < 40;
    const bool filterKazzakAvoidance = !info.IsInRaid() && !info.HasRealPlayer() && IsLordKazzakAlive();
    const bool filterStarterNurseries = sPlayerbotAIConfig.safeTravelAndGraduation &&
        info.GetLevel() >= 10 &&
        !info.HasRealPlayer() &&
        purposeFlag != static_cast<uint32>(TravelDestinationPurpose::QuestTaker);

    for (auto& dest : destinations)
    {
        uint32 const destPurposeMask = static_cast<uint32>(dest->GetPurpose());
        const bool skipOppositeHomeZone =
            (filterOppositeHomeZones && ((destPurposeMask & kRoutineHomeZoneFilteredPurposes) != 0)) ||
            (filterSub40OppositeHomeQuests && ((destPurposeMask & kSub40QuestHomeZoneFilteredPurposes) != 0));
        const bool skipKazzakZone = filterKazzakAvoidance &&
            ((destPurposeMask & kKazzakAvoidedPurposes) != 0);

        bool bypassAreaLevelForBookVendor = false;
        bool bypassAreaLevelForArtisanTrainer = false;
        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            purposeFlag == static_cast<uint32>(TravelDestinationPurpose::Vendor) &&
            !entries.empty())
        {
            // Classic Expert secondary skill book vendors (Booty Bay area_level=42, Shadowprey, Astranaar,
            // Brackenwall, Stromgarde) are already safely level-gated in GetNeededSecondarySkillBooks.
            switch (dest->GetEntry())
            {
                case 2626:  // Old Man Heming (Expert Fishing, Booty Bay)
                case 12033: // Wulan (Expert Cooking, Shadowprey Village)
                case 3955:  // Shandrina (Expert Cooking, Ashenvale)
                case 13476: // Balai Lok'Wein (Expert First Aid, Brackenwall Village)
                case 2805:  // Deneb Walker (Expert First Aid, Stromgarde Keep)
                    bypassAreaLevelForBookVendor = true;
                    break;
                default:
                    break;
            }
        }
        else if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            purposeFlag == static_cast<uint32>(TravelDestinationPurpose::Trainer) &&
            !entries.empty() &&
            info.GetLevel() >= 35)
        {
            // Classic overworld Artisan primary profession trainers (reqlevel 35) sit in lvl 38-45 towns
            // (Booty Bay, Gadgetzan, Feathermoon, Camp Mojache, Aerie Peak, Stonard, Theramore).
            switch (dest->GetEntry())
            {
                case 2836:  // Brikk Keencraft (Artisan BS, Booty Bay)
                case 8736:  // Buzzek Bracketswing (Artisan Eng, Gadgetzan)
                case 1386:  // Rogvar (Artisan Alch, Stonard)
                case 7948:  // Kylanna Windwhisper (Artisan Alch, Feathermoon)
                case 11097: // Drakk Stonehand (Artisan LW, Aerie Peak)
                case 7870:  // Caryssia Moonhunter (Artisan LW, Feathermoon)
                case 11098: // Hahrana Ironhide (Artisan LW, Camp Mojache)
                case 11052: // Timothy Worthington (Artisan Tailor, Theramore)
                case 2399:  // Daryl Stack (Artisan Tailor, Tarren Mill)
                    bypassAreaLevelForArtisanTrainer = true;
                    break;
                // Specialization trainers (lvl 40+)
                case 7866:  // Peter Galen (Dragonscale LW, Azshara)
                case 7867:  // Thorkaf Dragoneye (Dragonscale LW, Badlands)
                case 7868:  // Sarah Tanner (Elemental LW, Searing Gorge)
                case 7869:  // Brumn Winterhoof (Elemental LW, Arathi)
                case 7871:  // Se'Jib (Tribal LW, STV)
                case 7406:  // Oglethorpe Obnoticus (Gnomish Eng, Booty Bay)
                case 8126:  // Nixx Sprocketspring (Goblin Eng, Gadgetzan)
                case 8738:  // Vazario Linkgrease (Goblin Eng, Ratchet)
                    if (info.GetLevel() >= 40)
                        bypassAreaLevelForArtisanTrainer = true;
                    break;
                default:
                    break;
            }
        }

        std::pair<uint32, std::vector<WorldPosition*>> pointRange = dest->GetClosestPartition(center, distancePartitions);

        if (!pointRange.first)
            continue;

        auto& points = pointRange.second;
        MANGOS_ASSERT(!points.empty());
        std::shuffle(points.begin(), points.end(), std::default_random_engine(seed));

        for (auto it = points.rbegin(); it != points.rend(); ++it)
        {
            WorldPosition* position = *it;
            if (dest->HasEventGatedPoints())
            {
                if (AsyncGuidPosition const* asyncPos = dynamic_cast<AsyncGuidPosition const*>(position))
                    if (asyncPos->IsCachedEventUnspawned())
                        continue;
            }
            if (!World::IsMapUnlockedByContentPhase(position->getMapId()))
                continue;

            if (skipOppositeHomeZone && IsOppositeFactionHomeZone(*position, info.GetTeam()))
                continue;

            if (skipKazzakZone && IsWithinLordKazzakAvoidance(*position))
                continue;

            if (filterStarterNurseries && IsStarterNurseryLocation(*position))
                continue;

            constexpr uint32 kRepairVendorPurposes =
                static_cast<uint32>(TravelDestinationPurpose::Repair) |
                static_cast<uint32>(TravelDestinationPurpose::Vendor);
            constexpr uint32 kTownServicePurposes =
                kRepairVendorPurposes |
                static_cast<uint32>(TravelDestinationPurpose::AH) |
                static_cast<uint32>(TravelDestinationPurpose::Mail) |
                static_cast<uint32>(TravelDestinationPurpose::Bank);
            int32 const serviceLevelSlack = ((purposeFlag & kRepairVendorPurposes) != 0) ? 5 : 2;
            bool const bypassAreaLevelForServiceErrand =
                ((purposeFlag & kTownServicePurposes) != 0) &&
                position->isOverworld() &&
                (position->HasAreaFlag(AREA_FLAG_CAPITAL) ||
                 (position->getAreaLevel() > 0 && position->getAreaLevel() <= static_cast<int32>(info.GetLevel()) + serviceLevelSlack));

            if (!bypassAreaLevelForBookVendor && !bypassAreaLevelForArtisanTrainer && !bypassAreaLevelForServiceErrand && !IsLocationLevelValid(*position, info))
                continue;

            float distance = position->distance(center);
            if (distance > maxDistance)
                continue;

            if (distance > 0.0f)
                pointMap[pointRange.first].emplace_back(dest, position, distance);
            break;
        }
    }

    return pointMap;
}

void TravelMgr::ShuffleTravelPoints(std::vector<TravelPoint>&points)
{
    unsigned seed = std::chrono::system_clock::now().time_since_epoch().count();
    std::shuffle(points.begin(), points.end(), std::default_random_engine(seed));
    /*
    std::vector<uint32> weights;
    std::transform(points.begin(), points.end(), std::back_inserter(weights), [](TravelPoint point) { return 200000 / (1 + std::get<2>(point)); });

    //If any weight is 0 add 1 to all weights.
    for (auto& w : weights)
    {
        if (w > 0)
            continue;

        std::for_each(weights.begin(), weights.end(), [](uint32& d) { d += 1; });
        break;
    }

    std::mt19937 gen(time(0));

    WeightedShuffle(points.begin(), points.end(), weights.begin(), weights.end(), gen);
    */
}

void TravelMgr::SetNullTravelTarget(TravelTarget* target) const
{
    if (target)
    {
        target->SetTarget(nullTravelDestination, nullWorldPosition);
        target->SetStatus(TravelStatus::TRAVEL_STATUS_NONE);
    }
}

void TravelMgr::SetNullTravelTarget(Player* player) const
{
    if (!player)
        return;

    if (!player->GetPlayerbotAI())
        return;

    TravelTarget* target = player->GetPlayerbotAI()->GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();

    SetNullTravelTarget(target);
}

bool TravelMgr::IsTravelOwnedGoalKind(GoalKind kind)
{
    switch (kind)
    {
        case GoalKind::IdleWander:
        case GoalKind::QuestOrGather:
        case GoalKind::Grind:
        case GoalKind::WorldPvpRaid:
        case GoalKind::TownErrandPlan:
        case GoalKind::SkillBookOrMount:
        case GoalKind::GuildOrderOrMeeting:
        case GoalKind::UrgentRepair:
            return true;
        default:
            return false;
    }
}

bool TravelMgr::IsUrgentRepairNeeded(PlayerbotAI* ai)
{
    if (!ai)
        return false;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld())
        return false;

    MapEntry const* mapEntry = sMapStore.LookupEntry(bot->GetMapId());
    if (mapEntry && mapEntry->IsDungeon())
        return false;

    static constexpr uint8 kWeaponSlots[] = { EQUIPMENT_SLOT_MAINHAND, EQUIPMENT_SLOT_OFFHAND, EQUIPMENT_SLOT_RANGED };
    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        for (uint8 slot : kWeaponSlots)
        {
            Item const* wItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!wItem)
                continue;
            ItemPrototype const* proto = wItem->GetProto();
            if (!proto || proto->Class != ITEM_CLASS_WEAPON)
                continue;
            uint32 const maxDur = wItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (maxDur > 0 && wItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0)
                return true;
        }
    }

    uint32 totalMaxDur = 0;
    uint32 totalCurDur = 0;
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
    {
        Item const* eqItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!eqItem)
            continue;
        uint32 const maxDur = eqItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (!maxDur)
            continue;
        totalMaxDur += maxDur;
        totalCurDur += eqItem->GetUInt32Value(ITEM_FIELD_DURABILITY);
    }

    return totalMaxDur > 0 && (totalCurDur * 100u / totalMaxDur) <= 15u;
}

void TravelMgr::ClassifyTravelConditionGoal(std::string const& cond, GoalKind& outKind, GoalTier& outTier)
{
    outKind = GoalKind::None;
    outTier = GoalTier::IdleOrWander;

    if (cond == "should travel named::dungeon lfm")
    {
        outKind = GoalKind::DungeonLfm;
        outTier = GoalTier::DungeonOrRaid;
    }
    else if (cond == "should travel named::raid lfm")
    {
        outKind = GoalKind::RaidLfm;
        outTier = GoalTier::DungeonOrRaid;
    }
    else if (cond == "should travel named::pvp defense")
    {
        outKind = GoalKind::WorldPvpDefense;
        outTier = GoalTier::PvpDefenseOrGuild;
    }
    else if (cond == "should travel named::guild meeting" || cond == "should travel named::guild order")
    {
        outKind = GoalKind::GuildOrderOrMeeting;
        outTier = GoalTier::PvpDefenseOrGuild;
    }
    else if (cond == "should travel named::reagent vendor" ||
             cond == "should travel named::skill book vendor" ||
             cond == "should travel named::mount" ||
             cond == "should travel named::trainer mount")
    {
        outKind = GoalKind::SkillBookOrMount;
        outTier = GoalTier::SkillBookOrMount;
    }
    else if (cond == "should travel named::trainer class" ||
             cond == "should travel named::trainer trade" ||
             cond == "should travel named::trainer pet" ||
             cond == "should travel named::craft station" ||
             cond == "should travel named::bg mark turnin" ||
             cond == "should travel named::pvp vendor" ||
             cond == "should travel named::tabard" ||
             cond == "should travel named::petition")
    {
        outKind = GoalKind::TownErrandPlan;
        outTier = GoalTier::TownErrand;
    }
    else if (cond == "should travel named::world event")
    {
        outKind = GoalKind::WorldEvent;
        outTier = GoalTier::WorldEventOrPvp;
    }
    else if (cond == "should travel named::pvp")
    {
        outKind = GoalKind::WorldPvpRaid;
        outTier = GoalTier::WorldEventOrPvp;
    }
    else if (cond == "should travel named::living crowd" || cond == "should travel named::dock crowd")
    {
        outKind = GoalKind::AmbientCrowd;
        outTier = GoalTier::AmbientCrowdOrDuel;
    }
    else if (cond == "should travel named::duel gate")
    {
        outKind = GoalKind::DuelGate;
        outTier = GoalTier::AmbientCrowdOrDuel;
    }
    else if (cond == "should travel named::city")
    {
        outKind = GoalKind::IdleWander;
        outTier = GoalTier::IdleOrWander;
    }
}

void TravelMgr::ClassifyTravelTargetGoal(PlayerbotAI* ai, TravelTarget const* target, GoalKind& outKind, GoalTier& outTier)
{
    outKind = GoalKind::IdleWander;
    outTier = GoalTier::IdleOrWander;

    if (!target)
        return;

    GoalKind bestCondKind = GoalKind::None;
    GoalTier bestCondTier = GoalTier::IdleOrWander;
    for (std::string const& cond : target->GetConditions())
    {
        GoalKind k = GoalKind::None;
        GoalTier t = GoalTier::IdleOrWander;
        ClassifyTravelConditionGoal(cond, k, t);
        if (k != GoalKind::None && (bestCondKind == GoalKind::None || t > bestCondTier))
        {
            bestCondKind = k;
            bestCondTier = t;
        }
    }

    if (bestCondKind != GoalKind::None)
    {
        outKind = bestCondKind;
        outTier = bestCondTier;
        return;
    }

    TravelDestination* dest = target->GetDestination();
    if (!dest || typeid(*dest) == typeid(NullTravelDestination))
        return;

    switch (dest->GetPurpose())
    {
        case TravelDestinationPurpose::Repair:
            if (IsUrgentRepairNeeded(ai))
            {
                outKind = GoalKind::UrgentRepair;
                outTier = GoalTier::UrgentRepair;
            }
            else
            {
                outKind = GoalKind::TownErrandPlan;
                outTier = GoalTier::TownErrand;
            }
            return;
        case TravelDestinationPurpose::Vendor:
        case TravelDestinationPurpose::AH:
        case TravelDestinationPurpose::Mail:
        case TravelDestinationPurpose::Bank:
        case TravelDestinationPurpose::Trainer:
            outKind = GoalKind::TownErrandPlan;
            outTier = GoalTier::TownErrand;
            return;
        case TravelDestinationPurpose::Boss:
        {
            Player* bot = ai ? ai->GetBot() : nullptr;
            bool const inDungeon = bot && bot->IsInWorld() && bot->GetMap() && bot->GetMap()->IsDungeon();
            if (inDungeon || (ai && (ai->HasGoalLease(GoalKind::DungeonLfm) || ai->HasGoalLease(GoalKind::RaidLfm))))
            {
                outKind = (ai && ai->HasGoalLease(GoalKind::RaidLfm)) ? GoalKind::RaidLfm : GoalKind::DungeonLfm;
                outTier = GoalTier::DungeonOrRaid;
            }
            else
            {
                outKind = GoalKind::QuestOrGather;
                outTier = GoalTier::QuestAndGather;
            }
            return;
        }
        case TravelDestinationPurpose::QuestGiver:
        case TravelDestinationPurpose::QuestTaker:
        case TravelDestinationPurpose::QuestObjective1:
        case TravelDestinationPurpose::QuestObjective2:
        case TravelDestinationPurpose::QuestObjective3:
        case TravelDestinationPurpose::QuestObjective4:
        case TravelDestinationPurpose::GatherSkinning:
        case TravelDestinationPurpose::GatherMining:
        case TravelDestinationPurpose::GatherHerbalism:
        case TravelDestinationPurpose::GatherFishing:
            outKind = GoalKind::QuestOrGather;
            outTier = GoalTier::QuestAndGather;
            return;
        case TravelDestinationPurpose::Grind:
            outKind = GoalKind::Grind;
            outTier = GoalTier::QuestAndGather;
            return;
        default:
            outKind = GoalKind::IdleWander;
            outTier = GoalTier::IdleOrWander;
            return;
    }
}

void TravelMgr::ClassifyTravelRequestGoal(PlayerbotAI* ai, std::string const& actionName, std::string const& qualifier, GoalKind& outKind, GoalTier& outTier)
{
    outKind = GoalKind::IdleWander;
    outTier = GoalTier::IdleOrWander;

    if (actionName == "request quest travel target")
    {
        outKind = GoalKind::QuestOrGather;
        outTier = GoalTier::QuestAndGather;
        return;
    }

    if (actionName == "request named travel target")
    {
        ClassifyTravelConditionGoal("should travel named::" + qualifier, outKind, outTier);
        if (outKind == GoalKind::None)
        {
            outKind = GoalKind::IdleWander;
            outTier = GoalTier::IdleOrWander;
        }
        return;
    }

    if (actionName == "request travel target" && !qualifier.empty())
    {
        bool allDigits = true;
        for (char c : qualifier)
        {
            if (c < '0' || c > '9')
            {
                allDigits = false;
                break;
            }
        }
        if (!allDigits)
            return;

        TravelDestinationPurpose const purpose = static_cast<TravelDestinationPurpose>(std::stoul(qualifier));
        switch (purpose)
        {
            case TravelDestinationPurpose::Repair:
                if (IsUrgentRepairNeeded(ai))
                {
                    outKind = GoalKind::UrgentRepair;
                    outTier = GoalTier::UrgentRepair;
                }
                else
                {
                    outKind = GoalKind::TownErrandPlan;
                    outTier = GoalTier::TownErrand;
                }
                return;
            case TravelDestinationPurpose::Vendor:
            case TravelDestinationPurpose::AH:
            case TravelDestinationPurpose::Mail:
            case TravelDestinationPurpose::Bank:
            case TravelDestinationPurpose::Trainer:
                outKind = GoalKind::TownErrandPlan;
                outTier = GoalTier::TownErrand;
                return;
            case TravelDestinationPurpose::Boss:
            {
                Player* bot = ai ? ai->GetBot() : nullptr;
                bool const inDungeon = bot && bot->IsInWorld() && bot->GetMap() && bot->GetMap()->IsDungeon();
                if (inDungeon || (ai && (ai->HasGoalLease(GoalKind::DungeonLfm) || ai->HasGoalLease(GoalKind::RaidLfm))))
                {
                    outKind = (ai && ai->HasGoalLease(GoalKind::RaidLfm)) ? GoalKind::RaidLfm : GoalKind::DungeonLfm;
                    outTier = GoalTier::DungeonOrRaid;
                }
                else
                {
                    outKind = GoalKind::QuestOrGather;
                    outTier = GoalTier::QuestAndGather;
                }
                return;
            }
            case TravelDestinationPurpose::QuestGiver:
            case TravelDestinationPurpose::QuestTaker:
            case TravelDestinationPurpose::QuestObjective1:
            case TravelDestinationPurpose::QuestObjective2:
            case TravelDestinationPurpose::QuestObjective3:
            case TravelDestinationPurpose::QuestObjective4:
            case TravelDestinationPurpose::GatherSkinning:
            case TravelDestinationPurpose::GatherMining:
            case TravelDestinationPurpose::GatherHerbalism:
            case TravelDestinationPurpose::GatherFishing:
                outKind = GoalKind::QuestOrGather;
                outTier = GoalTier::QuestAndGather;
                return;
            case TravelDestinationPurpose::Grind:
                outKind = GoalKind::Grind;
                outTier = GoalTier::QuestAndGather;
                return;
            default:
                return;
        }
    }
}

BotIntentTier TravelMgr::GetActiveBotIntentTier(Player* bot)
{
    if (!bot || !bot->IsInWorld())
        return BotIntentTier::IDLE_OR_WANDER;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || ai->IsRealPlayer() || ai->HasRealPlayerMaster())
        return BotIntentTier::HUMAN_MASTER;

    if (Group* grp = bot->GetGroup())
    {
        if (Player* ldr = sObjectMgr.GetPlayer(grp->GetLeaderGuid()))
        {
            if (!ldr->GetPlayerbotAI() || ldr->GetPlayerbotAI()->IsRealPlayer())
                return BotIntentTier::HUMAN_MASTER;
        }
    }

    if (bot->InBattleGround())
        return BotIntentTier::BATTLEGROUND_ACTIVE;

    if (IsUrgentRepairNeeded(ai))
        return BotIntentTier::URGENT_BROKEN_WEAPON;

    // Fast O(1) lock-free GoalLease check (Stage A SenseThreads-safe; eliminates PREPARE fallthrough).
    GoalTier const leaseTier = ai->GetActiveGoalTier();
    if (leaseTier != GoalTier::IdleOrWander)
    {
        switch (leaseTier)
        {
            case GoalTier::HumanMaster:       return BotIntentTier::HUMAN_MASTER;
            case GoalTier::UrgentRepair:      return BotIntentTier::URGENT_BROKEN_WEAPON;
            case GoalTier::DungeonOrRaid:     return BotIntentTier::DUNGEON_OR_RAID_COMMITTED;
            case GoalTier::PvpDefenseOrGuild: return BotIntentTier::TOWN_SERVICE_ERRAND;
            case GoalTier::SkillBookOrMount:  return BotIntentTier::TOWN_SERVICE_ERRAND;
            case GoalTier::TownErrand:        return BotIntentTier::TOWN_SERVICE_ERRAND;
            case GoalTier::WorldEventOrPvp:   return BotIntentTier::WORLD_EVENT_OR_GUILD_OR_PVP;
            case GoalTier::QuestAndGather:    return BotIntentTier::QUEST_AND_GATHER;
            case GoalTier::AmbientCrowdOrDuel:return BotIntentTier::AMBIENT_CROWD_OR_DUEL;
            default: break;
        }
    }

    MapEntry const* mapEntry = sMapStore.LookupEntry(bot->GetMapId());
    bool const inInstance = mapEntry && mapEntry->IsDungeon();

    if (inInstance ||
        sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) ||
        sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
    {
        return BotIntentTier::DUNGEON_OR_RAID_COMMITTED;
    }

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return BotIntentTier::IDLE_OR_WANDER;

    auto* targetVal = context->GetValue<TravelTarget*>("travel target");
    TravelTarget* target = targetVal ? targetVal->Get() : nullptr;
    if (!target)
        return BotIntentTier::IDLE_OR_WANDER;

    TravelStatus const st = target->GetStatus();
    if (st != TravelStatus::TRAVEL_STATUS_PREPARE &&
        st != TravelStatus::TRAVEL_STATUS_READY &&
        st != TravelStatus::TRAVEL_STATUS_TRAVEL &&
        st != TravelStatus::TRAVEL_STATUS_WORK)
    {
        return BotIntentTier::IDLE_OR_WANDER;
    }

    auto classifyCondition = [](std::string const& cond) -> int
    {
        if (cond == "should travel named::dungeon lfm" || cond == "should travel named::raid lfm")
            return static_cast<int>(BotIntentTier::DUNGEON_OR_RAID_COMMITTED);
        if (cond == "should travel named::skill book vendor" ||
            cond == "should travel named::reagent vendor" ||
            cond == "should travel named::craft station" ||
            cond == "should travel named::mount" ||
            cond == "should travel named::trainer mount" ||
            cond.rfind("should travel named::trainer", 0) == 0)
            return static_cast<int>(BotIntentTier::TOWN_SERVICE_ERRAND);
        if (cond == "should travel named::world event" ||
            cond == "should travel named::guild order" ||
            cond == "should travel named::guild meeting" ||
            cond == "should travel named::pvp" ||
            cond == "should travel named::pvp defense" ||
            cond == "should travel named::bg mark turnin")
            return static_cast<int>(BotIntentTier::WORLD_EVENT_OR_GUILD_OR_PVP);
        if (cond == "should travel named::pvp vendor")
            return static_cast<int>(BotIntentTier::QUEST_AND_GATHER);
        if (cond == "should travel named::living crowd" ||
            cond == "should travel named::dock crowd" ||
            cond == "should travel named::duel gate")
            return static_cast<int>(BotIntentTier::AMBIENT_CROWD_OR_DUEL);
        if (cond == "should travel named::city")
            return static_cast<int>(BotIntentTier::IDLE_OR_WANDER);
        return -1;
    };

    if (st == TravelStatus::TRAVEL_STATUS_PREPARE)
    {
        auto* futCondVal = context->GetValue<std::string>("manual string", "future travel condition");
        if (futCondVal)
        {
            int const cTier = classifyCondition(futCondVal->Get());
            if (cTier >= 0)
                return static_cast<BotIntentTier>(cTier);
        }
        return BotIntentTier::QUEST_AND_GATHER;
    }

    int bestCondTier = -1;
    for (std::string const& cond : target->GetConditions())
    {
        int const cTier = classifyCondition(cond);
        if (cTier > bestCondTier)
            bestCondTier = cTier;
    }
    if (bestCondTier >= 0)
        return static_cast<BotIntentTier>(bestCondTier);

    TravelDestination* dest = target->GetDestination();
    if (!dest || typeid(*dest) == typeid(NullTravelDestination))
        return BotIntentTier::IDLE_OR_WANDER;

    switch (dest->GetPurpose())
    {
        case TravelDestinationPurpose::Repair:
        case TravelDestinationPurpose::Vendor:
        case TravelDestinationPurpose::AH:
        case TravelDestinationPurpose::Mail:
        case TravelDestinationPurpose::Bank:
        case TravelDestinationPurpose::Trainer:
            return BotIntentTier::TOWN_SERVICE_ERRAND;
        case TravelDestinationPurpose::QuestTaker:
            return BotIntentTier::COMMITTED_QUEST_TURNIN;
        case TravelDestinationPurpose::Boss:
            if (bot->GetGroup() && bot->GetGroup()->GetMembersCount() >= 4)
                return BotIntentTier::DUNGEON_OR_RAID_COMMITTED;
            return BotIntentTier::QUEST_AND_GATHER;
        case TravelDestinationPurpose::QuestGiver:
        case TravelDestinationPurpose::QuestObjective1:
        case TravelDestinationPurpose::QuestObjective2:
        case TravelDestinationPurpose::QuestObjective3:
        case TravelDestinationPurpose::QuestObjective4:
        case TravelDestinationPurpose::GatherSkinning:
        case TravelDestinationPurpose::GatherMining:
        case TravelDestinationPurpose::GatherHerbalism:
        case TravelDestinationPurpose::GatherFishing:
            return BotIntentTier::QUEST_AND_GATHER;
        default:
            return BotIntentTier::IDLE_OR_WANDER;
    }
}

bool TravelMgr::CanPreemptBotIntent(Player* bot, BotIntentTier candidateTier)
{
    return static_cast<uint8>(candidateTier) > static_cast<uint8>(GetActiveBotIntentTier(bot));
}

void TravelMgr::AddMapTransfer(WorldPosition start, WorldPosition end, float portalDistance, bool makeShortcuts)
{
    uint32 sMap = start.getMapId();
    uint32 eMap = end.getMapId();

    if (sMap == eMap)
        return;
    
    //Calculate shortcuts.
    if(makeShortcuts)
        for (auto& mapTransfers : mapTransfersMap)
        {
            uint32 sMapt = mapTransfers.first.first;
            uint32 eMapt = mapTransfers.first.second;

            for (auto& mapTransfer : mapTransfers.second)
            {
                if (eMapt == sMap && sMapt != eMap) // [S1 >MT> E1 -> S2] >THIS> E2
                {
                    float newDistToEnd = MapTransDistance(mapTransfer.GetPointFrom(), start) + portalDistance;
                    if (MapTransDistance(mapTransfer.GetPointFrom(), end) > newDistToEnd)
                        AddMapTransfer(mapTransfer.GetPointFrom(), end, newDistToEnd, false);
                }

                if (sMapt == eMap && eMapt != sMap) // S1 >THIS> [E1 -> S2 >MT> E2]
                {
                    float newDistToEnd = portalDistance + MapTransDistance(end, mapTransfer.GetPointTo());
                    if (MapTransDistance(start, mapTransfer.GetPointTo()) > newDistToEnd)
                        AddMapTransfer(start, mapTransfer.GetPointTo(), newDistToEnd, false);
                }
            }
        }

    //Add actual transfer.
    auto mapTransfers = mapTransfersMap.find(std::make_pair(start.getMapId(), end.getMapId()));
    
    if (mapTransfers == mapTransfersMap.end())
        mapTransfersMap.insert({ { sMap, eMap }, {MapTransfer(start, end, portalDistance)} });
    else
        mapTransfers->second.push_back(MapTransfer(start, end, portalDistance));        
};

void TravelMgr::LoadMapTransfers()
{
    for (auto& startNode : sTravelNodeMap.getNodes())
    {
        for (auto& [endNode, path] : *startNode->getLinks())
        {
            AddMapTransfer(*startNode->getPosition(), *endNode->getPosition(), path->getDistance());
        }
    }
}

std::vector<std::pair<WorldPosition, float>> TravelMgr::sqMapTransDistances(const WorldPosition& start, uint32 endMapId) const
{
    uint32 startMapId = start.getMapId();
    if (startMapId == endMapId)
        return { { start, 0.0f } };

    auto mapTransfers = mapTransfersMap.find({ startMapId, endMapId });   

    if (mapTransfers == mapTransfersMap.end())
        return {};

    std::vector<std::pair<WorldPosition, float>> retPortals;

    for (auto& mapTrans : mapTransfers->second)
    {
        WorldPosition portalOnEndMap = mapTrans.GetPointTo();

        float sqDist = mapTrans.sqDist(start, portalOnEndMap);

        retPortals.push_back(std::make_pair(portalOnEndMap, sqDist));
    }

    return retPortals;
}

float TravelMgr::MapTransDistance(const WorldPosition& start, const WorldPosition& end, bool toMap) const
{
    //These are the portals on the end map that start can reach.
    std::vector<std::pair<WorldPosition, float>> portals = sqMapTransDistances(start, end.getMapId());

    if (portals.empty())
        return FLT_MAX;

    float minsqDist = FLT_MAX;

    for (auto& [portal, sqDistanceFromStartToPortal] : portals)
    {
        float sqDist = toMap ? sqDistanceFromStartToPortal : (sqDistanceFromStartToPortal + portal.sqDistance2d(end));
        if (sqDist < minsqDist)
            minsqDist = sqDist;
    }

    return sqrt(minsqDist);
}

bool TravelMgr::FindNearestMapPortal(const WorldPosition& start, uint32 endMapId, WorldPosition& outPortalFrom, float& outDist2d) const
{
    uint32 const startMapId = start.getMapId();
    if (startMapId == endMapId)
        return false;

    auto mapTransfers = mapTransfersMap.find({ startMapId, endMapId });
    if (mapTransfers == mapTransfersMap.end())
        return false;

    float minSqDist2d = FLT_MAX;
    MapTransfer const* best = nullptr;
    for (auto const& mapTrans : mapTransfers->second)
    {
        if (mapTrans.GetPortalLength() >= 10.0f)
            continue;

        float const sqDist2d = start.sqDistance2d(mapTrans.GetPointFrom());
        if (sqDist2d < minSqDist2d)
        {
            minSqDist2d = sqDist2d;
            best = &mapTrans;
        }
    }

    if (!best)
        return false;

    outPortalFrom = best->GetPointFrom();
    outDist2d = std::sqrt(minSqDist2d);
    return true;
}

std::string TravelMgr::GetCacheCensus() const
{
    uint32 destinations = 0;
    uint32 destinationKeys = 0;
    for (auto& purpose : destinationMap)
        for (auto& entry : purpose.second)
        {
            ++destinationKeys;
            destinations += entry.second.size();
        }

    uint32 populated = 0;
    for (uint32 mapId = 0; mapId < 1024; ++mapId)
        for (uint32 gx = 0; gx < 64; ++gx)
            for (uint32 gy = 0; gy < 64; ++gy)
                if (populatedGrids[mapId][gx][gy])
                    ++populated;

    std::ostringstream out;
    out << "mem travel: destinations=" << destinations << " destKeys=" << destinationKeys
        << " points=" << pointsMap.size()
        << " fish=" << fishPoints.size()
        << " areaLevels=" << areaLevels.size()
        << " transfers=" << mapTransfersMap.size()
        << " badMmap=" << badMmap.size()
        << " populatedGrids=" << populated;
    return out.str();
}