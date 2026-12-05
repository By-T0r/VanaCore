# VanaSort and VanaFind: plan

Written 2026-12-05. Nothing built yet. Two addons, each the first user of an addon API that lives in VanaCore:

| Piece | Where | What |
|---|---|---|
| `vana.sort` | VanaCore (this repo) | Applies an order an addon gives it to the game's own lists: items first, then magic |
| `vana.find` | VanaCore (this repo) | Keeps every character's items saved and searches them |
| VanaSort | new GitHub repo | Groups, presets and a window to set the order; the first `vana.sort` user |
| VanaFind | new GitHub repo | `/find`, `/findall`, text results or a window; the first `vana.find` user |

The game hooks have to stay in VanaCore: an addon can't run inside the game's sort, and a separate plugin would need its
own copy of the hooks and would fight VanaCore's own sorting. Everything that is policy (what a "group" is, what the
UI looks like) goes in the addons, so other authors can build their own on the same calls.

Order of work: 1. `vana.sort` items + VanaSort. 2. `vana.find` + VanaFind. 3. `vana.sort` magic.

---

## 1. vana.sort (VanaCore)

### What's there now

- [src/core/itemlist.cpp](../../src/core/itemlist.cpp): `items.autosort` runs the game's own bag sort (`KmItem::Sort`,
  pattern `kSort`) as the Items list and Mog House lists open. `items.sort=az` swaps the comparison the sort hands to
  qsort (`kSortCompare`, written at `g_sort_compare + kSortCompareAt`) for `az_compare`. Each entry the comparison
  sees is 8 bytes: +0 the item's kind, +4 its id (u16), +6 its slot. Display order only; nothing goes to the server.
- [src/core/spelllist.cpp](../../src/core/spelllist.cpp): `spells.autosort` rewrites the game's order of the
  character's spells (KaMagicIndex: the ids in listed order, then the count) as a Magic list is made. That order is the
  one Magic > Rearrange changes, saved with the character's settings. Its layout is read each time (cexislots enlarges
  the index).
- The "held by" model to copy: `vana.gameui` (`src/core/gameui.*`, `gameui_push` in `src/core/lua_api.cpp`): one
  addon holds a move/replace; another asking gets `false, 'held by <addon>'`; it takes effect when the holder lets go
  or unloads.

### Items

- C++: a rank table, `uint16_t` per item id (0..65535, 128 KB), with a "has rank" bit or 0 = unranked. A third
  comparison `rank_compare`: rank first, unranked after everything ranked, then the game's comparison (kind, id) to
  break ties. `apply_compare()` picks game / az / rank.
- Optional per-rank tie-break: within a rank, game order or A-Z (reuse `az_compare`'s name lookup). Pass it with the
  order (`within = 'game' | 'az'`).
- While an addon holds the item order, `items.sort` is ignored. `items.autosort` stays as it is (it only says *when*
  the sort runs). Open question below.
- Re-sort the open list when the order changes (the same call autosort makes), so a change in the VanaSort window shows
  at once.
- Released (call, or the addon unloads): back to `items.sort`'s comparison.

Lua (`src/core/lua_api.cpp`, `vana.sort` table):

```lua
ok, why = vana.sort.items(order[, options])  -- order: { [item_id] = rank, ... } (rank 1..65535, lower first),
                                             -- or a list of ids in order. options.within = 'game' | 'az'.
                                             -- false, 'held by <addon>' if another addon holds it.
vana.sort.items(nil)                         -- let go
holder = vana.sort.held('items')             -- who holds it, or nil
vana.sort.resort()                           -- sort the open bag list again now
```

/vana: the Items rows for `items.sort` lock while held, labelled with the holder (see the `lock_if` notes in memory:
rebuild the panel when the holder changes).

Docs: `docs/addons/19-sorting.md` (new chapter), `docs/addons/15-api-reference.md`, and `docs/reference.md` for what
`items.sort` does while an addon holds the order.

Checks: lint (`lint.bat lizard filelen`; itemlist.cpp is already big: the rank code may need its own file), a bag
with every group, the Mog House lists, a 120-slot bag on CatsEyeXI, an addon unloading while holding.

### Magic (phase 3)

- `vana.sort.magic(order[, options])`, same shape: ranks per spell id. Applied where `spells.autosort` sorts now
  (KaMagicIndex), replacing A-Z while held.
- Caveat for the UI: this replaces the character's Rearrange order, which the game saves. Say so in VanaSort's window.
- Spell data for groups: `libs/gamedata/spells.lua` has `type` (white/black/...), `family` (Cure I-VI share one),
  `skill`, `element`, `menu_index`, `mp`, `jobs`.

### Later (research first)

Abilities list, auction house and shop lists, the key items list. Each needs RE to find whether the game keeps an order
we can set (as KaMagicIndex) or only sorts as the list is made (as the bags). Size each one after that.

---

## 2. VanaSort (new repo)

- Classifies every item id into a group from `vana.gamedata` (`libs/gamedata/items_*.lua`): `category`, `type`,
  `flags`/`flag_names`, `ah_name` (the auction house category: the best ready-made grouping), slip ids (the storage
  slips, 29312+, from the Windower `slips` lib's list).
- Default groups (each can be moved, hidden into "everything else", or split): storage slips, crystals, consumables
  (food, medicine, scrolls, usable), ninja tools, ammunition, weapons, armour, materials (by AH crafting category),
  key-ish items (rare/ex general items), everything else.
- Within a group: game order or A-Z.
- Presets (saved orders) and per-character choice of preset.
- Window: drag groups up and down, pick within-group order, preview against the current bag. Commands: `/vanasort`
  (window), `/vanasort preset <name>`.
- Settings in the addon's own settings file (`vana.settings`), not `vanacore.ini`.
- Hands VanaCore the result as one rank table, so loading all of gamedata happens once, at load or when the order
  changes, never per sort.
- Phase 3: a Magic tab (by element, skill, family with tiers in order, MP).

---

## 3. vana.find (VanaCore)

### What it keeps

- Per character: every bag (inventory, safe(s), storage, locker, satchel, sack, case, wardrobes 1-8), storage slip
  contents, key items, gil, with when it was saved.
- Saved at zone-in (after the inventory-finished packet 0x01D) and a few seconds after item packets
  (0x01E/0x01F/0x020) stop, as FindAll does. Only when something changed.
- Kept apart by server: the `[launch] profile` the VanaCore App writes (retail profile or private server name), so a
  retail and a CatsEyeXI character with the same name don't mix. FindAll doesn't separate them.
- Stored as one JSON file per character under VanaCore's folder (`find\<server>\<character>.json`), loaded once into
  memory in C++ and shared by every addon (no file reads per search).
- One-time import of Windower FindAll's `addons\windower\findAll\data\*.lua` files (they are `return {...}` tables of
  bag -> id -> count; read them as data, never run them), so characters players already saved come along.

### Where the work goes

- C++ (`src/core/find.cpp`, new): the store, the save triggers, the query. Item names for matching come from the item
  DATs VanaCore already reads for `items.sort=az` (the client's language). Key item names from the key item DAT
  (ROM/175/35, as gamedata uses).
- Slips: the slip contents come from each slip item's extdata (a bit per item in the slip's list). Port the Windower
  `slips` lib's id lists to a generated table in C++.
- Bag reading: `vana.game.container(id)` and `game_key_items` already do this in Lua; the C++ underneath them is what
  the store uses.

### Lua API

```lua
results = vana.find.items(query[, options])
-- query: text with * and ? (case-insensitive, matched against the name and the long name), or an item id.
-- options: characters = {'Vek', ...} or except = {...}; bags = {'safe', 'storage', ...}; key_items = true;
--          server = '<name>' (default: this one). Results: { character, bag, slot, id, name, count }, plus totals.
chars = vana.find.characters()   -- { name, server, saved (time), items (count) }
vana.find.forget(name)           -- drop a character's saved list
-- event: 'find_changed' { character } when a character's list is saved again
```

Docs: `docs/addons/20-find.md`, the API reference, and a line in `docs/reference.md`.

---

## 4. VanaFind (new repo)

- `/find <query>`: this character. `/findall <query>`: every saved character. FindAll's `:name` (only) and `!name`
  (except), totals, `--export=file.csv`.
- Text results in the chat log (FindAll's look: `Character/bag: item (count)`, the match highlighted), or `/find` with
  no query opens a window: search box, character and bag filters, type filter, grouped results, which bag holds the
  most.
- Settings: text or window by default, key items on/off.

---

## Open questions (for Josh)

1. The new repo's name and owner, and how players get the addons: a `boot.txt` line shipped with VanaCore (off by
   default, like Loading Screen), VanaStore, or both.
2. `/find` clash: Windower FindAll takes `/find` too. Should VanaFind stand back while Windower FindAll is loaded, or
   take `/find` anyway?
3. While VanaSort holds the item order, should `items.autosort` still decide whether bags sort as they open, or should
   holding the order also mean sorting on open?
4. Magic: VanaSort replaces the character's Rearrange order (the game saves it). OK with a line in the window saying
   so?
5. The gamedata is generated from CatsEyeXI's item tables. Item DAT fields (type, flags) are the client's own, so
   groups built on them hold on retail too; `ah_name` and `category` come from the server's SQL and may differ on
   other servers. Groups should lean on the DAT fields where they can.

## Not part of this plan, still open from the same evening

Windower addons' plain `coroutine.yield()` now carries on in the same frame (up to 1 ms) instead of at the next one:
FindAll's 8-second search. Changed in `src/core/lua/vana.lua`, `net.lua`, `compat/windower.lua`; syntax-checked, not
built, not in Debug, untested.
