"""uv run --no-project python -I tools/test_xp_check.py"""

from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import xp_check  # noqa: E402

BASE = 0x1000  # RVA der einzigen Sektion
RAW = 0x200


def pe(imports=(), exports=(), name="", machine=0x14C, subsystem=(5, 1), delay=False) -> bytes:
    """Kleinste PE mit Import- und Exporttabelle; imports: [(dll, [Name oder Ordinal])], exports: Namen."""
    wide = machine != 0x14C
    body = bytearray()

    def add(blob: bytes) -> int:
        rva = BASE + len(body)
        body.extend(blob)
        return rva

    export_rva = import_rva = 0
    if name:
        names = [add(e.encode() + b"\0") for e in exports]
        funcs = add(struct.pack(f"<{len(names)}I", *[BASE] * len(names)))
        table = add(struct.pack(f"<{len(names)}I", *names))
        ords = add(struct.pack(f"<{len(names)}H", *range(len(names))))
        own = add(name.encode() + b"\0")
        export_rva = add(struct.pack("<IIHHIIIIIII", 0, 0, 0, 0, own, 1, len(names), len(names), funcs, table, ords))
    if imports:
        code, flag = ("<Q", 1 << 63) if wide else ("<I", 1 << 31)
        descriptors = b""
        for dll, functions in imports:
            thunks = [flag | f if isinstance(f, int) else add(b"\0\0" + f.encode() + b"\0") for f in functions]
            lookup = add(b"".join(struct.pack(code, t) for t in thunks + [0]))
            descriptors += struct.pack("<5I", lookup, 0, 0, add(dll.encode() + b"\0"), lookup)
        import_rva = add(descriptors + bytes(20))
    opt = bytearray(240 if wide else 224)
    struct.pack_into("<H", opt, 0, 0x20B if wide else 0x10B)
    struct.pack_into("<HH", opt, 40, *subsystem)
    struct.pack_into("<HH", opt, 48, *subsystem)
    dirs = 112 if wide else 96
    struct.pack_into("<I", opt, dirs - 4, 16)
    for index, rva in ((0, export_rva), (1, import_rva), (13, BASE if delay else 0)):
        struct.pack_into("<I", opt, dirs + 8 * index, rva)
    head = bytearray(b"MZ" + bytes(0x3A) + struct.pack("<I", 0x40))
    head += b"PE\0\0" + struct.pack("<HHIIIHH", machine, 1, 0, 0, 0, len(opt), 0) + opt
    head += b".data\0\0\0" + struct.pack("<IIII", len(body), BASE, len(body), RAW) + bytes(16)
    return bytes(head.ljust(RAW, b"\0") + body)


XP = {"kernel32.dll": {"CreateFileW", "#1"}, "comctl32.dll": {"InitCommonControls", "#17"}}
GOOD = [("KERNEL32.dll", ["CreateFileW"]), ("COMCTL32.dll", [17])]


def problems(data: bytes, skip=frozenset()) -> list[str]:
    return [p for _, found, _ in xp_check.check(data, XP, set(skip)) for p in found]


class Check(unittest.TestCase):
    def test_ok(self):
        self.assertEqual(problems(pe(GOOD)), [])

    def test_x64_with_imports(self):
        found = problems(pe([("bcrypt.dll", ["BCryptGenRandom"])], machine=0x8664, subsystem=(6, 0)))
        self.assertIn("nicht x86 (Maschine 0x8664)", found)
        self.assertIn("DLL bcrypt.dll gibt es nicht in der XP-Liste", found)

    def test_subsystem_vista(self):
        self.assertEqual(len(problems(pe(GOOD, subsystem=(6, 0)))), 2)

    def test_missing_function_and_ordinal(self):
        self.assertEqual(problems(pe([("kernel32.dll", ["InitializeSRWLock", 999])])),
                         ["kernel32.dll!InitializeSRWLock fehlt unter XP", "kernel32.dll!#999 fehlt unter XP"])

    def test_delay_imports(self):
        self.assertEqual(problems(pe(GOOD, delay=True)), ["Delay-Importe, nicht geprüft"])

    def test_embedded_pe_is_found(self):
        data = pe(GOOD) + b"MZ muell" + pe(GOOD, subsystem=(6, 0))
        self.assertEqual(len(xp_check.check(data, XP)), 2)
        self.assertEqual(len(problems(data)), 2)

    def test_shipped_dll_satisfies_imports(self):
        data = pe([("own.dll", ["Run"])]) + pe(name="Own.dll", exports=["Run"])
        self.assertEqual(problems(data), [])
        self.assertEqual(problems(pe([("own.dll", ["Run"])])), ["DLL own.dll gibt es nicht in der XP-Liste"])

    def test_skip_by_export_name_only(self):
        voodoo = pe(GOOD, name="DDraw.dll", subsystem=(6, 0))
        self.assertEqual(len(problems(voodoo)), 2)
        self.assertEqual(problems(voodoo, {"ddraw.dll"}), [])
        self.assertEqual(len(problems(pe(GOOD, subsystem=(6, 0)), {"ddraw.dll"})), 2)

    def test_no_pe_is_not_ok(self):
        self.assertEqual(xp_check.check(b"kein Programm", XP), [])


class List(unittest.TestCase):
    def test_checked_in_list(self):
        xp = xp_check.load_xp()
        self.assertEqual(sorted(xp), sorted(f"{d}.dll" for d in xp_check.SYSTEM_DLLS))
        self.assertIn("CreateFileW", xp["kernel32.dll"])
        self.assertIn("#17", xp["comctl32.dll"])
        self.assertNotIn("InitializeSRWLock", xp["kernel32.dll"])
        self.assertNotIn("SetProcessDPIAware", xp["user32.dll"])


if __name__ == "__main__":
    unittest.main()
