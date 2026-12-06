// chat.cpp's, inside its namespace after the timestamps' settings: whether a line starts with a stamp of ours (has_stamp), the
// text colour lookup (colour_hook) and the game's hanging indent (chat.noindent).

// Whether the line starts with a stamp of ours already. The game hands a system line it was given back to its add-line method
// (mode 190 copies for its other logs), by then with the stamp on; those aren't stamped again.
bool has_stamp(const char* text)
{
    const char* at = text;
    while ((at[0] == '\x1E' || at[0] == '\x1F') && at[1] != '\0')
        at += 2;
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
        return false;
    if (!digits(1, 2) || *at++ != ':' || !digits(2, 2))
        return false;
    if (*at == ':' && (++at, !digits(2, 2)))
        return false;
    if (*at == ' ' && (at[1] == 'a' || at[1] == 'A' || at[1] == 'p' || at[1] == 'P'))
        ++at;
    if ((at[0] == 'a' || at[0] == 'A' || at[0] == 'p' || at[0] == 'P') && (at[1] == 'm' || at[1] == 'M'))
        at += 2;
    return g_stamp_style == 1 ? *at == ')' : g_stamp_style == 2 ? at[0] == ' ' && at[1] == '-' : *at == ']';
}

using ColourLookup = std::uint32_t(__cdecl*)(int id);
ColourLookup g_colour_lookup = nullptr; // the game's own: the colour (four bytes) of text colour code `id`

std::uint32_t __cdecl colour_hook(int id)
{
    if ((id & 0xFFFF) == kStampColourId)
        return g_stamp_abgr;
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

// chatlog_refresh's: chat.noindent
void read_indents()
{
    g_no_indent = !g_chatlog_ini.empty() && GetPrivateProfileIntW(L"client", L"chat.noindent", 0, g_chatlog_ini.c_str()) != 0;
}

// install's: the game's indent lookup
void install_indents(HMODULE game)
{
    const std::uintptr_t indent = scan::find(game, "A1 ?? ?? ?? ?? 33 C9 66 85 C0 74 ?? 8B 54 24 04 81 E2 FF 00 00 00 0F BF C0 3B C2");
    if (indent == 0 || !imports::detour(reinterpret_cast<IndentLookup>(indent), 7, &indent_hook, g_indent_lookup))
        log::write(L"Chat: FFXI's wrapped line indent wasn't found in FFXiMain.dll: [client] chat.noindent does nothing");
}
