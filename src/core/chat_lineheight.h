// chat.cpp's, inside its namespace after the chat log file's globals: [client] chat.lineheight, the chat window's row
// spacing (the draw's four immediates, the collapsed window's height, the expanded window's rows, the hold window's, the chat line's row),
// [client] chat.hold (how long a held line stays) and
// apply_line_height.

// [client] chat.lineheight: the chat window's row spacing, 16 pixels in the game (FFXiMain's chat draw, 0x10160da0,
// steps each row by an immediate 0x10: `add edi,-10h`, `sub edi,10h`, `add eax,-10h`, `sub edx,10h`). The four
// immediates are patched in place, so the rows spread out (the window's own height stays: fewer rows show).
constexpr int kLineHeightDefault = 16;
constexpr int kLineHeightMax = 64;
struct LineSite {
    const char* pattern;
    bool negative; // the immediate is the negated height (an `add`)
    std::uintptr_t at = 0;
};
LineSite g_line_sites[4] = {
    {"83 C7 F0 8B 4C 24 10 8D 54 24 14 8D 44 24 34 52 8B 49 18 50 E8", true},
    {"83 EF 10 3B EB 7C ?? EB 08 8B 44 24 28 89 44 24 34 E8", false},
    {"83 C0 F0 89 44 24 2C 8B 44 24 10 8D 4C 24 30 8D 54 24 34 51 8B 48 18 52", true},
    {"83 EA 10 3B C1 89 44 24 14 89 54 24 2C 0F 8C ?? ?? ?? ?? E8", false},
};
bool g_line_found = false;
int g_line_height = kLineHeightDefault;

// The chat window's own sizing (0x10161490): its height is lines * 16 less 128 (8 rows' worth) over the base the window has
// (`sub edi,8 ... shl edi,4` is (lines - 8) * 16). With another row spacing L the part per line is L: `imul edi,edi,L` and
// `add edi,-128` take their places (the same bytes), so a full window is as tall as the lines in it.
std::uintptr_t g_height_site = 0;
void write_code(std::uintptr_t at, const void* bytes, size_t size);

// The expanded log's rows (the log window's +0x58, set at 0x10137278 as it opens out): (screen height - 448) / 16 + 23, in
// the game's 16 pixel rows. Spread to another spacing, fewer fit, and the game drew the rest above the window: scrolled up,
// it stopped with its first rows out of sight. And the screen's height isn't the window's (chat.move sizes it), so rows
// were short of it too: a gap of empty rows over the first line. `sar eax,4; add eax,17h` (6 bytes) becomes a call to this:
// the window's height (ecx, just stored at +0x5C) over the spacing.
std::uintptr_t g_expand_site = 0;
constexpr std::uint8_t kExpandGame[6] = {0xC1, 0xF8, 0x04, 0x83, 0xC0, 0x17};
__declspec(naked) void expanded_rows()
{
    __asm {
        mov eax, ecx            ; the window's height
        push edx                ; (edx and ecx are the game's after the call)
        push ecx
        mov ecx, g_line_height
        cdq
        idiv ecx
        pop ecx
        pop edx
        ret
    }
}

// The expanded log's line selector (its +0x1C, row 1 the top, the rows at +0x58), in the same 16 pixel rows: drawn at
// (selector - rows) << 4 over the bottom (`shl edx,4` at 0x101378A9), and taken from the mouse as rows - (bottom - y) / 16
// (`cdq; and edx,0Fh; add eax,edx; mov ecx,eax; mov eax,[esi+58h]; sar ecx,4` at 0x10137870). By 20 px rows it stepped 16
// and fell between lines a few rows up (reported 2026-11-26). The draw's `shl edx,4` becomes `imul edx,edx,L` (3 bytes too)
// and the mouse's division a call to this, ecx = eax / L (edx is the game's again after it: it's loaded anew).
// The selected line's box (and the arrow at its top) is 16 tall from 15 over the row's bottom (`sub edx,0Fh` at
// 0x101378BB, `add ecx,10h` at 0x101378D7): by 20 px rows it sat 5 px low, clipping the line's top (2026-11-26). They
// become L - 1 and L.
std::uintptr_t g_selector_draw = 0, g_selector_mouse = 0;
constexpr std::uintptr_t kSelectorTop = 37 - 17, kSelectorHeight = 65 - 17; // the immediates, from g_selector_draw
constexpr std::uint8_t kSelectorDrawGame[3] = {0xC1, 0xE2, 0x04};
constexpr std::uint8_t kSelectorMouseGame[14] = {0x99, 0x83, 0xE2, 0x0F, 0x03, 0xC2, 0x8B, 0xC8, 0x8B, 0x46, 0x58, 0xC1, 0xF9, 0x04};
__declspec(naked) void selector_row()
{
    __asm {
        mov ecx, g_line_height
        cdq
        idiv ecx
        mov ecx, eax            ; rows up from the bottom
        ret
    }
}

void apply_selector(int height)
{
    const bool game = height == kLineHeightDefault;
    if (g_selector_draw != 0) {
        const std::uint8_t imul[3] = {0x6B, 0xD2, static_cast<std::uint8_t>(height)}; // imul edx,edx,height
        write_code(g_selector_draw, game ? kSelectorDrawGame : imul, 3);
        const std::uint8_t top = static_cast<std::uint8_t>(height - 1), tall = static_cast<std::uint8_t>(height);
        write_code(g_selector_draw + kSelectorTop, &top, 1);
        write_code(g_selector_draw + kSelectorHeight, &tall, 1);
    }
    if (g_selector_mouse != 0) {
        std::uint8_t call[14] = {0xE8, 0, 0, 0, 0, 0x8B, 0x46, 0x58, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90}; // call; mov eax,[esi+58h]
        const std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&selector_row) - (g_selector_mouse + 5));
        std::memcpy(call + 1, &rel, 4);
        write_code(g_selector_mouse, game ? kSelectorMouseGame : call, 14);
    }
}

// A place in the game's code that holds the 16 pixel row: `size` bytes at `offset` from the pattern's start, the game's
// own in `game` (put back at the default spacing)
struct RowSite {
    const char* pattern;
    int offset;
    int size;
    std::uint8_t game[4];
    std::uintptr_t at = 0;
};
void patch_row(const RowSite& site, int height, const std::uint8_t* spaced)
{
    if (site.at != 0)
        write_code(site.at + site.offset, height == kLineHeightDefault ? site.game : spaced, site.size);
}

// The hold window (Config > Chat Filters, a channel on "Hold": the windows "spoolmsg" and "splmsg2", laid on each log's
// top, up to 4 held lines) has 16 pixel rows of its own: its draw (0x101384F0) puts the last row 18 over the bottom
// (`lea edx,[eax+ecx-12h]`) and steps up by 16 (`sub esi,10h`), its sizing (0x10138670) makes it rows * 16 + 4 tall
// (`shl cx,4`, `shl eax,4`), and the log gives it its top rows, 16 each (`shl ebx,4` at 0x10164136). With another spacing its
// rows stayed 16 apart in a window as short: True Font's lines, the log's size, lay over each other and the top one was cut
// (reported 2026-12-06). The five take the spacing: L + 2, L, `imul cx,cx,L`, `imul eax,eax,L`, `imul ebx,ebx,L` (the same
// sizes), all five or none.
RowSite g_hold_sites[5] = {
    {"0F BF 46 6C 0F BF 4E 36 0F BF 3B 8D 54 08 EE", 14, 1, {0xEE}},
    {"83 C4 58 83 EE 10 83 C7 04 45", 5, 1, {0x10}},
    {"66 8B 47 1C 66 C1 E1 04 83 C1 04 51", 4, 4, {0x66, 0xC1, 0xE1, 0x04}},
    {"0F BF C0 8B 52 04 C1 E0 04 03 C1 3B D0", 6, 3, {0xC1, 0xE0, 0x04}},
    {"2A C3 C1 E3 04 66 01 5E 42", 2, 3, {0xC1, 0xE3, 0x04}},
};
bool g_hold_found = false;
// The chat line's row: while it's typed on, or a menu is up, the log keeps its last row free for it, its text 16 shorter and
// its rows 16 higher (`mov eax,-10h; add [esi+46h],ax; add [esi+2Eh],ax` at 0x101640C7). By 20 pixel rows that left 3 of
// the next row up showing at the log's top, a sliver of letters (reported 2026-12-06). It's the spacing: -L.
// With the line somewhere else (input.move, chat_place.h's line_room) the room was a gap under the last row for as long as
// it was typed on (reported 2026-12-06): none is kept then, 0 (g_line_room).
RowSite g_typing_site = {"B8 F0 FF FF FF 66 01 46 46 66 01 46 2E", 1, 4, {0xF0, 0xFF, 0xFF, 0xFF}};
bool g_line_room = true;
// A new line sliding in: the rows start (ticks left of 20) * 16 / 20 lower (`shl ecx,4` at 0x10164162), a row's worth at the
// line's first tick. `imul ecx,ecx,L`.
RowSite g_slide_site = {"0F BF CA C1 E1 04 F7 E9 C1 FA 03", 3, 3, {0xC1, 0xE1, 0x04}};

// [client] chat.hold: how long a held line stays in the hold window, in seconds (the game's 3). A held line's time left (its
// +0x140, counted down in sixtieths of a second by 0x101389E0, from when it arrived) starts as the log's +0x54, 180, which
// the log's open height is counted in too: so it's the read that changes, not the word. `mov ecx,[esi+14Ch]` ...
// `movsx edx,word ptr [ecx+54h]` (0x101389AC, the held line's set-up) become `mov edx,ticks; nop` and four bytes of nop.
constexpr int kHoldSecondsDefault = 3, kHoldSecondsMax = 60, kHoldTicks = 60;
constexpr std::ptrdiff_t kHoldTimeRead = 17; // the movsx, from the site
constexpr std::uint8_t kHoldTimeGame[6] = {0x8B, 0x8E, 0x4C, 0x01, 0x00, 0x00}, kHoldTimeReadGame[4] = {0x0F, 0xBF, 0x51, 0x54};
std::uintptr_t g_hold_time_site = 0;
int g_hold_seconds = kHoldSecondsDefault;

void apply_hold_time(int seconds)
{
    if (g_hold_time_site == 0 || seconds == g_hold_seconds)
        return;
    g_hold_seconds = seconds;
    const bool game = seconds == kHoldSecondsDefault;
    std::uint8_t ticks[6] = {0xBA, 0, 0, 0, 0, 0x90}; // mov edx,ticks; nop
    const std::int32_t count = seconds * kHoldTicks;
    std::memcpy(ticks + 1, &count, 4);
    const std::uint8_t nop[4] = {0x0F, 0x1F, 0x40, 0x00};
    write_code(g_hold_time_site, game ? kHoldTimeGame : ticks, 6);
    write_code(g_hold_time_site + kHoldTimeRead, game ? kHoldTimeReadGame : nop, 4);
    log::write(L"Chat: held lines stay %d s ([client] chat.hold)", seconds);
}

void find_row_sites(HMODULE game)
{
    g_hold_found = true;
    for (RowSite& site : g_hold_sites) {
        site.at = scan::find(game, site.pattern);
        g_hold_found = g_hold_found && site.at != 0;
    }
    if (!g_hold_found)
        log::write(L"Chat: FFXI's hold window rows weren't found in FFXiMain.dll: held lines keep 16 pixel rows with [client] chat.lineheight");
    g_typing_site.at = scan::find(game, g_typing_site.pattern);
    g_slide_site.at = scan::find(game, g_slide_site.pattern);
    if (g_typing_site.at == 0 || g_slide_site.at == 0)
        log::write(L"Chat: FFXI's chat line row or new line slide wasn't found in FFXiMain.dll: it stays 16 pixels with [client] chat.lineheight");
    g_hold_time_site = scan::find(game, "8B 8E 4C 01 00 00 C7 86 44 01 00 00 7F 7F 7F 7F 5F 0F BF 51 54 66 89 86 4A 01 00 00 89 96 40 01 00 00");
    if (g_hold_time_site == 0)
        log::write(L"Chat: FFXI's held line time wasn't found in FFXiMain.dll: [client] chat.hold does nothing");
}

void apply_line_room(int height)
{
    const std::int32_t room = g_line_room ? -height : 0; // mov eax,-height
    if (g_typing_site.at != 0)
        write_code(g_typing_site.at + g_typing_site.offset, &room, sizeof room);
}

void apply_row_sites(int height)
{
    const auto rows = static_cast<std::uint8_t>(height);
    const std::uint8_t hold[5][4] = {
        {static_cast<std::uint8_t>(-(height + 2))}, // lea edx,[eax+ecx-(height+2)]
        {rows},                                     // sub esi,height
        {0x66, 0x6B, 0xC9, rows},                   // imul cx,cx,height
        {0x6B, 0xC0, rows},                         // imul eax,eax,height
        {0x6B, 0xDB, rows},                         // imul ebx,ebx,height
    };
    for (int i = 0; g_hold_found && i < 5; ++i)
        patch_row(g_hold_sites[i], height, hold[i]);
    apply_line_room(height);
    const std::uint8_t slide[3] = {0x6B, 0xC9, rows}; // imul ecx,ecx,height
    patch_row(g_slide_site, height, slide);
}

void apply_line_height(int height)
{
    if (!g_line_found || height == g_line_height)
        return;
    for (const LineSite& site : g_line_sites) {
        auto* immediate = reinterpret_cast<std::uint8_t*>(site.at + 2);
        DWORD old = 0;
        if (!VirtualProtect(immediate, 1, PAGE_EXECUTE_READWRITE, &old))
            continue;
        *immediate = static_cast<std::uint8_t>(site.negative ? -height : height);
        VirtualProtect(immediate, 1, old, &old);
        FlushInstructionCache(GetCurrentProcess(), immediate, 1);
    }
    g_line_height = height;
    if (g_height_site != 0) {
        const bool game = height == kLineHeightDefault;
        const std::uint8_t first[3] = {0x6B, 0xFF, static_cast<std::uint8_t>(height)}; // imul edi,edi,height
        const std::uint8_t first_game[3] = {0x83, 0xEF, 0x08};                         // sub edi,8
        const std::uint8_t second[3] = {0x83, 0xC7, 0x80};                             // add edi,-128
        const std::uint8_t second_game[3] = {0xC1, 0xE7, 0x04};                        // shl edi,4
        write_code(g_height_site, game ? first_game : first, 3);
        write_code(g_height_site + 7, game ? second_game : second, 3);
    }
    if (g_expand_site != 0) {
        std::uint8_t call[6] = {0xE8, 0, 0, 0, 0, 0x90};
        const std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&expanded_rows) - (g_expand_site + 5));
        std::memcpy(call + 1, &rel, 4);
        write_code(g_expand_site, height == kLineHeightDefault ? kExpandGame : call, 6);
    }
    apply_selector(height);
    apply_row_sites(height);
    log::write(L"Chat: row spacing %d px ([client] chat.lineheight)", height);
}
