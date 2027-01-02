#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class Player;
class WorldPacket;

enum class LlmIntentKind : uint8_t
{
    InviteSpeaker = 1,
    OfferService  = 2,
    MemoryNote    = 3,
    AffinityNudge = 4
};

struct ParsedLlmIntent
{
    LlmIntentKind kind = LlmIntentKind::MemoryNote;
    std::string arg;
    int8_t delta = 0;
};

class PlayerbotLLMInterface
{
public:
    PlayerbotLLMInterface() {}
    static std::string SanitizeForJson(const std::string& input);

    static std::string Generate(const std::string& prompt, int timeOutSeconds, int maxGenerations, std::vector<std::string>& debugLines);

    static std::vector<std::string> ParseResponse(const std::string& response, const std::string& startPattern, const std::string& endPattern, const std::string& deletePattern, const std::string& splitPattern, std::vector<std::string>& debugLines, std::vector<ParsedLlmIntent>* outIntents = nullptr);

    // Strictly parses whitelisted [INTENT:...] tags and strips ALL [INTENT... tags (including malformed/unclosed) from text.
    static void ExtractAndStripLlmIntents(std::string& text, std::vector<ParsedLlmIntent>& outIntents);

    // Dedicated 2-thread Ollama worker pool (lazy-started only when LLMEnabled > 0; 0 threads when LLMEnabled == 0).
    static bool SubmitWorkerJob(std::function<void()> task, bool isAmbient = false);
    static void ScheduleDelayedPacket(uint32_t botGuidLow, WorldPacket&& packet, uint32_t delayMs);
    static void StopWorkerPool();

    static void LimitContext(std::string& context, int currentLength);

    static std::string BuildBotPersonaPrompt(Player const* bot, bool isRpgAmbient = false);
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

