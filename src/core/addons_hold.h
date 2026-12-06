// Addons held off (hold, release) and noticed (notice, clear_notice) while a VanaCore feature does their job: addons.hpp
// says what each does. addons.cpp includes this in namespace vanacore::addons, after its anonymous namespace (g_lock, g_held,
// g_notices, find, lower, say, load, unload, tell_notice, g_depth), whose names it uses; it is no file of its own.
#pragma once

void hold(const std::string& name, const std::string& why)
{
    const std::lock_guard lock(g_lock);
    const std::string key = lower(name);
    Held* held = nullptr;
    for (Held& each : g_held)
        if (each.name == key)
            held = &each;
    if (held == nullptr) {
        g_held.push_back({key, why, false});
        held = &g_held.back();
    }
    held->why = why;
    Addon* const addon = find(key);
    if (addon == nullptr || addon->unload_requested)
        return;
    held->wanted = true;
    say(addon->display + " unloaded: " + why);
    if (g_depth == 0)
        unload(*addon, true);
    else
        addon->unload_requested = true;
}

void release(const std::string& name)
{
    const std::lock_guard lock(g_lock);
    const std::string key = lower(name);
    for (auto it = g_held.begin(); it != g_held.end(); ++it) {
        if (it->name != key)
            continue;
        const bool wanted = it->wanted;
        g_held.erase(it);
        if (wanted && find(key) == nullptr)
            load(key);
        return;
    }
}

void notice(const std::string& name, const std::string& why)
{
    const std::lock_guard lock(g_lock);
    const std::string key = lower(name);
    const auto found = std::find_if(g_notices.begin(), g_notices.end(), [&](const Notice& each) { return each.name == key; });
    if (found != g_notices.end())
        found->why = why;
    else
        g_notices.push_back({key, why});
    if (const Addon* addon = find(key))
        tell_notice(*addon);
}

void clear_notice(const std::string& name)
{
    const std::lock_guard lock(g_lock);
    const std::string key = lower(name);
    std::erase_if(g_notices, [&](const Notice& each) { return each.name == key; });
}
