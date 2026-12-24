// Tela de cima: vitrine de capas desenhada pelo hardware 3D.
#include "menu.h"
#include <stdlib.h>
#include <string.h>

#define VAGAS 9
#define ALCANCE 3            // capas visiveis de cada lado
#define CX 128
#define CY 78                // centro da capa e ponto de fuga
#define P(v) ((v) * 64)      // 1 pixel = 64 unidades (4.12)

typedef struct {
    int jogo;                // indice em jogos[], -1 se vazia
    int tex;
    InfoCapa info;
} Vaga;

static Vaga vagas[VAGAS];
static const int *ordem;
static int n_ordem;
static int t_moldura, t_sombra, t_bolinhas, t_disco, t_coracao, t_texto;
static u16 *px_capa;         // capa pronta esperando o vblank
static Vaga *a_enviar;
static u8 *px_texto;
static bool texto_novo;
static int cor_h = 150 << 8, cor_s = 60 << 8, alvo_h = 150, alvo_s = 60;
static int relogio;

static int textura(GL_TEXTURE_TYPE_ENUM tipo, int l, int a, int par, const void *px, int cores, const u16 *pal)
{
    int t;
    glGenTextures(1, &t);
    glBindTexture(0, t);
    glTexImage2D(0, 0, tipo, l, a, 0, TEXGEN_TEXCOORD | par, px);
    if (cores) glColorTableEXT(0, 0, cores, 0, 0, pal);
    return t;
}

void vitrine_iniciar(void)
{
    videoSetMode(MODE_0_3D);
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_TEXTURE);
    vramSetBankD(VRAM_D_TEXTURE);
    vramSetBankE(VRAM_E_TEX_PALETTE);
    glInit();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glEnable(GL_ANTIALIAS);
    glClearColor(31, 31, 31, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);

    u16 branco[32];
    for (int i = 0; i < 32; i++) branco[i] = 0xFFFF;
    px_capa = memalign(32, 128 * 128 * 2);
    px_texto = memalign(32, 256 * 64);
    memset(px_capa, 0, 128 * 128 * 2);
    memset(px_texto, 0, 256 * 64);
    for (int i = 0; i < VAGAS; i++) {
        vagas[i].jogo = -1;
        vagas[i].tex = textura(GL_RGBA, 128, 128, 0, px_capa, 0, NULL);
    }
    t_moldura = textura(GL_RGB4, 128, 128, GL_TEXTURE_COLOR0_TRANSPARENT, tex_moldura, 4, branco);
    t_sombra = textura(GL_RGB8_A5, 64, 64, 0, tex_sombra, 8, branco);
    t_bolinhas = textura(GL_RGB8_A5, 32, 32, GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T, tex_bolinhas, 8, branco);
    t_disco = textura(GL_RGB8_A5, 32, 32, 0, tex_disco, 8, branco);
    t_coracao = textura(GL_RGB8_A5, 32, 32, 0, tex_coracao, 8, branco);
    t_texto = textura(GL_RGB32_A3, 256, 64, 0, px_texto, 32, branco);
}

void vitrine_lista(const int *o, int n)
{
    ordem = o;
    n_ordem = n;
    if (!o) for (int i = 0; i < VAGAS; i++) vagas[i].jogo = -1; // biblioteca vai ser relida
}

void vitrine_cor(int *h, int *s) { *h = (cor_h >> 8) & 255; *s = cor_s >> 8; }

// Texto com 3 bits de alfa: a cor vem do vertice, a mascara vem da fonte.
static void escrever(const Fonte *f, int y, const u16 *s)
{
    u16 c[80];
    cortar_texto(f, s, 240, c, 80);
    int x = (256 - largura_texto(f, c)) / 2;
    for (const u16 *p = c; *p; p++) {
        const Glifo *g = glifo(f, *p);
        if (!g) g = glifo(f, '?');
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++) {
                int a = f->px[g->off + j * g->w + i] * 7 / 32, px = x + g->x + i, py = y + g->y + j;
                if (a && (unsigned)px < 256 && (unsigned)py < 64 && (px_texto[py * 256 + px] >> 5) < a)
                    px_texto[py * 256 + px] = a << 5;
            }
        x += g->av;
    }
}

void vitrine_titulo(const Jogo *j)
{
    memset(px_texto, 0, 256 * 64);
    if (j && largura_texto(&fonte_grande, j->titulo) > 240 && largura_texto(&fonte_media, j->titulo) > 240) {
        // titulo longo: duas linhas, quebrando no ultimo espaco que couber
        u16 l1[64];
        int corte = 0, larg = 0;
        for (int i = 0; j->titulo[i]; i++) {
            const Glifo *g = glifo(&fonte_media, j->titulo[i]);
            larg += g ? g->av : 8;
            if (larg > 240) break;
            if (j->titulo[i] == ' ') corte = i;
        }
        memcpy(l1, j->titulo, corte * 2);
        l1[corte] = 0;
        if (corte) escrever(&fonte_media, 1, l1);
        escrever(&fonte_media, corte ? 18 : 8, j->titulo + (corte ? corte + 1 : 0));
    } else if (j) {
        bool cabe = largura_texto(&fonte_grande, j->titulo) <= 240;
        escrever(cabe ? &fonte_grande : &fonte_media, cabe ? 0 : 3, j->titulo);
        if (j->produtora[0]) escrever(&fonte_pequena, 21, j->produtora);
    }
    DC_FlushRange(px_texto, 256 * 64);
    texto_novo = true;
}

static Vaga *achar(int jogo)
{
    for (int i = 0; i < VAGAS; i++) if (vagas[i].jogo == jogo) return &vagas[i];
    return NULL;
}

// Carrega no maximo uma capa por quadro, da mais proxima para a mais distante.
static void pedir(int centro)
{
    if (a_enviar) return;
    for (int k = 0; k <= ALCANCE * 2; k++) {
        int i = centro + ((k & 1) ? (k + 1) / 2 : -(k / 2));
        if (i < 0 || i >= n_ordem || achar(ordem[i])) continue;
        Vaga *livre = NULL;
        for (int v = 0; v < VAGAS && !livre; v++) {
            bool usada = false;
            for (int m = centro - ALCANCE; m <= centro + ALCANCE; m++)
                if (m >= 0 && m < n_ordem && vagas[v].jogo == ordem[m]) usada = true;
            if (!usada) livre = &vagas[v];
        }
        if (!livre) return;
        capa_carregar(jogos[ordem[i]], px_capa, &livre->info);
        DC_FlushRange(px_capa, 128 * 128 * 2);
        livre->jogo = ordem[i];
        a_enviar = livre;
        return;
    }
}

static void enviar(int tex, const void *px, u32 bytes)
{
    u32 a = VRAM_A_CR, b = VRAM_B_CR, d = VRAM_D_CR;
    glBindTexture(0, tex);
    void *destino = glGetTexturePointer(tex);
    VRAM_A_CR = VRAM_ENABLE; VRAM_B_CR = VRAM_ENABLE; VRAM_D_CR = VRAM_ENABLE;
    dmaCopyWords(3, px, destino, bytes);
    VRAM_A_CR = a; VRAM_B_CR = b; VRAM_D_CR = d;
}

void vitrine_vblank(void)
{
    if (a_enviar) {
        enviar(a_enviar->tex, px_capa, 128 * 128 * 2);
        a_enviar = NULL;
    } else if (texto_novo) {
        enviar(t_texto, px_texto, 256 * 64);
        texto_novo = false;
    }
}

static void vert(int x, int y, int z, int u, int v)
{
    GFX_TEX_COORD = TEXTURE_PACK(u, v);
    glVertex3v16(P(x), P(y), P(z));
}

static void quad2d(int x0, int y0, int x1, int y1, int z, int u0, int v0, int u1, int v1)
{
    // coordenadas de tela, com z em unidades cruas
    #define V2(x, y, u, v) do { GFX_TEX_COORD = TEXTURE_PACK((u) << 4, (v) << 4); \
        glVertex3v16(P((x) - 128), P(96 - (y)), z); } while (0)
    glBegin(GL_QUADS);
    V2(x0, y0, u0, v0); V2(x0, y1, u0, v1); V2(x1, y1, u1, v1); V2(x1, y0, u1, v0);
    glEnd();
}

static void plano(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthof32(P(-128), P(128), P(-96), P(96), P(-100), P(100));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void perspectiva(void)
{
    // camera a 256 px do plano z = 0; plano proximo a 1/4 da distancia
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustumf32(P(-32), P(32), -P(192 - CY) / 4, P(CY) / 4, P(64), P(700));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef32(0, 0, P(-256));
}

// Cartao girado em volta do eixo vertical. dx/dy deslocam, dz recua.
static void cartao(int cx, int cy, int cz, int mx, int my, int ang, int dz, int u, int v)
{
    int c = cosLerp(ang), s = sinLerp(ang);
    int vx = (mx * c) >> 12, vz = (mx * s) >> 12;
    glBegin(GL_QUADS);
    vert(cx - vx, cy + my, cz + vz - dz, 0, 0);
    vert(cx - vx, cy - my, cz + vz - dz, 0, v << 4);
    vert(cx + vx, cy - my, cz - vz - dz, u << 4, v << 4);
    vert(cx + vx, cy + my, cz - vz - dz, u << 4, 0);
    glEnd();
}

static int grudar(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

void vitrine_quadro(int pos, bool parado, int saida)
{
    int centro = (pos + 128) >> 8;
    relogio++;
    if (n_ordem && !saida && parado) pedir(centro);

    Vaga *foco = n_ordem ? achar(ordem[grudar(centro, 0, n_ordem - 1)]) : NULL;
    if (foco) { alvo_h = foco->info.matiz; alvo_s = foco->info.satur; }
    int dif = ((alvo_h << 8) - cor_h) & 0xFFFF;  // caminho mais curto na roda de cores
    if (dif > 0x8000) dif -= 0x10000;
    cor_h = (cor_h + dif / 8) & 0xFFFF;
    cor_s += ((alvo_s << 8) - cor_s) / 8;
    int h = (cor_h >> 8) & 255, s = cor_s >> 8;

    // fundo em degrade
    plano();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(1));
    glBindTexture(0, 0);
    glBegin(GL_QUADS);
    glColor(hsv(h, s / 7, 255));
    glVertex3v16(P(-128), P(96), P(-99)); 
    glColor(hsv(h, s * 5 / 8, 250));
    glVertex3v16(P(-128), P(-96), P(-99)); glVertex3v16(P(128), P(-96), P(-99));
    glColor(hsv(h, s / 7, 255));
    glVertex3v16(P(128), P(96), P(-99));
    glEnd();
    // bolinhas passeando
    glPolyFmt(POLY_ALPHA(9) | POLY_CULL_NONE | POLY_ID(2));
    glBindTexture(0, t_bolinhas);
    glColor(0x7FFF);
    int d = (relogio / 4) & 31;
    quad2d(0, 0, 256, 192, P(-98), d, 32 - d, 256 + d, 224 - d);

    if (n_ordem) {
        perspectiva();
        for (int k = ALCANCE; k >= -ALCANCE; k--) {
            int i = centro + k;
            if (i < 0 || i >= n_ordem) continue;
            Vaga *v = achar(ordem[i]);
            // enquanto a capa nao chega, passa um cartao em branco
            bool pronta = v && v != a_enviar;
            int larg = pronta ? v->info.larg : CAPA_L, alt = pronta ? v->info.alt : CAPA_A;
            int dist = (i << 8) - pos, a = grudar(dist, -256, 256), r = dist - a;
            int abs_a = abs(a), abs_r = abs(r);
            int cx = (a * 104 + r * 46) >> 8, cz = -((abs_a * 70 + abs_r * 26) >> 8);
            int ang = (a * degreesToAngle(48)) >> 8;
            int cy = 0;
            if (saida) {
                if (i == centro) cz += saida * saida / 6;
                else { cx += (a > 0 ? 1 : -1) * saida * 8; }
            }
            int ml = larg / 2, ma = alt / 2;
            bool longe = abs(cx) > 250;
            if (longe) continue;
            int id = 10 + (k + ALCANCE) * 3;
            // sombra
            glPolyFmt(POLY_ALPHA(11 - (abs_a >> 6)) | POLY_CULL_NONE | POLY_ID(id));
            glBindTexture(0, t_sombra);
            glColor(hsv(h, 200, 70));
            cartao(cx, cy - 6, cz, ml * 88 / 64 + 4, ma * 88 / 64 + 4, ang, 6, 64, 64);
            // moldura branca e capa
            glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(id + 1));
            glBindTexture(0, t_moldura);
            int luz = 31 - ((abs_a * 3 + abs_r * 2) >> 8);
            glColor3b(luz * 8, luz * 8, luz * 8);
            cartao(cx, cy, cz, ml + 4, ma + 4, ang, 3, 128, 128);
            if (!pronta) continue;
            glBindTexture(0, v->tex);
            cartao(cx, cy, cz, ml, ma, ang, 0, larg, alt);
        }
        plano();
        // coracao de favorito no canto da capa central
        int perto = grudar(256 - abs(pos - (centro << 8)) * 4, 0, 256);
        if (foco && jogos[foco->jogo]->favorito && perto > 32 && !saida) {
            int m = 13 * perto >> 8, x = 128 + foco->info.larg / 2 - 2, y = CY - foco->info.alt / 2 + 3;
            glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(50));
            glColor(0x7FFF);
            glBindTexture(0, t_disco);
            quad2d(x - m, y - m, x + m, y + m, P(90), 0, 0, 32, 32);
            glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(51));
            glColor(RGB15(29, 8, 11));
            glBindTexture(0, t_coracao);
            m = m * 3 / 4;
            quad2d(x - m, y - m, x + m, y + m, P(91), 0, 0, 32, 32);
        }
    }
    plano();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(52));
    glColor(hsv(h, 170, 75));
    glBindTexture(0, t_texto);
    quad2d(0, 150, 256, 192, P(92), 0, 0, 256, 42);
    glFlush(GL_TRANS_MANUALSORT);
}
