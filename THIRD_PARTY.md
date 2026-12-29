# Third-party sources

The shared engine code (logging, test framework, screen scaling, SDL2 window and audio layer for macOS and Linux) comes from [anvil](https://github.com/maluramichael/anvil) (Apache-2.0, same author), fetched by CMake on a fixed tag (`FetchContent_Declare(anvil ...)` in `CMakeLists.txt`). On macOS and Linux it uses [SDL2](https://libsdl.org/) (zlib license) from the system. The game links [Lua](https://www.lua.org/) 5.4.9 (MIT license, Copyright 1994-2026 Lua.org, PUC-Rio, carried by anvil as `anvil::lua`) for logic mods (`engine/mods`, `docs/modding.md`). The license text is in `NOTICE`, which the setup installs next to the program. The movies of the GOG releases are decoded with [libtheora](https://theora.org/) 1.2.0 and [libogg](https://xiph.org/ogg/) 1.3.6 (both BSD-3-Clause, Xiph.org Foundation), fetched by CMake on the release commits; only the decoder sources are built. Their license texts are in `NOTICE` too. The launcher is the one of anvil (`anvil::launcher`, `anvil::launcher_ui`); it embeds static cuts of the [Archivo](https://github.com/Omnibus-Type/Archivo) typeface (SIL Open Font License 1.1, text in `NOTICE`) and draws them with [stb_truetype](https://github.com/nothings/stb) (public domain).

The following projects were read to learn the file formats of Silver; the code here was written independently from that knowledge.

| Project | License | Used for |
|---|---|---|
| [silvie](https://github.com/othias/silvie) by Lucas Petitiot, asset extractor for Silver | GPL-3.0 | Field layouts of RAW, PAK, SPR, ENG and CHR files, the ENG obfuscation key |
| dernc by Jon Skeet (bundled with silvie) | | How RNC ProPack method 1 decompression works |
| [silver-reversing-sct](https://github.com/nadavshemesh/silver-reversing-sct) by nadavshemesh | none stated | SCT script format and catalogs of items, enemies, characters and game functions (planned) |

Findings that go beyond these sources (for example the texture chunk size rule in CHR files or the command values in sprite animations) are marked in [docs/formate.md](docs/formate.md).
