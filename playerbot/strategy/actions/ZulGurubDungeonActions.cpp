#include "playerbot/playerbot.h"
#include "ZulGurubDungeonActions.h"
#include "playerbot/EncounterPrimitives.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Groups/Group.h"

using namespace ai;

bool ZgJeklikInterruptHealAction::Execute(Event& event)
{
    Creature* jeklik = EncounterPrimitives::FindCreatureByEntry(bot, 14517, 45.0f);
    return jeklik && EncounterPrimitives::TryPriorityInterrupt(ai, jeklik);
}

bool ZgJeklikBatsAction::Execute(Event& event)
{
    Creature* bat = EncounterPrimitives::FindCreatureByEntry(bot, 14965, 50.0f);
    return bat && EncounterPrimitives::TrySwitchTarget(ai, bat);
}

bool ZgJeklikRangeAction::Execute(Event& event)
{
    Creature* jeklik = EncounterPrimitives::FindCreatureByEntry(bot, 14517, 30.0f);
    return jeklik && EncounterPrimitives::TryEvadeRadius(ai, jeklik, 24.0f);
}

bool ZgVenoxisCobrasAction::Execute(Event& event)
{
    Creature* cobra = EncounterPrimitives::FindCreatureByEntry(bot, 11373, 55.0f);
    return cobra && EncounterPrimitives::TrySwitchTarget(ai, cobra);
}

bool ZgVenoxisPurgeAction::Execute(Event& event)
{
    Creature* venoxis = EncounterPrimitives::FindCreatureByEntry(bot, 14507, 45.0f);
    return venoxis && EncounterPrimitives::TryPriorityPurge(ai, venoxis);
}

bool ZgVenoxisSpreadRangeAction::Execute(Event& event)
{
    Creature* venoxis = EncounterPrimitives::FindCreatureByEntry(bot, 14507, 60.0f);
    if (venoxis && (ai->IsRanged(bot) || ai->IsHeal(bot)) && !PlayerbotAI::IsTank(bot) && bot->IsWithinDistInMap(venoxis, 15.0f))
        return EncounterPrimitives::TryEvadeRadius(ai, venoxis, 19.0f);
    return EncounterPrimitives::TrySpreadFromAllies(ai, 11.0f, venoxis);
}

bool ZgVenoxisPoisonDodgeAction::Execute(Event& event)
{
    return EncounterPrimitives::TryEvadeRadius(ai, bot, 10.0f);
}

bool ZgMarliSpidersAction::Execute(Event& event)
{
    Creature* spider = EncounterPrimitives::FindCreatureByEntry(bot, 15041, 65.0f);
    return spider && EncounterPrimitives::TrySwitchTarget(ai, spider);
}

bool ZgMarliDrainLifeAction::Execute(Event& event)
{
    Creature* marli = EncounterPrimitives::FindCreatureByEntry(bot, 14510, 45.0f);
    if (!marli)
        return false;
    if (EncounterPrimitives::TryPriorityInterrupt(ai, marli))
        return true;
    return EncounterPrimitives::TryPriorityPurge(ai, marli);
}

bool ZgMarliCleanseAction::Execute(Event& event)
{
    if (bot->getClass() != CLASS_PALADIN && bot->getClass() != CLASS_DRUID && bot->getClass() != CLASS_SHAMAN)
        return false;
    static constexpr uint32 kMarliPoisons[] = { 24099u, 24111u };
    float const maxRange = (bot->getClass() == CLASS_PALADIN) ? 40.0f : 30.0f;
    Unit* target = EncounterPrimitives::FindGroupMemberNeedingDispel(ai, DISPEL_POISON, kMarliPoisons, 2, nullptr, 0, true, maxRange);
    return target && EncounterPrimitives::TryPriorityDispel(ai, target, DISPEL_POISON);
}

bool ZgMarliFreedomTauntAction::Execute(Event& event)
{
    Creature* marli = EncounterPrimitives::FindCreatureByEntry(bot, 14510, 50.0f);
    if (!marli || !marli->GetVictim())
        return false;
    Unit* victim = marli->GetVictim();
    if (victim->HasAura(24110) && EncounterPrimitives::TryFreedomOnRoot(ai, victim))
        return true;
    if (PlayerbotAI::IsTank(bot) && victim != bot)
        return EncounterPrimitives::TrySnapTaunt(ai, marli, false, true);
    return false;
}

bool ZgMandokirGazeFreezeAction::Execute(Event& event)
{
    ai->InterruptSpell(true);
    if (bot->IsMoving())
        bot->StopMoving();
    bot->GetMotionMaster()->Clear(false, true);
    bot->GetMotionMaster()->MoveIdle();
    bot->AttackStop();
    SetDuration(1000);
    return true;
}

bool ZgMandokirOhganAction::Execute(Event& event)
{
    Creature* ohgan = EncounterPrimitives::FindCreatureByEntry(bot, 14988, 55.0f);
    if (!ohgan || !PlayerbotAI::IsTank(bot))
        return false;
    EncounterPrimitives::TrySwitchTarget(ai, ohgan);
    return EncounterPrimitives::TrySnapTaunt(ai, ohgan, false, true);
}

bool ZgMandokirTauntAction::Execute(Event& event)
{
    Creature* mandokir = EncounterPrimitives::FindCreatureByEntry(bot, 11382, 55.0f);
    if (!mandokir || !PlayerbotAI::IsTank(bot))
        return false;
    EncounterPrimitives::TrySwitchTarget(ai, mandokir);
    return EncounterPrimitives::TrySnapTaunt(ai, mandokir, false, true);
}

bool ZgMandokirWhirlwindAction::Execute(Event& event)
{
    Creature* mandokir = EncounterPrimitives::FindCreatureByEntry(bot, 11382, 20.0f);
    return mandokir && EncounterPrimitives::TryEvadeRadius(ai, mandokir, 14.0f);
}

bool ZgThekalBalanceAction::Execute(Event& event)
{
    Creature* highest = nullptr;
    float maxHp = 0.0f;
    for (uint32 e : { 14509u, 11347u, 11348u })
    {
        if (Creature* z = EncounterPrimitives::FindCreatureByEntry(bot, e, 65.0f))
        {
            if (z->GetHealthPercent() > maxHp)
            {
                maxHp = z->GetHealthPercent();
                highest = z;
            }
        }
    }
    return highest && EncounterPrimitives::TrySwitchTarget(ai, highest);
}

bool ZgThekalInterruptPurgeAction::Execute(Event& event)
{
    static constexpr uint32 kGreatHeal[] = { 24208u };
    static constexpr uint32 kBloodlust[] = { 24185u };
    for (uint32 e : { 14509u, 11347u, 11348u })
    {
        Creature* c = EncounterPrimitives::FindCreatureByEntry(bot, e, 45.0f);
        if (!c)
            continue;
        if (EncounterPrimitives::TryPriorityInterrupt(ai, c, kGreatHeal, 1))
            return true;
        if (EncounterPrimitives::TryPriorityPurge(ai, c, kBloodlust, 1))
            return true;
    }
    return false;
}

bool ZgThekalTranqAction::Execute(Event& event)
{
    Creature* thekal = EncounterPrimitives::FindCreatureByEntry(bot, 14509, 45.0f);
    return thekal && EncounterPrimitives::TryTranqShot(ai, thekal);
}

bool ZgThekalWallTankAction::Execute(Event& event)
{
    return MoveTo(309, -11700.8f, -1998.9f, 62.4f);
}

bool ZgArlokkMarkAction::Execute(Event& event)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || !m->HasAura(24210))
            continue;
        if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(1022) && sServerFacade.IsSpellReady(bot, 1022) && !PlayerbotAI::IsTank(m))
            return ai->CastSpell(1022 /*Blessing of Protection*/, m);
        if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(17) && !m->HasAura(6788))
            return ai->CastSpell(17 /*Power Word: Shield*/, m);
        if (bot->HasSpell(10917)) return ai->CastSpell(10917, m);
        if (bot->HasSpell(19750)) return ai->CastSpell(19750, m);
        if (bot->HasSpell(25357)) return ai->CastSpell(25357, m);
        if (bot->HasSpell(9858)) return ai->CastSpell(9858, m);
    }
    return false;
}

bool ZgArlokkProwlersAction::Execute(Event& event)
{
    Creature* prowler = EncounterPrimitives::FindCreatureByEntry(bot, 15101, 50.0f);
    if (!prowler)
        return false;
    EncounterPrimitives::TrySwitchTarget(ai, prowler);
    if (PlayerbotAI::IsTank(bot) && prowler->GetVictim() != bot)
        EncounterPrimitives::TrySnapTaunt(ai, prowler, false, true);
    return true;
}

bool ZgArlokkTauntWhirlwindAction::Execute(Event& event)
{
    Creature* arlokk = EncounterPrimitives::FindCreatureByEntry(bot, 14515, 45.0f);
    if (!arlokk)
        return false;
    if (PlayerbotAI::IsTank(bot) && arlokk->GetVictim() && arlokk->GetVictim() != bot)
    {
        EncounterPrimitives::TrySwitchTarget(ai, arlokk);
        return EncounterPrimitives::TrySnapTaunt(ai, arlokk, false, true);
    }
    if (!PlayerbotAI::IsTank(bot) && bot->IsWithinDistInMap(arlokk, 12.0f) && arlokk->HasAura(24236))
        return EncounterPrimitives::TryEvadeRadius(ai, arlokk, 14.0f);
    return false;
}

bool ZgJindoPriorityAction::Execute(Event& event)
{
    if (Creature* totem = EncounterPrimitives::FindCreatureByEntry(bot, 15112, 55.0f))
        return EncounterPrimitives::TrySwitchTarget(ai, totem);
    if (Creature* ward = EncounterPrimitives::FindCreatureByEntry(bot, 14987, 55.0f))
        return EncounterPrimitives::TrySwitchTarget(ai, ward);
    if (bot->HasAura(24306) && !PlayerbotAI::IsTank(bot))
    {
        if (Creature* shade = EncounterPrimitives::FindCreatureByEntry(bot, 14986, 55.0f))
            return EncounterPrimitives::TrySwitchTarget(ai, shade);
    }
    return false;
}

bool ZgJindoDispelAction::Execute(Event& event)
{
    if (bot->getClass() != CLASS_PRIEST && bot->getClass() != CLASS_PALADIN)
        return false;
    static constexpr uint32 kHex[] = { 24053u };
    float const maxRange = (bot->getClass() == CLASS_PALADIN) ? 40.0f : 30.0f;
    Unit* target = EncounterPrimitives::FindGroupMemberNeedingDispel(ai, DISPEL_MAGIC, kHex, 1, nullptr, 0, true, maxRange);
    return target && EncounterPrimitives::TryPriorityDispel(ai, target, DISPEL_MAGIC);
}

bool ZgJindoSkeletonsAction::Execute(Event& event)
{
    Creature* skel = EncounterPrimitives::FindCreatureByEntry(bot, 14826, 45.0f);
    return skel && EncounterPrimitives::TrySwitchTarget(ai, skel);
}

bool ZgHakkarSpreadAction::Execute(Event& event)
{
    return EncounterPrimitives::TrySpreadFromAllies(ai, 11.5f, EncounterPrimitives::FindCreatureByEntry(bot, 14834, 80.0f));
}

bool ZgHakkarMcCcAction::Execute(Event& event)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
            continue;
        if (!m->HasAura(24327) && !m->HasAura(24178))
            continue;
        if (bot->getClass() == CLASS_MAGE && bot->HasSpell(12826) && ai->CastSpell(12826 /*Polymorph*/, m))
            return true;
        if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(10308) && sServerFacade.IsSpellReady(bot, 10308) && ai->CastSpell(10308 /*HoJ*/, m))
            return true;
        if (PlayerbotAI::IsTank(bot) && EncounterPrimitives::TrySnapTaunt(ai, m, false, true))
            return true;
    }
    return false;
}

bool ZgHakkarSonSoakAction::Execute(Event& event)
{
    if (Creature* cloud = EncounterPrimitives::FindCreatureByEntry(bot, 14989 /*Poisonous Cloud*/, 60.0f, false))
        return MoveTo(cloud->GetMapId(), cloud->GetPositionX(), cloud->GetPositionY(), cloud->GetPositionZ());

    Creature* son = EncounterPrimitives::FindCreatureByEntry(bot, 11357 /*Son of Hakkar*/, 80.0f, true);
    if (!son)
        return false;

    // Non-MT tank or Hunter pulls Son of Hakkar onto the raid; DPS focus-kills it near raid.
    if (PlayerbotAI::IsTank(bot) || !ai->IsHeal(bot))
    {
        Creature* hakkar = EncounterPrimitives::FindCreatureByEntry(bot, 14834, 80.0f, true);
        if (!hakkar || hakkar->GetVictim() != bot)
        {
            EncounterPrimitives::TrySwitchTarget(ai, son);
            if (PlayerbotAI::IsTank(bot) && son->GetVictim() != bot)
                EncounterPrimitives::TrySnapTaunt(ai, son, false, true);
            return true;
        }
    }
    return false;
}

bool ZgEdgeOfMadnessAction::Execute(Event& event)
{
    if (Creature* illusion = EncounterPrimitives::FindCreatureByEntry(bot, 15163, 65.0f))
        return EncounterPrimitives::TrySwitchTarget(ai, illusion);

    if (Creature* grilek = EncounterPrimitives::FindCreatureByEntry(bot, 15082, 55.0f))
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->HasAura(24648) && EncounterPrimitives::TryFreedomOnRoot(ai, m))
                    return true;
            }
        }
        if (grilek->HasAura(24646) && grilek->GetVictim() == bot && bot->IsWithinDistInMap(grilek, 10.0f))
            return EncounterPrimitives::TryEvadeRadius(ai, grilek, 14.0f);
    }

    if (EncounterPrimitives::FindCreatureByEntry(bot, 15083, 60.0f) &&
        (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_PALADIN))
    {
        static constexpr uint32 kHazzSleep[] = { 24664u };
        float const maxRange = (bot->getClass() == CLASS_PALADIN) ? 40.0f : 30.0f;
        if (Unit* target = EncounterPrimitives::FindGroupMemberNeedingDispel(ai, DISPEL_MAGIC, kHazzSleep, 1, nullptr, 0, true, maxRange))
            if (EncounterPrimitives::TryPriorityDispel(ai, target, DISPEL_MAGIC))
                return true;
    }

    if (Creature* renataki = EncounterPrimitives::FindCreatureByEntry(bot, 15084, 55.0f))
    {
        if (PlayerbotAI::IsTank(bot) && renataki->GetVictim() != bot)
            return EncounterPrimitives::TrySnapTaunt(ai, renataki, false, true);
        if (renataki->HasAura(24649) && bot->IsWithinDistInMap(renataki, 14.0f))
            return EncounterPrimitives::TryEvadeRadius(ai, renataki, 16.0f);
    }

    if (Creature* wushoolay = EncounterPrimitives::FindCreatureByEntry(bot, 15085, 60.0f))
    {
        if (bot->HasAura(25033))
            return EncounterPrimitives::TryEvadeRadius(ai, bot, 10.0f);
        return EncounterPrimitives::TrySpreadFromAllies(ai, 10.5f, wushoolay);
    }

    return false;
}

bool ZgGahzrankaAction::Execute(Event& event)
{
    Creature* gahz = EncounterPrimitives::FindCreatureByEntry(bot, 15114, 55.0f);
    if (!gahz)
        return false;
    if (PlayerbotAI::IsTank(bot) && gahz->GetVictim() != bot)
        return EncounterPrimitives::TrySnapTaunt(ai, gahz, false, true);
    if (!PlayerbotAI::IsTank(bot))
        return EncounterPrimitives::TrySpreadFromAllies(ai, 12.5f, gahz);
    return false;
}
