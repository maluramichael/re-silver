# Kampf: Bildbelege

Ausgelagert aus `docs/module-kampf.md`.

## Bildbelege

Im Bilderordner der Karte (`kampf-*`, BMP und PNG), Entwicklungsrechner, 640 x 480, `-zoom` Ausschnitte vergrößert. davhouse: `silver.exe -game -mute -combat-bot -input "wait,32;shot,...;..."` (Takte wie angegeben); swamp7: `-game verdante/swamp7 -controls modern -input "...hold,s;wait,0.25;release,s;key,j;..."`.

| Datei | Inhalt |
|---|---|
| `kampf-uebung-grossvater` | Takt 640, davhouse act2: David führt nach dem Hinweis SYSTEM "attack" den schnellen Hieb aus, der Großvater sieht zu |
| `kampf-schlag-treffer`, `-zoom` | Takt 1134, Übungskampf: Davids Hieb trifft den Großvater (10 Schaden), Großvater in der Trefferanimation, Lebensbalken über ihm; Schwerter an Knoten 39 |
| `kampf-gegner-greift-an`, `-zoom` | Takt 1176, der Großvater (`char_attack`) holt zum Hieb auf David aus, zwei Takte vor dem Treffer |
| `kampf-grunts-grossvater-hilft`, `-zoom` | Takt 2640, nach Fuges Abgang: ein Grunt greift an, David und der Großvater (jetzt Verbündeter) kämpfen; Davids Balken im HUD rot |
| `kampf-ausgang-offen-barabott` | Takt 3040: nach dem Tod beider Grunts ist Ausgang 0 offen, David ist durch ihn nach verdante/barabott gegangen |
| `kampf-modern-swamp7`, `-treffer` | modernes Schema in verdante/swamp7: S bewegt David zu den angehaltenen Sumpfwesen, J schlägt das automatische Ziel (Schwertzeiger), das große Sumpfwesen wacht auf und wehrt sich; im zweiten Bild steht es vor David (Figuren verdecken einander, kein Abstand in der Tiefe) |
| `kampf-gegner-sichtbar-burntedg` | verdante/burntedg: die vier Gegner aus `create_enemy` (flatnose, flatnosr), in der dritten Runde noch unsichtbar, jetzt mit Figur |
| `integration-kampf-shell-vor-dem-angriff`, `integration-kampf-shell-grunt-faellt` | Spielablauf nach der Zusammenführung: `silver.exe -shell -no-intro -mute -combat-bot -input "wait,1;click,320,353;wait,1;click,320,353;wait,110;shot,..."`, echte Dialoge, Schwert und Schild aus dem Rucksack. Takt rund 3.660: nach Fuges Abgang (`grafug`) warten die Grunts links, David und der Großvater auf der Brücke, Lebensbalken über dem Großvater (im Übungskampf verletzt); Takt rund 3.740: ein Grunt fällt unter Davids Hieb, Lebensbalken über ihm und dem Großvater. Beide Grunts sterben in Takt 3.708 und 3.757 |
