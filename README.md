# Cover art menu for R4

A Nintendo DS game menu for the R4 SDHC Gold Pro flashcard (r4isdhc.com, 2014 and later). Covers scroll in a carousel on the top screen and a touch list sits on the bottom one.

![Preview of the menu with sample games](docs/preview.png)

**Status:** tested on the melonDS emulator and on a DS Lite with an R4 flashcard. License: [MIT](LICENSE).

## Install

Follow [INSTALL.txt](INSTALL.txt). The card files are in `sd-card/`; `BOOT.NDS` is not included: download it from the [latest release](../../releases/latest) or build your own (see Build), then copy it to the root of the card. Do not use them on another R4 model: the wrong loader can damage the card.

Check the label and website of your card:

| Card | Use this package? |
| --- | --- |
| r4isdhc**.com**, 2014 and later | Yes. This is the variant Pico Loader (`DSTT`) and nds-miniboot (`r4isdhc`) target |
| r4isdhc.com RTS (black), r4isdhc.hk 2020+, r4isdhc.com.cn | No. They need a different loader |

For a Portuguese menu, build it with `./build.sh UI_LANG=pt`. The card folders are the same in every language.

## Emulators

Put each emulator (`.nds`, not included) in `emu/nes`, `emu/gb` (Game Boy, Color and Super Game Boy) or `emu/gba`. The "Emulators" tab shows it with its own icon; the ROM is chosen inside the emulator.

## Rename your dumps

`tools/rename_games.py` (Python 3, no extra packages) renames games to `Title (Region).nds`, using the data inside each file. The save and the matching cover follow. Without `--apply` it only shows the plan.

```sh
python3 tools/rename_games.py /path/to/card
python3 tools/rename_games.py /path/to/card --apply
python3 tools/rename_games.py /path/to/card --undo
```

## Build

Only Docker is needed. The output is `BOOT.nds`; copy it to the card as `BOOT.NDS`.

```sh
./build.sh              # English
./build.sh UI_LANG=pt   # Portuguese
```

Each file in `lang/` holds the strings of one language, including the banner title. To add a language, copy `lang/en.h` to `lang/xx.h`, translate it and run `./build.sh UI_LANG=xx`. The fonts cover Latin, kana and common kanji (JIS level 1, medium font only).

To regenerate fonts and textures (Python with Pillow): `python3 tools/gen_assets.py tools/Nunito.ttf NotoSansJP-VF.ttf` (the second font is optional and adds Japanese). For the icon: `python3 tools/gen_icon.py`.

## Code

| File | Role |
| --- | --- |
| `arm9/source/main.c` | List, buttons, touch and messages |
| `arm9/source/carousel.c` | 3D carousel |
| `arm9/source/library.c` | Game search, index and favorites |
| `arm9/source/covers.c`, `png.arm.c` | Cover reading, scaling and cache |
| `arm9/source/draw.arm.c` | 2D drawing |
| `arm9/source/launch.c` | Hand-off to Pico Loader |
| `arm7/source/main.c` | Input, clock and ARM7 start |

## License and credits

The code written for this project is under the [MIT license](LICENSE). Third-party components keep their own licenses, listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). If you redistribute the binaries, include `LICENSE`, that file and `licenses/`.
