#include "playerbot/playerbot.h"
#include "MoltenCoreDungeonStrategies.h"
#include "DungeonMultipliers.h"
#include "Maps/BotSenseState.h"
#include "playerbot/ServerFacade.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

using namespace ai;

namespace
{
    constexpr uint32 MC_STRAT_NPC_RAGNAROS     = 11502;
    constexpr uint32 MC_STRAT_NPC_SON_OF_FLAME = 12143;
    constexpr uint32 MC_STRAT_SPELL_SUBMERGE   = 21107;
    constexpr uint32 MC_STRAT_SPELL_SUB_EFF    = 21859;

    Creature* FindRagnarosForStrat(PlayerbotAI* ai)
    {
        if (!ai)
            return nullptr;

        auto checkUnit = [ai](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == MC_STRAT_NPC_RAGNAROS && c->IsAlive() && c->IsInWorld())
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

    bool IsPrimaryTankForRagnarosStrat(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || !ai->IsTank(bot))
            return false;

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

            Creature* boss = FindRagnarosForStrat(ai);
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
        "start magmadar fight",
        NextAction::array(0, new NextAction("enable magmadar fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start geddon fight",
        NextAction::array(0, new NextAction("enable geddon fight strategy", 100.0f), NULL)));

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
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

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
