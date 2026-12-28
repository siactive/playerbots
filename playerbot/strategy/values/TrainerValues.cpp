
#include "playerbot/playerbot.h"
#include "TrainerValues.h"
#include "BudgetValues.h"
#include "SharedValueContext.h"
#include "playerbot/PlayerbotHelpMgr.h"
#include "playerbot/strategy/actions/TrainerAction.h"

using namespace ai;


trainableSpellMap* TrainableSpellMapValue::Calculate()
{
    trainableSpellMap* spellMap = new trainableSpellMap;

    //           template, trainer
    std::unordered_map <uint32, std::vector<CreatureInfo const*>> trainerTemplateIds;

    //Select all trainer lists and their trainers.
    for (uint32 id = 0; id < sCreatureStorage.GetMaxEntry(); ++id)
    {
        CreatureInfo const* creatureInfo = sCreatureStorage.LookupEntry<CreatureInfo>(id);
        if (!creatureInfo)
            continue;

        if (!creatureInfo->TrainerType && !creatureInfo->TrainerClass)
            continue;

        if(creatureInfo->TrainerTemplateId)
            trainerTemplateIds[creatureInfo->TrainerTemplateId].push_back(creatureInfo);
        else
            trainerTemplateIds[id].push_back(creatureInfo);
    }

    for (auto& [templateOrEntryId, trainers] : trainerTemplateIds)
    {
        TrainerSpellData const* trainer_spells = sObjectMgr.GetNpcTrainerTemplateSpells(templateOrEntryId);
        if (!trainer_spells)
            trainer_spells = sObjectMgr.GetNpcTrainerSpells(templateOrEntryId);

        if (!trainer_spells)
            continue;

        CreatureInfo const* firstTrainer = trainers.front();

        TrainerType trainerType = (TrainerType)firstTrainer->TrainerType;

        uint32 spellRequirement = 0;
        if (trainerType == TRAINER_TYPE_CLASS || trainerType == TRAINER_TYPE_PETS)
            spellRequirement = firstTrainer->TrainerClass;
        else if (trainerType == TRAINER_TYPE_MOUNTS)
            spellRequirement = firstTrainer->TrainerRace;

        for (auto& [id, trainerSpell] : trainer_spells->spellList)
        {
            uint32 reqValue = spellRequirement;
            if (trainerType == TRAINER_TYPE_TRADESKILLS)
            {
                if (trainerSpell.reqSkill)
                    reqValue = trainerSpell.reqSkill;
                else
                {
#ifdef MANGOSBOT_ZERO
                    uint32 targetSpellId = trainerSpell.learnedSpell;
#else
                    uint32 targetSpellId = trainerSpell.learnedSpell[0];
#endif
                    SpellEntry const* spell = targetSpellId ? sSpellTemplate.LookupEntry<SpellEntry>(targetSpellId) : nullptr;
                    if (!spell)
                    {
                        if (SpellEntry const* castSpell = sSpellTemplate.LookupEntry<SpellEntry>(trainerSpell.spell))
                        {
                            for (int32 eff = EFFECT_INDEX_0; eff <= EFFECT_INDEX_2; ++eff)
                            {
                                if (castSpell->Effect[eff] == SPELL_EFFECT_LEARN_SPELL && castSpell->EffectTriggerSpell[eff])
                                {
                                    spell = sSpellTemplate.LookupEntry<SpellEntry>(castSpell->EffectTriggerSpell[eff]);
                                    if (spell)
                                        break;
                                }
                            }
                        }
                    }

                    reqValue = spell ? spell->EffectMiscValue[1] : 0;
                }
            }

            const TrainerSpell* sameTrainerSpell = &trainerSpell;
            for (auto& [otherTrainerSpell, trainers] : (*spellMap)[trainerType][reqValue])
            {
                if (otherTrainerSpell->spell != trainerSpell.spell)
                    continue;

                if (otherTrainerSpell->spellCost != trainerSpell.spellCost)
                    continue;

                if (otherTrainerSpell->reqSkill != trainerSpell.reqSkill)
                    continue;

                if (otherTrainerSpell->reqSkillValue != trainerSpell.reqSkillValue)
                    continue;

                if (otherTrainerSpell->reqLevel != trainerSpell.reqLevel)
                    continue;

#ifndef MANGOSBOT_TWO
                if (otherTrainerSpell->learnedSpell != trainerSpell.learnedSpell)
#else
                if (otherTrainerSpell->learnedSpell[0] != trainerSpell.learnedSpell[0])
#endif
                    continue;

                if (otherTrainerSpell->conditionId != trainerSpell.conditionId)
                    continue;

                sameTrainerSpell = otherTrainerSpell;
                break;
            }

            for (auto& trainer : trainers)
                (*spellMap)[trainerType][reqValue][sameTrainerSpell].push_back(trainer->Entry);
        }
    }

    return spellMap;
}

std::vector<TrainerSpell const*> TrainableSpellsValue::Calculate()
{
    std::vector<TrainerSpell const*> trainableSpells;

    int8 qualifierType = getQualifier().empty() ? -1 : stoi(getQualifier());

    trainableSpellMap* spellMap = GAI_VALUE(trainableSpellMap*, "trainable spell map");

    for (auto& [trainerType, spellReqList] : *spellMap)
    {
        if (trainerType >= 0 && trainerType != qualifierType)
            continue;

        for (auto& [requirement, trainerSpellList] : spellReqList)
        {
            if (trainerType == TRAINER_TYPE_CLASS && requirement != bot->getClass())
                continue;
            if (trainerType == TRAINER_TYPE_MOUNTS && requirement != bot->getRace())
                continue;

            for (auto& [trainerSpell, trainers] : trainerSpellList)
            {
                uint32 reqLevel = 0;

                reqLevel = trainerSpell->isProvidedReqLevel ? trainerSpell->reqLevel : std::max(reqLevel, trainerSpell->reqLevel);
                TrainerSpellState state = bot->GetTrainerSpellState(trainerSpell, reqLevel);
                if (state != TRAINER_SPELL_GREEN)
                    continue;

                if (trainerType == TRAINER_TYPE_TRADESKILLS &&
                    sPlayerbotAIConfig.professionProgressionFixes &&
                    !TrainerAction::IsAllowedInitialPrimaryProfession(bot, trainerSpell))
                    continue;

                if (trainerType == TRAINER_TYPE_CLASS &&
                    TrainerAction::IsDeferredUtilityClassSpellDuringMountSave(bot, trainerSpell))
                    continue;

                //Skip initial profession training.
#ifdef MANGOSBOT_ZERO
                uint32 learnedSpellId = trainerSpell->learnedSpell;
#else
                uint32 learnedSpellId = trainerSpell->learnedSpell[0];
#endif
                if (!learnedSpellId)
                {
                    if (SpellEntry const* castSpell = sSpellTemplate.LookupEntry<SpellEntry>(trainerSpell->spell))
                    {
                        for (int32 eff = EFFECT_INDEX_0; eff <= EFFECT_INDEX_2; ++eff)
                        {
                            if (castSpell->Effect[eff] == SPELL_EFFECT_LEARN_SPELL && castSpell->EffectTriggerSpell[eff])
                            {
                                learnedSpellId = castSpell->EffectTriggerSpell[eff];
                                break;
                            }
                        }
                    }
                }
                if (bot->GetLevel() < 10 && learnedSpellId && sSpellMgr.IsProfessionSpell(learnedSpellId) && sSpellMgr.GetSpellRank(learnedSpellId) == 1)
                    continue;

                trainableSpells.push_back(trainerSpell);
            }
        }
    }   

    return trainableSpells;
}

std::string TrainableSpellsValue::Format()
{
    std::vector<std::string> vec;  
    for (auto t : value) {
        SpellEntry const* spell = sServerFacade.LookupSpellInfo(t->spell);
        if (!spell)
            continue;
        vec.push_back(chat->formatSpell(spell));
    } 
    
    return sPlayerbotHelpMgr.makeList(vec, "[<part>]");
}

std::vector<int32> AvailableTrainersValue::Calculate()
{
#ifdef MANGOSBOT_ZERO
    // True when the trainer spell grants a weapon skill (Weapon Master proficiencies).
    auto TeachesWeaponSkill = [](TrainerSpell const* tSpell) -> bool
    {
        if (!tSpell)
            return false;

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

        SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(learnedSpellId);
        for (auto itr = bounds.first; itr != bounds.second; ++itr)
        {
            SkillLineEntry const* sl = sSkillLineStore.LookupEntry(itr->second->skillId);
            if (sl && sl->categoryId == SKILL_CATEGORY_WEAPON)
                return true;
        }
        return false;
    };
#endif

    std::vector<TrainerSpell const*> trainableSpells = AI_VALUE2(std::vector<TrainerSpell const*>, "trainable spells", getQualifier());;
    std::vector<int32> retTrainers;
    std::vector<int32> cappedSkillTrainers;
    std::vector<int32> primaryProfessionTrainers;
#ifdef MANGOSBOT_ZERO
    std::vector<int32> weaponSkillTrainers;
#endif

    int8 qualifierType = getQualifier().empty() ? -1 : stoi(getQualifier());

    trainableSpellMap* spellMap = GAI_VALUE(trainableSpellMap*, "trainable spell map");

    for (auto& [trainerType, spellReqList] : *spellMap)
    {
        if (trainerType >= 0 && trainerType != qualifierType)
            continue;

        const bool filterAffordableTradeskills =
            (trainerType == TRAINER_TYPE_TRADESKILLS && sPlayerbotAIConfig.livingEconomyOverhaul);
        const bool filterAffordableClass =
            (trainerType == TRAINER_TYPE_CLASS && sPlayerbotAIConfig.livingEconomyOverhaul);
        const uint32 freeMoney = filterAffordableTradeskills
            ? AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::skilltraining)
            : (filterAffordableClass ? AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::spells) : 0);

        for (auto& [requirement, trainerSpellList] : spellReqList)
        {
            if (trainerType == TRAINER_TYPE_CLASS && requirement != bot->getClass())
                continue;
            if (trainerType == TRAINER_TYPE_MOUNTS && requirement != bot->getRace())
                continue;

            for (auto& [trainerSpell, trainers] : trainerSpellList)
            {
                if (std::find(trainableSpells.begin(), trainableSpells.end(), trainerSpell) == trainableSpells.end())
                    continue;

                if ((filterAffordableTradeskills || filterAffordableClass) && trainerSpell->spellCost > freeMoney)
                    continue;

                bool const isCappedSkillRankUp = filterAffordableTradeskills &&
                    trainerSpell->reqSkill > 0 &&
                    bot->GetSkillValue(trainerSpell->reqSkill) >= bot->GetSkillMax(trainerSpell->reqSkill) &&
                    bot->GetSkillMax(trainerSpell->reqSkill) < 300;

                bool const isOwnedPrimaryProfessionSpell = filterAffordableTradeskills &&
                    trainerSpell->reqSkill > 0 &&
                    bot->HasSkill(trainerSpell->reqSkill) &&
                    sSkillLineStore.LookupEntry(trainerSpell->reqSkill) &&
                    sSkillLineStore.LookupEntry(trainerSpell->reqSkill)->categoryId == SKILL_CATEGORY_PROFESSION;

                for (auto& trainer : trainers)
                {
                    auto emitTrainer = [&](int32 candidateEntry)
                    {
#ifdef MANGOSBOT_ZERO
                        // Skip lvl-1 starter-valley class trainers once bots leave the starter zone (lvl 10+).
                        if (trainerType == TRAINER_TYPE_CLASS &&
                            sPlayerbotAIConfig.safeTravelAndGraduation &&
                            bot->GetLevel() >= 10)
                        {
                            switch (candidateEntry)
                            {
                                case 198: case 375: case 459: case 911: case 915: case 925:     // Northshire Abbey
                                case 837: case 895: case 912: case 916: case 926: case 944:     // Coldridge Valley
                                case 2119: case 2122: case 2123: case 2124: case 2126:          // Deathknell
                                case 3059: case 3060: case 3061: case 3062:                     // Camp Narache
                                case 3153: case 3154: case 3155: case 3156: case 3157:          // Valley of Trials
                                case 3707: case 5884:                                           // Valley of Trials (Troll)
                                case 3593: case 3594: case 3595: case 3596: case 3597:          // Shadowglen
                                    return;
                                default:
                                    break;
                            }
                        }

                        if (trainerType == TRAINER_TYPE_TRADESKILLS &&
                            (sPlayerbotAIConfig.professionProgressionFixes || sPlayerbotAIConfig.livingEconomyOverhaul))
                        {
                            // Meilosh (Timbermaw Hold) is Unfriendly/Hostile by default until Friendly Timbermaw rep.
                            if (candidateEntry == 11557 && bot->GetReputationRank(576) < REP_FRIENDLY)
                                return;

                            if (CreatureInfo const* tcInfo = sCreatureStorage.LookupEntry<CreatureInfo>(candidateEntry))
                            {
                                FactionTemplateEntry const* botFte = bot->GetFactionTemplateEntry();
                                FactionTemplateEntry const* npcFte = sFactionTemplateStore.LookupEntry(tcInfo->Faction);
                                if (botFte && npcFte && botFte->IsHostileTo(*npcFte))
                                    return;
                            }
                        }
#endif
                        if (isCappedSkillRankUp &&
                            std::find(cappedSkillTrainers.begin(), cappedSkillTrainers.end(), candidateEntry) == cappedSkillTrainers.end())
                            cappedSkillTrainers.push_back(candidateEntry);

                        if (isOwnedPrimaryProfessionSpell &&
                            std::find(primaryProfessionTrainers.begin(), primaryProfessionTrainers.end(), candidateEntry) == primaryProfessionTrainers.end())
                            primaryProfessionTrainers.push_back(candidateEntry);

#ifdef MANGOSBOT_ZERO
                        if (filterAffordableTradeskills && TeachesWeaponSkill(trainerSpell) &&
                            std::find(weaponSkillTrainers.begin(), weaponSkillTrainers.end(), candidateEntry) == weaponSkillTrainers.end())
                            weaponSkillTrainers.push_back(candidateEntry);
#endif

                        if (std::find(retTrainers.begin(), retTrainers.end(), candidateEntry) == retTrainers.end())
                            retTrainers.push_back(candidateEntry);
                    };

#ifdef MANGOSBOT_ZERO
                    // Annora (11073) only exists inside Uldaman (map 70). For autonomous bots, proxy her
                    // 200+ Enchanting spells to their faction's capital/overworld Enchanting trainers.
                    if (trainer == 11073 && trainerType == TRAINER_TYPE_TRADESKILLS &&
                        sPlayerbotAIConfig.professionProgressionFixes &&
                        sRandomPlayerbotMgr.IsFreeBot(bot) && !ai->HasActivePlayerMaster())
                    {
                        if (bot->GetTeam() == ALLIANCE)
                        {
                            static constexpr int32 kAllyEnchProxies[] = { 1317, 5157, 4213, 11072 };
                            for (int32 proxy : kAllyEnchProxies)
                                emitTrainer(proxy);
                        }
                        else
                        {
                            static constexpr int32 kHordeEnchProxies[] = { 3345, 4616, 3011, 11074 };
                            for (int32 proxy : kHordeEnchProxies)
                                emitTrainer(proxy);
                        }
                        continue;
                    }
#endif
                    emitTrainer(trainer);
                }
            }
        }
    }

    if (!cappedSkillTrainers.empty())
    {
#ifdef MANGOSBOT_ZERO
        // Weapon equip fix: capped profession trainers must not hide Weapon Masters with affordable, unlearned weapon skills.
        for (int32 trainer : weaponSkillTrainers)
            if (std::find(cappedSkillTrainers.begin(), cappedSkillTrainers.end(), trainer) == cappedSkillTrainers.end())
                cappedSkillTrainers.push_back(trainer);
#endif
        return cappedSkillTrainers;
    }

    if (qualifierType == TRAINER_TYPE_TRADESKILLS &&
        sPlayerbotAIConfig.livingEconomyOverhaul &&
        !primaryProfessionTrainers.empty() &&
        !WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
    {
#ifdef MANGOSBOT_ZERO
        for (int32 trainer : weaponSkillTrainers)
            if (std::find(primaryProfessionTrainers.begin(), primaryProfessionTrainers.end(), trainer) == primaryProfessionTrainers.end())
                primaryProfessionTrainers.push_back(trainer);
#endif
        return primaryProfessionTrainers;
    }

    return retTrainers;
}

uint32 TrainCostValue::Calculate()
{
    uint32 TotalCost = 0;

    for (auto& spells : AI_VALUE2(std::vector<TrainerSpell const*>, "trainable spells", getQualifier()))
        TotalCost += spells->spellCost;
   
    return TotalCost;
}
