#include "addonmsg.hpp"

#include <lua.hpp>

#include <cctype>
#include <deque>
#include <mutex>
#include <string_view>
#include <utility>

#include "addons.hpp"
#include "lua_api.hpp"

namespace vanacore::addonmsg {
namespace {

struct Message {
    std::string to, from, topic;
    std::shared_ptr<const Value> data; // (null: no data)
    size_t cost = 0;                   // what it holds, about (capture's cost)
};

struct Notice {
    bool loaded = true;
    std::string name, source, version;
};

std::mutex g_lock; // the queues (an addon may send from an event raised off the game thread)
std::deque<Message> g_messages;
size_t g_queued_bytes = 0; // the messages' costs, summed (kMaxQueuedBytes)
std::deque<Notice> g_notices;

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// How much of the limits one message has used
struct Budget {
    size_t values = 0;
    size_t bytes = 0;
};

bool copy(lua_State* L, int index, Value& out, int depth, Budget& budget, std::string& why);

bool copy_table(lua_State* L, int table, Value& out, int depth, Budget& budget, std::string& why)
{
    if (depth >= kMaxDepth) {
        why = "tables nested more than " + std::to_string(kMaxDepth) + " deep (a table that holds itself?)";
        return false;
    }
    if (lua_checkstack(L, 4) == 0) {
        why = "out of Lua stack";
        return false;
    }
    out.kind = Value::Kind::Table;
    lua_pushnil(L);
    while (lua_next(L, table) != 0) {
        const int key_type = lua_type(L, -2);
        if (key_type != LUA_TSTRING && key_type != LUA_TNUMBER && key_type != LUA_TBOOLEAN) {
            why = std::string("a table key that's a ") + lua_typename(L, key_type) + " (only strings, numbers and "
                  "booleans can be keys)";
            lua_pop(L, 2);
            return false;
        }
        Entry entry;
        if (!copy(L, -2, entry.key, depth + 1, budget, why) || !copy(L, -1, entry.value, depth + 1, budget, why)) {
            lua_pop(L, 2);
            return false;
        }
        out.table.push_back(std::move(entry));
        lua_pop(L, 1);
    }
    return true;
}

bool copy(lua_State* L, int index, Value& out, int depth, Budget& budget, std::string& why)
{
    if (++budget.values > kMaxValues) {
        why = "more than " + std::to_string(kMaxValues) + " values";
        return false;
    }
    if (index < 0 && index > LUA_REGISTRYINDEX) // (lua_next below moves the top)
        index = lua_gettop(L) + index + 1;
    const int type = lua_type(L, index);
    switch (type) {
    case LUA_TNIL:
        out.kind = Value::Kind::Nil;
        return true;
    case LUA_TBOOLEAN:
        out.kind = Value::Kind::Boolean;
        out.boolean = lua_toboolean(L, index) != 0;
        return true;
    case LUA_TNUMBER:
        out.kind = Value::Kind::Number;
        out.number = static_cast<double>(lua_tonumber(L, index));
        return true;
    case LUA_TSTRING: {
        size_t length = 0;
        const char* text = lua_tolstring(L, index, &length);
        budget.bytes += length;
        if (budget.bytes > kMaxBytes) {
            why = "more than " + std::to_string(kMaxBytes >> 20u) + " MB of text";
            return false;
        }
        out.kind = Value::Kind::String;
        out.string.assign(text, length);
        return true;
    }
    case LUA_TTABLE:
        return copy_table(L, index, out, depth, budget, why);
    default:
        why = std::string("a ") + lua_typename(L, type) + " can't be sent (only nil, booleans, numbers, strings and "
              "tables of them)";
        return false;
    }
}

bool is_loaded(const std::string& name)
{
    for (const auto& addon : addons::loaded())
        if (lower(addon.name) == name)
            return true;
    return false;
}

int refuse(lua_State* L, const std::string& why)
{
    lua_pushboolean(L, 0);
    lua_pushlstring(L, why.data(), why.size());
    return 2;
}

} // namespace

bool capture(lua_State* L, int index, Value& out, std::string& why, size_t* cost)
{
    Budget budget;
    out = Value{};
    const bool ok = copy(L, index, out, 0, budget, why);
    if (cost != nullptr)
        *cost = budget.bytes + budget.values * sizeof(Value);
    return ok;
}

void push(lua_State* L, const Value& value)
{
    luaL_checkstack(L, 3, "addon message");
    switch (value.kind) {
    case Value::Kind::Nil:
        lua_pushnil(L);
        break;
    case Value::Kind::Boolean:
        lua_pushboolean(L, value.boolean ? 1 : 0);
        break;
    case Value::Kind::Number:
        lua_pushnumber(L, static_cast<lua_Number>(value.number));
        break;
    case Value::Kind::String:
        lua_pushlstring(L, value.string.data(), value.string.size());
        break;
    case Value::Kind::Table:
        lua_createtable(L, 0, static_cast<int>(value.table.size()));
        for (const Entry& entry : value.table) {
            push(L, entry.key);
            push(L, entry.value);
            lua_rawset(L, -3);
        }
        break;
    }
}

int send(lua_State* L)
{
    const std::string to = lower(luaL_checkstring(L, 1));
    size_t topic_length = 0;
    const char* topic = luaL_checklstring(L, 2, &topic_length);
    if (!is_loaded(to))
        return refuse(L, "no addon " + to + " is loaded");
    std::shared_ptr<Value> data;
    size_t cost = topic_length;
    if (!lua_isnoneornil(L, 3)) {
        data = std::make_shared<Value>();
        std::string why;
        size_t data_cost = 0;
        if (!capture(L, 3, *data, why, &data_cost))
            return refuse(L, "the data can't be sent: " + why);
        cost += data_cost;
    }
    {
        const std::lock_guard lock(g_lock);
        if (g_messages.size() >= kMaxQueued)
            return refuse(L, std::to_string(kMaxQueued) + " messages are waiting already");
        if (g_queued_bytes + cost > kMaxQueuedBytes)
            return refuse(L, "the messages waiting hold " + std::to_string(kMaxQueuedBytes >> 20u) + " MB already");
        g_messages.push_back({to, lua_api::context(L).name, std::string(topic, topic_length), std::move(data), cost});
        g_queued_bytes += cost;
    }
    lua_pushboolean(L, 1);
    return 1;
}

void note(bool loaded, const std::string& name, const std::string& source, const std::string& version)
{
    const std::lock_guard lock(g_lock);
    g_notices.push_back({loaded, lower(name), source, version});
}

void deliver(const Raise& raise)
{
    std::deque<Notice> notices;
    std::deque<Message> messages;
    {
        const std::lock_guard lock(g_lock);
        notices.swap(g_notices);
        messages.swap(g_messages);
        g_queued_bytes = 0;
    }
    // what came and went first, so a message sent from an 'addon_loaded' handler finds its addon's state settled
    for (const Notice& notice : notices) {
        raise(notice.loaded ? "addon_loaded" : "addon_unloaded", {}, notice.name, [&](lua_State* L) {
            lua_pushlstring(L, notice.name.data(), notice.name.size());
            lua_setfield(L, -2, "name");
            lua_pushlstring(L, notice.source.data(), notice.source.size());
            lua_setfield(L, -2, "source");
            lua_pushlstring(L, notice.version.data(), notice.version.size());
            lua_setfield(L, -2, "version");
        });
    }
    for (const Message& message : messages) {
        raise("addon_message", message.to, {}, [&](lua_State* L) {
            lua_pushlstring(L, message.from.data(), message.from.size());
            lua_setfield(L, -2, "from");
            lua_pushlstring(L, message.topic.data(), message.topic.size());
            lua_setfield(L, -2, "topic");
            if (message.data) {
                push(L, *message.data);
                lua_setfield(L, -2, "data");
            }
        });
    }
}

} // namespace vanacore::addonmsg
