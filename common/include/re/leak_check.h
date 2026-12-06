// SPDX-License-Identifier: MIT
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// Leckprüfung über den Debug-Heap der CRT (HANDBUCH.md Abschnitt 26). Wirkt nur mit _DEBUG (tools/check.ps1,
// RE_CHECK=leak), sonst läuft fn einmal und es zählt nichts. fn läuft zweimal: der erste Lauf füllt statics und
// Caches, die sonst als Leck zählen. fn muss deshalb wiederholbar sein.
#pragma once
#ifdef _DEBUG
#include <crtdbg.h>
#endif
#include <cstddef>

namespace re {

template <class Fn>
long long leaked_bytes(Fn&& fn) {
#ifdef _DEBUG
    fn();
    _CrtMemState before, after, diff;
    _CrtMemCheckpoint(&before);
    fn();
    _CrtMemCheckpoint(&after);
    if (!_CrtMemDifference(&diff, &before, &after)) return 0;
    // lSizes ist vorzeichenlos: wurde im zweiten Lauf mehr freigegeben als belegt, ist die Differenz negativ.
    const long long bytes = static_cast<long long>(static_cast<std::ptrdiff_t>(diff.lSizes[_NORMAL_BLOCK])) +
                            static_cast<long long>(static_cast<std::ptrdiff_t>(diff.lSizes[_CLIENT_BLOCK]));
    return bytes > 0 ? bytes : 0;
#else
    fn();
    return 0;
#endif
}

}  // namespace re
