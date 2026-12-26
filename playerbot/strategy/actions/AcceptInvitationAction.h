#pragma once

#include "playerbot/strategy/Action.h"
#include "playerbot/TravelMgr.h"
#include "BattleGround/BattleGroundMgr.h"

namespace ai
{
    class AcceptInvitationAction : public Action 
    {
    public:
        AcceptInvitationAction(PlayerbotAI* ai) : Action(ai, "accept invitation") {}

        virtual bool Execute(Event& event) override
        {
            // The group is shared with players of other maps: it is joined in the world thread
            if (ai->RunActionInWorldThread(getName(), event))
                return true;

            Group* grp = bot->GetGroupInvite();
            if (!grp)
                return false;

            Player* inviter = sObjectMgr.GetPlayer(grp->GetLeaderGuid());
            if (!inviter)
                return false;

			if (!ai->GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_INVITE, false, inviter))
            {
                WorldPacket data(SMSG_GROUP_DECLINE, 10);
                data << bot->GetName();
                sServerFacade.SendPacket(inviter, data);
                bot->UninviteFromGroup();
                return false;
            }
            
            if (bot->isAFK())
                bot->ToggleAFK();

            WorldPacket p;
            uint32 roles_mask = 0;
            p << roles_mask;
            bot->GetSession()->HandleGroupAcceptOpcode(p);

            if (!bot->GetGroup() || !bot->GetGroup()->IsMember(inviter->GetObjectGuid()))
                return false;

            if (sRandomPlayerbotMgr.IsFreeBot(bot))
            {
                ai->SetMaster(inviter);

                std::string defaultMovementStrategy = ai->GetDefaultMovementStrategy();
                ai->ChangeStrategy("+" + defaultMovementStrategy, BotState::BOT_STATE_NON_COMBAT);
            }

            ai->ResetStrategies();
            
            ai->ChangeStrategy("-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);

            if (!bot->InBattleGround() && bot->InBattleGroundQueue())
            {
                for (uint32 i = 0; i < PLAYER_MAX_BATTLEGROUND_QUEUES; ++i)
                {
                    BattleGroundQueueTypeId queueTypeId = bot->GetBattleGroundQueueTypeId(i);
                    if (queueTypeId == BATTLEGROUND_QUEUE_NONE)
                        continue;

                    BattleGroundTypeId bgTypeId = sServerFacade.BgTemplateId(queueTypeId);
                    BattleGround* bg = sBattleGroundMgr.GetBattleGroundTemplate(bgTypeId);
                    if (!bg)
                        continue;

                    WorldPacket leavePkt(CMSG_BATTLEFIELD_PORT, 20);
#ifdef MANGOSBOT_ZERO
                    leavePkt << uint32(bg->GetMapId()) << uint8(0);
#else
                    uint8 type = 0;
                    uint8 unk2 = 0;
                    uint16 unk = 0x1F90;
                    leavePkt << type << unk2 << uint32(bgTypeId) << unk << uint8(0);
#endif
                    bot->GetSession()->HandleBattlefieldPortOpcode(leavePkt);
                }

                ai->GetAiObjectContext()->GetValue<uint32>("bg type")->Set(0);
                ai->GetAiObjectContext()->GetValue<uint32>("bg role")->Set(0);
                ai->GetAiObjectContext()->GetValue<uint32>("arena type")->Set(0);
            }

            ai->Reset();
            RESET_AI_VALUE(bool, "near leader");

            sPlayerbotAIConfig.logEvent(ai, "AcceptInvitationAction", grp->GetLeaderName(), std::to_string(grp->GetMembersCount()));

            Player* master = inviter;

            if (master->GetPlayerbotAI()) //Copy formation from bot master.
            {
                if (sPlayerbotAIConfig.safeTravelAndGraduation)
                    sTravelMgr.SetNullTravelTarget(AI_VALUE(TravelTarget*, "travel target"));

                if (sPlayerbotAIConfig.inviteChat && (sRandomPlayerbotMgr.IsFreeBot(bot) || !ai->HasActivePlayerMaster()))
                {
                    std::map<std::string, std::string> placeholders;
                    placeholders["%name"] = master->GetName();
                    std::string reply;
                    if (urand(0, 3))
                        reply = BOT_TEXT2("Send me an invite %name!", placeholders);
                    else
                        reply = BOT_TEXT2("Sure I will join you.", placeholders);

                    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());

                    if (guild && master->IsInGuild(bot))
                        guild->BroadcastToGuild(bot->GetSession(), reply, LANG_UNIVERSAL);
                    else if (sServerFacade.GetDistance2d(bot, master) < sPlayerbotAIConfig.spellDistance * 1.5)
                        bot->Say(reply, (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
                }

                if (master->GetPlayerbotAI()->GetAiObjectContext())
                {
                    if (Formation* masterFormation = MAI_VALUE(Formation*, "formation"))
                    {
                        FormationValue* value = (FormationValue*)context->GetValue<Formation*>("formation");
                        value->Load(masterFormation->getName());
                    }
                }
            }

            ai->TellPlayer(inviter, BOT_TEXT("hello"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);

            ai->DoSpecificAction("reset raids", event, true);
            ai->DoSpecificAction("update gear", event, true);

            return true;
        }

        virtual bool isUsefulWhenStunned() override { return true; }

#ifdef GenerateBotHelp
        virtual std::string GetHelpName() { return "accept invitation"; }
        virtual std::string GetHelpDescription()
        {
            return "This action makes the bot accept group invitations.\n"
                   "It will automatically handle AFK status and update strategies.\n"
                   "For free bots, the inviter becomes the bot's master.";
        }
        virtual std::vector<std::string> GetUsedActions() { return {"reset raids", "update gear"}; }
        virtual std::vector<std::string> GetUsedValues() { return {"formation"}; }
#endif 
    };

}
