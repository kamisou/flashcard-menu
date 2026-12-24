#!/bin/sh
# Builds the menu with the official BlocksDS image. Output: BOOT.nds. Portuguese: ./build.sh UI_LANG=pt
cd "$(dirname "$0")" && docker run --rm -v "$PWD:/w" -w /w skylyrac/blocksds:slim-latest make "$@"
