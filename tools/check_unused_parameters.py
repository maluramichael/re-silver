"""Finds parameters that only some branches of an `if constexpr` use, from tools/check.py, tools/check.sh or alone:

    uv run --no-project python -I tools/check_unused_parameters.py <file>...

    template <size_t I = 0>
    int decode_as(int type) {
        if constexpr (I == 3) return 0;              // here nothing uses type
        else return type == I ? 1 : decode_as<I + 1>(type);
    }

The compiler of the release build (v141_xp) reports C4100 for the instance without the use, and /WX makes it an error.
The newer MSVC of the check build (v143) and clang accept the code, so the text is read here. [[maybe_unused]] in front
of the parameter suits all of them. A use in the condition counts as a use, and functions that are no templates are
checked too, although v141 is silent there.

Template: re-playbook/templates/tools/check_unused_parameters.py, copied unchanged. Reads with cmake/lambda_constexpr.py.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "cmake"))
from lambda_constexpr import Token, matching, split_at_commas, tokens_of

CONTROL = {"if", "for", "while", "switch", "catch", "constexpr", "return", "sizeof", "decltype", "noexcept", "alignas"}
QUALIFIERS = {"const", "noexcept", "override", "final", "mutable", "constexpr", "&"}
NOT_A_NAME = {"const", "volatile", "void", "bool", "char", "short", "int", "long", "float", "double", "signed",
              "unsigned", "auto"}


def text_at(tokens: list[Token], i: int) -> str:
    return tokens[i].text if 0 <= i < len(tokens) else ""


def body_start(tokens: list[Token], i: int) -> int | None:
    """Index of the { of the body, if the tokens from i (behind the parameters) lead to one."""
    while text_at(tokens, i) in QUALIFIERS:
        i += 1
        if text_at(tokens, i) == "(":  # noexcept(...)
            i = matching(tokens, i) + 1
    if text_at(tokens, i) == "->":
        while i < len(tokens) and tokens[i].text not in ("{", ";", ")", "}"):
            i = matching(tokens, i) + 1 if tokens[i].text == "(" else i + 1
    elif text_at(tokens, i) == ":":  # member initializers: name(...) or name{...}, separated by commas
        while text_at(tokens, i) in (":", ","):
            while i < len(tokens) and tokens[i].text not in ("(", "{", ";", "}"):
                i += 1
            if text_at(tokens, i) not in ("(", "{"):
                return None
            i = matching(tokens, i) + 1
    return i if text_at(tokens, i) == "{" else None


def parameter(tokens: list[Token]) -> Token | None:
    """The name in a declaration such as `const Car& car = {}`. None without one or with [[maybe_unused]]."""
    texts = [t.text for t in tokens]
    if "maybe_unused" in texts:
        return None
    end = next((i for i, text in enumerate(texts) if text in ("=", "[") and i > 0), len(texts))
    if end < 2 or tokens[end - 1].kind != "word" or texts[end - 1] in NOT_A_NAME or texts[end - 2] in ("::", "const"):
        return None
    return tokens[end - 1]


def statement_end(tokens: list[Token], i: int) -> int:
    """Index behind the statement that starts at i."""
    first = text_at(tokens, i)
    if first == "{":
        return matching(tokens, i) + 1
    if first in ("if", "for", "while", "switch"):
        i += 2 if text_at(tokens, i + 1) == "constexpr" else 1
        i = statement_end(tokens, matching(tokens, i) + 1)
        return statement_end(tokens, i + 1) if first == "if" and text_at(tokens, i) == "else" else i
    while i < len(tokens) and tokens[i].text != ";":
        i = matching(tokens, i) + 1 if tokens[i].text in ("(", "[", "{") else i + 1
    return i + 1


def always_used(tokens: list[Token], i: int, end: int, name: str) -> bool:
    """Does every instance of the code from i to end use name, whatever branches of `if constexpr` are left out?"""
    while i < end:
        if tokens[i].text == "if" and text_at(tokens, i + 1) == "constexpr":
            condition_end = matching(tokens, i + 2)
            then_end = statement_end(tokens, condition_end + 1)
            has_else = text_at(tokens, then_end) == "else"
            else_end = statement_end(tokens, then_end + 1) if has_else else then_end
            if always_used(tokens, i + 2, condition_end, name) or (
                    has_else and always_used(tokens, condition_end + 1, then_end, name)
                    and always_used(tokens, then_end + 1, else_end, name)):
                return True
            i = else_end
        elif tokens[i].text == name and text_at(tokens, i - 1) not in (".", "->", "::"):
            return True
        else:
            i += 1
    return False


def check(source: str) -> list[tuple[int, str]]:
    """Line and name of each parameter that an instance of its function may leave unused."""
    if "constexpr" not in source:
        return []
    tokens = tokens_of(source)
    found = []
    for i, token in enumerate(tokens):
        if token.text != "(" or text_at(tokens, i - 1) in CONTROL:
            continue
        close = matching(tokens, i)
        start = body_start(tokens, close + 1)
        if start is None:
            continue
        end = matching(tokens, start)
        if not any(tokens[k].text == "if" and tokens[k + 1].text == "constexpr" for k in range(start, end)):
            continue
        for part in split_at_commas(tokens[i + 1:close]):
            name = parameter(part)
            if name and not always_used(tokens, close + 1, end, name.text):  # from there: member initializers count
                found.append((source.count("\n", 0, name.offset) + 1, name.text))
    return found


def main(files: list[str]) -> None:
    findings = [f"{file}:{line}: error: a branch of `if constexpr` leaves the parameter '{name}' unused, the release "
                f"build rejects that (C4100): write [[maybe_unused]] in front of it"
                for file in files for line, name in check(Path(file).read_text(encoding="utf-8", errors="replace"))]
    if findings:
        sys.exit("\n".join(findings))
    print(f"parameters in `if constexpr` are good ({len(files)} files)")


if __name__ == "__main__":
    main(sys.argv[1:])
