#pragma once
#include <cstdarg>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <iosfwd>
#include <set>
#include <list>
#include <map>
#include <unordered_map>
#include <vector>

namespace ai
{
    class Qualified
    {
    public:
        Qualified() {};
        Qualified(const std::string& qualifier) : qualifier(qualifier) {}
        Qualified(int32 qualifier1) { Qualify(qualifier1); }

    public:
        virtual void Qualify(int32 qualifier) { std::ostringstream out; out << qualifier; this->qualifier = out.str(); }
        virtual void Qualify(const std::string& qualifier) { this->qualifier = qualifier; }
        std::string getQualifier() const { return qualifier; }
        void Reset() { qualifier.clear(); }

        static std::string MultiQualify(const std::vector<std::string>& qualifiers, const std::string& separator, const std::string_view brackets = "{}")
        { 
            std::stringstream out;
            for (uint8 i = 0; i < qualifiers.size(); i++)
            {
                const std::string& qualifier = qualifiers[i];
                if (i == qualifiers.size() - 1)
                {
                    out << qualifier;
                }
                else
                {
                    out << qualifier << separator;
                }
            }

            if (brackets.empty())
            {
                return out.str();
            }
            else
            {
                return brackets[0] + out.str() + brackets[1];
            }
        }

        static std::vector<std::string> getMultiQualifiers(const std::string& qualifier1, const std::string& separator, const std::string_view brackets = "{}")
        { 
            std::vector<std::string> result;

            std::string view = qualifier1;

            if(view.find(brackets[0]) == 0)
                view = qualifier1.substr(1, qualifier1.size()-2);

            size_t last = 0; 
            size_t next = 0; 

            if (view.find(brackets[0]) == std::string::npos)
            {
                while ((next = view.find(separator, last)) != std::string::npos)
                {

                    result.push_back((std::string)view.substr(last, next - last));
                    last = next + separator.length();
                }

                result.push_back(view.substr(last));
            }
            else
            {
                int8 level = 0;
                std::string sub;
                while (next < view.size() || level < 0)
                {
                    if (view[next] == brackets[0])
                        level++;
                    else if (view[next] == brackets[1])
                        level--;
                    else if (!level && view.substr(next, separator.size()) == separator)
                    {
                        result.push_back(sub);
                        sub.clear();
                        next += separator.size();
                        continue;
                    }
                    
                    sub += view[next];

                    next++;
                }

                result.push_back(sub);
            }

            return result;
        }

        static bool isValidNumberString(const std::string& str)
        {
            bool valid = !str.empty();
            if (valid)
            {
                // Check for sign character at the beginning
                size_t start = 0;
                if (str[0] == '+' || str[0] == '-')
                {
                    start = 1;
                }

                // Loop through each character to check if it's a digit
                for (size_t i = start; i < str.size(); ++i) 
                {
                    if (!std::isdigit(str[i])) 
                    {
                        // Non-numeric character found
                        valid = false;
                        break;
                    }
                }
            }

            return valid;
        }
        
        static int32 getMultiQualifierInt(const std::string& qualifier1, uint32 pos, const std::string& separator)
        { 
            std::vector<std::string> qualifiers = getMultiQualifiers(qualifier1, separator);
            if (qualifiers.size() > pos && isValidNumberString(qualifiers[pos]))
            {
                return stoi(qualifiers[pos]);
            }

            return 0;
        }

        static std::string getMultiQualifierStr(const std::string& qualifier1, uint32 pos, const std::string& separator)
        { 
            std::vector<std::string> qualifiers = getMultiQualifiers(qualifier1, separator);
            return (qualifiers.size() > pos) ? qualifiers[pos] : "";
        }
    
    protected:
        std::string qualifier;
    };

    struct TransparentStringHash
    {
        using is_transparent = void;
        size_t operator()(std::string_view sv) const noexcept
        {
            return std::hash<std::string_view>{}(sv);
        }
    };

    template <class T>
    class NamedObjectFactory
    {
    protected:
        using ActionCreator = std::function<T* (PlayerbotAI* ai)>;
        using CreatorMap = std::unordered_map<std::string, ActionCreator, TransparentStringHash, std::equal_to<>>;
        CreatorMap creators;
        bool shared;
        bool supportsSiblings;

    public:
        NamedObjectFactory(bool shared = false, bool supportsSiblings = false) :
            shared(shared), supportsSiblings(supportsSiblings) {}
        virtual ~NamedObjectFactory() = default;

        T* Create(std::string_view name, PlayerbotAI* ai) const
        {
            size_t const pos = name.find("::");
            auto it = creators.find(name.substr(0, pos));
            if (it == creators.end())
                return nullptr;

            T* object = it->second(ai);
            if (object == nullptr)
                return nullptr;

            if (pos != std::string_view::npos && pos + 2 < name.size())
            {
                if (auto* q = dynamic_cast<Qualified*>(object))
                    q->Qualify(std::string(name.substr(pos + 2)));
            }

            return object;
        }

        bool HasExactCreator(std::string_view name) const
        {
            return creators.find(name) != creators.end();
        }

        void GetSupportedKeys(std::set<std::string>& keys) const
        {
            for (const auto& entry : creators)
                keys.insert(entry.first);
        }

        bool IsShared() const { return shared; }
        bool IsSupportsSiblings() const { return supportsSiblings; }
    };


    template <class T>
    class NamedObjectContext
    {
    public:
        using CreatedMap = std::unordered_map<std::string, T*, TransparentStringHash, std::equal_to<>>;

        NamedObjectContext(const NamedObjectFactory<T>* factory, bool shared = false, bool supportsSiblings = false) :
            factory(factory), shared(shared), supportsSiblings(supportsSiblings) {}

        T* FindCreated(std::string_view name) const
        {
            if (!created)
                return nullptr;
            auto const it = created->find(name);
            return (it != created->end()) ? it->second : nullptr;
        }

        T* Create(const std::string& name, PlayerbotAI* ai)
        {
            if (created)
            {
                auto const it = created->find(name);
                if (it != created->end())
                    return it->second;
            }

            if (!factory)
                return nullptr;

            // Check the immutable factory before touching `created` so misses never insert nullptr tombstones.
            T* object = factory->Create(name, ai);
            if (!object)
                return nullptr;

            if (!created)
                created = std::make_unique<CreatedMap>();

            auto [it, inserted] = created->emplace(name, object);
            if (!inserted)
            {
                delete object;
                return it->second;
            }
            return object;
        }

        virtual ~NamedObjectContext()
        {
            Clear();
        }

        void Clear()
        {
            if (!created)
                return;

            for (auto& entry : *created)
            {
                delete entry.second;
            }

            created->clear();
        }

        void Erase(const std::string& name)
        {
            if (!created)
                return;

            auto const it = created->find(name);
            if (it != created->end())
            {
                delete it->second;
                created->erase(it);
            }
        }

        void Update()
        {
            if (!created)
                return;

            std::vector<T*> objs;
            objs.reserve(created->size());
            for (const auto& entry : *created)
            {
                if (entry.second)
                    objs.push_back(entry.second);
            }
            for (T* obj : objs)
                obj->Update();
        }

        void Reset()
        {
            if (!created)
                return;

            std::vector<T*> objs;
            objs.reserve(created->size());
            for (const auto& entry : *created)
            {
                if (entry.second)
                    objs.push_back(entry.second);
            }
            for (T* obj : objs)
                obj->Reset();
        }

        bool HasExactCreator(std::string_view name) const
        {
            return factory && factory->HasExactCreator(name);
        }

        void GetSupportedKeys(std::set<std::string>& keys) const
        {
            if (factory)
                factory->GetSupportedKeys(keys);
        }

        bool IsShared() const { return shared; }
        bool IsSupportsSiblings() const { return supportsSiblings; }

        bool IsCreated(std::string_view name) const { return created && created->find(name) != created->end(); }

        std::set<std::string> GetCreated() const
        {
            std::set<std::string> keys;
            if (created)
            {
                for (const auto& entry : *created)
                    keys.insert(entry.first);
            }
            return keys;
        }

    protected:
        const NamedObjectFactory<T>* factory;
        std::unique_ptr<CreatedMap> created;
        bool shared;
        bool supportsSiblings;
    };

    template <class T> class NamedObjectContextList
    {
    public:
        virtual ~NamedObjectContextList()
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                if (!context->IsShared())
                    delete context;
            }
        }

        void Add(NamedObjectContext<T>* context)
        {
            contexts.push_back(context);
        }

        template <class FactoryT>
        void AddFlyweight()
        {
            static const FactoryT s_factory;
            contexts.push_back(new NamedObjectContext<T>(&s_factory, s_factory.IsShared(), s_factory.IsSupportsSiblings()));
        }

        T* FindObject(const std::string& name) const
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                T* object = context->FindCreated(name);
                if (object) return object;
            }
            return NULL;
        }

        T* GetObject(const std::string& name, PlayerbotAI* ai)
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                T* object = context->Create(name, ai);
                if (object) return object;
            }
            return NULL;
        }

        void Update()
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                if (!context->IsShared())
                    context->Update();
            }
        }

        void Reset()
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                context->Reset();
            }
        }

        std::set<std::string> GetSiblings(const std::string& name) const
        {
            std::set<std::string> siblings;
            for (NamedObjectContext<T>* context : contexts)
            {
                if (context->IsSupportsSiblings() && context->HasExactCreator(name))
                {
                    std::set<std::string> supported;
                    context->GetSupportedKeys(supported);
                    supported.erase(name);
                    siblings.insert(supported.begin(), supported.end());
                }
            }

            return siblings;
        }

        void GetSupportedKeys(std::set<std::string>& keys) const
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                context->GetSupportedKeys(keys);
            }
        }

        bool IsCreated(const std::string& name) const
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                if (context->IsCreated(name))
                    return true;
            }
            return false;
        }

        std::set<std::string> GetCreated() const
        {
            std::set<std::string> result;

            for (NamedObjectContext<T>* context : contexts)
            {
                std::set<std::string> createdKeys = context->GetCreated();
                result.insert(createdKeys.begin(), createdKeys.end());
            }
            return result;
        }

        void Erase(const std::string& name)
        {
            for (NamedObjectContext<T>* context : contexts)
            {
                context->Erase(name);
            }
        }

    private:
        std::vector<NamedObjectContext<T>*> contexts;
    };

    template <class T>
    class NamedObjectFactoryList
    {
    public:
        void Add(const NamedObjectFactory<T>* sharedFactory)
        {
            if (sharedFactory)
                factories.push_back(sharedFactory);
        }

        template <class FactoryT>
        void AddShared()
        {
            static const FactoryT s_factory;
            factories.push_back(&s_factory);
        }

        T* GetObject(std::string_view name, PlayerbotAI* ai) const
        {
            for (auto it = factories.rbegin(); it != factories.rend(); ++it)
            {
                if (T* obj = (*it)->Create(name, ai))
                    return obj;
            }
            return nullptr;
        }

    private:
        std::vector<const NamedObjectFactory<T>*> factories;
    };
};
