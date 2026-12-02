# Third-party sources

No third-party code is included in this repository. The following projects were read to learn the file formats of Silver; the code here was written independently from that knowledge.

| Project | License | Used for |
|---|---|---|
| [silvie](https://github.com/othias/silvie) by Lucas Petitiot, asset extractor for Silver | GPL-3.0 | Field layouts of RAW, PAK, SPR, ENG and CHR files, the ENG obfuscation key |
| dernc by Jon Skeet (bundled with silvie) | | How RNC ProPack method 1 decompression works |
| [silver-reversing-sct](https://github.com/nadavshemesh/silver-reversing-sct) by nadavshemesh | none stated | SCT script format and catalogs of items, enemies, characters and game functions (planned) |

Findings that go beyond these sources (for example the texture chunk size rule in CHR files or the command values in sprite animations) are marked in [docs/formate.md](docs/formate.md).
