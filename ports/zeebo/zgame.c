/* zgame.c — pontas do jogo que dependem de como os programas são carregados.
#include <string.h>
#include <stdlib.h>
 *
 * O Dreamcast lê cada programa (stage, personagem, filme) por cima do
 * anterior. Aqui eles são linkados na imagem (ver o roadmap, fase D); até lá
 * estas pontas ficam vazias para o 1ST_READ chegar o mais longe possível. */

struct native_program;
const struct native_program *native_programs; /* tabela de programas: vazia */
int native_program_count;

/* entradas dos programas carregados por gdFsRead: ainda sem programa */
void zlog(const char *what, const char *name, int value);
void native_vsync(void);

/* LOADER.BIN: o jogo terminou e pediu o carregador (sair para o BIOS/Dream
 * Passport). Sem programa para carregar, loga e segue entregando quadros. */
void loader_entry(void)
{
    zlog("main", "loader_entry: fim do jogo", (int)__builtin_return_address(0));
    for (;;) {
        native_vsync();
    }
}
/* MOVIE.BIN: movie_entry está em zmovie.c */

/* fim do bss do 1ST_READ no DC; só alimenta o cálculo do heap do Shinobi */
char _BSG_END[4];

/* zprog_reset: um programa linkado no .mod (game.mk PROGRAMS) é "lido" de
 * novo pelo jogo a cada entrada; no DC isso traz os dados iniciais do disco.
 * Aqui a primeira chamada guarda uma cópia do .data e as seguintes a
 * restauram; o .bss volta a zero. */
extern unsigned char zovl_region[] __attribute__((weak));
extern unsigned char zovl_end[] __attribute__((weak));
#ifdef __ZX86__
#define ZPROG_MAX 320 /* x86: todos os programas viram copia do .data (sem overlay) */
#else
#define ZPROG_MAX 16
#endif
static struct {
    char *data;
    char *copy;
} zprog_saved[ZPROG_MAX];

void zprog_reset(char *data, char *data_end, char *bss, char *bss_end)
{
    unsigned long size = (unsigned long)(data_end - data);
    int i;

    /* dados em overlay (zgdfs.c zovl_load): vem do disco a cada entrada */
    if (zovl_region != 0 && (unsigned char *)data >= zovl_region && (unsigned char *)data < zovl_end) {
        memset(bss, 0, (unsigned long)(bss_end - bss));
        return;
    }

    for (i = 0; i < ZPROG_MAX; i++) {
        if (zprog_saved[i].data == data) {
            if (zprog_saved[i].copy != 0) {
                memcpy(data, zprog_saved[i].copy, size);
            }
            break;
        }
        if (zprog_saved[i].data == 0) {
            zprog_saved[i].data = data;
            zprog_saved[i].copy = size != 0 ? (char *)malloc(size) : 0;
            if (zprog_saved[i].copy != 0) {
                memcpy(zprog_saved[i].copy, data, size);
            }
            break;
        }
    }
    memset(bss, 0, (unsigned long)(bss_end - bss));
}

/* Bancos de Zero (b_robo) e do E-101R (b_e101_r): no DC o modulo le EROBO.PB /
 * E101R.PB e depois o .NB por cima, "na memoria depois do fim do bss do
 * modulo" (bounds.src, assembly do SH-4: o fim do bss vem do link da imagem).
 * Aqui o .src nao existe, entao eggmanrobo_bss_end e e101_r_bss_end eram
 * armadilhas de dados zeradas: o jogo lia 300 KB no endereco 0 e parava com
 * TRAP READ na fase do E-101R (linha 39). Os dois chefes nunca coexistem, e
 * partilham um buffer (maior arquivo: E101R.PB com 308 288 bytes, mais o
 * alinhamento de 32). */
/* buffer de pixels dos dialogos compartilhado entre advertise, summary e os
 * bancos de chefe Zero (b_robo) / E-101R (b_e101_r, maior arquivo E101R.PB =
 * 308 288 B < 512 KB): nunca coexistem em execucao (-814 KB de .bss no total) */
char zdialog_pixels[(512 * 512 * 2) + 32] __attribute__((aligned(32)));
unsigned char *eggmanrobo_bss_end = (unsigned char *)zdialog_pixels;
unsigned char *e101_r_bss_end = (unsigned char *)zdialog_pixels;

/* fim do modulo advertise (card_open so passa para buInit como work, ignorado) */
char *advertise_module_end = 0;

/* alvo onde main le loader.bin ao sair: zgdfs.c ignora a leitura sobre loader_buffer */
unsigned char loader_buffer[4];

/* cache de RAM do SH-4 (no-op mesmo no console: RTS na primeira instrucao) */
void cache_ram_init(void) {}
void cache_ram_restore(void) {}
