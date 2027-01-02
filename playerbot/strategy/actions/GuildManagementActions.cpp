
#include "playerbot/playerbot.h"
#include "GuildManagementActions.h"
#include "playerbot/AutonomousGuildMgr.h"
#include "playerbot/ServerFacade.h"

using namespace ai;

Player* GuidManageAction::GetPlayer(Event event)
{
    Player* player = nullptr;
    ObjectGuid guid = event.getObject();

    if (guid)
    {
        player = sObjectMgr.GetPlayer(guid);

        if (player)
            return player;
    }

    std::string text = event.getParam();

    if (!text.empty())
    {
        if (normalizePlayerName(text))
        {
            player = ObjectAccessor::FindPlayerByName(text.c_str());

            if (player)
                return player;
        }

        return nullptr;
    }
        
    Player* master = GetMaster();
    if (master && master == event.getOwner())
        guid = bot->GetSelectionGuid();
    
    player = sObjectMgr.GetPlayer(guid);

    if (player)
        return player;

    player = event.getOwner();

    if (player)
       return player;
    
    return nullptr;
}

bool GuidManageAction::Execute(Event& event)
{
    // The guild and its members, who can be on other maps, are written in the world thread
    if (ai->RunActionInWorldThread(getName(), event))
        return true;

    Player* player = GetPlayer(event);

    if (!player || !PlayerIsValid(player) || player == bot)
        return false;

    WorldPacket data = GetPacket(player);

    SendPacket(data, event);

    return true;
}

bool GuildManageNearbyAction::Execute(Event& event)
{
    uint32 found = 0;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return false;

    MemberSlot* botMember = guild->GetMemberSlot(bot->GetObjectGuid());
    if (!botMember)
        return false;

    std::list<ObjectGuid> nearGuids = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("nearest friendly players")->Get();
    for (auto& guid : nearGuids)
    {
        Player* player = sObjectMgr.GetPlayer(guid);

        if (!player || bot == player)
            continue;

        if (player->isDND())
            continue;


        if (player->GetGuildId()) // Promote or demote nearby same-guild bot members cleanly.
        {
            if (player->GetGuildId() != bot->GetGuildId())
                continue;

            // Never autonomously promote/demote human players or alter ranks in human-containing guilds.
            if (player->isRealPlayer() || sAutonomousGuildMgr.IsHumanProtectedGuild(guild->GetId()))
                continue;

            MemberSlot* member = guild->GetMemberSlot(player->GetObjectGuid());
            PlayerbotAI* memberAi = player->GetPlayerbotAI();
            if (!member || !memberAi || !memberAi->GetAiObjectContext())
                continue;

            uint32 const dCount = memberAi->GetAiObjectContext()->GetValue<uint32>("death count")->Get();

            if (!urand(0, 30) && dCount < 2 && guild->HasRankRight(botMember->RankId, GR_RIGHT_PROMOTE) && bot->GetRank() + 1 < player->GetRank())
            {
                BroadcastHelper::BroadcastGuildMemberPromotion(ai, bot, player);

                ai->DoSpecificAction("guild promote", Event("guild management", guid), true);
                continue;
            }

            if (!urand(0, 30) && dCount > 2 && guild->HasRankRight(botMember->RankId, GR_RIGHT_DEMOTE) && bot->GetRank() < player->GetRank() && player->GetRank() < guild->GetLowestRank())
            {
                BroadcastHelper::BroadcastGuildMemberDemotion(ai, bot, player);

                ai->DoSpecificAction("guild demote", Event("guild management", guid), true);
                continue;
            }

            continue;
        }

        if (!sPlayerbotAIConfig.randomBotGuildNearby)
            return false;

        if (guild->GetMemberSize() >= sPlayerbotAIConfig.guildMaxBotLimit)
            return false;

        if (!guild->HasRankRight(botMember->RankId, GR_RIGHT_INVITE))
            continue;

        if (guild->GetMemberSize() >= ai->GetMaxPreferedGuildSize())
            continue;

        if (player->GetGuildIdInvited())
            continue;

        if (!sPlayerbotAIConfig.randomBotInvitePlayer && player->isRealPlayer())
            continue;

        PlayerbotAI* botAi = player->GetPlayerbotAI();

        if (botAi)
        {            
            if (botAi->GetGuilderType() == GuilderType::SOLO) //Do not invite solo players.
                continue;
            
            if (botAi->HasActivePlayerMaster() && !sRandomPlayerbotMgr.IsRandomBot(player)) //Do not invite alts of active players. 
                continue;

            if (guild->GetMemberSize() >= botAi->GetMaxPreferedGuildSize() || guild->GetMemberSize() < botAi->GetMaxPreferedGuildSize() / 4)
                continue;


        }

        bool sameGroup = bot->GetGroup() && bot->GetGroup()->IsMember(player->GetObjectGuid());

        if (!sameGroup && sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.spellDistance)
            continue;

        if (sPlayerbotAIConfig.inviteChat && !urand(0, 4) && (sRandomPlayerbotMgr.IsFreeBot(bot) || !ai->HasActivePlayerMaster()))
        {
            std::map<std::string, std::string> placeholders;
            placeholders["%name"] = player->GetName();
            placeholders["%guildname"] = guild->GetName();

            std::string line;
            switch (urand(0, 3))
            {
                case 0:
                    line = BOT_TEXT2("Hey %name, want an invite to <%guildname>?", placeholders);
                    break;
                case 1:
                    line = BOT_TEXT2("We're recruiting for <%guildname> if you're looking for a guild, %name.", placeholders);
                    break;
                case 2:
                    line = BOT_TEXT2("Interested in joining <%guildname>, %name?", placeholders);
                    break;
                default:
                    line = BOT_TEXT2("Looking for a guild, %name? <%guildname> has room.", placeholders);
                    break;
            }

            if (sameGroup)
            {
                WorldPacket data;
                ChatHandler::BuildChatPacket(data, bot->GetGroup()->IsRaidGroup() ? CHAT_MSG_RAID : CHAT_MSG_PARTY, line.c_str(), LANG_UNIVERSAL, CHAT_TAG_NONE, bot->GetObjectGuid(), bot->GetName());
                bot->GetGroup()->BroadcastPacket(data, true);
            }
            else
            {
                bot->Say(line, (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
            }
        }
        
        if (ai->DoSpecificAction("guild invite", Event("guild management", guid), true))
        {
            if (sPlayerbotAIConfig.inviteChat)
                return true;
            found++;
        }
    }

    return found > 0;
}

bool GuildManageNearbyAction::isUseful()
{
    if (!bot->GetGuildId())
        return false;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return false;

    MemberSlot* botMember = guild->GetMemberSlot(bot->GetObjectGuid());
    if (!botMember)
        return false;

    return  guild->HasRankRight(botMember->RankId, GR_RIGHT_DEMOTE) || guild->HasRankRight(botMember->RankId, GR_RIGHT_PROMOTE) || guild->HasRankRight(botMember->RankId, GR_RIGHT_INVITE);
}

bool GuildLeaveAction::Execute(Event& event)
{
    // The guild and its members, who can be on other maps, are written in the world thread
    if (ai->RunActionInWorldThread(getName(), event))
        return true;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    Player* owner = event.getOwner();
    if (owner && !ai->GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_GUILD, false, owner, true))
    {
        ai->TellError(requester, "Sorry, I am happy in my guild :)");
        return false;
    }

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId()); 
    if (!guild)
        return false;

    if (guild->GetMemberSize() > sPlayerbotAIConfig.guildMaxBotLimit)
    {
        std::map<std::string, std::string> placeholders;
        placeholders["%guild_bot_limit"] = std::to_string(sPlayerbotAIConfig.guildMaxBotLimit);
        guild->BroadcastToGuild(
            bot->GetSession(),
            BOT_TEXT2("I am leaving this guild to prevent it from reaching the %guild_bot_limit member limit.", placeholders),
            LANG_UNIVERSAL
        );
    }

    sPlayerbotAIConfig.logEvent(ai, "GuildLeaveAction", guild->GetName(), std::to_string(guild->GetMemberSize()));

    WorldPacket packet;
    bot->GetSession()->HandleGuildLeaveOpcode(packet);
    return true;
}
