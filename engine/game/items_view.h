#pragma once
#include <string>

#include "ui/ui_state.h"

namespace silver::game {

class GameSession;
class ItemSystem;

// Füllt die Gegenstandsteile der Oberflächendaten (ui::PartyView, engine/ui/ui_state.h) aus dem ItemSystem: die acht
// Untermenüs des Kreismenüs, Rucksack (Tränke, Schlüssel, Story), Inventar, Gold, Pfeile, aufgehobenen Gegenstand,
// Schild und Kugel je Held, Werte des Helden aus der GameDatabase. Die Helden selbst (Porträt, Leben, Auswahl)
// trägt die Ansicht vorher ein; heroes[i] gehört zu s.party()[i].
//
// Gruppierung (eigene Wahl nach Handbuch S. 10 bis 12): je Untermenü ein Feld je Gegenstandsart mit der Zahl der
// Stücke in der ganzen Gruppe; ItemView::id ist die Kennung eines Stücks, bevorzugt eines des Helden `current`
// (sonst eines anderen: "benutzen" tauscht es dann zu ihm). Grüner Edelstein: der Held `current` hat die Art
// ausgerüstet. Ring (piepower): Ladung, bei Schilden die Stärke, bei Fernwaffen die Munition.
void fill_item_view(const GameSession& s, const ItemSystem& items, int current, ui::PartyView& out);

// Gruppe der Gegenstandsart im Kreismenü; Backpack für Tränke, Schlüssel, Story. -1, wenn sie nicht erscheint
// (Gold, Köcher: Vorrat; Gegnerwaffen ohne Symbol).
int pie_category_of(const ItemSystem& items, int type);

}  // namespace silver::game
