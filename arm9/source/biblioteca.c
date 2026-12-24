// Procura os jogos no cartao e le titulo e icone de cada um.
#include "menu.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define ARQ_INDICE    PASTA_MENU "/biblioteca.bin"
#define ARQ_FAVORITOS PASTA_MENU "/favoritos.txt"
#define ARQ_ULTIMO    PASTA_MENU "/ultimo.txt"
#define MAGICA        0x31424C4D  // "MLB1"
#define FUNDO_MAX     5

Jogo **jogos;
int n_jogos;
static Jogo **antigos;
static int n_antigos;

int utf8_para_utf16(const char *s, u16 *d, int max)
{
    int n = 0;
    const u8 *p = (const u8 *)s;
    while (*p && n < max - 1) {
        u32 c = *p++;
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (extra) c &= 0x3F >> extra;
        while (extra-- && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 0x3F);
        d[n++] = c > 0xFFFF ? '?' : c;
    }
    d[n] = 0;
    return n;
}

u32 hash_texto(const char *s)
{
    u32 h = 2166136261u;
    for (; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    return h;
}

// Letra base, minuscula, para ordenar sem ligar para acentos.
static u16 base(u16 c)
{
    static const char tab[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo*ouuuuypy";
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xFF) return tab[c - 0xC0];
    return c;
}

static int comparar(const void *a, const void *b)
{
    const Jogo *x = *(Jogo **)a, *y = *(Jogo **)b;
    const u16 *p = x->titulo, *q = y->titulo;
    while (*p && base(*p) == base(*q)) p++, q++;
    int d = (int)base(*p) - (int)base(*q);
    return d ? d : strcasecmp(x->caminho, y->caminho);
}

static void aparar(u16 *s)
{
    int n = 0;
    while (s[n]) n++;
    while (n && s[n - 1] <= ' ') s[--n] = 0;
}

static void titulo_do_arquivo(Jogo *j)
{
    char nome[128];
    const char *b = strrchr(j->caminho, '/');
    snprintf(nome, sizeof nome, "%s", b ? b + 1 : j->caminho);
    char *p = strrchr(nome, '.');
    if (p) *p = 0;
    // tira marcas como "(USA)" ou "[!]" do fim
    for (p = nome + 1; *p; p++)
        if ((*p == '(' || *p == '[') && p[-1] == ' ') { p[-1] = 0; break; }
    utf8_para_utf16(nome, j->titulo, 64);
}

static bool ler_rom(Jogo *j)
{
    static u8 cab[512] ALIGN(32);
    static u8 faixa[0x840] ALIGN(32);
    FILE *f = fopen(j->caminho, "rb");
    if (!f) return false;
    setvbuf(f, NULL, _IONBF, 0);
    bool ok = fread(cab, 1, sizeof cab, f) == sizeof cab;
    if (ok) {
        memcpy(j->codigo, cab + 0x0C, 4);
        for (int i = 0; i < 4; i++)
            if (j->codigo[i] < '0' || j->codigo[i] > 'Z') j->codigo[0] = 0;
        u32 pos = *(u32 *)(cab + 0x68);
        if (pos >= 0x200 && fseek(f, pos, SEEK_SET) == 0 &&
            fread(faixa, 1, sizeof faixa, f) >= 0x440 && faixa[0] >= 1 && faixa[0] <= 3) {
            memcpy(j->icone, faixa + 0x20, 512);
            memcpy(j->paleta, faixa + 0x220, 32);
            for (int i = 0; i < 512; i++) if (j->icone[i]) { j->tem_icone = true; break; }
            // titulo em ingles; a ultima linha e a produtora
            u16 linhas[3][64] = {0};
            const u16 *t = (const u16 *)(faixa + 0x340);
            int l = 0, c = 0;
            for (int i = 0; i < 128 && t[i]; i++) {
                if (t[i] == '\n') { if (l == 2) break; l++; c = 0; continue; }
                if (t[i] == '\r') continue;
                if (c < 63) linhas[l][c++] = t[i];
            }
            while (l && !linhas[l][0]) l--;
            int n = 0;
            for (int k = 0; k < (l ? l : 1); k++) {
                aparar(linhas[k]);
                if (k && n < 62) j->titulo[n++] = ' ';
                for (u16 *p = linhas[k]; *p && n < 63; p++) j->titulo[n++] = *p;
            }
            j->titulo[n] = 0;
            aparar(j->titulo);
            if (l) {
                aparar(linhas[l]);
                memcpy(j->produtora, linhas[l], 39 * 2);
                if (!fonte_cobre(&fonte_pequena, j->produtora)) j->produtora[0] = 0;
            }
        }
    }
    fclose(f);
    if (!j->titulo[0] || !fonte_cobre(&fonte_media, j->titulo)) titulo_do_arquivo(j);
    return ok;
}

static Jogo *tirar_do_indice(const char *caminho)
{
    for (int i = 0; i < n_antigos; i++)
        if (antigos[i] && !strcmp(antigos[i]->caminho, caminho)) {
            Jogo *j = antigos[i];
            antigos[i] = NULL;
            return j;
        }
    return NULL;
}

static bool pasta_ignorada(const char *n)
{
    static const char *const fora[] = {"capas", "ttmenu", "moonshl2", "system", "System Volume Information"};
    if (n[0] == '_' || n[0] == '.' || n[0] == '$') return true;
    for (unsigned i = 0; i < sizeof fora / sizeof *fora; i++)
        if (!strcasecmp(n, fora[i])) return true;
    return false;
}

static bool novidade;

static void varrer(const char *pasta, int fundo, void (*progresso)(int))
{
    DIR *d = opendir(pasta[0] ? pasta : "/");
    if (!d) return;
    struct dirent *e;
    char *cam = malloc(512);
    while (cam && n_jogos < MAX_JOGOS && (e = readdir(d))) {
        if (snprintf(cam, 512, "%s/%s", pasta, e->d_name) >= 512) continue;
        if (e->d_type == DT_DIR) {
            if (fundo < FUNDO_MAX && !pasta_ignorada(e->d_name)) varrer(cam, fundo + 1, progresso);
            continue;
        }
        const char *ext = strrchr(e->d_name, '.');
        if (!ext || strcasecmp(ext, ".nds") || e->d_name[0] == '.' || e->d_name[0] == '_') continue;
        if (!fundo && !strcasecmp(e->d_name, "BOOT.NDS")) continue;
        Jogo *j = tirar_do_indice(cam);
        if (!j) {
            j = calloc(1, sizeof *j);
            if (!j) break;
            j->caminho = strdup(cam);
            if (!j->caminho || !ler_rom(j)) { free(j->caminho); free(j); continue; }
            novidade = true;
        }
        jogos[n_jogos++] = j;
        progresso(n_jogos);
    }
    free(cam);
    closedir(d);
}

static void ler_indice(void)
{
    FILE *f = fopen(ARQ_INDICE, "rb");
    if (!f) return;
    u32 cab[3];
    if (fread(cab, 4, 3, f) == 3 && cab[0] == MAGICA && cab[1] <= MAX_JOGOS && cab[2] == sizeof(Jogo))
        for (u32 i = 0; i < cab[1]; i++) {
            u16 tam;
            Jogo *j = malloc(sizeof *j);
            if (!j) break;
            if (fread(j, sizeof *j, 1, f) != 1 || fread(&tam, 2, 1, f) != 1 || tam >= 512 ||
                !(j->caminho = malloc(tam + 1))) { free(j); break; }
            if (fread(j->caminho, 1, tam, f) != tam) { free(j->caminho); free(j); break; }
            j->caminho[tam] = 0;
            j->favorito = false;
            antigos[n_antigos++] = j;
        }
    fclose(f);
}

static void gravar_indice(void)
{
    FILE *f = fopen(ARQ_INDICE, "wb");
    if (!f) return;
    u32 cab[3] = {MAGICA, n_jogos, sizeof(Jogo)};
    bool ok = fwrite(cab, 4, 3, f) == 3;
    for (int i = 0; ok && i < n_jogos; i++) {
        u16 tam = strlen(jogos[i]->caminho);
        ok = fwrite(jogos[i], sizeof(Jogo), 1, f) == 1 && fwrite(&tam, 2, 1, f) == 1 &&
             fwrite(jogos[i]->caminho, 1, tam, f) == tam;
    }
    if (fclose(f) || !ok) remove(ARQ_INDICE);
}

static void ler_favoritos(void)
{
    FILE *f = fopen(ARQ_FAVORITOS, "r");
    if (!f) return;
    char *l = malloc(520);
    while (l && fgets(l, 520, f)) {
        l[strcspn(l, "\r\n")] = 0;
        for (int i = 0; i < n_jogos; i++)
            if (!strcmp(jogos[i]->caminho, l)) jogos[i]->favorito = true;
    }
    free(l);
    fclose(f);
}

void biblioteca_carregar(bool reler, void (*progresso)(int))
{
    mkdir(PASTA_MENU, 0777);
    mkdir(PASTA_CACHE, 0777);
    if (!jogos) jogos = malloc(MAX_JOGOS * sizeof *jogos);
    for (int i = 0; i < n_jogos; i++) { free(jogos[i]->caminho); free(jogos[i]); }
    n_jogos = 0;
    antigos = calloc(MAX_JOGOS, sizeof *antigos);
    n_antigos = 0;
    if (!jogos || !antigos) return;
    if (!reler) ler_indice();
    novidade = reler;
    varrer("", 0, progresso);
    for (int i = 0; i < n_antigos; i++)
        if (antigos[i]) { free(antigos[i]->caminho); free(antigos[i]); novidade = true; }
    free(antigos);
    antigos = NULL;
    qsort(jogos, n_jogos, sizeof *jogos, comparar);
    if (novidade) gravar_indice();
    ler_favoritos();
}

void biblioteca_salvar_favoritos(void)
{
    FILE *f = fopen(ARQ_FAVORITOS, "w");
    if (!f) return;
    for (int i = 0; i < n_jogos; i++)
        if (jogos[i]->favorito) fprintf(f, "%s\n", jogos[i]->caminho);
    fclose(f);
}

void biblioteca_salvar_ultimo(const char *c)
{
    FILE *f = fopen(ARQ_ULTIMO, "w");
    if (!f) return;
    fprintf(f, "%s\n", c);
    fclose(f);
}

bool biblioteca_ler_ultimo(char *d, int tam)
{
    FILE *f = fopen(ARQ_ULTIMO, "r");
    if (!f) return false;
    bool ok = fgets(d, tam, f) != NULL;
    fclose(f);
    if (ok) d[strcspn(d, "\r\n")] = 0;
    return ok;
}
