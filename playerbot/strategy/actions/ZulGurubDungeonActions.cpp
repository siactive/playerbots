#include "playerbot/playerbot.h"
#include "ZulGurubDungeonActions.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"

using namespace ai;

namespace
{
    Creature* FindZgCreatureAct(Player* bot, uint32 entry, float range, bool aliveOnly = true)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        Creature* best = nullptr;
        float bestDist = FLT_MAX;
        for (Unit* u : units)
        {
            if (!u || (aliveOnly && !u->IsAlive()))
                continue;
            float const d = bot->GetDistance(u);
            if (d < bestDist)
            {
                bestDist = d;
                best = static_cast<Creature*>(u);
            }
        }
        return best;
    }

    bool TryZgInterrupt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        static constexpr uint32 kInterrupts[] = { 6552u /*Pummel*/, 72u /*Shield Bash*/, 1766u /*Kick*/, 2139u /*Counterspell*/, 8042u /*Earth Shock*/, 15487u /*Silence*/ };
        for (uint32 id : kInterrupts)
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    bool TryZgTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        static constexpr uint32 kTaunts[] = { 355u, 6795u, 20736u, 20271u, 694u };
        for (uint32 id : kTaunts)
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    void SetZgTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;
        ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(target->GetObjectGuid());
        bot->SetSelectionGuid(target->GetObjectGuid());
    }

    bool SpreadAwayFromAllies(Player* bot, std::function<bool(uint32, float, float, float)> const& moveFn, float minDist)
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;
        float pushX = 0.0f;
        float pushY = 0.0f;
        int count = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            float const d = bot->GetDistance(m);
            if (d < minDist)
            {
                float dx = bot->GetPositionX() - m->GetPositionX();
                float dy = bot->GetPositionY() - m->GetPositionY();
                float len = std::sqrt(dx * dx + dy * dy);
                if (len < 0.2f)
                {
                    float const a = static_cast<float>(bot->GetObjectGuid().GetCounter() % 8) * (M_PI_F / 4.0f);
                    dx = std::cos(a);
                    dy = std::sin(a);
                    len = 1.0f;
                }
                pushX += dx / len;
                pushY += dy / len;
                ++count;
            }
        }
        if (!count)
            return false;
        float plen = std::sqrt(pushX * pushX + pushY * pushY);
        if (plen < 0.1f)
            return false;
        return moveFn(bot->GetMapId(),
                      bot->GetPositionX() + (pushX / plen) * minDist,
                      bot->GetPositionY() + (pushY / plen) * minDist,
                      bot->GetPositionZ());
    }
}

bool ZgJeklikInterruptHealAction::Execute(Event& event)
{
    Creature* jeklik = FindZgCreatureAct(bot, 14517, 45.0f);
    return jeklik && TryZgInterrupt(ai, bot, jeklik);
}

bool ZgJeklikBatsAction::Execute(Event& event)
{
    Creature* bat = FindZgCreatureAct(bot, 14965, 50.0f);
    if (!bat)
        return false;
    SetZgTarget(ai, bot, bat);
    return true;
}

bool ZgJeklikRangeAction::Execute(Event& event)
{
    Creature* jeklik = FindZgCreatureAct(bot, 14517, 30.0f);
    if (!jeklik)
        return false;
    float const angle = jeklik->GetAngle(bot);
    return MoveTo(jeklik->GetMapId(),
                  jeklik->GetPositionX() + std::cos(angle) * 24.0f,
                  jeklik->GetPositionY() + std::sin(angle) * 24.0f,
                  jeklik->GetPositionZ());
}

bool ZgVenoxisCobrasAction::Execute(Event& event)
{
    Creature* cobra = FindZgCreatureAct(bot, 11373, 55.0f);
    if (!cobra)
        return false;
    SetZgTarget(ai, bot, cobra);
    return true;
}

bool ZgVenoxisPurgeAction::Execute(Event& event)
{
    Creature* venoxis = FindZgCreatureAct(bot, 14507, 45.0f);
    if (!venoxis)
        return false;
    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(370))
        return ai->CastSpell(370 /*Purge*/, venoxis);
    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(988))
        return ai->CastSpell(988 /*Dispel Magic*/, venoxis);
    return false;
}

bool ZgVenoxisSpreadRangeAction::Execute(Event& event)
{
    Creature* venoxis = FindZgCreatureAct(bot, 14507, 60.0f);
    if (venoxis && (ai->IsRanged(bot) || ai->IsHeal(bot)) && !PlayerbotAI::IsTank(bot) && bot->IsWithinDistInMap(venoxis, 15.0f))
    {
        float const angle = venoxis->GetAngle(bot);
        return MoveTo(venoxis->GetMapId(),
                      venoxis->GetPositionX() + std::cos(angle) * 19.0f,
                      venoxis->GetPositionY() + std::sin(angle) * 19.0f,
                      venoxis->GetPositionZ());
    }
    return SpreadAwayFromAllies(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 11.0f);
}

bool ZgVenoxisPoisonDodgeAction::Execute(Event& event)
{
    Creature* venoxis = FindZgCreatureAct(bot, 14507, 45.0f);
    float const angle = venoxis ? (venoxis->GetAngle(bot) + M_PI_F / 3.0f) : bot->GetOrientation();
    return MoveTo(bot->GetMapId(),
                  bot->GetPositionX() + std::cos(angle) * 10.0f,
                  bot->GetPositionY() + std::sin(angle) * 10.0f,
                  bot->GetPositionZ());
}

bool ZgMarliSpidersAction::Execute(Event& event)
{
    Creature* spider = FindZgCreatureAct(bot, 15041, 65.0f);
    if (!spider)
        return false;
    SetZgTarget(ai, bot, spider);
    return true;
}

bool ZgMarliDrainLifeAction::Execute(Event& event)
{
    Creature* marli = FindZgCreatureAct(bot, 14510, 45.0f);
    if (!marli)
        return false;
    if (TryZgInterrupt(ai, bot, marli))
        return true;
    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(988))
        return ai->CastSpell(988, marli);
    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(370))
        return ai->CastSpell(370, marli);
    return false;
}

bool ZgMarliCleanseAction::Execute(Event& event)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    uint32 spellId = 0;
    if (bot->getClass() == CLASS_PALADIN) spellId = 4987;
    else if (bot->getClass() == CLASS_DRUID) spellId = bot->HasSpell(2893) ? 2893u : 8946u;
    else if (bot->getClass() == CLASS_SHAMAN) spellId = 526;
    if (!spellId || !bot->HasSpell(spellId))
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
            bot->GetDistance(m) <= 35.0f && (m->HasAura(24099) || m->HasAura(24111)))
            return ai->CastSpell(spellId, m);
    }
    return false;
}

bool ZgMarliFreedomTauntAction::Execute(Event& event)
{
    Creature* marli = FindZgCreatureAct(bot, 14510, 50.0f);
    if (!marli || !marli->GetVictim())
        return false;
    Unit* victim = marli->GetVictim();
    if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(1044) && victim->HasAura(24110))
        return ai->CastSpell(1044 /*Blessing of Freedom*/, victim);
    if (PlayerbotAI::IsTank(bot) && victim != bot)
        return TryZgTaunt(ai, bot, marli);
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
    Creature* ohgan = FindZgCreatureAct(bot, 14988, 55.0f);
    if (!ohgan || !PlayerbotAI::IsTank(bot))
        return false;
    SetZgTarget(ai, bot, ohgan);
    return TryZgTaunt(ai, bot, ohgan);
}

bool ZgMandokirTauntAction::Execute(Event& event)
{
    Creature* mandokir = FindZgCreatureAct(bot, 11382, 55.0f);
    if (!mandokir || !PlayerbotAI::IsTank(bot))
        return false;
    SetZgTarget(ai, bot, mandokir);
    return TryZgTaunt(ai, bot, mandokir);
}

bool ZgMandokirWhirlwindAction::Execute(Event& event)
{
    Creature* mandokir = FindZgCreatureAct(bot, 11382, 20.0f);
    if (!mandokir)
        return false;
    float const angle = mandokir->GetAngle(bot);
    return MoveTo(mandokir->GetMapId(),
                  mandokir->GetPositionX() + std::cos(angle) * 14.0f,
                  mandokir->GetPositionY() + std::sin(angle) * 14.0f,
                  mandokir->GetPositionZ());
}

bool ZgThekalBalanceAction::Execute(Event& event)
{
    Creature* highest = nullptr;
    float maxHp = 0.0f;
    for (uint32 e : { 14509u, 11347u, 11348u })
    {
        if (Creature* z = FindZgCreatureAct(bot, e, 65.0f))
        {
            if (z->GetHealthPercent() > maxHp)
            {
                maxHp = z->GetHealthPercent();
                highest = z;
            }
        }
    }
    if (!highest)
        return false;
    SetZgTarget(ai, bot, highest);
    return true;
}

bool ZgThekalInterruptPurgeAction::Execute(Event& event)
{
    for (uint32 e : { 14509u, 11347u, 11348u })
    {
        Creature* c = FindZgCreatureAct(bot, e, 45.0f);
        if (!c)
            continue;
        Spell* sp = c->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 24208 && TryZgInterrupt(ai, bot, c))
            return true;
        if (c->HasAura(24185))
        {
            if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(370) && ai->CastSpell(370, c))
                return true;
            if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(988) && ai->CastSpell(988, c))
                return true;
        }
    }
    return false;
}

bool ZgThekalTranqAction::Execute(Event& event)
{
    Creature* thekal = FindZgCreatureAct(bot, 14509, 45.0f);
    return thekal && bot->getClass() == CLASS_HUNTER && bot->HasSpell(19801) && ai->CastSpell(19801, thekal);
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
    Creature* prowler = FindZgCreatureAct(bot, 15101, 50.0f);
    if (!prowler)
        return false;
    SetZgTarget(ai, bot, prowler);
    if (PlayerbotAI::IsTank(bot) && prowler->GetVictim() != bot)
        TryZgTaunt(ai, bot, prowler);
    return true;
}

bool ZgArlokkTauntWhirlwindAction::Execute(Event& event)
{
    Creature* arlokk = FindZgCreatureAct(bot, 14515, 45.0f);
    if (!arlokk)
        return false;
    if (PlayerbotAI::IsTank(bot) && arlokk->GetVictim() && arlokk->GetVictim() != bot)
    {
        SetZgTarget(ai, bot, arlokk);
        return TryZgTaunt(ai, bot, arlokk);
    }
    if (!PlayerbotAI::IsTank(bot) && bot->IsWithinDistInMap(arlokk, 12.0f) && arlokk->HasAura(24236))
    {
        float const angle = arlokk->GetAngle(bot);
        return MoveTo(arlokk->GetMapId(),
                      arlokk->GetPositionX() + std::cos(angle) * 14.0f,
                      arlokk->GetPositionY() + std::sin(angle) * 14.0f,
                      arlokk->GetPositionZ());
    }
    return false;
}

bool ZgJindoPriorityAction::Execute(Event& event)
{
    if (Creature* totem = FindZgCreatureAct(bot, 15112, 55.0f))
    {
        SetZgTarget(ai, bot, totem);
        return true;
    }
    if (Creature* ward = FindZgCreatureAct(bot, 14987, 55.0f))
    {
        SetZgTarget(ai, bot, ward);
        return true;
    }
    if (bot->HasAura(24306) && !PlayerbotAI::IsTank(bot))
    {
        if (Creature* shade = FindZgCreatureAct(bot, 14986, 55.0f))
        {
            SetZgTarget(ai, bot, shade);
            return true;
        }
    }
    return false;
}

bool ZgJindoDispelAction::Execute(Event& event)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    uint32 const dispelSpell = (bot->getClass() == CLASS_PRIEST) ? 988u : 4987u;
    if (!bot->HasSpell(dispelSpell))
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
            bot->GetDistance(m) <= 35.0f && m->HasAura(24053))
            return ai->CastSpell(dispelSpell, m);
    }
    return false;
}

bool ZgJindoSkeletonsAction::Execute(Event& event)
{
    Creature* skel = FindZgCreatureAct(bot, 14826, 45.0f);
    if (!skel)
        return false;
    SetZgTarget(ai, bot, skel);
    return true;
}

bool ZgHakkarSpreadAction::Execute(Event& event)
{
    return SpreadAwayFromAllies(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 11.5f);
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
        if (PlayerbotAI::IsTank(bot) && TryZgTaunt(ai, bot, m))
            return true;
    }
    return false;
}

bool ZgHakkarSonSoakAction::Execute(Event& event)
{
    if (Creature* cloud = FindZgCreatureAct(bot, 14989 /*Poisonous Cloud*/, 60.0f, false))
        return MoveTo(cloud->GetMapId(), cloud->GetPositionX(), cloud->GetPositionY(), cloud->GetPositionZ());

    Creature* son = FindZgCreatureAct(bot, 11357 /*Son of Hakkar*/, 80.0f, true);
    if (!son)
        return false;

    // Non-MT tank or Hunter pulls Son of Hakkar onto the raid; DPS focus-kills it near raid.
    if (PlayerbotAI::IsTank(bot) || !ai->IsHeal(bot))
    {
        Creature* hakkar = FindZgCreatureAct(bot, 14834, 80.0f, true);
        if (!hakkar || hakkar->GetVictim() != bot)
        {
            SetZgTarget(ai, bot, son);
            if (PlayerbotAI::IsTank(bot) && son->GetVictim() != bot)
                TryZgTaunt(ai, bot, son);
            return true;
        }
    }
    return false;
}

bool ZgEdgeOfMadnessAction::Execute(Event& event)
{
    if (Creature* illusion = FindZgCreatureAct(bot, 15163, 65.0f))
    {
        SetZgTarget(ai, bot, illusion);
        return true;
    }

    if (Creature* grilek = FindZgCreatureAct(bot, 15082, 55.0f))
    {
        if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(1044))
        {
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (m && m->HasAura(24648))
                        return ai->CastSpell(1044, m);
                }
            }
        }
        if (grilek->HasAura(24646) && grilek->GetVictim() == bot && bot->IsWithinDistInMap(grilek, 10.0f))
        {
            float const angle = grilek->GetAngle(bot);
            return MoveTo(grilek->GetMapId(),
                          grilek->GetPositionX() + std::cos(angle) * 14.0f,
                          grilek->GetPositionY() + std::sin(angle) * 14.0f,
                          grilek->GetPositionZ());
        }
    }

    if (Creature* hazz = FindZgCreatureAct(bot, 15083, 60.0f))
    {
        if (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_PALADIN)
        {
            uint32 const sp = (bot->getClass() == CLASS_PRIEST) ? 988u : 4987u;
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (m && m->HasAura(24664))
                        return ai->CastSpell(sp, m);
                }
            }
        }
    }

    if (Creature* renataki = FindZgCreatureAct(bot, 15084, 55.0f))
    {
        if (PlayerbotAI::IsTank(bot) && renataki->GetVictim() != bot)
            return TryZgTaunt(ai, bot, renataki);
        if (renataki->HasAura(24649) && bot->IsWithinDistInMap(renataki, 14.0f))
        {
            float const angle = renataki->GetAngle(bot);
            return MoveTo(renataki->GetMapId(),
                          renataki->GetPositionX() + std::cos(angle) * 16.0f,
                          renataki->GetPositionY() + std::sin(angle) * 16.0f,
                          renataki->GetPositionZ());
        }
    }

    if (FindZgCreatureAct(bot, 15085, 60.0f))
    {
        if (bot->HasAura(25033))
            return MoveTo(bot->GetMapId(), bot->GetPositionX() + 10.0f, bot->GetPositionY(), bot->GetPositionZ());
        return SpreadAwayFromAllies(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 10.5f);
    }

    return false;
}

bool ZgGahzrankaAction::Execute(Event& event)
{
    Creature* gahz = FindZgCreatureAct(bot, 15114, 55.0f);
    if (!gahz)
        return false;
    if (PlayerbotAI::IsTank(bot) && gahz->GetVictim() != bot)
        return TryZgTaunt(ai, bot, gahz);
    if (!PlayerbotAI::IsTank(bot))
        return SpreadAwayFromAllies(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 12.5f);
    return false;
}
