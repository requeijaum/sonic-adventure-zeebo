/* Sink GLES1 dos draws de tela do SA1.
 *
 * Substitui engine/dc/sa1/strip.h: em vez de escrever vértices na store
 * queue do PowerVR, acumula um strip e o desenha com glDrawArrays. A
 * convenção é a mesma que o jogo entrega a sa1_send_vertex:
 *
 *   x, y  pixels de tela (0..640, 0..480)
 *   z     1/profundidade (maior é mais perto), como o PVR recebe
 *   u, v  textura normalizada
 *   argb  0xAARRGGBB
 *
 * Um strip é begin -> N vértices -> end. A ordem dos vértices é a de
 * GL_TRIANGLE_STRIP, igual à que o jogo manda. */
#ifndef SA1Z_ZSTRIP_H
#define SA1Z_ZSTRIP_H

#include <stdint.h>

void zstrip_begin(void);
void zstrip_vertex(float x, float y, float z, float u, float v,
                   uint32_t argb);
void zstrip_end(void);

/* modelos com vértices em espaço de objeto (o GL transforma): ver zstrip.c */
void zstrip_model_begin(const int *proj, const int *model);
void zstrip_model_vertex(const int *xyz, int u, int v,
                         uint32_t argb, int first);
void zstrip_model_append_span(const int *xyz, const uint32_t *uv32,
                              const uint32_t *rgba32, int n);
void zstrip_model_flush(void);
int zstrip_model_has_pending(void);
int zstrip_model_is_deferred(void);
void zstrip_scache_vbo_reset(void);
void zstrip_scache_vbo_upload(const void *arena_base, unsigned int off, unsigned int bytes, unsigned int cap);
void zstrip_model_draw_vbo(unsigned int off_xyz, unsigned int off_uv, unsigned int off_rgba,
                           const int *xyz_ptr, const uint32_t *uv_ptr, const uint32_t *rgba_ptr, int n);
/* fim do quadro: desenha a lista translúcida ordenada */
void zstrip_flush(void);
void zstrip_frame_drop(void); /* quadro nao apresentado: descarta os translucidos sem desenhar */
/* A seleção de personagem mistura preview 3D e roda 2D no mesmo depth buffer. */
void zstrip_screen_depth(int on);
void zstrip_screen_depth_exempt(int on); /* quads seguintes nunca testam o Z do cenario */
void zstrip_sprite_3d(int on);
int zstrip_is_sprite_3d(void);
void zstrip_discard_frame(void); /* billboards/planos 3D: z=1/vz mapeado ao depth 3D com GL_LEQUAL */
void zstrip_user_clip(int inside, int x0, int y0, int x1, int y1); /* njUserClipping / kmSetUserClipping -> glScissor */
int zstrip_copy_fb_to_tex(int index, int w, int h); /* kmRenderTexture -> glCopyTexImage2D */

/* estado por strip, como o njDraw.c do decomp escolhe ao abrir */
void zstrip_blend(int on);
void zstrip_blend_mode(int km_src, int km_dst);
void zstrip_blend_pvr(int src, int dst);
void zstrip_use_texture(void);
void zstrip_use_texture_wrap(int mode_u, int mode_v);
void zstrip_tex_wrap(int mode_u, int mode_v); /* 0=repeat, 1=clamp_to_edge, 2=mirrored_repeat */
void zstrip_no_texture(void);

/* texturas do jogo: zstrip_tex_new devolve o índice global (ou -1);
 * zstrip_tex_select(-1) volta à textura de teste */
int zstrip_tex_new(int w, int h, const void *rgba);
int zstrip_tex_new_mips(int w, int h, const void *rgba, int has_mips);
void zstrip_tex_mip_level(int index, int level, int w, int h, const void *rgba);
int zstrip_tex_new_raw16(int w, int h, const unsigned short *pix16, int fmt16, int opq, int has_mips);
void zstrip_tex_mip_raw16(int index, int level, int w, int h, const unsigned short *pix16);
void zstrip_tex_select(int index);
void zstrip_tex_free(int index);
void zstrip_tex_release_all(void);
/* filmes: sobe um quadro RGB565 (w <= 512, h <= 512); devolve o índice */
int zstrip_movie_upload(const unsigned short *rgb565, int w, int h);
void zstrip_movie_free(void);

/* carrega o PVM da cena no texlist do Ninja (nj_sprite.c); devolve o
 * número de texturas */
int zninja_load_scene_pvm(unsigned char *pvm, int len);
int zninja_scene_tex_count(void);

/* cena de teste: textura procedural + estado GLES1; os dois quads vêm do
 * njDrawTexture real (zninja.c) */
void zscene_init(void);
void zscene_gl_init(void);
void zscene_game_frame(void);
/* cor de fundo do quadro vinda de kmSetBackGroundPlane (ARGB, azul no byte baixo):
 * tres cantos como o njSetBackColor do original (cima-esq, cima-dir, baixo-esq) */
void zstrip_set_back_colors(unsigned c0, unsigned c1, unsigned c2);
void zscene_frame(uint32_t tick);
void zninja_frame(uint32_t tick);

/* cubo 3D com T&L de hardware, matriz vinda da pilha do Ninja */
void zcube_init(void);
void zsprite_init(void);
void zaudio_init(void);
struct _IShell;
void zaudio_start(struct _IShell *shell);
void zaudio_stop(void);
void zaudio_shutdown(void);
void zaudio_set_shell(struct _IShell *shell);
void zaudio_play_file(const char *name);
void zaudio_report(void);
/* zinst.c: desempenho, modo do jogo e texturas (relatorios na janela de 2 s) */
void zinst_frame(void);
void zinst_perf_report(unsigned game, unsigned gl, unsigned swap, unsigned window);
void zinst_mode(int mode, unsigned frames, int movie_request_now);
void zinst_scene(int stage, int act, int character, int demo, int ev_active, unsigned frames);
void zinst_note_event_ovl(int ev_id);
void zinst_note_voice(int flid);
void zinst_note_voice_end(void);
void zinst_ovl_add(unsigned raw_bytes, unsigned ms, int has_code, int err);
void zinst_ovl_report(void);
void zinst_tex_upload(int ok, unsigned type, int w, int h, int index, unsigned ms, int reload);
void zinst_tex_free(int index);
void zinst_tex_part(void);
void zinst_tex_report(void);
void zinst_prs_report(void);
void zfog_report(void);
int zstrip_tex_opaque(int index); /* 0 translucida, 1 opaca, 2 recorte */
void zstrip_cutout(int on);
void zstrip_defer(int on, float key); /* meshsets translucidos da via GL: adiados com a chave 1/z */
void zstrip_note_alpha(int why);
void zhid_report(void);
int zaudio_play_movie(const char *name);
/* um ADX em memória (o áudio de um filme), até seconds segundos */
void zaudio_play_adx(const unsigned char *adx, int len, int seconds);
void zaudio_frame(uint32_t tick);
/* arquivos pelo BREW IFileMgr (substitui o GDFS) */
int zfile_open(struct _IShell *shell);
void zfile_close(void);
int zfile_is_loose(const char *path);
/* caminho a passar ao IMedia se o arquivo é solto (no app ou no cartão SD) */
int zfile_loose_path(const char *path, char *out, int cap);
int zfile_size(const char *path);
int zfile_read(const char *path, void *dst, int cap);
int zfile_write(const char *path, const void *src, int len);
int zfile_append(const char *path, const void *src, int len);
int zfile_mkdir(const char *path);
int zfile_remove(const char *path);
void zcache_sync_code(void *addr, unsigned int size);
unsigned zcache_sync_count(void);
int zcache_hw_status(void);
int zgdfs_read_file(const char *name, void *dst, int cap);
void *zfile_handle_open(const char *path);
void zfile_handle_close(void *h);
int zfile_handle_read(void *h, void *dst, int len);
int zfile_handle_seek(void *h, int offset);
/* diagnostico do teste fisico (fs:/card0/sa1_diag.log; fallback udata/) */
void zdiag_ev(const char *tag, const char *name, int a, int b, int c, int d);
void zdiag_probe(void);
void zdiag_tick(unsigned now_ms);
void zdiag_close(void);
void zdiag_mp3(const char *kind, const char *name, const char *path, int mode, int code, int ms);
void zdiag_mp3_done(const char *name, const char *path, int mode, int ms);
void zdiag_mp3_err(const char *kind, const char *name, int cmd, int status);
int zdc_selftest(void);
void zsys_frame(void);
int zsys_pad_x(void);
int zsys_pad_y(void);
int zsys_timer_ok(void);
void zsprite_frame(uint32_t tick);
void zcube_frame(uint32_t tick);

/* Perfil em tela (zhud.c) e telemetria detalhada CPU/GPU (ligado por prof.cfg, * / # ou L+R+Baixo):
 * quando zprof_mode == 0 (padrao), nenhum relogio ou GL extra roda (hash_ref permanece IGUAL). */
extern int zprof_mode; /* 0=desligado, 1=completo, 2=compacto */
struct zprof_snap {
    unsigned cpu_game_ms;
    unsigned cpu_step_ms;
    unsigned cpu_draw_ms;
    unsigned cpu_zlive_ms;
    unsigned cpu_sort_ms;
    unsigned cpu_io_ms;
    unsigned cpu_audio_ms;
    unsigned cpu_fmv_ms;
    unsigned gpu_opq3d_ms;
    unsigned gpu_opq2d_ms;
    unsigned gpu_trn_ms;
    unsigned gpu_tex_ms;
    unsigned gpu_swap_ms;
    unsigned draws_3d, draws_2d, draws_trn;
    unsigned verts_3d, verts_2d, verts_trn;
    unsigned tstrips_cnt;
};
extern struct zprof_snap zp_acc;
unsigned zprof_clock_ms(void);
void zprof_ovl_set_code(const void *base, unsigned size, const char *low_name);
void zprof_task_begin(void *fn, int is_draw);
void zprof_task_end(int is_draw);
void zhud_init(void);
void zhud_toggle(void);
void zhud_note_frame(unsigned work_ms, unsigned cpu_ms, unsigned gpu_sub_ms, unsigned swap_ms);
void zhud_draw(unsigned now_ms, unsigned free_kb, unsigned min_free_kb, unsigned total_kb);
unsigned zstrip_hud_tex_create(const unsigned char *rgba, int w, int h);
unsigned zstrip_hud_tex_current(void);
void zstrip_hud_tex_sub48x32(const unsigned char *rgba48x32);
void zstrip_hud_submit(unsigned tex, const int *xy_fixed, const short *uv_s16,
                       const unsigned char *rgba, int nverts);
unsigned zstrip_tex_live_count(void);
void zstrip_peek_tex_window(unsigned *binds, unsigned *distinct);
void zstrip_viewport_size(int *w, int *h);
void zstrip_render3d_size(int *w3d, int *h3d, int *is_auto);
void zstrip_note_work_ms(unsigned work_ms);
void zstrip_gfx_init(void);
int zstrip_gfx_cfg_was_valid(void);
int zstrip_gfx_boot_drawdist(void);
int zstrip_gfx_boot_prof(void);
int zstrip_tex_filter_nearest(void);
int zstrip_fast_alpha(void);
int zstrip_tex_bpp_mode(void);
int zstrip_wobble_mode(void);
int zstrip_weld_enabled(void);
int zstrip_anim_mode(void);
int zstrip_vmu_mode(void);
int zstrip_freecam_mode(void);
int zstrip_wide_mode(void);
int zstrip_lantern_mode(void);
int zstrip_fps60_mode(void);
int zstrip_dlc_mode(void);
int zstrip_supersonic_mode(void);
int zstrip_lang_mode(void);
int zstrip_loaded_bpp(void);
const char *zloc_translate(const char *text);
int zloc_utf8_width(int code, const unsigned char *font_widths);
const unsigned char *zloc_utf8_glyph(int code, const unsigned char *font_ascii_bytes,
                                     const unsigned char *font_widths);

struct zgfx_cfg {
    int res3d;     /* 100, 75, 62, 50, 37, 25 ou -1 (auto) */
    int upscale;   /* 0 = linear, 1 = nearest */
    int dynres;    /* 100, 75, 50 (EGL surface_scale) */
    int drawdist;  /* 10..100 (%) */
    int filter;    /* 0 = linear, 1 = nearest */
    int bpp;       /* 32, 16, 8, 4 */
    int fastalpha; /* 0 = blend, 1 = 1-bit PS1 */
    int dither;    /* 1 = ligado, 0 = desligado */
    int wobble;    /* 0 = desligado, 1 = suave, 2 = forte */
    int weld;      /* 1 = solda membros ativa (padrao), 0 = rigido PS1/Saturn */
    int anim;      /* 0 = Q16+spline, 1 = linear Q16, 2 = passos PS1 (t=0) */
    int lantern;   /* 0 = Lambert leve (padrao), 1 = Lantern Engine paletas DC (PL_*.bin) */
    int wide;      /* 0 = 4:3 padrao, 1 = 16:9 anamorfico */
    int fps60;     /* 0 = 30 FPS padrao DC, 1 = 60 FPS dinamico (split-frame TOGGLE_FAST) */
    int dlc;       /* 0 = cartao VMU, 1..8 = DLCs Bucanero 1999 (509/505/511/510/501/504/506/508) */
    int supersonic;/* 0 = desligado, 1 = 50 aneis + B no ar (padrao QoL), 2 = sempre ativo */
    int lang;      /* 1 = Portugues BR (padrao QoL), 0 = Japones original, 2 = EN, 3 = ES */
    int voice;     /* 0 = Japones original, 1 = Vozes EN (e, com textures=auto e lang=jp, texturas US) */
    int tex;       /* pacote de texturas: 0 = auto (segue o idioma), 1 = JP original, 2 = US (EN), 3 = PT-BR */
    int vmu;       /* 0 = off, 1 = LCD classico 2x, 2 = backlit verde 2x, 3 = grande 3x */
    int freecam;   /* 1 = on normal (padrao), 2 = on invertido, 0 = off */
    int prof;      /* 0 = off, 1 = painel, 2 = barra, 3 = painel + log */
    int feat[8];   /* T26: footprints, partner_ai, flora_fauna, weather, crowds, mirrors_water, shadows, fx_glare */
    int debug_spawn;/* 1 = herda spawn da fase ao escolher boneco fora da campanha no Debug Stage Select; 0 = (0,0,0) DC */
};

int zstrip_voice_mode(void);
int zstrip_tex_pack(void); /* pacote efetivo: ZTEX_JP / ZTEX_EN / ZTEX_PT (ztexpack.h) */
int zstrip_debug_spawn_mode(void);
int zstrip_feat_raw(int id);
void zstrip_gfx_get(struct zgfx_cfg *out);
void zstrip_gfx_apply(const struct zgfx_cfg *cfg);
void zhud_set_prof_cfg(int mode);
int zhud_get_prof_cfg(void);
void zvmu_pip_draw(void);
const unsigned char *zvmu_lcd_peek(unsigned *out_seq) __attribute__((weak));
void zsys_right_stick(int *rx, int *ry);
int zmenu_is_open(void);
int zmenu_wants_draw(void);
void zmenu_toggle(void);
void zmenu_input(unsigned raw_press, unsigned raw_on, int lx, int ly);
void zmenu_draw(unsigned now_ms);
void zaudio_bgm_heartbeat(void);

#endif /* SA1Z_ZSTRIP_H */
