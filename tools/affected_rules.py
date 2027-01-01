"""Table and settings of tools/affected.py for re-silver. The engine is a copy of re-playbook templates/tools/affected.py;
this file is the project's own. The links of RULES come from searching the tests for the paths they open
(SILVER_SOURCE_DIR, tests/data, tests/playthrough)."""
import re
from pathlib import Path

import machine

EVERYTHING = "*"

SOURCES = r"(engine|app|launcher|setup|tests)/.+\.(cpp|h)$"  # the C++ read for the include graph
INCLUDE_DIRS = ("engine", "launcher", "setup", "app", "")  # after the folder of the including file
TESTS = r"tests/[^/]+\.cpp$"  # the test sources, each with its cases
CASE = r"^(?:SILVER_TEST|SILVER_TEST_DATA|RE_TEST|RE_TEST_DATA|RE_TEST_NEEDS)\((\w+)\)"  # tests/check.h
# Outside Windows tests/test_launcher_program.cpp starts the launcher and silver, looked for beside the test.
STARTS = {r"tests/test_launcher_program\.cpp$": ("launcher/main.cpp", "app/main.cpp")}
# Cases without game data that read program sources as text (SILVER_SOURCE_DIR): a C++ file of the program folders
# selects them here, not by a rule, so that the record still decides for it. They run with every --run anyway.
SMOKE = ("^quiet_windows_and_starts$", "^report_no_original_content$", "^launcher_covers_engine$",
         "^start_mode_knows_all_viewer_options$", "^own_text_no_literals$", "^video_game_flow_sound$",
         "^report_movies_broken_film_skipped$", "^mods_interface_events$")

# The normal build of the project, so --run finds what the work before it has built.
PROGRAM = {"win32": ".local/bin/silver_test.exe", "darwin": ".local/bin-mac/silver_test",
           "linux": ".local/bin-linux/silver_test"}
BUILD = {"win32": [["uv", "run", "--no-project", "python", "-I", "tools/build.py", "--no-test"]],
         "darwin": [["sh", "tools/build-mac.sh"]], "linux": [["sh", "tools/build-linux.sh"]]}
# --record, Windows only: a Release build of its own with a linker map, which tells what each case ran.
RECORD_DIR = ".local/build-record"
RECORD_PROGRAM = f"{RECORD_DIR}/bin/Release/silver_test.exe"
RECORD_BUILD = [["cmake", "-S", ".", "-B", RECORD_DIR, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
                 "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /MAP /OPT:REF /OPT:NOICF",
                 f"-DCMAKE_RUNTIME_OUTPUT_DIRECTORY={Path(__file__).resolve().parent.parent.as_posix()}/{RECORD_DIR}/bin"],
                ["cmake", "--build", RECORD_DIR, "--config", "Release", "--target", "silver_test", "--", "/nologo",
                 "/v:minimal", "/p:XPDeprecationWarning=false"]]
CACHE = {"win32": ".local/build/CMakeCache.txt", "darwin": ".local/build-mac/CMakeCache.txt",
         "linux": ".local/build-linux/CMakeCache.txt"}
# The installed game, read only: game_dir of .local/machine.json (this work tree, else the main one). An absolute path
# stays itself behind the work tree.
GAME = machine.config(required=False).get("game_dir", "")
GAME_FILE = "fixed.pal"
ENV = {"SILVER_BACKGROUND": "1"}
# Cases write fixed names beside the program (tests/test_unicode_path.cpp): each case at once runs in a folder of its
# own with the program alone, as in tools/run_tests.py. Without it unicode_path_launcher_ini failed in the record beside
# unicode_path_settings.
SLOT_FILES = ()
CASE_TIMEOUT_S = 1900  # the program ends a case after 1800 s itself (anvil src/test_main.cpp, SILVER_TEST_TIMEOUT_S)


def test_files(root: Path, match: re.Match) -> tuple[str, ...]:
    """Files below tests/ that cases read at run time; quiet_windows_and_starts reads all of tests/."""
    path = match.string
    cases = ["^quiet_windows_and_starts$"]
    if path.startswith("tests/playthrough/"):
        cases.append("tests/test_playthrough.cpp")  # the routes, read at run time
    if path == "tests/data/three_colors.ogv":
        cases += ["^broken_theora_(film|size)$", "^video_theora_clip$"]
    if path == "tests/data/smacker_frames.tsv":
        cases.append("^smacker_frame_hashes$")
    return tuple(cases)


# (pattern at the start of the path, tests, reason); the first match wins. Tests: EVERYTHING, or a tuple of test
# sources and patterns of case names, or a function (root, match) giving one. A C++ source also selects by the record
# or the include graph.
RULES = (
    (r"docs/examples/", ("^mods_interface_example_mod_runs$",), "the example mod, loaded by the test"),
    (r"docs/modding\.md$", ("^mods_interface_",), "read as text by the test"),
    (r"docs/herkunft\.md$", ("^report_no_original_content$",), "read as text by the test"),
    (r"docs/.*\.(png|jpe?g|ico|bmp|gif|webp)$", ("^report_no_original_content$",), "picture, listed in docs/herkunft.md"),
    (r"\.github/|\.githooks/", ("^quiet_windows_and_starts$",), "read as text by the test (no raw game starts)"),
    (r"(docs|progress|classes|patches)/|[^/]+\.md$|LICENSE$|NOTICE$|\.clang-format$|\.clang-tidy$|"
     r"\.clang-tidy-befund$|\.editorconfig$|\.gitignore$|\.git-blame-ignore-revs$|\.decompbuddy\.json$|\.recomp\.json$|"
     r"\.re-allow$|\.sauber-basis(-posix)?\.json$",
     (), "documentation, older findings and settings of the checks"),
    (r"(.*/)?CMakeLists\.txt$|cmake/|\.gitattributes$|tests/lsan\.supp$|app/utf8\.manifest$", EVERYTHING,
     "build system (utf8.manifest is linked into the test program)"),
    (r"tools/(affected|affected_rules|build|run_tests|machine|check_names)\.py$|tools/build-(mac|linux)\.sh$",
     EVERYTHING, "builds or runs the tests"),
    (r"tools/", ("^quiet_windows_and_starts$",), "tool, its own tests are tools/test_*.py; read as text by the test"),
    (r"(engine|app|launcher|setup)/(?!.*\.(cpp|h)$)", ("^quiet_windows_and_starts$", "^report_no_original_content$"),
     "resource of a program, read as text by the tests"),
    (r"tests/(?!.*\.(cpp|h)$)", test_files, "read at run time by the tests"),
)
