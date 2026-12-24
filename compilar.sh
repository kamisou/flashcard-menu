#!/bin/sh
# Compila o menu com a imagem oficial do BlocksDS. Resultado: BOOT.nds
cd "$(dirname "$0")" && docker run --rm -v "$PWD:/w" -w /w skylyrac/blocksds:slim-latest make "$@"
