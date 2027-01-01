#pragma once

#include "playerbot/PlayerbotAIAware.h"
#include "Maps/BotSenseState.h"
#include "Action.h"
#include "Value.h"
#include "NamedObjectContext.h"
#include "Strategy.h"
#include <set>

namespace ai
{
    class UntypedValue;
    template<class T> class Value;
}

namespace ai
{
    class AiObjectContext : public PlayerbotAIAware
    {
    public:
        AiObjectContext(PlayerbotAI* ai);
        virtual ~AiObjectContext() {}

    public:
        virtual Strategy* GetStrategy(const std::string& name) { GuardParallelSenseAccess(); return strategyContexts.GetObject(name, ai); }
        virtual std::set<std::string> GetSiblingStrategy(const std::string& name) { return strategyContexts.GetSiblings(name); }
        virtual Trigger* GetTrigger(const std::string& name) { GuardParallelSenseAccess(); return triggerContexts.GetObject(name, ai); }
        virtual Action* GetAction(const std::string& name) { GuardParallelSenseAccess(); return actionContexts.GetObject(name, ai); }
        virtual UntypedValue* GetUntypedValue(const std::string& name) { GuardParallelSenseAccess(); return valueContexts.GetObject(name, ai); }

        template<class T>
        Value<T>* GetValue(const std::string& name)
        {
            return dynamic_cast<Value<T>*>(GetUntypedValue(name));
        }

        template<class T>
        Value<T>* GetValue(const std::string& name, const std::string& param)
        {
            return GetValue<T>((std::string(name) + "::" + param));
        }

        template<class T>
        Value<T>* GetValue(const std::string& name, int32 param)
        {
        	std::ostringstream out; out << param;
            return GetValue<T>(name, out.str());
        }

        bool HasValue(const std::string& name)
        {
            GuardParallelSenseAccess();
            return valueContexts.IsCreated(name);
        }

        bool HasValue(const std::string& name, const std::string& param)
        {
            return HasValue((std::string(name) + "::" + param));
        }

        bool HasValue(const std::string& name, int32 param)
        {
            std::ostringstream out; out << param;
            return HasValue(name, out.str());
        }

        bool HasSupportedValue(const std::string& name)
        {
            std::string nameView = name;
            std::string qualifierView;
            if (size_t pos = nameView.find("::"); pos != std::string::npos)
            {
                qualifierView = nameView.substr(pos + 2);
                nameView = nameView.substr(0, pos);
            }

            std::set<std::string> supportedKeys;
            GetSupportedValues(supportedKeys);
            return supportedKeys.find(nameView) != supportedKeys.end();
        }

        std::set<std::string> GetValues()
        {
            GuardParallelSenseAccess();
            return valueContexts.GetCreated();
        }

        void GetSupportedStrategies(std::set<std::string>& strategies)
        {
            return strategyContexts.GetSupportedKeys(strategies);
        }

        void GetSupportedTriggers(std::set<std::string>& triggers)
        {
            return triggerContexts.GetSupportedKeys(triggers);
        }

        void GetSupportedActions(std::set<std::string>& actions)
        {
            return actionContexts.GetSupportedKeys(actions);
        }

        void GetSupportedValues(std::set<std::string>& values)
        {
            return valueContexts.GetSupportedKeys(values);
        }

        void ClearValues(std::string findName = "");

        void ClearExpiredValues(std::string findName = "", uint32 interval = 0);

        std::string FormatValues(std::string findName = "");

    public:
        virtual void Update();
        virtual void Reset();
        virtual void AddShared(NamedObjectContext<UntypedValue>* sharedValues)
        {
            valueContexts.Add(sharedValues);
        }
        std::list<std::string> Save();
        void Load(std::list<std::string> data);

        // Per-tick decision-phase value cache epoch (0 = uncached, >0 = active epoch).
        uint32 GetValueCacheEpoch() const { return m_valueCacheEpoch; }
        void BeginValueCacheEpoch()
        {
            uint32 next = ++m_nextValueCacheEpoch;
            if (next == 0)
                next = ++m_nextValueCacheEpoch;
            m_valueCacheEpoch = next;
        }
        void BumpValueCacheEpoch()
        {
            if (m_valueCacheEpoch != 0)
                BeginValueCacheEpoch();
        }
        void EndValueCacheEpoch() { m_valueCacheEpoch = 0; }

        class ScopedTickValueCache
        {
        public:
            explicit ScopedTickValueCache(AiObjectContext* ctx) : m_ctx(ctx), m_owned(false)
            {
                if (m_ctx && m_ctx->GetValueCacheEpoch() == 0)
                {
                    m_ctx->BeginValueCacheEpoch();
                    m_owned = true;
                }
            }
            ~ScopedTickValueCache()
            {
                if (m_ctx && m_owned)
                    m_ctx->EndValueCacheEpoch();
            }
            ScopedTickValueCache(const ScopedTickValueCache&) = delete;
            ScopedTickValueCache& operator=(const ScopedTickValueCache&) = delete;
        private:
            AiObjectContext* m_ctx;
            bool m_owned;
        };

        class ScopedPauseTickValueCache
        {
        public:
            explicit ScopedPauseTickValueCache(AiObjectContext* ctx) : m_ctx(ctx), m_wasActive(false)
            {
                if (m_ctx && m_ctx->GetValueCacheEpoch() != 0)
                {
                    m_ctx->EndValueCacheEpoch();
                    m_wasActive = true;
                }
            }
            ~ScopedPauseTickValueCache()
            {
                if (m_ctx && m_wasActive)
                    m_ctx->BeginValueCacheEpoch();
            }
            ScopedPauseTickValueCache(const ScopedPauseTickValueCache&) = delete;
            ScopedPauseTickValueCache& operator=(const ScopedPauseTickValueCache&) = delete;
        private:
            AiObjectContext* m_ctx;
            bool m_wasActive;
        };

        std::vector<std::string> performanceStack;
    protected:
        inline void GuardParallelSenseAccess() const
        {
            if (ai::IsInParallelBotSense() && ai != ai::g_parallelSenseOwner)
                CheckCrossBotParallelSenseAccess();
        }
        void CheckCrossBotParallelSenseAccess() const;

        uint32 m_valueCacheEpoch = 0;
        uint32 m_nextValueCacheEpoch = 0;

        NamedObjectContextList<Strategy> strategyContexts;
        NamedObjectContextList<Action> actionContexts;
        NamedObjectContextList<Trigger> triggerContexts;
        NamedObjectContextList<UntypedValue> valueContexts;
    };
}


#define AI_VALUE(type, name) context->GetValue<type>(name)->Get()
#define AI_VALUE2(type, name, param) context->GetValue<type>(name, param)->Get()

#define AI_VALUE_SAFE(type, name) context->GetValue<type>(name) ? context->GetValue<type>(name)->Get() : type()
#define AI_VALUE2_SAFE(type, name, param) context->GetValue<type>(name, param) ? context->GetValue<type>(name, param)->Get() : type()

#define AI_VALUE_LAZY(type, name) context->GetValue<type>(name)->LazyGet()
#define AI_VALUE2_LAZY(type, name, param) context->GetValue<type>(name, param)->LazyGet()

#define HAS_AI_VALUE(name) context->HasValue(name)
#define HAS_AI_VALUE2(name, param) context->HasValue(name, param)
#define AI_VALUE_EXISTS(type, name, emptyval) (HAS_AI_VALUE(name) ? AI_VALUE(type, name) : emptyval)
#define AI_VALUE2_EXISTS(type, name, param, emptyval) (HAS_AI_VALUE2(name, param) ? AI_VALUE2(type, name, param) : emptyval)

#define SET_AI_VALUE(type, name, value) context->GetValue<type>(name)->Set(value)
#define SET_AI_VALUE2(type, name, param, value) context->GetValue<type>(name, param)->Set(value)
#define RESET_AI_VALUE(type, name) context->GetValue<type>(name)->Reset()
#define RESET_AI_VALUE2(type, name, param) context->GetValue<type>(name, param)->Reset()

#define PAI_VALUE(type, name) player->GetPlayerbotAI()->GetAiObjectContext()->GetValue<type>(name)->Get()
#define PAI_VALUE2(type, name, param) player->GetPlayerbotAI()->GetAiObjectContext()->GetValue<type>(name, param)->Get()
#define SET_PAI_VALUE(type, name, value) player->GetPlayerbotAI()->GetAiObjectContext()->GetValue<type>(name)->Set(value)
#define SET_PAI_VALUE2(type, name, param, value) player->GetPlayerbotAI()->GetAiObjectContext()->GetValue<type>(name, param)->Set(value)
#define PHAS_AI_VALUE(name) player->GetPlayerbotAI()->GetAiObjectContext()->HasValue(name)
#define PHAS_AI_VALUE2(name, param) player->GetPlayerbotAI()->GetAiObjectContext()->HasValue(name, param)
#define MAI_VALUE(type, name) master->GetPlayerbotAI()->GetAiObjectContext()->GetValue<type>(name)->Get()
#define MAI_VALUE2(type, name, param) master->GetPlayerbotAI()->GetAiObjectContext()->GetValue<type>(name, param)->Get()

#define GAI_VALUE(type, name) sSharedObjectContext.GetValue<type>(name)->Get()
#define GAI_VALUE2(type, name, param) sSharedObjectContext.GetValue<type>(name, param)->Get()
#define SET_GAI_VALUE(type, name, value) sSharedObjectContext.GetValue<type>(name)->Set(value)
#define SET_GAI_VALUE2(type, name, param, value) sSharedObjectContext.GetValue<type>(name, param)->Set(value)

#define MEM_AI_VALUE(type, name) dynamic_cast<MemoryCalculatedValue<type>*>(context->GetUntypedValue(name))
#define LOG_AI_VALUE(type, name) dynamic_cast<LogCalculatedValue<type>*>(context->GetUntypedValue(name))