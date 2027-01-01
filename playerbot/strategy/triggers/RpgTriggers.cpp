
#include "playerbot/playerbot.h"
#include "RpgTriggers.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/strategy/actions/GuildCreateActions.h"
#include "Social/SocialMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/PossibleTargetsValue.h"
#include "playerbot/strategy/values/QuestValues.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/actions/TrainerAction.h"
#include "playerbot/strategy/actions/BattleGroundJoinAction.h"
#include "playerbot/strategy/actions/RpgSubActions.h"
#include "playerbot/TravelMgr.h"
#include "AI/ScriptDevAI/ScriptDevAIMgr.h"
#include "Entities/GossipDef.h"
#include "Maps/BotSenseState.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include <shared_mutex>

using namespace ai;

bool NoRpgTargetTrigger::IsActive()
{
    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");
    if (!guidP || AI_VALUE2(float, "distance", "rpg target") > sPlayerbotAIConfig.reactDistance * 2)
        return true;

    if (guidP.IsPlayer())
    {
        Player* player = guidP.GetPlayer();
        if (!player || !player->IsInWorld() || PossibleTargetsValue::IsHiddenFrom(player, bot))
            return true;
    }

    return false;
}

bool RpgTrigger::IsActive() 
{ 
    if (!ai->HasRealPlayerMaster())
        return true;


    if (AI_VALUE(GuidPosition, "rpg target").GetEntry())
    {
        if (AI_VALUE(GuidPosition, "rpg target").GetEntry() == AI_VALUE(TravelTarget*, "travel target")->GetEntry())
            return true;
    }

    return false;
};

bool RpgTaxiTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_FLIGHTMASTER))
        return false;

    if (guidP.IsHostileTo(bot) || bot->IsTaxiFlying() || bot->IsInCombat() || bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
        return false;

    Creature* unit = guidP.GetCreature(bot->GetInstanceId());
    if (!unit || !unit->IsAlive() || !unit->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_FLIGHTMASTER) ||
        unit->GetVictim() || unit->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PET_IN_COMBAT | UNIT_FLAG_UNINTERACTIBLE))
        return false;

    uint32 node = sObjectMgr.GetNearestTaxiNode(guidP.getX(), guidP.getY(), guidP.getZ(), guidP.getMapId(), bot->GetTeam());

    if (!node)
        return false;

    if (!bot->m_taxi.IsTaximaskNodeKnown(node) && !bot->isTaxiCheater())
        return false;

    const bool freeTaxi = ai->HasCheat(BotCheatMask::gold) || ai->HasCheat(BotCheatMask::taxi);
    const uint32 teamIdx = (bot->GetTeam() == ALLIANCE ? 1 : 0);

    for (uint32 i = 0; i < sTaxiPathStore.GetNumRows(); ++i)
    {
        TaxiPathEntry const* entry = sTaxiPathStore.LookupEntry(i);
        if (!entry || entry->from != node || !entry->to)
            continue;

        if ((entry->to - 1) / 32 >= TaxiMaskSize)
            continue;

        if (!bot->isTaxiCheater() && !bot->m_taxi.IsTaximaskNodeKnown(entry->to))
            continue;

        TaxiNodesEntry const* nodeTo = sTaxiNodesStore.LookupEntry(entry->to);
        if (!nodeTo || nodeTo->map_id != bot->GetMapId())
            continue;

        MapEntry const* destMap = sMapStore.LookupEntry(nodeTo->map_id);
        if (!destMap || destMap->Instanceable())
            continue;

        if (!nodeTo->MountCreatureID[teamIdx])
            continue;

        if (!freeTaxi && bot->GetMoney() < entry->price)
            continue;

        if (sPlayerbotAIConfig.safeTravelAndGraduation && bot->GetLevel() < DEFAULT_MAX_LEVEL)
        {
            if (!RpgTaxiAction::IsSafeTaxiDestination(nodeTo, bot))
                continue;
        }

        return true;
    }

    return false;
}

bool RpgDiscoverTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_FLIGHTMASTER))
        return false;

    if (bot->isTaxiCheater())
        return false;

    uint32 node = sObjectMgr.GetNearestTaxiNode(guidP.getX(), guidP.getY(), guidP.getZ(), guidP.getMapId(), bot->GetTeam());

    if (bot->m_taxi.IsTaximaskNodeKnown(node))
        return false;

    return true;
}

bool RpgStartQuestTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (AI_VALUE(uint8, "free quest log slots") == 0)
        return false;

    if (!guidP.IsCreature() && !guidP.IsGameObject())
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (guidP.IsUnit())
    {
        Unit* unit = guidP.GetUnit(bot->GetInstanceId());
        if (unit && !unit->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_QUESTGIVER))
            return false;
    }

    int32 entry = guidP.IsCreature() ? guidP.GetEntry() : -1 * (int32)guidP.GetEntry();

    if (AI_VALUE(bool, "can fight equal"))
    {
        if (AI_VALUE2(bool, "can accept quest npc", entry))
            return true;

        if (!AI_VALUE2(bool, "can accept quest low level npc", entry) )
            return false;

        if (entry == AI_VALUE(TravelTarget*, "travel target")->GetEntry())
            return true;
    }
    else
    {
        if (sPlayerbotAIConfig.safeTravelAndGraduation && !ai->HasRealPlayerMaster())
        {
            if (AI_VALUE(bool, "can repair") ||
                (bot->GetLevel() >= 10 && TravelMgr::IsStarterNurseryLocation(WorldPosition(bot))))
                return false;
        }

        if (AI_VALUE2(bool, "can accept quest low level npc", entry))
            return true;
    }

    return false;
}

bool RpgEndQuestTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.IsCreature() && !guidP.IsGameObject())
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    int32 entry = guidP.IsCreature() ? guidP.GetEntry() : -1 * (int32)guidP.GetEntry();

    if (AI_VALUE2(bool, "can turn in quest npc", entry))
        return true;

    return false;
}

bool RpgRepeatQuestTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.IsCreature() && !guidP.IsGameObject())
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    int32 const entry = guidP.IsCreature() ? static_cast<int32>(guidP.GetEntry()) : -static_cast<int32>(guidP.GetEntry());
    if (!AI_VALUE2(bool, "can repeat quest npc", entry))
        return false;

    if (AI_VALUE(uint8, "free quest log slots") >= 10)
        return true;

    // Method = 0 auto-complete repeatable quests (e.g., BG Mark turn-ins) consume 0 quest log slots.
    QuestRelationsMapBounds const bounds[2] = {
        guidP.IsCreature()
            ? sObjectMgr.GetCreatureQuestRelationsMapBounds(guidP.GetEntry())
            : sObjectMgr.GetGOQuestRelationsMapBounds(guidP.GetEntry()),
        guidP.IsCreature()
            ? sObjectMgr.GetCreatureQuestInvolvedRelationsMapBounds(guidP.GetEntry())
            : sObjectMgr.GetGOQuestInvolvedRelationsMapBounds(guidP.GetEntry())
    };
    for (QuestRelationsMapBounds const& b : bounds)
    {
        for (QuestRelationsMap::const_iterator itr = b.first; itr != b.second; ++itr)
        {
            Quest const* q = sObjectMgr.GetQuestTemplate(itr->second);
            if (!q || !q->IsActive() || !q->IsAutoComplete() || !q->IsRepeatable())
                continue;

            if (bot->CanTakeQuest(q, false) && bot->CanRewardQuest(q, false))
                return true;
        }
    }

    return false;
}

bool RpgBuyTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_VENDOR))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (!AI_VALUE(bool, "can buy"))
        return false;

    if (!AI_VALUE2(bool, "vendor has useful item", guidP.GetEntry()))
        return false;

    return true;
}

bool RpgSellTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_VENDOR))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (!AI_VALUE(bool, "can sell"))
        return false;

    return true;
}

bool RpgAHSellTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_AUCTIONEER))
        return false;

    if (!sWorld.getConfig(CONFIG_BOOL_ALLOW_TWO_SIDE_INTERACTION_AUCTION))
    {
        FactionTemplateEntry const* fte = guidP.GetFactionTemplateEntry();
        const uint32 teamMask = bot->GetTeam() == ALLIANCE ? FACTION_GROUP_MASK_ALLIANCE : FACTION_GROUP_MASK_HORDE;
        if (!fte || !(fte->factionGroupMask & teamMask))
            return false;
    }

    if (guidP.IsHostileTo(bot))
        return false;

    if (GuidPosition(bot).IsHostileTo(guidP, bot->GetInstanceId()))
        return false;

    if (!AI_VALUE(bool, "can ah sell"))
        return false;

    return true;
}

bool RpgAHBuyTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_AUCTIONEER))
        return false;

    if (!sWorld.getConfig(CONFIG_BOOL_ALLOW_TWO_SIDE_INTERACTION_AUCTION))
    {
        FactionTemplateEntry const* fte = guidP.GetFactionTemplateEntry();
        const uint32 teamMask = bot->GetTeam() == ALLIANCE ? FACTION_GROUP_MASK_ALLIANCE : FACTION_GROUP_MASK_HORDE;
        if (!fte || !(fte->factionGroupMask & teamMask))
            return false;
    }

    if (guidP.IsHostileTo(bot))
        return false;

    if (GuidPosition(bot).IsHostileTo(guidP, bot->GetInstanceId()))
        return false;

    if (!AI_VALUE(bool, "can ah buy"))
        return false;

    if (sPlayerbotAIConfig.livingEconomyOverhaul && !ai->HasRealPlayerMaster())
    {
        time_t const lastShop = AI_VALUE2_EXISTS(time_t, "manual time", "last capital ah shop", 0);
        if (lastShop && (time(nullptr) - lastShop) < 300)
            return false;
    }

    return true;
}

bool RpgGetMailTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.isGoType(GAMEOBJECT_TYPE_MAILBOX))
        return false;

    if (!AI_VALUE(bool, "can get mail"))
        return false;

    return true;
}

bool RpgRepairTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_REPAIR))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (bot->GetGroup() && bot->GetGroup()->IsLeader(bot->GetObjectGuid()) && AI_VALUE2_LAZY(bool, "group or", "can repair,following party,near leader"))
        return true;

    if (AI_VALUE(bool, "can repair"))
        return true;

    return false;
}

bool RpgTrainTrigger::IsTrainerOf(CreatureInfo const* cInfo, Player* pPlayer)
{

    switch (cInfo->TrainerType)
    {
    case TRAINER_TYPE_CLASS:
        if (pPlayer->getClass() != cInfo->TrainerClass)
        {
            return false;
        }
        break;
    case TRAINER_TYPE_PETS:
        if (pPlayer->getClass() != CLASS_HUNTER)
        {
            return false;
        }
        break;
    case TRAINER_TYPE_MOUNTS:
        if (cInfo->TrainerRace && pPlayer->getRace() != cInfo->TrainerRace)
        {
            // Allowed to train if exalted
            if (FactionTemplateEntry const* faction_template = sFactionTemplateStore.LookupEntry(cInfo->Faction))
            {
                if (pPlayer->GetReputationRank(faction_template->faction) == REP_EXALTED)
                    return true;
            }
            return false;
        }
        break;
    case TRAINER_TYPE_TRADESKILLS:
        if (cInfo->TrainerSpell && !pPlayer->HasSpell(cInfo->TrainerSpell))
        {
            return false;
        }
        break;
    default:
        return false;                                   // checked and error output at creature_template loading
    }
    return true;
}

bool RpgTrainTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_TRAINER))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    CreatureInfo const* cInfo = guidP.GetCreatureTemplate();

    if (!IsTrainerOf(cInfo, bot))
        return false;

    // check present spell in trainer spell list
    TrainerSpellData const* cSpells = sObjectMgr.GetNpcTrainerSpells(guidP.GetEntry());

    uint32 trainerId = cInfo->TrainerTemplateId;
    TrainerSpellData const* tSpells = trainerId ? sObjectMgr.GetNpcTrainerTemplateSpells(trainerId) : nullptr;

    if (!cSpells && !tSpells)
    {
        return false;
    }

    FactionTemplateEntry const* factionTemplate = sFactionTemplateStore.LookupEntry(cInfo->Faction);
    float fDiscountMod = bot->GetReputationPriceDiscount(factionTemplate);

    TrainerSpellMap trainer_spells;
    if (cSpells)
        trainer_spells.insert(cSpells->spellList.begin(), cSpells->spellList.end());
    if (tSpells)
        trainer_spells.insert(tSpells->spellList.begin(), tSpells->spellList.end());
    TrainerAction::AppendArtisanEnchantingProxySpells(bot, guidP.GetEntry(), trainer_spells);

    for (TrainerSpellMap::const_iterator itr = trainer_spells.begin(); itr != trainer_spells.end(); ++itr)
    {
        TrainerSpell const* tSpell = &itr->second;

        if (!tSpell)
            continue;

        uint32 reqLevel = 0;

        reqLevel = tSpell->isProvidedReqLevel ? tSpell->reqLevel : std::max(reqLevel, tSpell->reqLevel);
        TrainerSpellState state = bot->GetTrainerSpellState(tSpell, reqLevel);
        if (state != TRAINER_SPELL_GREEN)
            continue;

        if (cInfo->TrainerType == TRAINER_TYPE_TRADESKILLS &&
            !TrainerAction::IsAllowedInitialPrimaryProfession(bot, tSpell))
            continue;

        if (cInfo->TrainerType == TRAINER_TYPE_CLASS &&
            TrainerAction::IsDeferredUtilityClassSpellDuringMountSave(bot, tSpell))
            continue;

        uint32 spellId = tSpell->spell;
        const SpellEntry* const pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

#ifdef MANGOSBOT_ZERO
        if (tSpell->learnedSpell)
        {
            bool learned = true;
            if (bot->HasSpell(tSpell->learnedSpell))
            {
                learned = false;
            }
            else
            {
                for (int j = 0; j < 3; ++j)
                {
                    if (pSpellInfo->Effect[j] == SPELL_EFFECT_LEARN_SPELL)
                    {
                        learned = false;
                        uint32 learnedSpell = pSpellInfo->EffectTriggerSpell[j];

                        if (!bot->HasSpell(learnedSpell))
                        {
                            learned = true;
                            break;
                        }
                    }
                }
            }
            if (!learned)
                continue;
        }
#else
        if (!tSpell->learnedSpell.empty())
        {
            bool anySpellLearned = false;
            for (auto& learnedSpell : tSpell->learnedSpell)
            {
                bool learned = true;
                if (bot->HasSpell(learnedSpell))
                {
                    learned = false;
                }
                else
                {
                    for (int j = 0; j < 3; ++j)
                    {
                        if (pSpellInfo->Effect[j] == SPELL_EFFECT_LEARN_SPELL)
                        {
                            learned = false;
                            uint32 learnedSpell = pSpellInfo->EffectTriggerSpell[j];

                            if (!bot->HasSpell(learnedSpell))
                            {
                                learned = true;
                                break;
                            }
                        }
                    }
                }
                if (learned)
                    anySpellLearned = true;
            }
            if (!anySpellLearned)
                continue;
        }
#endif

        NeedMoneyFor budgetType = NeedMoneyFor::spells;

        switch (cInfo->TrainerType)
        {
        case TRAINER_TYPE_CLASS:
            budgetType = NeedMoneyFor::spells;
            break;
        case TRAINER_TYPE_PETS:
            budgetType = NeedMoneyFor::anything;
            break;
        case TRAINER_TYPE_MOUNTS:
            budgetType = NeedMoneyFor::mount;
            break;
        case TRAINER_TYPE_TRADESKILLS:
            budgetType = NeedMoneyFor::skilltraining;
            break;
        default:
            budgetType = NeedMoneyFor::anything;
            break;
        }

        uint32 cost = uint32(floor(tSpell->spellCost * fDiscountMod));
        if (cost > AI_VALUE2(uint32, "free money for", (uint32)budgetType))
            continue;

        return true;
    }
    return false;
}

bool RpgHealTrigger::IsActive()
{
    if (!ai->IsHeal(bot))
        return false;

    GuidPosition guidP(getGuidP());

    if (guidP.IsPlayer())
        return false;

    Unit* unit = guidP.GetUnit(bot->GetInstanceId());

    if (!unit)
        return false;

    if (!unit->IsFriend(bot))
        return false;

    if (unit->IsDead() || unit->GetHealthPercent() >= 100)
        return false;

    return true;
}

namespace
{
    struct HomeBindAreaMeta
    {
        uint32 areaId = 0;
        int32 areaLevel = 0;
        bool isCapital = false;
    };

    HomeBindAreaMeta ResolveHomeBindAreaMeta(WorldPosition const& pos)
    {
        HomeBindAreaMeta meta;
        uint32 const mapId = pos.getMapId();
        if (!sMapStore.LookupEntry(mapId) || !MaNGOS::IsValidMapCoord(pos.getX(), pos.getY(), pos.getZ()))
            return meta;

        // Quantize to 16-yard cells (~65 Classic inns total) for lock-free/shared_mutex SenseThreads lookups.
        int64 const qx = static_cast<int64>(std::floor(pos.getX() / 16.0f)) + 524288LL;
        int64 const qy = static_cast<int64>(std::floor(pos.getY() / 16.0f)) + 524288LL;
        uint64 const key = (static_cast<uint64>(mapId & 0xFFFFu) << 40) |
                           ((static_cast<uint64>(qx) & 0xFFFFFu) << 20) |
                           (static_cast<uint64>(qy) & 0xFFFFFu);

        static std::shared_mutex s_homeBindAreaMutex;
        static std::unordered_map<uint64, HomeBindAreaMeta> s_homeBindAreaCache;

        {
            std::shared_lock<std::shared_mutex> readLock(s_homeBindAreaMutex);
            auto it = s_homeBindAreaCache.find(key);
            if (it != s_homeBindAreaCache.end())
                return it->second;
        }

        std::unique_lock<std::shared_mutex> writeLock(s_homeBindAreaMutex);
        auto it = s_homeBindAreaCache.find(key);
        if (it != s_homeBindAreaCache.end())
            return it->second;

        uint16 const areaFlag = sTerrainMgr.GetAreaFlag(mapId, pos.getX(), pos.getY(), pos.getZ());
        if (AreaTableEntry const* area = GetAreaEntryByAreaFlagAndMap(areaFlag, mapId))
        {
            meta.areaId = area->ID;
            meta.isCapital = (area->flags & AREA_FLAG_CAPITAL) != 0;
            if (!meta.isCapital && area->zone)
            {
                if (AreaTableEntry const* parentArea = GetAreaEntryByAreaID(area->zone))
                    meta.isCapital = (parentArea->flags & AREA_FLAG_CAPITAL) != 0;
            }

            int32 resolvedLevel = sTravelMgr.GetAreaLevel(area->ID);
            if (resolvedLevel <= 0 && area->zone)
                resolvedLevel = sTravelMgr.GetAreaLevel(area->zone);
            if (resolvedLevel > 0)
                meta.areaLevel = resolvedLevel;
        }

        s_homeBindAreaCache.emplace(key, meta);
        return meta;
    }
}

bool RpgHomeBindTrigger::IsCurrentHomeBindStale(Player* bot)
{
    if (!bot || bot->GetLevel() < 12)
        return false;

    float hx = 0.0f, hy = 0.0f, hz = 0.0f;
    uint32 hmap = 0;
    bot->GetHomebindLocation(hx, hy, hz, hmap);
    if (hx == 0.0f && hy == 0.0f)
        return true;

    HomeBindAreaMeta const cur = ResolveHomeBindAreaMeta(WorldPosition(hmap, hx, hy, hz));
    int32 const botLvl = static_cast<int32>(bot->GetLevel());
    if (!cur.isCapital && cur.areaLevel > 0 && cur.areaLevel + 8 < botLvl)
        return true;

    if (botLvl >= 50 && !cur.isCapital && cur.areaLevel < 45)
        return true;

    return false;
}

bool RpgHomeBindTrigger::IsGoodHomeBindTarget(Player* bot, WorldPosition const& currentBind, WorldPosition const& candidateInn)
{
    if (!bot)
        return false;

    if (sPlayerbotAIConfig.avoidOppositeFactionHomeZones &&
        TravelMgr::IsOppositeFactionHomeZone(candidateInn, bot->GetTeam()))
        return false;

    HomeBindAreaMeta const cand = ResolveHomeBindAreaMeta(candidateInn);
    HomeBindAreaMeta const cur = ResolveHomeBindAreaMeta(currentBind);
    int32 const botLvl = static_cast<int32>(bot->GetLevel());

    // Never re-bind to a low-level starter inn once the bot has outleveled it (stops Goldshire/Razor Hill/Brill downgrades).
    if (botLvl >= 12 && !cand.isCapital && cand.areaLevel > 0 && cand.areaLevel + 8 < botLvl)
        return false;

    // Never re-bind to a dangerously high-level inn far above the bot's bracket.
    if (botLvl < static_cast<int32>(DEFAULT_MAX_LEVEL) && !cand.isCapital && cand.areaLevel > botLvl + 6)
        return false;

    // At 50+, prefer anchoring to a capital city or >= 45 endgame hub.
    if (botLvl >= 50 && !cand.isCapital && cand.areaLevel < 45)
        return false;

    // Upgrade immediately when the current bind is stale (e.g. lvl 5 starter town or pre-50 hub at lvl 50+).
    if (IsCurrentHomeBindStale(bot))
        return true;

    // Otherwise require meaningful distance and avoid downgrading from a higher-level regional hub to a lower one.
    if (currentBind.fDist(bot) < 500.0f)
        return false;

    if (!cand.isCapital && cur.areaLevel > 0 && cand.areaLevel > 0 && cand.areaLevel + 3 < cur.areaLevel)
        return false;

    return true;
}

bool RpgHomeBindTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_INNKEEPER))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    //Do not update for realplayers/always online when at max level.
    if ((ai->IsRealPlayer() || sPlayerbotAIConfig.IsFreeAltBot(bot)) && bot->GetLevel() == DEFAULT_MAX_LEVEL)
        return false;

    WorldPosition currentBind = AI_VALUE(WorldPosition, "home bind");
    WorldPosition newBind = (guidP.sqDistance2d(bot) > INTERACTION_DISTANCE * INTERACTION_DISTANCE) ? guidP : bot;

    //Do not update if there's almost not change.
    if (newBind.fDist(currentBind) < INTERACTION_DISTANCE * 2) 
        return false;

    if (sPlayerbotAIConfig.safeTravelAndGraduation && !ai->HasRealPlayerMaster())
    {
        if (!IsGoodHomeBindTarget(bot, currentBind, newBind))
            return false;

        if (IsCurrentHomeBindStale(bot))
            return true;
    }

    //Update if the new bind is closer to the group leaders bind than the old one.
    if (bot->GetGroup() && !ai->IsGroupLeader() && ai->GetGroupMaster() && ai->GetGroupMaster()->GetPlayerbotAI())
    {
        Player* player = ai->GetGroupMaster();

        if (!ai->IsSafe(player))
            return false;

        WorldPosition leaderBind = PAI_VALUE(WorldPosition, "home bind");

        float newBindDistanceToMasterBind = newBind.fDist(leaderBind);
        float oldBindDistanceToMasterBind = currentBind.fDist(leaderBind);

        return newBindDistanceToMasterBind < oldBindDistanceToMasterBind;
    }

    //Do not update if the new bind is pretty close already.
    if (currentBind.fDist(bot) < 500.0f)
        return false;

    return true;
}

bool RpgQueueBGTrigger::IsActive()
{
    // skip bots not in continents
    if (!WorldPosition(bot).isOverworld()) // bg, raid, dungeon
        return false;

    if (BGJoinAction::IsBlockedByDungeonRun(bot))
        return false;

    GuidPosition guidP(getGuidP());

    if (!guidP.IsCreature())
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()))
        return false;

    if (AI_VALUE(BattleGroundTypeId, "rpg bg type") == BATTLEGROUND_TYPE_NONE)
        return false;

    Action* action = context->GetAction("free bg join");

    if (!action->isUseful())
        return false;

    return true;
}

bool RpgBuyPetitionTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_PETITIONER))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (!BuyPetitionAction::canBuyPetition(bot))
        return false;

    return true;
}

bool RpgUseTrigger::IsActive()
{
    if (ai->HasActivePlayerMaster())
        return false;

    GuidPosition guidP(getGuidP());

    if (!guidP.IsGameObject())
        return false;

    GameObjectInfo const* goInfo = guidP.GetGameObjectInfo();

    switch (goInfo->type) {
    case GAMEOBJECT_TYPE_DOOR:                          // 0
    case GAMEOBJECT_TYPE_BUTTON:                        // 1
    case GAMEOBJECT_TYPE_QUESTGIVER:                    // 2
    case GAMEOBJECT_TYPE_CHEST:                         // 3
    // Exclude GAMEOBJECT_TYPE_GENERIC (5, rejected by HandleGameObjectUseOpcode) and
    // GAMEOBJECT_TYPE_TRAP (6, script/proximity triggers, never directly right-clicked by clients).
    case GAMEOBJECT_TYPE_CHAIR:                         // 7 Sitting: Wooden bench, chairs
    case GAMEOBJECT_TYPE_SPELL_FOCUS:                   // 8
    case GAMEOBJECT_TYPE_GOOBER:                        // 10
    case GAMEOBJECT_TYPE_CAMERA:                        // 13
    case GAMEOBJECT_TYPE_FISHINGNODE:                   // 17 fishing bobber
    case GAMEOBJECT_TYPE_SUMMONING_RITUAL:              // 18
#ifndef MANGOSBOT_TWO
    case GAMEOBJECT_TYPE_AUCTIONHOUSE:
    case GAMEOBJECT_TYPE_LOTTERY_KIOSK:
#endif
    case GAMEOBJECT_TYPE_SPELLCASTER:                   // 22
    case GAMEOBJECT_TYPE_MEETINGSTONE:                  // 23
    case GAMEOBJECT_TYPE_FLAGSTAND:                     // 24
    case GAMEOBJECT_TYPE_FISHINGHOLE:                   // 25
    case GAMEOBJECT_TYPE_FLAGDROP:                      // 26
        return true;
    default:
        return false;
    }   
}

bool RpgQuestUseTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP)
        return false;

    if (RpgUseTrigger::IsActive())
    {
        switch (guidP.GetEntry())
        {
        case 190767: return AI_VALUE2(bool, "need quest objective", "12701"); //Only when we need "Inconspicuous mine car"
        }
    }

    if (guidP.IsUnit())
        return CanUseItemOn::HasQuestItemForEntry(bot->GetPlayerbotAI(), (int32)guidP.GetEntry());

    return false;
}

bool QuestItemReadyTrigger::IsActive()
{
    return CanUseItemOn::GetQuestItemUse(ai).item != nullptr;
}

bool RpgAIChatTrigger::IsActive()
{
    if (sPlayerbotAIConfig.llmEnabled == 0)
        return false;

    if (FarFromRpgTargetTrigger::IsActive())
        return false;    

    if (!ai->HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) && sPlayerbotAIConfig.llmEnabled < 3)
        return false;

    if (!sPlayerbotAIConfig.llmRpgAIChatChance || !(urand(0, 99) < sPlayerbotAIConfig.llmRpgAIChatChance))
        return false;

    if (!ai->HasPlayerNearby(sWorld.getConfig(CONFIG_FLOAT_LISTEN_RANGE_SAY)))
        return false;

    GuidPosition guidP(getGuidP());
 
    if (guidP.IsPlayer())
    {
        Player* player = guidP.GetPlayer();

        if (!player || player->isRealPlayer())
            return false;
    }

    return true;
};

bool RpgSpellTrigger::IsActive()
{
    //GuidPosition guidP(getGuidP());

    return (!urand(0, 10));
}

bool RpgCraftTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    uint8 const bagSpace = AI_VALUE(uint8, "bag space");
    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        if (bagSpace >= 100)
            return false;
    }
    else
    {
        if (bagSpace > 80)
            return false;
    }

    if (ai->HasFreeCraftingCheat() && bagSpace > 60)
        return false;

    if (!guidP.GetWorldObject(bot->GetInstanceId()))
        return false;

    bool const livingEco = sPlayerbotAIConfig.livingEconomyOverhaul;
    bool const choosingTarget = (AI_VALUE(std::string, "next rpg action") == "choose rpg target");
    int8 hasNearbyAnvil = -1;
    int8 hasNearbyForge = -1;

    std::vector<uint32> spellIds = AI_VALUE(std::vector<uint32>, "craft spells");

    for (uint32 spellId : spellIds)
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        if (pSpellInfo->RequiresSpellFocus)
        {
            bool focusMatched = false;
            if (guidP.IsGameObject())
            {
                GameObjectInfo const* goInfo = guidP.GetGameObjectInfo();
                if (goInfo && goInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS &&
                    goInfo->spellFocus.focusId == pSpellInfo->RequiresSpellFocus)
                {
                    focusMatched = true;
                }
            }

            if (!focusMatched && livingEco && !choosingTarget &&
                (pSpellInfo->RequiresSpellFocus == 1 || pSpellInfo->RequiresSpellFocus == 3) &&
                bot->IsInWorld() && bot->GetMap())
            {
                int8& cached = (pSpellInfo->RequiresSpellFocus == 1) ? hasNearbyAnvil : hasNearbyForge;
                if (cached == -1)
                {
                    GameObject* focusGo = nullptr;
                    MaNGOS::GameObjectFocusCheck focusCheck(bot, pSpellInfo->RequiresSpellFocus);
                    MaNGOS::GameObjectSearcher<MaNGOS::GameObjectFocusCheck> searcher(focusGo, focusCheck);
                    Cell::VisitGridObjects(bot, searcher, bot->GetMap()->GetVisibilityDistance());
                    cached = focusGo ? 1 : 0;
                }
                if (cached == 1)
                    focusMatched = true;
            }

            if (!focusMatched)
                continue;
        }

        if (!AI_VALUE2(bool, "can craft spell", spellId))
            continue;

        if (!AI_VALUE2(bool, "should craft spell", spellId))
            continue;

        if (livingEco && bagSpace > 80 && !CraftSpellsValue::HasBagSpaceForCraft(ai, spellId, pSpellInfo, bagSpace))
            continue;

        return true;
    }

    if (sPlayerbotAIConfig.professionProgressionFixes && CraftSpellsValue::FindSelfEnchantCandidate(ai).spellId != 0)
        return true;

    return false;
}

bool RpgTradeUsefulTrigger::isFriend(Player* player)
{
    if (ai->IsAlt() && GetMaster() == player)
        return true;

    if (player->GetPlayerbotAI() && player->GetPlayerbotAI()->GetMaster() == bot && player->GetPlayerbotAI()->IsAlt())
        return true;

    if (player->GetGuildId() && player->GetGuildId() == bot->GetGuildId())
        return true;

    if (bot->GetGroup() == player->GetGroup() && !urand(0, 5))
        return true;

    if (!urand(0, 20))
        return true;

    return false;
}

bool RpgTradeUsefulTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.IsPlayer())
        return false;

    Player* player = guidP.GetPlayer();


    if (!player)
        return false;

    if (player->GetTrader() == bot && bot->GetTrader() == player) //Continue trading please.
        return true;

    if (!isFriend(player))
        return false;

    if (!player->IsWithinLOSInMap(bot))
        return false;

    //Trading with someone else
    if (player->GetTrader() && player->GetTrader() != bot)
        return false;

    if (bot->GetTrader() && bot->GetTrader() != player)
        return false;

    if (AI_VALUE(std::list<Item*>, "items useful to give").empty())
        return false;

    return true;
}

bool RpgEnchantTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.IsPlayer())
        return false;

    Player* player = guidP.GetPlayer();


    if (!player)
        return false;

    //if (player->GetTrader() == bot && bot->GetTrader() == player) //Continue trading please.
    //    return true;

    if (!isFriend(player))
        return false;

    if (!player->IsWithinLOSInMap(bot))
        return false;

    //Trading with someone else
    //if (player->GetTrader() && player->GetTrader() != bot)
     //   return false;

    //if (bot->GetTrader() && bot->GetTrader() != player)
    //    return false;

    if (AI_VALUE(std::list<Item*>, "items useful to enchant").empty())
        return false;

    return true;
}

bool RpgDuelTrigger::IsActive()
{
    if(!ai->HasStrategy("start duel", BotState::BOT_STATE_NON_COMBAT))
        return false;

    // Less spammy duels
    if (bot->GetLevel() < 3)
        return false;

    if (ai->HasRealPlayerMaster())
    {
        // do not auto duel if master is not afk
        if (ai->GetMaster() && !ai->GetMaster()->isAFK())
            return false;
    }

    // do not auto duel with low hp
    if (AI_VALUE2(uint8, "health", "self target") < 90)
        return false;

    GuidPosition guidP(getGuidP());

    if (!guidP.IsPlayer())
        return false;

    Player* player = guidP.GetPlayer();

    if (!player)
        return false;

    if (player->GetLevel() > bot->GetLevel() + 3)
        return false;

    if (bot->GetLevel() > player->GetLevel() + 10)
        return false;

    // caster or target already have requested duel
    if (bot->duel || player->duel || !player->GetSocial() || player->GetSocial()->HasIgnore(bot->GetObjectGuid()))
        return false;

    if (RpgDuelAction::IsDuelPairOnCooldown(bot->GetGUIDLow(), player->GetGUIDLow()))
        return false;

    AreaTableEntry const* targetAreaEntry = GetAreaEntryByAreaID(sServerFacade.GetAreaId(player));
    if (targetAreaEntry && !(targetAreaEntry->flags & AREA_FLAG_DUEL))
    {
        // Dueling isn't allowed here
        return false;
    }

    if (!AI_VALUE(std::list<ObjectGuid>, "all targets").empty())
        return false;

    return true;
}

bool RpgItemTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (guidP.IsPlayer())
        return false;

    std::list<Item*> questItems = AI_VALUE2(std::list<Item*>, "inventory items", "quest");

    for (auto item : questItems)
    {
        if (CanUseItemOn::CanUse(ai, item->GetProto()->ItemId, guidP))
            return true;
    }

    return false;
}

bool RandomJumpTrigger::IsActive()
{
    return bot->IsInWorld() && ai->HasPlayerNearby() && !ai->IsJumping() && frand(0.0f, 1.0f) < sPlayerbotAIConfig.jumpRandomChance;
}

bool RpgSpellClickTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

#ifdef MANGOSBOT_TWO
    if (!guidP.IsCreatureOrVehicle())
        return false;

    switch(guidP.GetEntry())
    {
    case 29488: //Scourge gryphon
    case 29501:
        return false;
    }

    if (TransportInfo* transportInfo = bot->GetTransportInfo())
    {
        if (transportInfo && transportInfo->IsOnVehicle())
            return false;
    }
#endif   

    return ai->CanSpellClick(guidP);
}

bool RpgGossipTalkTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.IsCreature())
        return false;

    CreatureInfo const* cInfo = guidP.GetCreatureTemplate();
    if (!cInfo || !cInfo->GossipMenuId)
        return false;

    GossipMenuItemsMapBounds pMenuItemBounds = sObjectMgr.GetGossipMenuItemsMapBounds(cInfo->GossipMenuId);
    if (pMenuItemBounds.first == pMenuItemBounds.second)
        return false;

    Creature* creature = guidP.GetCreature(bot->GetInstanceId());
    if (!creature || !creature->IsAlive() || !creature->isGossip() || sServerFacade.IsHostileTo(creature, bot))
        return false;

#ifdef MANGOSBOT_TWO
    switch (guidP.GetEntry())
    {
    case 28653: //Salanar the Horseman
        return AI_VALUE2(bool, "need quest objective", "12687,0"); //Only when we need "Into the Realm of Shadows"
    case 35365: //Behsten (xp gain disable) Maybe add back later for some bots?
    case 35364: //Slahtz
        return false;
    }
#endif

    // Read-only candidate check: never call sScriptDevAIMgr.OnGossipHello or bot->PrepareGossipMenu
    // during trigger evaluation or ChooseRpgTargetAction::getMaxRelevance scoring (live gossip is
    // opened only when RpgGossipTalkAction -> GossipHelloAction::Execute actually runs).
    uint32 const npcFlags = creature->GetUInt32Value(UNIT_NPC_FLAGS);
    Map const* map = bot->IsInWorld() ? bot->GetMap() : nullptr;

    for (GossipMenuItemsMap::const_iterator itr = pMenuItemBounds.first; itr != pMenuItemBounds.second; ++itr)
    {
        GossipMenuItems const& item = itr->second;

        if (!(item.npc_option_npcflag & npcFlags))
            continue;

        if (item.conditionId)
        {
            if (!map || ai::IsInParallelBotSense())
                continue;
            if (!sObjectMgr.IsConditionSatisfied(item.conditionId, bot, map, creature, CONDITION_FROM_GOSSIP_OPTION))
                continue;
        }

        switch (item.option_id)
        {
            case GOSSIP_OPTION_GOSSIP:
            case GOSSIP_OPTION_INNKEEPER:
            case GOSSIP_OPTION_BANKER:
            case GOSSIP_OPTION_PETITIONER:
            case GOSSIP_OPTION_TABARDDESIGNER:
            case GOSSIP_OPTION_AUCTIONEER:
            case GOSSIP_OPTION_TAXIVENDOR:
                return true;
            case GOSSIP_OPTION_VENDOR:
            {
                VendorItemData const* vItems = creature->GetVendorItems();
                VendorItemData const* tItems = creature->GetVendorTemplateItems();
                if ((vItems && !vItems->Empty()) || (tItems && !tItems->Empty()))
                    return true;
                break;
            }
            case GOSSIP_OPTION_TRAINER:
                if (RpgTrainTrigger::IsTrainerOf(cInfo, bot))
                    return true;
                break;
            case GOSSIP_OPTION_BATTLEFIELD:
                if (creature->CanInteractWithBattleMaster(bot, false))
                    return true;
                break;
            case GOSSIP_OPTION_STABLEPET:
                if (bot->getClass() == CLASS_HUNTER)
                    return true;
                break;
            case GOSSIP_OPTION_SPIRITHEALER:
                if (!bot->IsAlive())
                    return true;
                break;
            case GOSSIP_OPTION_QUESTGIVER:
            case GOSSIP_OPTION_ARMORER:
            case GOSSIP_OPTION_UNLEARNTALENTS:
            case GOSSIP_OPTION_UNLEARNPETSKILLS:
            default:
                break;
        }
    }

    return false;
}

bool RpgBankDepositTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_BANKER))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (!AI_VALUE(bool, "should bank deposit"))
        return false;

    return true;
}

bool RpgBankWithdrawTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.HasNpcFlag(UNIT_NPC_FLAG_BANKER))
        return false;

    if (guidP.IsHostileTo(bot))
        return false;

    if (!AI_VALUE(bool, "should bank withdraw"))
        return false;

    return true;
}

#ifndef MANGOSBOT_ZERO
bool RpgGuildBankDepositTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.isGoType(GAMEOBJECT_TYPE_GUILD_BANK))
        return false;

    if (!bot->GetGuildId())
        return false;

    if (!AI_VALUE(bool, "should guild bank deposit"))
        return false;

    return true;
}

bool RpgGuildBankWithdrawTrigger::IsActive()
{
    GuidPosition guidP(getGuidP());

    if (!guidP.isGoType(GAMEOBJECT_TYPE_GUILD_BANK))
        return false;

    if (!bot->GetGuildId())
        return false;

    if (!AI_VALUE(bool, "should guild bank withdraw"))
        return false;

    return true;
}
#endif