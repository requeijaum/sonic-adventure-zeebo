/* As operacoes de FPU do SH-4 que o jogo le (FTRV, FIPR, FMAC e as comparacoes), no ARM sem FPU,
 * mais as substituicoes nativas ARM1136EJ-S (ARMv6 + DSP, 0 VFP) de 44 pontos de entrada que
 * antes saltavam no emulador de banco de registradores SH-4 em asm.o (f__*). */
#include <stdint.h>
#include "zarm11_asm.h"

/* Ablation A1 of the demo investigation (build with ZEXACT=1; never in the release): during a recorded demo
 * the four SH-4 operations below run engine/numeric's bit-exact versions (exact_*, renamed in game.mk);
 * everywhere else, and in the release, they stay the cheap float forms. */
#ifdef ZEEBO_EXACT_DEMO
extern int32_t demo_playing;
float exact_fmac(float f0, float fm, float fn);
float exact_fipr(const float a[4], const float b[4]);
void exact_ftrv(const float m[16], const float v[4], float out[4]);
float exact_fsrra(float a);
#define FAST(n) fast_##n
#ifdef ZEEBO_EXACT_ALWAYS
#define EXACT_ON() 1
#else
#define EXACT_ON() (demo_playing != 0)
#endif
#if ZEEBO_EXACT_DEMO >= 2
/* A2: the vector helpers the game's SH-4 asm builds from FIPR, FTRV and FSRRA (sdk/ninja/*.c) take the
 * exact forms too while a demo plays */
float sa_fipr(const float a[4], const float b[4]);
void sa_ftrv(const float m[16], const float v[4], float out[4]);
float sa_fsrra(float a);
float sa_fsqrt(float a);
#define DEMO_EXACT2() EXACT_ON()
#endif
#else
#define FAST(n) sa_##n
#endif
#ifndef DEMO_EXACT2
#define DEMO_EXACT2() 0
#endif

float FAST(fmac)(float f0, float fm, float fn)
{
    return f0 * fm + fn;
}

float FAST(fipr)(const float a[4], const float b[4])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

void FAST(ftrv)(const float m[16], const float v[4], float out[4])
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
float asinf(float x);
float acosf(float x);
float floorf(float x);
float modff(float x, float *iptr);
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
float FAST(fsrra)(float a)
{
    return zmath_rsqrtf_fast(a);
}

/* Globais e tipos do Ninja / SA1 */
float *native_xmtrx(void);
extern int32_t _max_stack_size_;
extern int32_t _stack_size_;
extern int32_t _nj_matrix_flag_;
extern float (*_nj_base_matrix_ptr_)[16];
extern float (*_nj_current_matrix_ptr_)[16];
extern float _unit_matrix_[16];
extern float _nj_view_matrix_[16];
extern float _nj_camera_matrix_[16];
extern float _nj_near_clip_;
extern float _nj_far_clip_;
extern float _nj_scr_aspect_x_;
extern float _nj_scr_aspect_y_;
extern uint32_t draw_palettes[];
extern int32_t demo_playing;
int zstrip_anim_mode(void);

typedef struct {
    float dist;
    float w, h;
    float cx, cy;
} zscreen_t;
extern zscreen_t _nj_screen_;

typedef struct {
    float x, y, z;
} zp3_t;

typedef struct {
    float x, y;
} zp2_t;

typedef struct {
    float a, r, g, b;
} zargb_t;

typedef struct {
    zp3_t p;
    zp3_t v;
} zplane_t;

typedef struct {
    float m[16];
    float px, py, pz;
    float vx, vy, vz;
    int32_t roll;
    float apx, apy, apz;
    float avx, avy, avz;
    int32_t aroll;
} zview_t;
extern zview_t *_nj_view_;

typedef struct {
    float px, py, pz;
    float vx, vy, vz;
    int32_t roll;
    int32_t ang;
    float n_clip;
    float f_clip;
    zp3_t lx, ly;
} zcam_t;

void njRotate(float (*m)[16], const zp3_t *v, int32_t ang);
void njRotateX(float (*m)[16], int32_t ang);
void njRotateY(float (*m)[16], int32_t ang);
void njRotateZ(float (*m)[16], int32_t ang);
void njMultiMatrix(float (*m)[16], const float (*n)[16]);
void njUnitMatrix(float (*m)[16]);
void njCalcVector(float (*m)[16], const zp3_t *vs, zp3_t *vd);

void njCalcPoint(void *m, zp3_t *src, zp3_t *dst)
{
    const float *x = m != 0 ? (const float *)m : native_xmtrx();
    float px = src->x, py = src->y, pz = src->z;

#ifdef ZEEBO_EXACT_DEMO
    if (DEMO_EXACT2()) {
        float in[4] = {px, py, pz, 1.0f}, out[4];

        sa_ftrv(x, in, out);
        dst->x = out[0];
        dst->y = out[1];
        dst->z = out[2];
        return;
    }
#endif

    dst->x = x[0] * px + x[4] * py + x[8] * pz + x[12];
    dst->y = x[1] * px + x[5] * py + x[9] * pz + x[13];
    dst->z = x[2] * px + x[6] * py + x[10] * pz + x[14];
}

#ifndef ZEEBO_SDK_VECTOR
void matrix_calc_point(zp3_t *point)
{
    const float *x = native_xmtrx();
    float px = point->x, py = point->y, pz = point->z;

#ifdef ZEEBO_EXACT_DEMO
    if (DEMO_EXACT2()) {
        float in[4] = {px, py, pz, 1.0f}, out[4];

        sa_ftrv(x, in, out);
        point->x = out[0];
        point->y = out[1];
        point->z = out[2];
        return;
    }
#endif

    point->x = x[0] * px + x[4] * py + x[8] * pz + x[12];
    point->y = x[1] * px + x[5] * py + x[9] * pz + x[13];
    point->z = x[2] * px + x[6] * py + x[10] * pz + x[14];
}
#endif

int32_t matrix_load_parent(void)
{
    zarm11_copy_mat16(native_xmtrx(), _nj_current_matrix_ptr_ - 1);
    return 1;
}

int32_t njPushMatrix(float (*m)[16])
{
    float (*top)[16] = _nj_current_matrix_ptr_;
    float *xm;

    if (_stack_size_ >= _max_stack_size_) {
        return 0;
    }
    _stack_size_++;
    xm = native_xmtrx();
    zarm11_copy_mat16(*top, xm);
    _nj_current_matrix_ptr_ = top + 1;
    if (m != 0) {
        zarm11_copy_mat16(xm, *m);
    } else {
        /* Contrato do sdk/ninja/njPushMatrix.c: quando m == NULL, XMTRX tambem
         * e gravado no novo slot (*_nj_current_matrix_ptr_). */
        zarm11_copy_mat16(*(top + 1), xm);
    }
    return 1;
}

int32_t njPopMatrix(uint32_t n)
{
    uint32_t depth = (uint32_t)_stack_size_ - n;
    float (*src)[16];

    if (depth == 0) {
        return 0;
    }
    _stack_size_ = (int32_t)depth;
    src = _nj_current_matrix_ptr_ - n;
    _nj_current_matrix_ptr_ = src;
    zarm11_copy_mat16(native_xmtrx(), *src);
    return 1;
}

void njInitMatrix(float (*m)[16], int32_t n, int32_t flag)
{
    float *xm = native_xmtrx();

    _stack_size_ = 1;
    _max_stack_size_ = n;
    _nj_matrix_flag_ = flag;
    _nj_current_matrix_ptr_ = m;
    _nj_base_matrix_ptr_ = m;
    zarm11_copy_mat16(*m, _unit_matrix_);
    (*m)[0] = -(*m)[0];
    (*m)[5] = -(*m)[5];
    zarm11_copy_mat16(xm, *m);
}

void njGetTranslation(float (*m)[16], zp3_t *p)
{
    const float *x = m != 0 ? *m : native_xmtrx();

    p->x = x[12];
    p->y = x[13];
    p->z = x[14];
}

#ifndef ZEEBO_SDK_MATRIX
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
#endif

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

float njTan(int32_t n)
{
    float p[2];

    sa_fsca((uint32_t)(uint16_t)n, p);
    return p[0] / p[1];
}

float FracInt;

float njFraction(float n)
{
    return modff(n, &FracInt);
}

float njRoundOff(float n)
{
    if (n < 0.0f) {
        return -floorf(-n);
    }
    return floorf(n);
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
#ifdef ZEEBO_EXACT_DEMO
    if (DEMO_EXACT2()) {
        float a[4] = {v1->x, v1->y, v1->z, 0.0f}, b[4] = {v2->x, v2->y, v2->z, 0.0f};

        return sa_fipr(a, b);
    }
#endif
    return v1->x * v2->x + v1->y * v2->y + v1->z * v2->z;
}

float njScalor2(const zp3_t *v)
{
#ifdef ZEEBO_EXACT_DEMO
    if (DEMO_EXACT2()) {
        float a[4] = {v->x, v->y, v->z, 0.0f};

        return sa_fipr(a, a);
    }
#endif
    return v->x * v->x + v->y * v->y + v->z * v->z;
}

float njScalor(const zp3_t *v)
{
#ifdef ZEEBO_EXACT_DEMO
    if (DEMO_EXACT2()) {
        float a[4] = {v->x, v->y, v->z, 0.0f};

        return sa_fsqrt(sa_fipr(a, a));
    }
#endif
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}

float njUnitVector(zp3_t *v)
{
    float vx = v->x, vy = v->y, vz = v->z;
#ifdef ZEEBO_EXACT_DEMO
    if (DEMO_EXACT2()) {
        float a[4] = {vx, vy, vz, 0.0f};
        float sq = sa_fipr(a, a);
        float inv = sa_fsrra(sq);

        v->x = vx * inv;
        v->y = vy * inv;
        v->z = vz * inv;
        return inv * sq;
    }
#endif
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

/* Primitivas vetoriais e de distancia de math.src / vector.src / mesh.src */
#ifndef ZEEBO_SDK_VECTOR
float vector_inner_product(zp3_t *a, zp3_t *b)
{
    return a->x * b->x + a->y * b->y + a->z * b->z;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_inner_product_across(zp3_t *a, zp3_t *b)
{
    return a->x * b->x + a->z * b->z;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_dot_from(zp3_t *from, zp3_t *a, zp3_t *b)
{
    float fx = from->x, fy = from->y, fz = from->z;
    return (a->x - fx) * (b->x - fx) +
           (a->y - fy) * (b->y - fy) +
           (a->z - fz) * (b->z - fz);
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_length_squared(float x, float y, float z)
{
    return x * x + y * y + z * z;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float squared_length(float x, float y, float z, float w)
{
    return x * x + y * y + z * z + w * w;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_magnitude(zp3_t *v)
{
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_magnitude_across(zp3_t *v)
{
    return sqrtf(v->x * v->x + v->z * v->z);
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_unit(zp3_t *v, zp3_t *out)
{
    float vx = v->x, vy = v->y, vz = v->z;
    float scale = zmath_rsqrtf_fast(vx * vx + vy * vy + vz * vz);

    out->x = vx * scale;
    out->y = vy * scale;
    out->z = vz * scale;
    return scale;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float vector_unit_across(zp3_t *v, zp3_t *out)
{
    float vx = v->x, vz = v->z;
    float scale = zmath_rsqrtf_fast(vx * vx + vz * vz);

    out->x = vx * scale;
    out->y = 0.0f;
    out->z = vz * scale;
    return scale;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float point_distance_squared(zp3_t *from, zp3_t *to)
{
    float dx = from->x - to->x;
    float dy = from->y - to->y;
    float dz = to->z - from->z;
    return dx * dx + dy * dy + dz * dz;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float point_distance_squared_across(zp3_t *from, zp3_t *to)
{
    float dx = from->x - to->x;
    float dz = to->z - from->z;
    return dx * dx + dz * dz;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float mesh_point_distance2_across(zp3_t *from, zp3_t *to)
{
    float dx = from->x - to->x;
    float dz = from->z - to->z;
    return dx * dx + dz * dz;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float point_distance(zp3_t *from, zp3_t *to)
{
    return sqrtf(point_distance_squared(from, to));
}
#endif

#ifndef ZEEBO_SDK_VECTOR
float point_distance_across(zp3_t *from, zp3_t *to)
{
    return sqrtf(point_distance_squared_across(from, to));
}
#endif

#ifndef ZEEBO_SDK_VECTOR
void point_project_centered(zp3_t *pos, zp3_t *out)
{
    float z = pos->z;
    float scale = _nj_screen_.dist / z;

    out->z = z;
    out->y = _nj_scr_aspect_y_ * scale * pos->y;
    out->x = _nj_scr_aspect_x_ * scale * pos->x;
}
#endif

void njProjectScreen(float (*m)[16], zp3_t *p3, zp2_t *p2)
{
    const float *x = m != 0 ? *m : native_xmtrx();
    float px = p3->x, py = p3->y, pz = p3->z;
    float vx = x[0] * px + x[4] * py + x[8] * pz + x[12];
    float vy = x[1] * px + x[5] * py + x[9] * pz + x[13];
    float vz = x[2] * px + x[6] * py + x[10] * pz + x[14];
    float inv_z = 1.0f / vz;
    float dist = _nj_screen_.dist;

    p2->x = _nj_screen_.cx + dist * vx * inv_z * _nj_scr_aspect_x_;
    p2->y = _nj_screen_.cy + dist * vy * inv_z * _nj_scr_aspect_y_;
}

/* Tabelas exatas de math.src para angle_arc_tan2 e angle_arc_sin */
static const int16_t zatan_table[514] = {
    0,    20,   40,   61,   81,   101,  122,  142,  162,  183,  203,  224,
    244,  264,  285,  305,  325,  346,  366,  386,  407,  427,  447,  468,
    488,  508,  529,  549,  569,  590,  610,  630,  651,  671,  691,  711,
    732,  752,  772,  792,  813,  833,  853,  873,  894,  914,  934,  954,
    974,  995,  1015, 1035, 1055, 1075, 1096, 1116, 1136, 1156, 1176, 1196,
    1216, 1236, 1256, 1277, 1297, 1317, 1337, 1357, 1377, 1397, 1417, 1437,
    1457, 1477, 1497, 1517, 1537, 1556, 1576, 1596, 1616, 1636, 1656, 1676,
    1696, 1715, 1735, 1755, 1775, 1795, 1814, 1834, 1854, 1874, 1893, 1913,
    1933, 1952, 1972, 1992, 2011, 2031, 2051, 2070, 2090, 2109, 2129, 2148,
    2168, 2187, 2207, 2226, 2246, 2265, 2285, 2304, 2323, 2343, 2362, 2381,
    2401, 2420, 2439, 2459, 2478, 2497, 2516, 2536, 2555, 2574, 2593, 2612,
    2631, 2650, 2669, 2688, 2708, 2727, 2746, 2765, 2784, 2802, 2821, 2840,
    2859, 2878, 2897, 2916, 2935, 2953, 2972, 2991, 3010, 3028, 3047, 3066,
    3084, 3103, 3122, 3140, 3159, 3177, 3196, 3214, 3233, 3251, 3270, 3288,
    3307, 3325, 3343, 3362, 3380, 3398, 3416, 3435, 3453, 3471, 3489, 3508,
    3526, 3544, 3562, 3580, 3598, 3616, 3634, 3652, 3670, 3688, 3706, 3724,
    3742, 3759, 3777, 3795, 3813, 3831, 3848, 3866, 3884, 3901, 3919, 3937,
    3954, 3972, 3989, 4007, 4024, 4042, 4059, 4077, 4094, 4112, 4129, 4146,
    4164, 4181, 4198, 4215, 4233, 4250, 4267, 4284, 4301, 4318, 4335, 4352,
    4369, 4386, 4403, 4420, 4437, 4454, 4471, 4488, 4505, 4521, 4538, 4555,
    4572, 4588, 4605, 4622, 4638, 4655, 4671, 4688, 4704, 4721, 4737, 4754,
    4770, 4787, 4803, 4819, 4836, 4852, 4868, 4884, 4901, 4917, 4933, 4949,
    4965, 4981, 4997, 5013, 5029, 5045, 5061, 5077, 5093, 5109, 5125, 5141,
    5156, 5172, 5188, 5204, 5219, 5235, 5251, 5266, 5282, 5297, 5313, 5328,
    5344, 5359, 5375, 5390, 5406, 5421, 5436, 5452, 5467, 5482, 5497, 5513,
    5528, 5543, 5558, 5573, 5588, 5603, 5618, 5633, 5648, 5663, 5678, 5693,
    5708, 5723, 5738, 5752, 5767, 5782, 5797, 5811, 5826, 5841, 5855, 5870,
    5884, 5899, 5913, 5928, 5942, 5957, 5971, 5985, 6000, 6014, 6028, 6043,
    6057, 6071, 6085, 6100, 6114, 6128, 6142, 6156, 6170, 6184, 6198, 6212,
    6226, 6240, 6254, 6268, 6282, 6295, 6309, 6323, 6337, 6350, 6364, 6378,
    6391, 6405, 6419, 6432, 6446, 6459, 6473, 6486, 6500, 6513, 6527, 6540,
    6553, 6567, 6580, 6593, 6606, 6620, 6633, 6646, 6659, 6672, 6685, 6698,
    6711, 6724, 6737, 6750, 6763, 6776, 6789, 6802, 6815, 6828, 6841, 6853,
    6866, 6879, 6892, 6904, 6917, 6930, 6942, 6955, 6967, 6980, 6992, 7005,
    7017, 7030, 7042, 7055, 7067, 7079, 7092, 7104, 7116, 7129, 7141, 7153,
    7165, 7177, 7190, 7202, 7214, 7226, 7238, 7250, 7262, 7274, 7286, 7298,
    7310, 7322, 7333, 7345, 7357, 7369, 7381, 7392, 7404, 7416, 7428, 7439,
    7451, 7462, 7474, 7486, 7497, 7509, 7520, 7532, 7543, 7555, 7566, 7577,
    7589, 7600, 7611, 7623, 7634, 7645, 7657, 7668, 7679, 7690, 7701, 7712,
    7724, 7735, 7746, 7757, 7768, 7779, 7790, 7801, 7812, 7823, 7833, 7844,
    7855, 7866, 7877, 7888, 7898, 7909, 7920, 7931, 7941, 7952, 7963, 7973,
    7984, 7994, 8005, 8015, 8026, 8036, 8047, 8057, 8068, 8078, 8089, 8099,
    8109, 8120, 8130, 8140, 8151, 8161, 8171, 8181, 8192, 9
};

static const int16_t zasin_table[514] = {
    -16384, -15461, -15078, -14785, -14537, -14318, -14120, -13938, -13769,
    -13609, -13458, -13314, -13177, -13045, -12918, -12795, -12676, -12560,
    -12448, -12339, -12233, -12129, -12027, -11928, -11830, -11735, -11641,
    -11549, -11459, -11370, -11283, -11197, -11112, -11028, -10946, -10865,
    -10784, -10705, -10627, -10550, -10474, -10398, -10323, -10250, -10176,
    -10104, -10033, -9962,  -9891,  -9822,  -9753,  -9685,  -9617,  -9550,
    -9483,  -9417,  -9352,  -9287,  -9222,  -9158,  -9094,  -9031,  -8969,
    -8906,  -8845,  -8783,  -8722,  -8662,  -8601,  -8542,  -8482,  -8423,
    -8364,  -8306,  -8248,  -8190,  -8132,  -8075,  -8018,  -7962,  -7906,
    -7850,  -7794,  -7739,  -7683,  -7629,  -7574,  -7520,  -7465,  -7412,
    -7358,  -7305,  -7251,  -7198,  -7146,  -7093,  -7041,  -6989,  -6937,
    -6885,  -6834,  -6782,  -6731,  -6680,  -6630,  -6579,  -6529,  -6479,
    -6429,  -6379,  -6329,  -6280,  -6230,  -6181,  -6132,  -6083,  -6034,
    -5986,  -5937,  -5889,  -5841,  -5793,  -5745,  -5697,  -5650,  -5602,
    -5555,  -5507,  -5460,  -5413,  -5366,  -5320,  -5273,  -5227,  -5180,
    -5134,  -5088,  -5042,  -4996,  -4950,  -4904,  -4858,  -4813,  -4767,
    -4722,  -4677,  -4632,  -4587,  -4542,  -4497,  -4452,  -4407,  -4363,
    -4318,  -4274,  -4229,  -4185,  -4141,  -4096,  -4052,  -4008,  -3964,
    -3921,  -3877,  -3833,  -3790,  -3746,  -3703,  -3659,  -3616,  -3572,
    -3529,  -3486,  -3443,  -3400,  -3357,  -3314,  -3271,  -3228,  -3186,
    -3143,  -3100,  -3058,  -3015,  -2973,  -2930,  -2888,  -2846,  -2803,
    -2761,  -2719,  -2677,  -2635,  -2592,  -2550,  -2509,  -2467,  -2425,
    -2383,  -2341,  -2299,  -2258,  -2216,  -2174,  -2133,  -2091,  -2049,
    -2008,  -1966,  -1925,  -1883,  -1842,  -1801,  -1759,  -1718,  -1677,
    -1635,  -1594,  -1553,  -1512,  -1471,  -1430,  -1388,  -1347,  -1306,
    -1265,  -1224,  -1183,  -1142,  -1101,  -1060,  -1019,  -978,   -937,
    -896,   -856,   -815,   -774,   -733,   -692,   -651,   -611,   -570,
    -529,   -488,   -447,   -407,   -366,   -325,   -284,   -243,   -203,
    -162,   -121,   -80,    -40,    0,      41,     81,     122,    163,
    204,    244,    285,    326,    367,    408,    448,    489,    530,
    571,    612,    652,    693,    734,    775,    816,    857,    897,
    938,    979,    1020,   1061,   1102,   1143,   1184,   1225,   1266,
    1307,   1348,   1389,   1431,   1472,   1513,   1554,   1595,   1636,
    1678,   1719,   1760,   1802,   1843,   1884,   1926,   1967,   2009,
    2050,   2092,   2134,   2175,   2217,   2259,   2300,   2342,   2384,
    2426,   2468,   2510,   2551,   2593,   2636,   2678,   2720,   2762,
    2804,   2847,   2889,   2931,   2974,   3016,   3059,   3101,   3144,
    3187,   3229,   3272,   3315,   3358,   3401,   3444,   3487,   3530,
    3573,   3617,   3660,   3704,   3747,   3791,   3834,   3878,   3922,
    3965,   4009,   4053,   4097,   4142,   4186,   4230,   4275,   4319,
    4364,   4408,   4453,   4498,   4543,   4588,   4633,   4678,   4723,
    4768,   4814,   4859,   4905,   4951,   4997,   5043,   5089,   5135,
    5181,   5228,   5274,   5321,   5367,   5414,   5461,   5508,   5556,
    5603,   5651,   5698,   5746,   5794,   5842,   5890,   5938,   5987,
    6035,   6084,   6133,   6182,   6231,   6281,   6330,   6380,   6430,
    6480,   6530,   6580,   6631,   6681,   6732,   6783,   6835,   6886,
    6938,   6990,   7042,   7094,   7147,   7199,   7252,   7306,   7359,
    7413,   7466,   7521,   7575,   7630,   7684,   7740,   7795,   7851,
    7907,   7963,   8019,   8076,   8133,   8191,   8249,   8307,   8365,
    8424,   8483,   8543,   8602,   8663,   8723,   8784,   8846,   8907,
    8970,   9032,   9095,   9159,   9223,   9288,   9353,   9418,   9484,
    9551,   9618,   9686,   9754,   9823,   9892,   9963,   10034,  10105,
    10177,  10251,  10324,  10399,  10475,  10551,  10628,  10706,  10785,
    10866,  10947,  11029,  11113,  11198,  11284,  11371,  11460,  11550,
    11642,  11736,  11831,  11929,  12028,  12130,  12234,  12340,  12449,
    12561,  12677,  12796,  12919,  13046,  13178,  13315,  13459,  13610,
    13770,  13939,  14121,  14319,  14538,  14786,  15079,  15462,  16384,
    9
};

int32_t angle_arc_tan2(float y, float x)
{
    float ratio, at;
    int32_t entry, angle;
    int octant = 0;

    if (y == 0.0f && x == 0.0f) {
        return (int32_t)0x80000000u;
    }
    if (!(x > 0.0f)) {
        x = __builtin_fabsf(x);
        octant += 4;
    }
    if (!(y > 0.0f)) {
        y = __builtin_fabsf(y);
        octant += 2;
    }
    if (x > y) {
        ratio = y / x;
    } else {
        ratio = x / y;
        octant += 1;
    }
    at = 512.0f * ratio;
    entry = (int32_t)at;
    if (entry < 0) entry = 0;
    if (entry > 512) entry = 512;
    at = at - (float)entry;
    angle = zatan_table[entry] +
            (int32_t)((float)(zatan_table[entry + 1] - zatan_table[entry]) * at + 0.5f);
    switch (octant) {
    case 0:  return angle;
    case 1:  return 0x4000 - angle;
    case 2:  return -angle;
    case 3:  return angle - 0x4000;
    case 4:  return 0x8000 - angle;
    case 5:  return 0x4000 + angle;
    case 6:  return angle - 0x8000;
    default: return -0x4000 - angle;
    }
}

int32_t angle_arc_sin(float sine)
{
    float at;
    int32_t entry;
    const int16_t *read;

    if (sine <= -1.0f) return -16384;
    if (sine >= 1.0f)  return 16384;
    at = 256.0f * sine;
    entry = (int32_t)at;
    read = &zasin_table[256 + entry];
    at = at - (float)entry;
    return read[0] + (int32_t)((float)(read[1] - read[0]) * at);
}

/* Cores e Paletas (math.src + palette.src) */
void color_to_argb(uint32_t color, zargb_t *argb)
{
    argb->b = (float)(int32_t)(color & 0xffu);
    argb->g = (float)(int32_t)((color >> 8) & 0xffu);
    argb->r = (float)(int32_t)((color >> 16) & 0xffu);
    argb->a = (float)(int32_t)(color >> 24);
}

uint32_t color_from_argb(zargb_t *argb)
{
    return ((uint32_t)(int32_t)argb->a << 24) |
           ((uint32_t)(int32_t)argb->r << 16) |
           ((uint32_t)(int32_t)argb->g << 8)  |
           (uint32_t)(int32_t)argb->b;
}

uint32_t color_multiply(uint32_t color, uint32_t by)
{
    return zarm11_color_mul_u32(color, by);
}

void color_to_argb_unit(uint32_t color, zargb_t *argb)
{
    union { uint32_t u; float f; } k;
    k.u = 0x3b808080u; /* PER_255 */
    argb->b = (float)(int32_t)(color & 0xffu) * k.f;
    argb->g = (float)(int32_t)((color >> 8) & 0xffu) * k.f;
    argb->r = (float)(int32_t)((color >> 16) & 0xffu) * k.f;
    argb->a = (float)(int32_t)(color >> 24) * k.f;
}

uint32_t color_from_argb_unit(zargb_t *argb)
{
    return ((uint32_t)(int32_t)(argb->a * 255.0f + 0.5f) << 24) |
           ((uint32_t)(int32_t)(argb->r * 255.0f + 0.5f) << 16) |
           ((uint32_t)(int32_t)(argb->g * 255.0f + 0.5f) << 8)  |
           (uint32_t)(int32_t)(argb->b * 255.0f + 0.5f);
}

uint32_t *palette_get(int palette, int offsets)
{
    uint32_t off = (uint32_t)palette << 9; /* 512 uint32 = 2048 B por paleta */
    if (offsets != 0) {
        off += 1u;
    }
    return &draw_palettes[off];
}

void palette_mix(uint32_t *out, uint32_t *from, uint32_t *to, float share)
{
    int32_t w;
    if (from == to) {
        return;
    }
    w = (int32_t)(share * 256.0f);
    zarm11_palette_mix_256(out, from, to, w);
}

/* Somas ponderadas Catmull-Rom (njMotSrc / njMotLinkSrc / njCameraMotion) */
#ifndef ZEEBO_SDK_VECTOR
void weighted_sum(float *a, float *b, float *c, float *d,
                  float wa, float wb, float wc, float wd, float *out)
{
    float x = a[0] * wa + b[0] * wb + c[0] * wc + d[0] * wd;
    float y = a[1] * wa + b[1] * wb + c[1] * wc + d[1] * wd;
    float z = a[2] * wa + b[2] * wb + c[2] * wc + d[2] * wd;

    out[0] = x;
    out[1] = y;
    out[2] = z;
}
#endif

#ifndef ZEEBO_SDK_VECTOR
void weighted_sum_angles(int32_t *a, int32_t *b, int32_t *c, int32_t *d,
                         float wa, float wb, float wc, float wd, int32_t *out)
{
    if (__builtin_expect(demo_playing == 0 && zstrip_anim_mode() > 0, 0)) {
        zarm11_wsum_angles3_q16(a, b, c, d,
                                zarm11_f2q16(wa), zarm11_f2q16(wb),
                                zarm11_f2q16(wc), zarm11_f2q16(wd), out);
        return;
    }
    {
        int32_t x = (int32_t)((float)a[0] * wa + (float)b[0] * wb + (float)c[0] * wc + (float)d[0] * wd);
        int32_t y = (int32_t)((float)a[1] * wa + (float)b[1] * wb + (float)c[1] * wc + (float)d[1] * wd);
        int32_t z = (int32_t)((float)a[2] * wa + (float)b[2] * wb + (float)c[2] * wc + (float)d[2] * wd);
        out[0] = x;
        out[1] = y;
        out[2] = z;
    }
}
#endif

/* View, Camera, Clip, Mirror e Light do Ninja */
void njClipZ(float n, float f)
{
    if (n > -1.0f) n = -1.0f;
    else if (n < -65535.0f) n = -65535.0f;
    if (f > -1.0f) f = -1.0f;
    else if (f < -65535.0f) f = -65535.0f;
    _nj_near_clip_ = -n;
    _nj_far_clip_ = -f;
}

void njInitView(zview_t *v)
{
    zarm11_copy_mat16(v->m, _unit_matrix_);
    v->px = 0.0f;  v->py = 0.0f;  v->pz = 0.0f;
    v->vx = 0.0f;  v->vy = 0.0f;  v->vz = -1.0f;
    v->roll = 0;
    v->apx = 0.0f; v->apy = 0.0f; v->apz = 0.0f;
    v->avx = 0.0f; v->avy = 0.0f; v->avz = -1.0f;
    v->aroll = 0;
}

void njSetPerspective(int32_t ang)
{
    float t = njTan(ang >> 1);
    _nj_screen_.dist = _nj_screen_.w / (t + t);
}

void njRotateViewXAbsolute(zview_t *v, int32_t ang)
{
    float sc[2], avy, avz;
    if (v == 0) v = _nj_view_;
    sa_fsca((uint32_t)(uint16_t)ang, sc);
    avy = v->avy;
    avz = v->avz;
    v->vx = v->avx;
    v->vz = avz * sc[1] + avy * sc[0];
    v->vy = avy * sc[1] - avz * sc[0];
}

void njRotateViewXRelative(zview_t *v, int32_t ang)
{
    float sc[2], vy, vz;
    if (v == 0) v = _nj_view_;
    sa_fsca((uint32_t)(uint16_t)ang, sc);
    vy = v->vy;
    vz = v->vz;
    v->vz = vz * sc[1] + vy * sc[0];
    v->vy = vy * sc[1] - vz * sc[0];
}

void njRotateViewYRelative(zview_t *v, int32_t ang)
{
    float sc[2], vx, vz;
    if (v == 0) v = _nj_view_;
    sa_fsca((uint32_t)(uint16_t)ang, sc);
    vx = v->vx;
    vz = v->vz;
    v->vx = vx * sc[1] + vz * sc[0];
    v->vz = vz * sc[1] - vx * sc[0];
}

void njRotateViewZAbsolute(zview_t *v, int32_t ang)
{
    if (v == 0) v = _nj_view_;
    v->roll = v->aroll + ang;
}

void njRotateViewZRelative(zview_t *v, int32_t ang)
{
    if (v == 0) v = _nj_view_;
    v->roll += ang;
}

void njTranslateViewAbsolute(zview_t *v, float x, float y, float z)
{
    if (v == 0) v = _nj_view_;
    v->px = v->apx + x;
    v->py = v->apy + y;
    v->pz = v->apz + z;
}

void njTranslateViewRelative(zview_t *v, float x, float y, float z)
{
    if (v == 0) v = _nj_view_;
    v->px += x;
    v->py += y;
    v->pz += z;
}

void njSetCameraAngle(zcam_t *c, int32_t ang)
{
    c->ang = ang;
}

void njRollCameraInterest(zcam_t *c, int32_t ang)
{
    zp3_t dir, tmp;

    c->roll += ang;
    njUnitMatrix(&_nj_camera_matrix_);
    dir.x = c->vx; dir.y = c->vy; dir.z = c->vz;
    njRotate(&_nj_camera_matrix_, &dir, ang);
    tmp = c->lx;
    njCalcVector(&_nj_camera_matrix_, &tmp, &c->lx);
    njUnitVector(&c->lx);
    tmp = c->ly;
    njCalcVector(&_nj_camera_matrix_, &tmp, &c->ly);
    njUnitVector(&c->ly);
}

void njMirror(float (*m)[16], zplane_t *pl)
{
    union { uint32_t u; float f; } rad2ang;
    float vx = pl->v.x, vy = pl->v.y, vz = pl->v.z;
    float inv_yz = zmath_rsqrtf_fast(vy * vy + vz * vz);
    int32_t ax, ay;

    rad2ang.u = 0x4622f986u; /* 10430.380859375f */
    ax = (int32_t)(uint16_t)(int32_t)(asinf(vy * inv_yz) * rad2ang.f);
    ay = (int32_t)(uint16_t)(int32_t)(asinf(vx) * rad2ang.f);
    njTranslate(m, pl->p.x, pl->p.y, pl->p.z);
    njRotateX(m, -ax);
    njRotateY(m, ay);
    njScale(m, 1.0f, 1.0f, -1.0f);
    njRotateY(m, -ay);
    njRotateX(m, ax);
    njTranslate(m, -pl->p.x, -pl->p.y, -pl->p.z);
}

void njSetLightAngle(void *light, int32_t iang, int32_t oang)
{
    uint8_t *b = (uint8_t *)light;
    float sci[2], sco[2];
    uint32_t hi, lo;

    *(int32_t *)(b + 0x140) = iang;
    *(int32_t *)(b + 0x144) = oang;
    sa_fsca((uint32_t)(uint16_t)iang, sci);
    sa_fsca((uint32_t)(uint16_t)oang, sco);
    *(float *)(b + 0x70) = sci[1] * sci[1];
    *(float *)(b + 0x74) = sco[1] * sco[1];
    hi = (uint32_t)(uint16_t)((uint32_t)iang + 0x10000u);
    lo = (uint32_t)(uint16_t)((uint32_t)oang + 0x10000u);
    *(uint32_t *)(b + 0x8c) = (hi << 16) | lo;
}

void njSetLightRange(void *light, float nrang, float frang)
{
    uint8_t *b = (uint8_t *)light;
    float inv = 1.0f / (frang - nrang);

    *(float *)(b + 0x134) = nrang;
    *(float *)(b + 0x138) = frang;
    *(float *)(b + 0x68) = nrang * nrang;
    *(float *)(b + 0x6c) = frang * frang;
    *(float *)(b + 0x78) = inv;
    *(float *)(b + 0x7c) = inv * frang;
}

#ifndef ZEEBO_SDK_MATRIX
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
        zarm11_copy_mat16(m, out);
        return 1;
    }
}
#endif

#ifdef ZEEBO_EXACT_DEMO
float sa_fmac(float f0, float fm, float fn)
{
    return EXACT_ON() ? exact_fmac(f0, fm, fn) : fast_fmac(f0, fm, fn);
}

float sa_fipr(const float a[4], const float b[4])
{
    return EXACT_ON() ? exact_fipr(a, b) : fast_fipr(a, b);
}

void sa_ftrv(const float m[16], const float v[4], float out[4])
{
    if (EXACT_ON()) {
        exact_ftrv(m, v, out);
    } else {
        fast_ftrv(m, v, out);
    }
}

float sa_fsrra(float a)
{
    return EXACT_ON() ? exact_fsrra(a) : fast_fsrra(a);
}
#endif
