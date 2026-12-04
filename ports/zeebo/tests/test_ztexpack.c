/* Host: gcc -o t tests/test_ztexpack.c ztexpack.c && ./t */
#include <stdio.h>
#include "../ztexpack.h"

static int fails;
#define EQ(a, b, msg) do { if ((a) != (b)) { printf("FALHA: %s (%d != %d)\n", msg, (int)(a), (int)(b)); fails++; } } while (0)

int main(void)
{
    int lang, voice, tex;

    /* escolha explicita ignora idioma e voz */
    for (lang = 0; lang < 4; lang++)
        for (voice = 0; voice < 2; voice++) {
            EQ(ztex_resolve(ZTEX_JP, lang, voice), ZTEX_JP, "jp explicito");
            EQ(ztex_resolve(ZTEX_EN, lang, voice), ZTEX_EN, "en explicito");
            EQ(ztex_resolve(ZTEX_PT, lang, voice), ZTEX_PT, "pt explicito");
        }
    /* AUTO segue o idioma */
    for (voice = 0; voice < 2; voice++) {
        EQ(ztex_resolve(ZTEX_AUTO, 1, voice), ZTEX_PT, "auto pt");
        EQ(ztex_resolve(ZTEX_AUTO, 2, voice), ZTEX_EN, "auto en");
        EQ(ztex_resolve(ZTEX_AUTO, 3, voice), ZTEX_EN, "auto es");
    }
    EQ(ztex_resolve(ZTEX_AUTO, 0, 0), ZTEX_JP, "auto jp sem voz en");
    EQ(ztex_resolve(ZTEX_AUTO, 0, 1), ZTEX_EN, "auto jp com voz en (T22)");
    /* valores fora da faixa viram AUTO */
    EQ(ztex_resolve(99, 1, 0), ZTEX_PT, "tex invalido");

    /* ativacao dos paks */
    for (tex = ZTEX_JP; tex <= ZTEX_PT; tex++)
        for (voice = 0; voice < 2; voice++) {
            EQ(ztex_pak_active(ZPAK_KIND_NORMAL, tex, voice), 1, "normal sempre");
            EQ(ztex_pak_active(ZPAK_KIND_TEX_PT, tex, voice), tex == ZTEX_PT, "pak pt so no pacote PT");
            EQ(ztex_pak_active(ZPAK_KIND_TEX_EN, tex, voice), tex == ZTEX_EN, "pak en so no pacote EN");
            EQ(ztex_pak_active(ZPAK_KIND_VOICE_EN, tex, voice), voice != 0, "sfx en segue a voz");
        }
    printf(fails ? "%d falhas\n" : "ztexpack: ok\n", fails);
    return fails != 0;
}
