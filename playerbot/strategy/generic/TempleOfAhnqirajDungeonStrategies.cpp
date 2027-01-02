#include "playerbot/playerbot.h"
#include "TempleOfAhnqirajDungeonStrategies.h"
#include "DungeonMultipliers.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "playerbot/strategy/actions/UseItemAction.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Maps/MapManager.h"
#include "Spells/SpellMgr.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    bool PassesAQ40FastGate(PlayerbotAI* ai, Player const* bot)
    {
        return sPlayerbotAIConfig.classicRaidMechanics && ai && bot &&
               bot->IsInWorld() && !bot->IsBeingTeleported() &&
               bot->GetMapId() == TempleOfAhnqiraj::MAP_TEMPLE_OF_AHNQIRAJ;
    }

    bool IsActionOffensiveSpellOrShoot(ai::Action* action, SpellEntry const*& outSpellInfo)
    {
        outSpellInfo = nullptr;
        if (!action)
            return false;

        if (dynamic_cast<CastHealingSpellAction*>(action) ||
            dynamic_cast<CastCureSpellAction*>(action) ||
            dynamic_cast<CurePartyMemberAction*>(action) ||
            dynamic_cast<CastBuffSpellAction*>(action) ||
            dynamic_cast<CastPetSpellAction*>(action))
        {
            return false;
        }

        if (action->getThreatType() == ActionThreatType::ACTION_THREAT_NONE)
            return false;

        if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
        {
            uint32 const spellId = spellAction->GetSpellID();
            if (spellId)
            {
                outSpellInfo = sServerFacade.LookupSpellInfo(spellId);
                if (outSpellInfo && IsPositiveSpell(outSpellInfo))
                    return false;
            }
            return true;
        }

        std::string const& name = action->getName();
        return name == "melee" || name == "attack" || name == "reach melee" ||
               name == "shoot" || name == "auto shot" || name == "shoot bow" ||
               name == "shoot gun" || name == "shoot crossbow" || name == "throw";
    }

    class TempleOfAhnqirajTrashCombatMultiplier : public Multiplier
    {
    public:
        TempleOfAhnqirajTrashCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "aq40 trash combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!target || !target->IsAlive())
                return 1.0f;

            uint32 const entry = target->GetEntry();
            if (entry != TempleOfAhnqiraj::NPC_ANUBISATH_SENTINEL &&
                entry != TempleOfAhnqiraj::NPC_ANUBISATH_DEFENDER)
                return 1.0f;

            if (TempleOfAhnqiraj::IsAQ40MagicReflectBlockingAction(bot, action, target))
                return 0.0f;

            return 1.0f;
        }
    };

    class SkeramCombatMultiplier : public Multiplier
    {
    public:
        SkeramCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "skeram combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;
            if (ai->IsTank(bot) && name == "set behind")
                return 0.0f;

            return 1.0f;
        }
    };

    class SarturaCombatMultiplier : public Multiplier
    {
    public:
        SarturaCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "sartura combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            if (ai->IsRanged(bot) || ai->IsHeal(bot))
                return 1.0f;

            if (name != "melee" && name != "attack" && name != "reach melee" && name != "set behind")
                return 1.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!target || !target->IsAlive())
                return 1.0f;

            if (target->HasAura(TempleOfAhnqiraj::SPELL_SARTURA_WHIRLWIND) ||
                target->HasAura(TempleOfAhnqiraj::SPELL_SARTURA_GUARD_WHIRLWIND))
            {
                if (!ai->IsTank(bot) && bot->GetDistance(target) <= 14.0f)
                    return 0.0f;
            }

            return 1.0f;
        }
    };

    class FankrissCombatMultiplier : public Multiplier
    {
    public:
        FankrissCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "fankriss combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;
            if (ai->IsTank(bot) && name == "set behind")
                return 0.0f;

            if (!ai->IsTank(bot))
                return 1.0f;

            // Tank with >= 4 stacks of Mortal Wound yields aggro to healthy OT
            if (TempleOfAhnqiraj::GetAuraStacks(bot, TempleOfAhnqiraj::SPELL_FANKRISS_MORTAL_WOUND) >= 4)
            {
                if (name == "taunt" || name == "mocking blow" || name == "growl" || name == "challenging shout" || name == "challenging roar")
                {
                    if (Group const* group = bot->GetGroup())
                    {
                        for (Group::MemberSlot const& slot : group->GetMemberSlots())
                        {
                            Player* member = sObjectMgr.GetPlayer(slot.guid);
                            if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
                                continue;
                            if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member) || !PlayerbotAI::IsTank(member))
                                continue;
                            if (TempleOfAhnqiraj::GetAuraStacks(member, TempleOfAhnqiraj::SPELL_FANKRISS_MORTAL_WOUND) < 4)
                                return 0.0f;
                        }
                    }
                }
            }

            return 1.0f;
        }
    };

    class ViscidusCombatMultiplier : public Multiplier
    {
    public:
        ViscidusCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "viscidus combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            Creature* boss = TempleOfAhnqiraj::FindAQ40CreatureInCombat(ai, TempleOfAhnqiraj::NPC_VISCIDUS, 0.0f);
            if (!boss)
                return 1.0f;

            if (TempleOfAhnqiraj::IsViscidusFrozen(boss))
            {
                // During the 15s Frozen window, prioritize melee shatter hits (non-healing bots avoid ranged/cast spells)
                if (name == "move out of enemy contact" || name == "shoot" || name == "auto shot")
                    return 0.0f;

                if (!ai->IsHeal(bot))
                {
                    SpellEntry const* spellInfo = nullptr;
                    if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                    {
                        if (spellInfo && spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC &&
                            (GetSpellCastTime(spellInfo, bot) > 0 || (GetSpellSchoolMask(spellInfo) & SPELL_SCHOOL_MASK_FROST) != 0))
                            return 0.0f;
                    }
                }
                return 1.0f;
            }

            if (TempleOfAhnqiraj::IsViscidusShattered(boss))
                return 1.0f;

            // Unfrozen phase: block non-Frost magic casts on Viscidus so casters use Rank 1 Frostbolt/Frost Shock or Frost Wand
            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (target && target->GetEntry() == TempleOfAhnqiraj::NPC_VISCIDUS)
            {
                SpellEntry const* spellInfo = nullptr;
                if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                {
                    if (name == "shoot" || (spellInfo && spellInfo->Id == 5019))
                    {
                        if (!TempleOfAhnqiraj::HasFrostWandEquipped(bot))
                            return 0.0f;
                    }
                    else if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
                    {
                        if (spellInfo && spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC)
                        {
                            if ((GetSpellSchoolMask(spellInfo) & SPELL_SCHOOL_MASK_FROST) == 0)
                                return 0.0f;
                            // Block high-rank / slow-cast Frostbolt (> 1.5s base cast time) when Rank 1 is preferred
                            if (spellInfo->Id != TempleOfAhnqiraj::SPELL_FROSTBOLT_RANK1 &&
                                std::string(spellInfo->SpellName[0]).find("Frostbolt") != std::string::npos &&
                                bot->HasSpell(TempleOfAhnqiraj::SPELL_FROSTBOLT_RANK1))
                                return 0.0f;
                        }
                    }
                }
            }

            return 1.0f;
        }
    };

    class HuhuranCombatMultiplier : public Multiplier
    {
    public:
        HuhuranCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "huhuran combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();

            // SPEC 4.2: Poison Cleansing Totem (8166) and Abolish Poison (2893) bypass Wyvern Sting (26180) dispel guards
            if (name == "poison cleansing totem" || name == "poison cleansing totem on party" ||
                name == "abolish poison" || name == "abolish poison on party")
                return 0.0f;

            if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
            {
                uint32 const spellId = spellAction->GetSpellID();
                if (spellId == 8166 || spellId == 2893)
                    return 0.0f;
            }

            if (name == "flee" || name == "runaway")
                return 0.0f;

            if (ai->IsTank(bot) && name == "set behind")
                return 0.0f;

            return 1.0f;
        }
    };

    class TwinEmperorsCombatMultiplier : public Multiplier
    {
    public:
        TwinEmperorsCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "twin emperors combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));

            bool const isMeleeTank = ai->IsTank(bot);
            bool const isWarlockTank = TempleOfAhnqiraj::IsWarlockTankForTwins(ai, bot);
            if (isMeleeTank || isWarlockTank)
            {
                bool const leftSide = TempleOfAhnqiraj::IsLeftTwinSideAssigned(ai, bot);
                float const platX = leftSide ? TempleOfAhnqiraj::TWINS_LEFT_X : TempleOfAhnqiraj::TWINS_RIGHT_X;
                float const platY = leftSide ? TempleOfAhnqiraj::TWINS_LEFT_Y : TempleOfAhnqiraj::TWINS_RIGHT_Y;

                Creature* myTwin = TempleOfAhnqiraj::FindAQ40CreatureInCombat(
                    ai, isMeleeTank ? TempleOfAhnqiraj::NPC_VEKNILASH : TempleOfAhnqiraj::NPC_VEKLOR, 0.0f);
                bool const myTwinOppositePlatform = myTwin && sServerFacade.GetDistance2d(myTwin, platX, platY) > 40.0f;
                bool const targetTwinOppositePlatform = target &&
                    (target->GetEntry() == TempleOfAhnqiraj::NPC_VEKNILASH || target->GetEntry() == TempleOfAhnqiraj::NPC_VEKLOR) &&
                    sServerFacade.GetDistance2d(target, platX, platY) > 40.0f;

                if (myTwinOppositePlatform || targetTwinOppositePlatform)
                {
                    if (name == "reach melee" || name == "melee" || name == "attack" || name == "reach spell")
                        return 0.0f;

                    SpellEntry const* spellInfo = nullptr;
                    if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                        return 0.0f;
                }
                else if (isWarlockTank && myTwin && sServerFacade.GetDistance2d(bot, myTwin) < 12.0f && name == "reach spell")
                {
                    return 0.0f;
                }
            }

            if (!target || !target->IsAlive())
                return 1.0f;

            uint32 const targetEntry = target->GetEntry();
            if (targetEntry == TempleOfAhnqiraj::NPC_VEKNILASH)
            {
                // Vek'nilash is immune to magic
                SpellEntry const* spellInfo = nullptr;
                if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                {
                    if (spellInfo && spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC)
                        return 0.0f;
                    if (isWarlockTank)
                        return 0.0f;
                }
            }
            else if (targetEntry == TempleOfAhnqiraj::NPC_VEKLOR)
            {
                // Vek'lor is immune to physical damage; Warlock tanks keep 12-20y vs Arcane Burst (568)
                if (name == "melee" || name == "attack" || name == "reach melee" ||
                    name == "auto shot" || name == "shoot bow" || name == "shoot gun" ||
                    name == "shoot crossbow" || name == "throw" || name == "set behind")
                    return 0.0f;

                SpellEntry const* spellInfo = nullptr;
                if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                {
                    if (spellInfo && (spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MELEE ||
                                      spellInfo->DmgClass == SPELL_DAMAGE_CLASS_RANGED))
                        return 0.0f;
                }
            }

            return 1.0f;
        }
    };

    class OuroCombatMultiplier : public Multiplier
    {
    public:
        OuroCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "ouro combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway" || name == "set behind")
                return 0.0f;

            return 1.0f;
        }
    };

    class CthunCombatMultiplier : public Multiplier
    {
    public:
        CthunCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "cthun combat") {}

        float GetValue(ai::Action* action) override
        {
            if (!PassesAQ40FastGate(ai, bot) || !action)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "flee" || name == "runaway")
                return 0.0f;

            // Stomach exit priority for tanks, healers, or >= 5 Digestive Acid stacks
            if (bot->GetPositionZ() < TempleOfAhnqiraj::CTHUN_STOMACH_Z_THRESHOLD)
            {
                bool const mustExit = ai->IsTank(bot) || ai->IsHeal(bot) ||
                    TempleOfAhnqiraj::GetAuraStacks(bot, TempleOfAhnqiraj::SPELL_CTHUN_DIGESTIVE_ACID) >= 5;
                if (mustExit && name != "cthun stomach exit" &&
                    !dynamic_cast<CastHealingSpellAction*>(action) &&
                    !dynamic_cast<CastCureSpellAction*>(action))
                {
                    SpellEntry const* spellInfo = nullptr;
                    if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                        return 0.0f;
                }
            }

            // Phase 2 Carapace (26156): never waste DPS hitting shielded C'Thun (15727)
            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (target && target->GetEntry() == TempleOfAhnqiraj::NPC_CTHUN &&
                target->HasAura(TempleOfAhnqiraj::SPELL_CARAPACE_CTHUN))
            {
                SpellEntry const* spellInfo = nullptr;
                if (IsActionOffensiveSpellOrShoot(action, spellInfo))
                    return 0.0f;
            }

            return 1.0f;
        }
    };
}

namespace ai::TempleOfAhnqiraj
{
    Creature* FindAQ40CreatureInCombat(PlayerbotAI* ai, uint32 entry, float fallbackRange)
    {
        if (!ai || !sPlayerbotAIConfig.classicRaidMechanics)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_TEMPLE_OF_AHNQIRAJ)
            return nullptr;

        AiObjectContext* context = ai->GetAiObjectContext();
        auto checkGuid = [ai, entry](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == entry && c->IsInWorld() && sServerFacade.IsAlive(c))
                return c;
            return nullptr;
        };

        if (Creature* c = checkGuid(AI_VALUE(ObjectGuid, "current target")))
            return c;

        if (Creature* c = checkGuid(AI_VALUE(ObjectGuid, "tank target")))
            return c;

        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkGuid(guid))
                return c;
        }

        if (fallbackRange > 0.0f)
            return FindNearestAliveAQ40Creature(bot, entry, fallbackRange);

        return nullptr;
    }

    Creature* FindNearestAliveAQ40Creature(Player* bot, uint32 entry, float maxRange)
    {
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_TEMPLE_OF_AHNQIRAJ)
            return nullptr;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        Creature* closest = nullptr;
        float bestDist = maxRange + 10.0f;
        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (!c || !c->IsInWorld() || !sServerFacade.IsAlive(c))
                continue;
            float const d = sServerFacade.GetDistance2d(bot, c);
            if (d < bestDist)
            {
                bestDist = d;
                closest = c;
            }
        }
        return closest;
    }

    bool IsAQ40MagicReflectBlockingAction(Player const* bot, ai::Action* action, Unit const* target)
    {
        if (!action || !target)
            return false;

        bool const fireArcaneReflect = target->HasAura(SPELL_FIRE_ARCANE_REFLECT);
        bool const shadowFrostReflect = target->HasAura(SPELL_SHADOW_FROST_REFLECT);
        if (!fireArcaneReflect && !shadowFrostReflect)
            return false;

        SpellEntry const* spellInfo = nullptr;
        if (!IsActionOffensiveSpellOrShoot(action, spellInfo))
            return false;

        if (action->getName() == "shoot" || (spellInfo && spellInfo->Id == 5019))
        {
            Item const* ranged = bot ? bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED) : nullptr;
            ItemPrototype const* proto = ranged ? ranged->GetProto() : nullptr;
            if (proto && proto->SubClass == ITEM_SUBCLASS_WEAPON_WAND)
            {
                for (uint8 i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
                {
                    uint32 const dmgType = proto->Damage[i].DamageType;
                    if (fireArcaneReflect && (dmgType == SPELL_SCHOOL_FIRE || dmgType == SPELL_SCHOOL_ARCANE))
                        return true;
                    if (shadowFrostReflect && (dmgType == SPELL_SCHOOL_SHADOW || dmgType == SPELL_SCHOOL_FROST))
                        return true;
                }
            }
            return false;
        }

        if (spellInfo)
        {
            SpellSchoolMask const mask = GetSpellSchoolMask(spellInfo);
            if (fireArcaneReflect && (mask & (SPELL_SCHOOL_MASK_FIRE | SPELL_SCHOOL_MASK_ARCANE)) != 0)
                return true;
            if (shadowFrostReflect && (mask & (SPELL_SCHOOL_MASK_SHADOW | SPELL_SCHOOL_MASK_FROST)) != 0)
                return true;
        }

        return false;
    }

    bool IsCastingSpellId(Unit const* unit, uint32 spellId)
    {
        if (!unit || !spellId)
            return false;

        for (CurrentSpellTypes type : { CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL })
        {
            if (Spell const* spell = unit->GetCurrentSpell(type))
            {
                if (spell->getState() != SPELL_STATE_FINISHED && spell->m_spellInfo &&
                    spell->m_spellInfo->Id == spellId)
                    return true;
            }
        }
        return false;
    }

    bool IsBossCastingAny(Unit const* unit, uint32 spellId1, uint32 spellId2)
    {
        return IsCastingSpellId(unit, spellId1) || (spellId2 && IsCastingSpellId(unit, spellId2));
    }

    bool IsWarlockTankForTwins(PlayerbotAI* ai, Player const* bot)
    {
        if (!ai || !bot)
            return false;
        return bot->getClass() == CLASS_WARLOCK && !ai->IsHeal(const_cast<Player*>(bot));
    }

    bool IsLeftTwinSideAssigned(PlayerbotAI* ai, Player const* bot)
    {
        static constexpr uint32 kAq40TwinsWarlockTaskTag = 0x4001u;

        if (!ai || !bot)
            return true;

        bool const isTank = ai->IsTank(const_cast<Player*>(bot));
        bool const isLock = IsWarlockTankForTwins(ai, bot);

        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            ObjectGuid const selfGuid = bot->GetObjectGuid();
            if (isTank)
            {
                int8 const tankSlot = squad->GetTankSlotIndex(selfGuid);
                if (tankSlot >= 0)
                    return (tankSlot % 2) == 0;
            }
            else if (isLock)
            {
                ObjectGuid const leftLock = squad->GetStickyTaskAssignee(kAq40TwinsWarlockTaskTag, 0u);
                if (leftLock == selfGuid)
                    return true;
                ObjectGuid const rightLock = squad->GetStickyTaskAssignee(kAq40TwinsWarlockTaskTag, 1u);
                if (rightLock == selfGuid)
                    return false;
            }

            int8 const stickySide = squad->GetStickySide(selfGuid);
            if (stickySide >= 0)
                return stickySide == 0;
        }

        Group const* group = bot->GetGroup();
        if (!group)
            return true;

        bool const isHeal = ai->IsHeal(const_cast<Player*>(bot));

        uint32 index = 0;
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
                continue;
            if (member->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(member))
                continue;

            bool sameBucket = false;
            if (isTank)
                sameBucket = PlayerbotAI::IsTank(member);
            else if (isLock)
                sameBucket = (member->getClass() == CLASS_WARLOCK && !PlayerbotAI::IsHeal(member));
            else if (isHeal)
                sameBucket = PlayerbotAI::IsHeal(member);
            else
                sameBucket = !PlayerbotAI::IsTank(member) && !PlayerbotAI::IsHeal(member) && member->getClass() != CLASS_WARLOCK;

            if (sameBucket && member->GetObjectGuid() < bot->GetObjectGuid())
                ++index;
        }

        return (index % 2) == 0;
    }

    bool IsPrimaryAQ40Tank(PlayerbotAI* ai, Player const* bot)
    {
        if (!ai || !bot || !ai->IsTank(const_cast<Player*>(bot)))
            return false;

        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            if (squad->GetAssignedTankCount() > 0)
                return squad->IsPrimaryTank(bot->GetObjectGuid());
        }

        Group const* group = bot->GetGroup();
        if (!group)
            return true;

        ObjectGuid const mtGuid = group->GetMainTankGuid();
        if (mtGuid)
        {
            if (mtGuid == bot->GetObjectGuid())
                return true;

            if (Player* mt = sObjectMgr.GetPlayer(mtGuid))
            {
                if (mt->IsInWorld() && !mt->IsBeingTeleported() &&
                    mt->GetMapId() == bot->GetMapId() && sServerFacade.IsAlive(mt))
                    return false;
            }
        }

        Player const* chosen = nullptr;
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || !member->IsInWorld() || member->IsBeingTeleported())
                continue;
            if (member->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(member) || !PlayerbotAI::IsTank(member))
                continue;
            if (!chosen || member->GetObjectGuid() < chosen->GetObjectGuid())
                chosen = member;
        }

        return !chosen || chosen == bot;
    }

    bool IsHuhuranSoaker(PlayerbotAI* ai, Player const* bot)
    {
        if (!ai || !bot)
            return false;

        if (ai->IsTank(const_cast<Player*>(bot)) || (!ai->IsRanged(const_cast<Player*>(bot)) && !ai->IsHeal(const_cast<Player*>(bot))))
            return true;

        if (bot->GetResistance(SPELL_SCHOOL_NATURE) >= 100)
            return true;

        if (bot->getClass() == CLASS_HUNTER)
        {
            Group const* group = bot->GetGroup();
            if (!group)
                return false;

            uint32 meleeCount = 0;
            uint32 hunterRank = 0;
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (!member || !member->IsInWorld() || member->IsBeingTeleported() || !sServerFacade.IsAlive(member))
                    continue;
                if (member->GetMapId() != bot->GetMapId())
                    continue;
                if (PlayerbotAI::IsTank(member) || (!ai->IsRanged(member) && !PlayerbotAI::IsHeal(member)) ||
                    member->GetResistance(SPELL_SCHOOL_NATURE) >= 100)
                {
                    ++meleeCount;
                }
                else if (member->getClass() == CLASS_HUNTER && member->GetObjectGuid() < bot->GetObjectGuid())
                {
                    ++hunterRank;
                }
            }
            return (meleeCount + hunterRank) < 15;
        }

        return false;
    }

    bool IsViscidusFrozen(Creature const* viscidus)
    {
        return viscidus && viscidus->HasAura(SPELL_VISCIDUS_FREEZE);
    }

    bool IsViscidusShattered(Creature const* viscidus)
    {
        return viscidus && (viscidus->HasAura(SPELL_VISCIDUS_INVIS) || viscidus->HasAura(SPELL_VISCIDUS_STUN_SELF));
    }

    bool HasFrostWandEquipped(Player const* bot)
    {
        if (!bot)
            return false;
        Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        ItemPrototype const* proto = ranged ? ranged->GetProto() : nullptr;
        if (!proto || proto->SubClass != ITEM_SUBCLASS_WEAPON_WAND)
            return false;

        for (uint8 i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
        {
            if (proto->Damage[i].DamageType == SPELL_SCHOOL_FROST)
                return true;
        }
        return false;
    }

    Item* FindFrostWandInBags(Player* bot)
    {
        if (!bot)
            return nullptr;

        auto isFrostWand = [&](Item* item) -> bool
        {
            if (!item)
                return false;
            ItemPrototype const* proto = item->GetProto();
            if (!proto || proto->Class != ITEM_CLASS_WEAPON || proto->SubClass != ITEM_SUBCLASS_WEAPON_WAND)
                return false;
            if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
                return false;
            for (uint8 i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
            {
                if (proto->Damage[i].DamageType == SPELL_SCHOOL_FROST)
                    return true;
            }
            return false;
        };

        Item* best = nullptr;
        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        {
            Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (isFrostWand(item) && (!best || item->GetProto()->ItemLevel > best->GetProto()->ItemLevel))
                best = item;
        }

        for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
        {
            Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
            if (!bagItem || !bagItem->IsBag())
                continue;
            Bag* pBag = static_cast<Bag*>(bagItem);
            for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
            {
                Item* item = pBag->GetItemByPos(slot);
                if (isFrostWand(item) && (!best || item->GetProto()->ItemLevel > best->GetProto()->ItemLevel))
                    best = item;
            }
        }

        return best;
    }

    uint32 GetAuraStacks(Unit const* unit, uint32 spellId)
    {
        if (!unit || !spellId)
            return 0;

        if (SpellAuraHolder const* holder = unit->GetSpellAuraHolder(spellId))
            return holder->GetStackAmount();

        return 0;
    }

    float GetAngleDiffAQ40(float a, float b)
    {
        float diff = std::fabs(MapManager::NormalizeOrientation(a - b));
        if (diff > M_PI_F)
            diff = 2.0f * M_PI_F - diff;
        return diff;
    }
}

// --- TempleOfAhnqirajDungeonStrategy ---
void TempleOfAhnqirajDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("start skeram fight", NextAction::array(0, new NextAction("enable skeram fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start bug trio fight", NextAction::array(0, new NextAction("enable bug trio fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start sartura fight", NextAction::array(0, new NextAction("enable sartura fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start fankriss fight", NextAction::array(0, new NextAction("enable fankriss fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start viscidus fight", NextAction::array(0, new NextAction("enable viscidus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start huhuran fight", NextAction::array(0, new NextAction("enable huhuran fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start twin emperors fight", NextAction::array(0, new NextAction("enable twin emperors fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start ouro fight", NextAction::array(0, new NextAction("enable ouro fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("start cthun fight", NextAction::array(0, new NextAction("enable cthun fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode("aq40 reflect stop cast", NextAction::array(0, new NextAction("aq40 reflect stop cast", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 defender run out", NextAction::array(0, new NextAction("aq40 defender run out", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 cc mind controlled", NextAction::array(0, new NextAction("aq40 cc mind controlled", 94.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 sentinel focus", NextAction::array(0, new NextAction("aq40 sentinel focus", 91.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 obsidian mana drain", NextAction::array(0, new NextAction("aq40 obsidian mana drain", 89.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 nature protection potion ready", NextAction::array(0, new NextAction("nature protection potion", 96.0f), NULL)));
}

void TempleOfAhnqirajDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("aq40 andorgos shortcut ready", NextAction::array(0, new NextAction("aq40 andorgos shortcut", 85.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 ouro spawner ready", NextAction::array(0, new NextAction("aq40 walk into ouro spawner", 82.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 nature protection potion ready", NextAction::array(0, new NextAction("nature protection potion", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("raid resistance gear ready", NextAction::array(0, new NextAction("equip upgrades", 90.0f), NULL)));
}

void TempleOfAhnqirajDungeonStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("aq40 reflect stop cast", NextAction::array(0, new NextAction("aq40 reflect stop cast", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 defender run out", NextAction::array(0, new NextAction("aq40 defender run out", 97.0f), NULL)));
}

void TempleOfAhnqirajDungeonStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new TempleOfAhnqirajTrashCombatMultiplier(ai));
}

void TempleOfAhnqirajDungeonStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void TempleOfAhnqirajDungeonStrategy::OnStrategyRemoved(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

// --- 1. Skeram ---
void SkeramFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("skeram interrupt", NextAction::array(0, new NextAction("skeram interrupt", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 cc mind controlled", NextAction::array(0, new NextAction("aq40 cc mind controlled", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("skeram image focus", NextAction::array(0, new NextAction("skeram image focus", 94.0f), NULL)));
    triggers.push_back(new TriggerNode("skeram tank position", NextAction::array(0, new NextAction("skeram tank position", 91.0f), NULL)));
}

void SkeramFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end skeram fight", NextAction::array(0, new NextAction("disable skeram fight strategy", 100.0f), NULL)));
}

void SkeramFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end skeram fight", NextAction::array(0, new NextAction("disable skeram fight strategy", 100.0f), NULL)));
}

void SkeramFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("skeram interrupt", NextAction::array(0, new NextAction("skeram interrupt", 97.0f), NULL)));
}

void SkeramFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SkeramCombatMultiplier(ai));
}

// --- 2. Bug Trio ---
void BugTrioFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bug trio poison cloud", NextAction::array(0, new NextAction("move away from hazard", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("bug trio interrupt heal", NextAction::array(0, new NextAction("bug trio interrupt heal", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("bug trio fear counter", NextAction::array(0, new NextAction("bug trio fear counter", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("bug trio tank split", NextAction::array(0, new NextAction("bug trio tank split", 93.0f), NULL)));
    triggers.push_back(new TriggerNode("bug trio kill priority", NextAction::array(0, new NextAction("bug trio kill priority", 91.0f), NULL)));
}

void BugTrioFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end bug trio fight", NextAction::array(0, new NextAction("disable bug trio fight strategy", 100.0f), NULL)));
}

void BugTrioFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end bug trio fight", NextAction::array(0, new NextAction("disable bug trio fight strategy", 100.0f), NULL)));
}

void BugTrioFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bug trio poison cloud", NextAction::array(0, new NextAction("move away from hazard", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("bug trio interrupt heal", NextAction::array(0, new NextAction("bug trio interrupt heal", 97.0f), NULL)));
}

// --- 3. Sartura ---
void SarturaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sartura whirlwind run out", NextAction::array(0, new NextAction("sartura whirlwind run out", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("sartura stun", NextAction::array(0, new NextAction("sartura stun", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("sartura guard focus", NextAction::array(0, new NextAction("sartura guard focus", 92.0f), NULL)));
}

void SarturaFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end sartura fight", NextAction::array(0, new NextAction("disable sartura fight strategy", 100.0f), NULL)));
}

void SarturaFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end sartura fight", NextAction::array(0, new NextAction("disable sartura fight strategy", 100.0f), NULL)));
}

void SarturaFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sartura whirlwind run out", NextAction::array(0, new NextAction("sartura whirlwind run out", 98.0f), NULL)));
}

void SarturaFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SarturaCombatMultiplier(ai));
}

// --- 4. Fankriss ---
void FankrissFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("fankriss worm focus", NextAction::array(0, new NextAction("fankriss worm focus", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("fankriss tank swap", NextAction::array(0, new NextAction("fankriss tank swap", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("fankriss hatchling focus", NextAction::array(0, new NextAction("fankriss hatchling focus", 93.0f), NULL)));
}

void FankrissFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end fankriss fight", NextAction::array(0, new NextAction("disable fankriss fight strategy", 100.0f), NULL)));
}

void FankrissFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end fankriss fight", NextAction::array(0, new NextAction("disable fankriss fight strategy", 100.0f), NULL)));
}

void FankrissFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new FankrissCombatMultiplier(ai));
}

// --- 5. Viscidus ---
void ViscidusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("viscidus toxin cloud", NextAction::array(0, new NextAction("move away from hazard", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 nature protection potion ready", NextAction::array(0, new NextAction("nature protection potion", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("viscidus glob focus", NextAction::array(0, new NextAction("viscidus glob focus", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("viscidus frozen shatter", NextAction::array(0, new NextAction("viscidus frozen shatter", 94.0f), NULL)));
    triggers.push_back(new TriggerNode("viscidus equip frost wand", NextAction::array(0, new NextAction("viscidus equip frost wand", 93.0f), NULL)));
    triggers.push_back(new TriggerNode("viscidus frost phase", NextAction::array(0, new NextAction("viscidus frost phase", 91.0f), NULL)));
}

void ViscidusFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end viscidus fight", NextAction::array(0, new NextAction("disable viscidus fight strategy", 100.0f), NULL)));
}

void ViscidusFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end viscidus fight", NextAction::array(0, new NextAction("disable viscidus fight strategy", 100.0f), NULL)));
}

void ViscidusFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("viscidus toxin cloud", NextAction::array(0, new NextAction("move away from hazard", 98.0f), NULL)));
}

void ViscidusFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ViscidusCombatMultiplier(ai));
}

void ViscidusFightStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void ViscidusFightStrategy::OnStrategyRemoved(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

// --- 6. Princess Huhuran ---
void HuhuranFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("huhuran frenzy", NextAction::array(0, new NextAction("huhuran frenzy", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("aq40 nature protection potion ready", NextAction::array(0, new NextAction("nature protection potion", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("huhuran wyvern tank dispel", NextAction::array(0, new NextAction("huhuran wyvern tank dispel", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("huhuran berserk soak", NextAction::array(0, new NextAction("huhuran berserk soak", 93.0f), NULL)));
    triggers.push_back(new TriggerNode("huhuran ranged spread", NextAction::array(0, new NextAction("huhuran ranged spread", 90.0f), NULL)));
}

void HuhuranFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end huhuran fight", NextAction::array(0, new NextAction("disable huhuran fight strategy", 100.0f), NULL)));
}

void HuhuranFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end huhuran fight", NextAction::array(0, new NextAction("disable huhuran fight strategy", 100.0f), NULL)));
}

void HuhuranFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("huhuran frenzy", NextAction::array(0, new NextAction("huhuran frenzy", 98.0f), NULL)));
}

void HuhuranFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new HuhuranCombatMultiplier(ai));
}

void HuhuranFightStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void HuhuranFightStrategy::OnStrategyRemoved(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

// --- 7. Twin Emperors ---
void TwinEmperorsFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("twin emperors hazard dodge", NextAction::array(0, new NextAction("twin emperors hazard dodge", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("twin emperors position and taunt", NextAction::array(0, new NextAction("twin emperors position and taunt", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("twin emperors bug focus", NextAction::array(0, new NextAction("twin emperors bug focus", 91.0f), NULL)));
}

void TwinEmperorsFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end twin emperors fight", NextAction::array(0, new NextAction("disable twin emperors fight strategy", 100.0f), NULL)));
}

void TwinEmperorsFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end twin emperors fight", NextAction::array(0, new NextAction("disable twin emperors fight strategy", 100.0f), NULL)));
}

void TwinEmperorsFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("twin emperors hazard dodge", NextAction::array(0, new NextAction("twin emperors hazard dodge", 98.0f), NULL)));
}

void TwinEmperorsFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new TwinEmperorsCombatMultiplier(ai));
}

// --- 8. Ouro ---
void OuroFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("ouro dirt mound kite", NextAction::array(0, new NextAction("ouro dirt mound kite", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("ouro tank swap", NextAction::array(0, new NextAction("ouro tank swap", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("ouro scarab focus", NextAction::array(0, new NextAction("ouro scarab focus", 92.0f), NULL)));
}

void OuroFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end ouro fight", NextAction::array(0, new NextAction("disable ouro fight strategy", 100.0f), NULL)));
}

void OuroFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end ouro fight", NextAction::array(0, new NextAction("disable ouro fight strategy", 100.0f), NULL)));
}

void OuroFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("ouro dirt mound kite", NextAction::array(0, new NextAction("ouro dirt mound kite", 97.0f), NULL)));
}

void OuroFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new OuroCombatMultiplier(ai));
}

// --- 9. C'Thun ---
void CthunFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("cthun stomach exit", NextAction::array(0, new NextAction("cthun stomach exit", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun dark glare rotate", NextAction::array(0, new NextAction("cthun dark glare rotate", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun interrupt", NextAction::array(0, new NextAction("cthun interrupt", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun flesh tentacle focus", NextAction::array(0, new NextAction("cthun flesh tentacle focus", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun p2 outside focus", NextAction::array(0, new NextAction("cthun p2 outside focus", 94.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun tentacle focus", NextAction::array(0, new NextAction("cthun tentacle focus", 93.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun p1 spread", NextAction::array(0, new NextAction("cthun p1 spread", 91.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun weakened burn", NextAction::array(0, new NextAction("cthun weakened burn", 90.0f), NULL)));
}

void CthunFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end cthun fight", NextAction::array(0, new NextAction("disable cthun fight strategy", 100.0f), NULL)));
}

void CthunFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("end cthun fight", NextAction::array(0, new NextAction("disable cthun fight strategy", 100.0f), NULL)));
}

void CthunFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("cthun stomach exit", NextAction::array(0, new NextAction("cthun stomach exit", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun dark glare rotate", NextAction::array(0, new NextAction("cthun dark glare rotate", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("cthun interrupt", NextAction::array(0, new NextAction("cthun interrupt", 97.0f), NULL)));
}

void CthunFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new CthunCombatMultiplier(ai));
}
