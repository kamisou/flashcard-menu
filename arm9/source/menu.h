#pragma once
#include <nds.h>
#include <stdbool.h>
#include "recursos.h"

#define PASTA_MENU   "/_menu"
#define PASTA_CACHE  "/_menu/cache"
#define PASTA_CAPAS  "/capas"
#define PASTA_PICO   "/_pico"
#define MAX_JOGOS    600

// ---------- biblioteca.c ----------
typedef struct {
    char *caminho;        // UTF-8, a partir da raiz do cartao
    u16  titulo[64];      // UTF-16, uma linha
    u16  produtora[40];
    char codigo[5];
    bool favorito, tem_icone;
    u16  paleta[16];
    u8   icone[512];      // 32x32, 4 bpp, blocos 8x8
} Jogo;

extern Jogo **jogos;      // ordenados por titulo
extern int n_jogos;
void biblioteca_carregar(bool reler, void (*progresso)(int achados));
void biblioteca_salvar_favoritos(void);
void biblioteca_salvar_ultimo(const char *caminho);
bool biblioteca_ler_ultimo(char *destino, int tam);
int  utf8_para_utf16(const char *s, u16 *d, int max);
u32  hash_texto(const char *s);

// ---------- capas.c ----------
#define CAPA_L 128
#define CAPA_A 115
typedef enum { CAPA_OK, CAPA_AUSENTE, CAPA_RUIM } EstadoCapa;
typedef struct { u16 larg, alt; u8 matiz, satur; EstadoCapa estado; } InfoCapa;
void capas_indexar(void);
void capas_preparar(bool (*progresso)(int feitas, int total));
// Preenche px (128x128 RGB555 + bit de alfa). Se nao houver capa, desenha uma provisoria.
void capa_carregar(const Jogo *j, u16 *px, InfoCapa *info);

// ---------- desenho.c (telas em memoria, RGB555) ----------
typedef struct { u16 *px; int larg, alt, passo; } Tela;
u16  mistura(u16 a, u16 b, int f);                 // f de 0 (a) a 32 (b)
u16  hsv(int matiz, int s, int v);                 // 0..255 cada
void retangulo(Tela *t, int x, int y, int l, int a, u16 cor);
void retangulo_redondo(Tela *t, int x, int y, int l, int a, int raio, u16 cor);
void mascara(Tela *t, int x, int y, int l, int a, const u8 *m, u16 cor);
void icone(Tela *t, int x, int y, int escala, const Jogo *j);
int  largura_texto(const Fonte *f, const u16 *s);
int  texto(Tela *t, const Fonte *f, int x, int y, const u16 *s, int max, u16 cor);
int  texto8(Tela *t, const Fonte *f, int x, int y, const char *s, u16 cor);
int  largura8(const Fonte *f, const char *s);
const Glifo *glifo(const Fonte *f, u16 c);
bool fonte_cobre(const Fonte *f, const u16 *s);
int  cortar_texto(const Fonte *f, const u16 *s, int max, u16 *d, int maxd);

// ---------- vitrine.c (tela de cima, 3D) ----------
void vitrine_iniciar(void);
void vitrine_lista(const int *ordem, int n);
void vitrine_quadro(int pos, bool parado, int saida); // pos: indice * 256
void vitrine_vblank(void);
void vitrine_titulo(const Jogo *j);
void vitrine_cor(int *matiz, int *satur);

// ---------- abrir.c ----------
typedef enum { ABRIR_OK, FALTA_MOTOR, CRIPTOGRAFADO, NAO_LEU, CAMINHO_LONGO } ErroAbrir;
ErroAbrir abrir_verificar(const Jogo *j);
ErroAbrir abrir_preparar(const Jogo *j);            // carrega o motor na memoria
void abrir_executar(void) __attribute__((noreturn));
