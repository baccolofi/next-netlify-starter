#include "LinkHub.h"

using namespace juce;

LinkHub& LinkHub::get()
{
    static LinkHub hub;
    return hub;
}

std::shared_ptr<LinkHub::Endpoint> LinkHub::registerEndpoint (const String& name)
{
    const ScopedLock sl (lock);
    auto e = std::make_shared<Endpoint>();
    e->id = nextId++;
    e->name = name;
    endpoints.push_back (e);
    ++generation;
    return e;
}

void LinkHub::unregisterEndpoint (const std::shared_ptr<Endpoint>& e)
{
    const ScopedLock sl (lock);
    endpoints.erase (std::remove (endpoints.begin(), endpoints.end(), e), endpoints.end());
    ++generation;
}

void LinkHub::rename (const std::shared_ptr<Endpoint>& e, const String& newName)
{
    const ScopedLock sl (lock);
    e->name = newName;
    ++generation;
}

StringArray LinkHub::getOtherNames (uint32 selfId) const
{
    const ScopedLock sl (lock);
    StringArray names;
    for (auto& e : endpoints)
        if (e->id != selfId)
            names.addIfNotAlreadyThere (e->name);
    return names;
}

std::vector<std::shared_ptr<LinkHub::Endpoint>> LinkHub::resolve (const StringArray& names, uint32 selfId) const
{
    const ScopedLock sl (lock);
    std::vector<std::shared_ptr<Endpoint>> out;
    for (auto& e : endpoints)
        if (e->id != selfId && names.contains (e->name))
            out.push_back (e);
    return out;
}
