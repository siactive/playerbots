#include "playerbot/playerbot.h"
#include "ItemCountValue.h"
#include "ItemUsageValue.h"
#include "Entities/Item.h"
#include "Entities/ItemPrototype.h"
#include "Entities/Player.h"
#include <unordered_map>
#include <unordered_set>
#include <ctime>

using namespace ai;

static std::list<Item*> Find(PlayerbotAI* ai, std::string qualifier, IterateItemsMask mask = IterateItemsMask((uint8)IterateItemsMask::ITERATE_ITEMS_IN_EQUIP | (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BAGS))
{
    std::list<Item*> result;
    Player* bot = ai->GetBot();	
    result = ai->InventoryParseItems(qualifier, mask);
    return result;
}

uint32 ItemCountValue::Calculate()
{
    uint32 count = 0;
    std::list<Item*> items = Find(ai, qualifier);
    for (Item* item : items)
        count += item->GetCount();
    
    return count;
}

std::list<Item*> InventoryItemValue::Calculate()
{
    return Find(ai, qualifier);
}

uint32 BankItemCountValue::Calculate()
{
    uint32 count = 0;
    std::list<Item*> items = Find(ai, qualifier, IterateItemsMask(IterateItemsMask::ITERATE_ITEMS_IN_BANK));
    for (Item* item : items)
        count += item->GetCount();

    return count;
}

std::list<Item*> BankItemValue::Calculate()
{
    return Find(ai, qualifier, IterateItemsMask(IterateItemsMask::ITERATE_ITEMS_IN_BANK));
}

std::list<Item*> EquipedUsableTrinketValue::Calculate()
{
	std::list<Item*> trinkets;
	std::list<Item*> result;

	Player* bot = ai->GetBot();

	if (Item* trinket1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET1))
		trinkets.push_back(trinket1);

	if (Item* trinket2 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET2))
		trinkets.push_back(trinket2);

	if (trinkets.empty())
		return result;

	static const std::unordered_set<uint32> pvpInsignias = {
		18834, 18845, 18846, 18849, 18850, 18851, 18852, 18853,
		18854, 18856, 18857, 18858, 18859, 18862, 18863, 18864
	};

	for (Item * item : trinkets)
	{
		ItemPrototype const* proto = item->GetProto();
		if (ItemUsageValue::IsAvRecallTrinket(proto->ItemId))
			continue;

		if (sPlayerbotAIConfig.pvpTacticsOverhaul && pvpInsignias.count(proto->ItemId))
			continue;

		for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
		{
			if (proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_USE &&
				proto->Spells[i].SpellId > 0 &&
				bot->IsSpellReady(proto->Spells[i].SpellId, proto))
			{
				result.push_back(item);
			}
		}
	}

	return result;
}