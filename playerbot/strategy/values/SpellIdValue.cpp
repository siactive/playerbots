
#include <algorithm>
#include <cmath>
#include <vector>
#include "playerbot/playerbot.h"
#include "SpellIdValue.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Spells/Spell.h"
#include "Spells/SpellMgr.h"
#ifdef MANGOSBOT_TWO
#include "Entities/Vehicle.h"
#endif

using namespace ai;

SpellIdValue::SpellIdValue(PlayerbotAI* ai) : CalculatedValue<uint32>(ai, "spell id", 10), Qualified()
{
}

VehicleSpellIdValue::VehicleSpellIdValue(PlayerbotAI* ai) : CalculatedValue<uint32>(ai, "vehicle spell id"), Qualified()
{
}

uint32 SpellIdValue::Calculate()
{
    std::string namepart = qualifier;
    ItemIds itemIds = ChatHelper::parseItems(namepart);

    PlayerbotChatHandler handler(bot);
    uint32 extractedSpellId = handler.extractSpellId(namepart);
    if (extractedSpellId)
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(extractedSpellId);
        if (pSpellInfo) namepart = pSpellInfo->SpellName[0];
    }

    const auto& ids = chat->SpellIds(namepart);

    char firstSymbol = 'x';
    int spellLength = 0;
    std::wstring wnamepart;

    if (ids.empty())
    {
        //sLog.outError("Please add spell %s to spell list", namepart.c_str());
        if (!Utf8toWStr(namepart, wnamepart))
            return 0;

        wstrToLower(wnamepart);
        firstSymbol = tolower(namepart[0]);
        spellLength = wnamepart.length();
    }

    int loc = bot->GetSession()->GetSessionDbcLocale();

    std::set<uint32> spellIds;
    for (PlayerSpellMap::iterator itr = bot->GetSpellMap().begin(); itr != bot->GetSpellMap().end(); ++itr)
    {
        uint32 spellId = itr->first;

        if (!ids.empty())
        {
            if (std::find(ids.begin(), ids.end(), spellId) == ids.end())
                continue;
        }

        if (itr->second.state == PLAYERSPELL_REMOVED || itr->second.disabled || IsPassiveSpell(spellId))
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        if (pSpellInfo->Effect[0] == SPELL_EFFECT_LEARN_SPELL)
            continue;

        bool useByItem = false;
        for (int i = 0; i < 3; ++i)
        {
            if (pSpellInfo->Effect[i] == SPELL_EFFECT_CREATE_ITEM && itemIds.find(pSpellInfo->EffectItemType[i]) != itemIds.end())
            {
                useByItem = true;
                break;
            }
        }

        if (ids.empty())
        {
            char* spellName = pSpellInfo->SpellName[loc];
            if (!useByItem && (tolower(spellName[0]) != firstSymbol || strlen(spellName) != spellLength || !Utf8FitTo(spellName, wnamepart)))
                continue;
        }

        spellIds.insert(spellId);
    }

    Pet* pet = bot->GetPet();
    if (spellIds.empty() && pet)
    {
        for (PetSpellMap::const_iterator itr = pet->m_spells.begin(); itr != pet->m_spells.end(); ++itr)
        {
            uint32 spellId = itr->first;
            if (!ids.empty())
            {
                if (std::find(ids.begin(), ids.end(), spellId) == ids.end())
                    continue;
            }

            if(itr->second.state == PETSPELL_REMOVED)
                continue;

            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!pSpellInfo)
                continue;

            if (pSpellInfo->Effect[0] == SPELL_EFFECT_LEARN_SPELL)
                continue;

            if (ids.empty())
            {
                char* spellName = pSpellInfo->SpellName[loc];
                if (tolower(spellName[0]) != firstSymbol || strlen(spellName) != spellLength || !Utf8FitTo(spellName, wnamepart))
                    continue;
            }

            spellIds.insert(spellId);
        }
    }

    if (spellIds.empty()) return 0;

    int saveMana = (int) round(AI_VALUE(double, "mana save level"));
    int rank = 1;
    int highestRank = 0;
    int highestSpellId = 0;
    int lowestRank = 0;
    int lowestSpellId = 0;
    // Bots shouldn't derank buff spells (Fortitude, Mark of the Wild, Totems, Blessings etc.)
    // Quickest way is instant and not damage or healing
    bool isBuff = false;

    auto parseSpellRank = [](uint32 spellId) -> int
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            return 0;

        std::string rankStr = pSpellInfo->Rank[0];
        size_t i = 0;
        for (; i < rankStr.length(); i++) { if (isdigit(rankStr[i])) break; }
        rankStr = rankStr.substr(i, rankStr.length() - i);
        return atoi(rankStr.c_str());
    };

    for (std::set<uint32>::reverse_iterator itr = spellIds.rbegin(); itr != spellIds.rend(); ++itr)
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(*itr);
        if (!pSpellInfo)
            continue;
        uint32 castingTime = pSpellInfo->CastingTimeIndex;
        bool damageOrHeal = false;
        bool resurrect = false;
        for (int32 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; i++)
        {
            if (pSpellInfo->Effect[i] == SPELL_EFFECT_RESURRECT ||
                pSpellInfo->Effect[i] == SPELL_EFFECT_RESURRECT_NEW ||
                pSpellInfo->Effect[i] == SPELL_EFFECT_SELF_RESURRECT)
            {
                resurrect = true;
                break;
            }
            if (PlayerbotAI::IsHealSpell(pSpellInfo) ||
                pSpellInfo->Effect[i] == SPELL_EFFECT_HEAL || pSpellInfo->Effect[i] == SPELL_EFFECT_SCHOOL_DAMAGE ||
                pSpellInfo->Effect[i] == SPELL_EFFECT_PERSISTENT_AREA_AURA || 
               (pSpellInfo->Effect[i] == SPELL_EFFECT_APPLY_AURA && (pSpellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_DAMAGE ||
                pSpellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_HEAL)))
            {
                damageOrHeal = true;
                break;
            }
        }
        if (resurrect || (!damageOrHeal && castingTime <= 1))
        {
            isBuff = true;
            break;
        }     
    }

    if (saveMana <= 1 || isBuff)
    {
        for (std::set<uint32>::reverse_iterator itr = spellIds.rbegin(); itr != spellIds.rend(); ++itr)
        {
            int id = parseSpellRank(*itr);

            if (!id)
            {
                highestSpellId = *itr;
                continue;
            }

            if (!highestRank || id > highestRank)
            {
                highestRank = id;
                highestSpellId = *itr;
            }

            if (!lowestRank || (lowestRank && id < lowestRank))
            {
                lowestRank = id;
                lowestSpellId = *itr;
            }
        }
    }
    else
    {
        std::vector<uint32> rankedSpells(spellIds.begin(), spellIds.end());
        std::sort(rankedSpells.begin(), rankedSpells.end(), [&](uint32 a, uint32 b) {
            int ra = parseSpellRank(a);
            int rb = parseSpellRank(b);
            if (ra != rb)
                return ra > rb;
            return a > b;
        });

        for (uint32 sid : rankedSpells)
        {
            if (!highestSpellId) highestSpellId = sid;
            if (saveMana == rank) return sid;
            lowestSpellId = sid;
            rank++;
        }
    }

    return saveMana > 1 && !isBuff ? lowestSpellId : highestSpellId;
}

uint32 VehicleSpellIdValue::Calculate()
{
#ifdef MANGOSBOT_TWO
    TransportInfo* transportInfo = bot->GetTransportInfo();
    if (!transportInfo || !transportInfo->IsOnVehicle())
        return 0;

    Unit* vehicle = (Unit*)transportInfo->GetTransport();
    if (!vehicle || !vehicle->IsAlive())
        return 0;

    // do not allow if no spells
    VehicleSeatEntry const* seat = vehicle->GetVehicleInfo()->GetSeatEntry(transportInfo->GetTransportSeat());
    if (!seat || !seat->HasFlag(SEAT_FLAG_CAN_CAST))
        return 0;

    std::string namepart = qualifier;

    PlayerbotChatHandler handler(bot);
    uint32 extractedSpellId = handler.extractSpellId(namepart);
    if (extractedSpellId)
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(extractedSpellId);
        if (pSpellInfo) namepart = pSpellInfo->SpellName[0];
    }

    std::wstring wnamepart;

    if (!Utf8toWStr(namepart, wnamepart))
        return 0;

    wstrToLower(wnamepart);
    char firstSymbol = tolower(namepart[0]);
    int spellLength = wnamepart.length();

    int loc = bot->GetSession()->GetSessionDbcLocale();

    //Creature* creature = static_cast<Creature*>(vehicle);
    std::vector<uint32> spells = vehicle->GetCharmSpells();
    for (uint32 x = 0; x < CREATURE_MAX_SPELLS; ++x)
    {
        uint32 spellId = spells[x];

        if (spellId == 2)
            continue;
        if (IsPassiveSpell(spellId))
            continue;
        else
        {
            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!pSpellInfo)
                continue;

            char* spellName = pSpellInfo->SpellName[loc];
            if (tolower(spellName[0]) != firstSymbol || strlen(spellName) != spellLength || !Utf8FitTo(spellName, wnamepart))
                continue;

            return spellId;
        }
    }
#endif

    return 0;
}

namespace
{
    int ParseSpellRankNumber(uint32 spellId)
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            return 0;

        std::string rankStr = pSpellInfo->Rank[0];
        size_t i = 0;
        for (; i < rankStr.length(); ++i)
        {
            if (isdigit(static_cast<unsigned char>(rankStr[i])))
                break;
        }
        if (i >= rankStr.length())
            return 0;
        return atoi(rankStr.c_str() + i);
    }

    void CollectKnownSpellRanks(PlayerbotAI* ai, Player* bot, const std::string& lowerName, std::set<uint32>& outIds)
    {
        const auto& ids = ai->GetChatHelper()->SpellIds(lowerName);
        int loc = bot->GetSession()->GetSessionDbcLocale();
        char firstSymbol = 'x';
        int spellLength = 0;
        std::wstring wnamepart;

        if (!ids.empty())
        {
            for (uint32 spellId : ids)
            {
                PlayerSpellMap::const_iterator itr = bot->GetSpellMap().find(spellId);
                if (itr == bot->GetSpellMap().end())
                    continue;

                if (itr->second.state == PLAYERSPELL_REMOVED || itr->second.disabled || IsPassiveSpell(spellId))
                    continue;

                const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
                if (!pSpellInfo || pSpellInfo->Effect[0] == SPELL_EFFECT_LEARN_SPELL)
                    continue;

                outIds.insert(spellId);
            }
            return;
        }

        if (!Utf8toWStr(lowerName, wnamepart))
            return;
        wstrToLower(wnamepart);
        firstSymbol = tolower(static_cast<unsigned char>(lowerName[0]));
        spellLength = static_cast<int>(wnamepart.length());

        for (PlayerSpellMap::const_iterator itr = bot->GetSpellMap().begin(); itr != bot->GetSpellMap().end(); ++itr)
        {
            uint32 spellId = itr->first;
            if (itr->second.state == PLAYERSPELL_REMOVED || itr->second.disabled || IsPassiveSpell(spellId))
                continue;

            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!pSpellInfo || pSpellInfo->Effect[0] == SPELL_EFFECT_LEARN_SPELL)
                continue;

            char* spellName = pSpellInfo->SpellName[loc];
            if (!spellName || tolower(static_cast<unsigned char>(spellName[0])) != firstSymbol ||
                static_cast<int>(strlen(spellName)) != spellLength || !Utf8FitTo(spellName, wnamepart))
                continue;

            outIds.insert(spellId);
        }
    }

    uint32 GetHighestSpellIdByRank(const std::set<uint32>& spellIds)
    {
        uint32 highestSpellId = 0;
        int highestRank = 0;
        for (uint32 sid : spellIds)
        {
            int rank = ParseSpellRankNumber(sid);
            if (!highestSpellId || rank > highestRank || (rank == highestRank && sid > highestSpellId))
            {
                highestRank = rank;
                highestSpellId = sid;
            }
        }
        return highestSpellId;
    }

#ifdef MANGOSBOT_ZERO
    SpellEntry const* ResolvePaladinHealCoeffSpell(SpellEntry const* spellInfo, bool& outIsHolyLight, bool& outIsFlashOfLight)
    {
        outIsHolyLight = false;
        outIsFlashOfLight = false;
        if (!spellInfo || spellInfo->SpellFamilyName != SPELLFAMILY_PALADIN)
            return spellInfo;

        if (spellInfo->SpellIconID == 70) // Holy Light (EffectScriptEffect -> sub-spell)
        {
            outIsHolyLight = true;
            uint32 healSpellId = 19968;
            switch (spellInfo->Id)
            {
                case 635: healSpellId = 19982; break; // Rank 1
                case 639: healSpellId = 19981; break; // Rank 2
                case 647: healSpellId = 19980; break; // Rank 3
                default:  healSpellId = 19968; break; // Rank 4+
            }
            if (SpellEntry const* sub = sServerFacade.LookupSpellInfo(healSpellId))
                return sub;
        }
        else if (spellInfo->SpellIconID == 242) // Flash of Light (EffectScriptEffect -> sub-spell)
        {
            outIsFlashOfLight = true;
            if (SpellEntry const* sub = sServerFacade.LookupSpellInfo(19993))
                return sub;
        }
        return spellInfo;
    }
#endif
}

bool ai::IsDownrankableHealSpell(SpellEntry const* spellInfo, const std::string& lowerSpellName)
{
    if (!spellInfo)
        return false;

    if (spellInfo->HasAttribute(SPELL_ATTR_EX_USE_ALL_MANA))
        return false;

    if (spellInfo->RecoveryTime >= 15000 || spellInfo->CategoryRecoveryTime >= 15000)
        return false;

    if (lowerSpellName == "power word: shield" ||
        lowerSpellName == "lay on hands" ||
        lowerSpellName == "swiftmend" ||
        lowerSpellName == "desperate prayer" ||
        lowerSpellName == "holy shock" ||
        lowerSpellName == "gift of the naaru" ||
        lowerSpellName == "cannibalize")
        return false;

    for (int32 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; ++i)
    {
        if (spellInfo->Effect[i] == SPELL_EFFECT_RESURRECT ||
            spellInfo->Effect[i] == SPELL_EFFECT_RESURRECT_NEW ||
            spellInfo->Effect[i] == SPELL_EFFECT_SELF_RESURRECT)
            return false;
    }

    return PlayerbotAI::IsHealSpell(spellInfo);
}

float ai::EstimateIncomingDamagePerSec(Unit* target)
{
    if (!target || !target->IsInCombat())
        return 0.0f;

    float dps = 0.0f;
    for (Unit* attacker : target->getAttackers())
    {
        if (!attacker || !sServerFacade.IsAlive(attacker) || !attacker->CanReachWithMeleeAttack(target))
            continue;

        float avgHit = (attacker->GetFloatValue(UNIT_FIELD_MINDAMAGE) + attacker->GetFloatValue(UNIT_FIELD_MAXDAMAGE)) * 0.5f;
        uint32 swingMs = attacker->GetAttackTime(BASE_ATTACK);
        if (swingMs < 1000)
            swingMs = 2000;

        dps += avgHit * (1000.0f / float(swingMs));
    }
    return dps;
}

uint32 ai::EstimateSpellHealAmount(Player* caster, Unit* target, SpellEntry const* spellInfo, uint32* outDirectHeal, uint32* outHotTotal)
{
    if (outDirectHeal)
        *outDirectHeal = 0;
    if (outHotTotal)
        *outHotTotal = 0;

    if (!caster || !spellInfo)
        return 0;

    SpellSchoolMask const schoolMask = GetSpellSchoolMask(spellInfo);
    bool ignoreCasterMods = spellInfo->HasAttribute(SPELL_ATTR_EX3_IGNORE_CASTER_MODIFIERS);
    bool hasDmgClass = spellInfo->DmgClass != SPELL_DAMAGE_CLASS_NONE;

    int32 doneFlat = (!ignoreCasterMods && hasDmgClass) ? caster->SpellBaseHealingBonusDone(schoolMask) : 0;
    float doneMod = 1.0f;
    if (!ignoreCasterMods)
    {
        Unit::AuraList const& mHealingDonePct = caster->GetAurasByType(SPELL_AURA_MOD_HEALING_DONE_PERCENT);
        for (Aura* aura : mHealingDonePct)
            doneMod *= (100.0f + aura->GetModifier()->m_amount) / 100.0f;
    }

    int32 takenFlat = (target && hasDmgClass) ? target->SpellBaseHealingBonusTaken(schoolMask) : 0;
    float takenMod = 1.0f;
    if (target)
    {
        float minVal = float(target->GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT));
        if (minVal)
            takenMod *= (100.0f + minVal) / 100.0f;
        float maxVal = float(target->GetMaxPositiveAuraModifier(SPELL_AURA_MOD_HEALING_PCT));
        if (maxVal)
            takenMod *= (100.0f + maxVal) / 100.0f;
    }

    bool isHolyLight = false;
    bool isFlashOfLight = false;
    SpellEntry const* coeffSpellInfo = spellInfo;
#ifdef MANGOSBOT_ZERO
    coeffSpellInfo = ResolvePaladinHealCoeffSpell(spellInfo, isHolyLight, isFlashOfLight);
    if (target && (isHolyLight || isFlashOfLight))
    {
        static uint32 const bolIds[4] = { 19977, 19978, 19979, 25890 };
        SpellEffectIndex bolEff = isHolyLight ? EFFECT_INDEX_0 : EFFECT_INDEX_1;
        int32 bestBol = 0;
        for (uint32 bolId : bolIds)
        {
            if (Aura* bol = target->GetAura(bolId, bolEff))
            {
                if (bol->GetModifier()->m_amount > bestBol)
                    bestBol = bol->GetModifier()->m_amount;
            }
        }
        takenFlat += bestBol;
    }
#endif

    uint32 directHeal = 0;
    uint32 hotTotal = 0;
    int32 totalBonus = doneFlat + takenFlat;

    for (int32 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; ++i)
    {
        uint32 eff = spellInfo->Effect[i];
        bool isDirect = (eff == SPELL_EFFECT_HEAL) || ((isHolyLight || isFlashOfLight) && eff == SPELL_EFFECT_SCRIPT_EFFECT);
        if (isDirect)
        {
            float base = float(spellInfo->EffectBasePoints[i] + 1);
            if (spellInfo->EffectDieSides[i] > 1)
                base += float(spellInfo->EffectDieSides[i] - 1) * 0.5f;

            float coeff = coeffSpellInfo->effectBonusCoefficient[i];
            float amount = (base + float(totalBonus) * coeff) * doneMod * takenMod;
            if (amount > 0.0f)
                directHeal += uint32(amount);
        }
        else if ((eff == SPELL_EFFECT_APPLY_AURA || eff == SPELL_EFFECT_APPLY_AREA_AURA_PARTY) &&
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_HEAL)
        {
            int32 amp = spellInfo->EffectAmplitude[i];
            int32 dur = GetSpellDuration(spellInfo);
            int32 ticks = (amp > 0 && dur > 0) ? std::max(1, dur / amp) : 1;

            float tickBase = float(spellInfo->EffectBasePoints[i] + 1);
            float coeff = coeffSpellInfo->effectBonusCoefficient[i];
            float tickAmount = (tickBase + float(totalBonus) * coeff) * doneMod * takenMod;
            if (tickAmount > 0.0f)
                hotTotal += uint32(tickAmount * float(ticks));
        }
    }

    if (outDirectHeal)
        *outDirectHeal = directHeal;
    if (outHotTotal)
        *outHotTotal = hotTotal;

    return directHeal + hotTotal;
}

uint32 ai::SelectBestHealSpellId(PlayerbotAI* ai, Player* bot, Unit* target, const std::string& spellName, bool isAoeHeal)
{
    if (!ai || !bot || !target || spellName.empty())
        return 0;

    if (!sPlayerbotAIConfig.smartHealerDownranking)
        return ai->GetAiObjectContext()->GetValue<uint32>("spell id", spellName)->Get();

    std::string lowerName = spellName;
    strToLower(lowerName);

    std::set<uint32> primaryIds;
    CollectKnownSpellRanks(ai, bot, lowerName, primaryIds);
    if (primaryIds.empty())
        return 0;

    uint32 highestPrimaryId = GetHighestSpellIdByRank(primaryIds);
    SpellEntry const* highestPrimaryInfo = sServerFacade.LookupSpellInfo(highestPrimaryId);
    if (!highestPrimaryInfo)
        return 0;

    if (!IsDownrankableHealSpell(highestPrimaryInfo, lowerName))
        return highestPrimaryId;

    // Build candidate pool. On Vanilla Priests, treat Lesser Heal / Heal / Greater Heal as one rank ladder.
    std::set<uint32> candidateIds = primaryIds;
#ifdef MANGOSBOT_ZERO
    if (lowerName == "greater heal")
    {
        CollectKnownSpellRanks(ai, bot, "heal", candidateIds);
        CollectKnownSpellRanks(ai, bot, "lesser heal", candidateIds);
    }
    else if (lowerName == "heal")
    {
        CollectKnownSpellRanks(ai, bot, "lesser heal", candidateIds);
    }
#endif

    // Respect manual `savemana <N>` override if explicitly set > 1
    int saveMana = static_cast<int>(std::round(ai->GetAiObjectContext()->GetValue<double>("mana save level")->Get()));
    int maxAllowedPrimaryRank = 0;
    if (saveMana > 1)
    {
        std::vector<uint32> primarySorted(primaryIds.begin(), primaryIds.end());
        std::sort(primarySorted.begin(), primarySorted.end(), [](uint32 a, uint32 b) {
            int ra = ParseSpellRankNumber(a);
            int rb = ParseSpellRankNumber(b);
            if (ra != rb)
                return ra > rb;
            return a > b;
        });
        size_t idx = std::min(static_cast<size_t>(saveMana - 1), primarySorted.size() - 1);
        maxAllowedPrimaryRank = ParseSpellRankNumber(primarySorted[idx]);
    }

    bool innerFocus = bot->HasAura(14751); // Inner Focus: 0 mana, +25% crit
    bool divineFavor = bot->HasAura(20216); // Divine Favor: 100% crit (1.5x heal in Classic)
    bool naturesSwiftness = (bot->HasAura(17116) || bot->HasAura(16188)) &&
        (lowerName == "healing touch" || lowerName == "regrowth" || lowerName == "healing wave" || lowerName == "chain heal");
    bool forceMaxRank = innerFocus || naturesSwiftness;
    float critMult = divineFavor ? 1.5f : 1.0f;

    uint32 curMana = bot->GetPower(POWER_MANA);
    uint32 maxMana = bot->GetMaxPower(POWER_MANA);
    float manaPct = maxMana ? (100.0f * float(curMana) / float(maxMana)) : 100.0f;

    struct HealCandidate
    {
        uint32 spellId = 0;
        uint32 directHeal = 0;
        uint32 hotTotal = 0;
        float effectiveHeal = 0.0f;
        uint32 manaCost = 0;
        uint32 castTimeMs = 0;
    };

    std::vector<HealCandidate> affordable;
    affordable.reserve(candidateIds.size());
    bool anyDirect = false;
    uint32 maxCastTimeMs = 0;

    for (uint32 sid : candidateIds)
    {
        if (!bot->IsSpellReady(sid))
            continue;

        // Apply manual `savemana` cap on primary spell ranks (and drop higher-tier ranks when capping)
        if (saveMana > 1 && maxAllowedPrimaryRank > 0)
        {
            if (primaryIds.find(sid) != primaryIds.end())
            {
                int r = ParseSpellRankNumber(sid);
                if (r > maxAllowedPrimaryRank)
                    continue;
            }
            else
            {
                // Keep lower-tier Priest heals allowed when stepping down Greater Heal / Heal
                continue;
            }
        }

        SpellEntry const* info = sServerFacade.LookupSpellInfo(sid);
        if (!info)
            continue;

        uint32 manaCost = innerFocus ? 0 : Spell::CalculatePowerCost(info, bot, nullptr, nullptr, false);
        if (manaCost > curMana)
            continue;

        uint32 directHeal = 0;
        uint32 hotTotal = 0;
        EstimateSpellHealAmount(bot, target, info, &directHeal, &hotTotal);
        if (directHeal == 0 && hotTotal == 0)
            continue;

        float effHeal = 0.0f;
        if (directHeal > 0 && hotTotal > 0)
            effHeal = float(directHeal) * critMult + float(hotTotal) * 0.55f; // Regrowth: direct + partial HoT credit
        else if (directHeal > 0)
            effHeal = float(directHeal) * critMult;
        else
            effHeal = float(hotTotal);

        uint32 castMs = GetSpellCastTime(info, bot);
        if (directHeal > 0)
            anyDirect = true;
        if (castMs > maxCastTimeMs)
            maxCastTimeMs = castMs;

        affordable.push_back({ sid, directHeal, hotTotal, effHeal, manaCost, castMs });
    }

    if (affordable.empty())
        return 0;

    if (forceMaxRank)
    {
        auto best = std::max_element(affordable.begin(), affordable.end(), [](const HealCandidate& a, const HealCandidate& b) {
            if (a.effectiveHeal != b.effectiveHeal)
                return a.effectiveHeal < b.effectiveHeal;
            return a.spellId < b.spellId;
        });
        return best->spellId;
    }

    // Compute target HP deficit & expected incoming damage during cast
    bool inCombat = bot->IsInCombat() || target->IsInCombat();
    float desiredHeal = 0.0f;
    float hpPct = 100.0f;

    if (isAoeHeal)
    {
        std::vector<float> deficits;
        Group* group = bot->GetGroup();
        float maxDist = 30.0f;
        bool sameSubgroupOnly = (lowerName == "prayer of healing" || lowerName == "tranquility");
        if (lowerName == "tranquility")
            maxDist = 20.0f;
        else if (lowerName == "chain heal")
            maxDist = 40.0f;

        if (group)
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || !sServerFacade.IsAlive(member) || member->GetMapId() != bot->GetMapId())
                    continue;
                if (sameSubgroupOnly && !bot->IsInGroup(member, true))
                    continue;
                if (sServerFacade.GetDistance2d(bot, member) > maxDist)
                    continue;
                if (lowerName == "chain heal" && member != target && sServerFacade.GetDistance2d(target, member) > 15.0f)
                    continue;
                if (member->GetMaxHealth() > member->GetHealth() && member->GetHealthPercent() < 95.0f)
                    deficits.push_back(float(member->GetMaxHealth() - member->GetHealth()));
            }
        }

        if (!deficits.empty())
        {
            std::sort(deficits.begin(), deficits.end(), std::greater<float>());
            float sum = 0.0f;
            for (float d : deficits)
                sum += d;
            float avg = sum / float(deficits.size());
            float refDeficit = (deficits.size() >= 2) ? std::max(avg, deficits[0] * 0.75f) : deficits[0];
            desiredHeal = refDeficit * (inCombat ? 1.12f : 1.05f);
        }
        else if (target->GetMaxHealth() > target->GetHealth())
        {
            desiredHeal = float(target->GetMaxHealth() - target->GetHealth()) * (inCombat ? 1.12f : 1.05f);
        }
    }
    else
    {
        uint32 curHp = target->GetHealth();
        uint32 maxHp = target->GetMaxHealth();
        float deficit = (maxHp > curHp) ? float(maxHp - curHp) : 0.0f;
        hpPct = maxHp ? (100.0f * float(curHp) / float(maxHp)) : 100.0f;
        bool isTank = target->IsPlayer() && PlayerbotAI::IsTank((Player*)target);
        bool isHot = !anyDirect;

        if (!inCombat)
        {
            desiredHeal = deficit * 1.05f;
        }
        else
        {
            float incDps = EstimateIncomingDamagePerSec(target);
            float castSec = isHot ? (isTank ? 6.0f : 3.0f) : std::max(1.5f, float(maxCastTimeMs) / 1000.0f);
            float incCap = float(maxHp) * (isTank ? 0.45f : 0.30f);
            float inc = std::min(incDps * castSec * (isTank ? 1.0f : 0.6f), incCap);
            float mult = (hpPct < float(sPlayerbotAIConfig.criticalHealth))
                ? 1.25f
                : ((isTank && hpPct < float(sPlayerbotAIConfig.lowHealth)) ? 1.15f : 1.05f);
            desiredHeal = deficit * mult + inc;
        }
    }

    float coverFactor = (manaPct <= 25.0f && hpPct >= 40.0f && !isAoeHeal) ? 0.78f : 0.90f;
    float coverThreshold = desiredHeal * coverFactor;

    // Tier 1: pick the lowest mana-cost rank that covers the needed heal.
    const HealCandidate* bestCover = nullptr;
    for (const HealCandidate& c : affordable)
    {
        if (c.effectiveHeal < coverThreshold)
            continue;
        if (!bestCover ||
            c.manaCost < bestCover->manaCost ||
            (c.manaCost == bestCover->manaCost && c.effectiveHeal > bestCover->effectiveHeal) ||
            (c.manaCost == bestCover->manaCost && c.effectiveHeal == bestCover->effectiveHeal && c.spellId > bestCover->spellId))
        {
            bestCover = &c;
        }
    }
    if (bestCover)
        return bestCover->spellId;

    // Tier 2: no affordable rank reaches threshold; pick highest effective heal we can afford.
    const HealCandidate* bestMax = &affordable[0];
    for (size_t i = 1; i < affordable.size(); ++i)
    {
        const HealCandidate& c = affordable[i];
        if (c.effectiveHeal > bestMax->effectiveHeal ||
            (c.effectiveHeal == bestMax->effectiveHeal && c.manaCost < bestMax->manaCost) ||
            (c.effectiveHeal == bestMax->effectiveHeal && c.manaCost == bestMax->manaCost && c.spellId > bestMax->spellId))
        {
            bestMax = &c;
        }
    }
    return bestMax->spellId;
}
