// [client] chat.move and chat2.move applied (chat.cpp): a log put where the settings say or back at the game's place, and
// both resting while fancychat stands in for the chat (g_place_rests). chat.cpp includes this inside its anonymous
// namespace, after place_chat, chat_ctrl and the menus' patch, before chatlog_refresh; it is no file of its own. Also
// line_room: the room the logs keep for the chat line, left out while input.move has it off them.
#pragma once

// Log `index` back where the game's layout puts it, place and width (log 2 goes back on log 1 by itself)
void game_place(int index)
{
    char* window = nullptr;
    if (chat_ctrl(index, &window) != nullptr)
        g_chat_layout(window, nullptr);
}

void apply_chat_place(int index, bool move, double x, double y, double width)
{
    ChatLog& log = g_logs[index];
    const bool changed = move != log.move || x != log.x || y != log.y || width != log.width;
    log.x = x, log.y = y, log.width = width;
    if (!changed || g_chat_layout == nullptr || (index == 1 && g_set_locate == nullptr))
        return;
    const bool was = log.move;
    log.move = move;
    if (move) {
        if (!g_place_rests)
            place_chat(index);
        log::write(L"Chat: chat window %d at %.1f%%, %.1f%% (bottom), %.1f%% wide ([client] %ls.move)%ls", index + 1, x, y,
                   width, index == 0 ? L"chat" : L"chat2", g_place_rests ? L", once fancychat isn't standing in for it" : L"");
    } else if (was && !g_place_rests) {
        game_place(index);
        log::write(L"Chat: chat window %d back where the game puts it", index + 1);
    }
}

// g_place_rests as fancychat comes and goes (kFancyChatAsk's 8, twice a second): a moved log back at the game's place, or
// at chat.move's again (on_frame puts it there)
void set_place_rests(bool rest)
{
    if (rest == g_place_rests || g_chat_layout == nullptr)
        return;
    g_place_rests = rest;
    if (!g_logs[0].move && !g_logs[1].move)
        return;
    if (rest)
        for (int index = 0; index < 2; ++index)
            if (g_logs[index].move)
                game_place(index);
    log::write(rest ? L"Chat: fancychat stands in for the chat: the chat windows at the game's place while it does ([client] "
                      L"chat.move and chat2.move rest; moved, fancychat took them for open and hid its chat)"
                    : L"Chat: fancychat no longer stands in for the chat: the chat windows where chat.move and chat2.move put them");
}

// Whether the logs keep room at their bottom for the chat line (chat_lineheight.h's g_typing_site): not while input.move
// has the line somewhere else, off both logs (where it is as it's typed on; closed, there's no line to keep room for)
bool line_room()
{
    if (!g_input_move || input_hidden() || g_input_line == nullptr)
        return true;
    __try {
        char* line = *g_input_line;
        const char* ctrl = line != nullptr ? *reinterpret_cast<char**>(line + 8) : nullptr;
        if (ctrl == nullptr || *reinterpret_cast<char* const*>(ctrl + 0xc) != line)
            return false;
        const short* in = reinterpret_cast<const short*>(ctrl + 0x3a);
        for (int index = 0; index < 2; ++index) {
            const char* log = chat_ctrl(index);
            const short* r = log != nullptr ? reinterpret_cast<const short*>(log + 0x3a) : nullptr;
            if (r != nullptr && in[0] < r[2] && r[0] < in[2] && in[1] < r[3] && r[1] < in[3])
                return true;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

void keep_line_room()
{
    const bool room = line_room();
    if (room == g_line_room)
        return;
    g_line_room = room;
    apply_line_room(g_line_height);
}
