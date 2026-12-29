#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

class PlayerbotLLMInterface
{
public:
    PlayerbotLLMInterface() {}
    static std::string SanitizeForJson(const std::string& input);

    static std::string Generate(const std::string& prompt, int timeOutSeconds, int maxGenerations, std::vector<std::string>& debugLines);

    static std::vector<std::string> ParseResponse(const std::string& response, const std::string& startPattern, const std::string& endPattern, const std::string& deletePattern, const std::string& splitPattern, std::vector<std::string>& debugLines);

    static void LimitContext(std::string& context, int currentLength);

    static std::string BuildBotPersonaPrompt(uint32_t botGuidLow, uint8_t race, uint8_t cls, uint8_t level, bool isRpgAmbient = false);
    static std::string BuildAmbientGeneralTopicPrompt(uint8_t cls, uint8_t level, bool isCapitalCity, bool darkmoonActive = false, bool fishingActive = false, bool winterVeilActive = false);
    static std::string BuildAmbientGuildTopicPrompt(uint8_t cls, uint8_t level, bool inDungeon, const std::string& guildName, bool darkmoonActive = false, bool fishingActive = false, bool winterVeilActive = false);
    static bool TryClaimResponderSlot(uint32_t msgType, const std::string& chanName, uint32_t senderGuidLow, const std::string& msg, bool isFromBot, uint32_t minResponders, uint32_t maxResponders, uint32_t botToBotCooldownSec, uint32_t& outSlotIndex);
    static bool CanBotJoinOrStartReplyWave(uint32_t msgType, const std::string& chanName, uint32_t senderGuidLow, const std::string& msg, uint32_t botToBotCooldownSec);
    static void TouchChannelActivity(uint32_t msgType, const std::string& chanName, bool setBotToBotCooldown = false);
    static time_t SecondsSinceChannelActivity(uint32_t msgType, const std::string& chanName);
    static bool TryClaimReactiveEventSlot(const std::string& scopeKey, uint32_t botGuidLow, uint32_t scopeCooldownSec, uint32_t botCooldownSec);
    static std::string BuildReactiveEventTopicPrompt(const std::string& eventKind, const std::string& details);
private:
    std::atomic<int> generationCount = 0;
};

#define sPlayerbotLLMInterface MaNGOS::Singleton<PlayerbotLLMInterface>::Instance()

