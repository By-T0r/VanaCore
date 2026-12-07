#pragma once

#include <string>
#include <string_view>
#include <vector>

// /console: a window of what addons and plugins say and the errors they raise, as Windower's console in the corner, with
// a line to type commands in. Every line has its time, its kind (colour coded: a crash, an error, a warning, VanaCore's
// own notes, a print, a chat line, a command typed here) and where it came from (VanaCore, an addon or a plugin of each
// kind), and the window filters by both and by text. Lines are kept from the start whether or not it's open (the last
// 2000; a line repeated within the last few is counted on it, not added again), so an error from before it was opened is
// in it. What goes in:
//
//   errors        every error an addon raises, whole (the chat log has only the first of each kind, a few a minute), its
//                 traceback opened by a click; a crash (a hardware exception); a plugin's exception or crash
//   prints        Windower's print and windower.console.write (Windower's console was the only place they went: GearSwap's
//                 "User file problem" and its errors in a user function), vana.log; Ashita plugins' ILogManager lines;
//                 Windower plugins' console lines. A print that reads as an error (a script's place, "error") is one.
//   chat lines    what an addon, a plugin or VanaCore writes to the chat log (VanaCore's own as notes, its errors as
//                 errors), with the name it's written for
//   commands      typed in the window: run as typed into the chat line (/addon load x, //gs c toggle), and Windower's
//                 console form too (gs c toggle, lua r gearswap, input /ma "Cure" <me>)
//
// The window's open or closed state is [client] console (written as it's opened or closed: it comes back at the next
// start); where it is and its size, ImGui's config\imgui.ini.
namespace vanacore::console {

enum class Kind : unsigned char { Crash, Error, Warning, Info, Print, Chat, Command };
enum class Origin : unsigned char { VanaCore, VanaCoreAddon, AshitaAddon, WindowerAddon, AshitaPlugin, WindowerPlugin, Other };

// From VanaCoreInstall: the settings file ([client] console: open at the start)
void install(const wchar_t* settings_ini);
// [client] console read again (the settings file changed)
void reload(const wchar_t* ini);

// An addon or a plugin, as it loads: lines with its name (any case) are its. `flavour`: lua_api::Flavour as a number.
void source(std::string_view name, std::string_view display, Origin origin);
void addon(std::string_view name, std::string_view display, int flavour);

// A line, from any thread. `text`: UTF-8 or the game's text (Shift-JIS, colour codes); `details`: shown when it's opened.
void add(Kind kind, std::string_view source, std::string_view text, std::string_view details = {});
// An addon's print (Windower's print, windower.console.write, vana.log): a print, or an error when it reads as one.
void print(std::string_view source, std::string_view text);
// An addon's error (addons.cpp's report): its message, and the traceback in `details` (the part from "stack traceback:")
void error(std::string_view source, bool crashed, std::string_view message, std::string_view details);
// A line chat::write put in the chat log: `raw` with its colour codes, `flat` without, `source` the name it was written for.
void from_chat(int mode, std::string_view raw, std::string_view flat, std::string_view source);

// An error's message as `separator`-joined lines, up to its traceback and `max_lines` of them: each script's path cut back
// to the addons folder ("...\build\Debug\addons\x\x.lua:3: ..." is "addons\x\x.lua:3: ..."), and a line that's only a
// place left out (GearSwap raises its user file's error as "flow.lua:322: \nGearSwap has detected an error in the user
// function precast:\n<the error>": the first line alone said nothing).
std::string error_text(std::string_view message, const char* separator = " ", int max_lines = 4);

// While one is in scope, on this thread: what VanaCore writes to the chat log (its "VanaCore" lines) is `name`'s (an
// addon loading, a plugin failing), and with a `kind`, every line chat::write puts in the chat log is of that kind.
class As {
public:
    explicit As(std::string_view name, Origin origin = Origin::Other, int kind = -1);
    ~As();
    As(const As&) = delete;
    As& operator=(const As&) = delete;

    std::string name;
    Origin origin;
    int kind; // a Kind, or -1: as the line reads
    const As* outer;
};

// While one is in scope, on this thread: chat::write's lines aren't added (the console has them already, in full)
class Mute {
public:
    Mute();
    ~Mute();
    Mute(const Mute&) = delete;
    Mute& operator=(const Mute&) = delete;
};

// Between gui::begin_frame and gui::end_frame: the window, while it's open.
void draw();

// "/console [on|off|clear|<addon or plugin>]" and Windower's "//lua load|unload|reload|list <addon>" (its l, u, r: as
// /addon's; lua invoke and lua command are the Windower addons' own). True: handled. `typed`: into the chat line.
bool command(const std::vector<std::string>& parts, bool typed);

} // namespace vanacore::console
