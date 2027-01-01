"""Test of check_unused_parameters.py: finds what the release build rejects with C4100, stays silent on the rest.
Run: uv run --no-project python -m unittest discover -s templates/tools -p test_check_unused_parameters.py
"""
from __future__ import annotations

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_unused_parameters  # noqa: E402


class UnusedParameters(unittest.TestCase):
    def names(self, code):
        return [name for _, name in check_unused_parameters.check(code)]

    def test_found(self):
        # Each of them compiled with v141 (C4100) and v143 (silent), NFS-6637.
        for code in (
                "template <size_t I = 0>\nstd::optional<M> f(int value) {\n  if constexpr (I == 3) {\n    return {};\n"
                "  } else {\n    if (value != I) return f<I + 1>(value);\n    return value;\n  }\n}",
                "template <class T> int f(T t, int value) { if constexpr (A<T>) { return value + t; } return t; }",
                "auto f = [](auto t, int value) { if constexpr (A<decltype(t)>) return value; else return 0; };"):
            self.assertEqual(self.names(code), ["value"], code)

    def test_nested(self):
        code = ("template <class T> int f(const Car& car, int value = 0) const noexcept { if constexpr (A) { return value; }"
                " else if constexpr (B) { return car.value; } else { return value + car.x; } }")
        self.assertEqual(self.names(code), ["car", "value"])

    def test_good(self):
        for code in (
                "template <class T> int f(int value) { if constexpr (A) { return value; } else { return -value; } }",
                "template <class T> int f(int value) { if constexpr (A) return 1; return value; }",
                "template <class T> int f([[maybe_unused]] int value) { if constexpr (A) return value; return 1; }",
                "template <class T> int f(T value) { if constexpr (A<decltype(value)>) return 1; else return 2; }",
                "template <class T> int f(int, const T&, int /*value*/) { if constexpr (A) return 1; return 2; }",
                "struct S { template <class T> S(int value) : a_(value), b_{1} { if constexpr (A) { b_ = 2; } } };",
                "int f(int value) { return 1; }"):  # that one is for the compilers
            self.assertEqual(self.names(code), [], code)

    def test_program_names_file_and_line(self):
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / "a.h"
            file.write_text("\ntemplate <class T> int f(int value) { if constexpr (A) return value; else return 1; }\n",
                            encoding="utf-8")
            with self.assertRaises(SystemExit) as stop:
                check_unused_parameters.main([str(file)])
            self.assertIn(f"{file}:2: error:", str(stop.exception))
            file.write_text("int f(int value) { return value; }\n", encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                check_unused_parameters.main([str(file)])


if __name__ == "__main__":
    unittest.main()
