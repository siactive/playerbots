#include "playerbot/playerbot.h"
#include "LfmCommandAction.h"
#include "playerbot/RandomPlayerbotMgr.h"

#include <algorithm>
#include <cctype>

using namespace ai;

bool LfmCommandAction::Execute(Event& event)
{
    // All group membership, invite, and leadership mutations must run on the WorldThread.
    if (ai->RunActionInWorldThread(getName(), event))
        return true;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (!requester || requester == bot)
        return false;

    std::string param = event.getParam();
    // Trim leading/trailing whitespace and normalize to lowercase.
    while (!param.empty() && std::isspace(static_cast<unsigned char>(param.front())))
        param.erase(param.begin());
    while (!param.empty() && std::isspace(static_cast<unsigned char>(param.back())))
        param.pop_back();
    std::transform(param.begin(), param.end(), param.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    auto& dungeonMgr = sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr();
    auto& raidMgr = sRandomPlayerbotMgr.GetCapitalRaidLfmMgr();

    if (param == "join" || param == "accept" || param == "yes")
    {
        if (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
            (raidMgr.HasPendingHumanOffer(requester->GetGUIDLow()) || raidMgr.IsRaidCampaignBot(bot)))
            return raidMgr.HandleLfmJoin(bot, requester);
        return dungeonMgr.HandleLfmJoin(bot, requester);
    }

    if (param == "pass" || param == "decline" || param == "no")
    {
        if (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
            raidMgr.HasPendingHumanOffer(requester->GetGUIDLow()))
            return raidMgr.HandleLfmPass(bot, requester);
        return dungeonMgr.HandleLfmPass(bot, requester);
    }

    if (param == "stop" || param == "cancel")
    {
        if (sPlayerbotAIConfig.capitalRaidLfmEnabled && raidMgr.HandleLfmStop(bot, requester))
            return true;
        return dungeonMgr.HandleLfmStop(bot, requester);
    }

    if (param.empty() || param == "status" || param == "list" || param == "info")
    {
        bool ok = dungeonMgr.HandleLfmStatus(bot, requester);
        if (sPlayerbotAIConfig.capitalRaidLfmEnabled)
            raidMgr.AppendLfmStatusLines(bot, requester);
        return ok;
    }

    ai->Whisper("Usage: 'lfm join' (join this run), 'lfm pass' (decline), 'lfm list' (show active runs), 'lfm stop' (stop auto-filling your group).", requester->GetName());
    return true;
}
