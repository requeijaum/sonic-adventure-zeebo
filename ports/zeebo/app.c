/* app.c — applet de bring-up do port Zeebo (Z0).
 *
 * Ciclo de vida igual ao sa1hello/conftest da Zeebo SDK:
 * AEEClsCreateInstance -> AEEApplet_New -> EVT_APP_START; timer de 35 fps.
 * Aqui só há EGL + o sink GLES1 de teste (zstrip/zscene). O jogo ainda não
 * entra: o objetivo é provar o caminho ARM .mod -> IGLES11 -> zeebx com a
 * convenção de vértice do SA1. */

#include "AEEStdLib.h"
#include "AEEAppGen.h"
#include "sa1z.bid"
#include "platform/brew_egl.h"
#include "zstrip.h"
#include "zthreads.h"
void syTmrInit(void);
void pdInitPeripheral(int logic, void *recvbuf, void *sendbuf);
void zsys_key(int down, unsigned short key);
#include "zhid.h"

/* o jogo (game.mk) define main; sem ele (applet puro) o símbolo é nulo */
extern void main(void) __attribute__((weak));
#define ZGAME_PRESENT (main != 0)
/* tabelas de dados do asm do SH-4 em C (asm.c): preencher antes de qualquer chamada */
extern void native_asm_init(void) __attribute__((weak));
extern int zdraw_pct __attribute__((weak));
extern unsigned zdraw_land_sum __attribute__((weak));
extern unsigned zdraw_land_n __attribute__((weak));
void zlog(const char *what, const char *name, int value);

#define SA1Z_FPS      60
#define SA1Z_MS_FRAME (1000 / SA1Z_FPS)
/* O timer do BREW so aceita ms inteiros, e 1000/60 truncado da 16: sessenta tiques somavam
 * 960 ms, nao 1000, e o passo do jogo andava ~4% adiantado em relacao ao relogio. A fracao vai
 * num acumulador e vira um ms extra a cada 1,5 tique (16,17,17,16,...), media exata 16,667.
 * p_frame_ms e calculado UMA vez por tique: as duas funcoes de espera o consultam. */
static uint32 p_frame_ms = SA1Z_MS_FRAME;
static uint32 p_frame_frac;
static uint32 p_frame_sum; /* soma dos periodos pedidos, para conferir a media por janela */
static uint32 p_ticks;

static uint32 sa1z_frame_ms(void)
{
    uint32 ms = 1000 / SA1Z_FPS;

    p_frame_frac += 1000 % SA1Z_FPS;
    if (p_frame_frac >= SA1Z_FPS) {
        p_frame_frac -= SA1Z_FPS;
        ms++;
    }
    return ms;
}

typedef struct _TSa1Z {
    AEEApplet a;
    IDisplay *tela;
    TSa1Egl egl;
    boolean tem_gl;
    boolean rodando;
    uint32_t tick;
} TSa1Z;

static boolean sa1z_HandleEvent(IApplet *pi, AEEEvent eCode, uint16 wParam,
                                uint32 dwParam);
static void sa1z_Timer(IApplet *pi);

static void sa1z_Parar(TSa1Z *me)
{
    me->rodando = FALSE;
    zaudio_shutdown();
    zhid_close();
    zdiag_close();
    zfile_close();
    ISHELL_CancelTimer(me->a.m_pIShell, NULL, (void *)me);
    if (me->tem_gl) {
        zstrip_tex_release_all();
        sa1_egl_encerrar(&me->egl);
        me->tem_gl = FALSE;
    }
}

static void sa1z_Iniciar(TSa1Z *me)
{
    if (me->rodando) {
        return;
    }
    zdiag_ev("init", "zfile_open", 0, 0, 0, 0);
    zfile_open(me->a.m_pIShell);
    zdiag_ev("init", "zdiag_probe", 0, 0, 0, 0);
    zdiag_probe();
    zdiag_ev("init", "zdiag_probe ok, egl_iniciar", 0, 0, 0, 0);
    me->tem_gl = sa1_egl_iniciar(&me->egl, me->a.m_pIShell, me->tela);
    zdiag_ev("init", "egl_iniciar ret", (int)me->tem_gl, 0, 0, 0);
    if (!me->tem_gl) {
        sa1z_Parar(me);
        return;
    }
    {
        uint32 total = 0;
        uint32 maior = 0;
        uint32 livre;

        /* Sondas do intervalo imediatamente apos sa1_egl_iniciar(): no console
         * fisico o log parava em "egl_iniciar ret" sem chegar ao 'boot ram livre'. */
        zdiag_ev("init", "helper/GetRAMFREE ptr",
                 (int)(unsigned long)GET_HELPER(),
                 (int)(unsigned long)GET_HELPER()->GetRAMFree, 0, 0);
        zdiag_ev("init", "GetRAMFREE in", 0, 0, 0, 0);
        livre = GETRAMFREE(&total, &maior);
        zdiag_ev("init", "GetRAMFREE out", (int)livre, (int)total, (int)maior, 0);
        zdiag_ev("init", "DBGPRINTF in", 0, 0, 0, 0);
        /* orçamento do heap do app: no console, o número que falta medir */
        DBGPRINTF("sa1z: ram livre=%u total=%u maior bloco=%u", livre, total,
                  maior);
        zdiag_ev("init", "DBGPRINTF out", 0, 0, 0, 0);
        zdiag_ev("boot", "ram livre/total/maior", (int)livre, (int)total, (int)maior, 0);
    }
    /* o som depende de flag de compilacao (AUDIO=1); o log diz qual dos dois este .mod tem */
#ifdef ZAUDIO_OFF
    zdiag_ev("boot", "audio_ligado", 0, 0, 0, 0);
    DBGPRINTF("sa1z: audio DESLIGADO (ZAUDIO_OFF; AUDIO=1 liga)");
#else
    zdiag_ev("boot", "audio_ligado", 1, 0, 0, 0);
    DBGPRINTF("sa1z: audio ligado");
#endif
    zdiag_ev("init", "syTmrInit in", 0, 0, 0, 0);
    syTmrInit();
    zdiag_ev("init", "syTmrInit out", 0, 0, 0, 0);
    zdiag_ev("init", "pdInitPeripheral in", 0, 0, 0, 0);
    pdInitPeripheral(0, 0, 0);
    zdiag_ev("init", "pdInitPeripheral out", 0, 0, 0, 0);
    zdiag_ev("init", "zstrip_gfx_init in", 0, 0, 0, 0);
    zstrip_gfx_init();
    zdiag_ev("init", "zstrip_gfx_init out", 0, 0, 0, 0);
    zdiag_ev("init", "zhud_init in", 0, 0, 0, 0);
    zhud_init();
    zdiag_ev("init", "zhud_init out", 0, 0, 0, 0);
    zdiag_ev("init", "zdc_selftest", 0, 0, 0, 0);
    {
        int okdc = zdc_selftest();
        int okth;

        zdiag_ev("init", "zdc_selftest ret", okdc, 0, 0, 0);
        zdiag_ev("init", "zthreads_selftest", 0, 0, 0, 0);
        okth = zthreads_selftest();
        zdiag_ev("init", "zthreads_selftest ret", okth, 0, 0, 0);
        if (!okdc || !okth) {
            sa1z_Parar(me);
            return;
        }
    }
    if (ZGAME_PRESENT) {
        /* o jogo: só o estado GL; sem a cena e o áudio de teste do applet */
        zdiag_ev("init", "zscene_gl_init", 0, 0, 0, 0);
        zscene_gl_init();
        zdiag_ev("init", "zscene_gl_init ok", 0, 0, 0, 0);
    } else {
        zdiag_ev("init", "zscene_init", 0, 0, 0, 0);
        zscene_init();
    }
    if (ZGAME_PRESENT) {
        if (native_asm_init != 0) {
            zdiag_ev("init", "native_asm_init in", 0, 0, 0, 0);
            native_asm_init();
            zdiag_ev("init", "native_asm_init out", 0, 0, 0, 0);
        }
        zdiag_ev("init", "zgame_start in", 0, 0, 0, 0);
        zgame_start(main);
        zdiag_ev("init", "zgame_start out", 0, 0, 0, 0);
    }
    zdiag_ev("init", "zaudio_set_shell in", 0, 0, 0, 0);
    zaudio_set_shell(me->a.m_pIShell);
    zdiag_ev("init", "zaudio_set_shell out", 0, 0, 0, 0);
    zdiag_ev("init", "zhid_open in", 0, 0, 0, 0);
    zhid_open(me->a.m_pIShell);
    zdiag_ev("init", "zhid_open out", 0, 0, 0, 0);
    if (!ZGAME_PRESENT) {
        zdiag_ev("init", "zaudio_start", 0, 0, 0, 0);
        zaudio_start(me->a.m_pIShell);
    }
    me->tick = 0;
    me->rodando = TRUE;
    zdiag_ev("init", "SetTimer (fim do iniciar)", SA1Z_MS_FRAME, 0, 0, 0);
    ISHELL_SetTimer(me->a.m_pIShell, SA1Z_MS_FRAME, (PFNNOTIFY)sa1z_Timer, me);
    zdiag_ev("init", "iniciar completo", 0, 0, 0, 0);
}

int AEEClsCreateInstance(AEECLSID ClsId, IShell *pIShell, IModule *po,
                         void **ppObj)
{
    *ppObj = NULL;

    if (ClsId != AEECLSID_SA1Z) {
        return EFAILED;
    }
    if (AEEApplet_New(sizeof(TSa1Z), ClsId, pIShell, po, (IApplet **)ppObj,
                      (AEEHANDLER)sa1z_HandleEvent, NULL) != TRUE) {
        return EFAILED;
    }
    {
        TSa1Z *me = (TSa1Z *)*ppObj;

        me->tela = me->a.m_pIDisplay;
        me->tem_gl = FALSE;
        me->rodando = FALSE;
        me->tick = 0;
    }
    return AEE_SUCCESS;
}

static boolean sa1z_HandleEvent(IApplet *pi, AEEEvent eCode, uint16 wParam,
                                uint32 dwParam)
{
    TSa1Z *me = (TSa1Z *)pi;

    (void)dwParam;

    switch (eCode) {
    case EVT_APP_START:
    case EVT_APP_RESUME:
        sa1z_Iniciar(me);
        return TRUE;
    case EVT_KEY:
        zsys_key(1, wParam);
        return TRUE;
    case EVT_KEY_RELEASE:
        zsys_key(0, wParam);
        return TRUE;
    case EVT_APP_NO_SLEEP:
        return TRUE;
    case EVT_APP_SUSPEND:
    case EVT_APP_STOP:
        sa1z_Parar(me);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

static uint32 app_free_min_kb = 0xffffffffu;
int zframe_end;

/* perfil: ms por segundo em cada parte, para saber onde o tempo vai */
static uint32 vprof_game, vprof_flush, vprof_swap, vprof_since, vprof_frames;
void zlog(const char *what, const char *name, int value);
void zlogd(const char *what, const char *name, int value);

extern unsigned int zlive_us __attribute__((weak));
extern unsigned zs_draws __attribute__((weak));
extern void zstrip_text_janela(unsigned *, unsigned *, unsigned *, unsigned *, unsigned *) __attribute__((weak));
extern unsigned zs_redundant __attribute__((weak));
extern unsigned zs_hash __attribute__((weak));
extern unsigned zs_tstrips __attribute__((weak));
extern unsigned zs_tex16 __attribute__((weak));
extern unsigned zs_tshift __attribute__((weak));
extern void zlive_report(void) __attribute__((weak));

static void vprof_report(void)
{
    uint32 now = GETUPTIMEMS();
    int want_log;

    vprof_frames++;
    zinst_frame();
    {
        static unsigned hash_frames;

        if (&zs_hash != 0 && (++hash_frames & 63) == 0) {
            zlog("estado", "hash", (int)zs_hash);
        }
    }
    if (vprof_since == 0) {
        vprof_since = now;
        return;
    }
    if (now - vprof_since < 2000) {
        return;
    }
#ifdef Z_VPROF_LOG
    want_log = 1;
#else
    want_log = (zhud_get_prof_cfg() == 3);
#endif
    if (!want_log) {
        /* Evita disparar ~35 chamadas sincronas de DBGPRINTF num unico quadro a cada 2 s
         * durante gameplay normal (que causava micro-engasgo periodico no host/UART). */
        if (&zstrip_text_janela != 0) {
            unsigned b = 0, d = 0, r = 0, tv = 0, uj = 0;
            zstrip_text_janela(&b, &d, &r, &tv, &uj);
        }
        if (&zs_draws != 0) {
            zs_draws = zs_redundant = 0;
            zs_tstrips = zs_tshift = 0;
        }
        if (&zdraw_land_n != 0) {
            zdraw_land_sum = zdraw_land_n = 0;
        }
        if (&zlive_us != 0) {
            zlive_us = 0;
        }
        p_frame_sum = 0;
        p_ticks = 0;
        vprof_game = vprof_flush = vprof_swap = 0;
        vprof_since = now;
        vprof_frames = 0;
        return;
    }
    zinst_perf_report(vprof_game, vprof_flush, vprof_swap, now - vprof_since);
    /* tempo do guest (GETUPTIMEMS) no fim de cada janela de 2000 ms do relogio do guest:
     * e o numero que se compara com o tempo de parede do host para saber se o tique anda 1:1 */
    zlogd("tfun", "uptime ms", (int)now);
    zlogd("tfun", "janela ms", (int)(now - vprof_since));
    /* periodo pedido ao ISHELL_SetTimer, em us: se nao for ~16667 o tique nao esta em 60 Hz */
    zlogd("tfun", "periodo medio pedido us",
          (int)(p_ticks ? p_frame_sum * 1000 / p_ticks : 0));
    zlogd("tfun", "tiques na janela", (int)p_ticks);
    p_frame_sum = 0;
    p_ticks = 0;
    zinst_tex_report();
    zinst_prs_report();
    zinst_ovl_report();
    zfog_report();
    if (zlive_report != 0) {
        zlive_report();
    }
    zaudio_report();
    zhid_report();
    zlog("vprof", "jogo", (int)vprof_game);
    if (&zdraw_land_n != 0) { /* so no .mod (zlive.c) */
        zlog("tdist", "pct", zdraw_pct);
        zlog("tdist", "entradas do terreno por quadro x100",
             (int)(zdraw_land_n ? zdraw_land_sum * 100u / zdraw_land_n : 0));
        zdraw_land_sum = zdraw_land_n = 0;
    }
    if (&zlive_us != 0) { /* só no .mod (zlive.c), não no applet */
        zlog("vprof", "zlive", (int)zlive_us);
        zlive_us = 0;
    }
    if (&zs_draws != 0) { /* só no .mod (zstrip.c) */
        zlog("vprof", "desenhos", (int)zs_draws);
        if (&zstrip_text_janela != 0) {
            unsigned b = 0, d = 0, r = 0, tv = 0, uj = 0;

            zstrip_text_janela(&b, &d, &r, &tv, &uj);
            zlog("vprof", "binds de textura", (int)b);
            zlog("vprof", "texturas distintas", (int)d);
            zlog("vprof", "runs translucidos", (int)r);
            zlog("vprof", "vertices translucidos", (int)tv);
            if (uj) { /* sempre 0 com Z_TJOIN=0: so aparece quando a uniao esta ligada */
                zlog("vprof", "strips unidos", (int)uj);
            }
        }
        zlog("vprof", "estado repetido", (int)zs_redundant);
        zs_draws = zs_redundant = 0;
        zlog("vprof", "texturas 16bpp", (int)zs_tex16);
        zlog("vprof", "transl strips", (int)zs_tstrips);
        zlog("vprof", "transl deslocamentos", (int)zs_tshift);
        zs_tstrips = zs_tshift = 0;
    }
    zlog("vprof", "gl", (int)vprof_flush);
    zlog("vprof", "swap", (int)vprof_swap);
    zlog("vprof", "ms jogo/quadro", vprof_frames ? (int)(vprof_game / vprof_frames) : -1);
    zlog("vprof", "quadros", (int)vprof_frames);
    zlog("vprof", "janela ms", (int)(now - vprof_since));
    {
        /* marca d'agua da RAM livre: o orcamento do console e 30-32 MB */
        uint32 total = 0;
        uint32 maior = 0;
        uint32 livre = GETRAMFREE(&total, &maior);
        uint32 livre_kb = livre / 1024u;

        if (livre_kb < app_free_min_kb) {
            app_free_min_kb = livre_kb;
        }
        zlog("mem", "livre KB", (int)livre_kb);
        zlog("mem", "minimo livre KB", (int)app_free_min_kb);
        zlog("mem", "maior bloco KB", (int)(maior / 1024));
    }
    vprof_game = vprof_flush = vprof_swap = 0;
    vprof_since = now;
    vprof_frames = 0;
}

/* o periodo e SA1Z_MS_FRAME entre o INICIO de um tique e o do seguinte, nao entre o fim e o
 * inicio: o tempo que o quadro gastou ja conta (antes o timer era armado depois do trabalho e
 * cada tique pesado levava mais 28 ms de espera por cima) */
static uint32 sa1z_next_delay(uint32 t_cb)
{
    uint32 used = GETUPTIMEMS() - t_cb;

    return used >= p_frame_ms ? 1 : p_frame_ms - used;
}

/* Ritmo do quadro do jogo: frame_interval vsyncs (2 = 30 fps), um native_vsync por vsync. No
 * console o relogio de vsync corre durante a conta do quadro; aqui cada native_vsync que nao
 * apresenta virava um tique de 16 ms ANTES da conta pesada (a que fecha o quadro): quadro =
 * 16 + conta + espera do swap pelo proximo vsync = 50 ms com 26 ms de CPU. Agora o tique que
 * nao apresenta espera so o que falta para a conta pesada (p_step_ms, media dos passos que
 * apresentaram) terminar perto do fim do periodo do quadro, contado do ultimo swap: o swap
 * cai no vsync do periodo e o quadro volta a ser 33 ms (30 fps) quando a conta cabe */
extern int frame_interval __attribute__((weak));
extern volatile int frame_countdown __attribute__((weak));
extern int frame_split __attribute__((weak));
static uint32 t_pres_end;       /* instante exato logo apos o retorno do ultimo eglSwapBuffers (VSync) */
static uint32 frame_work_ms;    /* soma de CPU de todos os passos (step 0 + step 1) do quadro em curso */

/* Espera intermediaria entre step 0 e step 1 num quadro de 30 FPS (frame_interval == 2):
 * se step 0 terminou antes do VSync intermediario (16,67 ms -> 17 ms em inteiros), dorme apenas
 * o que falta ate 17 ms para que o eglSwapBuffers final caia sempre no 2o VSync (33,33 ms);
 * se step 0 ja passou de 17 ms (cena pesada com DRW > 300) ou se o split-frame de 60 FPS ja
 * apresentou a 1a imagem, retoma em 1 ms sem dormir nada para nunca estourar os 33,33 ms! */
static uint32 sa1z_idle_delay(uint32 t_cb)
{
    uint32 now = GETUPTIMEMS();
    uint32 dt;
    int iv = (&frame_interval != 0 && frame_interval > 0) ? frame_interval : 2;

    (void)t_cb;
    if (t_pres_end == 0 || iv <= 1 || (&frame_split != 0 && frame_split != 0)) {
        return 1;
    }
    dt = now - t_pres_end;
    if (dt >= 17u) {
        return 1;
    }
    return 17u - dt;
}

#ifndef Z_MENU30
#define Z_MENU30 1
#endif
#if Z_MENU30
extern int game_mode __attribute__((weak));

static int sa1z_menu_skip(void)
{
    static unsigned phase;

    if (zstrip_fps60_mode()) {
        phase = 0;
        return 0;
    }
    if (&game_mode == 0 || &frame_interval == 0 || frame_interval != 1) {
        phase = 0;
        return 0;
    }
    if (game_mode != 10 && game_mode != 11 && game_mode != 16) {
        phase = 0;
        return 0;
    }
    phase ^= 1u;
    return (int)phase; /* 1o quadro do par: pula; 2o: apresenta */
}
#endif

static void sa1z_Timer(IApplet *pi)
{
#ifdef ZBENCH
    {
        void zbench_run(void);

        zbench_run(); /* a cada tique: o custo aparece em quadros perdidos */
    }
#endif
    TSa1Z *me = (TSa1Z *)pi;
    uint32 t_cb = GETUPTIMEMS();
    int skip_present = 0;

    p_frame_ms = sa1z_frame_ms();
    p_frame_sum += p_frame_ms;
    p_ticks++;
    if (!me->rodando) {
        return;
    }
    zdiag_tick((unsigned)t_cb);
    if (ZGAME_PRESENT) {
        static int need_clear = 1;
        static int idle;
        int hops = 0;

        /* kmFlipFrameBuffer() (frame_wait / show_first / njWaitVSync) cede imediatamente
         * via zgame_yield_flip() no fim exato do desenho do quadro, antes do proximo step 0:
         * 3D e HUD 2D pertencem sempre ao mesmo quadro (double-buffer integro), TCNT1 nao
         * inclui o tempo de espera do swap e o eglSwapBuffers crava o VSync de saida. */
        if (need_clear) {
            zscene_game_frame();
            need_clear = 0;
            frame_work_ms = 0;
        }
        do {
            uint32 t0 = GETUPTIMEMS();
            uint32 step;

            zgame_step();
            step = GETUPTIMEMS() - t0;
            vprof_game += step;
            frame_work_ms += step;
            if (__builtin_expect(zprof_mode != 0, 0)) {
                zp_acc.cpu_game_ms += step;
            }
            me->tick++;
            /* Quando while (frame_countdown > 0) zera em frame_wait(), quando o split-frame
             * ja aguardou o VSync do meio, ou quando step 0 ja passou de 17 ms (1o VSync),
             * avanca para o step 1 direto no mesmo callback sem pagar 1..2 ms de SetTimer! */
        } while (!zframe_end && &frame_countdown != 0 &&
                 (frame_countdown <= 0 ||
                  (&frame_split != 0 && frame_split != 0) ||
                  (t_pres_end != 0 && (GETUPTIMEMS() - t_pres_end) >= 17u)) &&
                 ++hops < 3);

        if (!zframe_end && ++idle < 4) {
            ISHELL_SetTimer(me->a.m_pIShell, sa1z_idle_delay(t_cb), (PFNNOTIFY)sa1z_Timer, me);
            return;
        }
        zframe_end = 0;
        idle = 0;
        need_clear = 1;
#if Z_MENU30
        skip_present = sa1z_menu_skip();
#endif
    } else {
        frame_work_ms = 0;
        zscene_frame(me->tick++);
    }
    if (skip_present) {
        zstrip_frame_drop();
        /* Quadro pulado nos menus 60->30 Hz: sem eglSwapBuffers, o timer mantem o compasso de 60 Hz */
        t_pres_end = GETUPTIMEMS();
        ISHELL_SetTimer(me->a.m_pIShell, sa1z_next_delay(t_cb), (PFNNOTIFY)sa1z_Timer, me);
        return;
    } else {
        uint32 t0 = GETUPTIMEMS();
        uint32 flush_dt, swap_dt, total_work;
        unsigned gl0 = __builtin_expect(zprof_mode != 0, 0)
                           ? (zp_acc.gpu_opq3d_ms + zp_acc.gpu_opq2d_ms + zp_acc.gpu_trn_ms + zp_acc.gpu_tex_ms)
                           : 0u;

        zstrip_flush();
        flush_dt = GETUPTIMEMS() - t0;
        vprof_flush += flush_dt;
        total_work = frame_work_ms + flush_dt;
        if (__builtin_expect(zprof_mode != 0, 0)) {
            uint32 hud_total = 0, hud_max = 0;
            uint32 hud_free_kb = GETRAMFREE(&hud_total, &hud_max) >> 10;

            if (hud_free_kb < app_free_min_kb) {
                app_free_min_kb = hud_free_kb;
            }
            zhud_draw(GETUPTIMEMS(), hud_free_kb, app_free_min_kb, hud_total >> 10);
        }
        if (__builtin_expect(zstrip_vmu_mode() != 0, 0)) {
            zvmu_pip_draw();
        }
        if (__builtin_expect(zmenu_wants_draw(), 0)) {
            zmenu_draw(GETUPTIMEMS());
        }
        /* Em 30 FPS (frame_interval == 2), garante que eglSwapBuffers ocorra apos o 1o VSync
         * (17 ms) para cravar 33,33 ms (2 VSyncs) mesmo se step 0 + step 1 levarem < 17 ms. */
        if (ZGAME_PRESENT && t_pres_end != 0 && !zstrip_fps60_mode() &&
            (&frame_interval == 0 || frame_interval >= 2)) {
            uint32 dt_sw = GETUPTIMEMS() - t_pres_end;
            if (dt_sw < 17u) {
                /* Reagenda apenas a diferenca ate 17 ms? Nao: o backbuffer ja recebeu HUD;
                 * mas sa1z_idle_delay ja aguardou ate 17 ms no tique anterior! */
                (void)dt_sw;
            }
        }
        t0 = GETUPTIMEMS();
        sa1_egl_swap(&me->egl);
        swap_dt = GETUPTIMEMS() - t0;
        vprof_swap += swap_dt;
        zstrip_note_work_ms(total_work);
        if (__builtin_expect(zprof_mode != 0, 0)) {
            unsigned gl_sub = (zp_acc.gpu_opq3d_ms + zp_acc.gpu_opq2d_ms + zp_acc.gpu_trn_ms + zp_acc.gpu_tex_ms) - gl0;
            unsigned cpu_part = total_work > gl_sub ? (total_work - gl_sub) : 0u;

            zp_acc.gpu_swap_ms += swap_dt;
            zhud_note_frame(total_work, cpu_part, gl_sub, swap_dt);
        }
    }
    vprof_report();
    t_pres_end = GETUPTIMEMS();
    /* No jogo (ZGAME_PRESENT), sa1_egl_swap ja bloqueou ate a borda exata do VSync:
     * disparar em 1 ms evita dormir de novo em sa1z_next_delay e devolve ate 15 ms de folga! */
    ISHELL_SetTimer(me->a.m_pIShell, ZGAME_PRESENT ? 1u : sa1z_next_delay(t_cb),
                    (PFNNOTIFY)sa1z_Timer, me);
}
