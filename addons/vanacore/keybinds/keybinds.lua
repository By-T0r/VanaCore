--[[
keybinds: VanaCore's key binds window. Loaded from its scripts\boot.txt line, as any addon is (taken out, it stays off).

In game:
  /keybinds           opens or closes the window
  /keybinds new       opens it on a new bind
  /keybinds close     closes it

Make a bind by clicking its key box and pressing the keys (Ctrl, Alt, Shift and the Windows key too), or by picking them,
then typing the command. The mouse works there too: the middle and side (back, forward) buttons and the wheel's tilt as
they are, left, right and the wheel's turns with a modifier held (a plain click or turn still works the window). A
gaming mouse's further buttons reach the game as the keys its own software gives them (F13-F24 clash with no keyboard),
and are pressed here as keys. Search, filter and sort the list; click a row to edit it, Copy to make another like it. A
bind that runs lights its row.

Changes apply at once and are saved to scripts\keybinds.txt: its /bind and /unbind lines run after boot.txt at every
start, so a bind boot.txt makes can be changed here too. Remove takes a bind's line out of the file and writes nothing
else; a bind boot.txt or an addon makes comes back at the next start, and its Unbind at start button (in the editor) saves
an /unbind line to keep it away. (/bind and /unbind in the chat work as ever; the window shows them, but only what it
changes is saved.) While no key takes screenshots, a Screenshot key button binds Print Screen to /screenshot again.
--]]

addon.name    = 'keybinds'
addon.author  = 'Vekien'
addon.version = '1.0'
addon.desc    = 'A window for making, editing and removing key binds.'

local imgui = vana.imgui
local binds = vana.binds
if binds == nil or imgui == nil then
    print('keybinds needs a newer VanaCore.Core.dll (vana.binds)')
    return
end

-------------------------------------------------------------------------------
-- The look: /vana's own drawing layer (vana\draw.lua: its palette, fonts, icons, buttons, segments, drop-downs, banners
-- and tooltips), loaded into a table of this addon's as freecam and apiexplorer do, so the window is made of the same
-- pieces as /vana's
-------------------------------------------------------------------------------

local kit = { st = { anim = {}, dt = 0, last = 0 } }
do
    local chunk, err = loadfile(vana.paths.addons .. '\\vanacore\\vana\\draw.lua')
    if chunk ~= nil then
        local ok, why = pcall(chunk, kit)
        err = not ok and why or nil
    end
    if err ~= nil then
        print('keybinds: vana\\draw.lua: ' .. tostring(err))
        return
    end
end

local S, P, fonts = kit.S, kit.P, kit.fonts
local BODY, SMALL = kit.BODY, kit.SMALL

-- icons this window uses that /vana's list (kit.FA) hasn't: Font Awesome's code points
kit.FA.mouse = 0xF8CC

-- Segoe UI as /vana has it, the cuts this window uses (the icons are ImGui's own font). Added in the first frame the window
-- draws, used from the next: ImGui takes a new font up between frames. A Windows (or Wine) without one gets the next.
function kit.load_fonts()
    local dir = ((os and os.getenv and os.getenv('WINDIR')) or 'C:\\Windows') .. '\\Fonts\\'
    local function add(file, fallback)
        local found = io and io.open and io.open(dir .. file, 'rb')
        if not found then
            return fallback
        end
        found:close()
        return imgui.AddFontFromFileTTF(dir .. file, 18) or fallback
    end
    fonts.icons = imgui.GetFont()
    fonts.text = add('segoeui.ttf', fonts.icons)
    fonts.semi = add('seguisb.ttf', fonts.text)
    fonts.bold_italic = add('segoeuiz.ttf', fonts.semi)
    fonts.semi_italic = add('seguisbi.ttf', fonts.semi)
end

-- as big as /vana's window ([vana] scale, a percent), times [keybinds] scale (a percent too, default 100)
local function user_percent()
    local vana_scale = tonumber(vana.config.get('vana', 'scale')) or 100
    local own = tonumber(vana.config.get('keybinds', 'scale')) or 100
    return vana_scale * own / 100
end

-------------------------------------------------------------------------------
-- Keys and their names
-------------------------------------------------------------------------------

local MODS = {
    { 'ctrl', 'Ctrl', '^' }, { 'alt', 'Alt', '!' }, { 'shift', 'Shift', '+' }, { 'win', 'Win', '@' },
    { 'apps', 'Apps', '#' },
}

local PRETTY = {
    up = 'Up', down = 'Down', left = 'Left', right = 'Right', insert = 'Insert', delete = 'Delete', home = 'Home',
    ['end'] = 'End', pageup = 'Page Up', pagedown = 'Page Down', escape = 'Esc', enter = 'Enter', space = 'Space',
    tab = 'Tab', backspace = 'Backspace', capslock = 'Caps Lock', numlock = 'Num Lock', scrolllock = 'Scroll Lock',
    pause = 'Pause', printscreen = 'Print Screen', prtsc = 'Print Screen', sysrq = 'Print Screen', snapshot = 'Print Screen',
    apps = 'Menu', lwin = 'Left Win', rwin = 'Right Win', grave = '`', minus = '-', equals = '=',
    lbracket = '[', rbracket = ']', backslash = '\\', semicolon = ';', apostrophe = "'", comma = ',', period = '.',
    slash = '/', numpadenter = 'Num Enter', lbutton = 'Mouse Left', rbutton = 'Mouse Right', mbutton = 'Mouse Middle',
    xbutton1 = 'Mouse 4 (Back)', xbutton2 = 'Mouse 5 (Forward)', wheelup = 'Wheel Up', wheeldown = 'Wheel Down',
    wheelleft = 'Wheel Left', wheelright = 'Wheel Right',
}

local function pretty(key)
    local lower = key:lower()
    if PRETTY[lower] ~= nil then
        return PRETTY[lower]
    end
    local digit = lower:match('^numpad(%d)$')
    if digit ~= nil then
        return 'Num ' .. digit
    end
    if lower:match('^numpad.') then
        return 'Num ' .. lower:sub(7)
    end
    return key
end

local KEY_NAMES = binds.keys()
local KEY_ITEMS, KEY_POS = {}, {}
for i, name in ipairs(KEY_NAMES) do
    KEY_ITEMS[i] = pretty(name)
    KEY_POS[name:lower()] = i
end

local function modifier_words(entry)
    local words = {}
    for _, mod in ipairs(MODS) do
        if entry[mod[1]] then
            words[#words + 1] = mod[2]
        end
    end
    return words
end

local function trim(text)
    return (text or ''):match('^%s*(.-)%s*$')
end

-- what a bind runs, as the chat line it becomes (binds.cpp's line_for)
local function line_for(command)
    if command:sub(1, 1) == '/' then
        return command
    end
    if command:lower():sub(1, 6) == 'input ' then
        return trim(command:sub(7))
    end
    return '//' .. command
end

-- "^!%f1": the key as /bind takes it, from an editor's choices
local function spec_of(ed)
    local spec = ''
    for _, mod in ipairs(MODS) do
        if ed[mod[1]] then
            spec = spec .. mod[3]
        end
    end
    if ed.when == 2 then
        spec = spec .. '%'
    elseif ed.when == 3 then
        spec = spec .. '$'
    end
    return spec .. (ed.key or '')
end

-------------------------------------------------------------------------------
-- What's saved: scripts\keybinds.txt, the changes made here, replayed after boot.txt (VanaCore's //keybinds apply)
-------------------------------------------------------------------------------

local FILE_DIR = vana.paths.install .. '\\scripts'
local FILE = FILE_DIR .. '\\keybinds.txt'
local EXPORT = FILE_DIR .. '\\binds-export.txt'

local saved = {} -- { id = 'up ^f6' or nil, text = '/bind up ^f6 ...' } in order
local save_error = nil

local MOD_FLAG = { ['^'] = 'c', ['!'] = 'a', ['@'] = 'w', ['#'] = 'p', ['+'] = 's', ['~'] = 's', ['%'] = 'x', ['$'] = 'o' }

-- A key's identity: the same for ^!f6 and !^f6 (the modifiers in any order, as /bind takes them), up or down
local function id_of(spec, up)
    local text = spec:lower()
    local flags, at = {}, 1
    while at < #text and MOD_FLAG[text:sub(at, at)] ~= nil do
        flags[#flags + 1] = MOD_FLAG[text:sub(at, at)]
        at = at + 1
    end
    table.sort(flags)
    return (up and 'up ' or '') .. table.concat(flags) .. ':' .. text:sub(at)
end

local function load_saved()
    saved = {}
    local file = io.open(FILE, 'rb')
    if file == nil then
        return
    end
    local text = file:read('*a') or ''
    file:close()
    text = text:gsub('^\239\187\191', '')
    for line in text:gmatch('[^\r\n]+') do
        line = trim(line)
        local op, rest = line:match('^//?(%a+)%s+(.*)$')
        op = op and op:lower() or nil
        if op == 'bind' or op == 'unbind' then
            local up = false
            local word, tail = rest:match('^(%S+)%s*(.*)$')
            for _ = 1, 2 do
                local flag = word and word:lower() or ''
                if flag == 'up' or flag == '-up' or flag == '-u' then
                    up = true
                elseif flag ~= 'down' and flag ~= '-down' and flag ~= '-d' then
                    break
                end
                word, tail = tail:match('^(%S+)%s*(.*)$')
            end
            saved[#saved + 1] = { id = word ~= nil and id_of(word, up) or nil, text = line, op = op }
        elseif line ~= '' and line:sub(1, 1) ~= '#' then
            saved[#saved + 1] = { text = line }
        end
    end
end

-- `op` 'bind' or 'unbind' for the key: what the file says about it from now on
local function drop(id)
    for i = #saved, 1, -1 do
        if saved[i].id == id then
            table.remove(saved, i)
        end
    end
end

local function record(op, spec, up, command)
    local id = id_of(spec, up)
    drop(id)
    saved[#saved + 1] = {
        id = id,
        op = op,
        text = '/' .. op .. ' ' .. (up and 'up ' or '') .. spec .. (command ~= nil and (' ' .. command) or ''),
    }
end

-- The keys boot.txt and the addons had bound when this file replayed, by id; nil until it has (then every key counts as one)
local function base_ids()
    local list = binds.base ~= nil and binds.base() or nil -- (a VanaCore without it: every key counts)
    if list == nil then
        return nil
    end
    local ids = {}
    for _, entry in ipairs(list) do
        ids[id_of(entry.spec, entry.up)] = true
    end
    return ids
end

-- Whether boot.txt or an addon bound this key (so it comes back at every start unless the file /unbinds it)
local function is_base(spec, up)
    local base = base_ids()
    return base ~= nil and base[id_of(spec, up)] == true
end

local function write_saved()
    -- /unbind lines for keys nothing else bound do nothing (earlier versions left one behind for every key removed here)
    local base = base_ids()
    if base ~= nil then
        for i = #saved, 1, -1 do
            if saved[i].op == 'unbind' and saved[i].id ~= nil and not base[saved[i].id] then
                table.remove(saved, i)
            end
        end
    end
    if not vana.fs.exists(FILE_DIR) then
        vana.fs.create_dir(FILE_DIR)
    end
    local file, why = io.open(FILE, 'wb')
    if file == nil then
        save_error = why or "the file couldn't be opened"
        return false
    end
    file:write('# Written by the keybinds window (/keybinds). It runs after boot.txt at every start: /bind lines make or change\n')
    file:write("# binds, /unbind lines take away ones boot.txt or an addon made. Edit it freely; the window keeps what's here.\n")
    for _, item in ipairs(saved) do
        file:write(item.text, '\n')
    end
    file:close()
    save_error = nil
    return true
end

-------------------------------------------------------------------------------
-- State
-------------------------------------------------------------------------------

local state = {
    open = false,
    entries = {},
    next_refresh = 0,
    search = { '' },
    filters = { ctrl = false, alt = false, shift = false, win = false, release = false, chat = false },
    sort = 1, -- SORTS' index
    ed = nil,
    toast = nil,
    view = { rows = {}, shown = 0 },
    dirty = true,
    reported = {},
}

local FILTERS = {
    { 'ctrl', 'Ctrl' }, { 'alt', 'Alt' }, { 'shift', 'Shift' }, { 'win', 'Win' }, { 'release', 'Release' },
    { 'chat', 'Chat' },
}

local function fail(where, err)
    local message = where .. ': ' .. tostring(err)
    if not state.reported[message] then
        state.reported[message] = true
        vana.log(message)
    end
end

local function mask_of(entry)
    return (entry.ctrl and 1 or 0) + (entry.alt and 2 or 0) + (entry.shift and 4 or 0) + (entry.win and 8 or 0)
        + (entry.apps and 16 or 0)
end

local function group_title(entry)
    local words = modifier_words(entry)
    return #words == 0 and 'No modifier' or table.concat(words, ' + ')
end

local function refresh()
    state.entries = binds.list()
    for i, entry in ipairs(state.entries) do
        entry.index = i
        entry.mask = mask_of(entry)
        local words = modifier_words(entry)
        entry.hay = (table.concat(words, ' ') .. ' ' .. entry.key .. ' ' .. pretty(entry.key) .. ' ' .. entry.spec .. ' '
            .. entry.command .. (entry.up and ' release up' or '') .. (entry.when ~= 'always' and ' chat ' .. entry.when or '')):lower()
    end
    state.dirty = true
end

local SORTS = {
    function(a, b) -- by key: modifiers, then the key
        if a.mask ~= b.mask then return a.mask < b.mask end
        if a.vk ~= b.vk then return a.vk < b.vk end
        if a.up ~= b.up then return not a.up end
        return a.index < b.index
    end,
    function(a, b) return a.index < b.index end, -- order made
    function(a, b) -- command
        local x, y = a.command:lower(), b.command:lower()
        if x ~= y then return x < y end
        return a.index < b.index
    end,
    function(a, b) -- recently used
        local x, y = a.fired_ago >= 0 and a.fired_ago or math.huge, b.fired_ago >= 0 and b.fired_ago or math.huge
        if x ~= y then return x < y end
        return a.index < b.index
    end,
}

local function rebuild()
    state.dirty = false
    local words = {}
    for word in state.search[1]:lower():gmatch('%S+') do
        words[#words + 1] = word
    end
    local shown = {}
    for _, entry in ipairs(state.entries) do
        local keep = true
        local f = state.filters
        if (f.ctrl and not entry.ctrl) or (f.alt and not entry.alt) or (f.shift and not entry.shift) or (f.win and not entry.win)
            or (f.release and not entry.up) or (f.chat and entry.when == 'always') then
            keep = false
        end
        for _, word in ipairs(words) do
            if keep and not entry.hay:find(word, 1, true) then
                keep = false
            end
        end
        if keep then
            shown[#shown + 1] = entry
        end
    end
    local sort = state.sort
    table.sort(shown, SORTS[sort] or SORTS[1])
    local rows = {}
    local previous, group = nil, nil
    for _, entry in ipairs(shown) do
        if sort == 1 and entry.mask ~= previous then
            previous = entry.mask
            group = { group = group_title(entry), count = 0 }
            rows[#rows + 1] = group
        end
        if sort == 1 then
            group.count = group.count + 1
        end
        rows[#rows + 1] = { entry = entry }
    end
    state.view = { rows = rows, shown = #shown }
end

local function toast(text, kind, undo)
    state.toast = { text = text, kind = kind or 'ok', at = vana.time.clock(), undo = undo }
end

-------------------------------------------------------------------------------
-- Making, changing and removing binds
-------------------------------------------------------------------------------

local function stop_capture()
    if state.ed ~= nil and state.ed.capturing then
        binds.capture_end()
        state.ed.capturing = false
    end
end

local function close_editor()
    stop_capture()
    state.ed = nil
end

local function start_capture()
    local ed = state.ed
    if ed ~= nil then
        binds.capture_begin()
        ed.capturing = true
        ed.capture_at = vana.time.clock()
    end
end

local function new_editor(from, capture)
    close_editor()
    local when = from and (from.when == 'closed' and 2 or from.when == 'open' and 3 or 1) or 1
    state.ed = {
        orig = nil, ctrl = from ~= nil and from.ctrl or false, alt = from ~= nil and from.alt or false,
        shift = from ~= nil and from.shift or false, win = from ~= nil and from.win or false,
        apps = from ~= nil and from.apps or false, key = nil, up = from and from.up or false, when = when, command = { from and from.command or '' }, capturing = false,
        key_index = { 0 }, focus = false,
    }
    if capture then
        start_capture()
    end
end

local function edit_entry(entry)
    close_editor()
    state.ed = {
        orig = entry, ctrl = entry.ctrl, alt = entry.alt, shift = entry.shift, win = entry.win, apps = entry.apps,
        key = entry.key, up = entry.up, when = entry.when == 'closed' and 2 or entry.when == 'open' and 3 or 1,
        command = { entry.command }, capturing = false, key_index = { 0 }, focus = false,
    }
end

local function label_of(entry)
    local words = modifier_words(entry)
    words[#words + 1] = pretty(entry.key)
    return table.concat(words, ' + ')
end

-- Take the bind away and its line out of scripts\keybinds.txt; no /unbind is written. A bind boot.txt or an addon made
-- comes back at the next start (unbind_at_start is for those).
local function remove_entry(entry, quiet)
    local again = is_base(entry.spec, entry.up)
    binds.remove(entry)
    drop(id_of(entry.spec, entry.up))
    local ok = write_saved()
    refresh()
    if not quiet then
        local text = 'Removed ' .. label_of(entry) .. (again and ' (boot.txt or an addon binds it again at start)' or '')
        toast(ok and text or ("Removed, but scripts\\keybinds.txt couldn't be written"), ok and 'ok' or 'bad', function()
            binds.add(entry.spec, entry.command, entry.up)
            record('bind', entry.spec, entry.up, entry.command)
            write_saved()
            refresh()
            toast('Brought back ' .. label_of(entry))
        end)
    end
end

-- For a bind boot.txt or an addon made: take it away now and save an /unbind line, so it stays away at every start
local function unbind_at_start(entry)
    binds.remove(entry)
    record('unbind', entry.spec, entry.up)
    local ok = write_saved()
    refresh()
    toast(ok and ('Unbound ' .. label_of(entry) .. ' at every start') or ("Unbound, but scripts\\keybinds.txt couldn't be written"), ok and 'ok' or 'bad', function()
        drop(id_of(entry.spec, entry.up))
        binds.add(entry.spec, entry.command, entry.up)
        write_saved()
        refresh()
        toast('Brought back ' .. label_of(entry))
    end)
end

-- The screenshot key: Print Screen running /screenshot, as VanaCore binds it at start (and Ashita's boot.txt, SYSRQ)
local PRINT_SCREEN = 0x2C -- VK_SNAPSHOT
local PRINT_SCREEN_NAMES = { 'printscreen', 'prtsc', 'sysrq', 'snapshot' } -- /bind's names for it (binds.cpp)

local function is_screenshot(command)
    return trim(command):lower():match('^/*(%S+)') == 'screenshot'
end

-- whether any bind takes screenshots (on Print Screen or not): the window offers the button only while none does
local function has_screenshot_bind()
    for _, entry in ipairs(state.entries) do
        if is_screenshot(entry.command) then
            return true
        end
    end
    return false
end

-- the bind on Print Screen alone, pressed, at any time, in binds.list() or binds.base()
local function print_screen_bind(list)
    for _, entry in ipairs(list or {}) do
        if entry.vk == PRINT_SCREEN and mask_of(entry) == 0 and not entry.up and entry.when == 'always' then
            return entry
        end
    end
    return nil
end

-- Bind Print Screen to take screenshots again. Where the start binds it so (VanaCore does, boot.txt may), the bind is made
-- now and scripts\keybinds.txt's lines for the key go, so the start's is back for good; else a /bind line is saved.
local function make_screenshot_bind()
    local was = print_screen_bind(binds.list())
    local before = {}
    for i, item in ipairs(saved) do
        before[i] = item
    end
    local start = print_screen_bind(binds.base ~= nil and binds.base() or nil)
    local from_start = start ~= nil and is_screenshot(start.command)
    local spec = from_start and start.spec or 'printscreen'
    local command = from_start and start.command or '/screenshot'
    local ok, why = binds.add(spec, command, false)
    if not ok then
        toast("Couldn't bind Print Screen: " .. tostring(why), 'bad')
        return
    end
    for _, name in ipairs(PRINT_SCREEN_NAMES) do
        drop(id_of(name, false))
    end
    if not from_start then
        record('bind', spec, false, command)
    end
    local written = write_saved()
    refresh()
    local text = 'Print Screen takes screenshots' .. (was ~= nil and (' (it ran ' .. was.command .. ')') or '')
    toast(written and text or ("Bound, but scripts\\keybinds.txt couldn't be written"), written and 'ok' or 'bad', function()
        saved = before
        if was ~= nil then
            binds.add(was.spec, was.command, false)
        else
            binds.remove({ vk = PRINT_SCREEN, up = false, when = 'always' })
        end
        write_saved()
        refresh()
        toast('Print Screen is as it was')
    end)
end

-- what's wrong with the editor (problem: it can't be saved) or worth a word (warning)
local function check(ed)
    if ed.key == nil then
        return 'Choose a key: click the box and press it, or pick one below.'
    end
    if trim(ed.command[1]) == '' then
        return 'Type the command it runs.'
    end
    local spec = spec_of(ed):lower()
    for _, entry in ipairs(state.entries) do
        local same = entry.spec:lower() == spec and entry.up == ed.up
        local mine = ed.orig ~= nil and entry.spec:lower() == ed.orig.spec:lower() and entry.up == ed.orig.up
        if same and not mine then
            return nil, 'Already bound to ' .. entry.command .. ': saving replaces it.'
        end
    end
    return nil, nil
end

local function save_editor()
    local ed = state.ed
    if ed == nil or check(ed) ~= nil then
        return
    end
    local spec = spec_of(ed)
    local command = trim(ed.command[1])
    local old = ed.orig
    if old ~= nil and (old.spec:lower() ~= spec:lower() or old.up ~= ed.up) then
        binds.remove(old)
        drop(id_of(old.spec, old.up))
    end
    local ok, why = binds.add(spec, command, ed.up)
    if not ok then
        toast("Couldn't bind it: " .. tostring(why), 'bad')
        return
    end
    record('bind', spec, ed.up, command)
    local written = write_saved()
    close_editor()
    refresh()
    toast(written and ('Saved ' .. spec) or ("Bound, but scripts\\keybinds.txt couldn't be written"), written and 'ok' or 'bad')
end

local function export_all()
    local file, why = io.open(EXPORT, 'wb')
    if file == nil then
        toast("Couldn't write scripts\\binds-export.txt: " .. tostring(why), 'bad')
        return
    end
    file:write('# Every key bind at ' .. os.date('%Y-%m-%d %H:%M') .. ' (/exec binds-export runs them)\n')
    local entries = binds.list()
    for _, entry in ipairs(entries) do
        file:write('/bind ', entry.up and 'up ' or '', entry.spec, ' ', entry.command, '\n')
    end
    file:close()
    toast('Wrote ' .. #entries .. ' binds to scripts\\binds-export.txt')
end

-------------------------------------------------------------------------------
-- Drawing: the window as /vana's and Free camera's are (its own frame, a top line with the icon, the name and the close, a
-- hairline under it), out of vana\draw.lua's pieces
-------------------------------------------------------------------------------

-- NoTitleBar, NoResize, NoScrollbar, NoScrollWithMouse, NoCollapse, NoBackground, NoNavInputs: the frame, the top line and
-- the resize corner are drawn here
local WINDOW = kit.WINDOW_FLAGS
local PAD = 18     -- the window's margin, left and right
local TITLE_H = 42 -- the top line: the icon, the name, the count, Screenshot key, New bind and the close
local TOOL_H = 48  -- the search, the filters and the sort
local SEARCH_H = 30
local ROW_H = 34   -- a bind's row
local GROUP_H = 30 -- a modifier group's heading in the list
local FOOT_H = 38  -- the status line: what was done (Undo), Export all
local GRIP = 18    -- the resize corner, bottom right
local MIN_W, MIN_H = 720, 480
local LABEL_W = 92 -- the editor's labels, down its left
local LINE = '#96C3FF' -- /vana's headings' line (faint)

local ui = { grab = nil, size = nil, next_size = nil }

-- ImGui's own widgets in the window (the search and command boxes, the scroll bar, tooltips) in /vana's colours, as
-- apiexplorer's push_theme does. ImGuiCol numbers past kit.COL's: ResizeGrip 30 to 32, InputTextCursor 33, TextSelectedBg 53.
local THEME = {}
for _, c in ipairs({
    { kit.COL.Text, P.text }, { kit.COL.TextDisabled, P.dim }, { kit.COL.ChildBg, P.bg, 0 }, { kit.COL.PopupBg, '#0F1118' },
    { kit.COL.Border, P.border }, { kit.COL.FrameBg, P.well }, { kit.COL.FrameBgHovered, P.well },
    { kit.COL.FrameBgActive, P.well }, { kit.COL.ScrollbarBg, P.bg, 0 }, { kit.COL.ScrollbarGrab, '#3A4158' },
    { kit.COL.ScrollbarGrabHovered, '#4A5270' }, { kit.COL.ScrollbarGrabActive, P.accent_lo }, { 30, P.bg, 0 },
    { 31, P.accent_lo }, { 32, P.accent }, { 33, P.accent2 }, { 53, P.accent, 0.35 },
}) do
    THEME[#THEME + 1] = { c[1], kit.rgba(c[2], c[3]) }
end

local function push_theme()
    for _, c in ipairs(THEME) do
        imgui.PushStyleColor(c[1], c[2])
    end
    local VAR = kit.VAR
    imgui.PushStyleVar(VAR.WindowPadding, { 0, 0 })
    imgui.PushStyleVar(VAR.WindowRounding, S(6))
    imgui.PushStyleVar(VAR.WindowBorderSize, 0)
    imgui.PushStyleVar(VAR.FramePadding, { S(10), S(8) })
    imgui.PushStyleVar(VAR.FrameRounding, S(4))
    imgui.PushStyleVar(VAR.ItemSpacing, { S(8), S(4) })
    imgui.PushStyleVar(VAR.ScrollbarSize, S(10))
    imgui.PushStyleVar(VAR.ScrollbarRounding, S(5))
end

local function pop_theme()
    imgui.PopStyleVar(8)
    imgui.PopStyleColor(#THEME)
end

local CLEAR = kit.rgba(P.well, 0)

-- ImGui's text field over a box drawn here: see-through, no frame of its own. Returns what InputTextWithHint does.
local function bare_input(id, hint, buffer, size, flags, x, y, w, h, font_size)
    imgui.SetCursorScreenPos({ x, y + 1 })
    imgui.SetNextItemWidth(w)
    imgui.PushStyleColor(kit.COL.FrameBg, CLEAR)
    imgui.PushStyleColor(kit.COL.FrameBgHovered, CLEAR)
    imgui.PushStyleColor(kit.COL.FrameBgActive, CLEAR)
    imgui.PushStyleVar(kit.VAR.FramePadding, { S(6), math.max(0, (h - 2 - S(font_size)) / 2) })
    imgui.PushStyleVar(kit.VAR.FrameBorderSize, 0)
    kit.push(fonts.text, font_size)
    local result = imgui.InputTextWithHint(id, hint, buffer, size, flags or 0)
    kit.pop()
    imgui.PopStyleVar(2)
    imgui.PopStyleColor(3)
    return result
end

-- The search, as /vana's: a dark well with a lighter edge and a shadow under it, the magnifier, ImGui's field in it, and a
-- red x that clears it. Returns whether the text changed.
local function search_box(id, buffer, hint, x, y, w)
    local dl = imgui.GetWindowDrawList()
    local h = S(SEARCH_H)
    kit.fill(dl, x + S(1), y + S(4), w, h, '#000000', S(6), 0, 0.18)
    kit.fill(dl, x + S(1), y + S(2), w, h, '#000000', S(6), 0, 0.3)
    kit.fill(dl, x, y, w, h, P.search, S(6))
    kit.outline(dl, x, y, w, h, P.search_edge, S(6))
    kit.icon_centred(dl, x + S(14), y + h / 2, 'search', P.faint, 9)
    local typed = buffer[1] ~= ''
    local changed = bare_input(id, hint, buffer, 128, 0, x + S(24), y, w - S(24) - (typed and S(28) or S(4)), h, SMALL + 1)
    if typed and kit.icon_button(id .. '.clear', x + w - S(15), y + h / 2, 'close', 12, '#FFA7AE', P.rose) then
        buffer[1] = ''
        changed = true
    end
    return changed
end

-- a label in the editor's left column: small spaced capitals, grey; returns its width
local function label(dl, x, cy, text)
    return kit.text_spaced(dl, x, cy, text, P.dim, fonts.semi, SMALL - 1, 1, S(1.2))
end

-- a key as a keycap, `main` the key itself (lit in the accent), a modifier else; returns its width
local function keycap(dl, x, cy, text, main, h)
    local size = SMALL - 0.5
    local w = kit.measure(text, fonts.semi, size) + S(14)
    local y = cy - h / 2
    if main then
        kit.fill(dl, x, y, w, h, P.accent_bg, S(4))
        kit.outline(dl, x, y, w, h, P.accent_lo, S(4))
        kit.text_centred(dl, x, y, w, h, text, P.accent2, fonts.semi, size)
    else
        kit.fill(dl, x, y, w, h, P.seg, S(4))
        kit.outline(dl, x, y, w, h, '#FFFFFF', S(4), 0, 1, 0.08)
        kit.text_centred(dl, x, y, w, h, text, P.text, fonts.semi, size)
    end
    return w
end

-- the key combination as keycaps, from x; returns the width it took
local function draw_combo(dl, x, cy, entry, key, h)
    local at = x
    for _, mod in ipairs(MODS) do
        if entry[mod[1]] then
            at = at + keycap(dl, at, cy, mod[2], false, h) + S(4)
        end
    end
    if key ~= nil then
        at = at + keycap(dl, at, cy, pretty(key), true, h) + S(4)
    end
    return at - x
end

local function tags_of(entry)
    local tags = {}
    if entry.up then
        tags[#tags + 1] = 'ON RELEASE'
    end
    if entry.when == 'closed' then
        tags[#tags + 1] = 'CHAT CLOSED'
    elseif entry.when == 'open' then
        tags[#tags + 1] = 'CHAT OPEN'
    end
    return tags
end

-- what a row's keycaps and tags take (draw_combo's and kit.pill's widths, with their gaps), without drawing them
local function key_width(entry)
    local w = 0
    for _, mod in ipairs(MODS) do
        if entry[mod[1]] then
            w = w + kit.measure(mod[2], fonts.semi, SMALL - 0.5) + S(14) + S(4)
        end
    end
    w = w + kit.measure(pretty(entry.key), fonts.semi, SMALL - 0.5) + S(14) + S(4) + S(4)
    for _, tag in ipairs(tags_of(entry)) do
        w = w + kit.measure(tag, fonts.semi, SMALL - 2) + S(10) + S(6)
    end
    return w
end

local function when_tip(entry)
    return entry.command .. '\n' .. (entry.up and 'Runs when the key is released' or 'Runs when the key is pressed')
        .. (entry.when == 'closed' and '\nOnly while the chat line is closed' or entry.when == 'open' and '\nOnly while the chat line is open' or '')
end

-- a row's buttons while the mouse is on it, right to left: { what, icon, tooltip }
local ACTIONS = { { 'edit', 'pen', 'Edit' }, { 'copy', 'copy', 'Copy: a new bind like this one' }, { 'remove', 'trash', 'Remove' } }
local ACTION_W = 26

-- a modifier group's heading: its name in small spaced capitals, the count, a faint line to the right
local function draw_group(dl, row, x, y, w)
    local cy = y + S(GROUP_H) / 2 + S(3)
    local tw = kit.text_spaced(dl, x + S(4), cy, row.group:upper(), LINE, fonts.semi, SMALL - 0.5, 1, S(1.2))
    local count = tostring(row.count)
    local after = x + S(4) + tw + S(8)
    kit.text_mid(dl, after, cy, count, P.faint, fonts.text, SMALL)
    kit.hline(dl, after + kit.measure(count, fonts.text, SMALL) + S(10), x + w - S(4), cy, LINE, 0.16)
end

-- one bind's row; returns what was asked of it: 'edit', 'copy', 'remove' or nil
-- `col`: where the commands start, from x (the list's widest keys)
local function draw_row(dl, entry, n, x, y, w, col)
    local h = S(ROW_H)
    local cy = y + h / 2
    local over = kit.over(x, y, w, h)
    local being_edited = state.ed ~= nil and state.ed.orig
    local selected = being_edited and being_edited.spec == entry.spec and being_edited.up == entry.up

    if selected then
        kit.fill(dl, x, y, w, h, P.accent_bg, S(4), 0, 0.9)
        kit.fill(dl, x, y + S(6), S(2), h - S(12), P.accent, S(1))
    elseif over then
        kit.fill(dl, x, y, w, h, P.hover, S(4), 0, 0.8)
    end
    local fired = entry.fired_ago
    if fired >= 0 and fired < 1.5 then
        local t = 1 - fired / 1.5
        kit.fill(dl, x, y, w, h, P.accent, S(4), 0, 0.22 * t)
        kit.fill(dl, x, y + S(6), S(2), h - S(12), P.cyan, S(1), 0, t)
    end

    -- the buttons first, so they take the mouse from the row's own
    local action, icons_w = nil, 0
    if over then
        local bx = x + w - S(16)
        for i = #ACTIONS, 1, -1 do
            local a = ACTIONS[i]
            local clicked, hovered = kit.icon_button('##kb.' .. a[1] .. n, bx, cy, a[2], 11, a[1] == 'remove' and P.rose or P.text,
                                                     P.dim)
            if hovered then
                kit.tooltip(a[3])
            end
            if clicked then
                action = a[1]
            end
            bx = bx - S(ACTION_W)
        end
        icons_w = S(ACTION_W) * #ACTIONS + S(8)
    end
    local row_over, row_clicked = kit.hit('##kb.row' .. n, x, y, w - icons_w, h)

    local used = draw_combo(dl, x + S(12), cy, entry, entry.key, S(22))
    local at = x + S(12) + used + S(4)
    for _, tag in ipairs(tags_of(entry)) do
        at = at + kit.pill(dl, at, cy, tag) + S(6)
    end

    local command_x = math.max(x + col, at + S(12))
    local room = x + w - S(12) - icons_w - command_x
    if room > S(20) then
        kit.text_mid(dl, command_x, cy, kit.fit(entry.command, room, fonts.text, BODY - 0.5),
                     (over or selected) and P.text or P.text2, fonts.text, BODY - 0.5)
    end
    if row_over and imgui.GetMousePos() > command_x - S(4) then
        kit.tooltip(when_tip(entry))
    end
    if action == nil and row_clicked then
        action = 'edit'
    end
    return action
end

local function draw_list_contents()
    local dl = imgui.GetWindowDrawList()
    local x, y = imgui.GetCursorScreenPos()
    local w = (imgui.GetContentRegionAvail()) - S(4)
    local view = state.view
    if #state.entries == 0 or view.shown == 0 then
        local cy = y + S(60)
        local first = #state.entries == 0 and 'No key binds yet' or 'No bind matches'
        kit.text_centred(dl, x, cy - S(12), w, S(24), first, P.text2, fonts.semi, BODY)
        if #state.entries == 0 then
            kit.text_centred(dl, x, cy + S(10), w, S(20), 'Click New bind, or use /bind in the chat. Binds from boot.txt show here too.',
                             P.dim, fonts.text, SMALL + 0.5)
        end
        imgui.SetCursorScreenPos({ x, y })
        imgui.Dummy({ 1, S(120) })
        return
    end
    -- rows out of sight take their room and draw nothing
    local _, top = imgui.GetWindowPos()
    local bottom = top + imgui.GetWindowHeight()
    -- the commands in one column, after the widest keys shown (no further than a third of the list across)
    local col = S(140)
    for _, row in ipairs(view.rows) do
        if row.entry ~= nil then
            col = math.max(col, S(12) + key_width(row.entry) + S(20))
        end
    end
    col = math.min(col, math.max(S(140), math.floor(w / 3)))
    local action, target = nil, nil
    local n = 0
    for _, row in ipairs(view.rows) do
        local h = row.group ~= nil and S(GROUP_H) or S(ROW_H) + S(2)
        if row.entry ~= nil then
            n = n + 1
        end
        if y + h >= top and y <= bottom then
            if row.group ~= nil then
                draw_group(dl, row, x, y, w)
            else
                local asked = draw_row(dl, row.entry, n, x, y, w, col)
                if asked ~= nil then
                    action, target = asked, row.entry
                end
            end
        end
        y = y + h
    end
    imgui.SetCursorScreenPos({ x, y })
    imgui.Dummy({ 1, S(8) })
    if action == 'edit' then
        edit_entry(target)
    elseif action == 'copy' then
        new_editor(target, true)
    elseif action == 'remove' then
        remove_entry(target)
    end
end

-- the list, scrolling in a child window of its own
local function draw_list(x, y, w, h)
    imgui.SetCursorScreenPos({ x, y })
    imgui.PushStyleVar(kit.VAR.WindowPadding, { 0, 0 })
    local shown = imgui.BeginChild('##kb.list', { w, math.max(S(60), h) }, 0, kit.NO_NAV)
    imgui.PopStyleVar(1)
    if shown then
        local ok, err = pcall(draw_list_contents)
        if not ok then
            fail('drawing the list', err)
        end
    end
    imgui.EndChild()
end

-- the "click, then press the keys" box at x, y, w wide
local function draw_capture(dl, ed, x, y, w, h)
    local hovered, clicked = kit.hit('##kb.capture', x, y, w, h)
    if clicked then
        if ed.capturing then
            stop_capture()
        else
            start_capture()
        end
    end

    local live = {}
    if ed.capturing then
        live = binds.capture()
        if live.done or not live.active or vana.time.clock() - ed.capture_at > 20 then
            binds.capture_end()
            ed.capturing = false
            if live.done and not live.cancelled and live.key ~= nil then
                for _, mod in ipairs(MODS) do
                    ed[mod[1]] = live[mod[1]] == true
                end
                ed.key = live.key
                ed.focus = true
            end
        end
    end

    local cy = y + h / 2
    kit.fill(dl, x, y, w, h, P.search, S(6))
    if ed.capturing then
        kit.outline(dl, x, y, w, h, P.accent, S(6), 0, 2)
    else
        kit.outline(dl, x, y, w, h, hovered and P.accent_lo or P.search_edge, S(6))
    end
    kit.icon_centred(dl, x + S(16), cy, ed.capturing and 'keyboard' or 'mouse', ed.capturing and P.accent or P.faint, 10)
    local lx = x + S(32)
    if ed.capturing then
        local used = draw_combo(dl, lx, cy, live, nil, S(24))
        local pulse = 0.55 + 0.45 * math.abs(math.sin(vana.time.clock() * 3))
        kit.text_mid(dl, lx + used, cy, used > 0 and 'now the key, button or wheel...' or 'Press the keys or a mouse button...',
                     P.accent2, fonts.text, BODY - 0.5, pulse)
        kit.text_right_mid(dl, x + w - S(12), cy, 'Esc cancels', P.dim, fonts.text, SMALL)
    elseif ed.key ~= nil then
        draw_combo(dl, lx, cy, ed, ed.key, S(24))
        kit.text_right_mid(dl, x + w - S(12), cy, 'Click to press another', P.dim, fonts.text, SMALL, hovered and 1 or 0.6)
    else
        kit.text_mid(dl, lx, cy, 'Click here, then press the keys or a mouse button', P.dim, fonts.text, BODY - 0.5)
    end
    if hovered and not ed.capturing then
        kit.tooltip('Ctrl, Alt, Shift and the Windows key count too.\n'
            .. 'The mouse: the middle and side (back, forward) buttons and the wheel tilted left or right as they are; '
            .. 'left, right and the wheel turned up or down with Ctrl, Alt or Shift held (plain, they still work this window).\n'
            .. "A gaming mouse's further buttons: give them keys in the mouse's own software (F13-F24 clash with no "
            .. 'keyboard), then press them here.')
    end
end

local EXAMPLES = {
    { 'Spell', '/ma "Cure" <t>' }, { 'Ability', '/ja "Provoke" <t>' }, { 'Weapon skill', '/ws "Savage Blade" <t>' },
    { 'Item', '/item "Hi-Potion" <me>' }, { 'Target', '/input /ta <a10>' }, { 'Equip set', '/equipset 1' },
}

local KEY_OPTIONS = { { '', '(choose a key)' } }
for i, name in ipairs(KEY_NAMES) do
    KEY_OPTIONS[#KEY_OPTIONS + 1] = { name, KEY_ITEMS[i] }
end

local PRESS_LABELS = { 'When pressed', 'When released' }
local WHEN_LABELS = { 'Always', 'Chat closed', 'Chat open' }

-- the editor's rows, top to bottom, in unscaled pixels: its heading, Key, Or pick, Runs, Command, Try, the buttons
local ED = { HEAD = 38, KEY = 50, PICK = 36, RUNS = 36, COMMAND = 42, TRY = 36, BUTTONS = 46 }

-- the banner under Try, while the key is bound already (saving replaces it); its row kept on the editor
local function editor_note(ed, w)
    local _, note = check(ed)
    if note == nil then
        return nil, 0
    end
    ed.note_row = ed.note_row or { tone = 'warning' }
    ed.note_row.text = note
    return ed.note_row, kit.banner_height(ed.note_row, w - S(32) - S(kit.BANNER.INSET) * 2)
end

local function editor_height(ed, w)
    local _, note_h = editor_note(ed, w)
    return S(ED.HEAD) + S(ED.KEY) + S(ED.PICK) + S(ED.RUNS) + S(ED.COMMAND) + S(ED.TRY) + note_h + S(ED.BUTTONS)
end

local function draw_editor(dl, x, y, w)
    local ed = state.ed
    local problem = check(ed)
    local note_row, note_h = editor_note(ed, w)
    local h = editor_height(ed, w)
    kit.fill(dl, x, y, w, h, P.side, S(6))
    kit.outline(dl, x, y, w, h, LINE, S(6), 0, 1, 0.16)
    local ix, right = x + S(16), x + w - S(16)
    local fx = ix + S(LABEL_W)
    local ry = y

    -- the heading: its title, a faint line, the close
    local cy = ry + S(ED.HEAD) / 2 + S(2)
    local title = ed.orig ~= nil and 'Edit bind' or 'New bind'
    kit.text_mid(dl, ix, cy, title, P.white, fonts.bold_italic, BODY + 3)
    kit.hline(dl, ix + kit.measure(title, fonts.bold_italic, BODY + 3) + S(12), right - S(24), cy, LINE, 0.16)
    local shut, over_shut = kit.icon_button('##kb.ed.close', right - S(6), cy, 'close', 10, P.rose)
    if over_shut then
        kit.tooltip('Cancel')
    end
    if shut then
        close_editor()
        return
    end
    ry = ry + S(ED.HEAD)

    -- Key: the box to press it in, and Clear
    cy = ry + S(ED.KEY) / 2
    label(dl, ix, cy, 'KEY')
    local clear_w = kit.button_width('Clear')
    local box_w = math.min(right - fx - clear_w - S(10), S(520))
    draw_capture(dl, ed, fx, cy - S(19), box_w, S(38))
    if kit.button('##kb.ed.clear', fx + box_w + S(10), cy, 'Clear', nil, nil, ed.key ~= nil or ed.capturing, 1, 26) then
        stop_capture()
        ed.key, ed.ctrl, ed.alt, ed.shift, ed.win, ed.apps = nil, false, false, false, false, false
    end
    ry = ry + S(ED.KEY)

    -- Or pick: the same choices, picked (the modifiers as switches joined in one, the key from a list)
    cy = ry + S(ED.PICK) / 2
    label(dl, ix, cy, 'OR PICK')
    local chips = {}
    for _, mod in ipairs(MODS) do
        chips[#chips + 1] = { mod[2], fonts.text, ed[mod[1]] == true, true, id = '##kb.ed.m' .. mod[1] }
    end
    local pressed = kit.chip_bar(fx, cy, chips)
    if pressed ~= nil then
        local mod = MODS[pressed][1]
        ed[mod] = not ed[mod]
    end
    -- (the key as the list names it: a captured one may be spelt in another case)
    local shown = ed.key ~= nil and KEY_NAMES[KEY_POS[ed.key:lower()] or 0] or ''
    local key, picked = kit.dropdown('##kb.ed.key', fx + kit.chip_bar_width(chips) + S(10), cy, S(200), KEY_OPTIONS, shown,
                                     true, 1, true, false, { to_pick = true })
    if picked then
        stop_capture()
        ed.key = key ~= '' and key or nil
    end
    ry = ry + S(ED.PICK)

    -- Runs: on the press or the release; While: always, or only with the chat line closed or open
    cy = ry + S(ED.RUNS) / 2
    label(dl, ix, cy, 'RUNS')
    local index, moved = kit.segments('##kb.ed.press', fx, cy, PRESS_LABELS, ed.up and 2 or 1, true)
    if moved then
        ed.up = index == 2
    end
    local wx = fx + kit.segments_width(PRESS_LABELS) + S(28)
    local while_w = label(dl, wx, cy, 'WHILE')
    index, moved = kit.segments('##kb.ed.when', wx + while_w + S(12), cy, WHEN_LABELS, ed.when, true)
    if moved then
        ed.when = index
    end
    ry = ry + S(ED.RUNS)

    -- Command: the line it runs (Enter saves)
    cy = ry + S(ED.COMMAND) / 2
    label(dl, ix, cy, 'COMMAND')
    local bh = S(32)
    local by = cy - bh / 2
    kit.fill(dl, fx, by, right - fx, bh, P.search, S(6))
    kit.outline(dl, fx, by, right - fx, bh, P.search_edge, S(6))
    if ed.focus then
        imgui.SetKeyboardFocusHere(0)
        ed.focus = false
    end
    -- (EnterReturnsTrue)
    if bare_input('##kb.ed.command', '/ma "Cure" <t>      /addon reload name      or any chat command', ed.command, 512, 64,
                  fx + S(4), by, right - fx - S(8), bh, BODY - 0.5) then
        save_editor()
        return
    end
    ry = ry + S(ED.COMMAND)

    -- Try: example commands, as many as fit
    cy = ry + S(ED.TRY) / 2
    label(dl, ix, cy, 'TRY')
    local ex = fx
    for i, example in ipairs(EXAMPLES) do
        local bw = kit.button_width(example[1])
        if ex + bw > right then
            break
        end
        if kit.button('##kb.ed.ex' .. i, ex, cy, example[1]) then
            ed.command[1] = example[2]
            ed.focus = true
        end
        if imgui.IsItemHovered() then
            kit.tooltip(example[2])
        end
        ex = ex + bw + S(6)
    end
    ry = ry + S(ED.TRY)

    if note_row ~= nil then
        kit.banner(dl, '##kb.ed.note', note_row, ix, right, ry, note_h, right - ix - S(kit.BANNER.INSET) * 2, 1)
        ry = ry + note_h
    end

    -- the buttons: Save, Test, Cancel and what's missing; for a bind that's there, Unbind at start (one boot.txt or an addon
    -- makes) and Remove at the right
    cy = ry + S(ED.BUTTONS) / 2
    local ready = problem == nil
    local save_label = ed.orig ~= nil and 'Save changes' or 'Save bind'
    local clicked, used = kit.button('##kb.ed.save', ix, cy, save_label, 'check', 'accent', ready, 1, 26, S(120))
    if clicked then
        save_editor()
        return
    end
    local bx = ix + used + S(8)
    local test
    test, used = kit.button('##kb.ed.test', bx, cy, 'Test', 'play', nil, trim(ed.command[1]) ~= '', 1, 26, S(70))
    if imgui.IsItemHovered() then
        kit.tooltip('Runs the command now, as the key would')
    end
    if test then
        vana.chat.run(line_for(trim(ed.command[1])))
    end
    bx = bx + used + S(8)
    local cancel
    cancel, used = kit.button('##kb.ed.cancel', bx, cy, 'Cancel', nil, nil, true, 1, 26, S(70))
    if cancel then
        close_editor()
        return
    end
    bx = bx + used + S(14)
    local rx = right
    if ed.orig ~= nil then
        local rw = kit.button_width('Remove bind', 'trash')
        rx = right - rw
        if kit.button('##kb.ed.remove', rx, cy, 'Remove bind', 'trash', 'danger', true, 1, 26) then
            local entry = ed.orig
            close_editor()
            remove_entry(entry)
            return
        end
        if is_base(ed.orig.spec, ed.orig.up) then
            local uw = kit.button_width('Unbind at start')
            rx = rx - S(8) - uw
            if kit.button('##kb.ed.unbind', rx, cy, 'Unbind at start', nil, 'neutral', true, 1, 26) then
                local entry = ed.orig
                close_editor()
                unbind_at_start(entry)
                return
            end
            if imgui.IsItemHovered() then
                kit.tooltip('boot.txt or an addon binds this key at every start: this takes it away now and saves an /unbind line so it stays away')
            end
        end
    end
    if problem ~= nil and rx - S(12) - bx > S(40) then
        kit.text_mid(dl, bx, cy, kit.fit(problem, rx - S(12) - bx, fonts.text, SMALL + 0.5), P.dim, fonts.text, SMALL + 0.5)
    end
end

local SORT_OPTIONS = { { 1, 'By key' }, { 2, 'Order made' }, { 3, 'Command' }, { 4, 'Recently used' } }
local FILTER_TIPS = {
    ctrl = 'Only binds with Ctrl', alt = 'Only binds with Alt', shift = 'Only binds with Shift', win = 'Only binds with the Windows key',
    release = 'Only binds that run when the key is released', chat = 'Only binds that run while the chat line is closed or open',
}

-- the search, the filters (switches joined in one) and the sort, across the window at cy
local function draw_toolbar(x, cy, w)
    local chips = {}
    for _, filter in ipairs(FILTERS) do
        chips[#chips + 1] = { filter[2], fonts.text, state.filters[filter[1]], true, id = '##kb.f.' .. filter[1] }
    end
    local chips_w = kit.chip_bar_width(chips)
    local sort_w = S(200)
    local search_w = math.max(S(140), math.min(S(320), w - chips_w - sort_w - S(24)))
    if search_box('##kb.search', state.search, 'Search binds', x, cy - S(SEARCH_H) / 2, search_w) then
        state.dirty = true
    end
    local pressed, over = kit.chip_bar(x + search_w + S(12), cy, chips)
    if pressed ~= nil then
        local key = FILTERS[pressed][1]
        state.filters[key] = not state.filters[key]
        state.dirty = true
    end
    if over ~= nil then
        kit.tooltip(FILTER_TIPS[FILTERS[over][1]])
    end
    local sort, sorted = kit.dropdown('##kb.sort', x + w - sort_w, cy, sort_w, SORT_OPTIONS, state.sort, true, 1, false, false,
                                      { prefix = 'Sort' })
    if sorted then
        state.sort = sort
        state.dirty = true
    end
end

-- the top line: the icon, the name and the count; Screenshot key (while nothing takes screenshots), New bind and the close
local function draw_title(dl, x, y, ww)
    local cy = y + S(TITLE_H) / 2
    local lx = x + S(PAD)
    kit.icon_centred(dl, lx + S(7), cy, 'keyboard', P.accent, 11)
    local title = 'Key binds'
    kit.text_mid(dl, lx + S(22), cy, title, P.white, fonts.semi, BODY + 2)
    local count = string.format('%d bind%s%s', #state.entries, #state.entries == 1 and '' or 's',
        state.view.shown ~= #state.entries and (', ' .. state.view.shown .. ' shown') or '')
    kit.text_mid(dl, lx + S(22) + kit.measure(title, fonts.semi, BODY + 2) + S(12), cy + S(1), count, P.dim, fonts.text, SMALL)

    local close_x = x + ww - S(PAD) - S(2)
    local shut, over_shut = kit.icon_button('##kb.close', close_x, cy, 'close', 11, P.rose)
    if over_shut then
        kit.tooltip('Close (/keybinds)')
    end
    if shut then
        state.open = false
        close_editor()
    end
    local right = close_x - S(22)
    local new_w = kit.button_width('New bind', 'plus')
    right = right - new_w
    if kit.button('##kb.new', right, cy, 'New bind', 'plus', 'accent', true, 1, 26) then
        new_editor(nil, true)
    end
    if not has_screenshot_bind() then
        local shot_w = kit.button_width('Screenshot key', 'camera')
        right = right - S(8) - shot_w
        if kit.button('##kb.shot', right, cy, 'Screenshot key', 'camera', nil, true, 1, 26) then
            make_screenshot_bind()
        end
        if imgui.IsItemHovered() then
            local was = print_screen_bind(state.entries)
            kit.tooltip('No key takes screenshots: this binds Print Screen to /screenshot again'
                .. (was ~= nil and ('\n(in place of ' .. was.command .. ')') or ''))
        end
    end
    kit.hline(dl, x, x + ww, y + S(TITLE_H), P.line)
end

-- the status line: what was just done (and its Undo), a write that failed, or where changes go; Export all at the right
local function draw_footer(dl, x, y, w)
    local now = vana.time.clock()
    local note = state.toast
    if note ~= nil and now - note.at > 10 then
        state.toast = nil
        note = nil
    end
    local cy = y + S(FOOT_H) / 2
    local export_w = kit.button_width('Export all', 'export')
    if kit.button('##kb.export', x + w - export_w, cy, 'Export all', 'export') then
        export_all()
    end
    if imgui.IsItemHovered() then
        kit.tooltip('Writes every bind as /bind lines to scripts\\binds-export.txt')
    end
    local room = w - export_w - S(16)
    local text, colour, icon
    if note ~= nil then
        text, colour, icon = note.text, note.kind == 'bad' and P.rose or P.green, note.kind == 'bad' and 'warning' or 'check'
    elseif save_error ~= nil then
        text, colour, icon = "Couldn't write scripts\\keybinds.txt: " .. save_error, P.rose, 'warning'
    else
        text, colour = 'Changes apply now and are saved to scripts\\keybinds.txt', P.dim
    end
    local tx = x
    if icon ~= nil then
        kit.icon_centred(dl, x + S(6), cy, icon, colour, 10)
        tx = x + S(18)
    end
    local undo_w = (note ~= nil and note.undo ~= nil) and kit.button_width('Undo', 'reset') + S(10) or 0
    local shown = kit.fit(text, room - (tx - x) - undo_w, fonts.text, SMALL + 0.5)
    kit.text_mid(dl, tx, cy, shown, colour, fonts.text, SMALL + 0.5)
    if undo_w > 0 then
        local ux = tx + kit.measure(shown, fonts.text, SMALL + 0.5) + S(10)
        if kit.button('##kb.undo', ux, cy, 'Undo', 'reset') then
            local undo = note.undo
            state.toast = nil
            undo()
        end
    end
end

-- The resize corner, bottom right, as /vana's, Free camera's and API Explorer's: three short lines across it, lit under the
-- mouse; dragged, the window's corner follows the mouse (taken at the next frame, no smaller than MIN_W by MIN_H)
local function resize_corner(dl, x, y, ww, wh)
    local g = S(GRIP)
    local hovered, _, active = kit.hit('##kb.resize', x + ww - g, y + wh - g, g, g)
    local mx, my = imgui.GetMousePos()
    if active then
        ui.grab = ui.grab or { x + ww - mx, y + wh - my }
        ui.next_size = { math.floor(math.max(S(MIN_W), mx + ui.grab[1] - x)), math.floor(math.max(S(MIN_H), my + ui.grab[2] - y)) }
    else
        ui.grab = nil
    end
    if hovered or active then
        imgui.SetMouseCursor(6) -- ImGuiMouseCursor_ResizeNWSE
    end
    local colour = kit.u32((hovered or active) and P.accent or P.dim)
    local right, bottom = x + ww - S(5), y + wh - S(5)
    for _, k in ipairs({ 4, 8, 12 }) do
        dl:AddLine({ right - S(k), bottom }, { right, bottom - S(k) }, colour, math.max(1, S(1.25)))
    end
    if hovered and not active then
        kit.tooltip('Drag to resize')
    end
end

local function draw_window()
    local x, y = imgui.GetWindowPos()
    local ww, wh = imgui.GetWindowWidth(), imgui.GetWindowHeight()
    ui.size = { ww, wh }
    local dl = imgui.GetWindowDrawList()
    local r = S(6)
    kit.fill(dl, x - 1, y, ww + 2, wh + 2, '#000000', r + 1, 0, 0.35)
    kit.fill(dl, x, y, ww, wh, P.bg, r)

    draw_title(dl, x, y, ww)
    if not state.open then
        return
    end
    local lx, w = x + S(PAD), ww - S(PAD) * 2
    local ty = y + S(TITLE_H)
    draw_toolbar(lx, ty + S(TOOL_H) / 2 + S(2), w)
    local ly = ty + S(TOOL_H) + S(4)
    if state.ed ~= nil then
        local eh = editor_height(state.ed, w)
        local ok, err = pcall(draw_editor, dl, lx, ly, w)
        if not ok then
            fail('drawing the editor', err)
        end
        ly = ly + eh + S(12)
    end
    local fy = y + wh - S(FOOT_H)
    draw_list(lx, ly, w, fy - ly - S(4))
    kit.hline(dl, x, x + ww, fy, P.line)
    draw_footer(dl, lx, fy, w - S(8))
    kit.outline(dl, x, y, ww, wh, P.border, r)
    resize_corner(dl, x, y, ww, wh)
end

local function draw()
    local now = vana.time.clock()
    if now >= state.next_refresh then
        state.next_refresh = now + 0.12
        refresh()
    end
    if state.dirty then
        -- a failure here keeps the last list, and doesn't skip the frame (a window drawn every other frame flickers)
        local ok, err = pcall(rebuild)
        if not ok then
            fail('building the list', err)
        end
    end

    local screen_w, screen_h = vana.ui.screen()
    screen_w, screen_h = (screen_w and screen_w > 0) and screen_w or 1920, (screen_h and screen_h > 0) and screen_h or 1080
    -- the animations' clock and the size, kept here (the /vana window isn't what runs them)
    local st = kit.st
    st.dt = math.max(0, math.min(0.1, now - st.last))
    st.last = now
    local was = kit.scale
    kit.compute_scale(now, screen_h, user_percent())
    if ui.size ~= nil and was > 0 and kit.scale ~= was and ui.next_size == nil then
        -- the scale changed ([vana] scale, [keybinds] scale): the window grows or shrinks with what's in it
        local k = kit.scale / was
        ui.next_size = { math.floor(ui.size[1] * k + 0.5), math.floor(ui.size[2] * k + 0.5) }
    end
    if not fonts.ready then
        fonts.ready = true
        pcall(kit.load_fonts)
        return
    end

    local dw, dh = kit.display(screen_w, screen_h)
    imgui.SetNextWindowPos({ dw / 2, dh / 2 }, kit.FIRST_USE_EVER, { 0.5, 0.5 })
    if ui.next_size ~= nil then
        imgui.SetNextWindowSize(ui.next_size, 0)
        ui.next_size = nil
    else
        imgui.SetNextWindowSize({ math.min(S(940), dw - 40), math.min(S(680), dh - 40) }, kit.FIRST_USE_EVER)
    end
    push_theme()
    if imgui.Begin('Key binds###vana_keybinds', nil, WINDOW) then
        kit.push(fonts.text, BODY)
        local ok, err = pcall(draw_window)
        if not ok then
            fail('drawing the window', err)
        end
        kit.pop()
    end
    imgui.End()
    pop_theme()

    if not state.open then
        close_editor()
    end
end

-------------------------------------------------------------------------------
-- /keybinds
-------------------------------------------------------------------------------

local function open_window()
    state.open = true
    state.next_refresh = 0
end

local function close_window()
    state.open = false
    close_editor()
end

vana.events.on('load', function ()
    load_saved()
end)

vana.events.on('present', function ()
    if state.open then
        local ok, err = pcall(draw)
        if not ok then
            fail('present', err)
        end
    end
end)

vana.events.on('command', function (e)
    local words = {}
    for word in e.command:gmatch('%S+') do
        words[#words + 1] = word
    end
    local command = words[1] and words[1]:lower() or nil
    if command ~= '//keybinds' and command ~= '/keybinds' then
        return false
    end
    local what = words[2] and words[2]:lower() or nil
    if what == 'close' then
        close_window()
    elseif what == 'new' then
        open_window()
        refresh()
        new_editor(nil, false)
    elseif what == nil then
        if state.open then close_window() else open_window() end
    else
        print(command .. ' [new|close]: the key binds window')
    end
    return true
end)

vana.events.on('unload', function ()
    close_editor()
end)
