#include "xiuiplus.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

#include "../../plugins.hpp"
#include "backend.hpp"

namespace vanacore::xiuiplus {
namespace {

// The names XIUI+'s editor gives its elements (each module's DisplayName), by layout id. One not here is named from its id.
constexpr std::pair<const char*, const char*> kNames[] = {
    {"party", "Party"}, {"alliance1", "Alliance 1"}, {"alliance2", "Alliance 2"}, {"player", "Player"},
    {"target", "Target"}, {"subtarget", "Subtarget"}, {"targetrecipient", "Target of Target"},
    {"target.cast", "Target Cast Bar"}, {"pet", "Pet"}, {"pettarget", "Pet Target"}, {"chat", "Chat"},
    {"chat2", "Chat 2"}, {"minimap", "Minimap"}, {"compass", "Compass"}, {"world", "World Info"},
    {"world.date", "World Info: Date"}, {"world.day", "World Info: Day"}, {"world.time", "World Info: Time"},
    {"world.weather", "World Info: Weather"}, {"zonename", "Zone Name"}, {"buffs", "Buffs"}, {"debuffs", "Debuffs"},
    {"castbar", "Cast Bar"}, {"castcost", "Cast Cost"}, {"recast", "Recast"}, {"exp", "Experience"},
    {"gil", "Gil"}, {"equipment", "Equipment"}, {"enemylist", "Enemy List"}, {"treasure", "Treasure Pool"},
    {"notifications", "Notifications"}, {"chains", "Chains"}, {"magicburst", "Magic Burst"},
    {"phantomroll", "Phantom Roll"}, {"bluemagic", "Blue Magic Learned"}, {"readycheck", "Ready Check"},
    {"fishing", "Fishing"}, {"satchel", "Satchel"}, {"inventory", "Inventory"}, {"crossbar", "Crossbar"},
    {"hotbar", "Action Bar 1"},
};

struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

struct Read {
    std::vector<Part> parts; // in the viewport's pixels
    float width = 0, height = 0; // [layout.viewport]
    std::vector<Rect> chats; // its chat windows switched on, where it draws them, in the viewport's pixels (chat_rects)
    bool above = true;       // [game_hud] menus_above_chat
};

std::mutex g_lock;
Read g_read;                      // the worker's last (g_lock)
unsigned g_read_count = 0;        // how many it has read (g_lock)
std::atomic<bool> g_reading{false};
FILETIME g_stamp{};               // the file's write time when last read
ULONGLONG g_looked = 0;           // when it was last looked at
unsigned g_used = ~0u;            // g_read_count of g_parts
unsigned g_width = 0, g_height = 0; // the screen g_parts is for
std::vector<Part> g_parts;        // the game thread's
const std::vector<Part> kNone;

std::string name_of(const std::string& key)
{
    for (const auto& [id, name] : kNames)
        if (key == id)
            return name;
    // hotbar2 ... hotbar10: Action Bar 2 ...; inventory.locker: Inventory: Locker; notifications.group2: Notifications:
    // Group2; mobweak: Mobweak
    if (key.rfind("hotbar", 0) == 0 && key.size() > 6 && std::isdigit(static_cast<unsigned char>(key[6])))
        return "Action Bar " + key.substr(6);
    std::string out;
    bool word = true;
    for (char c : key) {
        if (c == '.') {
            out += ": ";
            word = true;
            continue;
        }
        if (c == '_') {
            out += ' ';
            word = true;
            continue;
        }
        out += word ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        word = false;
    }
    return out;
}

// Whether XIUI+ has an element switched off: its own section's enabled=0 ([bluemagic], [notifications.group2]), else, for
// one without its own (world.time), the section before its dot's ([world]); and a notifications group past its
// [notifications] group_count. Never drawn, so its place takes no draws: XIUI+'s Blue Magic place over its Zone Name took
// the zone name's glow, and the zone name after it; an unused group's the action bar's corner (2026-12-08)
bool switched_off(const std::map<std::string, bool>& enabled, int groups, const std::string& key)
{
    if (groups > 0 && key.rfind("notifications.group", 0) == 0 && std::atoi(key.c_str() + 19) > groups)
        return true;
    auto it = enabled.find(key);
    if (it == enabled.end() && key.find('.') != std::string::npos)
        it = enabled.find(key.substr(0, key.find('.')));
    return it != enabled.end() && !it->second;
}

// A scale as XIUI+ keeps it: `lo` to `hi`, 1 for one that isn't a number
float scale_of(float value, float lo, float hi)
{
    return std::clamp(std::isfinite(value) ? value : 1.0f, lo, hi);
}

// Its chat windows switched on ([layout.chat], [layout.chat2]: `at` x, y, width and height as saved, `have` whether
// each was there), where it draws them, as it hands them to its menus (its MenuLayout): the saved place, its size
// scaled about its top left by [appearance.hud] scale and its own [hud.scale.<id>] x, y, kept on the screen
void chat_rects(Read& out, const float at[2][4], const bool have[2], float global, const float scale[2][2],
                const std::map<std::string, bool>& enabled)
{
    for (int i = 0; i < 2; ++i) {
        if (!have[i] || switched_off(enabled, 0, i == 0 ? "chat" : "chat2"))
            continue;
        const float w = at[i][2] * scale_of(global, 0.5f, 2.0f) * scale_of(scale[i][0], 0.25f, 3.0f);
        const float h = at[i][3] * scale_of(global, 0.5f, 2.0f) * scale_of(scale[i][1], 0.25f, 3.0f);
        float x = at[i][0], y = at[i][1];
        if (out.width > 0 && out.height > 0) {
            x = std::clamp(x, 0.0f, std::max(0.0f, out.width - w));
            y = std::clamp(y, 0.0f, std::max(0.0f, out.height - h));
        }
        if (w > 0 && h > 0)
            out.chats.push_back({x, y, x + w, y + h});
    }
}

// [layout.<id>] x, y, width and height: an element each, but viewport (the screen they're for), global and grid, and
// an element switched off in its own section (switched_off). And what chat_lift goes by: its chat windows (chat_rects)
// and [game_hud] menus_above_chat
Read read_file(const std::string& path)
{
    Read out;
    std::ifstream in(path, std::ios::binary);
    std::string line, key, section;
    std::map<std::string, bool> enabled; // each section's enabled=, where it has one
    int groups = 0;                      // [notifications] group_count
    float global = 1;                                 // [appearance.hud] scale
    float chat_scale[2][2] = {{1, 1}, {1, 1}};        // [hud.scale.chat], [hud.scale.chat2] x, y
    float chat_at[2][4] = {};                         // [layout.chat], [layout.chat2]
    bool chat_have[2] = {};
    float v[4] = {};
    unsigned have = 0; // bits: x, y, width, height
    bool layout = false;
    const auto flush = [&] {
        if (!layout)
            return;
        if ((key == "chat" || key == "chat2") && have == 15) {
            const int i = key == "chat" ? 0 : 1;
            std::copy(v, v + 4, chat_at[i]);
            chat_have[i] = true;
        }
        if (key == "viewport") {
            if ((have & 12) == 12)
                out.width = v[2], out.height = v[3];
        } else if (have == 15 && v[2] > 0 && v[3] > 0 && key != "global" && key != "grid") {
            const bool editor = key == "config" || key.rfind("action_", 0) == 0;
            out.parts.push_back({key, name_of(key), v[0], v[1], v[0] + v[2], v[1] + v[3], editor ? 1 : 0});
        }
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && line[0] == '[') {
            flush();
            const size_t end = line.find(']');
            section = line.substr(1, end == std::string::npos ? std::string::npos : end - 1);
            layout = section.rfind("layout.", 0) == 0;
            key = layout ? section.substr(7) : std::string();
            have = 0;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string name = line.substr(0, eq);
        if (!layout) {
            const char* value = line.c_str() + eq + 1;
            if (name == "enabled")
                enabled[section] = std::atoi(value) != 0;
            else if (section == "notifications" && name == "group_count")
                groups = std::atoi(value);
            else if (section == "game_hud" && name == "menus_above_chat")
                out.above = std::atoi(value) != 0;
            else if (section == "appearance.hud" && name == "scale")
                global = std::strtof(value, nullptr);
            else if ((section == "hud.scale.chat" || section == "hud.scale.chat2") && (name == "x" || name == "y"))
                chat_scale[section == "hud.scale.chat" ? 0 : 1][name == "x" ? 0 : 1] = std::strtof(value, nullptr);
            continue;
        }
        const int at = name == "x" ? 0 : name == "y" ? 1 : name == "width" ? 2 : name == "height" ? 3 : -1;
        if (at >= 0) {
            v[at] = std::strtof(line.c_str() + eq + 1, nullptr);
            have |= 1u << at;
        }
    }
    flush();
    std::erase_if(out.parts, [&](const Part& p) { return p.kind == 0 && switched_off(enabled, groups, p.key); });
    chat_rects(out, chat_at, chat_have, global, chat_scale, enabled);
    return out;
}

// Once a second: the file changed since it was read, read again on a thread of its own
void look()
{
    const ULONGLONG now = GetTickCount64();
    if (now - g_looked < 1000 || g_reading)
        return;
    g_looked = now;
    const std::string path = ashita::install_path() + "config\\XIUIplus\\settings.ini";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data))
        return;
    if (CompareFileTime(&data.ftLastWriteTime, &g_stamp) == 0)
        return;
    g_stamp = data.ftLastWriteTime;
    g_reading = true;
    std::thread([path] {
        Read read = read_file(path);
        {
            const std::lock_guard lock(g_lock);
            g_read = std::move(read);
            ++g_read_count;
        }
        g_reading = false;
    }).detach();
}

// The XIUIplus plugin loaded and not crashed, asked twice a second (as chat.cpp asks it for its chat)
bool running()
{
    static ULONGLONG asked = 0;
    static bool on = false;
    if (const ULONGLONG now = GetTickCount64(); now - asked >= 500) {
        asked = now;
        plugins::Details details;
        on = plugins::details("XIUIplus", details) && !details.crashed;
    }
    return on;
}

} // namespace

const std::vector<Part>& parts(const std::string& owner, unsigned width, unsigned height)
{
    if (_stricmp(owner.c_str(), "XIUIplus") != 0 || width == 0 || height == 0)
        return kNone;
    look();
    const std::lock_guard lock(g_lock);
    if (g_used == g_read_count && g_width == width && g_height == height)
        return g_parts;
    g_used = g_read_count, g_width = width, g_height = height;
    // (its layout is for the screen it was saved on: on another, where XIUI+ puts it is that far across it)
    const float sx = g_read.width > 0 ? static_cast<float>(width) / g_read.width : 1.0f;
    const float sy = g_read.height > 0 ? static_cast<float>(height) / g_read.height : 1.0f;
    g_parts = g_read.parts;
    for (Part& p : g_parts)
        p.x0 *= sx, p.x1 *= sx, p.y0 *= sy, p.y1 *= sy;
    return g_parts;
}

// As XIUI+ works it out (UpdateChatShifts): its chat windows in the lower half of the interface (a chat in the upper
// half isn't the log's), from the highest one's top and between the leftmost's left and the rightmost's right; a window
// in their columns with its bottom in the lower half is lifted to 2 above that top, by no more than its own top
int chat_lift(unsigned width, unsigned height, int left, int top, int right, int bottom)
{
    if (width == 0 || height == 0 || !running())
        return 0;
    look();
    const float half = height * 0.5f;
    float chat_top = 32000, chat_left = 32000, chat_right = -32000;
    {
        const std::lock_guard lock(g_lock);
        if (!g_read.above)
            return 0;
        const float sx = g_read.width > 0 ? static_cast<float>(width) / g_read.width : 1.0f;
        const float sy = g_read.height > 0 ? static_cast<float>(height) / g_read.height : 1.0f;
        for (const Rect& chat : g_read.chats) {
            if (chat.y1 * sy <= half)
                continue;
            chat_top = std::min(chat_top, chat.y0 * sy);
            chat_left = std::min(chat_left, chat.x0 * sx);
            chat_right = std::max(chat_right, chat.x1 * sx);
        }
    }
    if (chat_right <= chat_left || bottom <= half || right <= chat_left || left >= chat_right)
        return 0;
    // (and a 64th: XIUI+ works in floats, and a window left a hair over by them would still be lifted a pixel)
    const float lift = static_cast<float>(bottom) + 2.0f - chat_top + 1.0f / 64.0f;
    if (lift <= 0)
        return 0;
    return std::clamp(std::min(static_cast<int>(std::ceil(std::min(lift, 16000.0f))), top), 0, 16000);
}

} // namespace vanacore::xiuiplus
