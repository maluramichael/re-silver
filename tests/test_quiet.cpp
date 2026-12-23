// Sperre gegen sichtbare Fenster in unbeaufsichtigten Läufen: Im Programm öffnet nur engine/platform/quiet.h Fenster,
// Meldungen und Dialoge; in Skripten und Tests startet nur tools/hidden.py silver.exe, Launcher oder Setup. Jede
// Ausnahme steht hier mit Datei, Textstelle und Grund; eine, die nichts mehr trifft, ist ein Fehler.
#ifdef _WIN32
#include <windows.h>

#include <regex>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "core/file.h"

using silver::test::check;

namespace {

struct Allow {
    const char* file;
    const char* snippet;  // leer: die ganze Datei
    const char* why;
};

// Aufrufe, die `call` trifft, sind nur an den Stellen aus `allow` erlaubt; `used` merkt, welche gebraucht wurden.
struct Rule {
    std::regex call;
    std::vector<Allow> allow;
    std::vector<bool> used;
    Rule(const char* pattern, std::vector<Allow> list)
        : call(pattern), allow(std::move(list)), used(allow.size(), false) {}
    bool allows(const std::string& file, const std::string& line) {
        bool found = false;
        for (size_t i = 0; i < allow.size(); ++i)
            if (file == allow[i].file && line.find(allow[i].snippet) != std::string::npos) found = used[i] = true;
        return found;
    }
};

Rule program_rule() {
    return {R"(\b(ShowWindow\w*\s*\(|MessageBox\w*\s*\(|DialogBox\w*\s*\(|CreateDialog\w*\s*\(|SetForegroundWindow)"
            R"(|SWP_SHOWWINDOW|ShellExecute\w*\s*\(|SDL_Show\w+))",
            {{"engine/platform/quiet.h", "", "die Sperre selbst"},
             {"engine/platform/window.cpp", "SWP_NOACTIVATE | SWP_SHOWWINDOW", "Schaufenster-Kachel, nur mit Aufsicht"},
             {"setup/setup.cpp", "ShellExecuteW(dlg", "Launcher nach der Installation, nur aus dem Dialog"}}};
}

// Start über eine Funktion (erste Zeile) oder als Befehl: PowerShell-Aufrufoperator, Zeile, die mit dem Programm
// beginnt, `run:` in der CI.
Rule starter_rule() {
    return {
        R"(Start-Process|Popen\s*\(|subprocess\.(run|call|check_call|check_output)\s*\(|os\.(startfile|popen|exec\w*))"
        R"(|CreateProcess[AW]?\s*\(|ShellExecute\w*\s*\(|WinExec\s*\(|\bsystem\s*\(|_w?spawn\w*\s*\(|\bsaps\b)"
        R"(|(^|[=;{|])\s*&\s*[$"'(])"
        R"(|(^\s*|run:\s*)("[^"]*\.exe"|'[^']*\.exe'|"\$\w+"|[\w.$/\\{}-]+\.exe)\s+-)",
        {{"tools/hidden.py", "", "der Helfer"},
         {"tools/try.ps1", "Start-Process -FilePath $exe", "Anspielen von Hand, mit Absicht sichtbar"},
         {".github/workflows/build.yml", "Start-Process -FilePath cmd.exe", "vs_installer, kein Spiel"},
         {".github/workflows/build.yml", "vswhere.exe", "Visual Studio suchen"},
         {"tools/build.ps1", "check-names.ps1", "Skript"},
         {"tools/build.ps1", "silver_test.exe", "Testprogramm, schützt sich selbst"},
         {"tools/build-setup.ps1", "build.ps1", "Skript"},
         {"tools/build-setup.ps1", "$TestExe", "Testprogramm"},
         {"tools/convert-videos.ps1", "& $Ffmpeg", "ffmpeg"},
         {"tools/convert-videos.ps1", "& $ffprobe", "ffprobe"},
         {"tests/test_launcher_layout.cpp", "CreateProcessW(exe.c_str()",
          "Launcher mit -background: liest die Lage seiner Bedienelemente"}}};
}

// Dateien in tools/ und tests/, die eines der Programme nennen.
constexpr const char* kGame = R"(\bsilver\.exe|re-silver\.exe|re-silver-launcher|re-silver-setup)";

// Zeilen außerhalb von Kommentaren, die die Regel verletzen.
std::vector<std::string> findings(const std::string& file, const std::string& text, Rule& rule) {
    std::vector<std::string> out;
    size_t start = 0;
    for (int number = 1; start < text.size(); ++number) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#' || line.compare(first, 2, "//") == 0) continue;
        line = line.substr(0, line.find("//"));
        if (std::regex_search(line, rule.call) && !rule.allows(file, line))
            out.push_back(file + ":" + std::to_string(number) + " " + line.substr(first));
    }
    return out;
}

void collect(const std::string& dir, std::vector<std::string>& files) {
    WIN32_FIND_DATAA found;
    const HANDLE h = FindFirstFileA((std::string(SILVER_SOURCE_DIR) + "/" + dir + "/*").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string name = found.cFileName;
        if (name == "." || name == ".." || name == "__pycache__") continue;
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            collect(dir + "/" + name, files);
        else
            files.push_back(dir + "/" + name);
    } while (FindNextFileA(h, &found));
    FindClose(h);
}

void scan(const std::vector<const char*>& dirs, Rule rule, const char* only_naming, const std::string& what) {
    std::vector<std::string> files;
    std::string list;
    for (const char* dir : dirs) collect(dir, files);
    for (const std::string& file : files) {
        if (file == "tests/test_quiet.cpp") continue;  // nennt die Muster selbst
        const std::vector<uint8_t> raw = silver::read_file(std::string(SILVER_SOURCE_DIR) + "/" + file);
        const std::string text(raw.begin(), raw.end());
        if (only_naming && !std::regex_search(text, std::regex(only_naming))) continue;
        for (const std::string& f : findings(file, text, rule)) list += "\n     " + f;
    }
    check(!files.empty() && list.empty(), what + ": " + std::to_string(files.size()) + " Dateien" + list);
    for (size_t i = 0; i < rule.allow.size(); ++i)
        check(rule.used[i],
              std::string("Ausnahme wird gebraucht: ") + rule.allow[i].file + " (" + rule.allow[i].why + ")");
}

}  // namespace

SILVER_TEST(quiet_windows_and_starts) {
    // Probe: ein sichtbarer Start und eine nackte Meldung müssen auffallen, der Weg über die Sperre nicht.
    Rule starts = starter_rule(), shows = program_rule();
    check(findings("tools/x.ps1", "$p = Start-Process -FilePath silver.exe\n", starts).size() == 1 &&
              findings("tools/x.py", "subprocess.Popen([exe])\n", starts).size() == 1,
          "Probe: roher Start fällt auf");
    for (const char* line : {"& $game -shot x.bmp", "$o = & \".local/bin/silver.exe\" -quit 4",
                             "\"$W/.local/bin/silver.exe\" -shot x", ".local\\bin\\silver.exe -shot x",
                             "\"$exe\" -shot x", "os.startfile(exe)", "      run: .local/bin/silver.exe -quit 4"})
        check(findings("tools/x.ps1", line, starts).size() == 1, std::string("Probe: fällt auf: ") + line);
    check(findings("app/x.cpp", "    MessageBoxW(wnd, L\"a\", L\"b\", MB_OK);\n    ShowWindow(h, SW_SHOW);\n", shows)
                  .size() == 2,
          "Probe: nackte Meldung und nacktes ShowWindow fallen auf");
    check(
        findings("app/x.cpp", "    quiet::message(wnd, L\"a\", L\"b\", MB_OK);\n    // ShowWindow(h)\n", shows).empty(),
        "Probe: Weg über die Sperre und Kommentar fallen nicht auf");

    scan({"app", "engine", "launcher", "setup"}, program_rule(), nullptr, "Fenster und Meldungen nur über quiet.h");
    scan({"tools", "tests", ".github", ".githooks"}, starter_rule(), kGame, "Spielstarts nur über tools/hidden.py");
}
#endif
