#!/usr/bin/env python3
"""Finds lambdas that read a local constexpr variable without capturing it (PLY-6077).

    constexpr int kSteps = 16;
    auto share = [](int step) { return step / kSteps; };   // clang: fine, MSVC: error C3493

An explicit capture is no way out, clang rejects it (-Wunused-lambda-capture). `static constexpr` suits both.
No clang warning and no check of clang-tidy 19 finds this, so the text is read here, without a compiler.

    python3 cmake/lambda_constexpr.py <file or folder>...

Exit code 1 with findings, as file:line:column: error: ... Template: re-playbook/templates/cmake/, copied unchanged,
ReWarnings.cmake runs it in every clang build. Standard library only, Python 3.9. Test: templates/tests/ of the playbook.
"""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path
from typing import NamedTuple

EXTENSIONS = {".cpp", ".h", ".hpp", ".inl", ".mm"}
SKIPPED_FOLDERS = {"third_party", "build"}  # and all that start with a dot, such as .local
SCANNER = re.compile(
    r"""(?P<skip>//(?:\\\n|[^\n])*|/\*.*?\*/|^[ \t]*\#(?:\\\n|[^\n])*|\s+)
      | (?P<raw>(?:u8|[uUL])?R"(?P<mark>[^()\\\s]{0,16})\(.*?\)(?P=mark)")
      | (?P<text>(?:u8|[uUL])?"(?:\\.|[^"\\\n])*"|(?:u8|[uUL])?'(?:\\.|[^'\\\n])*')
      | (?P<word>[A-Za-z_]\w*)
      | (?P<number>\.?\d(?:[eEpP][+-]|'?[\w.])*)
      | (?P<sign>::|->|.)""",
    re.VERBOSE | re.DOTALL | re.MULTILINE)
OPENING = {"(": ")", "[": "]", "{": "}"}
# A [ behind a word is an index, but not behind these.
BEFORE_LAMBDA = {"return", "co_return", "co_yield", "case", "else", "do", "in"}
TYPES = {"class", "struct", "union", "enum"}
NOT_A_TYPE = {"return", "co_return", "co_yield", "case", "else", "do", "goto", "new", "delete", "throw", "typename"}


class Token(NamedTuple):
    text: str
    kind: str
    offset: int


class Finding(NamedTuple):
    line: int
    column: int
    name: str


class Lambda(NamedTuple):
    captures_all: bool
    captured: frozenset[str]


class Scope:
    def __init__(self, kind: str, of_lambda: Lambda | None = None, names: dict[str, bool] | None = None) -> None:
        self.kind = kind  # "code", "type", "namespace" or "value" (braces of an initializer)
        self.of_lambda = of_lambda
        self.names = names or {}  # name -> is a constexpr that a lambda inside has to capture for MSVC


def tokens_of(source: str) -> list[Token]:
    return [Token(match.group(), match.lastgroup or "", match.start()) for match in SCANNER.finditer(source)
            if match.lastgroup != "skip"]


def matching(tokens: list[Token], start: int) -> int:
    """Index of the bracket that closes the one at start, the last token if there is none."""
    depth = 0
    for i in range(start, len(tokens)):
        if tokens[i].kind == "sign":
            if tokens[i].text in OPENING:
                depth += 1
            elif tokens[i].text in ")]}":
                depth -= 1
                if depth == 0:
                    return i
    return len(tokens) - 1


def split_at_commas(tokens: list[Token]) -> list[list[Token]]:
    parts: list[list[Token]] = [[]]
    depth = 0
    for token in tokens:
        if token.text in OPENING or token.text == "<":
            depth += 1
        elif token.text in (")", "]", "}", ">"):
            depth -= 1
        if token.text == "," and depth <= 0:
            parts.append([])
        else:
            parts[-1].append(token)
    return parts


def constexpr_names(tokens: list[Token], i: int) -> list[str]:
    """The variables that the declaration behind the constexpr at i introduces, none for a function."""
    names: list[str] = []
    in_value = False
    while i + 1 < len(tokens) and tokens[i].text != ";":
        token, following = tokens[i], tokens[i + 1].text
        if token.text == ",":
            in_value = False
        elif token.kind == "word" and not in_value and following in ("=", "{", "["):
            names.append(token.text)
            in_value = True
        elif token.kind == "word" and not in_value and following == "(":
            return names
        elif token.text in OPENING:
            i = matching(tokens, i)
        i += 1
    return names


def lambda_at(tokens: list[Token], i: int) -> tuple[int, Scope] | None:
    """The index of the { of the body and its scope, if the [ at i starts a lambda."""
    before = tokens[i - 1] if i else None
    if before and ((before.kind == "word" and before.text not in BEFORE_LAMBDA) or before.text in (")", "]", "[")):
        return None
    end = matching(tokens, i)
    if tokens[i + 1].text == "[":
        return None  # attribute
    captures = split_at_commas(tokens[i + 1:end])
    captures_all = [t.text for t in captures[0]] in (["&"], ["="])
    captured = frozenset(next((t.text for t in part if t.kind == "word"), "") for part in captures)
    names = {}
    i = end + 1
    while i < len(tokens) and tokens[i].text != "{":
        if tokens[i].text == "(":
            end = matching(tokens, i)
            for part in split_at_commas(tokens[i + 1:end]):
                words = [t.text for t in part[:next((k for k, t in enumerate(part) if t.text == "="), len(part))]
                         if t.kind == "word"]
                if words:
                    names[words[-1]] = False
            i = end
        elif tokens[i].text in (";", ")", "]", "}", ","):
            return None
        i += 1
    return (i, Scope("code", Lambda(captures_all, captured), names)) if i < len(tokens) else None


def scope_kind(statement: list[str], parent: str) -> str:
    """What the { behind these tokens of the statement opens."""
    if "namespace" in statement or statement[:1] == ["extern"] and "(" not in statement:
        return "namespace"
    if "(" not in statement and TYPES.intersection(statement) and "=" not in statement:
        return "type"
    if parent in ("code", "value"):
        return parent
    return "code" if "(" in statement and "=" not in statement[:statement.index("(")] or "operator" in statement else "value"


def needs_capture(scopes: list[Scope], name: str) -> bool:
    """Is name a local constexpr that a lambda between its declaration and here does not capture?"""
    missed = False
    for scope in reversed(scopes):
        if name in scope.names:
            return scope.names[name] and missed
        if scope.of_lambda and not scope.of_lambda.captures_all and name not in scope.of_lambda.captured:
            missed = True
    return False


def check(source: str) -> list[Finding]:
    tokens = tokens_of(source)
    scopes = [Scope("namespace")]
    statement: list[str] = []
    bodies: dict[int, Scope] = {}  # index of the { of a lambda -> its scope
    found: list[Finding] = []
    for i, token in enumerate(tokens):
        text = token.text
        following = tokens[i + 1].text if i + 1 < len(tokens) else ""
        before = tokens[i - 1] if i else Token("", "", 0)
        if token.kind == "sign":
            if text == "[" and (start := lambda_at(tokens, i)):
                bodies[start[0]] = start[1]
            elif text == "{":
                scopes.append(bodies.pop(i, None) or Scope(scope_kind(statement, scopes[-1].kind)))
                statement = []
                continue
            elif text == "}":
                if len(scopes) > 1:
                    scopes.pop()
                # Behind a member initializer such as a_{1} the head of the constructor goes on.
                statement = ["("] if following in (",", "{") else []
                continue
            elif text == ";":
                statement = []
                continue
        elif token.kind == "word" and scopes[-1].kind == "code":
            if text == "constexpr" and before.text != "if":
                local = "static" not in statement and following != "static"
                scopes[-1].names.update(dict.fromkeys(constexpr_names(tokens, i + 1), local))
            elif before.text not in (".", "->", "::") and following != "::":
                declares = following in ("=", "{", ";", ":") and text not in scopes[-1].names and (
                    before.kind == "word" and before.text not in NOT_A_TYPE)
                if declares:
                    scopes[-1].names[text] = False
                elif needs_capture(scopes, text):
                    line = source.count("\n", 0, token.offset) + 1
                    found.append(Finding(line, token.offset - source.rfind("\n", 0, token.offset), text))
        elif token.kind == "word" and scopes[-1].kind == "value" and before.text not in (".", "->", "::"):
            if needs_capture(scopes, text):
                line = source.count("\n", 0, token.offset) + 1
                found.append(Finding(line, token.offset - source.rfind("\n", 0, token.offset), text))
        statement.append(text)
    return found


def sources(arguments: list[str]) -> list[Path]:
    files: list[Path] = []
    for argument in map(Path, arguments):
        if argument.is_dir():
            for folder, below, names in os.walk(argument):
                below[:] = sorted(b for b in below if b not in SKIPPED_FOLDERS and not b.startswith(".")
                                  and not (Path(folder) / b / "CMakeCache.txt").exists())
                files += [Path(folder) / name for name in sorted(names) if Path(name).suffix in EXTENSIONS]
        elif argument.is_file():
            files.append(argument)
        else:
            raise SystemExit(f"lambda_constexpr.py: {argument} does not exist")
    return files


def main(arguments: list[str]) -> int:
    if not arguments:
        raise SystemExit("usage: lambda_constexpr.py <file or folder>...")
    count = 0
    for path in sources(arguments):
        for line, column, name in check(path.read_text(encoding="utf-8", errors="replace")):
            print(f"{path}:{line}:{column}: error: the lambda reads the local constexpr '{name}' without a capture, "
                  f"MSVC rejects that (C3493): make '{name}' static constexpr", file=sys.stderr)
            count += 1
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
