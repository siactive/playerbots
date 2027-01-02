#include "SquadBlackboard.h"

#include "Entities/Player.h"
#include "Globals/ObjectMgr.h"
#include "Groups/Group.h"
#include "Maps/BotSenseState.h"
#include "Maps/Map.h"
#include "Spells/SpellMgr.h"
#include "playerbot/PlayerbotAI.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <vector>

namespace ai
{
    uint64 NowSquadMs()
    {
        return static_cast<uint64>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    namespace
    {
        constexpr uint32 kBgGroupKeyBit = 0x80000000u;

        bool IsKnownCriticalBossSpell(uint32 spellId)
        {
            switch (spellId)
            {
                case 28478: // Kel'Thuzad Frostbolt (single-target nuke)
                case 19775: // Sulfuron / Flamewaker Priest Dark Mending
                case 19779: // Inspire
                case 20604: // Lucifron Dominate Mind
                case 19659: // Gehennas / Shadowbolt
                case 23310: // Chromaggus Time Lapse (uncastable/boss)
                case 22539: // Nefarian Shadow Flame
                case 26103: // Ouro Sweep
                case 26050: // Skeram Arcane Explosion
                case 26192: // Skeram Arcane Explosion
                case 25807: // Princess Yauj Great Heal
                case 25808: // Princess Yauj Fear
                case 24375: // Hakkar / ZG / AQ boss casts
                case 24189: // ZG Bloodlord / Priestess Great Heal
                case 24208: // High Priestess Mar'li / Thekal Great Heal
                case 24209: // High Priest Thekal Great Heal
                case 22883: // Jin'do Hex / Healing Wave
                case 15496: // Baron Rivendare / Stratholme / Scholo heals
                case 17145: // Scholo Dark Mending
                case 16583: // LBRS / UBRS Shadow Mend / Heal
                case 15586: // Blackrock Summoner / Heal
                    return true;
                default:
                    return false;
            }
        }

        bool IsHighRiskCcMechanic(uint32 mech)
        {
            switch (mech)
            {
                case MECHANIC_CHARM:
                case MECHANIC_DISORIENTED:
                case MECHANIC_FEAR:
                case MECHANIC_KNOCKOUT:
                case MECHANIC_POLYMORPH:
                case MECHANIC_SLEEP:
                case MECHANIC_STUN:
                case MECHANIC_SILENCE:
                case MECHANIC_BANISH:
                case MECHANIC_SHACKLE:
                case MECHANIC_SAPPED:
                case MECHANIC_HORROR:
                case MECHANIC_TURN:
                    return true;
                default:
                    return false;
            }
        }

        bool IsAoeImplicitTarget(uint32 targetType)
        {
            switch (targetType)
            {
                case TARGET_ENUM_UNITS_ENEMY_AOE_AT_SRC_LOC:
                case TARGET_ENUM_UNITS_ENEMY_AOE_AT_DEST_LOC:
                case TARGET_ENUM_UNITS_ENEMY_IN_CONE_24:
                case TARGET_ENUM_UNITS_ENEMY_IN_CONE_54:
                case TARGET_ENUM_UNITS_ENEMY_AOE_AT_DYNOBJ_LOC:
                case TARGET_ENUM_UNITS_SCRIPT_AOE_AT_SRC_LOC:
                case TARGET_ENUM_UNITS_SCRIPT_AOE_AT_DEST_LOC:
                    return true;
                default:
                    return false;
            }
        }

        uint8 TargetTankHealerCount(uint8 totalHealers)
        {
            if (totalHealers <= 1)
                return 0;
            if (totalHealers == 2)
                return 1;
            if (totalHealers <= 5)
                return 2;
            return std::max<uint8>(2u, static_cast<uint8>((static_cast<uint32>(totalHealers) * 35u + 50u) / 100u));
        }

        enum class SideRoleBucket : uint8
        {
            Tank   = 0,
            Healer = 1,
            Dps    = 2
        };

        SideRoleBucket ClassifyMemberBucket(Player* member)
        {
            if (PlayerbotAI::IsTank(member))
                return SideRoleBucket::Tank;
            if (PlayerbotAI::IsHeal(member))
                return SideRoleBucket::Healer;
            return SideRoleBucket::Dps;
        }
    }

    // =========================================================================
    // Pillar 1: Healer Role Split & Incoming-Heal Reservations
    // =========================================================================

    SquadHealerRole SquadBlackboard::GetHealerRole(ObjectGuid botGuid) const
    {
        if (!botGuid)
            return SquadHealerRole::Any;

        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (size_t i = 0; i < kMaxHealerSlots; ++i)
        {
            if (m_healerSlots[i] == botGuid)
                return m_healerRoles[i];
        }
        return SquadHealerRole::Any;
    }

    uint32 SquadBlackboard::GetIncomingHealAmount(ObjectGuid targetGuid, ObjectGuid excludeCasterGuid) const
    {
        if (!targetGuid)
            return 0;

        uint64 const now = NowSquadMs();
        uint64 total = 0;
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (auto const& slot : m_incomingHeals)
        {
            if (!slot.targetGuid || slot.expiresAtMs <= now)
                continue;
            if (slot.targetGuid != targetGuid)
                continue;
            if (excludeCasterGuid && slot.casterGuid == excludeCasterGuid)
                continue;
            total += slot.amount;
        }
        return total > UINT32_MAX ? UINT32_MAX : static_cast<uint32>(total);
    }

    uint8 SquadBlackboard::GetIncomingHealerCount(ObjectGuid targetGuid, ObjectGuid excludeCasterGuid) const
    {
        if (!targetGuid)
            return 0;

        uint64 const now = NowSquadMs();
        uint8 count = 0;
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (auto const& slot : m_incomingHeals)
        {
            if (!slot.targetGuid || slot.expiresAtMs <= now)
                continue;
            if (slot.targetGuid != targetGuid)
                continue;
            if (excludeCasterGuid && slot.casterGuid == excludeCasterGuid)
                continue;
            if (count < UINT8_MAX)
                ++count;
        }
        return count;
    }

    void SquadBlackboard::RegisterIncomingHeal(ObjectGuid casterGuid, ObjectGuid targetGuid, uint32 amount, uint32 castTimeMs)
    {
        if (ai::IsInParallelBotSense() || !casterGuid || !targetGuid || amount == 0 || castTimeMs == 0)
            return;

        uint64 const now = NowSquadMs();
        uint64 const clampedCast = std::clamp<uint64>(castTimeMs, 250u, 8000u);
        uint64 const expiresAt = now + clampedCast + 250u;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        IncomingHealSlot* freeSlot = nullptr;
        IncomingHealSlot* oldestSlot = nullptr;

        for (auto& slot : m_incomingHeals)
        {
            if (slot.casterGuid == casterGuid)
            {
                slot.targetGuid  = targetGuid;
                slot.amount      = amount;
                slot.expiresAtMs = expiresAt;
                return;
            }
            if (!freeSlot && (!slot.casterGuid || slot.expiresAtMs <= now))
                freeSlot = &slot;
            if (!oldestSlot || slot.expiresAtMs < oldestSlot->expiresAtMs)
                oldestSlot = &slot;
        }

        IncomingHealSlot* dst = freeSlot ? freeSlot : oldestSlot;
        if (dst)
        {
            dst->casterGuid  = casterGuid;
            dst->targetGuid  = targetGuid;
            dst->amount      = amount;
            dst->expiresAtMs = expiresAt;
        }
    }

    void SquadBlackboard::ClearIncomingHealFrom(ObjectGuid casterGuid)
    {
        if (ai::IsInParallelBotSense() || !casterGuid)
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& slot : m_incomingHeals)
        {
            if (slot.casterGuid == casterGuid)
            {
                slot.casterGuid.Clear();
                slot.targetGuid.Clear();
                slot.amount = 0;
                slot.expiresAtMs = 0;
            }
        }
    }

    // =========================================================================
    // Pillar 2: Interrupt Rotation & Claim Registry
    // =========================================================================

    InterruptPriority SquadBlackboard::ClassifyInterruptSpell(SpellEntry const* spellInfo)
    {
        if (!spellInfo)
            return InterruptPriority::None;

        if (IsKnownCriticalBossSpell(spellInfo->Id))
            return InterruptPriority::CriticalBoss;

        if (IsHighRiskCcMechanic(spellInfo->Mechanic))
            return InterruptPriority::HealOrCc;

        bool hasDamage = false;
        bool hasHighDamage = false;
        bool hasHarmfulAura = false;

        uint32 const castTimeMs = GetSpellCastTime(spellInfo, nullptr);

        for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
        {
            uint32 const eff = spellInfo->Effect[i];
            if (!eff)
                continue;

            if (IsHighRiskCcMechanic(spellInfo->EffectMechanic[i]))
                return InterruptPriority::HealOrCc;

            switch (eff)
            {
                case SPELL_EFFECT_HEAL:
                case SPELL_EFFECT_HEAL_MAX_HEALTH:
                case SPELL_EFFECT_RESURRECT:
                case SPELL_EFFECT_RESURRECT_NEW:
                case SPELL_EFFECT_SUMMON:
                case SPELL_EFFECT_SUMMON_WILD:
                case SPELL_EFFECT_SUMMON_GUARDIAN:
                case SPELL_EFFECT_SUMMON_PET:
                case SPELL_EFFECT_SUMMON_TOTEM:
                case SPELL_EFFECT_SUMMON_DEMON:
                    return InterruptPriority::HealOrCc;

                case SPELL_EFFECT_APPLY_AURA:
                case SPELL_EFFECT_APPLY_AREA_AURA_ENEMY:
                case SPELL_EFFECT_PERSISTENT_AREA_AURA:
                {
                    uint32 const aura = spellInfo->EffectApplyAuraName[i];
                    switch (aura)
                    {
                        case SPELL_AURA_MOD_CHARM:
                        case SPELL_AURA_MOD_POSSESS:
                        case SPELL_AURA_MOD_FEAR:
                        case SPELL_AURA_MOD_CONFUSE:
                        case SPELL_AURA_MOD_STUN:
                        case SPELL_AURA_MOD_SILENCE:
                        case SPELL_AURA_MOD_PACIFY:
                        case SPELL_AURA_MOD_PACIFY_SILENCE:
                        case SPELL_AURA_PERIODIC_HEAL:
                            return InterruptPriority::HealOrCc;

                        case SPELL_AURA_PERIODIC_DAMAGE:
                        case SPELL_AURA_PERIODIC_LEECH:
                        case SPELL_AURA_PERIODIC_MANA_LEECH:
                            hasDamage = true;
                            if (IsAoeImplicitTarget(spellInfo->EffectImplicitTargetA[i]) ||
                                IsAoeImplicitTarget(spellInfo->EffectImplicitTargetB[i]))
                                hasHighDamage = true;
                            break;

                        case SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN:
                        case SPELL_AURA_MOD_DECREASE_SPEED:
                        case SPELL_AURA_MOD_ROOT:
                        case SPELL_AURA_MOD_HEALING_PCT:
                        case SPELL_AURA_MOD_STAT:
                        case SPELL_AURA_MOD_RESISTANCE:
                            hasHarmfulAura = true;
                            break;

                        default:
                            break;
                    }
                    break;
                }

                case SPELL_EFFECT_SCHOOL_DAMAGE:
                case SPELL_EFFECT_HEALTH_LEECH:
                case SPELL_EFFECT_POWER_BURN:
                case SPELL_EFFECT_POWER_DRAIN:
                case SPELL_EFFECT_ENVIRONMENTAL_DAMAGE:
                case SPELL_EFFECT_WEAPON_DAMAGE:
                case SPELL_EFFECT_WEAPON_DAMAGE_NOSCHOOL:
                case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
                {
                    hasDamage = true;
                    int32 const baseDmg = std::abs(spellInfo->EffectBasePoints[i] + 1);
                    bool const isAoe = IsAoeImplicitTarget(spellInfo->EffectImplicitTargetA[i]) ||
                                       IsAoeImplicitTarget(spellInfo->EffectImplicitTargetB[i]);
                    if (isAoe || castTimeMs >= 2500u || baseDmg >= 300)
                        hasHighDamage = true;
                    break;
                }

                default:
                    break;
            }
        }

        if (hasHighDamage)
            return InterruptPriority::HighDamage;
        if (hasDamage || hasHarmfulAura)
            return InterruptPriority::Filler;
        return InterruptPriority::None;
    }

    bool SquadBlackboard::IsInterruptAlreadyClaimed(ObjectGuid mobGuid, uint32 spellId, ObjectGuid selfGuid) const
    {
        if (!mobGuid)
            return false;

        uint64 const now = NowSquadMs();
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (auto const& claim : m_interruptClaims)
        {
            if (!claim.mobGuid || claim.expiresAtMs <= now)
                continue;
            if (claim.mobGuid != mobGuid)
                continue;
            if (spellId != 0 && claim.spellId != 0 && claim.spellId != spellId)
                continue;
            if (selfGuid && claim.claimerGuid == selfGuid)
                continue;
            return true;
        }
        return false;
    }

    bool SquadBlackboard::TryClaimInterrupt(ObjectGuid mobGuid, uint32 spellId, ObjectGuid claimerGuid, InterruptPriority prio, uint32 castRemainingMs)
    {
        if (ai::IsInParallelBotSense() || !mobGuid || !claimerGuid || prio == InterruptPriority::None)
            return false;

        uint64 const now = NowSquadMs();
        uint64 const ttl = std::clamp<uint64>(static_cast<uint64>(castRemainingMs) + 600u, 1000u, 6000u);
        uint64 const expiresAt = now + ttl;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        InterruptClaim* existingMine = nullptr;
        InterruptClaim* freeSlot = nullptr;
        InterruptClaim* oldestSlot = nullptr;

        for (auto& claim : m_interruptClaims)
        {
            bool const active = (claim.mobGuid && claim.expiresAtMs > now);
            if (active && claim.mobGuid == mobGuid && (spellId == 0 || claim.spellId == 0 || claim.spellId == spellId))
            {
                if (claim.claimerGuid != claimerGuid)
                    return false;
                existingMine = &claim;
            }
            if (!freeSlot && !active)
                freeSlot = &claim;
            if (!oldestSlot || claim.expiresAtMs < oldestSlot->expiresAtMs)
                oldestSlot = &claim;
        }

        InterruptClaim* dst = existingMine ? existingMine : (freeSlot ? freeSlot : oldestSlot);
        if (!dst)
            return false;

        dst->mobGuid     = mobGuid;
        dst->claimerGuid = claimerGuid;
        dst->spellId     = spellId;
        dst->priority    = prio;
        dst->expiresAtMs = expiresAt;
        return true;
    }

    void SquadBlackboard::ClearInterruptClaimsForMob(ObjectGuid mobGuid)
    {
        if (ai::IsInParallelBotSense() || !mobGuid)
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& claim : m_interruptClaims)
        {
            if (claim.mobGuid == mobGuid)
            {
                claim.mobGuid.Clear();
                claim.claimerGuid.Clear();
                claim.spellId = 0;
                claim.priority = InterruptPriority::None;
                claim.expiresAtMs = 0;
            }
        }
    }

    void SquadBlackboard::ClearAllInterruptClaims()
    {
        if (ai::IsInParallelBotSense())
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& claim : m_interruptClaims)
        {
            claim.mobGuid.Clear();
            claim.claimerGuid.Clear();
            claim.spellId = 0;
            claim.priority = InterruptPriority::None;
            claim.expiresAtMs = 0;
        }
    }

    // =========================================================================
    // Pillar 3: Sticky Encounter Role Roster
    // =========================================================================

    void SquadBlackboard::RefreshRosterIfNeeded(Group* group, Map* map, bool force)
    {
        if (ai::IsInParallelBotSense() || !group || !map)
            return;

        uint64 const now = NowSquadMs();
        m_lastActiveMs.store(now, std::memory_order_relaxed);
        uint32 const memberCount = group->GetMembersCount();

        {
            std::shared_lock<std::shared_mutex> rlock(m_mutex);
            if (!force && memberCount == m_lastRosterMemberCount &&
                (now <= m_lastRosterRefreshMs || (now - m_lastRosterRefreshMs) < 500u))
                return;
        }

        uint32 const targetMapId = map->GetId();
        uint32 const targetInstanceId = map->GetInstanceId();

        // Snapshot eligible same-map members before taking the blackboard write lock.
        struct MemberInfo
        {
            ObjectGuid     guid;
            bool           alive = false;
            bool           isTank = false;
            bool           isHealer = false;
            SideRoleBucket bucket = SideRoleBucket::Dps;
        };

        std::array<MemberInfo, kMaxSideAssigns> members{};
        size_t liveMemberCount = 0;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld())
                continue;
            if (member->GetMapId() != targetMapId || member->GetInstanceId() != targetInstanceId)
                continue;
            if (liveMemberCount >= kMaxSideAssigns)
                break;

            MemberInfo& info = members[liveMemberCount++];
            info.guid     = member->GetObjectGuid();
            info.alive    = member->IsAlive();
            info.isTank   = PlayerbotAI::IsTank(member);
            info.isHealer = PlayerbotAI::IsHeal(member);
            info.bucket   = ClassifyMemberBucket(member);
        }

        auto findMember = [&](ObjectGuid guid) -> MemberInfo const*
        {
            for (size_t i = 0; i < liveMemberCount; ++i)
            {
                if (members[i].guid == guid)
                    return &members[i];
            }
            return nullptr;
        };

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        uint64 const lockedNow = NowSquadMs();
        if (!force && memberCount == m_lastRosterMemberCount &&
            (lockedNow <= m_lastRosterRefreshMs || (lockedNow - m_lastRosterRefreshMs) < 500u))
            return;

        m_lastRosterRefreshMs = lockedNow;
        m_lastRosterMemberCount = memberCount;

        // 1) Sticky tank slots: clear only dead/missing/non-tank holders; surviving tanks keep their exact slot index!
        for (size_t i = 0; i < kMaxTankSlots; ++i)
        {
            if (!m_tankSlots[i])
                continue;
            MemberInfo const* m = findMember(m_tankSlots[i]);
            if (!m || !m->alive || !m->isTank)
                m_tankSlots[i].Clear();
        }
        for (size_t i = 0; i < liveMemberCount; ++i)
        {
            if (!members[i].alive || !members[i].isTank)
                continue;
            bool alreadyAssigned = false;
            size_t firstEmpty = kMaxTankSlots;
            for (size_t s = 0; s < kMaxTankSlots; ++s)
            {
                if (m_tankSlots[s] == members[i].guid)
                {
                    alreadyAssigned = true;
                    break;
                }
                if (!m_tankSlots[s] && firstEmpty == kMaxTankSlots)
                    firstEmpty = s;
            }
            if (!alreadyAssigned && firstEmpty < kMaxTankSlots)
                m_tankSlots[firstEmpty] = members[i].guid;
        }

        // 2) Sticky healer slots & TankHealer vs RaidHealer split.
        for (size_t i = 0; i < kMaxHealerSlots; ++i)
        {
            if (!m_healerSlots[i])
                continue;
            MemberInfo const* m = findMember(m_healerSlots[i]);
            if (!m || !m->alive || !m->isHealer)
            {
                m_healerSlots[i].Clear();
                m_healerRoles[i] = SquadHealerRole::Any;
            }
        }
        for (size_t i = 0; i < liveMemberCount; ++i)
        {
            if (!members[i].alive || !members[i].isHealer)
                continue;
            bool alreadyAssigned = false;
            size_t firstEmpty = kMaxHealerSlots;
            for (size_t s = 0; s < kMaxHealerSlots; ++s)
            {
                if (m_healerSlots[s] == members[i].guid)
                {
                    alreadyAssigned = true;
                    break;
                }
                if (!m_healerSlots[s] && firstEmpty == kMaxHealerSlots)
                    firstEmpty = s;
            }
            if (!alreadyAssigned && firstEmpty < kMaxHealerSlots)
            {
                m_healerSlots[firstEmpty] = members[i].guid;
                m_healerRoles[firstEmpty] = SquadHealerRole::Any;
            }
        }

        uint8 activeHealers = 0;
        uint8 curTankHealers = 0;
        for (size_t s = 0; s < kMaxHealerSlots; ++s)
        {
            if (!m_healerSlots[s])
                continue;
            ++activeHealers;
            if (m_healerRoles[s] == SquadHealerRole::TankHealer)
                ++curTankHealers;
        }

        if (activeHealers <= 1)
        {
            for (size_t s = 0; s < kMaxHealerSlots; ++s)
            {
                if (m_healerSlots[s])
                    m_healerRoles[s] = SquadHealerRole::Any;
            }
        }
        else
        {
            uint8 const desiredTankHealers = TargetTankHealerCount(activeHealers);
            // First assign unassigned ("Any") healers to satisfy TankHealer quota, then RaidHealer.
            for (size_t s = 0; s < kMaxHealerSlots; ++s)
            {
                if (!m_healerSlots[s] || m_healerRoles[s] != SquadHealerRole::Any)
                    continue;
                if (curTankHealers < desiredTankHealers)
                {
                    m_healerRoles[s] = SquadHealerRole::TankHealer;
                    ++curTankHealers;
                }
                else
                {
                    m_healerRoles[s] = SquadHealerRole::RaidHealer;
                }
            }
            // Promote RaidHealers if TankHealer count fell below target (e.g. a TankHealer died).
            for (size_t s = 0; s < kMaxHealerSlots && curTankHealers < desiredTankHealers; ++s)
            {
                if (m_healerSlots[s] && m_healerRoles[s] == SquadHealerRole::RaidHealer)
                {
                    m_healerRoles[s] = SquadHealerRole::TankHealer;
                    ++curTankHealers;
                }
            }
            // Demote excess TankHealers only if raid shrank so no RaidHealer remains.
            if (curTankHealers >= activeHealers && activeHealers >= 2)
            {
                for (size_t s = kMaxHealerSlots; s > 0 && curTankHealers > desiredTankHealers; --s)
                {
                    size_t const idx = s - 1;
                    if (m_healerSlots[idx] && m_healerRoles[idx] == SquadHealerRole::TankHealer)
                    {
                        m_healerRoles[idx] = SquadHealerRole::RaidHealer;
                        --curTankHealers;
                    }
                }
            }
        }

        // 3) Sticky side assignments (0 = Left/Live, 1 = Right/Dead): prune only members who left map/group;
        //    keep alive & battle-res'able same-map members sticky on their side, balancing new members per role bucket!
        uint8 bucketCounts[3][2] = {};
        for (size_t i = 0; i < kMaxSideAssigns; ++i)
        {
            if (!m_sideAssignGuids[i])
                continue;
            MemberInfo const* m = findMember(m_sideAssignGuids[i]);
            if (!m)
            {
                m_sideAssignGuids[i].Clear();
                m_sideAssignValue[i] = 0;
                continue;
            }
            uint8 const side = m_sideAssignValue[i] ? 1u : 0u;
            ++bucketCounts[static_cast<uint8>(m->bucket)][side];
        }
        for (size_t i = 0; i < liveMemberCount; ++i)
        {
            bool alreadyAssigned = false;
            size_t firstEmpty = kMaxSideAssigns;
            for (size_t s = 0; s < kMaxSideAssigns; ++s)
            {
                if (m_sideAssignGuids[s] == members[i].guid)
                {
                    alreadyAssigned = true;
                    break;
                }
                if (!m_sideAssignGuids[s] && firstEmpty == kMaxSideAssigns)
                    firstEmpty = s;
            }
            if (!alreadyAssigned && firstEmpty < kMaxSideAssigns)
            {
                uint8 const b = static_cast<uint8>(members[i].bucket);
                uint8 const chosenSide = (bucketCounts[b][0] <= bucketCounts[b][1]) ? 0u : 1u;
                m_sideAssignGuids[firstEmpty] = members[i].guid;
                m_sideAssignValue[firstEmpty] = chosenSide;
                ++bucketCounts[b][chosenSide];
            }
        }

        // 4) Prune sticky task slots whose assignee died, left map, left group, or expired.
        for (auto& task : m_stickyTasks)
        {
            if (!task.assigneeGuid)
                continue;
            if (task.expiresAtMs <= now)
            {
                task = StickyTaskSlot{};
                continue;
            }
            MemberInfo const* m = findMember(task.assigneeGuid);
            if (!m || !m->alive)
                task = StickyTaskSlot{};
        }
    }

    int8 SquadBlackboard::GetTankSlotIndex(ObjectGuid botGuid) const
    {
        if (!botGuid)
            return -1;

        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (size_t i = 0; i < kMaxTankSlots; ++i)
        {
            if (m_tankSlots[i] == botGuid)
                return static_cast<int8>(i);
        }
        return -1;
    }

    ObjectGuid SquadBlackboard::GetPrimaryTankGuid() const
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (size_t i = 0; i < kMaxTankSlots; ++i)
        {
            if (m_tankSlots[i])
                return m_tankSlots[i];
        }
        return ObjectGuid();
    }

    bool SquadBlackboard::IsPrimaryTank(ObjectGuid botGuid) const
    {
        if (!botGuid)
            return false;
        return GetPrimaryTankGuid() == botGuid;
    }

    uint8 SquadBlackboard::GetAssignedTankCount() const
    {
        uint8 count = 0;
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (size_t i = 0; i < kMaxTankSlots; ++i)
        {
            if (m_tankSlots[i])
                ++count;
        }
        return count;
    }

    int8 SquadBlackboard::GetStickySide(ObjectGuid botGuid) const
    {
        if (!botGuid)
            return -1;

        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (size_t i = 0; i < kMaxSideAssigns; ++i)
        {
            if (m_sideAssignGuids[i] == botGuid)
                return static_cast<int8>(m_sideAssignValue[i] ? 1 : 0);
        }
        return -1;
    }

    ObjectGuid SquadBlackboard::GetStickyTaskAssignee(uint32 taskTag, uint32 subKey) const
    {
        if (taskTag == 0)
            return ObjectGuid();

        uint64 const now = NowSquadMs();
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (auto const& task : m_stickyTasks)
        {
            if (task.taskTag == taskTag && task.subKey == subKey && task.assigneeGuid && task.expiresAtMs > now)
                return task.assigneeGuid;
        }
        return ObjectGuid();
    }

    ObjectGuid SquadBlackboard::GetStickyTaskTarget(uint32 taskTag, uint32 subKey) const
    {
        if (taskTag == 0)
            return ObjectGuid();

        uint64 const now = NowSquadMs();
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (auto const& task : m_stickyTasks)
        {
            if (task.taskTag == taskTag && task.subKey == subKey && task.assigneeGuid && task.expiresAtMs > now)
                return task.targetGuid;
        }
        return ObjectGuid();
    }

    ObjectGuid SquadBlackboard::GetOrClaimStickyTask(uint32 taskTag, uint32 subKey, ObjectGuid candidateGuid, ObjectGuid targetGuid, uint32 ttlMs)
    {
        if (taskTag == 0)
            return ObjectGuid();
        if (ai::IsInParallelBotSense())
            return GetStickyTaskAssignee(taskTag, subKey);

        uint64 const now = NowSquadMs();
        uint64 const clampedTtl = std::clamp<uint64>(ttlMs, 1000u, 300000u);
        uint64 const expiresAt = now + clampedTtl;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        StickyTaskSlot* freeSlot = nullptr;
        StickyTaskSlot* oldestSlot = nullptr;

        for (auto& task : m_stickyTasks)
        {
            bool const active = (task.taskTag != 0 && task.assigneeGuid && task.expiresAtMs > now);
            if (active && task.taskTag == taskTag && task.subKey == subKey)
            {
                if (task.assigneeGuid == candidateGuid)
                {
                    task.targetGuid = targetGuid;
                    task.expiresAtMs = expiresAt;
                }
                return task.assigneeGuid;
            }
            if (!freeSlot && !active)
                freeSlot = &task;
            if (!oldestSlot || task.expiresAtMs < oldestSlot->expiresAtMs)
                oldestSlot = &task;
        }

        if (!candidateGuid)
            return ObjectGuid();

        StickyTaskSlot* dst = freeSlot ? freeSlot : oldestSlot;
        if (!dst)
            return ObjectGuid();

        dst->taskTag      = taskTag;
        dst->subKey       = subKey;
        dst->assigneeGuid = candidateGuid;
        dst->targetGuid   = targetGuid;
        dst->expiresAtMs  = expiresAt;
        return candidateGuid;
    }

    void SquadBlackboard::ReleaseStickyTask(uint32 taskTag, uint32 subKey)
    {
        if (ai::IsInParallelBotSense() || taskTag == 0)
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& task : m_stickyTasks)
        {
            if (task.taskTag == taskTag && task.subKey == subKey)
                task = StickyTaskSlot{};
        }
    }

    void SquadBlackboard::ClearStickyTasksForAssignee(ObjectGuid assigneeGuid)
    {
        if (ai::IsInParallelBotSense() || !assigneeGuid)
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& task : m_stickyTasks)
        {
            if (task.assigneeGuid == assigneeGuid)
                task = StickyTaskSlot{};
        }
    }

    void SquadBlackboard::ClearStickyTasksByTag(uint32 taskTag)
    {
        if (ai::IsInParallelBotSense() || taskTag == 0)
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& task : m_stickyTasks)
        {
            if (task.taskTag == taskTag)
                task = StickyTaskSlot{};
        }
    }

    // =========================================================================
    // Pillar 4: Pull State Machine & Cleared Breadcrumb Trail
    // =========================================================================

    SquadPullState SquadBlackboard::GetPullState() const
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_pullState;
    }

    ObjectGuid SquadBlackboard::GetPullerGuid() const
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_pullerGuid;
    }

    ObjectGuid SquadBlackboard::GetPullTargetGuid() const
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_pullTargetGuid;
    }

    bool SquadBlackboard::GetPullAnchor(uint32& mapId, float& x, float& y, float& z) const
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        if (m_pullStartedAtMs == 0 || m_pullState == SquadPullState::Idle)
            return false;
        mapId = m_pullAnchorMapId;
        x = m_pullAnchorX;
        y = m_pullAnchorY;
        z = m_pullAnchorZ;
        return true;
    }

    bool SquadBlackboard::IsPullHoldActive() const
    {
        uint64 const now = NowSquadMs();
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_pullState == SquadPullState::Pulling &&
               m_pullStartedAtMs != 0 &&
               now >= m_pullStartedAtMs &&
               (now - m_pullStartedAtMs) < kPullHoldDurationMs;
    }

    void SquadBlackboard::BeginPull(ObjectGuid pullerGuid, ObjectGuid targetGuid, uint32 mapId, float anchorX, float anchorY, float anchorZ)
    {
        if (ai::IsInParallelBotSense() || !pullerGuid)
            return;

        uint64 const now = NowSquadMs();
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        m_pullState       = SquadPullState::Pulling;
        m_pullerGuid      = pullerGuid;
        m_pullTargetGuid  = targetGuid;
        m_pullAnchorMapId = mapId;
        m_pullAnchorX     = anchorX;
        m_pullAnchorY     = anchorY;
        m_pullAnchorZ     = anchorZ;
        m_pullStartedAtMs = now;
    }

    void SquadBlackboard::SetPullState(SquadPullState state)
    {
        if (ai::IsInParallelBotSense())
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        m_pullState = state;
        if (state == SquadPullState::Idle)
        {
            m_pullerGuid.Clear();
            m_pullTargetGuid.Clear();
            m_pullStartedAtMs = 0;
        }
    }

    void SquadBlackboard::RecordClearedBreadcrumb(uint32 mapId, float x, float y, float z)
    {
        if (ai::IsInParallelBotSense())
            return;

        uint64 const now = NowSquadMs();
        std::unique_lock<std::shared_mutex> lock(m_mutex);

        if (m_breadcrumbCount > 0 && m_breadcrumbMapId != mapId)
        {
            m_breadcrumbCount = 0;
            m_breadcrumbWriteIdx = 0;
        }

        if (m_breadcrumbCount > 0)
        {
            uint8 const lastIdx = (m_breadcrumbWriteIdx + kMaxBreadcrumbs - 1u) % kMaxBreadcrumbs;
            BreadcrumbPoint const& last = m_breadcrumbs[lastIdx];
            float const dx = x - last.x;
            float const dy = y - last.y;
            float const dz = z - last.z;
            if ((dx * dx + dy * dy + dz * dz) < 100.0f) // < 10y
                return;
        }

        BreadcrumbPoint& slot = m_breadcrumbs[m_breadcrumbWriteIdx];
        slot.mapId        = mapId;
        slot.x            = x;
        slot.y            = y;
        slot.z            = z;
        slot.recordedAtMs = now;

        m_breadcrumbMapId    = mapId;
        m_breadcrumbWriteIdx = static_cast<uint8>((m_breadcrumbWriteIdx + 1u) % kMaxBreadcrumbs);
        if (m_breadcrumbCount < kMaxBreadcrumbs)
            ++m_breadcrumbCount;
    }

    bool SquadBlackboard::GetNearestClearedBreadcrumb(uint32 mapId, float fromX, float fromY, float fromZ, float& outX, float& outY, float& outZ) const
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        if (m_breadcrumbCount == 0 || m_breadcrumbMapId != mapId)
            return false;

        bool found = false;
        float bestDistSq = 0.0f;
        for (uint8 i = 0; i < m_breadcrumbCount; ++i)
        {
            BreadcrumbPoint const& bp = m_breadcrumbs[i];
            if (bp.mapId != mapId || bp.recordedAtMs == 0)
                continue;
            float const dx = bp.x - fromX;
            float const dy = bp.y - fromY;
            float const dz = bp.z - fromZ;
            float const distSq = dx * dx + dy * dy + dz * dz;
            if (!found || distSq < bestDistSq)
            {
                bestDistSq = distSq;
                outX = bp.x;
                outY = bp.y;
                outZ = bp.z;
                found = true;
            }
        }
        return found;
    }

    // =========================================================================
    // Pillar 5: Shared CC & Focus-Target Registry
    // =========================================================================

    bool SquadBlackboard::IsMobCcClaimedByOther(ObjectGuid mobGuid, ObjectGuid selfGuid) const
    {
        if (!mobGuid)
            return false;

        uint64 const now = NowSquadMs();
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (auto const& claim : m_ccClaims)
        {
            if (!claim.mobGuid || claim.expiresAtMs <= now)
                continue;
            if (claim.mobGuid != mobGuid)
                continue;
            if (selfGuid && claim.casterGuid == selfGuid)
                continue;
            return true;
        }
        return false;
    }

    bool SquadBlackboard::IsMobCcClaimed(ObjectGuid mobGuid) const
    {
        return IsMobCcClaimedByOther(mobGuid, ObjectGuid());
    }

    bool SquadBlackboard::TryClaimCc(ObjectGuid mobGuid, ObjectGuid casterGuid, uint32 spellId, uint32 ttlMs)
    {
        if (ai::IsInParallelBotSense() || !mobGuid || !casterGuid)
            return false;

        uint64 const now = NowSquadMs();
        uint64 const clampedTtl = std::clamp<uint64>(ttlMs, 1000u, 60000u);
        uint64 const expiresAt = now + clampedTtl;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        CcClaim* existingMine = nullptr;
        CcClaim* freeSlot = nullptr;
        CcClaim* oldestSlot = nullptr;

        for (auto& claim : m_ccClaims)
        {
            bool const active = (claim.mobGuid && claim.expiresAtMs > now);
            if (active && claim.mobGuid == mobGuid)
            {
                if (claim.casterGuid != casterGuid)
                    return false;
                existingMine = &claim;
            }
            if (!freeSlot && !active)
                freeSlot = &claim;
            if (!oldestSlot || claim.expiresAtMs < oldestSlot->expiresAtMs)
                oldestSlot = &claim;
        }

        CcClaim* dst = existingMine ? existingMine : (freeSlot ? freeSlot : oldestSlot);
        if (!dst)
            return false;

        dst->mobGuid     = mobGuid;
        dst->casterGuid  = casterGuid;
        dst->spellId     = spellId;
        dst->expiresAtMs = expiresAt;
        return true;
    }

    void SquadBlackboard::ClearCcClaim(ObjectGuid mobGuid)
    {
        if (ai::IsInParallelBotSense() || !mobGuid)
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& claim : m_ccClaims)
        {
            if (claim.mobGuid == mobGuid)
                claim = CcClaim{};
        }
    }

    void SquadBlackboard::ClearAllCcClaims()
    {
        if (ai::IsInParallelBotSense())
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        for (auto& claim : m_ccClaims)
            claim = CcClaim{};
    }

    ObjectGuid SquadBlackboard::GetFocusTarget() const
    {
        uint64 const now = NowSquadMs();
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        if (m_focusTargetGuid && m_focusExpiresAtMs > now)
            return m_focusTargetGuid;
        return ObjectGuid();
    }

    void SquadBlackboard::SetFocusTarget(ObjectGuid targetGuid, uint32 ttlMs)
    {
        if (ai::IsInParallelBotSense())
            return;

        uint64 const now = NowSquadMs();
        uint64 const clampedTtl = std::clamp<uint64>(ttlMs, 500u, 30000u);

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        m_focusTargetGuid  = targetGuid;
        m_focusExpiresAtMs = targetGuid ? (now + clampedTtl) : 0;
    }

    void SquadBlackboard::ClearFocusTarget()
    {
        if (ai::IsInParallelBotSense())
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        m_focusTargetGuid.Clear();
        m_focusExpiresAtMs = 0;
    }

    void SquadBlackboard::OnGroupCombatEnded()
    {
        if (ai::IsInParallelBotSense())
            return;

        std::unique_lock<std::shared_mutex> lock(m_mutex);
        if (m_pullState == SquadPullState::Engaged || m_pullState == SquadPullState::Pulling)
        {
            m_pullState = SquadPullState::Idle;
            m_pullerGuid.Clear();
            m_pullTargetGuid.Clear();
            m_pullStartedAtMs = 0;
        }

        for (auto& claim : m_interruptClaims)
            claim = InterruptClaim{};
        for (auto& claim : m_ccClaims)
            claim = CcClaim{};

        m_focusTargetGuid.Clear();
        m_focusExpiresAtMs = 0;
    }

    // =========================================================================
    // SquadBlackboardMgr Singleton
    // =========================================================================

    SquadBlackboardMgr& SquadBlackboardMgr::Instance()
    {
        static SquadBlackboardMgr s_instance;
        return s_instance;
    }

    uint32 SquadBlackboardMgr::ComputeGroupKey(Group const* group, Player const* bot)
    {
        if (!group)
            return 0;

        uint32 const id = group->GetId();
        if (id != 0)
            return id;

        // Battleground raid groups have m_Id == 0; key uniquely per BG instance + faction.
        if (group->IsBattleGroup() && bot && bot->IsInWorld())
        {
            uint32 const inst = bot->GetInstanceId() & 0x3FFFFFFFu;
            uint32 const teamBit = (bot->GetTeam() == HORDE) ? 1u : 0u;
            return kBgGroupKeyBit | (inst << 1u) | teamBit;
        }

        return 0;
    }

    SquadBoardKey SquadBlackboardMgr::ComputeBoardKey(Group const* group, Player const* bot)
    {
        if (!group || !bot || !bot->IsInWorld())
            return SquadBoardKey{};

        uint32 const groupKey = ComputeGroupKey(group, bot);
        if (groupKey == 0)
            return SquadBoardKey{};

        return SquadBoardKey{ groupKey, bot->GetMapId(), bot->GetInstanceId() };
    }

    std::shared_ptr<SquadBlackboard> SquadBlackboardMgr::GetOrCreate(SquadBoardKey key)
    {
        if (!key.IsValid())
            return nullptr;

        {
            std::shared_lock<std::shared_mutex> rlock(m_mutex);
            auto it = m_boards.find(key);
            if (it != m_boards.end() && it->second)
            {
                it->second->TouchActive();
                return it->second;
            }
        }

        std::unique_lock<std::shared_mutex> wlock(m_mutex);
        auto& ptr = m_boards[key];
        if (!ptr)
            ptr = std::make_shared<SquadBlackboard>(key);
        else
            ptr->TouchActive();
        return ptr;
    }

    std::shared_ptr<SquadBlackboard> SquadBlackboardMgr::Find(SquadBoardKey key) const
    {
        if (!key.IsValid())
            return nullptr;

        std::shared_lock<std::shared_mutex> rlock(m_mutex);
        auto it = m_boards.find(key);
        return (it != m_boards.end()) ? it->second : nullptr;
    }

    void SquadBlackboardMgr::Remove(uint32 groupId)
    {
        if (groupId == 0)
            return;

        std::unique_lock<std::shared_mutex> wlock(m_mutex);
        for (auto it = m_boards.begin(); it != m_boards.end(); )
        {
            if (it->first.groupKey == groupId)
                it = m_boards.erase(it);
            else
                ++it;
        }
    }

    void SquadBlackboardMgr::PruneStaleGroups()
    {
        constexpr uint64 kOrphanBoardGraceMs = 300000u; // 5m grace so full-wipe dungeon corpse runs preserve sticky roles
        uint64 const now = NowSquadMs();

        // Step 1: Collect orphan candidates (no live bot holding a cached shared_ptr) under shared lock.
        struct PruneCandidate
        {
            SquadBoardKey key;
            uint64        lastActiveMs = 0;
        };
        std::vector<PruneCandidate> candidates;
        {
            std::shared_lock<std::shared_mutex> rlock(m_mutex);
            if (m_boards.empty())
                return;
            candidates.reserve(m_boards.size());
            for (auto const& [boardKey, board] : m_boards)
            {
                if (!board || board.use_count() <= 1)
                    candidates.push_back(PruneCandidate{ boardKey, board ? board->GetLastActiveMs() : 0u });
            }
        }

        if (candidates.empty())
            return;

        // Step 2: Outside m_mutex (zero lock nesting with ObjectMgr::m_groupMapMutex!), filter truly stale/dissolved boards.
        std::vector<SquadBoardKey> toErase;
        toErase.reserve(candidates.size());
        for (auto const& cand : candidates)
        {
            bool const isBg = (cand.key.groupKey & kBgGroupKeyBit) != 0;
            bool const idleExpired = (now >= cand.lastActiveMs && (now - cand.lastActiveMs) > kOrphanBoardGraceMs);
            if (isBg || idleExpired || sObjectMgr.GetGroupById(cand.key.groupKey) == nullptr)
                toErase.push_back(cand.key);
        }

        if (toErase.empty())
            return;

        // Step 3: Re-verify use_count <= 1 under unique lock before erasing.
        std::unique_lock<std::shared_mutex> wlock(m_mutex);
        for (auto const& key : toErase)
        {
            auto it = m_boards.find(key);
            if (it != m_boards.end() && (!it->second || it->second.use_count() <= 1))
                m_boards.erase(it);
        }
    }
}
