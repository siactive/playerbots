#pragma once

#include "GenericActions.h"

namespace ai
{
    class LfmCommandAction : public ChatCommandAction
    {
    public:
        LfmCommandAction(PlayerbotAI* ai) : ChatCommandAction(ai, "lfm") {}
        virtual bool Execute(Event& event) override;
        virtual bool isUsefulWhenStunned() override { return true; }
    };
}
