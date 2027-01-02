#include "playerbot/playerbot.h"
#include "TravelValues.h"
#include "QuestValues.h"
#include "SharedValueContext.h"
#include "BudgetValues.h"
#include "GuildValues.h"
#include "VendorValues.h"
#include "CraftValues.h"
#include "Chat/Channel.h"
#include "Guilds/GuildMgr.h"
#include "Mails/Mail.h"
#include "Maps/SpawnGroupDefines.h"
#include "playerbot/strategy/actions/ChooseTravelTargetAction.h"
#include "playerbot/strategy/actions/ChooseRpgTargetAction.h"
#include "playerbot/RandomPlayerbotMgr.h"

using namespace ai;

static bool IsEligibleSmallFishingGroupLeader(PlayerbotAI* ai, Player* bot)
{
    if (!ai || !bot || !bot->IsInWorld() || !bot->GetMap() || bot->GetMap()->IsDungeon() || bot->InBattleGround())
        return false;

    if (ai->HasRealPlayerMaster() || !ai->IsGroupLeader())
        return false;

    Group* group = bot->GetGroup();
    if (!group || group->IsRaidGroup() || group->GetMembersCount() > 3)
        return false;

    if (bot->GetSkillMax(SKILL_FISHING) <= 150)
        return false;

    if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) ||
        sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member->isRealPlayer() || !ai->IsSafe(member) || !member->GetPlayerbotAI() || member->GetPlayerbotAI()->HasRealPlayerMaster())
            return false;
    }

    return true;
}

EntryGuidps EntryGuidpsValue::Calculate()
{
    EntryGuidps guidps;
    auto spawnGroups = sObjectMgr.GetSpawnGroupContainer();

    for (auto& creatureDataPair : WorldPosition().getCreaturesNear())
    {
        if (creatureDataPair->second.id != 0)
        {
            AsyncGuidPosition aGuidP(creatureDataPair);
            if (aGuidP.isValid())
            {
                aGuidP.FetchArea();
                aGuidP.FetchGameEvent();
                guidps[aGuidP.GetEntry()].push_back(aGuidP);
            }
            continue;
        }

        if (!spawnGroups)
            continue;

        auto sgItr = spawnGroups->spawnGroupByGuidMap.find(std::make_pair(creatureDataPair->first, uint32(TYPEID_UNIT)));
        if (sgItr == spawnGroups->spawnGroupByGuidMap.end())
            continue;

        SpawnGroupEntry const* sgEntry = sgItr->second;
        if (!sgEntry || sgEntry->Type != SPAWN_GROUP_CREATURE || !sgEntry->EnabledByDefault ||
            sgEntry->WorldStateCondition || sgEntry->WorldStateExpression)
            continue;

        std::unordered_set<uint32> candidateEntries;
        for (SpawnGroupRandomEntry const& re : sgEntry->RandomEntries)
        {
            if (re.Entry != 0)
                candidateEntries.insert(re.Entry);
        }
        for (SpawnGroupSquad const& squad : sgEntry->Squads)
        {
            auto qItr = squad.GuidToEntry.find(creatureDataPair->first);
            if (qItr != squad.GuidToEntry.end() && qItr->second != 0)
                candidateEntries.insert(qItr->second);
        }

        WorldPosition basePos(creatureDataPair);
        for (uint32 sgCreatureEntry : candidateEntries)
        {
            AsyncGuidPosition aGuidP(GuidPosition(HIGHGUID_UNIT, sgCreatureEntry, creatureDataPair->first, basePos));
            if (aGuidP.isValid())
            {
                aGuidP.FetchArea();
                aGuidP.FetchGameEvent();
                guidps[sgCreatureEntry].push_back(aGuidP);
            }
        }
    }

    for (auto& goDataPair : WorldPosition().getGameObjectsNear())
    {
        AsyncGuidPosition aGuidP(goDataPair);
        if (aGuidP.isValid())
        {
            aGuidP.FetchArea();
            aGuidP.FetchGameEvent();
            guidps[-((int32)aGuidP.GetEntry())].push_back(aGuidP);
        }
    }

    return guidps;
}

EntryTravelPurposeMap EntryTravelPurposeMapValue::Calculate()
{
    EntryQuestRelationMap relationMap = GAI_VALUE(EntryQuestRelationMap, "entry quest relation");
    EntryGuidps guidpMap = GAI_VALUE(EntryGuidps, "entry guidps");

    EntryTravelPurposeMap entryPurposeMap;

    std::vector<NPCFlags> allowedNpcFlags;

    allowedNpcFlags.push_back(UNIT_NPC_FLAG_INNKEEPER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_GOSSIP);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_QUESTGIVER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_FLIGHTMASTER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_BANKER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_AUCTIONEER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_STABLEMASTER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_PETITIONER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_TABARDDESIGNER);

    allowedNpcFlags.push_back(UNIT_NPC_FLAG_TRAINER);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_VENDOR);
    allowedNpcFlags.push_back(UNIT_NPC_FLAG_REPAIR);

    std::unordered_map<NPCFlags, TravelDestinationPurpose> npcPurposeMap =
        {
            {UNIT_NPC_FLAG_REPAIR,     TravelDestinationPurpose::Repair },
            {UNIT_NPC_FLAG_VENDOR,     TravelDestinationPurpose::Vendor },
            {UNIT_NPC_FLAG_TRAINER,    TravelDestinationPurpose::Trainer},
            {UNIT_NPC_FLAG_AUCTIONEER, TravelDestinationPurpose::AH     },
            {UNIT_NPC_FLAG_BANKER,     TravelDestinationPurpose::Bank   }
    };

    std::unordered_set<uint32> uniqueDungeonSpawnGroupBosses;
    if (auto spawnGroups = sObjectMgr.GetSpawnGroupContainer())
    {
        std::unordered_map<uint32, uint32> sgRefCount;
        std::unordered_map<uint32, bool> sgUniqueMinMax;
        std::unordered_map<uint32, size_t> sgGuidCount;

        for (auto const& [sgId, sg] : spawnGroups->spawnGroupMap)
        {
            if (sg.Type != SPAWN_GROUP_CREATURE || !sg.EnabledByDefault ||
                sg.WorldStateCondition || sg.WorldStateExpression || sg.DbGuids.empty())
                continue;

            CreatureData const* firstData = sObjectMgr.GetCreatureData(sg.DbGuids[0].DbGuid);
            if (!firstData)
                continue;

            MapEntry const* mapEntry = sMapStore.LookupEntry(firstData->mapid);
            if (!mapEntry || !mapEntry->IsDungeon())
                continue;

            for (SpawnGroupRandomEntry const& re : sg.RandomEntries)
            {
                if (!re.Entry)
                    continue;

                sgRefCount[re.Entry]++;
                bool const isUnique = (re.MinCount == 1 && re.MaxCount == 1);
                auto mmItr = sgUniqueMinMax.find(re.Entry);
                if (mmItr == sgUniqueMinMax.end())
                    sgUniqueMinMax[re.Entry] = isUnique;
                else
                    mmItr->second = mmItr->second && isUnique;

                sgGuidCount[re.Entry] = sg.DbGuids.size();
            }
        }

        for (auto const& [sgEntryId, refCnt] : sgRefCount)
        {
            if (refCnt != 1 || !sgUniqueMinMax[sgEntryId])
                continue;

            auto gItr = guidpMap.find(sgEntryId);
            if (gItr != guidpMap.end() && gItr->second.size() == sgGuidCount[sgEntryId])
                uniqueDungeonSpawnGroupBosses.insert(sgEntryId);
        }
    }

    for (uint32 entry = 0; entry < sCreatureStorage.GetMaxEntry(); ++entry)
    {
        CreatureInfo const* cInfo = sCreatureStorage.LookupEntry<CreatureInfo>(entry);

        if (!cInfo)
            continue;

        if (cInfo->ExtraFlags & CREATURE_EXTRA_FLAG_INVISIBLE)
            continue;

        DestinationPurose purpose = 0;

        if(relationMap.find(entry) != relationMap.end())
            for(auto& [questId, questFlag] : relationMap.at(entry))
                purpose |= questFlag;

        for (auto& flag : allowedNpcFlags)
        {
            if ((cInfo->NpcFlags & flag) != 0)
            {
                purpose |= (uint32)TravelDestinationPurpose::GenericRpg;
                break;
            }
        }

        for (auto& [flag, flagPurpose] : npcPurposeMap)
        {
            if ((cInfo->NpcFlags & flag) != 0)
            {
                purpose |= (uint32)flagPurpose;
            }
        }


        if (cInfo->MinLootGold > 0 ||
            (cInfo->MaxLevel >= 50 && cInfo->Rank == CREATURE_ELITE_NORMAL && cInfo->LootId > 0 && cInfo->NpcFlags == 0 &&
            (cInfo->CreatureType == CREATURE_TYPE_ELEMENTAL ||
             cInfo->CreatureType == CREATURE_TYPE_DEMON ||
             cInfo->CreatureType == CREATURE_TYPE_UNDEAD ||
             cInfo->CreatureType == CREATURE_TYPE_DRAGONKIN)) ||
            (cInfo->MaxLevel >= 10 && cInfo->Rank == CREATURE_ELITE_NORMAL && cInfo->LootId > 0 && cInfo->NpcFlags == 0 &&
             cInfo->CreatureType == CREATURE_TYPE_BEAST))
        {
            purpose |= (uint32)TravelDestinationPurpose::Grind;
        }
        else  //Added these specifically because dk start mobs drop no money but have sellable loot.
        {
            switch (entry)
            {
                case 28611: //Scarlet Captain           1
                case 28530: //Scarlet Commander         2
                case 28936: //Scarlet Commander         4
                case 29000: //Scarlet Commander Rodrick 4
                case 28529: //Scarlet Crusader          2
                case 28940: //Scarlet Crusader          4
                case 28609: //Scarlet Infantryman       1
                case 28610: //Scarlet Marksman          4
                case 28608: //Scarlet Medic             1
                case 28819: //Scarlet Miner             1
                case 28822: //Scarlet Miner             1
                case 28557: //Scarlet Peasant           1
                case 28594: //Scarlet Preacher          2
                case 28939: //Scarlet Preacher          4
                    purpose |= (uint32)TravelDestinationPurpose::Grind;
                    break;
            }
        }

        if (cInfo->Rank == CREATURE_ELITE_ELITE || cInfo->Rank == CREATURE_ELITE_RAREELITE || cInfo->Rank == CREATURE_ELITE_WORLDBOSS || cInfo->Rank == CREATURE_ELITE_RARE)
        {
            if (cInfo->Rank == 1)
            {
                // Named Classic dungeon bosses that have multiple static random-location spawn rows in `creature`
                // (Targorr the Dread, Dextren Ward in Stockade; Lorgus Jett in BFD).
                bool const isMultiSpawnNamedClassicBoss =
                    (entry == 1696 || entry == 1663 || entry == 12902);
                if (guidpMap[entry].size() == 1 || uniqueDungeonSpawnGroupBosses.count(entry) > 0 || isMultiSpawnNamedClassicBoss)
                    purpose |= (uint32)TravelDestinationPurpose::Boss;
            }
            else
                purpose |= (uint32)TravelDestinationPurpose::Boss;
        }

        if (entry == 15957) // Ouro Spawner (AQ40 -> spawns Ouro 15517)
            purpose |= (uint32)TravelDestinationPurpose::Boss;

        if (cInfo->SkinningLootId && cInfo->GetRequiredLootSkill() == SKILL_SKINNING)
        {
            purpose |= (uint32)TravelDestinationPurpose::GatherSkinning;
        }

        if (uint32 skillId = SkillIdToGatherEntry(entry))
        {
            if (skillId == SKILL_SKINNING)
                purpose |= (uint32)TravelDestinationPurpose::GatherSkinning;
            if (skillId == SKILL_MINING)
                purpose |= (uint32)TravelDestinationPurpose::GatherMining;
            if (skillId == SKILL_HERBALISM)
                purpose |= (uint32)TravelDestinationPurpose::GatherHerbalism;
        }

        if (purpose > 0)
            entryPurposeMap[entry] = purpose;
    }

    for (uint32 entry = 0; entry < sGOStorage.GetMaxEntry(); ++entry)
    {
        GameObjectInfo const* gInfo = ObjectMgr::GetGameObjectInfo(entry);

        if (!gInfo)
            continue;

        if (gInfo->ExtraFlags & CREATURE_EXTRA_FLAG_INVISIBLE)
            continue;

        uint32 purpose = 0;

        DestinationEntry goEntry = entry * -1;

        if (relationMap.find(goEntry) != relationMap.end())
            for (auto& [questId, questFlag] : relationMap.at(goEntry))
                purpose |= questFlag;

        if (gInfo->type == GAMEOBJECT_TYPE_MAILBOX)
        {
            purpose |= (uint32)TravelDestinationPurpose::Mail;
        }
        else if (gInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS && !gInfo->spellFocus.serverOnly)
        {
            switch (gInfo->spellFocus.focusId)
            {
                case 1: // Anvil
                case 3: // Forge
                case 4: // Cooking Fire
                    purpose |= (uint32)TravelDestinationPurpose::GenericRpg;
                    break;
                case 663: // Alchemy Lab
                case 883: // Moonwell
                    if (sPlayerbotAIConfig.endgameEconomyAndResistance)
                        purpose |= (uint32)TravelDestinationPurpose::GenericRpg;
                    break;
                default:
                    break;
            }
        }

        if (uint32 skillId = SkillIdToGatherEntry(goEntry))
        {
            if (skillId == SKILL_SKINNING)
                purpose |= (uint32)TravelDestinationPurpose::GatherSkinning;
            if (skillId == SKILL_MINING)
                purpose |= (uint32)TravelDestinationPurpose::GatherMining;
            if (skillId == SKILL_HERBALISM)
                purpose |= (uint32)TravelDestinationPurpose::GatherHerbalism;
        }

        if (entry == 180526) // Gong of Bethekk (Zul'Gurub -> summons High Priestess Arlokk 14515)
            purpose |= (uint32)TravelDestinationPurpose::Boss;

        if (entry == 181356) // Sapphiron Birth (Naxxramas -> summons Sapphiron 15989)
            purpose |= (uint32)TravelDestinationPurpose::Boss;

        if (purpose > 0)
            entryPurposeMap[goEntry] = purpose;
    }

    return entryPurposeMap;
}

uint32 EntryTravelPurposeMapValue::SkillIdToGatherEntry(int32 entry)
{
    if (entry > 0)
    {
        CreatureInfo const* cInfo = sCreatureStorage.LookupEntry<CreatureInfo>(entry);

        if (!cInfo->SkinningLootId)
            return 0;

        return cInfo->GetRequiredLootSkill();
    }
    else
    {
        GameObjectInfo const* gInfo = ObjectMgr::GetGameObjectInfo(entry * -1);

        if (uint32 lockId = gInfo->GetLockId())
        {
            LockEntry const* lockInfo = sLockStore.LookupEntry(lockId);
            if (lockInfo)
            {
                uint32 skillId = SKILL_NONE;

                for (int i = 0; i < 8; ++i)
                {
                    if (lockInfo->Type[i] != LOCK_KEY_SKILL)
                        continue;

                    if (SkillByLockType(LockType(lockInfo->Index[i])) == 0)
                        continue;

                    return SkillByLockType(LockType(lockInfo->Index[i]));
                }
            }
        }
    }

    return 0;
}

bool NeedTravelPurposeValue::Calculate()
{
    TravelDestinationPurpose purpose = TravelDestinationPurpose(stoi(getQualifier()));

    const std::map<TravelDestinationPurpose, SkillType> gatheringSkills =
    { {TravelDestinationPurpose::GatherFishing, SKILL_FISHING}
        , {TravelDestinationPurpose::GatherSkinning, SKILL_SKINNING}
        , {TravelDestinationPurpose::GatherMining, SKILL_MINING}
        , {TravelDestinationPurpose::GatherHerbalism, SKILL_HERBALISM}
    };

    const bool inDungeon = bot->IsInWorld() && bot->GetMap() && bot->GetMap()->IsDungeon();
    const bool capitalSoloOrLeader = sPlayerbotAIConfig.safeTravelAndGraduation &&
        !ai->HasRealPlayerMaster() &&
        (!bot->GetGroup() || ai->IsGroupLeader()) &&
        WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);

    auto isGroupCapitalErrandOnCooldown = [&](TravelDestinationPurpose errandPurpose, char const* cooldownKey) -> bool
    {
        bool const bankEligible = (errandPurpose == TravelDestinationPurpose::Bank &&
            sPlayerbotAIConfig.livingEconomyOverhaul &&
            !ai->HasRealPlayerMaster() &&
            (!bot->GetGroup() || ai->IsGroupLeader()) &&
            WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL));
        if (!capitalSoloOrLeader && !bankEligible)
            return false;

        if (TravelTarget* curTarget = AI_VALUE(TravelTarget*, "travel target"))
        {
            if (!curTarget->IsActive() &&
                curTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_PREPARE &&
                curTarget->GetDestination() &&
                curTarget->GetDestination()->GetPurpose() == errandPurpose &&
                curTarget->GetPosition() &&
                curTarget->GetPosition()->HasAreaFlag(AREA_FLAG_CAPITAL))
            {
                return true;
            }
        }

        time_t const lastErrand = AI_VALUE2_EXISTS(time_t, "manual time", cooldownKey, 0);
        time_t cooldownSec = 300;
        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            bot->GetLevel() < DEFAULT_MAX_LEVEL &&
            AI_VALUE(uint8, "bag space") < 85 &&
            AI_VALUE(bool, "can fight equal"))
        {
            cooldownSec = 900;
        }
        return lastErrand && (time(nullptr) - lastErrand) < cooldownSec;
    };

    SkillType skill;

    switch (purpose)
    {
    case TravelDestinationPurpose::Repair:
        if (!isGroupCapitalErrandOnCooldown(TravelDestinationPurpose::Repair, "last group capital repair"))
        {
            if (AI_VALUE2(bool, "group or", sPlayerbotAIConfig.safeTravelAndGraduation ? "should repair,can repair,following party,near leader" : "should repair,can repair,following party"))
                return true;
            if (sPlayerbotAIConfig.livingEconomyOverhaul && AI_VALUE2(bool, "group or", "not::can fight equal,can repair,following party"))
                return true;
            if (((!ai->HasRealPlayerMaster() && !bot->GetGroup()) || AI_VALUE2(bool, "has strategy", "free")) && AI_VALUE(bool, "should repair") && AI_VALUE(bool, "can repair"))
                return true;
        }
        break;
    case TravelDestinationPurpose::Vendor:
        if (!isGroupCapitalErrandOnCooldown(TravelDestinationPurpose::Vendor, "last group capital vendor"))
        {
            if (AI_VALUE2(bool, "group or", sPlayerbotAIConfig.safeTravelAndGraduation ? "should sell,can sell,following party,near leader" : "should sell,can sell,following party"))
                return true;
            if (((!ai->HasRealPlayerMaster() && !bot->GetGroup()) || AI_VALUE2(bool, "has strategy", "free")) && AI_VALUE(bool, "should sell") && AI_VALUE(bool, "can sell"))
                return true;
        }
        // Organic restock travel (ammo / sustenance / poisons) gated strictly by BotBudgetPlanner affordability + cooldown.
        if (!inDungeon && !bot->InBattleGround() && !ai->HasRealPlayerMaster() &&
            ai->HasStrategy("rpg vendor", BotState::BOT_STATE_NON_COMBAT) &&
            (!bot->GetGroup() || ai->IsGroupLeader() || AI_VALUE2(bool, "has strategy", "free")))
        {
            time_t const now = time(nullptr);
            time_t const lastRestockTrip = AI_VALUE2_EXISTS(time_t, "manual time", "last organic restock trip", 0);
            bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
            bool const isHunter = (bot->getClass() == CLASS_HUNTER);
            uint32 const ammoThreshold = (isHunter && inCapital) ? 400u : 150u;
            time_t const ammoCooldown = isHunter ? (inCapital ? 300 : 180) : 600;

            if (ChooseRpgTargetAction::NeedsAffordableAmmoRestock(ai, ammoThreshold) &&
                (!lastRestockTrip || (now - lastRestockTrip) >= ammoCooldown))
                return true;

            // Group leader: guide party to vendor if a nearby following Hunter member is critically low (< 100 ammo) and can afford restock.
            if (!sPlayerbotAIConfig.cheatFreeAmmo && bot->GetGroup() && ai->IsGroupLeader() &&
                (!lastRestockTrip || (now - lastRestockTrip) >= 300))
            {
                for (Group::MemberSlot const& slot : bot->GetGroup()->GetMemberSlots())
                {
                    if (slot.guid == bot->GetObjectGuid())
                        continue;
                    Player* member = sObjectMgr.GetPlayer(slot.guid);
                    if (!member || !member->IsInWorld() || member->getClass() != CLASS_HUNTER ||
                        member->GetMap() != bot->GetMap() ||
                        !member->IsWithinDistInMap(bot, sPlayerbotAIConfig.sightDistance))
                        continue;
                    PlayerbotAI* mAi = member->GetPlayerbotAI();
                    if (mAi && !mAi->HasRealPlayerMaster() &&
                        ChooseRpgTargetAction::NeedsAffordableAmmoRestock(mAi, 100u))
                        return true;
                }
            }

            if (AI_VALUE(uint8, "bag space") < 95 &&
                (!lastRestockTrip || (now - lastRestockTrip) >= 600))
            {
                if (ChooseRpgTargetAction::NeedsAffordableSustenanceRestock(ai) ||
                    ChooseRpgTargetAction::NeedsAffordablePoisonRestock(ai))
                    return true;
            }
        }
        break;
    case TravelDestinationPurpose::AH:
        if (!isGroupCapitalErrandOnCooldown(TravelDestinationPurpose::AH, "last group capital ah"))
        {
            if (AI_VALUE2(bool, "group or", sPlayerbotAIConfig.safeTravelAndGraduation ? "should ah sell,can ah sell,following party,near leader" : "should ah sell,can ah sell,following party"))
                return true;
            if (((!ai->HasRealPlayerMaster() && !bot->GetGroup()) || AI_VALUE2(bool, "has strategy", "free")) && AI_VALUE(bool, "should ah sell") && AI_VALUE(bool, "can ah sell"))
                return true;
        }
        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            !ai->HasRealPlayerMaster() &&
            (!bot->GetGroup() || ai->IsGroupLeader()) &&
            WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
            AI_VALUE(bool, "can ah buy") &&
            bot->GetMoney() >= (bot->GetLevel() >= 30 ? 20000u : 2000u)) // 2g at lvl 30+, 20s below
        {
            time_t lastShop = AI_VALUE2_EXISTS(time_t, "manual time", "last capital ah shop", 0);
            if (!lastShop || (time(nullptr) - lastShop) >= 1800)
                return true;
        }
        break;
    case TravelDestinationPurpose::Bank:
        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            !ai->HasRealPlayerMaster() &&
            (!bot->GetGroup() || ai->IsGroupLeader()) &&
            WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
            !(bot->GetLevel() < DEFAULT_MAX_LEVEL &&
              AI_VALUE(uint8, "bag space") < 85 &&
              AI_VALUE(bool, "can fight equal") &&
              isGroupCapitalErrandOnCooldown(TravelDestinationPurpose::Bank, "last group capital bank")) &&
            (AI_VALUE(bool, "should bank deposit") || AI_VALUE(bool, "should bank withdraw")))
            return true;
        break;
    case TravelDestinationPurpose::GatherFishing:
        if (inDungeon)
            return false;
        if (!AI_VALUE2(bool, "has strategy", "tfish"))
            return false;
    case TravelDestinationPurpose::GatherSkinning:
    case TravelDestinationPurpose::GatherMining:
    case TravelDestinationPurpose::GatherHerbalism:
        if (inDungeon)
            return false;
        if (purpose == TravelDestinationPurpose::GatherFishing &&
            !(sPlayerbotAIConfig.livingEconomyOverhaul ? AI_VALUE(bool, "can fish") : bot->HasItemCount(6256, 1)))
            return false;
        if (purpose == TravelDestinationPurpose::GatherMining && !bot->HasItemCount(2901, 1))
            return false;
        if (purpose == TravelDestinationPurpose::GatherSkinning && !bot->HasItemCount(7005, 1))
            return false;
        skill = gatheringSkills.at(purpose);
        if (bot->GetSkillValue(skill) < std::min(bot->GetSkillMax(skill), bot->GetSkillMaxForLevel(bot)))
        {
            return true;
        }

        // Under LivingEconomyOverhaul, let solo gatherers (Mining/Herbalism/Skinning at 30%, Fishing at 20%/45%)
        // continue gathering past level*5 up to their trained cap (e.g. Journeyman 150 / Expert 225) at a
        // moderated travel roll (see RequestTravelTargetAction::isAllowed) while still prioritizing leveling.
        // Also allow overworld small bot-only group leaders with Expert+ Fishing (max > 150) to gather
        // when quest-idle and free of LFM/raid commitments.
        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            bot->GetSkillValue(skill) > 0 &&
            bot->GetSkillValue(skill) < bot->GetSkillMax(skill) &&
            AI_VALUE(uint8, "bag space") < 80)
        {
            if (!bot->GetGroup())
                return true;

            if (purpose == TravelDestinationPurpose::GatherFishing &&
                IsEligibleSmallFishingGroupLeader(ai, bot) &&
                !NeedQuestObjectiveValue::HasIncompleteObjective(ai))
            {
                return true;
            }
        }

        if (bot->GetSkillValue(skill) >= 300 && !bot->GetGroup() && AI_VALUE(uint8, "bag space") < 80)
        {
            return true;
        }

        return false;
    case TravelDestinationPurpose::Boss:
        return AI_VALUE(bool, "can fight boss");
    case TravelDestinationPurpose::Mail:
        return AI_VALUE(bool, "can get mail") && AI_VALUE(bool, "should get mail");
    case TravelDestinationPurpose::Explore:
        if (inDungeon)
            return false;
        return ai->HasStrategy("explore", BotState::BOT_STATE_NON_COMBAT);
    case TravelDestinationPurpose::GenericRpg:
    {
        if (inDungeon)
            return false;
        uint32 rpgPhase = ai->GetFixedBotNumber(BotTypeNumber::RPG_PHASE_NUMBER, 60, 1);

        if (rpgPhase < 15) //Only last 45 minutes of the hour allow generic rpg.
            return false;

        return !AI_VALUE2(bool, "manual bool", "is travel refresh");
    }
    case TravelDestinationPurpose::Grind:
    {
        uint32 rpgPhase = ai->GetFixedBotNumber(BotTypeNumber::RPG_PHASE_NUMBER, 60, 1);

        if (rpgPhase > 45) //Only first 45 minutes of the hour allow generic grind.
            return false;

        return !AI_VALUE2(bool, "manual bool", "is travel refresh");
    }
    default:
        return false;
    }

    return false;
}

bool ShouldTravelNamedValue::ShouldTurnInBgMarks(PlayerbotAI* ai, bool checkCooldown)
{
    if (!sPlayerbotAIConfig.livingEconomyOverhaul || !ai)
        return false;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context || !bot->IsInWorld() || bot->GetGroup() || bot->InBattleGround())
        return false;

    if (!WorldPosition(bot).isOverworld() || !ai->AllowActivity(TRAVEL_ACTIVITY) || bot->GetLevel() < 10)
        return false;

    uint32 const wsgCnt = bot->GetItemCount(20558, false);
    uint32 const abCnt = bot->GetItemCount(20559, false);
    uint32 const avCnt = bot->GetItemCount(20560, false);
    if (wsgCnt < 3u && abCnt < 3u && avCnt < 3u)
        return false;

    bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
    if (!inCapital)
    {
        bool hasPendingMarkMail = false;
        time_t const curTime = time(nullptr);
        for (PlayerMails::iterator itr = bot->GetMailBegin(); itr != bot->GetMailEnd(); ++itr)
        {
            Mail* mail = *itr;
            if (!mail || mail->state == MAIL_STATE_DELETED || curTime < mail->deliver_time)
                continue;
            for (MailItemInfo const& info : mail->items)
            {
                if (info.item_template == 20558 || info.item_template == 20559 || info.item_template == 20560)
                {
                    hasPendingMarkMail = true;
                    break;
                }
            }
            if (hasPendingMarkMail)
                break;
        }

        if (wsgCnt < 12u && abCnt < 12u && avCnt < 12u && !hasPendingMarkMail)
            return false;

        if (checkCooldown)
        {
            bool alreadyHeading = false;
            if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
            {
                if (travelTarget->IsActive() && travelTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_COOLDOWN)
                {
                    for (std::string const& cond : travelTarget->GetConditions())
                    {
                        if (cond == "should travel named::bg mark turnin")
                        {
                            alreadyHeading = true;
                            break;
                        }
                    }
                }
            }

            if (!alreadyHeading)
            {
                time_t const lastTrip = AI_VALUE2_EXISTS(time_t, "manual time", "last bg mark turnin trip", 0);
                if (lastTrip && (time(nullptr) - lastTrip) < 1800)
                    return false;
            }
        }
    }

    uint32 const npcEntry = (bot->GetTeam() == ALLIANCE) ? 15351u : 15350u;
    QuestRelationsMapBounds const bounds[2] = {
        sObjectMgr.GetCreatureQuestRelationsMapBounds(npcEntry),
        sObjectMgr.GetCreatureQuestInvolvedRelationsMapBounds(npcEntry)
    };
    uint8 const freeSlots = AI_VALUE(uint8, "free quest log slots");

    auto requiresBgMark = [](Quest const* q) -> bool
    {
        for (uint8 i = 0; i < QUEST_OBJECTIVES_COUNT; ++i)
        {
            uint32 const id = q->ReqItemId[i];
            if (id == 20558 || id == 20559 || id == 20560)
                return true;
        }
        return false;
    };

    auto hasAllReqItems = [bot](Quest const* q) -> bool
    {
        for (uint8 i = 0; i < QUEST_OBJECTIVES_COUNT; ++i)
        {
            if (q->ReqItemId[i] && q->ReqItemCount[i])
            {
                if (bot->GetItemCount(q->ReqItemId[i], false) < q->ReqItemCount[i])
                    return false;
            }
        }
        return true;
    };

    for (QuestRelationsMapBounds const& b : bounds)
    {
        for (QuestRelationsMap::const_iterator itr = b.first; itr != b.second; ++itr)
        {
            uint32 const qId = itr->second;
            Quest const* q = sObjectMgr.GetQuestTemplate(qId);
            if (!q || !q->IsActive() || !requiresBgMark(q))
                continue;

            QuestStatus const status = bot->GetQuestStatus(qId);
            if (status == QUEST_STATUS_COMPLETE && (q->IsRepeatable() || !bot->GetQuestRewardStatus(qId)))
                return true;

            if (q->IsAutoComplete() && bot->CanTakeQuest(q, false) && bot->CanRewardQuest(q, false))
                return true;

            if (!q->IsRepeatable() && status == QUEST_STATUS_NONE && freeSlots > 0 &&
                bot->CanTakeQuest(q, false) && hasAllReqItems(q))
                return true;
        }
    }

    return false;
}

std::vector<int32> ShouldTravelNamedValue::GetEligiblePvpVendorEntries(PlayerbotAI* ai, bool stopAtFirst)
{
    std::vector<int32> result;
    if (!ai)
        return result;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld())
        return result;

    // Lowest WSG/Honor gear is lvl 18; never pull grouped or BG bots.
    if (bot->GetLevel() < 18 || bot->GetGroup() || bot->InBattleGround())
        return result;

    // Allow overworld continents plus Champions' Hall (449) / Hall of Legends (450)
    // so an active travel target does not lose its condition after stepping through the barracks portal.
    WorldPosition botPos(bot);
    if (!botPos.isOverworld() && botPos.getMapId() != 449 && botPos.getMapId() != 450)
        return result;

    const Team team = bot->GetTeam();
    if (team != ALLIANCE && team != HORDE)
        return result;
    const bool isAlliance = (team == ALLIANCE);

    // O(1) fast-path exit before touching AI values or scanning vendor item tables:
    // skip bots with no Rank 1+ highest Honor rank AND Neutral-or-lower standing with all 3 faction BG factions.
    const uint8 highestRank = bot->GetHonorHighestRankInfo().rank;
    const uint8 currentVisualRank = bot->GetHonorRankInfo().visualRank;

    const uint32 wsgFaction = isAlliance ? 890u : 889u; // Silverwing Sentinels / Warsong Outriders
    const uint32 abFaction  = isAlliance ? 509u : 510u; // The League of Arathor / The Defilers
    const uint32 avFaction  = isAlliance ? 730u : 729u; // Stormpike Guard / Frostwolf Clan

    const bool hasHonorRank = (highestRank >= 5); // Rank 1+ (Private / Scout)
    const bool hasWsgRep    = (bot->GetReputationRank(wsgFaction) >= REP_FRIENDLY);
    const bool hasAbRep     = (bot->GetReputationRank(abFaction)  >= REP_FRIENDLY);
    const bool hasAvRep     = (bot->GetReputationRank(avFaction)  >= REP_FRIENDLY);

    if (!hasHonorRank && !hasWsgRep && !hasAbRep && !hasAvRep)
        return result;

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return result;

    // Ensure the bot can actually trigger rpg buy on arrival (matches CanBuyMountValue / RpgBuyTrigger).
    if (!AI_VALUE(bool, "can buy"))
        return result;

    if (AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::gear) == 0)
        return result;

    // Build the small fixed list of faction PvP vendors this bot is permitted to visit.
    // Champions' Hall (449) & Hall of Legends (450) require CURRENT visualRank >= ENTER_HALL_RANK (6).
    const uint32 level = bot->GetLevel();
    const bool canEnterHall = (currentVisualRank >= ENTER_HALL_RANK);

    std::vector<int32> candidateVendors;
    candidateVendors.reserve(7);

    if (isAlliance)
    {
        if (hasHonorRank)
            candidateVendors.push_back(12805); // Officer Areyn (Stormwind, map 0, R1-5)

        if (canEnterHall)
        {
            candidateVendors.push_back(12781); // Master Sergeant Biggins (Champions' Hall, map 449, R6/9)
            if (highestRank >= 11 && level >= 58)
                candidateVendors.push_back(12777); // Captain Dirgehammer (Champions' Hall, map 449, R7-13 Armor)
            if (highestRank >= 18 && level >= 60)
                candidateVendors.push_back(12782); // Captain O'Neal (Champions' Hall, map 449, R14 Weapons)
        }

        if (hasWsgRep)
            candidateVendors.push_back(14753); // Illiyana Moonblaze (Ashenvale, map 1, WSG)
        if (hasAbRep && level >= 28)
            candidateVendors.push_back(15127); // Samuel Hawke (Arathi Highlands, map 0, AB)
        if (hasAvRep)
            candidateVendors.push_back(13217); // Thanthaldis Snowgleam (Alterac Mountains, map 0, AV overworld; never 13216 in BG map 30)
    }
    else
    {
        if (hasHonorRank)
            candidateVendors.push_back(12799); // Sergeant Ba'sha (Orgrimmar, map 1, R1-5)

        if (canEnterHall)
        {
            candidateVendors.push_back(12793); // Brave Stonehide (Hall of Legends, map 450, R6/9)
            if (highestRank >= 11 && level >= 58)
                candidateVendors.push_back(12792); // Lady Palanseer (Hall of Legends, map 450, R7-13 Armor)
            if (highestRank >= 18 && level >= 60)
                candidateVendors.push_back(14581); // Sergeant Thunderhorn (Hall of Legends, map 450, R14 Weapons)
        }

        if (hasWsgRep)
            candidateVendors.push_back(14754); // Kelm Hargunth (The Barrens, map 1, WSG)
        if (hasAbRep && level >= 28)
            candidateVendors.push_back(15126); // Rutherford Twing (Arathi Highlands, map 0, AB)
        if (hasAvRep)
            candidateVendors.push_back(13219); // Jekyll Flandring (Alterac Mountains, map 0, AV overworld; never 13218 in BG map 30)
    }

    if (candidateVendors.empty())
        return result;

    // Filter out recently RPG-ignored vendors and vendors that are unreachable or above safe area level
    // BEFORE scanning vendor items, matching sTravelMgr.GetPartitions (10,000 yd cap) to avoid travel thrashing.
    constexpr float kMaxPvpVendorDist = 10000.0f;
    std::set<ObjectGuid>& ignoreList = AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target");
    PlayerTravelInfo travelInfo(bot);

    for (int32 vendorEntry : candidateVendors)
    {
        bool ignored = false;
        for (ObjectGuid const& guid : ignoreList)
        {
            if (guid.IsCreature() && static_cast<int32>(guid.GetEntry()) == vendorEntry)
            {
                ignored = true;
                break;
            }
        }
        if (ignored)
            continue;

        DestinationList dests = sTravelMgr.GetDestinations(travelInfo, (uint32)TravelDestinationPurpose::Vendor, { vendorEntry }, true, kMaxPvpVendorDist);
        bool reachable = false;
        for (TravelDestination* dest : dests)
        {
            for (WorldPosition* point : dest->GetPoints())
            {
                if (!point || !World::IsMapUnlockedByContentPhase(point->getMapId()))
                    continue;
                if (!TravelMgr::IsLocationLevelValid(*point, travelInfo))
                    continue;
                if (point->distance(botPos) <= kMaxPvpVendorDist)
                {
                    reachable = true;
                    break;
                }
            }
            if (reachable)
                break;
        }
        if (!reachable)
            continue;

        if (!VendorHasUsefulItemValue::HasUsefulEquipUpgrade(ai, static_cast<uint32>(vendorEntry)))
            continue;

        result.push_back(vendorEntry);
        if (stopAtFirst)
            return result;
    }

    return result;
}

bool ShouldTravelNamedValue::Calculate()
{
    std::string name = getQualifier();

    WorldPosition botPos(bot);

    if (name == "city")
    {
        if (sPlayerbotAIConfig.safeTravelAndGraduation && bot->GetGroup())
            return false;

        if (sPlayerbotAIConfig.safeTravelAndGraduation &&
            bot->GetLevel() < DEFAULT_MAX_LEVEL &&
            NeedQuestObjectiveValue::HasIncompleteObjective(ai))
            return false;

        if (bot->GetLevel() <= 5)
            return false;

        if (!botPos.isOverworld())
            return false;

        uint32 rpgPhase = ai->GetFixedBotNumber(BotTypeNumber::RPG_PHASE_NUMBER, 60, 1);

        if (rpgPhase > 20) //Only first 20 minutes of the hour allow generic city pvp without reason.
            return false;

        if (AI_VALUE2(bool, "manual bool", "is travel refresh"))
            return false;

        return true;
    }
    else if (name == "pvp")
    {
        if (!sPlayerbotAIConfig.worldPvpEnabled)
            return false;

        if (bot->GetGroup() || bot->InBattleGround())
            return false;

        if (bot->GetLevel() < sPlayerbotAIConfig.worldPvpMinLevel)
            return false;

        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            (!AI_VALUE(bool, "can fight equal") || AI_VALUE(uint8, "durability") < 40))
            return false;

        int32 rpgStyle = AI_VALUE2(int32, "manual saved int", "rpg style override");

        if (rpgStyle < 0)
            rpgStyle = ai->GetFixedBotNumber(BotTypeNumber::RPG_STYLE_NUMBER, 100);

        if ((uint32)rpgStyle >= sPlayerbotAIConfig.worldPvpChance) //Only WorldPvp.Chance % of the bots like to go to world-pvp.
            return false;

        uint32 rpgPhase = ai->GetFixedBotNumber(BotTypeNumber::RPG_PHASE_NUMBER, 60, 1);

        if (rpgPhase >= sPlayerbotAIConfig.worldPvpWindowMinutes) //Only the first WorldPvp.WindowMinutes of the (per-bot) hour allow world pvp.
            return false;

        if (!botPos.isOverworld())
            return false;

        uint32 targetAreaId = 0;
        std::string targetName;
        if (!ChooseTravelTargetAction::GetWorldPvpTarget(bot, targetAreaId, targetName))
            return false;

        return true;
    }
    else if (name == "pvp defense")
    {
        if (!sPlayerbotAIConfig.worldPvpDefenseEnabled)
            return false;

        // Never pull bots out of groups (incl. dungeon/raid groups) or battlegrounds.
        if (bot->GetGroup() || bot->InBattleGround())
            return false;

        if (!botPos.isOverworld())
            return false;

        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            (!AI_VALUE(bool, "can fight equal") || AI_VALUE(uint8, "durability") < 40))
            return false;

        uint32 areaId = 0;
        std::string location;
        return sRandomPlayerbotMgr.GetWorldPvpDefenseOrder(bot->GetObjectGuid().GetCounter(), areaId, location);
    }
    else if (name == "dungeon lfm")
    {
        if (!sPlayerbotAIConfig.capitalDungeonLfmEnabled)
            return false;

        if (ai->HasRealPlayerMaster() || bot->InBattleGround() || AI_VALUE(bool, "in dungeon"))
            return false;

        Group* group = bot->GetGroup();
        if (!group || !group->IsLeader(bot->GetObjectGuid()) || group->GetMembersCount() < 4)
            return false;

        if (!AI_VALUE2(bool, "group and", "can fight equal") ||
            !AI_VALUE2(bool, "group and", "following party"))
            return false;

        uint32 dungeonMapId = 0;
        std::string dungeonName;
        return sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().GetActiveDungeonOrder(bot->GetGUIDLow(), dungeonMapId, dungeonName);
    }
    else if (name == "raid lfm")
    {
        if (!sPlayerbotAIConfig.capitalRaidLfmEnabled)
            return false;

        if (ai->HasRealPlayerMaster() || bot->InBattleGround() || (bot->GetMap() && bot->GetMap()->IsRaid()))
            return false;

        Group* group = bot->GetGroup();
        if (!group || !group->IsLeader(bot->GetObjectGuid()) || !group->IsRaidGroup())
            return false;

        if (!AI_VALUE(bool, "can fight equal"))
            return false;

        uint32 raidMapId = 0;
        std::string raidName;
        if (!sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetActiveRaidOrder(bot->GetGUIDLow(), raidMapId, raidName))
            return false;

        return group->GetMembersCount() >= sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetMinZoneInForMap(raidMapId);
    }
    else if (name == "guild meeting")
    {
        if (!bot->GetGuildId())
            return false;

        Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
        if (!guild)
            return false;

        std::string motd = guild->GetMOTD();
        if (motd.empty()) 
            return false;

        // Parse guild MOTD for the meeting time.
        // Meeting: <location> <start time> <end time>
        auto pos = motd.find("Meeting:");
        if (pos == std::string::npos)
            return false;

        std::string body = motd.substr(pos + 8);
        std::vector<std::string> tokens;
        { std::istringstream iss(body); std::string t; while (iss >> t) tokens.push_back(t); }
        if (tokens.size() < 3)
            return false;

        auto parseTime = [](const std::string& tok, int& h, int& m) -> bool {
            auto colon = tok.find(':');
            if (colon == std::string::npos) return false;
            h = std::stoi(tok.substr(0, colon));
            std::string rest = tok.substr(colon + 1);
            std::string digits, suffix;
            for (char c : rest) { if (std::isdigit(c)) digits += c; else suffix += (char)toupper(c); }
            m = std::stoi(digits);
            if (h < 0 || h > 23 || m < 0 || m > 59) return false;
            if (suffix == "PM" && h != 12) h += 12;
            if (suffix == "AM" && h == 12) h = 0;
            return true;
        };

        int sh, sm, eh, em;
        if (!parseTime(tokens[tokens.size() - 2], sh, sm)) return false;
        if (!parseTime(tokens[tokens.size() - 1], eh, em)) return false;

        time_t now = time(nullptr);
        tm local = *localtime(&now);
        tm startTm = local; startTm.tm_hour = sh; startTm.tm_min = sm; startTm.tm_sec = 0;
        tm endTm = local;   endTm.tm_hour = eh;   endTm.tm_min = em;   endTm.tm_sec = 0;
        time_t start = mktime(&startTm);
        time_t end = mktime(&endTm);
        if (end < start) end += 24 * 3600;

        return (now >= start - 30 * 60) && (now <= end);
    }
    else if (name == "guild order")
    {
        return AI_VALUE(bool, "has guild travel order");
    }
    else if (name == "reagent vendor")
    {
        return AI_VALUE(bool, "needs profession reagents");
    }
    else if (name == "skill book vendor")
    {
        return !NeedsProfessionReagentsValue::GetNeededSecondarySkillBooks(ai, true).empty();
    }
    else if (name == "bg mark turnin")
    {
        return ShouldTurnInBgMarks(ai, true);
    }
    else if (name == "pvp vendor")
    {
        return !GetEligiblePvpVendorEntries(ai, true).empty();
    }
    else if (name == "craft station")
    {
        if (!sPlayerbotAIConfig.livingEconomyOverhaul && !sPlayerbotAIConfig.endgameEconomyAndResistance)
            return false;

        if (!ai->AllowActivity(TRAVEL_ACTIVITY))
            return false;

        if (!botPos.isOverworld() || bot->GetGroup() || bot->InBattleGround())
            return false;

        bool const inCapital = botPos.HasAreaFlag(AREA_FLAG_CAPITAL);
        bool alreadyHeadingToCraftStation = false;
        if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
        {
            if (travelTarget->IsActive() && travelTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_COOLDOWN)
            {
                for (std::string const& cond : travelTarget->GetConditions())
                {
                    if (cond == "should travel named::craft station")
                    {
                        alreadyHeadingToCraftStation = true;
                        break;
                    }
                }
            }
        }

        if (!inCapital && !alreadyHeadingToCraftStation)
        {
            time_t const lastVisit = AI_VALUE2_EXISTS(time_t, "manual time", "last craft station visit", 0);
            if (lastVisit && (time(nullptr) - lastVisit) < 900)
                return false;
        }

        return CraftSpellsValue::GetNeededSpellFocus(ai, inCapital || alreadyHeadingToCraftStation) != 0;
    }
    else if (name == "mount")
    {
        if (AI_VALUE(bool, "can buy mount"))
            return true;

        return false;
    }
    else if (name.find("trainer") == 0)
    {
        if ((name == "trainer trade" || name == "trainer class") && sPlayerbotAIConfig.livingEconomyOverhaul)
        {
            TrainerType const type = (name == "trainer trade") ? TRAINER_TYPE_TRADESKILLS : TRAINER_TYPE_CLASS;
            NeedMoneyFor const budget = (name == "trainer trade") ? NeedMoneyFor::skilltraining : NeedMoneyFor::spells;
            std::vector<TrainerSpell const*> trainableSpells = AI_VALUE2(std::vector<TrainerSpell const*>, "trainable spells", type);
            if (trainableSpells.empty())
                return false;

            uint32 const freeMoney = AI_VALUE2(uint32, "free money for", (uint32)budget);
            bool const inCapital = botPos.HasAreaFlag(AREA_FLAG_CAPITAL);
            if (inCapital)
            {
                bool alreadyHeading = false;
                if (bot->GetLevel() < DEFAULT_MAX_LEVEL)
                {
                    std::string const expectedCond = (name == "trainer class")
                        ? "should travel named::trainer class"
                        : "should travel named::trainer trade";
                    TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
                    bool hasExpectedCond = false;
                    if (travelTarget)
                    {
                        for (std::string const& cond : travelTarget->GetConditions())
                        {
                            if (cond == expectedCond)
                            {
                                hasExpectedCond = true;
                                break;
                            }
                        }

                        if (hasExpectedCond && travelTarget->IsActive() && travelTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_COOLDOWN)
                            alreadyHeading = true;
                    }

                    if (!alreadyHeading)
                    {
                        if (hasExpectedCond &&
                            ((!travelTarget->IsActive() && travelTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_PREPARE) ||
                             travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_COOLDOWN) &&
                            travelTarget->GetPosition() &&
                            travelTarget->GetPosition()->HasAreaFlag(AREA_FLAG_CAPITAL))
                        {
                            return false;
                        }

                        char const* cooldownKey = (name == "trainer class")
                            ? "last capital class trainer"
                            : "last capital trade trainer";
                        time_t const lastCapTrain = AI_VALUE2_EXISTS(time_t, "manual time", cooldownKey, 0);
                        if (lastCapTrain && (time(nullptr) - lastCapTrain) < 900)
                            return false;
                    }
                }

                if (!alreadyHeading &&
                    name == "trainer trade" &&
                    bot->GetLevel() < DEFAULT_MAX_LEVEL &&
                    NeedQuestObjectiveValue::HasIncompleteObjective(ai))
                {
                    std::unordered_map<uint32, std::vector<uint32>> costsBySkill;
                    for (TrainerSpell const* tSpell : trainableSpells)
                    {
                        if (!tSpell || tSpell->reqSkill == 0 || tSpell->spellCost > freeMoney)
                            continue;

                        uint32 const learnedSpellId = tSpell->learnedSpell;
                        uint16 const skillId = static_cast<uint16>(tSpell->reqSkill);
                        if (!bot->HasSkill(skillId))
                            continue;

                        uint16 const cur = bot->GetSkillValuePure(skillId);
                        uint16 const mx = bot->GetSkillMaxPure(skillId);
                        if (learnedSpellId && SpellMgr::IsProfessionSpell(learnedSpellId) && mx > 0 && cur >= mx && mx < 300)
                            return true;

                        SkillLineEntry const* sl = sSkillLineStore.LookupEntry(skillId);
                        if (!sl || sl->categoryId != SKILL_CATEGORY_PROFESSION)
                            continue;

                        costsBySkill[skillId].push_back(tSpell->spellCost);
                    }

                    for (auto& [skillId, costs] : costsBySkill)
                    {
                        if (costs.size() < 2u)
                            continue;

                        std::sort(costs.begin(), costs.end());
                        uint32 remaining = freeMoney;
                        uint32 affordableCount = 0u;
                        for (uint32 cost : costs)
                        {
                            if (cost > remaining)
                                break;
                            remaining -= cost;
                            ++affordableCount;
                            if (affordableCount >= 2u)
                                return true;
                        }
                    }

                    return false;
                }

                // Already in a capital (zero travel cost): train anything affordable incrementally.
                bool foundSpell = false;
                uint32 minCost = 0;
                for (TrainerSpell const* tSpell : trainableSpells)
                {
                    if (!tSpell)
                        continue;

                    if (!foundSpell || tSpell->spellCost < minCost)
                    {
                        minCost = tSpell->spellCost;
                        foundSpell = true;
                    }
                }

                return foundSpell && minCost <= freeMoney;
            }

            if (name == "trainer class")
            {
                // Outside capitals, batch class-spell trips: travel only when able to train
                // at least 3 spells or clear the entire pending class-spell backlog.
                std::vector<uint32> costs;
                costs.reserve(trainableSpells.size());
                uint64 totalCost = 0;
                for (TrainerSpell const* tSpell : trainableSpells)
                {
                    if (!tSpell)
                        continue;

                    costs.push_back(tSpell->spellCost);
                    totalCost += tSpell->spellCost;
                }

                if (costs.empty())
                    return false;

                if (totalCost <= freeMoney)
                    return true;

                std::sort(costs.begin(), costs.end());
                uint32 remaining = freeMoney;
                uint32 affordableCount = 0;
                for (uint32 cost : costs)
                {
                    if (cost > remaining)
                        break;

                    remaining -= cost;
                    ++affordableCount;
                    if (affordableCount >= 3)
                        return true;
                }

                return false;
            }

            // Outside capitals, always pull open-world bots immediately for affordable
            // Journeyman/Expert/Artisan rank-up spells unlocking a hard-capped owned profession
            // (75/75, 150/150, 225/225).
            for (TrainerSpell const* tSpell : trainableSpells)
            {
                if (!tSpell || tSpell->reqSkill == 0 || tSpell->spellCost > freeMoney)
                    continue;

                uint32 const learnedSpellId = tSpell->learnedSpell;
                if (!learnedSpellId || !SpellMgr::IsProfessionSpell(learnedSpellId))
                    continue;

                uint16 const skillId = static_cast<uint16>(tSpell->reqSkill);
                uint16 const cur = bot->GetSkillValuePure(skillId);
                uint16 const mx = bot->GetSkillMaxPure(skillId);
                if (mx > 0 && cur >= mx && mx < 300)
                    return true;
            }

            // For non-capped owned primary professions, allow throttled (30-min) open-world recipe
            // training for solo overworld bots when stalled (zero Orange/Yellow known recipes while
            // an Orange/Yellow recipe is trainable), missing Arclight Spanner recipe, or holding a
            // >= 3 affordable recipe backlog for a single primary profession.
            if (!bot->GetGroup() && !bot->InBattleGround() && botPos.isOverworld())
            {
                time_t const lastRecipeTrip = AI_VALUE2_EXISTS(time_t, "manual time", "last openworld trade recipe trip", 0);
                if (!lastRecipeTrip || (time(nullptr) - lastRecipeTrip) >= 1800)
                {
                    auto isCraftingSkill = [](uint32 sk) -> bool
                    {
                        switch (sk)
                        {
                            case SKILL_ALCHEMY:
                            case SKILL_BLACKSMITHING:
                            case SKILL_ENCHANTING:
                            case SKILL_ENGINEERING:
                            case SKILL_LEATHERWORKING:
                            case SKILL_TAILORING:
                                return true;
                            default:
                                return false;
                        }
                    };

                    std::unordered_map<uint32, uint8> bestKnownColor;
                    auto recordKnownColor = [&](uint32 sid)
                    {
                        uint8 const col = ShouldCraftSpellValue::GetSpellSkillUpColor(sid, bot);
                        if (col == 0u)
                            return;
                        SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(sid);
                        for (auto itr = bounds.first; itr != bounds.second; ++itr)
                        {
                            if (!itr->second || !isCraftingSkill(itr->second->skillId))
                                continue;
                            uint8& curBest = bestKnownColor[itr->second->skillId];
                            if (col > curBest)
                                curBest = col;
                        }
                    };

                    for (uint32 sid : AI_VALUE(std::vector<uint32>, "craft spells"))
                        recordKnownColor(sid);
                    if (ai->HasSkill(SKILL_ENCHANTING))
                    {
                        for (uint32 sid : AI_VALUE(std::vector<uint32>, "enchant spells"))
                            recordKnownColor(sid);
                    }

                    std::unordered_map<uint32, std::vector<uint32>> costsBySkill;
                    for (TrainerSpell const* tSpell : trainableSpells)
                    {
                        if (!tSpell || tSpell->reqSkill == 0 || tSpell->spellCost > freeMoney)
                            continue;

                        uint32 const skillId = tSpell->reqSkill;
                        if (!bot->HasSkill(skillId))
                            continue;

                        SkillLineEntry const* sl = sSkillLineStore.LookupEntry(skillId);
                        if (!sl || sl->categoryId != SKILL_CATEGORY_PROFESSION)
                            continue;

                        uint32 learnedSpellId = tSpell->learnedSpell ? tSpell->learnedSpell : tSpell->spell;
                        if (SpellEntry const* teachInfo = sServerFacade.LookupSpellInfo(tSpell->spell))
                        {
                            for (int j = 0; j < MAX_EFFECT_INDEX; ++j)
                            {
                                if (teachInfo->Effect[j] == SPELL_EFFECT_LEARN_SPELL && teachInfo->EffectTriggerSpell[j])
                                {
                                    learnedSpellId = teachInfo->EffectTriggerSpell[j];
                                    break;
                                }
                            }
                        }

                        if (learnedSpellId == 7430 && !bot->HasItemCount(6219, 1)) // Arclight Spanner recipe
                            return true;

                        // Mining smelt milestones (Tin, Bronze, Iron, Steel, Mithril, Thorium).
                        if (learnedSpellId == 3304 || learnedSpellId == 2659 ||
                            learnedSpellId == 3307 || learnedSpellId == 3569 ||
                            learnedSpellId == 10097 || learnedSpellId == 16153)
                            return true;

                        if (isCraftingSkill(skillId))
                        {
                            uint8 const knownCol = bestKnownColor.count(skillId) ? bestKnownColor[skillId] : 0u;
                            uint8 const trainCol = learnedSpellId
                                ? ShouldCraftSpellValue::GetSpellSkillUpColor(learnedSpellId, bot)
                                : 0u;
                            if ((knownCol < 2u && trainCol >= 2u) || (knownCol < 3u && trainCol >= 3u))
                                return true;
                        }

                        costsBySkill[skillId].push_back(tSpell->spellCost);
                    }

                    for (auto& [skillId, costs] : costsBySkill)
                    {
                        if (costs.size() < 2u)
                            continue;

                        std::sort(costs.begin(), costs.end());
                        uint32 remaining = freeMoney;
                        uint32 affordableCount = 0u;
                        for (uint32 cost : costs)
                        {
                            if (cost > remaining)
                                break;
                            remaining -= cost;
                            ++affordableCount;
                            if (affordableCount >= 2u)
                                return true;
                        }
                    }
                }
            }

            return false;
        }

        TrainerType trainerType = TRAINER_TYPE_CLASS;
        NeedMoneyFor budgetType = NeedMoneyFor::spells;

        if (name == "trainer mount")
        {
            trainerType = TRAINER_TYPE_MOUNTS;
            budgetType = NeedMoneyFor::mount; //Only train mounts when you can actually buy mount
        }
        if (name == "trainer trade")
        {
            trainerType = TRAINER_TYPE_TRADESKILLS;
            budgetType = NeedMoneyFor::skilltraining;
        }
        if (name == "trainer pet")
        {
            trainerType = TRAINER_TYPE_PETS;
            budgetType = NeedMoneyFor::anything;
        }

        if (AI_VALUE2(uint32, "train cost", trainerType) == 0) //Has nothing to train
            return false;

        if (name == "trainer mount" && AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount) == 0)
            return false;

        if (!AI_VALUE2(bool, "has all money for", (uint32)budgetType))
            return false;

        return true;
    }
    else if (name == "living crowd" || name == "dock crowd")
    {
        return sPlayerbotAIConfig.llmReactiveChat && !bot->GetGroup() && !bot->InBattleGround() &&
            !ai->HasRealPlayerMaster() && sRandomPlayerbotMgr.HasLivingWorldOrder(bot->GetGUIDLow());
    }
    else if (name == "world event")
    {
        return sPlayerbotAIConfig.worldEventsEnabled && !bot->GetGroup() && !bot->InBattleGround() &&
            !ai->HasRealPlayerMaster() && sRandomPlayerbotMgr.HasWorldEventOrder(bot->GetGUIDLow());
    }
    else if (name == "duel gate")
    {
        return sPlayerbotAIConfig.capitalGateDuelsEnabled && !bot->GetGroup() && !bot->InBattleGround() &&
            !ai->HasRealPlayerMaster() && sRandomPlayerbotMgr.HasCapitalGateDuelOrder(bot->GetGUIDLow());
    }

    return false;
}

bool TravelTargetActiveValue::Calculate() 
{
    return AI_VALUE(TravelTarget*, "travel target")->IsActive();
};

bool TravelTargetReadyValue::Calculate()
{
    return AI_VALUE(TravelTarget*, "leader travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_READY;
};

bool TravelTargetTravelingValue::Calculate()
{
    return AI_VALUE(TravelTarget*, "leader travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL;
};

bool TravelTargetWorkingValue::Calculate()
{
    return AI_VALUE(TravelTarget*, "leader travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK;
};

bool QuestStageActiveValue::Calculate()
{
    uint32 questId = getMultiQualifierInt(getQualifier(), 0, ",");
    TravelDestinationPurpose purpose = (TravelDestinationPurpose)getMultiQualifierInt(getQualifier(), 1, ",");

    uint32 objective = 0;

    switch (purpose)
    {
    case TravelDestinationPurpose::QuestGiver:
        if (bot->HasQuest(questId))
            return false;
        break;
    case TravelDestinationPurpose::QuestTaker:
        if (!bot->CanCompleteQuest(questId))
            return false;
        break;
    case TravelDestinationPurpose::QuestObjective1:
        objective = 1;
        break;
    case TravelDestinationPurpose::QuestObjective2:
        objective = 2;
        break;
    case TravelDestinationPurpose::QuestObjective3:
        objective = 3;
        break;
    case TravelDestinationPurpose::QuestObjective4:
        objective = 4;
        break;
    }

    if(objective)
        if (!AI_VALUE2(bool, "need quest objective", "{" + std::to_string(questId) + "," + std::to_string(objective - 1) + "}"))
            return false;

    return true;
}