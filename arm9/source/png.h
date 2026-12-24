#pragma once
#include <nds.h>
#include <stdbool.h>
#include <stdio.h>
typedef enum { PNG_DONE, PNG_BAD, PNG_UNSUPPORTED } PngResult;
// begin gets width and height; row gets each row already as 24 bit RGB.
PngResult png_read(FILE *f, bool (*start)(int, int), void (*row)(int, const u8 *));
