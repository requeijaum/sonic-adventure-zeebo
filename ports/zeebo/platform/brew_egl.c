/* sa1hello — EGL setup + frame loop + swap (o "shim" de plataforma).
 *
 * O motor (w3dEngine) so recebe estado e geometria; criar janela/contexto e
 * trocar buffers e trabalho nosso, contra os wrappers EGL_1x da SDK40.
 * Resize chega ao motor via Sa1Hello_Resize (viewport + PantallaSetTam),
 * definido em w3d_triangle.cpp — este .c nao toca em GL direto.
 */

#include "AEEStdLib.h"
#include "EGL_1x.h"
#include "GLES_1x.h"
#include "brew_egl.h"

/* Definido no lado C++ (w3d_triangle.cpp): informa viewport + orientacao. */
void Sa1Hello_Resize(int w, int h);
void Sa1Log(const char *fmt, ...);
int zfile_read(const char *path, void *dst, int cap);
extern void (*eglGetProcAddress(const char *procname))();
/* Sonda de diagnostico (zfile.c): cada passo do EGL vai para o sa1_diag.log,
 * para o console fisico dizer em qual deles trava. */
extern void zdiag_ev(const char *tag, const char *name, int a, int b, int c, int d);

#ifndef Z_DYNRES
#define Z_DYNRES 0
#endif

static TSa1Egl *s_active_egl;
static int s_dynres_pct = 100;
static int s_swap_interval = 2;

void sa1_egl_set_swap_interval(int interval)
{
    typedef EGLBoolean (*SwapIntFn)(EGLDisplay, EGLint);
    SwapIntFn fn_oes;
    TSa1Egl *g = s_active_egl;

    if (interval < 1) {
        interval = 1;
    } else if (interval > 2) {
        interval = 2;
    }
    s_swap_interval = interval;
    if (!g || !g->display) {
        return;
    }
    fn_oes = (SwapIntFn)eglGetProcAddress("eglSwapIntervalOES");
    if (fn_oes != NULL) {
        (void)fn_oes(g->display, (EGLint)interval);
    }
}

int sa1_egl_get_dynres(void)
{
    return s_dynres_pct;
}

int sa1_egl_set_dynres(int pct)
{
    typedef struct { EGLint x, y, width, height; } ScaleRect;
    typedef EGLBoolean (*SetFn)(EGLDisplay, EGLSurface, ScaleRect*, ScaleRect*);
    typedef EGLBoolean (*EnableFn)(EGLDisplay, EGLSurface, EGLBoolean);
    SetFn set;
    EnableFn enable;
    ScaleRect src;
    TSa1Egl *g = s_active_egl;

    if (pct <= 0 || pct >= 100) {
        pct = 100;
    } else if (pct < 25) {
        pct = 25;
    }
    if (!g || !g->display || !g->surface) {
        s_dynres_pct = pct;
        return 0;
    }
    set = (SetFn)eglGetProcAddress("eglSetSurfaceScaleQUALCOMM");
    enable = (EnableFn)eglGetProcAddress("eglSurfaceScaleEnableQUALCOMM");
    if (set == NULL || enable == NULL) {
        s_dynres_pct = 100;
        Sa1Hello_Resize(g->largura, g->altura);
        return 0;
    }
    src.x = 0;
    src.y = 0;
    src.width = (pct == 100) ? g->largura : (g->largura * pct / 100);
    src.height = (pct == 100) ? g->altura : (g->altura * pct / 100);
    if (set(g->display, g->surface, &src, NULL) &&
        enable(g->display, g->surface, pct == 100 ? EGL_FALSE : EGL_TRUE)) {
        s_dynres_pct = pct;
        Sa1Hello_Resize(src.width, src.height);
        return 1;
    }
    return 0;
}

static int parse_dynres_val(const char *s, int n)
{
    int i, v = 0, seen = 0;

    for (i = 0; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '9') {
            v = v * 10 + (s[i] - '0');
            seen = 1;
        } else if (seen) {
            break;
        }
    }
    if (!seen) {
        return -1;
    }
    if (v <= 0 || v >= 100) {
        return 0;
    }
    if (v < 25) {
        v = 25;
    }
    return v;
}

static int read_dynres_cfg(void)
{
    char buf[256];
    int n, i;

    n = zfile_read("udata/dynres.cfg", buf, (int)sizeof(buf) - 1);
    if (n <= 0) {
        n = zfile_read("dynres.cfg", buf, (int)sizeof(buf) - 1);
    }
    if (n > 0) {
        int v = parse_dynres_val(buf, n);

        if (v >= 0) {
            return v;
        }
    }
    /* tambem aceita dynres= unificado dentro de udata/gfx.cfg */
    n = zfile_read("udata/gfx.cfg", buf, (int)sizeof(buf) - 1);
    if (n <= 0) {
        n = zfile_read("gfx.cfg", buf, (int)sizeof(buf) - 1);
    }
    if (n > 0) {
        for (i = 0; i + 7 <= n; i++) {
            if ((i == 0 || buf[i - 1] == '\n' || buf[i - 1] == ' ' ||
                 buf[i - 1] == '\t' || buf[i - 1] == ';') &&
                (buf[i] == 'd' || buf[i] == 'D') &&
                (buf[i + 1] == 'y' || buf[i + 1] == 'Y') &&
                (buf[i + 2] == 'n' || buf[i + 2] == 'N') &&
                (buf[i + 3] == 'r' || buf[i + 3] == 'R') &&
                (buf[i + 4] == 'e' || buf[i + 4] == 'E') &&
                (buf[i + 5] == 's' || buf[i + 5] == 'S') &&
                buf[i + 6] == '=') {
                int v = parse_dynres_val(&buf[i + 7], n - (i + 7));

                if (v >= 0) {
                    return v;
                }
            }
        }
    }
    return Z_DYNRES;
}

boolean sa1_egl_iniciar(TSa1Egl* g, IShell* shell, IDisplay* tela)
{
    EGLConfig  eglConfig = {0};
    EGLint     eglAttrib[] = {
        EGL_RED_SIZE,     5,
        EGL_GREEN_SIZE,   6,
        EGL_BLUE_SIZE,    5,
        EGL_DEPTH_SIZE,   16,
        EGL_STENCIL_SIZE, 4,
        EGL_NONE
    };
    EGLint     numConfigs = 0;
    IBitmap*   bitmapDDB = NULL;
    IDIB*      dib = NULL;
    AEEDeviceInfo di;
    int        passo = 0;
    int        r;

    if (!g || !shell || !tela)
        return FALSE;

    zdiag_ev("egl", "passo", passo, 0, 0, 0);
    g->display  = 0;
    g->surface  = 0;
    g->contexto = 0;
    g->largura  = 0;
    g->altura   = 0;

    /* Nesta ordem (o guia e explicito); falha no segundo desfaz o primeiro. */
    passo = 1; zdiag_ev("egl", "EGL_Init", passo, 0, 0, 0);
    r = (int)EGL_Init(shell);
    zdiag_ev("egl", "EGL_Init ret", passo, r, 0, 0);
    if (r != SUCCESS)
        return FALSE;
    passo = 2; zdiag_ev("egl", "GLES_Init", passo, 0, 0, 0);
    r = (int)GLES_Init(shell);
    zdiag_ev("egl", "GLES_Init ret", passo, r, 0, 0);
    if (r != SUCCESS)
    {
        EGL_Release();
        return FALSE;
    }

    passo = 3; zdiag_ev("egl", "eglGetDisplay", passo, 0, 0, 0);
    g->display = eglGetDisplay((NativeDisplayType)tela);
    zdiag_ev("egl", "display", passo, g->display != EGL_NO_DISPLAY, 0, 0);
    if (g->display == EGL_NO_DISPLAY)
        goto falhou;

    passo = 4; zdiag_ev("egl", "eglInitialize", passo, 0, 0, 0);
    r = (int)eglInitialize(g->display, NULL, NULL);
    zdiag_ev("egl", "eglInitialize ret", passo, r, 0, 0);
    if (!r)
        goto falhou;

    passo = 5; zdiag_ev("egl", "eglChooseConfig", passo, 0, 0, 0);
    r = (int)eglChooseConfig(g->display, eglAttrib, &eglConfig, 1, &numConfigs);
    zdiag_ev("egl", "eglChooseConfig ret/num", passo, r, numConfigs, 0);
    if (!r || numConfigs < 1)
        goto falhou;

    /* A janela e o DIB do bitmap do painel: o Zeebo nao expoe framebuffer
     * proprio; o EGL quer um NativeWindowType, que e o IDIB. */
    passo = 6; zdiag_ev("egl", "GetDeviceBitmap", passo, 0, 0, 0);
    r = (int)IDISPLAY_GetDeviceBitmap(tela, &bitmapDDB);
    zdiag_ev("egl", "GetDeviceBitmap ret", passo, r, 0, 0);
    if (r != SUCCESS)
        goto falhou;

    passo = 7; zdiag_ev("egl", "QueryInterface DIB", passo, 0, 0, 0);
    r = (int)IBITMAP_QueryInterface(bitmapDDB, AEECLSID_DIB, (void**)&dib);
    zdiag_ev("egl", "QueryInterface DIB ret", passo, r, 0, 0);
    if (r != SUCCESS)
    {
        IBITMAP_Release(bitmapDDB);
        goto falhou;
    }

    passo = 8; zdiag_ev("egl", "eglCreateWindowSurface", passo, 0, 0, 0);
    g->surface = eglCreateWindowSurface(g->display, eglConfig,
                                        (NativeWindowType)dib, 0);
    IDIB_Release(dib);
    IBITMAP_Release(bitmapDDB);
    dib = NULL;
    bitmapDDB = NULL;
    zdiag_ev("egl", "surface", passo, g->surface != EGL_NO_SURFACE, 0, 0);

    if (g->surface == EGL_NO_SURFACE)
        goto falhou;

    /* Contexto unico, sem compartilhar: o driver nao suporta multiplos. */
    passo = 9; zdiag_ev("egl", "eglCreateContext", passo, 0, 0, 0);
    g->contexto = eglCreateContext(g->display, eglConfig, 0, 0);
    zdiag_ev("egl", "contexto", passo, g->contexto != EGL_NO_CONTEXT, 0, 0);
    if (g->contexto == EGL_NO_CONTEXT)
        goto falhou;

    passo = 10; zdiag_ev("egl", "eglMakeCurrent", passo, 0, 0, 0);
    r = (int)eglMakeCurrent(g->display, g->surface, g->surface, g->contexto);
    zdiag_ev("egl", "eglMakeCurrent ret", passo, r, 0, 0);
    if (!r)
        goto falhou;
    passo = 11; zdiag_ev("egl", "contexto ativo", passo, 0, 0, 0);

    /* Tamanho medido do device (ISHELL_GetDeviceInfo retorna void neste
     * SDK: confere o que ele preencheu, com fallback 640x480). */
    passo = 12; zdiag_ev("egl", "GetDeviceInfo", passo, 0, 0, 0);
    ISHELL_GetDeviceInfo(shell, &di);
    g->largura = (int)di.cxScreen;
    g->altura  = (int)di.cyScreen;
    zdiag_ev("egl", "deviceinfo w/h", passo, g->largura, g->altura, 0);
    if (g->largura <= 0 || g->altura <= 0)
    {
        g->largura = 640;
        g->altura  = 480;
    }

    s_active_egl = g;
    s_dynres_pct = 100;
    passo = 13; zdiag_ev("egl", "set_swap_interval", passo, s_swap_interval, 0, 0);
    sa1_egl_set_swap_interval(s_swap_interval);
    /* Resolucao dinamica pelo hardware: EGL_QUALCOMM_surface_scale (Zeebo
     * Developer Guide 0.97, 8.3) configuravel em udata/dynres.cfg (ex: 50 -> 320x240,
     * 75 -> 480x360, 0/100 -> 640x480) ou DYNRES= em tempo de compilacao. */
    {
        int dynres = read_dynres_cfg();

        passo = 14; zdiag_ev("egl", "dynres cfg", passo, dynres, 0, 0);
        if (dynres > 0)
        {
            if (sa1_egl_set_dynres(dynres))
            {
                zdiag_ev("egl", "iniciar ok (dynres)", passo, g->largura, g->altura, 0);
                Sa1Log("sa1z: surface_scale %dx%d -> %dx%d",
                       g->largura * dynres / 100, g->altura * dynres / 100,
                       g->largura, g->altura);
                return TRUE;
            }
            Sa1Log("sa1z: surface_scale indisponivel, resolucao cheia");
        }
    }
    /* Informa o motor uma vez (sem resize dinamico nesta fase minima). */
    passo = 15; zdiag_ev("egl", "Sa1Hello_Resize", passo, g->largura, g->altura, 0);
    Sa1Hello_Resize(g->largura, g->altura);
    zdiag_ev("egl", "iniciar ok", passo, 0, 0, 0);
    return TRUE;

falhou:
    zdiag_ev("egl", "FALHOU no passo", passo, 0, 0, 0);
    sa1_egl_encerrar(g);
    return FALSE;
}

void sa1_egl_encerrar(TSa1Egl* g)
{
    if (!g)
        return;
    if (s_active_egl == g)
        s_active_egl = NULL;

    if (g->contexto)
    {
        eglMakeCurrent(g->display, 0, 0, 0);
        eglDestroyContext(g->display, g->contexto);
    }
    if (g->surface)
        eglDestroySurface(g->display, g->surface);
    if (g->display)
        eglTerminate(g->display);

    g->contexto = 0;
    g->surface  = 0;
    g->display  = 0;

    /* Inverso da criacao: GLES_Release antes de EGL_Release. */
    GLES_Release();
    EGL_Release();
}

void sa1_egl_swap(TSa1Egl* g)
{
    eglSwapBuffers(g->display, g->surface);
}

/* Sa1Log — destino do printf do core (diagnostico AuditarEstado/traca).
 * Sem libc nao ha vsnprintf: formatador minimo (%d %u %x %s %c %%,
 * largura numerica opcional como em "%6d"), resto sai literal. */
#include <stdarg.h>

static char *pon_num(char *o, char *fim, unsigned int v, int base,
                     int largura, int negativo)
{
    char tmp[32];
    int n = 0, i;
    const char *dig = "0123456789abcdef";

    do
    {
        tmp[n++] = dig[v % (unsigned int)base];
        v /= (unsigned int)base;
    } while (v && n < (int)sizeof(tmp));
    if (negativo && n < (int)sizeof(tmp))
        tmp[n++] = '-';
    while (n < largura && o < fim)
    {
        *o++ = ' ';
        largura--;
    }
    for (i = n - 1; i >= 0 && o < fim; i--)
        *o++ = tmp[i];
    return o;
}

void Sa1Log(const char *fmt, ...)
{
    static char buf[512];
    char *o = buf, *fim = buf + sizeof(buf) - 1;
    va_list ap;
    int largura;

    va_start(ap, fmt);
    while (*fmt && o < fim)
    {
        if (*fmt != '%')
        {
            *o++ = *fmt++;
            continue;
        }
        fmt++;
        largura = 0;
        while (*fmt >= '0' && *fmt <= '9')
            largura = largura * 10 + (*fmt++ - '0');
        switch (*fmt)
        {
        case 'd':
        {
            int iv = va_arg(ap, int);
            unsigned int uv = iv < 0 ? (0u - (unsigned int)iv) : (unsigned int)iv;
            o = pon_num(o, fim, uv, 10, largura, iv < 0);
            break;
        }
        case 'u':
        case 'x':
            o = pon_num(o, fim, va_arg(ap, unsigned int),
                        *fmt == 'x' ? 16 : 10, largura, 0);
            break;
        case 's':
        {
            const char *s = va_arg(ap, const char *);
            if (!s)
                s = "(null)";
            while (*s && o < fim)
                *o++ = *s++;
            break;
        }
        case 'c':
            if (o < fim)
                *o++ = (char)va_arg(ap, int);
            break;
        case '%':
            if (o < fim)
                *o++ = '%';
            break;
        default:
            if (o < fim)
                *o++ = '%';
            if (o < fim && *fmt)
                *o++ = *fmt;
            break;
        }
        if (*fmt)
            fmt++;
    }
    *o = 0;
    va_end(ap);
    DBGPRINTF("%s", buf);
}
