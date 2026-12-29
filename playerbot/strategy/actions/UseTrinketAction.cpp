
#include "playerbot/playerbot.h"
#include "UseTrinketAction.h"
#include "Entities/Item.h"
#include "Entities/ItemPrototype.h"
#include "Entities/Player.h"

using namespace ai;

namespace
{
    bool IsClassicPvpInsigniaItem(uint32 itemId)
    {
        switch (itemId)
        {
            case 18834: case 18845: case 18846:
            case 18849: case 18850: case 18851: case 18852: case 18853: case 18854:
            case 18856: case 18857: case 18858: case 18859:
            case 18862: case 18863: case 18864:
                return true;
            default:
                return false;
        }
    }

    Item* FindReadyEquippedInsignia(Player* bot)
    {
        if (!bot)
            return nullptr;

        for (uint8 slot = EQUIPMENT_SLOT_TRINKET1; slot <= EQUIPMENT_SLOT_TRINKET2; ++slot)
        {
            Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item || item->IsInTrade() || !IsClassicPvpInsigniaItem(item->GetEntry()))
                continue;

            ItemPrototype const* proto = item->GetProto();
            if (!proto || !proto->Spells[0].SpellId)
                continue;

            if (!bot->IsSpellReady(proto->Spells[0].SpellId, proto))
                continue;

            if (bot->CanUseItem(item) == EQUIP_ERR_OK)
                return item;
        }

        return nullptr;
    }
}

bool UseTrinketAction::Execute(Event& event)
{
	Player* requester = event.getOwner();
	std::list<Item*> trinkets = AI_VALUE(std::list<Item*>, "trinkets on use");
	for (Item* item : trinkets)
	{
		const ItemPrototype* proto = item->GetProto();
		if (proto->InventoryType == INVTYPE_TRINKET && item->IsEquipped())
		{
			if (bot->CanUseItem(item) == EQUIP_ERR_OK && !item->IsInTrade())
			{
				return UseItem(requester, item->GetEntry());
			}
		}
	}

    return false;
}

bool UseTrinketAction::isPossible()
{
	return !AI_VALUE(std::list<Item*>, "trinkets on use").empty();
}

bool UsePvpInsigniaAction::Execute(Event& event)
{
    if (!sPlayerbotAIConfig.pvpTacticsOverhaul)
        return false;

    Item* item = FindReadyEquippedInsignia(bot);
    if (!item)
        return false;

    return UseItem(event.getOwner(), item->GetEntry());
}

bool UsePvpInsigniaAction::isPossible()
{
    return sPlayerbotAIConfig.pvpTacticsOverhaul && FindReadyEquippedInsignia(bot) != nullptr;
}

bool UsePvpInsigniaAction::isUseful()
{
    return sPlayerbotAIConfig.pvpTacticsOverhaul && !bot->HasStealthAura() && UseAction::isUseful();
}
