#include "console.hpp"

#include <imgui.h>
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "addons.hpp"
#include "binds.hpp"
#include "chat.hpp"
#include "gametext.hpp"
#include "gui.hpp"
#include "ini.hpp"
#include "log.hpp"
#include "vanaui.hpp"

namespace vanacore::console {
namespace {

using namespace vanaui;

constexpr std::size_t kMaxLines = 2000;  // kept, the oldest going first
constexpr std::size_t kFoldWithin = 24;  // a line the same as one of the last this many is counted on that one
constexpr std::size_t kMaxText = 4000;   // bytes kept of a line's text
constexpr std::size_t kMaxDetails = 16000; // and of what opens under it
constexpr std::size_t kHistory = 100;    // commands typed, for the arrows
constexpr int kKinds = 7;

struct Line {
    std::uint32_t id = 0;
    char time[9] = {};
    Kind kind = Kind::Print;
    Origin origin = Origin::Other;
    std::string key;     // the source's name, lower case ("" for a command typed here)
    std::string source;  // as shown
    std::string text;    // UTF-8
    std::string details; // UTF-8; empty: nothing to open
    int count = 1;
};
using Ptr = std::shared_ptr<const Line>;

struct Known {
    std::string display;
    Origin origin = Origin::Other;
};

std::mutex g_lock; // the lines and the names, from any thread
std::deque<Ptr> g_lines;
std::map<std::string, Known> g_known; // by lower-case name
std::uint32_t g_next_id = 1;
unsigned g_version = 0; // changes with each line

thread_local const As* t_as = nullptr;
thread_local int t_mute = 0;

// The game's thread (its commands and Present) from here on
bool g_open = false;
std::wstring g_ini;

// ---- text ----------------------------------------------------------------------------------------------------------

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trim(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    return std::string(text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1));
}

bool valid_utf8(std::string_view text)
{
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        const int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (more < 0 || i + static_cast<std::size_t>(more) >= text.size() + (more == 0 ? 1 : 0))
            return false;
        for (int k = 1; k <= more; ++k)
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80)
                return false;
        i += static_cast<std::size_t>(more) + 1;
    }
    return true;
}

// At most `size` bytes, cut where a character starts
std::string cut(std::string text, std::size_t size)
{
    if (text.size() <= size)
        return text;
    std::size_t at = size;
    while (at > 0 && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80)
        --at;
    text.resize(at);
    return text + "...";
}

// Text as the window shows it: the game's colour codes (0x1E, 0x1F, 0x7F and the byte after) and Windower's \cs(r,g,b)
// and \cr taken out, tabs as spaces, in UTF-8 (the game's text, Shift-JIS, converted)
std::string readable(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\x1E' || c == '\x1F' || c == '\x7F') {
            ++i;
            continue;
        }
        if (c == '\\' && text.substr(i, 4) == "\\cs(") {
            const std::size_t close = text.find(')', i);
            if (close != std::string_view::npos) {
                i = close;
                continue;
            }
        }
        if (c == '\\' && text.substr(i, 3) == "\\cr") {
            i += 2;
            continue;
        }
        if (c == '\t')
            out += "    ";
        else
            out += c;
    }
    return valid_utf8(out) ? out : gametext::to_utf8(out);
}

// A script's place cut back to the addons folder: "...\build\Debug\addons\x\x.lua:3: ..." is "addons\x\x.lua:3: ..."
std::string short_path(std::string line)
{
    const bool path = line.starts_with("...") || (line.size() > 2 && line[1] == ':' && (line[2] == '\\' || line[2] == '/'));
    const std::size_t script = line.find(".lua:");
    if (!path || script == std::string::npos)
        return line;
    const std::size_t back = line.rfind("addons\\", script), forward = line.rfind("addons/", script);
    const std::size_t folder = back == std::string::npos ? forward
                               : forward == std::string::npos ? back
                                                              : std::max(back, forward);
    if (folder != std::string::npos)
        line.erase(0, folder);
    return line;
}

// "addons\x\flow.lua:322:" or "[string "x"]:5:": a place, and nothing said after it
bool only_place(std::string_view line)
{
    if (!line.ends_with(':'))
        return false;
    line.remove_suffix(1);
    std::size_t digits = 0;
    while (digits < line.size() && std::isdigit(static_cast<unsigned char>(line[line.size() - 1 - digits])))
        ++digits;
    if (digits == 0 || digits == line.size())
        return false;
    line.remove_suffix(digits);
    return line.ends_with(".lua:") || line.ends_with("]:");
}

// The traceback in an error's details, from "stack traceback:", each line's place cut back
std::string traceback_of(std::string_view details)
{
    const std::size_t at = details.find("stack traceback:");
    if (at == std::string_view::npos)
        return {};
    std::string out;
    std::size_t start = at;
    while (start < details.size()) {
        std::size_t end = details.find('\n', start);
        if (end == std::string_view::npos)
            end = details.size();
        const std::string line = short_path(trim(details.substr(start, end - start)));
        if (!line.empty())
            out += (out.empty() ? "" : "\n  ") + line;
        start = end + 1;
    }
    return out;
}

// Whether a print reads as an error: a script's place ("x.lua:12:") or the word "error"
bool reads_as_error(std::string_view text)
{
    for (std::size_t at = text.find(".lua:"); at != std::string_view::npos; at = text.find(".lua:", at + 1))
        if (at + 5 < text.size() && std::isdigit(static_cast<unsigned char>(text[at + 5])))
            return true;
    const std::string low = lower(text);
    for (std::size_t at = low.find("error"); at != std::string::npos; at = low.find("error", at + 1)) {
        const bool start = at == 0 || !std::isalpha(static_cast<unsigned char>(low[at - 1]));
        const bool end = at + 5 >= low.size() || !std::isalpha(static_cast<unsigned char>(low[at + 5])) || low[at + 5] == 's';
        if (start && end)
            return true;
    }
    return false;
}

bool contains(std::string_view text, const std::string& lowered)
{
    return std::search(text.begin(), text.end(), lowered.begin(), lowered.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == b;
           }) != text.end();
}

// ---- the lines ----------------------------------------------------------------------------------------------------

// The name lines come from as the window shows it, and its kind (under g_lock)
void resolve(std::string_view name, Origin hint, std::string& key, std::string& display, Origin& origin)
{
    key = lower(name);
    display = std::string(name);
    origin = hint;
    if (key == "vanacore") {
        origin = Origin::VanaCore;
        return;
    }
    const auto known = g_known.find(key);
    if (known != g_known.end()) {
        display = known->second.display;
        if (hint == Origin::Other)
            origin = known->second.origin;
    }
}

void push(Kind kind, std::string_view name, Origin hint, std::string text, std::string details)
{
    if (text.empty() && details.empty())
        return;
    auto line = std::make_shared<Line>();
    SYSTEMTIME clock;
    GetLocalTime(&clock);
    std::snprintf(line->time, sizeof line->time, "%02u:%02u:%02u", clock.wHour, clock.wMinute, clock.wSecond);
    line->kind = kind;
    line->text = cut(std::move(text), kMaxText);
    line->details = cut(std::move(details), kMaxDetails);
    const std::lock_guard lock(g_lock);
    resolve(name, hint, line->key, line->source, line->origin);
    if (kind == Kind::Command)
        line->key.clear();
    const std::size_t look = std::min(g_lines.size(), kFoldWithin);
    for (std::size_t i = 0; i < look; ++i) {
        const auto at = g_lines.end() - 1 - static_cast<std::ptrdiff_t>(i);
        const Line& old = **at;
        if (old.kind == kind && old.key == line->key && old.text == line->text && old.details == line->details) {
            line->count = old.count + 1;
            line->id = old.id; // the same line: open or not as it was
            g_lines.erase(at);
            break;
        }
    }
    if (line->id == 0)
        line->id = g_next_id++;
    g_lines.push_back(std::move(line));
    while (g_lines.size() > kMaxLines)
        g_lines.pop_front();
    ++g_version;
}

void clear()
{
    const std::lock_guard lock(g_lock);
    g_lines.clear();
    ++g_version;
}

// ---- the window's state (the game's thread) -----------------------------------------------------------------------

struct SourceRow {
    std::string display;
    Origin origin = Origin::Other;
    int lines = 0;
    int errors = 0;
};

struct View {
    std::string source;                       // the source picked (its key); empty: all of them
    unsigned kinds = (1u << kKinds) - 1;      // the kinds shown, a bit each
    char search[96] = "";
    std::vector<Ptr> rows;                    // what's shown
    unsigned version = ~0u;                   // g_version it was made at
    std::string made_for;                     // and the filter
    int counts[kKinds] = {};                  // the source's lines by kind (whatever kinds are shown)
    std::map<std::string, SourceRow> sources; // every name with lines, and every addon and plugin loaded since the start
    std::size_t total = 0;                    // lines kept, shown or not
};
View g_view;

std::unordered_map<std::uint32_t, float> g_heights; // each row's height at g_heights_for's width and font size
std::pair<float, float> g_heights_for{-1.0f, -1.0f};
std::unordered_set<std::uint32_t> g_opened;          // rows whose details are open
std::vector<float> g_tops;                           // each row's top in the list, and the list's height last
std::vector<std::string> g_history;
int g_history_at = -1; // where the arrows are in it (-1: the line being typed)
char g_input[512] = "";
bool g_focus_input = false;

unsigned bit(Kind kind)
{
    return 1u << static_cast<int>(kind);
}

void rebuild()
{
    const std::string search = lower(trim(g_view.search));
    const std::string signature = g_view.source + '\x01' + std::to_string(g_view.kinds) + '\x01' + search;
    const std::lock_guard lock(g_lock);
    if (g_view.version == g_version && signature == g_view.made_for)
        return;
    g_view.version = g_version;
    g_view.made_for = signature;
    g_view.rows.clear();
    std::fill(std::begin(g_view.counts), std::end(g_view.counts), 0);
    g_view.sources.clear();
    g_view.total = g_lines.size();
    for (const auto& [key, known] : g_known)
        g_view.sources[key] = {known.display, known.origin, 0, 0};
    for (const Ptr& each : g_lines) {
        const Line& line = *each;
        if (!line.key.empty()) {
            SourceRow& row = g_view.sources[line.key];
            row.display = line.source;
            row.origin = line.origin;
            row.lines += line.count;
            row.errors += line.kind == Kind::Error || line.kind == Kind::Crash ? line.count : 0;
        }
        if (!g_view.source.empty() && line.key != g_view.source && line.kind != Kind::Command)
            continue;
        g_view.counts[static_cast<int>(line.kind)] += line.count;
        if ((g_view.kinds & bit(line.kind)) == 0)
            continue;
        if (!search.empty() && !contains(line.text, search) && !contains(line.source, search) && !contains(line.details, search))
            continue;
        g_view.rows.push_back(each);
    }
}

struct KindLook {
    const char* tag;
    unsigned colour;
};

KindLook look(Kind kind)
{
    switch (kind) {
    case Kind::Crash: return {"CRASH", P::purple};
    case Kind::Error: return {"ERROR", P::rose};
    case Kind::Warning: return {"WARN", P::amber};
    case Kind::Info: return {"INFO", P::teal};
    case Kind::Print: return {"PRINT", P::text};
    case Kind::Chat: return {"CHAT", P::text2};
    case Kind::Command: return {">", P::accent};
    }
    return {"", P::text};
}

unsigned origin_colour(Origin origin)
{
    switch (origin) {
    case Origin::VanaCore: return P::accent2;
    case Origin::VanaCoreAddon: return P::cyan;
    case Origin::AshitaAddon:
    case Origin::AshitaPlugin: return P::green;
    case Origin::WindowerAddon:
    case Origin::WindowerPlugin: return P::yellow;
    case Origin::Other: break;
    }
    return P::text2;
}

const char* origin_name(Origin origin)
{
    static constexpr const char* kNames[] = {"VanaCore", "VanaCore addons", "Ashita addons", "Windower addons",
                                             "Ashita plugins", "Windower plugins", "Other"};
    return kNames[static_cast<int>(origin)];
}

void set_open(bool open, bool focus)
{
    if (open && focus)
        g_focus_input = true;
    if (open == g_open)
        return;
    g_open = open;
    if (!g_ini.empty())
        ini::set(g_ini, L"client", L"console", open ? L"1" : L"0");
}

// ---- the window ---------------------------------------------------------------------------------------------------

// One of the kinds' switches: a pill with the kind's dot, its name and how many it has
bool chip(const char* label, int count, unsigned colour, bool on, float h)
{
    char text[48];
    if (count > 0)
        std::snprintf(text, sizeof text, "%s  %d", label, count);
    else
        std::snprintf(text, sizeof text, "%s", label);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = S(26) + text_width(text, g_fonts.text, kSmall);
    ImGui::PushID(label);
    const bool clicked = ImGui::InvisibleButton("##chip", ImVec2(w, h));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + w, at.y + h);
    dl->AddRectFilled(at, end, on ? u32(colour, hovered ? 0.24f : 0.16f) : u32(hovered ? P::hover : P::well), h * 0.5f);
    dl->AddRect(at, end, on ? u32(colour, 0.5f) : u32(P::well_edge), h * 0.5f);
    dl->AddCircleFilled(ImVec2(at.x + S(12), at.y + h * 0.5f), S(3.5f), u32(colour, on ? 1.0f : 0.35f));
    text_mid(dl, at.x + S(20), at.y + h * 0.5f, text, on ? P::text : P::dim, g_fonts.text, kSmall);
    return clicked;
}

// A kind's pill clicked: with every kind shown, it shows only its own; after that a click adds its kinds or takes them
// away, and taking away the last shows every kind again
void pick_kinds(unsigned bits)
{
    constexpr unsigned kAll = (1u << kKinds) - 1;
    g_view.kinds = g_view.kinds == kAll ? bits : g_view.kinds ^ bits;
    if (g_view.kinds == 0)
        g_view.kinds = kAll;
}

void source_menu()
{
    if (!ImGui::BeginPopup("##console_sources"))
        return;
    push_font(g_fonts.text, kSmall);
    if (ImGui::Selectable("All sources", g_view.source.empty()))
        g_view.source.clear();
    for (int o = 0; o <= static_cast<int>(Origin::Other); ++o) {
        const auto origin = static_cast<Origin>(o);
        bool heading = false;
        for (const auto& [key, row] : g_view.sources) {
            if (row.origin != origin)
                continue;
            if (!heading) {
                heading = true;
                ImGui::Spacing();
                ImGui::TextColored(vec4(P::dim), "%s", origin_name(origin));
            }
            char label[160];
            std::snprintf(label, sizeof label, "%s##%s", row.display.c_str(), key.c_str());
            ImGui::PushStyleColor(ImGuiCol_Text, vec4(origin_colour(origin)));
            if (ImGui::Selectable(label, g_view.source == key, 0, ImVec2(S(220), 0.0f)))
                g_view.source = key;
            ImGui::PopStyleColor();
            ImGui::SameLine(S(232));
            if (row.errors > 0)
                ImGui::TextColored(vec4(P::rose), "%d error%s", row.errors, row.errors == 1 ? "" : "s");
            else
                ImGui::TextColored(vec4(P::faint), "%d", row.lines);
        }
    }
    ImGui::PopFont();
    ImGui::EndPopup();
}

// The source picked, as a drop-down's face
void source_picker(float w, float h)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##console_source", ImVec2(w, h));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + w, at.y + h), u32(hovered ? P::hover : P::well), S(4));
    dl->AddRect(at, ImVec2(at.x + w, at.y + h), u32(hovered ? P::accent_lo : P::well_edge), S(4));
    std::string name = "All sources";
    unsigned colour = P::text;
    const auto picked = g_view.sources.find(g_view.source);
    if (!g_view.source.empty() && picked != g_view.sources.end()) {
        name = picked->second.display;
        colour = origin_colour(picked->second.origin);
    }
    dl->PushClipRect(at, ImVec2(at.x + w - S(24), at.y + h), true);
    text_mid(dl, at.x + S(10), at.y + h * 0.5f, name.c_str(), colour, g_fonts.text, kSmall);
    dl->PopClipRect();
    icon(dl, at.x + w - S(13), at.y + h * 0.5f, kIconDown, P::dim, 10.0f);
    if (clicked)
        ImGui::OpenPopup("##console_sources");
    if (hovered)
        ImGui::SetTooltip("Show one addon's or plugin's lines");
    source_menu();
}

// The rows' text as the clipboard gets it
std::string as_text()
{
    std::string out;
    for (const Ptr& each : g_view.rows) {
        const Line& line = *each;
        out += std::string(line.time) + " " + look(line.kind).tag + " " + (line.source.empty() ? "" : line.source + ": ") + line.text;
        if (line.count > 1)
            out += " (x" + std::to_string(line.count) + ")";
        out += "\r\n";
        if (!line.details.empty())
            out += "  " + line.details + "\r\n";
    }
    return out;
}

void toolbar()
{
    const float h = S(30), gap = S(6);
    const float right_w = S(210) + gap + button_width("Copy", kIconCopy, 30.0f) + gap + button_width("Clear", kIconTrash, 30.0f);
    const float left_x = ImGui::GetCursorScreenPos().x, avail = ImGui::GetContentRegionAvail().x;
    source_picker(S(170), h);
    struct Chip {
        const char* label;
        unsigned bits;
        Kind colour;
    };
    static constexpr Chip kChips[] = {
        {"Errors", (1u << static_cast<int>(Kind::Crash)) | (1u << static_cast<int>(Kind::Error)), Kind::Error},
        {"Warnings", 1u << static_cast<int>(Kind::Warning), Kind::Warning},
        {"Info", 1u << static_cast<int>(Kind::Info), Kind::Info},
        {"Prints", 1u << static_cast<int>(Kind::Print), Kind::Print},
        {"Chat", 1u << static_cast<int>(Kind::Chat), Kind::Chat},
        {"Commands", 1u << static_cast<int>(Kind::Command), Kind::Command},
    };
    for (const Chip& c : kChips) {
        int count = 0;
        for (int k = 0; k < kKinds; ++k)
            count += (c.bits & (1u << k)) != 0 ? g_view.counts[k] : 0;
        ImGui::SameLine(0.0f, gap);
        if (chip(c.label, count, look(c.colour).colour, (g_view.kinds & c.bits) != 0, h))
            pick_kinds(c.bits);
    }
    // the search, Copy and Clear at the right, or on a line of their own when there's no room
    const float used = ImGui::GetItemRectMax().x - left_x;
    if (used + gap * 3 + right_w <= avail)
        ImGui::SameLine(left_x - ImGui::GetWindowPos().x + avail - right_w);
    else
        ImGui::SetCursorScreenPos(ImVec2(left_x, ImGui::GetItemRectMax().y + gap));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y - S(1)));
    search_box("##console_search", "Search", g_view.search, sizeof g_view.search, S(210));
    ImGui::SetCursorScreenPos(ImVec2(at.x + S(210) + gap, at.y));
    if (button("console_copy", "Copy", kIconCopy, vanaui::Kind::ghost, 30.0f))
        ImGui::SetClipboardText(as_text().c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Copies the lines shown (with what's opened under them)");
    ImGui::SameLine(0.0f, gap);
    if (button("console_clear", "Clear", kIconTrash, vanaui::Kind::ghost, 30.0f)) {
        clear();
        g_opened.clear();
    }
}


// ---- the list -------------------------------------------------------------------------------------------------------

// Where a row's parts go (ImGui's own font, Agave, is fixed width): the time, the kind, the source, the text
struct Columns {
    float cw = 0.0f, lh = 0.0f;
    float time = 0.0f, tag = 0.0f, source = 0.0f, text = 0.0f, right = 0.0f, wrap = 0.0f;
};

Columns columns(float width)
{
    Columns c;
    c.cw = ImGui::CalcTextSize("0").x;
    c.lh = ImGui::GetTextLineHeight();
    const float gap = c.cw * 2.0f;
    c.time = S(8);
    c.tag = c.time + c.cw * 8.0f + gap;
    c.source = c.tag + c.cw * 5.0f + gap;
    c.text = c.source + c.cw * 14.0f + gap;
    c.right = width - S(8);
    c.wrap = std::max(c.cw * 16.0f, c.right - c.text - c.cw * 6.0f); // room at the right for a count
    return c;
}

float text_height(const std::string& text, float wrap)
{
    return ImGui::CalcTextSize(text.data(), text.data() + text.size(), false, wrap).y;
}

float row_height(const Line& line, const Columns& c)
{
    auto cached = g_heights.find(line.id);
    if (cached == g_heights.end())
        cached = g_heights.emplace(line.id, std::max(c.lh, text_height(line.text, c.wrap))).first;
    float h = cached->second + S(4);
    if (!line.details.empty() && g_opened.count(line.id) != 0)
        h += text_height(line.details, c.right - c.text) + S(4);
    return h;
}

void draw_row(const Line& line, const ImVec2& at, float width, float h, const Columns& c)
{
    ImGui::SetCursorScreenPos(at);
    ImGui::PushID(static_cast<int>(line.id));
    const bool clicked = ImGui::InvisibleButton("##row", ImVec2(width, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered(), right = clicked && ImGui::IsMouseReleased(ImGuiMouseButton_Right);
    const bool tip = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip); // after a moment, not as the mouse goes past
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const KindLook k = look(line.kind);
    const bool bad = line.kind == Kind::Error || line.kind == Kind::Crash;
    const ImVec2 end(at.x + width, at.y + h);
    if (bad)
        dl->AddRectFilled(at, end, u32(k.colour, 0.07f));
    if (hovered)
        dl->AddRectFilled(at, end, u32(P::white, 0.04f));
    const float y = at.y + S(2);
    dl->AddText(ImVec2(at.x + c.time, y), u32(P::faint), line.time);
    dl->AddText(ImVec2(at.x + c.tag, y), u32(k.colour), k.tag);
    const bool long_name = line.source.size() > 14;
    const std::string name = long_name ? line.source.substr(0, 13) + "~" : line.source;
    dl->AddText(ImVec2(at.x + c.source, y), u32(origin_colour(line.origin)), name.c_str());
    const unsigned colour = bad || line.kind == Kind::Warning ? mix(k.colour, P::white, 0.3f)
                            : line.kind == Kind::Chat         ? P::text2
                                                              : P::text;
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(at.x + c.text, y), u32(colour), line.text.data(),
                line.text.data() + line.text.size(), c.wrap);
    if (line.count > 1) {
        char count[16];
        std::snprintf(count, sizeof count, "x%d", line.count);
        dl->AddText(ImVec2(at.x + c.right - ImGui::CalcTextSize(count).x, y), u32(P::amber), count);
    }
    const bool openable = !line.details.empty(), open = openable && g_opened.count(line.id) != 0;
    if (openable)
        icon(dl, at.x + c.text - c.cw, y + c.lh * 0.5f, open ? kIconDown : kIconRight, P::dim, 8.0f);
    if (open) {
        const float under = y + g_heights[line.id] + S(4);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(at.x + c.text, under), u32(P::dim), line.details.data(),
                    line.details.data() + line.details.size(), c.right - c.text);
    }
    if (right)
        ImGui::SetClipboardText((line.text + (line.details.empty() ? "" : "\r\n" + line.details)).c_str());
    else if (clicked && openable && !open)
        g_opened.insert(line.id);
    else if (clicked && open)
        g_opened.erase(line.id);
    if (tip)
        ImGui::SetTooltip("%s%s%s", long_name ? (line.source + "\n").c_str() : "",
                          openable ? (open ? "Click to close its traceback. " : "Click for its traceback. ") : "",
                          "Right-click copies it.");
}

// The lines that pass the filter, only those in sight drawn; kept at the bottom as lines come while it's scrolled there
void list()
{
    push_icons(kSmall);
    const float width = ImGui::GetContentRegionAvail().x;
    const Columns c = columns(width);
    if (g_heights_for != std::make_pair(c.wrap, c.lh) || g_heights.size() > kMaxLines * 4) {
        g_heights.clear();
        g_heights_for = {c.wrap, c.lh};
    }
    const std::vector<Ptr>& rows = g_view.rows;
    if (rows.empty()) {
        const char* note = g_view.total == 0 ? "Nothing yet: what addons and plugins print, and their errors, show here."
                                             : "Nothing here: no line passes the filter.";
        ImGui::SetCursorPos(ImVec2(S(10), S(10)));
        ImGui::TextColored(vec4(P::dim), "%s", note);
        ImGui::PopFont();
        return;
    }
    g_tops.resize(rows.size() + 1);
    float y = 0.0f;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        g_tops[i] = y;
        y += row_height(*rows[i], c);
    }
    g_tops[rows.size()] = y;
    const bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 2.0f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, y));
    const float window_top = ImGui::GetWindowPos().y, window_bottom = window_top + ImGui::GetWindowHeight();
    std::size_t first = static_cast<std::size_t>(std::upper_bound(g_tops.begin(), g_tops.end() - 1, window_top - origin.y) - g_tops.begin());
    first = first > 0 ? first - 1 : 0;
    for (std::size_t i = first; i < rows.size() && origin.y + g_tops[i] < window_bottom; ++i)
        draw_row(*rows[i], ImVec2(origin.x, origin.y + g_tops[i]), width, g_tops[i + 1] - g_tops[i], c);
    if (follow)
        ImGui::SetScrollFromPosY(origin.y + y - ImGui::GetWindowPos().y, 1.0f);
    ImGui::PopFont();
}

void lines()
{
    const float input_h = S(32) + ImGui::GetStyle().ItemSpacing.y;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, vec4(P::well));
    ImGui::PushStyleColor(ImGuiCol_Border, vec4(P::well_edge));
    const bool shown = ImGui::BeginChild("##console_lines", ImVec2(0.0f, std::max(S(60), ImGui::GetContentRegionAvail().y - input_h)),
                                         ImGuiChildFlags_Borders, ImGuiWindowFlags_NoNavInputs);
    ImGui::PopStyleColor(2);
    if (shown)
        list();
    ImGui::EndChild();
}

// ---- the command line ------------------------------------------------------------------------------------------------

int history(ImGuiInputTextCallbackData* data)
{
    if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory || g_history.empty())
        return 0;
    const int last = static_cast<int>(g_history.size()) - 1;
    if (data->EventKey == ImGuiKey_UpArrow)
        g_history_at = g_history_at < 0 ? last : std::max(0, g_history_at - 1);
    else if (data->EventKey == ImGuiKey_DownArrow)
        g_history_at = g_history_at < 0 || g_history_at >= last ? -1 : g_history_at + 1;
    data->DeleteChars(0, data->BufTextLen);
    if (g_history_at >= 0)
        data->InsertChars(0, g_history[static_cast<std::size_t>(g_history_at)].c_str());
    return 0;
}

// What's typed, run as typed into the chat line; in Windower's console form too (gs c toggle: //gs c toggle; several split
// at ;, "wait 2" between them), as a bind's line is. "clear" (or "cls") clears the console.
void run(const std::string& typed)
{
    const std::string text = trim(typed);
    g_history_at = -1;
    if (text.empty())
        return;
    if (g_history.empty() || g_history.back() != text) {
        g_history.push_back(text);
        if (g_history.size() > kHistory)
            g_history.erase(g_history.begin());
    }
    const std::string low = lower(text);
    if (low == "clear" || low == "cls") {
        clear();
        g_opened.clear();
        return;
    }
    push(Kind::Command, "", Origin::Other, text, {});
    std::vector<std::string> lines;
    for (const std::string& line : binds::script_lines(text))
        lines.push_back(gametext::from_utf8(line)); // the game's text, as the chat line has it
    addons::run_commands(lines, true);
}

void input_line()
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = S(32);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + w, at.y + h), u32(P::search), S(4));
    icon(dl, at.x + S(14), at.y + h * 0.5f, kIconRight, P::accent, 11.0f);
    ImGui::SetCursorScreenPos(ImVec2(at.x + S(26), at.y));
    ImGui::SetNextItemWidth(w - S(30));
    for (const ImGuiCol frame : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive})
        ImGui::PushStyleColor(frame, vec4(P::search, 0.0f));
    push_icons(kSmall);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(2), std::floor((h - ImGui::GetFontSize()) * 0.5f)));
    if (g_focus_input) {
        ImGui::SetKeyboardFocusHere();
        g_focus_input = false;
    }
    if (ImGui::InputTextWithHint("##console_input", "A command: /addon load x, //gs c toggle, lua r gearswap", g_input,
                                 sizeof g_input, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, &history)) {
        run(g_input);
        g_input[0] = '\0';
        g_focus_input = true; // typing on, as in a console
    }
    const bool active = ImGui::IsItemActive(), hovered = ImGui::IsItemHovered();
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::PopStyleColor(3);
    dl->AddRect(at, ImVec2(at.x + w, at.y + h), u32(active ? P::accent_lo : hovered ? mix(P::search_edge, P::accent_lo, 0.5f) : P::search_edge), S(4));
}

// Windower's //lua load|unload|reload|list (l, u, r): VanaCore's /addon, typed or not as the line was
bool lua_command(const std::vector<std::string>& parts, bool typed)
{
    const std::string verb = parts.size() > 1 ? lower(parts[1]) : "";
    const char* action = verb == "load" || verb == "l"     ? "load"
                         : verb == "unload" || verb == "u" ? "unload"
                         : verb == "reload" || verb == "r" ? "reload"
                         : verb == "list" || verb == "ls"  ? "list"
                                                           : nullptr;
    if (action == nullptr || (parts.size() < 3 && std::strcmp(action, "list") != 0))
        return false; // lua invoke, lua command: the Windower addons' own (windower.lua)
    std::string line = std::string("/addon ") + action;
    for (std::size_t i = 2; i < parts.size(); ++i)
        line += " " + parts[i];
    chat::run(typed ? 1 | chat::kTyped : 1, line);
    return true;
}

// "/console <name>": that addon's or plugin's lines only, if it has any or has loaded
bool pick(const std::string& name)
{
    const std::lock_guard lock(g_lock);
    bool found = g_known.find(name) != g_known.end();
    for (std::size_t i = 0; !found && i < g_lines.size(); ++i)
        found = g_lines[i]->key == name;
    if (found)
        g_view.source = name;
    return found;
}

} // namespace

As::As(std::string_view name_in, Origin origin_in, int kind_in) : name(name_in), origin(origin_in), kind(kind_in), outer(t_as)
{
    t_as = this;
}

As::~As()
{
    t_as = outer;
}

Mute::Mute()
{
    ++t_mute;
}

Mute::~Mute()
{
    --t_mute;
}

void install(const wchar_t* settings_ini)
{
    g_ini = settings_ini != nullptr ? settings_ini : L"";
    g_open = !g_ini.empty() && GetPrivateProfileIntW(L"client", L"console", 0, g_ini.c_str()) != 0;
}

void reload(const wchar_t* ini)
{
    g_open = GetPrivateProfileIntW(L"client", L"console", 0, ini) != 0;
}

void source(std::string_view name, std::string_view display, Origin origin)
{
    const std::lock_guard lock(g_lock);
    g_known[lower(name)] = {std::string(display.empty() ? name : display), origin};
    ++g_version;
}

void addon(std::string_view name, std::string_view display, int flavour)
{
    source(name, display, flavour == 2 ? Origin::WindowerAddon : flavour == 1 ? Origin::AshitaAddon : Origin::VanaCoreAddon);
}

void add(Kind kind, std::string_view source, std::string_view text, std::string_view details)
{
    push(kind, source, Origin::Other, trim(readable(text)), trim(readable(details)));
}

void print(std::string_view source, std::string_view text)
{
    std::string line = trim(readable(text));
    const Kind kind = reads_as_error(line) ? Kind::Error : Kind::Print;
    push(kind, source, Origin::Other, std::move(line), {});
}

void error(std::string_view source, bool crashed, std::string_view message, std::string_view details)
{
    push(crashed ? Kind::Crash : Kind::Error, source, Origin::Other, readable(error_text(message, "\n", 40)),
         readable(traceback_of(details)));
}

void from_chat(int mode, std::string_view raw, std::string_view flat, std::string_view source)
{
    if (t_mute > 0)
        return;
    const bool own = source == "VanaCore";
    std::string_view name = source;
    Origin hint = Origin::Other;
    int kind = -1;
    if (t_as != nullptr) {
        if (own && !t_as->name.empty()) {
            name = t_as->name;
            hint = t_as->origin;
        }
        kind = t_as->kind;
    }
    // chat::kError's colour (68), or Windower addons' red (mode 123); chat::kWarning's (104)
    const Kind found = kind >= 0                                                                  ? static_cast<Kind>(kind)
                       : raw.find("\x1E\x44") != std::string_view::npos || (mode & 0xFF) == 123 ? Kind::Error
                       : raw.find("\x1E\x68") != std::string_view::npos                         ? Kind::Warning
                       : own                                                                    ? Kind::Info
                                                                                                : Kind::Chat;
    std::string text = trim(readable(flat));
    if (text.starts_with("[VanaCore] "))
        text.erase(0, 11);
    push(found, name, hint, std::move(text), {});
}

std::string error_text(std::string_view message, const char* separator, int max_lines)
{
    std::string out;
    int taken = 0;
    std::size_t start = 0;
    while (start <= message.size() && taken < max_lines) {
        std::size_t end = message.find('\n', start);
        if (end == std::string_view::npos)
            end = message.size();
        std::string line = trim(message.substr(start, end - start));
        start = end + 1;
        if (line.starts_with("stack traceback:"))
            break;
        line = short_path(std::move(line));
        if (line.empty() || only_place(line))
            continue;
        out += (out.empty() ? "" : separator) + line;
        ++taken;
    }
    if (out.empty())
        out = short_path(trim(message.substr(0, message.find('\n'))));
    return cut(std::move(out), 1000);
}

void draw()
{
    if (!g_open || !gui::in_frame())
        return;
    ImGui::SetNextWindowSize(ImVec2(860.0f, 360.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(24.0f, 24.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(480.0f, 220.0f), ImVec2(FLT_MAX, FLT_MAX));
    bool open = true;
    push_theme();
    const bool shown = begin_window("VanaCore console");
    if (shown) {
        title_bar(kIconTerminal, "Console", "/console", open);
        rebuild();
        toolbar();
        lines();
        input_line();
    }
    end_window(shown);
    pop_theme();
    if (!open)
        set_open(false, false);
}

bool command(const std::vector<std::string>& parts, bool typed)
{
    if (parts.empty())
        return false;
    const std::string word = lower(parts[0]);
    if (word == "//lua")
        return lua_command(parts, typed);
    if (word != "/console" && word != "//console")
        return false;
    const std::string option = parts.size() > 1 ? lower(parts[1]) : "";
    if (option.empty())
        set_open(!g_open, typed);
    else if (option == "on" || option == "show" || option == "1")
        set_open(true, typed);
    else if (option == "off" || option == "hide" || option == "0")
        set_open(false, false);
    else if (option == "clear") {
        clear();
        g_opened.clear();
    } else if (option == "all") {
        g_view.source.clear();
        set_open(true, typed);
    } else if (pick(option))
        set_open(true, typed);
    else
        chat::echo("/console [on|off|clear|all|<addon or plugin>]: the console, what addons and plugins print and their "
                   "errors, with a line to type commands in. " + parts[1] + " has no lines.");
    return true;
}

} // namespace vanacore::console
