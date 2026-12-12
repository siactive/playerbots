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
    static bool TryClaimResponderSlot(uint32_t msgType, const std::string& chanName, uint32_t senderGuidLow, const std::string& msg, bool isFromBot, uint32_t maxResponders, uint32_t& outSlotIndex);
private:
    std::atomic<int> generationCount = 0;
};

#define sPlayerbotLLMInterface MaNGOS::Singleton<PlayerbotLLMInterface>::Instance()

