#include "playerbot/playerbot.h"
#include "BossEncounterDriver.h"
#include "EncounterPrimitives.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Entities/Creature.h"
#include "Entities/Pet.h"
#include "Groups/Group.h"
#include "Maps/GridDefines.h"
#include "Maps/Map.h"
#include "Maps/MapManager.h"
#include "MotionGenerators/MotionMaster.h"
#include "Spells/Spell.h"
#include "Spells/SpellMgr.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    constexpr uint32 kDispelMagic   = (1u << DISPEL_MAGIC);
    constexpr uint32 kDispelCurse   = (1u << DISPEL_CURSE);
    constexpr uint32 kDispelDisease = (1u << DISPEL_DISEASE);
    constexpr uint32 kDispelPoison  = (1u << DISPEL_POISON);

    bool IsBotIncapacitated(Player const* bot)
    {
        return !bot || !bot->IsInWorld() || !bot->IsAlive() ||
               bot->hasUnitState(UNIT_STAT_STUNNED) || bot->HasAuraType(SPELL_AURA_MOD_STUN) ||
               bot->HasAura(6432 /*Smite Stomp*/);
    }

    bool IsNonTankVictim(Unit const* mob, Player const* selfBot)
    {
        if (!mob || !mob->IsInCombat())
            return false;
        Unit* victim = mob->GetVictim();
        if (!victim || victim == selfBot)
            return false;
        if (victim->IsPlayer())
            return !PlayerbotAI::IsTank(static_cast<Player*>(victim));
        return true;
    }

    bool IsAttackableCreature(Player const* bot, Creature const* c)
    {
        return bot && c && c->IsInWorld() && c->IsAlive() &&
               !c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING) &&
               !c->HasAura(642 /*Divine Shield*/) &&
               !c->HasAura(9438 /*Arcane Bubble*/) &&
               bot->CanAttack(c);
    }

    bool MoveBotToPoint(PlayerbotAI* ai, Player* bot, float x, float y, float z)
    {
        if (!ai || !bot || !bot->IsInWorld() || !ai->CanMove())
            return false;
        Map* map = bot->GetMap();
        if (!map || !MaNGOS::IsValidMapCoord(x, y))
            return false;

        float targetZ = z;
        if (!map->GetHeightInRange(x, y, targetZ, 6.0f))
            targetZ = bot->GetPositionZ();

        bot->GetMotionMaster()->MovePoint(0, x, y, targetZ, FORCED_MOVEMENT_RUN, true);
        return true;
    }

    bool TryTankMitigation(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || IsBotIncapacitated(bot) || !PlayerbotAI::IsTank(bot))
            return false;

        if (bot->getClass() == CLASS_WARRIOR)
        {
            if (bot->HasSpell(2565) && !bot->HasAura(2565) && sServerFacade.IsSpellReady(bot, 2565) &&
                ai->CastSpell(2565 /*Shield Block*/, bot))
                return true;

            if (bot->GetHealthPercent() < 55.0f)
            {
                for (uint32 id : { 871u /*Shield Wall*/, 12975u /*Last Stand*/ })
                {
                    if (bot->HasSpell(id) && !bot->HasAura(id) && sServerFacade.IsSpellReady(bot, id) &&
                        ai->CastSpell(id, bot))
                        return true;
                }
            }
        }
        else if (bot->getClass() == CLASS_DRUID)
        {
            for (uint32 id : { 22812u /*Barkskin*/, 22842u /*Frenzied Regen*/ })
            {
                if (bot->HasSpell(id) && !bot->HasAura(id) && sServerFacade.IsSpellReady(bot, id) &&
                    ai->CastSpell(id, bot))
                    return true;
            }
        }
        return false;
    }

    bool IsNatureOnlyRangedCaster(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_SHAMAN && ai->IsRanged(bot))
            return true;
        if (cls == CLASS_DRUID && ai->IsRanged(bot) &&
            bot->GetShapeshiftForm() != FORM_BEAR &&
            bot->GetShapeshiftForm() != FORM_DIREBEAR &&
            bot->GetShapeshiftForm() != FORM_CAT)
            return true;
        return false;
    }

    float AngleDiffAbs(float a, float b)
    {
        float diff = std::fabs(MapManager::NormalizeOrientation(a - b));
        if (diff > M_PI_F)
            diff = 2.0f * M_PI_F - diff;
        return diff;
    }

    bool IsInFrontCone(Unit const* boss, Player const* bot, float maxDist, float halfConeRad)
    {
        if (!boss || !bot || bot->GetDistance(boss) > maxDist)
            return false;
        return AngleDiffAbs(boss->GetAngle(bot), boss->GetOrientation()) <= halfConeRad;
    }

    bool IsInRearCone(Unit const* boss, Player const* bot, float maxDist, float halfConeRad)
    {
        if (!boss || !bot || bot->GetDistance(boss) > maxDist)
            return false;
        return AngleDiffAbs(boss->GetAngle(bot), boss->GetOrientation() + M_PI_F) <= halfConeRad;
    }

    // -------------------------------------------------------------------------
    // Custom Tick Hooks (strictly for bespoke 5-man & world boss quirks)
    // -------------------------------------------------------------------------

    // RFC: Taragaman (11520) — melee DPS <40% HP steps out of Fire Nova; tank re-closes after Uppercut knockback.
    bool TickRfcTaragaman(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot))
            return false;

        if (PlayerbotAI::IsTank(bot))
        {
            if (bot->GetDistance(boss) > ATTACK_DISTANCE + 1.5f && !sServerFacade.isMoving(bot))
                return MoveBotToPoint(ai, bot, boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ());
            return false;
        }

        if (!PlayerbotAI::IsHeal(bot) && ai->IsMelee(bot) && bot->GetHealthPercent() < 40.0f && bot->GetDistance(boss) < 11.0f)
        {
            bot->AttackStop();
            return EncounterPrimitives::TryEvadeRadius(ai, boss, 12.5f);
        }

        return false;
    }

    // Deadmines: Sneed (642/643) — swap & taunt when Sneed ejects from Shredder + disarmed tank threat (6713).
    bool TickDeadmSneedEject(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        Creature* sneed = EncounterPrimitives::FindCreatureByEntry(bot, 643, 45.0f, true, false);
        if (!sneed || !bot->CanAttack(sneed))
            return false;

        if (PlayerbotAI::IsTank(bot))
        {
            if (sneed->GetVictim() != bot && EncounterPrimitives::TrySnapTaunt(ai, sneed, false, true))
                return true;

            if (bot->HasAura(6713 /*Disarm*/) || bot->HasAuraType(SPELL_AURA_MOD_DISARM))
            {
                if (bot->getClass() == CLASS_WARRIOR)
                {
                    if (bot->HasSpell(2565) && !bot->HasAura(2565) && sServerFacade.IsSpellReady(bot, 2565) &&
                        ai->CastSpell(2565 /*Shield Block*/, bot))
                        return true;
                    for (uint32 id : { 6572u /*Revenge*/, 6343u /*Thunder Clap*/, 1160u /*Demo Shout*/ })
                    {
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, sneed))
                            return true;
                    }
                }
            }

            return EncounterPrimitives::TrySwitchTarget(ai, sneed);
        }

        if (!PlayerbotAI::IsHeal(bot))
            return EncounterPrimitives::TrySwitchTarget(ai, sneed);

        return false;
    }

    // Deadmines: Mr. Smite (646) — after chest stomp stun (6432), tank re-acquires, closes gap, mitigates Hammer (6436).
    bool TickDeadmSmiteReacquire(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot) || !PlayerbotAI::IsTank(bot))
            return false;

        if (boss->GetVictim() != bot && EncounterPrimitives::TrySnapTaunt(ai, boss))
            return true;

        if (boss->GetHealthPercent() < 66.0f && bot->GetDistance(boss) > ATTACK_DISTANCE + 1.5f && !sServerFacade.isMoving(bot))
            return MoveBotToPoint(ai, bot, boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ());

        if ((boss->GetHealthPercent() < 34.0f || boss->HasAura(6436 /*Smite's Hammer*/)) && TryTankMitigation(ai, bot))
            return true;

        return false;
    }

    // Deadmines: VanCleef (639) — target/taunt unstealthed Defias Blackguards (636), healer-attackers first.
    bool TickDeadmVanCleefAdds(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot))
            return false;

        AiObjectContext* ctx = ai->GetAiObjectContext();
        Creature* bestOnHealer = nullptr;
        Creature* bestAny = nullptr;
        float bestHealerDist = 45.0f;
        float bestAnyDist = 45.0f;

        if (ctx)
        {
            std::list<ObjectGuid> const attackers = ctx->GetValue<std::list<ObjectGuid>>("attackers")->Get();
            for (ObjectGuid const& g : attackers)
            {
                Creature* c = ai->GetCreature(g);
                if (!c || c->GetEntry() != 636 /*Defias Blackguard*/ || !IsAttackableCreature(bot, c))
                    continue;
                if (c->HasAura(6408) || c->HasAura(8874) || c->HasStealthAura())
                    continue;

                float const d = bot->GetDistance(c);
                Unit* v = c->GetVictim();
                if (v && v->IsPlayer() && PlayerbotAI::IsHeal(static_cast<Player*>(v)) && d < bestHealerDist)
                {
                    bestHealerDist = d;
                    bestOnHealer = c;
                }
                if (d < bestAnyDist)
                {
                    bestAnyDist = d;
                    bestAny = c;
                }
            }
        }

        Creature* add = bestOnHealer ? bestOnHealer : bestAny;
        if (!add)
            return false;

        if (PlayerbotAI::IsTank(bot))
        {
            if (IsNonTankVictim(add, bot))
            {
                EncounterPrimitives::TrySwitchTarget(ai, add);
                return EncounterPrimitives::TrySnapTaunt(ai, add);
            }
            return false;
        }

        if (!PlayerbotAI::IsHeal(bot))
            return EncounterPrimitives::TrySwitchTarget(ai, add);

        return false;
    }

    // Helper: focus enemy summoned totems/wards even when CMaNGOS totems do not carry UNIT_FLAG_IN_COMBAT.
    bool TryFocusEnemyTotems(PlayerbotAI* ai, uint32 const* entries, size_t count)
    {
        Player* bot = ai ? ai->GetBot() : nullptr;
        if (!bot || IsBotIncapacitated(bot) || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
            return false;

        Creature* totem = EncounterPrimitives::FindNearestByEntries(bot, entries, count, 45.0f, true, false);
        if (!totem || !IsAttackableCreature(bot, totem))
            return false;

        return EncounterPrimitives::TrySwitchTarget(ai, totem);
    }

    bool TickZfZumrahWard(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        static constexpr uint32 kWards[] = { 7785u /*Ward of Zum'rah*/ };
        return TryFocusEnemyTotems(ai, kWards, 1);
    }

    bool TickZfAntusulTotems(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        static constexpr uint32 kTotems[] = { 6066u, 3560u, 8179u };
        return TryFocusEnemyTotems(ai, kTotems, 3);
    }

    bool TickBrdLoregrainTotem(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        static constexpr uint32 kTotems[] = { 9637u /*Scorching Totem*/ };
        return TryFocusEnemyTotems(ai, kTotems, 1);
    }

    // RFK: Earthcaller Halmgar (4842) / Roogug (6168) — destroy Earthbind Totem (2630) & redirect Nature-only casters off Nature-immune Stone Rumbler (4528).
    bool TickRfkHalmgarNatureRedirect(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot))
            return false;

        static constexpr uint32 kTotems[] = { 2630u /*Earthbind Totem*/ };
        if (TryFocusEnemyTotems(ai, kTotems, 1))
            return true;

        if (IsNatureOnlyRangedCaster(ai, bot))
        {
            AiObjectContext* ctx = ai->GetAiObjectContext();
            Unit* cur = ctx ? ai->GetUnit(ctx->GetValue<ObjectGuid>("current target")->Get()) : nullptr;
            if (cur && cur->GetEntry() == 4528 /*Stone Rumbler*/)
                return EncounterPrimitives::TrySwitchTarget(ai, boss);
        }

        return false;
    }

    // RFK: Death Speaker Jargba (4428) — offensive purge on Dominate Mind (14515) charmed ally.
    bool TickRfkJargbaPurgeCharmed(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return false;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) <= 35.0f && (m->HasAura(14515) || sServerFacade.IsCharmed(m)))
            {
                if (EncounterPrimitives::TryPriorityPurge(ai, m))
                    return true;
            }
        }
        return false;
    }

    // RFK: Overlord Ramtusk (4420) — interrupt Whirling Barrage (8259) & snare runner Spearhides (4438).
    bool TickRfkRamtuskSpearhide(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        Creature* spearhide = EncounterPrimitives::FindCreatureByEntry(bot, 4438 /*Razorfen Spearhide*/, 40.0f, true, true);
        if (!spearhide)
            return false;

        static constexpr uint32 kBarrage[] = { 8259u };
        if (EncounterPrimitives::IsCastingAnySpell(spearhide, kBarrage, 1))
        {
            if (EncounterPrimitives::TryPriorityInterrupt(ai, spearhide, kBarrage, 1))
                return true;
        }

        if (EncounterPrimitives::TrySnareRunner(ai, spearhide))
            return true;

        return false;
    }

    // RFK: Charlga Razorflank (4421) — purge Renew (6077) off any nearby attacker not shielded by Purity (8361).
    bool TickRfkCharlgaPurgeRenew(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        AiObjectContext* ctx = ai->GetAiObjectContext();
        if (!ctx)
            return false;

        static constexpr uint32 kRenew[] = { 6077u };
        std::list<ObjectGuid> const attackers = ctx->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& g : attackers)
        {
            Unit* u = ai->GetUnit(g);
            if (!u || !u->IsInWorld() || !u->IsAlive() || !bot->CanAttack(u) || bot->GetDistance(u) > 30.0f)
                continue;
            if (!u->HasAura(8361 /*Purity*/) && u->HasAura(6077 /*Renew*/))
            {
                if (EncounterPrimitives::TryPriorityPurge(ai, u, kRenew, 1))
                    return true;
            }
        }
        return false;
    }

    // SM Cathedral: Mograine (3976) + Whitemane (3977) — interrupt/purge/taunt/focus Whitemane as soon as she activates.
    bool TickSmCathedral(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        Creature* whitemane = EncounterPrimitives::FindCreatureByEntry(bot, 3977, 65.0f, true, true);
        if (!whitemane || !IsAttackableCreature(bot, whitemane))
            return false;

        static constexpr uint32 kWhitemaneInterrupts[] = { 12039u /*Heal*/, 9232u /*Scarlet Resurrection*/, 14515u /*Dominate Mind*/ };
        if (EncounterPrimitives::IsCastingAnySpell(whitemane, kWhitemaneInterrupts, 3))
        {
            if (EncounterPrimitives::TryPriorityInterrupt(ai, whitemane, kWhitemaneInterrupts, 3))
                return true;
        }

        static constexpr uint32 kWhitemanePws[] = { 22187u };
        if (whitemane->HasAura(22187) && EncounterPrimitives::TryPriorityPurge(ai, whitemane, kWhitemanePws, 1))
            return true;

        if (PlayerbotAI::IsTank(bot))
        {
            if (IsNonTankVictim(whitemane, bot))
            {
                EncounterPrimitives::TrySwitchTarget(ai, whitemane);
                return EncounterPrimitives::TrySnapTaunt(ai, whitemane);
            }
            return false;
        }

        if (!PlayerbotAI::IsHeal(bot))
            return EncounterPrimitives::TrySwitchTarget(ai, whitemane);

        return false;
    }

    // SFK: Archmage Arugal (4275) — reposition when Arugal teleports to upper balcony or breaks LoS.
    bool TickSfkArugalReposition(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot) || PlayerbotAI::IsHeal(bot) || sServerFacade.isMoving(bot))
            return false;

        float const dz = std::fabs(bot->GetPositionZ() - boss->GetPositionZ());
        bool const lostLos = !sServerFacade.IsWithinLOSInMap(bot, boss);
        if (!lostLos && !(dz > 4.0f && bot->GetDistance(boss) > 18.0f))
            return false;

        if (dz > 4.0f)
            return MoveBotToPoint(ai, bot, -128.0f, 2166.0f, 155.7f);

        return MoveBotToPoint(ai, bot, boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ());
    }

    // SFK: Odo the Blindwatcher (4279) — tank mitigation on Rage stages (7481 / 7483 / 7484).
    bool TickSfkOdoRage(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || !PlayerbotAI::IsTank(bot))
            return false;
        if (boss->HasAura(7481) || boss->HasAura(7483) || boss->HasAura(7484))
            return TryTankMitigation(ai, bot);
        return false;
    }

    // Gnomeregan: Thermaplugg (7800) — evade Walking Bomb (7915) within 6.5y, ranged DPS focus Walking Bombs.
    bool TickThermapluggBombs(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        if (Creature* closeBomb = EncounterPrimitives::FindCreatureByEntry(bot, 7915 /*Walking Bomb*/, 6.5f, true, false))
        {
            ai->InterruptSpell(true);
            return EncounterPrimitives::TryEvadeRadius(ai, closeBomb, 9.5f);
        }

        if (!PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot) && ai->IsRanged(bot))
        {
            if (Creature* bomb = EncounterPrimitives::FindCreatureByEntry(bot, 7915, 45.0f, true, false))
                return EncounterPrimitives::TrySwitchTarget(ai, bomb);
        }

        return false;
    }

    // Uldaman: Archaedas (2748) — wake-state aware add targeting (explicitly skip SPELL_STONED 10255 statues).
    bool TickUldArchaedasAdds(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot) || PlayerbotAI::IsHeal(bot))
            return false;

        static constexpr uint32 kAdds[] = { 7076u, 7077u, 7309u, 10120u };
        Creature* add = EncounterPrimitives::FindNearestByEntries(bot, kAdds, 4, 55.0f, true, true);
        if (!add || add->HasAura(10255 /*SPELL_STONED*/) || !IsAttackableCreature(bot, add))
            return false;

        if (PlayerbotAI::IsTank(bot))
        {
            if (IsNonTankVictim(add, bot))
            {
                EncounterPrimitives::TrySwitchTarget(ai, add);
                return EncounterPrimitives::TrySnapTaunt(ai, add);
            }
            return false;
        }

        return EncounterPrimitives::TrySwitchTarget(ai, add);
    }

    // Uldaman: Ancient Stone Keeper (7206) — step out of Sand Storm (7226) within 7.5y.
    bool TickUldStoneKeeperSandStorm(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        if (Creature* storm = EncounterPrimitives::FindCreatureByEntry(bot, 7226 /*Sand Storm*/, 7.5f, true, false))
        {
            ai->InterruptSpell(true);
            return EncounterPrimitives::TryEvadeRadius(ai, storm, 9.5f);
        }
        return false;
    }

    // Maraudon: Tinkerer Gizlock (13601) — immediately flank behind Goblin Dragon Gun (21833) cone channel.
    bool TickMaraGizlockGun(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot))
            return false;

        static constexpr uint32 kGun[] = { 21833u };
        if (EncounterPrimitives::IsCastingAnySpell(boss, kGun, 1) && IsInFrontCone(boss, bot, 20.0f, M_PI_F / 3.0f))
        {
            ai->InterruptSpell(true);
            return EncounterPrimitives::TryFlankBoss(ai, boss);
        }
        return false;
    }

    // Sunken Temple: Jammal'an (5710) + Ogom (5711) — destroy Earthgrab Totem (6066), cross-interrupt partner, CC hexed allies (12479/12480), tank both.
    bool TickStJammalanOgom(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        static constexpr uint32 kTotems[] = { 6066u /*Earthgrab Totem*/ };
        if (TryFocusEnemyTotems(ai, kTotems, 1))
            return true;

        static constexpr uint32 kJammCast[] = { 12492u /*Healing Wave*/ };
        if (Creature* j = EncounterPrimitives::FindCreatureByEntry(bot, 5710, 45.0f, true, true))
        {
            if (EncounterPrimitives::IsCastingAnySpell(j, kJammCast, 1) &&
                EncounterPrimitives::TryPriorityInterrupt(ai, j, kJammCast, 1))
                return true;
            if (PlayerbotAI::IsTank(bot) && IsNonTankVictim(j, bot) && EncounterPrimitives::TrySnapTaunt(ai, j))
                return true;
        }

        static constexpr uint32 kOgomCast[] = { 12471u /*Shadow Bolt*/ };
        if (Creature* o = EncounterPrimitives::FindCreatureByEntry(bot, 5711, 45.0f, true, true))
        {
            if (EncounterPrimitives::IsCastingAnySpell(o, kOgomCast, 1) &&
                EncounterPrimitives::TryPriorityInterrupt(ai, o, kOgomCast, 1))
                return true;
            if (PlayerbotAI::IsTank(bot) && IsNonTankVictim(o, bot) && EncounterPrimitives::TrySnapTaunt(ai, o))
                return true;
        }

        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                    continue;
                if (bot->GetDistance(m) > 35.0f)
                    continue;
                if (!m->HasAura(12479) && !m->HasAura(12480) && !sServerFacade.IsCharmed(m))
                    continue;

                if (bot->getClass() == CLASS_MAGE)
                {
                    for (uint32 id : { 12826u, 12825u, 12824u, 118u /*Polymorph*/ })
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, m))
                            return true;
                }
                else if (bot->getClass() == CLASS_PALADIN)
                {
                    for (uint32 id : { 10308u, 5589u, 5588u, 853u /*Hammer of Justice*/ })
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, m))
                            return true;
                }
            }
        }
        return false;
    }

    // BRD: Emperor Thaurissan (9019) & Princess Moira (8929) — interrupt Moira Heal (15586) only; keep DPS on Emperor!
    bool TickBrdEmperorMoira(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        Creature* moira = EncounterPrimitives::FindCreatureByEntry(bot, 8929, 50.0f, true, false);
        static constexpr uint32 kMoiraHeal[] = { 15586u /*Heal*/ };
        bool const moiraCastingHeal = moira && EncounterPrimitives::IsCastingAnySpell(moira, kMoiraHeal, 1);
        if (moiraCastingHeal && EncounterPrimitives::TryPriorityInterrupt(ai, moira, kMoiraHeal, 1))
            return true;

        Creature* emp = EncounterPrimitives::FindCreatureByEntry(bot, 9019, 50.0f, true, true);
        if (!emp)
            return false;

        if (PlayerbotAI::IsTank(bot))
            return IsNonTankVictim(emp, bot) && EncounterPrimitives::TrySnapTaunt(ai, emp);

        if (!PlayerbotAI::IsHeal(bot))
        {
            AiObjectContext* ctx = ai->GetAiObjectContext();
            ObjectGuid const cur = ctx ? ctx->GetValue<ObjectGuid>("current target")->Get() : ObjectGuid();
            if (moira && cur == moira->GetObjectGuid() && !moiraCastingHeal)
                return EncounterPrimitives::TrySwitchTarget(ai, emp);
        }
        return false;
    }

    // BRD: Ambassador Flamelash (9156) — tank also taunts Fireguard Destroyers (8911) off non-tanks.
    bool TickBrdFlamelashTank(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot) || !PlayerbotAI::IsTank(bot))
            return false;

        Creature* guard = EncounterPrimitives::FindCreatureByEntry(bot, 8911 /*Fireguard Destroyer*/, 45.0f, true, true);
        if (guard && IsNonTankVictim(guard, bot))
        {
            EncounterPrimitives::TrySwitchTarget(ai, guard);
            return EncounterPrimitives::TrySnapTaunt(ai, guard);
        }
        return false;
    }

    // UBRS: General Drakkisath (10363) — off-tank without Conflagration (16805) immediately snap-taunts when victim is Conflagrated.
    bool TickBrsDrakkisathConflag(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot) || !PlayerbotAI::IsTank(bot))
            return false;
        if (bot->HasAura(16805 /*Conflagration*/))
            return false;

        Unit* victim = boss->GetVictim();
        if (victim && victim != bot && victim->HasAura(16805))
        {
            EncounterPrimitives::TrySwitchTarget(ai, boss);
            return EncounterPrimitives::TrySnapTaunt(ai, boss, false, true);
        }
        return false;
    }

    // Dire Maul East: Lethtendris (14327) — purge Enlarge (22710) off imp Pimgib (14349).
    bool TickDmLethtendrisPimgib(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        Creature* pimgib = EncounterPrimitives::FindCreatureByEntry(bot, 14349, 50.0f, true, true);
        static constexpr uint32 kEnlarge[] = { 22710u };
        if (pimgib && pimgib->HasAura(22710))
            return EncounterPrimitives::TryPriorityPurge(ai, pimgib, kEnlarge, 1);
        return false;
    }

    // Dire Maul North: King Gordok (11501) + Cho'Rush (14324) — destroy Earthgrab Totem (6066), interrupt Cho'Rush heals & purge Bloodlust/PW:S on both.
    bool TickDmGordokChorush(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        static constexpr uint32 kHeals[]  = { 15982u /*Healing Wave*/, 22883u /*Heal*/ };
        static constexpr uint32 kBuffs[]  = { 16170u /*Bloodlust*/, 17139u /*PW:S*/ };
        static constexpr uint32 kTotems[] = { 6066u /*Earthgrab Totem*/ };

        if (Creature* chorush = EncounterPrimitives::FindCreatureByEntry(bot, 14324, 50.0f, true, true))
        {
            if (EncounterPrimitives::IsCastingAnySpell(chorush, kHeals, 2) &&
                EncounterPrimitives::TryPriorityInterrupt(ai, chorush, kHeals, 2))
                return true;
            if (EncounterPrimitives::HasAnyAura(chorush, kBuffs, 2) &&
                EncounterPrimitives::TryPriorityPurge(ai, chorush, kBuffs, 2))
                return true;
        }

        if (TryFocusEnemyTotems(ai, kTotems, 1))
            return true;

        if (Creature* gordok = EncounterPrimitives::FindCreatureByEntry(bot, 11501, 50.0f, true, true))
        {
            if (EncounterPrimitives::HasAnyAura(gordok, kBuffs, 2) &&
                EncounterPrimitives::TryPriorityPurge(ai, gordok, kBuffs, 2))
                return true;
        }

        return false;
    }

    // Dire Maul North: Captain Kromcrush (14325) — tank mitigation on Retaliation (22857) / Enrage (8599).
    bool TickDmKromcrushMitigation(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || !PlayerbotAI::IsTank(bot))
            return false;
        if (boss->HasAura(22857 /*Retaliation*/) || boss->HasAura(8599 /*Enrage*/))
            return TryTankMitigation(ai, bot);
        return false;
    }

    // Scholomance: Jandice Barov (10503) — target real Jandice whenever visible; cleave illusions (11439) only while she is invisible (17774).
    bool TickScholoJandiceIllusions(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot) || PlayerbotAI::IsHeal(bot))
            return false;

        Creature* jandice = EncounterPrimitives::FindCreatureByEntry(bot, 10503, 50.0f, true, false);
        bool const jandiceVisible = jandice && IsAttackableCreature(bot, jandice) &&
            !jandice->HasAura(17774) && !jandice->HasInvisibilityAura() && !jandice->HasStealthAura();

        AiObjectContext* ctx = ai->GetAiObjectContext();
        ObjectGuid const curGuid = ctx ? ctx->GetValue<ObjectGuid>("current target")->Get() : ObjectGuid();
        Unit* curUnit = curGuid ? ai->GetUnit(curGuid) : nullptr;

        if (jandiceVisible)
        {
            if (curUnit && curUnit->GetEntry() == 11439 /*Illusion*/)
                return EncounterPrimitives::TrySwitchTarget(ai, jandice);
            return false;
        }

        if (!PlayerbotAI::IsTank(bot))
        {
            if (Creature* illusion = EncounterPrimitives::FindCreatureByEntry(bot, 11439, 50.0f, true, false))
                return EncounterPrimitives::TrySwitchTarget(ai, illusion);
        }
        return false;
    }

    // Scholomance: Vectus (10432) + Marduk Blackpool (10433) — cross-boss shield purge & Volley/Flamestrike interrupt.
    bool TickScholoVectusMarduk(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot))
            return false;

        static constexpr uint32 kVectusPurge[] = { 13377u /*Fire Shield*/ };
        static constexpr uint32 kVectusCast[]  = { 18399u /*Flamestrike*/ };
        if (Creature* vectus = EncounterPrimitives::FindCreatureByEntry(bot, 10432, 50.0f, true, true))
        {
            if (vectus->HasAura(13377) && EncounterPrimitives::TryPriorityPurge(ai, vectus, kVectusPurge, 1))
                return true;
            if (EncounterPrimitives::IsCastingAnySpell(vectus, kVectusCast, 1) &&
                EncounterPrimitives::TryPriorityInterrupt(ai, vectus, kVectusCast, 1))
                return true;
        }

        static constexpr uint32 kMardukPurge[] = { 12040u /*Shadow Shield*/ };
        static constexpr uint32 kMardukCast[]  = { 17228u /*Shadow Bolt Volley*/ };
        if (Creature* marduk = EncounterPrimitives::FindCreatureByEntry(bot, 10433, 50.0f, true, true))
        {
            if (marduk->HasAura(12040) && EncounterPrimitives::TryPriorityPurge(ai, marduk, kMardukPurge, 1))
                return true;
            if (EncounterPrimitives::IsCastingAnySpell(marduk, kMardukCast, 1) &&
                EncounterPrimitives::TryPriorityInterrupt(ai, marduk, kMardukCast, 1))
                return true;
        }
        return false;
    }

    // Stratholme: Baroness Anastari (10436) — damage possessed ally (17244/17246) down to 50% HP cap, then swap right back to visible Anastari.
    bool TickStratAnastariPossess(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (IsBotIncapacitated(bot) || PlayerbotAI::IsHeal(bot))
            return false;

        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                    continue;
                if (bot->GetDistance(m) <= 45.0f && (m->HasAura(17244) || m->HasAura(17246)) && m->GetHealthPercent() > 50.0f)
                    return EncounterPrimitives::TrySwitchTarget(ai, m);
            }
        }

        AiObjectContext* ctx = ai->GetAiObjectContext();
        ObjectGuid const cur = ctx ? ctx->GetValue<ObjectGuid>("current target")->Get() : ObjectGuid();
        if (cur.IsPlayer())
        {
            Unit* curU = ai->GetUnit(cur);
            if (!curU || curU->GetHealthPercent() <= 50.0f || (!curU->HasAura(17244) && !curU->HasAura(17246)))
            {
                Creature* anastari = EncounterPrimitives::FindCreatureByEntry(bot, 10436, 50.0f, true, false);
                if (anastari && !anastari->HasAura(17250 /*Possess Invis*/))
                    return EncounterPrimitives::TrySwitchTarget(ai, anastari);
            }
        }
        return false;
    }

    // Stratholme: Maleki the Pallid (10438) — off-tank snap-taunts immediately if main tank is Ice Tombed (16869).
    bool TickStratMalekiIceTomb(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot) || !PlayerbotAI::IsTank(bot))
            return false;

        Unit* v = boss->GetVictim();
        if (v && v != bot && v->HasAura(16869 /*Ice Tomb*/))
        {
            EncounterPrimitives::TrySwitchTarget(ai, boss);
            return EncounterPrimitives::TrySnapTaunt(ai, boss, false, true);
        }
        return false;
    }

    // World Boss: Lord Kazzak (12397, Map 0) — pet recall (<40%) / dismiss (<20%) to block Capture Soul (21053) + lowest-mana Mark of Kazzak (21056) decurse.
    bool TickWorldBossKazzak(PlayerbotAI* ai, Unit*, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot))
            return false;

        if (Pet* pet = bot->GetPet())
        {
            if (pet->IsInWorld() && sServerFacade.IsAlive(pet))
            {
                float const hpPct = pet->GetHealthPercent();
                if (hpPct < 40.0f)
                {
                    pet->AttackStop(true, true);
                    if (pet->AI())
                        pet->AI()->SetReactState(REACT_PASSIVE);
                    if (CharmInfo* ci = pet->GetCharmInfo())
                    {
                        ci->SetIsRetreating(true);
                        ci->SetCommandState(COMMAND_FOLLOW);
                    }
                    pet->GetMotionMaster()->Clear(false, true);
                    pet->GetMotionMaster()->MoveFollow(bot, PET_FOLLOW_DIST, PET_FOLLOW_ANGLE);

                    if (hpPct < 20.0f)
                    {
                        if (pet->getPetType() == HUNTER_PET)
                        {
                            if (bot->HasSpell(2641 /*Dismiss Pet*/) && bot->IsSpellReady(2641) &&
                                ai->CanCastSpell(2641, bot, 0) && ai->CastSpell(2641, bot))
                                return true;
                            pet->Unsummon(PET_SAVE_NOT_IN_SLOT, bot);
                        }
                        else
                        {
                            pet->Unsummon(PET_SAVE_AS_DELETED, bot);
                        }
                    }
                    return true;
                }
            }
        }

        // Prioritize lowest-mana mana-user for Mark of Kazzak (21056) to prevent 0-mana detonation wipe!
        uint32 decurseSpell = 0;
        if (bot->getClass() == CLASS_MAGE && bot->HasSpell(475) && bot->IsSpellReady(475))
            decurseSpell = 475u;
        else if (bot->getClass() == CLASS_DRUID && bot->HasSpell(2782) && bot->IsSpellReady(2782))
            decurseSpell = 2782u;

        if (decurseSpell)
        {
            Player* best = nullptr;
            int bestScore = -1;
            auto consider = [&](Player* cand)
            {
                if (!cand || !cand->IsInWorld() || cand->IsBeingTeleported() || cand->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(cand))
                    return;
                if (!cand->HasAura(21056 /*Mark of Kazzak*/) || !bot->IsWithinDistInMap(cand, 30.0f))
                    return;
                int score = 100;
                if (cand->HasMana())
                {
                    uint32 const maxM = std::max<uint32>(1u, cand->GetMaxPower(POWER_MANA));
                    int const pct = static_cast<int>((cand->GetPower(POWER_MANA) * 100u) / maxM);
                    score += 10000 - pct * 100;
                    if (PlayerbotAI::IsHeal(cand))
                        score += 500;
                }
                if (score > bestScore)
                {
                    bestScore = score;
                    best = cand;
                }
            };

            consider(bot);
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    consider(ref->getSource());
            }

            if (best && ai->CanCastSpell(decurseSpell, best, 0) && ai->CastSpell(decurseSpell, best))
                return true;
        }

        return false;
    }

    // World Boss: Azuregos (6109, Map 1) — stop harmful magic & shoot wand on Reflect (22067); tank Charge/Intercept/Feral Charge re-engage after Arcane Vacuum (21147).
    bool TickWorldBossAzuregos(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot))
            return false;

        if (!PlayerbotAI::IsTank(bot) && boss->HasAura(22067 /*Azuregos Reflect*/))
        {
            bool interrupted = false;
            for (CurrentSpellTypes type : { CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL })
            {
                if (Spell const* sp = bot->GetCurrentSpell(type))
                {
                    if (sp->getState() != SPELL_STATE_FINISHED && sp->m_spellInfo &&
                        !IsPositiveSpell(sp->m_spellInfo) && sp->m_spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC)
                    {
                        bot->InterruptNonMeleeSpells(false);
                        interrupted = true;
                        break;
                    }
                }
            }

            Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
            bool const hasWand = ranged && ranged->GetProto() && ranged->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_WAND;
            if (hasWand && !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) && ai->DoSpecificAction("shoot", Event(), true))
                return true;

            return interrupted;
        }

        if (PlayerbotAI::IsTank(bot))
        {
            float const dist2d = sServerFacade.GetDistance2d(bot, boss);
            if (!boss->CanReachWithMeleeAttack(bot) || dist2d > 10.0f)
            {
                EncounterPrimitives::TrySwitchTarget(ai, boss);
                if (dist2d >= 8.0f && dist2d <= 25.0f)
                {
                    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(20252 /*Intercept*/) && bot->IsSpellReady(20252))
                    {
                        if (bot->GetShapeshiftForm() != FORM_BERSERKERSTANCE && bot->HasSpell(2458))
                            ai->CastSpell(2458 /*Berserker Stance*/, bot);
                        if (ai->CanCastSpell(20252, boss, 0) && ai->CastSpell(20252, boss))
                            return true;
                    }
                    else if (bot->getClass() == CLASS_DRUID && bot->HasSpell(16979 /*Feral Charge*/) && bot->IsSpellReady(16979))
                    {
                        if (ai->CanCastSpell(16979, boss, 0) && ai->CastSpell(16979, boss))
                            return true;
                    }
                }

                if (MoveBotToPoint(ai, bot, boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ()))
                    return true;
            }
        }

        return false;
    }

    // World Boss: Emerald Dragons (14887-14890, Maps 0 & 1) — evade Dream Fog (15224) + side-flank (+/-90 deg) out of front Breath & rear Tail Sweep cones.
    bool TickWorldBossEmeraldDragon(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const&)
    {
        Player* bot = ai->GetBot();
        if (!boss || IsBotIncapacitated(bot))
            return false;

        if (Creature* fog = EncounterPrimitives::FindCreatureByEntry(bot, 15224 /*Dream Fog*/, 10.0f, true, false))
        {
            ai->InterruptSpell(true);
            return EncounterPrimitives::TryEvadeRadius(ai, fog, 13.0f);
        }

        if (PlayerbotAI::IsTank(bot) || boss->GetVictim() == bot)
            return false;

        if (!IsInFrontCone(boss, bot, 32.0f, M_PI_F / 4.0f) && !IsInRearCone(boss, bot, 32.0f, M_PI_F / 3.0f))
            return false;

        // Pick nearest safe side-flank (+/-90 deg from dragon's facing, avoiding both Breath & Tail Sweep)
        bool const isMeleeDps = !ai->IsRanged(bot) && !PlayerbotAI::IsHeal(bot);
        float const flankDist = isMeleeDps
            ? std::clamp(boss->GetCombatReach() + bot->GetCombatReach() + 1.5f, 7.0f, 14.0f)
            : 25.0f;

        float const bossOri   = boss->GetOrientation();
        float const botAngle  = boss->GetAngle(bot);
        float const leftDiff  = AngleDiffAbs(botAngle, bossOri + M_PI_F * 0.5f);
        float const rightDiff = AngleDiffAbs(botAngle, bossOri - M_PI_F * 0.5f);
        float const sides[2]  = { (leftDiff <= rightDiff) ? 1.0f : -1.0f, (leftDiff <= rightDiff) ? -1.0f : 1.0f };

        Map* map = bot->GetMap();
        if (!map)
            return false;

        for (float side : sides)
        {
            float const angle = bossOri + side * (M_PI_F * 0.5f);
            float const cx = boss->GetPositionX() + std::cos(angle) * flankDist;
            float const cy = boss->GetPositionY() + std::sin(angle) * flankDist;
            float cz = boss->GetPositionZ();
            if (!MaNGOS::IsValidMapCoord(cx, cy) || !map->GetHeightInRange(cx, cy, cz, 6.0f))
                continue;
            if (!map->IsInLineOfSight(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ() + 1.5f, cx, cy, cz + 1.5f, false))
                continue;
            return MoveBotToPoint(ai, bot, cx, cy, cz);
        }

        return false;
    }

    // Helper for compact declarative registration
    void Reg(BossEncounterSpec spec)
    {
        sBossEncounterDriver.RegisterSpec(std::move(spec));
    }
}

void ai::RegisterClassicDungeonEncounters()
{
    // =========================================================================
    // 0. MAP-LEVEL VALUE DECOUPLING RULES (DpsTargetValue, PartyMemberToHeal, PossibleTargetsValue)
    // =========================================================================

    // Molten Core (409): avoid Core Rager (11672) while Golemagg (11988) lives
    {
        ConditionalAvoidDpsRule r;
        r.mapId = 409;
        r.avoidEntry = 11672;
        r.whileAliveEntries = { 11988 };
        r.tanksExempt = true;
        r.allowCcBreakFallback = false;
        r.requireClassicRaidMechanics = false;
        sBossEncounterDriver.RegisterConditionalAvoidDpsRule(std::move(r));
    }
    // Molten Core (409): avoid Majordomo (12018) while Flamewaker Healers/Elites (11663/11664) live
    {
        ConditionalAvoidDpsRule r;
        r.mapId = 409;
        r.avoidEntry = 12018;
        r.whileAliveEntries = { 11663, 11664 };
        r.tanksExempt = true;
        r.allowCcBreakFallback = true;
        r.requireClassicRaidMechanics = false;
        sBossEncounterDriver.RegisterConditionalAvoidDpsRule(std::move(r));
    }
    // BRD (230): protect Princess Moira Bronzebeard (8929) while Emperor Dagran Thaurissan (9019) lives
    {
        ConditionalAvoidDpsRule r;
        r.mapId = 230;
        r.avoidEntry = 8929;
        r.whileAliveEntries = { 9019 };
        r.tanksExempt = false;
        r.allowCcBreakFallback = false;
        r.requireClassicRaidMechanics = false;
        sBossEncounterDriver.RegisterConditionalAvoidDpsRule(std::move(r));
    }

    // Special charmed tank heal targets: Razorgore (12435) & Deathknight Understudy (16803)
    sBossEncounterDriver.RegisterSpecialHealTargetRule({ 0, 12435, true, false, true });
    sBossEncounterDriver.RegisterSpecialHealTargetRule({ 0, 16803, true, false, true });
    // AQ20 (509): Lieutenant General Andorov (15471) friendly combat heal target
    sBossEncounterDriver.RegisterSpecialHealTargetRule({ 509, 15471, false, true, true });

    // Eastern Kingdoms (0): Lord Kazzak (12397) stray non-raid bot exclusion zone
    {
        OverworldMobExclusionRule r;
        r.mapId = 0;
        r.bossEntry = 12397;
        r.avoidRadius = 120.0f;
        r.excludeNonRaidSoloAndParty = true;
        r.isAliveFn = &TravelMgr::IsLordKazzakAlive;
        r.isWithinAvoidFn = &TravelMgr::IsWithinLordKazzakAvoidance;
        sBossEncounterDriver.RegisterOverworldMobExclusionRule(std::move(r));
    }

    // =========================================================================
    // 1. LOW-TIER CLASSIC 5-MAN DUNGEONS (5 dungeons)
    // =========================================================================

    // --- 1a. Ragefire Chasm (Map 389) ---
    {
        BossEncounterSpec s; s.mapId = 389; s.bossEntry = 11520; s.name = "Taragaman the Hungerer";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickRfcTaragaman;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 389; s.bossEntry = 11517; s.name = "Oggleflint";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_FLANK_CLEAVE_OR_BREATH;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 389; s.bossEntry = 11518; s.name = "Jergosh the Invoker";
        s.interruptSpells = { 20800 };
        s.priorityDispelAuras = { 20800, 18267 };
        s.dispelTypeMask = kDispelMagic | kDispelCurse;
        s.flags = ENC_DECURSE_PRIORITY;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 389; s.bossEntry = 11519; s.name = "Bazzalan";
        s.priorityDispelAuras = { 744, 3616 };
        s.dispelTypeMask = kDispelPoison;
        Reg(std::move(s));
    }

    // --- 1b. The Deadmines (Map 36) ---
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = 644; s.name = "Rhahk'Zor";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = 1763; s.name = "Gilnid";
        s.interruptSpells = { 5213 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }
    for (uint32 entry : { 642u /*Sneed's Shredder*/, 643u /*Sneed*/ })
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = entry;
        s.name = (entry == 642) ? "Sneed's Shredder" : "Sneed";
        s.priorityDispelAuras = { 7399 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_FEAR | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickDeadmSneedEject;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = 646; s.name = "Mr. Smite";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION;
        s.customTick = &TickDeadmSmiteReacquire;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = 647; s.name = "Captain Greenskin";
        s.interruptSpells = { 5208 };
        s.priorityDispelAuras = { 5208 };
        s.dispelTypeMask = kDispelPoison;
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = 645; s.name = "Cookie";
        s.interruptSpells = { 5174, 6306 };
        s.flags = ENC_SNARE_RUNNERS;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 36; s.bossEntry = 639; s.name = "Edwin VanCleef";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION;
        s.customTick = &TickDeadmVanCleefAdds;
        Reg(std::move(s));
    }

    // --- 1c. Wailing Caverns (Map 43) ---
    for (uint32 entry : { 3671u /*Lady Anacondra*/, 3669u /*Lord Cobrahn*/, 3670u /*Lord Pythas*/, 3673u /*Lord Serpentis*/ })
    {
        BossEncounterSpec s; s.mapId = 43; s.bossEntry = entry; s.name = "Fanglord";
        s.interruptSpells = { 5187, 5188, 6778, 700, 8040, 9532 };
        s.priorityDispelAuras = { 700, 8040, 8147, 744 };
        s.dispelTypeMask = kDispelMagic | kDispelPoison;
        s.dispelTankFirst = true;
        s.flags = (entry == 3671) ? ENC_SNARE_RUNNERS : ENC_FLAG_NONE;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 43; s.bossEntry = 5775; s.name = "Verdan the Everliving";
        s.interruptSpells = { 8142 };
        s.priorityDispelAuras = { 8142 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION | ENC_FREEDOM_ON_ROOT;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 43; s.bossEntry = 3674; s.name = "Skum";
        s.interruptSpells = { 6254 };
        s.flags = ENC_SNARE_RUNNERS;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 43; s.bossEntry = 3653; s.name = "Kresh";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 43; s.bossEntry = 3654; s.name = "Mutanus the Devourer";
        s.interruptSpells = { 7967 };
        s.priorityDispelAuras = { 7967, 7399, 8150 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.protectedFriendlyEntries = { 3678 };
        s.flags = ENC_HAS_FEAR | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // --- 1d. The Stockade (Map 34) ---
    {
        BossEncounterSpec s; s.mapId = 34; s.bossEntry = 1696; s.name = "Targorr the Dread";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }
    for (uint32 entry : { 1666u /*Kam Deepfury*/, 1720u /*Bruegal Ironknuckle*/ })
    {
        BossEncounterSpec s; s.mapId = 34; s.bossEntry = entry;
        s.name = (entry == 1666) ? "Kam Deepfury" : "Bruegal Ironknuckle";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_SNARE_RUNNERS;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 34; s.bossEntry = 1717; s.name = "Hamhock";
        s.interruptSpells = { 421 };
        s.purgeAuras = { 6742 };
        s.spreadRadius = 7.5f;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 34; s.bossEntry = 1716; s.name = "Bazil Thredd";
        s.priorityDispelAuras = { 7964 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_SNARE_RUNNERS;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 34; s.bossEntry = 1663; s.name = "Dextren Ward";
        s.priorityDispelAuras = { 7964 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_FEAR | ENC_SNARE_RUNNERS;
        Reg(std::move(s));
    }

    // --- 1e. Razorfen Kraul (Map 47) ---
    for (uint32 entry : { 4842u /*Earthcaller Halmgar*/, 6168u /*Roogug*/ })
    {
        BossEncounterSpec s; s.mapId = 47; s.bossEntry = entry;
        s.name = (entry == 4842) ? "Earthcaller Halmgar" : "Roogug";
        s.interruptSpells = { 9532 };
        s.priorityAddEntries = { 2630, 4528 };
        s.flags = ENC_SNARE_RUNNERS | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickRfkHalmgarNatureRedirect;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 47; s.bossEntry = 4428; s.name = "Death Speaker Jargba";
        s.interruptSpells = { 14515, 9613 };
        s.priorityDispelAuras = { 14515 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_MIND_CONTROL;
        s.customTick = &TickRfkJargbaPurgeCharmed;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 47; s.bossEntry = 4424; s.name = "Aggem Thorncurse";
        s.interruptSpells = { 14900, 8286 };
        s.priorityAddEntries = { 6021 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 47; s.bossEntry = 4420; s.name = "Overlord Ramtusk";
        s.priorityAddEntries = { 4438 };
        s.priorityDispelAuras = { 15548 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickRfkRamtuskSpearhide;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 47; s.bossEntry = 4422; s.name = "Agathelos the Raging";
        s.priorityDispelAuras = { 15548 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 47; s.bossEntry = 4421; s.name = "Charlga Razorflank";
        s.interruptSpells = { 8292 };
        s.purgeAuras = { 6077 };
        s.wandOnlyAuras = { 8361 }; // Purity: casters hold mana-cost spells, wand/melee/dispels/heals continue
        s.spreadRadius = 8.5f;
        s.customTick = &TickRfkCharlgaPurgeRenew;
        Reg(std::move(s));
    }

    // =========================================================================
    // 2. SCARLET MONASTERY (Map 189 — 4 Wings)
    // =========================================================================
    {
        BossEncounterSpec s; s.mapId = 189; s.bossEntry = 4543; s.name = "Bloodmage Thalnos";
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 189; s.bossEntry = 3974; s.name = "Houndmaster Loksey";
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 189; s.bossEntry = 6487; s.name = "Arcanist Doan";
        s.evadeCasts = { 9435, 9438 };
        s.evadeAuras = { 9438 };
        s.evadeRadius = 18.0f;
        s.recallPetOnEvade = true;
        s.blockOffenseOnEvade = true;
        s.priorityDispelAuras = { 13323, 8988 };
        s.dispelTypeMask = kDispelMagic;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 189; s.bossEntry = 3975; s.name = "Herod";
        s.evadeCasts = { 8989 };
        s.evadeAuras = { 8989 };
        s.evadeRadius = 14.0f;
        s.recallPetOnEvade = true;
        s.blockOffenseOnEvade = true;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 189; s.bossEntry = 4542; s.name = "High Inquisitor Fairbanks";
        s.interruptSpells = { 12039 };
        s.purgeAuras = { 11647 };
        s.priorityDispelAuras = { 8282, 8399, 12096 };
        s.dispelTypeMask = kDispelCurse | kDispelMagic;
        s.flags = ENC_DECURSE_PRIORITY;
        Reg(std::move(s));
    }
    for (uint32 entry : { 3976u /*Scarlet Commander Mograine*/, 3977u /*High Inquisitor Whitemane*/ })
    {
        BossEncounterSpec s; s.mapId = 189; s.bossEntry = entry;
        s.name = (entry == 3976) ? "Scarlet Commander Mograine" : "High Inquisitor Whitemane";
        s.interruptSpells = { 12039, 9232, 14515 };
        s.purgeAuras = { 22187 };
        s.priorityDispelAuras = { 14515 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP | ENC_HAS_MIND_CONTROL;
        s.customTick = &TickSmCathedral;
        Reg(std::move(s));
    }

    // =========================================================================
    // 3. MID-TIER CLASSIC 5-MAN DUNGEONS (8 dungeons)
    // =========================================================================

    // --- 3a. Shadowfang Keep (Map 33) ---
    {
        BossEncounterSpec s; s.mapId = 33; s.bossEntry = 4275; s.name = "Archmage Arugal";
        s.interruptSpells = { 7588 };
        s.priorityDispelAuras = { 7621 };
        s.dispelTypeMask = kDispelCurse;
        s.flags = ENC_DECURSE_PRIORITY;
        s.customTick = &TickSfkArugalReposition;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 33; s.bossEntry = 3927; s.name = "Wolf Master Nandos";
        s.priorityAddEntries = { 3861, 3862, 3863 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 33; s.bossEntry = 4279; s.name = "Odo the Blindwatcher";
        s.flags = ENC_ENRAGE_MITIGATION;
        s.customTick = &TickSfkOdoRage;
        Reg(std::move(s));
    }

    // --- 3b. Blackfathom Deeps (Map 48) ---
    {
        BossEncounterSpec s; s.mapId = 48; s.bossEntry = 4832; s.name = "Twilight Lord Kelris";
        s.interruptSpells = { 15587, 8399 };
        s.priorityDispelAuras = { 8399 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 48; s.bossEntry = 4829; s.name = "Aku'mai";
        s.priorityDispelAuras = { 3815 };
        s.dispelTypeMask = kDispelPoison;
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }

    // --- 3c. Gnomeregan (Map 90) ---
    {
        BossEncounterSpec s; s.mapId = 90; s.bossEntry = 6235; s.name = "Electrocutioner 6000";
        s.interruptSpells = { 11085, 11082 };
        s.spreadRadius = 10.0f;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 90; s.bossEntry = 6229; s.name = "Crowd Pummeler 9-60";
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 90; s.bossEntry = 7800; s.name = "Mekgineer Thermaplugg";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickThermapluggBombs;
        Reg(std::move(s));
    }

    // --- 3d. Razorfen Downs (Map 129) ---
    {
        BossEncounterSpec s; s.mapId = 129; s.bossEntry = 7358; s.name = "Amnennar the Coldbringer";
        s.interruptSpells = { 15530, 13009 };
        s.purgeAuras = { 12556 };
        s.priorityDispelAuras = { 15531 };
        s.dispelTypeMask = kDispelMagic;
        s.priorityAddEntries = { 8585 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 129; s.bossEntry = 7356; s.name = "Plaguemaw the Rotting";
        s.priorityDispelAuras = { 12946 };
        s.dispelTypeMask = kDispelDisease;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 129; s.bossEntry = 7357; s.name = "Mordresh Fire Eye";
        s.interruptSpells = { 12466, 12470 };
        Reg(std::move(s));
    }

    // --- 3e. Uldaman (Map 70) ---
    {
        BossEncounterSpec s; s.mapId = 70; s.bossEntry = 2748; s.name = "Archaedas";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickUldArchaedasAdds;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 70; s.bossEntry = 7228; s.name = "Ironaya";
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 70; s.bossEntry = 7206; s.name = "Ancient Stone Keeper";
        s.customTick = &TickUldStoneKeeperSandStorm;
        Reg(std::move(s));
    }

    // --- 3f. Zul'Farrak (Map 209) ---
    {
        BossEncounterSpec s; s.mapId = 209; s.bossEntry = 7271; s.name = "Witch Doctor Zum'rah";
        s.interruptSpells = { 12491, 15245 };
        s.priorityAddEntries = { 7785, 7786, 7286, 7276 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickZfZumrahWard;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 209; s.bossEntry = 7273; s.name = "Gahz'rilla";
        s.priorityDispelAuras = { 11836 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 209; s.bossEntry = 8127; s.name = "Antu'sul";
        s.interruptSpells = { 11895 };
        s.priorityAddEntries = { 6066, 3560, 8179, 8156, 8138 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickZfAntusulTotems;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 209; s.bossEntry = 7267; s.name = "Chief Ukorz Sandscalp";
        s.priorityAddEntries = { 7787, 7797 };
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // --- 3g. Maraudon (Map 349) ---
    {
        BossEncounterSpec s; s.mapId = 349; s.bossEntry = 12201; s.name = "Princess Theradras";
        s.evadeCasts = { 21909 };
        s.evadeAuras = { 21909 };
        s.evadeRadius = 15.0f;
        s.blockOffenseOnEvade = true;
        s.flags = ENC_HAS_FEAR | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 349; s.bossEntry = 13282; s.name = "Noxxion";
        s.priorityAddEntries = { 13456 };
        s.priorityDispelAuras = { 21687 };
        s.dispelTypeMask = kDispelPoison;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 349; s.bossEntry = 12225; s.name = "Celebras the Cursed";
        s.interruptSpells = { 21793, 21807 };
        s.priorityAddEntries = { 13743 };
        s.priorityDispelAuras = { 12747 };
        s.dispelTypeMask = kDispelMagic;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 349; s.bossEntry = 13601; s.name = "Tinkerer Gizlock";
        s.spreadRadius = 8.5f;
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH;
        s.customTick = &TickMaraGizlockGun;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 349; s.bossEntry = 12203; s.name = "Landslide";
        s.priorityAddEntries = { 11783 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // --- 3h. Sunken Temple (Map 109) ---
    {
        BossEncounterSpec s; s.mapId = 109; s.bossEntry = 5709; s.name = "Shade of Eranikus";
        s.priorityDispelAuras = { 12890 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    for (uint32 entry : { 5710u /*Jammal'an the Prophet*/, 5711u /*Ogom the Wretched*/ })
    {
        BossEncounterSpec s; s.mapId = 109; s.bossEntry = entry;
        s.name = (entry == 5710) ? "Jammal'an the Prophet" : "Ogom the Wretched";
        s.interruptSpells = { 12492, 12471 };
        s.priorityDispelAuras = { 12493, 11639 };
        s.dispelTypeMask = kDispelCurse | kDispelMagic;
        s.priorityAddEntries = { 6066, 5711 };
        s.flags = ENC_DECURSE_PRIORITY | ENC_HAS_MIND_CONTROL | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickStJammalanOgom;
        Reg(std::move(s));
    }
    for (uint32 entry : { 5719u /*Morphaz*/, 5720u /*Weaver*/, 5721u /*Dreamscythe*/, 5722u /*Hazzas*/ })
    {
        BossEncounterSpec s; s.mapId = 109; s.bossEntry = entry; s.name = "Atal'ai Drake";
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // =========================================================================
    // 4. HIGH-TIER CLASSIC ENDGAME 5-MAN DUNGEONS (5 dungeons)
    // =========================================================================

    // --- 4a. Blackrock Depths (Map 230) ---
    for (uint32 entry : { 9019u /*Emperor Dagran Thaurissan*/, 8929u /*Princess Moira Bronzebeard*/ })
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = entry;
        s.name = (entry == 9019) ? "Emperor Dagran Thaurissan" : "Princess Moira Bronzebeard";
        s.purgeAuras = { 10929, 10901 };
        s.priorityDispelAuras = { 15654 };
        s.dispelTypeMask = kDispelMagic;
        s.avoidDpsEntries = { 8929 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickBrdEmperorMoira;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9156; s.name = "Ambassador Flamelash";
        s.priorityAddEntries = { 9178 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickBrdFlamelashTank;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9033; s.name = "General Angerforge";
        s.priorityAddEntries = { 8894, 8901 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9016; s.name = "Bael'Gar";
        s.priorityAddEntries = { 9436 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9024; s.name = "Pyromancer Loregrain";
        s.interruptSpells = { 15095 };
        s.purgeAuras = { 15041 };
        s.priorityDispelAuras = { 15616 };
        s.dispelTypeMask = kDispelMagic;
        s.priorityAddEntries = { 9637 };
        s.customTick = &TickBrdLoregrainTotem;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9018; s.name = "High Interrogator Gerstahn";
        s.interruptSpells = { 14033 };
        s.purgeAuras = { 12040 };
        s.priorityDispelAuras = { 14032 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_FEAR | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9017; s.name = "Lord Incendius";
        s.interruptSpells = { 13900 };
        s.priorityDispelAuras = { 26977 };
        s.dispelTypeMask = kDispelCurse;
        s.flags = ENC_DECURSE_PRIORITY | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9056; s.name = "Fineous Darkvire";
        s.interruptSpells = { 15493 };
        s.purgeAuras = { 15346 };
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 230; s.bossEntry = 9938; s.name = "Magmus";
        s.interruptSpells = { 15668 };
        Reg(std::move(s));
    }

    // --- 4b. Blackrock Spire (Map 229 — LBRS & UBRS) ---
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 10363; s.name = "General Drakkisath";
        s.priorityAddEntries = { 10814 };
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickBrsDrakkisathConflag;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 10429; s.name = "Warchief Rend Blackhand";
        s.evadeCasts = { 13736 };
        s.evadeAuras = { 13736 };
        s.evadeRadius = 11.5f;
        s.blockOffenseOnEvade = true;
        s.priorityDispelAuras = { 16350 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_HAS_FRENZY_TRANQ | ENC_ENRAGE_MITIGATION | ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 10339; s.name = "Gyth";
        s.priorityDispelAuras = { 16350 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 10430; s.name = "The Beast";
        s.priorityDispelAuras = { 15570 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_FEAR | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 9816; s.name = "Pyroguard Emberseer";
        s.interruptSpells = { 20228, 23462 };
        s.purgeAuras = { 13377 };
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 9568; s.name = "Overlord Wyrmthalak";
        s.priorityAddEntries = { 9216, 9268, 9583 };
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 10596; s.name = "Mother Smolderweb";
        s.priorityDispelAuras = { 16468, 16104 };
        s.dispelTypeMask = kDispelPoison | kDispelMagic;
        s.priorityAddEntries = { 10375 };
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 9236; s.name = "Shadow Hunter Vosh'gajin";
        s.priorityDispelAuras = { 16097, 16098 };
        s.dispelTypeMask = kDispelMagic | kDispelCurse;
        s.dispelTankFirst = true;
        s.flags = ENC_DECURSE_PRIORITY;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 9237; s.name = "War Master Voone";
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 229; s.bossEntry = 9196; s.name = "Highlord Omokk";
        s.flags = ENC_HAS_FRENZY_TRANQ | ENC_ENRAGE_MITIGATION | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // --- 4c. Dire Maul (Map 429 — East / West / North) ---
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 11492; s.name = "Alzzin the Wildshaper";
        s.interruptSpells = { 7948 };
        s.purgeAuras = { 7948, 22128 };
        s.priorityDispelAuras = { 22662, 22661 };
        s.dispelTypeMask = kDispelDisease | kDispelPoison;
        s.priorityAddEntries = { 11460 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 13280; s.name = "Hydrospawn";
        s.priorityDispelAuras = { 22419 };
        s.dispelTypeMask = kDispelMagic;
        s.priorityAddEntries = { 14350 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 11490; s.name = "Zevrim Thornhoof";
        s.interruptSpells = { 22478, 22651 };
        s.priorityDispelAuras = { 22478 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 14327; s.name = "Lethtendris";
        s.interruptSpells = { 22709, 17228 };
        s.priorityDispelAuras = { 13338, 16247 };
        s.dispelTypeMask = kDispelCurse;
        s.priorityAddEntries = { 14349 };
        s.flags = ENC_DECURSE_PRIORITY;
        s.customTick = &TickDmLethtendrisPimgib;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 11489; s.name = "Tendris Warpwood";
        s.priorityAddEntries = { 11459 };
        s.flags = ENC_FREEDOM_ON_ROOT | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 11496; s.name = "Immol'thar";
        s.priorityAddEntries = { 14396 };
        s.priorityDispelAuras = { 16128 };
        s.dispelTypeMask = kDispelDisease;
        s.flags = ENC_HAS_FRENZY_TRANQ | ENC_ENRAGE_MITIGATION | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 11486; s.name = "Prince Tortheldrin";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 11487; s.name = "Magister Kalendris";
        s.interruptSpells = { 7645, 22919 };
        s.priorityDispelAuras = { 7645, 17146 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_MIND_CONTROL;
        Reg(std::move(s));
    }
    for (uint32 entry : { 11501u /*King Gordok*/, 14324u /*Cho'Rush the Observer*/ })
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = entry;
        s.name = (entry == 11501) ? "King Gordok" : "Cho'Rush the Observer";
        s.interruptSpells = { 15982, 22883 };
        s.purgeAuras = { 16170, 17139 };
        s.priorityDispelAuras = { 15531 };
        s.dispelTypeMask = kDispelMagic;
        s.priorityAddEntries = { 6066 };
        s.flags = ENC_HAS_FEAR | ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickDmGordokChorush;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = 14325; s.name = "Captain Kromcrush";
        s.priorityAddEntries = { 11450 };
        s.flags = ENC_HAS_FEAR | ENC_ENRAGE_MITIGATION | ENC_FLANK_CLEAVE_OR_BREATH;
        s.customTick = &TickDmKromcrushMitigation;
        Reg(std::move(s));
    }
    for (uint32 entry : { 14326u /*Guard Mol'dar*/, 14321u /*Guard Fengus*/, 14323u /*Guard Slip'kik*/ })
    {
        BossEncounterSpec s; s.mapId = 429; s.bossEntry = entry; s.name = "Gordok Guard";
        s.flags = ENC_HAS_FRENZY_TRANQ | ENC_ENRAGE_MITIGATION | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // --- 4d. Scholomance (Map 289) ---
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10503; s.name = "Jandice Barov";
        s.priorityDispelAuras = { 16098 };
        s.dispelTypeMask = kDispelCurse;
        s.flags = ENC_DECURSE_PRIORITY;
        s.customTick = &TickScholoJandiceIllusions;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10508; s.name = "Ras Frostwhisper";
        s.interruptSpells = { 8398, 12096 };
        s.purgeAuras = { 18100 };
        s.priorityDispelAuras = { 18763, 18099, 12096 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_HAS_FEAR | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 11622; s.name = "Rattlegore";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10506; s.name = "Kirtonos the Herald";
        s.interruptSpells = { 14515, 17228 };
        s.priorityDispelAuras = { 14515, 12889 };
        s.dispelTypeMask = kDispelMagic | kDispelCurse;
        s.flags = ENC_HAS_MIND_CONTROL | ENC_DECURSE_PRIORITY | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10432; s.name = "Vectus";
        s.interruptSpells = { 18399 };
        s.purgeAuras = { 13377 };
        s.customTick = &TickScholoVectusMarduk;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10433; s.name = "Marduk Blackpool";
        s.interruptSpells = { 17228 };
        s.purgeAuras = { 12040 };
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH;
        s.customTick = &TickScholoVectusMarduk;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10502; s.name = "Lady Illucia Barov";
        s.interruptSpells = { 14515, 12542 };
        s.priorityDispelAuras = { 14515, 12542, 12528 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_HAS_MIND_CONTROL;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10505; s.name = "Instructor Malicia";
        s.interruptSpells = { 17843, 15586 };
        s.purgeAuras = { 8362 };
        s.priorityDispelAuras = { 13747, 18376 };
        s.dispelTypeMask = kDispelMagic;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 11261; s.name = "Doctor Theolen Krastinov";
        s.flags = ENC_HAS_FRENZY_TRANQ | ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 10504; s.name = "Lord Alexei Barov";
        s.priorityDispelAuras = { 17820, 18671 };
        s.dispelTypeMask = kDispelCurse;
        s.flags = ENC_DECURSE_PRIORITY;
        Reg(std::move(s));
    }
    for (uint32 entry : { 10507u /*The Ravenian*/, 10901u /*Lorekeeper Polkelt*/ })
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = entry;
        s.name = (entry == 10507) ? "The Ravenian" : "Lorekeeper Polkelt";
        s.priorityDispelAuras = { 18149, 18151, 13747, 18376 };
        s.dispelTypeMask = kDispelDisease | kDispelMagic;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 289; s.bossEntry = 1853; s.name = "Darkmaster Gandling";
        s.interruptSpells = { 15790 };
        s.purgeAuras = { 12040 };
        s.priorityDispelAuras = { 18702 };
        s.dispelTypeMask = kDispelCurse;
        s.flags = ENC_DECURSE_PRIORITY | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }

    // --- 4e. Stratholme (Map 329) ---
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10436; s.name = "Baroness Anastari";
        s.interruptSpells = { 16565 };
        s.priorityDispelAuras = { 16867, 18327 };
        s.dispelTypeMask = kDispelCurse | kDispelMagic;
        s.flags = ENC_HAS_MIND_CONTROL | ENC_DECURSE_PRIORITY;
        s.mcDamageStopPct = 50.0f;
        s.customTick = &TickStratAnastariPossess;
        Reg(std::move(s));
    }
    for (uint32 entry : { 10812u /*Grand Crusader Dathrohan*/, 10813u /*Balnazzar*/ })
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = entry;
        s.name = (entry == 10812) ? "Grand Crusader Dathrohan" : "Balnazzar";
        s.interruptSpells = { 15690, 17287 };
        s.priorityDispelAuras = { 12098 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_HAS_FEAR | ENC_HAS_MIND_CONTROL | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10997; s.name = "Cannon Master Willey";
        s.priorityAddEntries = { 11054 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10439; s.name = "Ramstein the Gorger";
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10440; s.name = "Baron Rivendare";
        s.priorityAddEntries = { 11197 };
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10438; s.name = "Maleki the Pallid";
        s.interruptSpells = { 17503, 17238, 17243 };
        s.priorityDispelAuras = { 17503, 17238, 17243 };
        s.dispelTypeMask = kDispelMagic;
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickStratMalekiIceTomb;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10437; s.name = "Nerub'enkan";
        s.priorityAddEntries = { 10577, 10876 };
        s.flags = ENC_FREEDOM_ON_ROOT;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10435; s.name = "Magistrate Barthilas";
        s.flags = ENC_FLANK_CLEAVE_OR_BREATH | ENC_SNAP_TAUNT_ON_THREAT_DROP;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10811; s.name = "Archivist Galford";
        s.interruptSpells = { 17274, 17366 };
        s.priorityDispelAuras = { 17293 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10558; s.name = "Hearthsinger Forresten";
        s.interruptSpells = { 16798 };
        s.priorityDispelAuras = { 16798 };
        s.dispelTypeMask = kDispelMagic;
        s.dispelTankFirst = true;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 329; s.bossEntry = 10808; s.name = "Timmy the Cruel";
        s.flags = ENC_ENRAGE_MITIGATION;
        Reg(std::move(s));
    }

    // =========================================================================
    // 5. CLASSIC WORLD BOSSES (Map 0 Eastern Kingdoms & Map 1 Kalimdor)
    // =========================================================================
    {
        BossEncounterSpec s; s.mapId = 0; s.bossEntry = 12397; s.name = "Lord Kazzak";
        s.priorityDispelAuras = { 21056, 21063 };
        s.dispelTypeMask = kDispelCurse | kDispelMagic;
        s.dispelTankFirst = true;
        s.flags = ENC_DECURSE_PRIORITY;
        s.customTick = &TickWorldBossKazzak;
        Reg(std::move(s));
    }
    {
        BossEncounterSpec s; s.mapId = 1; s.bossEntry = 6109; s.name = "Azuregos";
        s.wandOnlyAuras = { 22067 };
        s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
        s.customTick = &TickWorldBossAzuregos;
        Reg(std::move(s));
    }
    for (uint32 mapId : { 0u /*EK: Duskwood / Hinterlands*/, 1u /*Kalimdor: Ashenvale / Feralas*/ })
    {
        for (uint32 entry : { 14887u /*Ysondre*/, 14888u /*Lethon*/, 14889u /*Emeriss*/, 14890u /*Taerar*/ })
        {
            BossEncounterSpec s; s.mapId = mapId; s.bossEntry = entry;
            s.name = (entry == 14887) ? "Ysondre" : (entry == 14888 ? "Lethon" : (entry == 14889 ? "Emeriss" : "Taerar"));
            s.flags = ENC_SNAP_TAUNT_ON_THREAT_DROP;
            s.customTick = &TickWorldBossEmeraldDragon;
            Reg(std::move(s));
        }
    }
}
