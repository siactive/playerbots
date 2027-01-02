#include "playerbot/playerbot.h"
#include "BlackwingLairDungeonActions.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"
#include "Spells/SpellMgr.h"

using namespace ai;

namespace
{
    Creature* FindBwlCreature(Player* bot, uint32 entry, float range, bool aliveOnly = true)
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

    GameObject* FindBwlGameObject(Player* bot, uint32 entry, float range)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<GameObject*> gos;
        std::set<uint32> entries = { entry };
        MaNGOS::AllGameObjectEntriesListInObjectRangeCheck g_check(*bot, entries, range);
        MaNGOS::GameObjectListSearcher<MaNGOS::AllGameObjectEntriesListInObjectRangeCheck> searcher(gos, g_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        GameObject* best = nullptr;
        float bestDist = FLT_MAX;
        for (GameObject* go : gos)
        {
            if (!go || !go->IsSpawned() || go->GetLootState() != GO_READY)
                continue;
            float const d = bot->GetDistance(go);
            if (d < bestDist)
            {
                bestDist = d;
                best = go;
            }
        }
        return best;
    }

    bool TryTauntUnit(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target || !target->IsAlive())
            return false;
        static constexpr uint32 kTauntSpells[] = { 355u /*Taunt*/, 6795u /*Growl*/, 20736u /*Distracting Shot*/, 20271u /*Judgement*/, 694u /*Mocking Blow*/ };
        for (uint32 spellId : kTauntSpells)
        {
            if (bot->HasSpell(spellId) && sServerFacade.IsSpellReady(bot, spellId) && ai->CastSpell(spellId, target))
                return true;
        }
        return false;
    }

    Item* FindBagItemByEntry(Player* bot, uint32 entry)
    {
        if (!bot)
            return nullptr;
        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        {
            if (Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                if (item->GetEntry() == entry)
                    return item;
        }
        for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
        {
            if (Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag))
            {
                if (bagItem->IsBag())
                {
                    Bag* pBag = static_cast<Bag*>(bagItem);
                    for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                    {
                        if (Item* item = pBag->GetItemByPos(slot))
                            if (item->GetEntry() == entry)
                                return item;
                    }
                }
            }
        }
        return nullptr;
    }
}

bool BwlInterruptTaskmasterAction::Execute(Event& event)
{
    Creature* taskmaster = FindBwlCreature(bot, 12458, 35.0f, true);
    if (!taskmaster)
        return false;

    SquadBlackboard* squad = ai->GetSquadBlackboard();
    if (squad && squad->IsInterruptAlreadyClaimed(taskmaster->GetObjectGuid(), 0, bot->GetObjectGuid()))
        return false;

    static constexpr uint32 kInterruptSpells[] = { 6552u /*Pummel*/, 72u /*Shield Bash*/, 1766u /*Kick*/, 2139u /*Counterspell*/, 8042u /*Earth Shock*/, 15487u /*Silence*/ };
    for (uint32 spellId : kInterruptSpells)
    {
        if (bot->HasSpell(spellId) && sServerFacade.IsSpellReady(bot, spellId) && ai->CastSpell(spellId, taskmaster))
        {
            if (squad)
                squad->TryClaimInterrupt(taskmaster->GetObjectGuid(), 0, bot->GetObjectGuid(), InterruptPriority::HealOrCc, 1500u);
            return true;
        }
    }
    return false;
}

bool BwlEquipOnyxiaCloakAction::Execute(Event& event)
{
    Item* back = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_BACK);
    if (back && back->GetProto()->ItemId == 15138)
        return false;

    Item* cloak = FindBagItemByEntry(bot, 15138);
    if (!cloak)
        return false;

    bot->SwapItem(cloak->GetPos(), (INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_BACK);
    return true;
}

bool BwlRazorgoreControlOrbAction::Execute(Event& event)
{
    static constexpr uint32 kBwlRazorgoreOrbTaskTag = 0x3001u;

    GameObject* orb = FindBwlGameObject(bot, 177808 /*Orb of Domination*/, 100.0f);
    if (!orb)
        return false;

    if (SquadBlackboard* squad = ai->GetSquadBlackboard())
    {
        ObjectGuid const selfGuid = bot->GetObjectGuid();
        ObjectGuid const curHolder = squad->GetStickyTaskAssignee(kBwlRazorgoreOrbTaskTag, 1u);
        if (curHolder && curHolder != selfGuid)
        {
            Player* holder = sObjectMgr.GetPlayer(curHolder);
            if (holder && holder->IsInWorld() && holder->GetMap() == bot->GetMap() && sServerFacade.IsAlive(holder) &&
                !PlayerbotAI::IsTank(holder) && !PlayerbotAI::IsHeal(holder) && !holder->HasAura(23958))
                return false;
            squad->ReleaseStickyTask(kBwlRazorgoreOrbTaskTag, 1u);
        }
        if (squad->GetOrClaimStickyTask(kBwlRazorgoreOrbTaskTag, 1u, selfGuid, orb->GetObjectGuid(), 30000u) != selfGuid)
            return false;
    }

    if (!bot->GetGameObjectIfCanInteractWith(orb->GetObjectGuid(), MAX_GAMEOBJECT_TYPE))
        return MoveTo(orb->GetMapId(), orb->GetPositionX(), orb->GetPositionY(), orb->GetPositionZ());

    if (bot->IsMoving())
        bot->StopMoving();

    WorldPacket usePkt(CMSG_GAMEOBJ_USE);
    usePkt << orb->GetObjectGuid();
    bot->GetSession()->HandleGameObjectUseOpcode(usePkt);
    SetDuration(1000);
    return true;
}

bool BwlRazorgoreDriveCharmAction::Execute(Event& event)
{
    Unit* charm = bot->GetCharm();
    if (!charm || !charm->IsAlive() || charm->GetEntry() != 12435)
        return false;

    if (charm->IsNonMeleeSpellCasted(false, false, true))
    {
        SetDuration(1200);
        return true;
    }

    std::list<GameObject*> eggs;
    std::set<uint32> eggEntries = { 177807 /*Black Dragon Egg*/ };
    MaNGOS::AllGameObjectEntriesListInObjectRangeCheck g_check(*charm, eggEntries, 120.0f);
    MaNGOS::GameObjectListSearcher<MaNGOS::AllGameObjectEntriesListInObjectRangeCheck> searcher(eggs, g_check);
    Cell::VisitAllObjects(charm, searcher, 120.0f, ai::IsInParallelBotSense());

    GameObject* bestEgg = nullptr;
    float bestDist = FLT_MAX;
    for (GameObject* egg : eggs)
    {
        if (!egg || !egg->IsSpawned() || egg->GetLootState() != GO_READY)
            continue;
        float const d = charm->GetDistance(egg);
        if (d < bestDist)
        {
            bestDist = d;
            bestEgg = egg;
        }
    }

    if (!bestEgg)
        return false;

    if (bestDist > 7.5f)
    {
        charm->GetMotionMaster()->Clear(false, true);
        charm->GetMotionMaster()->MovePoint(0, bestEgg->GetPositionX(), bestEgg->GetPositionY(), bestEgg->GetPositionZ());
        SetDuration(400);
        return true;
    }

    SpellEntry const* destroySpell = sSpellTemplate.LookupEntry<SpellEntry>(19873 /*Destroy Egg*/);
    if (destroySpell && charm->IsSpellReady(*destroySpell))
    {
        charm->StopMoving();
        charm->GetMotionMaster()->Clear(false, true);
        charm->GetMotionMaster()->MoveIdle();

        SpellCastTargets targets;
        targets.setGOTarget(bestEgg);
        Spell* spell = new Spell(charm, destroySpell, TRIGGERED_PET_CAST);
        if (spell->SpellStart(&targets) == SPELL_CAST_OK)
        {
            charm->SendPetAIReaction();
            SetDuration(3500);
            return true;
        }
    }

    return true;
}

bool BwlRazorgoreAddTargetAction::Execute(Event& event)
{
    Unit* chosen = nullptr;

    // Tanks prioritize peeling adds off the Orb controller first.
    if (PlayerbotAI::IsTank(bot))
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsAlive() || !member->GetCharm())
                    continue;
                for (Unit* attacker : member->getAttackers())
                {
                    if (attacker && attacker->IsAlive() && attacker->GetEntry() != 12435)
                    {
                        chosen = attacker;
                        break;
                    }
                }
                if (chosen)
                    break;
            }
        }
    }

    if (!chosen)
    {
        for (uint32 entry : { 12557u /*Grethok*/, 12420u /*Blackwing Mage*/, 12416u /*Legionnaire*/, 12422u /*Dragonspawn*/ })
        {
            if (Creature* add = FindBwlCreature(bot, entry, 90.0f, true))
            {
                chosen = add;
                break;
            }
        }
    }

    if (!chosen)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    context->GetValue<ObjectGuid>("current target")->Set(chosen->GetObjectGuid());
    bot->SetSelectionGuid(chosen->GetObjectGuid());
    if (PlayerbotAI::IsTank(bot) && chosen->GetVictim() != bot && bot->IsWithinDistInMap(chosen, 15.0f))
        TryTauntUnit(ai, bot, chosen);
    return true;
}

bool BwlTauntBossAction::Execute(Event& event)
{
    for (uint32 entry : { 14601u /*Ebonroc*/, 13020u /*Vael*/, 11983u /*Firemaw*/, 12435u /*Razorgore*/, 11583u /*Nefarian*/ })
    {
        if (Creature* boss = FindBwlCreature(bot, entry, 55.0f, true))
        {
            if (boss->GetVictim() && boss->GetVictim() != bot)
            {
                AiObjectContext* context = ai->GetAiObjectContext();
                context->GetValue<ObjectGuid>("current target")->Set(boss->GetObjectGuid());
                bot->SetSelectionGuid(boss->GetObjectGuid());
                if (TryTauntUnit(ai, bot, boss))
                    return true;
            }
        }
    }
    return false;
}

bool BwlVaelFlankAction::Execute(Event& event)
{
    Creature* vael = FindBwlCreature(bot, 13020, 45.0f, true);
    if (!vael)
        return false;

    float sideSign = (bot->GetObjectGuid().GetCounter() % 2 == 0) ? 1.0f : -1.0f;
    if (SquadBlackboard* squad = ai->GetSquadBlackboard())
    {
        int8 const stickySide = squad->GetStickySide(bot->GetObjectGuid());
        if (stickySide >= 0)
            sideSign = (stickySide == 0) ? 1.0f : -1.0f;
    }
    float const angle = vael->GetOrientation() + sideSign * (M_PI_F / 2.0f);
    float const dist = vael->GetCombatReach() + 3.5f;
    return MoveTo(vael->GetMapId(),
                  vael->GetPositionX() + std::cos(angle) * dist,
                  vael->GetPositionY() + std::sin(angle) * dist,
                  vael->GetPositionZ());
}

bool BwlVaelBurningAdrenalineAction::Execute(Event& event)
{
    Creature* vael = FindBwlCreature(bot, 13020, 60.0f, true);
    float dx = 0.0f;
    float dy = 0.0f;
    if (vael)
    {
        dx = bot->GetPositionX() - vael->GetPositionX();
        dy = bot->GetPositionY() - vael->GetPositionY();
    }
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f)
    {
        float const angle = static_cast<float>(bot->GetObjectGuid().GetCounter() % 8) * (M_PI_F / 4.0f);
        dx = std::cos(angle);
        dy = std::sin(angle);
        len = 1.0f;
    }
    float const tx = bot->GetPositionX() + (dx / len) * 22.0f;
    float const ty = bot->GetPositionY() + (dy / len) * 22.0f;
    return MoveTo(bot->GetMapId(), tx, ty, bot->GetPositionZ());
}

bool BwlBroodlordWallTankAction::Execute(Event& event)
{
    return MoveTo(469, -7565.0f, -1042.0f, 450.5f);
}

bool BwlBroodlordRangeAction::Execute(Event& event)
{
    Creature* broodlord = FindBwlCreature(bot, 12017, 45.0f, true);
    if (!broodlord)
        return false;
    float const angle = broodlord->GetAngle(bot);
    return MoveTo(broodlord->GetMapId(),
                  broodlord->GetPositionX() + std::cos(angle) * 20.0f,
                  broodlord->GetPositionY() + std::sin(angle) * 20.0f,
                  broodlord->GetPositionZ());
}

bool BwlBroodlordMsHealAction::Execute(Event& event)
{
    Creature* broodlord = FindBwlCreature(bot, 12017, 60.0f, true);
    if (!broodlord || !broodlord->GetVictim() || !broodlord->GetVictim()->IsAlive())
        return false;
    Unit* tank = broodlord->GetVictim();
    static constexpr uint32 kFastHeals[] = { 25314u /*Greater Heal*/, 10917u /*Flash Heal*/, 10965u /*Heal*/, 25292u /*Holy Light*/, 19750u /*Flash of Light*/, 25396u /*Healing Wave*/, 25357u /*Lesser Healing Wave*/, 25297u /*Healing Touch*/, 9858u /*Regrowth*/ };
    for (uint32 spellId : kFastHeals)
    {
        if (bot->HasSpell(spellId) && ai->CastSpell(spellId, tank))
            return true;
    }
    return false;
}

bool BwlFiremawLosDropAction::Execute(Event& event)
{
    return MoveTo(469, -7548.0f, -1048.0f, 451.0f);
}

bool BwlTranqBossAction::Execute(Event& event)
{
    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(19801))
        return false;

    for (uint32 entry : { 11981u /*Flamegor*/, 14020u /*Chromaggus*/ })
    {
        Creature* boss = FindBwlCreature(bot, entry, 45.0f, true);
        if (boss && (boss->HasAura(23342) || boss->HasAura(23128)))
            return ai->CastSpell(19801, boss);
    }
    return false;
}

bool BwlChromaggusCleanseAction::Execute(Event& event)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    // Priority: Tank > Healer > DPS; Debuffs: 23154 Black(Curse), 23169 Green(Poison), 23153 Blue(Magic), 23155 Red(Disease)
    Player* bestTarget = nullptr;
    uint32 bestSpell = 0;
    int bestScore = -1;

    uint8 const cls = bot->getClass();
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
            continue;
        if (bot->GetDistance(member) > 35.0f)
            continue;

        int const roleBonus = PlayerbotAI::IsTank(member) ? 100 : (PlayerbotAI::IsHeal(member) ? 50 : 10);
        auto consider = [&](uint32 auraId, uint32 castSpellId, int prio)
        {
            if (member->HasAura(auraId) && bot->HasSpell(castSpellId) && roleBonus + prio > bestScore)
            {
                bestScore = roleBonus + prio;
                bestTarget = member;
                bestSpell = castSpellId;
            }
        };

        if (cls == CLASS_MAGE)
            consider(23154, 475, 40); // Remove Lesser Curse
        else if (cls == CLASS_DRUID)
        {
            consider(23154, 2782, 40); // Remove Curse
            consider(23169, 2893, 30); // Abolish Poison
            consider(23169, 8946, 25); // Cure Poison
        }
        else if (cls == CLASS_PRIEST)
        {
            consider(23153, 988, 35);  // Dispel Magic
            consider(23155, 552, 20);  // Abolish Disease
            consider(23155, 528, 15);  // Cure Disease
        }
        else if (cls == CLASS_PALADIN)
        {
            consider(23153, 4987, 35); // Cleanse
            consider(23169, 4987, 30);
            consider(23155, 4987, 20);
            consider(23155, 1152, 15); // Purify
        }
        else if (cls == CLASS_SHAMAN)
        {
            consider(23169, 526, 30);  // Cure Poison
            consider(23155, 2870, 20); // Cure Disease
        }
    }

    return bestTarget && bestSpell && ai->CastSpell(bestSpell, bestTarget);
}

bool BwlChromaggusSandAction::Execute(Event& event)
{
    Item* sand = FindBagItemByEntry(bot, 19183 /*Hourglass Sand*/);
    if (!sand)
        return false;

    SpellCastTargets targets;
    targets.setUnitTarget(bot);
    bot->CastItemUseSpell(sand, targets, 0);
    return true;
}

bool BwlChromaggusBreathLosAction::Execute(Event& event)
{
    return MoveTo(469, -7502.5f, -1062.0f, 476.5f);
}

bool BwlNefarianP1Action::Execute(Event& event)
{
    // CC/interrupt allies mind-controlled by Shadow Command (22667)
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if ((!member->HasAura(22667) && !member->HasCharmer()) || bot->GetDistance(member) > 45.0f)
                continue;

            static constexpr uint32 kCcSpells[] = { 12826u /*Polymorph*/, 10308u /*HoJ*/, 5211u /*Bash*/, 408u /*Kidney Shot*/, 1776u /*Gouge*/, 12809u /*Concussion Blow*/, 5782u /*Fear*/, 8122u /*Psychic Scream*/ };
            for (uint32 ccId : kCcSpells)
            {
                if (bot->HasSpell(ccId) && sServerFacade.IsSpellReady(bot, ccId) && ai->CastSpell(ccId, member))
                    return true;
            }
        }
    }

    for (uint32 drakEntry : { 14261u, 14262u, 14263u, 14264u, 14265u, 14302u })
    {
        if (Creature* drak = FindBwlCreature(bot, drakEntry, 90.0f, true))
        {
            AiObjectContext* context = ai->GetAiObjectContext();
            context->GetValue<ObjectGuid>("current target")->Set(drak->GetObjectGuid());
            bot->SetSelectionGuid(drak->GetObjectGuid());
            return true;
        }
    }
    return false;
}

bool BwlNefarianFearCounterAction::Execute(Event& event)
{
    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(6346) && sServerFacade.IsSpellReady(bot, 6346))
    {
        if (Creature* nef = FindBwlCreature(bot, 11583, 60.0f, true))
        {
            if (Unit* tank = nef->GetVictim())
                return ai->CastSpell(6346, tank);
        }
    }
    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143))
        return ai->CastSpell(8143, bot);
    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499) && sServerFacade.IsSpellReady(bot, 18499))
        return ai->CastSpell(18499, bot);
    return false;
}

bool BwlNefarianDecurseAction::Execute(Event& event)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    uint32 const decurseSpell = (bot->getClass() == CLASS_MAGE) ? 475u : 2782u;
    if (!bot->HasSpell(decurseSpell))
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
            bot->GetDistance(member) <= 35.0f && member->HasAura(22687))
        {
            if (ai->CastSpell(decurseSpell, member))
                return true;
        }
    }
    return false;
}

bool BwlNefarianClassCallAction::Execute(Event& event)
{
    // 1. Hunter Class Call (23436): unequip ranged weapon into bag so bow doesn't break
    if (bot->getClass() == CLASS_HUNTER && bot->HasAura(23436))
    {
        if (Item* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
        {
            ItemPosCountVec dest;
            uint8 bagSlot = NULL_SLOT;
            if (bot->CanStoreItem(NULL_BAG, NULL_SLOT, dest, ranged, bagSlot) == EQUIP_ERR_OK && !dest.empty())
            {
                bot->SwapItem((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_RANGED, dest[0].pos);
                return true;
            }
        }
    }

    // 2. Corrupted Shaman totems (14662..14667): 1-shot focus target
    for (uint32 totemEntry : { 14662u, 14663u, 14664u, 14666u, 14667u })
    {
        if (Creature* totem = FindBwlCreature(bot, totemEntry, 60.0f, true))
        {
            AiObjectContext* context = ai->GetAiObjectContext();
            context->GetValue<ObjectGuid>("current target")->Set(totem->GetObjectGuid());
            bot->SetSelectionGuid(totem->GetObjectGuid());
            return true;
        }
    }

    // 3. Corrupted Infernals (14668): OTs / AoE switch target (primary tank holds Nefarian if >= 2 tanks).
    if (Creature* infernal = FindBwlCreature(bot, 14668, 60.0f, true))
    {
        bool holdNefarianAsPrimaryTank = false;
        if (PlayerbotAI::IsTank(bot))
        {
            if (SquadBlackboard* squad = ai->GetSquadBlackboard())
            {
                if (squad->GetAssignedTankCount() >= 2 && squad->IsPrimaryTank(bot->GetObjectGuid()))
                {
                    if (Creature* nef = FindBwlCreature(bot, 11583, 60.0f, true))
                        holdNefarianAsPrimaryTank = (nef->GetVictim() == bot);
                }
            }
        }

        if (!holdNefarianAsPrimaryTank && (PlayerbotAI::IsTank(bot) || !ai->IsHeal(bot)))
        {
            AiObjectContext* context = ai->GetAiObjectContext();
            context->GetValue<ObjectGuid>("current target")->Set(infernal->GetObjectGuid());
            bot->SetSelectionGuid(infernal->GetObjectGuid());
            if (PlayerbotAI::IsTank(bot) && infernal->GetVictim() != bot)
                TryTauntUnit(ai, bot, infernal);
            return true;
        }
    }

    // 4. Mage Call (23603): dispel Wild Polymorph
    if (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_PALADIN)
    {
        uint32 const dispelSpell = (bot->getClass() == CLASS_PRIEST) ? 988u : 4987u;
        if (bot->HasSpell(dispelSpell))
        {
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && member->HasAura(23603))
                        return ai->CastSpell(dispelSpell, member);
                }
            }
        }
    }

    // 5. Druid Call (23398): OT taunt Nefarian if MT Druid is forced cat
    if (PlayerbotAI::IsTank(bot) && !bot->HasAura(23398))
    {
        if (Creature* nef = FindBwlCreature(bot, 11583, 60.0f, true))
        {
            Unit* victim = nef->GetVictim();
            if (victim && victim != bot && victim->HasAura(23398))
                return TryTauntUnit(ai, bot, nef);

            // 6. Rogue Call (23414): active tank shifts sideways to turn Nefarian cleanly away
            if (victim == bot)
            {
                if (Group* group = bot->GetGroup())
                {
                    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* member = ref->getSource();
                        if (member && member->HasAura(23414))
                        {
                            float const side = nef->GetOrientation() + M_PI_F / 2.0f;
                            bot->GetMotionMaster()->MovePoint(0,
                                bot->GetPositionX() + std::cos(side) * 6.0f,
                                bot->GetPositionY() + std::sin(side) * 6.0f,
                                bot->GetPositionZ());
                            return true;
                        }
                    }
                }
            }
        }
    }

    // 7. Warrior Class Call (23397): prioritize extra/emergency heals on Warrior MT stuck in Berserker Stance
    if (ai->IsHeal(bot))
    {
        if (Creature* nef = FindBwlCreature(bot, 11583, 60.0f, true))
        {
            Unit* victim = nef->GetVictim();
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                        continue;
                    if (member->getClass() == CLASS_WARRIOR && (PlayerbotAI::IsTank(member) || victim == member) &&
                        member->HasAura(23397) && member->GetHealthPercent() < 95.0f && bot->GetDistance(member) <= 40.0f)
                    {
                        if (bot->getClass() == CLASS_PRIEST && bot->HasAura(23401))
                        {
                            if (bot->HasSpell(17) && !member->HasAura(6788) && ai->CastSpell(17, member))
                                return true;
                            if (bot->HasSpell(139) && ai->CastSpell(139, member))
                                return true;
                            continue;
                        }
                        static constexpr uint32 kEmergencyHeals[] = { 10917u /*Flash Heal*/, 25314u /*Greater Heal*/, 19750u /*Flash of Light*/, 25292u /*Holy Light*/, 25357u /*Lesser Healing Wave*/, 25396u /*Healing Wave*/, 9858u /*Regrowth*/, 25297u /*Healing Touch*/ };
                        for (uint32 hId : kEmergencyHeals)
                        {
                            if (bot->HasSpell(hId) && ai->CastSpell(hId, member))
                                return true;
                        }
                    }
                }
            }
        }
    }

    return false;
}

bool BwlNefarianConstructAction::Execute(Event& event)
{
    Creature* construct = FindBwlCreature(bot, 14605, 60.0f, true);
    if (!construct)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    context->GetValue<ObjectGuid>("current target")->Set(construct->GetObjectGuid());
    bot->SetSelectionGuid(construct->GetObjectGuid());
    if (PlayerbotAI::IsTank(bot) && construct->GetVictim() != bot)
        TryTauntUnit(ai, bot, construct);
    return true;
}
