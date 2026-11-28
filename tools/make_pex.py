"""Writes a compiled Papyrus script (.pex) for an empty script that extends another.

MCM Helper needs a config script extending MCM_ConfigBase, even when the
menu is driven entirely by config.json; it doesn't need any code of its own.
This writes the same file the Papyrus compiler would produce for

    Scriptname HOC_MCM extends MCM_ConfigBase

without needing the Creation Kit. Format: Skyrim .pex v3.2, big-endian
(https://en.uesp.net/wiki/Skyrim_Mod:Compiled_Script_File_Format).

Usage: python make_pex.py <output.pex> [ScriptName] [ParentName]
"""

import struct
import sys


def wstring(text: str) -> bytes:
    data = text.encode("cp1252")
    return struct.pack(">H", len(data)) + data


def build(name: str, parent: str, source: str) -> bytes:
    strings = [name, parent, "", "hidden", "conditional"]
    index = {s: i for i, s in enumerate(strings)}

    header = struct.pack(">IBBHQ", 0xFA57C0DE, 3, 2, 1, 0)
    header += wstring(source) + wstring("") + wstring("")

    table = struct.pack(">H", len(strings)) + b"".join(wstring(s) for s in strings)
    debug = struct.pack(">B", 0)  # no debug info
    user_flags = struct.pack(">H", 2) + struct.pack(">HB", index["hidden"], 0) + struct.pack(">HB", index["conditional"], 1)

    object_data = struct.pack(
        ">HHIH",
        index[parent],  # parent class
        index[""],      # docstring
        0,              # user flags
        index[""],      # auto state name
    )
    object_data += struct.pack(">H", 0)  # variables
    object_data += struct.pack(">H", 0)  # properties
    object_data += struct.pack(">H", 1) + struct.pack(">HH", index[""], 0)  # one empty state, no functions
    objects = struct.pack(">H", 1) + struct.pack(">HI", index[name], len(object_data) + 4) + object_data

    return header + table + debug + user_flags + objects


def main() -> None:
    out = sys.argv[1]
    name = sys.argv[2] if len(sys.argv) > 2 else "HOC_MCM"
    parent = sys.argv[3] if len(sys.argv) > 3 else "MCM_ConfigBase"
    with open(out, "wb") as f:
        f.write(build(name, parent, f"{name}.psc"))


if __name__ == "__main__":
    main()
