# VanaCore addon and plugin packages (.vcaddon)

One file that installs a VanaCore addon, or an Ashita or Windower plugin: a player double-clicks it (Windows), drops it
in `addons\install\`, or picks it with /vana > Addons (or Plugins) > **Install from file**. VanaCore shows what's in it
and where it came from before anything is written, then installs it and, if asked, loads it now and at every start. An
addon goes into `addons\vanacore\<name>\`; a plugin's DLL into `plugins\ashita\` or `plugins\windower\`, with the
rest of its files in a folder of its name beside it.

## Making one

```
python3 pack.py <folder> [-o <dir>] [--title "Display Name"] [--version 1.2]
python3 pack.py --check <file.vcaddon> ...
```

**An addon** is a folder `<name>\` with `<name>.lua` in it. `pack.py` reads the Lua's header (`addon.name`,
`addon.version`, `addon.author`, `addon.desc`, `addon.link`), checks the folder against the rules below, and writes
`<name>-<version>.vcaddon`.

**A plugin** is a folder `<name>\` with `<name>.dll` in it (and no `<name>.lua`), and whatever else the plugin reads:

```
MyPlugin\
  MyPlugin.dll        the plugin: goes to plugins\ashita\MyPlugin.dll (or plugins\windower\)
  plugin.json         its details for the prompt: {"version": "1.2", "author": "...", "description": "...", "homepage": "https://..."}
  images\...          its other files: go to plugins\ashita\MyPlugin\images\...
```

A DLL has no header to read, so the version comes from that `plugin.json` or `--version` (the file may be named
`addon.json` too; a folder with a `plugin.json` is a plugin's whatever else is in it). Nobody says whether it's an
Ashita or a Windower plugin: `pack.py` and VanaCore both read it from the DLL (below).

The same files always make the same bytes. `--check` says whether VanaCore would install a package and what its prompt
would show. Python 3.8 or later, no packages.

## The format

A `.vcaddon` is an ordinary zip (entries stored or deflated) holding:

```
addon.json            the manifest
<name>/<name>.lua     the addon's main file; VanaCore loads addons\vanacore\<name>\<name>.lua
<name>/...            the rest of its files
```

or, for a plugin:

```
plugin.json           the manifest (or addon.json with "kind": "plugin")
<name>/<name>.dll     the plugin; installed as plugins\<ashita|windower>\<name>.dll
<name>/...            the rest of its files; installed in plugins\<ashita|windower>\<name>\
```

Nothing else, except what Finder or Explorer adds to a zip (`__MACOSX/`, `._*`, `.DS_Store`, `Thumbs.db`,
`desktop.ini`), which is left out. A zip of the folder renamed to `.vcaddon` works too: with no `addon.json` or
`plugin.json` the folder's name is the addon's and the rest comes from its Lua header (a plugin then shows no version
or author).

### Addon or plugin

VanaCore tells which a package holds, in this order:

1. Its manifest is `plugin.json`: a plugin. (A package with both an `addon.json` and a `plugin.json` is refused.)
2. `addon.json` says `"kind": "plugin"` or `"kind": "vanacore"` (an addon).
3. It says no kind (or there's no manifest): a folder with `<name>.dll` and no `<name>.lua` is a plugin, any other an
   addon.

Whose plugin it is comes from the DLL alone, by the functions it exports, the ones each plugin host asks a DLL for:
`expCreatePlugin` and `expGetInterfaceVersion` make it an Ashita plugin, `CreateInstance` and `GetInterfaceVersion` a
Windower one. VanaCore reads them from the file's bytes inside the zip (nothing is loaded or run before the player says
yes). A DLL with neither pair, or one that isn't a 32-bit DLL, is refused.

`addon.json`, and `plugin.json` (the same fields, its `kind` always `plugin`):

| Field | | |
|-------|-|-|
| `format` | `1` | a newer format is refused with "update VanaCore" |
| `name` | required | the folder; letters, digits, `_`, `-` and `.`, at most 64, no `..`. Never the file's name |
| `version` | required by pack.py | shown, kept in `<name>\.vcaddon.json`, compared on an update |
| `title` | | what the prompt calls it (else `name`) |
| `author`, `description` | | shown in the prompt |
| `homepage` | `http(s)://` only | a link in the prompt |
| `min_vanacore` | e.g. `0.8.254` | refused on an older VanaCore |
| `kind` | `vanacore` or `plugin` | what it holds; left out, the folder's main file says ([above](#addon-or-plugin)) |

## What VanaCore refuses

Before writing anything (`src/core/addonpkg.cpp`, `zipread.cpp`):

- an entry outside `<name>/`: `..`, an absolute path, a drive letter, a backslash, a `:` (a stream);
- a name Windows can't hold: `<>:"|?*`, control characters, a device name (`CON`, `NUL`, `COM1`...), a trailing dot or
  space, two names differing only by case;
- a symbolic link, an encrypted entry, a method other than stored or deflate, a zip64 or split archive;
- a file type addons don't ship (the launcher's own list: `.lua .json .xml .txt .md .png .ttf .ogg ...`; no `.dll` or
  `.exe`; a plugin's package may hold `.dll` files, never an `.exe`), a file over 32 MB, over 256 MB unpacked, over
  5000 files, a package over 256 MB;
- a file that doesn't unpack to its listed size or checksum;
- VanaCore's own addons (`vana`, `keybinds`, `freecam`, `mcp`, `hello`, `libs`, ...), `vanastore` (VanaStore ships
  with VanaCore's build) and CatsEyeXI's `customcolors`;
- an addon folder that's there already and wasn't installed by a package (no `.vcaddon.json` in it): one the launcher
  keeps up to date, which it would put back, or one copied in by hand;
- a plugin whose DLL isn't a 32-bit Ashita or Windower plugin; one VanaCore ships (a `<name>.dll` in
  `plugins\vanacore\`); one whose DLL or folder is there already and wasn't installed by a package (no
  `plugins\<kind>\<name>\.vcaddon.json`).

Updating an addon a package installed moves the old folder to `backups\addons\<name> <version> (<time>)\` (the last
three are kept) and unloads it first if it's loaded.

Updating a plugin a package installed unloads it first if it's loaded, and moves the old DLL and folder to
`backups\plugins\<name> <version> (<time>)\` (the last three kept). What the old folder had that the new package
doesn't (the settings or cache the plugin wrote there) is copied into the new folder, so an update keeps them; a file
the package brings is never written over by an old one. **Load at every start** adds `/plugin load <name> <kind>` to
`scripts\boot.txt`.

## Where it opens

- **Windows:** the game registers `.vcaddon` for the current user at each start (the VanaCore folder started last
  wins): `rundll32 VanaCore.Core.dll,VanaCoreOpenPackage "<file>"`, so no console window shows. With a game running from
  that folder the package goes to its `addons\install\` and the game comes to the front, where /vana asks; with none,
  VanaCore's own window asks (the in-game prompt's card, drawn outside the game: Install or Not now, with Load at every
  start) and installs it for the next start.
- **From a web page (Windows):** the same start registers `vanacore://` links. A link
  `vanacore://install/https://example.com/MyAddon-1.0.vcaddon` (the package's address as it is, percent-encoded, or as
  `vanacore://install?url=<percent-encoded address>`) opens VanaCore's window, which downloads the package (https only,
  shown as it comes, Cancel stops it) and then asks as a double-click does, From showing that address. The browser asks
  first whether to open VanaCore.
- **In game, anywhere (CrossOver too):** /vana > Addons or Plugins > **Install from file** (`/vana install [file]`), and any
  `.vcaddon` dropped in `addons\install\`, looked at every second. A package offered moves to `addons\install\done\`.
