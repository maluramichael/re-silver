"""Stops when two headers under engine/ define the same type name at top level.

    uv run --no-project python -I tools/check_names.py

First step of tools/build.py. All modules share one namespace. Two different classes of the same name violate the One
Definition Rule; the linker says nothing for classes and inline functions and silently takes one of them (re-sacredgold:
RasterVertex in engine/model and engine/world, crash in the hero selection, fixed in d272186). Checked are definitions
in column 0 of headers (struct/class/enum/union Name { or :). Nested types (indented, or defined outside as Outer::Inner)
and types in .cpp files (anonymous namespaces) are left out.

Template: re-playbook/templates/tools/check_names.py (handbook 17), copied unchanged.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TYPE = re.compile(r"(?:struct|class|union|enum(?:\s+class)?)\s+([A-Za-z_]\w*)\s*(?:final\s*)?(?:\{|:(?!:))", re.ASCII)
OPEN = re.compile(r"namespace\s+([A-Za-z_][\w:]*)\s*\{", re.ASCII)
CLOSE = re.compile(r"\}\s*//\s*namespace")


def type_names(text: str) -> set[str]:
    """Full names of the types in one header. Namespaces are a stack from "namespace a::b {" to "}  // namespace",
    as clang-format writes them: only the last opened one was not enough (re-gruntz 0b59473). Whoever closes them
    without that comment has to change this rule."""
    stack: list[str] = []
    names = set()
    for line in text.splitlines():
        if found := OPEN.match(line):
            stack.append(found[1])
        elif CLOSE.match(line) and stack:
            stack.pop()
        elif found := TYPE.match(line):
            names.add("::".join([*stack, found[1]]))
    return names


def main(repo: Path = REPO) -> None:
    seen: dict[str, list[str]] = {}
    for header in sorted((repo / "engine").rglob("*.h")):
        for name in type_names(header.read_text(encoding="utf-8-sig", errors="replace")):
            seen.setdefault(name, []).append(header.relative_to(repo).as_posix())
    double = {name: files for name, files in sorted(seen.items()) if len(files) > 1}
    for name, files in double.items():
        print(f"  {name}: {', '.join(files)}")
    if double:
        sys.exit("same type name in several headers (One Definition Rule), please rename")
    print(f"type names are unique ({len(seen)} types in headers)")


if __name__ == "__main__":
    main()
