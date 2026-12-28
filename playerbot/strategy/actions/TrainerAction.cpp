
#include "playerbot/playerbot.h"
#include "TrainerAction.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/BudgetValues.h"

using namespace ai;

bool TrainerAction::IsAllowedInitialPrimaryProfession(Player* bot, TrainerSpell const* tSpell)
{
    if (!sPlayerbotAIConfig.professionProgressionFixes || !bot || !tSpell)
        return true;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || ai->HasActivePlayerMaster() || !sRandomPlayerbotMgr.IsFreeBot(bot))
        return true;

    // Only filter acquiring a brand-new primary profession (reqSkill == 0).
    if (tSpell->reqSkill != 0)
        return true;

    uint32 learnedSpellId = 0;
#ifdef MANGOSBOT_ZERO
    learnedSpellId = tSpell->learnedSpell ? tSpell->learnedSpell : tSpell->spell;
#else
    learnedSpellId = !tSpell->learnedSpell.empty() ? tSpell->learnedSpell[0] : tSpell->spell;
#endif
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

    uint32 grantedSkill = 0;
    if (SpellEntry const* learnedInfo = sServerFacade.LookupSpellInfo(learnedSpellId))
    {
        for (int j = 0; j < MAX_EFFECT_INDEX; ++j)
        {
            if ((learnedInfo->Effect[j] == SPELL_EFFECT_SKILL || learnedInfo->Effect[j] == SPELL_EFFECT_SKILL_STEP) &&
                learnedInfo->EffectMiscValue[j] > 0)
            {
                grantedSkill = uint32(learnedInfo->EffectMiscValue[j]);
                break;
            }
        }
    }
    if (!grantedSkill)
    {
        SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(learnedSpellId);
        for (auto itr = bounds.first; itr != bounds.second; ++itr)
        {
            SkillLineEntry const* sl = sSkillLineStore.LookupEntry(itr->second->skillId);
            if (sl && sl->categoryId == SKILL_CATEGORY_PROFESSION)
            {
                grantedSkill = itr->second->skillId;
                break;
            }
        }
    }

    if (!grantedSkill)
        return true;

    SkillLineEntry const* sl = sSkillLineStore.LookupEntry(grantedSkill);
    if (!sl || sl->categoryId != SKILL_CATEGORY_PROFESSION)
        return true;

    if (bot->HasSkill(grantedSkill))
        return true;

    static constexpr uint32 kPrimarySkills[] = {
        SKILL_ALCHEMY, SKILL_BLACKSMITHING, SKILL_ENCHANTING,
        SKILL_ENGINEERING, SKILL_HERBALISM, SKILL_LEATHERWORKING,
        SKILL_MINING, SKILL_SKINNING, SKILL_TAILORING
    };

    std::vector<uint32> owned;
    for (uint32 sk : kPrimarySkills)
    {
        if (bot->HasSkill(sk))
            owned.push_back(sk);
    }

    if (owned.size() >= 2)
        return false;

    if (owned.size() == 1)
    {
        switch (owned[0])
        {
            case SKILL_BLACKSMITHING:
            case SKILL_ENGINEERING:
                return grantedSkill == SKILL_MINING;
            case SKILL_ALCHEMY:
                return grantedSkill == SKILL_HERBALISM;
            case SKILL_LEATHERWORKING:
                return grantedSkill == SKILL_SKINNING;
            case SKILL_TAILORING:
                return grantedSkill == SKILL_ENCHANTING || grantedSkill == SKILL_HERBALISM || grantedSkill == SKILL_SKINNING;
            case SKILL_ENCHANTING:
                return grantedSkill == SKILL_TAILORING || grantedSkill == SKILL_HERBALISM || grantedSkill == SKILL_SKINNING || grantedSkill == SKILL_MINING;
            case SKILL_MINING:
                if (bot->getClass() == CLASS_WARRIOR || bot->getClass() == CLASS_PALADIN)
                    return grantedSkill == SKILL_BLACKSMITHING || grantedSkill == SKILL_ENGINEERING || grantedSkill == SKILL_SKINNING || grantedSkill == SKILL_HERBALISM;
                if (bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_WARLOCK || bot->getClass() == CLASS_PRIEST)
                    return grantedSkill == SKILL_ENGINEERING || grantedSkill == SKILL_HERBALISM || grantedSkill == SKILL_ENCHANTING || grantedSkill == SKILL_SKINNING;
                return grantedSkill == SKILL_ENGINEERING || grantedSkill == SKILL_BLACKSMITHING || grantedSkill == SKILL_HERBALISM || grantedSkill == SKILL_SKINNING;
            case SKILL_HERBALISM:
                return grantedSkill == SKILL_ALCHEMY || grantedSkill == SKILL_TAILORING || grantedSkill == SKILL_ENCHANTING || grantedSkill == SKILL_MINING || grantedSkill == SKILL_SKINNING;
            case SKILL_SKINNING:
                if (bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_WARLOCK || bot->getClass() == CLASS_PRIEST)
                    return grantedSkill == SKILL_TAILORING || grantedSkill == SKILL_ENCHANTING || grantedSkill == SKILL_HERBALISM || grantedSkill == SKILL_MINING;
                return grantedSkill == SKILL_LEATHERWORKING || grantedSkill == SKILL_HERBALISM || grantedSkill == SKILL_MINING || grantedSkill == SKILL_ENCHANTING;
            default:
                return true;
        }
    }

    uint32 const roll = (bot->GetGUIDLow() * 2654435761u) % 100u;
    uint32 pref1 = 0;
    uint32 pref2 = 0;
    switch (bot->getClass())
    {
        case CLASS_WARRIOR:
        case CLASS_PALADIN:
            if (roll < 55)      { pref1 = SKILL_MINING; pref2 = SKILL_BLACKSMITHING; }
            else if (roll < 80) { pref1 = SKILL_MINING; pref2 = SKILL_ENGINEERING; }
            else if (roll < 90) { pref1 = SKILL_HERBALISM; pref2 = SKILL_ALCHEMY; }
            else                { pref1 = SKILL_MINING; pref2 = SKILL_SKINNING; }
            break;
        case CLASS_HUNTER:
        case CLASS_ROGUE:
        case CLASS_SHAMAN:
        case CLASS_DRUID:
            if (roll < 45)      { pref1 = SKILL_SKINNING; pref2 = SKILL_LEATHERWORKING; }
            else if (roll < 70) { pref1 = SKILL_HERBALISM; pref2 = SKILL_ALCHEMY; }
            else if (roll < 90) { pref1 = SKILL_MINING; pref2 = SKILL_ENGINEERING; }
            else if (roll < 95) { pref1 = SKILL_HERBALISM; pref2 = SKILL_SKINNING; }
            else                { pref1 = SKILL_HERBALISM; pref2 = SKILL_MINING; }
            break;
        case CLASS_MAGE:
        case CLASS_WARLOCK:
        case CLASS_PRIEST:
        default:
            if (roll < 50)      { pref1 = SKILL_TAILORING; pref2 = SKILL_ENCHANTING; }
            else if (roll < 80) { pref1 = SKILL_HERBALISM; pref2 = SKILL_ALCHEMY; }
            else if (roll < 90) { pref1 = SKILL_TAILORING; pref2 = SKILL_HERBALISM; }
            else                { pref1 = SKILL_MINING; pref2 = SKILL_ENGINEERING; }
            break;
    }

    return grantedSkill == pref1 || grantedSkill == pref2;
}

bool TrainerAction::IsArtisanEnchantingProxyTrainer(uint32 trainerEntry)
{
#ifdef MANGOSBOT_ZERO
    switch (trainerEntry)
    {
        case 1317:  // Lucan Cordell (Stormwind)
        case 5157:  // Gimble Thistlefuzz (Ironforge)
        case 4213:  // Taladan (Darnassus)
        case 11072: // Kitta Firewind (Elwynn Forest)
        case 7949:  // Xylinnia Starshine (Feralas)
        case 3345:  // Godan (Orgrimmar)
        case 4616:  // Lavinia Crowe (Undercity)
        case 3011:  // Teg Dawnstrider (Thunder Bluff)
        case 11074: // Hgarth (Stonetalon Mountains)
            return true;
        default:
            return false;
    }
#else
    (void)trainerEntry;
    return false;
#endif
}

void TrainerAction::AppendArtisanEnchantingProxySpells(Player* bot, uint32 trainerEntry, TrainerSpellMap& trainerSpells)
{
#ifdef MANGOSBOT_ZERO
    if (!sPlayerbotAIConfig.professionProgressionFixes || !bot || !IsArtisanEnchantingProxyTrainer(trainerEntry))
        return;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || ai->IsRealPlayer() || ai->HasActivePlayerMaster() || !sRandomPlayerbotMgr.IsFreeBot(bot))
        return;

    // Master Enchanter Annora (11073) only exists inside Uldaman (map 70).
    // For autonomous random bots only, expose her 200+ Artisan Enchanting spells
    // at normal capital/overworld Enchanting trainers while charging full authentic copper cost.
    TrainerSpellData const* annoraSpells = sObjectMgr.GetNpcTrainerSpells(11073);
    if (!annoraSpells)
        return;

    for (auto const& kv : annoraSpells->spellList)
    {
        TrainerSpell const& tSpell = kv.second;
        if (tSpell.reqSkill == SKILL_ENCHANTING && tSpell.reqSkillValue >= 200)
            trainerSpells.emplace(kv.first, tSpell);
    }
#else
    (void)bot;
    (void)trainerEntry;
    (void)trainerSpells;
#endif
}

bool TrainerAction::IsDeferredUtilityClassSpellDuringMountSave(Player* bot, TrainerSpell const* tSpell)
{
#ifdef MANGOSBOT_ZERO
    if (!sPlayerbotAIConfig.livingEconomyOverhaul || !bot || !tSpell)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || ai->IsRealPlayer() || ai->HasActivePlayerMaster() || !sRandomPlayerbotMgr.IsFreeBot(bot) || ai->HasCheat(BotCheatMask::gold))
        return false;

    uint32 const lvl = bot->GetLevel();
    if (lvl < 32u || lvl > 40u)
        return false;

    // Paladins and Warlocks receive class mounts at 40 without saving 100g.
    if (bot->getClass() == CLASS_PALADIN || bot->getClass() == CLASS_WARLOCK)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context || AI_VALUE(uint32, "max mount speed") >= 59u)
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

    // Strictly non-combat Classic utility spells deferred while saving for a lvl 40 mount (100g),
    // automatically re-enabled the moment the bot acquires its 60% mount.
    switch (learnedSpellId)
    {
        // Hunter tracking / sight / beast utility
        case 19883: // Track Humanoids
        case 6197:  // Eagle Eye
        case 1002:  // Eyes of the Beast
        case 1513:  // Scare Beast R1
        case 14326: // Scare Beast R2
        case 19884: // Track Undead
        case 1462:  // Beast Lore
        case 19885: // Track Hidden
        case 19880: // Track Elementals
        case 19878: // Track Demons
        case 19882: // Track Giants
        // Rogue non-combat utility
        case 921:   // Pick Pocket
        case 1725:  // Distract
        case 2836:  // Detect Traps
        case 1842:  // Disarm Trap
        case 1860:  // Safe Fall
        // Priest non-combat utility
        case 453:   // Mind Soothe R1
        case 8192:  // Mind Soothe R2
        case 2096:  // Mind Vision R1
        case 1706:  // Levitate
        // Shaman non-combat utility
        case 131:   // Water Breathing
        case 6196:  // Far Sight
        case 546:   // Water Walking
        case 556:   // Astral Recall
        case 6495:  // Sentry Totem
        // Mage non-combat / situational utility
        case 604:   // Dampen Magic R1
        case 8450:  // Dampen Magic R2
        case 8451:  // Dampen Magic R3
        case 130:   // Slow Fall
        case 2855:  // Detect Magic
        case 1008:  // Amplify Magic R1
        case 8455:  // Amplify Magic R2
        // Druid non-combat utility
        case 2908:  // Soothe Animal R1
        case 8955:  // Soothe Animal R2
            return true;
        default:
            return false;
    }
#else
    (void)bot;
    (void)tSpell;
    return false;
#endif
}

void TrainerAction::Learn(uint32 cost, ObjectGuid trainerGuid, uint32 spellId, TrainerSpell const* tSpell, std::ostringstream& msg, NeedMoneyFor budgetType)
{
    if (!tSpell)
        return;

    SpellEntry const* proto = sServerFacade.LookupSpellInfo(tSpell->spell);
    if (!proto)
        return;

    if (sPlayerbotAIConfig.autoTrainSpells != "free" && !ai->HasCheat(BotCheatMask::gold))
    {
        if (sPlayerbotAIConfig.livingEconomyOverhaul)
            RESET_AI_VALUE2(uint32, "free money for", (uint32)budgetType);

        if (AI_VALUE2(uint32, "free money for", (uint32)budgetType) < cost)
        {
            msg << " - too expensive";
            return;
        }

        bot->ModifyMoney(-int32(cost));

        if (sPlayerbotAIConfig.livingEconomyOverhaul)
            RESET_AI_VALUE2(uint32, "free money for", (uint32)budgetType);
    }

#ifdef MANGOSBOT_ZERO
    if (tSpell->learnedSpell)
    {
        // old code
        // bot->learnSpell(tSpell->learnedSpell, false);
        bool learned = false;
        for (int j = 0; j < 3; ++j)
        {
            if (proto->Effect[j] == SPELL_EFFECT_LEARN_SPELL)
            {
                uint32 learnedSpell = proto->EffectTriggerSpell[j];
                bot->learnSpell(learnedSpell, false);
                learned = true;
            }
        }
        if (!learned) bot->learnSpell(tSpell->learnedSpell, false);
    }
    else
        ai->CastSpell(tSpell->spell, bot);
#else
    // From NPCHandler
    bot->GetSession()->SendPlaySpellVisual(trainerGuid, 0xB3);   // visual effect on trainer

    WorldPacket data(SMSG_PLAY_SPELL_IMPACT, 8 + 4);             // visual effect on player
    data << bot->GetObjectGuid();
    data << uint32(0x016A);                                      // index from SpellVisualKit.dbc
    bot->GetSession()->SendPacket(data);

    if (tSpell->IsCastable())
        bot->CastSpell(bot, tSpell->spell, TRIGGERED_OLD_TRIGGERED);
    else
        bot->learnSpell(spellId, false);
#endif

    sPlayerbotAIConfig.logEvent(ai, "TrainerAction", proto->SpellName[0], std::to_string(proto->Id));

    msg << " - learned";
}

bool TrainerAction::Iterate(Player* requester, Creature* creature, TrainerSpellAction action, SpellIds& spells)
{
    bool hasHeader = false;    
    bool hasTrainable = false;

    TrainerSpellData const* cSpells = creature->GetTrainerSpells();
    TrainerSpellData const* tSpells = creature->GetTrainerTemplateSpells();
    float fDiscountMod =  bot->GetReputationPriceDiscount(creature);
    uint32 totalCost = 0;

    TrainerSpellMap trainer_spells;
    if (cSpells)
        trainer_spells.insert(cSpells->spellList.begin(), cSpells->spellList.end());
    if (tSpells)
        trainer_spells.insert(tSpells->spellList.begin(), tSpells->spellList.end());
    AppendArtisanEnchantingProxySpells(bot, creature->GetEntry(), trainer_spells);

    NeedMoneyFor budgetType = NeedMoneyFor::spells;
    if (sPlayerbotAIConfig.livingEconomyOverhaul && creature->GetCreatureInfo())
    {
        switch (creature->GetCreatureInfo()->TrainerType)
        {
        case TRAINER_TYPE_TRADESKILLS:
            budgetType = NeedMoneyFor::skilltraining;
            break;
        case TRAINER_TYPE_MOUNTS:
            budgetType = NeedMoneyFor::mount;
            break;
        case TRAINER_TYPE_CLASS:
        default:
            budgetType = NeedMoneyFor::spells;
            break;
        }
    }

    for (TrainerSpellMap::const_iterator itr =  trainer_spells.begin(); itr !=  trainer_spells.end(); ++itr)
    {
        TrainerSpell const* tSpell = &itr->second;

        if (!tSpell)
            continue;

        uint32 reqLevel = 0;

        reqLevel = tSpell->isProvidedReqLevel ? tSpell->reqLevel : std::max(reqLevel, tSpell->reqLevel);
        TrainerSpellState state = bot->GetTrainerSpellState(tSpell, reqLevel);
        if (state != TRAINER_SPELL_GREEN)
            continue;

        if (creature->GetCreatureInfo()->TrainerType == TRAINER_TYPE_TRADESKILLS &&
            !IsAllowedInitialPrimaryProfession(bot, tSpell))
            continue;

        if (creature->GetCreatureInfo()->TrainerType == TRAINER_TYPE_CLASS &&
            IsDeferredUtilityClassSpellDuringMountSave(bot, tSpell))
            continue;

        uint32 spellId = tSpell->spell;
        const SpellEntry *const pSpellInfo =  sServerFacade.LookupSpellInfo(spellId);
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
                            hasTrainable = true;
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
                                hasTrainable = true;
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

        if (!spells.empty() && spells.find(tSpell->spell) == spells.end())
            continue;

        uint32 cost = uint32(floor(tSpell->spellCost *  fDiscountMod));
        totalCost += cost;

        std::ostringstream out;
        out << chat->formatSpell(pSpellInfo) << chat->formatMoney(cost);

        if (action)
            (this->*action)(cost, creature->GetObjectGuid(), itr->first, tSpell, out, budgetType);

        if (!hasHeader)
        {
            TellHeader(requester, creature);
            hasHeader = true;
        }
        ai->TellPlayer(requester, out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    }

    if(hasHeader)
        TellFooter(requester, totalCost);
    else if (!ai->GetMaster() || sServerFacade.GetDistance2d(bot, ai->GetMaster()) < sPlayerbotAIConfig.reactDistance || ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
        ai->TellPlayerNoFacing(requester, "No spells can be learned from this trainer");

    return hasTrainable;
}

bool TrainerAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::string text = event.getParam();
    Creature* creature = nullptr;

    if (event.getSource() == "rpg action")
    {
        ObjectGuid guid = event.getObject();
        creature = ai->GetCreature(guid);
    }
    else
    {
        if (requester)
            creature = ai->GetCreature(requester->GetSelectionGuid());
        else
            return false;
    }

#ifdef MANGOS
    if (!creature || !creature->IsTrainer())
#endif
#ifdef CMANGOS
    if (!creature || !creature->isTrainer())
#endif
        return false;       
            
    if (!creature->IsTrainerOf(bot, false))
    {
        if (!ai->GetMaster() || sServerFacade.GetDistance2d(bot, ai->GetMaster()) < sPlayerbotAIConfig.reactDistance || ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
            ai->TellPlayerNoFacing(requester, "This trainer cannot teach me");
        return false;
    }

    // check present spell in trainer spell list
    TrainerSpellData const* cSpells = creature->GetTrainerSpells();
    TrainerSpellData const* tSpells = creature->GetTrainerTemplateSpells();
    if (!cSpells && !tSpells)
    {
        if (!ai->GetMaster() || sServerFacade.GetDistance2d(bot, ai->GetMaster()) < sPlayerbotAIConfig.reactDistance || ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
            ai->TellPlayerNoFacing(requester, "No spells can be learned from this trainer");
        return false;
    }

    uint32 spell = chat->parseSpell(text);
    SpellIds spells;
    if (spell)
        spells.insert(spell);

    if (text.find("learn") != std::string::npos || sRandomPlayerbotMgr.IsFreeBot(bot) || (sPlayerbotAIConfig.autoTrainSpells != "no" && (creature->GetCreatureInfo()->TrainerType != TRAINER_TYPE_TRADESKILLS || !ai->HasActivePlayerMaster()))) //Todo rewrite to only exclude start primary profession skills and make config dependent.
    {
        if(Iterate(requester, creature, &TrainerAction::Learn, spells))
            context->ClearValues("item usage"); //Bot might be able to use new items.
    }
    else
        Iterate(requester, creature, NULL, spells);

    return true;
}

void TrainerAction::TellHeader(Player* requester, Creature* creature)
{
    std::ostringstream out; out << "--- Can learn from " << creature->GetName() << " ---";
    ai->TellPlayer(requester, out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
}

void TrainerAction::TellFooter(Player* requester, uint32 totalCost)
{
    if (totalCost)
    {
        std::ostringstream out; out << "Total cost: " << chat->formatMoney(totalCost);
        ai->TellPlayer(requester, out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    }
}
