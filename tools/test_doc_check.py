"""Self test for doc_check.py: every rule fires at the planted spot, clean docs stay silent.
Run: uv run --no-project python -m unittest discover -s templates/tools -p test_doc_check.py (in a project -s tools)
"""

from __future__ import annotations

import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import doc_check  # noqa: E402

CLEAN = {
    "README.md": "# Game\n\n[Docs](docs/README.md), [site](https://example.org/docs/none.md), [up](#game)\n",
    "docs/README.md": "- [Engine](engine.md): the engine\n- [Frame](frame.md#phases): phases\n",
    "docs/engine.md": "[Parts](engine/parts.md) and ![shot](images/a%20b.png)\n",
    "docs/engine/parts.md": "[back](../engine.md), [root](/README.md)\n",
    "docs/frame.md": "# Phases\n",
    "docs/images/a b.png": "x",
    "engine/a.cpp": "// docs/engine.md 2.1, docs/frame.md. See docs/engine/ too\n",
}


class DocCheck(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)
        for name, text in CLEAN.items():
            self.write(name, text)

    def write(self, name: str, text: str) -> None:
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8", newline="\n")

    def found(self) -> list[tuple[str, int, str]]:
        return [(f.file, f.line, f.rule) for f in doc_check.check(self.root)]

    def test_clean_docs_are_silent(self) -> None:
        self.assertEqual([], doc_check.check(self.root))

    def test_line_limit(self) -> None:
        self.write("docs/frame.md", "x\n" * 300)
        self.assertEqual([], self.found())
        self.write("docs/frame.md", "x\n" * 301)
        self.assertEqual([("docs/frame.md", 1, "too-long")], self.found())

    def test_line_limit_only_for_docs(self) -> None:
        self.write("NOTES.md", "x\n" * 900)
        self.assertEqual([], self.found())

    def test_file_missing_in_index(self) -> None:
        self.write("docs/new.md", "x\n")
        self.assertEqual([("docs/new.md", 1, "not-indexed")], self.found())

    def test_link_from_an_unrelated_file_is_no_index_entry(self) -> None:
        self.write("docs/new.md", "x\n")
        self.write("docs/frame.md", "[new](new.md)\n")
        self.assertEqual([("docs/new.md", 1, "not-indexed")], self.found())

    def test_folder_readme_indexes_its_parts(self) -> None:
        self.write("docs/README.md", CLEAN["docs/README.md"] + "- [Topic](topic/README.md)\n")
        self.write("docs/topic/README.md", "[a](a.md)\n")
        self.write("docs/topic/a.md", "x\n")
        self.assertEqual([], self.found())

    def test_missing_index(self) -> None:
        (self.root / "docs/README.md").unlink()
        self.write("README.md", "# Game\n")
        self.assertEqual([("docs/README.md", 1, "not-indexed")], self.found())

    def test_dead_links(self) -> None:
        self.write("docs/frame.md", "ok\n[a](gone.md)\n[![b](gone.png)](engine.md)\n[c]: gone2.md\n<img src=\"no.png\">\n")
        self.assertEqual([("docs/frame.md", line, "dead-link") for line in (2, 3, 4, 5)], self.found())

    def test_wrong_case_is_dead_on_every_system(self) -> None:
        self.write("docs/frame.md", "[a](Engine.md)\n")
        self.assertEqual([("docs/frame.md", 1, "dead-link")], self.found())

    def test_code_is_no_link(self) -> None:
        self.write("docs/frame.md", "`[a](gone.md)`\n```cpp\nauto f = [&](int x) {};\n```\n")
        self.assertEqual([], self.found())

    def test_dead_path_in_code(self) -> None:
        self.write("engine/a.cpp", "int a;\n// see docs/gone.md, section 2\n")
        self.assertEqual([("engine/a.cpp", 2, "dead-path")], self.found())

    def test_dead_link_to_docs_is_reported_once(self) -> None:
        self.write("README.md", "[a](docs/gone.md)\n")
        self.assertEqual([("README.md", 1, "dead-link")], self.found())

    def test_foreign_paths_and_patterns_are_left_alone(self) -> None:
        self.write("engine/a.cpp", "// other/docs/x.md, docs/<topic>.md, docs/engine/*.md, https://e.org/docs/x\n")
        self.assertEqual([], self.found())

    def test_ignored_file_counts_as_missing(self) -> None:
        self.write(".gitignore", "docs/local.md\n")
        self.write("docs/local.md", "x\n")
        self.write("engine/a.cpp", "// docs/local.md\n")
        self.assertIn(("engine/a.cpp", 1, "dead-path"), self.found())

    def test_allowed_missing_and_skip(self) -> None:
        self.write("engine/a.cpp", "// docs/gone.md\n")
        self.write("third_party/README.md", "[a](gone.md) docs/gone2.md\n")
        with mock.patch.object(doc_check, "ALLOWED_MISSING", r"^docs/gone\.md$"):
            self.assertEqual([], self.found())

    def test_optional_template_files_may_be_missing(self) -> None:
        self.write("tools/shots.ps1", "# docs/images/shots.txt, docs/progress.md\n")
        self.assertEqual([], self.found())

    def test_docs_of_other_repos_may_be_cited_but_not_linked(self) -> None:
        self.write("engine/a.cpp", "// OpenSacred docs/re/ai.md\n// docs/res.md\n")
        self.write("docs/frame.md", "[a](re/ai.md)\n[b](/docs/re/ai.md)\n")
        with mock.patch.object(doc_check, "OTHER_REPOS", r"^docs/re/"):
            expected = [("docs/frame.md", 1, "dead-link"), ("docs/frame.md", 2, "dead-link"), ("engine/a.cpp", 2, "dead-path")]
            self.assertEqual(expected, self.found())

    def test_script_tests_may_name_made_up_paths(self) -> None:
        self.write("tools/test_x.py", "# docs/a.md\n")
        self.write("tests/test_x.cpp", "// docs/a.md\n")
        self.assertEqual([("tests/test_x.cpp", 1, "dead-path")], self.found())

    def test_no_paths_keeps_the_other_rules(self) -> None:
        self.write("engine/a.cpp", "// docs/gone.md\n")
        self.write("docs/frame.md", "[a](gone.md)\n")
        rules = [finding.rule for finding in doc_check.check(self.root, paths=False)]
        self.assertEqual(["dead-link"], rules)

    def test_binary_file_is_skipped(self) -> None:
        (self.root / "a.bin").write_bytes(b"\0docs/gone.md")
        self.assertEqual([], self.found())

    def test_exit_codes(self) -> None:
        with contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(0, doc_check.main([str(self.root / "docs")]))
            self.write("docs/new.md", "x\n")
            self.assertEqual(1, doc_check.main([str(self.root)]))
        self.assertIn("docs/new.md:1: not-indexed", output.getvalue())


if __name__ == "__main__":
    unittest.main()
