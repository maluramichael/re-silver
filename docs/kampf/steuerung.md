# Kampf: Steuerung

Ausgelagert aus `docs/module-kampf.md`.

## Klassisch (Handbuch S. 6, 7)

| Eingabe | Befehl |
|---|---|
| Strg plus Klick | schneller Hieb (mit Fernwaffe: Schuss) |
| Strg, linke Taste halten, Maus nach links/rechts | Schwung links/rechts |
| ... Maus nach vorn (Bildschirm oben) / hinten | Ausfall / Rückhand |
| Strg, linke Taste lange halten | Spezialangriff (braucht einen ausgerüsteten Spezialangriff, Gegenstände-Baustein) |
| Strg plus rechte Taste tippen / halten | Ausweichen / Schild (je Takt, solange gehalten) |
| Umschalt statt Strg | dasselbe mit größerer Zielfläche um den Gegner |

Zahlen (eigene Wahl, das Handbuch nennt keine): Schwung ab 24 Pixel Mausweg, Spezial ab 0,6 s, Tippen bis 0,25 s, Zielfläche Umriss + 6 Pixel, mit Umschalt + 28. Mit Strg oder Umschalt über einem Gegner zeigt der Zeiger das Schwert (Bild 12 von `mouse.spr`). Der Umriss eines Gegners ist das Rechteck aus Fuß- und Kopfpunkt (Breite 60 % der Höhe). Test `combat_input_classic`.

## Modern

`silver.exe -game -controls modern`, im Spielablauf `controls=modern` in silver.ini. Belegung eigene Wahl. Die Tasten sind im Optionsmenü und im Launcher änderbar (`engine/game/key_bindings.cpp`), Strg plus Ziffer für die Kugeln und die Maustasten sind fest. Keine Taste hat zwei Aufgaben (Test `settings_key_bindings`).

| Eingabe | Befehl |
|---|---|
| Mauszeiger | dorthin schaut der Held (`Command::Face`) |
| Linke Taste auf einer Figur zum Ansprechen, einem offenen Ausgang, einem Gegenstand oder einer Truhe | ansprechen, hinausgehen (Doppelklick läuft), aufheben, öffnen, wie klassisch |
| Linke Taste sonst | schneller Hieb, mit Fernwaffe ein Schuss (`quick_attack`, wie Strg plus Klick) |
| Rechte Taste halten | Schild, je Takt, solange gehalten |
| W, A, S, D, Umschalt | gehen, rennen; Hineinlaufen in eine Ausgangsschwelle (90 Einheiten) geht hinaus |
| J, U, O, I, K, L | Schlag, Schwung links, Schwung rechts, Ausfall, Rückhand, Spezial |
| Leertaste, E halten, F | Ausweichen, Schild, Fernkampf |
| T | nächstes Ziel |
| Q, G | Fernzauber auf den nächsten Gegner vorn, Flächenzauber (`docs/module-magie.md`) |
| Strg plus 1 bis 8 | Kugel 1 bis 8 wählen |
| R | Kreismenü an der Mauslage |
| 1 bis 3, `'`, Tab, F5 bis F8 | Helden und Schusszahl wie klassisch, bei gehaltenem Strg nicht |

- **Kein Gehen per Klick**, und die Gesten mit Strg und Umschalt gibt es hier nicht (`ClassicInput::update_combat` läuft nicht).
- **Ziel**, dasselbe für Maus und Aktionstasten: der Feind unter dem Zeiger (`actor_at`), sonst der nächste im Kegel von 70 Grad je Seite um die Richtung vom Helden zum Zeiger, bis 700 Einheiten. Ohne Ziel geht der Hieb der Maus zum Bodenpunkt unter dem Zeiger. Ein mit T (`KeyAction::NextTarget`) gewähltes Ziel bleibt, bis es fällt, weiter als 1.400 Einheiten weg ist oder ein anderer Feind angeklickt wird.
- **Vorrang beim Klick:** erst nehmen Dialog, offene Fenster, Gegenstände, Truhen und Porträts den Klick (`GameView::update`), dann Figur zum Ansprechen, offener Ausgang, Hieb. Ein gesperrter Ausgang nimmt ihn nur, wenn kein Feind als Ziel da ist: im Kampf sind die Türen zu (`engine/game/doors.cpp`), dort soll der Klick treffen. Der Zeiger zeigt, was der Klick tut.
- **Rechte Taste:** vor dem Schema nehmen sie nur die Weltkarte, Handel, Inventar und Kreismenü (schließen, zurücklegen) und das Porträt (Held dazu). Damit der Rest eines solchen Drucks keinen Schild hebt, zählt sie erst ab einem Druck, der im Schema ankommt.
- W/A/S/D gilt relativ zur Raumkamera (Kameraachsen aus PAK-Abschnitt 5 in die Bodenebene gelegt, `camera_ground_axes`; Bildschirm rechts ist gegen die Kameraachse `right`, weil `CameraProjection::project` spiegelt, `Command::MoveDir`, Gleiten über `NavMesh::slide`).

Tests: `combat_input_modern` (W, A, S und D bewegen David in zwei Räumen im Bild in ihre Richtung, J trifft den Grunt), `combat_input_modern_mouse` (Hieb, Ziel, Schild, Ansprechen, Schuss, F6), `combat_input_modern_door` (offene und gesperrte Tür).

**Blick zum Mauszeiger** (eigene Regel, nicht im Original): das Schema schickt in jedem Bild `Command::Face` mit dem Punkt unter dem Mauszeiger, im Stehen und im Gehen. Der Befehl gilt einen Takt wie `MoveDir`, ohne ihn schaut der Held wieder in Laufrichtung. Punkt: der Boden (`floor_point_at`), über Wand und Kulisse der Schnitt mit der Höhe des Helden, denn in gno/boilarea liegen nur 24 von 192 geprüften Mauslagen über Boden. Vorrang haben Zwischenszene und Dialog (Eingabesystem ungleich 1), eine laufende Befehlsliste der Figur, ein Weg, den der Spieler nicht auf den Boden geklickt hat (Ausgang, Gespräch, Aufheben), und jede einmalige Animation (Hieb, Treffer, Ausweichen, Zauber); mit erhobenem Schild dreht er sich mit (`GameSession::faces_point`). `ClassicInput` schickt den Befehl nie. Tests `combat_input_modern_facing`, `combat_face_priority`, `game_face_command`, `game_face_on_a_path`, `game_face_in_dialog`.

**Rückwärtsgang:** liegt die Laufrichtung mehr als 90 Grad neben dem Blick, spielt der Held `chars/anims/stepb.anm` (zurück unter 80 Grad, damit die Beine an der Grenze nicht flackern). Belegt an den Dateien: die Bewegungstabelle der Helden hat keinen Rückwärtsgang. Die Plätze 25 `stepk` (18 Bilder, 48 Einheiten zurück) und 29 `fasthopb` (17 Bilder, 111 Einheiten), mit denen Gegner beim Umkreisen zurückweichen, sind einzelne Schritte ohne Schleifenkennzeichen. `stepb.anm` steht in keiner Tabelle, hat aber Schleifenkennzeichen und 46 Knoten wie `walk.anm`, geht in 40 Bildern 249 Einheiten zurück und endet in der Anfangspose; neun Raumskripte nennen sie (palace/s_throne, rain/temple und andere). Am Bild geprüft an David, Sekune, Vivienne, Jug, Cagen und Chiaro. Die Geschwindigkeit bleibt die des Gehens und Rennens, die Animation läuft entsprechend schneller (Gehen 1,2, Rennen 3,3 Bilder je Takt). Der Werwolf hat keinen eigenen Rückwärtsgang und behält den normalen. Test `game_face_legs`.

## Eingabesystem

davhouse setzt `set_input_system(1)` genau dann, wenn der Spieler handeln soll, und 2 in Zwischenszenen. Ob 2 die Eingabe im Original sperrt, ist offen; der Kern sperrt nicht (`GameSession::input_system()` zum Lesen). Test-Spieler und Autopilot greifen bei 2 nicht an.
