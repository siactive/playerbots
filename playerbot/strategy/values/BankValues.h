#pragma once
#include "playerbot/strategy/Value.h"
#include "ItemUsageValue.h"

namespace ai
{
    class ShouldBankDepositValue : public BoolCalculatedValue
    {
    public:
        ShouldBankDepositValue(PlayerbotAI* ai) : BoolCalculatedValue(ai, "should bank deposit", 5) {}
        virtual bool Calculate() override;
    };

    class ShouldBankWithdrawValue : public BoolCalculatedValue
    {
    public:
        ShouldBankWithdrawValue(PlayerbotAI* ai) : BoolCalculatedValue(ai, "should bank withdraw", 5) {}
        virtual bool Calculate() override;
    };

}
