# VM: Skriptfunktionen zu Raum, Gegenstand, Kampf, Ton, Kamera, Dialog, Sonstiges

Ausgelagert aus `docs/module-vm.md`, dort Einleitung und Lesart.

### Raum (22)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 7 | `save_pos_to_room_memory` | 4 |  | 51 | Name nach Katalog |
| 14 | `remove_face` | 1 |  | 26 | Name nach Katalog |
| 44 | `char_exit_door` | 2 |  | 23 | Name nach Katalog |
| 64 | `set_door_particle_effect` | 4 | ja | 16 | Name nach Katalog |
| 77 | `fn_77` | 4 |  | 12 | unbenannt, Gruppe vermutet |
| 113 | `fn_113` | 4 |  | 7 | unbenannt, Gruppe vermutet |
| 124 | `fn_124` | 4 |  | 4 | unbenannt, Gruppe vermutet |
| 130 | `fn_130` | 2 | ja | 7 | unbenannt, Gruppe vermutet |
| 138 | `fn_138` | 1 | ja | 96 | unbenannt, Gruppe vermutet |
| 157 | `fn_157` | 4 | ja | 1 | unbenannt, Gruppe vermutet |
| 160 | `play_2d_anim` | 4 | ja | 325 | Name nach Katalog |
| 171 | `fn_171` | 2 | ja | 39 | unbenannt, Gruppe vermutet |
| 191 | `fn_191` | 3 | ja | 46 | unbenannt, Gruppe vermutet |
| 192 | `fn_192` | 3 | ja | 15 | unbenannt, Gruppe vermutet |
| 193 | `fn_193` | 4 |  | 2 | unbenannt, Gruppe vermutet |
| 203 | `fn_203` | 1 |  | 4 | unbenannt, Gruppe vermutet |
| 209 | `fn_209` | 1 | ja | 22 | unbenannt, Gruppe vermutet |
| 216 | `load_pos_from_room_memory` | 2 |  | 24 | Name nach Katalog |
| 230 | `fn_230` | 4 |  | 45 | unbenannt, Gruppe vermutet |
| 278 | `fn_278` | 3 |  | 63 | unbenannt, Gruppe vermutet |
| 279 | `set_scene_overwrite_act` | 3 |  | 72 | Name nach Katalog |
| 280 | `fn_280` | 3 |  | 17 | unbenannt, Gruppe vermutet |

### Gegenstand (14)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 6 | `add_item_to_char` | 4 | ja | 567 | Name nach Katalog |
| 48 | `create_item` | 1 | ja | 39 | Name nach Katalog |
| 96 | `fn_96` | 2 |  | 4 | unbenannt, Gruppe vermutet |
| 97 | `char_remove_magic_and_weapons` | 1 |  | 31 | Name nach Katalog |
| 154 | `put_item_in_position` | 4 | ja | 27 | Name nach Katalog |
| 174 | `get_char_item_if_equiped` | 2 | ja | 11 | Name nach Katalog |
| 176 | `get_char_item_if_exists` | 2 | ja | 3 | Name nach Katalog |
| 181 | `remove_item_from_pie` | 1 |  | 7 | Name nach Katalog |
| 182 | `fn_182` | 2 |  | 6 | unbenannt, Gruppe vermutet |
| 184 | `load_item` | 1 |  | 78 | Name nach Katalog |
| 202 | `fn_202` | 3 |  | 3 | unbenannt, Gruppe vermutet |
| 229 | `toggle_or_use_char_item` | 2 |  | 14 | Name nach Katalog |
| 247 | `fn_247` | 2 |  | 8 | unbenannt, Gruppe vermutet |
| 253 | `fn_253` | 2 |  | 4 | unbenannt, Gruppe vermutet |

### Kampf (27)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 1 | `fn_1` | 2 |  | 50 | unbenannt, Gruppe vermutet |
| 2 | `fn_2` | 1 |  | 47 | unbenannt, Gruppe vermutet |
| 13 | `char_play_attack_anim` | 4 |  | 11 | Name nach Katalog |
| 23 | `fn_23` | 2 |  | 63 | unbenannt, Gruppe vermutet |
| 25 | `fn_25` | 2 |  | 56 | unbenannt, Gruppe vermutet |
| 28 | `char_shoot_char` | 2 |  | 2 | Name nach Katalog |
| 29 | `char_shoot_bow` | 2 |  | 3 | Name nach Katalog |
| 30 | `fn_30` | 2 |  | 10 | unbenannt, Gruppe vermutet |
| 41 | `fn_41` | 1 |  | 12 | unbenannt, Gruppe vermutet |
| 58 | `fn_58` | 1 |  | 3 | unbenannt, Gruppe vermutet |
| 60 | `fn_60` | 1 |  | 20 | unbenannt, Gruppe vermutet |
| 67 | `kill_char` | 1 |  | 9 | Name nach Katalog |
| 72 | `freeze_enemy` | 1 |  | 162 | Name nach Katalog |
| 100 | `fn_100` | 4 |  | 1 | unbenannt, Gruppe vermutet |
| 129 | `get_num_of_enemies` | 0 | ja | 175 | Name nach Katalog |
| 150 | `create_enemy_through_door` | 4 | ja | 48 | Name nach Katalog |
| 151 | `create_enemy` | 4 | ja | 672 | Name nach Katalog |
| 164 | `run_enemy_generator` | 2 | ja | 277 | Name nach Katalog |
| 165 | `run_wandering_generator` | 2 | ja | 104 | Name nach Katalog |
| 199 | `char_attack` | 2 |  | 88 | Name nach Katalog |
| 232 | `play_tele_effect_at_pos` | 2 | ja | 19 | Name nach Katalog |
| 244 | `play_3d_fx` | 4 | ja | 99 | Name nach Katalog |
| 246 | `apply_effect_on_char` | 4 | ja | 138 | Name nach Katalog |
| 259 | `fn_259` | 1 |  | 11 | unbenannt, Gruppe vermutet |
| 260 | `fn_260` | 3 |  | 39 | unbenannt, Gruppe vermutet |
| 263 | `play_char_ai_script` | 2 |  | 305 | Name nach Katalog |
| 286 | `remove_effect` | 1 |  | 11 | Name nach Katalog |

### Ton (13)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 88 | `stop_bgm` | 1 |  | 62 | Name nach Katalog |
| 89 | `fn_89` | 1 |  | 13 | unbenannt, Gruppe vermutet |
| 117 | `fn_117` | 4 |  | 1 | unbenannt, Gruppe vermutet |
| 127 | `fn_127` | 2 |  | 4 | unbenannt, Gruppe vermutet |
| 159 | `fn_159` | 2 |  | 9 | unbenannt, Gruppe vermutet |
| 162 | `play_loaded_sound` | 4 | ja | 1197 | Name nach Katalog |
| 189 | `load_sound_set` | 1 |  | 444 | Name nach Katalog |
| 200 | `play_bgm` | 1 | ja | 184 | Name nach Katalog |
| 236 | `fn_236` | 4 | ja | 55 | unbenannt, Gruppe vermutet |
| 251 | `fn_251` | 2 |  | 9 | unbenannt, Gruppe vermutet |
| 282 | `fn_282` | 2 |  | 46 | unbenannt, Gruppe vermutet |
| 284 | `set_sound_volume` | 2 |  | 400 | Name nach Katalog |
| 293 | `stop_playing_sound` | 1 |  | 32 | Name nach Katalog |

### Kamera (3)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 94 | `is_not_force_scrolling` | 0 | ja | 39 | Name nach Katalog |
| 255 | `force_scroll_to_pos` | 1 |  | 58 | Name nach Katalog |
| 275 | `fn_275` | 2 |  | 26 | unbenannt, Gruppe vermutet |

### Dialog (6)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 75 | `start_dialog` | 2 |  | 406 | Name nach Katalog |
| 110 | `load_next_dialog` | 2 | ja | 283 | Name nach Katalog |
| 223 | `resume_conversation` | 0 |  | 107 | Name nach Katalog |
| 264 | `fn_264` | 1 |  | 78 | unbenannt, Gruppe vermutet |
| 268 | `fn_268` | 2 |  | 144 | unbenannt, Gruppe vermutet |
| 269 | `load_dialog_by_number` | 3 |  | 284 | Name nach Katalog |

### Sonstiges (113)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 0 | `fn_0` | 2 |  | 1 | unbenannt |
| 3 | `fn_3` | 0 |  | 2 | unbenannt |
| 5 | `fn_5` | ? |  | 0 | nie aufgerufen |
| 9 | `fn_9` | 1 | ja | 27 | unbenannt |
| 10 | `fn_10` | 1 | ja | 1 | unbenannt |
| 11 | `fn_11` | 0 |  | 1 | unbenannt |
| 17 | `fn_17` | ? |  | 0 | nie aufgerufen |
| 18 | `fn_18` | 1 |  | 1 | unbenannt |
| 21 | `fn_21` | 2 |  | 1 | unbenannt |
| 27 | `fn_27` | ? |  | 0 | nie aufgerufen |
| 38 | `fn_38` | 0 |  | 1 | unbenannt |
| 45 | `fn_45` | 1 | ja | 3 | unbenannt |
| 46 | `fn_46` | 2 |  | 1 | unbenannt |
| 49 | `fn_49` | ? |  | 0 | nie aufgerufen |
| 52 | `fn_52` | 1 |  | 52 | unbenannt |
| 56 | `fn_56` | 2 | ja | 5 | unbenannt |
| 57 | `fn_57` | ? |  | 0 | nie aufgerufen |
| 61 | `fn_61` | 0 |  | 3 | unbenannt |
| 68 | `fn_68` | 0 |  | 1 | unbenannt |
| 69 | `fn_69` | 1 |  | 5 | unbenannt |
| 73 | `fn_73` | 0 |  | 3 | unbenannt |
| 74 | `fn_74` | 0 | ja | 12 | unbenannt |
| 76 | `fn_76` | 0 | ja | 1 | unbenannt |
| 78 | `fn_78` | 1 |  | 21 | unbenannt |
| 82 | `fn_82` | ? |  | 0 | nie aufgerufen |
| 87 | `fn_87` | ? |  | 0 | nie aufgerufen |
| 90 | `fn_90` | 1 |  | 25 | unbenannt |
| 91 | `fn_91` | ? |  | 0 | nie aufgerufen |
| 98 | `alloc_space_in_general_heap` | 0 | ja | 5 | Name nach Katalog |
| 107 | `fn_107` | 2 |  | 3 | unbenannt |
| 109 | `fn_109` | 0 | ja | 104 | unbenannt |
| 111 | `fn_111` | 0 | ja | 42 | unbenannt |
| 115 | `fn_115` | 0 |  | 4 | unbenannt |
| 116 | `fn_116` | 0 | ja | 1 | unbenannt |
| 118 | `get_input_sys` | 0 | ja | 305 | Name nach Katalog |
| 122 | `fn_122` | ? |  | 0 | nie aufgerufen |
| 131 | `fn_131` | ? |  | 0 | nie aufgerufen |
| 132 | `fn_132` | ? |  | 0 | nie aufgerufen |
| 133 | `fn_133` | 0 |  | 4 | unbenannt |
| 134 | `fn_134` | 0 | ja | 11 | unbenannt |
| 137 | `fn_137` | ? |  | 0 | nie aufgerufen |
| 139 | `fn_139` | 0 | ja | 11 | unbenannt |
| 142 | `fn_142` | 0 |  | 1 | unbenannt |
| 144 | `fn_144` | 0 |  | 1 | unbenannt |
| 145 | `fn_145` | ? |  | 0 | nie aufgerufen |
| 153 | `fn_153` | 2 |  | 5 | unbenannt |
| 156 | `fn_156` | 2 |  | 11 | unbenannt |
| 158 | `fn_158` | 1 |  | 1 | unbenannt |
| 169 | `fn_169` | ? |  | 0 | nie aufgerufen |
| 170 | `fn_170` | 1 |  | 40 | unbenannt |
| 173 | `fn_173` | ? |  | 0 | nie aufgerufen |
| 175 | `fn_175` | 1 | ja | 20 | unbenannt |
| 177 | `fn_177` | 0 |  | 2 | unbenannt |
| 180 | `fn_180` | 1 |  | 5 | unbenannt |
| 185 | `fn_185` | 1 |  | 1 | unbenannt |
| 186 | `fn_186` | ? |  | 0 | nie aufgerufen |
| 190 | `fn_190` | ? |  | 0 | nie aufgerufen |
| 195 | `fn_195` | 0 |  | 1 | unbenannt |
| 196 | `fn_196` | ? |  | 0 | nie aufgerufen |
| 201 | `fn_201` | 0 |  | 4 | unbenannt |
| 204 | `fn_204` | 1 |  | 2 | unbenannt |
| 205 | `log_string` | 1 |  | 798 | Name nach Katalog |
| 206 | `log_var` | 1 |  | 172 | Name nach Katalog |
| 207 | `fn_207` | 4 |  | 1 | unbenannt |
| 208 | `fn_208` | 0 | ja | 7 | unbenannt |
| 210 | `fn_210` | 0 |  | 9 | unbenannt |
| 211 | `randomize_int` | 2 | ja | 871 | Name nach Katalog |
| 212 | `fn_212` | ? |  | 0 | nie aufgerufen |
| 213 | `reset_local_timer` | 0 |  | 306 | Name nach Katalog |
| 215 | `fn_215` | ? |  | 0 | nie aufgerufen |
| 218 | `fn_218` | 0 |  | 2 | unbenannt |
| 219 | `fn_219` | 0 |  | 20 | unbenannt |
| 220 | `fn_220` | 0 |  | 1 | unbenannt |
| 221 | `fn_221` | 0 |  | 1 | unbenannt |
| 222 | `fn_222` | 1 |  | 1 | unbenannt |
| 228 | `fn_228` | ? |  | 0 | nie aufgerufen |
| 233 | `fn_233` | ? |  | 0 | nie aufgerufen |
| 235 | `fn_235` | ? |  | 0 | nie aufgerufen |
| 237 | `fn_237` | 1 | ja | 2 | unbenannt |
| 238 | `fn_238` | 1 |  | 5 | unbenannt |
| 239 | `fn_239` | ? |  | 0 | nie aufgerufen |
| 240 | `fn_240` | 4 |  | 1 | unbenannt |
| 242 | `fn_242` | ? |  | 0 | nie aufgerufen |
| 243 | `fn_243` | 1 |  | 2 | unbenannt |
| 248 | `fn_248` | 2 |  | 7 | unbenannt |
| 249 | `fn_249` | 2 |  | 11 | unbenannt |
| 258 | `fn_258` | 1 |  | 9 | unbenannt |
| 261 | `fn_261` | ? |  | 0 | nie aufgerufen |
| 270 | `fn_270` | 0 |  | 3 | unbenannt |
| 272 | `fn_272` | 1 |  | 6 | unbenannt |
| 273 | `set_input_system` | 1 |  | 568 | Name nach Katalog |
| 274 | `fn_274` | 2 |  | 7 | unbenannt |
| 276 | `fn_276` | 1 |  | 26 | unbenannt |
| 277 | `fn_277` | 2 |  | 18 | unbenannt |
| 281 | `fn_281` | 2 |  | 1 | unbenannt |
| 283 | `fn_283` | ? |  | 0 | nie aufgerufen |
| 285 | `fn_285` | 0 |  | 47 | unbenannt |
| 287 | `set_input_sys_2_if_pos_occupied` | 2 |  | 13 | Name nach Katalog |
| 289 | `fn_289` | ? |  | 0 | nie aufgerufen |
| 290 | `fn_290` | 1 | ja | 62 | unbenannt |
| 291 | `fn_291` | 1 | ja | 5 | unbenannt |
| 292 | `fn_292` | 0 |  | 4 | unbenannt |
| 296 | `fn_296` | 2 |  | 1 | unbenannt |
| 297 | `is_local_timer_greater_than` | 1 | ja | 251 | Name nach Katalog |
| 298 | `is_local_timer_between` | 2 | ja | 2 | Name nach Katalog |
| 302 | `open_save_screen` | 1 |  | 49 | Name nach Katalog |
| 303 | `fn_303` | 1 |  | 30 | unbenannt |
| 307 | `fn_307` | 1 |  | 2 | unbenannt |
| 308 | `fn_308` | 0 |  | 12 | unbenannt |
| 309 | `fn_309` | ? |  | 0 | nie aufgerufen |
| 310 | `fn_310` | ? |  | 0 | nie aufgerufen |
| 311 | `fn_311` | ? |  | 0 | nie aufgerufen |
| 312 | `fn_312` | ? |  | 0 | nie aufgerufen |
