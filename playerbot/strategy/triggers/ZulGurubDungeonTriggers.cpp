#include "playerbot/playerbot.h"
#include "ZulGurubDungeonTriggers.h"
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
    Creature* FindZgCreature(Player* bot, uint32 entry, float range, bool aliveOnly = true)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        for (Unit* u : units)
        {
            if (u && (!aliveOnly || u->IsAlive()))
                return static_cast<Creature*>(u);
        }
        return nullptr;
    }

    bool IsBotTooCloseToAlly(Player* bot, float minDist)
    {
        if (!bot)
            return false;
        Group* group = bot->GetGroup();
        if (!group)
            return false;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->GetDistance(member) < minDist)
                return true;
        }
        return false;
    }

    bool IsZgGate(Player* bot)
    {
        return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309;
    }
}

bool ZgStartThekalTrigger::IsActive()
{
    if (!IsZgGate(bot) || ai->HasStrategy("thekal", BotState::BOT_STATE_COMBAT))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (const ObjectGuid& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (u && (u->GetEntry() == 14509 || u->GetEntry() == 11347 || u->GetEntry() == 11348))
            return true;
    }
    return false;
}

bool ZgStartEdgeOfMadnessTrigger::IsActive()
{
    if (!IsZgGate(bot) || ai->HasStrategy("edge of madness", BotState::BOT_STATE_COMBAT))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (const ObjectGuid& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (u && u->GetEntry() >= 15082 && u->GetEntry() <= 15085)
            return true;
    }
    return false;
}

bool ZgJeklikInterruptHealTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* jeklik = FindZgCreature(bot, 14517, 45.0f);
    if (!jeklik)
        return false;
    Spell* sp = jeklik->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    return sp && sp->m_spellInfo && (sp->m_spellInfo->Id == 23954 || sp->m_spellInfo->Id == 23953);
}

bool ZgJeklikBatsTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    return FindZgCreature(bot, 14965 /*Frenzied Bloodseeker Bat*/, 50.0f) != nullptr;
}

bool ZgJeklikRangeTrigger::IsActive()
{
    if (!IsZgGate(bot) || PlayerbotAI::IsTank(bot) || (!ai->IsRanged(bot) && !ai->IsHeal(bot)))
        return false;
    Creature* jeklik = FindZgCreature(bot, 14517, 25.0f);
    return jeklik && bot->IsWithinDistInMap(jeklik, 20.0f);
}

bool ZgVenoxisCobrasTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (cur && cur->GetEntry() == 11373 && cur->IsAlive())
        return false;
    return FindZgCreature(bot, 11373 /*Razzashi Cobra*/, 55.0f) != nullptr;
}

bool ZgVenoxisPurgeTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_SHAMAN && cls != CLASS_PRIEST)
        return false;
    Creature* venoxis = FindZgCreature(bot, 14507, 45.0f);
    return venoxis && venoxis->HasAura(23895 /*Renew*/);
}

bool ZgVenoxisSpreadRangeTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* venoxis = FindZgCreature(bot, 14507, 60.0f);
    if (!venoxis)
        return false;
    if ((ai->IsRanged(bot) || ai->IsHeal(bot)) && !PlayerbotAI::IsTank(bot) && bot->IsWithinDistInMap(venoxis, 15.0f))
        return true;
    return IsBotTooCloseToAlly(bot, 10.0f);
}

bool ZgVenoxisPoisonDodgeTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    return bot->HasAura(23861 /*Poison Cloud*/);
}

bool ZgMarliSpidersTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (cur && cur->GetEntry() == 15041 && cur->IsAlive())
        return false;
    return FindZgCreature(bot, 15041 /*Spawn of Mar'li*/, 65.0f) != nullptr;
}

bool ZgMarliDrainLifeTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* marli = FindZgCreature(bot, 14510, 45.0f);
    if (!marli)
        return false;
    Spell* sp = marli->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    return (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 24300) || marli->HasAura(24300);
}

bool ZgMarliCleanseTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_DRUID && cls != CLASS_PALADIN && cls != CLASS_SHAMAN)
        return false;
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
            bot->GetDistance(m) <= 35.0f && (m->HasAura(24099) || m->HasAura(24111)))
            return true;
    }
    return false;
}

bool ZgMarliFreedomTauntTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* marli = FindZgCreature(bot, 14510, 50.0f);
    if (!marli)
        return false;
    Unit* victim = marli->GetVictim();
    if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(1044) && victim && victim->HasAura(24110))
        return true;
    return PlayerbotAI::IsTank(bot) && victim && victim != bot && victim->HasAura(24110);
}

bool ZgMandokirGazeFreezeTrigger::IsActive()
{
    return IsZgGate(bot) && bot->HasAura(24314 /*Threatening Gaze*/);
}

bool ZgMandokirOhganTrigger::IsActive()
{
    if (!IsZgGate(bot) || !PlayerbotAI::IsTank(bot))
        return false;
    Creature* ohgan = FindZgCreature(bot, 14988, 55.0f);
    return ohgan && ohgan->GetVictim() != bot && ohgan->GetHealthPercent() > 15.0f;
}

bool ZgMandokirTauntTrigger::IsActive()
{
    if (!IsZgGate(bot) || !PlayerbotAI::IsTank(bot))
        return false;
    Creature* mandokir = FindZgCreature(bot, 11382, 55.0f);
    if (!mandokir)
        return false;
    Unit* victim = mandokir->GetVictim();
    return victim && victim != bot && !PlayerbotAI::IsTank(dynamic_cast<Player*>(victim));
}

bool ZgMandokirWhirlwindTrigger::IsActive()
{
    if (!IsZgGate(bot) || PlayerbotAI::IsTank(bot))
        return false;
    Creature* mandokir = FindZgCreature(bot, 11382, 16.0f);
    return mandokir && (mandokir->HasAura(13736) || (mandokir->GetCurrentSpell(CURRENT_GENERIC_SPELL) && mandokir->GetCurrentSpell(CURRENT_GENERIC_SPELL)->m_spellInfo->Id == 13736));
}

bool ZgThekalBalanceTrigger::IsActive()
{
    if (!IsZgGate(bot) || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot))
        return false;

    Creature* cThekal = FindZgCreature(bot, 14509, 65.0f);
    if (!cThekal || cThekal->GetEntry() != 14509)
        return false;
    Creature* cLorkhan = FindZgCreature(bot, 11347, 65.0f);
    Creature* cZath = FindZgCreature(bot, 11348, 65.0f);

    float minHp = 100.0f;
    float maxHp = 0.0f;
    Creature* highest = nullptr;
    for (Creature* z : { cThekal, cLorkhan, cZath })
    {
        if (!z || !z->IsAlive() || !z->IsInCombat())
            continue;
        float const hp = z->GetHealthPercent();
        minHp = std::min(minHp, hp);
        if (hp > maxHp)
        {
            maxHp = hp;
            highest = z;
        }
    }

    if (!highest || (maxHp - minHp) <= 8.0f)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return cur != highest;
}

bool ZgThekalInterruptPurgeTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    for (uint32 e : { 14509u, 11347u, 11348u })
    {
        Creature* c = FindZgCreature(bot, e, 45.0f);
        if (!c)
            continue;
        Spell* sp = c->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 24208 /*Great Heal*/)
            return true;
        if (c->HasAura(24185 /*Bloodlust*/) && (bot->getClass() == CLASS_SHAMAN || bot->getClass() == CLASS_PRIEST))
            return true;
    }
    return false;
}

bool ZgThekalTranqTrigger::IsActive()
{
    if (!IsZgGate(bot) || bot->getClass() != CLASS_HUNTER || !bot->HasSpell(19801) || !sServerFacade.IsSpellReady(bot, 19801))
        return false;
    Creature* thekal = FindZgCreature(bot, 14509, 45.0f);
    return thekal && thekal->HasAura(23128 /*Frenzy*/);
}

bool ZgThekalWallTankTrigger::IsActive()
{
    if (!IsZgGate(bot) || !PlayerbotAI::IsTank(bot))
        return false;
    Creature* thekal = FindZgCreature(bot, 14509, 40.0f);
    if (!thekal || thekal->GetVictim() != bot)
        return false;
    return thekal->HasAura(24169) && !bot->IsWithinDist3d(-11700.8f, -1998.9f, 62.4f, 12.0f);
}

bool ZgArlokkMarkTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_PRIEST && cls != CLASS_PALADIN && !ai->IsHeal(bot))
        return false;
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
            bot->GetDistance(m) <= 40.0f && m->HasAura(24210 /*Mark of Arlokk*/))
            return true;
    }
    return false;
}

bool ZgArlokkProwlersTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    return FindZgCreature(bot, 15101 /*Zulian Prowler*/, 50.0f) != nullptr;
}

bool ZgArlokkTauntWhirlwindTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* arlokk = FindZgCreature(bot, 14515, 45.0f);
    if (!arlokk)
        return false;
    if (PlayerbotAI::IsTank(bot) && arlokk->GetVictim() && arlokk->GetVictim() != bot)
        return true;
    if (!PlayerbotAI::IsTank(bot) && bot->IsWithinDistInMap(arlokk, 12.0f) && arlokk->HasAura(24236))
        return true;
    return false;
}

bool ZgJindoPriorityTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    uint32 const curEntry = (cur && cur->IsAlive()) ? cur->GetEntry() : 0;

    if (FindZgCreature(bot, 15112 /*Brain Wash Totem*/, 55.0f))
        return curEntry != 15112;
    if (FindZgCreature(bot, 14987 /*Powerful Healing Ward*/, 55.0f))
        return curEntry != 14987;
    if (bot->HasAura(24306 /*Delusions of Jin'do*/) && !PlayerbotAI::IsTank(bot) &&
        FindZgCreature(bot, 14986 /*Shade of Jin'do*/, 55.0f))
        return curEntry != 14986;

    return false;
}

bool ZgJindoDispelTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_PRIEST && cls != CLASS_PALADIN)
        return false;
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
            bot->GetDistance(m) <= 35.0f && m->HasAura(24053 /*Hex*/))
            return true;
    }
    return false;
}

bool ZgJindoSkeletonsTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    return FindZgCreature(bot, 14826 /*Sacrificial Troll*/, 45.0f) != nullptr;
}

bool ZgHakkarSpreadTrigger::IsActive()
{
    if (!IsZgGate(bot) || PlayerbotAI::IsTank(bot))
        return false;
    if (bot->HasAura(24321 /*Poisonous Blood*/) || FindZgCreature(bot, 14989 /*Poisonous Cloud*/, 25.0f))
        return false;
    return IsBotTooCloseToAlly(bot, 11.0f);
}

bool ZgHakkarMcCcTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Group* group = bot->GetGroup();
    if (!group)
        return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (m && m != bot && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
            bot->GetDistance(m) <= 40.0f && (m->HasAura(24327) || m->HasAura(24178)))
            return true;
    }
    return false;
}

bool ZgHakkarSonSoakTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* hakkar = FindZgCreature(bot, 14834, 80.0f);
    if (hakkar && hakkar->GetVictim() == bot)
        return false;
    if (bot->HasAura(24321 /*Poisonous Blood*/))
        return false;
    if (FindZgCreature(bot, 14989 /*Poisonous Cloud*/, 60.0f, false))
        return true;
    if (FindZgCreature(bot, 11357 /*Son of Hakkar*/, 80.0f, true))
        return true;
    return false;
}

bool ZgEdgeOfMadnessTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    if (FindZgCreature(bot, 15163 /*Nightmare Illusion*/, 65.0f))
        return true;
    if (Creature* grilek = FindZgCreature(bot, 15082, 55.0f))
    {
        if (grilek->HasAura(24646 /*Avatar*/) && grilek->GetVictim() == bot && bot->IsWithinDistInMap(grilek, 10.0f))
            return true;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && m->HasAura(24648))
                    return true;
            }
        }
    }
    if (FindZgCreature(bot, 15083, 60.0f))
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && m->HasAura(24664 /*Sleep*/))
                    return true;
            }
        }
    }
    if (Creature* renataki = FindZgCreature(bot, 15084, 55.0f))
    {
        if (PlayerbotAI::IsTank(bot) && renataki->GetVictim() && renataki->GetVictim() != bot)
            return true;
        if (renataki->HasAura(24649 /*Thousand Blades*/) && bot->IsWithinDistInMap(renataki, 14.0f))
            return true;
    }
    if (Creature* wush = FindZgCreature(bot, 15085, 60.0f))
    {
        if (bot->HasAura(25033 /*Lightning Cloud*/) || IsBotTooCloseToAlly(bot, 10.0f))
            return true;
    }
    return false;
}

bool ZgGahzrankaTrigger::IsActive()
{
    if (!IsZgGate(bot))
        return false;
    Creature* gahz = FindZgCreature(bot, 15114, 55.0f);
    if (!gahz)
        return false;
    if (PlayerbotAI::IsTank(bot) && gahz->GetVictim() && gahz->GetVictim() != bot)
        return true;
    if (!PlayerbotAI::IsTank(bot) && IsBotTooCloseToAlly(bot, 12.0f))
        return true;
    return false;
}
