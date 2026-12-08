/* zglw.c — EGL + OpenGL ES 1.x (CM) sobre OpenGL desktop (wgl), para o port rodar como
 * DLL i686 dentro do BREW Simulator sob Wine.
 *
 * Por que existe: a OpenGLESExtension.dll do simulador cai com page fault no primeiro
 * eglGetDisplay sob Wine (le o ponteiro de interface 0xCCCCCCCC). Esta camada substitui
 * EGL_1x.c / GLES_1x.c / GLES_ext.c do SDK: o applet chama os mesmos eglXxx/glXxx, e eles
 * viram wgl + GL 1.x do Wine (opengl32 builtin).
 *
 * Nao inclui nenhum cabecalho GL: os nomes (glBindTexture...) colidiriam com os do GL
 * desktop (stdcall). As funcoes do driver sao resolvidas em tempo de execucao.
 * Chamada: cdecl (APIENTRY vazio nos cabecalhos GLES do BREW).
 *
 * Fixed-point (GLfixed 16.16) vira float; GL_FIXED em arrays vira float no draw;
 * texturas paletizadas OES (PALETTE4/8_*) sao decodificadas para RGBA8 no upload.
 * Sem VBO (eglGetProcAddress devolve NULL: o port cai no caminho de arrays de cliente).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int GLenum_;
#define WGL __stdcall

/* ---- constantes (valores GL; iguais em GLES 1.x e GL 1.x onde usadas) ---- */
#define C_GL_FIXED          0x140C
#define C_GL_BYTE           0x1400
#define C_GL_UNSIGNED_BYTE  0x1401
#define C_GL_SHORT          0x1402
#define C_GL_FLOAT          0x1406
#define C_GL_UNSIGNED_SHORT 0x1403
#define C_GL_VERTEX_ARRAY   0x8074
#define C_GL_NORMAL_ARRAY   0x8075
#define C_GL_COLOR_ARRAY    0x8076
#define C_GL_TEXCOORD_ARRAY 0x8078
#define C_GL_RGBA           0x1908
#define C_GL_TRIANGLES      0x0004
#define C_GL_UNSIGNED_INT   0x1405

/* ---- funcoes do GL desktop ---- */
#define GLFN(ret, name, args) static ret (WGL *d_##name) args;
GLFN(void, glAlphaFunc, (unsigned, float))
GLFN(void, glBindTexture, (unsigned, unsigned))
GLFN(void, glBlendFunc, (unsigned, unsigned))
GLFN(void, glClear, (unsigned))
GLFN(void, glClearColor, (float, float, float, float))
GLFN(void, glClearDepth, (double))
GLFN(void, glClearStencil, (int))
GLFN(void, glColor4f, (float, float, float, float))
GLFN(void, glColor4ub, (unsigned char, unsigned char, unsigned char, unsigned char))
GLFN(void, glColorMask, (unsigned char, unsigned char, unsigned char, unsigned char))
GLFN(void, glColorPointer, (int, unsigned, int, const void *))
GLFN(void, glCopyTexImage2D, (unsigned, int, unsigned, int, int, int, int, int))
GLFN(void, glCopyTexSubImage2D, (unsigned, int, int, int, int, int, int, int))
GLFN(void, glCullFace, (unsigned))
GLFN(void, glDeleteTextures, (int, const unsigned *))
GLFN(void, glDepthFunc, (unsigned))
GLFN(void, glDepthMask, (unsigned char))
GLFN(void, glDepthRange, (double, double))
GLFN(void, glDisable, (unsigned))
GLFN(void, glDisableClientState, (unsigned))
GLFN(void, glDrawArrays, (unsigned, int, int))
GLFN(void, glDrawElements, (unsigned, int, unsigned, const void *))
GLFN(void, glEnable, (unsigned))
GLFN(void, glEnableClientState, (unsigned))
GLFN(void, glFinish, (void))
GLFN(void, glFlush, (void))
GLFN(void, glFogf, (unsigned, float))
GLFN(void, glFogfv, (unsigned, const float *))
GLFN(void, glFogi, (unsigned, int))
GLFN(void, glFrontFace, (unsigned))
GLFN(void, glFrustum, (double, double, double, double, double, double))
GLFN(void, glGenTextures, (int, unsigned *))
GLFN(unsigned, glGetError, (void))
GLFN(void, glGetIntegerv, (unsigned, int *))
GLFN(void, glHint, (unsigned, unsigned))
GLFN(void, glLightModelf, (unsigned, float))
GLFN(void, glLightModelfv, (unsigned, const float *))
GLFN(void, glLightf, (unsigned, unsigned, float))
GLFN(void, glLightfv, (unsigned, unsigned, const float *))
GLFN(void, glLineWidth, (float))
GLFN(void, glLoadIdentity, (void))
GLFN(void, glLoadMatrixf, (const float *))
GLFN(void, glMaterialf, (unsigned, unsigned, float))
GLFN(void, glMaterialfv, (unsigned, unsigned, const float *))
GLFN(void, glMatrixMode, (unsigned))
GLFN(void, glMultMatrixf, (const float *))
GLFN(void, glNormal3f, (float, float, float))
GLFN(void, glNormalPointer, (unsigned, int, const void *))
GLFN(void, glOrtho, (double, double, double, double, double, double))
GLFN(void, glPixelStorei, (unsigned, int))
GLFN(void, glPointSize, (float))
GLFN(void, glPolygonOffset, (float, float))
GLFN(void, glPopMatrix, (void))
GLFN(void, glPushMatrix, (void))
GLFN(void, glReadPixels, (int, int, int, int, unsigned, unsigned, void *))
GLFN(void, glRotatef, (float, float, float, float))
GLFN(void, glScalef, (float, float, float))
GLFN(void, glScissor, (int, int, int, int))
GLFN(void, glShadeModel, (unsigned))
GLFN(void, glStencilFunc, (unsigned, int, unsigned))
GLFN(void, glStencilMask, (unsigned))
GLFN(void, glStencilOp, (unsigned, unsigned, unsigned))
GLFN(void, glTexCoordPointer, (int, unsigned, int, const void *))
GLFN(void, glTexEnvf, (unsigned, unsigned, float))
GLFN(void, glTexEnvfv, (unsigned, unsigned, const float *))
GLFN(void, glTexEnvi, (unsigned, unsigned, int))
GLFN(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *))
GLFN(void, glTexParameterf, (unsigned, unsigned, float))
GLFN(void, glTexParameteri, (unsigned, unsigned, int))
GLFN(void, glTexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *))
GLFN(void, glTranslatef, (float, float, float))
GLFN(void, glVertexPointer, (int, unsigned, int, const void *))
GLFN(void, glViewport, (int, int, int, int))
GLFN(void, glActiveTexture, (unsigned))
GLFN(void, glClientActiveTexture, (unsigned))
#undef GLFN

static HMODULE g_gl;
static int g_loaded;

static void *glsym(const char *n)
{
    void *p = (void *)wglGetProcAddress(n);
    if (!p || p == (void *)1 || p == (void *)2 || p == (void *)3 || p == (void *)-1)
        p = (void *)GetProcAddress(g_gl, n);
    return p;
}

static void gl_load(void)
{
    if (g_loaded)
        return;
    g_gl = LoadLibraryA("opengl32.dll");
#define L(n) d_##n = (void *)glsym(#n)
    L(glAlphaFunc); L(glBindTexture); L(glBlendFunc); L(glClear); L(glClearColor); L(glClearDepth);
    L(glClearStencil); L(glColor4f); L(glColor4ub); L(glColorMask); L(glColorPointer);
    L(glCopyTexImage2D); L(glCopyTexSubImage2D); L(glCullFace); L(glDeleteTextures); L(glDepthFunc);
    L(glDepthMask); L(glDepthRange); L(glDisable); L(glDisableClientState); L(glDrawArrays);
    L(glDrawElements); L(glEnable); L(glEnableClientState); L(glFinish); L(glFlush); L(glFogf);
    L(glFogfv); L(glFogi); L(glFrontFace); L(glFrustum); L(glGenTextures); L(glGetError);
    L(glGetIntegerv); L(glHint); L(glLightModelf); L(glLightModelfv); L(glLightf); L(glLightfv);
    L(glLineWidth); L(glLoadIdentity); L(glLoadMatrixf); L(glMaterialf); L(glMaterialfv);
    L(glMatrixMode); L(glMultMatrixf); L(glNormal3f); L(glNormalPointer); L(glOrtho);
    L(glPixelStorei); L(glPointSize); L(glPolygonOffset); L(glPopMatrix); L(glPushMatrix);
    L(glReadPixels); L(glRotatef); L(glScalef); L(glScissor); L(glShadeModel); L(glStencilFunc);
    L(glStencilMask); L(glStencilOp); L(glTexCoordPointer); L(glTexEnvf); L(glTexEnvfv);
    L(glTexEnvi); L(glTexImage2D); L(glTexParameterf); L(glTexParameteri); L(glTexSubImage2D);
    L(glTranslatef); L(glVertexPointer); L(glViewport); L(glActiveTexture); L(glClientActiveTexture);
#undef L
    g_loaded = 1;
}

/* ---------------------------------------------------------------- EGL ---- */
typedef struct
{
    HWND hwnd;
    HDC hdc;
    int w, h;
} ZSurf;

static ZSurf g_surf;
static HGLRC g_ctx;
static int g_eglerr = 0x3000;

static LRESULT CALLBACK zwndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CLOSE)
        return 0; /* o simulador manda no ciclo de vida do applet */
    return DefWindowProcA(h, m, w, l);
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

int EGL_Init(void *shell) { (void)shell; return 0; }
void EGL_Release(void) {}
int GLES_Init(void *shell) { (void)shell; return 0; }
void GLES_Release(void) {}
void *EGL_GetEGLInterfacePtr(void) { return NULL; }
void *EGL_GetQEGLInterfacePtr(void) { return NULL; }

void *eglGetDisplay(void *native) { (void)native; return (void *)1; }
int eglInitialize(void *d, int *maj, int *min)
{
    (void)d;
    if (maj) *maj = 1;
    if (min) *min = 1;
    return 1;
}
int eglTerminate(void *d) { (void)d; return 1; }
int eglGetError(void) { int e = g_eglerr; g_eglerr = 0x3000; return e; }
int eglGetConfigs(void *d, void **cfg, int n, int *num)
{
    (void)d;
    if (cfg && n > 0) cfg[0] = (void *)1;
    if (num) *num = 1;
    return 1;
}
int eglChooseConfig(void *d, const int *attr, void **cfg, int n, int *num)
{
    (void)attr;
    return eglGetConfigs(d, cfg, n, num);
}

void *eglCreateWindowSurface(void *d, void *cfg, void *win, const int *attr)
{
    static int reg;
    PIXELFORMATDESCRIPTOR pfd;
    RECT r;
    int w = 640, h = 480, pf;
    (void)d; (void)cfg; (void)win; (void)attr;
    if (g_surf.hwnd)
        return (void *)&g_surf;
    if (!reg) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = zwndproc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
        wc.lpszClassName = "ZGLW";
        wc.style = CS_OWNDC;
        RegisterClassA(&wc);
        reg = 1;
    }
    r.left = r.top = 0; r.right = w; r.bottom = h;
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION, FALSE);
    g_surf.hwnd = CreateWindowA("ZGLW", "Sonic Adventure (BREW Simulator + GL shim)",
                                WS_OVERLAPPED | WS_CAPTION | WS_VISIBLE, 40, 40,
                                r.right - r.left, r.bottom - r.top, NULL, NULL,
                                GetModuleHandleA(NULL), NULL);
    if (!g_surf.hwnd) { g_eglerr = 0x300B; return NULL; }
    g_surf.hdc = GetDC(g_surf.hwnd);
    g_surf.w = w; g_surf.h = h;
    memset(&pfd, 0, sizeof pfd);
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 24;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pf = ChoosePixelFormat(g_surf.hdc, &pfd);
    if (!pf || !SetPixelFormat(g_surf.hdc, pf, &pfd)) { g_eglerr = 0x3003; return NULL; }
    ShowWindow(g_surf.hwnd, SW_SHOWNA);
    pump();
    return (void *)&g_surf;
}

void *eglCreateContext(void *d, void *cfg, void *share, const int *attr)
{
    (void)d; (void)cfg; (void)share; (void)attr;
    if (!g_surf.hdc) { g_eglerr = 0x3009; return NULL; }
    g_ctx = wglCreateContext(g_surf.hdc);
    if (!g_ctx) { g_eglerr = 0x3009; return NULL; }
    return (void *)g_ctx;
}

int eglMakeCurrent(void *d, void *dr, void *rd, void *ctx)
{
    (void)d; (void)dr; (void)rd;
    if (!ctx)
        return wglMakeCurrent(NULL, NULL) ? 1 : 0;
    if (!wglMakeCurrent(g_surf.hdc, (HGLRC)ctx)) { g_eglerr = 0x3006; return 0; }
    gl_load();
    return 1;
}

int eglSwapBuffers(void *d, void *s)
{
    (void)d; (void)s;
    SwapBuffers(g_surf.hdc);
    pump();
    return 1;
}
int eglDestroyContext(void *d, void *c)
{
    (void)d;
    if (c) wglDeleteContext((HGLRC)c);
    g_ctx = NULL;
    return 1;
}
int eglDestroySurface(void *d, void *s)
{
    (void)d; (void)s;
    if (g_surf.hwnd) {
        ReleaseDC(g_surf.hwnd, g_surf.hdc);
        DestroyWindow(g_surf.hwnd);
    }
    memset(&g_surf, 0, sizeof g_surf);
    return 1;
}
void *eglGetCurrentDisplay(void) { return (void *)1; }
int eglQuerySurface(void *d, void *s, int attr, int *v)
{
    (void)d;
    if (!v) return 0;
    if (attr == 0x3056) *v = ((ZSurf *)s)->h;      /* EGL_HEIGHT */
    else if (attr == 0x3057) *v = ((ZSurf *)s)->w; /* EGL_WIDTH */
    else *v = 0;
    return 1;
}
const char *eglQueryString(void *d, int name)
{
    (void)d; (void)name;
    return "";
}
void (*eglGetProcAddress(const char *procname))(void)
{
    (void)procname;
    return NULL; /* sem VBO/extensoes: o port usa arrays de cliente */
}

/* ----------------------------------------------------------- GLES 1.x ---- */
static float fx(int v) { return (float)v * (1.0f / 65536.0f); }

/* estado dos arrays de cliente (para converter GL_FIXED no draw) */
typedef struct
{
    int on, size, stride;
    unsigned type;
    const void *ptr;
} ZArr;
static ZArr a_v, a_c, a_t, a_n;
static float *tmp[4];
static size_t tmpcap[4];

static float *tmpbuf(int i, size_t n)
{
    if (tmpcap[i] < n) {
        tmp[i] = (float *)realloc(tmp[i], n * sizeof(float));
        tmpcap[i] = n;
    }
    return tmp[i];
}

static void bind_array(int slot, ZArr *a, int first, int count, int isvert)
{
    const unsigned char *base;
    int i, k, stride, esz;
    float *f;
    if (a->type != C_GL_FIXED) {
        if (slot == 0) d_glVertexPointer(a->size, a->type, a->stride, a->ptr);
        else if (slot == 1) d_glColorPointer(a->size, a->type, a->stride, a->ptr);
        else if (slot == 2) d_glTexCoordPointer(a->size, a->type, a->stride, a->ptr);
        else d_glNormalPointer(a->type, a->stride, a->ptr);
        return;
    }
    (void)isvert;
    esz = 4 * a->size;
    stride = a->stride ? a->stride : esz;
    base = (const unsigned char *)a->ptr;
    f = tmpbuf(slot, (size_t)(first + count) * a->size);
    for (i = first; i < first + count; i++) {
        const int *s = (const int *)(base + (size_t)i * stride);
        for (k = 0; k < a->size; k++)
            f[(size_t)i * a->size + k] = fx(s[k]);
    }
    if (slot == 0) d_glVertexPointer(a->size, C_GL_FLOAT, 0, f);
    else if (slot == 1) d_glColorPointer(a->size, C_GL_FLOAT, 0, f);
    else if (slot == 2) d_glTexCoordPointer(a->size, C_GL_FLOAT, 0, f);
    else d_glNormalPointer(C_GL_FLOAT, 0, f);
}

static void bind_all(int first, int count)
{
    if (a_v.on) bind_array(0, &a_v, first, count, 1);
    if (a_c.on) bind_array(1, &a_c, first, count, 0);
    if (a_t.on) bind_array(2, &a_t, first, count, 0);
    if (a_n.on) bind_array(3, &a_n, first, count, 0);
}

void glVertexPointer(int size, unsigned type, int stride, const void *p)
{
    a_v.size = size; a_v.type = type; a_v.stride = stride; a_v.ptr = p;
}
void glColorPointer(int size, unsigned type, int stride, const void *p)
{
    a_c.size = size; a_c.type = type; a_c.stride = stride; a_c.ptr = p;
}
void glTexCoordPointer(int size, unsigned type, int stride, const void *p)
{
    a_t.size = size; a_t.type = type; a_t.stride = stride; a_t.ptr = p;
}
void glNormalPointer(unsigned type, int stride, const void *p)
{
    a_n.size = 3; a_n.type = type; a_n.stride = stride; a_n.ptr = p;
}
void glEnableClientState(unsigned a)
{
    if (a == C_GL_VERTEX_ARRAY) a_v.on = 1;
    else if (a == C_GL_COLOR_ARRAY) a_c.on = 1;
    else if (a == C_GL_TEXCOORD_ARRAY) a_t.on = 1;
    else if (a == C_GL_NORMAL_ARRAY) a_n.on = 1;
    d_glEnableClientState(a);
}
void glDisableClientState(unsigned a)
{
    if (a == C_GL_VERTEX_ARRAY) a_v.on = 0;
    else if (a == C_GL_COLOR_ARRAY) a_c.on = 0;
    else if (a == C_GL_TEXCOORD_ARRAY) a_t.on = 0;
    else if (a == C_GL_NORMAL_ARRAY) a_n.on = 0;
    d_glDisableClientState(a);
}
void glDrawArrays(unsigned mode, int first, int count)
{
    bind_all(first, count);
    d_glDrawArrays(mode, first, count);
}
void glDrawElements(unsigned mode, int count, unsigned type, const void *idx)
{
    int i, mx = 0;
    for (i = 0; i < count; i++) {
        int v = type == C_GL_UNSIGNED_BYTE ? ((const unsigned char *)idx)[i]
                                           : ((const unsigned short *)idx)[i];
        if (v > mx) mx = v;
    }
    bind_all(0, mx + 1);
    d_glDrawElements(mode, count, type, idx);
}

/* simples */
void glAlphaFuncx(unsigned f, int r) { d_glAlphaFunc(f, fx(r)); }
void glAlphaFunc(unsigned f, float r) { d_glAlphaFunc(f, r); }
void glBindTexture(unsigned t, unsigned n) { d_glBindTexture(t, n); }
void glBlendFunc(unsigned s, unsigned d) { d_glBlendFunc(s, d); }
void glClear(unsigned m) { d_glClear(m); }
void glClearColor(float r, float g, float b, float a) { d_glClearColor(r, g, b, a); }
void glClearColorx(int r, int g, int b, int a) { d_glClearColor(fx(r), fx(g), fx(b), fx(a)); }
void glClearDepthx(int d) { d_glClearDepth(fx(d)); }
void glClearDepthf(float d) { d_glClearDepth(d); }
void glClearStencil(int s) { d_glClearStencil(s); }
void glColor4x(int r, int g, int b, int a) { d_glColor4f(fx(r), fx(g), fx(b), fx(a)); }
void glColor4f(float r, float g, float b, float a) { d_glColor4f(r, g, b, a); }
void glColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) { d_glColor4ub(r, g, b, a); }
void glColorMask(unsigned char r, unsigned char g, unsigned char b, unsigned char a) { d_glColorMask(r, g, b, a); }
void glCullFace(unsigned m) { d_glCullFace(m); }
void glDeleteTextures(int n, const unsigned *t) { d_glDeleteTextures(n, t); }
void glDepthFunc(unsigned f) { d_glDepthFunc(f); }
void glDepthMask(unsigned char f) { d_glDepthMask(f); }
void glDepthRangex(int n, int f) { d_glDepthRange(fx(n), fx(f)); }
void glDepthRangef(float n, float f) { d_glDepthRange(n, f); }
void glDisable(unsigned c) { d_glDisable(c); }
void glEnable(unsigned c) { d_glEnable(c); }
void glFinish(void) { d_glFinish(); }
void glFlush(void) { d_glFlush(); }
void glFrontFace(unsigned m) { d_glFrontFace(m); }
void glGenTextures(int n, unsigned *t) { d_glGenTextures(n, t); }
unsigned glGetError(void) { return d_glGetError(); }
void glGetIntegerv(unsigned p, int *v) { d_glGetIntegerv(p, v); }
void glHint(unsigned t, unsigned m) { d_glHint(t, m); }
void glLineWidthx(int w) { d_glLineWidth(fx(w)); }
void glLineWidth(float w) { d_glLineWidth(w); }
void glLoadIdentity(void) { d_glLoadIdentity(); }
void glMatrixMode(unsigned m) { d_glMatrixMode(m); }
void glPixelStorei(unsigned p, int v) { d_glPixelStorei(p, v); }
void glPointSizex(int s) { d_glPointSize(fx(s)); }
void glPointSize(float s) { d_glPointSize(s); }
void glPolygonOffsetx(int f, int u) { d_glPolygonOffset(fx(f), fx(u)); }
void glPopMatrix(void) { d_glPopMatrix(); }
void glPushMatrix(void) { d_glPushMatrix(); }
void glReadPixels(int x, int y, int w, int h, unsigned f, unsigned t, void *p) { d_glReadPixels(x, y, w, h, f, t, p); }
void glScissor(int x, int y, int w, int h) { d_glScissor(x, y, w, h); }
void glShadeModel(unsigned m) { d_glShadeModel(m); }
void glStencilFunc(unsigned f, int r, unsigned m) { d_glStencilFunc(f, r, m); }
void glStencilMask(unsigned m) { d_glStencilMask(m); }
void glStencilOp(unsigned a, unsigned b, unsigned c) { d_glStencilOp(a, b, c); }
void glViewport(int x, int y, int w, int h) { d_glViewport(x, y, w, h); }
void glActiveTexture(unsigned t) { if (d_glActiveTexture) d_glActiveTexture(t); }
void glClientActiveTexture(unsigned t) { if (d_glClientActiveTexture) d_glClientActiveTexture(t); }
void glCopyTexImage2D(unsigned t, int l, unsigned f, int x, int y, int w, int h, int b) { d_glCopyTexImage2D(t, l, f, x, y, w, h, b); }
void glCopyTexSubImage2D(unsigned t, int l, int xo, int yo, int x, int y, int w, int h) { d_glCopyTexSubImage2D(t, l, xo, yo, x, y, w, h); }

/* matrizes */
void glLoadMatrixx(const int *m)
{
    float f[16]; int i;
    for (i = 0; i < 16; i++) f[i] = fx(m[i]);
    d_glLoadMatrixf(f);
}
void glMultMatrixx(const int *m)
{
    float f[16]; int i;
    for (i = 0; i < 16; i++) f[i] = fx(m[i]);
    d_glMultMatrixf(f);
}
void glLoadMatrixf(const float *m) { d_glLoadMatrixf(m); }
void glMultMatrixf(const float *m) { d_glMultMatrixf(m); }
void glTranslatex(int x, int y, int z) { d_glTranslatef(fx(x), fx(y), fx(z)); }
void glTranslatef(float x, float y, float z) { d_glTranslatef(x, y, z); }
void glScalex(int x, int y, int z) { d_glScalef(fx(x), fx(y), fx(z)); }
void glScalef(float x, float y, float z) { d_glScalef(x, y, z); }
void glRotatex(int a, int x, int y, int z) { d_glRotatef(fx(a), fx(x), fx(y), fx(z)); }
void glRotatef(float a, float x, float y, float z) { d_glRotatef(a, x, y, z); }
void glFrustumx(int l, int r, int b, int t, int n, int f) { d_glFrustum(fx(l), fx(r), fx(b), fx(t), fx(n), fx(f)); }
void glFrustumf(float l, float r, float b, float t, float n, float f) { d_glFrustum(l, r, b, t, n, f); }
void glOrthox(int l, int r, int b, int t, int n, int f) { d_glOrtho(fx(l), fx(r), fx(b), fx(t), fx(n), fx(f)); }
void glOrthof(float l, float r, float b, float t, float n, float f) { d_glOrtho(l, r, b, t, n, f); }

/* neblina / luz / material: enums passam crus, escalares e cores sao fixed->float */
#define C_GL_FOG_MODE     0x0B65
#define C_GL_FOG_DENSITY  0x0B62
#define C_GL_FOG_START    0x0B63
#define C_GL_FOG_END      0x0B64
#define C_GL_FOG_COLOR    0x0B66
void glFogx(unsigned p, int v)
{
    if (p == C_GL_FOG_MODE) d_glFogi(p, v);
    else d_glFogf(p, fx(v));
}
void glFogf(unsigned p, float v) { d_glFogf(p, v); }
void glFogxv(unsigned p, const int *v)
{
    if (p == C_GL_FOG_COLOR) {
        float c[4]; int i;
        for (i = 0; i < 4; i++) c[i] = fx(v[i]);
        d_glFogfv(p, c);
    } else glFogx(p, v[0]);
}
void glFogfv(unsigned p, const float *v) { d_glFogfv(p, v); }
void glLightModelx(unsigned p, int v) { d_glLightModelf(p, fx(v)); }
void glLightModelxv(unsigned p, const int *v)
{
    float c[4]; int i;
    for (i = 0; i < 4; i++) c[i] = fx(v[i]);
    d_glLightModelfv(p, c);
}
void glLightx(unsigned l, unsigned p, int v) { d_glLightf(l, p, fx(v)); }
void glLightxv(unsigned l, unsigned p, const int *v)
{
    float c[4]; int i, n = (p == 0x1203 /* POSITION */ || p == 0x1201 || p == 0x1200 || p == 0x1202) ? 4 : 3;
    if (p == 0x1204) n = 3;
    for (i = 0; i < n; i++) c[i] = fx(v[i]);
    d_glLightfv(l, p, c);
}
void glMaterialx(unsigned f, unsigned p, int v) { d_glMaterialf(f, p, fx(v)); }
void glMaterialxv(unsigned f, unsigned p, const int *v)
{
    float c[4]; int i, n = p == 0x1601 /* SHININESS */ ? 1 : 4;
    for (i = 0; i < n; i++) c[i] = fx(v[i]);
    d_glMaterialfv(f, p, c);
}
void glNormal3x(int x, int y, int z) { d_glNormal3f(fx(x), fx(y), fx(z)); }

/* texturas */
#define C_GL_TEXTURE_ENV_MODE  0x2200
#define C_GL_TEXTURE_ENV_COLOR 0x2201
void glTexEnvx(unsigned t, unsigned p, int v)
{
    if (p == C_GL_TEXTURE_ENV_MODE) d_glTexEnvi(t, p, v);
    else d_glTexEnvf(t, p, fx(v));
}
void glTexEnvi(unsigned t, unsigned p, int v) { d_glTexEnvi(t, p, v); }
void glTexEnvf(unsigned t, unsigned p, float v) { d_glTexEnvf(t, p, v); }
void glTexEnvxv(unsigned t, unsigned p, const int *v)
{
    if (p == C_GL_TEXTURE_ENV_COLOR) {
        float c[4]; int i;
        for (i = 0; i < 4; i++) c[i] = fx(v[i]);
        d_glTexEnvfv(t, p, c);
    } else glTexEnvx(t, p, v[0]);
}
void glTexParameterx(unsigned t, unsigned p, int v) { d_glTexParameteri(t, p, v); }
void glTexParameteri(unsigned t, unsigned p, int v) { d_glTexParameteri(t, p, v); }
void glTexParameterf(unsigned t, unsigned p, float v) { d_glTexParameterf(t, p, v); }
void glTexParameterxv(unsigned t, unsigned p, const int *v) { d_glTexParameteri(t, p, v[0]); }
void glTexImage2D(unsigned t, int l, int f, int w, int h, int b, unsigned fmt, unsigned type, const void *p)
{
    d_glTexImage2D(t, l, f, w, h, b, fmt, type, p);
}
void glTexSubImage2D(unsigned t, int l, int x, int y, int w, int h, unsigned fmt, unsigned type, const void *p)
{
    d_glTexSubImage2D(t, l, x, y, w, h, fmt, type, p);
}

/* paletizadas OES (0x8B90..0x8B99): decodifica para RGBA8 e sobe como textura normal */
static unsigned pal_rgba(const unsigned char *e, int fmt)
{
    unsigned r, g, b, a;
    switch (fmt) {
    case 0: case 5: r = e[0]; g = e[1]; b = e[2]; a = 255; break;                 /* RGB8 */
    case 1: case 6: r = e[0]; g = e[1]; b = e[2]; a = e[3]; break;                /* RGBA8 */
    case 2: case 7: { unsigned v = e[0] | (e[1] << 8);                            /* R5G6B5 */
        r = ((v >> 11) & 31) * 255 / 31; g = ((v >> 5) & 63) * 255 / 63; b = (v & 31) * 255 / 31; a = 255; break; }
    case 3: case 8: { unsigned v = e[0] | (e[1] << 8);                            /* RGBA4 */
        r = ((v >> 12) & 15) * 17; g = ((v >> 8) & 15) * 17; b = ((v >> 4) & 15) * 17; a = (v & 15) * 17; break; }
    default: { unsigned v = e[0] | (e[1] << 8);                                   /* RGB5_A1 */
        r = ((v >> 11) & 31) * 255 / 31; g = ((v >> 6) & 31) * 255 / 31; b = ((v >> 1) & 31) * 255 / 31; a = (v & 1) * 255; break; }
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}
static int pal_esz(int fmt)
{
    static const int sz[5] = {3, 4, 2, 2, 2};
    return sz[fmt % 5];
}
void glCompressedTexImage2D(unsigned t, int level, unsigned ifmt, int w, int h, int border, int size, const void *data)
{
    static int warned;
    (void)border;
    if (ifmt >= 0x8B90 && ifmt <= 0x8B99) {
        int fmt = (int)(ifmt - 0x8B90);
        int bits4 = fmt < 5;
        int esz = pal_esz(fmt), n = bits4 ? 16 : 256, nl = level < 0 ? 1 - level : 1, l;
        const unsigned char *pal = (const unsigned char *)data, *idx = pal + (size_t)n * esz;
        unsigned pl[256];
        int i;
        (void)size;
        for (i = 0; i < n; i++)
            pl[i] = pal_rgba(pal + (size_t)i * esz, fmt);
        for (l = 0; l < nl; l++) {
            int lw = w >> l, lh = h >> l, x, y;
            unsigned *out;
            if (lw < 1) lw = 1;
            if (lh < 1) lh = 1;
            out = (unsigned *)malloc((size_t)lw * lh * 4);
            for (y = 0; y < lh; y++)
                for (x = 0; x < lw; x++) {
                    size_t p = (size_t)y * lw + x;
                    unsigned v = bits4 ? ((p & 1) ? (idx[p >> 1] >> 4) : (idx[p >> 1] & 15)) : idx[p];
                    out[p] = pl[v];
                }
            d_glTexImage2D(t, level < 0 ? l : level, C_GL_RGBA, lw, lh, 0, C_GL_RGBA, C_GL_UNSIGNED_BYTE, out);
            free(out);
            idx += bits4 ? ((size_t)lw * lh + 1) / 2 : (size_t)lw * lh;
        }
        return;
    }
    if (!warned) {
        warned = 1;
        fprintf(stderr, "zglw: formato comprimido 0x%x nao suportado\n", ifmt);
    }
}

const unsigned char *glGetString(unsigned name)
{
    switch (name) {
    case 0x1F00: return (const unsigned char *)"zglw";
    case 0x1F01: return (const unsigned char *)"GL ES-CM shim on wgl";
    case 0x1F02: return (const unsigned char *)"OpenGL ES-CM 1.1 zglw";
    default: return (const unsigned char *)"";
    }
}
