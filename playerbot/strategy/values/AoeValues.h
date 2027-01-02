#pragma once
#include "playerbot/strategy/Value.h"
#include <vector>

namespace ai
{
    class AoePositionValue : public CalculatedValue<WorldLocation>
	{
	public:
        AoePositionValue(PlayerbotAI* ai) : CalculatedValue<WorldLocation>(ai, "aoe position") {}

	public:
        virtual WorldLocation Calculate();
    };

    class AoeCountValue : public CalculatedValue<uint8>
	{
	public:
        AoeCountValue(PlayerbotAI* ai) : CalculatedValue<uint8>(ai, "aoe count") {}

	public:
        static std::list<ObjectGuid> FindMaxDensity(Player* bot, float range = 100.0f);
        static bool HasBreakableCCOrCcMarkNearby(PlayerbotAI* ai, Unit* center, float radius);
        virtual uint8 Calculate() override;
    };

    struct HostileDynamicAoe
    {
        float x            = 0.0f;
        float y            = 0.0f;
        float z            = 0.0f;
        float radius       = 0.0f;
        bool  affectingBot = false;
    };

    class HasAreaDebuffValue : public BoolCalculatedValue, public Qualified
    {
    public:
        HasAreaDebuffValue(PlayerbotAI* ai) : BoolCalculatedValue(ai), Qualified() {}

        Unit* GetTarget()
        {
            AiObjectContext* ctx = AiObject::context;

            return ai->GetUnit(ctx->GetValue<ObjectGuid>(qualifier)->Get());
        }
        static void CollectHostileDynamicAoes(PlayerbotAI* ai, std::vector<HostileDynamicAoe>& outAoes);
        static bool IsPointInHostileDynamicAoe(const std::vector<HostileDynamicAoe>& aoes, float x, float y, float z, float extraMargin = 0.0f);
        virtual bool Calculate() override;
    };
}
