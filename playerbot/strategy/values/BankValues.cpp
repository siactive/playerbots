
#include "playerbot/playerbot.h"
#include "BankValues.h"
#include "ItemCountValue.h"
#include "Guilds/Guild.h"
#include "Guilds/GuildMgr.h"
#include "playerbot/strategy/values/GuildValues.h"

using namespace ai;

bool ShouldBankDepositValue::Calculate()
{
    if (AI_VALUE(uint8, "bank space") > 80)
        return false;

    // Check if we have items worth banking
    uint32 toBankCount = AI_VALUE2(uint32, "item count", "usage " + std::to_string((uint8)ItemUsage::ITEM_USAGE_BANK));

    if (toBankCount == 0)
        return false;

    return true;
}

bool ShouldBankWithdrawValue::Calculate()
{
    if (AI_VALUE(uint8, "bag space") > 80)
        return false;

    uint32 inBankCount = AI_VALUE2(uint32, "bank item count", "all");
    uint32 stayInBankCount = AI_VALUE2(uint32, "bank item count", "usage " + std::to_string((uint8)ItemUsage::ITEM_USAGE_BANK));

    if (inBankCount == stayInBankCount)
        return false;    

    return true;
}

