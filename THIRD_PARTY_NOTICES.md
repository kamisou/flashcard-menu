# Third-party notices

The MIT license in `LICENSE` covers the code written for this project, not the components below.

| Component | Where | License | Text |
| --- | --- | --- | --- |
| [Pico Loader](https://github.com/LNH-team/pico-loader) 1.7.1, unmodified `DSTT` release | `sd-card/_pico/` | Zlib | `licenses/pico-loader-Zlib.txt` |
| Pico Loader interface header | `arm9/source/picoLoader7.h` | Zlib | `licenses/pico-loader-Zlib.txt` |
| Inside Pico Loader: libtwl | `sd-card/_pico/` | Zlib | `licenses/pico-loader-libtwl-Zlib.txt` |
| Inside Pico Loader: dsi_sdmmc | `sd-card/_pico/` | MIT | `licenses/pico-loader-dsi_sdmmc.txt` |
| Inside Pico Loader: mini-printf, TLSF, newlib | `sd-card/_pico/` | BSD | `licenses/pico-loader-{mini-printf,tlsf,newlib}.txt` |
| [nds-miniboot](https://github.com/asiekierka/nds-miniboot) with FatFs | `sd-card/r4.dat` | Zlib and FatFs | `licenses/nds-miniboot.txt` |
| TTCARD DLDI driver (by Chishm), shipped with nds-miniboot | `sd-card/r4.dat` | No license stated (see below) | none |
| [BlocksDS](https://github.com/blocksds/sdk) libnds | `BOOT.NDS` | Zlib | `licenses/libnds-Zlib.txt` |
| FatFs | `BOOT.NDS` | FatFs (BSD style) | `licenses/FatFs.txt` |
| BlocksDS startup code (crt0), unmodified, [source](https://github.com/blocksds/sdk/tree/master/sys/crts) | `BOOT.NDS` | MPL 2.0 | `licenses/blocksds-crt0-MPL-2.0.txt` |
| picolibc | `BOOT.NDS` | BSD and others | `licenses/picolibc.txt` |
| stb_image, **modified** (JPEG row callback) | `arm9/source/stb_image.h` | Public domain or MIT | end of the file |
| pngle | `arm9/source/pngle.*` | MIT | `licenses/pngle-MIT.txt` |
| miniz | `arm9/source/miniz*` | Unlicense | `licenses/miniz-unlicense.txt` |
| Nunito font, also rendered into the menu bitmaps | `tools/Nunito.ttf`, `arm9/source/assets.c` | OFL 1.1 | `licenses/Nunito-OFL.txt` |
| BlocksDS makefile templates | `Makefile*` | CC0 1.0 | file headers |

**Open point:** the TTCARD driver inside `r4.dat` comes from the flashcard vendor ecosystem and nds-miniboot says individual card binaries may have their own licenses. No license text for it was found.
