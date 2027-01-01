"""Structure check of a game repo: folders, root documents, README order, issue forms, release notes, exe names,
tests for the reports of players.

    uv run --no-project python -I tools/check_family.py                 lists the findings ("rule: path: sentence")
    uv run --no-project python -I tools/check_family.py --gate          the same, exit 1 on a finding (check.py, check.sh)
    uv run --no-project python -I tools/check_family.py --only readme github
    --repo DIR   the repo to check (default: the one this script lies in)
    --name NAME  its name, re-<game> (default: the last part of the URL of the remote origin)

Only tracked files count (git ls-files). Only the structure is checked, no text of the templates, so a new text in a
template never needs a new copy of this script.

Exceptions come from tools/family.txt, one per line, two spaces before the reason:

    <rule id> <path or word>  <reason>
    layout lobby_server  the lobby server of the game
    readme Anonymous match report  what the game sends, players have to see it

The word is the thing the finding names: file, folder, README heading, field id of a form, exe name, report test.

The rule reports counts with --gate only when tools/family.txt also has the line below. Without it its findings are
printed as notes and leave the exit code alone. A game writes the line when its report tests are done:

    gate reports  <date and card>

Template: re-playbook/templates/tools/check_family.py, copied unchanged.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

FOLDERS = ("engine", "tests", "tools", "docs", "launcher")  # must exist
ALLOWED_FOLDERS = (*FOLDERS, "app", "setup", "cmake", "progress", "third_party", ".github", ".githooks")
ROOT_FILES = ("README.md", "AGENTS.md", "CONTRIBUTING.md", "LICENSE", "NOTICE", "CMakeLists.txt", ".recomp.json",
              ".clang-format")
README = ("What you get", "Status", "Your ideas wanted", "Screenshots", "Get started", "Documentation",
          "Contributors", "More games", "Legal")
CONTRIBUTING = ("## The one rule", "## Before you start", "## What matters to us", "## How to build and test",
                "## What we need in a pull request", "## AI tools", "## What happens then")
AGENTS = ("# For coding agents", "## Hard limits", "## Build and test", "## Where things are", "## Code quality",
          "## Conventions the compiler does not tell you")
FORMS = {
    "1-difference.yml": ("level", "about", "here", "original", "source", "screenshots", "language", "version", "game",
                         "setup", "credit"),
    "2-playtest.yml": ("level", "right", "differences", "source", "screenshots", "language", "version", "game",
                       "setup", "credit"),
    "3-bug.yml": ("what", "level", "log", "screenshots", "language", "version", "game", "setup"),
}
GITHUB = (*(f".github/ISSUE_TEMPLATE/{name}" for name in (*FORMS, "config.yml")), ".github/PULL_REQUEST_TEMPLATE.md",
          *(f".github/workflows/{name}.yml" for name in ("build", "contribution", "platforms", "rerun-dropped")))
TOOLS = tuple(f"tools/{name}" for name in ("check.py", "check.sh", "check_files.py", "xp_check.py", "machine.py",
                                            "progress.py", "shots.py", "release-notes.md"))
# Kinds of player reports: each needs a test with this name, in every game. A new kind gets a new name here.
REPORTS = (
    "report_portable",             # portable zip, game folder by hand, start without the launcher
    "report_other_edition",        # another language or edition of the original starts
    "report_folder_names",         # umlauts, Cyrillic, spaces, a program folder without write rights
    "report_start_failure",        # the launcher says so and points to the log
    "report_wide_screen",          # 3440x1440 and 5120x1440
    "report_long_uptime",          # frame time after weeks of system uptime
    "report_movies",               # films of every edition play, a broken one is skipped
    "report_no_original_content",  # no code or files of the original in repo and release
    "report_readme",               # README.md says what runs where
)
# report_readme needs no test: README.md has to match each of these (the word the finding names, the search).
README_REPORT = (("Windows 10", r"Windows\b[^.]{0,60}?\b10\b"), ("Windows 11", r"Windows\b[^.]{0,60}?\b11\b"),
                 ("Linux", r"\bLinux\b"), ("macOS", r"\bmacOS\b"), ("the log", r"(?i)\blog\b"))
OPT_IN = ("reports",)  # rules that count with --gate only after the line "gate <rule>  <reason>"


class Repo:
    def __init__(self, root: Path, name: str):
        self.root = root
        done = subprocess.run(["git", "ls-files", "-z"], cwd=root, capture_output=True, encoding="utf-8")
        if done.returncode:
            sys.exit(f"check_family: {root} is no git repository")
        self.files = {f for f in done.stdout.split("\0") if f}
        self.name = name or self.origin_name()
        self.game = self.name.removeprefix("re-")

    def origin_name(self) -> str:
        url = subprocess.run(["git", "remote", "get-url", "origin"], cwd=self.root, capture_output=True,
                             encoding="utf-8").stdout.strip()
        if not url:
            sys.exit("check_family: no remote origin, give --name re-<game>")
        return re.split(r"[/\\:]", url.rstrip("/\\"))[-1].removesuffix(".git")

    def text(self, path: str) -> str | None:
        """The content of a tracked file, None if it is not there."""
        if path not in self.files or not (self.root / path).is_file():
            return None
        return (self.root / path).read_text(encoding="utf-8-sig", errors="replace")


def headings(text: str) -> list[str]:
    """The "# x" and "## x" lines outside of code blocks."""
    found, fenced = [], False
    for line in text.splitlines():
        if line.lstrip().startswith(("```", "~~~")):
            fenced = not fenced
        elif not fenced and re.match(r"##? \S", line):
            found.append(line.rstrip())
    return found


def in_order(path: str, found: list[str], wanted: tuple[str, ...]):
    """Findings for headings of `wanted` that are missing from `found` or come too early."""
    last = -1
    for heading in wanted:
        if heading not in found:
            yield path, heading, f'the heading "{heading}" is missing'
        elif found.index(heading) < last:
            yield path, heading, f'the heading "{heading}" is out of order, expected: {", ".join(wanted)}'
        else:
            last = found.index(heading)


# Every rule yields (path, word, sentence); an exception names the path or the word.

def layout(repo: Repo):
    tops = {f.split("/")[0] for f in repo.files}
    folders = {f.split("/")[0] for f in repo.files if "/" in f}
    for folder in FOLDERS:
        if folder not in folders:
            yield folder, folder, "folder is missing"
    for top in sorted(tops):
        # CLAUDE.md: the rule root-files reports it.
        known = (top in ALLOWED_FOLDERS if top in folders else top in (*ROOT_FILES, "THIRD_PARTY.md", "CLAUDE.md"))
        if not known and not top.startswith("."):
            yield top, top, f"does not belong at the top, expected only {', '.join(ALLOWED_FOLDERS)} and the root documents"


def root_files(repo: Repo):
    for name in ROOT_FILES:
        if name not in repo.files:
            yield name, name, "file is missing"
    if "CLAUDE.md" in repo.files:
        yield "CLAUDE.md", "CLAUDE.md", "must not be in the repo, AGENTS.md is the text for agents"


def license_(repo: Repo):
    lines = [line.strip() for line in (repo.text("LICENSE") or "").splitlines()]
    for wanted in ("Apache License", "Version 2.0, January 2004"):
        if wanted not in lines:
            yield "LICENSE", "LICENSE", f'the line "{wanted}" is missing, expected the Apache License 2.0'
    if not (repo.text("NOTICE") or "").strip():
        yield "NOTICE", "NOTICE", "is missing or empty"


def readme(repo: Repo):
    text = repo.text("README.md")
    if text is None:
        yield "README.md", "README.md", "file is missing"
        return
    found = [h.lstrip("#").strip() for h in headings(text)][1:]  # the first one is the title
    yield from in_order("README.md", found, README)
    for heading in found:
        if heading not in README:
            yield "README.md", heading, f'the heading "{heading}" is not part of the layout'
    first = re.search(r"^## ", text, re.M)
    if not re.search(r"^> \[!WARNING\]", text[:first.start() if first else len(text)], re.M):
        yield "README.md", "WARNING", 'a "> [!WARNING]" box above the first "##" is missing'
    for mark in ("<!-- status:start -->", "<!-- status:end -->"):
        if mark not in text:
            yield "README.md", mark, f"the mark {mark} is missing"


def contributing(repo: Repo):
    text = repo.text("CONTRIBUTING.md")
    if text is None:
        yield "CONTRIBUTING.md", "CONTRIBUTING.md", "file is missing"
        return
    # The template has several game blocks: every start has to be closed before the next one.
    marks = re.findall(r"<!-- game:(start|end) -->", text)
    if not marks or marks != ["start", "end"] * (len(marks) // 2):
        yield ("CONTRIBUTING.md", "game", "the marks <!-- game:start --> and <!-- game:end --> are missing or do not "
               "alternate, expected one pair around every text of this game")
    yield from in_order("CONTRIBUTING.md", headings(text), CONTRIBUTING)


def agents(repo: Repo):
    text = repo.text("AGENTS.md")
    if text is None:
        yield "AGENTS.md", "AGENTS.md", "file is missing"
        return
    yield from in_order("AGENTS.md", headings(text), AGENTS)


def github(repo: Repo):
    for path in GITHUB:
        if repo.text(path) is None:
            yield path, path, "file is missing"
    for name, fields in FORMS.items():
        path = f".github/ISSUE_TEMPLATE/{name}"
        if (text := repo.text(path)) is None:
            continue
        present = set(re.findall(r"^\s*(?:- )?id:\s*[\"']?([\w-]+)", text, re.M))
        for field in fields:
            if field not in present:
                yield path, field, f'the field with "id: {field}" is missing'


def release_notes(repo: Repo):
    path = "tools/release-notes.md"
    text = repo.text(path)
    if text is None:
        yield path, path, "file is missing"
        return
    if not text.startswith("> [!WARNING]"):
        yield path, path, 'has to start with the "> [!WARNING]" box'
    if not re.search(r"^## (New since \S.*|First release\s*)$", text, re.M):
        yield path, path, 'a line "## New since <version>" or "## First release" is missing'


def names(repo: Repo):
    cmake = "\n".join(re.sub(r"(?m)#.*$", "", repo.text(f) or "") for f in sorted(repo.files)
                      if f.split("/")[-1] == "CMakeLists.txt" and not f.startswith("third_party/"))
    wanted = [(f"re-{repo.game}-launcher", "launcher/CMakeLists.txt")]
    if any(f.startswith("setup/") for f in repo.files):
        wanted.append((f"re-{repo.game}-setup", "setup/CMakeLists.txt"))
    for exe, path in wanted:
        if not re.search(rf'(?:OUTPUT_NAME|add_executable\s*\()\s*"?{re.escape(exe)}(?![\w-])', cmake):
            yield path, exe, f"no CMakeLists.txt builds {exe}.exe (OUTPUT_NAME or add_executable)"


def tools(repo: Repo):
    for path in TOOLS:
        if path not in repo.files:
            yield path, path, "file is missing (re-playbook/templates/tools)"


def reports(repo: Repo):
    tested = "\n".join(repo.text(f) or "" for f in sorted(repo.files)
                       if "tests" in f.split("/")[:-1] and "third_party" not in f.split("/"))
    for name in REPORTS:
        if name == "report_readme":
            readme_text = repo.text("README.md") or ""
            if missing := [word for word, search in README_REPORT if not re.search(search, readme_text)]:
                yield name, name, f"README.md does not name {', '.join(missing)}"
        elif name not in tested:
            yield name, name, "no test in a tests folder and no line in tools/family.txt"


RULES = {"layout": layout, "root-files": root_files, "license": license_, "readme": readme,
         "contributing": contributing, "agents": agents, "github": github, "release-notes": release_notes,
         "names": names, "tools": tools, "reports": reports}


def exceptions(repo: Repo) -> tuple[set[tuple[str, str]], set[str], list[str]]:
    """The (rule, path or word) pairs of tools/family.txt, the rules it switches on and the lines that are wrong."""
    allowed, gated, wrong = set(), set(), []
    for number, line in enumerate((repo.text("tools/family.txt") or "").splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        match = re.fullmatch(r"(\S+)\s+(.+?)(?:\s{2,}|\t)\s*(\S.*)", line)
        if match and match[1] in RULES:
            allowed.add((match[1], match[2].rstrip("/")))
        elif match and match[1] == "gate" and match[2] in OPT_IN:
            gated.add(match[2])
        else:
            wrong.append(f"exceptions: tools/family.txt: line {number} needs a known rule id, a path or word, two "
                         f"spaces and a reason: {line}")
    return allowed, gated, wrong


def check(repo: Repo, rules: list[str], gate: bool) -> tuple[list[str], list[str]]:
    """The findings and the notes: with gate, a rule of OPT_IN that is not switched on only gives notes."""
    allowed, gated, findings = exceptions(repo)
    notes = []
    for rule in rules:
        into = notes if gate and rule in OPT_IN and rule not in gated else findings
        for path, word, sentence in RULES[rule](repo):
            if (rule, path) not in allowed and (rule, word) not in allowed:
                into.append(f"{rule}: {path}: {sentence}")
    return findings, notes


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--only", nargs="+", choices=RULES, metavar="RULE", help=", ".join(RULES))
    p.add_argument("--gate", action="store_true", help="exit 1 on a finding")
    p.add_argument("--repo", default=str(Path(__file__).resolve().parent.parent), metavar="DIR")
    p.add_argument("--name", default="")
    o = p.parse_args(argv)
    repo = Repo(Path(o.repo), o.name)
    rules = o.only or list(RULES)
    findings, notes = check(repo, rules, o.gate)
    for note in notes:
        print(f"note: {note}")
    for finding in findings:
        print(finding)
    if "tools" in rules and "tools/sauber.py" not in repo.files:
        print("note: tools/sauber.py is missing (re-playbook/templates/tools), not a finding")
    print(f"check_family: {len(findings)} findings")
    return 1 if o.gate and findings else 0


if __name__ == "__main__":
    sys.exit(main())
