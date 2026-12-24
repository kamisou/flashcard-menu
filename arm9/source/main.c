// Menu de jogos com capas. Tela de baixo: lista tocavel; tela de cima: vitrine.
#include "menu.h"
#include <fat.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TOPO    26     // altura do cabecalho
#define RODAPE  24
#define LINHA   36
#define AREA    (192 - TOPO - RODAPE)

static u16 *px_tela;
static Tela tela, area;            // area: recorte rolavel da lista
static u16 *vram_baixo;
static bool enviar_baixo;

static int *ordem, n_ordem;        // indices em jogos[] do filtro atual
static int sel, pos, rolagem;      // pos em 1/256 de jogo, rolagem em 1/16 de pixel
static bool so_favoritos, segue_selecao = true;
static const char *aviso[4];       // caixa de mensagem aberta, se aviso[0]
static bool aviso_continua;

// A leitura fica no vblank para nenhum toque se perder enquanto uma capa carrega.
static volatile u32 e_novo, e_rep, e_solto, e_preso;
static volatile int toque_px, toque_py;

static void ao_vblank(void)
{
    scanKeys();
    e_novo |= keysDown();
    e_rep |= keysDownRepeat();
    e_solto |= keysUp();
    e_preso = keysHeld();
    if (e_preso & KEY_TOUCH) {
        touchPosition t;
        touchRead(&t);
        if (t.px || t.py) { toque_px = t.px; toque_py = t.py; }
    }
}

static void ler_entrada(u32 *novo, u32 *rep, u32 *solto, u32 *preso)
{
    int ime = enterCriticalSection();
    *novo = e_novo; *rep = e_rep; *solto = e_solto; *preso = e_preso;
    e_novo = e_rep = e_solto = 0;
    leaveCriticalSection(ime);
}

static void mostrar(void)          // fim de quadro
{
    if (enviar_baixo) DC_FlushRange(px_tela, 256 * 192 * 2);
    swiWaitForVBlank();
    vitrine_vblank();
    if (enviar_baixo) dmaCopyWords(3, px_tela, vram_baixo, 256 * 192 * 2);
    enviar_baixo = false;
}

static u16 papel(void) { int h, s; vitrine_cor(&h, &s); return hsv(h, s / 11, 255); }
static u16 tinta(void) { int h, s; vitrine_cor(&h, &s); return hsv(h, s, 65); }
static u16 suave(void) { int h, s; vitrine_cor(&h, &s); return hsv(h, s * 2 / 3, 130); }
static u16 forte(void)              // escurece ate o texto branco ficar legivel
{
    int h, s, v = 200;
    vitrine_cor(&h, &s);
    for (;; v -= 8) {
        u16 c = hsv(h, s * 9 / 8, v);
        int luz = (c & 31) * 3 + ((c >> 5) & 31) * 6 + ((c >> 10) & 31);
        if (luz < 135 || v < 90) return c;
    }
}
#define BRANCO 0xFFFF
#define ROSA   (RGB15(29, 8, 11) | BIT(15))

static void centro8(const Fonte *f, int y, const char *s, u16 cor)
{
    texto8(&tela, f, (256 - largura8(f, s)) / 2, y, s, cor);
}

static void tela_mensagem(const char *t, const char *l1, const char *l2, const char *l3)
{
    retangulo(&tela, 0, 0, 256, 192, papel());
    centro8(&fonte_grande, 52, t, tinta());
    if (l1) centro8(&fonte_pequena, 86, l1, suave());
    if (l2) centro8(&fonte_pequena, 101, l2, suave());
    if (l3) centro8(&fonte_pequena, 116, l3, suave());
    enviar_baixo = true;
}

static void progresso(int achados)
{
    static int ultimo = -100;
    if (achados && achados - ultimo < 5 && achados > ultimo) return;
    ultimo = achados;
    char s[40];
    if (achados == 1) strcpy(s, "1 jogo encontrado");
    else sprintf(s, "%d jogos encontrados", achados);
    tela_mensagem("Lendo o cartão", s, NULL, NULL);
    vitrine_quadro(0, false, 0);
    mostrar();
}

static bool progresso_capas(int feitas, int total)
{
    u32 novo, r, s, p;
    ler_entrada(&novo, &r, &s, &p);
    if (novo & KEY_B) return false;
    char t[40];
    sprintf(t, "%d de %d", feitas + 1, total);
    tela_mensagem("Preparando as capas", t, NULL, "Só acontece uma vez.  B  Pular");
    retangulo_redondo(&tela, 48, 106, 160, 8, 4, mistura(papel(), suave(), 8));
    retangulo_redondo(&tela, 48, 106, 8 + 152 * feitas / total, 8, 4, forte());
    vitrine_quadro(0, false, 0);
    mostrar();
    return true;
}

static void filtrar(int manter)     // manter: indice em jogos[] a continuar selecionado
{
    n_ordem = 0;
    sel = 0;
    for (int i = 0; i < n_jogos; i++) {
        if (so_favoritos && !jogos[i]->favorito) continue;
        if (i == manter) sel = n_ordem;
        ordem[n_ordem++] = i;
    }
    pos = sel << 8;
    segue_selecao = true;
    vitrine_lista(ordem, n_ordem);
    vitrine_titulo(n_ordem ? jogos[ordem[sel]] : NULL);
}

static int botao(int x, const char *tecla, const char *nome, bool medir)
{
    int lt = 15, ln = largura8(&fonte_pequena, nome);
    if (!medir) {
        retangulo_redondo(&tela, x, 192 - 19, lt, 15, 7, suave());
        texto8(&tela, &fonte_pequena, x + (lt - largura8(&fonte_pequena, tecla)) / 2, 192 - 20, tecla, BRANCO);
        texto8(&tela, &fonte_pequena, x + lt + 4, 192 - 20, nome, tinta());
    }
    return lt + 4 + ln;
}

static const char *const rotulo[3] = {"Jogar", "Favorito", "Filtrar"};
static const char *const teclas[3] = {"A", "Y", "X"};

static void rodape(void)
{
    retangulo(&tela, 0, 192 - RODAPE, 256, RODAPE, papel());
    int total = 0;
    for (int i = 0; i < 3; i++) total += botao(0, teclas[i], rotulo[i], true);
    int vao = (256 - total) / 4, x = vao;
    for (int i = 0; i < 3; i++) x += botao(x, teclas[i], rotulo[i], false) + vao;
}

static int aba(int x, const char *nome, bool ativa)
{
    int l = largura8(&fonte_pequena, nome) + 16;
    if (ativa) retangulo_redondo(&tela, x, 5, l, 17, 8, forte());
    texto8(&tela, &fonte_pequena, x + 8, 5, nome, ativa ? BRANCO : suave());
    return l;
}

static void cabecalho(void)
{
    retangulo(&tela, 0, 0, 256, TOPO, papel());
    int x = 8 + aba(8, "Todos", !so_favoritos);
    aba(x + 4, "Favoritos", so_favoritos);
    char s[16];
    time_t t = time(NULL);
    struct tm *h = localtime(&t);
    sprintf(s, "%02d:%02d", h->tm_hour, h->tm_min);
    texto8(&tela, &fonte_pequena, 248 - largura8(&fonte_pequena, s), 5, s, tinta());
    if (n_ordem) {
        sprintf(s, "%d/%d", sel + 1, n_ordem);
        texto8(&tela, &fonte_pequena, 207 - largura8(&fonte_pequena, s), 5, s, suave());
    }
}

static void lista(void)
{
    retangulo(&area, 0, 0, 256, AREA, papel());
    int r = rolagem >> 4;
    for (int i = r / LINHA; i < n_ordem; i++) {
        int y = i * LINHA - r;
        if (y >= AREA) break;
        if (y <= -LINHA) continue;
        const Jogo *j = jogos[ordem[i]];
        bool s = i == sel;
        if (s) retangulo_redondo(&area, 6, y + 1, 238, LINHA - 2, 9, forte());
        icone(&area, 11, y + 2, 1, j);
        int larg = j->favorito ? 170 : 188;
        if (j->produtora[0]) {
            texto(&area, &fonte_media, 50, y + 1, j->titulo, larg, s ? BRANCO : tinta());
            texto(&area, &fonte_pequena, 50, y + 17, j->produtora, larg, s ? papel() : suave());
        } else
            texto(&area, &fonte_media, 50, y + 9, j->titulo, larg, s ? BRANCO : tinta());
        if (j->favorito) {
            if (s) retangulo_redondo(&area, 222, y + 10, 17, 17, 8, BRANCO);
            mascara(&area, 225, y + 13, 12, 12, px_coracao, ROSA);
        }
    }
    if (n_ordem * LINHA > AREA) {
        int total = n_ordem * LINHA, alt = AREA * AREA / total;
        if (alt < 14) alt = 14;
        int y = r * (AREA - alt) / (total - AREA);
        retangulo_redondo(&area, 249, y, 4, alt, 2, suave());
    }
    if (!n_ordem && so_favoritos) {
        centro8(&fonte_media, TOPO + 46, "Nenhum favorito ainda", tinta());
        centro8(&fonte_pequena, TOPO + 66, "Aperte Y em um jogo para marcar.", suave());
    }
}

static void caixa_aviso(void)
{
    u16 *p = px_tela;
    for (int i = 0; i < 256 * 192; i++) p[i] = mistura(p[i], tinta(), 16);
    retangulo_redondo(&tela, 14, 34, 228, 124, 12, BRANCO);
    centro8(&fonte_media, 42, aviso[0], tinta());
    for (int i = 1; i < 4; i++)
        if (aviso[i]) centro8(&fonte_pequena, 48 + i * 16, aviso[i], suave());
    const char *b = aviso_continua ? "B  Voltar      A  Abrir mesmo assim" : "A  Entendi";
    int l = largura8(&fonte_pequena, b) + 24;
    retangulo_redondo(&tela, (256 - l) / 2, 130, l, 19, 9, forte());
    centro8(&fonte_pequena, 131, b, BRANCO);
}

static void avisar(const char *t, const char *a, const char *b, const char *c, bool continua)
{
    aviso[0] = t; aviso[1] = a; aviso[2] = b; aviso[3] = c;
    aviso_continua = continua;
}

static void erro_ao_abrir(ErroAbrir e)
{
    switch (e) {
        case FALTA_MOTOR:
            avisar("Falta a pasta _pico", "Copie a pasta _pico do pacote para", "a raiz do cartão SD e tente de novo.", NULL, false);
            break;
        case CRIPTOGRAFADO:
            avisar("Este dump está cifrado", "Falta a BIOS ARM7 do seu DS em", "/_pico/biosnds7.rom. Sem ela o jogo", "deve travar na tela preta.", true);
            break;
        case CAMINHO_LONGO:
            avisar("Nome comprido demais", "Encurte o nome do arquivo ou", "das pastas onde ele está.", NULL, false);
            break;
        default:
            avisar("Não consegui ler o jogo", "Confira se o arquivo ainda está", "no cartão SD.", NULL, false);
    }
}

static bool abrir(bool forcar)      // so volta se nao der para abrir
{
    const Jogo *j = jogos[ordem[sel]];
    ErroAbrir e = abrir_verificar(j);
    if (e == ABRIR_OK || (e == CRIPTOGRAFADO && forcar)) e = abrir_preparar(j);
    if (e != ABRIR_OK) { erro_ao_abrir(e); return false; }
    biblioteca_salvar_ultimo(j->caminho);
    for (int i = 1; i <= 32; i++) {
        vitrine_quadro(sel << 8, true, i);
        mostrar();
        setBrightness(3, i / 2);    // clareia as duas telas
    }
    abrir_executar();
}

static void recarregar(bool reler)
{
    char *ultimo = malloc(520);
    ultimo[0] = 0;
    if (reler && n_ordem) strcpy(ultimo, jogos[ordem[sel]]->caminho);
    else biblioteca_ler_ultimo(ultimo, 520);
    n_ordem = 0;
    vitrine_lista(NULL, 0);
    vitrine_titulo(NULL);
    progresso(0);
    biblioteca_carregar(reler, progresso);
    capas_indexar();
    capas_preparar(progresso_capas);
    int m = -1;
    for (int i = 0; i < n_jogos; i++) if (!strcmp(jogos[i]->caminho, ultimo)) m = i;
    free(ultimo);
    so_favoritos = false;
    filtrar(m);
    rolagem = -1;                   // posiciona sem animar
}

int main(void)
{
    defaultExceptionHandler();
    lcdMainOnTop();
    vitrine_iniciar();
    keysSetRepeat(18, 5);
    irqSet(IRQ_VBLANK, ao_vblank);
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);
    vram_baixo = bgGetGfxPtr(bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
    px_tela = memalign(32, 256 * 192 * 2);
    ordem = malloc(MAX_JOGOS * sizeof *ordem);
    tela = (Tela){px_tela, 256, 192, 256};
    area = (Tela){px_tela + TOPO * 256, 256, AREA, 256};

    if (!fatInitDefault()) {
        tela_mensagem("Cartão SD não lido", "Formate o cartão em FAT32 e copie", "os arquivos do menu outra vez.", NULL);
        while (1) { vitrine_quadro(0, false, 0); mostrar(); }
    }
    recarregar(false);

    bool sujo = true, arrastando = false, tocou_lista = false;
    int toque_y0 = 0, toque_rol0 = 0, toque_x = 0, toque_y = 0, minuto = -1, cor_antes = -1;

    while (1) {
        u32 novo, rep, solto, preso;
        ler_entrada(&novo, &rep, &solto, &preso);
        int sel_antes = sel, rol_max = n_ordem * LINHA > AREA ? (n_ordem * LINHA - AREA) << 4 : 0;
        bool jogar = false, favoritar = false, alternar = false;

        if (novo & KEY_TOUCH) {
            toque_x = toque_px; toque_y = toque_y0 = toque_py; toque_rol0 = rolagem;
            tocou_lista = !aviso[0] && toque_y >= TOPO && toque_y < 192 - RODAPE;
            arrastando = false;
        } else if (preso & KEY_TOUCH) {
            toque_x = toque_px; toque_y = toque_py;
            if (tocou_lista && abs(toque_y - toque_y0) > 5) arrastando = true;
            if (arrastando) {
                segue_selecao = false;
                rolagem = toque_rol0 + ((toque_y0 - toque_y) << 4);
                if (rolagem < 0) rolagem = 0;
                if (rolagem > rol_max) rolagem = rol_max;
                sujo = true;
            }
        }
        bool toque = (solto & KEY_TOUCH) && !arrastando;

        if (aviso[0]) {
            bool volta = (novo & KEY_B) || (!aviso_continua && (novo & KEY_A)) ||
                         (toque && (!aviso_continua || toque_x < 100));
            bool segue = aviso_continua && ((novo & KEY_A) || (toque && toque_x >= 100));
            if (volta || segue) { aviso[0] = NULL; sujo = true; }
            if (segue) abrir(true);
        } else if (!n_jogos) {
            if (novo & (KEY_A | KEY_SELECT)) recarregar(true);
        } else {
            if (n_ordem) {
                if (rep & (KEY_DOWN | KEY_RIGHT)) sel++;
                if (rep & (KEY_UP | KEY_LEFT)) sel--;
                if (rep & KEY_R) sel += 4;
                if (rep & KEY_L) sel -= 4;
                // da a volta so no primeiro toque, para segurar o botao parar no fim
                if (sel < 0) sel = (novo & (KEY_UP | KEY_LEFT)) && sel_antes == 0 ? n_ordem - 1 : 0;
                if (sel >= n_ordem) sel = (novo & (KEY_DOWN | KEY_RIGHT)) && sel_antes == n_ordem - 1 ? 0 : n_ordem - 1;
                if (toque && tocou_lista) {
                    int i = ((rolagem >> 4) + toque_y - TOPO) / LINHA;
                    if (i < n_ordem) { if (i == sel) jogar = true; else sel = i; }
                }
            }
            if (toque && toque_y0 < TOPO && toque_x < 150) alternar = (toque_x >= 58) != so_favoritos;
            if (toque && toque_y0 >= 192 - RODAPE) {
                if (toque_x < 80) jogar = true;
                else if (toque_x < 170) favoritar = true;
                else alternar = true;
            }
            if (novo & KEY_A) jogar = true;
            if (novo & KEY_Y) favoritar = true;
            if (novo & KEY_X) alternar = true;
            if (novo & KEY_SELECT) { recarregar(true); sujo = true; continue; }
            if (alternar) {
                int m = n_ordem ? ordem[sel] : -1;
                so_favoritos = !so_favoritos;
                filtrar(m);
                sel_antes = sel;
                sujo = true;
            } else if (favoritar && n_ordem) {
                Jogo *j = jogos[ordem[sel]];
                j->favorito = !j->favorito;
                biblioteca_salvar_favoritos();
                if (so_favoritos) {
                    int viz = sel + 1 < n_ordem ? ordem[sel + 1] : sel ? ordem[sel - 1] : -1;
                    filtrar(viz);
                    sel_antes = sel;
                }
                sujo = true;
            } else if (jogar && n_ordem) {
                abrir(false);
                sujo = true;
            }
        }
        if (sel != sel_antes) {
            segue_selecao = true;
            vitrine_titulo(jogos[ordem[sel]]);
            sujo = true;
        }

        // animacoes
        int falta = (sel << 8) - pos;
        if (abs(falta) > 6 * 256) pos = (sel << 8) - (falta > 0 ? 6 : -6) * 256, falta = (sel << 8) - pos;
        if (abs(falta) < 6) pos = sel << 8; else pos += falta / 5 + (falta > 0 ? 1 : -1);
        rol_max = n_ordem * LINHA > AREA ? (n_ordem * LINHA - AREA) << 4 : 0;
        if (segue_selecao) {
            int alvo = (sel * LINHA + LINHA / 2 - AREA / 2) << 4;
            if (alvo > rol_max) alvo = rol_max;
            if (alvo < 0) alvo = 0;
            int d = alvo - rolagem;
            if (rolagem < 0 || abs(d) < 8) { if (d) sujo = true; rolagem = alvo; }
            else { rolagem += d / 4 + (d > 0 ? 1 : -1); sujo = true; }
        }

        vitrine_quadro(pos, abs(falta) < 420, 0);

        int h, s;
        vitrine_cor(&h, &s);
        if (((h >> 1) << 8 | s >> 2) != cor_antes) { cor_antes = (h >> 1) << 8 | s >> 2; sujo = true; }
        int m = time(NULL) / 60;
        if (m != minuto) { minuto = m; sujo = true; }
        if (sujo) {
            if (n_jogos) { lista(); cabecalho(); rodape(); }
            else tela_mensagem("Nenhum jogo aqui", "Coloque seus arquivos .nds na pasta", "jogos do cartão SD e as capas na pasta", "capas. Depois aperte A.");
            if (aviso[0]) caixa_aviso();
            enviar_baixo = true;
            sujo = false;
        }
        mostrar();
    }
}
