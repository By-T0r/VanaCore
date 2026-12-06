#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

// Messages between the addons of one VanaCore (vana.addons.send, the 'addon_message' event), and the word that an addon
// was loaded or unloaded ('addon_loaded', 'addon_unloaded'), so two addons can work together when both are there: a
// monster's card asking a map addon to show where it spawns, the map asking for the card of a monster on it. Each addon
// has its own Lua state, so a message's data is copied out of the sender's state when it's sent (nil, booleans, numbers,
// strings and tables of them) and built again in the receiver's when it's delivered, at the next frame.
namespace vanacore::addonmsg {

constexpr int kMaxDepth = 32;            // tables in tables (a table that holds itself stops here)
constexpr size_t kMaxValues = 100000;    // values in one message, keys included
constexpr size_t kMaxBytes = 16u << 20u; // bytes of strings in one message
constexpr size_t kMaxQueued = 4096;      // messages waiting for the next frame; past it a send fails
constexpr size_t kMaxQueuedBytes = 64u << 20u; // what the waiting messages hold, all of them (a 32-bit process)

struct Entry;

// A Lua value copied out of a state
struct Value {
    enum class Kind : unsigned char { Nil, Boolean, Number, String, Table };
    Kind kind = Kind::Nil;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Entry> table;
};

struct Entry {
    Value key, value;
};

// vana.addons.send(name, topic[, data]) -> true | false, why. To addon `name` (any of this VanaCore's loaded addons,
// the sender too), which gets it at the next frame as 'addon_message' with e.from (the sender), e.topic and e.data (a
// copy). False, with why, when no addon of that name is loaded, data holds what can't be sent (a function, userdata,
// a thread, a table as a key) or is past the limits, or too many messages wait.
int send(lua_State* L);

// That an addon was loaded (or unloaded), for the others' 'addon_loaded' ('addon_unloaded') at the next frame: e.name,
// e.source ("vanacore", "ashita", "windower"), e.version.
void note(bool loaded, const std::string& name, const std::string& source, const std::string& version);

// Raises what's waiting, oldest first, through `raise`: the event's name, the addon it's for (lower case; empty for
// every addon but `skip`), and what fills its table.
using Raise = std::function<void(const char* event, const std::string& to, const std::string& skip,
                                 const std::function<void(lua_State*)>& fill)>;
void deliver(const Raise& raise);

// Copies the value at `index` of L into `out`. False, with why, for one that can't be sent. `cost`, when given, is about
// what the copy holds in memory, in bytes.
bool capture(lua_State* L, int index, Value& out, std::string& why, size_t* cost = nullptr);

// Pushes a copy of `value` onto L.
void push(lua_State* L, const Value& value);

} // namespace vanacore::addonmsg
