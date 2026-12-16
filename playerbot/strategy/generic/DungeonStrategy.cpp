
#include "playerbot/playerbot.h"
#include "DungeonStrategy.h"
#include "Entities/GossipDef.h"
#include "Maps/InstanceData.h"
#include "playerbot/ServerFacade.h"

using namespace ai;

namespace
{
    constexpr float CLASSIC_PROGRESS_SCAN_RANGE = 45.0f;

    enum ClassicDungeonMapId : uint32
    {
        MAP_SHADOWFANG_KEEP = 33,
        MAP_DEADMINES = 36,
        MAP_WAILING_CAVERNS = 43,
        MAP_BLACKFATHOM_DEEPS = 48,
        MAP_BLACKROCK_DEPTHS = 230,
    };

    enum ClassicProgressEncounterState : uint32
    {
        ENC_NOT_STARTED = 0,
        ENC_IN_PROGRESS = 1,
        ENC_FAIL = 2,
        ENC_DONE = 3,
        ENC_SPECIAL = 4,
    };

    bool IsSupportedClassicDungeonMap(uint32 mapId)
    {
        switch (mapId)
        {
            case MAP_SHADOWFANG_KEEP:
            case MAP_DEADMINES:
            case MAP_WAILING_CAVERNS:
            case MAP_BLACKFATHOM_DEEPS:
            case MAP_BLACKROCK_DEPTHS:
                return true;
            default:
                return false;
        }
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

    bool HasOpenLockItemSpell(Player const* bot, Item const* item)
    {
        if (!bot || !item)
            return false;

        ItemPrototype const* proto = item->GetProto();
        if (!proto)
            return false;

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
                    return true;
            }
        }

        return false;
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
        // so scan all lock cases here to allow skill-based lockpicking on key-or-pick doors.
        for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
        {
            if (lock->Type[i] != LOCK_KEY_SKILL)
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

    bool IsUsableProgressGameObject(Player* bot, GameObject* go)
    {
        if (!go || !sServerFacade.isSpawned(go))
            return false;

        if (go->GetGoState() != GO_STATE_READY)
            return false;

        if (go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_IN_USE | GO_FLAG_NO_INTERACT))
            return false;

        if (go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_LOCKED))
        {
            if (!go->GetGOInfo()->IsUsableInCombat() && bot->IsInCombat())
                return false;

            if (go->GetGOInfo()->CannotBeUsedUnderImmunity() && bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE))
                return false;

            return FindKeyItemForLock(bot, go) != nullptr || FindSkillSpellForLock(bot, go) != nullptr;
        }

        return go->CanUseNow(bot);
    }

    bool HasClosedGameObjectNearby(PlayerbotAI* ai, uint32 entry)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        for (ObjectGuid const& guid : AI_VALUE2(std::list<ObjectGuid>, "nearest game objects no los", entry))
        {
            if (GameObject* go = ai->GetGameObject(guid))
            {
                if (sServerFacade.isSpawned(go) && go->GetGoState() == GO_STATE_READY)
                    return true;
            }
        }
        return false;
    }

    GameObject* FindNearestProgressGameObject(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> entries, float maxRange)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        GameObject* bestGo = nullptr;
        float bestDist = maxRange;

        for (uint32 entry : entries)
        {
            for (ObjectGuid const& guid : AI_VALUE2(std::list<ObjectGuid>, "nearest game objects no los", entry))
            {
                GameObject* go = ai->GetGameObject(guid);
                if (!IsUsableProgressGameObject(bot, go) || !go->IsWithinDistInMap(bot, maxRange))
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

    Creature* FindNearestProgressNpc(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> entries, float maxRange)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Creature* bestNpc = nullptr;
        float bestDist = maxRange;

        for (ObjectGuid const& guid : AI_VALUE(std::list<ObjectGuid>, "nearest npcs"))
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

            if (!creature->IsWithinDistInMap(bot, maxRange) || !bot->CanInteractNow(creature))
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

    bool HasAliveHostileWithinRange(PlayerbotAI* ai, Player* bot, float maxRange)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        for (ObjectGuid const& targetGuid : AI_VALUE(std::list<ObjectGuid>, "possible targets no los"))
        {
            if (!targetGuid.IsCreature())
                continue;

            if (Creature* target = ai->GetCreature(targetGuid))
            {
                if (target->IsAlive() && target->IsWithinDistInMap(bot, maxRange) && bot->CanAttack(target))
                    return true;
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
    if (!bot || bot->InBattleGround() || !bot->IsAlive() || bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return {};

    Map* map = bot->GetMap();
    if (!map || !map->IsDungeon())
        return {};

    uint32 const mapId = map->GetId();
    if (!IsSupportedClassicDungeonMap(mapId))
        return {};

    if (bot->GetGroup() && !ai->IsGroupLeader())
        return {};

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return {};

    if (AI_VALUE2(time_t, "manual time", "classic dungeon progress") > time(nullptr))
        return {};

    if (!AI_VALUE(bool, "group ready"))
        return {};

    InstanceData* inst = map->GetInstanceData();

    switch (mapId)
    {
        case MAP_DEADMINES:
        {
            constexpr uint32 GO_IRON_CLAD_DOOR = 16397;
            constexpr uint32 GO_DEFIAS_CANNON = 16398;
            constexpr uint32 TYPE_IRON_CLAD_DOOR = 3;

            if (inst && inst->GetData(TYPE_IRON_CLAD_DOOR) == ENC_DONE)
                return {};

            if (!HasClosedGameObjectNearby(ai, GO_IRON_CLAD_DOOR))
                return {};

            if (GameObject* cannon = FindNearestProgressGameObject(ai, bot, { GO_DEFIAS_CANNON }, CLASSIC_PROGRESS_SCAN_RANGE))
                return { cannon, nullptr, 10 };

            return {};
        }
        case MAP_SHADOWFANG_KEEP:
        {
            constexpr uint32 NPC_ADA = 3849;
            constexpr uint32 NPC_ASH = 3850;
            constexpr uint32 GO_COURTYARD_DOOR = 18895;
            constexpr uint32 TYPE_FREE_NPC = 1;

            if (inst && inst->GetData(TYPE_FREE_NPC) == ENC_DONE)
                return {};

            if (!HasClosedGameObjectNearby(ai, GO_COURTYARD_DOOR))
                return {};

            if (Creature* prisoner = FindNearestProgressNpc(ai, bot, { NPC_ASH, NPC_ADA }, CLASSIC_PROGRESS_SCAN_RANGE))
                return { nullptr, prisoner, 10 };

            return {};
        }
        case MAP_WAILING_CAVERNS:
        {
            constexpr uint32 NPC_DISCIPLE = 3678;
            constexpr uint32 TYPE_DISCIPLE = 4;

            // Only start the Naralex escort after all 4 Fanglords are defeated (TYPE_DISCIPLE == SPECIAL).
            if (!inst || inst->GetData(TYPE_DISCIPLE) != ENC_SPECIAL)
                return {};

            if (Creature* disciple = FindNearestProgressNpc(ai, bot, { NPC_DISCIPLE }, CLASSIC_PROGRESS_SCAN_RANGE))
                return { nullptr, disciple, 10 };

            return {};
        }
        case MAP_BLACKFATHOM_DEEPS:
        {
            constexpr uint32 GO_SHRINE_1 = 21118;
            constexpr uint32 GO_SHRINE_2 = 21119;
            constexpr uint32 GO_SHRINE_3 = 21120;
            constexpr uint32 GO_SHRINE_4 = 21121;
            constexpr uint32 GO_FATHOM_STONE = 177964;
            constexpr uint32 TYPE_KELRIS = 1;
            constexpr uint32 TYPE_SHRINE = 2;
            constexpr uint32 TYPE_AQUANIS = 3;

            if (HasAliveHostileWithinRange(ai, bot, CLASSIC_PROGRESS_SCAN_RANGE))
                return {};

            if (!inst || (inst->GetData(TYPE_KELRIS) == ENC_DONE && inst->GetData(TYPE_SHRINE) != ENC_DONE))
            {
                if (GameObject* shrine = FindNearestProgressGameObject(ai, bot, { GO_SHRINE_1, GO_SHRINE_2, GO_SHRINE_3, GO_SHRINE_4 }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return { shrine, nullptr, 15 };
            }

            if (!inst || inst->GetData(TYPE_AQUANIS) == ENC_NOT_STARTED)
            {
                if (GameObject* fathomStone = FindNearestProgressGameObject(ai, bot, { GO_FATHOM_STONE }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return { fathomStone, nullptr, 15 };
            }

            return {};
        }
        case MAP_BLACKROCK_DEPTHS:
        {
            constexpr uint32 NPC_DOOMREL = 9039;
            constexpr uint32 GO_SHADOWFORGE_BRAZIER_1 = 174744;
            constexpr uint32 GO_SHADOWFORGE_BRAZIER_2 = 174745;
            constexpr uint32 TYPE_TOMB_OF_SEVEN = 4;
            constexpr uint32 TYPE_LYCEUM = 5;

            if (!inst || inst->GetData(TYPE_TOMB_OF_SEVEN) == ENC_NOT_STARTED || inst->GetData(TYPE_TOMB_OF_SEVEN) == ENC_FAIL)
            {
                if (Creature* doomrel = FindNearestProgressNpc(ai, bot, { NPC_DOOMREL }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return { nullptr, doomrel, 10 };
            }

            if (!inst || inst->GetData(TYPE_LYCEUM) != ENC_DONE)
            {
                if (GameObject* brazier = FindNearestProgressGameObject(ai, bot, { GO_SHADOWFORGE_BRAZIER_1, GO_SHADOWFORGE_BRAZIER_2 }, CLASSIC_PROGRESS_SCAN_RANGE))
                    return { brazier, nullptr, 10 };
            }

            return {};
        }
        default:
            return {};
    }
}

bool ClassicDungeonProgressTrigger::IsActive()
{
    Map* map = bot->GetMap();
    if (!map || !map->IsDungeon() || !IsSupportedClassicDungeonMap(map->GetId()))
        return false;

    time_t const now = time(nullptr);
    if (nextIdleScanTime > now)
        return false;

    ClassicDungeonProgressTarget const target = ClassicDungeonProgressAction::FindProgressTarget(ai);
    if (!target.IsValid())
    {
        nextIdleScanTime = now + 10;
        return false;
    }

    nextIdleScanTime = 0;
    return true;
}

bool ClassicDungeonProgressAction::isUseful()
{
    if (bot->InBattleGround() || !bot->IsAlive() || bot->IsInCombat() || bot->IsNonMeleeSpellCasted(true))
        return false;

    Map* map = bot->GetMap();
    if (!map || !map->IsDungeon() || !IsSupportedClassicDungeonMap(map->GetId()))
        return false;

    if (bot->GetGroup() && !ai->IsGroupLeader())
        return false;

    return AI_VALUE2(time_t, "manual time", "classic dungeon progress") <= time(nullptr);
}

bool ClassicDungeonProgressAction::Execute(Event& event)
{
    ClassicDungeonProgressTarget const target = FindProgressTarget(ai);
    if (!target.IsValid())
        return false;

    if (target.go)
    {
        GameObject* go = target.go;
        if (!go->IsWithinDistInMap(bot, go->GetInteractionDistance()))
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

        if (Item* keyItem = FindKeyItemForLock(bot, go))
        {
            sServerFacade.SetFacingTo(bot, go);
            ai->ImbueItem(keyItem, TARGET_FLAG_GAMEOBJECT, go->GetObjectGuid());
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
        }
        else if (SpellEntry const* lockSpell = FindSkillSpellForLock(bot, go))
        {
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (!ai->CastSpell(lockSpell->Id, go, nullptr, true, &spellDuration))
            {
                SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
                return false;
            }
            SetDuration(spellDuration);
        }
        else if (go->HasFlag(GAMEOBJECT_FLAGS, GO_FLAG_LOCKED))
        {
            SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + 10);
            return false;
        }
        else
        {
            std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_GAMEOBJ_USE));
            *packet << go->GetObjectGuid();
            bot->GetSession()->QueuePacket(std::move(packet));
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

        sServerFacade.SetFacingTo(bot, creature);

        if (bot->GetPlayerMenu())
            bot->GetPlayerMenu()->ClearMenus();

        WorldPacket helloPkt;
        helloPkt << creature->GetObjectGuid();
        bot->GetSession()->HandleGossipHelloOpcode(helloPkt);

        if (bot->GetPlayerMenu() && bot->GetPlayerMenu()->GetGossipMenu().MenuItemCount() > 0)
        {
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

        SET_AI_VALUE2(time_t, "manual time", "classic dungeon progress", time(nullptr) + static_cast<time_t>(target.cooldownSeconds));
        return true;
    }

    return false;
}

void DungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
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
        "enter karazhan",
        NextAction::array(0, new NextAction("enable karazhan strategy", 100.0f), NULL)));
    
    triggers.push_back(new TriggerNode(
        "enter mechanar",
        NextAction::array(0, new NextAction("enable mechanar strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "enter naxxramas",
        NextAction::array(0, new NextAction("enable naxxramas strategy", 100.0f), NULL)));
}

void DungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "classic dungeon progress",
        NextAction::array(0, new NextAction("classic dungeon progress", 15.0f), NULL)));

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
}