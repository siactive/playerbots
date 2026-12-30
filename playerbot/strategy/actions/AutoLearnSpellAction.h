#pragma once


#include "playerbot/playerbot.h"
#include "playerbot/strategy/Action.h"

namespace ai
{
    class AutoLearnSpellAction : public Action {
    public:
        AutoLearnSpellAction(PlayerbotAI* ai, std::string name = "auto learn spell") : Action(ai, name) {}
        
    public:
        virtual bool Execute(Event& event) override;
        virtual bool isUsefulWhenStunned() override { return true; }
        static void LearnWeaponSkills(Player* bot, std::ostringstream* out = nullptr);
        static void SyncShamanTotemItems(Player* bot, std::ostringstream* out = nullptr);
        static void SyncArtisanSecondaryProfessions(Player* bot, std::ostringstream* out = nullptr);
        static void SyncPrimaryProfessionSpecializations(Player* bot, std::ostringstream* out = nullptr);
        static void SyncDungeonKeyItems(Player* bot, std::ostringstream* out = nullptr);
        static void SyncNeutralHarborTaxiNodes(Player* bot);

    private: 
        void LearnSpells(std::ostringstream* out);
        void LearnTrainerSpells(std::ostringstream* out);
        void LearnQuestSpells(std::ostringstream* out);
        void LearnDroppedSpells(std::ostringstream* out);
        void GetClassQuestItem(Quest const* quest, std::ostringstream* out);
        bool LearnSpell(uint32 spellId, std::ostringstream* out);
        bool LearnSpellFromSpell(uint32 spellId, std::ostringstream* out);
        bool IsValidSpell(uint32 spellId);
        bool IsTeachingSpellListedAsSpell(uint32 spellId);
    };
}
