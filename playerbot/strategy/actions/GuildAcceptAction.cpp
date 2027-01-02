
#include "playerbot/playerbot.h"
#include "GuildAcceptAction.h"
#include "playerbot/ServerFacade.h"
#include "Guilds/GuildMgr.h"

using namespace ai;

bool GuildAcceptAction::Execute(Event& event)
{
    // The guild and its members, who can be on other maps, are written in the world thread
    if (ai->RunActionInWorldThread(getName(), event))
        return true;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    WorldPacket p(event.getPacket());
    p.rpos(0);
    Player* inviter = nullptr;
    std::string Invitedname;
    p >> Invitedname;

    if (normalizePlayerName(Invitedname))
        inviter = ObjectAccessor::FindPlayerByName(Invitedname.c_str());

    if (!inviter)
        return false;

    bool accept = true;
    uint32 guildId = inviter->GetGuildId();
    if (!guildId)
    {
        ai->TellError(requester, "You are not in a guild!");
        accept = false;
    }
    else if (bot->GetGuildId())
    {
        ai->TellError(requester, "Sorry, I am in a guild already");
        accept = false;
    }
    else if (!ai->GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_GUILD, false, inviter, true))
    {
        ai->TellError(requester, "Sorry, I don't want to join your guild :(");
        accept = false;
    }

    Guild* guild = sGuildMgr.GetGuildById(guildId);

    if (guild && guild->GetMemberSize() > 1000)
    {
        ai->TellError(requester, "This guild is at capacity.");
        accept = false;
    }

    WorldPacket packet;
    if (accept)
    {
        bot->GetSession()->HandleGuildAcceptOpcode(packet);

        TalentSpec::SetPublicNote(bot);

        sPlayerbotAIConfig.logEvent(ai, "GuildAcceptAction", guild->GetName(), std::to_string(guild->GetMemberSize()));
    }
    else
    {
        bot->GetSession()->HandleGuildDeclineOpcode(packet);
    }
    return true;
}