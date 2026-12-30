#pragma once
#include "playerbot/strategy/Value.h"
#include "playerbot/TravelNode.h"
#include <future>
#include <optional>

namespace ai
{
    enum class TransportRideState : uint8
    {
        NONE = 0,
        RIDE = 1
    };

    struct TransportRide
    {
        TransportRideState state = TransportRideState::NONE;
        uint32 entry = 0;
        ObjectGuid guid;
        uint32 startMs = 0;
        uint32 budgetMs = 0;
        uint32 riddenMs = 0;
        uint32 tickMs = 0;
        WorldPosition boardStop;
        WorldPosition exitStop;
        WorldPosition exitDock;
        uint32 nextWanderMs = 0;
        uint32 routeLostMs = 0;

        bool active() const { return state == TransportRideState::RIDE; }

        void clear()
        {
            state = TransportRideState::NONE;
            entry = 0;
            guid = ObjectGuid();
            startMs = 0;
            budgetMs = 0;
            riddenMs = 0;
            tickMs = 0;
            boardStop = WorldPosition();
            exitStop = WorldPosition();
            exitDock = WorldPosition();
            nextWanderMs = 0;
            routeLostMs = 0;
        }
    };

    class LastMovement
    {
    public:
        struct PendingAsyncPath
        {
            bool active = false;
            WorldPosition startPos;
            WorldPosition endPos;
            std::shared_future<TravelPath> future;

            void clear()
            {
                active = false;
                startPos = WorldPosition();
                endPos = WorldPosition();
                future = std::shared_future<TravelPath>();
            }
        };

        struct PendingAsyncFlee
        {
            bool active = false;
            ObjectGuid targetGuid;
            std::shared_future<std::optional<WorldPosition>> future;

            void clear()
            {
                active = false;
                targetGuid.Clear();
                future = std::shared_future<std::optional<WorldPosition>>();
            }
        };

        LastMovement()
        {
            clear();
        }

        LastMovement(LastMovement& other)
        {
            taxiNodes = other.taxiNodes;
            taxiMaster = other.taxiMaster;
            lastFollow = other.lastFollow;
            lastAreaTrigger = other.lastAreaTrigger;
            lastTransportEntry = other.lastTransportEntry;
            boardStop = other.boardStop;
            boardEntry = other.boardEntry;
            boardDeadlineMs = other.boardDeadlineMs;
            boardWaitMs = other.boardWaitMs;
            boardSpot = other.boardSpot;
            boardSpotStop = other.boardSpotStop;
            ride = other.ride;
            rideTotalMs = other.rideTotalMs;
            lastRideEntry = other.lastRideEntry;
            lastPath = other.lastPath;
            macroPath = other.macroPath;
            macroEndPos = other.macroEndPos;
            macroUpdatedMs = other.macroUpdatedMs;
            lastMoveShort = other.lastMoveShort;
            nextTeleport = other.nextTeleport;
            moveEvent = Event();
            pendingPath = other.pendingPath;
            pendingFlee = other.pendingFlee;
        }

        void clear()
        {
            lastPath.clear();
            clearMacroPath();
            lastFollow = NULL;
            lastAreaTrigger = 0;
            lastTransportEntry = 0;
            boardStop = WorldPosition();
            boardEntry = 0;
            boardWaitMs = 0;
            boardDeadlineMs = 0;
            boardSpot = WorldPosition();
            boardSpotStop = WorldPosition();
            ride.clear();
            rideTotalMs = 0;
            lastRideEntry = 0;
            lastFlee = 0;
            lastMoveShort = WorldPosition();
            lastFleeTo = WorldPosition();
            nextTeleport = 0;
            moveEvent = Event();
            pendingPath.clear();
            pendingFlee.clear();
        }

        void Set(Unit* lastFollow)
        {
            setPath(TravelPath());
            this->lastFollow = lastFollow;
        }

        void setPath(TravelPath path) { lastPath = path; }

        void setMacroPath(const TravelPath& path, const WorldPosition& endPos, uint32 nowMs)
        {
            macroPath = path;
            macroEndPos = endPos;
            macroUpdatedMs = nowMs;
        }

        void clearMacroPath()
        {
            macroPath.clear();
            macroEndPos = WorldPosition();
            macroUpdatedMs = 0;
        }
    public:
        std::vector<uint32> taxiNodes;
        ObjectGuid taxiMaster;
        Unit* lastFollow;
        uint32 lastAreaTrigger;
        uint32 lastTransportEntry;
        WorldPosition boardStop;
        uint32 boardEntry;
        uint32 boardWaitMs;
        uint32 boardDeadlineMs;
        WorldPosition boardSpot;
        WorldPosition boardSpotStop;
        TransportRide ride;
        uint32 rideTotalMs;
        uint32 lastRideEntry;
        time_t lastFlee;
        WorldPosition lastFleeTo;
        TravelPath lastPath;
        TravelPath macroPath;
        WorldPosition macroEndPos;
        uint32 macroUpdatedMs = 0;
        WorldPosition lastMoveShort;
        time_t nextTeleport;
        Event moveEvent;
        PendingAsyncPath pendingPath;
        PendingAsyncFlee pendingFlee;
    };

    class LastMovementValue : public ManualSetValue<LastMovement&>
    {
    public:
        LastMovementValue(PlayerbotAI* ai) : ManualSetValue<LastMovement&>(ai, data) {}
    private:
        LastMovement data = LastMovement();
    };

    class StayTimeValue : public ManualSetValue<time_t>
    {
    public:
        StayTimeValue(PlayerbotAI* ai) : ManualSetValue<time_t>(ai, 0) {}
    };

    class LastLongMoveValue : public CalculatedValue<WorldPosition>
    {
    public:
        LastLongMoveValue(PlayerbotAI* ai) : CalculatedValue<WorldPosition>(ai, "last long move", 30) {}

        WorldPosition Calculate() override;
    };


    class HomeBindValue : public CalculatedValue<WorldPosition>
    {
    public:
        HomeBindValue(PlayerbotAI* ai) : CalculatedValue<WorldPosition>(ai, "home bind", 30) {}

        WorldPosition Calculate() override;

        virtual std::string Format() override;
    };
}
