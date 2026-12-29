#include "playerbot/playerbot.h"
#include "ScarletMonasteryDungeonActions.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"
#include <cmath>

using namespace ai;

namespace
{
    Creature* FindSmCreatureAct(Player* bot, uint32 entry, float range)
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
            if (!u || !u->IsAlive())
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

    void RecallSmPet(Player* bot)
    {
        if (!bot)
            return;
        if (Pet* pet = bot->GetPet())
        {
            if (pet->IsInWorld() && sServerFacade.IsAlive(pet))
            {
                pet->AttackStop(true, true);
                if (pet->AI())
                    pet->AI()->SetReactState(REACT_PASSIVE);
                if (CharmInfo* charmInfo = pet->GetCharmInfo())
                {
                    charmInfo->SetIsRetreating(true);
                    charmInfo->SetCommandState(COMMAND_FOLLOW);
                }
                pet->GetMotionMaster()->Clear(false, true);
                pet->GetMotionMaster()->MoveFollow(bot, PET_FOLLOW_DIST, PET_FOLLOW_ANGLE);
            }
        }
    }

    bool RestoreSmPet(Player* bot)
    {
        if (!bot)
            return false;
        Pet* pet = bot->GetPet();
        if (!pet || !pet->IsInWorld() || !sServerFacade.IsAlive(pet))
            return false;
        if (pet->AI() && pet->AI()->GetReactState() == REACT_PASSIVE)
        {
            pet->AI()->SetReactState(REACT_DEFENSIVE);
            if (CharmInfo* charmInfo = pet->GetCharmInfo())
                charmInfo->SetIsRetreating(false);
            return true;
        }
        return false;
    }

    void SetSmTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;
        ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(target->GetObjectGuid());
        bot->SetSelectionGuid(target->GetObjectGuid());
    }

    bool TrySmInterrupt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        static constexpr uint32 kInterrupts[] = {
            6552u, 6554u,                                                 // Pummel
            72u, 1671u, 1672u,                                            // Shield Bash
            1766u, 1767u, 1768u, 1769u,                                   // Kick
            2139u,                                                        // Counterspell
            8042u, 8044u, 8045u, 8046u, 10412u, 10413u, 10414u,           // Earth Shock
            15487u                                                        // Silence
        };
        for (uint32 id : kInterrupts)
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    bool TrySmPurgeEnemy(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (bot->getClass() == CLASS_SHAMAN)
        {
            for (uint32 id : { 8012u, 370u })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        if (bot->getClass() == CLASS_PRIEST)
        {
            for (uint32 id : { 988u, 527u })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        return false;
    }

    bool TrySmDispelPartyAura(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_PRIEST)
            spellId = bot->HasSpell(988) ? 988u : (bot->HasSpell(527) ? 527u : 0u);
        else if (bot->getClass() == CLASS_PALADIN)
            spellId = bot->HasSpell(4987) ? 4987u : 0u;
        if (!spellId || !sServerFacade.IsSpellReady(bot, spellId))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return false;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->GetDistance(member) > 35.0f)
                continue;
            for (uint32 auraId : auraIds)
            {
                if (member->HasAura(auraId) && ai->CastSpell(spellId, member))
                    return true;
            }
        }
        return false;
    }

    bool TrySmDecursePartyAura(PlayerbotAI* ai, Player* bot, uint32 auraId)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_MAGE)
            spellId = bot->HasSpell(475) ? 475u : 0u;
        else if (bot->getClass() == CLASS_DRUID)
            spellId = bot->HasSpell(2782) ? 2782u : 0u;
        if (!spellId || !sServerFacade.IsSpellReady(bot, spellId))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return bot->HasAura(auraId) && ai->CastSpell(spellId, bot);

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->GetDistance(member) <= 35.0f && member->HasAura(auraId) && ai->CastSpell(spellId, member))
                return true;
        }
        return false;
    }

    bool TrySmTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        for (uint32 id : { 355u /*Taunt*/, 6795u /*Growl*/, 694u /*Mocking Blow*/ })
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    void ComputeClampedRoomEvade(Unit const* boss, Player const* bot, float roomX, float roomY, float roomZ,
                                 float safeDistFromBoss, float maxRoomRadius, float& outX, float& outY, float& outZ)
    {
        float angle = boss->GetAngle(bot);
        float candX = boss->GetPositionX() + std::cos(angle) * safeDistFromBoss;
        float candY = boss->GetPositionY() + std::sin(angle) * safeDistFromBoss;

        // If moving directly away hits the room wall too close to the boss, pick the opposite side toward room center.
        float const rdx = candX - roomX;
        float const rdy = candY - roomY;
        float const rlen = std::sqrt(rdx * rdx + rdy * rdy);
        if (rlen > maxRoomRadius)
        {
            float const oppAngle = boss->GetAngle(roomX, roomY);
            candX = boss->GetPositionX() + std::cos(oppAngle) * safeDistFromBoss;
            candY = boss->GetPositionY() + std::sin(oppAngle) * safeDistFromBoss;
            float const odx = candX - roomX;
            float const ody = candY - roomY;
            float const olen = std::sqrt(odx * odx + ody * ody);
            if (olen > maxRoomRadius && olen > 0.01f)
            {
                candX = roomX + (odx / olen) * maxRoomRadius;
                candY = roomY + (ody / olen) * maxRoomRadius;
            }
        }
        outX = candX;
        outY = candY;
        outZ = roomZ;
    }
}

bool SmDoanEvadeAction::Execute(Event& event)
{
    Creature* doan = FindSmCreatureAct(bot, 6487, 55.0f);
    if (!doan)
        return false;

    RecallSmPet(bot);
    bot->AttackStop();

    if (bot->GetDistance(doan) >= 17.5f)
        return true;

    ai->InterruptSpell(true);
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    ComputeClampedRoomEvade(doan, bot, 148.3f, -428.7f, 18.5f, 19.0f, 24.0f, tx, ty, tz);
    return MoveTo(189, tx, ty, tz);
}

bool SmDoanRestorePetAction::Execute(Event& event)
{
    return RestoreSmPet(bot);
}

bool SmDoanDispelAction::Execute(Event& event)
{
    return TrySmDispelPartyAura(ai, bot, { 13323u /*Polymorph*/, 8988u /*Silence*/ });
}

bool SmHerodEvadeAction::Execute(Event& event)
{
    Creature* herod = FindSmCreatureAct(bot, 3975, 55.0f);
    if (!herod)
        return false;

    RecallSmPet(bot);
    bot->AttackStop();

    if (bot->GetDistance(herod) >= 13.0f)
        return true;

    ai->InterruptSpell(true);
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    ComputeClampedRoomEvade(herod, bot, 1965.1f, -431.6f, 6.3f, 15.0f, 24.0f, tx, ty, tz);
    return MoveTo(189, tx, ty, tz);
}

bool SmHerodRestorePetAction::Execute(Event& event)
{
    return RestoreSmPet(bot);
}

bool SmFairbanksInterruptAction::Execute(Event& event)
{
    Creature* fairbanks = FindSmCreatureAct(bot, 4542, 40.0f);
    return fairbanks && TrySmInterrupt(ai, bot, fairbanks);
}

bool SmFairbanksPurgeAction::Execute(Event& event)
{
    Creature* fairbanks = FindSmCreatureAct(bot, 4542, 40.0f);
    return fairbanks && TrySmPurgeEnemy(ai, bot, fairbanks);
}

bool SmFairbanksDecurseAction::Execute(Event& event)
{
    return TrySmDecursePartyAura(ai, bot, 8282u /*Curse of Blood*/);
}

bool SmFairbanksDispelAction::Execute(Event& event)
{
    return TrySmDispelPartyAura(ai, bot, { 8399u /*Sleep*/, 12096u /*Fear*/ });
}

bool SmCathedralInterruptAction::Execute(Event& event)
{
    Creature* whitemane = FindSmCreatureAct(bot, 3977, 45.0f);
    return whitemane && TrySmInterrupt(ai, bot, whitemane);
}

bool SmCathedralSwitchWhitemaneAction::Execute(Event& event)
{
    Creature* whitemane = FindSmCreatureAct(bot, 3977, 65.0f);
    if (!whitemane)
        return false;
    SetSmTarget(ai, bot, whitemane);
    return true;
}

bool SmCathedralTankBothAction::Execute(Event& event)
{
    Creature* whitemane = FindSmCreatureAct(bot, 3977, 50.0f);
    if (!whitemane || !PlayerbotAI::IsTank(bot))
        return false;
    SetSmTarget(ai, bot, whitemane);
    return TrySmTaunt(ai, bot, whitemane);
}

bool SmCathedralPurgeAction::Execute(Event& event)
{
    Creature* whitemane = FindSmCreatureAct(bot, 3977, 45.0f);
    return whitemane && TrySmPurgeEnemy(ai, bot, whitemane);
}

bool SmCathedralDispelMcAction::Execute(Event& event)
{
    return TrySmDispelPartyAura(ai, bot, { 14515u /*Dominate Mind*/ });
}
