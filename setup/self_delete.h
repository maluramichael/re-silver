#pragma once
// Eine laufende Exe kann sich nicht selbst löschen. start_self_delete startet dafür ein verstecktes cmd, das so lange
// versucht, die Datei zu löschen, bis es gelingt (also bis das Programm beendet ist, höchstens etwa 10 Minuten), und
// danach den Ordner entfernt. rd ohne /s scheitert, wenn noch Spielstände darin liegen, dann bleibt er stehen.
// Kein fester Zeitvorlauf: es ist egal, wie lange der Spieler die Abschlussmeldung offen lässt (Karte 3460).
#include <string>

namespace silver::setup {

bool start_self_delete(const std::wstring& file, const std::wstring& dir);

}  // namespace silver::setup
