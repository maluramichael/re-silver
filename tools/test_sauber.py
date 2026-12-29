"""Selbsttest für sauber.py: jede Textregel schlägt an der eingebauten Stelle an, sauberer Code bleibt still,
die Sperrklinke wird bei einem neuen Fund rot.
Aufruf: uv run --no-project python -m unittest discover -s templates/tools -p test_sauber.py (im Projekt -s tools)
"""

from __future__ import annotations

import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sauber  # noqa: E402

CHECK_PS1 = '$Arch = "x64"\n$Folders = "engine|tests"\n$Extensions = "c|cpp|h"\n'

CLEAN = """\
#pragma once
#include "core/bytes.h"

namespace game {

// Patrouille wie im Original (0x41A3F0): alle 31 Ticks umdrehen.
constexpr int kPatrolTurnTicks = 30;
constexpr int kWindowBytes = 0x1000;  // runder Wert, steht auch in other.cpp

struct Door {
    bool open = false;
};

}  // namespace game
"""

DIRTY = """\
#include "scene/view.h"
#include <utility>
constexpr int kAmmoCounts = 0x2345;
// draw_shadow(actor);
// TODO: besser machen
// ------------------------
float countdown_time = 0;
std::pair<int, int> find_slot(int id);
void f() { draw(sprite, true, false); }
"""
# Zeilen in DIRTY: 1 Schicht, 3 Konstante, 4 auskommentiert, 5 TODO, 6 Banner, 7 float, 8 pair, 9 bool

OTHER = "constexpr int kAmmo = 0x2345;\nconstexpr int kWindow = 0x1000;\nconstexpr int kWindowToo = 0x1000;\n"

BLOCK = "".join(f"int step_{i} = compute({i});\n" for i in range(8))


def git(repo: Path, *args: str) -> None:
    subprocess.run(["git", *args], cwd=repo, check=True, capture_output=True)


class SauberTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name)
        self.write("tools/check.ps1", CHECK_PS1)
        self.write("engine/game/door.h", CLEAN)
        self.write("engine/game/dirty.h", DIRTY)
        self.write("engine/core/other.cpp", OTHER)
        self.write("engine/core/a.cpp", BLOCK)
        self.write("engine/core/b.cpp", BLOCK)
        self.write("engine/core/bytes.h", "#pragma once\n")
        self.write("engine/scene/view.h", "#pragma once\n")
        git(self.repo, "init", "-q")
        git(self.repo, "add", ".")
        self.old_layers = sauber.LAYERS
        sauber.LAYERS = ["core", "game", "scene"]

    def tearDown(self) -> None:
        sauber.LAYERS = self.old_layers
        self.tmp.cleanup()

    def write(self, path: str, text: str) -> None:
        (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / path).write_text(text, encoding="utf-8")

    def run_sauber(self, *args: str) -> int:
        with contextlib.redirect_stdout(io.StringIO()):
            return sauber.main(["--repo", str(self.repo), "--only", "text", *args])

    def findings(self) -> set[tuple[str, int, str]]:
        files = sauber.git_lines(self.repo, "ls-files")
        return {(f.file, f.line, f.rule) for f in sauber.text_checks(self.repo, [f for f in files if f.startswith("engine/")])}

    def test_every_rule_fires_where_planted(self) -> None:
        expected = {
            ("engine/game/dirty.h", 1, "sauber-schicht"),
            ("engine/game/dirty.h", 4, "sauber-auskommentiert"),
            ("engine/game/dirty.h", 5, "sauber-todo"),
            ("engine/game/dirty.h", 6, "sauber-banner"),
            ("engine/game/dirty.h", 7, "sauber-zeit-float"),
            ("engine/game/dirty.h", 8, "sauber-paar-rueckgabe"),
            ("engine/game/dirty.h", 9, "sauber-bool-argument"),
            ("engine/game/dirty.h", 3, "sauber-konstante-doppelt"),  # other.cpp kommt zuerst
            ("engine/core/b.cpp", 1, "sauber-doppelt"),
        }
        self.assertEqual(expected, self.findings())

    def test_clean_file_and_round_constants_stay_quiet(self) -> None:
        found = self.findings()
        self.assertFalse([f for f in found if f[0] == "engine/game/door.h"])
        self.assertFalse([f for f in found if f[0] == "engine/core/other.cpp"])

    def test_german_sentence_with_semicolon_is_not_code(self) -> None:
        self.assertEqual([], sauber.check_comment("x.cpp", 1, "Kein Befehl springt zurück; alle nach $1856;"))
        self.assertEqual([], sauber.check_comment("x.cpp", 1, "3001:06=33;3002:06=00;"))

    def test_gate_blocks_new_findings_only(self) -> None:
        self.assertEqual(1, self.run_sauber("--gate"))  # ohne Basis kein stilles Grün
        self.assertEqual(0, self.run_sauber("--update"))
        self.assertEqual(0, self.run_sauber("--gate"))
        self.write("engine/game/door.h", CLEAN + "// TODO: noch einer\n")
        self.assertEqual(1, self.run_sauber("--gate"))
        self.assertEqual(1, self.run_sauber("--update"))  # Basis darf nicht steigen
        self.assertEqual(0, self.run_sauber("--update", "--force"))

    def test_files_finds_duplicates_in_other_files(self) -> None:
        for name, expected in (("a", True), ("b", True), ("other", False)):
            with contextlib.redirect_stdout(io.StringIO()) as out:
                sauber.main(["--repo", str(self.repo), "--only", "text", "--files", f"engine/core/{name}.cpp"])
            self.assertEqual("[sauber-doppelt]" in out.getvalue(), expected, name)

    def run_with_non_blocking_pipe(self, *args: str) -> tuple[int, str]:
        """As a program under git push: ssh has made the shared pipe non-blocking, and the reader is slow."""
        read, write = os.pipe()
        os.set_blocking(write, False)
        command = [sys.executable, "-I", sauber.__file__, "--repo", str(self.repo), "--only", "text", *args]
        process = subprocess.Popen(command, stdout=write, stderr=subprocess.DEVNULL)
        os.close(write)
        time.sleep(1)
        with os.fdopen(read, encoding="utf-8") as pipe:
            text = pipe.read()
        return process.wait(), text

    @unittest.skipIf(sauber.WINDOWS, "ssh makes pipes non-blocking only off Windows")
    def test_long_output_survives_a_non_blocking_pipe(self) -> None:
        self.write("engine/game/many.h", "// TODO: noch einer\n" * 5000)
        git(self.repo, "add", ".")
        code, text = self.run_with_non_blocking_pipe()
        self.assertEqual(0, code)
        self.assertEqual(5001, text.count("[sauber-todo]"))  # one is in dirty.h

        self.assertEqual(0, self.run_sauber("--update"))
        code, text = self.run_with_non_blocking_pipe("--gate")
        self.assertEqual(0, code)
        self.assertEqual(1, len(text.splitlines()))  # old findings are not the business of the gate

        self.write("engine/game/many.h", "// TODO: noch einer\n" * 5001)
        code, text = self.run_with_non_blocking_pipe("--gate")
        self.assertEqual(1, code)
        self.assertIn("mehr als Basis: engine/game/many.h|sauber-todo (5000 -> 5001)", text)
        self.assertNotIn("dirty.h", text)

    def test_update_keeps_rules_of_checks_that_did_not_run(self) -> None:
        basis = {"a.cpp|readability-function-size": 2, "a.cpp|sauber-todo": 1}
        now = sauber.counts([])
        self.assertEqual({"a.cpp|readability-function-size": 2},
                         sauber.updated_basis(now, basis, ran_text=True, ran_tidy=False))

    def test_posix_basis_holds_only_what_windows_does_not_see(self) -> None:
        self.write(sauber.BASIS, '{"engine/core/a.cpp|readability-function-size": 1}\n')
        rules = ["readability-function-size", "misc-const-correctness"]
        old = sauber.tidy_checks, sauber.WINDOWS
        sauber.WINDOWS = False
        sauber.tidy_checks = lambda *_: [sauber.Finding("engine/core/a.cpp", i, rule, "m") for i, rule in enumerate(rules)]
        try:
            run = lambda *args: self.run_sauber("--only", "tidy", *args)  # noqa: E731, the later --only wins
            self.assertEqual(1, run("--gate"))
            self.assertEqual(0, run("--update"))
            self.assertEqual({"engine/core/a.cpp|misc-const-correctness": 1},
                             json.loads((self.repo / sauber.POSIX_BASIS).read_text(encoding="utf-8")))
            self.assertIn("function-size", (self.repo / sauber.BASIS).read_text(encoding="utf-8"))
            self.assertEqual(0, run("--gate"))
            rules.append("misc-const-correctness")
            self.assertEqual(1, run("--gate"))
            self.assertEqual(1, run("--update"))
            sauber.WINDOWS = True
            self.assertEqual(1, run("--gate"))  # the file of the Mac does not loosen Windows
        finally:
            sauber.tidy_checks, sauber.WINDOWS = old

    def test_a_rebased_card_branch_has_only_its_own_file_changed(self) -> None:
        def commit(file: str) -> None:
            self.write(file, f"// {file}\n")
            git(self.repo, "add", ".")
            git(self.repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", file)

        commit("engine/core/start.cpp")
        git(self.repo, "checkout", "-q", "-b", "karte/1")
        git(self.repo, "update-ref", "refs/remotes/origin/karte/1", "HEAD")  # pushed, then master moves on
        for option, value in (("remote.origin.url", "unused"), ("branch.karte/1.remote", "origin"),
                              ("remote.origin.fetch", "+refs/heads/*:refs/remotes/origin/*"),
                              ("branch.karte/1.merge", "refs/heads/karte/1")):
            git(self.repo, "config", option, value)
        commit("engine/core/from_master.cpp")
        git(self.repo, "update-ref", "refs/remotes/origin/master", "HEAD")
        commit("engine/core/own.cpp")
        git(self.repo, "rev-parse", "@{push}")
        self.assertEqual({"engine/core/own.cpp"}, sauber.changed_files(self.repo, ""))

    def test_befund_list_is_found_from_a_linked_worktree(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            befund = root / "re-playbook/templates/.clang-tidy-befund"
            befund.parent.mkdir(parents=True)
            befund.write_text("Checks: '-*'\n", encoding="utf-8")
            main = root / "re-spiel"
            main.mkdir()
            git(main, "init", "-q")
            git(main, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "a", "--allow-empty")
            git(main, "worktree", "add", "-q", ".local/wt/x")
            self.assertEqual(befund, sauber.befund_config(main / ".local/wt/x").resolve())


if __name__ == "__main__":
    unittest.main()
