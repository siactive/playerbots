
#include "playerbot/playerbot.h"
#include "DungeonStrategy.h"
#include "playerbot/CapitalDungeonLfmMgr.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/TravelMgr.h"
#include "Entities/GossipDef.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Server/DBCStores.h"
#include "Spells/SpellMgr.h"
#include "playerbot/ServerFacade.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <vector>

using namespace ai;

namespace
{
    constexpr float CLASSIC_PROGRESS_SCAN_RANGE = 45.0f;
    constexpr uint32 CLASSIC_VAEL_GOSSIP_COOLDOWN_SEC = 60;

    std::mutex& GetVaelGossipCooldownMutex()
    {
        static std::mutex mutex;
        return mutex;
    }

    std::unordered_map<uint32, time_t>& GetVaelGossipCooldownMap()
    {
        static std::unordered_map<uint32, time_t> cooldowns;
        return cooldowns;
    }

    bool IsVaelGossipOnCooldown(uint32 instanceId, time_t now)
    {
        std::lock_guard<std::mutex> lock(GetVaelGossipCooldownMutex());
        auto const& cooldowns = GetVaelGossipCooldownMap();
        auto const it = cooldowns.find(instanceId);
        return it != cooldowns.end() && it->second > now;
    }

    void RecordVaelGossipCooldown(uint32 instanceId, time_t cooldownUntil)
    {
        time_t const now = time(nullptr);
        std::lock_guard<std::mutex> lock(GetVaelGossipCooldownMutex());
        auto& cooldowns = GetVaelGossipCooldownMap();
        for (auto it = cooldowns.begin(); it != cooldowns.end(); )
        {
            if (it->second <= now)
                it = cooldowns.erase(it);
            else
                ++it;
        }
        cooldowns[instanceId] = cooldownUntil;
    }

    enum ClassicDungeonMapId : uint32
    {
        MAP_SHADOWFANG_KEEP   = 33,
        MAP_DEADMINES         = 36,
        MAP_WAILING_CAVERNS   = 43,
        MAP_RAZORFEN_KRAUL    = 47,
        MAP_BLACKFATHOM_DEEPS = 48,
        MAP_ULDAMAN           = 70,
        MAP_GNOMEREGAN        = 90,
        MAP_SUNKEN_TEMPLE     = 109,
        MAP_RAZORFEN_DOWNS    = 129,
        MAP_SCARLET_MONASTERY = 189,
        MAP_ZULFARRAK         = 209,
        MAP_BLACKROCK_SPIRE   = 229,
        MAP_BLACKROCK_DEPTHS  = 230,
        MAP_SCHOLOMANCE       = 289,
        MAP_ZUL_GURUB         = 309,
        MAP_STRATHOLME        = 329,
        MAP_DIRE_MAUL         = 429,
        MAP_BLACKWING_LAIR    = 469,
        MAP_NAXXRAMAS         = 533,
    };

    enum ClassicProgressEncounterState : uint32
    {
        ENC_NOT_STARTED = 0,
        ENC_IN_PROGRESS = 1,
        ENC_FAIL        = 2,
        ENC_DONE        = 3,
        ENC_SPECIAL     = 4,
    };

    ClassicDungeonProgressTarget MakeGoTarget(GameObject* go, uint32 cooldownSeconds = 10)
    {
        ClassicDungeonProgressTarget target;
        target.go = go;
        target.cooldownSeconds = cooldownSeconds;
        return target;
    }

    ClassicDungeonProgressTarget MakeCreatureTarget(Creature* creature, uint32 cooldownSeconds = 10)
    {
        ClassicDungeonProgressTarget target;
        target.creature = creature;
        target.cooldownSeconds = cooldownSeconds;
        return target;
    }

    ClassicDungeonProgressTarget MakeAreaTriggerTarget(uint32 areaTriggerId, float x, float y, float z, uint32 cooldownSeconds = 10)
    {
        ClassicDungeonProgressTarget target;
        target.areaTriggerId = areaTriggerId;
        target.x = x;
        target.y = y;
        target.z = z;
        target.cooldownSeconds = cooldownSeconds;
        return target;
    }

    ClassicDungeonProgressTarget MakeMoveTarget(float x, float y, float z, uint32 cooldownSeconds = 2)
    {
        ClassicDungeonProgressTarget target;
        target.moveOnly = true;
        target.x = x;
        target.y = y;
        target.z = z;
        target.cooldownSeconds = cooldownSeconds;
        return target;
    }

    ClassicDungeonProgressTarget MakeHoldTarget()
    {
        ClassicDungeonProgressTarget target;
        target.holdInPlace = true;
        target.cooldownSeconds = 0;
        return target;
    }

    bool IsSupportedClassicDungeonMap(uint32 mapId)
    {
        switch (mapId)
        {
            case MAP_SHADOWFANG_KEEP:
            case MAP_DEADMINES:
            case MAP_WAILING_CAVERNS:
            case MAP_RAZORFEN_KRAUL:
            case MAP_BLACKFATHOM_DEEPS:
            case MAP_ULDAMAN:
            case MAP_GNOMEREGAN:
            case MAP_SUNKEN_TEMPLE:
            case MAP_RAZORFEN_DOWNS:
            case MAP_SCARLET_MONASTERY:
            case MAP_ZULFARRAK:
            case MAP_BLACKROCK_SPIRE:
            case MAP_BLACKROCK_DEPTHS:
            case MAP_SCHOLOMANCE:
            case MAP_STRATHOLME:
            case MAP_DIRE_MAUL:
                return true;
            case MAP_ZUL_GURUB:
            case MAP_BLACKWING_LAIR:
            case MAP_NAXXRAMAS:
                return sPlayerbotAIConfig.classicRaidMechanics;
            default:
                return false;
        }
    }

    bool IsSupportedClassicCombatDungeonMap(uint32 mapId)
    {
        switch (mapId)
        {
            case MAP_GNOMEREGAN:
            case MAP_SUNKEN_TEMPLE:
            case MAP_BLACKROCK_DEPTHS:
            case MAP_SCHOLOMANCE:
                return true;
            default:
                return false;
        }
    }

    struct OverworldDungeonDoorSpot
    {
        uint32 mapId;
        float x;
        float y;
        float z;
        uint8 count;
        uint32 entries[2];
    };

    // O(1) coordinate check for the 9 Classic overworld locked dungeon entrance doors (Maps 0 & 1).
    OverworldDungeonDoorSpot const* FindOverworldLockedDoorSpot(Player const* bot)
    {
        if (!bot)
            return nullptr;

        uint32 const mapId = bot->GetMapId();
        if (mapId != 0 && mapId != 1)
            return nullptr;

        static constexpr OverworldDungeonDoorSpot kSpots[] = {
            { 0, -4861.0f,   740.5f, 249.4f, 1, {  90566,      0 } }, // Gnomeregan Workshop Door
            { 0,  2897.2f,  -822.7f, 160.3f, 2, { 101850, 101851 } }, // Scarlet Monastery Cathedral & Armory Doors
            { 0,  1267.6f, -2567.4f,  94.1f, 1, { 174626,      0 } }, // Scholomance Entrance Door
            { 0,  3185.5f, -4039.1f, 107.8f, 1, { 175369,      0 } }, // Stratholme Service Entrance Door
            { 1, -3789.8f,  1249.8f, 160.3f, 2, { 177188, 177189 } }, // Dire Maul Arena Locked Doors
            { 1, -3520.1f,  1098.1f, 161.0f, 1, { 177192,      0 } }, // Dire Maul East/North Locked Door
            { 1, -4076.4f,    85.4f,  59.8f, 1, { 177198,      0 } }, // Dire Maul South Locked Door
        };

        for (OverworldDungeonDoorSpot const& spot : kSpots)
        {
            if (spot.mapId == mapId && bot->IsWithinDist3d(spot.x, spot.y, spot.z, 65.0f))
                return &spot;
        }
        return nullptr;
    }

    bool IsBearForm(Player const* player)
    {
        if (!player)
            return false;

        ShapeshiftForm const form = player->GetShapeshiftForm();
        return form == FORM_BEAR || form == FORM_DIREBEAR;
    }

    bool IsLeaderOrSolo(PlayerbotAI* ai, Player const* bot)
    {
        if (!ai || !bot)
            return false;

        return !bot->GetGroup() || ai->IsGroupLeader();
    }

    struct RealPlayerRangeCheck
    {
        WorldObject const* center;
        float range;

        bool operator()(Player* p) const
        {
            if (!p || !p->IsInWorld() || !p->IsAlive())
                return false;

            PlayerbotAI* pAi = p->GetPlayerbotAI();
            if (pAi && !pAi->IsRealPlayer())
                return false;

            return center->IsWithinDistInMap(p, range);
        }
    };

    bool HasRealPlayerNearPoint(Player const* bot, float x, float y, float z, float pointRange, float searchRange = 65.0f)
    {
        if (!bot || !bot->IsInWorld())
            return false;

        std::list<Player*> players;
        RealPlayerRangeCheck check{ bot, searchRange };
        MaNGOS::PlayerListSearcher<RealPlayerRangeCheck> searcher(players, check);
        Cell::VisitAllObjects(bot, searcher, searchRange, ai::IsInParallelBotSense());
        for (Player* p : players)
        {
            if (p && p->IsWithinDist3d(x, y, z, pointRange))
                return true;
        }
        return false;
    }

    bool IsLowestGuidGroupBotNearObject(PlayerbotAI* ai, Player* bot, WorldObject const* target, float maxRange)
    {
        if (!ai || !bot || !target)
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        Player* best = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsAlive() || member->IsInCombat())
                continue;

            if (member->GetMapId() != bot->GetMapId() || !member->IsWithinDistInMap(target, maxRange))
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi || memberAi->IsRealPlayer())
                continue;

            if (!best || member->GetObjectGuid() < best->GetObjectGuid())
                best = member;
        }
        return best == bot;
    }

    bool IsScarletChapelTrashEntry(uint32 entry)
    {
        switch (entry)
        {
            case 4299: // Scarlet Chaplain
            case 4300: // Scarlet Wizard
            case 4301: // Scarlet Centurion
            case 4302: // Scarlet Champion
            case 4303: // Scarlet Abbot
            case 4540: // Scarlet Monk
                return true;
            default:
                return false;
        }
    }

    struct ScarletChapelTrashRangeCheck
    {
        Player const* bot;

        bool operator()(Creature* c) const
        {
            if (!c || !c->IsInWorld() || !c->IsAlive() || !IsScarletChapelTrashEntry(c->GetEntry()))
                return false;
            if (c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING))
                return false;
            if (!bot->CanAttack(c))
                return false;
            float const x = c->GetPositionX();
            float const y = c->GetPositionY();
            float const z = c->GetPositionZ();
            if (x <= 1070.5f || std::fabs(z - 32.6f) >= 15.0f)
                return false;
            if (x > 1154.0f && y < 1356.0f)
                return false;
            float const dx = x - 1153.9f;
            float const dy = y - 1398.4f;
            float const dz = z - 32.6f;
            return (dx * dx + dy * dy + dz * dz) <= 80.0f * 80.0f;
        }
    };

    Creature* FindNearestScarletChapelTrash(Player const* bot)
    {
        if (!bot || bot->GetMapId() != MAP_SCARLET_MONASTERY)
            return nullptr;
        CreatureList list;
        ScarletChapelTrashRangeCheck check{ bot };
        MaNGOS::CreatureListSearcher<ScarletChapelTrashRangeCheck> searcher(list, check);
        Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
        Creature* best = nullptr;
        float bestDist = FLT_MAX;
        for (Creature* c : list)
        {
            float const d = bot->GetDistance(c, true, DIST_CALC_NONE);
            if (!best || d < bestDist)
            {
                best = c;
                bestDist = d;
            }
        }
        return best;
    }

    struct GameObjectEntryRangeCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;
        bool spawnedOnly;

        bool operator()(GameObject* go) const
        {
            if (!go || !go->GetGOInfo() || go->GetEntry() != entry)
                return false;

            if (spawnedOnly && !sServerFacade.isSpawned(go))
                return false;

            return center->IsWithinDistInMap(go, range);
        }
    };

    GameObjectList FindGameObjectsByEntry(WorldObject const* center, uint32 entry, float maxRange, bool spawnedOnly = true)
    {
        GameObjectList result;
        if (!center || !entry)
            return result;

        GameObjectEntryRangeCheck check{ center, entry, maxRange, spawnedOnly };
        MaNGOS::GameObjectListSearcher<GameObjectEntryRangeCheck> searcher(result, check);
        Cell::VisitAllObjects(center, searcher, maxRange, ai::IsInParallelBotSense());
        return result;
    }

    struct CreatureEntryRangeCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;
        bool aliveOnly;

        bool operator()(Creature* creature) const
        {
            if (!creature || creature->GetEntry() != entry)
                return false;

            if (aliveOnly && !creature->IsAlive())
                return false;

            return center->IsWithinDistInMap(creature, range);
        }
    };

    CreatureList FindCreaturesByEntry(WorldObject const* center, uint32 entry, float maxRange, bool aliveOnly = true)
    {
        CreatureList result;
        if (!center || !entry)
            return result;

        CreatureEntryRangeCheck check{ center, entry, maxRange, aliveOnly };
        MaNGOS::CreatureListSearcher<CreatureEntryRangeCheck> searcher(result, check);
        Cell::VisitAllObjects(center, searcher, maxRange, ai::IsInParallelBotSense());
        return result;
    }

    bool HasSpawnedGameObjectNear(WorldObject const* center, uint32 entry, float maxRange)
    {
        return !FindGameObjectsByEntry(center, entry, maxRange, true).empty();
    }

    Item* FindInventoryItemByEntry(Player* bot, uint32 entry)
    {
        if (!bot || !entry)
            return nullptr;

        if (Item* item = bot->GetItemByEntry(entry))
            return item;

        for (int slot = KEYRING_SLOT_START; slot < KEYRING_SLOT_END; ++slot)
        {
            if (Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            {
                if (item->GetEntry() == entry)
                    return item;
            }
        }

        return nullptr;
    }

    SpellEntry const* FindOpenLockItemSpell(Player const* bot, Item const* item)
    {
        if (!bot || !item)
            return nullptr;

        ItemPrototype const* proto = item->GetProto();
        if (!proto)
            return nullptr;

        for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            _Spell const& spellData = proto->Spells[i];
            if (!spellData.SpellId)
                continue;

            if (spellData.SpellTrigger != ITEM_SPELLTRIGGER_ON_USE &&
                spellData.SpellTrigger != ITEM_SPELLTRIGGER_ON_NO_DELAY_USE)
                continue;

            SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellData.SpellId);
            if (!spellInfo || !bot->IsSpellReady(spellInfo->Id))
                continue;

            for (uint8 effIdx = 0; effIdx < MAX_EFFECT_INDEX; ++effIdx)
            {
                if (spellInfo->Effect[effIdx] == SPELL_EFFECT_OPEN_LOCK
#ifndef MANGOSBOT_TWO
                    || spellInfo->Effect[effIdx] == SPELL_EFFECT_OPEN_LOCK_ITEM
#endif
                    )
                    return spellInfo;
            }
        }

        return nullptr;
    }

    bool HasOpenLockItemSpell(Player const* bot, Item const* item)
    {
        return FindOpenLockItemSpell(bot, item) != nullptr;
    }

    bool HasRequiredSpellTotems(Player const* bot, SpellEntry const* spellInfo)
    {
        if (!bot || !spellInfo)
            return false;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (ai && ai->HasCheat(BotCheatMask::item) &&
            (sPlayerbotAIConfig.cheatFreeCrafting || !PlayerbotAI::IsTradeCraftSpell(spellInfo->Id)))
            return true;

        for (uint32 totem : spellInfo->Totem)
        {
            if (totem && !bot->HasItemCount(totem, 1))
                return false;
        }

        return true;
    }

    bool LockRequiresKeyOrSkill(GameObject const* go)
    {
        if (!go || !go->GetGOInfo())
            return false;

        if (go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_LOCKED))
            return true;

        uint32 const lockId = go->GetGOInfo()->GetLockId();
        if (!lockId)
            return false;

        LockEntry const* lock = sLockStore.LookupEntry(lockId);
        if (!lock)
            return false;

        for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if ((lock->Type[i] == LOCK_KEY_ITEM || lock->Type[i] == LOCK_KEY_SKILL) && lock->Index[i])
                return true;
        }

        return false;
    }

    Item* FindKeyItemForLock(Player* bot, GameObject* go)
    {
        if (!bot || !go)
            return nullptr;

        uint32 const lockId = go->GetGOInfo()->GetLockId();
        if (!lockId)
            return nullptr;

        LockEntry const* lock = sLockStore.LookupEntry(lockId);
        if (!lock)
            return nullptr;

        for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if (lock->Type[i] != LOCK_KEY_ITEM || !lock->Index[i])
                continue;

            if (Item* keyItem = FindInventoryItemByEntry(bot, lock->Index[i]))
            {
                if (HasOpenLockItemSpell(bot, keyItem))
                    return keyItem;
            }
        }

        return nullptr;
    }

    SpellEntry const* FindSkillSpellForLock(Player const* bot, GameObject* go)
    {
        if (!bot || !go)
            return nullptr;

        if (SpellEntry const* lockSpell = go->GetSpellForLock(bot))
        {
            if (bot->IsSpellReady(lockSpell->Id) && HasRequiredSpellTotems(bot, lockSpell))
                return lockSpell;
        }

        uint32 const lockId = go->GetGOInfo()->GetLockId();
        if (!lockId)
            return nullptr;

        LockEntry const* lock = sLockStore.LookupEntry(lockId);
        if (!lock)
            return nullptr;

        // GameObject::GetSpellForLock stops at the first non-LOCK_KEY_SKILL entry (such as LOCK_KEY_ITEM),
        // so scan all lock cases here for Rogue Pick Lock on key-or-pick doors without matching generic
        // LOCKTYPE_QUICK_OPEN/QUICK_CLOSE/NONE entries (e.g. Locks 680, 879, 1081, 1562).
        for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if (lock->Type[i] != LOCK_KEY_SKILL || lock->Index[i] != LOCKTYPE_PICKLOCK)
                continue;

            uint32 const minRequiredSkill = lock->Skill[i] ? lock->Skill[i] : go->GetLevel() * 5;
            for (auto const& playerSpell : bot->GetSpellMap())
            {
                if (playerSpell.second.state == PLAYERSPELL_REMOVED || playerSpell.second.disabled)
                    continue;

                SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(playerSpell.first);
                if (!spellInfo || !bot->IsSpellReady(spellInfo->Id) || !HasRequiredSpellTotems(bot, spellInfo))
                    continue;

                for (uint32 effIdx = 0; effIdx < MAX_EFFECT_INDEX; ++effIdx)
                {
                    if (spellInfo->Effect[effIdx] == SPELL_EFFECT_OPEN_LOCK &&
                        static_cast<uint32>(spellInfo->EffectMiscValue[effIdx]) == lock->Index[i] &&
                        bot->CalculateSpellEffectValue(nullptr, spellInfo, SpellEffectIndex(effIdx), nullptr) >= static_cast<int32>(minRequiredSkill))
                    {
                        return spellInfo;
                    }
                }
            }
        }

        return nullptr;
    }

    SpellEntry const* FindFreeOpenObjectSpell(GameObject const* go)
    {
        if (!go || !go->GetGOInfo())
            return nullptr;

        GameobjectTypes const goType = go->GetGoType();
        if (goType != GAMEOBJECT_TYPE_CHEST && goType != GAMEOBJECT_TYPE_DOOR)
            return nullptr;

        if (go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_LOCKED))
            return nullptr;

        uint32 const lockId = go->GetGOInfo()->GetLockId();
        LockEntry const* lock = lockId ? sLockStore.LookupEntry(lockId) : nullptr;
        if (!lock)
            return nullptr;

        for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if (lock->Type[i] == LOCK_KEY_ITEM && lock->Index[i])
                return nullptr;

            if (lock->Type[i] == LOCK_KEY_SKILL &&
                (SkillByLockType(LockType(lock->Index[i])) != SKILL_NONE || lock->Skill[i] > 0))
                return nullptr;
        }

        for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if (lock->Type[i] != LOCK_KEY_SKILL)
                continue;

            uint32 spellId = 0;
            switch (lock->Index[i])
            {
                case LOCKTYPE_OPEN:           spellId = 3365; break;
                case LOCKTYPE_QUICK_OPEN:     spellId = 6247; break;
                case LOCKTYPE_OPEN_TINKERING: spellId = 6477; break;
                case LOCKTYPE_OPEN_KNEELING:  spellId = 6478; break;
                default: break;
            }

            if (spellId)
            {
                if (SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId))
                    return spellInfo;
            }
        }

        return nullptr;
    }

    SpellEntry const* FindOpenSpellForProgressObject(Player const* bot, GameObject* go)
    {
        if (SpellEntry const* skillSpell = FindSkillSpellForLock(bot, go))
            return skillSpell;

        return FindFreeOpenObjectSpell(go);
    }

    bool CanUseProgressGameObjectAfterUnshift(Player const* bot, GameObject const* go)
    {
        if (!bot || !go || bot->IsInCombat() || !bot->IsShapeShifted())
            return false;

        GameobjectTypes const goType = go->GetGoType();
        if (goType == GAMEOBJECT_TYPE_CHAIR || goType == GAMEOBJECT_TYPE_SUMMONING_RITUAL)
            return false;

        if (bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_TAXI_FLIGHT) || bot->HasCharmer())
            return false;

        if (go->GetGOInfo()->CannotBeUsedUnderImmunity() && bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE))
            return false;

        if (go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_LOCKED) && !go->GetSpellForLock(bot))
            return false;

        return true;
    }

    bool IsUsableProgressGameObject(Player* bot, GameObject* go)
    {
        if (!bot || !go || !sServerFacade.isSpawned(go))
            return false;

        if (go->GetGoState() != GO_STATE_READY)
            return false;

        if (go->IsInUse() || go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_IN_USE | GO_FLAG_NO_INTERACT))
            return false;

        if (go->GetGoType() == GAMEOBJECT_TYPE_CHEST && go->GetLootState() != GO_READY)
            return false;

        if (LockRequiresKeyOrSkill(go))
        {
            if (!go->GetGOInfo()->IsUsableInCombat() && bot->IsInCombat())
                return false;

            if (go->GetGOInfo()->CannotBeUsedUnderImmunity() && bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE))
                return false;

            return FindKeyItemForLock(bot, go) != nullptr || FindOpenSpellForProgressObject(bot, go) != nullptr;
        }

        return go->CanUseNow(bot) || CanUseProgressGameObjectAfterUnshift(bot, go);
    }

    bool HasClosedGameObjectNearby(Player const* bot, uint32 entry, float maxRange = CLASSIC_PROGRESS_SCAN_RANGE)
    {
        for (GameObject* go : FindGameObjectsByEntry(bot, entry, maxRange))
        {
            if (go->GetGoState() == GO_STATE_READY)
                return true;
        }
        return false;
    }

    bool HasClosedAnyGameObjectNearby(Player const* bot, std::initializer_list<uint32> entries, float maxRange)
    {
        for (uint32 entry : entries)
        {
            if (HasClosedGameObjectNearby(bot, entry, maxRange))
                return true;
        }
        return false;
    }

    bool IsDesignatedLockOpener(PlayerbotAI* ai, Player* bot, GameObject* go, float maxRange)
    {
        if (!ai || !bot || !go)
            return false;

        if (!IsUsableProgressGameObject(bot, go))
            return false;

        if (!FindKeyItemForLock(bot, go) && !FindSkillSpellForLock(bot, go))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        if (ai->IsGroupLeader())
            return true;

        Player* bestOpener = nullptr;
        bool bestHasKey = false;
        bool bestUnshifted = false;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsAlive() || member->IsInCombat())
                continue;

            if (member->GetMapId() != bot->GetMapId() || !member->IsWithinDistInMap(go, maxRange))
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi || memberAi->IsRealPlayer())
                continue;

            if (!IsUsableProgressGameObject(member, go))
                continue;

            bool const hasKey = FindKeyItemForLock(member, go) != nullptr;
            bool const hasSkill = !hasKey && FindSkillSpellForLock(member, go) != nullptr;
            if (!hasKey && !hasSkill)
                continue;

            if (memberAi->IsGroupLeader())
                return member == bot;

            bool const unshifted = !member->IsShapeShifted();
            if (!bestOpener ||
                (hasKey && !bestHasKey) ||
                (hasKey == bestHasKey && unshifted && !bestUnshifted) ||
                (hasKey == bestHasKey && unshifted == bestUnshifted && member->GetObjectGuid() < bestOpener->GetObjectGuid()))
            {
                bestOpener = member;
                bestHasKey = hasKey;
                bestUnshifted = unshifted;
            }
        }

        return bestOpener == bot;
    }

    bool IsDesignatedItemCarrier(PlayerbotAI* ai, Player* bot, uint32 itemEntry, float x, float y, float z, float maxRange)
    {
        if (!ai || !bot || !itemEntry || !bot->HasItemCount(itemEntry, 1))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        if (ai->IsGroupLeader())
            return true;

        Player* bestCarrier = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsAlive() || member->IsInCombat())
                continue;

            if (member->GetMapId() != bot->GetMapId() || !member->IsWithinDist3d(x, y, z, maxRange))
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi || memberAi->IsRealPlayer())
                continue;

            if (!member->HasItemCount(itemEntry, 1))
                continue;

            if (memberAi->IsGroupLeader())
                return member == bot;

            if (!bestCarrier || member->GetObjectGuid() < bestCarrier->GetObjectGuid())
                bestCarrier = member;
        }

        return bestCarrier == bot;
    }

    bool CanStoreInventoryItem(Player const* bot, uint32 itemEntry)
    {
        if (!bot || !itemEntry)
            return false;

        ItemPosCountVec dest;
        return bot->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, itemEntry, 1) == EQUIP_ERR_OK;
    }

    bool HasSquadItemNearby(Player* bot, uint32 itemEntry, float maxRange)
    {
        if (!bot || !itemEntry)
            return false;

        if (FindInventoryItemByEntry(bot, itemEntry))
            return true;

        Group* group = bot->GetGroup();
        if (!group)
            return false;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsAlive() || member->GetMapId() != bot->GetMapId())
                continue;

            if (!member->IsWithinDistInMap(bot, maxRange))
                continue;

            if (FindInventoryItemByEntry(member, itemEntry))
                return true;
        }

        return false;
    }

    bool IsDesignatedChestItemLooter(PlayerbotAI* ai, Player* bot, GameObject* go, uint32 itemEntry, float maxRange)
    {
        if (!ai || !bot || !go || !IsUsableProgressGameObject(bot, go) || !CanStoreInventoryItem(bot, itemEntry))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        if (ai->IsGroupLeader())
            return true;

        Player* bestLooter = nullptr;
        bool bestUnshifted = false;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsAlive() || member->IsInCombat())
                continue;

            if (member->GetMapId() != bot->GetMapId() || !member->IsWithinDistInMap(go, maxRange))
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi || memberAi->IsRealPlayer())
                continue;

            if (!IsUsableProgressGameObject(member, go) || !CanStoreInventoryItem(member, itemEntry))
                continue;

            if (memberAi->IsGroupLeader())
                return member == bot;

            bool const unshifted = !member->IsShapeShifted();
            if (!bestLooter ||
                (unshifted && !bestUnshifted) ||
                (unshifted == bestUnshifted && member->GetObjectGuid() < bestLooter->GetObjectGuid()))
            {
                bestLooter = member;
                bestUnshifted = unshifted;
            }
        }

        return bestLooter == bot;
    }

    bool IsAssignedToSummoningRitual(PlayerbotAI* ai, Player* bot, GameObject* go, float maxRange)
    {
        if (!ai || !bot || !go || go->GetGoType() != GAMEOBJECT_TYPE_SUMMONING_RITUAL)
            return false;

        if (!IsUsableProgressGameObject(bot, go))
            return false;

        uint32 const required = std::max<uint32>(1, go->GetGOInfo()->summoningRitual.reqParticipants);

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        uint32 alreadyChanneling = 0;
        std::vector<Player*> candidates;
        float const channelRange = go->GetInteractionDistance() + 5.0f;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsAlive() || member->IsInCombat())
                continue;

            if (member->GetMapId() != bot->GetMapId())
                continue;

            if (member->GetCurrentSpell(CURRENT_CHANNELED_SPELL) && member->IsWithinDistInMap(go, channelRange))
            {
                ++alreadyChanneling;
                continue;
            }

            if (!member->IsWithinDistInMap(go, maxRange))
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi || memberAi->IsRealPlayer())
                continue;

            if (!IsUsableProgressGameObject(member, go))
                continue;

            candidates.push_back(member);
        }

        if (alreadyChanneling >= required)
            return false;

        ObjectGuid const leaderGuid = group->GetLeaderGuid();
        std::sort(candidates.begin(), candidates.end(), [leaderGuid](Player const* a, Player const* b)
        {
            bool const aLeader = a->GetObjectGuid() == leaderGuid;
            bool const bLeader = b->GetObjectGuid() == leaderGuid;
            if (aLeader != bLeader)
                return aLeader;
            return a->GetObjectGuid() < b->GetObjectGuid();
        });

        uint32 const slotsNeeded = required - alreadyChanneling;
        for (uint32 i = 0; i < slotsNeeded && i < candidates.size(); ++i)
        {
            if (candidates[i] == bot)
                return true;
        }

        return false;
    }

    GameObject* FindNearestProgressGameObject(Player* bot, std::initializer_list<uint32> entries, float maxRange)
    {
        GameObject* bestGo = nullptr;
        float bestDist = maxRange;

        for (uint32 entry : entries)
        {
            for (GameObject* go : FindGameObjectsByEntry(bot, entry, maxRange))
            {
                if (!IsUsableProgressGameObject(bot, go))
                    continue;

                float const dist = bot->GetDistance(go, true, DIST_CALC_NONE);
                if (!bestGo || dist < bestDist)
                {
                    bestGo = go;
                    bestDist = dist;
                }
            }
        }

        return bestGo;
    }

    GameObject* FindNearestLockOpenableGameObject(PlayerbotAI* ai, Player* bot, uint32 const* entries, size_t count, float maxRange)
    {
        GameObject* bestGo = nullptr;
        float bestDist = maxRange;

        for (size_t i = 0; i < count; ++i)
        {
            uint32 const entry = entries[i];
            if (!entry)
                continue;

            for (GameObject* go : FindGameObjectsByEntry(bot, entry, maxRange))
            {
                if (!IsDesignatedLockOpener(ai, bot, go, maxRange))
                    continue;

                float const dist = bot->GetDistance(go, true, DIST_CALC_NONE);
                if (!bestGo || dist < bestDist)
                {
                    bestGo = go;
                    bestDist = dist;
                }
            }
        }

        return bestGo;
    }

    GameObject* FindNearestLockOpenableGameObject(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> entries, float maxRange)
    {
        return FindNearestLockOpenableGameObject(ai, bot, entries.begin(), entries.size(), maxRange);
    }

    GameObject* FindNearestRitualGameObject(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> entries, float maxRange)
    {
        GameObject* bestGo = nullptr;
        float bestDist = maxRange;

        for (uint32 entry : entries)
        {
            for (GameObject* go : FindGameObjectsByEntry(bot, entry, maxRange))
            {
                if (!IsAssignedToSummoningRitual(ai, bot, go, maxRange))
                    continue;

                float const dist = bot->GetDistance(go, true, DIST_CALC_NONE);
                if (!bestGo || dist < bestDist)
                {
                    bestGo = go;
                    bestDist = dist;
                }
            }
        }

        return bestGo;
    }

    bool CanInteractProgressNpcAfterUnshift(Player const* bot, Creature const* creature)
    {
        if (!bot || !creature || bot->IsInCombat() || !bot->IsShapeShifted())
            return false;

        if (!bot->IsAlive() || bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_TAXI_FLIGHT) || bot->HasCharmer())
            return false;

        if (!creature->IsAlive() || creature->HasCharmer() ||
            creature->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PET_IN_COMBAT) || creature->GetVictim())
            return false;

        return bot->CanInteract(creature);
    }

    Creature* FindNearestProgressNpc(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> entries, float maxRange, bool ignoreLos = false)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Creature* bestNpc = nullptr;
        float bestDist = maxRange;

        std::list<ObjectGuid> const npcs = ignoreLos
            ? AI_VALUE(std::list<ObjectGuid>, "nearest npcs no los")
            : AI_VALUE(std::list<ObjectGuid>, "nearest npcs");

        for (ObjectGuid const& guid : npcs)
        {
            if (!guid.IsCreature())
                continue;

            uint32 const entry = guid.GetEntry();
            bool entryMatched = false;
            for (uint32 candidate : entries)
            {
                if (entry == candidate)
                {
                    entryMatched = true;
                    break;
                }
            }
            if (!entryMatched)
                continue;

            Creature* creature = ai->GetCreature(guid);
            if (!creature || !creature->IsAlive())
                continue;

            if (!creature->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
                continue;

            if (!creature->IsWithinDistInMap(bot, maxRange) ||
                (!bot->CanInteractNow(creature) && !CanInteractProgressNpcAfterUnshift(bot, creature)))
                continue;

            float const dist = bot->GetDistance(creature, true, DIST_CALC_NONE);
            if (!bestNpc || dist < bestDist)
            {
                bestNpc = creature;
                bestDist = dist;
            }
        }

        return bestNpc;
    }

    bool HasAliveHostileWithinRange(PlayerbotAI* ai, Player* bot, float maxRange, float maxDeltaZ = 8.0f)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        uint32 const mapId = bot->GetMapId();
        for (ObjectGuid const& targetGuid : AI_VALUE(std::list<ObjectGuid>, "possible targets no los"))
        {
            if (!targetGuid.IsCreature())
                continue;

            if (Creature* target = ai->GetCreature(targetGuid))
            {
                if (!target->IsAlive() || !target->IsWithinDistInMap(bot, maxRange) || !bot->CanAttack(target))
                    continue;

                if (target->GetCreatureType() == CREATURE_TYPE_CRITTER)
                    continue;

                // Ignore creatures on other dungeon floors (e.g. SFK upstairs landing/bats above the prison cells).
                if (std::fabs(target->GetPositionZ() - bot->GetPositionZ()) > maxDeltaZ)
                    continue;

                // Ignore opposite-faction SFK prisoners (3849 Adamant / 3850 Ashcrombe) locked inside adjacent cells.
                if (mapId == 33 && (target->GetEntry() == 3849 || target->GetEntry() == 3850))
                    continue;

                // Ignore petrified statues (e.g. Uldaman Stone Keepers / Archaedas vault guardians) that cannot aggro yet.
                if (target->HasAura(10255 /*SPELL_STONED*/))
                    continue;

                return true;
            }
        }
        return false;
    }

    bool HasAliveHostileThreateningNpc(PlayerbotAI* ai, Player* bot, Creature* npc, float npcRange)
    {
        if (!ai || !bot || !npc)
            return false;

        AiObjectContext* context = ai->GetAiObjectContext();
        for (ObjectGuid const& targetGuid : AI_VALUE(std::list<ObjectGuid>, "possible targets no los"))
        {
            if (!targetGuid.IsCreature())
                continue;

            if (Creature* target = ai->GetCreature(targetGuid))
            {
                if (!target->IsAlive() || !bot->CanAttack(target))
                    continue;

                if (target->IsWithinDistInMap(npc, npcRange) ||
                    (target->GetVictim() == npc && target->IsWithinDistInMap(bot, 35.0f)))
                {
                    return true;
                }
            }
        }
        return false;
    }
}

ClassicDungeonProgressTarget ClassicDungeonProgressAction::FindProgressTarget(PlayerbotAI* ai)
{
    if (!ai)
        return {};

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->InBattleGround() || !bot->IsAlive() || bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return {};

    Map* map = bot->GetMap();
    if (!map)
        return {};

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return {};

    if (AI_VALUE2(time_t, "manual time", "classic dungeon progress") > time(nullptr))
        return {};

    if (!map->IsDungeon())
    {
        OverworldDungeonDoorSpot const* spot = FindOverworldLockedDoorSpot(bot);
        if (!spot)
            return {};

        // Tirisfal SM Vestibule: filter Cathedral (101850) and Armory (101851) doors by real-player proximity
        // or autonomous wing intent so Graveyard/Library runs never detour into the locked wing doors.
        if (spot->mapId == 0 && spot->entries[0] == 101850 && spot->entries[1] == 101851)
        {
            constexpr float CATH_X = 2908.18f;
            constexpr float CATH_Y = -818.20f;
            constexpr float CATH_Z = 160.33f;
            constexpr float ARM_X  = 2886.31f;
            constexpr float ARM_Y  = -827.26f;
            constexpr float ARM_Z  = 160.34f;

            uint32 allowedDoorEntry = 0;
            bool const playerNearCath = HasRealPlayerNearPoint(bot, CATH_X, CATH_Y, CATH_Z, 12.0f);
            bool const playerNearArm  = HasRealPlayerNearPoint(bot, ARM_X, ARM_Y, ARM_Z, 12.0f);
            if (playerNearCath && playerNearArm)
            {
                allowedDoorEntry = bot->GetDistance(CATH_X, CATH_Y, CATH_Z) <= bot->GetDistance(ARM_X, ARM_Y, ARM_Z) ? 101850u : 101851u;
            }
            else if (playerNearCath)
            {
                allowedDoorEntry = 101850u;
            }
            else if (playerNearArm)
            {
                allowedDoorEntry = 101851u;
            }
            else
            {
                uint8 wingId = 0;
                uint32 orderMapId = 0;
                std::string orderName;
                if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().GetActiveDungeonOrder(bot->GetGUIDLow(), orderMapId, orderName, &wingId) &&
                    orderMapId == MAP_SCARLET_MONASTERY)
                {
                    if (wingId == 4)
                        allowedDoorEntry = 101850u;
                    else if (wingId == 3)
                        allowedDoorEntry = 101851u;
                }
                else if (TravelTarget* tt = AI_VALUE(TravelTarget*, "travel target"))
                {
                    if (WorldPosition* pos = tt->GetPosition())
                    {
                        if (*pos && pos->getMapId() == MAP_SCARLET_MONASTERY)
                        {
                            uint8 const inferred = CapitalDungeonLfmMgr::InferPhysicalDungeonWing(MAP_SCARLET_MONASTERY, pos->getX(), pos->getY());
                            if (inferred == 4)
                                allowedDoorEntry = 101850u;
                            else if (inferred == 3)
                                allowedDoorEntry = 101851u;
                        }
                    }
                }

                if (allowedDoorEntry == 101850u && !bot->IsWithinDist3d(CATH_X, CATH_Y, CATH_Z, 22.0f))
                    allowedDoorEntry = 0;
                else if (allowedDoorEntry == 101851u && !bot->IsWithinDist3d(ARM_X, ARM_Y, ARM_Z, 22.0f))
                    allowedDoorEntry = 0;
            }

            if (!allowedDoorEntry)
                return {};

            if (GameObject* door = FindNearestLockOpenableGameObject(ai, bot, { allowedDoorEntry }, 28.0f))
                return MakeGoTarget(door, 4);

            return {};
        }

        if (GameObject* door = FindNearestLockOpenableGameObject(ai, bot, spot->entries, spot->count, 65.0f))
            return MakeGoTarget(door, 10);

        return {};
    }

    uint32 const mapId = map->GetId();
    if (!IsSupportedClassicDungeonMap(mapId))
        return {};

    InstanceData* inst = map->GetInstanceData();
    bool sfkPrisonerEscortActive = false;
    if (mapId == MAP_SHADOWFANG_KEEP && inst &&
        inst->GetData(2 /*TYPE_RETHILGORE*/) == ENC_DONE &&
        inst->GetData(1 /*TYPE_FREE_NPC*/) != ENC_DONE)
    {
        uint32 const prisonerEntry = bot->GetTeam() == ALLIANCE ? 3850u : 3849u;
        CreatureList prisoners = FindCreaturesByEntry(bot, prisonerEntry, 75.0f, true);
        sfkPrisonerEscortActive = !prisoners.empty() && !prisoners.front()->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP);
    }

    bool const dmSneedEjectHold =
        mapId == MAP_DEADMINES && inst &&
        inst->GetData(0 /*TYPE_RHAHKZOR*/) == ENC_DONE &&
        inst->GetData(1 /*TYPE_SNEED*/) != ENC_DONE &&
        FindCreaturesByEntry(bot, 642 /*Sneed's Shredder*/, 45.0f, true).empty() &&
        !FindCreaturesByEntry(bot, 642 /*Sneed's Shredder*/, 45.0f, false).empty();

    bool const activeEventBypass =
        sfkPrisonerEscortActive ||
        dmSneedEjectHold ||
        (mapId == MAP_WAILING_CAVERNS && inst && inst->GetData(4) == ENC_IN_PROGRESS) ||
        (mapId == MAP_GNOMEREGAN && inst && inst->GetData(1) == ENC_IN_PROGRESS) ||
        (mapId == MAP_ZULFARRAK && inst && inst->GetData(8) == ENC_IN_PROGRESS) ||
        (mapId == MAP_DIRE_MAUL && inst && bot->GetPositionY() < -100.0f && inst->GetData(1) == ENC_DONE && inst->GetData(2) != ENC_DONE) ||
        (mapId == MAP_STRATHOLME && inst && (inst->GetData(4) == ENC_IN_PROGRESS || inst->GetData(4) == ENC_SPECIAL || (inst->GetData(4) == ENC_DONE && inst->GetData(8) != ENC_DONE)));

    if (!activeEventBypass && !AI_VALUE(bool, "group ready"))
        return {};

    switch (mapId)
    {
        case MAP_DEADMINES:
        {
            constexpr uint32 NPC_SNEEDS_SHREDDER = 642;
            constexpr uint32 NPC_SNEED = 643;
            constexpr uint32 GO_HEAVY_DOOR_1 = 17153;
            constexpr uint32 GO_HEAVY_DOOR_2 = 17154;
            constexpr uint32 GO_IRON_CLAD_DOOR = 16397;
            constexpr uint32 GO_DEFIAS_CANNON = 16398;
            constexpr uint32 GO_DEFIAS_GUNPOWDER = 17155;
            constexpr uint32 ITEM_DEFIAS_GUNPOWDER = 5397;
            constexpr uint32 TYPE_RHAHKZOR = 0;
            constexpr uint32 TYPE_SNEED = 1;
            constexpr uint32 TYPE_GILNID = 2;
            constexpr uint32 TYPE_IRON_CLAD_DOOR = 3;
            constexpr float DEADMINES_CANNON_SCAN_RANGE = 150.0f;
            constexpr float DEADMINES_GUNPOWDER_SCAN_RANGE = 150.0f;
            constexpr float DEADMINES_POWDER_X = -106.4f;
            constexpr float DEADMINES_POWDER_Y = -617.3f;
            constexpr float DEADMINES_POWDER_Z = 13.8f;

            // Open manual Heavy Doors along the Rhahk'Zor -> Sneed -> Gilnid corridor so closed dynamic-VMap doors do not break LOS.
            if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 20.0f))
            {
                if (GameObject* heavyDoor = FindNearestProgressGameObject(bot, { GO_HEAVY_DOOR_1, GO_HEAVY_DOOR_2 }, 25.0f))
                    return MakeGoTarget(heavyDoor, 3);
            }

            // Bridge the 3.5s Eject Sneed delay (642 death -> 643 spawn) and walk back to live Sneed after a wipe.
            if (IsLeaderOrSolo(ai, bot) && inst &&
                inst->GetData(TYPE_RHAHKZOR) == ENC_DONE &&
                inst->GetData(TYPE_SNEED) != ENC_DONE)
            {
                CreatureList sneeds = FindCreaturesByEntry(bot, NPC_SNEED, 250.0f, true);
                if (!sneeds.empty())
                {
                    Creature* sneed = sneeds.front();
                    if (!bot->IsWithinDistInMap(sneed, 18.0f) && !HasAliveHostileWithinRange(ai, bot, 20.0f))
                        return MakeMoveTarget(sneed->GetPositionX(), sneed->GetPositionY(), sneed->GetPositionZ(), 2);

                    // Within pull range: yield to normal pull/combat while TravelStrategy holds dungeon travel.
                    return {};
                }

                if (FindCreaturesByEntry(bot, NPC_SNEEDS_SHREDDER, 45.0f, true).empty() &&
                    !FindCreaturesByEntry(bot, NPC_SNEEDS_SHREDDER, 45.0f, false).empty())
                {
                    return MakeHoldTarget();
                }
            }

            if (inst && inst->GetData(TYPE_IRON_CLAD_DOOR) == ENC_DONE)
                return {};

            if (inst && inst->GetData(TYPE_GILNID) != ENC_DONE)
                return {};

            if (!HasClosedGameObjectNearby(bot, GO_IRON_CLAD_DOOR, DEADMINES_GUNPOWDER_SCAN_RANGE))
            {
                if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 20.0f))
                    return MakeMoveTarget(DEADMINES_POWDER_X, DEADMINES_POWDER_Y, DEADMINES_POWDER_Z, 2);

                return {};
            }

            if (GameObject* cannon = FindNearestLockOpenableGameObject(ai, bot, { GO_DEFIAS_CANNON }, DEADMINES_CANNON_SCAN_RANGE))
                return MakeGoTarget(cannon, 10);

            bool const squadHasPowder = HasSquadItemNearby(bot, ITEM_DEFIAS_GUNPOWDER, DEADMINES_GUNPOWDER_SCAN_RANGE);
            if (squadHasPowder)
            {
                if (IsLeaderOrSolo(ai, bot))
                {
                    GameObjectList cannons = FindGameObjectsByEntry(bot, GO_DEFIAS_CANNON, DEADMINES_GUNPOWDER_SCAN_RANGE, true);
                    if (!cannons.empty())
                    {
                        GameObject* cannon = cannons.front();
                        if (!bot->IsWithinDistInMap(cannon, 12.0f))
                            return MakeMoveTarget(cannon->GetPositionX(), cannon->GetPositionY(), cannon->GetPositionZ(), 2);

                        return MakeHoldTarget();
                    }
                }

                return {};
            }

            if (!HasAliveHostileWithinRange(ai, bot, 20.0f))
            {
                if (GameObject* powder = FindNearestProgressGameObject(bot, { GO_DEFIAS_GUNPOWDER }, DEADMINES_GUNPOWDER_SCAN_RANGE))
                {
                    if (IsDesignatedChestItemLooter(ai, bot, powder, ITEM_DEFIAS_GUNPOWDER, DEADMINES_GUNPOWDER_SCAN_RANGE))
                        return MakeGoTarget(powder, 10);

                    if (IsLeaderOrSolo(ai, bot))
                        return MakeHoldTarget();
                }
            }

            return {};
        }
        case MAP_SHADOWFANG_KEEP:
        {
            constexpr uint32 NPC_ADA = 3849;
            constexpr uint32 NPC_ASH = 3850;
            constexpr uint32 GO_COURTYARD_DOOR = 18895;
            constexpr uint32 GO_SORCERER_DOOR = 18972;
            constexpr uint32 GO_ADA_CELL_DOOR = 18934;
            constexpr uint32 GO_ASH_CELL_DOOR = 18936;
            constexpr uint32 GO_ADA_CELL_LEVER = 18900;
            constexpr uint32 GO_ASH_CELL_LEVER = 18901;
            constexpr uint32 TYPE_FREE_NPC = 1;
            constexpr uint32 TYPE_RETHILGORE = 2;
            constexpr uint32 TYPE_FENRUS = 3;
            constexpr float SFK_PRISON_SCAN_RANGE = 65.0f;
            constexpr float SFK_PRISON_X = -248.0f;
            constexpr float SFK_PRISON_Y = 2123.0f;
            constexpr float SFK_PRISON_Z = 81.2f;
            constexpr float SFK_FENRUS_ROOM_X = -146.1f;
            constexpr float SFK_FENRUS_ROOM_Y = 2172.8f;
            constexpr float SFK_FENRUS_ROOM_Z = 128.0f;

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            if (inst && inst->GetData(TYPE_RETHILGORE) == ENC_DONE && inst->GetData(TYPE_FREE_NPC) != ENC_DONE)
            {
                bool const isAlliance = bot->GetTeam() == ALLIANCE;
                uint32 const prisonerEntry = isAlliance ? NPC_ASH : NPC_ADA;
                uint32 const cellDoorEntry = isAlliance ? GO_ASH_CELL_DOOR : GO_ADA_CELL_DOOR;
                uint32 const cellLeverEntry = isAlliance ? GO_ASH_CELL_LEVER : GO_ADA_CELL_LEVER;

                // 1. If the prisoner escort already started (gossip flag cleared), follow them to GO_COURTYARD_DOOR
                //    even after the 15-second Cell Door re-closes behind them.
                CreatureList prisoners = FindCreaturesByEntry(bot, prisonerEntry, 75.0f, true);
                if (!prisoners.empty() && !prisoners.front()->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
                {
                    Creature* prisoner = prisoners.front();
                    if (HasAliveHostileWithinRange(ai, bot, 20.0f, 4.5f))
                        return {};

                    if (!bot->IsWithinDistInMap(prisoner, 12.0f))
                        return MakeMoveTarget(prisoner->GetPositionX(), prisoner->GetPositionY(), prisoner->GetPositionZ(), 2);

                    return MakeHoldTarget();
                }

                // Ignore 2nd-floor staircase landing mobs (Z = 87.1, dz = 5.9y above prison floor Z = 81.2) and
                // entrance hall mobs (Z = 76.9, dz = 4.3y) while still requiring same-floor prison mobs to be cleared.
                if (HasAliveHostileWithinRange(ai, bot, 25.0f, 4.0f))
                    return {};

                if (!HasClosedGameObjectNearby(bot, GO_COURTYARD_DOOR, SFK_PRISON_SCAN_RANGE))
                    return MakeMoveTarget(SFK_PRISON_X, SFK_PRISON_Y, SFK_PRISON_Z, 2);

                if (HasClosedGameObjectNearby(bot, cellDoorEntry, 55.0f))
                {
                    if (GameObject* lever = FindNearestProgressGameObject(bot, { cellLeverEntry }, 55.0f))
                        return MakeGoTarget(lever, 3);

                    return {};
                }

                if (Creature* prisoner = FindNearestProgressNpc(ai, bot, { prisonerEntry }, 60.0f, true))
                    return MakeCreatureTarget(prisoner, 15);

                return {};
            }

            // Wait out Arugal's 12.5s post-Fenrus dialogue in Fenrus's chamber so the squad clears
            // all 4 Voidwalkers and opens GO_SORCERER_DOOR cleanly instead of stalling at the closed gate.
            if (inst && inst->GetData(TYPE_FENRUS) == ENC_DONE &&
                HasClosedGameObjectNearby(bot, GO_SORCERER_DOOR, 55.0f))
            {
                if (HasAliveHostileWithinRange(ai, bot, 25.0f))
                    return {};

                if (bot->GetDistance(SFK_FENRUS_ROOM_X, SFK_FENRUS_ROOM_Y, SFK_FENRUS_ROOM_Z) > 15.0f)
                    return MakeMoveTarget(SFK_FENRUS_ROOM_X, SFK_FENRUS_ROOM_Y, SFK_FENRUS_ROOM_Z, 2);

                return MakeHoldTarget();
            }

            return {};
        }
        case MAP_WAILING_CAVERNS:
        {
            constexpr uint32 NPC_DISCIPLE = 3678;
            constexpr uint32 NPC_VERDAN = 5775;
            constexpr uint32 TYPE_DISCIPLE = 4;
            constexpr uint32 TYPE_MUTANUS = 5;
            constexpr float DISCIPLE_START_X = -135.0f;
            constexpr float DISCIPLE_START_Y = 125.4f;
            constexpr float DISCIPLE_START_Z = -78.1f;
            constexpr float NARALEX_CHAMBER_X = 115.4f;
            constexpr float NARALEX_CHAMBER_Y = 240.0f;
            constexpr float NARALEX_CHAMBER_Z = -94.0f;

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            if (!inst || inst->GetData(TYPE_MUTANUS) == ENC_DONE || inst->GetData(TYPE_DISCIPLE) == ENC_DONE)
                return {};

            uint32 const discipleState = inst->GetData(TYPE_DISCIPLE);
            if (discipleState == ENC_SPECIAL)
            {
                if (bot->GetPositionZ() > -45.0f && !FindCreaturesByEntry(bot, NPC_VERDAN, 120.0f, true).empty())
                    return {};

                if (Creature* disciple = FindNearestProgressNpc(ai, bot, { NPC_DISCIPLE }, 60.0f, true))
                    return MakeCreatureTarget(disciple, 10);

                if (!HasAliveHostileWithinRange(ai, bot, 20.0f))
                    return MakeMoveTarget(DISCIPLE_START_X, DISCIPLE_START_Y, DISCIPLE_START_Z, 2);

                return {};
            }

            if (discipleState == ENC_IN_PROGRESS)
            {
                CreatureList disciples = FindCreaturesByEntry(bot, NPC_DISCIPLE, 200.0f, true);
                if (!disciples.empty())
                {
                    Creature* disciple = disciples.front();
                    if (bot->IsWithinDistInMap(disciple, 20.0f) && HasAliveHostileThreateningNpc(ai, bot, disciple, 30.0f))
                        return {};

                    if (!bot->IsWithinDistInMap(disciple, 12.0f))
                        return MakeMoveTarget(disciple->GetPositionX(), disciple->GetPositionY(), disciple->GetPositionZ(), 2);

                    return MakeHoldTarget();
                }

                if (!FindCreaturesByEntry(bot, NPC_DISCIPLE, 200.0f, false).empty())
                    return {};

                return MakeMoveTarget(NARALEX_CHAMBER_X, NARALEX_CHAMBER_Y, NARALEX_CHAMBER_Z, 2);
            }

            return {};
        }
        case MAP_RAZORFEN_KRAUL:
        {
            constexpr uint32 TYPE_AGATHELOS = 1;
            constexpr uint32 GO_AGATHELOS_WARD = 21099;
            constexpr uint32 NPC_WARD_KEEPER = 4625;

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            if (inst && inst->GetData(TYPE_AGATHELOS) == ENC_DONE)
                return {};

            if (HasClosedGameObjectNearby(bot, GO_AGATHELOS_WARD, 90.0f) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                Creature* nearestKeeper = nullptr;
                float bestDist = 120.0f;
                for (Creature* keeper : FindCreaturesByEntry(bot, NPC_WARD_KEEPER, 120.0f, true))
                {
                    float const d = bot->GetDistance(keeper, true, DIST_CALC_NONE);
                    if (!nearestKeeper || d < bestDist)
                    {
                        nearestKeeper = keeper;
                        bestDist = d;
                    }
                }
                if (nearestKeeper && bestDist > 15.0f)
                    return MakeMoveTarget(nearestKeeper->GetPositionX(), nearestKeeper->GetPositionY(), nearestKeeper->GetPositionZ(), 2);
            }

            return {};
        }
        case MAP_BLACKFATHOM_DEEPS:
        {
            constexpr uint32 GO_PORTAL_DOOR = 21117;
            constexpr uint32 GO_SHRINE_1 = 21118;
            constexpr uint32 GO_SHRINE_2 = 21119;
            constexpr uint32 GO_SHRINE_3 = 21120;
            constexpr uint32 GO_SHRINE_4 = 21121;
            constexpr uint32 GO_FATHOM_STONE = 177964;
            constexpr uint32 NPC_AKUMAI_SNAPJAW = 4825;
            constexpr uint32 NPC_AKUMAI_SERVANT = 4978;
            constexpr uint32 NPC_BARBED_CRUSTACEAN = 4823;
            constexpr uint32 NPC_MURKSHALLOW_SOFTSHELL = 4977;
            constexpr uint32 TYPE_KELRIS = 1;
            constexpr uint32 TYPE_SHRINE = 2;
            constexpr uint32 TYPE_AQUANIS = 3;
            constexpr float BFD_KELRIS_X = -818.8f;
            constexpr float BFD_KELRIS_Y = -155.6f;
            constexpr float BFD_KELRIS_Z = -25.8f;

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            if (inst && inst->GetData(TYPE_KELRIS) == ENC_DONE && inst->GetData(TYPE_SHRINE) != ENC_DONE)
            {
                // Shrine waves spawn after a 3s delay along the east/west walls (~50y from the shrines).
                // Scan 65y on the Kelris floor (|dZ| <= 10y) for both general hostiles and wave spawns
                // so squads clear one wave completely before lighting the next Fire of Aku'mai.
                if (HasAliveHostileWithinRange(ai, bot, 65.0f, 10.0f))
                    return {};

                for (uint32 waveEntry : { NPC_AKUMAI_SNAPJAW, NPC_AKUMAI_SERVANT, NPC_BARBED_CRUSTACEAN, NPC_MURKSHALLOW_SOFTSHELL })
                {
                    for (Creature* waveMob : FindCreaturesByEntry(bot, waveEntry, 65.0f, true))
                    {
                        if (std::fabs(waveMob->GetPositionZ() - BFD_KELRIS_Z) <= 10.0f && bot->CanAttack(waveMob))
                            return {};
                    }
                }

                if (GameObject* shrine = FindNearestProgressGameObject(bot, { GO_SHRINE_1, GO_SHRINE_2, GO_SHRINE_3, GO_SHRINE_4 }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return MakeGoTarget(shrine, 15);

                if (bot->GetDistance(BFD_KELRIS_X, BFD_KELRIS_Y, BFD_KELRIS_Z) > 25.0f)
                    return MakeMoveTarget(BFD_KELRIS_X, BFD_KELRIS_Y, BFD_KELRIS_Z, 2);

                if (HasClosedGameObjectNearby(bot, GO_PORTAL_DOOR, 80.0f))
                    return MakeHoldTarget();
            }

            if (HasAliveHostileWithinRange(ai, bot, 25.0f))
                return {};

            if (!inst || inst->GetData(TYPE_AQUANIS) == ENC_NOT_STARTED)
            {
                if (GameObject* fathomStone = FindNearestProgressGameObject(bot, { GO_FATHOM_STONE }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return MakeGoTarget(fathomStone, 15);
            }

            return {};
        }
        case MAP_GNOMEREGAN:
        {
            constexpr uint32 TYPE_GRUBBIS = 1;
            constexpr uint32 GO_WORKSHOP_DOOR = 90858;
            constexpr uint32 NPC_BLASTMASTER_SHORTFUSE = 7998;

            if (GameObject* door = FindNearestLockOpenableGameObject(ai, bot, { GO_WORKSHOP_DOOR }, 55.0f))
                return MakeGoTarget(door, 10);

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            uint32 const grubbisState = inst ? inst->GetData(TYPE_GRUBBIS) : ENC_NOT_STARTED;
            if ((grubbisState == ENC_NOT_STARTED || grubbisState == ENC_FAIL) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                if (Creature* emi = FindNearestProgressNpc(ai, bot, { NPC_BLASTMASTER_SHORTFUSE }, 35.0f, true))
                    return MakeCreatureTarget(emi, 15);
            }
            else if (grubbisState == ENC_IN_PROGRESS)
            {
                CreatureList emis = FindCreaturesByEntry(bot, NPC_BLASTMASTER_SHORTFUSE, 120.0f, true);
                if (!emis.empty())
                {
                    Creature* emi = emis.front();
                    if (HasAliveHostileThreateningNpc(ai, bot, emi, 25.0f))
                        return {};

                    if (!bot->IsWithinDistInMap(emi, 12.0f))
                        return MakeMoveTarget(emi->GetPositionX(), emi->GetPositionY(), emi->GetPositionZ(), 2);

                    return MakeHoldTarget();
                }
            }

            return {};
        }
        case MAP_SCARLET_MONASTERY:
        {
            constexpr uint32 GO_HEROD_DOOR = 101854;
            constexpr uint32 GO_CHAPEL_DOOR = 104591;
            constexpr uint32 GO_FAIRBANKS_SECRET_DOOR = 97700;
            constexpr uint32 GO_FAIRBANKS_TORCH = 97701;
            constexpr uint32 GO_DOANS_STRONGBOX = 103821;
            constexpr uint32 ITEM_SCARLET_KEY = 7146;
            constexpr uint32 NPC_ARCANIST_DOAN = 6487;
            constexpr uint32 NPC_MOGRAINE = 3976;
            constexpr float FAIRBANKS_DOOR_X = 1167.79f;
            constexpr float FAIRBANKS_DOOR_Y = 1347.26f;
            constexpr float FAIRBANKS_DOOR_Z = 31.55f;

            // Any keyed or picklock party bot may unlock Herod's Door or Chapel Door when clear of immediate melee.
            if (!HasAliveHostileWithinRange(ai, bot, 20.0f))
            {
                if (GameObject* lockedDoor = FindNearestLockOpenableGameObject(ai, bot, { GO_HEROD_DOOR, GO_CHAPEL_DOOR }, 55.0f))
                    return MakeGoTarget(lockedDoor, 10);
            }

            if (!HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                // Click Fairbanks' Torch if secret door is closed (leader/solo OR lowest-GUID bot when a real player is near the door).
                if (HasClosedGameObjectNearby(bot, GO_FAIRBANKS_SECRET_DOOR, 45.0f))
                {
                    if (GameObject* torch = FindNearestProgressGameObject(bot, { GO_FAIRBANKS_TORCH }, 45.0f))
                    {
                        bool const allowPlayerAssist =
                            HasRealPlayerNearPoint(bot, FAIRBANKS_DOOR_X, FAIRBANKS_DOOR_Y, FAIRBANKS_DOOR_Z, 15.0f) &&
                            IsLowestGuidGroupBotNearObject(ai, bot, torch, 45.0f);
                        if (IsLeaderOrSolo(ai, bot) || allowPlayerAssist)
                            return MakeGoTarget(torch, 10);
                    }
                }

                // Autonomous Library runs: loot The Scarlet Key from Doan's Strongbox after Arcanist Doan dies.
                if (!ai->HasActivePlayerMaster() && bot->GetPositionX() < 400.0f &&
                    FindCreaturesByEntry(bot, NPC_ARCANIST_DOAN, 80.0f, true).empty() &&
                    !FindCreaturesByEntry(bot, NPC_ARCANIST_DOAN, 80.0f, false).empty() &&
                    !HasSquadItemNearby(bot, ITEM_SCARLET_KEY, 80.0f))
                {
                    if (GameObject* strongbox = FindNearestProgressGameObject(bot, { GO_DOANS_STRONGBOX }, 45.0f))
                    {
                        if (IsDesignatedChestItemLooter(ai, bot, strongbox, ITEM_SCARLET_KEY, 45.0f))
                            return MakeGoTarget(strongbox, 10);
                    }
                }
            }

            // Autonomous Cathedral runs: walk to clear remaining Chapel trash within Mograine's 80y Call For Help sphere.
            if (IsLeaderOrSolo(ai, bot) && !ai->HasActivePlayerMaster() &&
                bot->GetPositionX() > 1071.0f && bot->GetPositionY() > 1355.0f && bot->GetPositionY() < 1445.0f &&
                !HasAliveHostileWithinRange(ai, bot, 26.0f) &&
                !FindCreaturesByEntry(bot, NPC_MOGRAINE, 120.0f, true).empty())
            {
                if (Creature* trash = FindNearestScarletChapelTrash(bot))
                {
                    if (!bot->IsWithinDistInMap(trash, 22.0f))
                        return MakeMoveTarget(trash->GetPositionX(), trash->GetPositionY(), trash->GetPositionZ(), 2);
                }
            }

            return {};
        }
        case MAP_ULDAMAN:
        {
            constexpr uint32 GO_ALTAR_OF_THE_KEEPERS = 130511;
            constexpr uint32 GO_ALTAR_OF_ARCHAEDAS = 133234;
            constexpr uint32 TYPE_ALTAR_EVENT = 1;
            constexpr uint32 TYPE_ARCHAEDAS = 2;
            constexpr float ULD_KEEPERS_ALTAR_X = 104.8f;
            constexpr float ULD_KEEPERS_ALTAR_Y = 272.5f;
            constexpr float ULD_KEEPERS_ALTAR_Z = -26.5f;
            constexpr float ULD_ARCHAEDAS_ALTAR_X = 96.5f;
            constexpr float ULD_ARCHAEDAS_ALTAR_Y = 269.1f;
            constexpr float ULD_ARCHAEDAS_ALTAR_Z = -52.1f;

            if (HasAliveHostileWithinRange(ai, bot, 25.0f))
                return {};

            uint32 const altarState = inst ? inst->GetData(TYPE_ALTAR_EVENT) : ENC_NOT_STARTED;
            if (altarState == ENC_NOT_STARTED)
            {
                if (GameObject* altar = FindNearestRitualGameObject(ai, bot, { GO_ALTAR_OF_THE_KEEPERS }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return MakeGoTarget(altar, 12);

                if (IsLeaderOrSolo(ai, bot) &&
                    bot->IsWithinDist3d(ULD_KEEPERS_ALTAR_X, ULD_KEEPERS_ALTAR_Y, ULD_KEEPERS_ALTAR_Z, 150.0f) &&
                    !bot->IsWithinDist3d(ULD_KEEPERS_ALTAR_X, ULD_KEEPERS_ALTAR_Y, ULD_KEEPERS_ALTAR_Z, 15.0f))
                    return MakeMoveTarget(ULD_KEEPERS_ALTAR_X, ULD_KEEPERS_ALTAR_Y, ULD_KEEPERS_ALTAR_Z, 2);
            }
            else if (altarState == ENC_IN_PROGRESS)
            {
                if (IsLeaderOrSolo(ai, bot) &&
                    bot->IsWithinDist3d(ULD_KEEPERS_ALTAR_X, ULD_KEEPERS_ALTAR_Y, ULD_KEEPERS_ALTAR_Z, 65.0f))
                    return MakeHoldTarget();
            }

            if (altarState == ENC_DONE && (!inst || inst->GetData(TYPE_ARCHAEDAS) == ENC_NOT_STARTED || inst->GetData(TYPE_ARCHAEDAS) == ENC_FAIL))
            {
                if (GameObject* altar = FindNearestRitualGameObject(ai, bot, { GO_ALTAR_OF_ARCHAEDAS }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return MakeGoTarget(altar, 12);

                if (IsLeaderOrSolo(ai, bot) &&
                    bot->IsWithinDist3d(ULD_ARCHAEDAS_ALTAR_X, ULD_ARCHAEDAS_ALTAR_Y, ULD_ARCHAEDAS_ALTAR_Z, 150.0f) &&
                    !bot->IsWithinDist3d(ULD_ARCHAEDAS_ALTAR_X, ULD_ARCHAEDAS_ALTAR_Y, ULD_ARCHAEDAS_ALTAR_Z, 15.0f))
                    return MakeMoveTarget(ULD_ARCHAEDAS_ALTAR_X, ULD_ARCHAEDAS_ALTAR_Y, ULD_ARCHAEDAS_ALTAR_Z, 2);
            }

            return {};
        }
        case MAP_SUNKEN_TEMPLE:
        {
            constexpr uint32 TYPE_ATALARION = 0;
            constexpr uint32 GO_ATALAI_LIGHT = 148883;
            static constexpr uint32 STATUE_ORDER[6] = { 148830, 148831, 148832, 148833, 148834, 148835 };
            constexpr float STATUE_TRIGGER_RANGE = 80.0f;
            constexpr float STATUE_RING_SCAN_RANGE = 110.0f;
            constexpr float STATUE_LIGHT_RANGE = 6.0f;

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            if (inst && inst->GetData(TYPE_ATALARION) != ENC_NOT_STARTED)
                return {};

            if (HasAliveHostileWithinRange(ai, bot, 30.0f))
                return {};

            // Require being on the lower statue ring floor within 80y of a statue so upper-floor bots never trigger it.
            bool nearStatueRing = false;
            for (uint32 statueEntry : STATUE_ORDER)
            {
                for (GameObject* statue : FindGameObjectsByEntry(bot, statueEntry, STATUE_TRIGGER_RANGE))
                {
                    if (std::fabs(bot->GetPositionZ() - statue->GetPositionZ()) <= 15.0f)
                    {
                        nearStatueRing = true;
                        break;
                    }
                }
                if (nearStatueRing)
                    break;
            }

            if (!nearStatueRing)
                return {};

            // Scan in exact DB-verified order; never skip forward past an unfound/unusable statue to avoid wrong-statue traps.
            for (uint32 statueEntry : STATUE_ORDER)
            {
                GameObject* statue = nullptr;
                float bestDist = STATUE_RING_SCAN_RANGE;
                for (GameObject* candidate : FindGameObjectsByEntry(bot, statueEntry, STATUE_RING_SCAN_RANGE))
                {
                    if (std::fabs(bot->GetPositionZ() - candidate->GetPositionZ()) > 15.0f)
                        continue;

                    float const dist = bot->GetDistance(candidate, true, DIST_CALC_NONE);
                    if (!statue || dist < bestDist)
                    {
                        statue = candidate;
                        bestDist = dist;
                    }
                }

                if (!statue)
                    return {};

                if (HasSpawnedGameObjectNear(statue, GO_ATALAI_LIGHT, STATUE_LIGHT_RANGE))
                    continue;

                if (IsUsableProgressGameObject(bot, statue))
                    return MakeGoTarget(statue, 10);

                return {};
            }

            return {};
        }
        case MAP_RAZORFEN_DOWNS:
        {
            constexpr uint32 GO_GONG = 148917;
            constexpr uint32 TYPE_TUTEN_KASH = 0;

            if (!IsLeaderOrSolo(ai, bot))
                return {};

            if (inst && inst->GetData(TYPE_TUTEN_KASH) == ENC_DONE)
                return {};

            if (HasAliveHostileWithinRange(ai, bot, 25.0f))
                return {};

            if (GameObject* gong = FindNearestProgressGameObject(bot, { GO_GONG }, 90.0f))
                return MakeGoTarget(gong, 10);

            if (inst && inst->GetData(TYPE_TUTEN_KASH) == ENC_IN_PROGRESS &&
                !FindGameObjectsByEntry(bot, GO_GONG, 35.0f, true).empty())
                return MakeHoldTarget();

            return {};
        }
        case MAP_ZULFARRAK:
        {
            constexpr uint32 TYPE_GAHZRILLA = 1;
            constexpr uint32 TYPE_PYRAMID_EVENT = 8;
            constexpr uint32 GO_TROLL_CAGE_1 = 141070;
            constexpr uint32 GO_TROLL_CAGE_2 = 141071;
            constexpr uint32 GO_TROLL_CAGE_3 = 141072;
            constexpr uint32 GO_TROLL_CAGE_4 = 141073;
            constexpr uint32 GO_TROLL_CAGE_5 = 141074;
            constexpr uint32 GO_GONG = 141832;
            constexpr uint32 GO_END_DOOR = 146084;
            constexpr uint32 NPC_SANDFURY_EXECUTIONER = 7274;
            constexpr uint32 NPC_WEEGLI_BLASTFUSE = 7607;
            constexpr float ZF_PYRAMID_TOP_X = 1886.8f;
            constexpr float ZF_PYRAMID_TOP_Y = 1295.0f;
            constexpr float ZF_PYRAMID_TOP_Z = 48.3f;
            constexpr float ZF_END_DOOR_X = 1854.5f;
            constexpr float ZF_END_DOOR_Y = 1142.9f;
            constexpr float ZF_END_DOOR_Z = 16.1f;

            uint32 const pyramidState = inst ? inst->GetData(TYPE_PYRAMID_EVENT) : ENC_NOT_STARTED;
            if (pyramidState == ENC_NOT_STARTED)
            {
                if (!HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (GameObject* cage = FindNearestLockOpenableGameObject(ai, bot, { GO_TROLL_CAGE_1, GO_TROLL_CAGE_2, GO_TROLL_CAGE_3, GO_TROLL_CAGE_4, GO_TROLL_CAGE_5 }, CLASSIC_PROGRESS_SCAN_RANGE))
                        return MakeGoTarget(cage, 10);

                    // Once Sandfury Executioner is dead, walk leader to pyramid top to unlock the cages.
                    if (IsLeaderOrSolo(ai, bot) &&
                        HasClosedGameObjectNearby(bot, GO_TROLL_CAGE_1, 160.0f) &&
                        FindCreaturesByEntry(bot, NPC_SANDFURY_EXECUTIONER, 160.0f, true).empty() &&
                        !bot->IsWithinDist3d(ZF_PYRAMID_TOP_X, ZF_PYRAMID_TOP_Y, ZF_PYRAMID_TOP_Z, 15.0f))
                    {
                        return MakeMoveTarget(ZF_PYRAMID_TOP_X, ZF_PYRAMID_TOP_Y, ZF_PYRAMID_TOP_Z, 2);
                    }
                }
            }
            else if (pyramidState == ENC_IN_PROGRESS)
            {
                if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (!bot->IsWithinDist3d(ZF_PYRAMID_TOP_X, ZF_PYRAMID_TOP_Y, ZF_PYRAMID_TOP_Z, 20.0f))
                        return MakeMoveTarget(ZF_PYRAMID_TOP_X, ZF_PYRAMID_TOP_Y, ZF_PYRAMID_TOP_Z, 2);

                    return MakeHoldTarget();
                }
            }
            else if (pyramidState == ENC_DONE && HasClosedGameObjectNearby(bot, GO_END_DOOR, 250.0f))
            {
                if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (Creature* weegli = FindNearestProgressNpc(ai, bot, { NPC_WEEGLI_BLASTFUSE }, 80.0f, true))
                        return MakeCreatureTarget(weegli, 10);

                    if (!bot->IsWithinDist3d(ZF_END_DOOR_X, ZF_END_DOOR_Y, ZF_END_DOOR_Z, 20.0f))
                        return MakeMoveTarget(ZF_END_DOOR_X, ZF_END_DOOR_Y, ZF_END_DOOR_Z, 2);

                    if (!FindCreaturesByEntry(bot, NPC_WEEGLI_BLASTFUSE, 250.0f, true).empty())
                        return MakeHoldTarget();
                }
            }

            if (!inst || inst->GetData(TYPE_GAHZRILLA) == ENC_NOT_STARTED || inst->GetData(TYPE_GAHZRILLA) == ENC_FAIL)
            {
                if (!HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (GameObject* gong = FindNearestLockOpenableGameObject(ai, bot, { GO_GONG }, CLASSIC_PROGRESS_SCAN_RANGE))
                        return MakeGoTarget(gong, 15);
                }
            }

            return {};
        }
        case MAP_BLACKROCK_SPIRE:
        {
            constexpr uint32 TYPE_ROOM_EVENT = 0;
            constexpr uint32 TYPE_EMBERSEER = 1;
            constexpr uint32 TYPE_FLAMEWREATH = 2;
            constexpr uint32 TYPE_STADIUM = 3;
            constexpr uint32 ITEM_SEAL_OF_ASCENSION = 12344;
            constexpr uint32 GO_DRAGONSPINE = 164725;
            constexpr uint32 GO_BLACKROCK_ALTAR = 175706;
            constexpr uint32 GO_FATHER_FLAME = 175245;
            constexpr uint32 NPC_PYROGUARD_EMBERSEER = 9816;
            constexpr uint32 SPELL_EMBERSEER_GROWING = 16048;
            constexpr uint32 AREATRIGGER_ENTER_UBRS = 2046;
            constexpr uint32 AREATRIGGER_STADIUM = 2026;

            if (AreaTriggerEntry const* atEnter = sAreaTriggerStore.LookupEntry(AREATRIGGER_ENTER_UBRS))
            {
                if (atEnter->mapid == mapId &&
                    bot->IsWithinDist3d(atEnter->x, atEnter->y, atEnter->z, 50.0f) &&
                    std::fabs(bot->GetPositionZ() - atEnter->z) <= 15.0f &&
                    HasClosedGameObjectNearby(bot, GO_DRAGONSPINE, 60.0f) &&
                    IsDesignatedItemCarrier(ai, bot, ITEM_SEAL_OF_ASCENSION, atEnter->x, atEnter->y, atEnter->z, 50.0f))
                {
                    return MakeAreaTriggerTarget(AREATRIGGER_ENTER_UBRS, atEnter->x, atEnter->y, atEnter->z, 10);
                }
            }

            if (inst && inst->GetData(TYPE_ROOM_EVENT) == ENC_DONE &&
                (inst->GetData(TYPE_EMBERSEER) == ENC_NOT_STARTED || inst->GetData(TYPE_EMBERSEER) == ENC_FAIL))
            {
                bool emberseerStarted = false;
                for (Creature* emberseer : FindCreaturesByEntry(bot, NPC_PYROGUARD_EMBERSEER, 60.0f))
                {
                    if (emberseer->HasAura(SPELL_EMBERSEER_GROWING))
                    {
                        emberseerStarted = true;
                        break;
                    }
                }

                if (!emberseerStarted && !HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (GameObject* altar = FindNearestRitualGameObject(ai, bot, { GO_BLACKROCK_ALTAR }, CLASSIC_PROGRESS_SCAN_RANGE))
                        return MakeGoTarget(altar, 15);
                }
            }

            if (IsLeaderOrSolo(ai, bot))
            {
                if (inst && (inst->GetData(TYPE_FLAMEWREATH) == ENC_IN_PROGRESS || inst->GetData(TYPE_STADIUM) == ENC_IN_PROGRESS) &&
                    !HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    return MakeHoldTarget();
                }

                if (!inst || inst->GetData(TYPE_FLAMEWREATH) == ENC_NOT_STARTED || inst->GetData(TYPE_FLAMEWREATH) == ENC_FAIL)
                {
                    if (!HasAliveHostileWithinRange(ai, bot, 25.0f))
                    {
                        if (GameObject* fatherFlame = FindNearestProgressGameObject(bot, { GO_FATHER_FLAME }, CLASSIC_PROGRESS_SCAN_RANGE))
                            return MakeGoTarget(fatherFlame, 30);
                    }
                }

                if (!inst || inst->GetData(TYPE_STADIUM) == ENC_NOT_STARTED || inst->GetData(TYPE_STADIUM) == ENC_FAIL)
                {
                    if (AreaTriggerEntry const* atStadium = sAreaTriggerStore.LookupEntry(AREATRIGGER_STADIUM))
                    {
                        if (atStadium->mapid == mapId &&
                            bot->IsWithinDist3d(atStadium->x, atStadium->y, atStadium->z, 50.0f) &&
                            std::fabs(bot->GetPositionZ() - atStadium->z) <= 15.0f &&
                            !HasAliveHostileWithinRange(ai, bot, 25.0f))
                        {
                            return MakeAreaTriggerTarget(AREATRIGGER_STADIUM, atStadium->x, atStadium->y, atStadium->z, 15);
                        }
                    }
                }
            }

            return {};
        }
        case MAP_BLACKROCK_DEPTHS:
        {
            constexpr uint32 NPC_DOOMREL = 9039;
            constexpr uint32 NPC_RIBBLY_SCREWSPIGGOT = 9543;
            constexpr uint32 GO_SHADOW_LOCK = 161460;
            constexpr uint32 GO_LYCEUM_DOOR = 170558;
            constexpr uint32 GO_GARRISON_DOOR_1 = 170559;
            constexpr uint32 GO_GARRISON_DOOR_2 = 170560;
            constexpr uint32 GO_EAST_GARRISON_DOOR = 170570;
            constexpr uint32 GO_BAR_ALE_MUG = 165738;
            constexpr uint32 GO_BAR_ROASTED_BOAR = 165739;
            constexpr uint32 GO_BAR_DOOR = 170571;
            constexpr uint32 GO_SHADOWFORGE_BRAZIER_1 = 174744;
            constexpr uint32 GO_SHADOWFORGE_BRAZIER_2 = 174745;
            constexpr uint32 TYPE_TOMB_OF_SEVEN = 4;
            constexpr uint32 TYPE_LYCEUM = 5;
            constexpr uint32 TYPE_BAR = 11;
            constexpr uint32 TYPE_PLUGGER = 12;
            constexpr float LYCEUM_BRAZIER_SCAN_RANGE = 90.0f;

            if (GameObject* shadowDoor = FindNearestLockOpenableGameObject(ai, bot,
                { GO_SHADOW_LOCK, GO_LYCEUM_DOOR, GO_GARRISON_DOOR_1, GO_GARRISON_DOOR_2, GO_EAST_GARRISON_DOOR },
                CLASSIC_PROGRESS_SCAN_RANGE))
                return MakeGoTarget(shadowDoor, 10);

            if (HasClosedGameObjectNearby(bot, GO_BAR_DOOR, 70.0f))
            {
                if (GameObject* barDoor = FindNearestLockOpenableGameObject(ai, bot, { GO_BAR_DOOR }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return MakeGoTarget(barDoor, 10);

                uint32 const barState = inst ? inst->GetData(TYPE_BAR) : ENC_NOT_STARTED;
                uint32 const pluggerState = inst ? inst->GetData(TYPE_PLUGGER) : ENC_NOT_STARTED;
                if (IsLeaderOrSolo(ai, bot) &&
                    barState == ENC_NOT_STARTED &&
                    (pluggerState == ENC_NOT_STARTED || pluggerState == ENC_SPECIAL) &&
                    !HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (pluggerState == ENC_NOT_STARTED)
                    {
                        if (Creature* ribbly = FindNearestProgressNpc(ai, bot, { NPC_RIBBLY_SCREWSPIGGOT }, CLASSIC_PROGRESS_SCAN_RANGE, true))
                            return MakeCreatureTarget(ribbly, 15);
                    }

                    if (GameObject* aleMug = FindNearestProgressGameObject(bot, { GO_BAR_ALE_MUG, GO_BAR_ROASTED_BOAR }, 60.0f))
                        return MakeGoTarget(aleMug, 6);
                }
            }

            if (IsLeaderOrSolo(ai, bot) && (!inst || inst->GetData(TYPE_TOMB_OF_SEVEN) == ENC_NOT_STARTED || inst->GetData(TYPE_TOMB_OF_SEVEN) == ENC_FAIL))
            {
                if (Creature* doomrel = FindNearestProgressNpc(ai, bot, { NPC_DOOMREL }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return MakeCreatureTarget(doomrel, 10);
            }

            if (!inst || inst->GetData(TYPE_LYCEUM) != ENC_DONE)
            {
                if (GameObject* brazier = FindNearestLockOpenableGameObject(ai, bot, { GO_SHADOWFORGE_BRAZIER_1, GO_SHADOWFORGE_BRAZIER_2 }, LYCEUM_BRAZIER_SCAN_RANGE))
                    return MakeGoTarget(brazier, 8);
            }

            return {};
        }
        case MAP_SCHOLOMANCE:
        {
            constexpr uint32 TYPE_RATTLEGORE = 1;
            constexpr uint32 TYPE_MALICIA = 3;
            constexpr uint32 TYPE_THEOLEN = 4;
            constexpr uint32 TYPE_POLKELT = 5;
            constexpr uint32 TYPE_RAVENIAN = 6;
            constexpr uint32 TYPE_ALEXEI_BAROV = 7;
            constexpr uint32 TYPE_ILLUCIA_BAROV = 8;
            constexpr uint32 TYPE_GANDLING = 9;
            constexpr uint32 GO_VIEWING_ROOM_DOOR = 175167;
            constexpr float SCHOLO_VIEW_DOOR_X = 174.4f;
            constexpr float SCHOLO_VIEW_DOOR_Y = 77.9f;
            constexpr float SCHOLO_VIEW_DOOR_Z = 104.8f;
            constexpr float SCHOLO_GANDLING_X = 180.7f;
            constexpr float SCHOLO_GANDLING_Y = -5.4f;
            constexpr float SCHOLO_GANDLING_Z = 75.5f;

            if (GameObject* door = FindNearestLockOpenableGameObject(ai, bot, { GO_VIEWING_ROOM_DOOR }, 60.0f))
                return MakeGoTarget(door, 10);

            if (IsLeaderOrSolo(ai, bot) && inst && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                if (inst->GetData(TYPE_RATTLEGORE) == ENC_DONE &&
                    HasClosedGameObjectNearby(bot, GO_VIEWING_ROOM_DOOR, 120.0f) &&
                    !bot->IsWithinDist3d(SCHOLO_VIEW_DOOR_X, SCHOLO_VIEW_DOOR_Y, SCHOLO_VIEW_DOOR_Z, 12.0f))
                {
                    return MakeMoveTarget(SCHOLO_VIEW_DOOR_X, SCHOLO_VIEW_DOOR_Y, SCHOLO_VIEW_DOOR_Z, 2);
                }

                bool const allSixDone =
                    inst->GetData(TYPE_MALICIA) == ENC_DONE &&
                    inst->GetData(TYPE_THEOLEN) == ENC_DONE &&
                    inst->GetData(TYPE_POLKELT) == ENC_DONE &&
                    inst->GetData(TYPE_RAVENIAN) == ENC_DONE &&
                    inst->GetData(TYPE_ALEXEI_BAROV) == ENC_DONE &&
                    inst->GetData(TYPE_ILLUCIA_BAROV) == ENC_DONE;
                if (allSixDone && inst->GetData(TYPE_GANDLING) != ENC_DONE &&
                    !bot->IsWithinDist3d(SCHOLO_GANDLING_X, SCHOLO_GANDLING_Y, SCHOLO_GANDLING_Z, 15.0f))
                {
                    return MakeMoveTarget(SCHOLO_GANDLING_X, SCHOLO_GANDLING_Y, SCHOLO_GANDLING_Z, 2);
                }
            }

            return {};
        }
        case MAP_STRATHOLME:
        {
            constexpr uint32 TYPE_BARONESS = 1;
            constexpr uint32 TYPE_NERUB = 2;
            constexpr uint32 TYPE_PALLID = 3;
            constexpr uint32 TYPE_RAMSTEIN = 4;
            constexpr uint32 TYPE_BLACK_GUARDS = 8;
            constexpr uint32 TYPE_POSTMASTER = 9;
            constexpr uint32 NPC_THUZADIN_ACOLYTE = 10399;
            constexpr uint32 GO_GAUNTLET_GATE1 = 175357;
            constexpr uint32 GO_SERVICE_ENTRANCE = 175368;
            constexpr uint32 GO_LOCKED_GATE_1 = 175352;
            constexpr uint32 GO_LOCKED_GATE_2 = 175353;
            constexpr uint32 GO_LOCKED_GATE_3 = 175356;
            constexpr uint32 GO_BASTION_DOOR_1 = 175967;
            constexpr uint32 GO_BASTION_DOOR_2 = 175968;
            constexpr uint32 GO_FESTIVAL_GATE = 176194;
            constexpr uint32 GO_POSTBOX_MARKET_ROW = 176346;
            constexpr uint32 GO_POSTBOX_CRUSADERS = 176349;
            constexpr uint32 GO_POSTBOX_FESTIVAL = 176350;
            constexpr uint32 GO_POSTBOX_ELDERS = 176351;
            constexpr uint32 GO_POSTBOX_KINGS = 176352;
            constexpr uint32 GO_POSTBOX_FRAS = 176353;
            constexpr float STRAT_SLAUGHTER_X = 4033.0f;
            constexpr float STRAT_SLAUGHTER_Y = -3431.0f;
            constexpr float STRAT_SLAUGHTER_Z = 119.1f;

            if (GameObject* gate = FindNearestLockOpenableGameObject(ai, bot,
                { GO_SERVICE_ENTRANCE, GO_GAUNTLET_GATE1, GO_LOCKED_GATE_1, GO_LOCKED_GATE_2, GO_LOCKED_GATE_3, GO_BASTION_DOOR_1, GO_BASTION_DOOR_2, GO_FESTIVAL_GATE },
                55.0f))
                return MakeGoTarget(gate, 10);

            if (IsLeaderOrSolo(ai, bot) && inst && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                // After killing a Ziggurat boss (DONE but not yet SPECIAL), move inside the opened Ziggurat to clear its 5 Thuzadin Acolytes.
                if (inst->GetData(TYPE_BARONESS) == ENC_DONE ||
                    inst->GetData(TYPE_NERUB) == ENC_DONE ||
                    inst->GetData(TYPE_PALLID) == ENC_DONE)
                {
                    Creature* nearestAcolyte = nullptr;
                    float bestDist = 100.0f;
                    for (Creature* acolyte : FindCreaturesByEntry(bot, NPC_THUZADIN_ACOLYTE, 100.0f, true))
                    {
                        if (acolyte->GetPositionZ() > 165.0f) // skip hidden announcer acolyte above map
                            continue;
                        float const d = bot->GetDistance(acolyte, true, DIST_CALC_NONE);
                        if (!nearestAcolyte || d < bestDist)
                        {
                            nearestAcolyte = acolyte;
                            bestDist = d;
                        }
                    }
                    if (nearestAcolyte && bestDist > 12.0f)
                        return MakeMoveTarget(nearestAcolyte->GetPositionX(), nearestAcolyte->GetPositionY(), nearestAcolyte->GetPositionZ(), 2);
                }

                // Hold in Slaughter Square through Abomination waves, Ramstein, Mindless Undead, and the 60s Black Guards wave.
                uint32 const ramstein = inst->GetData(TYPE_RAMSTEIN);
                if ((ramstein == ENC_IN_PROGRESS || ramstein == ENC_SPECIAL ||
                    (ramstein == ENC_DONE && inst->GetData(TYPE_BLACK_GUARDS) != ENC_DONE)) &&
                    bot->IsWithinDist3d(STRAT_SLAUGHTER_X, STRAT_SLAUGHTER_Y, STRAT_SLAUGHTER_Z, 120.0f))
                {
                    if (!bot->IsWithinDist3d(STRAT_SLAUGHTER_X, STRAT_SLAUGHTER_Y, STRAT_SLAUGHTER_Z, 20.0f))
                        return MakeMoveTarget(STRAT_SLAUGHTER_X, STRAT_SLAUGHTER_Y, STRAT_SLAUGHTER_Z, 2);

                    return MakeHoldTarget();
                }
            }

            if (!inst || inst->GetData(TYPE_POSTMASTER) != ENC_DONE)
            {
                if (!HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (GameObject* postbox = FindNearestLockOpenableGameObject(ai, bot,
                        { GO_POSTBOX_MARKET_ROW, GO_POSTBOX_CRUSADERS, GO_POSTBOX_FESTIVAL, GO_POSTBOX_ELDERS, GO_POSTBOX_KINGS, GO_POSTBOX_FRAS },
                        CLASSIC_PROGRESS_SCAN_RANGE))
                    {
                        return MakeGoTarget(postbox, 10);
                    }
                }
            }

            return {};
        }
        case MAP_DIRE_MAUL:
        {
            constexpr uint32 TYPE_ZEVRIM = 1;
            constexpr uint32 TYPE_IRONBARK = 2;
            constexpr uint32 NPC_IRONBARK_REDEEMED = 14241;
            constexpr uint32 GO_CONSERVATORY_DOOR = 176907;
            constexpr uint32 GO_GORDOK_INNER_DOOR = 177217;
            constexpr uint32 GO_GORDOK_COURTYARD_DOOR = 177219;
            constexpr uint32 GO_WARPWOOD_DOOR = 177221;
            constexpr uint32 GO_NORTH_LIBRARY_DOOR = 179549;
            constexpr uint32 GO_WEST_LIBRARY_DOOR = 179550;
            constexpr float DM_IRONBARK_X = -72.2f;
            constexpr float DM_IRONBARK_Y = -283.3f;
            constexpr float DM_IRONBARK_Z = -57.7f;

            if (GameObject* door = FindNearestLockOpenableGameObject(ai, bot,
                { GO_WEST_LIBRARY_DOOR, GO_NORTH_LIBRARY_DOOR, GO_GORDOK_COURTYARD_DOOR, GO_GORDOK_INNER_DOOR, GO_WARPWOOD_DOOR },
                55.0f))
                return MakeGoTarget(door, 10);

            if (IsLeaderOrSolo(ai, bot) && bot->GetPositionY() < -100.0f &&
                inst && inst->GetData(TYPE_ZEVRIM) == ENC_DONE && inst->GetData(TYPE_IRONBARK) != ENC_DONE)
            {
                if (!HasAliveHostileWithinRange(ai, bot, 25.0f))
                {
                    if (Creature* ironbark = FindNearestProgressNpc(ai, bot, { NPC_IRONBARK_REDEEMED }, 55.0f, true))
                        return MakeCreatureTarget(ironbark, 15);

                    CreatureList ironbarks = FindCreaturesByEntry(bot, NPC_IRONBARK_REDEEMED, 200.0f, true);
                    if (!ironbarks.empty())
                    {
                        Creature* ironbark = ironbarks.front();
                        if (!bot->IsWithinDistInMap(ironbark, 12.0f))
                            return MakeMoveTarget(ironbark->GetPositionX(), ironbark->GetPositionY(), ironbark->GetPositionZ(), 2);

                        return MakeHoldTarget();
                    }

                    if (HasClosedGameObjectNearby(bot, GO_CONSERVATORY_DOOR, 200.0f) &&
                        bot->IsWithinDist3d(DM_IRONBARK_X, DM_IRONBARK_Y, DM_IRONBARK_Z, 200.0f) &&
                        !bot->IsWithinDist3d(DM_IRONBARK_X, DM_IRONBARK_Y, DM_IRONBARK_Z, 15.0f))
                    {
                        return MakeMoveTarget(DM_IRONBARK_X, DM_IRONBARK_Y, DM_IRONBARK_Z, 2);
                    }
                }
            }

            return {};
        }
        case MAP_ZUL_GURUB:
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !inst)
                return {};

            constexpr uint32 TYPE_ARLOKK = 4;
            constexpr uint32 TYPE_MANDOKIR = 6;
            constexpr uint32 NPC_VILEBRANCH_SPEAKER = 11391;
            constexpr uint32 NPC_ARLOKK = 14515;
            constexpr uint32 GO_GONG_OF_BETHEKK = 180526;

            if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                if (inst->GetData(TYPE_ARLOKK) != ENC_DONE)
                {
                    if (FindCreaturesByEntry(bot, NPC_ARLOKK, 120.0f, true).empty())
                    {
                        if (GameObject* gong = FindNearestProgressGameObject(bot, { GO_GONG_OF_BETHEKK }, 80.0f))
                            return MakeGoTarget(gong, 15);
                    }
                }

                if (inst->GetData(TYPE_MANDOKIR) != ENC_DONE)
                {
                    CreatureList speakers = FindCreaturesByEntry(bot, NPC_VILEBRANCH_SPEAKER, 80.0f, true);
                    if (!speakers.empty())
                    {
                        Creature* speaker = speakers.front();
                        if (!bot->IsWithinDistInMap(speaker, 12.0f))
                            return MakeMoveTarget(speaker->GetPositionX(), speaker->GetPositionY(), speaker->GetPositionZ(), 2);
                    }
                }
            }

            return {};
        }
        case MAP_BLACKWING_LAIR:
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !inst)
                return {};

            constexpr uint32 TYPE_RAZORGORE = 0;
            constexpr uint32 TYPE_VAELASTRASZ = 1;
            constexpr uint32 TYPE_FIREMAW = 3;
            constexpr uint32 TYPE_EBONROC = 4;
            constexpr uint32 TYPE_FLAMEGOR = 5;
            constexpr uint32 TYPE_CHROMAGGUS = 6;
            constexpr uint32 TYPE_NEFARIAN = 7;
            constexpr uint32 NPC_VAELASTRASZ = 13020;
            constexpr uint32 NPC_VICTOR_NEFARIUS = 10162;
            constexpr uint32 GO_CHROMAGGUS_LEVER = 179148;
            constexpr uint32 AREATRIGGER_VAEL_INTRO = 3626;
            constexpr float BWL_VAEL_X = -7483.79f;
            constexpr float BWL_VAEL_Y = -1015.99f;
            constexpr float BWL_VAEL_Z = 408.65f;
            constexpr float BWL_LEVER_X = -7510.98f;
            constexpr float BWL_LEVER_Y = -1094.69f;
            constexpr float BWL_LEVER_Z = 476.55f;
            constexpr float BWL_NEFARIUS_X = -7588.27f;
            constexpr float BWL_NEFARIUS_Y = -1261.92f;
            constexpr float BWL_NEFARIUS_Z = 482.03f;

            if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                if (inst->GetData(TYPE_RAZORGORE) == ENC_DONE && inst->GetData(TYPE_VAELASTRASZ) != ENC_DONE)
                {
                    CreatureList vaels = FindCreaturesByEntry(bot, NPC_VAELASTRASZ, 80.0f, true);
                    for (Creature* vael : vaels)
                    {
                        if (sServerFacade.IsHostileTo(vael, bot) || vael->IsInCombat())
                            continue;

                        if (vael->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
                        {
                            if (!IsVaelGossipOnCooldown(map->GetInstanceId(), time(nullptr)))
                                return MakeCreatureTarget(vael, CLASSIC_VAEL_GOSSIP_COOLDOWN_SEC);

                            if (bot->IsWithinDistInMap(vael, 65.0f))
                                return MakeHoldTarget();

                            continue;
                        }

                        if (bot->IsWithinDistInMap(vael, 65.0f))
                            return MakeHoldTarget();
                    }

                    if (AreaTriggerEntry const* atVael = sAreaTriggerStore.LookupEntry(AREATRIGGER_VAEL_INTRO))
                    {
                        if (atVael->mapid == mapId &&
                            bot->IsWithinDist3d(atVael->x, atVael->y, atVael->z, 80.0f) &&
                            !bot->IsWithinDist3d(BWL_VAEL_X, BWL_VAEL_Y, BWL_VAEL_Z, 20.0f))
                            return MakeMoveTarget(BWL_VAEL_X, BWL_VAEL_Y, BWL_VAEL_Z, 2);
                    }
                }

                if (inst->GetData(TYPE_FIREMAW) == ENC_DONE &&
                    inst->GetData(TYPE_EBONROC) == ENC_DONE &&
                    inst->GetData(TYPE_FLAMEGOR) == ENC_DONE &&
                    inst->GetData(TYPE_CHROMAGGUS) != ENC_DONE)
                {
                    if (GameObject* lever = FindNearestProgressGameObject(bot, { GO_CHROMAGGUS_LEVER }, 80.0f))
                        return MakeGoTarget(lever, 10);

                    if (HasClosedGameObjectNearby(bot, GO_CHROMAGGUS_LEVER, 120.0f) &&
                        bot->IsWithinDist3d(BWL_LEVER_X, BWL_LEVER_Y, BWL_LEVER_Z, 120.0f) &&
                        !bot->IsWithinDist3d(BWL_LEVER_X, BWL_LEVER_Y, BWL_LEVER_Z, 8.0f))
                        return MakeMoveTarget(BWL_LEVER_X, BWL_LEVER_Y, BWL_LEVER_Z, 2);
                }

                if (inst->GetData(TYPE_CHROMAGGUS) == ENC_DONE && inst->GetData(TYPE_NEFARIAN) != ENC_DONE)
                {
                    if (inst->GetData(TYPE_NEFARIAN) == ENC_IN_PROGRESS &&
                        bot->IsWithinDist3d(BWL_NEFARIUS_X, BWL_NEFARIUS_Y, BWL_NEFARIUS_Z, 150.0f))
                        return MakeHoldTarget();

                    if (inst->GetData(TYPE_NEFARIAN) == ENC_NOT_STARTED)
                    {
                        CreatureList nefs = FindCreaturesByEntry(bot, NPC_VICTOR_NEFARIUS, 80.0f, true);
                        for (Creature* nef : nefs)
                        {
                            if (nef->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
                                return MakeCreatureTarget(nef, 15);
                        }
                    }
                }
            }

            return {};
        }
        case MAP_NAXXRAMAS:
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !inst)
                return {};

            constexpr uint32 TYPE_MAEXXNA = 2;
            constexpr uint32 TYPE_LOATHEB = 5;
            constexpr uint32 TYPE_FOUR_HORSEMEN = 8;
            constexpr uint32 TYPE_THADDIUS = 12;
            constexpr uint32 TYPE_SAPPHIRON = 13;
            constexpr uint32 TYPE_KELTHUZAD = 14;
            constexpr uint32 GO_SAPPHIRON_BIRTH = 181356;
            constexpr uint32 NPC_SAPPHIRON = 15989;
            constexpr uint32 NPC_KELTHUZAD = 15990;
            constexpr uint32 AREATRIGGER_KELTHUZAD = 4112;
            constexpr float SAPPH_X = 3522.6f;
            constexpr float SAPPH_Y = -5236.8f;
            constexpr float SAPPH_Z = 137.6f;
            constexpr float KT_AT_X = 3716.4f;
            constexpr float KT_AT_Y = -5106.5f;
            constexpr float KT_AT_Z = 141.3f;

            if (IsLeaderOrSolo(ai, bot) && !HasAliveHostileWithinRange(ai, bot, 25.0f))
            {
                bool const allWingsDone =
                    inst->GetData(TYPE_MAEXXNA) == ENC_DONE &&
                    inst->GetData(TYPE_LOATHEB) == ENC_DONE &&
                    inst->GetData(TYPE_FOUR_HORSEMEN) == ENC_DONE &&
                    inst->GetData(TYPE_THADDIUS) == ENC_DONE;

                if (allWingsDone && inst->GetData(TYPE_SAPPHIRON) == ENC_NOT_STARTED)
                {
                    if (FindCreaturesByEntry(bot, NPC_SAPPHIRON, 150.0f, true).empty())
                    {
                        if (GameObject* sapphBirth = FindNearestProgressGameObject(bot, { GO_SAPPHIRON_BIRTH }, 140.0f))
                            return MakeGoTarget(sapphBirth, 15);

                        if (bot->IsWithinDist3d(SAPPH_X, SAPPH_Y, SAPPH_Z, 160.0f) &&
                            !bot->IsWithinDist3d(SAPPH_X, SAPPH_Y, SAPPH_Z, 20.0f))
                            return MakeMoveTarget(SAPPH_X, SAPPH_Y, SAPPH_Z, 2);
                    }
                }

                if (inst->GetData(TYPE_SAPPHIRON) == ENC_SPECIAL &&
                    bot->IsWithinDist3d(SAPPH_X, SAPPH_Y, SAPPH_Z, 160.0f) &&
                    FindCreaturesByEntry(bot, NPC_SAPPHIRON, 160.0f, true).empty())
                {
                    return MakeHoldTarget();
                }

                if (inst->GetData(TYPE_SAPPHIRON) == ENC_DONE &&
                    (inst->GetData(TYPE_KELTHUZAD) == ENC_NOT_STARTED || inst->GetData(TYPE_KELTHUZAD) == ENC_FAIL))
                {
                    if (AreaTriggerEntry const* atKt = sAreaTriggerStore.LookupEntry(AREATRIGGER_KELTHUZAD))
                    {
                        if (atKt->mapid == mapId && bot->IsWithinDist3d(KT_AT_X, KT_AT_Y, KT_AT_Z, 160.0f))
                            return MakeAreaTriggerTarget(AREATRIGGER_KELTHUZAD, KT_AT_X, KT_AT_Y, KT_AT_Z, 15);
                    }
                    else if (bot->IsWithinDist3d(KT_AT_X, KT_AT_Y, KT_AT_Z, 160.0f) &&
                             !bot->IsWithinDist3d(KT_AT_X, KT_AT_Y, KT_AT_Z, 8.0f))
                    {
                        return MakeMoveTarget(KT_AT_X, KT_AT_Y, KT_AT_Z, 2);
                    }
                }

                if (inst->GetData(TYPE_KELTHUZAD) == ENC_IN_PROGRESS &&
                    bot->IsWithinDist3d(KT_AT_X, KT_AT_Y, KT_AT_Z, 80.0f))
                {
                    CreatureList kts = FindCreaturesByEntry(bot, NPC_KELTHUZAD, 120.0f, true);
                    for (Creature* kt : kts)
                    {
                        if (kt && kt->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
                            return MakeHoldTarget();
                    }
                }
            }

            return {};
        }
        default:
            return {};
    }
}

bool ClassicDungeonProgressTrigger::IsActive()
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->InBattleGround() || !bot->IsAlive() || bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return false;

    Map* map = bot->GetMap();
    if (!map)
        return false;

    if (!map->IsDungeon())
    {
        if (!FindOverworldLockedDoorSpot(bot))
            return false;
    }
    else if (!IsSupportedClassicDungeonMap(map->GetId()))
    {
        return false;
    }

    time_t const now = time(nullptr);
    if (nextIdleScanTime > now)
        return false;

    ClassicDungeonProgressTarget const target = ClassicDungeonProgressAction::FindProgressTarget(ai);
    if (!target.IsValid())
    {
        nextIdleScanTime = now + 5;
        return false;
    }

    nextIdleScanTime = 0;
    return true;
}

bool ClassicDungeonProgressAction::isUseful()
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->InBattleGround() || !bot->IsAlive() || bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return false;

    Map* map = bot->GetMap();
    if (!map)
        return false;

    if (!map->IsDungeon())
    {
        if (!FindOverworldLockedDoorSpot(bot))
            return false;
    }
    else if (!IsSupportedClassicDungeonMap(map->GetId()))
    {
        return false;
    }

    return AI_VALUE2(time_t, "manual time", "classic dungeon progress") <= time(nullptr);
}

bool ClassicDungeonProgressAction::Execute(Event& event)
{
    ClassicDungeonProgressTarget const target = FindProgressTarget(ai);
    if (!target.IsValid())
        return false;

    if (target.holdInPlace)
    {
        if (bot->IsMoving())
            bot->StopMoving();

        SetDuration(1500);
        return true;
    }

    if (target.moveOnly)
    {
        if (bot->IsWithinDist3d(target.x, target.y, target.z, 8.0f))
        {
            if (bot->IsMoving())
                bot->StopMoving();

            SetDuration(1000);
            return true;
        }

        if (!MoveTo(bot->GetMapId(), target.x, target.y, target.z))
        {
            SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 5);
            return false;
        }
        return true;
    }

    if (target.areaTriggerId)
    {
        AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(target.areaTriggerId);
        if (!atEntry)
            return false;

        if (!IsPointInAreaTriggerZone(atEntry, bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), 0.0f))
        {
            if (!MoveTo(bot->GetMapId(), target.x, target.y, target.z))
            {
                SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
                return false;
            }
            return true;
        }

        if (bot->IsMoving())
            bot->StopMoving();

        WorldPacket pkt(CMSG_AREATRIGGER, 4);
        pkt << target.areaTriggerId;
        pkt.rpos(0);
        bot->GetSession()->HandleAreaTriggerOpcode(pkt);

        SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + static_cast<time_t>(target.cooldownSeconds));
        return true;
    }

    if (target.go)
    {
        GameObject* go = target.go;
        Item* keyItem = FindKeyItemForLock(bot, go);
        float const interactDist = keyItem ? std::min(go->GetInteractionDistance(), 4.0f) : go->GetInteractionDistance();
        if (!go->IsWithinDistInMap(bot, interactDist))
        {
            if (!MoveTo(go->GetMapId(), go->GetPositionX(), go->GetPositionY(), go->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
                return false;
            }
            return true;
        }

        if (bot->IsMoving())
            bot->StopMoving();

        bot->GetMotionMaster()->Clear(false, true);
        bot->GetMotionMaster()->MoveIdle();

        if (bot->IsMounted())
            ai->Unmount();

        if (keyItem)
        {
            if (!bot->IsInCombat() && bot->IsShapeShifted())
                bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

            SpellEntry const* itemSpell = FindOpenLockItemSpell(bot, keyItem);
            uint32 const castTimeMs = itemSpell ? GetSpellCastTime(itemSpell, bot) : 0;

            sServerFacade.SetFacingTo(bot, go);
            ai->ImbueItem(keyItem, TARGET_FLAG_GAMEOBJECT, go->GetObjectGuid());
            SetDuration(std::max<uint32>(sPlayerbotAIConfig.globalCoolDown, castTimeMs + 750));
        }
        else if (SpellEntry const* lockSpell = FindOpenSpellForProgressObject(bot, go))
        {
            if (!bot->IsInCombat() && bot->IsShapeShifted())
                bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

            uint32 const castTimeMs = GetSpellCastTime(lockSpell, bot);
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (!ai->CastSpell(lockSpell->Id, go, nullptr, true, &spellDuration))
            {
                SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
                return false;
            }
            SetDuration(std::max<uint32>(spellDuration, castTimeMs + 500));
        }
        else if (LockRequiresKeyOrSkill(go))
        {
            SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
            return false;
        }
        else
        {
            if (!bot->IsInCombat() && bot->IsShapeShifted())
                bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

            sServerFacade.SetFacingTo(bot, go);
            std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_GAMEOBJ_USE));
            *packet << go->GetObjectGuid();
            bot->GetSession()->QueuePacket(std::move(packet));
            SetDuration(go->GetGoType() == GAMEOBJECT_TYPE_SUMMONING_RITUAL ? 2000 : sPlayerbotAIConfig.globalCoolDown);
        }

        SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + static_cast<time_t>(target.cooldownSeconds));
        return true;
    }

    if (target.creature)
    {
        Creature* creature = target.creature;
        if (!creature->IsWithinDistInMap(bot, INTERACTION_DISTANCE))
        {
            if (!MoveTo(creature->GetMapId(), creature->GetPositionX(), creature->GetPositionY(), creature->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
                return false;
            }
            return true;
        }

        if (bot->IsMoving())
            bot->StopMoving();

        if (bot->IsMounted())
            ai->Unmount();

        if (!bot->IsInCombat() && bot->IsShapeShifted())
            bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

        sServerFacade.SetFacingTo(bot, creature);

        if (bot->GetPlayerMenu())
            bot->GetPlayerMenu()->ClearMenus();

        WorldPacket helloPkt;
        helloPkt << creature->GetObjectGuid();
        bot->GetSession()->HandleGossipHelloOpcode(helloPkt);

        for (uint32 step = 0; step < 4; ++step)
        {
            if (!bot->GetPlayerMenu() || bot->GetPlayerMenu()->GetGossipMenu().MenuItemCount() == 0)
                break;

            WorldPacket selectPkt;
            std::string code;
            selectPkt << creature->GetObjectGuid();
#ifdef MANGOSBOT_ZERO
            selectPkt << uint32(0);
#else
            selectPkt << bot->GetPlayerMenu()->GetGossipMenu().GetMenuId() << uint32(0);
#endif
            selectPkt << code;
            bot->GetSession()->HandleGossipSelectOptionOpcode(selectPkt);
        }

        if (bot->GetPlayerMenu())
            bot->GetPlayerMenu()->ClearMenus();

        time_t const now = time(nullptr);
        if (creature->GetEntry() == 13020 && bot->GetMap())
            RecordVaelGossipCooldown(bot->GetMap()->GetInstanceId(), now + static_cast<time_t>(target.cooldownSeconds));

        SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", now + static_cast<time_t>(target.cooldownSeconds));
        return true;
    }

    return false;
}

ClassicDungeonCombatTarget ClassicDungeonCombatAction::FindCombatTarget(PlayerbotAI* ai)
{
    if (!ai)
        return {};

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->InBattleGround() || !bot->IsAlive() || !bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return {};

    Map* map = bot->GetMap();
    if (!map || !map->IsDungeon())
        return {};

    uint32 const mapId = map->GetId();
    if (!IsSupportedClassicCombatDungeonMap(mapId))
        return {};

    InstanceData* inst = map->GetInstanceData();
    if (!inst)
        return {};

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return {};

    if (AI_VALUE2(time_t, "manual time", "classic dungeon combat") > time(nullptr))
        return {};

    switch (mapId)
    {
        case MAP_GNOMEREGAN:
        {
            constexpr uint32 TYPE_THERMAPLUGG = 2;
            static constexpr uint32 GNOME_FACES[6]   = { 142211, 142210, 142209, 142208, 142213, 142212 };
            static constexpr uint32 GNOME_BUTTONS[6] = { 142214, 142215, 142216, 142217, 142218, 142219 };
            constexpr float BUTTON_SCAN_RANGE = 45.0f;
            constexpr float FACE_SCAN_RANGE = 65.0f;

            if (inst->GetData(TYPE_THERMAPLUGG) != ENC_IN_PROGRESS)
                return {};

            if (PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot) || bot->IsShapeShifted())
                return {};

            GameObject* bestButton = nullptr;
            float bestDist = BUTTON_SCAN_RANGE;

            for (uint8 i = 0; i < 6; ++i)
            {
                bool faceActive = false;
                for (GameObject* face : FindGameObjectsByEntry(bot, GNOME_FACES[i], FACE_SCAN_RANGE))
                {
                    if (face->GetGoState() == GO_STATE_ACTIVE)
                    {
                        faceActive = true;
                        break;
                    }
                }

                if (!faceActive)
                    continue;

                for (GameObject* button : FindGameObjectsByEntry(bot, GNOME_BUTTONS[i], BUTTON_SCAN_RANGE))
                {
                    if (!IsUsableProgressGameObject(bot, button))
                        continue;

                    float const dist = bot->GetDistance(button, true, DIST_CALC_NONE);
                    if (!bestButton || dist < bestDist)
                    {
                        bestButton = button;
                        bestDist = dist;
                    }
                }
            }

            if (bestButton)
                return { bestButton, nullptr, 6 };

            return {};
        }
        case MAP_SUNKEN_TEMPLE:
        {
            constexpr uint32 TYPE_AVATAR = 4;
            static constexpr uint32 ETERNAL_FLAMES[4] = { 148418, 148419, 148420, 148421 };
            constexpr float FLAME_SCAN_RANGE = 90.0f;

            if (inst->GetData(TYPE_AVATAR) != ENC_IN_PROGRESS)
                return {};

            if (PlayerbotAI::IsTank(bot) || IsBearForm(bot))
                return {};

            GameObject* bestFlame = nullptr;
            float bestDist = FLAME_SCAN_RANGE;

            for (uint32 flameEntry : ETERNAL_FLAMES)
            {
                for (GameObject* flame : FindGameObjectsByEntry(bot, flameEntry, FLAME_SCAN_RANGE))
                {
                    if (!IsUsableProgressGameObject(bot, flame))
                        continue;

                    if (!FindKeyItemForLock(bot, flame))
                        continue;

                    float const dist = bot->GetDistance(flame, true, DIST_CALC_NONE);
                    if (!bestFlame || dist < bestDist)
                    {
                        bestFlame = flame;
                        bestDist = dist;
                    }
                }
            }

            if (bestFlame)
                return { bestFlame, nullptr, 6 };

            return {};
        }
        case MAP_BLACKROCK_DEPTHS:
        {
            constexpr uint32 TYPE_LYCEUM = 5;
            constexpr uint32 GO_SHADOWFORGE_BRAZIER_1 = 174744;
            constexpr uint32 GO_SHADOWFORGE_BRAZIER_2 = 174745;
            constexpr float BRAZIER_COMBAT_SCAN_RANGE = 65.0f;

            if (inst->GetData(TYPE_LYCEUM) == ENC_DONE)
                return {};

            if (PlayerbotAI::IsTank(bot) || IsBearForm(bot))
                return {};

            GameObject* bestBrazier = nullptr;
            float bestDist = BRAZIER_COMBAT_SCAN_RANGE;
            for (uint32 brazierEntry : { GO_SHADOWFORGE_BRAZIER_1, GO_SHADOWFORGE_BRAZIER_2 })
            {
                for (GameObject* brazier : FindGameObjectsByEntry(bot, brazierEntry, BRAZIER_COMBAT_SCAN_RANGE))
                {
                    if (!IsUsableProgressGameObject(bot, brazier))
                        continue;

                    if (!FindKeyItemForLock(bot, brazier))
                        continue;

                    float const dist = bot->GetDistance(brazier, true, DIST_CALC_NONE);
                    if (!bestBrazier || dist < bestDist)
                    {
                        bestBrazier = brazier;
                        bestDist = dist;
                    }
                }
            }

            if (bestBrazier)
                return { bestBrazier, nullptr, 6 };

            return {};
        }
        case MAP_SCHOLOMANCE:
        {
            constexpr uint32 TYPE_GANDLING = 9;
            constexpr uint32 NPC_DARKMASTER_GANDLING = 1853;
            constexpr uint32 NPC_RISEN_GUARDIAN = 11598;
            constexpr float ROOM_ADD_RANGE = 25.0f;
            constexpr float GANDLING_DIST_THRESHOLD = 35.0f;

            if (inst->GetData(TYPE_GANDLING) != ENC_IN_PROGRESS)
                return {};

            Creature* nearestGuardian = nullptr;
            float bestDist = ROOM_ADD_RANGE;
            for (Creature* guardian : FindCreaturesByEntry(bot, NPC_RISEN_GUARDIAN, ROOM_ADD_RANGE, true))
            {
                if (!bot->CanAttack(guardian))
                    continue;

                if (std::fabs(bot->GetPositionZ() - guardian->GetPositionZ()) > 8.0f)
                    continue;

                if (!sServerFacade.IsWithinLOSInMap(bot, guardian))
                    continue;

                float const dist = bot->GetDistance(guardian, true, DIST_CALC_NONE);
                if (!nearestGuardian || dist < bestDist)
                {
                    nearestGuardian = guardian;
                    bestDist = dist;
                }
            }

            if (!nearestGuardian)
                return {};

            Creature* gandling = nullptr;
            for (Creature* boss : FindCreaturesByEntry(bot, NPC_DARKMASTER_GANDLING, 45.0f, true))
            {
                gandling = boss;
                break;
            }

            bool const sealedRoomGateClosed = HasClosedAnyGameObjectNearby(bot, { 177371, 177372, 177373, 177375, 177376, 177377 }, ROOM_ADD_RANGE);
            bool const inSealedRoom = !gandling ||
                !gandling->IsWithinDistInMap(bot, GANDLING_DIST_THRESHOLD) ||
                !sServerFacade.IsWithinLOSInMap(bot, gandling) ||
                (sealedRoomGateClosed && bot->GetDistance(nearestGuardian, true, DIST_CALC_NONE) < bot->GetDistance(gandling, true, DIST_CALC_NONE));

            if (!inSealedRoom)
                return {};

            Unit* currentTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (currentTarget &&
                currentTarget->GetEntry() == NPC_RISEN_GUARDIAN &&
                currentTarget->IsAlive() &&
                currentTarget->IsWithinDistInMap(bot, ROOM_ADD_RANGE))
            {
                return {};
            }

            return { nullptr, nearestGuardian, 2 };
        }
        default:
            return {};
    }
}

bool ClassicDungeonCombatTrigger::IsActive()
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->InBattleGround() || !bot->IsAlive() || !bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return false;

    Map* map = bot->GetMap();
    if (!map || !map->IsDungeon() || !IsSupportedClassicCombatDungeonMap(map->GetId()))
        return false;

    InstanceData* inst = map->GetInstanceData();
    if (!inst)
        return false;

    // Fast O(1) encounter state check so normal trash combat on these maps incurs near-zero scan overhead.
    switch (map->GetId())
    {
        case MAP_GNOMEREGAN:
            if (inst->GetData(2) != ENC_IN_PROGRESS)
                return false;
            break;
        case MAP_SUNKEN_TEMPLE:
            if (inst->GetData(4) != ENC_IN_PROGRESS)
                return false;
            break;
        case MAP_BLACKROCK_DEPTHS:
            if (inst->GetData(5) == ENC_DONE || !FindInventoryItemByEntry(bot, 11885 /*Shadowforge Torch*/))
                return false;
            break;
        case MAP_SCHOLOMANCE:
            if (inst->GetData(9) != ENC_IN_PROGRESS)
                return false;
            break;
        default:
            return false;
    }

    return ClassicDungeonCombatAction::FindCombatTarget(ai).IsValid();
}

bool ClassicDungeonCombatAction::isUseful()
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->InBattleGround() || !bot->IsAlive() || !bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return false;

    Map* map = bot->GetMap();
    if (!map || !map->IsDungeon() || !IsSupportedClassicCombatDungeonMap(map->GetId()))
        return false;

    return AI_VALUE2(time_t, "manual time", "classic dungeon combat") <= time(nullptr);
}

bool ClassicDungeonCombatAction::Execute(Event& event)
{
    ClassicDungeonCombatTarget const target = FindCombatTarget(ai);
    if (!target.IsValid())
        return false;

    if (target.attackTarget)
    {
        Creature* guardian = target.attackTarget;
        Unit* oldTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (oldTarget)
            SET_AI_VALUE(ObjectGuid, "old target", oldTarget->GetObjectGuid());

        ObjectGuid const guid = guardian->GetObjectGuid();
        bot->SetSelectionGuid(guid);
        SET_AI_VALUE(ObjectGuid, "current target", guid);
        sServerFacade.SetFacingTo(bot, guardian);

        SET_AI_VALUE2(time_t, "manual time", "classic dungeon combat", time(nullptr) + static_cast<time_t>(target.cooldownSeconds));
        return true;
    }

    if (target.go)
    {
        GameObject* go = target.go;
        if (!go->IsWithinDistInMap(bot, go->GetInteractionDistance()))
        {
            if (!MoveTo(go->GetMapId(), go->GetPositionX(), go->GetPositionY(), go->GetPositionZ()))
            {
                SET_AI_VALUE2(time_t, "manual time", "classic dungeon combat", time(nullptr) + 4);
                return false;
            }
            return true;
        }

        if (bot->IsMoving())
            bot->StopMoving();

        if (Item* keyItem = FindKeyItemForLock(bot, go))
        {
            if (bot->IsShapeShifted() && !PlayerbotAI::IsTank(bot) && !IsBearForm(bot))
                bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

            bot->GetMotionMaster()->Clear(false, true);
            bot->GetMotionMaster()->MoveIdle();

            SpellEntry const* itemSpell = FindOpenLockItemSpell(bot, keyItem);
            uint32 const castTimeMs = itemSpell ? GetSpellCastTime(itemSpell, bot) : 0;

            sServerFacade.SetFacingTo(bot, go);
            ai->ImbueItem(keyItem, TARGET_FLAG_GAMEOBJECT, go->GetObjectGuid());
            SetDuration(std::max<uint32>(sPlayerbotAIConfig.globalCoolDown, castTimeMs + 750));
        }
        else if (LockRequiresKeyOrSkill(go))
        {
            SET_AI_VALUE2(time_t, "manual time", "classic dungeon combat", time(nullptr) + 4);
            return false;
        }
        else
        {
            sServerFacade.SetFacingTo(bot, go);
            std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_GAMEOBJ_USE));
            *packet << go->GetObjectGuid();
            bot->GetSession()->QueuePacket(std::move(packet));
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
        }

        SET_AI_VALUE2(time_t, "manual time", "classic dungeon combat", time(nullptr) + static_cast<time_t>(target.cooldownSeconds));
        return true;
    }

    return false;
}

void DungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "classic dungeon combat",
        NextAction::array(0, new NextAction("classic dungeon combat", 55.0f), NULL)));

    // Add this combat triggers in case the bot gets summoned into the dungeon and goes straight into combat
    triggers.push_back(new TriggerNode(
        "enter onyxias lair",
        NextAction::array(0, new NextAction("enable onyxias lair strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter molten core",
        NextAction::array(0, new NextAction("enable molten core strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter blackwing lair",
        NextAction::array(0, new NextAction("enable blackwing lair strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter zulgurub",
        NextAction::array(0, new NextAction("enable zulgurub strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter ruins of ahnqiraj",
        NextAction::array(0, new NextAction("enable ruins of ahnqiraj strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter temple of ahnqiraj",
        NextAction::array(0, new NextAction("enable temple of ahnqiraj strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter karazhan",
        NextAction::array(0, new NextAction("enable karazhan strategy", 100.0f), NULL)));
    
    triggers.push_back(new TriggerNode(
        "enter mechanar",
        NextAction::array(0, new NextAction("enable mechanar strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter naxxramas",
        NextAction::array(0, new NextAction("enable naxxramas strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter scarlet monastery",
        NextAction::array(0, new NextAction("enable scarlet monastery strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode("enter ragefire chasm", NextAction::array(0, new NextAction("enable ragefire chasm strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter deadmines", NextAction::array(0, new NextAction("enable deadmines strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter wailing caverns", NextAction::array(0, new NextAction("enable wailing caverns strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter stockade", NextAction::array(0, new NextAction("enable stockade strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter razorfen kraul", NextAction::array(0, new NextAction("enable razorfen kraul strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter shadowfang keep", NextAction::array(0, new NextAction("enable shadowfang keep strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter blackfathom deeps", NextAction::array(0, new NextAction("enable blackfathom deeps strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter gnomeregan", NextAction::array(0, new NextAction("enable gnomeregan strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter razorfen downs", NextAction::array(0, new NextAction("enable razorfen downs strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter uldaman", NextAction::array(0, new NextAction("enable uldaman strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter zulfarrak", NextAction::array(0, new NextAction("enable zulfarrak strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter maraudon", NextAction::array(0, new NextAction("enable maraudon strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter sunken temple", NextAction::array(0, new NextAction("enable sunken temple strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter blackrock depths", NextAction::array(0, new NextAction("enable blackrock depths strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter blackrock spire", NextAction::array(0, new NextAction("enable blackrock spire strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter dire maul", NextAction::array(0, new NextAction("enable dire maul strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter scholomance", NextAction::array(0, new NextAction("enable scholomance strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter stratholme", NextAction::array(0, new NextAction("enable stratholme strategy", 100.0f), NULL)));
}

void DungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "classic dungeon progress",
        NextAction::array(0, new NextAction("classic dungeon progress", 22.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter onyxias lair",
        NextAction::array(0, new NextAction("enable onyxias lair strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave onyxias lair",
        NextAction::array(0, new NextAction("disable onyxias lair strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter molten core",
        NextAction::array(0, new NextAction("enable molten core strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave molten core",
        NextAction::array(0, new NextAction("disable molten core strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter blackwing lair",
        NextAction::array(0, new NextAction("enable blackwing lair strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave blackwing lair",
        NextAction::array(0, new NextAction("disable blackwing lair strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter zulgurub",
        NextAction::array(0, new NextAction("enable zulgurub strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave zulgurub",
        NextAction::array(0, new NextAction("disable zulgurub strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter ruins of ahnqiraj",
        NextAction::array(0, new NextAction("enable ruins of ahnqiraj strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave ruins of ahnqiraj",
        NextAction::array(0, new NextAction("disable ruins of ahnqiraj strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter temple of ahnqiraj",
        NextAction::array(0, new NextAction("enable temple of ahnqiraj strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave temple of ahnqiraj",
        NextAction::array(0, new NextAction("disable temple of ahnqiraj strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter karazhan",
        NextAction::array(0, new NextAction("enable karazhan strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave karazhan",
        NextAction::array(0, new NextAction("disable karazhan strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter mechanar",
        NextAction::array(0, new NextAction("enable mechanar strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave mechanar",
        NextAction::array(0, new NextAction("disable mechanar strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter naxxramas",
        NextAction::array(0, new NextAction("enable naxxramas strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave naxxramas",
        NextAction::array(0, new NextAction("disable naxxramas strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter scarlet monastery",
        NextAction::array(0, new NextAction("enable scarlet monastery strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "leave scarlet monastery",
        NextAction::array(0, new NextAction("disable scarlet monastery strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode("enter ragefire chasm", NextAction::array(0, new NextAction("enable ragefire chasm strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave ragefire chasm", NextAction::array(0, new NextAction("disable ragefire chasm strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter deadmines", NextAction::array(0, new NextAction("enable deadmines strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave deadmines", NextAction::array(0, new NextAction("disable deadmines strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter wailing caverns", NextAction::array(0, new NextAction("enable wailing caverns strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave wailing caverns", NextAction::array(0, new NextAction("disable wailing caverns strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter stockade", NextAction::array(0, new NextAction("enable stockade strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave stockade", NextAction::array(0, new NextAction("disable stockade strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter razorfen kraul", NextAction::array(0, new NextAction("enable razorfen kraul strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave razorfen kraul", NextAction::array(0, new NextAction("disable razorfen kraul strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter shadowfang keep", NextAction::array(0, new NextAction("enable shadowfang keep strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave shadowfang keep", NextAction::array(0, new NextAction("disable shadowfang keep strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter blackfathom deeps", NextAction::array(0, new NextAction("enable blackfathom deeps strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave blackfathom deeps", NextAction::array(0, new NextAction("disable blackfathom deeps strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter gnomeregan", NextAction::array(0, new NextAction("enable gnomeregan strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave gnomeregan", NextAction::array(0, new NextAction("disable gnomeregan strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter razorfen downs", NextAction::array(0, new NextAction("enable razorfen downs strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave razorfen downs", NextAction::array(0, new NextAction("disable razorfen downs strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter uldaman", NextAction::array(0, new NextAction("enable uldaman strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave uldaman", NextAction::array(0, new NextAction("disable uldaman strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter zulfarrak", NextAction::array(0, new NextAction("enable zulfarrak strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave zulfarrak", NextAction::array(0, new NextAction("disable zulfarrak strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter maraudon", NextAction::array(0, new NextAction("enable maraudon strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave maraudon", NextAction::array(0, new NextAction("disable maraudon strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter sunken temple", NextAction::array(0, new NextAction("enable sunken temple strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave sunken temple", NextAction::array(0, new NextAction("disable sunken temple strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter blackrock depths", NextAction::array(0, new NextAction("enable blackrock depths strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave blackrock depths", NextAction::array(0, new NextAction("disable blackrock depths strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter blackrock spire", NextAction::array(0, new NextAction("enable blackrock spire strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave blackrock spire", NextAction::array(0, new NextAction("disable blackrock spire strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter dire maul", NextAction::array(0, new NextAction("enable dire maul strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave dire maul", NextAction::array(0, new NextAction("disable dire maul strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter scholomance", NextAction::array(0, new NextAction("enable scholomance strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave scholomance", NextAction::array(0, new NextAction("disable scholomance strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("enter stratholme", NextAction::array(0, new NextAction("enable stratholme strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("leave stratholme", NextAction::array(0, new NextAction("disable stratholme strategy", 100.0f), NULL)));
}
