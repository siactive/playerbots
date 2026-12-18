
#include "playerbot/playerbot.h"
#include "GuildCreateActions.h"
#include "playerbot/RandomPlayerbotFactory.h"
#include "playerbot/LootObjectStack.h"
#ifndef MANGOSBOT_ZERO
#ifdef CMANGOS
#include "Arena/ArenaTeam.h"
#endif
#ifdef MANGOS
#include "ArenaTeam.h"
#endif
#endif
#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"
#include "Guilds/GuildMgr.h"

using namespace ai;

bool BuyPetitionAction::Execute(Event& event)
{
    if (!canBuyPetition(bot))
        return false;

    std::list<ObjectGuid> vendors = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("nearest npcs")->Get();
    bool vendored = false, result = false;
    for (std::list<ObjectGuid>::iterator i = vendors.begin(); i != vendors.end(); ++i)
    {
        ObjectGuid vendorguid = *i;
        Creature* pCreature = bot->GetNPCIfCanInteractWith(vendorguid, UNIT_NPC_FLAG_PETITIONER);
        if (!pCreature)
            continue;

        std::string guildName = RandomPlayerbotFactory::CreateRandomGuildName();
        if (guildName.empty())
            continue;

        WorldPacket data(CMSG_PETITION_BUY);

        data << pCreature->GetObjectGuid();
        data << uint32(0);
        data << uint64(0);
        data << guildName.c_str();
#ifdef MANGOSBOT_TWO
        data << std::string("");
#else
        data << uint32(0);
#endif
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint32(0);
        data << uint16(0);
        data << uint8(0);

#ifdef MANGOSBOT_TWO
        for (int i = 0; i < 10; ++i)
            data << std::string("");
#endif

        data << uint32(0); // index
        data << uint32(0);

        bot->GetSession()->HandlePetitionBuyOpcode(data);

        return true;
    }

    return false;
}

bool BuyPetitionAction::isUseful()
{
    return canBuyPetition(bot);
};

bool BuyPetitionAction::canBuyPetition(Player* bot)
{
    if (!sPlayerbotAIConfig.randomBotFormGuild)
        return false;

    if (sPlayerbotAIConfig.randomBotGuildCount > 0 && sGuildMgr.GetGuildsCount() >= sPlayerbotAIConfig.randomBotGuildCount)
        return false;

    if (bot->GetGuildId())
        return false;

    if (bot->GetGuildIdInvited())
        return false;    

    if (bot->HasItemCount(5863, 1))
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();

    if (ai->GetGuilderType() == GuilderType::SOLO)
        return false;

    if (ai->GetGrouperType() == GrouperType::SOLO)
        return false;

    if (!ai->HasStrategy("guild", BotState::BOT_STATE_NON_COMBAT))
        return false;

    uint32 cost = 1000; //GUILD_CHARTER_COST;

    if (AI_VALUE2(uint32, "free money for", uint32(NeedMoneyFor::guild)) < cost)
        return false;

    return true;
}

bool PetitionOfferAction::DestroyInvalidGuildCharters(Player* bot, PlayerbotAI* ai)
{
    if (!bot || !ai || ai::IsInParallelBotSense())
        return false;

    if (!bot->HasItemCount(5863, 1))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return false;

    std::string const charterQItem = ChatHelper::formatQItem(5863);
    RESET_AI_VALUE2(std::list<Item*>, "inventory items", charterQItem);
    std::list<Item*> petitions = AI_VALUE2(std::list<Item*>, "inventory items", charterQItem);
    if (petitions.empty())
        return false;

    bool destroyedAny = false;
    bool const inGuild = (bot->GetGuildId() != 0);

    for (Item* item : petitions)
    {
        if (!item)
            continue;

        uint8 const bagSlot = item->GetBagSlot();
        uint8 const slot = item->GetSlot();
        if (bot->GetItemByPos(bagSlot, slot) != item)
            continue;

        uint32 const petitionLowGuid = item->GetGUIDLow();
        bool destroyItem = false;
        bool deleteDbRows = false;

        if (inGuild)
        {
            destroyItem = true;
            auto queryResult = CharacterDatabase.PQuery("SELECT ownerguid FROM petition WHERE petitionguid = '%u'", petitionLowGuid);
            if (queryResult && queryResult->Fetch()[0].GetUInt32() == bot->GetGUIDLow())
                deleteDbRows = true;
        }
        else
        {
            auto queryResult = CharacterDatabase.PQuery("SELECT ownerguid, name FROM petition WHERE petitionguid = '%u'", petitionLowGuid);
            if (!queryResult)
            {
                destroyItem = true;
            }
            else
            {
                Field* fields = queryResult->Fetch();
                uint32 const ownerLowGuid = fields[0].GetUInt32();
                std::string const guildName = fields[1].GetCppString();

                if (ownerLowGuid != bot->GetGUIDLow())
                {
                    destroyItem = true;
                }
                else if (sGuildMgr.GetGuildByName(guildName) != nullptr)
                {
                    destroyItem = true;
                    deleteDbRows = true;
                }
            }
        }

        if (destroyItem)
        {
            bot->DestroyItem(bagSlot, slot, true);
            destroyedAny = true;

            if (deleteDbRows)
            {
                CharacterDatabase.BeginTransaction();
                CharacterDatabase.PExecute("DELETE FROM petition WHERE petitionguid = '%u'", petitionLowGuid);
                CharacterDatabase.PExecute("DELETE FROM petition_sign WHERE petitionguid = '%u'", petitionLowGuid);
                CharacterDatabase.CommitTransaction();
            }
        }
    }

    if (destroyedAny)
    {
        RESET_AI_VALUE2(std::list<Item*>, "inventory items", charterQItem);
        if (HAS_AI_VALUE2("item count", charterQItem))
            RESET_AI_VALUE2(uint32, "item count", charterQItem);
        if (HAS_AI_VALUE2("item count", "Hitem:5863:"))
            RESET_AI_VALUE2(uint32, "item count", "Hitem:5863:");
        if (HAS_AI_VALUE("petition signs"))
            RESET_AI_VALUE(uint8, "petition signs");
        if (HAS_AI_VALUE("can hand in petition"))
            RESET_AI_VALUE(bool, "can hand in petition");
        if (HAS_AI_VALUE("bag space"))
            RESET_AI_VALUE(uint8, "bag space");
    }

    return destroyedAny;
}

bool PetitionOfferAction::Execute(Event& event)
{
    DestroyInvalidGuildCharters(bot, ai);

    if (bot->GetGuildId() || !bot->HasItemCount(5863, 1))
        return false;

    std::list<Item*> petitions = AI_VALUE2(std::list<Item*>, "inventory items", chat->formatQItem(5863));

    if (petitions.empty())
        return false;

    Item* petition = petitions.front();
    if (!petition)
        return false;

    ObjectGuid guid = event.getObject();

    Player* master = GetMaster();
    if (!master)
    {
        if (!guid)
            guid = bot->GetSelectionGuid();
    }
    else {
        if (!guid)
            guid = master->GetSelectionGuid();
    }

    if (!guid)
        return false;

    Player* player = sObjectMgr.GetPlayer(guid);

    if (!player || player == bot || !player->GetSession())
        return false;

    if (player->GetGuildId() || player->GetGuildIdInvited())
        return false;

    WorldPacket data(CMSG_OFFER_PETITION);

#ifndef MANGOSBOT_ZERO
    data << uint32(0);
#endif
    data << petition->GetObjectGuid();
    data << guid;

    auto result = CharacterDatabase.PQuery("SELECT playerguid FROM petition_sign WHERE player_account = '%u' AND petitionguid = '%u'", player->GetSession()->GetAccountId(), petition->GetObjectGuid().GetCounter());

    if (result)
    {
        return false;
    }

    bot->GetSession()->HandleOfferPetitionOpcode(data);

    result = CharacterDatabase.PQuery("SELECT playerguid FROM petition_sign WHERE petitionguid = '%u'", petition->GetObjectGuid().GetCounter());
    uint8 signs = result ? (uint8)result->GetRowCount() : 0;

    context->GetValue<uint8>("petition signs")->Set(signs);

    return true;
};

bool PetitionOfferNearbyAction::Execute(Event& event)
{
    DestroyInvalidGuildCharters(bot, ai);

    if (bot->GetGuildId() || !bot->HasItemCount(5863, 1))
        return false;

    if (!sPlayerbotAIConfig.randomBotFormGuild)
        return false;

    uint32 found = 0;

    std::list<ObjectGuid> nearGuids = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("nearest friendly players")->Get();
    for (auto& i : nearGuids)
    {
        Player* player = sObjectMgr.GetPlayer(i);

        if (!player)
            continue;

        if (player->GetGuildId())
            continue;

        if (player->GetGuildIdInvited())
            continue;

        if (!sPlayerbotAIConfig.randomBotInvitePlayer && player->isRealPlayer())
            continue;

        PlayerbotAI* botAi = player->GetPlayerbotAI();

        if (botAi)
        {
            if (botAi->HasActivePlayerMaster()) //Do not invite alts of active players. 
                continue;
        }

        if (sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.sightDistance)
            continue;

        if (sPlayerbotAIConfig.inviteChat && sServerFacade.GetDistance2d(bot, player) < sPlayerbotAIConfig.spellDistance && (sRandomPlayerbotMgr.IsFreeBot(bot) || !ai->HasActivePlayerMaster()))
        {
            std::map<std::string, std::string> placeholders;
            placeholders["%name"] = player->GetName();

            if(urand(0,3))
                bot->Say(BOT_TEXT2("Hey %name do you want create a guild together?", placeholders), (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
            else
                bot->Say(BOT_TEXT2("Hey do you want to form a guild?", placeholders), (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
        }

        //Parse rpg target to quest action.
        WorldPacket p(CMSG_QUESTGIVER_ACCEPT_QUEST);
        p << i;
        p.rpos(0);

        Event petitionOfferEvent = Event("petition offer nearby", p);
        if (PetitionOfferAction::Execute(petitionOfferEvent))
            found++;
    }

    return found > 0;
};

bool PetitionTurnInAction::Execute(Event& event)
{
    PetitionOfferAction::DestroyInvalidGuildCharters(bot, ai);

    if (bot->GetGuildId() || !bot->HasItemCount(5863, 1))
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::list<ObjectGuid> vendors = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("nearest npcs")->Get();
    bool vendored = false, result = false;

    std::list<Item*> petitions = AI_VALUE2(std::list<Item*>, "inventory items", chat->formatQItem(5863));

    if (petitions.empty())
        return false;

    for (std::list<ObjectGuid>::iterator i = vendors.begin(); i != vendors.end(); ++i)
    {
        ObjectGuid vendorguid = *i;
        Creature* pCreature = bot->GetNPCIfCanInteractWith(vendorguid, UNIT_NPC_FLAG_PETITIONER);
        if (!pCreature)
            continue;

        Item* petition = petitions.front();

        if (!petition)
            return false;

        // The new guild or arena team and its signers, who can be on other maps,
        // are written in the world thread
        ObjectGuid petitionGuid = petition->GetObjectGuid();
        ai->RunInWorldThread([petitionGuid](Player* bot)
        {
            if (!bot->IsInWorld())
                return;

            WorldPacket data(CMSG_TURN_IN_PETITION, 8);
            data << petitionGuid;

            bot->GetSession()->HandleTurnInPetitionOpcode(data);

            if (bot->GetGuildId())
            {
                if (Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId()))
                {
                    uint32 st, cl, br, bc, bg;
                    bg = urand(0, 51);
                    bc = urand(0, 17);
                    cl = urand(0, 17);
                    br = urand(0, 7);
                    st = urand(0, 180);
                    guild->SetEmblem(st, cl, br, bc, bg);

                    //LANG_GUILD_VETERAN -> can invite, private and initiate -> personal note.
                    guild->SetRankRights(2, GR_RIGHT_GCHATLISTEN | GR_RIGHT_GCHATSPEAK | GR_RIGHT_INVITE | GR_RIGHT_EPNOTE);
                    guild->SetRankRights(3, GR_RIGHT_GCHATLISTEN | GR_RIGHT_GCHATSPEAK | GR_RIGHT_EPNOTE);
                    guild->SetRankRights(4, GR_RIGHT_GCHATLISTEN | GR_RIGHT_GCHATSPEAK | GR_RIGHT_EPNOTE);
                }
            }
        });

        return true;
    }

    //Select a new target to travel to. 
    TravelTarget newTarget = TravelTarget(ai);

    ai->TellDebug(requester, "Handing in guild petition", "debug travel");

    TravelTarget* oldTarget = AI_VALUE(TravelTarget*, "travel target");

    if (oldTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    if (oldTarget->GetDestination())
    {
        TravelDestination* dest = oldTarget->GetDestination();

        EntryTravelDestination* eDest = dynamic_cast<EntryTravelDestination*>(dest);

        if (eDest && eDest->HasNpcFlag(UNIT_NPC_FLAG_PETITIONER))
            return false;
    }

    oldTarget->SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);

    return ai->DoSpecificAction("request named travel target::petition", Event("can hand in petition"), true);
};

bool PetitionTurnInAction::isUseful()
{
    if (!sPlayerbotAIConfig.randomBotFormGuild)
        return false;

    if (!ai->HasStrategy("travel", BotState::BOT_STATE_NON_COMBAT))
        return false;

    if (!ChooseTravelTargetAction::isUseful())
        return false;

    bool inCity = false;
    AreaTableEntry const* areaEntry = GetAreaEntryByAreaID(sServerFacade.GetAreaId(bot));
    if (areaEntry)
    {
        if (areaEntry->zone)
            areaEntry = GetAreaEntryByAreaID(areaEntry->zone);

        if (areaEntry && areaEntry->flags & AREA_FLAG_CAPITAL)
            inCity = true;
    }

    return inCity && !bot->GetGuildId() && bot->HasItemCount(5863, 1) && AI_VALUE(uint8, "petition signs") >= sWorld.getConfig(CONFIG_UINT32_MIN_PETITION_SIGNS) && !AI_VALUE(bool, "travel target traveling");
};

bool BuyTabardAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    bool canBuy = ai->DoSpecificAction("buy", Event("buy tabard", "|cHitem:5976:|r"),true);

    if (canBuy && AI_VALUE2(uint32, "item count", chat->formatQItem(5976)))
        return true;

    TravelTarget* oldTarget = AI_VALUE(TravelTarget*, "travel target");

    if (oldTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    if (oldTarget->GetDestination())
    {
        TravelDestination* dest = oldTarget->GetDestination();

        EntryTravelDestination* eDest = dynamic_cast<EntryTravelDestination*>(dest);

        if (eDest && eDest->HasNpcFlag(UNIT_NPC_FLAG_TABARDDESIGNER))
            return false;
    }

    return ai->DoSpecificAction("request named travel target::tabard", Event("can buy tabard"), true);  
};

bool BuyTabardAction::isUseful()
{
    if (!ai->HasStrategy("travel", BotState::BOT_STATE_NON_COMBAT))
        return false;

    if (!ai->AllowActivity(TRAVEL_ACTIVITY))
        return false;

    if (bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()))
        if (ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("guard", BotState::BOT_STATE_NON_COMBAT))
            return false;

    if (AI_VALUE(bool, "has available loot"))
    {
        LootObject lootObject = AI_VALUE(LootObjectStack*, "available loot")->GetLoot(ai->GetRange("loot"));
        if (lootObject.IsLootPossible(bot))
            return false;
    }

    bool inCity = false;
    AreaTableEntry const* areaEntry = GetAreaEntryByAreaID(sServerFacade.GetAreaId(bot));
    if (areaEntry)
    {
        if (areaEntry->zone)
            areaEntry = GetAreaEntryByAreaID(areaEntry->zone);

        if (areaEntry && areaEntry->flags & AREA_FLAG_CAPITAL)
            inCity = true;
    }

    return inCity && bot->GetGuildId() && !AI_VALUE2(uint32, "item count", chat->formatQItem(5976)) && AI_VALUE2(uint32, "free money for", uint32(NeedMoneyFor::guild)) >= 10000 && !AI_VALUE(bool, "travel target traveling");
};