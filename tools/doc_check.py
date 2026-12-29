# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Checks the docs of a project against handbook section 41: short files, complete index, no dead references.

Template: re-playbook/templates/tools/doc_check.py. In a project adapt only the block "Project" (SKIP,
ALLOWED_MISSING, OTHER_REPOS).
Standard library only; run with `uv run --no-project tools/doc_check.py [repo]` (default: repo of the current folder).
With --no-paths the rule dead-path is left out, for a repo that mostly names docs of other repos (the playbook).
Exit code 0 without findings, 1 with findings, 2 if the folder is no git repo.

Rules:
  too-long     a Markdown file under docs/ has more than MAX_LINES lines
  not-indexed  a Markdown file under docs/ is not linked in docs/README.md. A part of a split topic may instead be
               linked in the index file of its folder (docs/topic.md or docs/topic/README.md for docs/topic/part.md),
               if that file is indexed itself
  dead-link    a relative link in a tracked Markdown file points to nothing in the repo
  dead-path    a `docs/...` path named in any tracked text file does not exist

Files come from git (tracked, or new and not ignored), so a path that only exists on this machine counts as missing,
and upper and lower case matter on every system. Not checked: anchors (`#section`) and references such as "see 4.3".
"""

from __future__ import annotations

import argparse
import posixpath
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from urllib.parse import unquote

# Project
MAX_LINES = 300
# Files whose links and paths are not checked (default: foreign code, and script tests, they name made-up paths)
SKIP = r"(^|/)third_party/|(^|/)doc_check\.py$|(^|/)tools/test_[^/]+\.py$"
# Targets that may be missing, as regex on the repo path: paths of other repos, generated or ignored files
# (default: files the shared templates name, but not every project has)
ALLOWED_MISSING = r"^docs/images(/shots\.txt|/icon\.png|/banner)?$|^docs/progress\.(md|svg)$"
# Docs of other repos that texts cite without the repo in the path ("OpenSacred docs/re/ai.md"), as regex. Only for
# dead-path: a link to such a file is still dead. Name the repo beside each entry (default: anvil, cited by the shared
# launcher and tests). Never an entry that would also hide a missing file of this repo.
# silver-sct (nadavshemesh, also silver-reversing-sct): docs/catalog/, docs/sct/, docs/console/. anvil: the two .md.
OTHER_REPOS = r"^docs/(catalog|sct|console)(/|$)|^docs/(launcher-ui|cpp-rules)\.md$"

INDEX = "docs/README.md"

FENCE = re.compile(r"^\s*(```|~~~)")
CODE_SPAN = re.compile(r"(`+)(?!`).*?(?<!`)\1(?!`)")
LINK = re.compile(r"""\]\(\s*<?([^)\s>]+)|^\s{0,3}\[[^\]]+\]:\s+<?([^\s>]+)|\b(?:src|href)=["']([^"']+)["']""")
NOT_RELATIVE = re.compile(r"^(?:[A-Za-z][A-Za-z0-9+.-]*:|//|#)")
# The path must start at docs/: `other-repo/docs/x.md` and URLs belong to somebody else.
DOCS_PATH = re.compile(r"(?<![\w./\\>}~-])docs/[\w./-]*")
PATTERN_CHARS = "*<{$%[?…"  # `docs/engine/<topic>.md`, `docs/*.md`: a pattern, not a path


@dataclass(frozen=True, order=True)
class Finding:
    file: str
    line: int
    rule: str
    message: str


def repo_files(root: Path) -> list[str]:
    command = ["git", "-C", str(root), "ls-files", "-z", "--cached", "--others", "--exclude-standard"]
    output = subprocess.run(command, capture_output=True, check=True).stdout.decode("utf-8")
    return sorted({name for name in output.split("\0") if name and (root / name).is_file()})


def read_text(path: Path) -> str | None:
    data = path.read_bytes()
    return None if b"\0" in data else data.decode("utf-8", errors="replace")


def lines_of(text: str) -> list[str]:
    return text.removesuffix("\n").split("\n") if text else []


def links(text: str) -> list[tuple[int, str]]:
    """Relative link targets with their line, code blocks and code spans left out."""
    found = []
    fence = ""
    for number, line in enumerate(lines_of(text), 1):
        mark = FENCE.match(line)
        if mark and fence in ("", mark.group(1)):
            fence = "" if fence else mark.group(1)
        elif not fence:
            for match in LINK.finditer(CODE_SPAN.sub("", line)):
                target = next(group for group in match.groups() if group)
                if not NOT_RELATIVE.match(target):
                    found.append((number, target))
    return found


def resolve(source: str, target: str) -> str:
    path = unquote(re.split(r"[#?]", target, maxsplit=1)[0])
    base = "" if path.startswith("/") else posixpath.dirname(source)
    return posixpath.normpath(posixpath.join(base, path.lstrip("/")))


def docs_paths(text: str) -> list[tuple[int, str]]:
    found = []
    for number, line in enumerate(lines_of(text), 1):
        for match in DOCS_PATH.finditer(line):
            if line[match.end() : match.end() + 1] not in tuple(PATTERN_CHARS):
                found.append((number, match.group().rstrip("./-")))
    return found


def indexed(docs: list[str], targets: dict[str, set[str]]) -> set[str]:
    """Files linked in the index, plus the parts that an indexed topic file links in its own folder."""
    reached = {INDEX}
    pending = [INDEX]
    while pending:
        source = pending.pop()
        folder = posixpath.dirname(source) if source.endswith("/README.md") else source.removesuffix(".md")
        for target in targets.get(source, set()) & set(docs) - reached:
            if source == INDEX or target.startswith(folder + "/"):
                reached.add(target)
                pending.append(target)
    return reached


def check(root: Path, paths: bool = True) -> list[Finding]:
    files = repo_files(root)
    folders = {str(parent) for name in files for parent in Path(name).parents}
    known = set(files) | {Path(folder).as_posix() for folder in folders}
    docs = [name for name in files if name.startswith("docs/") and name.endswith(".md")]
    findings: list[Finding] = []
    targets: dict[str, set[str]] = {}

    def missing(path: str) -> bool:
        return path not in known and not re.search(ALLOWED_MISSING, path)

    for name in files:
        text = read_text(root / name)
        if text is None:
            continue
        if name in docs and (count := len(lines_of(text))) > MAX_LINES:
            findings.append(Finding(name, 1, "too-long", f"{count} lines, at most {MAX_LINES}: split by topic"))
        dead: set[tuple[int, str]] = set()
        skipped = re.search(SKIP, name)
        if name.endswith(".md"):
            resolved = [(number, target, resolve(name, target)) for number, target in links(text)]
            targets[name] = {path for _, _, path in resolved}
            for number, target, path in resolved:
                if not skipped and missing(path):
                    dead.add((number, path))
                    findings.append(Finding(name, number, "dead-link", f"{target} does not exist"))
        if skipped or not paths:
            continue
        for number, path in docs_paths(text):
            # A link target such as (docs/x.md) also looks like a path: report it once.
            if missing(path) and not re.search(OTHER_REPOS, path) and (number, path) not in dead:
                findings.append(Finding(name, number, "dead-path", f"{path} does not exist"))

    if INDEX not in files:
        findings.append(Finding(INDEX, 1, "not-indexed", "the index is missing: one line per file, what is in it"))
    else:
        reached = indexed(docs, targets)
        findings += [Finding(name, 1, "not-indexed", f"not linked in {INDEX}") for name in docs if name not in reached]
    return sorted(set(findings))


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Checks docs/ against handbook section 41.")
    parser.add_argument("repo", nargs="?", default=".", help="folder in the repo to check (default: current folder)")
    parser.add_argument("--no-paths", action="store_true", help="leave out the rule dead-path")
    options = parser.parse_args(arguments)
    command = ["git", "-C", options.repo, "rev-parse", "--show-toplevel"]
    top = subprocess.run(command, capture_output=True, text=True, encoding="utf-8")
    if top.returncode:
        print(f"doc_check: {top.stderr.strip()}", file=sys.stderr)
        return 2
    findings = check(Path(top.stdout.strip()), paths=not options.no_paths)
    for finding in findings:
        print(f"{finding.file}:{finding.line}: {finding.rule}: {finding.message}")
    print(f"doc_check: {len(findings)} findings" if findings else "doc_check: ok")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
