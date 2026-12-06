"""LuaCore.dll's names against Windower's: VanaCore's LuaCore.dll must export the Lua C API Windower's LuaCore.dll
exports, no more and no less, and the list both sides build from (src/shared/vanacore/luacore_api.h) must be that list.
paritymod.dll, linked to LuaCore.dll's import library, must import every one of them (so the parity run calls them all).

    python -I luacore_exports.py <VanaCore's LuaCore.dll> <paritymod.dll> <luacore_api.h> [<Windower's LuaCore.dll>]
"""
import hashlib
import re
import struct
import sys

# Windower's LuaCore.dll is a Windower plugin too: these two are the plugin's, not Lua's
WINDOWER_PLUGIN_EXPORTS = {"CreateInstance", "GetInterfaceVersion"}
VANACORE_OWN_EXPORTS = {"VanaCoreLuaBind"}


class Pe:
    def __init__(self, path):
        self.data = open(path, "rb").read()
        d = self.data
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        if d[pe:pe + 4] != b"PE\0\0" or struct.unpack_from("<H", d, pe + 4)[0] != 0x14C:
            raise SystemExit(f"{path}: not a 32-bit x86 PE file")
        count = struct.unpack_from("<H", d, pe + 6)[0]
        optional = pe + 24
        size = struct.unpack_from("<H", d, pe + 20)[0]
        self.dirs = optional + 96
        self.sections = [struct.unpack_from("<8sIIII", d, optional + size + i * 40) for i in range(count)]

    def offset(self, rva):
        for _, vsize, va, rsize, raw in self.sections:
            if va <= rva < va + max(vsize, rsize):
                return rva - va + raw
        raise ValueError(hex(rva))

    def string(self, rva):
        o = self.offset(rva)
        return self.data[o:self.data.index(b"\0", o)].decode("ascii")

    def directory(self, index):
        return struct.unpack_from("<II", self.data, self.dirs + index * 8)

    def exports(self):
        rva, _ = self.directory(0)
        o = self.offset(rva)
        count, names = struct.unpack_from("<I", self.data, o + 24)[0], struct.unpack_from("<I", self.data, o + 32)[0]
        n = self.offset(names)
        return [self.string(struct.unpack_from("<I", self.data, n + 4 * i)[0]) for i in range(count)]

    def imports(self, dll):
        rva, _ = self.directory(1)
        o = self.offset(rva)
        found = []
        while True:
            lookup, _, _, name, address = struct.unpack_from("<5I", self.data, o)
            if name == 0:
                return found
            if self.string(name).lower() == dll.lower():
                t = self.offset(lookup or address)
                while (entry := struct.unpack_from("<I", self.data, t)[0]) != 0:
                    found.append(f"#{entry & 0xFFFF}" if entry & 0x80000000 else self.string(entry + 2))
                    t += 4
            o += 20


def header_list(path):
    text = open(path, encoding="utf-8").read()
    body = text[text.index("#define VANACORE_LUACORE_FUNCTIONS"):]
    body = body[:body.index("\n\n")]
    return re.findall(r"X\((\w+)\)", body)


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    ours_path, parity_path, header_path = sys.argv[1:4]
    windower_path = sys.argv[4] if len(sys.argv) > 4 else None
    failures = []

    listed = header_list(header_path)
    if len(set(listed)) != len(listed):
        failures.append(f"luacore_api.h lists a name twice: {sorted({n for n in listed if listed.count(n) > 1})}")
    ours = Pe(ours_path).exports()
    ours_lua = set(ours) - VANACORE_OWN_EXPORTS
    if not VANACORE_OWN_EXPORTS <= set(ours):
        failures.append("VanaCore's LuaCore.dll doesn't export VanaCoreLuaBind")
    if ours_lua != set(listed):
        failures.append(f"VanaCore's LuaCore.dll against luacore_api.h: extra {sorted(ours_lua - set(listed))}, "
                        f"missing {sorted(set(listed) - ours_lua)}")
    imported = set(Pe(parity_path).imports("LuaCore.dll"))
    if imported != set(listed):
        failures.append(f"paritymod.dll doesn't call every listed function: not imported {sorted(set(listed) - imported)}, "
                        f"imported but not listed {sorted(imported - set(listed))}")
    print(f"luacore_exports: VanaCore's LuaCore.dll exports {len(ours_lua)} Lua functions (+ VanaCoreLuaBind); "
          f"luacore_api.h lists {len(listed)}; paritymod.dll imports {len(imported)} of them")

    if windower_path:
        windower = Pe(windower_path)
        theirs = set(windower.exports())
        theirs_lua = theirs - WINDOWER_PLUGIN_EXPORTS
        digest = hashlib.sha256(windower.data).hexdigest()
        print(f"luacore_exports: Windower's LuaCore.dll ({len(windower.data):,} bytes, SHA-256 {digest[:8]}...{digest[-7:]}) "
              f"exports {len(theirs_lua)} Lua functions (+ {', '.join(sorted(theirs & WINDOWER_PLUGIN_EXPORTS))})")
        if theirs_lua != ours_lua:
            failures.append(f"against Windower's: VanaCore's has extra {sorted(ours_lua - theirs_lua)}, "
                            f"lacks {sorted(theirs_lua - ours_lua)}")
    else:
        print("luacore_exports: no Windower LuaCore.dll given: not compared with Windower's")

    for failure in failures:
        print(f"luacore_exports: FAIL: {failure}")
    if failures:
        sys.exit(1)
    print("luacore_exports: ok" + (": the same Lua functions as Windower's" if windower_path else ""))


if __name__ == "__main__":
    main()
