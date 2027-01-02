#pragma once

#include "playerbot/strategy/Action.h"
#include "RpgAction.h"
#include "playerbot/GoalLease.h"
#include "playerbot/strategy/values/LastMovementValue.h"

namespace ai
{
    class TravelTarget;

    class ChooseRpgTargetAction : public Action {
    public:
        ChooseRpgTargetAction(PlayerbotAI* ai, std::string name = "choose rpg target") : Action(ai, name) {}

        virtual bool Execute(Event& event);
        virtual bool isUseful();

        static bool IsTownMaintenanceTravelTarget(PlayerbotAI* ai, TravelTarget const* target);
        static bool BuildOrRefreshTownErrandPlan(PlayerbotAI* ai, TravelTarget const* target);
        static void CompleteTownErrandPlan(PlayerbotAI* ai, bool expireTravelTarget = true);
        static bool IsTownErrandStepSatisfied(PlayerbotAI* ai, TownErrandStep step);
        static bool DoesTargetMatchTownErrandStep(PlayerbotAI* ai, GuidPosition guidP, TownErrandStep step);

        // Read-only, Stage A safe organic restock affordability helpers (zero conjuring).
        static uint32 GetMinAmmoRestockCopper(uint8 level);
        static uint32 GetMinSustenanceRestockCopper(uint8 level);
        static uint32 GetMinPoisonRestockCopper(uint8 level);
        static bool NeedsAffordableAmmoRestock(PlayerbotAI* ai, uint32 threshold = 150u);
        static bool NeedsAffordableSustenanceRestock(PlayerbotAI* ai);
        static bool NeedsAffordablePoisonRestock(PlayerbotAI* ai);
        static bool HasAffordableOrganicRestockNeed(PlayerbotAI* ai, uint32 ammoThreshold = 1000u);

        std::unordered_map<ObjectGuid, float> GetTargets(Player* requester, bool debug = false);

        std::string GetRpgActionReason(ObjectGuid target) { auto reason = rgpActionReason.find(target); if (reason != rgpActionReason.end())  return reason->second; return ""; }
    private:        
        float getMaxRelevance(GuidPosition guidP);
        bool HasSameTarget(ObjectGuid guid, uint32 max, std::list<ObjectGuid>& nearGuids);
        void PruneIgnoreList(std::set<ObjectGuid>& ignoreList, int32 activeWorkEntry, bool clearNonTravel);

        std::unordered_map <ObjectGuid, std::string> rgpActionReason;
        std::unordered_map<ObjectGuid, time_t> ignoreExpiry;
    };

    class ClearRpgTargetAction : public ChooseRpgTargetAction {
    public:
        ClearRpgTargetAction(PlayerbotAI* ai) : ChooseRpgTargetAction(ai, "clear rpg target") {}
    };

}