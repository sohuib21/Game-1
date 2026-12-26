# What we use, and its licence

| What | Where from | Licence | Used for |
| --- | --- | --- | --- |
| Paintings in `docs/heroes/` | made for this project | ours | characters, room |
| wood_table_worn, oak_veneer_01, leather_red_02, painted_plaster_wall, rough_linen, rust_coarse_01, green_metal_rust | Poly Haven | CC0 | surfaces of the full 3D room (`tools/studio/fetch.py`) |
| Blender 4.3 | blender.org | GPL (what we make with it is ours) | building, films |
| VoxCPM2 | openbmb, Hugging Face | Apache-2.0 | `assets/voice/bear/`, `assets/voice/fox/`: the bear and the fox, AI voices. Say so in the credits |
| TRELLIS.2 weights (GGUF, by ilintar) | Microsoft, Hugging Face | MIT; its picture reader DINOv3 has [Meta's own licence](https://github.com/facebookresearch/dinov3/blob/main/LICENSE.md), read 25 December 2026: free use and changes, no military use, using it means accepting it; Sohuib accepted it on 25 December 2026. Do not ship its files in the game | `assets/heroes/fox.glb` and `bear.glb`, made from our painting; `bear_parts.blend`, `bear_parts.png` and `bear_paint.png` are our own work on the bear |
| Village pictures: two houses, bakery, clock tower, mill, well, trees, flower box, valley | Made for this game with the image tool in Sohuib's Figma, 26 December 2026, from our own descriptions | Our own work, no other game's design in it | `assets/village/art/`; the models `assets/village/*.glb` are made from them with TRELLIS.2 and `tools/game/village.sh` |
| aerial_grass_rock, cobblestone_floor_04, rustic_stone_wall | [Poly Haven](https://polyhaven.com) | CC0 | hill, road and garden walls of the village (`tools/studio/fetch.py`) |
| trellis.cpp 0.8.1 | github.com/pwilkin/trellis.cpp | MIT | runs TRELLIS.2 |
| Marhey, Arabic font | github.com/google/fonts, `ofl/marhey`, by namelatype | SIL OFL 1.1: free to ship with the game, keep `docs/menu/fonts/Marhey-OFL.txt` beside it | menu text and the key cards in the game (`game/Content/Fonts/`) |
| Menu pictures in `docs/menu/img/` | made by `docs/menu/make/bake.py` from our painting, and leather_red_02 and rough_linen (listed above) | ours | main menu prototype |
| 13 film sounds: paper, drawers, table, creaks, wind | archive.org, items Red_Library_Foley_Props_1, Red_Library_Foley_Props_2 and Red_Library_Nature_Wind (USC Cinema, Sunset Editorial), 26 December 2026 | CC0, as the archive's uploader marks it | `assets/sounds/`: one drawer, one creak, a few of paper and table, the whistling wind |
| Impact Sounds 1.0 | Kenney, kenney.nl, copy from github.com/mge372585-png/kenney-audio-packs, 26 December 2026 | CC0 | `assets/sounds/`: bear, steps, wood, plank |
| `Tick2.ogg` | Wikimedia Commons, by Marble Toast, 26 December 2026 | CC0 | `assets/sounds/clock_tick_loop.wav` |
| Casino Audio 1.1, RPG sounds | Kenney, kenney.nl, copy from github.com/zuujis-cc0/opengameart-kenney-sound-effect, 26 December 2026 | CC0 | `assets/sounds/`: cards, books, cloth, doors, creaks, metal |

Made here from our own painting: the eyes, lids, brows and noses of the fox and the bear (`tools/heroes/face.py`). Nothing from outside.

Made here for mission four, nothing from outside: the train, its keys, rail, toy blocks, ribbons, bow and stars (`tools/game/train_set.py`), and the key, rail, wheel and spring sounds (`tools/game/train_sounds.py`).
