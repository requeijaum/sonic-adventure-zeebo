/* ztexpack.c — ver ztexpack.h */
#include "ztexpack.h"

int ztex_resolve(int tex, int lang, int voice)
{
    if (tex == ZTEX_JP || tex == ZTEX_EN || tex == ZTEX_PT) {
        return tex;
    }
    if (lang == 1) {
        return ZTEX_PT;
    }
    if (lang == 2 || lang == 3) {
        return ZTEX_EN;
    }
    return voice ? ZTEX_EN : ZTEX_JP;
}

int ztex_pak_active(int kind, int pack, int voice)
{
    switch (kind) {
    case ZPAK_KIND_TEX_PT:
        return pack == ZTEX_PT;
    case ZPAK_KIND_TEX_EN:
        return pack == ZTEX_EN;
    case ZPAK_KIND_VOICE_EN:
        return voice != 0;
    default:
        return 1;
    }
}
