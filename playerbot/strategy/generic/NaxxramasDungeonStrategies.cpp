
#include "playerbot/playerbot.h"
#include "NaxxramasDungeonStrategies.h"
#include "DungeonMultipliers.h"

using namespace ai;

void NaxxramasDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
	triggers.push_back(new TriggerNode(
		"start four horseman fight",
		NextAction::array(0, new NextAction("enable four horseman fight strategy", 100.0f), NULL)));

	triggers.push_back(new TriggerNode(
		"naxx frost protection potion ready",
		NextAction::array(0, new NextAction("frost protection potion", 100.0f), NULL)));

	triggers.push_back(new TriggerNode(
		"naxx shadow protection potion ready",
		NextAction::array(0, new NextAction("shadow protection potion", 95.0f), NULL)));

	triggers.push_back(new TriggerNode(
		"naxx nature protection potion ready",
		NextAction::array(0, new NextAction("nature protection potion", 95.0f), NULL)));
}

void NaxxramasDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
	triggers.push_back(new TriggerNode(
		"naxx frost protection potion ready",
		NextAction::array(0, new NextAction("frost protection potion", 100.0f), NULL)));

	triggers.push_back(new TriggerNode(
		"naxx shadow protection potion ready",
		NextAction::array(0, new NextAction("shadow protection potion", 95.0f), NULL)));

	triggers.push_back(new TriggerNode(
		"naxx nature protection potion ready",
		NextAction::array(0, new NextAction("nature protection potion", 95.0f), NULL)));

	triggers.push_back(new TriggerNode(
		"raid resistance gear ready",
		NextAction::array(0, new NextAction("equip upgrades", 90.0f), NULL)));
}

void NaxxramasDungeonStrategy::OnStrategyAdded(BotState state)
{
	Player* bot = ai ? ai->GetBot() : nullptr;
	if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
		ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
		bot->IsAlive() && !bot->IsInCombat())
	{
		ai->GetAiObjectContext()->ClearValues("item usage");
		ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
	}
}

void NaxxramasDungeonStrategy::OnStrategyRemoved(BotState state)
{
	Player* bot = ai ? ai->GetBot() : nullptr;
	if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
		ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
		bot->IsAlive() && !bot->IsInCombat())
	{
		ai->GetAiObjectContext()->ClearValues("item usage");
		ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
	}
}

void FourHorsemanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
	triggers.push_back(new TriggerNode(
		"void zone too close",
		NextAction::array(0, new NextAction("move away from void zone", 100.0f), NULL)));
}

void FourHorsemanFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
	triggers.push_back(new TriggerNode(
		"end four horseman fight",
		NextAction::array(0, new NextAction("disable four horseman fight strategy", 100.0f), NULL)));
}

void FourHorsemanFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
	triggers.push_back(new TriggerNode(
		"end four horseman fight",
		NextAction::array(0, new NextAction("disable four horseman fight strategy", 100.0f), NULL)));
}
