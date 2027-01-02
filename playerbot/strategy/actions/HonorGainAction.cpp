
#include "playerbot/playerbot.h"
#include "HonorGainAction.h"
#include "playerbot/BotSocialMgr.h"



using namespace ai;

bool HonorGainAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

    WorldPacket p(event.getPacket()); // (4+8+4)
    uint32 honorPointsGain;
    ObjectGuid guid;
    uint32 victimRank;

    p.rpos(0);
    p >> honorPointsGain;      // gained honor (can be gain or decrease...)
    p >> guid;    // ObjectGuid of victim (victim can be yourself, in which case it is 0)
    p >> victimRank;      //0-19 (will be 0 if you are the victim or if you killed an NPC that is not leader of the race, race leader is 19)

    //no idea how to make this any better
    //actual signed value
    int honorPointsActual = honorPointsGain < std::numeric_limits<uint32>::max() / 2 ? honorPointsGain : (std::numeric_limits<uint32>::max() - honorPointsGain) * -1;

    ai->TellDebug(requester, "Gained " + std::to_string(honorPointsActual) + " honor points", "debug xp");

    //if the bot killed somebody
    if (guid)
    {
        //honorable kill basically (either player or NPC)
        if (honorPointsActual > 0)
        {
            //decrease death count by 1 to keep on rocking if the bot can
            if (uint32 currentDeathCount = AI_VALUE(uint32, "death count"))
            {
                SET_AI_VALUE(uint32, "death count", currentDeathCount - 1);
            }
        }

        Creature* creature = ai->GetCreature(guid);
        Player* player = sObjectMgr.GetPlayer(guid);

        if (player)
        {
            if (honorPointsActual > 0)
            {
                ai::SocialEdge existingEdge;
                uint64 const nowSec = static_cast<uint64>(time(nullptr));
                bool const recentlyRecorded = sBotSocialMgr.GetRelationship(bot->GetGUIDLow(), player->GetGUIDLow(), existingEdge) &&
                    (existingEdge.flags & ai::SocialEdgeFlag::PvpRival) &&
                    existingEdge.lastInteractionAt + 5ULL >= nowSec;
                if (!recentlyRecorded)
                    sBotSocialMgr.RecordPvpKill(bot, player);
            }

            if (!bot->InBattleGround()
                )
            {
                BroadcastHelper::BroadcastPlayerKill(ai, bot, player);
            }
        }
        else if (creature)
        {
            //TODO broadcast honorable NPC kills
        }

        return false;
    }

    //if the bot is the victim


    return false;
}