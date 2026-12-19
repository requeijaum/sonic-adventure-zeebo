/* zkamui.c — a superfície de Kamui que o jogo chama, sem a biblioteca Kamui.
 *
 * O jogo linka a Kamui real (sdk/ninja/ *_kamui_lib.c) no Dreamcast: ela
 * inicializa o PowerVR, instala interrupções e escreve listas de vértices.
 * No Zeebo o desenho vai direto ao GLES1 (zstrip) e o fim de frame é o
 * eglSwapBuffers do timer do applet, então essas chamadas ficam sem efeito.
 * Cada stub devolve 0 (KMSTATUS_SUCCESS / ponteiro nulo); kmRenderTexture e
 * kmSetUserClipping têm implementação real em ztexture.c e zninjasys.c.
 *
 * Sem protótipos de propósito: o valor de retorno é 0 e os argumentos são
 * ignorados, então a assinatura exata não importa para a ABI do ARM. */

void zlog(const char *what, const char *name, int value);
void zstrip_set_back_colors(unsigned c0, unsigned c1, unsigned c2);
#define STUB(name) int name() { zlog("km", #name, (int)__builtin_return_address(0)); return 0; }

/* fim de frame e estado de render */
STUB(kmRender)              /* o desenho já foi ao GLES1 */
/* o fim de quadro do jogo (frame_wait chama logo após o desenho): marca o
 * quadro fechado, e o timer do applet apresenta. o swap é dele */
extern int zframe_end;
void zgame_yield_flip(void);

int kmFlipFrameBuffer(void)
{
    zframe_end = 1;
    zgame_yield_flip();
    return 0;
}

void zstrip_discard_frame(void);
int kmResetPointer(void)
{
    zstrip_discard_frame();
    return 0;
}
/* kmRenderTexture / kmRenderTextureDirect: em ztexture.c (glCopyTexImage2D) */
STUB(kmDiscardVertexBuffer)
STUB(kmSetEndOfVertexCallback)
STUB(kmSetEORCallback)
STUB(kmSetWaitVsyncCount)
STUB(kmQueryFinishLastTextureDMA)
STUB(kmProcessVertexRenderState)
STUB(kmSetVertexRenderState)

/* inicialização e tela */
STUB(kmInitDevice)
STUB(kmSetSystemConfiguration)
STUB(kmSetDisplayMode)
STUB(kmStopDisplayFrameBuffer)
STUB(kmAdjustDisplayCenter)
STUB(kmSetStrideWidth)
STUB(kmSetBorderColor)
/* njSetBackColor -> kmSetBackGroundPlane: os tres vertices guardam a cor ARGB de
 * cada canto do plano de fundo (cima-esq, cima-dir, baixo-esq) no KMVERTEX0 */
struct zkmvertex0 {
    unsigned ctrl;
    float x, y, z;
    unsigned r0, r1;
    unsigned color;
    unsigned r2;
};
int kmSetBackGroundPlane(void *pVertex[3], int type, int size)
{
    unsigned c[3];
    int i;

    (void)type;
    (void)size;
    for (i = 0; i < 3; i++) {
        c[i] = (pVertex && pVertex[i]) ? ((struct zkmvertex0 *)pVertex[i])->color : 0u;
    }
    zstrip_set_back_colors(c[0], c[1], c[2]);
    return 0;
}
STUB(kmSetBackGroundRenderState)
STUB(kmfGetInternalSystemMetrics)
STUB(kmfSetFatalErrorCallback)
STUB(kmfSetTimeOutCount)
unsigned int kmiDeviceExtension[64];
unsigned int kmiIntStatisticData[64];
STUB(kmiInitInterrupt)
STUB(kmiPurgeCache)

/* estados que o GLES1 faz de outro jeito */
STUB(kmSetCheapShadowMode)
STUB(kmSetColorClampValue)
STUB(kmSetCullingRegister)
STUB(kmSetPaletteMode)
STUB(kmSetPixelClipping)
/* kmSetUserClipping: coordenadas em blocos de 32 px; o modo vem por njUserClipping (zninjasys.c) */
int kmSetUserClipping(void *vbuf, int list, int x0, int y0, int x1, int y1)
{
    (void)vbuf;
    (void)list;
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    return 0;
}
/* nevoa: guardada em zstrip.c e aplicada como GL_FOG linear nos modelos da via GL */
void zfog_density(unsigned d);
void zfog_table(const unsigned *t);
void zfog_color(unsigned c);
void zfog_enable(int on);
int kmSetFogDensity(unsigned d) { zfog_density(d); return 0; }
int kmSetFogTable(const unsigned *t) { zfog_table(t); return 0; }
int kmSetFogTableColor(unsigned c) { zfog_color(c); return 0; }
/* as do SDK ligam/desligam a nevoa no contexto de vertices (que aqui nao existe) */
void njFogEnable(void) { zfog_enable(1); }
void njFogDisable(void) { zfog_enable(0); }

/* texturas: kmCreateTextureSurface/kmLoadTexture/kmFreeTexture em ztexture.c */
STUB(kmGarbageCollectTexture)
STUB(kmGetFreeTextureMem)
STUB(kmGetTexture)
/* kmLoadTexturePart: em ztexture.c */

/* cópia de memória de vídeo: a "VRAM" é memória comum */
void *kmiMemCopy4(void *dst, void *src, unsigned int size)
{
    unsigned int *d = (unsigned int *)dst;
    unsigned int *s = (unsigned int *)src;
    unsigned int n = size / 4;

    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

void *kmiMemCopy8(void *dst, void *src, unsigned int size)
{
    return kmiMemCopy4(dst, src, size);
}

/* kmiGetProfile*: sem arquivo de perfil, vale o valor padrão (3o argumento) */
unsigned int kmi_profile_unsigned_fallback(const char *section, const char *key,
                                           unsigned int fallback)
{
    (void)section;
    (void)key;
    return fallback;
}
