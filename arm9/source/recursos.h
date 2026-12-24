// Gerado por tools/gera_recursos.py. Nao edite.
#pragma once
#include <nds/ndstypes.h>
typedef struct { u16 cod; u8 w, h; s8 x, y; u8 av; u32 off; } Glifo;
typedef struct { const Glifo *g; const u8 *px; u16 n; u8 altura, asc; } Fonte;
extern const u8 px_grande[47580];
extern const Fonte fonte_grande;
extern const u8 px_media[29003];
extern const Fonte fonte_media;
extern const u8 px_pequena[20758];
extern const Fonte fonte_pequena;
extern const u8 tex_coracao[1024];
extern const u8 tex_disco[1024];
extern const u8 tex_bolinhas[1024];
extern const u8 px_coracao[144];
extern const u8 tex_sombra[4096];
extern const u8 tex_moldura[4096];
