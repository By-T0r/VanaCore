-- Run by luacore_test.exe in the Lua of whichever LuaCore.dll it loaded (Windower's own, or VanaCore's bound to
-- VanaCore's LuaJIT), with the folder holding the test modules as its argument. Returns the transcript, one line a
-- check: the same LuaCore.dll API must give the same lines under both.
local folder = ...
package.cpath = folder .. '\\?.dll'

local lines = {}
local function out(name, ...)
    local parts = {}
    for i = 1, select('#', ...) do
        local v = select(i, ...)
        parts[#parts + 1] = type(v) == 'string' and v or type(v) == 'number' and string.format('%.14g', v)
            or type(v) == 'boolean' and tostring(v) or type(v)
    end
    lines[#lines + 1] = name .. ': ' .. table.concat(parts, ' | ')
end
local function try(name, f, ...)
    local result = {pcall(f, ...)}
    if not result[1] and type(result[2]) == 'table' then result[2] = 'table what=' .. tostring(result[2].what) end
    out(name, unpack(result))
end

-- the Chronicle way: Lua found by GetProcAddress on GetModuleHandle('LuaCore.dll')
local t = require('testmod')
out('testmod.type', type(t))
out('testmod.add', t.add(2, 3), t.add(-1.5, 0.25))
out('testmod.fmt', t.fmt('a', 1), t.fmt('long name', -7))
try('testmod.fail', t.fail, 'x', 7)

-- the XICamera way: linked to LuaCore.dll's import library
local p = require('paritymod')
out('require.again', require('paritymod') == p)
for _, name in ipairs({'stack', 'types', 'strings', 'tables', 'calls', 'chunks', 'threads', 'states'}) do
    try(name, p[name])
end
out('cpcall.global', parity_cpcall)
out('known difference, lua_pushfstring %p of NULL and 0x12AB', p.pointer())

local function with_local()
    local a = 5
    local seen = p.locals()
    return seen, a
end
out('locals', with_local())

local up = 41
local function closure() return up, y end
out('upvalues', p.upvalues(closure))
out('upvalues.after', up, closure())

try('args', p.args, 3, 'abc', 2.25, 'blue')
try('args.optional', p.args, 3.0, 'abc', '4', nil, 9, 'given', 1.25)
try('args.badinteger', p.args, 'x', 'abc', 1)
try('args.badstring', p.args, 1, {}, 1)
try('args.badoption', p.args, 1, 'a', 1, 'purple')
try('args.none', p.args)
try('need_table', p.need_table, {})
try('need_table.bad', p.need_table, 'no')
try('bad_arg', p.bad_arg, 1, 2)
try('bad_type', p.bad_type, 1)
out('where', p.where())
out('where.lua', (function() return p.where() end)())
try('raise', p.raise)
try('raise_table', p.raise_table)

try('aux', p.aux)
out('aux.globals', type(parity_a), type(parity_a and parity_a.b and parity_a.b.c), parity_reg.one(), parity_reg.two())
local w = p.make_widget(12)
out('widget', tostring(w), p.widget_value(w))
try('widget.wrong', p.widget_value, newproxy and newproxy(false) or io.stdout)

local co = coroutine.wrap(function(n)
    local a = p.cyield(n)
    local b = p.cyield(a)
    return 'done ' .. tostring(b)
end)
out('yield', co(2), co('again'), co('last'))
out('yield.coroutine', coroutine.resume(coroutine.create(function() return p.cyield(4) end)))

-- many calls through the module's jumps, each checked
local sum = 0
for i = 1, 100000 do sum = sum + t.add(i, 1) end
out('many', sum)
collectgarbage()
out('gc', collectgarbage('count') > 0)

return table.concat(lines, '\n')
