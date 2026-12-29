
#include "playerbot/playerbot.h"
#include "AcceptQuestAction.h"

using namespace ai;

namespace
{
    WorldObject* ResolveQuestGiver(PlayerbotAI* ai, Player* bot, Player* requester, uint32 questId, ObjectGuid hintGuid = ObjectGuid())
    {
        if (!ai || !bot || !bot->IsInWorld() || !bot->GetMap())
            return nullptr;

        Map* map = bot->GetMap();
        if (hintGuid)
        {
            if (hintGuid.IsAnyTypeCreature())
            {
                if (Creature* creature = map->GetCreature(hintGuid))
                {
                    if (creature->IsInWorld())
                        return creature;
                }
            }
            else if (hintGuid.IsGameObject())
            {
                if (GameObject* go = map->GetGameObject(hintGuid))
                {
                    if (go->IsInWorld())
                        return go;
                }
            }
        }

        ObjectGuid const selGuids[] = {
            bot->GetSelectionGuid(),
            (requester && ai->IsSafe(requester)) ? requester->GetSelectionGuid() : ObjectGuid()
        };
        for (ObjectGuid const& selGuid : selGuids)
        {
            if (!selGuid)
                continue;

            if (selGuid.IsAnyTypeCreature())
            {
                if (Creature* creature = map->GetCreature(selGuid))
                {
                    if (creature->IsInWorld() && (creature->HasQuest(questId) || creature->HasInvolvedQuest(questId)))
                        return creature;
                }
            }
            else if (selGuid.IsGameObject())
            {
                if (GameObject* go = map->GetGameObject(selGuid))
                {
                    if (go->IsInWorld() && (go->HasQuest(questId) || go->HasInvolvedQuest(questId)))
                        return go;
                }
            }
        }

        if (AiObjectContext* context = ai->GetAiObjectContext())
        {
            std::list<ObjectGuid> const npcs = AI_VALUE(std::list<ObjectGuid>, "nearest npcs");
            for (ObjectGuid const& npcGuid : npcs)
            {
                if (Creature* creature = map->GetCreature(npcGuid))
                {
                    if (creature->IsInWorld() && (creature->HasQuest(questId) || creature->HasInvolvedQuest(questId)))
                        return creature;
                }
            }

            std::list<ObjectGuid> const gos = AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");
            for (ObjectGuid const& goGuid : gos)
            {
                if (GameObject* go = map->GetGameObject(goGuid))
                {
                    if (go->IsInWorld() && (go->HasQuest(questId) || go->HasInvolvedQuest(questId)))
                        return go;
                }
            }
        }

        return nullptr;
    }
}

bool AcceptAllQuestsAction::ProcessQuest(Player* requester, Quest const* quest, WorldObject* questGiver)
{
    if (AcceptQuest(requester, quest, questGiver->GetObjectGuid()))
    {
        if (sPlayerbotAIConfig.globalSoundEffects)
            bot->PlayDistanceSound(620);
        return true;
    }

    return false;
}

bool AcceptQuestAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (!requester)
        return false;

    Player *bot = ai->GetBot();
    uint64 guid = 0;
    uint32 quest = 0;

    std::string text = event.getParam();
    PlayerbotChatHandler ch(requester);
    quest = ch.extractQuestId(text);

    bool hasAccept = false;

    if (event.getPacket().empty())
    {
        std::list<ObjectGuid> npcs = AI_VALUE(std::list<ObjectGuid>, "nearest npcs");
        for (std::list<ObjectGuid>::iterator i = npcs.begin(); i != npcs.end(); i++)
        {
            Unit* unit = ai->GetUnit(*i);
            if (unit && quest && unit->HasQuest(quest))
            {
                guid = unit->GetObjectGuid().GetRawValue();
                break;
            }
            if (unit && text == "*" && bot->GetDistance(unit) <= INTERACTION_DISTANCE)
                hasAccept |= QuestAction::ProcessQuests(unit);
        }
        std::list<ObjectGuid> gos = AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");
        for (std::list<ObjectGuid>::iterator i = gos.begin(); i != gos.end(); i++)
        {
            GameObject* go = ai->GetGameObject(*i);
            if (go && quest && go->HasQuest(quest))
            {
                guid = go->GetObjectGuid().GetRawValue();
                break;
            }
            if (go && text == "*" && go->IsSpawned() && go->IsWithinDistInMap(bot, go->GetInteractionDistance()))
                hasAccept |= QuestAction::ProcessQuests(go);
        }
    }
    else
    {
        WorldPacket& p = event.getPacket();
        p.rpos(0);
        p >> guid >> quest;
    }

    if (!quest || !guid)
        return false;

    Quest const* qInfo = sObjectMgr.GetQuestTemplate(quest);
    if (!qInfo)
        return false;

    hasAccept |= AcceptQuest(requester, qInfo, guid);

    if (hasAccept)
        sPlayerbotAIConfig.logEvent(ai, "AcceptQuestAction", qInfo->GetTitle(), std::to_string(qInfo->GetQuestId()));

    return hasAccept;
}

bool AcceptQuestShareAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    Player* bot = ai->GetBot();

    if (!ai->IsSafe(requester))
        requester = bot;

    WorldPacket& p = event.getPacket();
    p.rpos(0);
    uint32 quest;
    p >> quest;
    Quest const* qInfo = sObjectMgr.GetQuestTemplate(quest);

    if (!qInfo || !bot->GetDividerGuid())
        return false;

    quest = qInfo->GetQuestId();
    if( !bot->CanTakeQuest( qInfo, false ) )
    {
        // can't take quest
        bot->SetDividerGuid( ObjectGuid() );
        ai->TellError(requester, BOT_TEXT("quest_cant_take"));

        return false;
    }

    if( !bot->GetDividerGuid().IsEmpty() )
    {
        // send msg to quest giving player
        requester->SendPushToPartyResponse( bot, QUEST_PARTY_MSG_ACCEPT_QUEST );
        bot->SetDividerGuid( ObjectGuid() );
    }

    if( bot->CanAddQuest( qInfo, false ) )
    {
        WorldObject* questGiver = ResolveQuestGiver(ai, bot, requester, quest);
        bot->AddQuest( qInfo, questGiver );

        sPlayerbotAIConfig.logEvent(ai, "AcceptQuestShareAction", qInfo->GetTitle(), std::to_string(qInfo->GetQuestId()));

        if( bot->CanCompleteQuest( quest ) )
            bot->CompleteQuest( quest );

        // Runsttren: did not add typeid switch from WorldSession::HandleQuestgiverAcceptQuestOpcode!
        // I think it's not needed, cause typeid should be TYPEID_PLAYER - and this one is not handled
        // there and there is no default case also.

        if( qInfo->GetSrcSpell() > 0 )
        {
            bot->CastSpell( bot, qInfo->GetSrcSpell(),
#ifdef MANGOS
                    true
#endif
#ifdef CMANGOS
                    (uint32)0
#endif
            );
        }

        ai->TellPlayer(requester, BOT_TEXT("quest_accept"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
        return true;
    }

    return false;
}

bool ConfirmQuestAction::Execute(Event& event)
{
    Player *bot = ai->GetBot();
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

    WorldPacket& p = event.getPacket();
    p.rpos(0);
    uint32 quest;
    p >> quest;
    Quest const* qInfo = sObjectMgr.GetQuestTemplate(quest);
    
    if (!qInfo)
        return false;

    quest = qInfo->GetQuestId();
    if( !bot->CanTakeQuest( qInfo, false ) )
    {
        // can't take quest
        ai->TellError(requester, BOT_TEXT("quest_cant_take"));
        return false;
    }

    if( bot->CanAddQuest( qInfo, false ) )
    {
        if (qInfo->HasQuestFlag(QUEST_FLAGS_PARTY_ACCEPT))
            bot->AddQuest(qInfo, nullptr); //prevent double dbscript call if player is doing it
        else
        {
            WorldObject* questGiver = ResolveQuestGiver(ai, bot, requester, quest);
            bot->AddQuest(qInfo, questGiver);
        }

        if( bot->CanCompleteQuest( quest ) )
            bot->CompleteQuest( quest );

        if( qInfo->GetSrcSpell() > 0 )
        {
            bot->CastSpell( bot, qInfo->GetSrcSpell(),
#ifdef MANGOS
                    true
#endif
#ifdef CMANGOS
                    (uint32)0
#endif
            );
        }

        ai->TellPlayer(requester, BOT_TEXT("quest_accept"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
        return true;
    }

    return false;
}

bool QuestDetailsAction::Execute(Event& event)
{
    Player* bot = ai->GetBot();
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

    WorldPacket& p = event.getPacket();
    p.rpos(0);
    ObjectGuid guid;
    uint32 quest;
    p >> guid;
    p >> quest;
    Quest const* qInfo = sObjectMgr.GetQuestTemplate(quest);

    if (!qInfo)
        return false;

    quest = qInfo->GetQuestId();
    if (!bot->CanTakeQuest(qInfo, false))
    {
        // can't take quest
        ai->TellError(requester, BOT_TEXT("quest_cant_take"));
        return false;
    }

    if (bot->CanAddQuest(qInfo, false))
    {
        WorldObject* questGiver = ResolveQuestGiver(ai, bot, requester, quest, guid);
        bot->AddQuest(qInfo, questGiver);

        if (bot->CanCompleteQuest(quest))
            bot->CompleteQuest(quest);

        if (qInfo->GetSrcSpell() > 0)
        {
            bot->CastSpell(bot, qInfo->GetSrcSpell(),
#ifdef MANGOS
                true
#endif
#ifdef CMANGOS
                (uint32)0
#endif
            );
        }

        ai->TellPlayer(requester, BOT_TEXT("quest_accept"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
        return true;
    }

    return false;
}
