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

    auto& mgr = sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr();

    if (param == "join" || param == "accept" || param == "yes")
        return mgr.HandleLfmJoin(bot, requester);

    if (param == "pass" || param == "decline" || param == "no")
        return mgr.HandleLfmPass(bot, requester);

    if (param == "stop" || param == "cancel")
        return mgr.HandleLfmStop(bot, requester);

    if (param.empty() || param == "status" || param == "list" || param == "info")
        return mgr.HandleLfmStatus(bot, requester);

    ai->Whisper("Usage: 'lfm join' (join this run), 'lfm pass' (decline), 'lfm list' (show active runs), 'lfm stop' (stop auto-filling your group).", requester->GetName());
    return true;
}
