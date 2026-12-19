/* zstrip.c — acumulador de strip e sua submissão GLES1 (caminho fixo).
 *
 * O Zeebo é ARM11 sem FPU e o caminho provado no zeebx/IGLES11 é o de
 * arranjos *tight* (stride 0) em GL_FIXED s15.16, com glOrthox/glClearDepthx.
 * Os vértices chegam em floats (convenção do SA1) e são convertidos aqui.
 *
 * Sem libc: arrays estáticos. */

#define GL_OES_VERSION_1_1
#include <AEEStdLib.h>
#include "gles/gl.h"

#include "assets/prs.h"
#include "assets/pvm.h"
#include "assets/pvr.h"
#include "zstrip.h"
#include "ztexpack.h"
#include "zblend.h"
#include "zmath3d.h"

#ifndef GL_MIRRORED_REPEAT_OES
#define GL_MIRRORED_REPEAT_OES 0x8370
#endif

extern const unsigned char zasset_pvr[];
extern const unsigned int zasset_pvr_len;
/* o PRS vem do armazenamento do app (IFileMgr), não do .mod */
#define PRS_FILE "FROG.PRS"

#ifndef Z_TJOIN
/* Unir dois strips num DrawArrays gera o triangulo de ligacao entre o ultimo vertice de um
 * e os dois primeiros do outro (o caminho opaco paga isso com vertices degenerados, ver
 * opaque_add). Sem inserir degenerados a uniao desenha geometria espuria: medido, 10.659
 * pixels diferentes no mesmo quadro. Fica desligada ate haver insercao (copia) no pool */
#define Z_TJOIN 0
#endif
#define ZSTRIP_MOST 4096
#define FIX(v) ((GLfixed)((v) * 65536.0f))
/* Prioridades 2D do Ninja chegam como z=9..15 no menu de pause. O ortho -1..1
 * recortava o painel inteiro; em coordenadas de olho, near=-16 aceita z ate 16
 * e mantem prioridade maior mais perto sob GL_LEQUAL. */
#define SCREEN_NEAR (-(16 << 16))
#define SCREEN_FAR (1 << 16)

/* arranjos separados e contíguos: stride 0 */
static GLfixed vxyz[ZSTRIP_MOST * 3];
static GLfixed vuv[ZSTRIP_MOST * 2];
static GLubyte vrgba[ZSTRIP_MOST * 4];
static int vert_count;

void zlog(const char *what, const char *name, int value);
void zlogd(const char *what, const char *name, int value);

static GLuint texture; /* definida na cena; usada pelo estado do strip */

/* tabela global de texturas: o índice é o globalIndex do Ninja */
#define ZTEX_MOST 2048 /* Station Square sozinha passa de 512 vivas (o PC segura 918) */
static GLuint tex_names[ZTEX_MOST];
static unsigned char tex_opq[ZTEX_MOST]; /* 1: todo texel com alfa 255; 2: so 0 e 255 (recorte) */
static unsigned char tex_fmt16[ZTEX_MOST]; /* 0: RGBA8888; 1: 565; 2: 5551; 3: 4444 (mesmo formato em todos os mips) */
static unsigned char tex_mips[ZTEX_MOST]; /* 1 quando a textura recebeu cadeia de mipmaps */
static int tex_count;
static GLuint tex_current;
static int movie_index = -1; /* textura dos filmes (zstrip_movie_upload) */

/* estado do strip aberto (para adiar os translúcidos) */
static int st_blend;
static int st_textured;
static GLuint st_tex;
static unsigned char st_wrap; /* bits 0..1: U, bits 2..3: V (0=repeat, 1=clamp, 2=mirror) */
static unsigned int wrap_cache[2048]; /* (tex_name << 4) | (wrap + 1): evita glTexParameterx redundante */
static float vz[ZSTRIP_MOST]; /* z em float, para a ordem da lista */
/* fatores de blend do strip aberto (GL); o padrão é o do PVR para alfa */
static GLenum st_src = GL_SRC_ALPHA, st_dst = GL_ONE_MINUS_SRC_ALPHA;

/* lista translúcida do quadro: o PVR a desenha de trás para a frente (o
 * maior 1/z é o mais perto). Aqui os strips translúcidos ficam guardados até
 * zstrip_flush, que os ordena pela profundidade média (estável: empates
 * mantêm a ordem de envio) e desenha. */
#define TLIST_VERTS 8192
#define TLIST_STRIPS 1024
static GLfixed t_xyz[TLIST_VERTS * 3];
static GLfixed t_uv[TLIST_VERTS * 2];
static GLubyte t_rgba[TLIST_VERTS * 4];
static int t_verts;
static struct tstrip {
    int first, count;
    int textured;
    GLuint tex;
    unsigned char wrap;
    GLenum src, dst;
    float key; /* z médio, em float: em 16.16 os z pequenos (1/w de
                * prioridades 2D grandes) viram 0 e empatam */
    int model; /* 0: strip em tela; n > 0: lote de modelo tm_b[n - 1] (via GL, adiado) */
    int nodepth; /* strip em tela pedido dentro de zstrip_screen_depth_exempt(1): nunca testa o Z do cenario */
    int force_depth; /* sprite 3D (zstrip_sprite_3d): testa contra o Z do cenario mesmo fora do preview */
    unsigned char opaque_2d; /* quad 2D opaco adiado para o passe 480p apos o upscale do 3D */
} t_strips[TLIST_STRIPS];
static int t_count;
static int t_order[TLIST_STRIPS];

/* opacos em lote: sem ordem (o z-buffer decide), então os strips de um mesmo
 * estado viram uma chamada só, unidos por triângulos degenerados. O lote sai
 * antes de qualquer troca de estado (textura, mistura) e em zstrip_flush */
#define OPQ_MOST 16384
static GLfixed o_xyz[OPQ_MOST * 3];
static GLfixed o_uv[OPQ_MOST * 2];
static GLubyte o_rgba[OPQ_MOST * 4];
static int o_count;

/* --- lote de modelos: vértices em espaço de objeto, o GL transforma ---
 * Os pontos do modelo já estão em GL_FIXED (cache do zlive.c); aqui só se
 * juntam os índices em strips (cópias de inteiros, sem float). A matriz de
 * modelo é a do Ninja; a projeção põe z_clip = -1 e w = z da vista, o mesmo
 * -1/z do 2D (o HUD, em z = 1, segue na frente) */
#define MDL_MOST 16384
static GLfixed m_xyz[MDL_MOST * 3] __attribute__((aligned(4)));
static GLshort m_uv[MDL_MOST * 2] __attribute__((aligned(4)));
static GLubyte m_rgba[MDL_MOST * 4] __attribute__((aligned(4)));
static int m_count;
static GLfixed m_proj[16], m_model[16];
static int m_mode; /* 1 enquanto o GL está em modo de modelo */
/* O preview da seleção é 3D entre camadas 2D. Só esse draw pede que os
 * quads respeitem o Z já escrito pelo modelo; HUD e pause continuam por ordem
 * de pintura, sem competir com a profundidade da cena. */
static int screen_depth_test;

/* Quads pedidos entre zstrip_screen_depth_exempt(1) e (0) ficam de fora do teste de profundidade
 * mesmo com zstrip_screen_depth(1): botoes e legendas por ordem de pintura, na frente do modelo */
static int screen_exempt;
/* Sprites 3D (njDrawSprite3D / sprite_draw_3d) chegam com z = 1/vz: remapeia o Z do vertice para
 * a mesma janela (1 - 1/vz)/2 dos modelos 3D sob SCREEN_NEAR..SCREEN_FAR e liga GL_DEPTH_TEST. */
static int sprite_3d;
static int user_clip_on;
static int vp_w = 640, vp_h = 480;

/* Sub-resolucao 3D com HUD/2D nativos em 480p (glViewport + glCopyTexSubImage2D):
 * configurada em udata/gfx.cfg (ex: res3d=50, res3d=75, res3d=auto; upscale=nearest|linear;
 * dither=0|1). Compativel com OpenGL ES 1.0 core (console real e zeebx). */
static int sub3d_cfg_done;
static int sub3d_cfg_pct;      /* 0/100 = desligado; 25..80 = fixo; -1 = auto dinamico */
static int sub3d_upscale_near; /* 1 = GL_NEAREST (PS1), 0 = GL_LINEAR */
static int sub3d_dither_off;   /* 1 = glDisable(GL_DITHER) */
static int gfx_tex_bpp;        /* 0 = padrao, 16 = 565/5551/4444, 8 = PALETTE8, 4 = PALETTE4 */
static int gfx_loaded_bpp = 32;/* BPP efetivo das texturas atualmente carregadas na VRAM */
static int gfx_tex_nearest;    /* 1 = GL_NEAREST nas texturas do jogo (pula alpha_bleed) */
static int gfx_fast_alpha;     /* 1 = promove alfa modulado comum para GL_ALPHA_TEST 1-bit */
static int gfx_wobble;         /* 0 = off, 1 = GTE suave (Q9), 2 = GTE forte (Q7) */
static int gfx_weld_off;       /* 0 = solda ativa (padrao), 1 = membros rigidos PS1 */
static int gfx_anim_mode;      /* 0 = Q16+spline, 1 = linear Q16, 2 = passos PS1 (t=0) */
static int gfx_vmu_mode;       /* 0 = off, 1 = LCD 2x, 2 = backlit verde 2x, 3 = LCD 3x */
static int gfx_freecam = 1;    /* 1 = camera livre analogico direito normal, 2 = invertida, 0 = off */
static int gfx_wide;           /* 0 = 4:3 padrao, 1 = 16:9 anamorfico (port_toggles[TOGGLE_WIDE]) */
static int gfx_lantern;        /* 0 = Lambert leve, 1 = Lantern Engine paletas DC (PL_*.bin) */
static int gfx_fps60;          /* 0 = 30 FPS padrao DC, 1 = 60 FPS dinamico (port_toggles[TOGGLE_FAST]) */
static int gfx_dlc;            /* 0 = cartao VMU, 1..8 = DLCs sazonais Bucanero 1999 */
static int gfx_cfg_valid;      /* 1 se udata/gfx.cfg (ou gfx.cfg) existia e tinha >=1 chave valida */
static int gfx_boot_dd = -1;   /* drawdist= lido de gfx.cfg no boot (-1 = ausente) */
static int gfx_boot_prof = -1; /* prof= lido de gfx.cfg no boot (-1 = ausente) */
static int sub3d_tier;         /* auto: 0=100%, 1=75%, 2=62%, 3=50% */
static unsigned sub3d_ema_ms = 20u;
static int sub3d_cooldown;
static int sub3d_w, sub3d_h;   /* alvo 3D do quadro atual (0 = resolucao cheia) */
static int sub3d_in_vp;        /* 1 enquanto glViewport esta reduzido para o 3D */
static GLuint sub3d_tex;       /* textura 512x512 RGB565 persistente para o upscale */

static void opaque_flush(void);
static void gl_bind_raw(unsigned name);
static void sub3d_enter(void);

void zstrip_viewport_size(int *w, int *h)
{
    *w = vp_w;
    *h = vp_h;
}

/* o plano de fundo do Kamui (njSetBackColor -> kmSetBackGroundPlane): tres cores
 * ARGB nos cantos cima-esq, cima-dir e baixo-esq; o quarto canto sai do plano */
static unsigned zback_col[3] = {0, 0, 0};

void zstrip_set_back_colors(unsigned c0, unsigned c1, unsigned c2)
{
    zback_col[0] = c0 & 0xffffffu;
    zback_col[1] = c1 & 0xffffffu;
    zback_col[2] = c2 & 0xffffffu;
}

void zstrip_render3d_size(int *w3d, int *h3d, int *is_auto)
{
    *w3d = sub3d_w > 0 ? sub3d_w : vp_w;
    *h3d = sub3d_h > 0 ? sub3d_h : vp_h;
    if (is_auto) {
        *is_auto = (sub3d_cfg_pct < 0);
    }
}

void zstrip_note_work_ms(unsigned work_ms)
{
    if (sub3d_cfg_pct >= 0) {
        return;
    }
    if (work_ms > 200u) {
        return; /* ignora picos de carregamento de arquivo/overlay */
    }
    sub3d_ema_ms = (sub3d_ema_ms * 3u + work_ms) >> 2;
    if (sub3d_cooldown > 0) {
        sub3d_cooldown--;
        return;
    }
    if (sub3d_ema_ms > 31u && sub3d_tier < 3) {
        sub3d_tier++;
        sub3d_cooldown = 10;
    } else if (sub3d_ema_ms < 20u && sub3d_tier > 0) {
        sub3d_tier--;
        sub3d_cooldown = 20;
    }
}

int zstrip_tex_filter_nearest(void)
{
    return gfx_tex_nearest;
}

int zstrip_fast_alpha(void)
{
    return gfx_fast_alpha;
}

int zstrip_tex_bpp_mode(void)
{
    return gfx_tex_bpp;
}

int zstrip_wobble_mode(void)
{
    return gfx_wobble;
}

int zstrip_weld_enabled(void)
{
    return !gfx_weld_off;
}

int zstrip_anim_mode(void)
{
    return gfx_anim_mode;
}

int zstrip_vmu_mode(void)
{
    return gfx_vmu_mode;
}

int zstrip_freecam_mode(void)
{
    return gfx_freecam;
}

int zstrip_wide_mode(void)
{
    return gfx_wide;
}

int zstrip_lantern_mode(void)
{
    return gfx_lantern;
}

int zstrip_fps60_mode(void)
{
    return gfx_fps60;
}

static int gfx_super = 1; /* 1 = 50 aneis + B no ar (padrao QoL), 2 = sempre ativo, 0 = off */
static int gfx_lang = 1;  /* 0 = Japones, 1 = PT-BR (padrao QoL), 2 = Ingles (EN), 3 = Espanhol (ES) */
static int gfx_voice = 0; /* 0 = Japones original, 1 = Vozes EN (T22) */
static int gfx_tex = ZTEX_AUTO; /* pacote de texturas: auto / jp / en / pt (ztexpack.h) */
static int gfx_feat[8];   /* T26: 8 chaves de EFEITOS DE FASE & CPU (0 = PADRAO DC) */
static int gfx_debug_spawn = 1; /* 1 = herda spawn da fase no menu de debug (L+R+Cima), 0 = (0,0,0) DC */

int zstrip_dlc_mode(void)
{
    return gfx_dlc;
}

int zstrip_supersonic_mode(void)
{
    return gfx_super;
}

int zstrip_lang_mode(void)
{
    return gfx_lang;
}

int zstrip_voice_mode(void)
{
    return gfx_voice;
}

int zstrip_tex_pack(void)
{
    return ztex_resolve(gfx_tex, gfx_lang, gfx_voice);
}

int zstrip_debug_spawn_mode(void)
{
    return gfx_debug_spawn;
}

int zstrip_feat_raw(int id)
{
    return (id >= 0 && id < 8) ? gfx_feat[id] : 0;
}

extern int port_toggles[3] __attribute__((weak));
void sa1_egl_set_swap_interval(int interval);

static void sync_port_wide_toggle(void)
{
    int *pt = port_toggles;

    if (pt != 0) {
        pt[1] = gfx_wide ? 1 : 0;  /* TOGGLE_WIDE = 1 */
        pt[2] = gfx_fps60 ? 1 : 0; /* TOGGLE_FAST = 2 (split-frame 60 FPS) */
    }
    sa1_egl_set_swap_interval(gfx_fps60 ? 1 : 2);
}

int zstrip_loaded_bpp(void)
{
    return gfx_loaded_bpp;
}

int zstrip_gfx_cfg_was_valid(void)
{
    return gfx_cfg_valid;
}

int zstrip_gfx_boot_drawdist(void)
{
    return gfx_boot_dd;
}

int zstrip_gfx_boot_prof(void)
{
    return gfx_boot_prof;
}

static void sub3d_enter(void)
{
    if (sub3d_in_vp || sub3d_w <= 0 || screen_depth_test) {
        return;
    }
    sub3d_in_vp = 1;
    glViewport(0, 0, sub3d_w, sub3d_h);
}

static int cfg_match_ci(const char *s, const char *kw)
{
    for (; *kw != 0; s++, kw++) {
        char c = *s;

        if (c >= 'A' && c <= 'Z') {
            c = (char)(c + 32);
        }
        if (c != *kw) {
            return 0;
        }
    }
    return 1;
}

extern void zdraw_config_once(void) __attribute__((weak)); /* so no .mod (zlive.c) */

void zstrip_gfx_init(void)
{
    char buf[1024];
    int n, i = 0, saw_res100 = 0, valid_keys = 0;

    if (sub3d_cfg_done) {
        return;
    }
    sub3d_cfg_done = 1;
    gfx_cfg_valid = 0;
    n = zfile_read("udata/gfx.cfg", buf, (int)sizeof(buf) - 1);
    if (n <= 0) {
        n = zfile_read("gfx.cfg", buf, (int)sizeof(buf) - 1);
    }
    if (n <= 0) {
        gfx_loaded_bpp = Z_TEX16 ? 16 : 32;
        if (zdraw_config_once) {
            zdraw_config_once();
        }
        return;
    }
    buf[n] = 0;
    while (i < n) {
        while (i < n && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\r' || buf[i] == '\n')) {
            i++;
        }
        if (i >= n) {
            break;
        }
        if (buf[i] == '#') {
            while (i < n && buf[i] != '\n') {
                i++;
            }
            continue;
        }
        if (cfg_match_ci(&buf[i], "res3d=")) {
            i += 6;
            if (cfg_match_ci(&buf[i], "auto")) {
                sub3d_cfg_pct = -1;
                sub3d_tier = 1; /* inicia em 75% (480x360) e adapta pelo FPS */
                valid_keys++;
            } else {
                int v = 0, seen = 0;

                while (i < n && buf[i] >= '0' && buf[i] <= '9') {
                    v = v * 10 + (buf[i++] - '0');
                    seen = 1;
                }
                if (seen) {
                    valid_keys++;
                    if (v <= 0 || v >= 100) {
                        sub3d_cfg_pct = 0; /* res3d=100 (ou 0): 3D nativo em 640x480 sem blit */
                        if (v == 100) {
                            saw_res100 = 1;
                        }
                    } else {
                        if (v < 25) v = 25;
                        if (v > 80) v = 80; /* 512x384 cabe na textura 512x512 */
                        sub3d_cfg_pct = v;
                    }
                }
            }
        } else if (cfg_match_ci(&buf[i], "upscale=")) {
            i += 8;
            if (cfg_match_ci(&buf[i], "near")) {
                sub3d_upscale_near = 1;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "lin")) {
                sub3d_upscale_near = 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "dynres=")) {
            int v = 0, seen = 0;

            i += 7;
            while (i < n && buf[i] >= '0' && buf[i] <= '9') {
                v = v * 10 + (buf[i++] - '0');
                seen = 1;
            }
            if (seen) {
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "drawdist=")) {
            int v = 0, seen = 0;

            i += 9;
            while (i < n && buf[i] >= '0' && buf[i] <= '9') {
                v = v * 10 + (buf[i++] - '0');
                seen = 1;
            }
            if (seen && v >= 10 && v <= 100) {
                gfx_boot_dd = v;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "dither=")) {
            i += 7;
            if (buf[i] == '0' || buf[i] == '1') {
                sub3d_dither_off = (buf[i] == '0') ? 1 : 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "bpp=")) {
            int v = 0;

            i += 4;
            while (i < n && buf[i] >= '0' && buf[i] <= '9') {
                v = v * 10 + (buf[i++] - '0');
            }
            if (v == 4 || v == 8 || v == 16 || v == 32) {
                gfx_tex_bpp = (v == 32) ? 0 : v;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "filter=")) {
            i += 7;
            if (cfg_match_ci(&buf[i], "near")) {
                gfx_tex_nearest = 1;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "lin")) {
                gfx_tex_nearest = 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "fastalpha=")) {
            i += 10;
            if (buf[i] == '0' || buf[i] == '1') {
                gfx_fast_alpha = (buf[i] == '1') ? 1 : 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "wobble=")) {
            i += 7;
            if (buf[i] >= '0' && buf[i] <= '2') {
                gfx_wobble = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "weld=")) {
            i += 5;
            if (buf[i] == '0' || buf[i] == '1') {
                gfx_weld_off = (buf[i] == '0') ? 1 : 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "anim=")) {
            i += 5;
            if (buf[i] >= '0' && buf[i] <= '2') {
                gfx_anim_mode = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "vmu=")) {
            i += 4;
            if (buf[i] >= '0' && buf[i] <= '3') {
                gfx_vmu_mode = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "freecam=")) {
            i += 8;
            if (buf[i] >= '0' && buf[i] <= '2') {
                gfx_freecam = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "wide=")) {
            i += 5;
            if (buf[i] == '0' || buf[i] == '1') {
                gfx_wide = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "lantern=")) {
            i += 8;
            if (buf[i] == '0' || buf[i] == '1') {
                gfx_lantern = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "fps=")) {
            int v = 0;

            i += 4;
            while (i < n && buf[i] >= '0' && buf[i] <= '9') {
                v = v * 10 + (buf[i++] - '0');
            }
            if (v == 60 || v == 1) {
                gfx_fps60 = 1;
                valid_keys++;
            } else if (v == 30 || v == 0) {
                gfx_fps60 = 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "dlc=")) {
            i += 4;
            if (buf[i] >= '0' && buf[i] <= '8') {
                gfx_dlc = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "supersonic=")) {
            i += 11;
            if (buf[i] >= '0' && buf[i] <= '2') {
                gfx_super = buf[i] - '0';
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "lang=")) {
            i += 5;
            if (cfg_match_ci(&buf[i], "jp") || cfg_match_ci(&buf[i], "ja") || buf[i] == '0') {
                gfx_lang = 0;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "pt") || buf[i] == '1') {
                gfx_lang = 1;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "en") || buf[i] == '2') {
                gfx_lang = 2;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "es") || buf[i] == '3') {
                gfx_lang = 3;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "voice=")) {
            i += 6;
            if (cfg_match_ci(&buf[i], "en") || buf[i] == '1') {
                gfx_voice = 1;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "jp") || cfg_match_ci(&buf[i], "ja") || buf[i] == '0') {
                gfx_voice = 0;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "textures=")) {
            i += 9;
            if (cfg_match_ci(&buf[i], "auto") || buf[i] == '0') {
                gfx_tex = ZTEX_AUTO;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "jp") || cfg_match_ci(&buf[i], "ja") || buf[i] == '1') {
                gfx_tex = ZTEX_JP;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "en") || cfg_match_ci(&buf[i], "us") || buf[i] == '2') {
                gfx_tex = ZTEX_EN;
                valid_keys++;
            } else if (cfg_match_ci(&buf[i], "pt") || buf[i] == '3') {
                gfx_tex = ZTEX_PT;
                valid_keys++;
            }
        } else if (cfg_match_ci(&buf[i], "footprints=")) {
            i += 11;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[0] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "partner_ai=")) {
            i += 11;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[1] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "flora_fauna=")) {
            i += 12;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[2] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "weather=")) {
            i += 8;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[3] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "crowds=")) {
            i += 7;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[4] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "mirrors_water=")) {
            i += 14;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[5] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "shadows=")) {
            i += 8;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[6] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "fx_glare=")) {
            i += 9;
            if (buf[i] >= '0' && buf[i] <= '2') { gfx_feat[7] = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "debug_spawn=")) {
            i += 12;
            if (buf[i] == '0' || buf[i] == '1') { gfx_debug_spawn = buf[i] - '0'; valid_keys++; }
        } else if (cfg_match_ci(&buf[i], "prof=")) {
            i += 5;
            if (buf[i] == '1' && (buf[i + 1] == 'L' || buf[i + 1] == 'l')) {
                gfx_boot_prof = 3;
                valid_keys++;
            } else if (buf[i] >= '0' && buf[i] <= '3') {
                gfx_boot_prof = buf[i] - '0';
                valid_keys++;
            }
        }
        while (i < n && buf[i] != '\n' && buf[i] != ' ' && buf[i] != '\t' && buf[i] != ';') {
            i++;
        }
        if (i < n && buf[i] == ';') {
            i++;
        }
    }
    gfx_cfg_valid = (valid_keys > 0);
    sync_port_wide_toggle();
    if (zdraw_config_once) {
        zdraw_config_once();
    }
    if (sub3d_cfg_pct != 0) {
        zlogd("tgfx", "sub-resolucao 3D com HUD 480p ativa (res3d)", sub3d_cfg_pct);
        zlogd("tgfx", "upscale nearest (1=PS1, 0=linear)", sub3d_upscale_near);
    } else if (saw_res100) {
        zlogd("tgfx", "res3d=100 ativo (3D e HUD nativos em 480p, sem blit)", 100);
    }
    if (sub3d_dither_off) {
        zlogd("tgfx", "glDisable(GL_DITHER) ativo", 1);
    }
    if (gfx_tex_bpp != 0) {
        zlogd("tgfx", "texturas em bpp reduzido (4/8=CLUT OES, 16=565)", gfx_tex_bpp);
    }
    if (gfx_tex_nearest) {
        zlogd("tgfx", "filtro GL_NEAREST ativo (sem alpha_bleed)", 1);
    }
    gfx_loaded_bpp = gfx_tex_bpp ? gfx_tex_bpp : (Z_TEX16 ? 16 : 32);
    if (gfx_fast_alpha) {
        zlogd("tgfx", "fastalpha 1-bit GL_ALPHA_TEST ativo", 1);
    }
    if (gfx_wobble) {
        zlogd("tgfx", "wobble estilo GTE PS1 ativo", gfx_wobble);
    }
    if (gfx_weld_off) {
        zlogd("tgfx", "weld=0 ativo (membros rigidos estilo PS1, mcache fixo)", 1);
    }
    if (gfx_anim_mode) {
        zlogd("tgfx", "modo de animacao reduzido (1=linear Q16, 2=passos PS1)", gfx_anim_mode);
    }
}

extern int zdraw_pct __attribute__((weak));
extern void zdraw_set_pct(int v) __attribute__((weak));
extern int sa1_egl_get_dynres(void);
extern int sa1_egl_set_dynres(int pct);

static void zstrip_apply_tex_filter_now(void)
{
    int i;
    GLint mag_f = gfx_tex_nearest ? GL_NEAREST : GL_LINEAR;

    opaque_flush();
    for (i = 0; i < tex_count; i++) {
        GLint min_f;

        if (tex_names[i] == 0 || i == movie_index) {
            continue;
        }
        gl_bind_raw(tex_names[i]);
        if (tex_fmt16[i] >= 4) {
            min_f = mag_f;
        } else if (tex_mips[i]) {
            min_f = gfx_tex_nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_NEAREST;
        } else {
            min_f = mag_f;
        }
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min_f);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag_f);
    }
    if (st_textured && st_tex != 0) {
        gl_bind_raw(st_tex);
    }
}

void zstrip_gfx_get(struct zgfx_cfg *out)
{
    if (!out) {
        return;
    }
    out->res3d = (sub3d_cfg_pct == 0) ? 100 : sub3d_cfg_pct;
    out->upscale = sub3d_upscale_near ? 1 : 0;
    out->dynres = sa1_egl_get_dynres();
    out->drawdist = (&zdraw_pct != 0) ? zdraw_pct : 100;
    out->filter = gfx_tex_nearest ? 1 : 0;
    out->bpp = gfx_tex_bpp ? gfx_tex_bpp : (Z_TEX16 ? 16 : 32);
    out->fastalpha = gfx_fast_alpha ? 1 : 0;
    out->dither = sub3d_dither_off ? 0 : 1;
    out->wobble = gfx_wobble;
    out->weld = gfx_weld_off ? 0 : 1;
    out->anim = gfx_anim_mode;
    out->lantern = gfx_lantern;
    out->wide = gfx_wide;
    out->fps60 = gfx_fps60;
    out->dlc = gfx_dlc;
    out->supersonic = gfx_super;
    out->lang = gfx_lang;
    out->voice = gfx_voice;
    out->tex = gfx_tex;
    out->vmu = gfx_vmu_mode;
    out->freecam = gfx_freecam;
    out->prof = zhud_get_prof_cfg();
    {
        int fi;
        for (fi = 0; fi < 8; fi++) {
            out->feat[fi] = gfx_feat[fi];
        }
    }
    out->debug_spawn = gfx_debug_spawn ? 1 : 0;
}

extern void zaudio_set_voice_mode(int mode) __attribute__((weak));

void zstrip_gfx_apply(const struct zgfx_cfg *cfg)
{
    int prev_filter = gfx_tex_nearest;
    int prev_dither_off = sub3d_dither_off;
    int prev_voice = gfx_voice;

    if (!cfg) {
        return;
    }
    if (cfg->res3d < 0) {
        if (sub3d_cfg_pct >= 0) {
            sub3d_tier = 1;
        }
        sub3d_cfg_pct = -1;
    } else if (cfg->res3d >= 100 || cfg->res3d <= 0) {
        sub3d_cfg_pct = 0;
    } else {
        int v = cfg->res3d;

        if (v < 25) v = 25;
        if (v > 80) v = 80;
        sub3d_cfg_pct = v;
    }
    sub3d_upscale_near = cfg->upscale ? 1 : 0;
    if (cfg->dynres != sa1_egl_get_dynres()) {
        (void)sa1_egl_set_dynres(cfg->dynres);
    }
    if (zdraw_set_pct) {
        zdraw_set_pct(cfg->drawdist);
    }
    gfx_tex_nearest = cfg->filter ? 1 : 0;
    if (gfx_tex_nearest != prev_filter) {
        zstrip_apply_tex_filter_now();
    }
    if (cfg->bpp == 4 || cfg->bpp == 8 || cfg->bpp == 16) {
        gfx_tex_bpp = cfg->bpp;
    } else {
        gfx_tex_bpp = 0;
    }
    if (tex_count == 0) {
        gfx_loaded_bpp = gfx_tex_bpp ? gfx_tex_bpp : (Z_TEX16 ? 16 : 32);
    }
    gfx_fast_alpha = cfg->fastalpha ? 1 : 0;
    sub3d_dither_off = cfg->dither ? 0 : 1;
    if (sub3d_dither_off) {
        glDisable(GL_DITHER);
    } else if (prev_dither_off) {
        glEnable(GL_DITHER);
    }
    gfx_wobble = (cfg->wobble >= 0 && cfg->wobble <= 2) ? cfg->wobble : 0;
    gfx_weld_off = cfg->weld ? 0 : 1;
    gfx_anim_mode = (cfg->anim >= 0 && cfg->anim <= 2) ? cfg->anim : 0;
    gfx_lantern = cfg->lantern ? 1 : 0;
    gfx_wide = cfg->wide ? 1 : 0;
    gfx_fps60 = cfg->fps60 ? 1 : 0;
    gfx_dlc = (cfg->dlc >= 0 && cfg->dlc <= 8) ? cfg->dlc : 0;
    gfx_super = (cfg->supersonic >= 0 && cfg->supersonic <= 2) ? cfg->supersonic : 1;
    gfx_lang = (cfg->lang >= 0 && cfg->lang <= 3) ? cfg->lang : 1;
    gfx_voice = cfg->voice ? 1 : 0;
    gfx_tex = (cfg->tex >= ZTEX_AUTO && cfg->tex <= ZTEX_PT) ? cfg->tex : ZTEX_AUTO;
    if (gfx_voice != prev_voice && zaudio_set_voice_mode) {
        zaudio_set_voice_mode(gfx_voice);
    }
    sync_port_wide_toggle();
    gfx_vmu_mode = (cfg->vmu >= 0 && cfg->vmu <= 3) ? cfg->vmu : 0;
    gfx_freecam = (cfg->freecam >= 0 && cfg->freecam <= 2) ? cfg->freecam : 1;
    {
        int fi;
        for (fi = 0; fi < 8; fi++) {
            int fv = cfg->feat[fi];
            gfx_feat[fi] = (fv >= 0 && fv <= 2) ? fv : 0;
        }
    }
    gfx_debug_spawn = cfg->debug_spawn ? 1 : 0;
    zhud_set_prof_cfg(cfg->prof);
}

void zstrip_screen_depth(int on)
{
    screen_depth_test = on != 0;
}

void zstrip_screen_depth_exempt(int on)
{
    on = on != 0;
    if (on != screen_exempt) {
        opaque_flush(); /* o lote opaco 2D sai com o estado de profundidade em que foi pedido */
    }
    screen_exempt = on;
}

void zstrip_sprite_3d(int on)
{
    on = on != 0;
    if (on != sprite_3d) {
        opaque_flush();
    }
    sprite_3d = on;
}

int zstrip_is_sprite_3d(void)
{
    return sprite_3d;
}

void zstrip_user_clip(int inside, int x0, int y0, int x1, int y1)
{
    if (inside) {
        int w, h, sy, aw, ah;

        zstrip_flush();
        aw = sub3d_in_vp ? sub3d_w : vp_w;
        ah = sub3d_in_vp ? sub3d_h : vp_h;

        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > 640) x1 = 640;
        if (y1 > 480) y1 = 480;
        x0 = (x0 * aw) / 640;
        x1 = (x1 * aw) / 640;
        y0 = (y0 * ah) / 480;
        y1 = (y1 * ah) / 480;
        w = x1 > x0 ? x1 - x0 : 0;
        h = y1 > y0 ? y1 - y0 : 0;
        sy = ah - y1;
        glScissor(x0, sy, w, h);
        glEnable(GL_SCISSOR_TEST);
        user_clip_on = 1;
    } else if (user_clip_on) {
        zstrip_flush();
        glDisable(GL_SCISSOR_TEST);
        user_clip_on = 0;
    }
}

int zstrip_copy_fb_to_tex(int index, int w, int h)
{
    GLuint name = 0;
    int slot = index;
    unsigned t0;

    if (w <= 0 || h <= 0) {
        return -1;
    }
    if (w > vp_w) w = vp_w;
    if (h > vp_h) h = vp_h;
    zstrip_flush();
    t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
    if (slot < 0 || slot >= tex_count || tex_names[slot] == 0) {
        for (slot = 0; slot < tex_count && tex_names[slot] != 0; slot++) {
        }
        if (slot >= ZTEX_MOST) {
            return -1;
        }
        glGenTextures(1, &name);
        gl_bind_raw(name);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        tex_names[slot] = name;
        if (slot == tex_count) {
            tex_count++;
        }
    } else {
        gl_bind_raw(tex_names[slot]);
    }
    wrap_cache[tex_names[slot] & 2047u] = 0;
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, vp_h - h, w, h, 0);
    if (__builtin_expect(zprof_mode != 0, 0)) {
        zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
    }
    tex_opq[slot] = 1;
    tex_fmt16[slot] = 1;
    return slot;
}

static void screen_depth_apply(void)
{
    if (sprite_3d || (screen_depth_test && !screen_exempt)) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
}

#ifndef Z_STATECACHE
#define Z_STATECACHE 1 /* 0 = emite todas as chamadas GL como antes (A/B) */
#endif

/* hash rolante do que o jogo mandou desenhar (contagem, 1o vertice e textura de cada
 * strip): gate de otimizacao, dois builds com a mesma entrada dao o mesmo valor
 * (app.c o registra a cada 64 quadros como "estado hash") */
unsigned zs_hash = 2166136261u;
static void hash_mix(unsigned v)
{
    zs_hash = (zs_hash ^ v) * 16777619u;
}

/* Espelho do estado GL que o port muda a cada strip (-1 = desconhecido): só emite a
 * chamada quando o valor muda. Zerado no começo de cada quadro (gl_shadow_reset),
 * porque o cubo de teste e a inicialização mexem no GL direto. */
static int sh_blend = -1, sh_dmask = -1, sh_tex2d = -1, sh_mm = -1;
static unsigned sh_bound = 0xffffffffu; /* textura ligada (0xffffffff = desconhecida) */
static int sh_proj_ok; /* 1 = a projeção do modelo (l_proj) está carregada no GL */
static GLfixed l_proj[16];
static int sh_model_ok; /* 1 = a matriz do modelo (l_model) está carregada no GL */
static GLfixed l_model[16];
static const void *sh_av, *sh_at, *sh_ac;
static int sh_att;

/* --- P2: VBO estático (GL_ARB_vertex_buffer_object via eglGetProcAddress) --- */
extern void (*eglGetProcAddress(const char *procname))();
#define ZGL_ARRAY_BUFFER 0x8892u
#define ZGL_STATIC_DRAW  0x88E4u
typedef void (*PFN_glGenBuffers)(GLsizei, GLuint *);
typedef void (*PFN_glDeleteBuffers)(GLsizei, const GLuint *);
typedef void (*PFN_glBindBuffer)(GLenum, GLuint);
typedef void (*PFN_glBufferData)(GLenum, int, const void *, GLenum);
typedef void (*PFN_glBufferSubData)(GLenum, int, int, const void *);
static int vbo_probed;
static int vbo_ready;
static GLuint sc_vbo_id;
static GLuint sh_vbo_bound;
static unsigned int sc_vbo_cap;
static PFN_glGenBuffers pfn_glGenBuffers;
static PFN_glDeleteBuffers pfn_glDeleteBuffers;
static PFN_glBindBuffer pfn_glBindBuffer;
static PFN_glBufferData pfn_glBufferData;
static PFN_glBufferSubData pfn_glBufferSubData;
unsigned zs_draws, zs_redundant, zs_tex16;
/* diagnostico de agrupamento: binds de textura por janela e texturas distintas */
unsigned zs_texbinds, zs_texdistinct, zs_truns, zs_tverts, zs_tjoined;
#define TS_SEEN 512 /* potencia de 2: mascara do hash */
static GLuint ts_seen[TS_SEEN];
unsigned zs_tstrips, zs_tshift; /* passe translucido: strips ordenados e deslocamentos da insercao */

/* --- nevoa: kmSetFogDensity/Table/TableColor e njFogEnable/Disable (zkamui.c) ---
 * O PVR da nevoa por tabela de 128 entradas indexada pela distancia: a densidade guarda a
 * distancia longe F (mantissa/8 bits x 2^expoente) e a entrada i vale a distancia
 * F * 16 / (2^(i/16) * (16 + i%16)), de F (i = 0, toda nevoa) ate perto (i = 127, nenhuma).
 * O GLES1 tem nevoa linear: o inicio e o fim saem das entradas onde a tabela passa de 2% e de
 * 98%. Distancia do olho em unidades do Ninja, como o GL (|z|); a cor e a do jogo. So os
 * modelos da via GL (zlive) levam nevoa; o resto (2D, translucidos projetados) nao */
#ifndef Z_FOG
#define Z_FOG 1
#endif
static unsigned fog_far;
static int fog_tab[128]; /* Q16: 1.0 = toda a nevoa */
static GLfixed fog_start, fog_end, fog_col[4] = {65535, 65535, 65535, 65536};
static int fog_on = 1, fog_have, fog_dirty, fog_sent, sh_fog = -1;

static int fog_q16(unsigned b)
{
    int e = (int)((b >> 23) & 255) - 127;
    unsigned m = (b & 0x7fffff) | 0x800000;

    if ((b >> 31) != 0 || e < -16) {
        return 0;
    }
    if (e >= 0) {
        return 65536;
    }
    return (int)(m >> (7 - e));
}

void zfog_density(unsigned d)
{
    unsigned e = d & 0xff;

    if (e > 22) {
        e = 22;
    }
    fog_far = (((d >> 8) & 0xff) << e) >> 7;
    if (fog_far > (1u << 27)) {
        fog_far = 1u << 27;
    }
    zlog("tfog", "distancia longe F (densidade)", (int)fog_far);
    fog_dirty = 1;
}

void zfog_table(const unsigned *t)
{
    int i, q, diff = 0;

    for (i = 0; i < 128; i++) {
        q = fog_q16(t[i]);
        if (q != fog_tab[i]) {
            fog_tab[i] = q;
            diff = 1;
        }
    }
    fog_dirty |= diff;
}

void zfog_color(unsigned c)
{
    GLfixed r = (GLfixed)((c >> 16) & 255) * 257, g = (GLfixed)((c >> 8) & 255) * 257,
            b = (GLfixed)(c & 255) * 257;

    if (r != fog_col[0] || g != fog_col[1] || b != fog_col[2]) {
        fog_col[0] = r;
        fog_col[1] = g;
        fog_col[2] = b;
        fog_dirty = 1;
    }
}

void zfog_enable(int on)
{
    fog_on = on;
}

static unsigned fog_dist(int i)
{
    return (fog_far * 16u) / ((unsigned)(16 + (i & 15)) << (i >> 4));
}

static void fog_compute(void)
{
    int i, lo = -1, hi = -1, top = 0;
    unsigned s, e;

    fog_dirty = 0;
    fog_sent = 0;
    fog_have = 0;
    for (i = 0; i < 128; i++) {
        if (fog_tab[i] > fog_tab[top]) {
            top = i;
        }
        if (fog_tab[i] >= 64225 && hi < 0) {
            hi = i;
        }
        if (fog_tab[i] >= 1311) {
            lo = i;
        }
    }
    if (hi < 0) {
        hi = top;
    }
    zlog("tfog", "tabela: ultima entrada com >2% / primeira com >98%", lo * 1000 + hi);
    if (lo < 0 || fog_far == 0) {
        return;
    }
    s = fog_dist(lo);
    e = fog_dist(hi);
    if (s >= 32000) { /* o GL de ponto fixo vai ate 32767: tao longe que nao ha nevoa */
        return;
    }
    if (e > 32000) {
        e = 32000;
    }
    if (e <= s) {
        e = s + 1;
    }
    fog_start = (GLfixed)(s << 16);
    fog_end = (GLfixed)(e << 16);
    fog_have = 1;
    zlog("tfog", "inicio (unidades)", (int)s);
    zlog("tfog", "fim (unidades)", (int)e);
}

static void gl_fog(int on)
{
    if (sh_fog == on) {
        return;
    }
    sh_fog = on;
    if (on) {
        glEnable(GL_FOG);
    } else {
        glDisable(GL_FOG);
    }
}

static unsigned fog_n_com, fog_n_off, fog_n_sem;
static unsigned zl_n_promoted, zl_n_cpu, zl_why[16];

/* zlive.c: um meshset com USE_ALPHA foi para o caminho GL (opaco de fato) ou ficou no de CPU */
void zstrip_note_alpha(int why)
{
    if (why == 1 || why == 7) {
        zl_n_promoted++;
        if (why == 7) {
            zl_why[7]++;
        }
    } else {
        zl_n_cpu++;
        zl_why[why & 15]++;
    }
}

void zfog_report(void)
{
    static unsigned c, o, s, pp, pc;

    if (zl_n_promoted != pp || zl_n_cpu != pc) {
        zlogd("tzl", "meshsets USE_ALPHA promovidos ao caminho GL (total)", (int)zl_n_promoted);
        zlogd("tzl", "meshsets USE_ALPHA no caminho de CPU (total)", (int)zl_n_cpu);
        zlogd("tzl", "  motivo: cor por vertice", (int)zl_why[2]);
        zlogd("tzl", "  motivo: mistura diferente de alfa/1-alfa", (int)zl_why[3]);
        zlogd("tzl", "  motivo: alfa do difuso < 255", (int)zl_why[4]);
        zlogd("tzl", "  motivo: material constante/offset", (int)zl_why[5]);
        zlogd("tzl", "  motivo: textura com alfa parcial", (int)zl_why[6]);
        zlogd("tzl", "  motivo: textura nao carregada", (int)zl_why[8]);
        zlogd("tzl", "  motivo: sem texlist / indice fora", (int)zl_why[9]);
        zlogd("tzl", "  (dos promovidos) recorte com alfa 0/255", (int)zl_why[7]);
        pp = zl_n_promoted;
        pc = zl_n_cpu;
    }

    if (fog_n_com != c || fog_n_off != o || fog_n_sem != s) {
        zlogd("tfog", "modelos com nevoa (total)", (int)fog_n_com);
        zlogd("tfog", "modelos com njFogDisable (total)", (int)fog_n_off);
        zlogd("tfog", "modelos sem faixa visivel (total)", (int)fog_n_sem);
        zlogd("tfog", "cor 0xRRGGBB", (int)(((fog_col[0] >> 8) << 16) | ((fog_col[1] >> 8) << 8) | (fog_col[2] >> 8)));
        c = fog_n_com;
        o = fog_n_off;
        s = fog_n_sem;
    }
}

static void fog_for_model(void)
{
    if (!Z_FOG) {
        return;
    }
    if (fog_dirty) {
        fog_compute();
    }
    if (!fog_on || !fog_have) {
        if (!fog_on) {
            fog_n_off++;
        } else {
            fog_n_sem++;
        }
        gl_fog(0);
        return;
    }
    fog_n_com++;
    if (!fog_sent) {
        glFogx(GL_FOG_MODE, GL_LINEAR);
        glFogx(GL_FOG_START, fog_start);
        glFogx(GL_FOG_END, fog_end);
        glFogxv(GL_FOG_COLOR, fog_col);
        fog_sent = 1;
    }
    gl_fog(1);
}

static void gl_shadow_reset(void)
{
    if (sh_vbo_bound != 0 && vbo_ready && pfn_glBindBuffer != 0) {
        pfn_glBindBuffer(ZGL_ARRAY_BUFFER, 0);
    }
    sh_vbo_bound = 0;
    sh_blend = sh_dmask = sh_tex2d = sh_mm = -1;
    sh_fog = -1;
    fog_sent = 0;
    sh_proj_ok = 0;
    sh_model_ok = 0;
    sh_av = sh_at = sh_ac = 0;
    sh_bound = 0xffffffffu;
}

static int gl_same(int *shadow, int v)
{
    if (Z_STATECACHE && *shadow == v) {
        zs_redundant++;
        return 1;
    }
    *shadow = v;
    return 0;
}

static void gl_blend(int on)
{
    if (!gl_same(&sh_blend, on)) {
        if (on) {
            glEnable(GL_BLEND);
        } else {
            glDisable(GL_BLEND);
        }
    }
}

static void gl_dmask(int on)
{
    if (!gl_same(&sh_dmask, on)) {
        glDepthMask(on ? GL_TRUE : GL_FALSE);
    }
}

static void gl_tex2d(int on)
{
    if (!gl_same(&sh_tex2d, on)) {
        if (on) {
            glEnable(GL_TEXTURE_2D);
        } else {
            glDisable(GL_TEXTURE_2D);
        }
    }
}

/* ligar a textura so quando muda; os outros pontos que ligam ou apagam texturas
 * (criacao, filme, delete) usam gl_bind_raw/gl_bound_unknown para manter o espelho */
static void gl_bind(unsigned name)
{
    if (Z_STATECACHE && sh_bound == name) {
        zs_redundant++;
        return;
    }
    sh_bound = name;
    glBindTexture(GL_TEXTURE_2D, name);
}

static void gl_bind_raw(unsigned name)
{
    sh_bound = name;
    glBindTexture(GL_TEXTURE_2D, name);
}

static GLint gl_wrap_enum(int mode)
{
    return mode == 1 ? GL_CLAMP_TO_EDGE : (mode == 2 ? GL_MIRRORED_REPEAT_OES : GL_REPEAT);
}

/* aplica WRAP_S/T no objeto GL ja ligado, so quando muda naquela textura */
static void gl_apply_wrap(unsigned name, unsigned char wrap)
{
    unsigned slot = name & 2047u;
    unsigned tag = (name << 4) | ((unsigned)wrap + 1u);

    if (name == 0 || (Z_STATECACHE && wrap_cache[slot] == tag)) {
        return;
    }
    wrap_cache[slot] = tag;
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gl_wrap_enum(wrap & 3));
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gl_wrap_enum((wrap >> 2) & 3));
}

static void gl_mm(GLenum m)
{
    if (!gl_same(&sh_mm, (int)m)) {
        glMatrixMode(m);
    }
}

/* os três ponteiros de vértice; tt = tipo das coordenadas de textura */
static void gl_arrays(const void *v, const void *t, int tt, const void *c)
{
    if (sh_vbo_bound != 0) {
        if (vbo_ready && pfn_glBindBuffer != 0) {
            pfn_glBindBuffer(ZGL_ARRAY_BUFFER, 0);
        }
        sh_vbo_bound = 0;
        sh_av = 0;
    }
    if (Z_STATECACHE && v == sh_av && t == sh_at && tt == sh_att && c == sh_ac) {
        zs_redundant++;
        return;
    }
    sh_av = v;
    sh_at = t;
    sh_att = tt;
    sh_ac = c;
    glVertexPointer(3, GL_FIXED, 0, v);
    glTexCoordPointer(2, (GLenum)tt, 0, t);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, c);
}

static int proj_differs(void)
{
    int i;

    for (i = 0; i < 16; i++) {
        if (l_proj[i] != m_proj[i]) {
            return 1;
        }
    }
    return 0;
}

static void mode_screen(void)
{
    if (!m_mode) {
        return;
    }
    m_mode = 0;
    gl_fog(0);
    sh_proj_ok = 0;
    sh_model_ok = 0;
    gl_mm(GL_PROJECTION);
    glLoadIdentity();
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    gl_mm(GL_MODELVIEW);
    glLoadIdentity();
    gl_mm(GL_TEXTURE);
    glLoadIdentity();
    gl_mm(GL_MODELVIEW);
}

/* --- modelos translucidos da via GL, adiados --- (zlive.c: um meshset com mistura alfa que o
 * caminho de CPU projetava, sombreava e ordenava em float, ~25% do tempo do 3D). O lote
 * guarda os vertices ja prontos (o mesmo buffer do modelo) com as duas matrizes, e entra na
 * lista dos translucidos com a chave 1/z do modelo; zstrip_flush o desenha na ordem, de
 * tras para a frente, como os strips em tela. A GPU transforma e recorta */
#define TM_VERTS 32768
#define TM_BATCHES 768
static GLfixed *tm_xyz;
static GLfixed *tm_uv;
static GLubyte *tm_rgba;
static int tm_verts, tm_n, tm_fail;
static struct tmodel {
    int first, count, textured;
    GLuint tex;
    unsigned char wrap;
    GLenum src, dst;
    GLfixed proj[16], model[16];
} tm_b[TM_BATCHES];
static int m_defer;
static float m_defer_key;
static void tm_capture(void);
static void opaque_flush(void);

static void model_flush(void)
{
    int i;

    if (m_count < 3) {
        m_count = 0;
        return;
    }
    if (m_defer && tm_n < TM_BATCHES && t_count < TLIST_STRIPS) {
        tm_capture();
        return;
    }
    {
        unsigned t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;

        sub3d_enter();
        if (m_defer) { /* pool cheio: desenha agora, na ordem do jogo, ainda translucido */
            gl_blend(1);
            gl_dmask(0);
            glBlendFunc(st_src, st_dst);
        }
        if (!m_mode) {
            m_mode = 1;
            gl_mm(GL_TEXTURE);
            glLoadIdentity();
            glScalex(256, 256, 1 << 16); /* uv em 8.8 */
        }
        /* a projeção quase nunca muda entre modelos; glLoadMatrix já substitui a
         * matriz, então o glLoadIdentity antes dele não faz nada */
        if (!Z_STATECACHE || !sh_proj_ok || proj_differs()) {
            gl_mm(GL_PROJECTION);
            glLoadMatrixx(m_proj);
            for (i = 0; i < 16; i++) {
                l_proj[i] = m_proj[i];
            }
            sh_proj_ok = 1;
        } else {
            zs_redundant++;
        }
        gl_mm(GL_MODELVIEW);
        {
            int same = sh_model_ok != 0;

            for (i = 0; same && i < 16; i++) {
                if (l_model[i] != m_model[i]) {
                    same = 0;
                }
            }
            if (!Z_STATECACHE || !same) {
                if (!Z_STATECACHE) {
                    glLoadIdentity();
                }
                glLoadMatrixx(m_model);
                for (i = 0; i < 16; i++) {
                    l_model[i] = m_model[i];
                }
                sh_model_ok = 1;
            } else {
                zs_redundant++;
            }
        }
        hash_mix((unsigned)m_count);
        for (i = 0; i < 16; i++) {
            hash_mix((unsigned)m_model[i]);
        }
        hash_mix((unsigned)m_xyz[0]);
        hash_mix((unsigned)m_xyz[1]);
        hash_mix((unsigned)m_xyz[2]);
        gl_arrays(m_xyz, m_uv, GL_SHORT, m_rgba);
        fog_for_model();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, m_count);
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.draws_3d++;
            zp_acc.verts_3d += (unsigned)m_count;
            zp_acc.gpu_opq3d_ms += zprof_clock_ms() - t0;
        }
        m_count = 0;
    }
}

static void vbo_probe_once(void)
{
    if (vbo_probed) {
        return;
    }
    vbo_probed = 1;
    pfn_glGenBuffers = (PFN_glGenBuffers)eglGetProcAddress("glGenBuffersARB");
    pfn_glDeleteBuffers = (PFN_glDeleteBuffers)eglGetProcAddress("glDeleteBuffersARB");
    pfn_glBindBuffer = (PFN_glBindBuffer)eglGetProcAddress("glBindBufferARB");
    pfn_glBufferData = (PFN_glBufferData)eglGetProcAddress("glBufferDataARB");
    pfn_glBufferSubData = (PFN_glBufferSubData)eglGetProcAddress("glBufferSubDataARB");
    if (!pfn_glGenBuffers) {
        pfn_glGenBuffers = (PFN_glGenBuffers)eglGetProcAddress("glGenBuffersOES");
        pfn_glDeleteBuffers = (PFN_glDeleteBuffers)eglGetProcAddress("glDeleteBuffersOES");
        pfn_glBindBuffer = (PFN_glBindBuffer)eglGetProcAddress("glBindBufferOES");
        pfn_glBufferData = (PFN_glBufferData)eglGetProcAddress("glBufferDataOES");
        pfn_glBufferSubData = (PFN_glBufferSubData)eglGetProcAddress("glBufferSubDataOES");
    }
    vbo_ready = (pfn_glGenBuffers && pfn_glBindBuffer && pfn_glBufferData && pfn_glBufferSubData) ? 1 : 0;
}

void zstrip_scache_vbo_reset(void)
{
    if (vbo_ready && sc_vbo_id != 0 && pfn_glDeleteBuffers != 0) {
        pfn_glBindBuffer(ZGL_ARRAY_BUFFER, 0);
        pfn_glDeleteBuffers(1, &sc_vbo_id);
    }
    sc_vbo_id = 0;
    sh_vbo_bound = 0;
    sc_vbo_cap = 0;
}

void zstrip_scache_vbo_upload(const void *arena_base, unsigned int off, unsigned int bytes, unsigned int cap)
{
    vbo_probe_once();
    if (!vbo_ready || arena_base == 0 || bytes == 0 || off + bytes > cap) {
        return;
    }
    if (sc_vbo_id == 0 || sc_vbo_cap != cap) {
        if (sc_vbo_id == 0) {
            pfn_glGenBuffers(1, &sc_vbo_id);
        }
        if (sc_vbo_id == 0) {
            return;
        }
        pfn_glBindBuffer(ZGL_ARRAY_BUFFER, sc_vbo_id);
        pfn_glBufferData(ZGL_ARRAY_BUFFER, (int)cap, 0, ZGL_STATIC_DRAW);
        sc_vbo_cap = cap;
    } else if (sh_vbo_bound != sc_vbo_id) {
        pfn_glBindBuffer(ZGL_ARRAY_BUFFER, sc_vbo_id);
    }
    pfn_glBufferSubData(ZGL_ARRAY_BUFFER, (int)off, (int)bytes, (const unsigned char *)arena_base + off);
    pfn_glBindBuffer(ZGL_ARRAY_BUFFER, 0);
    sh_vbo_bound = 0;
}

int zstrip_model_has_pending(void)
{
    return m_count > 0;
}

int zstrip_model_is_deferred(void)
{
    return m_defer != 0;
}

void zstrip_model_draw_vbo(unsigned int off_xyz, unsigned int off_uv, unsigned int off_rgba,
                           const int *xyz_ptr, const uint32_t *uv_ptr, const uint32_t *rgba_ptr, int n)
{
    int i;
    unsigned t0;

    if (n < 3) {
        return;
    }
    if (m_defer || m_count > 0) {
        zstrip_model_append_span(xyz_ptr, uv_ptr, rgba_ptr, n);
        return;
    }
    t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
    sub3d_enter();
    if (!m_mode) {
        m_mode = 1;
        gl_mm(GL_TEXTURE);
        glLoadIdentity();
        glScalex(256, 256, 1 << 16);
    }
    if (!Z_STATECACHE || !sh_proj_ok || proj_differs()) {
        gl_mm(GL_PROJECTION);
        glLoadMatrixx(m_proj);
        for (i = 0; i < 16; i++) {
            l_proj[i] = m_proj[i];
        }
        sh_proj_ok = 1;
    } else {
        zs_redundant++;
    }
    gl_mm(GL_MODELVIEW);
    {
        int same = sh_model_ok != 0;

        for (i = 0; same && i < 16; i++) {
            if (l_model[i] != m_model[i]) {
                same = 0;
            }
        }
        if (!Z_STATECACHE || !same) {
            if (!Z_STATECACHE) {
                glLoadIdentity();
            }
            glLoadMatrixx(m_model);
            for (i = 0; i < 16; i++) {
                l_model[i] = m_model[i];
            }
            sh_model_ok = 1;
        } else {
            zs_redundant++;
        }
    }
    hash_mix((unsigned)n);
    for (i = 0; i < 16; i++) {
        hash_mix((unsigned)m_model[i]);
    }
    hash_mix((unsigned)xyz_ptr[0]);
    hash_mix((unsigned)xyz_ptr[1]);
    hash_mix((unsigned)xyz_ptr[2]);
    fog_for_model();
    if (vbo_ready && sc_vbo_id != 0) {
        if (sh_vbo_bound != sc_vbo_id) {
            pfn_glBindBuffer(ZGL_ARRAY_BUFFER, sc_vbo_id);
            sh_vbo_bound = sc_vbo_id;
        }
        glVertexPointer(3, GL_FIXED, 0, (const void *)(unsigned long)off_xyz);
        glTexCoordPointer(2, GL_SHORT, 0, (const void *)(unsigned long)off_uv);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, (const void *)(unsigned long)off_rgba);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, n);
        sh_av = 0;
        sh_at = 0;
        sh_ac = 0;
    } else {
        gl_arrays(xyz_ptr, uv_ptr, GL_SHORT, rgba_ptr);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, n);
    }
    if (__builtin_expect(zprof_mode != 0, 0)) {
        zp_acc.draws_3d++;
        zp_acc.verts_3d += (unsigned)n;
        zp_acc.gpu_opq3d_ms += zprof_clock_ms() - t0;
    }
}

void zstrip_model_flush(void)
{
    model_flush();
}

void zstrip_defer(int on, float key)
{
    opaque_flush();
    m_defer = on;
    m_defer_key = key;
}

static void tm_capture(void)
{
    struct tmodel *b;
    struct tstrip *t;
    int i;

    if (tm_xyz == 0) {
        tm_xyz = (GLfixed *)MALLOC((uint32)TM_VERTS * 3 * sizeof(GLfixed));
        tm_uv = (GLfixed *)MALLOC((uint32)TM_VERTS * 2 * sizeof(GLfixed));
        tm_rgba = (GLubyte *)MALLOC((uint32)TM_VERTS * 4);
    }
    if (tm_xyz == 0 || tm_uv == 0 || tm_rgba == 0 || tm_verts + m_count > TM_VERTS) {
        if (tm_fail < 3) {
            tm_fail++;
            zlog("vlive", "lote translucido descartado", m_count);
        }
        m_count = 0;
        return;
    }
    b = &tm_b[tm_n++];
    b->first = tm_verts;
    b->count = m_count;
    b->textured = st_textured;
    b->tex = st_tex;
    b->wrap = st_wrap;
    b->src = st_src;
    b->dst = st_dst;
    for (i = 0; i < 16; i++) {
        b->proj[i] = m_proj[i];
        b->model[i] = m_model[i];
    }
    for (i = 0; i < m_count * 3; i++) {
        tm_xyz[tm_verts * 3 + i] = m_xyz[i];
    }
    for (i = 0; i < m_count * 2; i++) {
        tm_uv[tm_verts * 2 + i] = (GLfixed)m_uv[i] << 8; /* 8.8 -> 16.16 */
    }
    for (i = 0; i < m_count * 4; i++) {
        tm_rgba[tm_verts * 4 + i] = m_rgba[i];
    }
    tm_verts += m_count;
    t = &t_strips[t_count++];
    t->first = 0;
    t->count = 0;
    t->textured = 0;
    t->tex = 0;
    t->src = 0;
    t->dst = 0;
    t->key = m_defer_key;
    t->model = tm_n;
    t->nodepth = 0;
    t->force_depth = 0;
    t->opaque_2d = 0;
    m_count = 0;
}

/* proj, model: 16 GLfixed em colunas */
void zstrip_model_begin(const int *proj, const int *model)
{
    int i;

    model_flush();
    for (i = 0; i < 16; i++) {
        m_proj[i] = proj[i];
        m_model[i] = model[i];
    }
}

/* um vértice: pontos (xyz fixos), uv em 8.8, cor ARGB do jogo. first = 1 no
 * começo de um strip */
void zstrip_model_vertex(const int *xyz, int u, int v,
                         uint32_t argb, int first)
{
    int at;
    uint32_t *uv32 = (uint32_t *)m_uv;
    uint32_t *c32 = (uint32_t *)m_rgba;
    uint32_t pk_uv = ((uint32_t)(uint16_t)u) | ((uint32_t)(uint16_t)v << 16);
    uint32_t pk_c = (argb & 0xff00ff00u) | ((argb >> 16) & 0xffu) | ((argb & 0xffu) << 16);

    if (__builtin_expect(m_count + 3 >= MDL_MOST, 0)) {
        model_flush();
        first = 1;
    }
    at = m_count;
    if (first && at > 0) {
        int p3 = (at - 1) * 3;
        int d3 = at * 3;

        m_xyz[d3 + 0] = m_xyz[p3 + 0];
        m_xyz[d3 + 1] = m_xyz[p3 + 1];
        m_xyz[d3 + 2] = m_xyz[p3 + 2];
        uv32[at] = uv32[at - 1];
        c32[at] = c32[at - 1];
        at++;
        d3 += 3;
        m_xyz[d3 + 0] = xyz[0];
        m_xyz[d3 + 1] = xyz[1];
        m_xyz[d3 + 2] = xyz[2];
        uv32[at] = pk_uv;
        c32[at] = pk_c;
        at++;
        if (at & 1) {
            d3 += 3;
            m_xyz[d3 + 0] = xyz[0];
            m_xyz[d3 + 1] = xyz[1];
            m_xyz[d3 + 2] = xyz[2];
            uv32[at] = pk_uv;
            c32[at] = pk_c;
            at++;
        }
    }
    {
        int d3 = at * 3;

        m_xyz[d3 + 0] = xyz[0];
        m_xyz[d3 + 1] = xyz[1];
        m_xyz[d3 + 2] = xyz[2];
        uv32[at] = pk_uv;
        c32[at] = pk_c;
    }
    m_count = at + 1;
}

/* Copia um strip ja pré-expandido (com paridade inicial par) do scache para o lote corrente */
void zstrip_model_append_span(const int *xyz, const uint32_t *uv32_src,
                              const uint32_t *rgba32_src, int n)
{
    int at;
    uint32_t *uv32 = (uint32_t *)m_uv;
    uint32_t *c32 = (uint32_t *)m_rgba;

    if (n <= 0) {
        return;
    }
    if (__builtin_expect(m_count + n + 3 >= MDL_MOST, 0)) {
        model_flush();
        if (n >= MDL_MOST) {
            return;
        }
    }
    at = m_count;
    if (at > 0) {
        int p3 = (at - 1) * 3;
        int d3 = at * 3;

        m_xyz[d3 + 0] = m_xyz[p3 + 0];
        m_xyz[d3 + 1] = m_xyz[p3 + 1];
        m_xyz[d3 + 2] = m_xyz[p3 + 2];
        uv32[at] = uv32[at - 1];
        c32[at] = c32[at - 1];
        at++;
        d3 += 3;
        m_xyz[d3 + 0] = xyz[0];
        m_xyz[d3 + 1] = xyz[1];
        m_xyz[d3 + 2] = xyz[2];
        uv32[at] = uv32_src[0];
        c32[at] = rgba32_src[0];
        at++;
        if (at & 1) {
            d3 += 3;
            m_xyz[d3 + 0] = xyz[0];
            m_xyz[d3 + 1] = xyz[1];
            m_xyz[d3 + 2] = xyz[2];
            uv32[at] = uv32_src[0];
            c32[at] = rgba32_src[0];
            at++;
        }
    }
    MEMCPY(&m_xyz[at * 3], xyz, (uint32)n * 12u);
    MEMCPY(&uv32[at], uv32_src, (uint32)n * 4u);
    MEMCPY(&c32[at], rgba32_src, (uint32)n * 4u);
    m_count = at + n;
}

/* contadores por janela de 2 s (app.c vprof): chamadas de desenho e o estado GL
 * que o passe translucido repetiu */
/* STATECACHE=1 (padrao): o passe translucido so troca o estado GL quando muda */

static void opaque_flush(void)
{
    unsigned t0;

    model_flush();
    if (o_count < 3) {
        o_count = 0;
        return;
    }
    if (sprite_3d) {
        sub3d_enter();
    }
    t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
    mode_screen();
    /* A lista 2D fica sobre o quadro 3D. As prioridades do Ninja ordenam os
     * quads entre si; testar contra o Z da cena escondia a HUD. */
    screen_depth_apply();
    gl_arrays(o_xyz, o_uv, GL_FIXED, o_rgba);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, o_count);
    glEnable(GL_DEPTH_TEST);
    zs_draws++;
    if (__builtin_expect(zprof_mode != 0, 0)) {
        zp_acc.draws_2d++;
        zp_acc.verts_2d += (unsigned)o_count;
        zp_acc.gpu_opq2d_ms += zprof_clock_ms() - t0;
    }
    o_count = 0;
}

static void o_copy(int to, int from)
{
    int i;

    for (i = 0; i < 3; i++) {
        o_xyz[to * 3 + i] = vxyz[from * 3 + i];
    }
    for (i = 0; i < 2; i++) {
        o_uv[to * 2 + i] = vuv[from * 2 + i];
    }
    for (i = 0; i < 4; i++) {
        o_rgba[to * 4 + i] = vrgba[from * 4 + i];
    }
}

/* o strip atual (vert_count vértices) entra no lote */
static void opaque_add(void)
{
    int i, at;

    if (o_count + vert_count + 3 > OPQ_MOST) {
        opaque_flush();
    }
    at = o_count;
    if (at > 0) {
        /* degenerados: último do lote, primeiro do novo, e mais um se for
         * preciso para o novo começar em posição par (paridade da face) */
        for (i = 0; i < 3; i++) {
            o_xyz[at * 3 + i] = o_xyz[(at - 1) * 3 + i];
        }
        for (i = 0; i < 2; i++) {
            o_uv[at * 2 + i] = o_uv[(at - 1) * 2 + i];
        }
        for (i = 0; i < 4; i++) {
            o_rgba[at * 4 + i] = o_rgba[(at - 1) * 4 + i];
        }
        at++;
        o_copy(at++, 0);
        if (at & 1) {
            o_copy(at++, 0);
        }
    }
    for (i = 0; i < vert_count; i++) {
        o_copy(at++, i);
    }
    o_count = at;
}

void zstrip_begin(void)
{
    vert_count = 0;
}

static GLubyte byte_of(uint32_t argb, int shift)
{
    return (GLubyte)((argb >> shift) & 0xffu);
}

void zstrip_vertex(float x, float y, float z, float u, float v,
                   uint32_t argb)
{
    int at;

    if (vert_count >= ZSTRIP_MOST) {
        return;
    }
    at = vert_count++;
    vxyz[at * 3 + 0] = FIX(x);
    vxyz[at * 3 + 1] = FIX(y);
    {
        GLfixed fz = FIX(z);

        if (sprite_3d) {
            fz = zmath_sprite3d_z_fix(fz);
        }
        vxyz[at * 3 + 2] = fz;
    }
    vz[at] = z;
    vuv[at * 2 + 0] = FIX(u);
    vuv[at * 2 + 1] = FIX(v);
    /* GL espera RGBA; a convenção do jogo é ARGB. */
    vrgba[at * 4 + 0] = byte_of(argb, 16);
    vrgba[at * 4 + 1] = byte_of(argb, 8);
    vrgba[at * 4 + 2] = byte_of(argb, 0);
    vrgba[at * 4 + 3] = byte_of(argb, 24);
}

static void defer_strip_ex(unsigned char is_opq2d)
{
    struct tstrip *t;
    float sum = 0.0f;
    int i;

    if (t_count >= TLIST_STRIPS || t_verts + vert_count > TLIST_VERTS) {
        zstrip_flush(); /* cheio: desenha o que tem e recomeça */
    }
    t = &t_strips[t_count++];
    t->model = 0;
    t->nodepth = screen_exempt;
    t->force_depth = sprite_3d;
    t->opaque_2d = is_opq2d;
    t->first = t_verts;
    t->count = vert_count;
    t->textured = st_textured;
    t->tex = st_tex;
    t->wrap = st_wrap;
    t->src = st_src;
    t->dst = st_dst;
    for (i = 0; i < vert_count; i++) {
        sum += vz[i];
    }
    t->key = sum / (float)vert_count;
    for (i = 0; i < vert_count * 3; i++) {
        t_xyz[t_verts * 3 + i] = vxyz[i];
    }
    for (i = 0; i < vert_count * 2; i++) {
        t_uv[t_verts * 2 + i] = vuv[i];
    }
    for (i = 0; i < vert_count * 4; i++) {
        t_rgba[t_verts * 4 + i] = vrgba[i];
    }
    t_verts += vert_count;
}

static void defer_translucent(void)
{
    defer_strip_ex(0);
}

/* Quadro que o applet nao vai apresentar (MENUFPS30): o que ja foi ao GL fica no buffer que o
 * proximo quadro limpa; os translucidos e os lotes 3D adiados, que so se desenham no flush,
 * sao descartados com os mesmos zeros do fim de zstrip_flush */
void zstrip_frame_drop(void)
{
    opaque_flush();
    mode_screen();
    if (sub3d_in_vp) {
        sub3d_in_vp = 0;
        glViewport(0, 0, vp_w, vp_h);
    }
    t_count = 0;
    t_verts = 0;
    tm_n = 0;
    tm_verts = 0;
}

static void sub3d_upscale_blit(void)
{
    GLfixed qxyz[12];
    GLfixed quv[8];
    static const GLubyte qcol[16] = {
        255, 255, 255, 255, 255, 255, 255, 255,
        255, 255, 255, 255, 255, 255, 255, 255,
    };
    GLint filt = sub3d_upscale_near ? GL_NEAREST : GL_LINEAR;
    unsigned t0;
    int cw = sub3d_w, ch = sub3d_h;

    if (!sub3d_in_vp || cw <= 0 || ch <= 0) {
        sub3d_in_vp = 0;
        return;
    }
    t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
    if (user_clip_on) {
        glDisable(GL_SCISSOR_TEST);
        user_clip_on = 0;
    }
    if (sub3d_tex == 0) {
        glGenTextures(1, &sub3d_tex);
        if (sub3d_tex != 0) {
            gl_bind_raw(sub3d_tex);
            glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
            glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
            glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 512, 512, 0, GL_RGB,
                         GL_UNSIGNED_SHORT_5_6_5, 0);
        }
    }
    sub3d_in_vp = 0;
    glViewport(0, 0, vp_w, vp_h);
    if (sub3d_tex == 0) {
        return;
    }
    mode_screen();
    gl_tex2d(1);
    gl_bind_raw(sub3d_tex);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, cw, ch);

    zstrip_cutout(0);
    glDisable(GL_DEPTH_TEST);
    gl_dmask(0);
    gl_blend(0);
    gl_mm(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    gl_mm(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    /* Na textura copiada pelo OpenGL, v=0 e a base do viewport e v=(ch<<7) e o topo */
    qxyz[0] = 0;         qxyz[1] = 0;         qxyz[2] = 0;
    qxyz[3] = 640 << 16; qxyz[4] = 0;         qxyz[5] = 0;
    qxyz[6] = 0;         qxyz[7] = 480 << 16; qxyz[8] = 0;
    qxyz[9] = 640 << 16; qxyz[10] = 480 << 16; qxyz[11] = 0;
    quv[0] = 0;        quv[1] = ch << 7;
    quv[2] = cw << 7;  quv[3] = ch << 7;
    quv[4] = 0;        quv[5] = 0;
    quv[6] = cw << 7;  quv[7] = 0;

    gl_arrays(qxyz, quv, GL_FIXED, qcol);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    sh_av = 0;
    sh_at = 0;
    sh_ac = 0;
    zs_draws++;
    gl_mm(GL_PROJECTION);
    glPopMatrix();
    gl_mm(GL_MODELVIEW);
    glPopMatrix();
    if (__builtin_expect(zprof_mode != 0, 0)) {
        zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
    }
}

static void emit_sorted_pass(int only_3d)
{
    int i;
    unsigned p_src = 0xffffffffu, p_dst = 0xffffffffu;
    int in2d = 1;
    int cur_depth = -1;
    int cur_blend = -1;
    GLuint p_tex = 0xffffffffu;
    int run_first = -1, run_count = 0, run_tail = 0;
    GLuint run_tex = 0;
    unsigned char run_wrap = 0;
    GLenum run_src = 0, run_dst = 0;
    int run_textured = 0;
    int run_blend = 1;

    gl_mm(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    gl_mm(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDepthFunc(GL_LEQUAL);
    screen_depth_apply();
    gl_blend(1);
    cur_blend = 1;
    gl_dmask(0);
    gl_arrays(t_xyz, t_uv, GL_FIXED, t_rgba);

#define EMIT_PASS_RUN()                                                         \
    do {                                                                        \
        if (run_first >= 0) {                                                   \
            gl_arrays(t_xyz, t_uv, GL_FIXED, t_rgba);                           \
            glDrawArrays(GL_TRIANGLE_STRIP, run_first, run_count);              \
            zs_draws++;                                                         \
            run_first = -1;                                                     \
        }                                                                       \
    } while (0)

    for (i = 0; i < t_count; i++) {
        const struct tstrip *t = &t_strips[t_order[i]];
        const struct tmodel *b = t->model ? &tm_b[t->model - 1] : 0;
        int is_3d = (b != 0 || t->force_depth != 0);
        GLenum src = b ? b->src : t->src, dst = b ? b->dst : t->dst;
        int textured = b ? b->textured : t->textured;
        GLuint tex = b ? b->tex : t->tex;
        unsigned char wrap = b ? b->wrap : t->wrap;
        int want_depth = t->force_depth || (screen_depth_test && !t->nodepth);
        int want_blend = (b != 0 || !t->opaque_2d) ? 1 : 0;
        int join;

        if (only_3d >= 0 && is_3d != only_3d) {
            continue;
        }
        join = !b && Z_TJOIN && run_first >= 0 && t->first == run_tail &&
               want_depth == cur_depth && want_blend == run_blend &&
               textured == run_textured &&
               (!textured || (tex == run_tex && wrap == run_wrap)) &&
               (!want_blend || (src == run_src && dst == run_dst));

        if (!join) {
            EMIT_PASS_RUN();
        }
        if (want_blend != cur_blend) {
            cur_blend = want_blend;
            gl_blend(cur_blend);
            p_src = 0xffffffffu;
            p_dst = 0xffffffffu;
        }
        if (!textured ? (p_tex != 0xfffffffeu) : (p_tex != tex)) {
            zs_truns++;
        }
        p_tex = textured ? tex : 0xfffffffeu;
        gl_tex2d(textured ? 1 : 0);
        if (textured) {
            gl_bind((unsigned)tex);
            gl_apply_wrap((unsigned)tex, wrap);
        }
        if (want_blend) {
            if (p_src == (unsigned)src && p_dst == (unsigned)dst) {
                zs_redundant++;
            }
            if (!Z_STATECACHE || p_src != (unsigned)src || p_dst != (unsigned)dst) {
                glBlendFunc(src, dst);
            }
            p_src = (unsigned)src;
            p_dst = (unsigned)dst;
        }
        if (b) {
            glEnable(GL_DEPTH_TEST);
            cur_depth = 1;
            gl_mm(GL_PROJECTION);
            glLoadMatrixx(b->proj);
            gl_mm(GL_MODELVIEW);
            glLoadMatrixx(b->model);
            gl_arrays(tm_xyz, tm_uv, GL_FIXED, tm_rgba);
            glDrawArrays(GL_TRIANGLE_STRIP, b->first, b->count);
            in2d = 0;
            zs_draws++;
        } else {
            if (!in2d) {
                gl_mm(GL_PROJECTION);
                glLoadIdentity();
                glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
                gl_mm(GL_MODELVIEW);
                glLoadIdentity();
                cur_depth = -1;
                in2d = 1;
            }
            if (want_depth != cur_depth) {
                cur_depth = want_depth;
                if (cur_depth) {
                    glEnable(GL_DEPTH_TEST);
                } else {
                    glDisable(GL_DEPTH_TEST);
                }
            }
            if (join) {
                run_count += t->count;
                run_tail += t->count;
                zs_tjoined++;
            } else {
                run_first = t->first;
                run_count = t->count;
                run_tail = t->first + t->count;
                run_tex = tex;
                run_wrap = wrap;
                run_src = src;
                run_dst = dst;
                run_textured = textured;
                run_blend = want_blend;
            }
        }
    }
    EMIT_PASS_RUN();
#undef EMIT_PASS_RUN

    glBlendFunc(st_src, st_dst);
    gl_mm(GL_PROJECTION);
    glPopMatrix();
    gl_mm(GL_MODELVIEW);
    glPopMatrix();
    glEnable(GL_DEPTH_TEST);
}

void zstrip_flush(void)
{
    int i, j;
    unsigned t_sort0, t_trn0, d0;

    opaque_flush();
    mode_screen(); /* o que vem depois é 2D: matrizes e luz do 2D */
    if (!sub3d_in_vp && sub3d_w > 0 && !screen_depth_test && tm_n > 0) {
        sub3d_enter();
    }
    if (t_count == 0) {
        if (sub3d_in_vp) {
            sub3d_upscale_blit();
            zstrip_blend(st_blend);
            if (st_textured) {
                gl_tex2d(1);
                gl_bind(st_tex);
            } else {
                gl_tex2d(0);
            }
        }
        return;
    }
    t_sort0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
    /* ordem: z médio crescente (longe primeiro), estável: radix LSD sobre os bits do float
     * (a inserção de antes era O(n^2) com comparação de float em software: ate 1024 strips
     * por quadro). Mesma ordem: o radix e estavel e o float vira inteiro ordenavel */
    {
        static unsigned ku[TLIST_STRIPS];
        static int tmp[TLIST_STRIPS];
        int *src = t_order, *dst = tmp, *swap;
        unsigned cnt[256];
        int pass;

        for (i = 0; i < t_count; i++) {
            union {
                float f;
                unsigned u;
            } c;

            c.f = t_strips[i].key;
            ku[i] = (c.u & 0x80000000u) ? ~c.u : (c.u | 0x80000000u);
            src[i] = i;
        }
        zs_tstrips += (unsigned)t_count;
        for (pass = 0; pass < 4; pass++) {
            unsigned shift = (unsigned)pass * 8u, at = 0;

            for (j = 0; j < 256; j++) {
                cnt[j] = 0;
            }
            for (i = 0; i < t_count; i++) {
                cnt[(ku[src[i]] >> shift) & 255u]++;
            }
            if (cnt[(ku[src[0]] >> shift) & 255u] == (unsigned)t_count) {
                continue; /* todos iguais neste byte */
            }
            for (j = 0; j < 256; j++) {
                unsigned n = cnt[j];

                cnt[j] = at;
                at += n;
            }
            for (i = 0; i < t_count; i++) {
                dst[cnt[(ku[src[i]] >> shift) & 255u]++] = src[i];
            }
            swap = src;
            src = dst;
            dst = swap;
        }
        if (src != t_order) {
            for (i = 0; i < t_count; i++) {
                t_order[i] = src[i];
            }
        }
    }
    t_trn0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
    if (__builtin_expect(zprof_mode != 0, 0)) {
        zp_acc.cpu_sort_ms += t_trn0 - t_sort0;
        zp_acc.tstrips_cnt += (unsigned)t_count;
        zp_acc.verts_trn += (unsigned)(t_verts + tm_verts);
    }
    d0 = zs_draws;
    zs_tverts += (unsigned)t_verts;
    if (sub3d_in_vp) {
        emit_sorted_pass(1); /* 3D translucido em sub3d_w x sub3d_h */
        sub3d_upscale_blit(); /* copia e estica para 640x480 */
        emit_sorted_pass(0); /* HUD, legendas, menus e fades em 640x480 nativo */
    } else {
        emit_sorted_pass(-1); /* caminho unico padrao */
    }
    if (__builtin_expect(zprof_mode != 0, 0)) {
        zp_acc.draws_trn += zs_draws - d0;
        zp_acc.gpu_trn_ms += zprof_clock_ms() - t_trn0;
    }
    t_count = 0;
    t_verts = 0;
    tm_n = 0;
    tm_verts = 0;
    /* volta ao estado do strip aberto */
    zstrip_blend(st_blend);
    if (st_textured) {
        gl_tex2d(1);
        gl_bind(st_tex);
    } else {
        gl_tex2d(0);
    }
}

int zstrip_stat_opaque, zstrip_stat_trans; /* diagnóstico por tique */

void zstrip_discard_frame(void)
{
    o_count = 0;
    m_count = 0;
    t_count = 0;
    t_verts = 0;
    tm_verts = 0;
    tm_n = 0;
    tm_fail = 0;
    vert_count = 0;
    gl_dmask(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void zstrip_end(void)
{
    if (vert_count < 3) {
        vert_count = 0;
        return;
    }
    hash_mix((unsigned)vert_count);
    hash_mix((unsigned)vxyz[0]);
    hash_mix((unsigned)vxyz[1]);
    hash_mix((unsigned)vxyz[2]);
    hash_mix((unsigned)st_tex + (unsigned)st_blend);
    if (st_blend) {
        zstrip_stat_trans++;
        defer_translucent();
        vert_count = 0;
        return;
    }
    if ((sub3d_in_vp || t_count > 0) && !sprite_3d && !screen_depth_test) {
        zstrip_stat_opaque++;
        defer_strip_ex(1);
        vert_count = 0;
        return;
    }
    opaque_add();
    zstrip_stat_opaque++;
    vert_count = 0;
}

/* fatores do Kamui (KM_* de kamui.h, campos SRC/DSTBlendingMode) em GL */
static GLenum gl_factor(int km, int is_src)
{
    switch (km) {
    case 0: /* KM_BOTHINVSRCALPHA */
        return is_src ? GL_ONE_MINUS_SRC_ALPHA : GL_SRC_ALPHA;
    case 1: /* KM_BOTHSRCALPHA */
        return is_src ? GL_SRC_ALPHA : GL_ONE_MINUS_SRC_ALPHA;
    case 2: return GL_ONE;  /* DST_ALPHA em RGB565 (0 bits de alfa) vale 1.0 */
    case 3: return GL_DST_COLOR;
    case 4: return GL_ZERO; /* ONE_MINUS_DST_ALPHA em RGB565 vale 0.0 */
    case 5: return GL_ONE_MINUS_DST_COLOR;
    case 6: return GL_ONE_MINUS_SRC_ALPHA;
    case 7: return GL_ONE_MINUS_SRC_COLOR;
    case 8: return GL_SRC_ALPHA;
    case 9: return GL_SRC_COLOR;
    case 10: return GL_ONE;
    case 11: return GL_ZERO;
    default:
        return is_src ? GL_SRC_ALPHA : GL_ONE_MINUS_SRC_ALPHA;
    }
}

/* o modo de blend do contexto do Ninja (njColorBlendingMode) para os
 * próximos strips. Um BOTH* em qualquer campo define os dois fatores. */
void zstrip_blend_mode(int km_src, int km_dst)
{
    opaque_flush();
    if (km_src == 0 || km_src == 1) {
        st_src = gl_factor(km_src, 1);
        st_dst = gl_factor(km_src, 0);
    } else if (km_dst == 0 || km_dst == 1) {
        st_src = gl_factor(km_dst, 1);
        st_dst = gl_factor(km_dst, 0);
    } else {
        st_src = gl_factor(km_src, 1);
        st_dst = gl_factor(km_dst, 0);
    }
}

/* fatores dos materiais do Ninja (NJD_SA_/NJD_DA_ >> 29 e >> 26): os códigos
 * do PVR, não os KM_* de kamui.h. 0 zero, 1 um, 2 cor do outro lado, 3 o
 * inverso, 4 alfa da fonte, 5 inverso, 6 alfa do destino, 7 inverso */
void zstrip_blend_pvr(int src, int dst)
{
    static const GLenum sf[8] = {GL_ZERO, GL_ONE, GL_DST_COLOR,
                                 GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA,
                                 GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ZERO};
    static const GLenum df[8] = {GL_ZERO, GL_ONE, GL_SRC_COLOR,
                                 GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA,
                                 GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ZERO};

    opaque_flush();
    /* sem alfa de destino no RGB565 do Zeebo: zblend_code troca 6 e 7 por
     * 1 e 0 (as entradas 6 e 7 das tabelas não são usadas) */
    st_src = sf[zblend_code(src)];
    st_dst = df[zblend_code(dst)];
}

static int sh_cut;

void zstrip_blend(int on)
{
    on = on != 0;
    if (st_blend != on) {
        opaque_flush();
        st_blend = on;
    }
    /* translúcido não grava profundidade (como no PVR) e é adiado para
     * zstrip_flush, que ordena a lista; se sh_cut está ativo, zstrip_cutout manda */
    if (!sh_cut) {
        gl_blend(on ? 1 : 0);
        gl_dmask(on ? 0 : 1);
    }
}

void zstrip_text_janela(unsigned *binds, unsigned *distintas, unsigned *runs, unsigned *tverts,
                        unsigned *unidos)
{
    *binds = zs_texbinds;
    *distintas = zs_texdistinct;
    *runs = zs_truns;
    *tverts = zs_tverts;
    *unidos = zs_tjoined;
    zs_texbinds = 0;
    zs_texdistinct = 0;
    zs_truns = 0;
    zs_tverts = 0;
    zs_tjoined = 0;
    {
        int k;

        for (k = 0; k < TS_SEEN; k++) {
            ts_seen[k] = 0;
        }
    }
}

void zstrip_use_texture_wrap(int mode_u, int mode_v)
{
    GLuint next = tex_current != 0 ? tex_current : texture;
    unsigned char w = (unsigned char)((mode_u & 3) | ((mode_v & 3) << 2));

    if (!st_textured || st_tex != next || st_wrap != w) {
        opaque_flush();
        st_textured = 1;
        st_tex = next;
        st_wrap = w;
        zs_texbinds++;
        {
            unsigned k = (st_tex * 2654435761u) >> 23; /* 512 slots */

            for (;;) {
                if (ts_seen[k] == st_tex) {
                    break;
                }
                if (ts_seen[k] == 0) {
                    ts_seen[k] = st_tex;
                    zs_texdistinct++;
                    break;
                }
                k = (k + 1) & (TS_SEEN - 1);
            }
        }
    }
    gl_tex2d(1);
    gl_bind(st_tex);
    gl_apply_wrap(st_tex, st_wrap);
}

void zstrip_use_texture(void)
{
    zstrip_use_texture_wrap(0, 0);
}

void zstrip_tex_wrap(int mode_u, int mode_v)
{
    unsigned char w = (unsigned char)((mode_u & 3) | ((mode_v & 3) << 2));

    if (w != st_wrap) {
        opaque_flush();
        st_wrap = w;
    }
    if (st_textured) {
        gl_apply_wrap(st_tex, st_wrap);
    }
}

#ifndef Z_TEX16
#define Z_TEX16 0 /* 1 = texturas em 16 bpp (a metade da memoria e da banda) */
#endif

/* O jogo entrega texturas PVR de 16 bits (565, 1555, 4444) que o port expande para
 * RGBA8888. Aqui elas voltam a 16 bits sem perda: opaca vira 565, alfa so 0/255 vira
 * 5551, o resto 4444 (cada canal de 4 ou 5 bits expandido por replicacao volta ao valor
 * original com o deslocamento). Devolve 0 quando nao converteu (flag desligada ou sem
 * memoria) e o chamador envia RGBA8888. */
/* Sobe um nivel de textura em 16 bpp quando Z_TEX16=1.
 * Em OpenGL ES 1.0 todos os niveis de mipmap da mesma textura precisam ter o MESMO
 * internalformat e type (spec 3.7.10, Texture Completeness): fmt_in=0 escolhe pelo
 * nivel 0 e devolve 1(565)/2(5551)/3(4444); nos niveis >=1 fmt_in fixa a escolha. */
#ifndef GL_PALETTE4_R5_G6_B5_OES
#define GL_PALETTE4_R5_G6_B5_OES 0x8B92
#define GL_PALETTE4_RGBA4_OES    0x8B93
#define GL_PALETTE4_RGB5_A1_OES  0x8B94
#define GL_PALETTE8_R5_G6_B5_OES 0x8B97
#define GL_PALETTE8_RGBA4_OES    0x8B98
#define GL_PALETTE8_RGB5_A1_OES  0x8B99
#endif

struct pal_work {
    unsigned cnt[512];
    unsigned sr[512], sg[512], sb[512], sa[512];
    unsigned char cr[512], cg[512], cb[512], ca[512];
    unsigned char used[512];
    unsigned char map[512];
};

static int iabs_d(int x) { return x < 0 ? -x : x; }

/* Quantizador CLUT inteiro O(n + 512*K) para OES_compressed_paletted_texture:
 *   bits = 4 -> GL_PALETTE4_*_OES (16 cores = 4 bpp, estilo CLUT 4-bit do PS1, 8x menor que RGBA8)
 *   bits = 8 -> GL_PALETTE8_*_OES (256 cores = 8 bpp, estilo CLUT 8-bit do PS1, 4x menor que RGBA8)
 * Preserva texels transparentes (a < 16) isolados na entrada 0 (0x0000) e pondera distancia de cor
 * para nao engolir destaques pequenos (olhos/sapatos/aneis). Zero ponto flutuante (0 VFP). */
static int tex_pal_upload(int bits, int w, int h, const unsigned char *p)
{
    int n = w * h, entries = 1 << bits;
    int opaque = 1, binary = 1, has_zero = 0;
    int i, k, fmt_kind, idx_bytes, total_bytes;
    struct pal_work *pw;
    unsigned char *blob;
    unsigned short *pal16;
    unsigned char pal_r[256], pal_g[256], pal_b[256], pal_a[256];
    int pal_n = 0;
    GLenum gl_fmt;

    if ((bits != 4 && bits != 8) || n <= 0 || (bits == 4 && (n & 1))) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char a = p[i * 4 + 3];

        if (a != 255) {
            opaque = 0;
            if (a < 16) {
                has_zero = 1;
            } else {
                binary = 0;
            }
        }
    }
    fmt_kind = opaque ? 1 : (binary ? 2 : 3);
    gl_fmt = (bits == 4)
                 ? (fmt_kind == 1 ? GL_PALETTE4_R5_G6_B5_OES
                                  : (fmt_kind == 2 ? GL_PALETTE4_RGB5_A1_OES : GL_PALETTE4_RGBA4_OES))
                 : (fmt_kind == 1 ? GL_PALETTE8_R5_G6_B5_OES
                                  : (fmt_kind == 2 ? GL_PALETTE8_RGB5_A1_OES : GL_PALETTE8_RGBA4_OES));
    idx_bytes = (bits == 4) ? (n >> 1) : n;
    total_bytes = entries * 2 + idx_bytes;

    pw = (struct pal_work *)MALLOC(sizeof *pw);
    if (pw == 0) {
        return 0;
    }
    blob = (unsigned char *)MALLOC((uint32)total_bytes);
    if (blob == 0) {
        FREE(pw);
        return 0;
    }
    MEMSET(pw, 0, sizeof *pw);
    MEMSET(blob, 0, (uint32)total_bytes);
    pal16 = (unsigned short *)blob;

    /* Passada 1: acumula histograma de 512 celulas (3-3-3 RGB ou 2-3-2-2 ARGB) */
    for (i = 0; i < n; i++) {
        unsigned r = p[i * 4], g = p[i * 4 + 1], b = p[i * 4 + 2], a = p[i * 4 + 3];
        unsigned cell;

        if (!opaque && a < 16) {
            continue; /* reservado para entrada 0 transparente */
        }
        if (fmt_kind == 3) {
            cell = ((a >> 6) << 7) | ((r >> 5) << 4) | ((g >> 6) << 2) | (b >> 6);
        } else {
            cell = ((r >> 5) << 6) | ((g >> 5) << 3) | (b >> 5);
        }
        pw->cnt[cell]++;
        pw->sr[cell] += r;
        pw->sg[cell] += g;
        pw->sb[cell] += b;
        pw->sa[cell] += a;
    }
    for (i = 0; i < 512; i++) {
        if (pw->cnt[i] > 0) {
            unsigned c = pw->cnt[i];

            pw->cr[i] = (unsigned char)(pw->sr[i] / c);
            pw->cg[i] = (unsigned char)(pw->sg[i] / c);
            pw->cb[i] = (unsigned char)(pw->sb[i] / c);
            pw->ca[i] = (unsigned char)(pw->sa[i] / c);
        }
    }
    if (!opaque && has_zero) {
        pal_r[0] = 0; pal_g[0] = 0; pal_b[0] = 0; pal_a[0] = 0;
        pal16[0] = 0;
        pal_n = 1;
    }
    while (pal_n < entries) {
        int best_c = -1;
        unsigned best_score = 0;

        for (i = 0; i < 512; i++) {
            unsigned score;

            if (pw->cnt[i] == 0 || pw->used[i]) {
                continue;
            }
            if (pal_n == 0 || (pal_n == 1 && !opaque && has_zero)) {
                score = pw->cnt[i];
            } else {
                int min_d = 2048;

                for (k = (!opaque && has_zero) ? 1 : 0; k < pal_n; k++) {
                    int d = iabs_d((int)pw->cr[i] - (int)pal_r[k]) +
                            iabs_d((int)pw->cg[i] - (int)pal_g[k]) +
                            iabs_d((int)pw->cb[i] - (int)pal_b[k]) +
                            iabs_d((int)pw->ca[i] - (int)pal_a[k]);

                    if (d < min_d) {
                        min_d = d;
                    }
                }
                /* Ignora ruido VQ isolado (<0.2% dos texels) na busca de extremos e pondera
                 * frequencia real x separacao cromatica: evita gastar os 16 slots com 1 pixel solto */
                if (pw->cnt[i] * 512u < (unsigned)n) {
                    score = pw->cnt[i];
                } else {
                    unsigned cap_cnt = (unsigned)n >> 2;
                    unsigned eff_cnt = pw->cnt[i] > cap_cnt ? cap_cnt : pw->cnt[i];

                    score = eff_cnt + (unsigned)min_d * 4u;
                }
            }
            if (score > best_score) {
                best_score = score;
                best_c = i;
            }
        }
        if (best_c < 0) {
            break;
        }
        pw->used[best_c] = 1;
        pal_r[pal_n] = pw->cr[best_c];
        pal_g[pal_n] = pw->cg[best_c];
        pal_b[pal_n] = pw->cb[best_c];
        pal_a[pal_n] = pw->ca[best_c];
        {
            unsigned r = pal_r[pal_n], g = pal_g[pal_n], b = pal_b[pal_n], a = pal_a[pal_n];

            if (fmt_kind == 1) {
                pal16[pal_n] = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            } else if (fmt_kind == 2) {
                pal16[pal_n] = (unsigned short)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1u);
            } else {
                unsigned a4 = (a >> 4);

                if (a4 == 0) a4 = 1;
                pal16[pal_n] = (unsigned short)(((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) | a4);
            }
        }
        pal_n++;
    }
    if (pal_n == 0) {
        pal_n = 1;
    }

    /* Constroi LUT de 512 celulas -> indice da paleta mais proxima */
    {
        int start_k = (!opaque && has_zero && pal_n > 1) ? 1 : 0;

        for (i = 0; i < 512; i++) {
            int best_k = start_k, best_d = 0x7fffffff;

            if (pw->cnt[i] == 0) {
                continue;
            }
            for (k = start_k; k < pal_n; k++) {
                int d = iabs_d((int)pw->cr[i] - (int)pal_r[k]) * 3 +
                        iabs_d((int)pw->cg[i] - (int)pal_g[k]) * 4 +
                        iabs_d((int)pw->cb[i] - (int)pal_b[k]) * 2 +
                        iabs_d((int)pw->ca[i] - (int)pal_a[k]) * 4;

                if (d < best_d) {
                    best_d = d;
                    best_k = k;
                }
            }
            pw->map[i] = (unsigned char)best_k;
        }
    }

    /* Passada 2: grava indices (2 por byte em PALETTE4, par no nibble alto; 1 por byte em PALETTE8) */
    {
        unsigned char *idx_out = blob + entries * 2;

        if (bits == 8) {
            for (i = 0; i < n; i++) {
                unsigned r = p[i * 4], g = p[i * 4 + 1], b = p[i * 4 + 2], a = p[i * 4 + 3];

                if (!opaque && a < 16) {
                    idx_out[i] = 0;
                } else if (fmt_kind == 3) {
                    idx_out[i] = pw->map[((a >> 6) << 7) | ((r >> 5) << 4) | ((g >> 6) << 2) | (b >> 6)];
                } else {
                    idx_out[i] = pw->map[((r >> 5) << 6) | ((g >> 5) << 3) | (b >> 5)];
                }
            }
        } else {
            for (i = 0; i < n; i += 2) {
                unsigned idx2[2];
                int t;

                for (t = 0; t < 2; t++) {
                    unsigned r = p[(i + t) * 4], g = p[(i + t) * 4 + 1];
                    unsigned b = p[(i + t) * 4 + 2], a = p[(i + t) * 4 + 3];

                    if (!opaque && a < 16) {
                        idx2[t] = 0;
                    } else if (fmt_kind == 3) {
                        idx2[t] = pw->map[((a >> 6) << 7) | ((r >> 5) << 4) | ((g >> 6) << 2) | (b >> 6)];
                    } else {
                        idx2[t] = pw->map[((r >> 5) << 6) | ((g >> 5) << 3) | (b >> 5)];
                    }
                }
                idx_out[i >> 1] = (unsigned char)((idx2[0] << 4) | (idx2[1] & 15u));
            }
        }
    }
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, gl_fmt, w, h, 0, total_bytes, blob);
    FREE(blob);
    FREE(pw);
    zs_tex16++;
    return bits == 4 ? 4 : 8;
}

static int tex16_upload(int level, int w, int h, const unsigned char *p, int fmt_in)
{
    int n = w * h, i, fmt = fmt_in;
    unsigned short *o;

    /* gfx_tex_bpp == 0 indica 32 bpp (RGBA8888); em 16, 8 ou 4 bpp qualquer fallback fora da CLUT
     * (como faixas 2D de UI h <= 64 ou dimensao impar) sobe em 16 bpp sem desperdiçar VRAM 32 bpp. */
    if (!Z_TEX16 && gfx_tex_bpp == 0 && fmt == 0) {
        return 0;
    }
    if (fmt == 0) {
        int opaque = 1, binary = 1;
        for (i = 0; i < n; i++) {
            unsigned char a = p[i * 4 + 3];

            if (a != 255) {
                opaque = 0;
                if (a != 0) {
                    binary = 0;
                    break;
                }
            }
        }
        fmt = opaque ? 1 : (binary ? 2 : 3);
    }
    o = (unsigned short *)MALLOC((uint32)n * 2);
    if (o == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned r = p[i * 4], g = p[i * 4 + 1], b = p[i * 4 + 2], a = p[i * 4 + 3];

        if (fmt == 1) {
            o[i] = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        } else if (fmt == 2) {
            o[i] = (unsigned short)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) |
                                    (a >> 7));
        } else {
            o[i] = (unsigned short)(((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) |
                                    (a >> 4));
        }
    }
    if (fmt == 1) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, o);
    } else if (fmt == 2) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, o);
    } else {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, o);
    }
    FREE(o);
    if (level == 0) {
        zs_tex16++;
    }
    return fmt;
}

int zstrip_tex_new_mips(int w, int h, const void *rgba, int has_mips)
{
    opaque_flush();
    GLuint name = 0;
    int slot, fmt16;

    if (w <= 0 || h <= 0) {
        return -1;
    }
    /* reaproveita um índice que zstrip_tex_free devolveu */
    for (slot = 0; slot < tex_count && tex_names[slot] != 0; slot++) {
    }
    if (slot == ZTEX_MOST) {
        zlog("tex", "tabela GL cheia", ZTEX_MOST);
        return -1;
    }
    glGenTextures(1, &name);
    {
        unsigned t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
        GLint mag_f = gfx_tex_nearest ? GL_NEAREST : GL_LINEAR;
        GLint min_f;

        gl_bind_raw(name);
        fmt16 = 0;
        /* Preserva 16 bpp sem perda (ARGB4444/RGB565) nas faixas/icones 2D de UI sem mipmap (h <= 64:
         * Continue/Quit do Game Over, Pause, Score, menus AVA_* e tutoriais), mantendo skyboxes e
         * cenarios grandes (h > 64) em PALETTE4 no Modo PS1. */
        if (gfx_tex_bpp == 8 ||
            (gfx_tex_bpp == 4 && (has_mips || h > 64))) {
            fmt16 = tex_pal_upload(gfx_tex_bpp, w, h, (const unsigned char *)rgba);
        }
        /* Texturas PALETTE4/8 sobem apenas o nivel 0 (level=0): nao usar filtro *_MIPMAP_* nelas */
        if (fmt16 >= 4) {
            min_f = mag_f;
        } else if (has_mips) {
            min_f = gfx_tex_nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_NEAREST;
        } else {
            min_f = mag_f;
        }
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min_f);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag_f);
        if (!fmt16) {
            fmt16 = tex16_upload(0, w, h, (const unsigned char *)rgba, 0);
        }
        if (!fmt16) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, rgba);
        }
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
        }
    }
    tex_names[slot] = name;
    tex_fmt16[slot] = (unsigned char)fmt16;
    tex_mips[slot] = (unsigned char)((has_mips && fmt16 < 4) ? 1 : 0);
    {
        const unsigned *px = (const unsigned *)rgba;
        int n = w * h, i;

        unsigned a = 255u;

        for (i = 0; i < n; i++) {
            a = px[i] >> 24;
            if (a != 255u) {
                break;
            }
        }
        if (i == n) {
            tex_opq[slot] = 1;
        } else {
            for (; i < n; i++) {
                a = px[i] >> 24;
                if (a != 255u && a != 0u) {
                    break;
                }
            }
            tex_opq[slot] = (unsigned char)(i == n ? 2 : 0);
        }
    }
    if (slot == tex_count) {
        tex_count++;
    }
    return slot;
}

int zstrip_tex_new(int w, int h, const void *rgba)
{
    return zstrip_tex_new_mips(w, h, rgba, 0);
}

void zstrip_tex_mip_level(int index, int level, int w, int h, const void *rgba)
{
    int fmt16;

    if (index < 0 || index >= tex_count || tex_names[index] == 0 || level <= 0 || w <= 0 || h <= 0) {
        return;
    }
    if (tex_fmt16[index] >= 4) {
        return; /* PALETTE4/8 sobe apenas o nivel base */
    }
    gl_bind_raw(tex_names[index]);
    {
        unsigned t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;

        fmt16 = tex_fmt16[index];
        if (!fmt16 || !tex16_upload(level, w, h, (const unsigned char *)rgba, fmt16)) {
            glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, rgba);
        }
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
        }
    }
}

int zstrip_tex_new_raw16(int w, int h, const unsigned short *pix16, int fmt16, int opq, int has_mips)
{
    opaque_flush();
    GLuint name = 0;
    int slot;

    if (w <= 0 || h <= 0 || pix16 == 0 || fmt16 < 1 || fmt16 > 3) {
        return -1;
    }
    for (slot = 0; slot < tex_count && tex_names[slot] != 0; slot++) {
    }
    if (slot == ZTEX_MOST) {
        zlog("tex", "tabela GL cheia", ZTEX_MOST);
        return -1;
    }
    glGenTextures(1, &name);
    {
        unsigned t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;
        GLint mag_f = gfx_tex_nearest ? GL_NEAREST : GL_LINEAR;
        GLint min_f = has_mips ? (gfx_tex_nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_NEAREST) : mag_f;

        gl_bind_raw(name);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min_f);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag_f);
        if (fmt16 == 1) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pix16);
        } else if (fmt16 == 2) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, pix16);
        } else {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, pix16);
        }
        zs_tex16++;
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
        }
    }
    tex_names[slot] = name;
    tex_fmt16[slot] = (unsigned char)fmt16;
    tex_mips[slot] = (unsigned char)(has_mips ? 1 : 0);
    tex_opq[slot] = (unsigned char)opq;
    if (slot == tex_count) {
        tex_count++;
    }
    return slot;
}

void zstrip_tex_mip_raw16(int index, int level, int w, int h, const unsigned short *pix16)
{
    int fmt16;

    if (index < 0 || index >= tex_count || tex_names[index] == 0 || level <= 0 || w <= 0 || h <= 0 || pix16 == 0) {
        return;
    }
    fmt16 = tex_fmt16[index];
    if (fmt16 < 1 || fmt16 > 3) {
        return;
    }
    gl_bind_raw(tex_names[index]);
    {
        unsigned t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;

        if (fmt16 == 1) {
            glTexImage2D(GL_TEXTURE_2D, level, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pix16);
        } else if (fmt16 == 2) {
            glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, pix16);
        } else {
            glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, pix16);
        }
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
        }
    }
}

/* a textura index nao tem texel com alfa: um material com USE_ALPHA e mistura alfa/1-alfa
 * que a usa sai opaco (o jogo liga USE_ALPHA em quase tudo) */
int zstrip_tex_opaque(int index)
{
    return index >= 0 && index < tex_count && index != movie_index ? tex_opq[index] : 0;
}

/* recorte (textura com alfa so 0 e 255): mistura alfa/1-alfa com z gravado e sem os texels
 * transparentes (teste de alfa > 0): nao depende da ordem, entao nao precisa da lista dos
 * translucidos */
void zstrip_cutout(int on)
{
    int want = (on == 2) ? 2 : (on ? 1 : 0);

    if (want == sh_cut) {
        return;
    }
    opaque_flush();
    if (want == 2) {
        /* Fast-Alpha (estilo bit STP de 1 bit do PS1): sem GL_BLEND e corte em alfa > 0.5 */
        gl_blend(0);
        gl_dmask(1);
        glEnable(GL_ALPHA_TEST);
        glAlphaFuncx(GL_GREATER, 1 << 15);
        sh_cut = 2;
    } else if (want) {
        gl_blend(1);
        gl_dmask(1);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_ALPHA_TEST);
        glAlphaFuncx(GL_GREATER, 0);
        sh_cut = 1;
    } else if (sh_cut) {
        glDisable(GL_ALPHA_TEST);
        gl_blend(st_blend);
        glBlendFunc(st_src, st_dst);
        sh_cut = 0;
    }
}

/* devolve a textura GL de index (kmFreeTexture): o Ninja libera as texturas
 * de uma fase ao trocar de fase; sem isto a tabela enchia nos menus e as
 * texturas da fase seguinte ficavam sem superfície (cinza) */
void zstrip_tex_free(int index)
{
    opaque_flush();
    if (index >= 0 && index < tex_count && index != movie_index &&
        tex_names[index] != 0) {
        if (tex_current == tex_names[index]) {
            tex_current = 0;
        }
        wrap_cache[tex_names[index] & 2047u] = 0;
        glDeleteTextures(1, &tex_names[index]);
        sh_bound = 0xffffffffu;
        tex_names[index] = 0;
    }
}

void zstrip_tex_select(int index)
{
    tex_current = (index >= 0 && index < tex_count) ? tex_names[index] : 0;
}

/* textura dos filmes (zmovie.c): 512x512 RGB565 para suportar 320x448 inteiros (step=1) */

int zstrip_movie_upload(const unsigned short *rgb565, int w, int h)
{
    opaque_flush();
    if (movie_index < 0) {
        GLuint name = 0;
        int slot;

        for (slot = 0; slot < tex_count && tex_names[slot] != 0; slot++) {
        }
        if (slot >= ZTEX_MOST) {
            return -1;
        }
        glGenTextures(1, &name);
        gl_bind_raw(name);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 512, 512, 0, GL_RGB,
                     GL_UNSIGNED_SHORT_5_6_5, 0);
        tex_names[slot] = name;
        tex_opq[slot] = 1;
        tex_fmt16[slot] = 1;
        if (slot == tex_count) {
            tex_count++;
        }
        movie_index = slot;
    }
    gl_bind_raw(tex_names[movie_index]);
    {
        unsigned t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : 0u;

        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGB,
                        GL_UNSIGNED_SHORT_5_6_5, rgb565);
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.gpu_tex_ms += zprof_clock_ms() - t0;
        }
    }
    return movie_index;
}

void zstrip_movie_free(void)
{
    opaque_flush();
    if (movie_index >= 0 && movie_index < tex_count && tex_names[movie_index] != 0) {
        if (tex_current == tex_names[movie_index]) {
            tex_current = 0;
        }
        wrap_cache[tex_names[movie_index] & 2047u] = 0;
        glDeleteTextures(1, &tex_names[movie_index]);
        sh_bound = 0xffffffffu;
        tex_names[movie_index] = 0;
        tex_opq[movie_index] = 0;
        tex_fmt16[movie_index] = 0;
    }
    movie_index = -1;
}

static GLuint hud_tex_name;

unsigned zstrip_tex_live_count(void)
{
    int i;
    unsigned live = 0;

    for (i = 0; i < tex_count; i++) {
        if (tex_names[i] != 0) {
            live++;
        }
    }
    return live;
}

void zstrip_peek_tex_window(unsigned *binds, unsigned *distinct)
{
    *binds = zs_texbinds;
    *distinct = zs_texdistinct;
}

unsigned zstrip_hud_tex_current(void)
{
    return (unsigned)hud_tex_name;
}

unsigned zstrip_hud_tex_create(const unsigned char *rgba, int w, int h)
{
    if (hud_tex_name == 0) {
        glGenTextures(1, &hud_tex_name);
    }
    if (hud_tex_name == 0) {
        return 0;
    }
    gl_bind_raw(hud_tex_name);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return (unsigned)hud_tex_name;
}

void zstrip_hud_tex_sub48x32(const unsigned char *rgba48x32)
{
    if (hud_tex_name == 0 || rgba48x32 == 0) {
        return;
    }
    gl_bind_raw(hud_tex_name);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 32, 48, 32, GL_RGBA, GL_UNSIGNED_BYTE, rgba48x32);
}

void zstrip_hud_submit(unsigned tex, const int *xy_fixed, const short *uv_s16,
                       const unsigned char *rgba, int nverts)
{
    if (tex == 0 || nverts <= 0) {
        return;
    }
    if (user_clip_on) {
        glDisable(GL_SCISSOR_TEST);
        user_clip_on = 0;
    }
    mode_screen();
    gl_mm(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    gl_mm(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    gl_mm(GL_TEXTURE);
    glLoadIdentity();
    glScalex(512, 1024, 1 << 16); /* atlas 128x64 com UV inteiro em GL_SHORT */
    glDisable(GL_DEPTH_TEST);
    gl_dmask(0);
    if (sh_cut) {
        glDisable(GL_ALPHA_TEST);
        sh_cut = 0;
    }
    gl_blend(1);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl_tex2d(1);
    gl_bind_raw((GLuint)tex);
    if (sh_vbo_bound != 0 && vbo_ready && pfn_glBindBuffer != 0) {
        pfn_glBindBuffer(ZGL_ARRAY_BUFFER, 0);
        sh_vbo_bound = 0;
    }
    glVertexPointer(2, GL_FIXED, 0, xy_fixed);
    glTexCoordPointer(2, GL_SHORT, 0, uv_s16);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, rgba);
    glDrawArrays(GL_TRIANGLES, 0, nverts);
    sh_av = 0;
    sh_at = 0;
    sh_ac = 0;
    gl_mm(GL_TEXTURE);
    glLoadIdentity();
    gl_mm(GL_PROJECTION);
    glPopMatrix();
    gl_mm(GL_MODELVIEW);
    glPopMatrix();
    glBlendFunc(st_src, st_dst);
    gl_dmask(1);
    glEnable(GL_DEPTH_TEST);
}

void zstrip_tex_release_all(void)
{
    opaque_flush();
    zstrip_scache_vbo_reset();
    movie_index = -1;
    if (hud_tex_name != 0) {
        glDeleteTextures(1, &hud_tex_name);
        hud_tex_name = 0;
    }
    if (sub3d_tex != 0) {
        glDeleteTextures(1, &sub3d_tex);
        sub3d_tex = 0;
    }
    if (tex_count > 0) {
        int i;

        for (i = 0; i < 2048; i++) {
            wrap_cache[i] = 0;
        }
        glDeleteTextures(tex_count, tex_names);
        sh_bound = 0xffffffffu;
        /* os nomes apagados nao ficam na tabela: um indice velho nao pode apontar para a
         * textura de outro quadro depois que tex_count volta a subir */
        for (i = 0; i < tex_count; i++) {
            tex_names[i] = 0;
            tex_opq[i] = 0;
            tex_fmt16[i] = 0;
            tex_mips[i] = 0;
        }
    }
    tex_count = 0;
    tex_current = 0;
    gfx_loaded_bpp = gfx_tex_bpp ? gfx_tex_bpp : (Z_TEX16 ? 16 : 32);
    {
        extern void zlive_scache_clear(void) __attribute__((weak));
        if (zlive_scache_clear != 0) {
            zlive_scache_clear();
        }
    }
}

void zstrip_no_texture(void)
{
    if (st_textured) {
        opaque_flush();
        st_textured = 0;
    }
    gl_tex2d(0);
}

/* brew_egl.c avisa o lado GL do tamanho real do painel; aqui só o viewport
 * importa. (O nome vem do contrato do sa1hello.) */
void Sa1Hello_Resize(int w, int h)
{
    static int probed;

    if (w > 0 && h > 0) {
        vp_w = w;
        vp_h = h;
        glViewport(0, 0, w, h);
    }
    if (!probed) { /* uma vez: o que o driver (zeebx ou Adreno) expoe */
        const unsigned char *e = glGetString(GL_EXTENSIONS);
        static char piece[72];
        int n = 0;

        probed = 1;
        if (e != 0) {
            for (;; e++) {
                if (*e == ' ' || *e == 0) {
                    if (n > 0) {
                        piece[n] = 0;
                        zlog("tgl", piece, 0);
                        n = 0;
                    }
                    if (*e == 0) {
                        break;
                    }
                } else if (n < (int)sizeof piece - 1) {
                    piece[n++] = (char)*e;
                }
            }
        }
    }
}

/* --- cena de teste ------------------------------------------------------- */

#define CHECKER 64
#define CHECKER_BYTES (CHECKER * CHECKER * 4)

static GLuint texture;

struct zscene_scratch {
    unsigned char prs[64 * 1024];
    unsigned char prs_out[96 * 1024];
    unsigned char tex_rgba[256 * 256 * 4];
    unsigned char texels[CHECKER_BYTES];
};

static void texture_make(void)
{
    struct zscene_scratch *sc = (struct zscene_scratch *)MALLOC(sizeof *sc);
    unsigned int zasset_prs_len;
    int x;
    int y;

    if (sc == 0) {
        return;
    }
    {
        int n = zgdfs_read_file(PRS_FILE, sc->prs, (int)sizeof sc->prs);

        zasset_prs_len = n > 0 ? (unsigned int)n : 0;
    }

    for (y = 0; y < CHECKER; y++) {
        for (x = 0; x < CHECKER; x++) {
            int on = ((x >> 4) ^ (y >> 4)) & 1;
            int at = ((y * CHECKER) + x) * 4;

            sc->texels[at + 0] = on ? 240 : 48;
            sc->texels[at + 1] = on ? 240 : 48;
            sc->texels[at + 2] = on ? 120 : 24;
            sc->texels[at + 3] = 255;
        }
    }
    glGenTextures(1, &texture);
    gl_bind_raw(texture);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameterx(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    /* PRS -> PVM -> PVRT: a cadeia completa dos assets do jogo */
    if (zasset_prs_len != 0) {
        int unpacked = prs_unpack(sc->prs, (int)zasset_prs_len, sc->prs_out,
                                  (int)sizeof sc->prs_out);

        if (unpacked > 0 &&
            zninja_load_scene_pvm(sc->prs_out, unpacked) > 0) {
            /* o checker fica como textura de fallback (índice -1) */
            gl_bind_raw(texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, CHECKER, CHECKER, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, sc->texels);
            FREE(sc);
            return;
        }
    }

    /* textura PVRT avulsa, quando o build a embutiu */
    {
        PvrTexture pvr[1];
        int count = zasset_pvr_len != 0
                        ? pvr_scan(zasset_pvr, (int)zasset_pvr_len, pvr, 1)
                        : 0;
        int bytes = 0;

        if (count > 0) {
            bytes = pvr_decode_rgba8888(
                &pvr[0], zasset_pvr + pvr[0].data_offset,
                (int)zasset_pvr_len - (int)pvr[0].data_offset, sc->tex_rgba,
                (int)sizeof sc->tex_rgba);
        }
        if (bytes > 0) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)pvr[0].width,
                         (GLsizei)pvr[0].height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         sc->tex_rgba);
            FREE(sc);
            return;
        }
    }

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, CHECKER, CHECKER, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, sc->texels);
    FREE(sc);
}

/* estado GL comum ao applet e ao jogo */
void zscene_gl_init(void)
{
    gl_shadow_reset();
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    /* x para a direita, y para baixo, como o jogo entrega. */
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_TRUE);
    glClearDepthx(0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glTexEnvx(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
}

/* cena de teste do applet: textura procedural, cubo, sprites e áudio */
void zscene_init(void)
{
    texture_make();
    zscene_gl_init();
    zcube_init();
    zsprite_init();
    zaudio_init();
}

/* começo de um quadro do jogo: fundo preto. Profundidade: o jogo manda z =
 * 1/w (maior é mais perto). Na projeção 2D (glOrtho com perto -1 e longe 1) a
 * profundidade da janela é (1 - z) / 2: maior 1/w dá menor profundidade, então
 * o teste é LEQUAL com clear em 1. */

/* o plano de fundo do quadro, antes de qualquer geometria: c0 no canto superior
 * esquerdo, c1 no superior direito, c2 no inferior esquerdo; o inferior direito
 * e a soma dos dois menos o superior esquerdo, como o Scene::back_plane do PC */
static void draw_back_plane(unsigned c0, unsigned c1, unsigned c2)
{
    static const GLfixed qxyz[12] = {
        0, 0, 0,
        640 << 16, 0, 0,
        0, 480 << 16, 0,
        640 << 16, 480 << 16, 0,
    };
    GLubyte col[16];
    unsigned corner = 0;
    int shift;
    int i;

    for (shift = 0; shift < 24; shift += 8) {
        int left = (int)((c0 >> shift) & 255u);
        int right = (int)((c1 >> shift) & 255u);
        int below = (int)((c2 >> shift) & 255u);
        int sum = right + below - left;

        if (sum < 0) {
            sum = 0;
        } else if (sum > 255) {
            sum = 255;
        }
        corner |= (unsigned)sum << shift;
    }
    {
        const unsigned cs[4] = {c0, c1, c2, corner};

        for (i = 0; i < 4; i++) {
            col[i * 4 + 0] = (GLubyte)((cs[i] >> 16) & 255u);
            col[i * 4 + 1] = (GLubyte)((cs[i] >> 8) & 255u);
            col[i * 4 + 2] = (GLubyte)(cs[i] & 255u);
            col[i * 4 + 3] = 255;
        }
    }
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FIXED, 0, qxyz);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, col);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void zscene_game_frame(void)
{
    if (zdraw_config_once) {
        zdraw_config_once(); /* drawdist.cfg */
    }
    if (sub3d_in_vp) {
        sub3d_in_vp = 0;
        glViewport(0, 0, vp_w, vp_h);
    }
    sub3d_w = 0;
    sub3d_h = 0;
    if (sub3d_cfg_pct != 0) {
        static const int auto_pcts[4] = {100, 75, 62, 50};
        int pct = sub3d_cfg_pct < 0 ? auto_pcts[sub3d_tier] : sub3d_cfg_pct;

        if (pct > 0 && pct < 100) {
            int w = ((640 * pct) / 100) & ~1;
            int h = ((480 * pct) / 100) & ~1;

            if (w > 512) w = 512;
            if (h > 480) h = 480;
            if (w >= 64 && h >= 48 && (w < vp_w || h < vp_h)) {
                sub3d_w = w;
                sub3d_h = h;
            }
        }
    }
    if (sub3d_dither_off) {
        glDisable(GL_DITHER);
    }
    screen_depth_test = 0;
    screen_exempt = 0;
    sprite_3d = 0;
    if (user_clip_on) {
        glDisable(GL_SCISSOR_TEST);
        user_clip_on = 0;
    }
    gl_shadow_reset();
    glClearDepthx(1 << 16);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (zback_col[0] != 0 || zback_col[1] != 0 || zback_col[2] != 0) {
        if (zback_col[0] == zback_col[1] && zback_col[0] == zback_col[2]) {
            glClearColor((float)((zback_col[0] >> 16) & 255u) / 255.0f,
                         (float)((zback_col[0] >> 8) & 255u) / 255.0f,
                         (float)(zback_col[0] & 255u) / 255.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
        } else {
            draw_back_plane(zback_col[0], zback_col[1], zback_col[2]);
            gl_shadow_reset();
        }
    }
    glDepthFunc(GL_LEQUAL);
}

void zscene_frame(uint32_t tick)
{
    if (zdraw_config_once) {
        zdraw_config_once();
    }
    screen_depth_test = 0;
    screen_exempt = 0;
    sprite_3d = 0;
    if (user_clip_on) {
        glDisable(GL_SCISSOR_TEST);
        user_clip_on = 0;
    }
    gl_shadow_reset();
    /* passe 3D: depth padrão (menor = mais perto), clear em 1 */
    glClearDepthx(1 << 16);
    glClearColor(0.06f, 0.06f, 0.18f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    /* passe 2D: convenção do PVR (maior 1/z = mais perto, clear 0) */
    glClearDepthx(0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDepthFunc(GL_GEQUAL);
    glDisable(GL_CULL_FACE);
    /* o 2D do Zeebo ordena por ordem de desenho: sem depth test. O passe 3D
     * (cubo) liga o seu com clear próprio. */
    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthox(0, 640 << 16, 480 << 16, 0, SCREEN_NEAR, SCREEN_FAR);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);

    /* os quads texturizados vêm do njDrawTexture real (zninja.c) */
    zninja_frame(tick);

    /* e a banda usa o sink direto, sem Ninja: os dois caminhos convivem */
    zstrip_use_texture();
    zstrip_blend(1);
    zstrip_begin();
    zstrip_vertex(0.0f, 430.0f, 0.90f, 0.0f, 0.0f, 0x6000ff80u);
    zstrip_vertex(640.0f, 430.0f, 0.90f, 4.0f, 0.0f, 0x6000ff80u);
    zstrip_vertex(0.0f, 480.0f, 0.90f, 0.0f, 0.5f, 0x6000ff80u);
    zstrip_vertex(640.0f, 480.0f, 0.90f, 4.0f, 0.5f, 0x6000ff80u);
    zstrip_end();

    zaudio_frame(tick);
    zsprite_frame(tick);

    /* fim do passe 2D: a lista translúcida dele sai antes do 3D */
    zstrip_flush();
    /* passe 3D por cima, com depth próprio (clear 1, menor = mais perto) */
    glClearDepthx(1 << 16);
    glClear(GL_DEPTH_BUFFER_BIT);
    zcube_frame(tick);
}
