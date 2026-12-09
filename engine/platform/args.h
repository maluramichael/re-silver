#pragma once
// Kommandozeile und Umgebung des Prozesses ohne Windows-Kopf. Windows: __argc/__argv der CRT (kein Neuaufbau aus
// WinMain nötig); sonst setzt main() sie mit set_process_args.
namespace silver {

int process_argc();
char** process_argv();
// Nur außerhalb von Windows: vom main() der Exe gerufen, bevor jemand die Kommandozeile liest.
void set_process_args(int argc, char** argv);

// Setzt eine Umgebungsvariable im eigenen Prozess (Windows: _putenv_s, sonst setenv).
void set_process_env(const char* name, const char* value);

}  // namespace silver
