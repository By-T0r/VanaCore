--[[
Compatibility layer: lets addons written for Windower 4's Lua API run on VanaCore, by putting that
API (windower.*, _addon, coroutine.schedule, ...) over vana.*. Runs after vana.lua in every addon
VanaCore takes for a Windower addon.

It covers what the addons tried so far use; calls to parts that aren't here yet fail with a clear
error, and events that aren't raised yet are noted in the log.
--]]

local vana = vana
local game = vana.game
local getinfo = debug.getinfo -- kept: an addon may replace `debug` (SimpleLog sets it to false)

-- Windower's Lua is stock 5.1, built with its compat aliases that LuaJIT leaves out: string.gfind (Balloon's split)
-- and math.mod.
string.gfind = string.gfind or string.gmatch
math.mod = math.mod or math.fmod

-- A plain coroutine.yield() carries on at once on Windower (LuaCore puts it straight back in the addon's own thread's
-- queue), not at the next frame: FindAll's search yields ~200 times. Up to a millisecond of each frame.
vana.tasks.native_yield_soon(0.001)
vana.tasks.native_yield_soon = nil

-- Tables whose missing entries raise "not supported yet" errors naming the call; but the names in `absent` read nil, as
-- they do on Windower's own tables until something sets them (addons test for them: GearSwap's
-- `if windower.text.saved_texts`, which the texts library sets).
local function partial(name, t, absent)
    return setmetatable(t or {}, {
        absent = absent,
        __index = function (_, key)
            if absent ~= nil and absent[key] then
                return nil
            end
            error(('%s.%s is not supported by VanaCore yet'):format(name, tostring(key)), 2)
        end,
    })
end

_addon = {}
windower = {}
windower.addon_path = vana.paths.addon .. '\\'
-- VanaCore's addons\windower is laid out as Windower's addons folder: its addons, libs\ and res\.
windower.windower_path = vana.paths.addons .. '\\windower\\'
-- The game's folder (FINAL FANTASY XI) and PlayOnline's beside it (PlayOnlineViewer), each with its backslash, once the
-- game is loaded
if vana.paths.game ~= nil and vana.paths.game ~= '' then
    windower.ffxi_path = vana.paths.game .. '\\'
    windower.pol_path = vana.paths.game:gsub('[^\\]+$', '') .. 'PlayOnlineViewer\\'
end

-- Paths Windower's code builds for Windower's own layout, pointed at VanaCore's: <windower>\addons\x
-- (Windower's addons folder) is addons\windower\x, and for an addon kept outside addons\windower,
-- the libraries beside it (addon_path .. '../libs/') are addons\windower\libs.
-- Windower's own libraries and resources come with VanaCore, in addons\vanacore\libs\windower (laid out as
-- addons\windower: libs\ and res\): a file or folder read from addons\windower\libs or res that isn't there is read from
-- VanaCore's copy, so an addon copied in alone (GearSwap) has the `files`, `resources`, ... it needs. What's written
-- there stays in addons\windower.
local remap, remap_read
do
    local function normal(path)
        return (path:gsub('/', '\\'):lower())
    end
    -- The path with its .\ and x\..\ taken out, as Windows takes them out when it opens it
    local function resolved(path)
        path = path:gsub('/', '\\')
        local count
        repeat
            path, count = path:gsub('\\%.\\', '\\', 1)
        until count == 0
        repeat
            path, count = path:gsub('\\[^\\]+\\%.%.\\', '\\', 1)
        until count == 0
        return path
    end
    local own = normal(windower.windower_path)
    local carried = vana.paths.addons .. '\\vanacore\\libs\\windower\\'
    local function there(path)
        return vana.fs.exists((path:gsub('\\+$', '')))
    end
    local function carried_copy(path)
        local full = resolved(path)
        if normal(full):sub(1, #own) ~= own then
            return path
        end
        local rest = full:sub(#own + 1)
        local top = normal(rest):match('^([^\\]+)')
        if (top ~= 'libs' and top ~= 'res') or there(full) or not there(carried .. rest) then
            return path
        end
        return carried .. rest
    end
    local rules = { { from = normal(windower.windower_path .. 'addons\\'), to = windower.windower_path } }
    if normal(windower.addon_path):sub(1, #rules[1].to) ~= normal(windower.windower_path) then
        rules[#rules + 1] = { from = normal(windower.addon_path .. '..\\libs\\'), to = windower.windower_path .. 'libs\\' }
    end
    remap = function (path)
        if type(path) ~= 'string' then
            return path
        end
        local n = normal(path)
        for _, rule in ipairs(rules) do
            if n:sub(1, #rule.from) == rule.from then
                return rule.to .. path:sub(#rule.from + 1)
            end
        end
        return path
    end
    remap_read = function (path)
        if type(path) ~= 'string' then
            return path
        end
        return carried_copy(remap(path))
    end
    local open, lines, run, load = io.open, io.lines, dofile, loadfile
    io.open = function (path, mode, ...)
        local reads = mode == nil or not tostring(mode):find('[wa+]')
        return open((reads and remap_read or remap)(path), mode, ...)
    end
    io.lines = function (path, ...) return lines(remap_read(path), ...) end
    dofile = function (path) return run(remap_read(path)) end
    loadfile = function (path, ...) return load(remap_read(path), ...) end
end

-- Windower's print goes to its console; VanaCore's log is the nearest thing.
function print(...)
    vana.log(...)
end

-------------------------------------------------------------------------------
-- Game data, as Windower shapes it
-------------------------------------------------------------------------------

local job_names = {
    [0] = 'NON', 'WAR', 'MNK', 'WHM', 'BLM', 'RDM', 'THF', 'PLD', 'DRK', 'BST', 'BRD', 'RNG', 'SAM', 'NIN', 'DRG', 'SMN',
    'BLU', 'COR', 'PUP', 'DNC', 'SCH', 'GEO', 'RUN',
}
local job_full_names = {
    [0] = 'None', 'Warrior', 'Monk', 'White Mage', 'Black Mage', 'Red Mage', 'Thief', 'Paladin', 'Dark Knight',
    'Beastmaster', 'Bard', 'Ranger', 'Samurai', 'Ninja', 'Dragoon', 'Summoner', 'Blue Mage', 'Corsair', 'Puppetmaster',
    'Dancer', 'Scholar', 'Geomancer', 'Rune Fencer',
}
local party_keys = { 'p0', 'p1', 'p2', 'p3', 'p4', 'p5', 'a10', 'a11', 'a12', 'a13', 'a14', 'a15', 'a20', 'a21', 'a22',
                     'a23', 'a24', 'a25' }

-- The party slots (1-18) and the local player's entity index, or nil when not logged in.
local function party_and_me()
    local party = game.party()
    if party == nil then
        return nil
    end
    local me = party.members[1]
    if not me.active or me.id == 0 or me.target_index == 0 or game.entity(me.target_index) == nil then
        return party, nil
    end
    return party, me.target_index
end

local last_jobs = nil -- the jobs last read, for the moments the game reads none (zoning)

-- Each job's ten job point categories, in the server's order, by the names Windower's get_player().job_points has
-- them under (LuaCore.dll's own list)
local job_point_names = {
    war = { 'mighty_strikes_effect', 'berserk_effect', 'brazen_rush_effect', 'defender_effect', 'warcry_effect',
            'aggressor_effect', 'retaliation_effect', 'restraint_effect', 'blood_rage_effect',
            'double_attack_effect' },
    mnk = { 'hundred_fists_effect', 'dodge_effect', 'inner_strength_effect', 'focus_effect', 'chakra_effect',
            'counterstance_effect', 'footwork_effect', 'perfect_counter_effect', 'impetus_effect',
            'kick_attack_effect' },
    whm = { 'benediction_effect', 'divine_seal_effect', 'asylum_effect', 'magic_accuracy_bonus',
            'afflatus_solace_effect', 'afflatus_misery_effect', 'divine_caress_duration', 'sacrosanctity_effect',
            'regen_duration', 'bar_spell_effect' },
    blm = { 'manafont_effect', 'elemental_seal_effect', 'subtle_sorcery_effect', 'magic_burst_damage_bonus',
            'mana_wall_effect', 'magic_accuracy_bonus', 'enmity_douse_recast', 'manawell_effect',
            'magic_burst_enmity_decrease', 'magic_damage_bonus' },
    rdm = { 'chainspell_effect', 'convert_effect', 'stymie_effect', 'magic_accuracy_bonus', 'composure_effect',
            'magic_attack_bonus', 'saboteur_effect', 'enfeebling_magic_duration', 'quick_magic_effect',
            'enhancing_magic_duration' },
    thf = { 'perfect_dodge_effect', 'sneak_attack_effect', 'larceny_duration', 'trick_attack_effect', 'steal_recast',
            'mug_effect', 'despoil_effect', 'conspirator_effect', 'bully_effect', 'triple_attack_effect' },
    pld = { 'invincible_effect', 'holy_circle_effect', 'intervene_effect', 'sentinel_effect', 'shield_bash_effect',
            'cover_duration', 'divine_emblem_effect', 'sepulcher_duration', 'palisade_effect', 'enlight_effect' },
    drk = { 'blood_weapon_effect', 'arcane_circle_effect', 'soul_enslavement_effect', 'last_resort_effect',
            'souleater_duration', 'weapon_bash_effect', 'nether_void_effect', 'arcane_crest_duration',
            'scarlet_delirium_duration', 'endark_effect' },
    bst = { 'familiar_effect', 'pet_accuracy_bonus', 'unleash_effect', 'charm_success_rate', 'reward_effect',
            'pet_attack_speed', 'ready_effect', 'spur_effect', 'run_wild_duration', 'pet_enmity' },
    brd = { 'soul_voice_effect', 'minne_effect', 'clarion_call_effect', 'minuet_effect', 'pianissimo_effect',
            'song_accuracy_bonus', 'tenuto_effect', 'lullaby_duration', 'marcato_effect', 'requiem_effect' },
    rng = { 'eagle_eye_shot_effect', 'sharpshot_effect', 'overkill_effect', 'camouflage_effect', 'barrage_effect',
            'shadowbind_duration', 'velocity_shot_effect', 'double_shot_effect', 'decoy_shot_effect',
            'unlimited_shot_effect' },
    sam = { 'meikyo_shisui_effect', 'warding_circle_effect', 'yaegasumi_effect', 'hasso_effect', 'meditate_effect',
            'seigan_effect', 'konzen-ittai_effect', 'hamanoha_duration', 'hagakure_effect', 'zanshin_effect' },
    nin = { 'mijin_gakure_effect', 'yonin_effect', 'mikage_effect', 'innin_effect', 'ninjutsu_accuracy_bonus',
            'ninjutsu_cast_time', 'futae_effect', 'elemental_ninjutsu_effect', 'issekigan_effect',
            'tactical_parry_effect' },
    drg = { 'spirit_surge_effect', 'ancient_circle_effect', 'fly_high_effect', 'jump_effect', 'spirit_link_effect',
            'wyvern_max_hp_bonus', 'dragon_break_duration', 'wyvern_breath_effect', 'high_jump_effect',
            'wyvern_attr_increase_effect' },
    smn = { 'astral_flow_effect', 'avatar_spirit_accuracy_bonus', 'astral_conduit_effect',
            'avatar_spirit_magic_accuracy_bonus', 'elemental_siphon_effect', 'avatar_spirit_physical_attack',
            'mana_code_effect', 'avatars_favor_effect', 'avatar_spirit_mag_damage', 'blood_pact_damage' },
    blu = { 'azure_lore_effect', 'blue_magic_point_bonus', 'unbridled_wisdom_effect', 'burst_affinity_bonus',
            'chain_affinity_effect', 'learning_chance', 'unbridled_learning_effect', 'unbridled_learning_effect_ii',
            'efflux_effect', 'magic_accuracy_bonus' },
    cor = { 'wild_card_effect', 'phantom_roll_duration', 'cut_card_effect', 'bust_evasion', 'quick_draw_effect',
            'ammo_consumption', 'random_deal_effect', 'ranged_accuracy_bonus', 'triple_shot_effect',
            'optimal_range_effect' },
    pup = { 'overdrive_effect', 'automaton_max_hp_bonus', 'heady_artifice_effect', 'automaton_max_mp_boost',
            'repair_effect', 'deus_ex_automata_recast', 'tactical_switch', 'cooldown_effect', 'deactivate_effect',
            'martial_arts_effect' },
    dnc = { 'trance_effect', 'step_duration', 'grand_pas_effect', 'samba_duration', 'waltz_potency', 'jig_duration',
            'flourish_i_effect', 'flourish_ii_effect', 'flourishes_iii_effect', 'contradance_effect' },
    sch = { 'tabula_rasa_effect', 'light_arts_effect', 'caper_emissarius_effect', 'dark_arts_effect',
            'stratagem_effect_i', 'stratagem_effect_ii', 'stratagem_effect_iii', 'stratagem_effect_iv',
            'modus_veritas_effect', 'sublimation_effect' },
    geo = { 'bolster_effect', 'life_cycle_effect', 'widened_compass_effect', 'blaze_of_glory_effect',
            'magic_attack_bonus', 'magic_accuracy_bonus', 'dematerialize_duration', 'theurgic_focus_effect',
            'concentric_pulse_effect', 'indocolure_spell_effect_dur' },
    run = { 'elemental_sforzo_effect', 'rune_enchantment_effect', 'odyllic_subterfuge_effect', 'vallation_duration',
            'swordplay_effect', 'swipe_effect', 'embolden_effect', 'vivacious_pulse', 'one_for_all_effect_duration',
            'gambit_effect_duration' },
}

-- Loaded by boot.txt after the login it waited for ([addons] delay.login): on Windower it would have loaded at the title
-- screen and seen that login, so poll's first look at the player raises it, once (the init addon runs a character's
-- script from it; Ashita addons get the login's zone-in packet instead: addons.cpp's replay_zone_in). Till its load
-- event is over, get_info().logged_in says false, as at the title screen: an addon that sets itself up at load when
-- logged in and at login (register_event('load', 'login', ...)) does it once, at the login
local login_missed = vana.loaded_after_login == true
local login_hidden = login_missed

-- Logged in: the player is there and has a job (the game reads job 0 for a moment at login and while zoning: a job last
-- read stands for it, and without one the player isn't there yet, as Windower has it)
local function logged_in()
    local party, me = party_and_me()
    if me == nil then
        return false
    end
    local stats = game.player()
    local job = stats ~= nil and stats.main_job or party.members[1].main_job
    return (job or 0) ~= 0 or last_jobs ~= nil
end

-- Where the game keeps its entities (the array of their pointers) and its auto-follow structure (what Ashita's
-- IAutoFollow reads): found once by pattern in FFXiMain.dll, the address read out of the instruction.
local places = {}
local function game_place(key, pattern, offset)
    local address = places[key]
    if address == nil then
        local found = vana.memory.find('FFXiMain.dll', 0, pattern, offset)
        address = found ~= 0 and vana.memory.read_uint32(found) or 0
        places[key] = address
    end
    return address
end

local function entity_pointer(index)
    local entities = game_place('entities', '8B 56 0C 8B 04 2A 8B 04 85', 9)
    if entities == 0 or index == nil or index < 0 or index >= 0x900 then
        return nil
    end
    local pointer = vana.memory.read_uint32(entities + index * 4)
    return pointer ~= 0 and pointer or nil
end

-- The auto-follow structure: the run direction (x, height, y, w) from 12, the followed entity's index (a word) at 32
-- and its id at 36 (NOBODY when none), and the byte at 41 that turns auto-running on.
local NOBODY = 0x4000000
local function auto_follow()
    local address = game_place('autofollow', '8B CF E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B E8 85 ED 75 0C B9', 25)
    return address ~= 0 and address or nil
end

-- Windower's mob table for an entity, field by field as LuaCore.dll fills it (docs\windower-api.md, the parity audit):
-- facing and heading are the entity's own yaw (+0x18), not the Heading the game keeps beside it; spawn_type is the low
-- byte of the spawn flags (13 the player, 16 a monster); is_npc is the top byte of the id; target_index is always a
-- number; valid_target is within 50 yalms and not hidden (render flags bit 14); charmed is render flags 3's bit 13.
local function mob(entity, party)
    if entity == nil then
        return nil
    end
    local pointer = entity_pointer(entity.index)
    local yaw = pointer ~= nil and vana.memory.read_float(pointer + 0x18) or entity.heading
    -- a Monstrosity player's monster name and its short form (+0x214 and +0x235): empty for everyone else, so only
    -- read when the first has a letter
    local monstrosity, monstrosity_short = '', ''
    if pointer ~= nil and vana.memory.read_uint8(pointer + 0x214) ~= 0 then
        monstrosity = vana.memory.read_string(pointer + 0x214, 32)
        monstrosity_short = vana.memory.read_string(pointer + 0x235, 24)
    end
    local in_party, in_alliance = false, false
    if party ~= nil then
        for slot, member in ipairs(party.members) do
            if member.active and member.id == entity.id then
                in_alliance = true
                in_party = in_party or slot <= 6
            end
        end
    end
    return {
        id = entity.id,
        index = entity.index,
        name = entity.name,
        x = entity.x,
        y = entity.y,
        z = entity.z,
        facing = yaw,
        heading = yaw,
        distance = entity.distance, -- squared, as Windower's is
        hpp = entity.hpp,
        status = entity.status_server or entity.status,
        race = entity.race,
        model_size = entity.hitbox_size,
        model_scale = entity.model_size,
        movement_speed = entity.speed,
        animation_speed = entity.anim_speed,
        spawn_type = bit.band(entity.spawn_flags, 0xFF),
        target_type = entity.type,
        entity_type = entity.type, -- the wiki's name for target_type; LuaCore has no such field, addons read it anyway
        is_npc = entity.id >= 0x1000000,
        target_index = entity.target_index,
        pet_index = entity.pet_index ~= 0 and entity.pet_index or nil,
        fellow_index = (entity.fellow_index or 0) ~= 0 and entity.fellow_index or nil,
        claim_id = entity.claim,
        valid_target = bit.band(entity.render_flags, 0x4000) == 0 and entity.distance < 2500,
        in_party = in_party,
        in_alliance = in_alliance,
        charmed = entity.render ~= nil and bit.band(entity.render[4] or 0, 0x2000) ~= 0,
        models = entity.models,
        monstrosity_name = monstrosity,
        monstrosity_short_name = monstrosity_short,
    }
end

windower.ffxi = partial('windower.ffxi')

function windower.ffxi.get_mob_by_index(index)
    local party = game.party()
    return mob(game.entity(tonumber(index) or -1), party)
end

function windower.ffxi.get_mob_by_id(id)
    id = tonumber(id)
    if id == nil then
        return nil
    end
    -- NPCs and monsters keep their index in the id's low 12 bits; players need a search, in C (game.entity_by_id): a
    -- table for each of the zone's entities, as this was, took Bars' focus target check (get_mob_array, then by id and by
    -- name for each) 44 ms a frame in a retail town of 90 players
    local entity = game.entity(bit.band(id, 0xFFF))
    if entity == nil or entity.id ~= id then
        entity = game.entity_by_id(id)
    end
    return entity ~= nil and mob(entity, game.party()) or nil
end

function windower.ffxi.get_mob_by_name(name)
    local entity = game.entity_by_name(tostring(name))
    return entity ~= nil and mob(entity, game.party()) or nil
end

function windower.ffxi.get_mob_array()
    local party = game.party()
    local mobs = {}
    for index = 0, game.entity_count() - 1 do
        local entity = game.entity(index)
        if entity ~= nil then
            mobs[index] = mob(entity, party)
        end
    end
    return mobs
end

-- Windower keeps get_camera on `windower`, but InfoReplacer calls it on `windower.ffxi` (where it fails on Windower
-- too): both reach the same table here, so the addon loses only the fields it reads under names Windower never had.
windower.ffxi.get_camera = function (...) return windower.get_camera(...) end

-- The game's target data (what vana.game.target reads two entries and the lock out of), past those: the focus
-- target's index at +0x84 and the last sub target's at +0xB8. Its address is in a global read from the code (game.cpp's
-- kTargetPointerPattern); nil where that isn't found.
local function target_data()
    local global = game_place('target', '13 00 88 44 24 16 A1 ?? ?? ?? ?? 32 DB 8A 48 22 8B 46 70 85 C0 88 4C 24 17', 7)
    local data = global ~= 0 and vana.memory.read_uint32(global) or 0
    return data ~= 0 and data or nil
end

local function target_index_at(offset)
    local data = target_data()
    local index = data ~= nil and vana.memory.read_uint16(data + offset) or 0
    return index ~= 0 and index or nil
end

-- <stpt> and <stal>, as Windower finds them: while the target data's byte at +0x59 is set (a sub target being chosen
-- among the party), the member the party list's cursor is on. The cursor (+0x50) and how many it runs over (+0x63: 6
-- for the party alone, which <stpt> wants) are in the alliance record the first member points to. The member's id.
local function party_sub_target(party_only)
    local data = target_data()
    local members = game_place('party', '0F BE C3 8D 0C 52 56 57 8B F5 8D 04 48', 23)
    if data == nil or members == 0 or vana.memory.read_uint8(data + 0x59) == 0 then
        return nil
    end
    local alliance = vana.memory.read_uint32(members)
    if alliance == 0 or (party_only and vana.memory.read_uint8(alliance + 0x63) ~= 6) then
        return nil
    end
    local slot = vana.memory.read_uint8(alliance + 0x50)
    if slot >= 18 then
        return nil
    end
    local id = vana.memory.read_uint32(members + slot * 0x7C + 0x18)
    return id ~= 0 and id or nil
end

-- <r>, as Windower finds it: the name the game keeps of who last sent a tell (at +0x11E of an object a global points
-- to: LuaCore's TellHistory), looked up among the entities; nil when they aren't near.
local function reply_target_name()
    local global = game_place('tells', '8B 0D ?? ?? ?? ?? 85 C9 74 0F 8B 15', 2)
    local history = global ~= 0 and vana.memory.read_uint32(global) or 0
    if history == 0 then
        return nil
    end
    local name = vana.memory.read_string(history + 0x11E, 16)
    return name ~= nil and name ~= '' and name or nil
end

-- <bt>, as Windower finds it: the first entity (by index, the first 1024) within 50 yalms and not hidden that is
-- claimed by a member of the party or alliance who is in this zone.
local function battle_target(party)
    local memory, zone, claimers = vana.memory, party.members[1].zone, nil
    for _, member in ipairs(party.members) do
        if member.active and member.id ~= 0 and member.zone == zone then
            claimers = claimers or {}
            claimers[member.id] = true
        end
    end
    if claimers == nil then
        return nil
    end
    for index = 1, 0x3FF do
        local pointer = entity_pointer(index)
        if pointer ~= nil then
            local claim = memory.read_uint32(pointer + 0x188)
            if claim ~= 0 and claimers[claim] and bit.band(memory.read_uint32(pointer + 0x120), 0x4000) == 0
                and memory.read_float(pointer + 0xD8) < 2500 then
                return index
            end
        end
    end
    return nil
end

-- <ht>, as Windower finds it: the first entity (the first 1024) calling for help (its name flags' bit 24).
local function help_target()
    local memory = vana.memory
    for index = 1, 0x3FF do
        local pointer = entity_pointer(index)
        if pointer ~= nil and bit.band(bit.rshift(memory.read_uint32(pointer + 0x124), 24), 1) ~= 0 then
            return index
        end
    end
    return nil
end

-- 't', 'st', 'me', 'pet', 'bt' (the party's battle target), 'ht' (who calls for help), 'ft' (the adventuring fellow),
-- 'focust', 'lastst', 'scan' (what widescan tracks), 'r' (who last sent a tell), 'stpt' and 'stal' (the party or
-- alliance member a sub target is on), 'p0'-'p5', 'a10'-'a25' (with or without <>).
function windower.ffxi.get_mob_by_target(which)
    which = tostring(which or 't'):lower():gsub('[<>]', '')
    local party, me = party_and_me()
    if me == nil then
        return nil
    end
    if which == 'r' then
        local name = reply_target_name()
        return name ~= nil and windower.ffxi.get_mob_by_name(name) or nil
    elseif which == 'stpt' or which == 'stal' then
        local id = party_sub_target(which == 'stpt')
        return id ~= nil and windower.ffxi.get_mob_by_id(id) or nil
    end
    if which == 'bt' or which == 'ht' or which == 'ft' or which == 'focust' or which == 'lastst' or which == 'scan' then
        local index
        if which == 'bt' then
            index = battle_target(party)
        elseif which == 'ht' then
            index = help_target()
        elseif which == 'ft' then
            local player = game.entity(me)
            index = player ~= nil and (player.fellow_index or 0) ~= 0 and player.fellow_index or nil
        elseif which == 'focust' then
            index = target_index_at(0x84)
        elseif which == 'lastst' then
            index = target_index_at(0xB8)
        else
            local tracking = windower.ffxi.wide_scan_get_tracking_info()
            index = tracking ~= nil and tracking.status == 1 and tracking.index or nil
        end
        return index ~= nil and index > 0 and mob(game.entity(index), party) or nil
    end
    if which == 'me' then
        return mob(game.entity(me), party)
    end
    if which == 'pet' then
        local player = game.entity(me)
        return player and player.pet_index ~= 0 and mob(game.entity(player.pet_index), party) or nil
    end
    if which == 't' or which == 'st' then
        local target = game.target()
        if target == nil then
            return nil
        end
        local index = which == 't' and target.index or target.sub_index
        if index == 0 or (which == 't' and not target.active) or (which == 'st' and not target.is_sub_target) then
            return nil
        end
        return mob(game.entity(index), party)
    end
    for slot, key in ipairs(party_keys) do
        if key == which then
            local member = party.members[slot]
            return member.active and member.target_index ~= 0 and mob(game.entity(member.target_index), party) or nil
        end
    end
    return nil
end

-- The level of each job (by its short name: WAR, MNK ...), from the game's own function for it (uint8_t __cdecl (int job),
-- the one Ashita's IPlayer.GetJobLevel calls), read again at most once a second: addons ask for the player many times a
-- frame. Empty while the game's function isn't found.
local job_levels
do
    local ffi = require('ffi')
    local getter, cached, cached_at = nil, {}, -1
    job_levels = function ()
        local now = vana.time.clock()
        if now - cached_at < 1 then
            return cached
        end
        cached_at = now
        -- looked for again each second until it's found (FFXiMain.dll may not be decrypted yet the first time)
        if getter == nil then
            local address = vana.memory.find('FFXiMain.dll', 0, '8B 0D ?? ?? ?? ?? 85 C9 74 ?? 8B 44 24 04 3C 10 73 ?? 25 FF 00 00 00')
            if address ~= nil and address ~= 0 then
                getter = ffi.cast('uint8_t (__cdecl *)(int)', address)
            end
        end
        if getter ~= nil then
            local levels = { NON = 0 }
            for id = 1, #job_names do
                local ok, level = pcall(getter, id)
                levels[job_names[id]] = ok and tonumber(level) or 0
            end
            cached = levels
        end
        return cached
    end
end

-- The player's skills (combat, magic and crafts, by Windower's names), job points (by job, { jp_spent, jp, cp }), merits
-- (by Windower's names, from its res/merit_points.lua: the resource's name in lower case with underscores) and linkshells,
-- read again at most once a second: they change rarely and get_player is asked for many times a frame.
local player_extras
do
    local cached, cached_at, merit_names = nil, -1, nil
    player_extras = function ()
        local now = vana.time.clock()
        if cached ~= nil and now - cached_at < 1 then
            return cached
        end
        cached_at = now
        if merit_names == nil then
            merit_names = {}
            local ok, res = pcall(dofile, windower.windower_path .. 'res\\merit_points.lua')
            if ok and type(res) == 'table' then
                for id, entry in pairs(res) do
                    if type(entry) == 'table' and type(entry.en) == 'string' then
                        merit_names[id] = (entry.en:lower():gsub('[^%w]+', '_'))
                    end
                end
            end
        end
        local skills, job_points, merits = {}, {}, {}
        for _, skill in pairs(game.skills() or {}) do
            skills[skill.name] = skill.skill
        end
        for _, craft in pairs(game.crafts() or {}) do
            skills[craft.name] = craft.skill
        end
        for id, points in pairs(game.job_points() or {}) do
            if job_names[id] ~= nil then
                local job = job_names[id]:lower()
                local entry = { jp_spent = points.spent, jp = points.points, cp = points.capacity }
                for category, name in ipairs(job_point_names[job] or {}) do
                    entry[name] = points.categories ~= nil and points.categories[category] or 0
                end
                job_points[job] = entry
            end
        end
        for id, merit in pairs(game.merits()) do
            if merit_names[id] ~= nil then
                merits[merit_names[id]] = merit.count
            end
        end
        -- the master level of each job that has one, by the job's short name
        local master_levels = {}
        for id, job in pairs(game.jobs() or {}) do
            if job_names[id] ~= nil and (job.master_level or 0) > 0 then
                master_levels[job_names[id]] = job.master_level
            end
        end
        cached = { skills = skills, job_points = job_points, merits = merits, linkshell = game.linkshell(1),
                   linkshell2 = game.linkshell(2), master_levels = master_levels }
        return cached
    end
end

function windower.ffxi.get_player()
    local party, me = party_and_me()
    if me == nil then
        return nil
    end
    local entity = game.entity(me)
    local member = party.members[1]
    local stats = game.player() or { main_job = member.main_job, main_job_level = member.main_job_level,
                                     sub_job = member.sub_job, sub_job_level = member.sub_job_level, buffs = {},
                                     hp_max = 0, mp_max = 0 }
    -- Windower's player has a job while the game reads none (zoning), which addons key their settings by: the party's
    -- member 1 knows the job (it's what login is raised from) before the player structure does
    if (stats.main_job or 0) == 0 and (member.main_job or 0) ~= 0 then
        stats = setmetatable({ main_job = member.main_job, main_job_level = member.main_job_level,
                               sub_job = member.sub_job or 0, sub_job_level = member.sub_job_level or 0 },
                             { __index = stats })
    end
    if (stats.main_job or 0) == 0 then
        if last_jobs == nil then
            return nil
        end
        stats = setmetatable({ main_job = last_jobs.main_job, main_job_level = last_jobs.main_job_level,
                               sub_job = last_jobs.sub_job, sub_job_level = last_jobs.sub_job_level }, { __index = stats })
    else
        last_jobs = { main_job = stats.main_job, main_job_level = stats.main_job_level, sub_job = stats.sub_job,
                      sub_job_level = stats.sub_job_level }
    end
    -- player.jobs always has the main and sub job (their levels are known here even while the game's own getter isn't
    -- found or reads 0), as addons index it by the job's short name unguarded (GearSwap's check_wearable)
    local jobs = { NON = 0 }
    for name, level in pairs(job_levels()) do
        jobs[name] = level
    end
    if job_names[stats.main_job] ~= nil and (jobs[job_names[stats.main_job]] or 0) == 0 then
        jobs[job_names[stats.main_job]] = stats.main_job_level
    end
    if stats.sub_job ~= 0 and job_names[stats.sub_job] ~= nil and (jobs[job_names[stats.sub_job]] or 0) == 0 then
        jobs[job_names[stats.sub_job]] = stats.sub_job_level
    end
    local target = game.target()
    local buffs = {}
    for _, id in ipairs(stats.buffs) do
        if id >= 0 and id ~= 255 then
            buffs[#buffs + 1] = id
        end
    end
    local extras = player_extras()
    -- autorun: the run direction while the game auto-runs (windower.ffxi.run, /follow, the auto-run key), false while
    -- it doesn't; follow_index: who it follows, when it follows someone
    local autorun, follow_index = false, nil
    local follow = auto_follow()
    if follow ~= nil and vana.memory.read_uint8(follow + 41) ~= 0 then
        local memory = vana.memory
        autorun = { x = memory.read_float(follow + 12), y = memory.read_float(follow + 20),
                    z = memory.read_float(follow + 16) }
        local index = memory.read_uint16(follow + 32)
        if index ~= 0 and memory.read_uint32(follow + 36) ~= 0 then
            follow_index = index
        end
    end
    return {
        autorun = autorun,
        follow_index = follow_index,
        master_levels = extras.master_levels,
        -- the items behind the food, medicine and costume effects: there only while the effect is on and its item
        -- was seen used (as on Windower, which tells them the same way)
        food = (stats.food or 0) ~= 0 and stats.food or nil,
        medicine = (stats.medicine or 0) ~= 0 and stats.medicine or nil,
        costume = (stats.costume or 0) ~= 0 and stats.costume or nil,
        main_job_full = job_full_names[stats.main_job],
        sub_job_full = stats.sub_job ~= 0 and job_full_names[stats.sub_job] or nil,
        skills = extras.skills,
        job_points = extras.job_points,
        merits = extras.merits,
        item_level = stats.main_job_level + (stats.item_level ~= nil and stats.item_level.average or 0),
        superior_level = stats.su_level or 0,
        master_level = stats.mastery ~= nil and stats.mastery.level or 0,
        linkshell = extras.linkshell and extras.linkshell.name or nil,
        linkshell_rank = extras.linkshell and extras.linkshell.rank or nil,
        linkshell_slot = extras.linkshell and extras.linkshell.item or nil,
        linkshell2 = extras.linkshell2 and extras.linkshell2.name or nil,
        linkshell2_rank = extras.linkshell2 and extras.linkshell2.rank or nil,
        linkshell2_slot = extras.linkshell2 and extras.linkshell2.item or nil,
        name = entity.name,
        id = entity.id,
        index = entity.index,
        main_job = job_names[stats.main_job],
        main_job_id = stats.main_job,
        main_job_level = stats.main_job_level,
        sub_job = stats.sub_job ~= 0 and job_names[stats.sub_job] or nil,
        sub_job_id = stats.sub_job ~= 0 and stats.sub_job or nil,
        sub_job_level = stats.sub_job ~= 0 and stats.sub_job_level or nil,
        status = entity.status,
        in_combat = entity.status == 1,
        target_index = target ~= nil and target.active and target.index ~= 0 and target.index or nil,
        -- locked on to the target: an addon that keeps the lock on sends /lockon whenever this is false (Silmaril)
        target_locked = target ~= nil and target.active and target.locked or false,
        vitals = {
            hp = member.hp, mp = member.mp, tp = member.tp, hpp = member.hpp, mpp = member.mpp,
            max_hp = stats.hp_max, max_mp = stats.mp_max,
        },
        buffs = buffs,
        nation = stats.nation,
        title = stats.title,
        jobs = setmetatable(jobs, { __index = function () return 0 end }), -- a job it doesn't know is level 0, not nil
    }
end

local function party_counts(party)
    local counts = { party.party_counts[1], party.party_counts[2], party.party_counts[3] }
    for p = 1, 3 do
        if counts[p] == nil or counts[p] <= 0 then -- not filled in (solo): count the active slots
            counts[p] = 0
            for slot = (p - 1) * 6 + 1, p * 6 do
                if party.members[slot].active then
                    counts[p] = counts[p] + 1
                end
            end
        end
    end
    return counts
end

function windower.ffxi.get_party_info()
    local party = game.party()
    if party == nil then
        return nil
    end
    local counts = party_counts(party)
    return {
        party1_count = counts[1], party2_count = counts[2], party3_count = counts[3],
        alliance_count = counts[1] + counts[2] + counts[3],
        party1_leader = party.party_leaders[1] ~= 0 and party.party_leaders[1] or nil,
        party2_leader = party.party_leaders[2] ~= 0 and party.party_leaders[2] or nil,
        party3_leader = party.party_leaders[3] ~= 0 and party.party_leaders[3] or nil,
        alliance_leader = party.leader ~= 0 and party.leader or nil,
    }
end

function windower.ffxi.get_party()
    local party = game.party()
    if party == nil then
        return nil
    end
    local result = windower.ffxi.get_party_info()
    local zone = party.members[1].zone
    for slot, key in ipairs(party_keys) do
        local member = party.members[slot]
        if member.active and member.id ~= 0 then
            result[key] = {
                name = member.name,
                id = member.id,
                zone = member.zone,
                hp = member.hp, mp = member.mp, tp = member.tp, hpp = member.hpp, mpp = member.mpp,
                flags = member.flags or 0,
                is_leader = bit.band(member.flags or 0, 0x04) ~= 0,
                is_quartermaster = bit.band(member.flags or 0, 0x10) ~= 0,
                mob = member.zone == zone and member.target_index ~= 0 and mob(game.entity(member.target_index), party) or nil,
            }
        end
    end
    return result
end

-- Vana'diel's clock as the server keeps it (LandSandBoat's CVanaTime): 25 Vana'diel minutes to an Earth minute from
-- Unix 1009810800, the first minute of the year 886. The Earth time is the server's (the game's packets carry it), the
-- PC's until one comes or if the two are more than a day apart. Returns the minute of the day (0-1439), the day of the
-- week (Windower's day ids, 0 Firesday) and the moon: its percent and phase (Windower's moon_phases ids, 0 New Moon,
-- 6 Full Moon: 84 days a cycle, a phase every 7, Full Moon around day 0 of the cycle), and the world's weather and chat
-- line.
local function world()
    local w = game.world()
    local now = os.time()
    if w.server_time ~= 0 and math.abs(w.server_time - now) < 86400 then
        now = w.server_time
    end
    local minutes = math.floor((now - 1009810800) * 25 / 60) + 886 * 518400
    local days = math.floor(minutes / 1440)
    local cycle = (days + 26) % 84
    local moon = cycle >= 42 and math.floor(100 * (cycle - 42) / 42 + 0.5) or math.floor(100 * (1 - cycle / 42) + 0.5)
    local phase = (math.floor(((cycle + 3) % 84) / 7) + 6) % 12
    return minutes % 1440, days % 8, moon, phase, w.weather, w.chat_open
end

-- In a Mog House: the zone-in packet (0x00A) says so at +0x80 (1 in one), which is where Windower has it from. Kept
-- from the first ask on (the last one the game had seeds it).
local in_mog_house
do
    local known, inside = false, false
    local function keep(data)
        if data ~= nil and #data > 0x80 then
            inside = data:byte(0x81) == 1
        end
    end
    in_mog_house = function ()
        if not known then
            known = true
            keep(vana.packets.last(true, 0x00A))
            vana.events.on('packet_in', function (e)
                if e.id == 0x00A and not e.blocked then
                    keep(e.data_modified or e.data)
                end
                return false
            end, 'windower mog house')
        end
        return inside
    end
end

function windower.ffxi.get_info()
    local party = game.party()
    local target = game.target()
    local language = vana.config.get('language', 'playonline') == '1' and 'Japanese' or 'English'
    local time, day, moon, moon_phase, weather, chat_open = world()
    return {
        logged_in = not login_hidden and logged_in(),
        zone = party and party.members[1].zone or 0,
        language = language,
        server = 12, -- the server's id isn't known to VanaCore: one that the resources name
        mog_house = in_mog_house(),
        menu_open = target ~= nil and target.menu_open or false,
        chat_open = chat_open,
        time = time,
        day = day,
        moon = moon,
        moon_phase = moon_phase,
        weather = weather,
        -- Where the ground-target arrow points ({0, 0, 0} while none is up). GearSwap reads it for every action it
        -- takes with a target id (initialize_arrow_offset); without it each /ja, /ma or /ws <me> errored and went to the
        -- game without precast. VanaCore doesn't find the arrow yet: always none.
        target_arrow = { x = 0, y = 0, z = 0 },
    }
end

-- Bit `n` (from 0) of a string of bytes, each byte's from its lowest
local function has_bit(bits, n)
    local b = bits:byte(math.floor(n / 8) + 1)
    return b ~= nil and bit.band(b, bit.lshift(1, n % 8)) ~= 0
end

-- What the player has, from the game's bits (packet 0xAC's: weapon skills, job abilities, pet commands and traits,
-- 512, 512, 512 and 256 of them), by the ids Windower's resources have: weapon skills by their bit, job abilities and
-- pet commands (blood pacts and the like, from 512) by theirs less 512, traits by theirs less 1536. Empty lists
-- before they've come.
--
-- As Windower splits them: weapon_skills is the first 256 bits; job_abilities is all 1024 of the next (the pet
-- commands, ids 512 up, are in it: its resources keep them with the job abilities); job_traits the last 256. mounts
-- is the mounts the player has (their ids), from the server's mount list (0x0AE: 96 bits from +4). pet_commands is
-- VanaCore's own, the pet commands alone.
function windower.ffxi.get_abilities()
    local result = { job_abilities = {}, weapon_skills = {}, job_traits = {}, pet_commands = {}, mounts = {} }
    local bits = game.abilities()
    if bits == nil then
        return result
    end
    for n = 0, #bits * 8 - 1 do
        if has_bit(bits, n) then
            if n < 256 then
                result.weapon_skills[#result.weapon_skills + 1] = n
            elseif n >= 512 and n < 1536 then
                result.job_abilities[#result.job_abilities + 1] = n - 512
                if n >= 1024 then
                    result.pet_commands[#result.pet_commands + 1] = n - 512
                end
            elseif n >= 1536 then
                result.job_traits[#result.job_traits + 1] = n - 1536
            end
        end
    end
    local mounts = vana.packets.last(true, 0x0AE)
    if mounts ~= nil and #mounts >= 0x10 then
        local owned = mounts:sub(0x05, 0x10)
        for id = 0, 95 do
            if has_bit(owned, id) then
                result.mounts[#result.mounts + 1] = id
            end
        end
    end
    return result
end

-- [spell id] = whether the player knows it (0-1023); empty before the game has them.
function windower.ffxi.get_spells()
    local result = {}
    local bits = game.spells()
    if bits == nil then
        return result
    end
    for id = 0, 1023 do
        result[id] = has_bit(bits, id)
    end
    return result
end

-- The key items the player has: their ids.
function windower.ffxi.get_key_items()
    local result = {}
    local bits = game.key_items()
    if bits ~= nil then
        for id = 0, #bits * 8 - 1 do
            if has_bit(bits, id) then
                result[#result + 1] = id
            end
        end
    end
    return result
end

-- [recast id] = seconds left (0-255, 0 when ready), as the game counts them down.
function windower.ffxi.get_ability_recasts()
    local result = {}
    for id = 0, 255 do
        result[id] = 0
    end
    local recasts = game.recasts()
    if recasts ~= nil then
        for id, ticks in pairs(recasts.abilities) do
            result[id] = ticks / 60
        end
    end
    return result
end

-- [spell id] = 1/60 seconds left (0 when ready).
function windower.ffxi.get_spell_recasts()
    local result = {}
    for id = 0, 1024 do
        result[id] = 0
    end
    local recasts = game.recasts()
    if recasts ~= nil then
        for id, ticks in pairs(recasts.spells) do
            result[id] = ticks
        end
    end
    return result
end

-- The bags by id, by the names Windower's API has (res/bags.lua's api)
local BAGS = { [0] = 'inventory', 'safe', 'storage', 'temporary', 'locker', 'satchel', 'sack', 'case', 'wardrobe',
               'safe2', 'wardrobe2', 'wardrobe3', 'wardrobe4', 'wardrobe5', 'wardrobe6', 'wardrobe7', 'wardrobe8',
               'recycle' }
local BAG_IDS = {}
for id = 0, #BAGS do
    BAG_IDS[BAGS[id]] = id
end
-- The equipment slots by the game's ids
local SLOTS = { [0] = 'main', 'sub', 'range', 'ammo', 'head', 'body', 'hands', 'legs', 'feet', 'neck', 'waist',
                'left_ear', 'right_ear', 'left_ring', 'right_ring', 'back' }

local function bag_id(bag)
    if type(bag) == 'string' then
        return BAG_IDS[bag:lower()]
    end
    return tonumber(bag)
end

local function item_entry(item, slot)
    return {
        id = item and item.id or 0,
        count = item and item.count or 0,
        status = item and bit.band(item.flags, 0xFF) or 0,
        slot = slot,
        bazaar = item and item.price or 0,
        extdata = item and item.extra:sub(1, 24) or string.rep('\0', 24),
    }
end

-- Windower gives every bag all 80 slots, those past its size and those not yet sent at login with id 0.
local BAG_SLOTS = 80

-- A bag as Windower has it: its items by slot (1 to 80, empty ones with id 0), max, count and enabled. A bag with no
-- slots yet still has its 80: just after login the equipment can name a bag slot before the bag's size is in, and
-- GearSwap's load (refresh_player, to_names_set) indexes items[bag][slot].id at once. A missing slot there was an error
-- in its load event, and GearSwap wasn't loaded on any character of a multibox.
local function bag_items(id)
    local container = game.container(id) or { capacity = 0 } -- nil before the inventory is there
    local result = { max = 0, count = 0, enabled = false }
    local max = container.capacity > 0 and container.capacity - 1 or 0 -- slot 0 isn't one (the inventory's is gil)
    result.max, result.enabled = max, container.capacity > 0
    for slot = 1, math.max(max, BAG_SLOTS) do
        local entry = item_entry(container[slot], slot)
        result[slot] = entry
        if entry.id ~= 0 then
            result.count = result.count + 1
        end
    end
    return result
end

local function gil_count()
    local inventory = game.container(0)
    return inventory and inventory[0] and inventory[0].count or 0
end

local function equipment_slots()
    local equipment = {}
    local equipped = game.equipment() or {}
    for id = 0, #SLOTS do
        local entry = equipped[id]
        equipment[SLOTS[id]] = entry and entry.index or 0
        equipment[SLOTS[id] .. '_bag'] = entry and entry.container or 0
    end
    return equipment
end

-- The treasure pool as Windower keeps it, from the server's packets: an item found (0x0D2: the pool slot at +0x14, the
-- item at +0x10, who dropped it at +0x08, when at +0x18) and a lot on one (0x0D3: the slot at +0x14, and at +0x15 0 for
-- a lot, with the highest lot at +0x0E, its lotter's id at +0x04, index at +0x0C and name at +0x16, or not 0 when the
-- item has gone). Emptied at each zone-in and at logout. Kept from the first ask on: what was in the pool before that
-- isn't known. [slot 0-9] = { item_id, timestamp, dropper_id }, with lot, lot_id, lot_index and lot_name once someone
-- has lotted.
local treasure_pool
do
    local slots, listening = {}, false
    local function u16(data, at)
        local a, b = data:byte(at + 1, at + 2)
        return (a or 0) + (b or 0) * 0x100
    end
    local function u32(data, at)
        return u16(data, at) + u16(data, at + 2) * 0x10000
    end
    local function packet(id, data)
        if id == 0x00A or (id == 0x00B and data:byte(5) == 1) then
            slots = {}
            return
        end
        local index = data:byte(0x15)
        if index == nil or index >= 10 then
            return
        end
        if id == 0x0D2 and #data >= 0x1C then
            local slot = slots[index] or {}
            slots[index] = slot
            slot.item_id, slot.dropper_id, slot.timestamp = u16(data, 0x10), u32(data, 0x08), u32(data, 0x18)
            slot.present = slot.item_id ~= 0
        elseif id == 0x0D3 and #data >= 0x26 then
            if data:byte(0x16) ~= 0 then
                slots[index] = nil
                return
            end
            local slot = slots[index] or {}
            slots[index] = slot
            slot.present = true
            slot.lot, slot.lot_id, slot.lot_index = u16(data, 0x0E), u32(data, 0x04), u16(data, 0x0C)
            slot.lot_name = data:sub(0x17, 0x26):match('^[^%z]*')
        end
    end
    treasure_pool = function ()
        if not listening then
            listening = true
            vana.events.on('packet_in', function (e)
                local id = e.id
                if not e.blocked and (id == 0x0D2 or id == 0x0D3 or id == 0x00A or id == 0x00B) then
                    packet(id, e.data_modified or e.data)
                end
                return false
            end, 'windower treasure pool')
        end
        local result = {}
        for index = 0, 9 do
            local slot = slots[index]
            if slot ~= nil and slot.present then
                local entry = { item_id = slot.item_id or 0, timestamp = slot.timestamp or 0,
                                dropper_id = slot.dropper_id or 0 }
                if (slot.lot_id or 0) ~= 0 then
                    entry.lot, entry.lot_id, entry.lot_index, entry.lot_name = slot.lot, slot.lot_id, slot.lot_index,
                        slot.lot_name
                end
                result[index] = entry
            end
        end
        return result
    end
end

-- get_items(): every bag by name, with gil, the equipment and the treasure pool (slot = its index in its bag, slot_bag = the bag);
-- get_items(bag): that bag (its id or name); get_items(bag, slot): that item; get_items(key), any other key of the
-- whole table, as Windower takes it: get_items('gil') the gil (giltracker), get_items('equipment') (equipviewer,
-- Skillchains), get_items('max_inventory').
function windower.ffxi.get_items(bag, slot)
    if bag ~= nil then
        local id = bag_id(bag)
        if id == nil and type(bag) == 'string' then
            local key = bag:lower()
            if key == 'gil' then
                return gil_count()
            elseif key == 'equipment' then
                return equipment_slots()
            elseif key == 'treasure' then
                return treasure_pool()
            end
            return windower.ffxi.get_items()[key]
        end
        if id == nil or BAGS[id] == nil then
            return nil
        end
        if slot ~= nil then
            local container = game.container(id)
            return item_entry(container and container[tonumber(slot)], tonumber(slot))
        end
        return bag_items(id)
    end
    local result = {}
    for id = 0, #BAGS do
        local items = bag_items(id)
        result[BAGS[id]] = items
        result['max_' .. BAGS[id]] = items.max
        result['count_' .. BAGS[id]] = items.count
        result['enabled_' .. BAGS[id]] = items.enabled
    end
    result.gil = gil_count()
    result.equipment = equipment_slots()
    result.treasure = treasure_pool()
    return result
end

-- get_bag_info(): every bag by name; get_bag_info(bag): that bag (its id or name). Each is { access, count, enabled,
-- max }: max is the bag's size as get_items' max has it, access is 'Everywhere' for an enabled bag. The field is max,
-- the name Windower gives it: PorterPacker and GearSwap's organizer read bag.max and nothing reads a capacity.
local function bag_info(id)
    local items = bag_items(id)
    return { access = items.enabled and 'Everywhere' or 'Unavailable', count = items.count, enabled = items.enabled,
             max = items.max }
end

function windower.ffxi.get_bag_info(bag)
    if bag ~= nil then
        local id = bag_id(bag)
        if id == nil or BAGS[id] == nil then
            return nil
        end
        return bag_info(id)
    end
    local result = {}
    for id = 0, #BAGS do
        result[BAGS[id]] = bag_info(id)
    end
    return result
end

-- The name of the entity with that server id, nil when there isn't one.
function windower.ffxi.get_mob_name(id)
    local found = windower.ffxi.get_mob_by_id(id)
    return found ~= nil and found.name or nil
end

-- get_mjob_data() / get_sjob_data(): what the game keeps for the job's own system. Blue magic's set spells (spells: their
-- ids) come from the server's job packet, 0x044 (one for the main job, one for the sub: byte 0x05; BLU's 20 spells from
-- 0x08, each its id less 512), kept from the first ask on (the last of each the game had seeds it: the pair comes main
-- job first, so the last 0x044 alone is the sub job's, and the main job's spells were empty until a spell changed,
-- reported 2026-12-06). GearSwap casts a blue spell only when it's in there (check_spell): without them every blue
-- spell went to the game without precast. As Windower, spells has all 20 slots by slot, an empty one 512 (its 0 plus
-- 512): addons take the key as the slot for remove_blue_magic_spell, and read it with ipairs and # (hasteinfo,
-- Skillchains), so it can't be packed or have holes. The automaton and the monster's species aren't read yet: no name
-- (GearSwap leaves the pet alone) and the species nil.
local job_packets -- [true] the sub job's 0x044, [false] the main job's
local function keep_job_packet(data)
    if data ~= nil and #data >= 0x1C then
        job_packets[data:byte(6) ~= 0] = data
    end
end
-- The job data packet (0x044) the server last sent for the main job (sub false) or the sub job (sub true), nil before
-- one came. It carries what the job's own menus need: BLU's 20 set spells from +0x08, PUP's automaton (the head at
-- +0x08, the frame at +0x09, its 12 attachments from +0x0A). Windower reads the same bytes out of the game.
local function job_packet(sub)
    if job_packets == nil then
        job_packets = {}
        keep_job_packet(vana.packets.last(true, 0x044, false))
        keep_job_packet(vana.packets.last(true, 0x044, true))
        vana.events.on('packet_in', function (e)
            if e.id == 0x044 and not e.blocked then
                keep_job_packet(e.data_modified or e.data)
            end
            return false
        end, 'windower job data')
    end
    return job_packets[sub]
end

local function job_data(sub)
    local result = { spells = {} }
    local player = windower.ffxi.get_player()
    local job = player and (sub and player.sub_job_id or player.main_job_id)
    local data = job_packet(sub)
    if data ~= nil and job == 16 and data:byte(5) == 16 then
        for slot = 1, 20 do
            result.spells[slot] = data:byte(0x08 + slot) + 512
        end
    elseif data ~= nil and job == 18 and data:byte(5) == 18 and #data >= 0x9C then
        -- The automaton, as Windower gives it: the head and frame (+0x08, +0x09) and the 12 attachments (from +0x0A,
        -- by their slot) as item ids (0x2000 and 0x2100 up), what the player owns of each (512 bits from +0x18: bit n
        -- is item 0x2000 + n, the heads the first 32, the frames the next 32), its name (+0x58) and its numbers (words
        -- from +0x68: each stat's value, then what the equipment adds)
        local function u16(at)
            local a, b = data:byte(at + 1, at + 2)
            return a + b * 0x100
        end
        local bits = data:sub(0x19)
        local function owned(first, count)
            local list = {}
            for n = first, first + count - 1 do
                if has_bit(bits, n) then
                    list[#list + 1] = 0x2000 + n
                end
            end
            return list
        end
        result.name = data:sub(0x59):match('^[^%z]*')
        result.head = data:byte(0x09) + 0x2000
        result.frame = data:byte(0x0A) ~= 0 and data:byte(0x0A) + 0x2000 or 0
        result.attachments = {}
        for slot = 1, 12 do
            local id = data:byte(0x0A + slot)
            if id ~= 0 then
                result.attachments[slot] = id + 0x2100
            end
        end
        result.available_heads = owned(0, 32)
        result.available_frames = owned(32, 32)
        result.available_attachments = owned(64, 448)
        result.hp, result.max_hp, result.mp, result.max_mp = u16(0x68), u16(0x6A), u16(0x6C), u16(0x6E)
        result.melee, result.max_melee, result.ranged, result.max_ranged = u16(0x70), u16(0x72), u16(0x74), u16(0x76)
        result.magic, result.max_magic = u16(0x78), u16(0x7A)
        local at = 0x80
        for _, stat in ipairs({ 'str', 'dex', 'vit', 'agi', 'int', 'mnd', 'chr' }) do
            result[stat], result[stat .. '_add'] = u16(at), u16(at + 2)
            at = at + 4
        end
    elseif data ~= nil and job == 23 and data:byte(5) == 23 and #data >= 0x3C then
        -- Monstrosity: the species (+0x08) and the 24 instinct slots (words from +0x0C, 0 an empty one)
        local function u16(at)
            local a, b = data:byte(at + 1, at + 2)
            return a + b * 0x100
        end
        result.species = u16(0x08)
        result.instincts = {}
        for slot = 1, 24 do
            result.instincts[slot] = u16(0x0A + slot * 2)
        end
    end
    return result
end
windower.ffxi.get_mjob_data = function () return job_data(false) end
windower.ffxi.get_sjob_data = function () return job_data(true) end

-------------------------------------------------------------------------------
-- The map grid reference and augments: the game's own functions
-------------------------------------------------------------------------------

-- get_map_data and get_position ask the game what it asks itself for <pos> (FFXiMain.dll, the function that writes
-- "(%c-%d)"): the zone's map for a place (its floor, 0 in a zone of one map), from the map system (a global,
-- __thiscall (x, height, y)), then where the place is on that map's 512-pixel picture (__cdecl (zone, map, &x, &y, x,
-- y), false where the zone has no map). The pattern is that function's call sequence; the globals and the two calls are
-- read out of it. Its grid square is (x - 16) / 32 and (y - 16) / 32 truncated, as a letter from A and a number from 1.
local map_place
do
    local ffi = require('ffi')
    local memory = vana.memory
    local map_of, pixel_of, map_system_at, zone_data_at, zone_offset
    local tried_at = -math.huge
    local px, py = ffi.new('int16_t[1]'), ffi.new('int16_t[1]')

    local function relative(at)
        local offset = memory.read_uint32(at)
        if offset >= 0x80000000 then
            offset = offset - 0x100000000
        end
        return at + 4 + offset
    end

    -- looked for again at most once a second until it's found (FFXiMain.dll may not be decrypted yet)
    local function found()
        if pixel_of ~= nil then
            return true
        end
        local now = vana.time.clock()
        if now - tried_at < 1 then
            return false
        end
        tried_at = now
        local at = memory.find('FFXiMain.dll', 0, '8B 0D ?? ?? ?? ?? 56 50 57 E8 ?? ?? ?? ?? 56 8D 4C 24 0C 57 8D 54'
            .. ' 24 12 51 52 50 A1 ?? ?? ?? ?? 8B 88 ?? ?? ?? ?? 51 E8')
        if at == nil or at == 0 then
            return false
        end
        map_system_at = memory.read_uint32(at + 2)
        zone_data_at = memory.read_uint32(at + 28)
        zone_offset = memory.read_uint32(at + 34)
        map_of = ffi.cast('int (__thiscall *)(uint32_t, float, float, float)', relative(at + 10))
        pixel_of = ffi.cast('bool (__cdecl *)(int, int, int16_t *, int16_t *, float, float)', relative(at + 40))
        return true
    end

    -- A place from get_map_data's and get_position's arguments, as Windower takes them: (x, y, z), a mob's index, or
    -- nothing for the player
    local function place(...)
        if select('#', ...) >= 3 then
            local x, y, z = ...
            return tonumber(x), tonumber(y), tonumber(z)
        end
        local index = ...
        if index == nil then
            local _, me = party_and_me()
            index = me
        end
        local entity = index ~= nil and game.entity(tonumber(index) or -1) or nil
        if entity == nil then
            return nil
        end
        return entity.x, entity.y, entity.z
    end

    -- Whether the place is on a map, the map's id and the pixel on it
    map_place = function (...)
        local x, y, z = place(...)
        if x == nil or y == nil or z == nil or not found() then
            return false, 0, 0, 0
        end
        local map_system, zone_data = memory.read_uint32(map_system_at), memory.read_uint32(zone_data_at)
        if map_system == 0 or zone_data == 0 then
            return false, 0, 0, 0
        end
        local map = map_of(map_system, x, z, y)
        px[0], py[0] = 0, 0
        if not pixel_of(memory.read_uint32(zone_data + zone_offset), map, px, py, x, y) then
            return false, map, 0, 0
        end
        return true, map, px[0], py[0]
    end
end

-- The map's id (0 in a zone of one map) and the pixel on it; 0, 0 where there's no map (Informer hides its bars then)
function windower.ffxi.get_map_data(...)
    local _, map, x, y = map_place(...)
    return map, x, y
end

-- The grid square, as <pos> writes it: "(F-8)", or "(?-?)" off the map
function windower.ffxi.get_position(...)
    local on_map, _, x, y = map_place(...)
    if not on_map then
        return '(?-?)'
    end
    local function truncated(n)
        local q = n / 32
        return q < 0 and math.ceil(q) or math.floor(q)
    end
    -- the letter's byte as C's %c takes it (far off the picture it's what the game's own <pos> writes there)
    return ('(%c-%d)'):format(bit.band(65 + truncated(x - 16), 0xFF), truncated(y - 16) + 1)
end

-- get_item_augments(id, extdata), as LuaCore.dll has it: for extdata whose second byte is 0x83 (equipment with a path
-- and a rank), the first 12 bytes and the item's id go to the game's own decoder (FFXiMain.dll, found by LuaCore's
-- pattern; __cdecl (out, in), out 0x158 bytes), and what it fills in comes back as a table: rank, path (A to D),
-- max_rank, to_next_rank, main_hand_flag, augments ({id, potency} each, up to the first id 0) and line_counts. Any other
-- extdata is nil.
do
    local ffi = require('ffi')
    local decoder
    local tried_at = -math.huge
    local paths = { [0] = 'A', 'B', 'C', 'D' }

    local function found()
        if decoder ~= nil then
            return true
        end
        local now = vana.time.clock()
        if now - tried_at < 1 then
            return false
        end
        tried_at = now
        local at = vana.memory.find('FFXiMain.dll', 0, '53 55 56 57 33 C9 E8 ?? ?? ?? ?? 8B 74 24 18')
        if at == nil or at == 0 then
            return false
        end
        decoder = ffi.cast('void (__cdecl *)(int32_t *, const uint8_t *)', at)
        return true
    end

    function windower.ffxi.get_item_augments(...)
        if select('#', ...) < 2 then
            error('Invalid number of method arguments. expected 2', 2)
        end
        local id, extdata = ...
        id = tonumber(id) or 0
        id = bit.band(id >= 0 and math.floor(id + 0.5) or math.ceil(id - 0.5), 0xFFFF)
        extdata = tostring(extdata)
        if extdata:byte(2) ~= 0x83 or not found() then
            return nil
        end
        local input = ffi.new('uint8_t[20]')
        ffi.copy(input, extdata, math.min(#extdata, 12))
        input[12], input[13] = bit.band(id, 0xFF), bit.rshift(id, 8)
        local out = ffi.new('int32_t[86]')
        decoder(out, input)

        local augments = {}
        for at = 0, 0x54, 2 do
            if out[at] == 0 then
                break
            end
            augments[at / 2 + 1] = { id = out[at], potency = out[at + 1] }
        end
        -- four running totals from +0x144, each line's own count the step from the one before
        local line_counts, before = {}, 0
        for line = 0, 3 do
            local total = out[0x144 / 4 + line]
            if total - before < 0 then
                break
            end
            line_counts[line + 1] = total - before
            before = total
        end
        return {
            rank = out[0x138 / 4],
            path = paths[out[0x134 / 4]],
            max_rank = out[0x140 / 4],
            to_next_rank = out[0x13C / 4],
            main_hand_flag = bit.band(out[0x154 / 4], 1) ~= 0 and 1 or 0,
            augments = augments,
            line_counts = line_counts,
        }
    end
end

-------------------------------------------------------------------------------
-- Moving, equipping and renaming: the game's own memory and packets
-------------------------------------------------------------------------------

-- Nothing followed and no direction, as Windower leaves the auto-follow structure: the index 0, the id the game's
-- "nobody", the direction (0, 0, 0, 1).
local function stop_running(address)
    local memory = vana.memory
    memory.write_uint8(address + 41, 0)
    memory.write_uint16(address + 32, 0)
    memory.write_uint32(address + 36, NOBODY)
    memory.write_float(address + 12, 0)
    memory.write_float(address + 16, 0)
    memory.write_float(address + 20, 0)
    memory.write_float(address + 24, 1)
end

-- run(x, y): runs along that direction (any length) until told otherwise; run(radian): along that heading (as an
-- entity's heading and turn's angle: Silmaril's run to a target and its follow); run() or run(true) runs the way the
-- player faces; run(false) stops. As Windower counts its arguments: only a lone false stops, and a lone value that is
-- no number is the heading 0.
function windower.ffxi.run(...)
    local address = auto_follow()
    if address == nil then
        return
    end
    local count, x, y = select('#', ...), ...
    if count == 1 and x == false then
        stop_running(address)
        return
    end
    if count == 0 or (count == 1 and x == true) then
        local _, me = party_and_me()
        local pointer = me ~= nil and entity_pointer(me) or nil
        if pointer == nil then
            return
        end
        local yaw = vana.memory.read_float(pointer + 0x18)
        x, y = math.cos(yaw), -math.sin(yaw)
    elseif count == 1 then
        local angle = tonumber(x) or 0
        x, y = math.cos(angle), -math.sin(angle)
    end
    x, y = tonumber(x), tonumber(y)
    local length = x ~= nil and y ~= nil and math.sqrt(x * x + y * y) or 0
    if length == 0 or length ~= length or length == math.huge then
        stop_running(address)
        return
    end
    local memory = vana.memory
    memory.write_uint16(address + 32, 0)
    memory.write_uint32(address + 36, NOBODY)
    memory.write_float(address + 12, x / length)
    memory.write_float(address + 16, 0)
    memory.write_float(address + 20, y / length)
    memory.write_float(address + 24, 1)
    memory.write_uint8(address + 41, 1)
end

-- follow(index): auto-follows that entity; follow(), or an index with no entity, stops. No run direction is left from
-- a run before it.
function windower.ffxi.follow(index)
    local address = auto_follow()
    if address == nil then
        return
    end
    local entity = index ~= nil and game.entity(tonumber(index) or -1) or nil
    if entity == nil or entity.index == 0 then
        stop_running(address)
        return
    end
    local memory = vana.memory
    memory.write_uint16(address + 32, entity.index)
    memory.write_uint32(address + 36, entity.id)
    memory.write_float(address + 12, 0)
    memory.write_float(address + 16, 0)
    memory.write_float(address + 20, 0)
    memory.write_float(address + 24, 1)
    memory.write_uint8(address + 41, 1)
end

-- turn(angle): the player faces that heading (radians). As Windower does, it's written to the player's actor (the
-- entity's ActorPointer at 0xA0, its heading at 0x48), which the game turns the character by. The entity's own Heading
-- (0xE4) is the game's copy of it, written over every frame, so writing that turned nothing.
function windower.ffxi.turn(angle)
    angle = tonumber(angle)
    if angle == nil or angle ~= angle or angle == math.huge or angle == -math.huge then
        return
    end
    local _, me = party_and_me()
    local pointer = me ~= nil and me > 0 and entity_pointer(me) or nil
    local actor = pointer ~= nil and vana.memory.read_uint32(pointer + 0xA0) or 0
    if actor ~= 0 then
        vana.memory.write_float(actor + 0x48, angle)
    end
end

-- A packet the game sends, `size` bytes long as the server expects it: its 4-byte header (VanaCore fills it), then
-- these bytes, then zeros. `size` is the whole packet in bytes, as the game sends it (Windower's fields.lua; a server's
-- PacketSize table counts 2-byte units: 0x050's 0x04 is 8 bytes, 0x029's 0x06 is 12).
local function send(id, size, body)
    vana.packets.inject(false, id, ('\0\0\0\0' .. body .. string.rep('\0', size)):sub(1, size))
end

-- set_equip(index, slot, bag): the item at that index of the bag (the inventory by default) into the equipment slot.
function windower.ffxi.set_equip(index, slot, bag)
    send(0x50, 8, string.char(tonumber(index) % 256, tonumber(slot) % 256, (bag_id(bag or 0) or 0) % 256, 0))
end

-- cancel_buff(id): takes that buff off the player, as clicking it off does (the status cancel packet, 0x0F1: the id at
-- +4). The server refuses one that can't be cancelled.
function windower.ffxi.cancel_buff(id)
    id = math.floor(tonumber(id) or -1)
    if id < 0 or id > 0xFFFF then
        return
    end
    send(0xF1, 8, string.char(id % 256, math.floor(id / 256)))
end

-- The item at that slot of one bag into another (count of it, one by default), as dragging it there does: the item move
-- packet, 0x029 (count at +4, the bags at +8 and +9, the slot at +10, then 0x52: the target bag's first free slot).
local function move_item(from, to, slot, count)
    from, to, slot = bag_id(from), bag_id(to), tonumber(slot)
    if from == nil or BAGS[from] == nil or to == nil or BAGS[to] == nil or slot == nil then
        return
    end
    count = math.floor(tonumber(count) or 1)
    send(0x29, 12, string.char(count % 256, math.floor(count / 256) % 256, math.floor(count / 65536) % 256, 0,
                           from, to, slot % 256, 0x52))
end

-- get_item(bag, slot, count): the item at that slot of the bag into the inventory.
function windower.ffxi.get_item(bag, slot, count)
    move_item(bag, 0, slot, count)
end

-- put_item(bag, slot, count): the item at that slot of the inventory into the bag.
function windower.ffxi.put_item(bag, slot, count)
    move_item(0, bag, slot, count)
end

-- move_item(bag, target_bag, slot, count): the item at that slot of the bag into the target bag (itemizer). Nothing when
-- the two are the same bag, as Windower's (LuaCore 0x10072370).
function windower.ffxi.move_item(bag, target_bag, slot, count)
    if bag_id(bag) == bag_id(target_bag) then
        return
    end
    move_item(bag, target_bag, slot, count)
end

-- stack_items(bag): the bag's part stacks of an item merged, as the game's Sort does (0x03A: the bag at +4).
function windower.ffxi.stack_items(bag)
    local id = bag_id(bag)
    if id ~= nil and BAGS[id] ~= nil then
        send(0x3A, 8, string.char(id))
    end
end

-- drop_item(index, count): throws that many of the item at that index of the inventory away (0x028: the count at +4,
-- the bag at +8, the index at +9). The server asks nothing back: it's gone.
function windower.ffxi.drop_item(index, count)
    index = math.floor(tonumber(index) or 0)
    count = math.floor(tonumber(count) or 1)
    if index <= 0 or index > 0xFF or count <= 0 then
        return
    end
    send(0x28, 12, string.char(count % 256, math.floor(count / 256) % 256, math.floor(count / 65536) % 256,
                               math.floor(count / 16777216) % 256, 0, index))
end

-- lot_item(slot) / pass_item(slot): lots on or passes that slot of the treasure pool (0 to 9), as its window does
-- (0x041 and 0x042, the slot at +4).
local function pool_item(id, slot)
    slot = math.floor(tonumber(slot) or -1)
    if slot >= 0 and slot <= 9 then
        send(id, 8, string.char(slot))
    end
end

function windower.ffxi.lot_item(slot)
    pool_item(0x41, slot)
end

function windower.ffxi.pass_item(slot)
    pool_item(0x42, slot)
end

local tracked, tracking_listened -- what widescan tracks now, and whether the 0x0F5 handler is on

-- wide_scan_track_index(index): tracks that widescan result (the arrow in the compass); wide_scan_stop_tracking()
-- stops (0x0F5, the index at +4: 0 stops).
function windower.ffxi.wide_scan_track_index(index)
    index = math.floor(tonumber(index) or 0)
    if index >= 0 and index <= 0xFFFF then
        send(0xF5, 8, string.char(index % 256, math.floor(index / 256)))
    end
end

function windower.ffxi.wide_scan_stop_tracking()
    tracked = nil
    send(0xF5, 8, string.char(0, 0))
end

-- wide_scan_get_tracking_info(): what widescan is tracking now ({ index, level, status }), nil when nothing is. The
-- server sends it as the tracked mob moves (0x0F5: the level at +0x10, the index at +0x12, the status at +0x14, which
-- is 1 while it tracks and 2 or 3 when the track ended, on zoning or at the next scan).
local function keep_tracking(data)
    if data == nil or #data < 0x18 then
        return
    end
    local b1, _, b3, b4, b5, b6, b7, b8 = data:byte(0x11, 0x18)
    local status = b5 + b6 * 256 + b7 * 65536 + b8 * 16777216
    tracked = status == 1 and { index = b3 + b4 * 256, level = b1, status = status } or nil
end

function windower.ffxi.wide_scan_get_tracking_info()
    if tracking_listened == nil then
        tracking_listened = true
        keep_tracking(vana.packets.last(true, 0x0F5))
        vana.events.on('packet_in', function (e)
            if e.id == 0x0F5 and not e.blocked then
                keep_tracking(e.data_modified or e.data)
            end
            return false
        end, 'windower widescan tracking')
    end
    return tracked
end

-- toggle_walk([walk]): the player walks instead of running, as /walk does; nothing given turns it the other way.
-- The flag is the player's movement data (+0xA0 of the entity), +0xFA.
function windower.ffxi.toggle_walk(walk)
    local _, me = party_and_me()
    local pointer = me ~= nil and entity_pointer(me) or nil
    local movement = pointer ~= nil and vana.memory.read_uint32(pointer + 0xA0) or 0
    if movement == 0 then
        return
    end
    local on
    if walk == nil then
        on = vana.memory.read_uint8(movement + 0xFA) == 0
    else
        on = walk and true or false
    end
    vana.memory.write_uint8(movement + 0xFA, on and 1 or 0)
end

-- get_mob_list([name]): every mob and NPC the zone has by target index, its name the value (`{ [index] = name }`, an
-- index whose name is empty too). It isn't the entity array: the client builds this list when the zone loads, from
-- the zone's own file, so it holds the ones too far off to have an entity, which is what widescan reads names out of
-- (superwarp's menus too). With a name, only the indices whose name is exactly that, as Windower's is: case and all.
-- Empty before a zone is loaded, or on a client whose list VanaCore can't find.
--
-- The list: 32 bytes an entry, the name first (NUL-terminated, 28 at most) and the server id at 28, the index its low
-- 12 bits. The game sets the entries' address and their number in two globals side by side where it reads the zone's
-- file: push eax (the size rounded up) / mov [count],esi (the size / 32) / call alloc / mov [list],eax.
function windower.ffxi.get_mob_list(name)
    local pattern = 'C1 E8 05 C1 E0 05 C1 EE 05 50 89 35 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 83 C4 04 A3'
    local list = {}
    local count_at = game_place('mob_list.count', pattern, 12)
    local list_at = game_place('mob_list', pattern, 31)
    if count_at == 0 or list_at == 0 then
        return list
    end
    local memory = vana.memory
    local entries = memory.read_uint32(list_at)
    local count = memory.read_uint32(count_at)
    if entries == 0 or count == 0 or count > 0x10000 then
        return list
    end
    -- one read of the lot: an addon asking for the list every frame would make thousands of them otherwise
    local bytes = memory.read_bytes(entries, count * 32)
    if bytes == nil or #bytes < count * 32 then
        return list
    end
    name = name ~= nil and tostring(name) or nil
    local byte, sub, find = string.byte, string.sub, string.find
    for i = 0, count - 1 do
        local at = i * 32
        local stop = find(bytes, '\0', at + 1, true)
        local text = sub(bytes, at + 1, (stop ~= nil and stop <= at + 28) and stop - 1 or at + 28)
        if name == nil or text == name then
            local low, high = byte(bytes, at + 29, at + 30)
            list[low + (high % 16) * 256] = text
        end
    end
    return list
end

-------------------------------------------------------------------------------
-- Blue magic and automaton sets (the extended job packet, 0x102)
-------------------------------------------------------------------------------

-- Which of the player's jobs is `job`: false the main job, true the sub job, nil neither.
local function job_side(job)
    local player = windower.ffxi.get_player()
    if player == nil then
        return nil
    end
    if player.main_job_id == job then
        return false
    end
    if player.sub_job_id == job then
        return true
    end
    return nil
end

-- The extended job packet (0x102, 166 bytes), the one the blue magic and automaton menus send: the thing being set at
-- +4 (0 takes away the ones the slots name instead), the job at +8, whether it's the sub job at +9, and the slots
-- from +0x0C (`slots` keyed from 0: BLU's 20 spells; PUP's head, frame, then its 12 attachments). The server reads
-- the first slot it finds set, so one call changes one slot, and a reset names every slot it is taking away.
local function extended_job(job, sub, thing, slots, count)
    local body = { string.char(thing % 256, 0, 0, 0, job, sub and 1 or 0, 0, 0) }
    for at = 0, count - 1 do
        body[#body + 1] = string.char((slots[at] or 0) % 256)
    end
    send(0x102, 166, table.concat(body))
end

-- set_blue_magic_spell(id, slot): that spell into that one of the 20 set spell slots (1 to 20).
function windower.ffxi.set_blue_magic_spell(id, slot)
    local spell = math.floor(tonumber(id) or 0) - 0x200
    slot = math.floor(tonumber(slot) or 0)
    local sub = job_side(16)
    if sub == nil or spell < 1 or spell > 0xFF or slot < 1 or slot > 20 then
        return
    end
    extended_job(16, sub, spell, { [slot - 1] = spell }, 20)
end

-- remove_blue_magic_spell(index): the set spell in that slot (1 to 20) taken off. The server wants the spell that is
-- in the slot, so it comes from the job data packet; nothing happens when the slot is empty.
function windower.ffxi.remove_blue_magic_spell(index)
    index = math.floor(tonumber(index) or 0)
    local sub = job_side(16)
    if sub == nil or index < 1 or index > 20 then
        return
    end
    local data = job_packet(sub)
    local spell = data ~= nil and #data >= 0x08 + index and data:byte(0x08 + index) or 0
    if spell == 0 then
        return
    end
    extended_job(16, sub, 0, { [index - 1] = spell }, 20)
end

-- reset_blue_magic_spells(): every set spell taken off at once.
function windower.ffxi.reset_blue_magic_spells()
    local sub = job_side(16)
    if sub == nil then
        return
    end
    local data = job_packet(sub)
    if data == nil or #data < 0x1C then
        return
    end
    local slots = {}
    for at = 0, 19 do
        slots[at] = data:byte(0x09 + at)
    end
    extended_job(16, sub, 0, slots, 20)
end

-- set_attachment(id, slot): the attachment with that item id into that one of the automaton's 12 slots; set_attachment(id)
-- alone sets a head (ids 0x2001 to 0x2006) or a frame (0x2020 to 0x2023). The slots hold the item id less 0x2100
-- (a head or frame, less 0x2000). Nothing happens when it's already there, as in Windower.
function windower.ffxi.set_attachment(id, slot)
    local item = math.floor(tonumber(id) or 0) - 0x2000
    local sub = job_side(18)
    if sub == nil then
        return
    end
    local data = job_packet(sub)
    if slot == nil then
        local at = (item >= 1 and item <= 6) and 0 or ((item >= 0x20 and item <= 0x23) and 1 or nil)
        if at == nil then
            return
        end
        if data ~= nil and #data > 0x09 + at and data:byte(0x09 + at) == item then
            return -- that head or frame is on already
        end
        extended_job(18, sub, item, { [at] = item }, 14)
        return
    end
    slot = math.floor(tonumber(slot) or 0)
    local attachment = item - 0x100
    if slot < 1 or slot > 12 or attachment < 1 or attachment > 0xFF then
        return
    end
    if data ~= nil and #data >= 0x16 then
        for at = 0, 11 do
            if data:byte(0x0B + at) == attachment then
                return -- it's in one of the slots already
            end
        end
    end
    extended_job(18, sub, attachment, { [slot + 1] = attachment }, 14)
end

-- reset_attachments(): every attachment taken off the automaton at once (its head and frame stay).
function windower.ffxi.reset_attachments()
    local sub = job_side(18)
    if sub == nil then
        return
    end
    local data = job_packet(sub)
    if data == nil or #data < 0x16 then
        return
    end
    local slots = {}
    for at = 0, 11 do
        slots[at + 2] = data:byte(0x0B + at)
    end
    extended_job(18, sub, 0, slots, 14)
end

-- set_mob_name(id, name): the entity's name (by its server id or its index) as the game has it, for as long as it's
-- written; renamer writes it every frame.
function windower.set_mob_name(id, name)
    id = tonumber(id)
    local pointer = id ~= nil and entity_pointer(id < 0x900 and id or id % 0x1000) or nil
    if pointer == nil then
        return
    end
    local text = vana.encoding.to_shift_jis(tostring(name)):sub(1, 23)
    if vana.memory.read_string(pointer + 0x7C, 24) ~= text then
        vana.memory.write_string(pointer + 0x7C, text)
    end
end

-------------------------------------------------------------------------------
-- Events
-------------------------------------------------------------------------------

local RAISED = {
    ['load'] = true, ['unload'] = true, ['prerender'] = true, ['postrender'] = true, ['addon command'] = true,
    ['login'] = true, ['logout'] = true, ['job change'] = true, ['zone change'] = true, ['target change'] = true,
    ['status change'] = true, ['hp change'] = true, ['mp change'] = true, ['tp change'] = true,
    ['hpp change'] = true, ['mpp change'] = true, ['mouse'] = true, ['incoming chunk'] = true, ['outgoing chunk'] = true,
    ['incoming text'] = true, ['outgoing text'] = true, ['keyboard'] = true, ['action'] = true, ['action message'] = true,
    ['gain buff'] = true, ['lose buff'] = true, ['time change'] = true, ['day change'] = true, ['moon change'] = true,
    ['weather change'] = true, ['unhandled command'] = true, ['ipc message'] = true, ['add item'] = true,
    ['remove item'] = true, ['party invite'] = true, ['chat message'] = true, ['gain focus'] = true,
    ['lose focus'] = true, ['examined'] = true, ['emote'] = true, ['gain experience'] = true, ['mpmax change'] = true,
    ['level up'] = true, ['level down'] = true, ['linkshell change'] = true,
    -- names Windower registers and never raises (LuaCore.dll has no code that does): nothing to do for them
    ['hpmax change'] = true, ['lose experience'] = true, ['moonp change'] = true,
}
local handlers = {} -- event name -> list of { id, fn }
local handler_names = {} -- id -> event name
local next_id = 0
local noted = {}

-- Events from VanaCore's that can change or block what they're about, each from the event table VanaCore raises: a
-- handler returning true blocks it, one returning a string changes it to that (the handlers after see it so).
--   'incoming chunk', 'outgoing chunk' (id, original, modified, injected, blocked): each packet the game gets or sends,
--     its 4-byte header first, as it came and as it is now
--   'incoming text' (original, modified, original_mode, modified_mode, blocked): each line coming into the chat log
--   'outgoing text' (original, modified, blocked): each line going to the game that no command took
-- VanaCore's event is listened for once an addon listens for one of these (until then they go by without calling in).
local CHANGING = {
    ['incoming chunk'] = { event = 'packet_in', field = 'data_modified',
                           args = function (e) return e.id, e.data, e.data_modified, e.injected, e.blocked end },
    ['outgoing chunk'] = { event = 'packet_out', field = 'data_modified',
                           args = function (e) return e.id, e.data, e.data_modified, e.injected, e.blocked end },
    ['incoming text'] = { event = 'text_in', field = 'message_modified',
                          args = function (e)
                              -- Windower's modes are the chat mode alone; e.mode (Ashita's) has the line's flags above it
                              return e.message, e.message_modified, bit.band(e.mode, 0xFF), bit.band(e.mode_modified, 0xFF),
                                     e.blocked
                          end },
    ['outgoing text'] = { event = 'text_out', field = 'message_modified',
                          args = function (e) return e.message, e.message_modified, e.blocked end },
}
local heard = {}

local function raise_changing(name, e)
    local list, how = handlers[name], CHANGING[name]
    if list == nil then
        return false
    end
    for _, handler in ipairs({ unpack(list) }) do
        local finished, result = vana.tasks.spawn(handler.fn, how.args(e))
        if finished then
            if result == true then
                e.blocked = true
            elseif type(result) == 'string' then
                e[how.field] = result
            end
        end
    end
    return e.blocked == true
end

-- 'keyboard' (dik, pressed, flags, blocked): each key's press and release, its DirectInput code; a handler returning
-- true keeps it from the game. From VanaCore's 'key' event (the window message), listened for once an addon listens.
-- The keyboard event's flags, the modifiers held as the key came: 1 Shift, 2 Alt, 4 Ctrl (Trust's Keyboard.Flags: Shift,
-- Command, Control), 8 Win, 16 Apps, and 32 while the chat line is open: Trust's command list, shown as a Trust command
-- is typed, asks "Ctrl + Up" and takes it as flags 36. (Win and Apps sit between, the two other modifiers Windower's
-- binds have, @ and #.)
local key_flags
do
    local ffi = require('ffi')
    pcall(ffi.cdef, 'short __stdcall GetKeyState(int key);')
    local held = function (vk)
        return bit.band(ffi.C.GetKeyState(vk), 0x8000) ~= 0
    end
    key_flags = function ()
        local ok, flags = pcall(function ()
            return (held(0x10) and 1 or 0) + (held(0x12) and 2 or 0) + (held(0x11) and 4 or 0) +
                ((held(0x5B) or held(0x5C)) and 8 or 0) + (held(0x5D) and 16 or 0) +
                (game.world().chat_open and 32 or 0)
        end)
        return ok and flags or 0
    end
end

local function hear_keyboard()
    vana.events.on('key', function (wparam, lparam, blocked)
        local list = handlers['keyboard']
        if list == nil then
            return false
        end
        local dik = bit.band(bit.rshift(lparam, 16), 0x7F) + (bit.band(lparam, 0x1000000) ~= 0 and 0x80 or 0)
        local pressed = bit.band(lparam, 0x80000000) == 0
        local flags = key_flags()
        local taken = false
        for _, handler in ipairs({ unpack(list) }) do
            local finished, result = vana.tasks.spawn(handler.fn, dik, pressed, flags, blocked or taken)
            if finished and result == true then
                taken = true
            end
        end
        return taken
    end, 'windower keyboard')
end

local hear_mouse -- below, where raise is: listens for VanaCore's 'mouse'
local hear_actions -- and the incoming packets 'action' and 'action message' come from
local hear_items -- and the item packets 'add item' and 'remove item' come from
local hear_invites -- and the party request packet 'party invite' comes from
local hear_chat -- and the chat packet 'chat message' comes from
local hear_packets -- and the packets 'examined', 'emote', 'gain experience', 'mpmax change' and the levels come from
local PACKET_EVENTS = { ['examined'] = true, ['emote'] = true, ['gain experience'] = true, ['mpmax change'] = true,
                        ['level up'] = true, ['level down'] = true }

local function hear(name)
    if name == 'keyboard' and not heard[name] then
        heard[name] = true
        hear_keyboard()
        return
    end
    if (name == 'action' or name == 'action message') and not heard.actions then
        heard.actions = true
        hear_actions()
        return
    end
    if (name == 'add item' or name == 'remove item') and not heard.items then
        heard.items = true
        hear_items()
        return
    end
    if name == 'party invite' and not heard[name] then
        heard[name] = true
        hear_invites()
        return
    end
    if name == 'chat message' and not heard[name] then
        heard[name] = true
        hear_chat()
        return
    end
    if PACKET_EVENTS[name] and not heard.packets then
        heard.packets = true
        hear_packets()
        return
    end
    if name == 'mouse' and not heard[name] then
        heard[name] = true
        hear_mouse()
        return
    end
    local how = CHANGING[name]
    if how ~= nil and not heard[name] then
        heard[name] = true
        vana.events.on(how.event, function (e) return raise_changing(name, e) end, 'windower ' .. name)
    end
end

-- True once the addon has a mouse handler of its own (not the texts and images libraries' dragging): its windows take
-- clicks, so its primitives keep a press from the game (block_mouse, below with them).
local function own_mouse()
    for _, handler in ipairs(handlers['mouse'] or {}) do
        if not handler.drags then
            return true
        end
    end
    return false
end
local refresh_prims -- below: sets each primitive's block_mouse again

-- windower.register_event(name, ..., fn): fn for each named event. Returns the ids.
function windower.register_event(...)
    local count = select('#', ...)
    local fn = select(count, ...)
    assert(type(fn) == 'function', 'windower.register_event: the last argument must be a function')
    local ids = {}
    for i = 1, count - 1 do
        local name = tostring((select(i, ...))):lower()
        next_id = next_id + 1
        handlers[name] = handlers[name] or {}
        -- the texts and images libraries' own mouse handler (it drags their boxes): a plain left press doesn't reach it
        local source = name == 'mouse' and getinfo(fn, 'S').source:lower() or ''
        local drags = source:find('[\\/]libs[\\/]texts%.lua$') ~= nil or source:find('[\\/]libs[\\/]images%.lua$') ~= nil
        table.insert(handlers[name], { id = next_id, fn = fn, drags = drags })
        if name == 'mouse' and not drags and refresh_prims ~= nil then
            refresh_prims()
        end
        handler_names[next_id] = name
        ids[#ids + 1] = next_id
        hear(name)
        if not RAISED[name] and not noted[name] then
            noted[name] = true
            vana.log(("listens for Windower's '%s' event, which VanaCore doesn't raise yet"):format(name))
        end
    end
    return unpack(ids)
end

-- Windower's raw_register_event is register_event without the addon's wrapper around it.
windower.raw_register_event = windower.register_event

function windower.unregister_event(...)
    for i = 1, select('#', ...) do
        local id = select(i, ...)
        local name = handler_names[id]
        if name ~= nil then
            for position, handler in ipairs(handlers[name]) do
                if handler.id == id then
                    table.remove(handlers[name], position)
                    break
                end
            end
            handler_names[id] = nil
        end
    end
end

-- Runs each handler for `name`; handlers can coroutine.sleep, as in Windower. Returns true if one
-- returned true (for commands: handled).
local function raise(name, ...)
    local list = handlers[name]
    if list == nil then
        return false
    end
    local handled = false
    for _, handler in ipairs({ unpack(list) }) do
        local finished, result = vana.tasks.spawn(handler.fn, ...)
        if finished and result == true then
            handled = true
        end
    end
    return handled
end

-- The derived events, and what they compare frame to frame: the player's numbers from vana.game.self (no tables,
-- as this runs every frame in every Windower addon), in `was`. Compared only while a handler listens for one of
-- them; until then (and on the frame one starts listening) they're only read.
local DERIVED = { 'login', 'logout', 'zone change', 'job change', 'target change', 'status change', 'hp change',
                  'mp change', 'tp change', 'hpp change', 'mpp change' }
local was = { known = false }

local function derived_listened()
    for i = 1, #DERIVED do
        local list = handlers[DERIVED[i]]
        if list ~= nil and #list > 0 then
            return true
        end
    end
    return false
end

-- The player's name (for login and logout), read only when that changes
local function my_name()
    local party, me = party_and_me()
    return me ~= nil and party.members[1].name or nil
end

-- Raises login/logout, zone, job, target, status and vitals changes Windower would.
local function poll()
    if not derived_listened() then
        was.known = false
        return
    end
    -- Between zones the game reads no player at all, which is not a logout: on Windower a zone change raises 'zone
    -- change' and nothing else, and its logout is the character leaving play. Hold everything (the zone included, so
    -- the new one is compared against the old) until the player is back, or addons tear down and set themselves up
    -- again at every zone line: GearSwap reloads the character's file at 'login', running its file_unload.
    if game.zoning() then
        return
    end
    local id, zone, main_job, main_job_level, sub_job, sub_job_level, status, target, hp, mp, tp, hpp, mpp = game.self()
    -- logged in once the job is read; through the zoning moments it reads none
    local logged_in = id ~= nil and (main_job ~= 0 or was.logged_in == true)
    -- The party slot comes back before its numbers do: for a frame or two after a zone line the job, HP, MP and TP
    -- all read 0, which is no job change to none and no death. Hold until the job is read: a 'job change' reloads
    -- React (its handler runs lua r react), and an hp change to 0 is the character dying to anything watching it.
    if logged_in and main_job == 0 then
        return
    end
    -- The player's entity goes a moment before the zone-out packet is in (the zoning above), so a gap of under a
    -- second isn't a logout yet: it's the start of one, or of a zone change (as gameevents.cpp's kLogoutAfter).
    if was.known and was.logged_in == true and not logged_in then
        was.gone_since = was.gone_since or os.clock()
        if os.clock() - was.gone_since < 1 then
            return
        end
    else
        was.gone_since = nil
    end
    if not was.known then
        was.known, was.logged_in, was.id = true, logged_in, id
        was.name = logged_in and my_name() or nil
        if login_missed and logged_in then
            raise('login', was.name)
        end
        login_missed = false -- not in yet (zoning): the login comes as any does
    elseif logged_in ~= was.logged_in or (logged_in and id ~= was.id) then
        local before = was.name
        was.logged_in, was.id = logged_in, id
        was.name = logged_in and my_name() or nil
        if logged_in then
            raise('login', was.name)
        else
            raise('logout', before)
        end
    elseif logged_in then
        if zone ~= was.zone then
            raise('zone change', zone, was.zone)
        end
        if main_job ~= was.main_job or sub_job ~= was.sub_job or main_job_level ~= was.main_job_level
            or sub_job_level ~= was.sub_job_level then
            raise('job change', main_job, main_job_level, sub_job, sub_job_level)
        end
        if target ~= was.target then
            raise('target change', target)
        end
        if status ~= was.status then
            raise('status change', status, was.status)
        end
        if hp ~= was.hp then raise('hp change', hp, was.hp) end
        if mp ~= was.mp then raise('mp change', mp, was.mp) end
        if tp ~= was.tp then raise('tp change', tp, was.tp) end
        if hpp ~= was.hpp then raise('hpp change', hpp, was.hpp) end
        if mpp ~= was.mpp then raise('mpp change', mpp, was.mpp) end
    end
    if logged_in then
        was.zone, was.main_job, was.main_job_level, was.sub_job, was.sub_job_level = zone, main_job, main_job_level, sub_job,
            sub_job_level
        was.status, was.target, was.hp, was.mp, was.tp, was.hpp, was.mpp = status, target, hp, mp, tp, hpp, mpp
    end
end

vana.events.on('load', function ()
    raise('load')
    login_hidden = false -- (login_missed above)
end)

vana.events.on('unload', function ()
    raise('unload') -- VanaCore removes the addon's text objects after this
end)

-- Windower addons work in the game's own pixels, its frame's (back buffer's), as on Windower: get_windower_settings'
-- x_res and y_res, where their text and shapes are placed and sized and where the mouse comes. VanaCore's interface,
-- which draws them, is the frame's drawn size, other than the game's when the window or the renderer's output is (the
-- game at 2560x1600 in a 2560x1575 window): what they place is scaled to it, and the mouse back. An addon that draws on
-- the game's frame itself (Chronicle, through its DLL) then finds the mouse where it drew; in the interface's pixels
-- it was 1.6% too high.
local frame = { ui_w = 0, ui_h = 0, w = 0, h = 0, sx = 1, sy = 1 }
local rescale_objects -- below, with the text and primitives: each placed again for a new scale

-- The sizes read again; true when the scale changed
local function read_frame()
    local ui_w, ui_h, w, h = vana.ui.screen()
    ui_w, ui_h, w, h = ui_w or 0, ui_h or 0, w or 0, h or 0
    if ui_w == frame.ui_w and ui_h == frame.ui_h and w == frame.w and h == frame.h then
        return false
    end
    frame.ui_w, frame.ui_h, frame.w, frame.h = ui_w, ui_h, w, h
    local sx, sy = 1, 1
    if ui_w > 0 and ui_h > 0 and w > 0 and h > 0 then
        sx, sy = ui_w / w, ui_h / h
    end
    local changed = sx ~= frame.sx or sy ~= frame.sy
    frame.sx, frame.sy = sx, sy
    return changed
end
-- The sizes read again, and what's placed in them scaled anew when the scale changed
local function refresh_frame()
    if read_frame() and rescale_objects ~= nil then
        rescale_objects()
    end
end
read_frame()

-- A place or size across and down in the game's pixels to the interface's (unrounded: at the same size what was drawn
-- is drawn to the pixel as before), and the mouse's place back
local function ux(x)
    return x * frame.sx
end
local function uy(y)
    return y * frame.sy
end
local function to_game(x, y)
    return math.floor(x / frame.sx + 0.5), math.floor(y / frame.sy + 0.5)
end

-- The mouse over the game window: (type, x, y, delta, blocked), type the window message - 0x200
-- (0 move, 1 left down, 2 left up, 10 wheel, ...), x and y in the game's pixels. A handler returning true keeps it from
-- the game (texts and images drag this way). A left press (or double click) reaches Windower addons only with
-- Shift held, as it reaches Windower plugins: their boxes move with Shift + left drag, and a plain
-- click stays the game's. The wheel in notches, as Windower hands it them.
-- Listened for once an addon registers 'mouse' (VanaCore calls into an addon for the mouse only while it listens).
hear_mouse = function ()
    vana.events.on('mouse', function (type, x, y, delta, blocked, modifiers)
        x, y = to_game(x, y)
        -- a plain left press (no Shift) goes to the addon's own handlers (its buttons and windows: TrustSupport), not
        -- to the texts and images libraries' dragging, so a click on a text box stays the game's
        if (type == 1 or type == 3) and bit.band(modifiers or 0, 1) == 0 then
            local taken = false
            for _, handler in ipairs({ unpack(handlers['mouse'] or {}) }) do
                if not handler.drags then
                    local finished, result = vana.tasks.spawn(handler.fn, type, x, y, 0, blocked)
                    taken = taken or (finished and result == true)
                end
            end
            return taken
        end
        local notches = delta >= 0 and math.floor(delta / 120) or -math.floor(-delta / 120)
        return raise('mouse', type, x, y, notches, blocked)
    end, 'windower mouse')
end

-- 'action' (the table windower.packets.parse_action makes) from each incoming 0x28, and 'action message' (actor_id,
-- target_id, actor_index, target_index, message_id, param_1, param_2, param_3) from each 0x29: the packet as the game
-- gets it, after the addon's 'incoming chunk' handlers, and not when one blocked it. Neither can change or block it.
-- Listened for once an addon registers one of them.
hear_actions = function ()
    local byte = string.byte
    local function u16(data, at)
        local a, b = byte(data, at + 1, at + 2)
        return (a or 0) + (b or 0) * 0x100
    end
    local function u32(data, at)
        return u16(data, at) + u16(data, at + 2) * 0x10000
    end
    vana.events.on('packet_in', function (e)
        if e.blocked or (e.id ~= 0x028 and e.id ~= 0x029) then
            return false
        end
        local data = e.data_modified or e.data
        if e.id == 0x028 then
            local list = handlers['action']
            if list ~= nil and #list > 0 then
                local act = windower.packets.parse_action(data)
                if act ~= nil then
                    raise('action', act)
                end
            end
        elseif #data >= 0x1C then
            raise('action message', u32(data, 0x04), u32(data, 0x08), u16(data, 0x14), u16(data, 0x16), u16(data, 0x18),
                  u32(data, 0x0C), u32(data, 0x10), 0)
        end
        return false
    end, 'windower actions')
end

-- 'party invite' (sender, sender_id): each party or alliance invite, from the server's 0x0DC (the inviter's id at 0x04,
-- the name at 0x0C) as the game gets it, after the addon's 'incoming chunk' handlers, and not when one blocked it.
-- Listened for once an addon registers it.
hear_invites = function ()
    local byte = string.byte
    vana.events.on('packet_in', function (e)
        if e.blocked or e.id ~= 0x0DC then
            return false
        end
        local data = e.data_modified or e.data
        if #data >= 0x0C then
            local a, b, c, d = byte(data, 0x05, 0x08)
            local sender = data:sub(0x0D, 0x1C):match('^[^%z]*')
            raise('party invite', sender, a + b * 0x100 + c * 0x10000 + d * 0x1000000)
        end
        return false
    end, 'windower invites')
end

-- 'chat message' (message, sender, mode, gm): what a player says, shouts, tells or says to the party or a linkshell,
-- from the server's chat packet (0x017: the mode at +4, the GM flag at +5, the sender's name from +8, the message from
-- +0x17), as the game gets it and not when an 'incoming chunk' handler blocked it. The message is as the server sent
-- it (Shift-JIS, auto-translate codes and all). Listened for once an addon registers it.
hear_chat = function ()
    local byte = string.byte
    vana.events.on('packet_in', function (e)
        if e.blocked or e.id ~= 0x017 then
            return false
        end
        local data = e.data_modified or e.data
        if #data > 0x17 then
            local sender = data:sub(0x09, 0x17):match('^[^%z]*')
            local message = data:sub(0x18):match('^[^%z]*')
            raise('chat message', message, sender, byte(data, 0x05), bit.band(byte(data, 0x06), 1) ~= 0)
        end
        return false
    end, 'windower chat')
end

-- The events Windower raises straight from one of the server's packets, each as its LuaCore.dll does:
-- 'examined' (name, index): another player examining this one (0x009 with message 0x59: the name at +0x15, the
--   examiner's index at +0x08).
-- 'gain experience' (amount, chain_number, limit): every 0x02D (its two parameters, and whether the byte at +0x0D is 1).
-- 'emote' (emote_id, sender_id, target_id, motion): 0x05A (the emote at +0x10, who at +0x04, at whom at +0x08, motion
--   only from bit 1 of +0x16).
-- 'mpmax change' (new, old), 'level up' (level) and 'level down' (level): from the player's numbers packet (0x061: max MP
--   at +0x08, the main job and its level at +0x0C and +0x0D) against the one before it; a level differing on another job
--   is a job change, not a level.
-- As the game gets the packet, and not when an 'incoming chunk' handler blocked it. Listened for once an addon
-- registers one of them.
hear_packets = function ()
    local byte = string.byte
    local function u16(data, at)
        local a, b = byte(data, at + 1, at + 2)
        return (a or 0) + (b or 0) * 0x100
    end
    local function u32(data, at)
        return u16(data, at) + u16(data, at + 2) * 0x10000
    end
    local max_mp, job, level -- as the last 0x061 had them (the game's own to start with)
    local stats = game.player()
    if stats ~= nil and (stats.main_job or 0) ~= 0 then
        max_mp, job, level = stats.mp_max, stats.main_job, stats.main_job_level
    end
    vana.events.on('packet_in', function (e)
        local id = e.id
        if e.blocked or (id ~= 0x009 and id ~= 0x02D and id ~= 0x05A and id ~= 0x061) then
            return false
        end
        local data = e.data_modified or e.data
        if id == 0x009 then
            if #data > 0x15 and byte(data, 0x0B) == 0x59 then
                raise('examined', data:sub(0x16):match('^[^%z]*'), u16(data, 0x08))
            end
        elseif id == 0x02D then
            if #data >= 0x18 then
                raise('gain experience', u32(data, 0x10), u32(data, 0x14), byte(data, 0x0E) == 1)
            end
        elseif id == 0x05A then
            if #data >= 0x17 then
                raise('emote', u16(data, 0x10), u32(data, 0x04), u32(data, 0x08), bit.band(byte(data, 0x17), 2) ~= 0)
            end
        elseif #data >= 0x10 then
            local new_max, new_job, new_level = u32(data, 0x08), byte(data, 0x0D), byte(data, 0x0E)
            if max_mp ~= nil and new_max ~= max_mp then
                raise('mpmax change', new_max, max_mp)
            end
            if job ~= nil and level ~= nil and new_job == job and new_level ~= level then
                raise(new_level > level and 'level up' or 'level down', new_level)
            end
            max_mp, job, level = new_max, new_job, new_level
        end
        return false
    end, 'windower packet events')
end

-- 'add item' and 'remove item' (bag, index, id, count): an item put in an empty slot of one of the player's bags, and one
-- gone from its slot, from the server's item packets as the game gets them (0x01F and 0x020 set a slot, 0x01E its count;
-- 0 empties it): the slot as the game has it, before the packet, against the packet. An item replaced by another in its
-- slot is a remove and an add; a count changing on the same item is neither. The gil (the inventory's slot 0) isn't an
-- item. A slot set twice before the game has taken in the first (one buffer of packets) is compared with the first.
-- Listened for once an addon registers one of them.
hear_items = function ()
    local byte = string.byte
    local function u16(data, at)
        local a, b = byte(data, at + 1, at + 2)
        return (a or 0) + (b or 0) * 0x100
    end
    local function u32(data, at)
        return u16(data, at) + u16(data, at + 2) * 0x10000
    end
    local pending = {} -- bag * 256 + index -> { id, count } a packet set this frame
    vana.events.on('present', function ()
        if next(pending) ~= nil then
            pending = {}
        end
    end, 'windower items')
    vana.events.on('packet_in', function (e)
        local id = e.id
        if e.blocked or (id ~= 0x01E and id ~= 0x01F and id ~= 0x020) then
            return false
        end
        local data = e.data_modified or e.data
        local count, item, bag, index
        if id == 0x01E and #data >= 0x0A then
            count, bag, index = u32(data, 0x04), byte(data, 0x09), byte(data, 0x0A)
        elseif id == 0x01F and #data >= 0x0C then
            count, item, bag, index = u32(data, 0x04), u16(data, 0x08), byte(data, 0x0B), byte(data, 0x0C)
        elseif id == 0x020 and #data >= 0x10 then
            count, item, bag, index = u32(data, 0x04), u16(data, 0x0C), byte(data, 0x0F), byte(data, 0x10)
        else
            return false
        end
        if index == 0 or BAGS[bag] == nil then
            return false
        end
        local key = bag * 256 + index
        local was = pending[key]
        if was == nil then
            local container = game.container(bag)
            local entry = container and container[index]
            was = { entry and entry.id or 0, entry and entry.count or 0 }
        end
        if item == nil then
            item = was[1] -- 0x01E keeps the slot's item
        end
        if count == 0 then
            item = 0
        end
        pending[key] = { item, count }
        if was[1] ~= 0 and was[1] ~= item then
            raise('remove item', bag, index, was[1], was[2])
        end
        if item ~= 0 and item ~= was[1] then
            raise('add item', bag, index, item, count)
        end
        return false
    end, 'windower items')
end

-- 'gain buff' and 'lose buff' (buff id), each time one more or one fewer of a buff is on the player (the game's list, as
-- get_player's buffs); 'time change', 'day change', 'moon change' (phase) and 'weather change' (new, old) from the clock
-- and weather get_info has. Compared frame to frame only while one is listened for; nothing is raised on the frame it
-- starts, or across a login.
local world_was = {}

local function listened(name)
    local list = handlers[name]
    return list ~= nil and #list > 0
end

local function poll_world()
    if listened('gain buff') or listened('lose buff') then
        local player = logged_in() and game.player() or nil
        if player == nil then
            world_was.buffs = nil
        else
            local now = {}
            for _, id in ipairs(player.buffs or {}) do
                if id >= 0 and id ~= 255 then
                    now[id] = (now[id] or 0) + 1
                end
            end
            local before = world_was.buffs
            if before ~= nil then
                for id, count in pairs(now) do
                    for _ = (before[id] or 0) + 1, count do raise('gain buff', id) end
                end
                for id, count in pairs(before) do
                    for _ = (now[id] or 0) + 1, count do raise('lose buff', id) end
                end
            end
            world_was.buffs = now
        end
    else
        world_was.buffs = nil
    end
    if listened('time change') or listened('day change') or listened('moon change') or listened('weather change') then
        local time, day, _, phase, weather = world()
        if world_was.time ~= nil then
            if time ~= world_was.time then raise('time change', time, world_was.time) end
            if day ~= world_was.day then raise('day change', day, world_was.day) end
            if phase ~= world_was.phase then raise('moon change', phase, world_was.phase) end
            if weather ~= world_was.weather then raise('weather change', weather, world_was.weather) end
        end
        world_was.time, world_was.day, world_was.phase, world_was.weather = time, day, phase, weather
    else
        world_was.time = nil
    end
end

-- 'gain focus' and 'lose focus': the game's window becoming the one in front, and no longer being it. Looked at only
-- while a handler listens for one of them.
local focus_was = nil
local function poll_focus()
    local gain, lose = handlers['gain focus'], handlers['lose focus']
    if (gain == nil or #gain == 0) and (lose == nil or #lose == 0) then
        focus_was = nil
        return
    end
    local focused = vana.system.focused() == true
    if focus_was ~= nil and focused ~= focus_was then
        raise(focused and 'gain focus' or 'lose focus')
    end
    focus_was = focused
end

-- 'linkshell change' (new, old): the equipped linkshell's name changing ('' with none on). Looked at once a second,
-- while logged in and a handler listens.
local linkshell_was, linkshell_at = nil, -1
local function poll_linkshell()
    local list = handlers['linkshell change']
    if list == nil or #list == 0 then
        linkshell_was = nil
        return
    end
    local now = vana.time.clock()
    if now - linkshell_at < 1 then
        return
    end
    linkshell_at = now
    if game.zoning() or not logged_in() then
        return
    end
    local linkshell = game.linkshell(1)
    local name = linkshell ~= nil and linkshell.name or ''
    if linkshell_was ~= nil and name ~= linkshell_was then
        raise('linkshell change', name, linkshell_was)
    end
    linkshell_was = name
end

vana.events.on('present', function ()
    refresh_frame()
    poll()
    poll_world()
    poll_focus()
    poll_linkshell()
    raise('prerender')
    raise('postrender')
end)

-- Splits a console command into arguments: spaces separate them, quotes keep them together.
local function arguments(text)
    local args = {}
    local at = 1
    while at <= #text do
        local c = text:sub(at, at)
        if c:match('%s') then
            at = at + 1
        elseif c == '"' or c == "'" then
            local close = text:find(c, at + 1, true) or (#text + 1)
            args[#args + 1] = text:sub(at + 1, close - 1)
            at = close + 1
        else
            local stop = text:find('%s', at) or (#text + 1)
            args[#args + 1] = text:sub(at, stop - 1)
            at = stop
        end
    end
    return args
end

-- The names an addon answers to: _addon.command, _addon.commands and its name.
local function answers_to(command)
    command = command:lower()
    if _addon.command and tostring(_addon.command):lower() == command then
        return true
    end
    if type(_addon.commands) == 'table' then
        for _, name in ipairs(_addon.commands) do
            if tostring(name):lower() == command then
                return true
            end
        end
    end
    return _addon.name ~= nil and tostring(_addon.name):lower() == command
end

-- "//dp gun" (or "//lua command dp gun") runs the addon's 'addon command' event with "gun".
vana.events.on('command', function (e)
    local text = e.command:match('^%s*//(.*)$')
    if text == nil then
        return
    end
    local args = arguments(text)
    if #args == 0 then
        return
    end
    if (args[1]:lower() == 'lua' and (args[2] == 'c' or args[2] == 'command') and args[3]) then
        table.remove(args, 1)
        table.remove(args, 1)
    end
    -- "//lua invoke <addon> <function> [args]" (lua i): calls the addon's global function with the arguments as strings, as
    -- Windower does (GearSwap's login runs "lua i gearswap refresh_user_env"); a name that isn't a function is a command
    local verb = args[2] ~= nil and args[2]:lower() or ''
    if args[1]:lower() == 'lua' and (verb == 'i' or verb == 'invoke') and args[3] and answers_to(args[3]) then
        table.remove(args, 1)
        table.remove(args, 1)
        table.remove(args, 1)
        local fn = args[1] ~= nil and _G[args[1]] or nil
        if type(fn) == 'function' then
            table.remove(args, 1)
            vana.tasks.spawn(fn, unpack(args))
        elseif args[1] ~= nil then
            raise('addon command', unpack(args))
        end
        e.blocked = true
        return
    end
    if answers_to(args[1]) then
        table.remove(args, 1)
        raise('addon command', unpack(args))
        e.blocked = true
    end
end)

-- A // command no addon or plugin took: 'unhandled command' (command, args...), and with a handler for it it's taken (no
-- "Unknown command": shortcuts makes //cure3 <t> work this way).
vana.events.on('unhandled', function (e)
    if not listened('unhandled command') then
        return false
    end
    local args = arguments(e.command)
    if #args == 0 then
        return false
    end
    raise('unhandled command', unpack(args))
    return true
end)

-------------------------------------------------------------------------------
-- Chat and commands
-------------------------------------------------------------------------------

function windower.add_to_chat(mode, text)
    vana.chat.write(tostring(text), tonumber(mode) or 1)
end

-- A Windower console command: "input /echo hi", "wait 2", "lua load x", or another addon's
-- command. Several can be separated by semicolons. The text after "input" goes to the game as it was given, its trailing
-- spaces too: Shortcuts sends '/mo "Ixion" ' (a mount has no target) and lets through only that exact line when it comes
-- back as outgoing text, so a trimmed one was blocked and sent again, and no mount or menu pick ever reached the game.
-- An input line is the addon's, handed to the game (vana.chat.run's from_addon): an alias whose command runs its own
-- trigger doesn't run again for it (Send's input /dismount for alias dismount all /dismount, as in Windower, where an
-- alias is a console command and /dismount the game's).
function windower.send_command(command)
    local delay = 0
    for whole in (tostring(command) .. ';'):gmatch('(.-);') do
        whole = whole:match('^%s*@?%s*(.-)$')
        local part = whole:match('^(.-)%s*$')
        local wait = part:match('^wait%s+([%d.]+)$')
        if wait ~= nil then
            delay = delay + tonumber(wait)
        elseif part ~= '' then
            local line
            local input = part:match('^input%s') and whole:match('^input%s+(.+)$')
            if input ~= nil then
                line = input
            else
                local action, name = part:match('^lua%s+(%a+)%s+(%S+)$')
                local invoked, rest = part:match('^lua%s+i%a*%s+(%S+)%s*(.*)$')
                if invoked ~= nil then
                    line = '//lua invoke ' .. invoked .. (rest ~= '' and ' ' .. rest or '') -- lua invoke <addon> <function>
                elseif action == 'load' or action == 'l' then
                    line = '/addon load ' .. name
                elseif action == 'unload' or action == 'u' then
                    line = '/addon unload ' .. name
                elseif action == 'reload' or action == 'r' then
                    line = '/addon reload ' .. name
                else
                    line = '//' .. part
                end
            end
            local from_addon = input ~= nil
            if delay > 0 then
                vana.tasks.once(delay, function () vana.chat.run(line, 1, from_addon) end)
            else
                vana.chat.run(line, 1, from_addon)
            end
        end
    end
end

-- The chat line: its text as the game keeps it (Shift-JIS), read and set (Trust's command list puts '// trust ...' in it,
-- and its autocomplete reads what's typed). paste: the clipboard's text after what's in it.
windower.chat = partial('windower.chat', {
    input = function (text)
        vana.chat.run(tostring(text), 1, true)
    end,
    is_open = function () return game.world().chat_open end,
    get_input = function () return (vana.chat.input()) end,
    set_input = function (text) vana.chat.set_input(tostring(text or '')) end,
    add_to_input = function (text) vana.chat.set_input(vana.chat.input() .. tostring(text or '')) end,
    paste = function () vana.chat.set_input(vana.chat.input() .. vana.system.clipboard()) end,
})

-- IPC: a message for this addon in the other VanaCore instances on the PC (multiboxing), where it comes as 'ipc message'
-- (message). Not to this instance itself, as in Windower. Up to 8000 bytes.
function windower.send_ipc_message(message)
    vana.ipc.send(tostring(message))
end

vana.events.on('ipc', function (e)
    raise('ipc message', e.message)
end)

-- Windower's debug output (shown only when its debug mode is on): nothing here.
function windower.debug()
end

-- Windower's console window: its text goes to VanaCore's log, and it is never shown.
windower.console = partial('windower.console', {
    write = function (text) vana.log(tostring(text)) end,
    visible = function () return false end,
    clear = function () end,
    open = function () end,
    close = function () end,
    set_position = function () end,
})

-- Windower's regex (PCRE) as VanaCore's (std::regex, ECMAScript): replace(text, pattern, with) and split(text, pattern).
windower.regex = partial('windower.regex', {
    match = vana.ashita.regex.search,
    replace = vana.ashita.regex.replace,
    split = vana.ashita.regex.split,
})

-- Opens a file as Windows does (a program with its arguments, a document in its editor).
function windower.execute(file, arguments)
    return vana.ashita.execute(tostring(file), arguments and tostring(arguments) or '')
end

-- Windower's %variables% in a command aren't expanded: the text as it is.
function windower.format_variables(text)
    return text
end

-- The chat filters aren't reachable from Lua yet (none filtered), nor is taking the focus (the game keeps it).
function windower.get_chat_filters()
    return {}
end

-- take_focus(): this game's window brought to the front, as Windower's does (switch_focus).
function windower.take_focus()
    for _, client in ipairs(vana.clients.list()) do
        if client.self then
            vana.clients.front(client.pid)
            return
        end
    end
end

-- get_item_display(): the item the game is showing a description for, as Windower's table: its `id`, and `bag` and
-- `index` when it's one of the player's own, with `signature` and `augment` where it has them; nil when no
-- description is up. Read from the description window's own object, which the game keeps in one global (the window's
-- draw loads it right before it prints the name): +0x14 says something is shown, +0x24 the id, +0x26 the index
-- (0 for an item that isn't the player's) and +0x340 its bag, +0x2C the signature and +0x1B8 the augment, both
-- strings that stop at a NUL, as Windower reads them.
function windower.get_item_display()
    local at = game_place('item_display', '66 8B 56 20 8D 4E 2C 51 8B 0D', 10)
    if at == 0 then
        return nil
    end
    local memory = vana.memory
    local window = memory.read_uint32(at)
    if window == 0 or memory.read_uint32(window + 0x14) == 0 then
        return nil
    end
    local shown = { id = memory.read_uint16(window + 0x24) }
    local index = memory.read_uint8(window + 0x26)
    if index ~= 0 then
        shown.bag = memory.read_uint8(window + 0x340)
        shown.index = index
    end
    local signature = memory.read_string(window + 0x2C, 16)
    if signature ~= '' then
        shown.signature = signature
    end
    local augment = memory.read_string(window + 0x1B8, 24)
    if augment ~= '' then
        shown.augment = augment
    end
    return shown
end

-- get_camera(): the scene's camera this frame, as Windower's has it: `matrix` the view matrix and `projection_matrix`
-- the projection, each four rows of four (1-indexed), `matrix_inverse` the view's inverse (the camera's place and
-- turn in the world), `x`, `y`, `z` where the camera is (as get_mob_by_* has positions: z the height), the
-- `orientation_*` quaternion of the way it faces, `aspect`, `fov_v` and `fov_h` (radians), and `valid`. The matrices
-- are the game's own, in Direct3D's order and axes (the height is the second one), so an addon multiplying a world
-- point through them gets what the game draws. `valid` is false at the title screen and while a zone loads, with the
-- matrices left as the identity.
local function identity_rows()
    return { {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1} }
end

function windower.get_camera()
    local camera = vana.world.camera()
    if camera == nil then
        return { matrix = identity_rows(), matrix_inverse = identity_rows(), projection_matrix = identity_rows(),
                 x = 0, y = 0, z = 0, orientation_x = 0, orientation_y = 0, orientation_z = 0, orientation_w = 1,
                 aspect = 1, fov_v = 0, fov_h = 0, valid = false }
    end
    local view, projection, eye, viewport = camera.view, camera.projection, camera.eye, camera.viewport
    local rows, inverse = {}, {}
    for r = 1, 4 do
        rows[r] = { view[(r - 1) * 4 + 1], view[(r - 1) * 4 + 2], view[(r - 1) * 4 + 3], view[(r - 1) * 4 + 4] }
        -- the view turns the world into the camera's axes: its inverse is that turn transposed, with the camera's own
        -- place (the game's draw axes) along the bottom row
        inverse[r] = { 0, 0, 0, r == 4 and 1 or 0 }
    end
    for r = 1, 3 do
        for c = 1, 3 do
            inverse[r][c] = view[(c - 1) * 4 + r]
        end
    end
    inverse[4][1], inverse[4][2], inverse[4][3] = eye[1], eye[3], eye[2]
    local proj = {}
    for r = 1, 4 do
        proj[r] = { projection[(r - 1) * 4 + 1], projection[(r - 1) * 4 + 2], projection[(r - 1) * 4 + 3],
                    projection[(r - 1) * 4 + 4] }
    end
    -- the quaternion of the camera's turn, from the inverse's 3x3 (the camera's axes in the world)
    local qw, qx, qy, qz = 1, 0, 0, 0
    local trace = inverse[1][1] + inverse[2][2] + inverse[3][3]
    if trace > 0 then
        local s = math.sqrt(trace + 1) * 2
        qw, qx, qy, qz = s / 4, (inverse[2][3] - inverse[3][2]) / s, (inverse[3][1] - inverse[1][3]) / s,
                         (inverse[1][2] - inverse[2][1]) / s
    else
        local big = (inverse[1][1] > inverse[2][2] and inverse[1][1] > inverse[3][3]) and 1
                    or (inverse[2][2] > inverse[3][3] and 2 or 3)
        local a, b = big % 3 + 1, (big + 1) % 3 + 1
        local s = math.sqrt(math.max(0, 1 + inverse[big][big] - inverse[a][a] - inverse[b][b])) * 2
        local q = { 0, 0, 0 }
        q[big], q[a], q[b] = s / 4, (inverse[a][big] + inverse[big][a]) / s, (inverse[big][b] + inverse[b][big]) / s
        qw = (inverse[a][b] - inverse[b][a]) / s
        qx, qy, qz = q[1], q[2], q[3]
    end
    -- the projection's own shape, not the target's: the game doesn't draw the world at the window's aspect (on a 3440x1440
    -- screen the projection's is 1.60, the window's 2.39), and this has to agree with fov_h and fov_v below
    local aspect = proj[1][1] ~= 0 and proj[2][2] / proj[1][1]
                   or (viewport[4] > 0 and viewport[3] / viewport[4] or 1)
    return {
        matrix = rows, matrix_inverse = inverse, projection_matrix = proj,
        x = eye[1], y = eye[2], z = eye[3],
        orientation_x = qx, orientation_y = qy, orientation_z = qz, orientation_w = qw,
        aspect = aspect,
        fov_v = proj[2][2] ~= 0 and 2 * math.atan(1 / proj[2][2]) or 0,
        fov_h = proj[1][1] ~= 0 and 2 * math.atan(1 / proj[1][1]) or 0,
        valid = true,
    }
end

-- The clipboard (its text in the game's Shift-JIS, nil when it has none) and the game window's focus.
function windower.get_from_clipboard()
    local text = vana.system.clipboard()
    return text ~= '' and text or nil
end

function windower.copy_to_clipboard(text)
    vana.system.set_clipboard(tostring(text))
end

windower.has_focus = vana.system.focused

-------------------------------------------------------------------------------
-- Settings, files, text and misc
-------------------------------------------------------------------------------

-- What the VanaCore App wrote in the settings file as it started the game ([launch] profile, ffxi.version): nil when it
-- wrote none (the game started another way)
local function launch_value(key)
    local value = vana.config.get('launch', key)
    return value ~= nil and value ~= '' and value or nil
end

-- The sizes in the game's pixels (its frame's), the interface's too: Windower addons' text is placed in them (above)
function windower.get_windower_settings()
    refresh_frame()
    local width, height = frame.w, frame.h
    if width == 0 or height == 0 then
        width, height = frame.ui_w, frame.ui_h
    end
    if width == 0 then
        width = tonumber(vana.config.game('0001')) or 1920
        height = tonumber(vana.config.game('0002')) or 1080
    end
    return {
        x_res = width, y_res = height, ui_x_res = width, ui_y_res = height,
        window_x_pos = 0, window_y_pos = 0, launcher_version = 'VanaCore ' .. vana.version,
        -- strings on Windower too: its release branch and its hook's version, and its profile's name and the game's
        -- version, which are the VanaCore App's here (the profile or server it started the game with, the install's
        -- version as its patch.cfg has it: "30261102_1"), nil when the game wasn't started by the App
        branch = 'vanacore', hook_version = tostring(vana.version),
        profile_name = launch_value('profile'), ffxi_version = launch_value('ffxi.version'),
    }
end

function windower.file_exists(path)
    path = remap_read(path)
    return vana.fs.exists(path) and not vana.fs.is_dir(path)
end

function windower.dir_exists(path)
    return vana.fs.is_dir(remap_read(path))
end

function windower.create_dir(path)
    return vana.fs.create_dir(remap(path))
end

function windower.get_dir(path)
    return vana.fs.list(remap_read(path)) or {}
end

-- Wildcard match, as Windower's (LuaCore 0x100018F0, its comparison 0x10001710): the whole text against the pattern,
-- letters a to z in either case (itemizer asks for 'mercury' against the item's 'Mercury'). In the pattern: * any run
-- of characters, ? any one, [a-z] one in that range, [?3] that many of any, \ before one of those for the character
-- itself, and | between patterns of which any may match.
do
    local WC_UPPER = {}
    for byte = 97, 122 do
        WC_UPPER[string.char(byte)] = string.char(byte - 32)
    end

    -- A byte as the signed char the game's code compares ranges by
    local function wc_signed(byte)
        return byte >= 128 and byte - 256 or byte
    end

    -- One pattern from position p against the text from position t. `escaped`: the character at p follows a \.
    local function wc_compare(pattern, p, text, t, escaped)
        local pattern_end, text_end = #pattern, #text
        if p > pattern_end then
            return t > text_end
        end
        if t > text_end then
            return false -- no text: nothing but no pattern matches it, not even *
        end
        while p <= pattern_end do
            local c = pattern:byte(p)
            if t > text_end then
                return c == 42 and p == pattern_end -- the text is over: a last * is all that may be left
            end
            local h = text:byte(t)
            local literal = true
            if not escaped then
                if c == 63 then -- ?
                    p, t, literal = p + 1, t + 1, false
                elseif c == 92 then -- \
                    escaped, p, literal = true, p + 1, false
                elseif c == 42 then -- *: the rest of the pattern at each place its first character is found
                    if p == pattern_end then
                        return true
                    end
                    local rest, rest_escaped = p + 1, false
                    if pattern:byte(rest) == 92 then
                        rest, rest_escaped = rest + 1, true
                    end
                    local first = pattern:sub(rest, rest)
                    while true do
                        if first ~= '?' then
                            t = first ~= '' and text:find(first, t, true) or nil
                        end
                        if t == nil or t > text_end then
                            return false
                        end
                        if wc_compare(pattern, rest, text, t, rest_escaped) then
                            return true
                        end
                        t = t + 1
                    end
                elseif c == 91 then -- [
                    local left = pattern_end - p + 1
                    if left >= 4 and pattern:byte(p + 3) == 93 and pattern:byte(p + 1) == 63 then
                        local count = (pattern:byte(p + 2) - 48) % 256
                        if count > text_end - t + 1 then
                            return true -- (as Windower: more than the text has left matches)
                        end
                        p, t, literal = p + 4, t + count, false
                    elseif left >= 5 and pattern:byte(p + 4) == 93 and pattern:byte(p + 2) == 45 then
                        local value = wc_signed(h)
                        if value < wc_signed(pattern:byte(p + 1)) or value > wc_signed(pattern:byte(p + 3)) then
                            return false
                        end
                        p, t, literal = p + 5, t + 1, false
                    end
                end
            end
            if literal then
                escaped = false
                if c ~= h then
                    return false
                end
                p, t = p + 1, t + 1
            end
        end
        return t > text_end
    end

    function windower.wc_match(text, pattern)
        text = tostring(text):gsub('[a-z]', WC_UPPER)
        pattern = tostring(pattern):gsub('[a-z]', WC_UPPER)
        local from = 1
        while true do
            -- the next | that no \ stands before
            local bar = pattern:find('|', from, true)
            while bar ~= nil and bar > 1 and pattern:byte(bar - 1) == 92 do
                bar = pattern:find('|', bar + 1, true)
            end
            if wc_compare(pattern:sub(from, bar and bar - 1 or -1), 1, text, 1, false) then
                return true
            end
            if bar == nil then
                return false
            end
            from = bar + 1
        end
    end
end

windower.to_shift_jis = vana.encoding.to_shift_jis
windower.from_shift_jis = vana.encoding.from_shift_jis

function windower.convert_auto_trans(text)
    return text
end

windower.play_sound = function (path) return vana.system.play_sound(remap(path)) end -- PlaySound opens it in winmm
windower.open_url = vana.system.open_url

function windower.get_mouse_position()
    return 0, 0
end

-- coroutine.schedule(fn, seconds), as LuaCore's: runs fn (a function, or a coroutine to resume) `seconds` from now and
-- returns the coroutine itself, which addons hand to coroutine.status ('suspended' while it waits: Skillchains, Balloon)
-- and coroutine.close. close takes it off the schedule and leaves it be (its status stays what it was); anything but a
-- coroutine it ignores.
local scheduled = setmetatable({}, { __mode = 'kv' }) -- coroutine -> its task, while the task is queued or running
function coroutine.schedule(fn, delay)
    local task = vana.tasks.once(tonumber(delay) or 0, fn)
    if type(fn) == 'thread' then
        task.co = fn -- not yet started: resume the addon's own coroutine in place of one calling it
    end
    scheduled[task.co] = task
    return task.co
end

function coroutine.close(co)
    local task = scheduled[co]
    if task ~= nil then
        scheduled[co] = nil
        vana.tasks.cancel(task)
    end
end

-- Text objects, by name, drawn as VanaCore text boxes. Sizes are in points, as Windower's are.
local function points(size)
    return math.max(6, math.floor((tonumber(size) or 12) * 4 / 3 + 0.5))
end

local function argb(alpha, red, green, blue)
    local function byte(value) return math.max(0, math.min(255, math.floor(tonumber(value) or 0))) end
    return byte(alpha) * 0x1000000 + byte(red) * 0x10000 + byte(green) * 0x100 + byte(blue)
end

windower.text = partial('windower.text', nil, { saved_texts = true })
local boxes = {}

-- The box for text `name` (made hidden, as Windower makes them).
local function box(name)
    local found = boxes[name]
    if found == nil then
        error(('windower.text: no text object named "%s"'):format(tostring(name)), 3)
    end
    return found
end

-- A setting written to the box only when it differs from what the box has: addons set the same values every frame, and
-- each write reaches VanaCore (a text's changed is drawn again).
local function put(found, key, value)
    if found.shadow[key] ~= value then
        found.shadow[key] = value
        found.box[key] = value
    end
end

-- A text Windower draws in a font under VanaCore's smallest (6 pixels) or with a negative background border (its
-- background smaller than its text), made only of spaces, line breaks and full blocks (U+2588): Bars' bars (500 spaces
-- of a 1 point Consolas, 7 empty lines above them, the border -5) and its HP and TP marks (full blocks in 2 points).
-- VanaCore's text can't be that small or have that border, so it's drawn as Windower draws it: the background a
-- rectangle the size of the text in that font less the border, each run of full blocks a rectangle of the text's colour.
-- Drawn as text at 6 pixels, a bar was more than four times too wide and tall (a green band across the screen).
local full_block = '\226\150\136'

local function drawn_as_shapes(want)
    if want.points * 4 / 3 >= 6 and want.padding >= 0 then
        return false
    end
    return want.text:gsub(full_block, ''):find('^[ \r\n]*$') ~= nil
end

-- A space's width and a line's height in `font`, each per pixel of its size: measured once, at 64 pixels.
local cells = {}
local function cell_size(font)
    local found = cells[font]
    if found == nil then
        local probe = vana.ui.text({ text = '||', font = font, size = 64, padding = 0, visible = false })
        local narrow = probe.width
        probe.text = '|' .. (' '):rep(64) .. '|'
        local advance = (probe.width - narrow) / 64
        probe.text = ('x\n'):rep(7) .. 'x'
        local line = probe.height / 8
        probe:destroy()
        found = { advance / 64, line / 64 }
        cells[font] = found
    end
    return found[1], found[2]
end

-- Properties written to a VanaCore box only when they differ from what it has.
local function apply(target, applied, properties)
    for key, value in pairs(properties) do
        if applied[key] ~= value then
            applied[key] = value
            target[key] = value
        end
    end
end

local function hide_shapes(found)
    apply(found.rect, found.rect_applied, { visible = false })
    for _, block in ipairs(found.blocks) do
        apply(block.box, block.applied, { visible = false })
    end
    found.extents = nil
end

local function draw_shapes(found)
    local want = found.want
    local advance, line = cell_size(want.font)
    local pixels = want.points * 4 / 3
    -- lines a whole number of pixels high, as Windower's are: Bars' 8 lines of 1 point less a border of 5 then fill its
    -- background (1 line of 10 points less 4) with a pixel to spare round it
    advance, line = advance * pixels, math.max(1, math.ceil(line * pixels - 0.001))
    local rows, columns = {}, 0
    for row in (want.text .. '\n'):gmatch('([^\n]*)\n') do
        row = row:gsub('\r', ''):gsub(full_block, '#')
        rows[#rows + 1] = row
        columns = math.max(columns, #row)
    end
    local pad = want.padding
    local width = math.max(0, math.floor(columns * advance + 2 * pad + 0.5))
    local height = math.max(0, math.floor(#rows * line + 2 * pad + 0.5))
    found.extents = { width, height }
    -- (worked out in the game's pixels, drawn in the interface's)
    local left, top = math.floor(ux(want.x) + 0.5), math.floor(uy(want.y) + 0.5)
    local right, bottom = math.floor(ux(want.x + width) + 0.5), math.floor(uy(want.y + height) + 0.5)
    apply(found.rect, found.rect_applied, {
        x = left, y = top, width = right - left, height = bottom - top, color = want.background,
        visible = want.visible and want.background >= 0x1000000,
    })
    -- the blocks, from where the text starts (the border in from the background's corner)
    local used = 0
    for index, row in ipairs(rows) do
        local top = math.floor(want.y + pad + (index - 1) * line + 0.5)
        local bottom = math.floor(want.y + pad + index * line + 0.5)
        local at = 1
        while true do
            local from, to = row:find('#+', at)
            if from == nil then
                break
            end
            at = to + 1
            used = used + 1
            local block = found.blocks[used]
            if block == nil then
                block = { box = vana.ui.rect({ visible = false, layer = 1 }), applied = {} }
                found.blocks[used] = block
            end
            local left = math.floor(ux(want.x + pad + (from - 1) * advance) + 0.5)
            local right = math.floor(ux(want.x + pad + to * advance) + 0.5)
            local block_top, block_bottom = math.floor(uy(top) + 0.5), math.floor(uy(bottom) + 0.5)
            apply(block.box, block.applied, {
                x = left, y = block_top, width = math.max(1, right - left), height = math.max(1, block_bottom - block_top),
                color = want.color, visible = want.visible,
            })
        end
    end
    for index = used + 1, #found.blocks do
        local block = found.blocks[index]
        apply(block.box, block.applied, { visible = false })
    end
end

-- The text object drawn as it now is: as a VanaCore text box, or as shapes (above).
local function show(found)
    local want = found.want
    if drawn_as_shapes(want) then
        put(found, 'visible', false)
        draw_shapes(found)
        return
    end
    if found.extents ~= nil then
        hide_shapes(found)
    end
    local x, y = math.floor(ux(want.x) + 0.5), math.floor(uy(want.y) + 0.5)
    put(found, 'text', want.text)
    put(found, 'x', x)
    put(found, 'y', y)
    put(found, 'font', want.font)
    put(found, 'size', math.max(6, math.floor(points(want.points) * frame.sy + 0.5)))
    put(found, 'padding', math.max(0, math.floor(want.padding * frame.sy + 0.5)))
    put(found, 'color', want.color)
    put(found, 'background', want.background)
    put(found, 'visible', want.visible)
end

local function change(found, key, value)
    if found.want[key] ~= value then
        found.want[key] = value
        show(found)
    end
end

local function destroy_text(found)
    found.box:destroy()
    found.rect:destroy()
    for _, block in ipairs(found.blocks) do
        block.box:destroy()
    end
end

function windower.text.create(name)
    if boxes[name] ~= nil then
        destroy_text(boxes[name])
    end
    local initial = {
        text = '', x = 0, y = 0, font = 'Arial', size = points(12), color = 0xFFFFFFFF, background = argb(255, 0, 0, 0),
        padding = 0, visible = false,
    }
    local created = {
        -- layer 1: over every primitive, as Windower draws its text objects after its primitives (TrustSupport makes a
        -- button's other look after its label, and shows it under the label)
        box = vana.ui.text({
            text = '', x = 0, y = 0, font = 'Arial', size = points(12), color = 0xFFFFFFFF, background = 0,
            padding = 0, color_codes = true, visible = false, layer = 1,
        }),
        -- its background when drawn as shapes: made with it, so drawn in its place among the others
        rect = vana.ui.rect({ visible = false, layer = 1 }),
        rect_applied = {},
        blocks = {},
        background = argb(255, 0, 0, 0),
        background_visible = true,
        shadow = initial,
        want = {
            text = '', x = 0, y = 0, font = 'Arial', points = 12, padding = 0, color = 0xFFFFFFFF,
            background = argb(255, 0, 0, 0), visible = false,
        },
    }
    created.box.background = created.background
    boxes[name] = created
end

function windower.text.delete(name)
    local found = boxes[name]
    if found ~= nil then
        destroy_text(found)
        boxes[name] = nil
    end
end

function windower.text.set_text(name, text)
    change(box(name), 'text', tostring(text or ''))
end

function windower.text.set_location(name, x, y)
    local found = box(name)
    x, y = math.floor(tonumber(x) or 0), math.floor(tonumber(y) or 0)
    if found.want.x ~= x or found.want.y ~= y then
        found.want.x, found.want.y = x, y
        show(found)
    end
end

function windower.text.get_location(name)
    local want = box(name).want
    return want.x, want.y
end

function windower.text.get_extents(name)
    local found = box(name)
    if found.extents ~= nil then
        return found.extents[1], found.extents[2]
    end
    local b = found.box
    return math.floor(b.width / frame.sx + 0.5), math.floor(b.height / frame.sy + 0.5)
end

function windower.text.set_visibility(name, visible)
    change(box(name), 'visible', visible and true or false)
end

function windower.text.set_font(name, font)
    change(box(name), 'font', tostring(font))
end

function windower.text.set_font_size(name, size)
    change(box(name), 'points', tonumber(size) or 12)
end

function windower.text.set_color(name, alpha, red, green, blue)
    change(box(name), 'color', argb(alpha, red, green, blue))
end

local function update_background(found)
    change(found, 'background', found.background_visible and found.background or 0)
end

function windower.text.set_bg_color(name, alpha, red, green, blue)
    local found = box(name)
    found.background = argb(alpha, red, green, blue)
    update_background(found)
end

function windower.text.set_bg_visibility(name, visible)
    local found = box(name)
    found.background_visible = visible and true or false
    update_background(found)
end

-- Below 0 the background is that much smaller than the text on each side (drawn as shapes, above: Bars' bars).
function windower.text.set_bg_border_size(name, size)
    change(box(name), 'padding', tonumber(size) or 0)
end

function windower.text.set_bold(name, bold)
    put(box(name), 'bold', bold and true or false)
end

function windower.text.set_italic(name, italic)
    put(box(name), 'italic', italic and true or false)
end

function windower.text.set_right_justified(name, right)
    put(box(name), 'right', right and true or false)
end

function windower.text.set_bottom_justified()
end

function windower.text.set_stroke_width(name, width)
    put(box(name), 'stroke', math.max(0, math.min(8, math.floor(tonumber(width) or 0))))
end

function windower.text.set_stroke_color(name, alpha, red, green, blue)
    put(box(name), 'stroke_color', argb(alpha, red, green, blue))
end

-- windower.prim: primitives (what Windower's images library draws), as VanaCore boxes drawn with the text ones: a
-- rectangle of its colour, or with a texture (an image file) that picture tinted by its colour, at its size or the
-- texture's own (fit to texture), repeated across it as set. Made hidden, as Windower makes them.
windower.prim = partial('windower.prim')
local prims = {}

local function prim(name)
    local found = prims[name]
    if found == nil then
        error(('windower.prim: no primitive named "%s"'):format(tostring(name)), 3)
    end
    return found
end

-- An image file's own size (nil until it's read), for one fit to its texture where the game's pixels aren't the
-- interface's: read from its box drawn at that size, once a file
local own_sizes = {}
local function natural_size(p)
    local found = own_sizes[p.texture]
    if found == nil then
        p.box:set({ file = p.texture, width = 0, height = 0 })
        p.applied.file, p.applied.width, p.applied.height = p.texture, 0, 0
        local width, height = p.box.width, p.box.height
        if (width or 0) <= 0 or (height or 0) <= 0 then
            return nil
        end
        found = { width, height }
        own_sizes[p.texture] = found
    end
    return found[1], found[2]
end

-- Its box made (again, when it changes between a rectangle and a picture) and set as it is
local function show_prim(p)
    local image = p.texture ~= nil
    if p.box == nil or p.image ~= image then
        if p.box ~= nil then
            p.box:destroy()
        end
        p.box = image and vana.ui.image({ visible = false }) or vana.ui.rect({ visible = false })
        p.image = image
        p.applied = {}
    end
    local fit = image and p.fit
    local width, height = 0, 0 -- fit: the texture's own size
    if not fit then
        width, height = math.max(0, math.floor(ux(p.width))), math.max(0, math.floor(uy(p.height)))
    elseif frame.sx ~= 1 or frame.sy ~= 1 then
        -- its own size is in the game's pixels too
        local own_width, own_height = natural_size(p)
        if own_width ~= nil then
            width, height = math.max(1, math.floor(ux(own_width) + 0.5)), math.max(1, math.floor(uy(own_height) + 0.5))
        end
    end
    local properties = {
        x = math.floor(ux(p.x)), y = math.floor(uy(p.y)), width = width, height = height,
        color = p.color, visible = p.visible,
        -- an addon whose windows take clicks (a mouse handler of its own): a press over its primitives is taken before the
        -- game sees it (VanaCore's mouse hook), so dragging its window doesn't drag in the game too
        block_mouse = own_mouse(),
    }
    if image then
        properties.file = p.texture
        properties.repeat_x, properties.repeat_y = p.repeat_x, p.repeat_y
    end
    -- only what differs from what the box has was written: addons set a primitive's size and place every frame
    local applied, changed, any = p.applied, {}, false
    for key, value in pairs(properties) do
        if applied[key] ~= value then
            applied[key] = value
            changed[key] = value
            any = true
        end
    end
    if any then
        p.box:set(changed)
    end
end

refresh_prims = function ()
    for _, p in pairs(prims) do
        show_prim(p)
    end
end

rescale_objects = function ()
    for _, found in pairs(boxes) do
        show(found)
    end
    refresh_prims()
end

function windower.prim.create(name)
    if prims[name] ~= nil and prims[name].box ~= nil then
        prims[name].box:destroy()
    end
    prims[name] = { x = 0, y = 0, width = 0, height = 0, color = argb(255, 255, 255, 255), visible = false, fit = true,
                    repeat_x = 1, repeat_y = 1 }
    show_prim(prims[name])
end

function windower.prim.delete(name)
    local found = prims[name]
    if found ~= nil then
        if found.box ~= nil then
            found.box:destroy()
        end
        prims[name] = nil
    end
end

function windower.prim.set_color(name, alpha, red, green, blue)
    local p = prim(name)
    p.color = argb(alpha, red, green, blue)
    show_prim(p)
end

function windower.prim.set_position(name, x, y)
    local p = prim(name)
    p.x, p.y = tonumber(x) or 0, tonumber(y) or 0
    show_prim(p)
end

function windower.prim.get_position(name)
    local p = prim(name)
    return p.x, p.y
end

function windower.prim.set_size(name, width, height)
    local p = prim(name)
    p.width, p.height = tonumber(width) or 0, tonumber(height) or 0
    show_prim(p)
end

function windower.prim.set_visibility(name, visible)
    local p = prim(name)
    p.visible = visible and true or false
    show_prim(p)
end

-- An image file (a full path, or from the addon's folder); nil or '' takes it off.
function windower.prim.set_texture(name, path)
    local p = prim(name)
    p.texture = path ~= nil and tostring(path) ~= '' and remap(tostring(path)) or nil
    show_prim(p)
end

function windower.prim.set_fit_to_texture(name, fit)
    local p = prim(name)
    p.fit = fit and true or false
    show_prim(p)
end

function windower.prim.set_repeat(name, x, y)
    local p = prim(name)
    p.repeat_x = math.max(1, math.floor(tonumber(x) or 1))
    p.repeat_y = math.max(1, math.floor(tonumber(y) or 1))
    show_prim(p)
end

-------------------------------------------------------------------------------
-- Packets
-------------------------------------------------------------------------------

-- windower.packets: packets into the next buffer the game receives or sends (`data` the whole packet, its 4-byte
-- header first: VanaCore sets its id, size and sequence), and the last of an id the game received or sent.
windower.packets = partial('windower.packets', {
    inject_incoming = function (id, data) vana.packets.inject(true, id, data) end,
    inject_outgoing = function (id, data) vana.packets.inject(false, id, data) end,
    last_incoming = function (id) return vana.packets.last(true, id) end,
    last_outgoing = function (id) return vana.packets.last(false, id) end,
})

-- parse_action(data): an action packet (0x28, its header too) as Windower's has it: actor_id, category, param, recast,
-- target_count and targets, each { id, action_count, actions }, each action's reaction, animation, effect, stagger,
-- knockback, param, message, unknown, and its added and spike effects (has_*, then *_animation, *_effect, *_param,
-- *_message). The fields run on as bits, each byte's lowest first, from the packet's start.
function windower.packets.parse_action(data)
    if type(data) ~= 'string' or #data < 14 then
        return nil
    end
    local byte, floor = string.byte, math.floor
    local limit = #data * 8
    local pos = 0
    local function bits(count)
        local value, got = 0, 0
        while got < count do
            local at = pos + got
            if at >= limit then
                break
            end
            local take = math.min(8 - at % 8, count - got)
            local part = floor(byte(data, floor(at / 8) + 1) / 2 ^ (at % 8)) % 2 ^ take
            value = value + part * 2 ^ got
            got = got + take
        end
        pos = pos + count
        return value
    end

    pos = 40
    local act = { actor_id = bits(32), target_count = bits(10), category = bits(4), param = bits(16) }
    act.unknown = bits(16)
    act.recast = bits(32)
    act.targets = {}
    for t = 1, act.target_count do
        if pos >= limit then
            break
        end
        local target = { id = bits(32), action_count = bits(4), actions = {} }
        for a = 1, target.action_count do
            local action = {
                reaction = bits(5), animation = bits(12), effect = bits(4), stagger = bits(3), knockback = bits(3),
                param = bits(17), message = bits(10), unknown = bits(31),
            }
            -- an effect the action hasn't is zeros, as Windower's (battlemod reads add_effect_message unguarded)
            action.has_add_effect = bits(1) ~= 0
            local has = action.has_add_effect
            action.add_effect_animation = has and bits(6) or 0
            action.add_effect_effect = has and bits(4) or 0
            action.add_effect_param = has and bits(17) or 0
            action.add_effect_message = has and bits(10) or 0
            action.has_spike_effect = bits(1) ~= 0
            has = action.has_spike_effect
            action.spike_effect_animation = has and bits(6) or 0
            action.spike_effect_effect = has and bits(4) or 0
            action.spike_effect_param = has and bits(14) or 0
            action.spike_effect_message = has and bits(10) or 0
            target.actions[a] = action
        end
        act.targets[t] = target
    end
    return act
end

-- >>> pack (the tests load this part alone)
-- Windower's string.pack and string.unpack (its LPack, changed), which its packets, extdata and slips libraries and
-- many addons read and write packets with; require('pack') has them. A format is codes, each followed by a count:
--   b<n>  an unsigned number in n bits (1 without a count)      q<n>  n booleans, a bit each
--   B     a boolean in a byte          c C  a signed and an unsigned byte    h H  2 bytes    i I, l L  4 bytes
--   f d n  a float, a double, a Lua number (a double)
--   A<n>  n bytes as they are (A* the rest)        S<n>  n bytes, the string up to their first zero (S* the rest)
--   z     a string ended by a zero                 p P a  a string after its length in 1, 2 and 4 bytes
--   < > =  little endian (as it starts), big, native (little)
-- Bits fill each byte from its lowest; any other code starts at the next whole byte. A count after a number code
-- repeats it (H4: four), * as many as there are. string.unpack(data, format, [byte = 1], [bit = 1]) starts at that
-- byte (and bit of it) and returns the values alone, as Windower's does (no position after them); it stops where the
-- data does. Packing, A<n> and S<n> are made exactly n bytes long (cut, or padded with zeros).
do
    local ffi = require('ffi')
    local byte, char, sub, rep, concat, floor = string.byte, string.char, string.sub, string.rep, table.concat, math.floor

    local SIZES = { B = 1, c = 1, C = 1, h = 2, H = 2, i = 4, I = 4, l = 4, L = 4, f = 4, d = 8, n = 8 }
    local SIGNED = { c = true, h = true, i = true, l = true }
    local REAL = { f = true, d = true, n = true }
    local LENGTHS = { p = 1, P = 2, a = 4 }
    local float, double = ffi.new('float[1]'), ffi.new('double[1]')

    local function encode_int(value, size, big)
        value = floor(tonumber(value) or 0) % 2 ^ (8 * size) -- negatives as two's complement
        local bytes = {}
        for k = 1, size do
            bytes[big and size - k + 1 or k] = value % 256
            value = floor(value / 256)
        end
        return char(unpack(bytes, 1, size))
    end

    local function decode_int(data, at, size, signed, big)
        local value, scale = 0, 1
        for k = 0, size - 1 do
            value = value + byte(data, big and at + size - 1 - k or at + k) * scale
            scale = scale * 256
        end
        if signed and value >= scale / 2 then
            value = value - scale
        end
        return value
    end

    local function encode_real(value, size, big)
        local buffer = size == 4 and float or double
        buffer[0] = tonumber(value) or 0
        local bytes = ffi.string(buffer, size)
        return big and bytes:reverse() or bytes
    end

    local function decode_real(data, at, size, big)
        local bytes = sub(data, at, at + size - 1)
        if big then
            bytes = bytes:reverse()
        end
        local buffer = size == 4 and float or double
        ffi.copy(buffer, bytes, size)
        return buffer[0]
    end

    local function truth(value)
        return value ~= nil and value ~= false and value ~= 0
    end

    -- The code at `i` and its count (a number, '*' or nil), and where the next code starts.
    local function code_at(format, i)
        local code = sub(format, i, i)
        local digits = format:match('^%d+', i + 1)
        if digits then
            return code, tonumber(digits), i + 1 + #digits
        elseif sub(format, i + 1, i + 1) == '*' then
            return code, '*', i + 2
        end
        return code, nil, i + 1
    end

    function string.pack(format, ...)
        local args, nargs, arg = { ... }, select('#', ...), 1
        local out = {}
        local big = false
        local pending, pending_bits = 0, 0 -- the byte bits are going into
        local function put_bits(value, width)
            for k = 0, width - 1 do
                pending = pending + floor(value / 2 ^ k) % 2 * 2 ^ pending_bits
                pending_bits = pending_bits + 1
                if pending_bits == 8 then
                    out[#out + 1] = char(pending)
                    pending, pending_bits = 0, 0
                end
            end
        end
        local function next_arg()
            local value = args[arg]
            arg = arg + 1
            return value
        end
        local i = 1
        while i <= #format do
            local code, count
            code, count, i = code_at(format, i)
            if code == '<' or code == '=' then
                big = false
            elseif code == '>' then
                big = true
            elseif code == ' ' or code == ',' then -- luacheck: ignore (separators)
            elseif code == 'b' then
                local width = type(count) == 'number' and count or 1
                local value = next_arg()
                value = value == true and 1 or floor(tonumber(value) or 0)
                put_bits(value % 2 ^ width, width)
            elseif code == 'q' then
                local times = count == '*' and nargs - arg + 1 or count or 1
                for _ = 1, times do
                    put_bits(truth(next_arg()) and 1 or 0, 1)
                end
            else
                if pending_bits > 0 then -- the rest of the byte bits went into
                    out[#out + 1] = char(pending)
                    pending, pending_bits = 0, 0
                end
                if code == 'A' or code == 'S' then
                    local text = tostring(next_arg() or '')
                    if type(count) == 'number' then
                        text = sub(text, 1, count) .. rep('\0', count - #text)
                    end
                    out[#out + 1] = text
                elseif code == 'z' then
                    out[#out + 1] = tostring(next_arg() or '') .. '\0'
                elseif LENGTHS[code] then
                    local text = tostring(next_arg() or '')
                    out[#out + 1] = encode_int(#text, LENGTHS[code], big) .. text
                elseif SIZES[code] then
                    local size = SIZES[code]
                    local times = count == '*' and nargs - arg + 1 or count or 1
                    for _ = 1, times do
                        local value = next_arg()
                        if code == 'B' then
                            out[#out + 1] = char(truth(value) and 1 or 0)
                        elseif REAL[code] then
                            out[#out + 1] = encode_real(value, size, big)
                        else
                            out[#out + 1] = encode_int(value == true and 1 or value, size, big)
                        end
                    end
                else
                    error(("string.pack: '%s' isn't a format code"):format(code), 2)
                end
            end
        end
        if pending_bits > 0 then
            out[#out + 1] = char(pending)
        end
        return concat(out)
    end

    function string.unpack(data, format, init, bit_init)
        local results, n = {}, 0
        local length = #data
        local at = floor(tonumber(init) or 1) -- the byte next read
        local bits = floor(tonumber(bit_init) or 1) - 1 -- of it, the bits read already
        local big = false
        local function get_bits(width)
            if at + floor((bits + width - 1) / 8) > length then
                return nil
            end
            local value = 0
            for k = 0, width - 1 do
                value = value + floor(byte(data, at) / 2 ^ bits) % 2 * 2 ^ k
                bits = bits + 1
                if bits == 8 then
                    at, bits = at + 1, 0
                end
            end
            return value
        end
        local function add(value)
            n = n + 1
            results[n] = value
        end
        local i = 1
        while i <= #format do
            local code, count
            code, count, i = code_at(format, i)
            if code == '<' or code == '=' then
                big = false
            elseif code == '>' then
                big = true
            elseif code == ' ' or code == ',' then -- luacheck: ignore (separators)
            elseif code == 'b' then
                local value = get_bits(type(count) == 'number' and count or 1)
                if value == nil then
                    break
                end
                add(value)
            elseif code == 'q' then
                local times = count == '*' and math.huge or count or 1
                local short = false
                for _ = 1, times do
                    local value = get_bits(1)
                    if value == nil then
                        short = count ~= '*'
                        break
                    end
                    add(value == 1)
                end
                if short then
                    break
                end
            else
                if bits > 0 then -- the rest of the byte bits came from
                    at, bits = at + 1, 0
                end
                if code == 'A' or code == 'S' then
                    local size = count == '*' and length - at + 1 or count or 1
                    if at + size - 1 > length then
                        break
                    end
                    local text = sub(data, at, at + size - 1)
                    at = at + size
                    if code == 'S' then
                        local zero = text:find('\0', 1, true)
                        if zero then
                            text = sub(text, 1, zero - 1)
                        end
                    end
                    add(text)
                elseif code == 'z' then
                    if at > length then
                        break
                    end
                    local zero = data:find('\0', at, true) or length + 1
                    add(sub(data, at, zero - 1))
                    at = zero + 1
                elseif LENGTHS[code] then
                    local size = LENGTHS[code]
                    if at + size - 1 > length then
                        break
                    end
                    local text_length = decode_int(data, at, size, false, big)
                    if at + size + text_length - 1 > length then
                        break
                    end
                    add(sub(data, at + size, at + size + text_length - 1))
                    at = at + size + text_length
                elseif SIZES[code] then
                    local size = SIZES[code]
                    local times = count == '*' and math.huge or count or 1
                    local short = false
                    for _ = 1, times do
                        if at + size - 1 > length then
                            short = count ~= '*'
                            break
                        end
                        if code == 'B' then
                            add(byte(data, at) ~= 0)
                        elseif REAL[code] then
                            add(decode_real(data, at, size, big))
                        else
                            add(decode_int(data, at, size, SIGNED[code], big))
                        end
                        at = at + size
                    end
                    if short then
                        break
                    end
                else
                    error(("string.unpack: '%s' isn't a format code"):format(code), 2)
                end
            end
        end
        return unpack(results, 1, n)
    end

    package.preload['pack'] = function ()
        return { pack = string.pack, unpack = string.unpack }
    end
end
-- <<< pack

-- require 'sqlite3': Windower's Lua host has LuaSQLite3 built in, and so has VanaCore (lua_sqlite.cpp, package.preload
-- for every addon); it sets the global sqlite3 too, as lsqlite3 does.

-- require 'ssl.https': Windower carries LuaSec, whose ssl.dll can't load into VanaCore's LuaJIT, so it isn't here. The
-- module is, so an addon that requires it loads (Trust, for its update check), and each request comes back failed as one
-- that timed out does in Windower: nil and the reason. Not sent at all, so nothing waits on the network.
package.preload['ssl.https'] = function ()
    local function request()
        return nil, 'HTTPS (LuaSec) is not in VanaCore'
    end
    return { request = request, PORT = 443, TIMEOUT = 60 }
end

-------------------------------------------------------------------------------
-- Checked when the addon loads: what it calls that VanaCore doesn't have
-------------------------------------------------------------------------------

-- The addon's own files, read for windower.<name> calls and the events it listens for, before it runs: one line in the
-- chat and the log names each call VanaCore lacks, so a missing one isn't found a call at a time as it fails. A call the
-- addon defines or replaces itself isn't one; nor is a name behind another (user_windower.x, a.windower.x).
do
    local KNOWN_NAMESPACES = { ffxi = true, text = true, prim = true, packets = true, chat = true, console = true, regex = true }
    -- what the files call, and what they define, across all of them: Trust sets windower.trust in Trust.lua and calls it
    -- from its libraries
    local called, defined, listens = {}, {}, {}
    local files = 0

    local function exists(path)
        local node = windower
        for part in path:gmatch('[^.]+') do
            if type(node) ~= 'table' then
                return false
            end
            local value = rawget(node, part)
            if value == nil then
                -- a name partial() reads as nil (one Windower doesn't have either until it's set) isn't one VanaCore lacks
                local meta = getmetatable(node)
                return meta ~= nil and type(meta.absent) == 'table' and meta.absent[part] == true
            end
            node = value
        end
        return true
    end

    local function define(name)
        defined[name] = true
        defined[name:match('^([%a_][%w_]*)') or name] = true -- windower.trust.x = ...: windower.trust is the addon's
    end

    local function scan(text)
        for name in text:gmatch('function%s+windower%.([%w_%.]+)') do define(name) end
        for name in text:gmatch('windower%.([%w_%.]+)%s*=[^=]') do define(name) end
        local at = 1
        while true do
            local from, to, name = text:find('windower%.([%a_][%w_]*%.?[%a_]?[%w_]*)', at)
            if from == nil then
                break
            end
            at = to + 1
            local before = from > 1 and text:sub(from - 1, from - 1) or ''
            -- not a name only tested (`windower.chronicle_data_dir or dir`: Chronicle's own, for its tests; `if
            -- windower.ffxi.get_position then`), which an addon reads as nil on a Windower without it too
            local after = text:match('^%s*([%a=~]*)', to + 1)
            local tested = after == 'or' or after == 'and' or after == 'then' or after == '==' or after == '~='
            if not tested and not before:match('[%w_.]') then
                -- one level or two: windower.add_to_chat, windower.ffxi.get_player
                local first, second = name:match('^([%a_][%w_]*)%.([%a_][%w_]*)$')
                local path = name
                if first ~= nil and KNOWN_NAMESPACES[first] then
                    path = first .. '.' .. second
                else
                    path = name:match('^([%a_][%w_]*)')
                end
                if path ~= nil then
                    called[path] = true
                end
            end
        end
        -- windower.register_event's events, or a bare register_event's (an alias of it); not another object's own, as
        -- findAll's texts object's tracker:register_event('reload', ...)
        at = 1
        while true do
            local from, to, event = text:find('register_event%s*%(%s*[\'"]([^\'"]+)[\'"]', at)
            if from == nil then
                break
            end
            at = to + 1
            local before = text:sub(math.max(1, from - 9), from - 1)
            if before == 'windower.' or not before:match('[%w_.:]$') then
                listens[event:lower()] = true
            end
        end
    end

    -- The reading is bounded by time, as it holds up the game: a file's first open after it's written (an addon just
    -- unpacked) can take milliseconds, and Chronicle has 3,136 files, ten seconds of no frames. Cut short, the files
    -- read may not define what the others call, so nothing is said in the chat (Trust's 726 take ~0.1 s once opened).
    local started, cut = vana.time.clock(), false

    local function walk(folder, depth)
        for _, file in ipairs(vana.fs.list(folder, '.+\\.lua', 'files') or {}) do
            files = files + 1
            if files > 3000 or vana.time.clock() - started > 0.25 then
                cut = true
                return
            end
            local handle = io.open(folder .. '\\' .. file, 'rb')
            if handle ~= nil then
                local text = handle:read('*a') or ''
                handle:close()
                if #text < 2000000 then
                    scan(text)
                end
            end
        end
        if depth < 8 then -- Trust's libraries are six folders deep
            for _, sub_folder in ipairs(vana.fs.list(folder, '', 'folders') or {}) do
                if cut then
                    return
                end
                walk(folder .. '\\' .. sub_folder, depth + 1)
            end
        end
    end

    local ok = pcall(walk, (windower.addon_path:gsub('[\\/]+$', '')), 1)
    if ok and cut then
        vana.log(('Windower addon check: not done, %d files read in %.2f s'):format(files - 1, vana.time.clock() - started))
    elseif ok then
        local calls = {}
        for path in pairs(called) do
            -- the names it only mentions in passing (a field it sets on windower: _addon, addon_path) aren't calls, nor
            -- one VanaCore has or the addon defines in any of its files
            if not path:match('^_') and path ~= 'addon_path' and path ~= 'windower_path' and not defined[path] and
                not exists(path) then
                calls[#calls + 1] = 'windower.' .. path
            end
        end
        table.sort(calls)
        local events = {}
        for event in pairs(listens) do
            if not RAISED[event] then
                events[#events + 1] = event
            end
        end
        table.sort(events)
        if #calls > 0 or #events > 0 then
            local name = windower.addon_path:match('([^\\/]+)[\\/]*$') or 'This addon'
            local parts = {}
            if #calls > 0 then
                parts[#parts + 1] = #calls .. ' calls (' .. table.concat(calls, ', ', 1, math.min(#calls, 8)) ..
                                    (#calls > 8 and ', ...' or '') .. ')'
            end
            if #events > 0 then
                parts[#parts + 1] = #events .. ' events (' .. table.concat(events, ', ', 1, math.min(#events, 8)) ..
                                    (#events > 8 and ', ...' or '') .. ')'
            end
            vana.log(name .. ' uses Windower ' .. table.concat(calls, ', ') .. (#events > 0 and ' | events: ' .. table.concat(events, ', ') or '') ..
                     " that VanaCore doesn't have yet")
            vana.chat.write('(Windower Addon) ' .. name .. " uses what VanaCore doesn't have yet: " .. table.concat(parts, ', '), 1)
        end
    end
end
