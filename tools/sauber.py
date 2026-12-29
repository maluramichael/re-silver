# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Prüft, ob der Code nach re-playbook/code/ gebaut ist, und sagt je Fund, was umzubauen ist.

Vorlage: re-playbook/templates/tools/sauber.py (code/08-pruefungen.md). Im Projekt nur den Block "Projekt" anpassen.
Nur Standardbibliothek; Aufruf mit `uv run tools/sauber.py` oder `python -I tools/sauber.py`.

  sauber.py                    alle Funde mit Auftrag, Liste auch in .local/sauber.txt
  sauber.py --files a.cpp b.h  nur diese Dateien
  sauber.py --only text        nur die Textprüfungen (Sekunden), --only tidy nur clang-tidy
  sauber.py --gate             Sperrklinke: Fehler, wenn eine Datei mehr Funde einer Regel hat als in
                               .sauber-basis.json (neue Dateien: null). clang-tidy nur über geänderte .cpp
  sauber.py --update           Basis neu schreiben; Zahlen dürfen nur sinken, --force erlaubt mehr

ARCH, FOLDERS und EXTENSIONS kommen aus tools/check.py (eine Quelle). clang-tidy braucht dessen Datenbank:
einmal `uv run --no-project python -I tools/check.py --only tidy --all`. On macOS and Linux it is the one of `sh tools/check.sh`.
There the gate also counts .sauber-basis-posix.json: what clang-tidy finds in code Windows never compiles (*_posix.cpp,
#else branches in headers). `--only tidy --update` writes it and leaves .sauber-basis.json alone.
"""

from __future__ import annotations

import argparse
import io
import json
import os
import re
import select
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path

# Projekt
ROOT = "engine"  # Ordner, unter dem die Schichten liegen
# Schichten von unten nach oben, je Eintrag Ordner unter ROOT als Regex. Eine Datei darf nur aus ihrer eigenen oder
# tieferen Schichten einbinden. Beispiel evermore:
# ["core", "codec|rom", "world", "gfx|text", "sprite|save", "scene", "platform"]
LAYERS: list[str] = ["core", "assets", "gfx|script|world", "platform|gamedata|ui", "audio|scene|net", "video", "game", "coop|mods"]  # docs/architecture.md
SKIP = r"third_party"  # ohne Prüfung (anvil kommt per FetchContent, nicht ins Repo)
MAX_LINES_CPP = 800  # code/02-aufbau.md
MAX_LINES_HEADER = 300
DUP_LINES = 8  # so viele gleiche Zeilen am Stück gelten als doppelter Code
DUP_SKIP = r"^tests/"  # Testaufbau darf sich wiederholen

BASIS = ".sauber-basis.json"
TEXT_RULE_PREFIX = "sauber-"

# Auftrag je Regel. Der erste passende Schlüssel gilt (genaue Regel oder Anfang), deshalb Genaues vor Allgemeinem.
ADVICE = {
    "sauber-datei-lang": "Datei nach Wissen teilen, nicht nach Zeilen (code/02, Komponenten)",
    "sauber-schicht": "Abhängigkeit zeigt nach oben: Schnittstelle in der unteren Schicht oder Code nach unten (code/02)",
    "sauber-doppelt": "gleichen Code einmal als Funktion, gleiches Wissen an eine Stelle (code/01, Doppelung)",
    "sauber-konstante-doppelt": "Wert an genau einer Stelle definieren, die anderen lesen ihn dort (code/01)",
    "sauber-auskommentiert": "auskommentierten Code löschen, Git hat ihn (code/05)",
    "sauber-todo": "Karte anlegen und TODO(#nr): schreiben, oder löschen (code/05)",
    "sauber-banner": "Trennlinie löschen; Abschnitte werden Funktionen oder Dateien (code/05)",
    "sauber-gedankenstrich": "Em-Dash durch Komma, Doppelpunkt oder Punkt ersetzen",
    "sauber-zeit-float": "Zeit in ganzen Ticks oder double führen, nie float (code/03, Zahlen)",
    "sauber-bool-argument": "bool-Literal am Aufruf: enum class oder Options-struct mit Namen (code/03, Parameter)",
    "sauber-paar-rueckgabe": "struct mit benannten Feldern zurückgeben statt pair/tuple (code/03, Parameter)",
    "readability-function-cognitive-complexity": "Funktion zerlegen: Wächter-Bedingungen, Teilschritte mit eigenem "
    "Zweck als Funktionen (code/04, Funktionen)",
    "readability-function-size": "Funktion kürzen: eine Aufgabe, höchstens 60 Zeilen, 3 Ebenen, 4 Parameter (code/04)",
    "readability-identifier-naming": "nach dem Namensschema umbenennen, eigener Commit (code/04, Namensschema)",
    "readability-": "vereinfachen wie gemeldet (code/04)",
    "misc-const-correctness": "const setzen (code/03, const)",
    "misc-unused": "Unbenutztes löschen (code/04, Toter Code)",
    "clang-diagnostic-unused": "Unbenutztes löschen (code/04, Toter Code)",
    "clang-diagnostic-error": "Datei übersetzt mit clang nicht: zuerst beheben, sonst fehlen ihre Funde",
    "google-explicit-constructor": "Konstruktor mit einem Argument explicit (code/03, Klassen)",
    "misc-use-internal-linkage": "nur hier gebraucht: in den anonymen Namespace der .cpp (code/02)",
    "misc-header-include-cycle": "Kreis der Header auflösen: Vorwärtsdeklaration oder Schnitt ändern (code/02)",
    "misc-definitions-in-headers": "Definition in die .cpp, oder inline bzw. constexpr (code/02)",
    "modernize-": "modernisieren wie gemeldet; clang-tidy --fix kann es (code/03)",
    "cppcoreguidelines-special-member-functions": "Rule of Zero, sonst alle fünf Sonderfunktionen (code/03, Besitz)",
    "cppcoreguidelines-init-variables": "Variable bei der Deklaration initialisieren (code/03, Zahlen)",
    "cppcoreguidelines-pro-type-member-init": "Member mit Vorgabewert an der Deklaration (code/03, Klassen)",
    "cppcoreguidelines-avoid-non-const-global-variables": "keine veränderlichen Globalen: Zustand gehört einem "
    "Objekt, das ihn übergibt (code/02, Muster)",
    "cppcoreguidelines-owning-memory": "kein rohes new/delete: unique_ptr oder Wert (code/03, Besitz)",
    "cppcoreguidelines-": "nach Core Guidelines umbauen wie gemeldet (code/03)",
}


@dataclass(frozen=True, order=True)
class Finding:
    file: str
    line: int
    rule: str
    message: str


def advice(rule: str) -> str:
    return next((text for key, text in ADVICE.items() if rule.startswith(key)), "siehe code/08-pruefungen.md")


def check_setting(check_py: str, name: str) -> str:
    match = re.search(rf'(?m)^{name}\s*=\s*"([^"]*)"', check_py)
    if not match:
        raise SystemExit(f"tools/check.py: {name} fehlt")
    return match.group(1)


# Textprüfungen je Zeile

COMMENT = re.compile(r"//(.*)$")
TOOL_MARK = re.compile(r"^(FUNCTION|EXPORT|IWYU|NOLINT|clang-format)")
# Code-Gestalt: Zuweisung oder Aufruf mit ; am Ende, Kontrollfluss mit Klammer. Deutsche Sätze mit ; zählen nicht.
CODE_IN_COMMENT = (
    re.compile(r"^[A-Za-z_][\w:.\[\]*&>-]*\s*(?:[-+*/|&^]?=[^=].*|\(.*\)|\+\+|--)\s*;$"),
    re.compile(r"^(?:if|for|while|switch)\s*\(.*\)\s*\{?$"),
    re.compile(r"^return\b[^.]*;$"),
)
TODO_WITHOUT_CARD = re.compile(r"\b(TODO|FIXME|XXX)\b(?!\(#\d+\))")
BANNER = re.compile(r"^[-=*#/_~]{6,}")
BLOCK_BANNER = re.compile(r"^\s*/\*[*=-]{6,}")
FLOAT_TIME = re.compile(r"\bfloat\s+(\w*(?:time|timer|tick|ticks|countdown|delay|_ms|_sec|seconds)\w*)")
PAIR_RETURN = re.compile(r"^\s*(?:static\s+|inline\s+|constexpr\s+|\[\[nodiscard\]\]\s+)*std::(pair|tuple)<.*>\s+(\w+)\s*\(")
CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(([^()]*)\)")
NOT_A_CALL = re.compile(r"^(if|while|for|switch|return|sizeof|static_assert|assert|check|expect|EXPECT\w*|[A-Z_]+)$")
STRING_LITERAL = re.compile(r'"(?:[^"\\]|\\.)*"')
HEX_CONSTANT = re.compile(r"constexpr\s+[\w:<> ]+?\s+(\w+)\s*(?:=|\{)\s*(0x[0-9A-Fa-f]{4,})\b")
INCLUDE = re.compile(r'^\s*#\s*include\s+"(?:\.\./)*([^"]+)"')


def layer_of(folder: str) -> int:
    return next((i for i, pattern in enumerate(LAYERS) if re.fullmatch(pattern, folder)), -1)


def include_folder(path: str) -> str | None:
    parts = path.split("/")
    if parts[0] == ROOT:
        parts = parts[1:]
    return parts[0] if len(parts) > 1 else None


def check_comment(file: str, no: int, comment: str) -> list[Finding]:
    found = []
    if not TOOL_MARK.match(comment) and any(p.match(comment) for p in CODE_IN_COMMENT):
        found.append(Finding(file, no, "sauber-auskommentiert", comment))
    if TODO_WITHOUT_CARD.search(comment):
        found.append(Finding(file, no, "sauber-todo", comment))
    if BANNER.match(comment):
        found.append(Finding(file, no, "sauber-banner", "Trennlinie"))
    return found


def check_bool_arguments(file: str, no: int, line: str) -> list[Finding]:
    code = STRING_LITERAL.sub('""', COMMENT.sub("", line))
    found = []
    for call in CALL.finditer(code):
        if NOT_A_CALL.match(call.group(1)):
            continue
        args = [a.strip() for a in call.group(2).split(",")]
        if len(args) >= 2 and ("true" in args or "false" in args):
            found.append(Finding(file, no, "sauber-bool-argument", f"{call.group(1)}({call.group(2)})"))
    return found


def check_lines(file: str, lines: list[str]) -> list[Finding]:
    found = []
    is_header = file.endswith((".h", ".hpp", ".inc"))
    limit = MAX_LINES_HEADER if is_header else MAX_LINES_CPP
    if len(lines) > limit:
        found.append(Finding(file, 1, "sauber-datei-lang", f"{len(lines)} Zeilen, Grenze {limit}"))

    own_folder = file.split("/")[1] if file.startswith(ROOT + "/") and file.count("/") >= 2 else ""
    own_layer = layer_of(own_folder) if LAYERS and own_folder else -1

    for no, line in enumerate(lines, start=1):
        if own_layer >= 0 and (include := INCLUDE.match(line)):
            folder = include_folder(include.group(1))
            if folder and layer_of(folder) > own_layer:
                found.append(Finding(file, no, "sauber-schicht", f"{own_folder} bindet {folder} ein (höhere Schicht)"))
        if comment := COMMENT.search(line):
            found += check_comment(file, no, comment.group(1).strip())
        if BLOCK_BANNER.match(line):
            found.append(Finding(file, no, "sauber-banner", "Trennlinie"))
        if "\u2014" in line:
            found.append(Finding(file, no, "sauber-gedankenstrich", "Em-Dash (U+2014)"))
        if match := FLOAT_TIME.search(line):
            found.append(Finding(file, no, "sauber-zeit-float", f"float {match.group(1)}"))
        if is_header and (match := PAIR_RETURN.match(line)):
            found.append(Finding(file, no, "sauber-paar-rueckgabe", f"{match.group(2)} gibt std::{match.group(1)} zurück"))
        found += check_bool_arguments(file, no, line)
    return found


# Textprüfungen über alle Dateien


def check_duplicate_constants(sources: dict[str, list[str]]) -> list[Finding]:
    first_seen: dict[int, tuple[str, int, str]] = {}
    found = []
    for file, lines in sources.items():
        for no, line in enumerate(lines, start=1):
            if not (match := HEX_CONSTANT.search(line)):
                continue
            value = int(match.group(2), 16)
            # Runde Werte (Größen, Fenster, Flags wie 0x1000) sind zufällig gleich, Adressen wie 0x22E9 nicht.
            if value < 0x100 or value % 0x100 == 0:
                continue
            first = first_seen.setdefault(value, (file, no, match.group(1)))
            if first[0] != file:
                found.append(Finding(file, no, "sauber-konstante-doppelt",
                                     f"{match.group(1)} = {match.group(2)} steht auch in {first[0]}:{first[1]} ({first[2]})"))
    return found


IGNORED_FOR_DUPLICATES = re.compile(r"^([{}();,]*|#.*|\*.*|/\*.*|(public|private|protected):)$")


def check_duplicate_blocks(sources: dict[str, list[str]]) -> list[Finding]:
    first_seen: dict[tuple[str, ...], tuple[str, int]] = {}
    found = []
    for file, lines in sources.items():
        if re.search(DUP_SKIP, file):
            continue
        code = [(no, text) for no, line in enumerate(lines, start=1)
                if not IGNORED_FOR_DUPLICATES.match(text := " ".join(COMMENT.sub("", line).split()))]
        i = 0
        while i <= len(code) - DUP_LINES:
            key = tuple(text for _, text in code[i:i + DUP_LINES])
            first = first_seen.setdefault(key, (file, code[i][0]))
            overlaps = first[0] == file and abs(first[1] - code[i][0]) < DUP_LINES
            if first != (file, code[i][0]) and not overlaps:
                found.append(Finding(file, code[i][0], "sauber-doppelt", f"{DUP_LINES}+ Zeilen gleich wie {first[0]}:{first[1]}"))
                i += DUP_LINES
                continue
            i += 1
    return found


def text_checks(repo: Path, files: list[str]) -> list[Finding]:
    sources = {f: (repo / f).read_text(encoding="utf-8", errors="replace").splitlines() for f in files if (repo / f).is_file()}
    found = [finding for file, lines in sources.items() for finding in check_lines(file, lines)]
    return found + check_duplicate_constants(sources) + check_duplicate_blocks(sources)


# clang-tidy mit .clang-tidy-befund


WINDOWS = sys.platform == "win32"
POSIX_BASIS = ".sauber-basis-posix.json"
DATABASE = ".local/build-check/asan" if WINDOWS else ".local/build-check/posix"
DATABASE_COMMAND = "uv run --no-project python -I tools/check.py --only tidy --all" if WINDOWS else "sh tools/check.sh"
TIDY_WHEEL = "clang-tidy==19.1.0.1"  # PyPI, github.com/ssciwr; newest 19.x, Visual Studio 2022 ships 19.1.5


def posix_clang_tidy() -> list[str]:
    """clang-tidy off Windows. Stops when it does not start: without output the gate would silently be green."""
    command = ["uvx", "--from", TIDY_WHEEL, "clang-tidy"]
    if subprocess.run([*command, "--version"], capture_output=True).returncode != 0:
        raise SystemExit(f"clang-tidy does not start: {' '.join(command)} --version")
    if sys.platform == "darwin":  # the wheel does not know Apple's SDK
        sdk = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True, check=True).stdout.strip()
        command += ["--extra-arg=-isysroot", f"--extra-arg={sdk}"]
    return command


def find_clang_tidy() -> Path:
    vswhere = Path(r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe")
    vs = subprocess.run([str(vswhere), "-latest", "-products", "*", "-version", "[17.0,18.0)", "-property",
                         "installationPath"], capture_output=True, text=True, check=True).stdout.strip()
    tidy = Path(vs) / r"VC\Tools\Llvm\x64\bin\clang-tidy.exe"
    if not tidy.exists():
        raise SystemExit("clang-tidy fehlt (Visual-Studio-Komponente 'C++ Clang tools for Windows')")
    return tidy


TIDY_LINE = re.compile(r"^(.+?):(\d+):\d+: (?:warning|error): (.+) \[([\w.,-]+)\]$")


def befund_config(repo: Path) -> Path:
    """Die Befundliste des Projekts, sonst die aus dem Playbook neben dem Hauptarbeitsbaum (auch aus einem Worktree)."""
    config = repo / ".clang-tidy-befund"
    if config.exists():
        return config
    git_dir = git_lines(repo, "rev-parse", "--path-format=absolute", "--git-common-dir")[0]
    return Path(git_dir).parent.parent / "re-playbook/templates/.clang-tidy-befund"


def tidy_checks(repo: Path, cpp_files: list[str], own_files: list[str], arch: str) -> list[Finding]:
    if not cpp_files:
        return []  # Gate ohne geänderte .cpp: keine Datenbank nötig
    database = repo / DATABASE / "compile_commands.json"
    if not database.exists():
        raise SystemExit(f"{database} fehlt: einmal {DATABASE_COMMAND}")
    config = befund_config(repo)
    if not config.exists():
        raise SystemExit(".clang-tidy-befund fehlt (aus re-playbook/templates/ übernehmen)")

    in_database = {Path(entry["file"]).resolve() for entry in json.loads(database.read_text(encoding="utf-8"))}
    cpp_files = [f for f in cpp_files if (repo / f).resolve() in in_database]
    print(f"clang-tidy über {len(cpp_files)} Dateien", flush=True)
    # Off Windows the engine is a 64-bit build, whatever ARCH says.
    tidy = [str(find_clang_tidy()), f"--extra-arg={'-m32' if arch == 'x86' else '-m64'}"] if WINDOWS else posix_clang_tidy()
    command = [*tidy, f"--config-file={config}", "-p", str(database.parent), "--quiet", "--extra-arg=-Wno-error"]

    def run(file: str) -> str:
        result = subprocess.run(command + [file], cwd=repo, capture_output=True, text=True, encoding="utf-8",
                                errors="replace")
        return result.stdout + result.stderr

    own = {(repo / f).resolve(): f for f in own_files}
    found = []
    with ThreadPoolExecutor(max_workers=4) as pool:  # höchstens 4 gleichzeitig, wie beim Bauen
        for output in pool.map(run, cpp_files):
            for line in output.splitlines():
                if (match := TIDY_LINE.match(line)) and (file := own.get(Path(match.group(1)).resolve())):
                    found.append(Finding(file, int(match.group(2)), match.group(4).split(",")[0], match.group(3)))
    return found


# Sperrklinke


def git_lines(repo: Path, *args: str) -> list[str]:
    result = subprocess.run(["git", *args], cwd=repo, capture_output=True, text=True, encoding="utf-8")
    return result.stdout.splitlines() if result.returncode == 0 else []


def changed_files(repo: Path, base: str) -> set[str] | None:
    for ref in [base] if base else ["origin/master", "@{push}"]:
        if merge_base := git_lines(repo, "merge-base", "HEAD", ref):
            changed = git_lines(repo, "diff", "--name-only", "--diff-filter=ACMR", merge_base[0])
            return set(changed + git_lines(repo, "ls-files", "--others", "--exclude-standard"))
    return None


def counts(findings: list[Finding]) -> Counter[str]:
    return Counter(f"{f.file}|{f.rule}" for f in findings)


def worse_than_basis(now: Counter[str], basis: dict[str, int]) -> list[str]:
    return sorted(key for key, count in now.items() if count > basis.get(key, 0))


def updated_basis(now: Counter[str], basis: dict[str, int], ran_text: bool, ran_tidy: bool) -> dict[str, int]:
    """Neue Basis; Regeln aus Prüfungen, die nicht liefen, bleiben wie sie waren."""
    def is_text(key: str) -> bool:
        return key.split("|", 1)[1].startswith(TEXT_RULE_PREFIX)

    kept = {k: v for k, v in basis.items() if (is_text(k) and not ran_text) or (not is_text(k) and not ran_tidy)}
    return dict(sorted({**kept, **now}.items()))


def posix_basis(now: Counter[str], basis: dict[str, int]) -> dict[str, int]:
    """What clang-tidy counts here beyond the basis from Windows."""
    return {k: n for k, n in sorted(now.items()) if not k.split("|", 1)[1].startswith(TEXT_RULE_PREFIX) and n > basis.get(k, 0)}


def update_posix_basis(path: Path, new: dict[str, int], old: dict[str, int], force: bool) -> int:
    worse = worse_than_basis(Counter(new), old)
    if worse and path.exists() and not force:
        print("\n".join(f"  more than {path.name}: {k} ({old.get(k, 0)} -> {new[k]})" for k in worse))
        return 1
    path.write_text(json.dumps(new, indent=1) + "\n", encoding="utf-8")
    print(f"{path.name} written: {len(new)} entries")
    return 0


def report(findings: list[Finding]) -> str:
    out = []
    for file in sorted({f.file for f in findings}):
        mine = [f for f in findings if f.file == file]
        out.append(f"== {file} ({len(mine)})")
        out += [f"  {f.line:5}  [{f.rule}] {f.message}\n         -> {advice(f.rule)}" for f in mine]
    out.append(f"\n{len(findings)} Funde in {len({f.file for f in findings})} Dateien")
    out += [f"{n:6}  {rule}" for rule, n in Counter(f.rule for f in findings).most_common()]
    return "\n".join(out)


class PatientOutput(io.RawIOBase):
    """Writes to a pipe that somebody else made non-blocking: waits for room instead of dying with BlockingIOError.

    In a pre-push hook the output is the stderr of git push, and ssh, which shares it, sets O_NONBLOCK on it. Setting it
    back would change it for ssh too.
    """

    def __init__(self, fd: int) -> None:
        self.fd = fd

    def writable(self) -> bool:
        return True

    def write(self, data) -> int:
        while True:
            try:
                return os.write(self.fd, data)
            except BlockingIOError:
                select.select([], [self.fd], [])


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Sauberer Code nach re-playbook/code/")
    parser.add_argument("--files", nargs="*", default=[])
    parser.add_argument("--only", choices=["text", "tidy"])
    parser.add_argument("--gate", action="store_true")
    parser.add_argument("--update", action="store_true")
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--base", default="")
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args(argv)
    repo: Path = args.repo

    check_py = (repo / "tools/check.py").read_text(encoding="utf-8")
    folders, extensions = check_setting(check_py, "FOLDERS"), check_setting(check_py, "EXTENSIONS")
    own_files = [f for f in git_lines(repo, "ls-files")
                 if re.match(rf"^({folders})/.*\.({extensions})$", f) and not re.search(SKIP, f)]
    targets = [f.replace("\\", "/") for f in args.files] or own_files

    findings: list[Finding] = []
    ran_text, ran_tidy = args.only != "tidy", args.only != "text"
    if ran_text:
        # Always read all files: a duplicate of a file that --files does not name counts too, from either side.
        findings += [f for f in text_checks(repo, sorted({*own_files, *targets}))
                     if not args.files or f.file in targets or any(f" {t}:" in f.message for t in targets)]
    if ran_tidy:
        cpp = [f for f in targets if f.endswith((".c", ".cpp"))]
        if args.gate and not args.files and (changed := changed_files(repo, args.base)) is not None:
            cpp = [f for f in cpp if f in changed]
        findings += tidy_checks(repo, cpp, own_files, check_setting(check_py, "ARCH"))
    findings = sorted(set(findings))  # Header kommen über mehrere .cpp mehrfach

    text = report(findings)
    (repo / ".local").mkdir(exist_ok=True)
    (repo / ".local/sauber.txt").write_text(text + "\n", encoding="utf-8")
    if not args.gate:  # the gate prints only what is worse than the basis, below
        print(text)

    basis_path = repo / BASIS
    basis = json.loads(basis_path.read_text(encoding="utf-8")) if basis_path.exists() else {}
    now = counts(findings)
    if not WINDOWS and ran_tidy:
        posix_path = repo / POSIX_BASIS
        extra = json.loads(posix_path.read_text(encoding="utf-8")) if posix_path.exists() else {}
        if args.update:  # the text rules: --only text --update
            return update_posix_basis(posix_path, posix_basis(now, basis), extra, args.force)
        basis = {k: max(basis.get(k, 0), extra.get(k, 0)) for k in {**basis, **extra}}
    worse = worse_than_basis(now, basis)

    if args.update:
        if args.files:
            raise SystemExit("--update nur ohne --files")
        if worse and basis_path.exists() and not args.force:  # ohne Basis: Erstaufnahme
            print("\n".join(f"  mehr als Basis: {k} ({basis.get(k, 0)} -> {now[k]})" for k in worse))
            print("Basis würde steigen: erst abbauen, oder --force mit Grund im Commit")
            return 1
        basis_path.write_text(json.dumps(updated_basis(now, basis, ran_text, ran_tidy), indent=1) + "\n", encoding="utf-8")
        print(f"Basis geschrieben: {len(findings)} Funde")
    if args.gate:
        if not basis_path.exists():
            print(f"sauber: {BASIS} fehlt, einmal uv run tools/sauber.py --update und als eigenen Commit einchecken")
            return 1
        if worse:
            print(report([f for f in findings if f"{f.file}|{f.rule}" in worse]))
            print("\n".join(f"  mehr als Basis: {k} ({basis.get(k, 0)} -> {now[k]}): {advice(k.split('|')[1])}" for k in worse))
            print(f"sauber: {len(worse)} Regeln schlechter als {BASIS}")
            return 1
        print(f"sauber: nichts schlechter als die Basis ({len(findings)} Funde, Liste in .local/sauber.txt)")
    return 0


if __name__ == "__main__":
    if WINDOWS:
        sys.stdout.reconfigure(encoding="utf-8")
    else:
        sys.stdout = io.TextIOWrapper(io.BufferedWriter(PatientOutput(sys.stdout.fileno())), encoding="utf-8",
                                      line_buffering=True)
    sys.exit(main())
