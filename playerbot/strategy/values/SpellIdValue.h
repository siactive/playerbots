#pragma once
#include "playerbot/strategy/Value.h"
#include "TargetValue.h"

namespace ai
{
    bool IsDownrankableHealSpell(SpellEntry const* spellInfo, const std::string& lowerSpellName);
    float EstimateIncomingDamagePerSec(Unit* target);
    uint32 EstimateSpellHealAmount(Player* caster, Unit* target, SpellEntry const* spellInfo, uint32* outDirectHeal = nullptr, uint32* outHotTotal = nullptr);
    uint32 SelectBestHealSpellId(PlayerbotAI* ai, Player* bot, Unit* target, const std::string& spellName, bool isAoeHeal = false);

    class SpellIdValue : public CalculatedValue<uint32>, public Qualified
	{
	public:
        SpellIdValue(PlayerbotAI* ai);
        virtual uint32 Calculate() override;
    };

    class VehicleSpellIdValue : public CalculatedValue<uint32>, public Qualified
    {
    public:
        VehicleSpellIdValue(PlayerbotAI* ai);
        virtual uint32 Calculate() override;
    };
}
