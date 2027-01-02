
#include "playerbot/playerbot.h"
#include "InviteToGroupAction.h"
#include "playerbot/AiFactory.h"
#include "playerbot/AutonomousGuildMgr.h"
#include "playerbot/BotSocialMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/values/Formations.h"
#include "Guilds/GuildMgr.h"
#include <algorithm>
#include <limits>
#include <unordered_set>

namespace ai
{
    bool InviteToGroupAction::Invite(Player* inviter, Player* player)
    {
        if (!player)
            return false;

        if (inviter == player)
            return false;

        if (!player->GetPlayerbotAI() && !ai->GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_INVITE, true, player))
            return false;

        // The group is shared with players of other maps, and the inviter can be on
        // another map: the world thread writes them
        ObjectGuid inviterGuid = inviter->GetObjectGuid();
        ObjectGuid playerGuid = player->GetObjectGuid();
        std::string playerName = player->GetName();
        ai->RunInWorldThread([inviterGuid, playerGuid, playerName](Player* /*bot*/)
        {
            Player* inviter = sObjectMgr.GetPlayer(inviterGuid);
            Player* player = sObjectMgr.GetPlayer(playerGuid);
            if (!inviter || !player)
                return;

            if (Group* group = inviter->GetGroup())
            {
                if (player->GetPlayerbotAI() && !player->GetPlayerbotAI()->IsRealPlayer())
                    if (!group->IsRaidGroup() && group->GetMembersCount() > 4)
                        group->ConvertToRaid();
            }

            WorldPacket p;
            uint32 roles_mask = 0;
            p << playerName;
            p << roles_mask;
            inviter->GetSession()->HandleGroupInviteOpcode(p);
        });

        return true;
    }

    bool JoinGroupAction::Execute(Event& event)
    {
        // Leaves, invites and accepts in a row: the groups are written in the world thread
        if (ai->RunActionInWorldThread(getName(), event))
            return true;

        if (bot->InBattleGround())
            return false;

        if (bot->InBattleGroundQueue())
            return false;

        Player* master = event.getOwner();

        Group* group = master->GetGroup();

        if (group)
        {
            if (group->IsFull())
            {
                if(group->IsRaidGroup())
                    return false;

                if(event.getSource() == "create group")
                    group->ConvertToRaid();
                else 
                    return false;
            }

            if (bot->GetGroup() == group)
                return false;
        }

        if (bot->GetGroup())
        {
            if (ai->HasRealPlayerMaster() && master != ai->GetMaster())
                return false;

            if (!ai->DoSpecificAction("leave", event, true))
                return false;
        }

        if (bot->GetGroupInvite())
            bot->GetGroupInvite()->RemoveInvite(bot);

        bool invite = Invite(master, bot);

        if (invite && (event.getSource() == "create group"))
        {
            if (!ai->DoSpecificAction("accept invitation", event, true))
                return false;
        }

        return invite;
    }

    std::unordered_map<uint8, std::unordered_map<BotRoles, uint32>> LfgAction::AllowedClassRoleNr(uint8 groupSize)
    {
        std::unordered_map<uint8, std::unordered_map<BotRoles, uint32>> allowedClassNr;

        if (groupSize == 5)
        {
            allowedClassNr[0][BOT_ROLE_TANK] = 1;
            allowedClassNr[0][BOT_ROLE_HEALER] = 1;
            allowedClassNr[0][BOT_ROLE_DPS] = 3;
        }
        else if (groupSize == 40)
        {
            allowedClassNr[0][BOT_ROLE_TANK] = 4;
            allowedClassNr[0][BOT_ROLE_HEALER] = 16;
            allowedClassNr[0][BOT_ROLE_DPS] = 20;

            allowedClassNr[CLASS_PALADIN][BOT_ROLE_TANK] = 0;
            allowedClassNr[CLASS_DRUID][BOT_ROLE_TANK] = 1;

            allowedClassNr[CLASS_DRUID][BOT_ROLE_HEALER] = 3;
            allowedClassNr[CLASS_PALADIN][BOT_ROLE_HEALER] = 4;
            allowedClassNr[CLASS_SHAMAN][BOT_ROLE_HEALER] = 4;
            allowedClassNr[CLASS_PRIEST][BOT_ROLE_HEALER] = 11;

            allowedClassNr[CLASS_WARRIOR][BOT_ROLE_DPS] = 8;
            allowedClassNr[CLASS_PALADIN][BOT_ROLE_DPS] = 4;
            allowedClassNr[CLASS_HUNTER][BOT_ROLE_DPS] = 4;
            allowedClassNr[CLASS_ROGUE][BOT_ROLE_DPS] = 6;
            allowedClassNr[CLASS_PRIEST][BOT_ROLE_DPS] = 1;
            allowedClassNr[CLASS_SHAMAN][BOT_ROLE_DPS] = 4;
            allowedClassNr[CLASS_MAGE][BOT_ROLE_DPS] = 15;
            allowedClassNr[CLASS_WARLOCK][BOT_ROLE_DPS] = 4;
            allowedClassNr[CLASS_DRUID][BOT_ROLE_DPS] = 1;
        }
        else if (groupSize == 25)
        {
            allowedClassNr[0][BOT_ROLE_TANK] = 3;
            allowedClassNr[0][BOT_ROLE_HEALER] = 7;
            allowedClassNr[0][BOT_ROLE_DPS] = 15;
        }
        else if (groupSize == 20)
        {
            allowedClassNr[0][BOT_ROLE_TANK] = 2;
            allowedClassNr[0][BOT_ROLE_HEALER] = 5;
            allowedClassNr[0][BOT_ROLE_DPS] = 13;
        }
        else if (groupSize == 10)
        {
            allowedClassNr[0][BOT_ROLE_TANK] = 2;
            allowedClassNr[0][BOT_ROLE_HEALER] = 3;
            allowedClassNr[0][BOT_ROLE_DPS] = 5;
        }
        else
        {
            allowedClassNr[0][BOT_ROLE_TANK] = groupSize;
            allowedClassNr[0][BOT_ROLE_HEALER] = groupSize;
            allowedClassNr[0][BOT_ROLE_DPS] = groupSize;
        }
        return allowedClassNr;
    }

    std::unordered_map<uint8, std::unordered_map<BotRoles, uint32>> LfgAction::AllowedClassRoleNr(Player* player, uint8 groupSize)
    {
        std::unordered_map<uint8, std::unordered_map<BotRoles, uint32>> allowedClassNr = AllowedClassRoleNr(groupSize);

        Group* group = player->GetGroup();

        if (!group)
        {
            BotRoles role = PlayerbotAI::IsTank(player, false) ? BOT_ROLE_TANK : PlayerbotAI::IsHeal(player, false) ? BOT_ROLE_HEALER :
                                                                                                                      BOT_ROLE_DPS;
            uint8 cls = (Classes)player->getClass();

            if (allowedClassNr[0][role] > 0)
                allowedClassNr[0][role]--;

            if (allowedClassNr[cls].find(role) != allowedClassNr[cls].end() && allowedClassNr[cls][role] > 0)
                allowedClassNr[cls][role]--;

            return allowedClassNr;
        }

        Player* groupMaster = sObjectMgr.GetPlayer(group->GetLeaderGuid());

        Group::MemberSlotList const& groupSlot = group->GetMemberSlots();
        for (Group::member_citerator itr = groupSlot.begin(); itr != groupSlot.end(); itr++)
        {
            // Only add group member targets that are alive and near the player
            Player* player = sObjectMgr.GetPlayer(itr->guid);

            if (!PlayerbotAI::IsSafe(groupMaster, player))
                continue;

            BotRoles role = PlayerbotAI::IsTank(player, false) ? BOT_ROLE_TANK : PlayerbotAI::IsHeal(player, false) ? BOT_ROLE_HEALER : BOT_ROLE_DPS;
            uint8 cls = (Classes)player->getClass();

            if (allowedClassNr[0][role] > 0)
                allowedClassNr[0][role]--;

            if (allowedClassNr[cls].find(role) != allowedClassNr[cls].end() && allowedClassNr[cls][role] > 0)
                allowedClassNr[cls][role]--;
        }

        return allowedClassNr;
    }

    bool LfgAction::Execute(Event& event)
    {
        // Leaves, invites and accepts in a row: the groups are written in the world thread
        if (ai->RunActionInWorldThread(getName(), event))
            return true;

        Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
        if (bot->InBattleGround())
            return false;

        if (bot->InBattleGroundQueue())
            return false;

        if (ai->GetActiveGoalTier() >= GoalTier::TownErrand)
            return false;

        if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
            (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot)))
            return false;

        if (!ai->IsSafe(requester))
            return false;

        if (requester->GetLevel() == DEFAULT_MAX_LEVEL && bot->GetLevel() != DEFAULT_MAX_LEVEL)
            return false;

        if (requester->GetLevel() > bot->GetLevel() + 4 || bot->GetLevel() > requester->GetLevel() + 4)
            return false;

        std::string param = event.getParam();

        if (!param.empty() && param != "40" && param != "25" && param != "20" && param != "10" && param != "5")
        {
            ai->TellError(requester, BOT_TEXT2("Unknown group size. Valid sizes for lfg are 40, 25, 20, 10 and 5.", {}));
            return false;
        }

        Group* group = requester->GetGroup();

        std::unordered_map<uint8, std::unordered_map<BotRoles, uint32>> allowedClassNr = AllowedClassRoleNr(5);

        BotRoles role = ai->IsTank(requester, false) ? BOT_ROLE_TANK : (ai->IsHeal(requester, false) ? BOT_ROLE_HEALER : BOT_ROLE_DPS);
        Classes cls = (Classes)requester->getClass();

        if (!Qualified::isValidNumberString(param))
           param = "5";

        if (group)
        {
            //If no input use max raid for raid groups.
            if (param.empty() && group->IsRaidGroup())
                param = "40";

            if (group->IsFull())
            {
                if (param.empty() || param == "5" || group->IsRaidGroup())
                    return false; //Group or raid is full so stop trying.
                else
                    group->ConvertToRaid(); //We want a raid but are in a group so convert and continue.
            }
        }

        allowedClassNr = AllowedClassRoleNr(requester, stoi(param));  

        role = ai->IsTank(bot, false) ? BOT_ROLE_TANK : (ai->IsHeal(bot, false) ? BOT_ROLE_HEALER : BOT_ROLE_DPS);
        cls = (Classes)bot->getClass();

        if (allowedClassNr[0][role] == 0)
            return false;

        if (allowedClassNr[cls].find(role) != allowedClassNr[cls].end() && allowedClassNr[cls][role] == 0)
            return false;        

        if (bot->GetGroup())
        {
            if (group && bot->GetGroup() == group)
                return false;

            if (ai->HasRealPlayerMaster())
                return false;

            if (!ai->DoSpecificAction("leave", event, true))
                return false;
        }

        bool invite = Invite(requester, bot);

        if (invite)
        {
            if (!ai->DoSpecificAction("accept invitation", event, true))
                return false;

            std::map<std::string, std::string> placeholders;
            placeholders["%role"] = (role == BOT_ROLE_TANK ? "tank" : (role == BOT_ROLE_HEALER ? "healer" : "dps"));
            placeholders["%spotsleft"] = std::to_string(allowedClassNr[0][role] - 1);

            if (allowedClassNr[0][role] > 1)
                ai->TellPlayer(requester, BOT_TEXT2("Joining as %role, %spotsleft %role spots left.", placeholders));
            else
                ai->TellPlayer(requester, BOT_TEXT2("Joining as %role.", placeholders));

            return true;
        }

        return false;
    }

    void InviteToGroupAction::ConvertToRaid()
    {
        // The group is shared with players of other maps: the world thread writes it
        ai->RunInWorldThread([](Player* bot)
        {
            Group* group = bot->GetGroup();
            if (group && !group->IsRaidGroup())
                group->ConvertToRaid();
        });
    }

    void InviteNearbyToGroupAction::GetGroupRoleState(Group* group, bool& hasTank, bool& hasHealer) const
    {
        hasTank = false;
        hasHealer = false;

        if (!group)
        {
            hasTank = PlayerbotAI::IsTank(bot, false);
            hasHealer = PlayerbotAI::IsHeal(bot, false);
            return;
        }

        for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->getSource();
            if (!member || !ai->IsSafe(member))
                continue;

            if (PlayerbotAI::IsTank(member, false))
                hasTank = true;
            if (PlayerbotAI::IsHeal(member, false))
                hasHealer = true;
        }
    }

    Player* InviteNearbyToGroupAction::SelectBestCandidate(std::vector<Player*> const& candidates, Group* group, GrouperType grouperType) const
    {
        if (candidates.empty())
            return nullptr;

        if (candidates.size() == 1u)
            return candidates.front();

        bool hasTank = false;
        bool hasHealer = false;
        if (grouperType >= GrouperType::LEADER_4)
            GetGroupRoleState(group, hasTank, hasHealer);

        uint32 maxMembers = uint8(grouperType);
        if (bot->GetLevel() < 58 && grouperType > GrouperType::LEADER_5)
            maxMembers = 5;

        bool const capOverworldGroup = sPlayerbotAIConfig.safeTravelAndGraduation &&
            !WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
            !(bot->GetMap() && bot->GetMap()->IsDungeon()) &&
            !sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) &&
            !sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot);
        if (capOverworldGroup)
            maxMembers = std::min<uint32>(maxMembers, 3u);

        uint32 const currentMembers = group ? group->GetMembersCount() : 1;
        uint32 const slotsRemaining = (maxMembers > currentMembers) ? (maxMembers - currentMembers) : 0;

        Player* bestCandidate = nullptr;
        int bestScore = std::numeric_limits<int>::min();
        float bestDist = std::numeric_limits<float>::max();
        uint32 const botGuildId = bot->GetGuildId();
        uint32 const botGuidLow = bot->GetGUIDLow();
        uint32 guildEventMapId = 0;
        bool const hasGuildDungeonEvent = (botGuildId != 0 && sAutonomousGuildMgr.HasActiveGuildDungeonEvent(botGuildId, guildEventMapId));

        for (Player* candidate : candidates)
        {
            int score = 0;
            if (grouperType >= GrouperType::LEADER_4)
            {
                bool const safeToInspect = ai->IsSafe(candidate);
                bool const isTank = safeToInspect && PlayerbotAI::IsTank(candidate, false);
                bool const isHealer = safeToInspect && PlayerbotAI::IsHeal(candidate, false);

                if (!safeToInspect)
                    score = 40;
                else if (!hasTank && isTank)
                    score = 100;
                else if (!hasHealer && isHealer)
                    score = 80;
                else if (!isTank && !isHealer)
                    score = 60;
                else
                    score = (slotsRemaining <= 2) ? 10 : 30;
            }

            if (botGuildId && candidate->GetGuildId() == botGuildId)
            {
                score += 25;
                if (hasGuildDungeonEvent)
                    score += 30;
            }

            // Social-aware grouping: favor friends, dungeon buddies, and matching PvE playstyles.
            int16 const affinity = sBotSocialMgr.GetAffinity(botGuidLow, candidate->GetGUIDLow());
            score += std::clamp<int>(static_cast<int>(affinity) / 2, -20, 35);
            if (sBotSocialMgr.GetPlaystyleFlags(candidate->GetGUIDLow()) & PlaystyleFlag::PvE_DungeonRat)
                score += 15;

            float const dist = (candidate->GetMapId() == bot->GetMapId())
                ? sServerFacade.GetDistance2d(bot, candidate)
                : std::numeric_limits<float>::max();

            if (!bestCandidate || score > bestScore || (score == bestScore && dist < bestDist))
            {
                bestCandidate = candidate;
                bestScore = score;
                bestDist = dist;
            }
        }

        return bestCandidate;
    }

    bool InviteNearbyToGroupAction::Execute(Event& event)
    {
        if (ai->GetActiveGoalTier() >= GoalTier::TownErrand)
            return false;

        if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
            (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot)))
            return false;

        if (!bot->GetGroup())  //Select a random formation to copy.
        {
            std::vector<std::string> formations = { "melee","queue","chaos","circle","line","shield","arrow","near","far"};
            FormationValue* value = (FormationValue*)context->GetValue<Formation*>("formation");
            std::string newFormation = formations[urand(0, formations.size() - 1)];
            value->Load(newFormation);
        }

        GrouperType const grouperType = ai->GetGrouperType();
        bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
        bool const tightenCapitalLevelSpread = sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
            bot->GetLevel() >= 10 &&
            inCapital;
        // Keep capital dungeon-level groups tightly clustered (+/-2 around leader) so pre-formed 5-mans fit dungeon brackets.
        int32 const maxLevelDiff = tightenCapitalLevelSpread
            ? 2
            : ((grouperType >= GrouperType::LEADER_4) ? 4 : 3);
        Group* group = bot->GetGroup();

        std::vector<Player*> rawCandidates;
        std::unordered_set<ObjectGuid> seenGuids;

        std::list<ObjectGuid> nearGuids = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("nearest friendly players")->Get();
        for (auto& guid : nearGuids)
        {
            if (!seenGuids.insert(guid).second)
                continue;

            if (Player* player = sObjectMgr.GetPlayer(guid))
                rawCandidates.push_back(player);
        }

        if (!bot->InBattleGround() && bot->GetMap() && bot->GetZoneId() != 0)
        {
            uint32 const botZoneId = bot->GetZoneId();
            Team const botTeam = bot->GetTeam();
            Map::PlayerList const& mapPlayers = bot->GetMap()->GetPlayers();
            for (auto const& itr : mapPlayers)
            {
                Player* player = itr.getSource();
                if (!player || !player->IsInWorld())
                    continue;

                if (player == bot)
                    continue;

                if (player->GetZoneId() != botZoneId)
                    continue;

                if (player->GetTeam() != botTeam)
                    continue;

                if (player->isRealPlayer() || player->IsDead())
                    continue;

                if (sPlayerbotAIConfig.safeTravelAndGraduation && inCapital &&
                    sServerFacade.GetDistance2d(bot, player) > 100.0f)
                    continue;

                if (!seenGuids.insert(player->GetObjectGuid()).second)
                    continue;

                rawCandidates.push_back(player);
            }
        }

        std::vector<Player*> eligibleCandidates;
        for (Player* player : rawCandidates)
        {
            if (!player || player == bot)
                continue;

            if (player->GetMapId() != bot->GetMapId())
                continue;


            if (player->GetGroup())
                continue;

            if (player->isRealPlayer())
            {
                if (!sPlayerbotAIConfig.randomBotInvitePlayer)
                    continue;

                if (sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.sightDistance)
                    continue;
            }

            if (player->isDND())
                continue;

            if (player->IsBeingTeleported() || player->IsDead())
                continue;

            if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled && sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(player)) ||
                (sPlayerbotAIConfig.capitalRaidLfmEnabled && sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(player)))
                continue;

            PlayerbotAI* botAi = player->GetPlayerbotAI();

            if (!botAi && sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.spellDistance)
                continue;

            if (botAi)
            {
                if (botAi->GetActiveGoalTier() >= GoalTier::TownErrand)
                    continue;

                if (botAi->GetGrouperType() == GrouperType::SOLO && !botAi->HasRealPlayerMaster()) //Do not invite solo players.
                    continue;

                if (botAi->HasActivePlayerMaster()) //Do not invite alts of active players.
                    continue;

                if (sPlayerbotAIConfig.safeTravelAndGraduation && inCapital &&
                    ai->IsSafe(player) && botAi->GetAiObjectContext() &&
                    botAi->GetAiObjectContext()->HasValue("travel target"))
                {
                    if (auto* targetValue = botAi->GetAiObjectContext()->GetValue<TravelTarget*>("travel target"))
                    {
                        TravelTarget* candidateTarget = targetValue->Get();
                        if (candidateTarget &&
                            (candidateTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_READY ||
                             candidateTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL) &&
                            candidateTarget->GetPosition() &&
                            !candidateTarget->GetPosition()->HasAreaFlag(AREA_FLAG_CAPITAL))
                            continue;
                    }
                }
            }

            if (abs(int32(player->GetLevel()) - int32(bot->GetLevel())) > maxLevelDiff)
                continue;

            eligibleCandidates.push_back(player);

            if (grouperType < GrouperType::LEADER_4 && eligibleCandidates.size() >= 10u)
                break;
        }

        Player* player = SelectBestCandidate(eligibleCandidates, group, grouperType);
        if (!player)
            return false;

        //When inviting the 5th member of the group convert to raid for future invites.
        if (group && bot->GetLevel() >= 58 && grouperType > GrouperType::LEADER_5 && !group->IsRaidGroup() && group->GetMembersCount() > 3)
            ConvertToRaid();

        Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
        if (sPlayerbotAIConfig.inviteChat && (sRandomPlayerbotMgr.IsFreeBot(bot) || !ai->HasActivePlayerMaster()))
        {
            if (guild && bot->IsInGuild(player))
            {
                BroadcastHelper::BroadcastGuildGroupOrRaidInvite(
                    ai,
                    bot,
                    player,
                    group,
                    guild
                );
            }
            else
            {
                std::map<std::string, std::string> placeholders;
                placeholders["%player"] = player->GetName();

                if (group && group->IsRaidGroup())
                    bot->Say(BOT_TEXT2("join_raid", placeholders), (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
                else
                    bot->Say(BOT_TEXT2("join_group", placeholders), (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
            }
        }

        return Invite(bot, player);
    }

    bool InviteNearbyToGroupAction::isUseful()
    {
        if (!sPlayerbotAIConfig.randomBotGroupNearby)
            return false;

        if (bot->InBattleGround())
            return false;

        if (bot->InBattleGroundQueue())
            return false;

        if (ai->GetActiveGoalTier() >= GoalTier::TownErrand)
            return false;

        if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
            (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot)))
            return false;

        GrouperType grouperType = ai->GetGrouperType();

        if (grouperType == GrouperType::SOLO || grouperType == GrouperType::MEMBER)
            return false;

        Group* group = bot->GetGroup();

        if (group)
        {
            if (group->IsRaidGroup() && group->IsFull())
                return false;

            if (ai->GetGroupMaster() != bot)
                return false;

            uint32 memberCount = group->GetMembersCount();
            uint32 maxMembers = uint8(grouperType);
            if (bot->GetLevel() < 58 && grouperType > GrouperType::LEADER_5)
                maxMembers = 5;

            bool const capOverworldGroup = sPlayerbotAIConfig.safeTravelAndGraduation &&
                !WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
                !(bot->GetMap() && bot->GetMap()->IsDungeon()) &&
                !sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) &&
                !sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot);
            if (capOverworldGroup)
                maxMembers = std::min<uint32>(maxMembers, 3u);

            if (memberCount >= maxMembers)
                return false;
        }

        if (ai->HasActivePlayerMaster()) //Alts do not invite randomly
           return false;

        return true;
    }

    std::vector<Player*> InviteGuildToGroupAction::getGuildMembers()
    {
        Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());

        FindGuildMembers worker;
        guild->BroadcastWorker(worker);

        return worker.GetResult();
    }

    bool InviteGuildToGroupAction::Execute(Event& event)
    {
        if (ai->GetActiveGoalTier() >= GoalTier::TownErrand)
            return false;

        if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
            (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot)))
            return false;

        Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
        if (!guild)
            return false;

        GrouperType const grouperType = ai->GetGrouperType();
        Group* group = bot->GetGroup();
        std::vector<Player*> eligibleCandidates;

        for (auto& member : getGuildMembers())
        {
            Player* player = member;

            if (!player)
                continue;

            if (player == bot)
                continue;

            if (player->GetGroup())
                continue;

            if (player->isDND())
                continue;

            if (!sPlayerbotAIConfig.randomBotInvitePlayer && player->isRealPlayer())
                continue;

            if (player->IsBeingTeleported())
                continue;

            if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled && sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(player)) ||
                (sPlayerbotAIConfig.capitalRaidLfmEnabled && sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(player)))
                continue;

            if (sPlayerbotAIConfig.safeTravelAndGraduation)
            {
                if (player->GetMapId() != bot->GetMapId())
                    continue;

                float const maxGuildInviteDist = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) ? 100.0f : 300.0f;
                if (WorldPosition(player).distance(bot) > maxGuildInviteDist)
                    continue;
            }
            else
            {
                if (player->GetMapId() != bot->GetMapId() && player->GetLevel() < 30)
                    continue;


                if (WorldPosition(player).distance(bot) > 1000 && player->GetLevel() < 15)
                    continue;
            }

            PlayerbotAI* playerAi = player->GetPlayerbotAI();

            if (playerAi)
            {
                if (playerAi->GetActiveGoalTier() >= GoalTier::TownErrand)
                    continue;

                if (playerAi->GetGrouperType() == GrouperType::SOLO && !playerAi->HasRealPlayerMaster()) //Do not invite solo players.
                    continue;

                if (playerAi->HasActivePlayerMaster()) //Do not invite alts of active players.
                    continue;

                if (player->GetLevel() > bot->GetLevel() + 5) //Invite higher levels that need money so they can grind money and help out.
                {
                    if (!ai->IsSafe(player) || !PAI_VALUE(bool, "should get money"))
                        continue;
                }
            }

            if (bot->GetLevel() > player->GetLevel() + 5) //Do not invite members that too low level or risk dragging them to deadly places.
                continue;

            if (!playerAi && (player->GetMapId() != bot->GetMapId() || sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.sightDistance))
                continue;

            eligibleCandidates.push_back(player);

            if (grouperType < GrouperType::LEADER_4 && eligibleCandidates.size() >= 10u)
                break;
        }

        Player* player = SelectBestCandidate(eligibleCandidates, group, grouperType);
        if (!player)
            return false;

        //When inviting the 5th member of the group convert to raid for future invites.
        if (group && bot->GetLevel() >= 58 && grouperType > GrouperType::LEADER_5 && !group->IsRaidGroup() && group->GetMembersCount() > 3)
        {
            ConvertToRaid();
        }

        if (sPlayerbotAIConfig.inviteChat && (sRandomPlayerbotMgr.IsFreeBot(bot) || !ai->HasActivePlayerMaster()))
        {
            BroadcastHelper::BroadcastGuildGroupOrRaidInvite(
                ai,
                bot,
                player,
                group,
                guild
            );
        }

        return Invite(bot, player);
    }
}
