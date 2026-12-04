/* ztexpack.h — qual pacote de texturas de menu/HUD o jogo usa (JP original, US, PT-BR).
 *
 * `tex` vem do zmenu / gfx.cfg (textures=auto|jp|en|pt). Em AUTO o pacote segue o idioma
 * das legendas: PT-BR -> pacote PT-BR; EN/ES -> pacote US; JP -> original, ou US se a voz
 * estiver em ingles (comportamento antigo do T22). Funcoes puras: testadas no host
 * (tests/test_ztexpack.c). */
#ifndef ZTEXPACK_H
#define ZTEXPACK_H

#define ZTEX_AUTO 0
#define ZTEX_JP   1
#define ZTEX_EN   2
#define ZTEX_PT   3

/* tipos de .pak consultados pelo VFS (zfile.c) */
#define ZPAK_KIND_NORMAL 0
#define ZPAK_KIND_TEX_PT 1 /* sa1_tex_ptbr.pak */
#define ZPAK_KIND_TEX_EN 2 /* sa1_tex_en.pak */
#define ZPAK_KIND_VOICE_EN 3 /* sa1_sfx_en.pak (so audio; segue a voz) */

/* pacote efetivo: ZTEX_JP, ZTEX_EN ou ZTEX_PT */
int ztex_resolve(int tex, int lang, int voice);

/* 1 se um .pak desse tipo deve ser consultado agora */
int ztex_pak_active(int kind, int pack, int voice);

#endif
