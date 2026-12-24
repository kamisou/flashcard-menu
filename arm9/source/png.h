#pragma once
#include <nds.h>
#include <stdbool.h>
#include <stdio.h>
typedef enum { PNG_LIDO, PNG_RUIM, PNG_OUTRO_TIPO } ResultadoPng;
// inicio recebe largura e altura; linha recebe cada linha ja em RGB de 24 bits.
ResultadoPng png_ler(FILE *f, bool (*inicio)(int, int), void (*linha)(int, const u8 *));
