/* zninjasys.c — o njSystem do Ninja sem vídeo de Dreamcast.
 *
 * sdk/ninja/njSystem.c configura o PowerVR, espera vsync em registrador e
 * instala o tratador de blank; no Zeebo o vídeo é o GLES1 do applet. Aqui ficam
 * só as chamadas que o jogo faz de fato: iniciar/sair, esperar o fim de frame
 * (que devolve o controle ao timer do BREW) e o gancho de vsync. Os ajustes de
 * modo (blend, cull, filtro...) são stubs gerados (zstubs.c). */

#include <kamui.h>
#include <ninja.h>
#include <sg_xpt.h>

#include "zstrip.h"

void native_vsync(void);
/* do njSystem.c do jogo (só existe com o jogo linkado): contextos, luzes, clip */
extern void njInitGlobal(void) __attribute__((weak));
void zlog(const char *what, const char *name, int value);
void pdExecPeripheralServer(void);
Uint32 syTmrGetCount(void);

static void (*vsync_function)(void);

/* chamado a cada vsync por native_vsync (zthreads.c) */
void zvsync_run(void)
{
    if (vsync_function) {
        vsync_function();
    }
}

void njInitSystem(Int mode, Int frame, Int count)
{
    (void)mode;
    _nj_frame_mode_ = frame;
    _nj_waitvsync_count = count;
    /* a saída é sempre 640x480 (o sink GLES1 fixa o ortho) */
    _nj_screen_.w = 640.0F;
    _nj_screen_.h = 480.0F;
    _nj_frame_size_w = 640;
    _nj_frame_size_h = 480;
    _nj_vsync_count_ = 0;
    _nj_eor_flag_ = 0;
    if (njInitGlobal != 0) {
        njInitGlobal();
    }
}

void njExitSystem(void)
{
}

void njSetVSyncFunction(void (*func)(void))
{
    vsync_function = func;
}

void njSetEORflag()
{
    _nj_eor_flag_ = 0; /* o render do GLES1 é imediato: nunca fica pendente */
}

/* 1 quando o jogo fechou um quadro (njWaitVSync): só então o timer apresenta.
 * Os outros native_vsync (esperas do frame pacing a 30 fps) não apresentam;
 * antes, cada um trocava o buffer e o quadro saía partido: 3D num, HUD no
 * outro (preto) */
extern int zframe_end; /* app.c */

/* fim de frame do jogo: o resto é do timer do BREW, que chama zgame_step */
void njWaitVSync(void)
{
    _nj_wait_vsync_in_ = syTmrGetCount();
    _nj_eor_flag_ = 0;
    if (_nj_eor_function_) {
        _nj_eor_function_();
    }
    _nj_calc_vertex_ = 0;
    _nj_calc_polygon_ = 0;
    _nj_draw_polygon_ = 0;
    _nj_vsync_count_++;
    pdExecPeripheralServer();
    _nj_wait_vsync_out_ = syTmrGetCount();
    if (_nj_vsync_count_ <= 3) {
        zlog("njWaitVSync frame", 0, (int)_nj_vsync_count_);
    }
    zframe_end = 1;
    native_vsync();
}

/* njUserClipping (src/draw/inset.c): o original em sdk/ninja/njSystem.c desreferencia p[0]
 * mesmo com NJD_CLIP_DISABLE e p == NULL (valido na RAM 0x0 do DC, falha no ARM).
 * Retangulo em blocos de 32 px: NJD_CLIP_INSIDE ativa glScissor; NJD_CLIP_OUTSIDE nao tem
 * equivalente de 1 retangulo no GLES 1.0 e mantem a cena inteira antes do quadro interno. */
void njUserClipping(Int mode, NJS_POINT2 *p)
{
    if (_nj_current_ctx_ != 0) {
        _nj_current_ctx_->UserClipMode = mode;
    }
    if (mode == NJD_CLIP_INSIDE && p != 0) {
        int x0 = (int)(p[0].x * 32.0F);
        int y0 = (int)(p[0].y * 32.0F);
        int x1 = (int)((p[1].x + 1.0F) * 32.0F);
        int y1 = (int)((p[1].y + 1.0F) * 32.0F);

        _nj_2d_clip_[0].x = (Float)x0;
        _nj_2d_clip_[0].y = (Float)y0;
        _nj_2d_clip_[1].x = (Float)(x1 - 1);
        _nj_2d_clip_[1].y = (Float)(y1 - 1);
        zstrip_user_clip(1, x0, y0, x1, y1);
    } else {
        _nj_2d_clip_[0].x = 0.0F;
        _nj_2d_clip_[0].y = 0.0F;
        _nj_2d_clip_[1].x = _nj_screen_.w - 1.0F;
        _nj_2d_clip_[1].y = _nj_screen_.h - 1.0F;
        zstrip_user_clip(0, 0, 0, 0, 0);
    }
}
