#include "playerbot/playerbot.h"
#include "MoltenCoreDungeonStrategies.h"
#include "DungeonMultipliers.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "Maps/BotSenseState.h"
#include "playerbot/ServerFacade.h"
#include "Spells/SpellMgr.h"
#include "Spells/Spell.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

using namespace ai;

namespace
{
    constexpr uint32 MC_STRAT_MAP_ID               = 409;
    constexpr uint32 MC_STRAT_NPC_SHAZZRAH         = 12264;
    constexpr uint32 MC_STRAT_NPC_GOLEMAGG         = 11988;
    constexpr uint32 MC_STRAT_NPC_MAJORDOMO        = 12018;
    constexpr uint32 MC_STRAT_NPC_RAGNAROS         = 11502;
    constexpr uint32 MC_STRAT_NPC_SON_OF_FLAME     = 12143;

    constexpr uint32 MC_STRAT_SPELL_ARCANE_EXP     = 19712;
    constexpr uint32 MC_STRAT_SPELL_SHAZZRAH_CURSE = 19713;
    constexpr uint32 MC_STRAT_SPELL_MAGIC_REFLECT  = 20619;
    constexpr uint32 MC_STRAT_SPELL_DAMAGE_SHIELD  = 21075;
    constexpr uint32 MC_STRAT_SPELL_SUBMERGE       = 21107;
    constexpr uint32 MC_STRAT_SPELL_SUB_EFF        = 21859;

    Creature* FindMcStratBoss(PlayerbotAI* ai, uint32 entry)
    {
        if (!ai)
            return nullptr;

        auto checkUnit = [ai, entry](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == entry && c->IsAlive() && c->IsInWorld())
                return c;
            return nullptr;
        };

        if (Creature* c = checkUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get()))
            return c;
        if (Creature* c = checkUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("tank target")->Get()))
            return c;

        std::list<ObjectGuid> const& attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkUnit(guid))
                return c;
        }
        return nullptr;
    }

    bool IsStratCastingSpell(Unit const* unit, uint32 spellId)
    {
        if (!unit)
            return false;
        if (Spell const* sp = unit->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (sp->m_spellInfo && sp->m_spellInfo->Id == spellId && sp->getState() != SPELL_STATE_FINISHED)
                return true;
        }
        if (Spell const* sp = unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
        {
            if (sp->m_spellInfo && sp->m_spellInfo->Id == spellId && sp->getState() != SPELL_STATE_FINISHED)
                return true;
        }
        return false;
    }

    bool IsPrimaryTankForRagnarosStrat(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || !ai->IsTank(bot))
            return false;

        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            if (squad->GetAssignedTankCount() > 0)
                return squad->IsPrimaryTank(bot->GetObjectGuid());
        }

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        ObjectGuid const mtGuid = group->GetMainTankGuid();
        if (mtGuid)
        {
            if (mtGuid == bot->GetObjectGuid())
                return true;

            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (member->GetObjectGuid() == mtGuid)
                    return false;
            }
        }

        Player* chosen = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (!PlayerbotAI::IsTank(member))
                continue;
            if (member->GetObjectGuid() == group->GetLeaderGuid())
            {
                chosen = member;
                break;
            }
            if (!chosen || member->GetObjectGuid() < chosen->GetObjectGuid())
                chosen = member;
        }

        return !chosen || chosen == bot;
    }

    bool HasAliveSonOfFlameForStrat(Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return false;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, MC_STRAT_NPC_SON_OF_FLAME, 60.0f);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, 60.0f, ai::IsInParallelBotSense());

        for (Unit* u : units)
        {
            if (u && u->IsAlive())
                return true;
        }
        return false;
    }

    bool IsMeleeApproachOrSwingAction(std::string const& name)
    {
        return name == "melee" || name == "attack" || name == "reach melee" || name == "set behind";
    }

    class ShazzrahCombatMultiplier : public Multiplier
    {
    public:
        ShazzrahCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "shazzrah combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
                bot->IsBeingTeleported() || bot->GetMapId() != MC_STRAT_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            if (!ai->IsTank(bot) && !ai->IsRanged(bot) && !ai->IsHeal(bot) && IsMeleeApproachOrSwingAction(name))
            {
                if (Creature* boss = FindMcStratBoss(ai, MC_STRAT_NPC_SHAZZRAH))
                {
                    if (IsStratCastingSpell(boss, MC_STRAT_SPELL_ARCANE_EXP) ||
                        (bot->HasAura(MC_STRAT_SPELL_SHAZZRAH_CURSE) && bot->GetHealthPercent() < 65.0f) ||
                        bot->GetHealthPercent() < 45.0f)
                        return 0.0f;
                }
            }
            return 1.0f;
        }
    };

    class GolemaggCombatMultiplier : public Multiplier
    {
    public:
        GolemaggCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "golemagg combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
                bot->IsBeingTeleported() || bot->GetMapId() != MC_STRAT_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            if (!ai->IsTank(bot) && IsMeleeApproachOrSwingAction(name))
            {
                if (Creature* boss = FindMcStratBoss(ai, MC_STRAT_NPC_GOLEMAGG))
                {
                    if (boss->GetHealthPercent() <= 11.0f)
                        return 0.0f;
                }
            }
            return 1.0f;
        }
    };

    class MajordomoCombatMultiplier : public Multiplier
    {
    public:
        MajordomoCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "majordomo combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
                bot->IsBeingTeleported() || bot->GetMapId() != MC_STRAT_MAP_ID)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            if (name == "majordomo reflect stop cast" || name == "majordomo target priority" ||
                name == "majordomo polymorph healer" || name == "majordomo tank control" ||
                name == "shoot")
                return 1.0f;

            Unit* target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());
            if (!target || !target->IsAlive())
                return 1.0f;

            // Pause low-HP non-tank melee swings into Damage Shield (100 arcane reflect/hit) until topped up.
            if (!ai->IsTank(bot) && (name == "melee" || name == "attack") &&
                target->HasAura(MC_STRAT_SPELL_DAMAGE_SHIELD) && bot->GetHealthPercent() < 35.0f)
            {
                return 0.0f;
            }

            // Block harmful magic CastSpellActions while current target has 20619 Magic Reflection.
            if (target->HasAura(MC_STRAT_SPELL_MAGIC_REFLECT))
            {
                if (dynamic_cast<CastHealingSpellAction*>(action) ||
                    dynamic_cast<CastCureSpellAction*>(action) ||
                    dynamic_cast<CurePartyMemberAction*>(action) ||
                    dynamic_cast<CastBuffSpellAction*>(action) ||
                    dynamic_cast<CastPetSpellAction*>(action))
                {
                    return 1.0f;
                }

                if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
                {
                    if (name == "taunt" || name == "growl" || name == "mocking blow" ||
                        name == "challenging shout" || name == "challenging roar" ||
                        name == "pummel" || name == "shield bash" || name == "kick")
                        return 1.0f;

                    uint32 const spellId = spellAction->GetSpellID();
                    if (spellId)
                    {
                        SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);
                        if (spellInfo)
                        {
                            if (IsPositiveSpell(spellInfo))
                                return 1.0f;
                            if (spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC || spellInfo->School != SPELL_SCHOOL_NORMAL)
                                return 0.0f;
                        }
                    }
                    else if (ai->IsRanged(bot) && bot->getClass() != CLASS_HUNTER)
                    {
                        return 0.0f;
                    }
                }
            }

            return 1.0f;
        }
    };

    class RagnarosOffTankStaggerMultiplier : public Multiplier
    {
    public:
        RagnarosOffTankStaggerMultiplier(PlayerbotAI* ai) : Multiplier(ai, "ragnaros off tank stagger") {}

        float GetValue(ai::Action* action) override
        {
            if (!action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name != "reach melee" && name != "melee")
                return 1.0f;

            Player* bot = ai->GetBot();
            if (!bot || !ai->IsTank(bot) || IsPrimaryTankForRagnarosStrat(ai, bot))
                return 1.0f;

            Creature* boss = FindMcStratBoss(ai, MC_STRAT_NPC_RAGNAROS);
            if (!boss || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) ||
                boss->HasAura(MC_STRAT_SPELL_SUBMERGE) || boss->HasAura(MC_STRAT_SPELL_SUB_EFF))
                return 1.0f;

            Unit* victim = boss->GetVictim();
            if (!victim || victim == bot || !boss->CanReachWithMeleeAttack(victim))
                return 1.0f;

            if (HasAliveSonOfFlameForStrat(bot))
                return 1.0f;

            return 0.0f;
        }
    };
}

void MoltenCoreDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "start lucifron fight",
        NextAction::array(0, new NextAction("enable lucifron fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start magmadar fight",
        NextAction::array(0, new NextAction("enable magmadar fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start gehennas fight",
        NextAction::array(0, new NextAction("enable gehennas fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start garr fight",
        NextAction::array(0, new NextAction("enable garr fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start shazzrah fight",
        NextAction::array(0, new NextAction("enable shazzrah fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start geddon fight",
        NextAction::array(0, new NextAction("enable geddon fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start sulfuron fight",
        NextAction::array(0, new NextAction("enable sulfuron fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start golemagg fight",
        NextAction::array(0, new NextAction("enable golemagg fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start majordomo fight",
        NextAction::array(0, new NextAction("enable majordomo fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "end majordomo fight",
        NextAction::array(0, new NextAction("disable majordomo fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start ragnaros fight",
        NextAction::array(0, new NextAction("enable ragnaros fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void MoltenCoreDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "mc rune in sight",
        NextAction::array(0, new NextAction("move to mc rune", 1.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "mc rune close",
        NextAction::array(0,
            new NextAction("douse mc rune eternal", 2.0f),
            new NextAction("douse mc rune aqual", 1.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "raid resistance gear ready",
        NextAction::array(0, new NextAction("equip upgrades", 90.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "majordomo summon ready",
        NextAction::array(0, new NextAction("majordomo summon", 80.0f), NULL)));
}

void MoltenCoreDungeonStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void MoltenCoreDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear =
            "-lucifron,-magmadar,-gehennas,-garr,-shazzrah,-geddon,-sulfuron,-golemagg,-majordomo,-ragnaros";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }

    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

// 1. Lucifron (12118 + 2x 12119 Flamewaker Protector)
void LucifronFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "lucifron mind control",
        NextAction::array(0, new NextAction("lucifron mind control", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "lucifron protector focus",
        NextAction::array(0, new NextAction("lucifron protector focus", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "lucifron cleanse",
        NextAction::array(0, new NextAction("lucifron cleanse", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void LucifronFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end lucifron fight",
        NextAction::array(0, new NextAction("disable lucifron fight strategy", 100.0f), NULL)));
}

void LucifronFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end lucifron fight",
        NextAction::array(0, new NextAction("disable lucifron fight strategy", 100.0f), NULL)));
}

void LucifronFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "lucifron mind control",
        NextAction::array(0, new NextAction("lucifron mind control", 99.0f), NULL)));
}

// 2. Magmadar (11982)
void MagmadarFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    Player* bot = ai->GetBot();
    if (ai->IsRanged(bot) || ai->IsHeal(bot))
    {
        triggers.push_back(new TriggerNode(
            "magmadar too close",
            NextAction::array(0, new NextAction("move away from magmadar", 100.0f), NULL)));
    }

    triggers.push_back(new TriggerNode(
        "magmadar frenzy",
        NextAction::array(0, new NextAction("magmadar tranquilizing shot", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "magmadar panic counter",
        NextAction::array(0, new NextAction("magmadar panic counter", 92.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void MagmadarFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end magmadar fight",
        NextAction::array(0, new NextAction("disable magmadar fight strategy", 100.0f), NULL)));
}

void MagmadarFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end magmadar fight",
        NextAction::array(0, new NextAction("disable magmadar fight strategy", 100.0f), NULL)));
}

void MagmadarFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "magmadar lava bomb",
        NextAction::array(0, new NextAction("move away from hazard", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "magmadar panic counter",
        NextAction::array(0, new NextAction("magmadar panic counter", 92.0f), NULL)));
}

void MagmadarFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    Player* bot = ai->GetBot();
    if (ai->IsRanged(bot) || ai->IsHeal(bot))
    {
        multipliers.push_back(new PreventMoveAwayFromCreatureOnReachToCastMultiplier(ai));
    }
}

// 3. Gehennas (12259 + 2x 11661 Flamewaker)
void GehennasFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "gehennas decurse",
        NextAction::array(0, new NextAction("gehennas decurse", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "gehennas rain of fire",
        NextAction::array(0, new NextAction("gehennas rain of fire", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "gehennas add focus",
        NextAction::array(0, new NextAction("gehennas add focus", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void GehennasFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end gehennas fight",
        NextAction::array(0, new NextAction("disable gehennas fight strategy", 100.0f), NULL)));
}

void GehennasFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end gehennas fight",
        NextAction::array(0, new NextAction("disable gehennas fight strategy", 100.0f), NULL)));
}

void GehennasFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "gehennas rain of fire",
        NextAction::array(0, new NextAction("gehennas rain of fire", 98.0f), NULL)));
}

// 4. Garr (12057 + 8x 12099 Firesworn)
void GarrFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "garr banish firesworn",
        NextAction::array(0, new NextAction("garr banish firesworn", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "garr firesworn control",
        NextAction::array(0, new NextAction("garr firesworn control", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "garr dispel",
        NextAction::array(0, new NextAction("garr dispel", 93.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void GarrFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end garr fight",
        NextAction::array(0, new NextAction("disable garr fight strategy", 100.0f), NULL)));
}

void GarrFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end garr fight",
        NextAction::array(0, new NextAction("disable garr fight strategy", 100.0f), NULL)));
}

void GarrFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "garr firesworn control",
        NextAction::array(0, new NextAction("garr firesworn control", 95.0f), NULL)));
}

// 5. Shazzrah (12264)
void ShazzrahFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "shazzrah blink snapback",
        NextAction::array(0, new NextAction("shazzrah blink snapback", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "shazzrah purge",
        NextAction::array(0, new NextAction("shazzrah purge", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "shazzrah decurse",
        NextAction::array(0, new NextAction("shazzrah decurse", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "shazzrah melee evade",
        NextAction::array(0, new NextAction("shazzrah melee evade", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void ShazzrahFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end shazzrah fight",
        NextAction::array(0, new NextAction("disable shazzrah fight strategy", 100.0f), NULL)));
}

void ShazzrahFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end shazzrah fight",
        NextAction::array(0, new NextAction("disable shazzrah fight strategy", 100.0f), NULL)));
}

void ShazzrahFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "shazzrah blink snapback",
        NextAction::array(0, new NextAction("shazzrah blink snapback", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "shazzrah melee evade",
        NextAction::array(0, new NextAction("shazzrah melee evade", 94.0f), NULL)));
}

void ShazzrahFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ShazzrahCombatMultiplier(ai));
}

// 6. Baron Geddon (12056)
void GeddonFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "geddon living bomb",
        NextAction::array(0, new NextAction("geddon living bomb", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "geddon inferno",
        NextAction::array(0, new NextAction("move away from geddon inferno", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "geddon ignite mana",
        NextAction::array(0, new NextAction("geddon ignite mana dispel", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "geddon armageddon",
        NextAction::array(0, new NextAction("geddon armageddon", 93.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void GeddonFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end geddon fight",
        NextAction::array(0, new NextAction("disable geddon fight strategy", 100.0f), NULL)));
}

void GeddonFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end geddon fight",
        NextAction::array(0, new NextAction("disable geddon fight strategy", 100.0f), NULL)));
}

void GeddonFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "geddon living bomb",
        NextAction::array(0, new NextAction("geddon living bomb", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "geddon inferno",
        NextAction::array(0, new NextAction("move away from geddon inferno", 97.0f), NULL)));
}

// 7. Sulfuron Harbinger (12098 + 4x 11662 Flamewaker Priest)
void SulfuronFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "sulfuron interrupt heal",
        NextAction::array(0, new NextAction("sulfuron interrupt heal", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "sulfuron priest focus",
        NextAction::array(0, new NextAction("sulfuron priest focus", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "sulfuron dispel",
        NextAction::array(0, new NextAction("sulfuron dispel", 92.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void SulfuronFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end sulfuron fight",
        NextAction::array(0, new NextAction("disable sulfuron fight strategy", 100.0f), NULL)));
}

void SulfuronFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end sulfuron fight",
        NextAction::array(0, new NextAction("disable sulfuron fight strategy", 100.0f), NULL)));
}

void SulfuronFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "sulfuron interrupt heal",
        NextAction::array(0, new NextAction("sulfuron interrupt heal", 100.0f), NULL)));
}

// 8. Golemagg the Incinerator (11988 + 2x 11672 Core Rager)
void GolemaggFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "golemagg boss focus",
        NextAction::array(0, new NextAction("golemagg boss focus", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "golemagg rager offtank",
        NextAction::array(0, new NextAction("golemagg rager offtank", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "golemagg tank and melee",
        NextAction::array(0, new NextAction("golemagg tank and melee", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void GolemaggFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end golemagg fight",
        NextAction::array(0, new NextAction("disable golemagg fight strategy", 100.0f), NULL)));
}

void GolemaggFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end golemagg fight",
        NextAction::array(0, new NextAction("disable golemagg fight strategy", 100.0f), NULL)));
}

void GolemaggFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "golemagg tank and melee",
        NextAction::array(0, new NextAction("golemagg tank and melee", 94.0f), NULL)));
}

void GolemaggFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new GolemaggCombatMultiplier(ai));
}

// 9. Majordomo Executus (12018 + 4x 11663 Healer + 4x 11664 Elite)
void MajordomoFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end majordomo fight",
        NextAction::array(0, new NextAction("disable majordomo fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "majordomo reflect stop cast",
        NextAction::array(0, new NextAction("majordomo reflect stop cast", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "majordomo polymorph healer",
        NextAction::array(0, new NextAction("majordomo polymorph healer", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "majordomo target priority",
        NextAction::array(0, new NextAction("majordomo target priority", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "majordomo tank control",
        NextAction::array(0, new NextAction("majordomo tank control", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void MajordomoFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end majordomo fight",
        NextAction::array(0, new NextAction("disable majordomo fight strategy", 100.0f), NULL)));
}

void MajordomoFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end majordomo fight",
        NextAction::array(0, new NextAction("disable majordomo fight strategy", 100.0f), NULL)));
}

void MajordomoFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "majordomo reflect stop cast",
        NextAction::array(0, new NextAction("majordomo reflect stop cast", 99.0f), NULL)));
}

void MajordomoFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new MajordomoCombatMultiplier(ai));
}

// 10. Ragnaros (11502)
void RagnarosFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "ragnaros wrath snapback",
        NextAction::array(0, new NextAction("ragnaros wrath snapback", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ragnaros sons of flame",
        NextAction::array(0, new NextAction("ragnaros focus sons of flame", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ragnaros flame too close",
        NextAction::array(0, new NextAction("move away from ragnaros flame", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ragnaros off tank stagger",
        NextAction::array(0, new NextAction("ragnaros off tank stagger", 91.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void RagnarosFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end ragnaros fight",
        NextAction::array(0, new NextAction("disable ragnaros fight strategy", 100.0f), NULL)));
}

void RagnarosFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end ragnaros fight",
        NextAction::array(0, new NextAction("disable ragnaros fight strategy", 100.0f), NULL)));
}

void RagnarosFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "ragnaros wrath snapback",
        NextAction::array(0, new NextAction("ragnaros wrath snapback", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ragnaros flame too close",
        NextAction::array(0, new NextAction("move away from ragnaros flame", 94.0f), NULL)));
}

void RagnarosFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    Player* bot = ai->GetBot();
    if (ai->IsTank(bot))
    {
        multipliers.push_back(new RagnarosOffTankStaggerMultiplier(ai));
    }
}
