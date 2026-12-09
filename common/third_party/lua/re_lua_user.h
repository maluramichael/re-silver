/*
** re-playbook common/ (aus re-sacredgold): Konfiguration für Lua 5.4.9 (über LUA_USER_H eingebunden, der Lua-Quelltext bleibt unverändert).
** Beide Makros entfernen Zufall aus Lua, damit ein Mod bei gleicher Eingabe immer dasselbe tut:
**   luai_makeseed:    Saat der Zeichenketten-Hashes. Lua mischt sonst time() und Adressen ein (ASLR); die Reihenfolge
**                     von pairs() über Zeichenketten-Schlüssel änderte sich dann von Lauf zu Lauf.
**   l_randomizePivot: Pivot von table.sort bei Feldern über 100 Elementen. Lua nimmt sonst clock() und time().
*/
#ifndef re_lua_user_h
#define re_lua_user_h

#define luai_makeseed(L) 0x5ac2d01du
#define l_randomizePivot() 0u

#endif
