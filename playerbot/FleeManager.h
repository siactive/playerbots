#pragma once

#include "WorldPosition.h"
#include <optional>
#include <vector>

class Player;

namespace ai
{
    class Engine;

	

	class FleePoint {
	public:
        FleePoint(PlayerbotAI* ai, float x, float y, float z) : ai(ai), sumDistance(0.0f), minDistance(0.0f), score(0.0f) {
			this->x = x;
			this->y = y;
			this->z = z;
		}

	public:
		float x;
		float y;
		float z;

        float sumDistance;
        float minDistance;
        float score;

    private:
        PlayerbotAI* ai;
	};

    struct FleeEnemySnapshot
    {
        float x = 0.0f;
        float y = 0.0f;
        float zWithHeight = 0.0f;
        float ori = 0.0f;
    };

    struct FleeRequestSnapshot
    {
        uint32 mapId = 0;
        WorldPosition startPos;
        float maxAllowedDistance = 0.0f;
        float followDistance = 0.0f;
        float tooCloseDistance = 0.0f;
        float botCollisionHeight = 0.0f;
        bool forceMaxDistance = false;
        bool checkForEdges = false;
        bool inInstance = false;
        bool hasTarget = false;
        float targetX = 0.0f;
        float targetY = 0.0f;
        float targetZWithHeight = 0.0f;
        bool hasClearedBreadcrumb = false;
        float breadcrumbX = 0.0f;
        float breadcrumbY = 0.0f;
        float breadcrumbZ = 0.0f;
        std::vector<FleeEnemySnapshot> enemies;
    };

	class FleeManager
	{
	public:
        FleeManager(Player* bot, float maxAllowedDistance, float followAngle, bool forceMaxDistance = false, WorldPosition startPosition = WorldPosition()) {
			this->bot = bot;
			this->maxAllowedDistance = maxAllowedDistance;
			this->followAngle = followAngle;
            this->forceMaxDistance = forceMaxDistance;
			this->startPosition = startPosition ? startPosition : WorldPosition(bot);
		}

	public:
		bool CalculateDestination(float* rx, float* ry, float* rz);
        bool isUseful();

        static FleeRequestSnapshot BuildSnapshot(Player* bot, float maxAllowedDistance, bool forceMaxDistance, const WorldPosition& startPosition);
        static std::optional<WorldPosition> CalculateDestinationSnapshot(const FleeRequestSnapshot& req);

	private:
		void calculatePossibleDestinations(std::list<FleePoint*> &points);
		void calculateDistanceToCreatures(FleePoint *point);
		void cleanup(std::list<FleePoint*> &points);
		FleePoint* selectOptimalDestination(std::list<FleePoint*> &points);
		bool isBetterThan(FleePoint* point, FleePoint* other);
		bool isTooCloseToEdge(float x, float y, float z, float angle);

	private:
		Player* bot;
		float maxAllowedDistance;
		float followAngle;
        bool forceMaxDistance;
		WorldPosition startPosition;
	};

};
