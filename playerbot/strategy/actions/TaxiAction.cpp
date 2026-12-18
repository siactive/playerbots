
#include "playerbot/playerbot.h"
#include "TaxiAction.h"
#include "Server/DBCStructure.h"
#include "playerbot/strategy/values/LastMovementValue.h"

using namespace ai;

bool TaxiAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

    LastMovement& movement = context->GetValue<LastMovement&>("last taxi")->Get();

    WorldPacket& p = event.getPacket();
    std::string param = event.getParam();
    if ((!p.empty() && (p.GetOpcode() == CMSG_TAXICLEARALLNODES || p.GetOpcode() == CMSG_TAXICLEARNODE)) || param == "clear")
    {
        movement.taxiNodes.clear();
        movement.Set(NULL);
        ai->TellPlayer(requester, "I am ready for the next flight");
        return true;
    }

    const bool freeFlight = ai->HasCheat(BotCheatMask::gold) || ai->HasCheat(BotCheatMask::taxi);
    const uint32 teamIdx = (bot->GetTeam() == ALLIANCE ? 1 : 0);

    std::list<ObjectGuid> units = *context->GetValue<std::list<ObjectGuid> >("nearest npcs");
    for (std::list<ObjectGuid>::iterator i = units.begin(); i != units.end(); i++)
    {
        Creature *npc = bot->GetNPCIfCanInteractWith(*i, UNIT_NPC_FLAG_FLIGHTMASTER);
        if (!npc)
            continue;

        uint32 curloc = sObjectMgr.GetNearestTaxiNode(npc->GetPositionX(), npc->GetPositionY(), npc->GetPositionZ(), npc->GetMapId(), bot->GetTeam());
        if (!curloc)
            continue;

        std::vector<uint32> nodes;
        for (uint32 pathId = 0; pathId < sTaxiPathStore.GetNumRows(); ++pathId)
        {
            TaxiPathEntry const* entry = sTaxiPathStore.LookupEntry(pathId);
            if (!entry || entry->from != curloc || !entry->to)
                continue;

            if ((entry->to - 1) / 32 >= TaxiMaskSize)
                continue;

            TaxiNodesEntry const* dest = sTaxiNodesStore.LookupEntry(entry->to);
            if (!dest || dest->map_id != bot->GetMapId())
                continue;

            MapEntry const* destMap = sMapStore.LookupEntry(dest->map_id);
            if (!destMap || destMap->Instanceable())
                continue;

            if (!dest->MountCreatureID[teamIdx])
                continue;

            nodes.push_back(pathId);
        }

        if (param == "?")
        {
            ai->TellPlayerNoFacing(requester, "=== Taxi ===");
            int index = 1;
            for (std::vector<uint32>::iterator pathIt = nodes.begin(); pathIt != nodes.end(); ++pathIt)
            {
                TaxiPathEntry const* entry = sTaxiPathStore.LookupEntry(*pathIt);
                if (!entry) continue;

                TaxiNodesEntry const* dest = sTaxiNodesStore.LookupEntry(entry->to);
                if (!dest) continue;

                std::ostringstream out;
                out << index++ << ": " << dest->name[0];
                ai->TellPlayerNoFacing(requester, out.str());
            }
            return true;
        }

        int selected = atoi(param.c_str());
        if (selected)
        {
            if (selected < 1 || static_cast<size_t>(selected) > nodes.size())
            {
                ai->TellPlayerNoFacing(requester, "Invalid taxi destination");
                return false;
            }

            uint32 path = nodes[selected - 1];
            TaxiPathEntry const* entry = sTaxiPathStore.LookupEntry(path);
            if (!entry) return false;

            if (!bot->IsTaxiFlying())
                bot->OnTaxiFlightEject(true);

            ai->Unmount();
            ai->RemoveShapeshift();

            bool didTaxi = bot->ActivateTaxiPathTo({ entry->from, entry->to }, npc, 0, freeFlight);
#ifdef MANGOSBOT_TWO
            bot->ResolvePendingMount();
#endif
            return didTaxi;
        }

        if (!movement.taxiNodes.empty())
        {
            if (!bot->IsTaxiFlying())
                bot->OnTaxiFlightEject(true);

            ai->Unmount();
            ai->RemoveShapeshift();

            if (!bot->ActivateTaxiPathTo(movement.taxiNodes, npc, 0, freeFlight))
            {
                movement.taxiNodes.clear();
                movement.Set(NULL);
                if (!ai->GetMaster() || sServerFacade.GetDistance2d(bot, ai->GetMaster()) < sPlayerbotAIConfig.reactDistance || ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
                    ai->TellPlayerNoFacing(requester, "I can't fly with you");
                return false;
            }
        }

#ifdef MANGOSBOT_TWO
        bot->ResolvePendingMount();
#endif

        return true;
    }

    if(!ai->GetMaster() || sServerFacade.GetDistance2d(bot, ai->GetMaster()) < sPlayerbotAIConfig.reactDistance || ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
        ai->TellPlayerNoFacing(requester, "Cannot find any flightmaster to talk");

    return false;
}
