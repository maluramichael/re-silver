"""Prüft, ob ein Setup samt aller eingebetteten PEs unter Windows XP SP3 lädt: x86, OS- und Subsystem-Version
höchstens 5.1, jede importierte Funktion steht in xp_exports.txt (Exporte der DLLs vom XP-SP3-Datenträger) oder
kommt aus einer DLL, die dasselbe Setup mitbringt.

    python -I tools/xp_check.py .local/bin/re-x-setup.exe
    python -I tools/xp_check.py --skip DDraw.dll,D3DImm.dll .local/bin/re-x-setup.exe

--skip: mitgelieferte Dritt-DLLs, die das Setup erst ab Windows 7/8 installiert (Name aus der Exporttabelle).
Bei ihnen wird nur x86 geprüft. Dass das Setup sie unter XP wirklich nicht ablegt, prüft dieses Skript nicht.

    python -I tools/xp_check.py --gen <Ordner mit XP-DLLs>    # xp_exports.txt neu erzeugen

Gefunden werden nur unkomprimiert eingebettete PEs (RCDATA). Wer Nutzdaten packt, prüft die Dateien vor dem
Packen mit. Rückgabe 1 bei jedem Befund. HANDBUCH.md Abschnitt 1.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

EXPORTS = Path(__file__).with_name("xp_exports.txt")
# DLLs, die --gen einliest. Fehlt eine, meldet die Prüfung "DLL ... gibt es nicht in der XP-Liste": hier ergänzen,
# mit demselben Datenträger neu erzeugen.
SYSTEM_DLLS = (
    "advapi32 avifil32 comctl32 comdlg32 crypt32 d3d8 d3d9 dbghelp ddraw dinput dinput8 dsound gdi32 glu32 imm32 "
    "iphlpapi kernel32 msacm32 msimg32 msvcrt msvfw32 ntdll ole32 oleaut32 opengl32 psapi rpcrt4 secur32 setupapi "
    "shell32 shfolder shlwapi user32 userenv uxtheme version wininet winmm wintrust ws2_32 wsock32"
).split()


class Pe:
    """Gerade genug PE (32 und 64 Bit): Maschine, Versionen, Importe, Exporte."""

    def __init__(self, data: bytes):
        self.d = data
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        self.machine, nsec = struct.unpack_from("<HH", data, pe + 4)
        optsize = struct.unpack_from("<H", data, pe + 20)[0]
        self.opt = pe + 24
        self.wide = struct.unpack_from("<H", data, self.opt)[0] == 0x20B
        self.os_version = struct.unpack_from("<HH", data, self.opt + 40)
        self.subsystem = struct.unpack_from("<HH", data, self.opt + 48)
        self.sections = []
        for i in range(nsec):
            size, va, rawsize, raw = struct.unpack_from("<IIII", data, self.opt + optsize + 40 * i + 8)
            self.sections.append((va, max(size, rawsize), raw))

    def off(self, rva: int) -> int:
        for va, size, raw in self.sections:
            if va <= rva < va + size:
                return rva - va + raw
        raise ValueError(f"RVA {rva:#x} liegt in keiner Sektion")

    def text(self, rva: int) -> str:
        start = self.off(rva)
        return self.d[start : self.d.index(b"\0", start)].decode("latin-1")

    def directory(self, index: int) -> int:
        count = struct.unpack_from("<I", self.d, self.opt + (108 if self.wide else 92))[0]
        if index >= count:
            return 0
        return struct.unpack_from("<I", self.d, self.opt + (112 if self.wide else 96) + 8 * index)[0]

    def u32s(self, rva: int, count: int, code: str = "I") -> tuple[int, ...]:
        return struct.unpack_from(f"<{count}{code}", self.d, self.off(rva)) if count else ()

    def exports(self) -> tuple[str, list[tuple[int, str]]]:
        """DLL-Name und je Export (Ordinal, Name oder "")."""
        rva = self.directory(0)
        if not rva:
            return "", []
        name, base, nfunc, nname, funcs, names, ords = struct.unpack_from("<7I", self.d, self.off(rva) + 12)
        named: dict[int, list[str]] = {}
        for text_rva, index in zip(self.u32s(names, nname), self.u32s(ords, nname, "H")):
            named.setdefault(index, []).append(self.text(text_rva))
        out = [(base + i, n) for i, f in enumerate(self.u32s(funcs, nfunc)) if f for n in named.get(i, [""])]
        return self.text(name), out

    def imports(self) -> list[tuple[str, str]]:
        rva = self.directory(1)
        if not rva:
            return []
        out, descriptor = [], self.off(rva)
        step, flag, code = (8, 1 << 63, "<Q") if self.wide else (4, 1 << 31, "<I")
        while True:
            lookup, _, _, name, first = struct.unpack_from("<5I", self.d, descriptor)
            if not name:
                return out
            dll, thunk = self.text(name).lower(), self.off(lookup or first)
            while value := struct.unpack_from(code, self.d, thunk)[0]:
                out.append((dll, f"#{value & 0xFFFF}" if value & flag else self.text((value & 0x7FFFFFFF) + 2)))
                thunk += step
            descriptor += 20


def find_pes(data: bytes) -> list[int]:
    """Anfang jeder PE-Datei in den Daten: das Setup selbst und alles, was unkomprimiert darin liegt."""
    found, pos = [], data.find(b"MZ")
    while pos >= 0:
        if pos + 0x40 <= len(data):
            pe = pos + struct.unpack_from("<I", data, pos + 0x3C)[0]
            if (data[pe : pe + 4] == b"PE\0\0" and pe + 26 <= len(data)
                    and struct.unpack_from("<H", data, pe + 24)[0] in (0x10B, 0x20B)):
                found.append(pos)
        pos = data.find(b"MZ", pos + 2)
    return found


def symbols(exports: list[tuple[int, str]]) -> set[str]:
    return {f"#{o}" for o, _ in exports} | {n for _, n in exports if n}


def load_xp(path: Path = EXPORTS) -> dict[str, set[str]]:
    table: dict[str, set[str]] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        dll, ordinal, name = line.split("\t")
        table.setdefault(dll, set()).update({f"#{ordinal}", name} - {""})
    return table


def check(data: bytes, xp: dict[str, set[str]], skip: set[str] = frozenset()) -> list[tuple[str, list[str], bool]]:
    """Je PE: (Beschreibung, Befunde, übersprungen)."""
    pes, shipped = [], {}
    for start in find_pes(data):
        try:
            pe = Pe(data[start:])
            name, exports = pe.exports()
            pes.append((start, name, pe, pe.imports()))
        except (ValueError, struct.error) as error:
            pes.append((start, "", None, str(error)))
            continue
        if name:
            shipped.setdefault(name.lower(), set()).update(symbols(exports))
    results = []
    for start, name, pe, imports in pes:
        label = f"{start:#x} {name or 'ohne Exportname'}"
        if pe is None:
            results.append((label, [f"nicht lesbar: {imports}"], False))
            continue
        problems = [] if pe.machine == 0x14C else [f"nicht x86 (Maschine {pe.machine:#x})"]
        if name.lower() in skip:
            results.append((label, problems, True))
            continue
        for title, version in (("Subsystem", pe.subsystem), ("OS", pe.os_version)):
            if version > (5, 1):
                problems.append(f"{title}-Version {version[0]}.{version[1]} (XP braucht höchstens 5.1)")
        # ponytail: Delay-Importe werden nicht aufgelöst, nur gemeldet; auflösen, sobald ein Setup welche braucht.
        if pe.directory(13):
            problems.append("Delay-Importe, nicht geprüft")
        for dll, function in imports:
            allowed = xp.get(dll, set()) | shipped.get(dll, set())
            if not allowed:
                problem = f"DLL {dll} gibt es nicht in der XP-Liste"
            elif function not in allowed:
                problem = f"{dll}!{function} fehlt unter XP"
            else:
                continue
            if problem not in problems:
                problems.append(problem)
        results.append((label, problems, False))
    return results


def generate(folder: Path, out: Path = EXPORTS) -> int:
    files = {p.name.lower(): p for p in folder.iterdir()}
    missing = [d for d in SYSTEM_DLLS if f"{d}.dll" not in files]
    if missing:
        print(f"fehlen in {folder}: {', '.join(missing)}")
        return 1
    lines = ["# Exporte der System-DLLs von Windows XP SP3 x86 (Microsoft-Datenträger x14-80444, Ordner I386):",
             "# DLL, Ordinal, Name. Erzeugt mit xp_check.py --gen, nicht von Hand ändern."]
    for dll in SYSTEM_DLLS:
        pe = Pe(files[f"{dll}.dll"].read_bytes())
        if pe.machine != 0x14C or pe.os_version != (5, 1):
            print(f"{dll}.dll ist nicht von XP x86 (OS {pe.os_version}, Maschine {pe.machine:#x})")
            return 1
        lines += [f"{dll}.dll\t{ordinal}\t{name}" for ordinal, name in pe.exports()[1]]
    out.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{out}: {len(lines) - 2} Exporte aus {len(SYSTEM_DLLS)} DLLs")
    return 0


def main(argv: list[str]) -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    if len(argv) == 2 and argv[0] == "--gen":
        return generate(Path(argv[1]))
    skip: set[str] = set()
    if argv[:1] == ["--skip"] and len(argv) > 1:
        skip = {n.strip().lower() for n in argv[1].split(",") if n.strip()}
        argv = argv[2:]
    if not argv:
        print(__doc__)
        return 1
    xp, failed = load_xp(), False
    for file in argv:
        results = check(Path(file).read_bytes(), xp, skip)
        bad = not results or any(problems for _, problems, _ in results)
        failed |= bad
        print(f"{file}: {'FEHLER' if bad else 'XP ok'} ({len(results)} PE)")
        for label, problems, skipped in results:
            print(f"  {label}: {'FEHLER' if problems else 'übersprungen' if skipped else 'ok'}")
            for problem in problems:
                print(f"    {problem}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
