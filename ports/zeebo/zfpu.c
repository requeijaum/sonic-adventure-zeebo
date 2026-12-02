/* As operacoes de FPU do SH-4 que o jogo le (FTRV, FIPR, FMAC e as comparacoes), no ARM sem FPU.
 * engine/numeric/fast.c da os bits exatos do console, em inteiros: ~16% das instrucoes do 3D
 * (dot, sa_ftrv, sa_fipr). O port nao precisa dos bits do console: aqui sao as contas diretas
 * em float (soft-float do ARM). Diferem do console no ultimo bit em casos raros (FMAC e
 * FTRV do console acumulam sem arredondar entre os produtos) */
#include <stdint.h>

float sa_fmac(float f0, float fm, float fn)
{
    return f0 * fm + fn;
}

float sa_fipr(const float a[4], const float b[4])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

void sa_ftrv(const float m[16], const float v[4], float out[4])
{
    float v0 = v[0], v1 = v[1], v2 = v[2], v3 = v[3];
    union {
        float f;
        uint32_t u;
    } w;
    float r0, r1, r2, r3;

    w.f = v3;
    r0 = m[0] * v0 + m[4] * v1 + m[8] * v2;
    r1 = m[1] * v0 + m[5] * v1 + m[9] * v2;
    r2 = m[2] * v0 + m[6] * v1 + m[10] * v2;
    r3 = m[3] * v0 + m[7] * v1 + m[11] * v2;
    if (w.u == 0x3f800000u) { /* ponto: w = 1 */
        r0 += m[12];
        r1 += m[13];
        r2 += m[14];
        r3 += m[15];
    } else if ((w.u << 1) != 0) {
        r0 += m[12] * v3;
        r1 += m[13] * v3;
        r2 += m[14] * v3;
        r3 += m[15] * v3;
    } /* w = 0 (vetor): nada a somar */
    out[0] = r0;
    out[1] = r1;
    out[2] = r2;
    out[3] = r3;
}

int32_t sa_fcmp_gt(float a, float b)
{
    return a > b;
}

int32_t sa_fcmp_eq(float a, float b)
{
    return a == b;
}

float sqrtf(float x);
float zmath_rsqrtf_fast(float x);
void sa_fsca(uint32_t angle, float out[2]);

/* FSQRT do console e IEEE (raiz exata) */
float sa_fsqrt(float a)
{
    union {
        float f;
        uint32_t u;
    } r;

    r.f = a;
    if ((r.u & 0x80000000u) != 0 && (r.u << 1) != 0) {
        r.u = 0x7fc00000u; /* NaN */
        return r.f;
    }
    return sqrtf(a);
}

/* FSRRA: 1/raiz em inteiros UMULL (~24 bits, sem sqrtf nem __aeabi_fdiv: ~15x mais rapida) */
float sa_fsrra(float a)
{
    return zmath_rsqrtf_fast(a);
}

/* Primitivas quentes do Ninja em C/inteiro direto sobre native_xmtrx() e NJS_MATRIX:
 * substitui os wrappers de asm.o (f__nj*) que copiavam bancos de registradores SH-4 emulados
 * na memoria (0x013e0da0/0x013e0dec) a cada chamada (incluindo f__njInvertMatrix de 19 KB!). */
float *native_xmtrx(void);
extern int32_t _max_stack_size_;
extern int32_t _stack_size_;
extern float (*_nj_current_matrix_ptr_)[16];

typedef struct {
    float x, y, z;
} zp3_t;

void njCalcPoint(void *m, zp3_t *src, zp3_t *dst)
{
    const float *x = m != 0 ? (const float *)m : native_xmtrx();
    float px = src->x, py = src->y, pz = src->z;

    dst->x = x[0] * px + x[4] * py + x[8] * pz + x[12];
    dst->y = x[1] * px + x[5] * py + x[9] * pz + x[13];
    dst->z = x[2] * px + x[6] * py + x[10] * pz + x[14];
}

int32_t njPushMatrix(float (*m)[16])
{
    float (*top)[16] = _nj_current_matrix_ptr_;
    float *xm;
    int i;

    if (_stack_size_ >= _max_stack_size_) {
        return 0;
    }
    _stack_size_++;
    xm = native_xmtrx();
    for (i = 0; i < 16; i++) {
        (*top)[i] = xm[i];
    }
    _nj_current_matrix_ptr_ = top + 1;
    if (m != 0) {
        for (i = 0; i < 16; i++) {
            xm[i] = (*m)[i];
        }
    } else {
        /* Contrato do sdk/ninja/njPushMatrix.c: quando m == NULL, XMTRX tambem
         * e gravado no novo slot (*_nj_current_matrix_ptr_). */
        for (i = 0; i < 16; i++) {
            (*(top + 1))[i] = xm[i];
        }
    }
    return 1;
}

int32_t njPopMatrix(uint32_t n)
{
    uint32_t depth = (uint32_t)_stack_size_ - n;
    float (*src)[16];
    float *xm;
    int i;

    if (depth == 0) {
        return 0;
    }
    _stack_size_ = (int32_t)depth;
    src = _nj_current_matrix_ptr_ - n;
    _nj_current_matrix_ptr_ = src;
    xm = native_xmtrx();
    for (i = 0; i < 16; i++) {
        xm[i] = (*src)[i];
    }
    return 1;
}

void njGetTranslation(float (*m)[16], zp3_t *p)
{
    const float *x = m != 0 ? *m : native_xmtrx();

    p->x = x[12];
    p->y = x[13];
    p->z = x[14];
}

void njTranslate(float (*m)[16], float tx, float ty, float tz)
{
    float *x = m != 0 ? *m : native_xmtrx();

    x[12] += x[0] * tx + x[4] * ty + x[8] * tz;
    x[13] += x[1] * tx + x[5] * ty + x[9] * tz;
    x[14] += x[2] * tx + x[6] * ty + x[10] * tz;
    x[15] += x[3] * tx + x[7] * ty + x[11] * tz;
}

void njTranslateV(float (*m)[16], const zp3_t *v)
{
    njTranslate(m, v->x, v->y, v->z);
}

void njScale(float (*m)[16], float sx, float sy, float sz)
{
    float *x = m != 0 ? *m : native_xmtrx();

    x[0] *= sx; x[1] *= sx; x[2] *= sx; x[3] *= sx;
    x[4] *= sy; x[5] *= sy; x[6] *= sy; x[7] *= sy;
    x[8] *= sz; x[9] *= sz; x[10] *= sz; x[11] *= sz;
}

void njScaleV(float (*m)[16], const zp3_t *v)
{
    njScale(m, v->x, v->y, v->z);
}

float njSin(int32_t n)
{
    float p[2];

    sa_fsca((uint32_t)(uint16_t)n, p);
    return p[0];
}

float njCos(int32_t n)
{
    float p[2];

    sa_fsca((uint32_t)(uint16_t)n, p);
    return p[1];
}

float njSqrt(float n)
{
    union { float f; uint32_t u; } v;

    v.f = n;
    if ((v.u & 0x80000000u) != 0 && (v.u << 1) != 0) {
        v.u &= 0x7fffffffu;
        v.f = sqrtf(v.f);
        v.u ^= 0x80000000u;
        return v.f;
    }
    return sqrtf(n);
}

float njInvertSqrt(float n)
{
    union { float f; uint32_t u; } v;

    v.f = n;
    if ((v.u & 0x80000000u) != 0 && (v.u << 1) != 0) {
        v.u &= 0x7fffffffu;
        v.f = zmath_rsqrtf_fast(v.f);
        v.u ^= 0x80000000u;
        return v.f;
    }
    return zmath_rsqrtf_fast(n);
}

float njInnerProduct(const zp3_t *v1, const zp3_t *v2)
{
    return v1->x * v2->x + v1->y * v2->y + v1->z * v2->z;
}

float njScalor2(const zp3_t *v)
{
    return v->x * v->x + v->y * v->y + v->z * v->z;
}

float njScalor(const zp3_t *v)
{
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}

float njUnitVector(zp3_t *v)
{
    float vx = v->x, vy = v->y, vz = v->z;
    float sq = vx * vx + vy * vy + vz * vz;
    float inv;

    if (sq == 0.0f) {
        return 0.0f;
    }
    inv = zmath_rsqrtf_fast(sq);
    v->x = vx * inv;
    v->y = vy * inv;
    v->z = vz * inv;
    return sq * inv;
}

float njDetMatrix(float (*mat)[16])
{
    const float *m = mat != 0 ? *mat : native_xmtrx();

    if (m[3] == 0.0f && m[7] == 0.0f && m[11] == 0.0f && m[15] == 1.0f) {
        return m[0] * (m[5] * m[10] - m[9] * m[6]) -
               m[4] * (m[1] * m[10] - m[9] * m[2]) +
               m[8] * (m[1] * m[6] - m[5] * m[2]);
    }
    {
        float s0 = m[0] * m[5] - m[4] * m[1];
        float s1 = m[0] * m[9] - m[8] * m[1];
        float s2 = m[0] * m[13] - m[12] * m[1];
        float s3 = m[4] * m[9] - m[8] * m[5];
        float s4 = m[4] * m[13] - m[12] * m[5];
        float s5 = m[8] * m[13] - m[12] * m[9];
        float c5 = m[10] * m[15] - m[14] * m[11];
        float c4 = m[6] * m[15] - m[14] * m[7];
        float c3 = m[6] * m[11] - m[10] * m[7];
        float c2 = m[2] * m[15] - m[14] * m[3];
        float c1 = m[2] * m[11] - m[10] * m[3];
        float c0 = m[2] * m[7] - m[6] * m[3];

        return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    }
}

int32_t njInvertMatrix(float (*mat)[16])
{
    float *m = mat != 0 ? *mat : native_xmtrx();
    int i;

    /* Caminho rapido afim 3x4 (100% das matrizes de ossos/weld/camera do SA1):
     * ~35 operacoes em vez dos 19.128 bytes do f__njInvertMatrix emulado! */
    if (m[3] == 0.0f && m[7] == 0.0f && m[11] == 0.0f && m[15] == 1.0f) {
        float c00 = m[5] * m[10] - m[9] * m[6];
        float c01 = m[9] * m[2] - m[1] * m[10];
        float c02 = m[1] * m[6] - m[5] * m[2];
        float det = m[0] * c00 + m[4] * c01 + m[8] * c02;
        float inv_d, r0, r1, r2, r4, r5, r6, r8, r9, r10, tx, ty, tz;

        if (det == 0.0f) {
            for (i = 0; i < 16; i++) m[i] = 3.4e38f;
            return 0;
        }
        inv_d = 1.0f / det;
        r0 = c00 * inv_d;
        r1 = c01 * inv_d;
        r2 = c02 * inv_d;
        r4 = (m[8] * m[6] - m[4] * m[10]) * inv_d;
        r5 = (m[0] * m[10] - m[8] * m[2]) * inv_d;
        r6 = (m[4] * m[2] - m[0] * m[6]) * inv_d;
        r8 = (m[4] * m[9] - m[8] * m[5]) * inv_d;
        r9 = (m[8] * m[1] - m[0] * m[9]) * inv_d;
        r10 = (m[0] * m[5] - m[4] * m[1]) * inv_d;
        tx = m[12]; ty = m[13]; tz = m[14];
        m[0] = r0;  m[1] = r1;  m[2] = r2;   m[3] = 0.0f;
        m[4] = r4;  m[5] = r5;  m[6] = r6;   m[7] = 0.0f;
        m[8] = r8;  m[9] = r9;  m[10] = r10; m[11] = 0.0f;
        m[12] = -(r0 * tx + r4 * ty + r8 * tz);
        m[13] = -(r1 * tx + r5 * ty + r9 * tz);
        m[14] = -(r2 * tx + r6 * ty + r10 * tz);
        m[15] = 1.0f;
        return 1;
    }
    {
        float s0 = m[0] * m[5] - m[4] * m[1];
        float s1 = m[0] * m[9] - m[8] * m[1];
        float s2 = m[0] * m[13] - m[12] * m[1];
        float s3 = m[4] * m[9] - m[8] * m[5];
        float s4 = m[4] * m[13] - m[12] * m[5];
        float s5 = m[8] * m[13] - m[12] * m[9];
        float c5 = m[10] * m[15] - m[14] * m[11];
        float c4 = m[6] * m[15] - m[14] * m[7];
        float c3 = m[6] * m[11] - m[10] * m[7];
        float c2 = m[2] * m[15] - m[14] * m[3];
        float c1 = m[2] * m[11] - m[10] * m[3];
        float c0 = m[2] * m[7] - m[6] * m[3];
        float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
        float inv_d, out[16];

        if (det == 0.0f) {
            for (i = 0; i < 16; i++) m[i] = 3.4e38f;
            return 0;
        }
        inv_d = 1.0f / det;
        out[0] = (m[5] * c5 - m[9] * c4 + m[13] * c3) * inv_d;
        out[1] = (-m[1] * c5 + m[9] * c2 - m[13] * c1) * inv_d;
        out[2] = (m[1] * c4 - m[5] * c2 + m[13] * c0) * inv_d;
        out[3] = (-m[1] * c3 + m[5] * c1 - m[9] * c0) * inv_d;
        out[4] = (-m[4] * c5 + m[8] * c4 - m[12] * c3) * inv_d;
        out[5] = (m[0] * c5 - m[8] * c2 + m[12] * c1) * inv_d;
        out[6] = (-m[0] * c4 + m[4] * c2 - m[12] * c0) * inv_d;
        out[7] = (m[0] * c3 - m[4] * c1 + m[8] * c0) * inv_d;
        out[8] = (m[7] * s5 - m[11] * s4 + m[15] * s3) * inv_d;
        out[9] = (-m[3] * s5 + m[11] * s2 - m[15] * s1) * inv_d;
        out[10] = (m[3] * s4 - m[7] * s2 + m[15] * s0) * inv_d;
        out[11] = (-m[3] * s3 + m[7] * s1 - m[11] * s0) * inv_d;
        out[12] = (-m[6] * s5 + m[10] * s4 - m[14] * s3) * inv_d;
        out[13] = (m[2] * s5 - m[10] * s2 + m[14] * s1) * inv_d;
        out[14] = (-m[2] * s4 + m[6] * s2 - m[14] * s0) * inv_d;
        out[15] = (m[2] * s3 - m[6] * s1 + m[10] * s0) * inv_d;
        for (i = 0; i < 16; i++) m[i] = out[i];
        return 1;
    }
}
