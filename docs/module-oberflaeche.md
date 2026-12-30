# Modul Oberfläche: Schriften, Menü, Spieloberfläche, Dialoge, Karte

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Meilenstein 5 (`docs/xp-build.md`). Code: `engine/ui/`, Ansichten `app/ui_views.cpp`, Test `tests/test_ui.cpp` (Filter `ui`).

"Belegt" heißt: an allen Dateien geprüft, steht im Test oder ist am Bildinhalt eindeutig. "Vermutet" heißt: Deutung ohne Gegenprobe, meist Lage und Verhalten, die nur das Original zeigen könnte. "Offen" heißt: Rohdaten bekannt, Bedeutung nicht.

## Quellen

- Spieldaten: `sprites/*.spr` (Format `docs/formate.md`), `levels/menu.raw`, `levels/jarrah.raw`, `levels/map.sct`, `levels/global/global/global.eng`, die ENG der Räume, `fixed.pal`.
- Handbuch der GOG-Fassung (`manual.pdf`, englisch, 10 Seiten): Startmenü (S. 4), Optionen (S. 5), Energieanzeigen und Porträts (S. 8, 9), Kreismenü mit Untermenüs (S. 10 bis 12), Kugeln und Zauber (S. 13), Tasten (S. 14), Gefährtenwahl und Sprechen (S. 15), Händler (S. 16).
- silver-sct (nur gelesen): Katalog der Skriptfunktionen, Nummern 75 `start_dialog(ereignis, auslöser)`, 110 `load_next_dialog`, 269 `load_dialog_by_number`.
- silvie: nur das SPR-Format (schon in `engine/assets/sprite_sheet.h`).

Kein Code übernommen. Das Original wurde nicht gestartet; alles zur Lage der Oberflächenteile ist darum vermutet.

## Ansichten in silver.exe

| Aufruf | Inhalt |
|---|---|
| `-menu [-menu-page main\|load\|options\|prefs\|sound\|quit]` | Hauptmenü auf dem Titelbild |
| `-ui-demo [-ui-page hud\|pie\|orbs\|backpack\|inventar\|map]` | Spieloberfläche mit Beispielgruppe über einem Raum, Bild auf/ab blättert |
| `-dialog gebiet/raum[:ereignis[:auslöser[:thema]]] [-ui-steps n]` | echter Dialog aus der ENG, Klick blättert, `-ui-steps` blättert vorab |
| `-font name` | Zeichentabelle einer Schrift mit Beispieltext, Bild auf/ab wechselt die Schrift |
| `-map` | Weltkarte |

Dazu wie sonst `-scale`, `-quit`, `-shot`, `-shot-at`, außerdem `-mouse x,y` (Lage des Mauszeigers, solange die echte Maus nicht bewegt wurde). `app/main.cpp` gibt diese Aufrufe nur weiter.

## Schriften (`ui/font`)

| Datei | Bilder | Zuordnung | Fehlende Zeichen in den 119 ENG (von 167.580) |
|---|---|---|---|
| `font.spr` | 256 | Bild = Zeichencode Windows-1252 | 0 |
| `systfont.spr` | 256 | wie font | 2: `*` und `+` (nur `global.eng`, "Ziffernblock *") |
| `smalfont.spr` | 256 | wie font, nur Großbuchstaben, Ä Ö Ü ß; Bilder 2 bis 4 sind I, II, III, 10 bis 19 eine zweite Ziffernreihe | 123.247: a bis z, ä, ö, ü |
| `mapfont.spr` | 256 | wie font, ohne Ziffern und Satzzeichen | 7.191: Ziffern und `! & * + , - . / : < = > ?` |
| `sysfont2.spr` | 72 | A bis Z, a bis z, 0 bis 9, `? ! & ( ) , . : ; -` | 3.071: `' * + / < = >` und alle Umlaute samt ß |
| `medfont.spr` | 77 | 0 bis 10 Punkte, dann sechsmal "0 bis 9, +" in Weiß, Gelb, Orange, Rot, Blau, Grün | 143.328: alles außer Ziffern und `+` |

Belegt: die Zuordnung am Bild (Bildbelege `ui-font-*.png`), die Zahlen im Test. Die ENG enthalten genau diese Zeichen: druckbares ASCII, `\f` (710-mal), `\r` (35-mal) und Ä Ö Ü ß ä ö ü in Windows-1252 (196, 214, 220, 223, 228, 246, 252). Damit ist die alte Vermutung "Windows-1252" für die ENG belegt. Fehlende Zeichen sind in den 256er-Schriften 1x1-Platzhalter.

`font.spr` enthält außerdem Oberflächenzeichen: Bild 3 und 5 rotes Kreuz, 4 und 6 grüner Haken (19x21), 7 und 8 Dreiecke nach oben und unten. Das Dialogfenster nutzt Haken und Kreuz für Ja/Nein (vermutet, passt zu den Fragen unten).

Lage (vermutet): Anker eines Zeichens ist der Stift auf der Grundlinie, gezeichnet wird bei Stift + links, Grundlinie + oben, der Stift rückt um links + Breite + Abstand vor. Kein Zeichenbild hat einen leeren rechten Rand (geprüft an allen Schriften), der Abstand von 1 bis 2 Pixeln ist darum eigene Wahl. Das Leerzeichen ist in `font.spr` und `systfont.spr` ein 11x1-Bild; mit 11 Pixeln wirken die Lücken bei `systfont` viel zu breit, die Engine nimmt 8 (font) und 5 (systfont). Wie das Original vorrückt, ist offen.

Steuerzeichen: `\f` teilt Seiten, `\r` bricht die Zeile (vermutet nach dem Inhalt: `\f` steht zwischen Sätzen, `\r` mitten im Satz). Danach wird an Leerzeichen umbrochen, überlange Wörter hart geteilt. Im Test passen alle 5.200 Zeilen (3.193 Seiten) aller Antworten in die Breite des Dialogfelds.

### Eigene Texte und Sprache der Fassung (`ui/own_text`)

Alle Texte, die re-silver selbst zeichnet oder meldet und die nicht aus den Spieldaten kommen, stehen in `engine/ui/own_text.cpp` (Tastennamen der Aktionen in `engine/game/key_bindings.cpp`), je deutsch und englisch. Die Sprache kommt aus `silver/language` (belegt an den GOG-Fassungen 1.23: `German`, `English`, `Russian`, 22.12.2026): `German` zeigt Deutsch, alles andere Englisch, ohne Datei gilt Deutsch. Das interne Menü (F10) und der Launcher sind immer englisch. Die technische Einzelheit in der Fehlermeldung (Text der Ausnahme) bleibt deutsch. Test `own_text_no_literals`: kein deutscher oder nackter Text in den Zeichenaufrufen an der Tabelle vorbei, `own_text_english`: jeder Eintrag hat beide Fassungen.

Die russischen Schriften `font.spr` und `systfont.spr` (auch `smalfont.spr`) haben an den Codes von `u` und `v` die Buchstaben `ю` und `я` (belegt durch Ansicht mit `-font`, 22.12.2026; die russischen Texte benutzen sie so). Eigene englische Texte nehmen dort die freien Codes 0x81 und 0x8D, `Font::add_latin_uv` baut die Bilder dazu aus der Schrift selbst: `u` ist das gedrehte `n`, `v` das auf die Höhe von `n` verkleinerte `V` (Test `own_text_latin_uv`). Namen, die der Spieler eintippt, bleiben unverändert.

### Sprecherfarben

Das Feld "color" einer Antwort hat in allen 2.483 Antworten genau 8 Werte (belegt): RED 907, BLUE2 790, GREY 220, GREEN 179, PURPLE1 160, PURPLE2 127, BROWN 96, BLUE1 4. Die Schriften malen in der Graurampe 2 bis 15 von `fixed.pal`. `fixed.pal` hat in den Indizes 16 bis 119 (dem Teil, der in allen Raumpaletten gleich ist) genau sieben weitere Rampen: Rot 16 bis 28, Braun 37 bis 49, Grün 61 bis 73, Blau 74 bis 86, Blauviolett 87 bis 96, Violett 97 bis 109, Rosa 110 bis 119 (Bildbeleg `ui-palette-fixed.png`). Sieben Rampen plus Grau für acht Farbnamen; welche Rampe zu welchem Namen gehört, ist belegt (Namen ab `silver.exe 0x6bc854`, Rampen in derselben Reihenfolge in `0x4a27c0`; BLUE2 ist Davids Farbe). Im Original färbt die Farbe die Fläche des Textkastens, die Schrift bleibt grau bis weiß (Abschnitt Dialoge). Gefärbte Schrift gibt es nur noch im Feld unten (eigene Wahl).

## Animationen (`ui/sprite_anim`)

Die Indexliste einer SPR-Animation ist ein kleines Programm. Gezählt an allen 116 Programmen in 22 SPR (Test):

| Befehl | Anzahl | Deutung | Stand |
|---|---|---|---|
| Wert ab 0 | | Bildnummer | belegt |
| `-1 n` | 62 | Sprung zum Wort `n` des Datensatzes; der Datensatz hat 5 Kopfwörter (Bildzahl, Verzögerung, Indexzahl, erstes Bild, ?), `n = 5` ist der erste Listeneintrag | Aufbau belegt: 54-mal `n = 5`, 8-mal `n = 6` genau in `glass.spr`, wo `-7` vorne steht und übersprungen wird; Schleife vermutet |
| `-4` | 52 | Halt, letztes Bild bleibt | vermutet, steht immer am Ende |
| `-7` | 8 | nur `glass.spr`, erstes Wort, ohne Argument | offen, wird übergangen |
| kein Befehl | 2 | `piepower.spr`: Liste aus einem Bild | wie Halt |

Die Bildzahl im Datensatz ist in allen 116 Programmen die Zahl der Bildeinträge (belegt). `spinall.spr` nennt 74 Bilder bei 30 vorhandenen, der Spieler liefert für fehlende Nummern -1. Zeitbasis vermutet: ein Bild steht "Verzögerung" Takte, 60 Takte je Sekunde (`kTicksPerSecond`).

## Mauszeiger (`ui/cursor`)

`mouse.spr`, 39 Bilder. Die Lage im Bildkopf ist der Versatz vom Hotspot: belegt an den Rollpfeilen (Bild 1 Pfeil nach oben bei -7,0, Bild 2 nach unten bei -7,-18, Bild 4 nach rechts bei -15,-7; die Spitze liegt jeweils auf dem Anker, im Test pixelgenau geprüft). Zuordnung der Bilder (nach Ansicht, Bildbeleg `ui-sprites-mouse.png`; welche Situation welches Bild zeigt, ist vermutet nach dem Handbuch, außer beim Buch): 0 Pfeil, 1 bis 8 Rollpfeile, 9 Mund (Sprechen, S. 15), 10 Tür mit Sperrzeichen (S. 6), 11 Tür mit Pfeil, 12 Schwert (S. 7), 13 Lupe, 15 Truhe, 16 und 17 Hand (S. 9), 21 Kreuz, 22 zeigende Hand, 23 Buch (Gespräch und Zwischensequenz, belegt, siehe "Das Buch im Gespräch"), 24 Tür, 33 Hand mit grünem Schein (Flächenzauber, S. 13), 34 mit rotem Schein (Fernzauber). Die einzige Animation (25 26 27 28 27 26, Verzögerung 12, Schleife) zeigt auf 1x1-Platzhalter (belegt), ihr Zweck ist offen.

## Bausteine (`ui/sprite_set`, `ui/widgets`)

- `SpriteSet`: Spriteblatt mit Dateiinhalt und zwischengespeicherten Bildern, Zeichnen am Anker, an der Ecke oder als Balken (`draw_clipped`).
- `hit_sprite`: pixelgenaue Trefferprüfung über die Deckmaske des SPR.
- `Button` (löst beim Loslassen über dem Knopf aus), `Slider` (`slider.spr`: Leiste 160x16, Griffe 6x20 und 9x20), `ListBox` (Zeilen, Pfeiltasten und Bild auf/ab).
- Eingabe als `UiInput` (Maus, Flanken, Tasten des Takts), die Oberfläche kennt kein Win32.

## Hauptmenü (`ui/main_menu`)

Hintergrund `levels/menu.raw`. Die Texte stehen in `global.eng`, Ereignis MENU: 313 Themen, 309 davon mit genau einer Antwort gleichen Namens (belegt). Seiten und Schlüssel:

- Hauptmenü: START "Neues Spiel", LOAD "Laden", OPTIONS "Optionen", QUIT "Spiel beenden" (Handbuch S. 4 nennt START und LOAD).
- Laden: Liste der Spielstände (EMPTY "<Leer>"), LOAD, BACK.
- Optionen: PREFS "Einstellungen", SOUND, CON_KEY "Tastatur konfigurieren" (eigener Nachbau, Karte #3386: 29 Zeilen in zwei Spalten, Zeile anklicken, Taste drücken, Esc bricht ab, doppelte Taste tauscht, "Standard" stellt zurück; Beschriftungen und Vorgaben aus `engine/game/key_bindings.cpp`, die Seite selbst kennt keine Tastenliste, `ui/key_rows.h`), BACK. Belegt: Titel "Tastatur konfigurieren", Tastennamen und die Aktionsnamen (MAGIC1 bis 3, MISSILE1 bis 4, LST_WEAP, LST_MAGI, LST_RANG, MAP) stehen in `global.eng`; Vorgaben F1 bis F3, F5 bis F8, 7 bis 9 und M nach Handbuch S. 14. Nicht belegt: Aussehen der Original-Seite (Originalbilder fehlen). Nicht belegbar, weil re-silver sie nicht als Taste auswertet: Kampfmodus, Nächstes Ziel, Dialog überspringen, Scrollen, Pause, Zerstreuen. Die moderne Steuerung belegt 1 bis 8 weiter fest mit den Kugeln.
- Einstellungen (Handbuch S. 5): BRIGHT (Schieber), MENU_SET, ENERGY (ALWAYS/BATTLES), AUTO_RAN, DIALOGUE (COM_TEXT, COM_SPE, COM_D&S), LFTMOUSE. Dazu eine eigene sechste Zeile "Steuerung" (Klassisch oder Modern, Karte #3299, nicht im Original, ohne ENG-Text; schaltet `Settings::controls` und wirkt sofort wie `controls=` in silver.ini; `-controls modern` auf der Kommandozeile bleibt davor; im Original-Modus gilt immer klassisch). Test `ui_menu_controls`.
- Sound: SFX_VOL, MUS_VOL, SPEC_VOL als Schieber.
- Beenden: SURE "Sind Sie sicher?", YES, NO.

Lage der Einträge, Schriftwahl (`font.spr` im Hauptmenü, `systfont.spr` in Listen) und Farben sind vermutet; das Titelbild hat keine Knöpfe.

## Spieloberfläche (`ui/hud`)

Handbuch S. 8: oben links die Porträts, der direkt gesteuerte Held grün, weitere ausgewählte blau umrandet, darunter drei Balken: Leben von Grün nach Rot, Magie von Weiß nach Dunkelblau, Schild lila. `c_panel.spr` hat genau diese Teile (belegt am Bildinhalt): Bild 17 schwarzer Balkengrund 22x5, Bilder 18 bis 22 Füllungen Weiß bis Dunkelblau, 23 bis 27 Grün, Gelb, Orange, Rot, Dunkelrot, 28 Lila, je 20x3. Die Schwellen (je 20 Prozent) sind vermutet. Porträts `c_ports.spr` (23 Bilder 22x30), graue Fassung der ersten 7 in `c_gports.spr`; `c_spells.spr` hat Bilder in Porträtgröße (Schild, Schwert, Mauer, Totenkopf, Flammen, Auge, Feuerring), vermutet Zauberwirkungen über dem Porträt. Oben rechts: aufgehobener Gegenstand (S. 9) und Spezialangriff (S. 8). Lage vermutet.

## Kreismenü, Inventar, Zauberauswahl (`ui/pie_menu`, `ui/inventory`)

Silver has no inventory window in the usual sense but a ring menu (manual p. 10 to 12). It is rebuilt field by field after the exe (GOG 1.23, card 3562). Proven there, tests `ui_pie_geometry` and `ui_pie_menu`:

- **Structure** (`0x4f3fc0`, titles `0x4f43a0`): always eight slots, from the top clockwise. Root: food, orbs, ranged, magic items, backpack, shields, hand weapons, specials. Backpack: inventory, potions, keys, then five places for story items. Items keep their own slot (low bits of word 0 of the `item_table`), keys and story items take the next free one.
- **Place** (`0x4f44f0`, `0x4f5b00`): the centre is the mouse position on opening, kept 100 pixels inside 640 x 480. Near an edge the pointer moves to the centre too (`0x4f6020` always writes the centre back to the mouse; `PieMenu::open`, `Window::set_mouse_in`, with `-input` `InputPlayer::set_mouse`). Slots at radius 60, stars at 82, green gem at 40, wedge up to 80. The scene is not darkened.
- **Star** (`c_cards.spr` 6 to 13): a submenu lies behind this slot. Slots that hold an item have none.
- **Slot** (`0x4f2bd0`): ring `c_items.spr` 3, marked 4 (never on empty slots or items this hero cannot use). The root shows the equipped item instead of the picture of the submenu. Orbs have a glow (`c_items.spr` 12, palette index moved by word 23, marked 3 more). Items that nobody can use right now (worn by another hero, no ammunition) are drawn with every second pixel black (`0x4d7ba0`), specials never.
- **Numbers** (`smalfont.spr`): times sign and count from two pieces, level of an orb as a Roman numeral at the bottom right, at the top left of equipped ranged weapons and orbs the limit of shots a companion fires on its own, set with F5 to F8 (1, 3, 5, infinity; hero + 0x39c, `0x4f28a0`, `0x49a990`). What is left of it is a counter of its own (+ 0x3a0, `Fighter::auto_shots`), which every order to attack fills again (`0x499600`). The keys also work while the menu is open.
- **Charge ring** (`piepower.spr`, `0x4f3590`): picture `57 * charge / maximum`, 0 is the empty dark ring, a full charge has no overlay.
- **Centre**: portrait in a silver frame (`c_cards.spr` 0), up to three living companions in grey behind it (offsets `0x6c85f8`), above it life and below it magic as "current/maximum".
- **Input** (`0x4f4d90`): the direction of the mouse marks a slot at any distance. Closer than 24 pixels the pointer becomes the winged figure and a click takes the next hero, the submenu stays. Right click goes one level up, more than 90 pixels away it closes everything. After using an item the menu closes (option `menu_auto_close`, on by default as in the exe, `0x6c8070`). The marked item appears with its name at the top right (`0x5053f0`). Sounds 0x60 to 0x66 of set 0.

**Wedge behind the marked slot:** the reference picture shows it in solid orange (palette index 0x1f), and the exe still computes it (`0x4f2b30`, index 0x1a at rest, 0x1f fading to 0x1a after a click). In the GOG version the rasterizer behind it (`0x452620`) is an empty function, and a longplay of the PC version shows no wedge either. The engine draws it as in the picture; that 0x1f is also the colour at rest is assumed.

**Transformed hero** (flag `0x10000000`, set only by the amulet LYCAN, `docs/module-gegenstaende.md`): only food and backpack, and in the backpack the inventory, are drawn normally and open. All other submenus and every item except food are dithered, a click on them is refused with sound 0x66 (`0x4f2bd0`, `0x4f4d90`, `0x4f2070`). Keys 7 to 9, F1 to F3 and F5 to F8 do nothing. Engine: `PartyView::food_only`. Tests: `ui_pie_menu_pointer`, `ui_pie_menu_food_only`, `items_shot_limit_shown`, `items_amulet_food_only`, `input_script_pointer_moved`, `viewport_pointer_roundtrip`, `viewport_mouse_window`, `display_set_pointer`.

Zauberauswahl = Untermenü Kugeln: acht Kugeln (S. 13), Bilder `p_main.spr` 8 bis 15, Namen `F_MAGIC` "Feuerzauber" usw. aus `global.eng`, Stufe 1 bis 3 als römische Ziffer aus `smalfont.spr` (S. 13: "The number, bottom right, indicates the current level"). Die animierten Kugeln `fireorb.spr` bis `lightorb.spr` (16 Bilder, Schleife) zeigt die Engine neben dem Porträt des Helden, der sie trägt (vermutet; im Spiel sind sie wohl auch Geschosse).

### Inventarfenster (Karte 3545)

Handbuch S. 12. Aufbau belegt an der GOG-Exe 1.23, Vergleichsbild mit dem Original (englische Fassung, vom Besitzer) im Bilderordner der Karte: `vergleich-original-re-silver.png`.

Belegt (Adressen der Exe):

- Eigene Schleife `0x4f4810`: die Welt steht. Beim Öffnen wird die Szene samt Figuren einmal gezeichnet und in die Graurampe 1 bis 15 umgerechnet, Index nach der Helligkeit (r + g + b) der Palettenfarbe (`0x4f5b70`, `0x49e760` mit 1 und 15, `0x4d7a60`). Eine eigene, große Figur gibt es nicht: zu sehen ist der Held im Raum.
- Rahmen als Argumente der Zeichenaufrufe: Werte (0, 0) 536 x 96, Kasten rechts (537, 0) 103 x 96, Spalten (0, 98) 640 x 382, Farbe 15. Die aufgerufene Funktion `0x452620` ist in dieser Exe leer (ein einzelnes `ret`); dass die Rahmen sichtbar sind, zeigt nur das Bild des Originals, der Eckenradius (6) ist danach geschätzt.
- Werte `0x4f25c0`: Porträt um (44, 32), Name mittig um (44, 66); links LEVEL, H_POINTS, MAGIC, STRENGTH, DEXT ab (94, 8) mit Werten ab x 262, rechts R_SKILL, CONST, WISDOM, A_CLASS ab (340, 8) mit Werten ab x 508, Zeilenabstand 11.
- Kasten rechts `0x4f2980`: Karte `c_items` 10 (11 unter der Maus) um (565, 23), Gold `c_items` 2 um (609, 23), Pfeile `c_items` 0 um (565, 71), Brandpfeile `c_items` 9 um (609, 71), Zahl mittig ab der Bildmitte.
- Zehn Spalten `0x4f23b0`, Mitte x = 37 + 63 n, Überschrift bei y 106, Gegenstände ab y 148 im Abstand 43: INV_ORBS, RANGED, MAGICAL, BACKPACK, SHIELDS, SWORDS, SPECIALS, POTIONS, FOOD, KEYS. Das sind die Untermenüs 2 bis 11 des Kreismenüs (`0x4f3fc0`). Spalte und Platz stehen in Wort 0 der item_table (Untermenü << 16 | Platz, `0x4f1d60`); Schlüssel (-3) kommen nach KEYS, Story (-2) nach BACKPACK, in der Reihenfolge des Erwerbs (`0x5120c0`). Leere Plätze rücken auf. Test `items_inventory_columns`.
- Gegenstandsbild wie im Kreismenü (`p_main`, `p_pack`, `p_misc`, `c_items`), ab zwei Stück darunter das Malzeichen (`smalfont` Bild 1) bei (x + 8, y + 12) und die Zahl bei x + 14.
- Unter der Maus: Ring `c_items` 4, oben bei (94, 68) der Name und bei (94, 78) Stufe, Verteidigung, Heilung oder Schaden (`0x4f3be0`). Nahkampfwaffen (Typ 1 und 7) zeigen `LEVEL n  DAMAGE m`: n ist Wort 21, bei 0 entfällt die Stufe, m der Schaden für den gezeigten Helden (`0x496410`, `docs/module-gegenstaende.md`). Tests `items_view`, `gamedata_melee_damage`.
- Schrift `smalfont` mit fester Schrittweite 6 (`0x4d7e80`), nur Großbuchstaben; zentrierte Texte ein Wort je Zeile im Abstand 7 (`0x504cf0`). Texte aus `global.eng`.
- Klick auf den Wertekasten wechselt den Helden (Zeiger `mouse` 14), Klick auf die Karte öffnet sie (Zeiger 22), rechte Taste und Escape schließen. Gegenstände selbst reagieren im Original nur auf das Überfahren.
- Töne aus Satz 0 (`0x502cb0`): 0x60 beim Öffnen und beim Heldenwechsel (nur mit mehr als einem Helden), 0x61 beim Schließen, auch wenn die Karte aufgeht (alle `0x4f4810`). 0x62, sobald die Maus einen anderen Gegenstand oder die Karte erreicht: einmal je Ziel und ohne Pause, erneut erst nach dem Verlassen (`0x4eaa30`, aufgerufen aus `0x4f23b0` und `0x4f2980`). Der Klick im Kreismenü auf das Inventar ist selbst stumm (`0x4f4d90`). Engine: `ui::MenuSound`, Test `items_inventory_sounds`.

Eigene Regeln: Linksklick auf einen Gegenstand benutzt ihn, Ziehen auf ein Porträt (erscheint beim Ziehen oben links) gibt ihn ab, Loslassen sonst oberhalb der Spalten legt ihn vor dem Helden ab. Pfeile und Brandpfeile erscheinen ab einem Stück (das Original merkt sich, ob die Gruppe sie je hatte). Großes Porträt je Held aus `bigports` nach Ansicht (vermutet: Cagen 5, Chiaro 41, David 1, Vivienne 45, Jug 2, Sekune 11).

Nicht nachgebaut: die Zusatzzeichnung über einer Kugel unter der Maus (`c_items` 12), die Sperre der Karte mit grauem Zeiger, wenn Reisen gerade nicht geht.

## Dialoge (`ui/dialog_box`)

Aufbau der ENG (belegt an allen 119): Ereignis (Name, Auslöser) → Themen → Einträge. Ein Eintrag ist eine Antwort (Sprecher, Farbe, Text) oder eine Aktion ohne Antwort; Aktionen sind nur `BREAKn`, `INTERUPT` und `INTERUPn` (842 in allen Themenabläufen, Test). Skripte starten Dialoge mit `start_dialog("S_DvdJan", "NULL")`, die ENG schreibt `S_DVDJAN`: Namen gelten ohne Groß-/Kleinschreibung. Hat ein Ereignis mehrere Themen (Chronist: `CHRONE` bis `CHRFOUR`), wählt die Spiellogik eines (Funktionen 110 und 269), hier per Nummer.

Antwortauswahl (eigener Befund): Antwortnamen mit Vorzeichen.

| Vorzeichen | Anzahl | Text | Deutung |
|---|---|---|---|
| `?` | 33 | 17 enden mit "?" ("Wollt ihr meine Warenliste einsehen?"), die übrigen sind Angebote ("Für nur 30 Goldstücke.") | Ja/Nein-Entscheidung (vermutet; die ENG haben passende Ereignisse `B_DVDYES`, `B_DVDNO`) |
| `+` | 10 | "Wählt Eure Gefährten aus." | Gefährtenwahl (Handbuch S. 15) |
| `$` | 4 | "Sucht euch aus, was ihr gebrauchen könnt." | Händler (Handbuch S. 16) |

Das Dialogfenster zeigt Seite für Seite, Klick oder Leertaste blättert (Handbuch S. 15), bei `?` erscheinen Haken und Kreuz. Porträts: `bigports.spr` (Bild 0 Rahmen 52x80, dann 68 Gesichter um 44x60, Bilder 42, 43 und 67 sind 1x1-Platzhalter); welcher Sprecher welches Bild hat, steht in der Exe (belegt, Karte SIL-6196): ab `silver.exe 0x6bc730` eine mit Null beendete Liste von 72 Namen, die Stelle ist die Bildnummer, Stelle 0 (`FRAME`) ist der Rahmen. Die Suche (`0x49eb20`) vergleicht genau, der erste Treffer gilt (`VILLAGER` steht zweimal); der Dialoglader (`0x49fb00`) streicht vorher eine Ziffer am Ende des Sprechernamens (`VILLAGER2`). `ui::speaker_portrait` (`engine/ui/speaker_portraits.cpp`) bildet das nach, ohne Rücksicht auf Groß-/Kleinschreibung. Test `ui_dialog_portraits`: von den Sprechern der Dialogdaten hat nur `SILV_ORB` kein Porträt. Schrift (`font.spr`) und dunkles Feld des Textes unten sind eigene Wahl.

**Einblendung einer gesprochenen Zeile** (belegt, `silver.exe 0x504a00`, gemessen am Bild des Originals, Karte SIL-7797): Bezugspunkt oben rechts (608, 32), während der Schlusssequenz (`outro_active`, Spielvariable 89) (608, 160) (`0x505360`). Das Porträt aus `bigports.spr` liegt 8 Pixel tiefer, also um (608, 40), ohne das Rahmenbild 0. Der Name beginnt 44 Pixel tiefer (y 76, Anker der Zeichen, nicht Oberkante) in `smalfont.spr` mit Schrittweite 6 (`0x4d7e80`): ein Wort je Zeile, auch nach einem Bindestrich, Zeilenabstand 7, jede Zeile mittig, und die Mitte rückt nach links, wenn ein Wort über x 637 ginge (`0x504cf0`, `ui::SmallText::draw_centered_words`, dieselbe Routine wie im Inventar). Kleinbuchstaben werden über die Tabelle `0x6c87f0` groß, ß bleibt ß. Ohne Porträt zeichnet die Exe um (608, 32) `c_cards.spr` 5 und darüber den Rahmen 0, der Name beginnt dann bei y 58; bei uns trifft das `SILV_ORB`. Test `ui_dialog_popup_place`.

**Textkasten neben dem Sprecher** (belegt, `silver.exe`, Karte SIL-7798; bei "Text" und "Sprache und Text", dazu immer bei `?`, `+` und `$`). Die Einblendung oben rechts entfällt dann, Porträt und Name stehen im Kasten. Code: `ui::place_speaker_box`, `ui::DialogPanel`, `game::speaker_anchor`.

| Teil | Original | Adresse |
|---|---|---|
| Größe | 515x104, Text ab (68, 26), 432 breit, 66 hoch; Sprachindex 1 bis 8: 116 hoch, Text ab y 32 | `0x4a2350` |
| Größe bei `?` | wie oben, Sprachindex 1 bis 8: 547x137, Text ab y 26, 91 hoch; Fläche immer Palette 76 | `0x4a2430` |
| Lage waagrecht | Mitte der Figur, 8 Pixel Abstand vom linken und rechten Rand | `0x4a2110` |
| Lage senkrecht | nur in den Zeilen 68 bis 472 (Schlusssequenz 196 bis 344): 12 Pixel über dem Kopf, sonst 12 unter den Füßen, sonst am Ende mit mehr Platz | `0x4a2110` |
| Porträt | Mitte (32, 44) mit Rahmenbild 0, Name ab y 90; schiebt der rechte Rand den Kasten zurück, steht es rechts (34 vom Rand) und der Text rückt 53 nach links | `0x4d9a40`, `0x4d8530` |
| Fläche | Farbe der Antwort: Platz 6 der Farbrampe; Rand Palette 15 | `0x4a27c0`, `0x4d9760` |
| Text | `font.spr`, Zeile 21, linksbündig, senkrecht mittig; die Seite endet nach der Zeile, die über das Textfeld geht (vier Zeilen) | `0x49ee00` |
| Zeichen unten rechts | `font.spr` 2 bei weiteren Seiten, 1 am Ende des Textes | `0x4d9260` |
| Ja und Nein | Kreuz 38, Haken 16 Pixel vom rechten Rand, 15 vom unteren; mit Porträt rechts 56 weiter links | `0x4d92d0` |
| Sprecher | Name und Ziffer am Ende müssen zur Figur im Raum passen | `0x49e410` |

Das Original setzt den Kasten einmal beim Beginn der Zeile (belegt, `trigger_dialog` `0x4a2c10`). Eigene Wahl oder Näherung:

- Unsere Kamera gleitet am Beginn einer Zeile oft noch nach (`chains/wozroom`: 16 Takte). Solange sie rollt, geht der Kasten mit, sonst läge er am Ende über dem Sprecher.
- Die Exe nimmt Ober- und Unterkante der gezeichneten Flächen der Figur (`0x4a1c50`), wir Fußpunkt und Körperhöhe aus der Figurentabelle.
- Der Sprachindex kommt im Original aus der ersten Zeile von `language.txt`. Die deutsche GOG-Fassung hat die Datei nicht und bekommt das englische Maß, in das ein Name aus zwei Wörtern nicht passt. Wir nehmen für deutsche Texte das deutsche Maß.
- Eine Zeile, deren Sprecher nicht im Raum ist, lässt das Original weg. Wir zeigen sie im Feld unten mit der Einblendung oben rechts, ebenso während der Gefährtenwahl und in der Aufnahme (`-showcase`), die nur die unteren 360 Zeilen zeigt.
- Haken und Kreuz erscheinen erst nach der letzten Seite.

Tests `ui_dialog_box_*` (`tests/test_dialog_box.cpp`), `dialog_speaker_in_the_room`.

Anordnung nach dem Originalbild (Beschreibung vom 07.12.2026, Karten #3559 und #3560; die Maße des Textfelds unten sind vermutet): Das Porträt steht oben rechts mit dem Namen darunter (Maße im Absatz davor), der Name ist der Text aus `global.eng` zum Sprecherschlüssel in Versalien (belegt: `GRANDAD` = Großvater, "GROßVATER" im Originalbild; 22 der 60 Sprecher haben einen Eintrag, darunter `CHRONICL` = Schreiber; die übrigen zeigen den Namen der ENG; dass die Exe denselben Weg geht, ist vermutet). Der Text ist der Untertitel. Er ist eine Option des Originals (Handbuch S. 5 "Dialogue", `global.eng`: COM_TEXT, COM_SPE, COM_D&S), Einstellung `dialogue`; Vorgabe im Original und hier ist "Sprache" (Exe `.data` 0x6c8078, statisch gelesen); dann steht nur das Porträt, außer bei Hinweisen und Zeilen mit Ja/Nein, Gefährtenwahl oder Händler. Bei "Sprache" ruft das Original die Einblendung auf, wenn die Sprachdatei da ist, und lässt den Textkasten weg (belegt, `trigger_dialog` 0x4a2c10 ruft 0x5050e0). Hinweise des Ereignisses SYSTEM (Übungskampf in davhouse) zeigt `DialogPanel` ohne Porträt und ohne Namen in einem Kasten mit den Maßen der Exe (statisch gelesen, 0x4a2540 und 0x4d9760: x 64, y 8, 515 breit, Ecken etwa 6 Pixel, Rand 1 Pixel Palette 15, Fläche Palette 76 aus `fixed.pal`; Text ab x 79, 480 breit, `systfont.spr`, Zeilenabstand 21, Leerzeichen 11+1, linksbündig, senkrecht mittig). Die Höhe hängt in der Exe am Sprachindex (96 für vier, 121 für fünf Zeilen); wir nehmen 121, weil vier deutsche Übungen fünf Zeilen haben (vermutet). Ein Hinweis sperrt die Eingabe nicht und lässt sich nicht wegklicken: die Exe hat dafür keinen Weg (0x4a07d0), er verschwindet mit Skriptfunktion 210, und `davhouse` ruft sie nach jeder Übung selbst (Test `dialog_system_hint`). Das Buch im Bild des Gesprächs mit Opa ist der Mauszeiger, siehe unten. Tests `ui_dialog_portraits`, `ui_dialog_hint`.

### Das Buch im Gespräch: der Mauszeiger

Das aufgeschlagene Buch neben den Sprechern ist kein Symbol an fester Stelle, sondern der Mauszeiger: `mouse.spr` Bild 23. Belegt am Code von `silver.exe`: Der Zeiger ist ein Listeneintrag (`0x7f6b14`), der jeden Takt die Mauslage bekommt (`0x4997d0`) und dessen Bild ein Versatz in die Bildliste von `mouse.spr` ist, 20 Byte je Bild. `0x1cc` ist also Bild 23, das Bild selbst gleicht dem im Originalbild. Es steht für "nur zuschauen". Gewählt wird in dieser Reihenfolge:

| Lage | Zeiger | Adresse |
|---|---|---|
| Skript bewegt die Kamera (255, 256, 287, 288), bis sie da ist | Buch | `0x4997d0` |
| Eingabesystem 2 (Zwischensequenz) | Buch | `0x499a20` |
| Eingabesystem 4 (Gespräch), gesprochene Zeile | Buch | `0x49996c` |
| Eingabesystem 4, Zeile mit `?`, `+` oder `$` (Zeilenart `0x6d43a4`, gesetzt in `0x4a2080`) | Pfeil (Bild 0) | `0x49996c` |
| Eingabesystem 2 oder 4 im Abspann (`outro_active`) | keiner | `0x499a20`, `0x49996c` |

Bei uns: `game::scene_pointer` (`engine/game/scene_pointer.*`), gezeichnet in `app/game_pointer.*`. Eigene Wahl: Ein offenes Kreismenü, Inventar oder Handelsfenster behält seinen Zeiger; im Original schließt eine Kamerafahrt das Kreismenü (`0x501a90`). Test `dialog_scene_pointer`.

## Weltkarte (`ui/world_map`)

`levels/map.sct`, Datenabschnitt: 29 Datensätze zu 9 Wörtern bis -1 (belegt): Gebiet, Raum, Zahl 0 bis 3 (offen, vermutet Eintrittspunkt), Name (Schlüssel in `global.eng`, alle vorhanden), 0, x, y, 0, 0. x/y sind Pixel im Kartenbild `levels/jarrah.raw` (960x720): alle 29 Orte liegen auf der Insel ihres Gebiets (Bildbeleg `ui-karte-alle-orte.png`), alle Räume haben ein Skript (Test). Handbuch S. 12: Name unter der Maus hervorheben, Klick reist. Nur besuchte Orte erscheinen (Liste von der Spiellogik). Beschriftung in `mapfont.spr` über dem Punkt (vermutet).

## Schnittstelle zur Spiellogik

Zustand rein, Aktionen raus, die Oberfläche ändert keinen Spielzustand.

| Teil | rein | raus |
|---|---|---|
| `MainMenu` | `MenuSettings`, `SaveSlot`-Liste | `MenuAction`: NewGame, Load(Platz), Quit, SettingsChanged (dann `settings()` lesen) |
| `Hud` | `PartyView` (Helden, Werte, Auswahl, Effekte, aufgehobener Gegenstand) | `HudAction`: SelectHero, AddHero |
| `PieMenu` | `PartyView` (Gegenstände je Untermenü als `ItemView` mit Kennung, Bild, Zahl, Ladung, Stufe, ausgerüstet) | `PieAction`: Use(Untermenü, Kennung), OpenInventory, CycleHero, Close |
| `InventoryWindow` | `PartyView` (`inventory` mit Spalte und Platz, Gold, Pfeile, Karte) | `InventoryAction`: Close, CycleHero, OpenMap |
| `DialogPanel` | `DialogScript` aus `build_dialog(eng, ereignis, auslöser, thema)` | `DialogAction`: Action(BREAKn), Answer(ja/nein), ChooseHeroes, Trade, Finished |
| `WorldMap` | besuchte Orte | `MapAction`: Travel(Ort mit Gebiet, Raum, Wort 2), Close |

Alle Teile zeichnen in einen `Surface` 640x480 und lesen `UiInput`; `UiAssets` lädt Paletten, Spriteblätter, Schriften und die Texte aus `global.eng` einmal.

## Bildbelege

Im Bilderordner (`screenshots` in `.local/machine.json`), je BMP und PNG: `ui-hauptmenue`, `ui-menue-laden`, `ui-menue-einstellungen`, `ui-menue-sound`, `ui-leiste`, `ui-kreismenue`, `ui-zauberauswahl`, `ui-rucksack`, `ui-inventar`, `ui-karte`, `ui-dialog-david`, `ui-dialog-umlaute` (Hauswart in Rot: "draußen", "Schlüssel"), `ui-dialog-frage` (Haken und Kreuz), `ui-font-font`, `ui-font-systfont`, `ui-font-smalfont`, `ui-font-mapfont`, `ui-font-medfont`, `ui-font-sysfont2`; dazu `ui-karte-alle-orte.png`, `ui-palette-fixed.png`, `ui-sprites-mouse.png`.

## Belegt, vermutet, offen

Belegt: Zeichenzuordnung aller sechs Schriften und ihre Lücken gegen alle ENG-Zeichen; Windows-1252 in den ENG; genau 8 Sprecherfarben; Aufbau der Animationsprogramme und Zählung der Befehle; Lage des Hotspots im Mauszeiger; Texte der Oberfläche in `global.eng`; Aktionen in den Themen nur BREAK und INTERUP; Vorzeichen `?`, `+`, `$` mit Anzahlen; Kartenorte mit Bildkoordinaten; Teile der Energiebalken in `c_panel.spr` passend zum Handbuch.

Vermutet: alle Lagen auf dem Schirm (Menü, Leiste, Dialogfeld, Kartenbeschriftung); Abstand und Leerzeichenbreite der Schriften; Farbrampen je Sprecherfarbe; Zeitbasis 60 Takte je Sekunde; Bedeutung von `-1 n` als Schleife und `-4` als Halt; `\f` als Seite und `\r` als Zeile; `?` als Ja/Nein; Bildwahl der Kugeln; Schwellen der Balkenfarben; Namen der Helden zu `c_ports` 2, 3, 4 in der Demo.

Offen: Befehl `-7` in `glass.spr`; Zweck der Mauszeiger-Animation auf Platzhaltern; Wort 2 der Kartenorte; Bedeutung der Bilder 0 bis 5 (farbige Leisten 29x7) und 16 (orange Fläche 26x40) in `c_panel.spr`; Tastaturbelegung (CON_KEY); wie das Original Zeichen vorrückt.

Nachtrag 07.12.2026 (Karte 3545): Die Entfärbung endet an der hellsten Farbe der Raumpalette, nicht bei Weiß (`0x49e760`: Maximum über alle 256 Einträge; `InventoryWindow::grey_index`, Test `items_inventory_grey_scale`). Eine eigene, größere Heldenfigur zeichnet das Original nicht: Der helle Ritter auf des Autors Bild ist der Held im Raum mit seiner Rüstung (geprüft an der Inventarschleife `0x4f4810`).
