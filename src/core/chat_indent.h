// chat.cpp's, inside its namespace after the timestamps' settings: whether a line starts with a stamp of ours (has_stamp,
// stamp_at), the text colour lookup (colour_hook), the game's hanging indent (chat.noindent) and a stamped line's later rows
// started under its text (chat.timestamps.indent).

// Where the stamp of ours a line starts with is: its first letter (past the colour codes before it) in `start`, and the end
// returned (past its ']', ')' or '-'); null for a line with none. The game hands a system line it was given back to its add-line
// method (mode 190 copies for its other logs), by then with the stamp on; those aren't stamped again (has_stamp).
// A code is two bytes: 1E (a colour) or 1F and its byte, or 04 04, which the wrapper's copy of a line has in its place
// (0x10128490 takes the codes out to a list of their own).
bool code_at(const char* at) { return (at[0] == '\x1E' || at[0] == '\x1F' || at[0] == '\x04') && at[1] != '\0'; }
const char* stamp_at(const char* text, const char** start)
{
    const char* at = text;
    while (code_at(at))
        at += 2;
    if (start != nullptr)
        *start = at;
    const auto digits = [&](int least, int most) {
        int count = 0;
        while (count < most && at[count] >= '0' && at[count] <= '9')
            ++count;
        if (count < least)
            return false;
        at += count;
        return true;
    };
    if (g_stamp_style != 2 && *at++ != (g_stamp_style == 1 ? '(' : '['))
        return nullptr;
    if (!digits(1, 2) || *at++ != ':' || !digits(2, 2))
        return nullptr;
    if (*at == ':' && (++at, !digits(2, 2)))
        return nullptr;
    if (*at == ' ' && (at[1] == 'a' || at[1] == 'A' || at[1] == 'p' || at[1] == 'P'))
        ++at;
    if ((at[0] == 'a' || at[0] == 'A' || at[0] == 'p' || at[0] == 'P') && (at[1] == 'm' || at[1] == 'M'))
        at += 2;
    if (g_stamp_style == 2)
        return at[0] == ' ' && at[1] == '-' ? at + 2 : nullptr;
    return *at == (g_stamp_style == 1 ? ')' : ']') ? at + 1 : nullptr;
}
bool has_stamp(const char* text) { return stamp_at(text, nullptr) != nullptr; }

using ColourLookup = std::uint32_t(__cdecl*)(int id);
ColourLookup g_colour_lookup = nullptr; // the game's own: the colour (four bytes) of text colour code `id`
// The colour of the stamp a later row of a stamped line starts with (chat.timestamps.indent): none at all (alpha 0)
constexpr int kHiddenColourId = 0xF6;

std::uint32_t __cdecl colour_hook(int id)
{
    if ((id & 0xFFFF) == kStampColourId)
        return g_stamp_abgr;
    if ((id & 0xFFFF) == kHiddenColourId)
        return 0x00808080;
    return g_colour_lookup(id);
}

// chat.noindent: the hanging indent on the second line of a wrapped message isn't in the line's flags. The add-line method
// (0x10127740) asks a table of message modes (0x1036c890: say, shout, tell, party, linkshell, system... the ones marked 1)
// whether the mode indents, and hands that to the wrapper (0x10129f60, wrap mode 1: later lines get the indent string
// 0x1036d128, a full-width space, and that much less room). While add_line runs, that answer is no.
using IndentLookup = std::uint32_t(__cdecl*)(std::uint32_t mode);
IndentLookup g_indent_lookup = nullptr; // the game's own (also asked elsewhere, by 0x101361b0, which is left alone)
int g_in_add_line = 0;                  // add_line is running: the game's add-line method is below us

std::uint32_t __cdecl indent_hook(std::uint32_t mode)
{
    if (g_no_indent && g_in_add_line > 0)
        return 0;
    return g_indent_lookup(mode);
}

// [client] chat.timestamps.indent=1: a stamped line's later rows start under its text, past the time (asked for 2026-12-05:
// "indent when on a new line so that it lines up with the end of timestamps"). The wrapper (0x10129f60, built on the stack for
// each line wrapped: +0 its indent mode, +0xC the line, +0x18 the rows taken so far) has each row taken by its row getter
// (0x1012a030, __thiscall (row, size, width), ret 0xc). A later row of a line that starts with a stamp of ours starts with the
// stamp again, in a colour that's no colour (kHiddenColourId: alpha 0, and chattext.cpp draws nothing for it), and the row is
// given that much less room: its text starts where the first row's does after the stamp, by the same letters' widths, in the
// game's font and the chat's True Font alike. It stands in for the game's own hanging indent. A row a chat window wraps again
// (chatfont.cpp's window_rows) starts with the hidden stamp, so its later rows are indented the same way. Lines already in
// the log keep the rows they were given.
bool g_stamp_indent = false;
// push esi; mov esi,ecx; call (done); test eax,eax; je; mov eax,[esp+8]; pop esi; mov byte ptr [eax],0; xor ax,ax; ret 0Ch;
// mov eax,[esi]; push ebx; push ebp; mov ebp,[esp+10h]; cmp eax,2; push edi
constexpr const char* kRowGetter = "56 8B F1 E8 ?? ?? ?? ?? 85 C0 74 0E 8B 44 24 08 5E C6 00 00 66 33 C0 C2 0C 00 8B 06 53 55 8B 6C 24 10 83 F8 02 57";
using RowGetter = int(__fastcall*)(void* wrapper, void* edx, char* row, int size, int width);
RowGetter g_row_getter = nullptr;
constexpr std::ptrdiff_t kWrapMode = 0x0, kWrapLine = 0xC, kWrapRows = 0x18;

struct Indent {
    char text[40]; // the hidden colour's code, the stamp's letters and the space after it
    int length = 0;
    int width = 0; // their widths, as the game lays the row out now (the chat font's while it's held)
};

// The hidden stamp a later row of `line` starts with; false for a line with no stamp of ours, or a letter whose width isn't known
bool stamp_indent(const char* line, Indent& out)
{
    const char* start = nullptr;
    const char* end = line == nullptr ? nullptr : stamp_at(line, &start);
    if (end == nullptr)
        return false;
    while (code_at(end) && end[2] == ' ')
        end += 2; // (chat.timestamps.color's code back to the line's colour, before the space)
    if (*end == ' ')
        ++end;
    out.text[0] = '\x1E', out.text[1] = static_cast<char>(kHiddenColourId), out.length = 2, out.width = 0;
    for (const char* at = start; at < end; ++at) {
        if (code_at(at)) {
            ++at;
            continue;
        }
        const int width = static_cast<unsigned char>(*at) >= 0x20 && static_cast<unsigned char>(*at) < 0x7F ? chatfont::drawn_width(*at - 0x20) : -1;
        if (width < 0 || out.length + 1 >= static_cast<int>(sizeof out.text))
            return false;
        out.text[out.length++] = *at;
        out.width += width;
    }
    return true;
}

int __fastcall row_getter_hook(void* wrapper, void* edx, char* row, int size, int width)
{
    char* const self = static_cast<char*>(wrapper);
    int& mode = *reinterpret_cast<int*>(self + kWrapMode);
    Indent indent;
    if (!g_stamps || !g_stamp_indent || mode == 2 || *reinterpret_cast<const std::uint16_t*>(self + kWrapRows) == 0 ||
        !stamp_indent(*reinterpret_cast<const char* const*>(self + kWrapLine), indent) || indent.width >= static_cast<std::int16_t>(width) ||
        indent.length + 3 > size)
        return g_row_getter(wrapper, edx, row, size, width);
    const int was = mode;
    mode = 0; // (the game's own indent left out: the stamp instead)
    const int got = g_row_getter(wrapper, edx, row + indent.length, size - indent.length, width - indent.width) & 0xFFFF;
    mode = was;
    if (got == 0) {
        row[0] = '\0';
        return 0;
    }
    std::memcpy(row, indent.text, static_cast<std::size_t>(indent.length));
    return indent.length + got;
}

// chatlog_refresh's: chat.noindent and chat.timestamps.indent
void read_indents()
{
    g_no_indent = !g_chatlog_ini.empty() && GetPrivateProfileIntW(L"client", L"chat.noindent", 0, g_chatlog_ini.c_str()) != 0;
    g_stamp_indent = !g_chatlog_ini.empty() && GetPrivateProfileIntW(L"client", L"chat.timestamps.indent", 0, g_chatlog_ini.c_str()) != 0;
}

// install's: the game's indent lookup and its wrapper's row getter
void install_indents(HMODULE game)
{
    const std::uintptr_t indent = scan::find(game, "A1 ?? ?? ?? ?? 33 C9 66 85 C0 74 ?? 8B 54 24 04 81 E2 FF 00 00 00 0F BF C0 3B C2");
    if (indent == 0 || !imports::detour(reinterpret_cast<IndentLookup>(indent), 7, &indent_hook, g_indent_lookup))
        log::write(L"Chat: FFXI's wrapped line indent wasn't found in FFXiMain.dll: [client] chat.noindent does nothing");
    const std::uintptr_t rows = scan::find(game, kRowGetter);
    if (rows == 0 || !imports::detour_auto(reinterpret_cast<RowGetter>(rows), &row_getter_hook, g_row_getter))
        log::write(L"Chat: FFXI's chat line wrap wasn't found in FFXiMain.dll: [client] chat.timestamps.indent does nothing");
}
