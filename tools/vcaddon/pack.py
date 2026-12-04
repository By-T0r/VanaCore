#!/usr/bin/env python3
"""Builds a VanaCore addon package (.vcaddon) from an addon's or a plugin's folder, or checks one.

    pack.py <folder> [-o <dir>] [--title T] [--version V]   writes <dir>/<name>-<version>.vcaddon (default: beside the folder)
    pack.py --check <file.vcaddon> ...     says whether VanaCore would install each, and what it would show

The folder is a VanaCore addon: <name>/<name>.lua, its `addon.name` the folder's name. Its manifest (addon.json, at the
package's root) comes from the Lua's header (addon.version, addon.author, addon.desc, addon.link); an addon.json in the
folder adds to it or overrides it (title, homepage, min_vanacore). The same rules as the launcher's publishing
(CatsAndBoats/cexi-addons .github/scripts/publish_r2.py) and VanaCore's installer (src/core/addonpkg.cpp) apply: only the
file types addons ship, 32 MB a file, 256 MB in all, 5000 files, no symlinks, names Windows can hold. The format is in
README.md beside this script.

A folder with <name>.dll and no <name>.lua is a plugin: an Ashita or a Windower one, told by what the DLL exports. Its
manifest is plugin.json (addon.json's fields, "kind": "plugin"); its version, author and description come from a
plugin.json (or addon.json) in the folder, which stays out of the package's folder, or --version, a DLL having no header
to read them from. .dll files may be in it.

The package is the same bytes for the same files (sorted, fixed dates), so a rebuild of an unchanged addon doesn't
differ. Python 3.8 or later, nothing else.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import zipfile

FORMAT = 1
ALLOWED_EXTENSIONS = {
    ".lua", ".json", ".xml", ".xaml", ".txt", ".md", ".csv", ".ini", ".cfg", ".yml", ".yaml", ".tbl", ".addon",
    ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".ico",
    ".ttf", ".otf",
    ".wav", ".ogg", ".mp3",
    ".html", ".htm", ".css",
}
ALLOWED_BARE_NAMES = {"license", "licence", "copying", "notice", "authors", "contributors", "changelog", "readme", "version"}
SKIPPED_NAMES = {"thumbs.db", "desktop.ini", ".ds_store", "__macosx"}
RESERVED = {"vana", "keybinds", "freecam", "mcp", "hello", "libs", "apiexplorer", "plates", "sendkey", "minparty",
            "loadscreen", "vanastore", "customcolors", "vanacam"}
DEVICES = {"con", "prn", "aux", "nul"} | {f"com{i}" for i in range(1, 10)} | {f"lpt{i}" for i in range(1, 10)}
MAX_FILE_BYTES = 32 * 1024 * 1024
MAX_ADDON_BYTES = 256 * 1024 * 1024
MAX_FILES = 5000
NAME_RE = re.compile(r"^[A-Za-z0-9_\-][A-Za-z0-9_.\-]{0,63}$")
FIXED_DATE = (2020, 1, 1, 0, 0, 0)
MANIFESTS = ("addon.json", "plugin.json")  # at a package's root: an addon's or a plugin's, and a plugin's alone
MANIFEST_FIELDS = ("format", "name", "version", "title", "author", "description", "homepage", "min_vanacore", "kind")


class Problem(Exception):
    pass


def lua_header(text: str) -> dict:
    """addon.<key> = '<value>' lines near the top of an addon's Lua."""
    found = {}
    for m in re.finditer(r"""^[ \t]*addon\.(name|version|author|desc|link)[ \t]*=[ \t]*(['"])(.*?)\2""", text[:65536], re.M):
        found.setdefault(m.group(1), m.group(3))
    return found


def dll_exports(data: bytes) -> set[str]:
    """The names a 32-bit DLL exports, from its PE headers and export table (addonpkg.cpp's dll_exports)."""
    def num(at: int, n: int) -> int:
        return int.from_bytes(data[at:at + n], "little") if 0 <= at and at + n <= len(data) else 0
    pe = num(0x3C, 4)
    if len(data) < 0x200 or data[:2] != b"MZ" or pe > len(data) - 0x100 or num(pe, 4) != 0x4550 or not num(pe + 22, 2) & 0x2000:
        raise Problem("isn't a DLL")
    opt = pe + 24
    if num(pe + 4, 2) != 0x14C or num(opt, 2) != 0x10B:
        raise Problem("isn't a 32-bit DLL (the game is a 32-bit program)")
    sections = opt + num(pe + 20, 2)

    def in_file(rva: int) -> int:
        for i in range(num(pe + 6, 2)):
            s = sections + i * 40
            start = num(s + 12, 4)
            if start <= rva < start + num(s + 16, 4):
                return min(num(s + 20, 4) + rva - start, len(data))
        return len(data)
    table = in_file(num(opt + 96, 4)) if num(opt + 92, 4) else len(data)
    names_at = in_file(num(table + 32, 4))
    names = set()
    for i in range(min(num(table + 24, 4), 4096)):
        at = in_file(num(names_at + i * 4, 4))
        end = data.find(b"\0", at) if at < len(data) else -1
        if end != -1 and end - at <= 128:
            names.add(data[at:end].decode("latin-1"))
    return names


def plugin_host(name: str, data: bytes) -> str:
    """Whose plugin <name>.dll is: "ashita" or "windower", by the functions each one's host asks a plugin for."""
    try:
        names = dll_exports(data)
    except Problem as e:
        raise Problem(f"{name}.dll {e}")
    if {"expCreatePlugin", "expGetInterfaceVersion"} <= names:
        return "ashita"
    if {"CreateInstance", "GetInterfaceVersion"} <= names:
        return "windower"
    raise Problem(f"{name}.dll isn't an Ashita or Windower plugin (it has neither's functions)")


def part_problem(part: str) -> str | None:
    if not part:
        return "has an empty folder name in its path"
    if part in (".", ".."):
        return "reaches outside its folder"
    if part[-1] in ". " or part[0] == " ":
        return "has a name Windows can't hold"
    if part.split(".")[0].lower() in DEVICES:
        return "is named for a Windows device"
    if any(c in part for c in '\\:*?"<>|') or any(ord(c) < 32 or ord(c) == 127 for c in part):
        return "has a character Windows can't hold in a name"
    return None


def file_problem(rel: str, size: int, plugin: bool = False) -> str | None:
    """Why a file (its path inside the addon's folder, '/' between parts) can't be in a package. A plugin's may be a .dll."""
    for part in rel.split("/"):
        why = part_problem(part)
        if why:
            return why
    name = rel.split("/")[-1].lower()
    ext = os.path.splitext(name)[1]
    if not (ext in ALLOWED_EXTENSIONS or (ext == "" and name in ALLOWED_BARE_NAMES) or (plugin and ext == ".dll")):
        return f"isn't a kind of file {'plugins' if plugin else 'addons'} ship ({ext or name})"
    if size > MAX_FILE_BYTES:
        return f"is {size:,} bytes, over the 32 MB a file may be"
    return None


def skipped(name: str) -> bool:
    return name.startswith(".") or name.lower() in SKIPPED_NAMES


def gather(folder: str, name: str, plugin: bool = False) -> list[tuple[str, str]]:
    """The addon's files: (path in the package, path on disk), sorted. Raises Problem listing every one found. A plugin's
    own plugin.json or addon.json (its details for the manifest) stays out."""
    problems, files, seen, total = [], [], set(), 0
    for dirpath, dirs, names in os.walk(folder):
        dirs[:] = sorted(d for d in dirs if not skipped(d))
        for file in sorted(names):
            if skipped(file):
                continue
            full = os.path.join(dirpath, file)
            rel = os.path.relpath(full, folder).replace(os.sep, "/")
            if plugin and rel.lower() in MANIFESTS:
                continue
            if os.path.islink(full):
                problems.append(f"{rel}: a symlink")
                continue
            size = os.path.getsize(full)
            why = file_problem(rel, size, plugin)
            if why:
                problems.append(f"{rel} {why}")
            if rel.lower() in seen:
                problems.append(f"{rel}: another file has the same name but for case, which Windows can't hold")
            seen.add(rel.lower())
            total += size
            files.append((f"{name}/{rel}", full))
    if total > MAX_ADDON_BYTES:
        problems.append(f"{total:,} bytes in all, over the 256 MB {'a plugin' if plugin else 'an addon'} may be")
    if len(files) > MAX_FILES:
        problems.append(f"{len(files)} files, over the {MAX_FILES} a package may hold")
    if problems:
        raise Problem("\n  ".join(["it can't be packed:"] + problems))
    return files


def is_plugin(folder: str, name: str) -> bool:
    """A plugin's folder: it has a plugin.json, or its addon.json says "kind": "plugin", or says no kind and there's
    <name>.dll and no <name>.lua."""
    kind = None
    own = os.path.join(folder, "addon.json")
    if os.path.isfile(os.path.join(folder, "plugin.json")):
        return True
    if os.path.isfile(own):
        try:
            with open(own, encoding="utf-8") as f:
                extra = json.load(f)
            kind = extra.get("kind") if isinstance(extra, dict) else None
        except (OSError, ValueError):
            pass  # (manifest_for says what's wrong with it)
    if kind:
        return kind == "plugin"
    return os.path.isfile(os.path.join(folder, name + ".dll")) and not os.path.isfile(os.path.join(folder, name + ".lua"))


def manifest_for(folder: str, name: str, title: str | None = None, version: str | None = None, plugin: bool = False) -> dict:
    header = {}
    if plugin:
        main = os.path.join(folder, name + ".dll")
        if not os.path.isfile(main):
            raise Problem(f"there's no {name}/{name}.dll, the plugin itself")
        with open(main, "rb") as f:
            plugin_host(name, f.read())  # (raises when it's neither's)
    else:
        main = os.path.join(folder, name + ".lua")
        if not os.path.isfile(main):
            raise Problem(f"there's no {name}/{name}.lua, the file VanaCore loads")
        with open(main, "rb") as f:
            header = lua_header(f.read(65536).decode("utf-8", "replace"))
        if header.get("name") not in (None, name):
            raise Problem(f"{name}.lua says addon.name = {header['name']!r}: it must be the folder's name, {name!r}")
    manifest = {"format": FORMAT, "name": name, "version": header.get("version", ""), "author": header.get("author", ""),
                "description": header.get("desc", ""), "homepage": header.get("link", "")}
    if plugin:
        manifest["kind"] = "plugin"
    own = os.path.join(folder, "addon.json")
    if plugin and os.path.isfile(os.path.join(folder, "plugin.json")):
        if os.path.isfile(own):
            raise Problem("it has a plugin.json and an addon.json: keep one")
        own = os.path.join(folder, "plugin.json")
    file = os.path.basename(own)
    if os.path.isfile(own):
        with open(own, encoding="utf-8") as f:
            extra = json.load(f)
        if not isinstance(extra, dict):
            raise Problem(f"its {file} isn't a JSON object")
        unknown = sorted(set(extra) - set(MANIFEST_FIELDS))
        if unknown:
            raise Problem(f"its {file} has fields a manifest hasn't: {', '.join(unknown)}")
        if extra.get("name", name) != name:
            raise Problem(f"its {file} names it {extra['name']!r}, not the folder's {name!r}")
        manifest.update({k: v for k, v in extra.items() if v is not None})
    if title:
        manifest["title"] = title
    if version:
        manifest["version"] = version
    if manifest.get("kind", "vanacore") != ("plugin" if plugin else "vanacore"):
        raise Problem(f"its {file} says kind {manifest['kind']!r}: a package holds a VanaCore addon (\"vanacore\") or a plugin (\"plugin\")")
    if not manifest["version"]:
        raise Problem(f"no version: pass --version, or set \"version\" in {name}/plugin.json" if plugin else
                      f"no version: set addon.version in {name}.lua (or \"version\" in addon.json)")
    if manifest.get("homepage") and not re.match(r"^https?://", manifest["homepage"]):
        raise Problem("the homepage (addon.link) must start with https:// or http://")
    return {k: v for k, v in manifest.items() if v not in ("", None)}


def pack(folder: str, out_dir: str | None, title: str | None = None, version: str | None = None) -> str:
    folder = os.path.abspath(folder.rstrip("/\\"))
    name = os.path.basename(folder)
    if not os.path.isdir(folder):
        raise Problem(f"{folder} isn't a folder")
    if not NAME_RE.match(name) or ".." in name:
        raise Problem(f"{name!r} isn't a name VanaCore can load (letters, digits, _ - and ., at most 64)")
    plugin = is_plugin(folder, name)
    if not plugin and name.lower() in RESERVED:
        raise Problem(f"{name} is one of VanaCore's own addons: a package can't replace it")
    manifest = manifest_for(folder, name, title, version, plugin)
    files = gather(folder, name, plugin)
    safe_version = re.sub(r"[^A-Za-z0-9._-]", "_", manifest["version"])
    target = os.path.join(out_dir or os.path.dirname(folder), f"{name}-{safe_version}.vcaddon")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    temp = target + ".part"
    with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        def add(arcname: str, data: bytes) -> None:
            info = zipfile.ZipInfo(arcname, FIXED_DATE)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 0  # (FAT: no Unix mode bits)
            info.external_attr = 0x20  # (archive)
            z.writestr(info, data)
        add("plugin.json" if plugin else "addon.json", (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
        for arcname, full in files:
            with open(full, "rb") as f:
                add(arcname, f.read())
    os.replace(temp, target)
    return target


def check(path: str) -> dict:
    """What VanaCore's installer reads from a package; raises Problem when it would refuse it."""
    with zipfile.ZipFile(path) as z:
        infos = [i for i in z.infolist() if not any(p.lower() in SKIPPED_NAMES for p in i.filename.split("/"))
                 and not i.filename.split("/")[-1].startswith("._")]
        if len(infos) > MAX_FILES:
            raise Problem(f"{len(infos)} files, over the {MAX_FILES} a package may hold")
        names = {i.filename for i in infos}
        own = [m for m in MANIFESTS if m in names]
        if len(own) > 1:
            raise Problem("it has an addon.json and a plugin.json: a package holds an addon or a plugin, not both")
        if own:
            manifest = json.loads(z.read(own[0]).decode("utf-8"))
            if own[0] == "plugin.json":
                if manifest.get("kind") not in (None, "", "plugin"):
                    raise Problem(f"its plugin.json says kind {manifest['kind']!r}: a plugin.json is a plugin's")
                manifest["kind"] = "plugin"
        else:
            tops = {i.filename.split("/")[0] for i in infos}
            if len(tops) != 1:
                raise Problem("no addon.json or plugin.json and no single folder")
            manifest = {"name": tops.pop()}
        name = manifest.get("name", "")
        kind = manifest.get("kind") or ("plugin" if f"{name}/{name}.dll" in names and f"{name}/{name}.lua" not in names
                                        else "vanacore")
        if manifest.get("format", 1) != 1 or kind not in ("vanacore", "plugin"):
            raise Problem("not a format-1 package of a VanaCore addon or a plugin")
        plugin = kind == "plugin"
        if not NAME_RE.match(name) or ".." in name or (not plugin and name.lower() in RESERVED):
            raise Problem(f"{name!r} can't be a package's addon")
        total, seen = 0, set()
        for i in infos:
            n = i.filename
            if n in MANIFESTS:
                continue
            if i.flag_bits & 1:
                raise Problem(f"{n} is encrypted")
            if i.compress_type not in (0, 8):
                raise Problem(f"{n} is packed with method {i.compress_type}")
            if (i.create_system == 3) and ((i.external_attr >> 16) & 0o170000) == 0o120000:
                raise Problem(f"{n} is a symbolic link")
            if n.startswith("/") or (len(n) > 1 and n[1] == ":"):
                raise Problem(f"{n} is an absolute path")
            parts = n.rstrip("/").split("/")
            if parts[0] != name or (len(parts) < 2 and not n.endswith("/")):
                raise Problem(f"{n} is outside the addon's folder")
            if n.endswith("/"):
                continue
            why = file_problem("/".join(parts[1:]), i.file_size, plugin)
            if why:
                raise Problem(f"{n} {why}")
            if n.lower() in seen:
                raise Problem(f"{n} is in it twice")
            seen.add(n.lower())
            total += i.file_size
        main = f"{name}/{name}" + (".dll" if plugin else ".lua")
        if main not in names:
            raise Problem(f"no {main}")
        if total > MAX_ADDON_BYTES:
            raise Problem("over 256 MB unpacked")
        bad = z.testzip()
        if bad:
            raise Problem(f"{bad} is damaged")
        manifest["files"], manifest["bytes"] = len(seen), total
        manifest["holds"] = f"{plugin_host(name, z.read(main)).capitalize()} plugin" if plugin else "addon"
        return manifest


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("paths", nargs="+", help="an addon's or a plugin's folder (to pack) or, with --check, .vcaddon files")
    ap.add_argument("-o", "--out", help="where the .vcaddon goes (default: beside the addon's folder)")
    ap.add_argument("--title", help="the name the install prompt shows (default: addon.json's title, else the folder's name)")
    ap.add_argument("--version", help="its version (default: the Lua's addon.version, or addon.json's; a plugin needs one of the two)")
    ap.add_argument("--check", action="store_true", help="check .vcaddon files instead of packing")
    args = ap.parse_args()
    failed = False
    for path in args.paths:
        try:
            if args.check:
                m = check(path)
                print(f"{path}: ok - {m.get('title', m['name'])} {m.get('version', '(no version)')}"
                      f" by {m.get('author', '?')}, {m['holds']}, {m['files']} files, {m['bytes']:,} bytes")
            else:
                target = pack(path, args.out, args.title, args.version)
                m = check(target)
                print(f"{target}: {m['name']} {m['version']}, {m['holds']}, {m['files']} files, {m['bytes']:,} bytes unpacked,"
                      f" {os.path.getsize(target):,} packed")
        except (Problem, zipfile.BadZipFile, json.JSONDecodeError, OSError) as e:
            print(f"{path}: {e}", file=sys.stderr)
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
