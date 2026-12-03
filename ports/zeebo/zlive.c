/* Os modelos 3D do SA1 no sink GLES (zstrip.c).
 *
 * src/draw/model.c (a camada que substitui model.src) entrega cada desenho a
 * sa_present_live; no Dreamcast quem atende é engine/dc/sa1/model.c, que
 * escreve na store queue do PowerVR. Aqui cada ponto do modelo passa pela
 * matriz corrente do Ninja (njCalcPoint), é projetado como o jogo projeta
 * (x' = cx + x * dist * aspect_x / z, z positivo à frente) e vai para o sink
 * como strip de tela, com z = 1/profundidade, igual aos draws 2D.
 *
 * Primeira versão: sem paleta do SA1 (a cor é a difusa do material vezes um
 * Lambert simples com a luz de draw_set_light), sem recorte no near (um
 * triângulo com um ponto atrás do near é descartado), sem culling de face.
 *
 * Também aqui: njEasyDrawObject/njEasyDrawModel (njModelE.c fica fora do
 * build) e sprite_draw_3d (engine/dc/sprite.c usa a store queue). */
#include <kamui.h>
#include <ninja.h>

#include "zstrip.h"
#include "zmath3d.h"

float sqrtf(float);

typedef struct sa_engine sa_engine;
typedef struct sa_draw_live {
    const void *geometry;
    const void *state;
    Uint32 format;
    Uint32 flags;
} sa_draw_live;

void zlog(const char *what, const char *name, int value);
int ztexture_index(const void *surface);
void zlogd(const char *what, const char *name, int value);

extern NJS_SCREEN _nj_screen_;
extern Float _nj_near_clip_;
extern Float _nj_far_clip_;
extern Float _nj_scr_aspect_y_;
extern NJS_TEXLIST *_nj_current_texlist;
extern Uint32 _nj_control_3d_flag_;
extern Uint32 _nj_constant_attr_and_;
extern Uint32 _nj_constant_attr_or_;
extern NJS_VECTOR sa1_live_light;
extern const Uint32 *sa1_live_palette __attribute__((weak));
extern Uint32 port_draws_sent __attribute__((weak));
extern int frame_step __attribute__((weak));
extern int frame_later_draws __attribute__((weak));
extern int port_toggles[3] __attribute__((weak));

/* projeção: o que sa1_live_screen copia */
static Float scale_x = 1.0F, scale_y = 1.0F;

void sa1_live_screen(Float aspect_x, void *scratch)
{
    extern unsigned int zfeat_frame_seq;
    (void)scratch;
    zfeat_frame_seq++;
    if (port_toggles != 0) {
        port_toggles[1] = zstrip_wide_mode() ? 1 : 0;  /* TOGGLE_WIDE */
        port_toggles[2] = zstrip_fps60_mode() ? 1 : 0; /* TOGGLE_FAST */
    }
    scale_x = aspect_x * _nj_screen_.dist;
    scale_y = _nj_scr_aspect_y_ * _nj_screen_.dist;
}

void sa1_live_run(void) {}
void sa1_live_forms(Bool on) { (void)on; }
void sa1_live_forget(void) {}

#define MAX_POINTS 2048

/* cada ponto do modelo em tela; ok = à frente do near */
struct zpoint {
    float x, y, ooz;
    int ok;
    float shade;
    float vx, vy, vz; /* em view space, para o recorte no near */
};
static struct zpoint pts[MAX_POINTS];

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

float *native_xmtrx(void);

/* a luz do jogo muda raramente: |l|^2 e 1/|l| uma vez por mudanca, nao por modelo/face */
static void light_get(NJS_VECTOR *l, float *ll, float *invl)
{
    static unsigned bx, by, bz;
    static float s_ll, s_inv;
    static int have;
    const unsigned *b = (const unsigned *)&sa1_live_light;

    if (!have || b[0] != bx || b[1] != by || b[2] != bz) {
        have = 1;
        bx = b[0];
        by = b[1];
        bz = b[2];
        s_ll = sa1_live_light.x * sa1_live_light.x + sa1_live_light.y * sa1_live_light.y +
               sa1_live_light.z * sa1_live_light.z;
        s_inv = s_ll > 0.0F ? 1.0F / sqrtf(s_ll) : 0.0F;
    }
    *l = sa1_live_light;
    *ll = s_ll;
    *invl = s_inv;
}

/* O desenhador "simple" do Ninja (sdk/ninja/njModelS.c) testa a esfera do modelo com o
 * centro na matriz corrente; no Dreamcast isso e uma funcao em assembly SH-4, que aqui
 * nao existe e virava uma armadilha que devolvia 0 sem escrever a saida: o centro ficava
 * com lixo, o teste de visao descartava o modelo e a cena saia preta (Zero, Twinkle). */
void SimpleCalcModelMatrix(NJS_POINT3 *out, NJS_POINT3 *from)
{
    const float *m = native_xmtrx();
    float x = from->x, y = from->y, z = from->z;

    out->x = m[0] * x + m[4] * y + m[8] * z + m[12];
    out->y = m[1] * x + m[5] * y + m[9] * z + m[13];
    out->z = m[2] * x + m[6] * y + m[10] * z + m[14];
}

static void project_model(const NJS_MODEL *model)
{
    const float *m = native_xmtrx();
    int i;
    int n = model->nbPoint < MAX_POINTS ? model->nbPoint : MAX_POINTS;
    NJS_VECTOR l;
    float ll, invl;

    light_get(&l, &ll, &invl);
    if (model->nbPoint > MAX_POINTS) {
        static int most;

        if (model->nbPoint > most) { /* os strips acima de MAX_POINTS somem */
            most = model->nbPoint;
            zlog("vlive", "modelo com pontos demais", most);
        }
    }
    for (i = 0; i < n; i++) {
        NJS_POINT3 v;
        struct zpoint *p = &pts[i];

        {
            const NJS_POINT3 *q = &model->points[i];

            /* ftrv: a matriz corrente em colunas (native_xmtrx), inline em
             * vez de uma chamada por ponto */
            v.x = m[0] * q->x + m[4] * q->y + m[8] * q->z + m[12];
            v.y = m[1] * q->x + m[5] * q->y + m[9] * q->z + m[13];
            v.z = m[2] * q->x + m[6] * q->y + m[10] * q->z + m[14];
        }
        p->vx = v.x;
        p->vy = v.y;
        p->vz = v.z;
        p->ok = v.z > _nj_near_clip_;
        if (p->ok) {
            float inv = 1.0F / v.z;

            p->ooz = inv;
            p->x = _nj_screen_.cx + v.x * scale_x * inv;
            p->y = _nj_screen_.cy + v.y * scale_y * inv;
        }
        p->shade = 1.0F;
        if (model->normals != NULL && ll > 0.0F) {
            NJS_VECTOR nv;
            float d;

            const NJS_VECTOR *n = &model->normals[i];

            nv.x = m[0] * n->x + m[4] * n->y + m[8] * n->z;
            nv.y = m[1] * n->x + m[5] * n->y + m[9] * n->z;
            nv.z = m[2] * n->x + m[6] * n->y + m[10] * n->z;
            d = -(nv.x * l.x + nv.y * l.y + nv.z * l.z);
            p->shade = 0.45F + 0.55F * clampf(d * invl, 0.0F, 1.0F);
        }
    }
}

static Uint32 material_flags(const NJS_MATERIAL *m)
{
    Uint32 f = m->attrflags;

    if (_nj_control_3d_flag_ & NJD_CONTROL_3D_CONSTANT_ATTR) {
        f = (f & _nj_constant_attr_and_) | _nj_constant_attr_or_;
    }
    return f;
}

/* liga a textura n do texlist corrente (como njSetTextureNum, sem o PVR) */
static unsigned zl_vbind_oob, zl_vbind_null;

static int bind_texture(Uint32 n)
{
    NJS_TEXMEMLIST *mem;

    static int shown;

    if (_nj_current_texlist == NULL || n >= _nj_current_texlist->nbTexture) {
        zl_vbind_oob++;
        if (shown < 30) {
            shown++;
            zlog("vbind", _nj_current_texlist == NULL ? "sem texlist" : "n fora", (int)n);
        }
        return 0;
    }
    mem = (NJS_TEXMEMLIST *)_nj_current_texlist->textures[n].texaddr;
    if (mem == NULL) {
        zl_vbind_null++;
        if (shown < 30) {
            shown++;
            zlog("vbind", "textura nao carregada", (int)n | ((int)_nj_current_texlist->nbTexture << 16));
        }
        return 0;
    }
    if (_nj_current_texlist->nbTexture == 90 && n == 1) {
        static int shown1;

        if (shown1 < 3) {
            static const char *const bn[3] = {"b0", "b1", "b2"};

            zlog("vlive", bn[shown1], ztexture_index(&mem->texinfo.texsurface));
            shown1++;
        }
    }
    zstrip_tex_select(ztexture_index(&mem->texinfo.texsurface));
    return 1;
}

/* USE_ALPHA com mistura alfa/1-alfa e tudo alfa 255 (material, sem cor por vertice, textura sem
 * texel translucido) sai igual a um opaco: o jogo liga USE_ALPHA em quase todo material, e o
 * caminho de CPU dos translucidos (projeta, sombreia e ordena em float) custava ~25% do tempo */

static Uint32 mat_color(const NJS_MATERIAL *mat, Uint32 flags, int textured);

/* 0 = opaco de fato; senao o motivo (2 cor por vertice, 3 mistura, 4 alfa do difuso, 5 material
 * constante, 6 textura com alfa ou ausente) */
static int alpha_opaque(const NJS_MODEL *model, const NJS_MESHSET *ms, Uint32 flags, int *cutout)
{
    const NJS_MATERIAL *mat = &model->mats[ms->type_matId & 0x3fff];
    int fast = zstrip_fast_alpha();

    if (((flags >> 29) & 7) != 4 || ((flags >> 26) & 7) != 5) {
        return 3; /* preserva aditivos (GL_ONE: lasers, halos, faiscas) */
    }
    if (!fast && ms->vertcolor != NULL) {
        return 2;
    }
    /* o alfa final do material (o difuso, ou o do jogo com CONSTANT/OFFSET_MATERIAL) */
    {
        Uint32 ma = mat_color(mat, flags, 0) >> 24;

        if (fast) {
            if (ma < 96u) {
                return 4; /* mantem fade-outs suaves reais */
            }
        } else if (ma != 0xffu) {
            return 4;
        }
    }
    if (flags & NJD_FLAG_USE_TEXTURE) {
        Uint32 n = mat->attr_texId & 0xffff;
        NJS_TEXMEMLIST *mem;

        if (_nj_current_texlist == NULL || n >= _nj_current_texlist->nbTexture) {
            return 9;
        }
        mem = (NJS_TEXMEMLIST *)_nj_current_texlist->textures[n].texaddr;
        if (mem == NULL) {
            return 8;
        }
        {
            int cls = zstrip_tex_opaque(ztexture_index(&mem->texinfo.texsurface));

            if (cls == 1 && !fast && ms->vertcolor == NULL) {
                return 0;
            }
            if (cls == 2) {
                *cutout = fast ? 2 : 1;
                return 0;
            }
            if (cls != 0) {
                return 0;
            }
            if (fast) {
                *cutout = 2; /* Fast-Alpha PS1: recorte 1-bit sem GL_BLEND e sem sort */
                return 0;
            }
        }
        return 6;
    }
    if (ms->vertcolor != NULL) {
        return 2;
    }
    if ((mat_color(mat, flags, 0) >> 24) != 0xffu) {
        return 4;
    }
    return 0;
}

/* a cor-base de um material, como _njDrawModelSub monta _nj_light_material_:
 * o difuso, ou a constante do jogo (CONSTANT_MATERIAL) ou somada a ele
 * (OFFSET_MATERIAL); textura com CONSTANT_TEXTURE_MATERIAL parte de branco; e
 * um material que ignora a luz com textura sai branco, só com o alfa */
static Uint32 mat_color(const NJS_MATERIAL *mat, Uint32 flags, int textured)
{
    extern NJS_ARGB _nj_constant_material_;
    float c[4]; /* a r g b em 0..1 */
    Uint32 d = mat->diffuse.color;
    Uint32 out = 0;
    int i;

    /* o caso comum (sem material constante e sem textura que ignora a luz) devolve o difuso:
     * antes as quatro conversoes para float rodavam em todo meshset mesmo assim */
    if (!(_nj_control_3d_flag_ & (NJD_CONTROL_3D_CONSTANT_MATERIAL |
                                  NJD_CONTROL_3D_OFFSET_MATERIAL |
                                  NJD_CONTROL_3D_CONSTANT_TEXTURE_MATERIAL)) &&
        !(textured && (flags & NJD_FLAG_IGNORE_LIGHT))) {
        return d;
    }
    c[0] = (float)(d >> 24) * (1.0F / 255.0F);
    c[1] = (float)((d >> 16) & 0xff) * (1.0F / 255.0F);
    c[2] = (float)((d >> 8) & 0xff) * (1.0F / 255.0F);
    c[3] = (float)(d & 0xff) * (1.0F / 255.0F);
    if (!(_nj_control_3d_flag_ & (NJD_CONTROL_3D_CONSTANT_MATERIAL |
                                  NJD_CONTROL_3D_OFFSET_MATERIAL |
                                  NJD_CONTROL_3D_CONSTANT_TEXTURE_MATERIAL)) &&
        !(textured && (flags & NJD_FLAG_IGNORE_LIGHT))) {
        return d;
    }
    if (textured && (_nj_control_3d_flag_ & NJD_CONTROL_3D_CONSTANT_TEXTURE_MATERIAL)) {
        c[1] = c[2] = c[3] = 1.0F;
    }
    if (_nj_control_3d_flag_ & NJD_CONTROL_3D_CONSTANT_MATERIAL) {
        c[0] = _nj_constant_material_.a;
        c[1] = _nj_constant_material_.r;
        c[2] = _nj_constant_material_.g;
        c[3] = _nj_constant_material_.b;
    } else if (_nj_control_3d_flag_ & NJD_CONTROL_3D_OFFSET_MATERIAL) {
        c[0] += _nj_constant_material_.a;
        c[1] += _nj_constant_material_.r;
        c[2] += _nj_constant_material_.g;
        c[3] += _nj_constant_material_.b;
    }
    if (textured && (flags & NJD_FLAG_IGNORE_LIGHT)) {
        c[1] = c[2] = c[3] = 1.0F;
    }
    for (i = 0; i < 4; i++) {
        float v = c[i] < 0.0F ? 0.0F : (c[i] > 1.0F ? 1.0F : c[i]);

        out = out << 8 | (Uint32)(v * 255.0F);
    }
    return out;
}

static Uint32 shade_color(Uint32 argb, float s)
{
    Uint32 r = (Uint32)(((argb >> 16) & 0xff) * s);
    Uint32 g = (Uint32)(((argb >> 8) & 0xff) * s);
    Uint32 b = (Uint32)((argb & 0xff) * s);

    return (argb & 0xff000000u) | (r << 16) | (g << 8) | b;
}

/* normal de face calculada na hora (os modelos do preview nao trazem
 * normais: model->normals e zero e meshset->normals e NULL) */
static float face_shade(const NJS_MODEL *model, const Sint16 *idx)
{
    const NJS_POINT3 *a = &model->points[idx[0] & 0x7fff];
    const NJS_POINT3 *b = &model->points[idx[1] & 0x7fff];
    const NJS_POINT3 *c = &model->points[idx[2] & 0x7fff];
    NJS_VECTOR e1, e2, n, nv, l;
    float ll, invl;
    float len, d;

    light_get(&l, &ll, &invl);

    e1.x = b->x - a->x; e1.y = b->y - a->y; e1.z = b->z - a->z;
    e2.x = c->x - a->x; e2.y = c->y - a->y; e2.z = c->z - a->z;
    n.x = e1.y * e2.z - e1.z * e2.y;
    n.y = e1.z * e2.x - e1.x * e2.z;
    n.z = e1.x * e2.y - e1.y * e2.x;
    len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    if (len < 1e-6F) return 1.0F;
    n.x /= len; n.y /= len; n.z /= len;
    njCalcVector(NULL, &n, &nv);
    d = -(nv.x * l.x + nv.y * l.y + nv.z * l.z);
    return 0.45F + 0.55F * clampf(d * invl, 0.0F, 1.0F);
}

/* um vértice do recorte: view space, uv e cor (ARGB em float) */
struct cvert {
    float x, y, z, u, v, c[4];
};

#ifndef NJD_FLAG_FLIP_U
#define NJD_FLAG_FLIP_U 0x00040000u
#define NJD_FLAG_FLIP_V 0x00020000u
#endif

static void apply_mat_wrap(Uint32 flags)
{
    int wu = (flags & NJD_FLAG_CLAMP_U) ? 1 : ((flags & NJD_FLAG_FLIP_U) ? 2 : 0);
    int wv = (flags & NJD_FLAG_CLAMP_V) ? 1 : ((flags & NJD_FLAG_FLIP_V) ? 2 : 0);

    zstrip_tex_wrap(wu, wv);
}

static void env_uv_float(const NJS_VECTOR *nrm, float *pu, float *pv)
{
    const float *xm = native_xmtrx();

    *pu = (xm[0] * nrm->x + xm[4] * nrm->y + xm[8] * nrm->z) * 0.5F + 0.5F;
    *pv = (xm[1] * nrm->x + xm[5] * nrm->y + xm[9] * nrm->z) * 0.5F + 0.5F;
}

static void cvert_of(struct cvert *o, int k, const NJS_COLOR *uv,
                     const NJS_COLOR *vc, int i, Uint32 diffuse, int textured,
                     float shade, const NJS_VECTOR *env_normals)
{
    Uint32 c = shade_color(vc != NULL ? vc[i].color : diffuse, shade);

    o->x = pts[k].vx;
    o->y = pts[k].vy;
    o->z = pts[k].vz;
    if (textured && env_normals != NULL) {
        env_uv_float(&env_normals[k], &o->u, &o->v);
    } else {
        o->u = textured && uv != NULL ? uv[i].tex.u * (1.0F / 256.0F) : 0.0F;
        o->v = textured && uv != NULL ? uv[i].tex.v * (1.0F / 256.0F) : 0.0F;
    }
    o->c[0] = (float)((c >> 24) & 0xff);
    o->c[1] = (float)((c >> 16) & 0xff);
    o->c[2] = (float)((c >> 8) & 0xff);
    o->c[3] = (float)(c & 0xff);
}

static void emit(const struct cvert *p)
{
    float inv = 1.0F / p->z;
    Uint32 c = ((Uint32)p->c[0] << 24) | ((Uint32)p->c[1] << 16) |
               ((Uint32)p->c[2] << 8) | (Uint32)p->c[3];

    zstrip_vertex(_nj_screen_.cx + p->x * scale_x * inv,
                  _nj_screen_.cy + p->y * scale_y * inv, inv, p->u, p->v, c);
}

/* o triângulo a b c recortado em z = near (Sutherland-Hodgman, um plano):
 * sai como strip de 3 ou 4 vértices. O PVR recorta no hardware; sem isto o
 * chão perto da câmera, com pontos atrás do near, sumia inteiro (preto) */
static void clip_triangle(const struct cvert *a, const struct cvert *b,
                          const struct cvert *c)
{
    const struct cvert *in[3];
    struct cvert out[4];
    float n = _nj_near_clip_ + 0.001F;
    int i, m = 0;

    in[0] = a; in[1] = b; in[2] = c;
    for (i = 0; i < 3; i++) {
        const struct cvert *p = in[i], *q = in[(i + 1) % 3];
        int pin = p->z > n, qin = q->z > n;

        if (pin) {
            out[m++] = *p;
        }
        if (pin != qin) {
            float t = (n - p->z) / (q->z - p->z);
            struct cvert *r = &out[m++];
            int j;

            r->x = p->x + (q->x - p->x) * t;
            r->y = p->y + (q->y - p->y) * t;
            r->z = n;
            r->u = p->u + (q->u - p->u) * t;
            r->v = p->v + (q->v - p->v) * t;
            for (j = 0; j < 4; j++) {
                r->c[j] = p->c[j] + (q->c[j] - p->c[j]) * t;
            }
        }
    }
    if (m < 3) {
        return;
    }
    zstrip_begin();
    emit(&out[0]);
    emit(&out[1]);
    emit(&out[m - 1]); /* polígono 0 1 2 [3] em ordem de strip: 0 1 3 2 */
    if (m == 4) {
        emit(&out[2]);
    }
    zstrip_end();
}

/* um polígono de count índices em ordem de strip */
static void send_strip(const Sint16 *idx, int count, const NJS_COLOR *uv,
                       const NJS_COLOR *vc, Uint32 diffuse, int nbPoint,
                       int textured, float face, const NJS_VECTOR *env_normals)
{
    int i;
    int near = 0;

    for (i = 0; i < count; i++) {
        int k = idx[i] & 0x7fff;

        if (k >= nbPoint || k >= MAX_POINTS) {
            return;
        }
        near |= !pts[k].ok;
    }
    if (near) {
        /* triângulo a triângulo do strip, cada um recortado */
        for (i = 0; i + 2 < count; i++) {
            struct cvert v[3];
            int j;

            for (j = 0; j < 3; j++) {
                int k = idx[i + j] & 0x7fff;

                cvert_of(&v[j], k, uv, vc, i + j, diffuse, textured,
                         face >= 0.0F ? face : pts[k].shade, env_normals);
            }
            clip_triangle(&v[0], &v[1], &v[2]);
        }
        return;
    }
    zstrip_begin();
    for (i = 0; i < count; i++) {
        int k = idx[i] & 0x7fff;
        const struct zpoint *p = &pts[k];
        Uint32 c = vc != NULL ? vc[i].color : diffuse;
        float u = 0.0F, v = 0.0F;

        if (textured) {
            if (env_normals != NULL) {
                env_uv_float(&env_normals[k], &u, &v);
            } else if (uv != NULL) {
                u = uv[i].tex.u * (1.0F / 256.0F);
                v = uv[i].tex.v * (1.0F / 256.0F);
            }
        }
        zstrip_vertex(p->x, p->y, p->ooz, u, v, shade_color(c, face >= 0.0F ? face : p->shade));
    }
    zstrip_end();
}

static void draw_meshset(const NJS_MODEL *model, const NJS_MESHSET *ms)
{
    const NJS_MATERIAL *mat = &model->mats[ms->type_matId & 0x3fff];
    Uint32 flags = material_flags(mat);
    int type = ms->type_matId >> 14;
    const Sint16 *m = ms->meshes;
    const NJS_COLOR *uv = ms->vertuv;
    const NJS_COLOR *vc = ms->vertcolor;
    int textured = (flags & NJD_FLAG_USE_TEXTURE) && bind_texture(mat->attr_texId & 0xffff);
    int alpha = (flags & NJD_FLAG_USE_ALPHA) != 0;
    const NJS_VECTOR *env_nrm = (flags & NJD_FLAG_USE_ENV) ? model->normals : NULL;
    Uint32 base = mat_color(mat, flags, textured);
    int i;

    if (textured) {
        zstrip_use_texture();
        apply_mat_wrap(flags);
    } else {
        zstrip_no_texture();
    }
    zstrip_blend(alpha);
    if (alpha) {
        zstrip_blend_pvr((flags >> 29) & 7, (flags >> 26) & 7);
    }
    for (i = 0; i < ms->nbMesh; i++) {
        int count;
        Sint16 tmp[3];

        switch (type) {
        case 0: /* triângulos */
            count = 3;
            send_strip(m, 3, uv, vc, base, model->nbPoint, textured, (model->normals != NULL ? face_shade(model, m) : 1.0F), env_nrm);
            break;
        case 1: /* quads: já em ordem de strip (engine/dc/sa1/model.c manda
                 * 0 1 2 3 direto, polygon_sizes[1] = 4) */
            count = 4;
            send_strip(m, 4, uv, vc, base, model->nbPoint, textured, (model->normals != NULL ? face_shade(model, m) : 1.0F), env_nrm);
            break;
        default: /* N e strip: a palavra de cabeça traz a contagem */
            count = m[0] & 0x3fff;
            m++;
            send_strip(m, count, uv, vc, base, model->nbPoint, textured, (model->normals != NULL ? face_shade(model, m) : 1.0F), env_nrm);
            break;
        }
        (void)tmp;
        m += count;
        if (uv) uv += count;
        if (vc) vc += count;
    }
}

/* --- caminho GL: pontos em GL_FIXED guardados por modelo ---
 * O jogo não muda os pontos de um modelo no meio da vida dele (menos os
 * deformáveis, que a soma de verificação pega), então cada modelo é
 * convertido uma vez, e cada quadro só copia inteiros. */
void *malloc(unsigned int n);
#define MC_SLOTS 4096
#define MC_ARENA (2u << 20) /* cache de pontos convertidos: o pico medido em 75 s foi 3,8 MB (praia) com 6 MB; com 2 MB ele reinicia a cada ~40 s e reconverte so o que aparece */
struct mcache {
    const NJS_MODEL *model;
    int n;
    Uint32 sum;
    int *pts;          /* n x 3, 16.16 */
    signed char *nrm;  /* n x 4 (xyz, 0) ou NULL */
};
static struct mcache mc[MC_SLOTS];
/* arena no heap (primeiro uso): 6 MB de .bss iam zerados dentro do .mod */
static unsigned char *mc_arena;
static unsigned int mc_used;
#ifndef ZLIVE_TDEFER
#define ZLIVE_TDEFER 1 /* 0: translucidos pelo caminho de CPU (A/B) */
#endif
#ifndef ZLIVE_NOSHADE
#define ZLIVE_NOSHADE 0
#endif
static int zlive_gl = 1; /* 0: tudo pelo caminho de CPU (A/B) */
static unsigned zl_nan_pts, zl_clamp_pts, zl_mc_rebuilds, zl_mc_resets;
static const NJS_MODEL *zl_cur_model;

static int fixf(float v)
{
    static int warned;

    if (!(v == v)) {
        zl_nan_pts++;
        if (warned < 5) {
            warned++;
            zlog("vlive", "ALERTA: vertice/matriz NaN em modelo", (int)(unsigned long)zl_cur_model);
        }
        return 0;
    }
    if (v > 32767.0F) {
        zl_clamp_pts++;
        if (warned < 5) {
            warned++;
            zlog("vlive", "ALERTA: vertice >32767 em modelo", (int)(unsigned long)zl_cur_model);
        }
        v = 32767.0F;
    } else if (v < -32767.0F) {
        zl_clamp_pts++;
        if (warned < 5) {
            warned++;
            zlog("vlive", "ALERTA: vertice <-32767 em modelo", (int)(unsigned long)zl_cur_model);
        }
        v = -32767.0F;
    }
    return (int)(v * 65536.0F);
}

static Uint32 model_sum(const NJS_MODEL *model)
{
    const Uint32 *a = (const Uint32 *)&model->points[0];
    const Uint32 *b = (const Uint32 *)&model->points[model->nbPoint / 2];
    const Uint32 *c = (const Uint32 *)&model->points[model->nbPoint - 1];

    return a[0] ^ (a[1] << 1) ^ (a[2] << 2) ^ b[0] ^ (b[1] << 1) ^ (b[2] << 2) ^
           c[0] ^ (c[1] << 1) ^ (c[2] << 2) ^ ((Uint32)model->nbPoint << 16);
}

static struct mcache *mcache_get(const NJS_MODEL *model)
{
    unsigned int h = ((unsigned int)(unsigned long)model >> 4) % MC_SLOTS;
    int probe, n = model->nbPoint, i, reuse = 0;
    Uint32 sum;
    struct mcache *e = 0;
    unsigned int need;

    if (n <= 0) {
        return 0;
    }
    sum = model_sum(model);
    for (probe = 0; probe < 16; probe++) {
        struct mcache *c = &mc[(h + probe) % MC_SLOTS];

        if (c->model == model) {
            if (c->sum == sum && c->n == n) {
                return c;
            }
            zl_mc_rebuilds++;
            e = c;
            reuse = (c->n == n && c->pts != 0 &&
                     ((c->nrm != 0) == (model->normals != NULL)));
            break;
        }
        if (c->model == 0 && e == 0) {
            e = c;
        }
    }
    zl_cur_model = model;
    if (!reuse) {
        need = (unsigned int)n * 12u + (model->normals != NULL ? (unsigned int)n * 4u : 0u);
        if (mc_arena == 0) {
            mc_arena = (unsigned char *)malloc(MC_ARENA);
            if (mc_arena == 0) {
                return 0;
            }
        }
        if (e == 0 || mc_used + need > MC_ARENA) {
            /* cheio: recomeça (a próxima passada reconverte o que usar) */
            zl_mc_resets++;
            for (i = 0; i < MC_SLOTS; i++) {
                mc[i].model = 0;
            }
            mc_used = 0;
            if (need > MC_ARENA) {
                return 0;
            }
            e = &mc[h];
        }
        e->pts = (int *)(mc_arena + mc_used);
        mc_used += (unsigned int)n * 12u;
        e->nrm = 0;
        if (model->normals != NULL) {
            e->nrm = (signed char *)(mc_arena + mc_used);
            mc_used += (unsigned int)n * 4u;
        }
    }
    e->model = model;
    e->n = n;
    e->sum = sum;
    for (i = 0; i < n; i++) {
        e->pts[i * 3 + 0] = fixf(model->points[i].x);
        e->pts[i * 3 + 1] = fixf(model->points[i].y);
        e->pts[i * 3 + 2] = fixf(model->points[i].z);
    }
    if (e->nrm != NULL) {
        for (i = 0; i < n; i++) {
            e->nrm[i * 4 + 0] = (signed char)(model->normals[i].x * 127.0F);
            e->nrm[i * 4 + 1] = (signed char)(model->normals[i].y * 127.0F);
            e->nrm[i * 4 + 2] = (signed char)(model->normals[i].z * 127.0F);
            e->nrm[i * 4 + 3] = 0;
        }
    }
    return e;
}

unsigned zlive_morph_rebuilds(void)
{
    return zl_mc_rebuilds;
}

void zlive_report(void)
{
    static unsigned prev[6];
    unsigned now[6];
    static const char *const names[6] = {
        "mcache reconversoes de morph (total)",
        "mcache resets da arena (total)",
        "vbind indice fora de texlist (total)",
        "vbind textura nao carregada (total)",
        "ALERTA: vertices/matriz NaN (total)",
        "ALERTA: vertices saturados >32767 (total)",
    };
    int i;

    now[0] = zl_mc_rebuilds;
    now[1] = zl_mc_resets;
    now[2] = zl_vbind_oob;
    now[3] = zl_vbind_null;
    now[4] = zl_nan_pts;
    now[5] = zl_clamp_pts;
    for (i = 0; i < 6; i++) {
        if (now[i] != prev[i]) {
            zlogd("tzl", names[i], (int)now[i]);
            prev[i] = now[i];
        }
    }
}

float *native_xmtrx(void);

/* projeção: x_clip = sx/320 vx + (cx-320)/320 vz, y_clip = -sy/240 vy -
 * (cy-240)/240 vz, z_clip = -1, w = vz. -1/z é o z do passe 2D */
static void build_proj(int *p)
{
    zmath_build_proj(p, scale_x, scale_y, _nj_screen_.cx, _nj_screen_.cy);
}

/* --- P2: Cache de strips expandidos (scache) para malhas estaticas sem luz dinamica ---
 * Todo o terreno estatico de fases (WORLD_LAND) usa cores por vertice pre-assadas com
 * NJD_FLAG_IGNORE_LIGHT (lo == 0 && env_o == 0). Guardar o GL_TRIANGLE_STRIP ja expandido
 * (xyz s15.16, uv 8.8 empacotado em 32 bits, rgba 32 bits, ja com degenerados internos)
 * elimina a decodificacao de ms->meshes quadros apos quadro, trocando ~25k instrucoes ARM
 * por um unico MEMCPY contiguo por meshset. */
#define SC_SLOTS 4096
#define SC_ARENA (768 * 1024)
struct scache {
    const NJS_MESHSET *ms;
    const NJS_MODEL *model;
    Uint32 sum;
    Uint32 diffuse;
    int textured;
    int n;
    unsigned int off_xyz;
    unsigned int off_uv;
    unsigned int off_rgba;
    int *xyz;
    uint32_t *uv32;
    uint32_t *rgba32;
};
static struct scache sc_tbl[SC_SLOTS];
static unsigned char *sc_arena;
static unsigned int sc_used;

void zlive_scache_clear(void)
{
    int i;

    for (i = 0; i < SC_SLOTS; i++) {
        sc_tbl[i].ms = 0;
    }
    sc_used = 0;
    zstrip_scache_vbo_reset();
}

static const struct scache *scache_get_or_build(const NJS_MODEL *model, const NJS_MESHSET *ms,
                                                const struct mcache *c, Uint32 diffuse, int textured)
{
    unsigned int h = (((unsigned int)(unsigned long)ms >> 4) * 2654435761u) & (SC_SLOTS - 1u);
    struct scache *slot = 0;
    int probe, pass, total_v = 0;
    int type = ms->type_matId >> 14;

    for (probe = 0; probe < 8; probe++) {
        struct scache *e = &sc_tbl[(h + probe) & (SC_SLOTS - 1u)];

        if (e->ms == ms) {
            if (e->model == model && e->sum == c->sum && e->diffuse == diffuse &&
                e->textured == textured && e->n > 0) {
                return e;
            }
            /* Modelo sofreu morph/weld (c->sum mudou): nao cacheia malhas dinamicas */
            if (e->model == model && e->sum != c->sum) {
                return 0;
            }
            slot = e;
            break;
        }
        if (e->ms == 0 && slot == 0) {
            slot = e;
        }
    }

    /* Passa 0: mede quantos vertices o strip expandido ocupa; Passa 1: grava na arena */
    for (pass = 0; pass < 2; pass++) {
        const Sint16 *m = ms->meshes;
        const NJS_COLOR *uv = ms->vertuv;
        const NJS_COLOR *vc = ms->vertcolor;
        int at = 0, i;
        int *ox = slot ? slot->xyz : 0;
        uint32_t *ouv = slot ? slot->uv32 : 0;
        uint32_t *ocol = slot ? slot->rgba32 : 0;

        for (i = 0; i < ms->nbMesh; i++) {
            int count, j;

            switch (type) {
            case 0: count = 3; break;
            case 1: count = 4; break;
            default: count = m[0] & 0x3fff; m++; break;
            }
            for (j = 0; j < count; j++) {
                int k = m[j] & 0x7fff;

                if (k >= c->n) {
                    break;
                }
                if (pass == 0) {
                    if (j == 0 && at > 0) {
                        at += 2;
                        if (at & 1) at++;
                    }
                    at++;
                } else {
                    const int *pt = &c->pts[k * 3];
                    int u_tx = (textured && uv != NULL) ? uv[j].tex.u : 0;
                    int v_tx = (textured && uv != NULL) ? uv[j].tex.v : 0;
                    Uint32 argb = vc != NULL ? vc[j].color : diffuse;
                    unsigned int pk_uv = ((unsigned int)(unsigned short)u_tx) |
                                         ((unsigned int)(unsigned short)v_tx << 16);
                    unsigned int pk_c = (argb & 0xff00ff00u) |
                                        ((argb >> 16) & 0xffu) |
                                        ((argb & 0xffu) << 16);

                    if (j == 0 && at > 0) {
                        int p3 = (at - 1) * 3, d3 = at * 3;
                        ox[d3 + 0] = ox[p3 + 0]; ox[d3 + 1] = ox[p3 + 1]; ox[d3 + 2] = ox[p3 + 2];
                        ouv[at] = ouv[at - 1]; ocol[at] = ocol[at - 1];
                        at++; d3 += 3;
                        ox[d3 + 0] = pt[0]; ox[d3 + 1] = pt[1]; ox[d3 + 2] = pt[2];
                        ouv[at] = pk_uv; ocol[at] = pk_c;
                        at++;
                        if (at & 1) {
                            d3 += 3;
                            ox[d3 + 0] = pt[0]; ox[d3 + 1] = pt[1]; ox[d3 + 2] = pt[2];
                            ouv[at] = pk_uv; ocol[at] = pk_c;
                            at++;
                        }
                    }
                    ox[at * 3 + 0] = pt[0];
                    ox[at * 3 + 1] = pt[1];
                    ox[at * 3 + 2] = pt[2];
                    ouv[at] = pk_uv;
                    ocol[at] = pk_c;
                    at++;
                }
            }
            m += count;
            if (uv) uv += count;
            if (vc) vc += count;
        }
        if (pass == 0) {
            unsigned int need;

            total_v = at;
            if (total_v <= 0 || total_v > 2048) {
                return 0;
            }
            if (sc_arena == 0) {
                sc_arena = (unsigned char *)malloc(SC_ARENA);
                if (sc_arena == 0) {
                    return 0;
                }
            }
            need = (unsigned int)total_v * 20u;
            if (slot == 0 || sc_used + need > SC_ARENA) {
                zlive_scache_clear();
                slot = &sc_tbl[h];
            }
            slot->off_xyz = sc_used;
            slot->xyz = (int *)(sc_arena + sc_used);
            sc_used += (unsigned int)total_v * 12u;
            slot->off_uv = sc_used;
            slot->uv32 = (uint32_t *)(sc_arena + sc_used);
            sc_used += (unsigned int)total_v * 4u;
            slot->off_rgba = sc_used;
            slot->rgba32 = (uint32_t *)(sc_arena + sc_used);
            sc_used += (unsigned int)total_v * 4u;
        } else {
            slot->ms = ms;
            slot->model = model;
            slot->sum = c->sum;
            slot->diffuse = diffuse;
            slot->textured = textured;
            slot->n = total_v;
            zstrip_scache_vbo_upload(sc_arena, slot->off_xyz, (unsigned int)total_v * 20u, SC_ARENA);
        }
    }
    return slot;
}

static int zlive_super_gold; /* 0 = normal, 1..255 = fase dourada pulsante do Super Sonic */

void zlive_set_super_gold(int pulse)
{
    zlive_super_gold = pulse;
}

/* os meshes opacos de um modelo pelo GL; devolve 1 se desenhou */
static void draw_meshset_gl(const NJS_MODEL *model, const NJS_MESHSET *ms,
                            const struct mcache *c, const int *lo, const int *env_o, int cut, int merge_next)
{
    const NJS_MATERIAL *mat = &model->mats[ms->type_matId & 0x3fff];
    Uint32 flags = material_flags(mat);
    int type = ms->type_matId >> 14;
    const Sint16 *m = ms->meshes;
    const NJS_COLOR *uv = ms->vertuv;
    const NJS_COLOR *vc = ms->vertcolor;
    unsigned int tid = mat->attr_texId & 0xffffu;
    int textured = (flags & NJD_FLAG_USE_TEXTURE) && bind_texture((int)tid);
    Uint32 diffuse = mat_color(mat, flags, textured);
    const Uint32 *pal = 0;
    int use_spec = 0;
    int i;

    /* QoL 7a: Super Sonic dourado auto-iluminado sobre sonic_object (SONIC.PRS) */
    if (__builtin_expect(zlive_super_gold != 0, 0) && (flags & NJD_FLAG_USE_TEXTURE)) {
        if (tid == 0u || tid == 10u || tid == 18u) {
            unsigned g = 216u + ((unsigned)(zlive_super_gold & 63) >> 1);
            unsigned b = 48u + ((unsigned)(zlive_super_gold & 63) * 2u);
            textured = 0;
            lo = 0;
            diffuse = 0xff000000u | (255u << 16) | ((g > 255u ? 255u : g) << 8) | (b > 255u ? 255u : b);
        } else if (tid == 9u || tid == 11u) {
            textured = 0;
            diffuse = 0xffffd28au;
        } else if (tid == 6u) {
            textured = 0;
            diffuse = 0xffe81820u; /* iris vermelha do Super Sonic */
        }
    }

    if (lo != 0 && __builtin_expect(zstrip_lantern_mode() != 0, 0) &&
        &sa1_live_palette != 0 && sa1_live_palette != 0 &&
        (sa1_live_palette[0] != 0 || sa1_live_palette[256] != 0)) {
        const NJS_MATERIAL *first = &model->mats[0];
        Uint32 first_f = material_flags(first);

        pal = sa1_live_palette;
        use_spec = (!(first_f & NJD_FLAG_IGNORE_SPECULAR) &&
                    !(flags & NJD_FLAG_IGNORE_SPECULAR) &&
                    first->specular.color != 0);
    }

    if (textured) {
        int wu = (flags & NJD_FLAG_CLAMP_U) ? 1 : ((flags & NJD_FLAG_FLIP_U) ? 2 : 0);
        int wv = (flags & NJD_FLAG_CLAMP_V) ? 1 : ((flags & NJD_FLAG_FLIP_V) ? 2 : 0);

        zstrip_use_texture_wrap(wu, wv);
    } else {
        zstrip_no_texture();
    }
    zstrip_blend(0);
    zstrip_cutout(cut);
    if (lo == 0 && env_o == 0 && __builtin_expect(zlive_super_gold == 0, 1)) {
        const struct scache *sc = scache_get_or_build(model, ms, c, diffuse, textured);

        if (sc != 0) {
            if (!merge_next && !zstrip_model_has_pending() && !zstrip_model_is_deferred()) {
                zstrip_model_draw_vbo(sc->off_xyz, sc->off_uv, sc->off_rgba,
                                      sc->xyz, sc->uv32, sc->rgba32, sc->n);
            } else {
                zstrip_model_append_span(sc->xyz, sc->uv32, sc->rgba32, sc->n);
            }
            return;
        }
    }
    for (i = 0; i < ms->nbMesh; i++) {
        int count, j;

        switch (type) {
        case 0:
            count = 3;
            break;
        case 1:
            count = 4;
            break;
        default:
            count = m[0] & 0x3fff;
            m++;
            break;
        }
        for (j = 0; j < count; j++) {
            int k = m[j] & 0x7fff;
            int u_tx = 0, v_tx = 0;

            if (k >= c->n) {
                break;
            }
            Uint32 col = vc != NULL ? vc[j].color : diffuse;

            if (lo != 0) {
                if (pal != 0) {
                    col = zmath_shade_lantern_argb(col, &c->nrm[k * 4], lo, pal, use_spec, textured);
                } else {
                    col = zmath_shade_argb(col, &c->nrm[k * 4], lo);
                }
            }
            if (textured) {
                if (env_o != 0) {
                    zmath_env_uv_88(&c->nrm[k * 4], env_o, &u_tx, &v_tx);
                } else if (uv != NULL) {
                    u_tx = uv[j].tex.u;
                    v_tx = uv[j].tex.v;
                }
            }
            zstrip_model_vertex(&c->pts[k * 3], u_tx, v_tx, col, j == 0);
        }
        m += count;
        if (uv) uv += count;
        if (vc) vc += count;
    }
}

/* Distancia de desenho: fracao do far (e do clip da paisagem) usada so nos descartes de DESENHO
 * (model_in_view, draw_in_view, lista de entradas do terreno). Colisao, `placement` e quem le
 * _nj_far_clip_ para logica nao mudam. Padrao = 100 (1,0 = identico ao Dreamcast / PADRAO DC).
 * Configuravel via drawdist= em udata/gfx.cfg ou udata/drawdist.cfg (inteiro 10..100). */
float zdraw_scale = 1.0F;
int zdraw_pct = 100;
unsigned zdraw_land_sum, zdraw_land_n; /* entradas do terreno desenhadas por quadro (soma e quadros) */

static int zdraw_cfg_done;

void zdraw_config(void)
{
    char buf[16];
    int n, i, v = 0, seen = 0;
    int boot_dd = zstrip_gfx_boot_drawdist();

    zdraw_cfg_done = 1;
    zdraw_scale = 1.0F;
    zdraw_pct = 100;
    if (boot_dd >= 10 && boot_dd <= 100) {
        zdraw_pct = boot_dd;
        zdraw_scale = (float)boot_dd * 0.01F;
    }
    n = zfile_read("udata/drawdist.cfg", buf, (int)sizeof(buf) - 1);
    if (n <= 0) {
        n = zfile_read("drawdist.cfg", buf, (int)sizeof(buf) - 1);
    }
    if (n <= 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (buf[i] >= '0' && buf[i] <= '9') {
            v = v * 10 + (buf[i] - '0');
            seen = 1;
        } else if (seen) {
            break;
        }
    }
    if (!seen || v < 10) {
        return;
    }
    if (v > 100) {
        v = 100;
    }
    zdraw_pct = v;
    zdraw_scale = (float)v / 100.0F;
}

void zdraw_set_pct(int v)
{
    if (v < 10) {
        v = 10;
    } else if (v > 100) {
        v = 100;
    }
    zdraw_cfg_done = 1;
    zdraw_pct = v;
    zdraw_scale = (float)v * 0.01F;
}

/* chamado no comeco de cada quadro (zstrip.c): le drawdist.cfg uma vez, antes de qualquer descarte */
void zdraw_config_once(void)
{
    if (!zdraw_cfg_done) {
        zdraw_config();
    }
}

static int model_in_view(const NJS_MODEL *model)
{
    /* so o z do centro importa: tres produtos em vez de um njCalcPoint inteiro (que passava
     * pelo FTRV de 28 operacoes e era a maior fonte de chamadas dele) */
    const float *m = native_xmtrx();
    float r = model->r;
    float cz = m[2] * model->center.x + m[6] * model->center.y + m[10] * model->center.z + m[14];

    return cz > _nj_near_clip_ - r && cz < _nj_far_clip_ * zdraw_scale + r;
}

int zmot_step_far;

int zlive_point_in_view(float x, float y, float z, float radius)
{
    const float *m;
    float cz;

    if (_nj_control_3d_flag_ & NJD_CONTROL_3D_NO_CLIP_CHECK) {
        return 1;
    }
    m = native_xmtrx();
    cz = m[2] * x + m[6] * y + m[10] * z + m[14];
    return cz > _nj_near_clip_ - radius && cz < _nj_far_clip_ * zdraw_scale + radius;
}

int zlive_hierarchy_in_view(const void *obj_v, const void *mot_v, float pad, int *out_step_far)
{
    const NJS_OBJECT *obj = (const NJS_OBJECT *)obj_v;
    const NJS_MOTION *mot = (const NJS_MOTION *)mot_v;
    const float *m;
    float cz;

    *out_step_far = 0;
    if (obj == NULL || (_nj_control_3d_flag_ & NJD_CONTROL_3D_NO_CLIP_CHECK)) {
        return 1;
    }
    /* Quando o motion desloca a raiz por chaves POS_0 (ex: atores de cutscene posicionados
     * a partir da origem), nao descartamos antes de avaliar a trilha de posicao. */
    if (mot != NULL && (mot->type & NJD_MTYPE_POS_0) != 0) {
        return 1;
    }
    m = native_xmtrx();
    cz = m[2] * obj->pos[0] + m[6] * obj->pos[1] + m[10] * obj->pos[2] + m[14];
    if (cz <= _nj_near_clip_ - pad || cz >= _nj_far_clip_ * zdraw_scale + pad) {
        return 0;
    }
    if (cz > 450.0F && _nj_far_clip_ > 500.0F) {
        *out_step_far = 1;
    }
    return 1;
}

static void draw_basic(const NJS_MODEL *model, int cull, int is_land)
{
    int i;

    if (model == NULL || model->points == NULL || model->meshsets == NULL) {
        return;
    }
    if (cull && !(_nj_control_3d_flag_ & NJD_CONTROL_3D_NO_CLIP_CHECK) &&
        !model_in_view(model)) {
        return;
    }
    if (&port_draws_sent != 0) {
        port_draws_sent++;
    }
    {
        struct mcache *c = zlive_gl ? mcache_get(model) : 0;
        int projected = 0;
        int lit = 0, light_o[3] = {0, 0, 0};
        int env_set = 0, env_o[6] = {0, 0, 0, 0, 0, 0};
        int key_set = 0;
        float key = 0.0F;

        if (c != 0) {
            int proj[16], mdl[16];
            const float *x = native_xmtrx();
            NJS_VECTOR l;
            float ll, invl_unused;

            light_get(&l, &ll, &invl_unused);

            build_proj(proj);
            for (i = 0; i < 16; i++) {
                mdl[i] = fixf(x[i]);
            }
            if (__builtin_expect(zstrip_wobble_mode() != 0, 0)) {
                zmath_apply_gte_wobble(mdl, x, model->center.x, model->center.y,
                                       model->center.z, model->r, scale_y,
                                       zstrip_wobble_mode(), is_land);
            }
            zstrip_model_begin(proj, mdl);
            lit = 0;
            if (c->nrm != NULL && ll > 0.0F) {
                /* a luz em espaço de objeto: n_vista . l = n . (M^T l). A
                 * cada vértice só inteiros: normal (bytes) x luz (bytes) */
                float lo[3], len;
                int k;

                for (k = 0; k < 3; k++) {
                    lo[k] = x[k * 4] * l.x + x[k * 4 + 1] * l.y + x[k * 4 + 2] * l.z;
                }
                len = sqrtf(lo[0] * lo[0] + lo[1] * lo[1] + lo[2] * lo[2]);
                if (len > 0.0F) {
                    len = -127.0F / len;
                    light_o[0] = (int)(lo[0] * len);
                    light_o[1] = (int)(lo[1] * len);
                    light_o[2] = (int)(lo[2] * len);
                    lit = !ZLIVE_NOSHADE;
                }
            }
        }
        for (i = 0; i < model->nbMeshset; i++) {
            const NJS_MESHSET *ms = &model->meshsets[i];

            if (c != 0) {
                Uint32 mf = material_flags(&model->mats[ms->type_matId & 0x3fff]);

                int cut = 0;
                int why = (mf & NJD_FLAG_USE_ALPHA) ? alpha_opaque(model, ms, mf, &cut) : 0;
                const int *eo = 0;

                if ((mf & NJD_FLAG_USE_ENV) && (mf & NJD_FLAG_USE_TEXTURE) && c->nrm != NULL) {
                    if (!env_set) {
                        const float *xm = native_xmtrx();

                        env_o[0] = (int)(xm[0] * 258.0F);
                        env_o[1] = (int)(xm[4] * 258.0F);
                        env_o[2] = (int)(xm[8] * 258.0F);
                        env_o[3] = (int)(xm[1] * 258.0F);
                        env_o[4] = (int)(xm[5] * 258.0F);
                        env_o[5] = (int)(xm[9] * 258.0F);
                        env_set = 1;
                    }
                    eo = env_o;
                }

                if (why == 0) {
                    int merge_next = 0;

                    if (mf & NJD_FLAG_USE_ALPHA) {
                        zstrip_note_alpha(cut ? 7 : 1);
                    }
                    if (i + 1 < model->nbMeshset) {
                        const NJS_MESHSET *nx = &model->meshsets[i + 1];
                        const NJS_MATERIAL *m0 = &model->mats[ms->type_matId & 0x3fff];
                        const NJS_MATERIAL *m1 = &model->mats[nx->type_matId & 0x3fff];
                        Uint32 nf = material_flags(m1);

                        if (((mf ^ nf) & (NJD_FLAG_USE_TEXTURE | NJD_FLAG_CLAMP_U | NJD_FLAG_CLAMP_V |
                                          NJD_FLAG_FLIP_U | NJD_FLAG_FLIP_V)) == 0 &&
                            (!(mf & NJD_FLAG_USE_TEXTURE) || ((m0->attr_texId ^ m1->attr_texId) & 0xffffu) == 0)) {
                            int ncut = 0;
                            int nwhy = (nf & NJD_FLAG_USE_ALPHA) ? alpha_opaque(model, nx, nf, &ncut) : 0;

                            if (nwhy == 0 && ncut == cut) {
                                merge_next = 1;
                            }
                        }
                    }
                    draw_meshset_gl(model, ms, c, (lit && !(mf & NJD_FLAG_IGNORE_LIGHT)) ? light_o : 0, eo, cut, merge_next);
                    continue;
                }
                zstrip_note_alpha(why);
                if (ZLIVE_TDEFER) {
                    /* translucido de verdade: o mesmo desenho GL, adiado e ordenado por 1/z do
                     * centro do modelo com os strips translucidos (zstrip_flush) */
                    if (!key_set) {
                        const float *xm = native_xmtrx();
                        float vz = xm[2] * model->center.x + xm[6] * model->center.y +
                                   xm[10] * model->center.z + xm[14];

                        key = zmath_sphere_sort_key(vz, model->r);
                        key_set = 1;
                    }
                    zstrip_cutout(0);
                    zstrip_blend_pvr((mf >> 29) & 7, (mf >> 26) & 7);
                    zstrip_defer(1, key);
                    draw_meshset_gl(model, ms, c, (lit && !(mf & NJD_FLAG_IGNORE_LIGHT)) ? light_o : 0, eo, 0, 1);
                    zstrip_model_flush();
                    zstrip_defer(0, 0.0F);
                    continue;
                }
            }
            zstrip_cutout(0);
            if (!projected) {
                projected = 1;
                project_model(model);
            }
            draw_meshset(model, ms);
        }
        zstrip_cutout(0);
        zstrip_blend(0);
        zstrip_model_flush();
    }
}

/* um caractere do print do Ninja (njDebug.c: njCharacter, SA_SA1_CHARACTER):
 * a fonte de 16x16 células que njInitPrint carregou no contexto de debug,
 * como engine/dc/sa1/text.h manda ao PVR */
#define SA_SA1_CHARACTER 8
#define DEBUG_CONTEXT 4
#define CHAR_Z 1.0F
struct sa1_live_character {
    Sint16 x, y;
    Float size;
    Uint32 color;
};
extern KMVERTEXCONTEXT _nj_context_[];

static void draw_character(const struct sa1_live_character *st, Uint8 code)
{
    const float cell = 1.0F / 16.0F;
    float u = (code % 16) * cell, v = (code / 16) * cell;
    float x = st->x, y = st->y, s = st->size;
    const void *font = _nj_context_[DEBUG_CONTEXT].pTextureSurfaceDesc;
    int idx = font != NULL ? ztexture_index(font) : -1;

    if (idx < 0) {
        return;
    }
    zstrip_tex_select(idx);
    zstrip_use_texture();
    zstrip_blend_pvr(4, 5);
    zstrip_blend(1);
    zstrip_begin();
    zstrip_vertex(x, y, CHAR_Z, u, v, st->color);
    zstrip_vertex(x, y + s, CHAR_Z, u, v + cell, st->color);
    zstrip_vertex(x + s, y, CHAR_Z, u + cell, v, st->color);
    zstrip_vertex(x + s, y + s, CHAR_Z, u + cell, v + cell, st->color);
    zstrip_end();
    zstrip_blend(0);
}

/* njCharacter (njDebug.c remendado por tools/gen_patch.py) chama isto */
void zlive_character(const void *state, Uint8 code)
{
    draw_character((const struct sa1_live_character *)state, code);
}

static int sa_present_live_(sa_engine *engine, const sa_draw_live *draw);
unsigned int zprof_ms(void);
Uint32 zlive_us; /* tempo dentro do sa_present_live, para o perfil */

int sa_present_live(sa_engine *engine, const sa_draw_live *draw)
{
    Uint32 t0 = __builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : zprof_ms();
    unsigned gl0 = __builtin_expect(zprof_mode != 0, 0) ? zp_acc.gpu_opq3d_ms : 0u;
    int r = sa_present_live_(engine, draw);
    Uint32 dt = (__builtin_expect(zprof_mode != 0, 0) ? zprof_clock_ms() : zprof_ms()) - t0;
    static Uint32 acc;
    static int calls;

    acc += dt;
    zlive_us += dt;
    if (__builtin_expect(zprof_mode != 0, 0)) {
        unsigned gl_dt = zp_acc.gpu_opq3d_ms - gl0;

        if (dt > gl_dt) {
            zp_acc.cpu_zlive_ms += dt - gl_dt;
        }
    }
    if ((++calls & 1023) == 0) {
        zlog("vz", "ms em 1024 draws", (int)acc);
        acc = 0;
    }
    return r;
}

static int sa_present_live_(sa_engine *engine, const sa_draw_live *draw)
{
    Uint32 how;
    static int seen;

    (void)engine;
    if (draw->format == SA_SA1_CHARACTER) {
        if (&port_draws_sent != 0) {
            port_draws_sent++;
        }
        draw_character((const struct sa1_live_character *)draw->state,
                       *(const Uint8 *)draw->geometry);
        return 0;
    }
    if (draw->format != 1) { /* só SA_SA1_BASIC é um NJS_MODEL */
        static int warned;

        if (!warned) {
            warned = 1;
            zlog("vlive", "formato sem suporte", (int)draw->format);
        }
        return 0;
    }
    if (!seen) {
        seen = 1;
        zlog("live", "primeiro modelo", (int)draw->geometry);
    }
    how = *(const Uint32 *)draw->state;
    /* SA1_LIVE_NESTED 0, SA1_LIVE_MODEL 1, SA1_LIVE_LAND 2 */
    draw_basic((const NJS_MODEL *)draw->geometry, how == 1, how == 2);
    return 0;
}

/* --- Ninja "easy" (njModelE.c fica fora do build) --- */

void njEasyDrawModel(NJS_MODEL *model)
{
    draw_basic(model, 1, 0);
}

static void easy_walk(NJS_OBJECT *o)
{
    for (; o != NULL; o = o->sibling) {
        Uint32 f = o->evalflags;

        njPushMatrix(NULL);
        if (!(f & NJD_EVAL_UNIT_POS)) {
            njTranslate(NULL, o->pos[0], o->pos[1], o->pos[2]);
        }
        if (!(f & NJD_EVAL_UNIT_ANG)) {
            if (f & NJD_EVAL_ZXY_ANG) {
                njRotateZ(NULL, o->ang[2]);
                njRotateX(NULL, o->ang[0]);
                njRotateY(NULL, o->ang[1]);
            } else {
                njRotateXYZ(NULL, o->ang[0], o->ang[1], o->ang[2]);
            }
        }
        if (!(f & NJD_EVAL_UNIT_SCL)) {
            njScale(NULL, o->scl[0], o->scl[1], o->scl[2]);
        }
        if (!(f & NJD_EVAL_HIDE) && o->model != NULL) {
            draw_basic(o->model, 1, 0);
        }
        if (!(f & NJD_EVAL_BREAK)) {
            easy_walk(o->child);
        }
        njPopMatrix(1);
    }
}

void njEasyDrawObject(NJS_OBJECT *object)
{
    easy_walk(object);
}

/* Ninja "simple" (njModelS.c fica fora do build, ver game.mk): os dois pontos de entrada
 * que o jogo chama desenham pelo mesmo caminho dos "easy" */
void njSimpleDrawModel(NJS_MODEL *model)
{
    draw_basic(model, 1, 0);
}

void njSimpleDrawObject(NJS_OBJECT *object)
{
    easy_walk(object);
}

void njSetEasyLight(Float x, Float y, Float z) { (void)x; (void)y; (void)z; }
void njSetEasyLightIntensity(Float i, Float a) { (void)i; (void)a; }
void njSetEasyLightColor(Float r, Float g, Float b) { (void)r; (void)g; (void)b; }

/* --- sprites 3D (engine/dc/sprite.c escreve na store queue) --- */

static Float sprite_depth;

void sprite_set_depth(Float depth) { sprite_depth = depth; }
Float sprite_get_depth(void) { return sprite_depth; }

extern struct tagKMVERTEXCONTEXT *_nj_current_ctx_ __attribute__((weak));

void sprite_draw_3d(NJS_SPRITE *sprite, Int entry, Uint32 attr)
{
    const NJS_TEXANIM *t;
    float u1, v1, u2, v2;
    float lx0, lx1, ly0, ly1, rx[4], ry[4], sx_s, sy_s;
    float px[4], py[4], pz[4];
    Uint32 c = 0xffffffffu;
    int i;

    if (sprite == NULL || sprite->tanim == NULL || event_skipping) {
        return;
    }
    if (&frame_step != 0 &&
        !(frame_step == 0 || (&frame_later_draws != 0 && frame_later_draws && frame_step == 1))) {
        return;
    }
    (void)present_record(PRESENT_SPRITE, sprite, 0, entry, 0.0F, attr);
    if (&port_draws_sent != 0) {
        port_draws_sent++;
    }
    t = &sprite->tanim[entry];
    sx_s = sprite->sx;
    /* No DC (engine/dc/sprite.c:57), NJD_SPRITE_SCALE escala X e Y por sprite->sx */
    sy_s = (attr & NJD_SPRITE_SCALE) ? sprite->sx : sprite->sy;
    lx0 = -t->cx * sx_s;
    lx1 = (t->sx - t->cx) * sx_s;
    ly0 = -t->cy * sy_s;
    ly1 = (t->sy - t->cy) * sy_s;
    rx[0] = lx0; ry[0] = ly0;
    rx[1] = lx1; ry[1] = ly0;
    rx[2] = lx0; ry[2] = ly1;
    rx[3] = lx1; ry[3] = ly1;
    if ((attr & NJD_SPRITE_ANGLE) && sprite->ang != 0) {
        float sn = njSin(sprite->ang), cs = njCos(sprite->ang);

        for (i = 0; i < 4; i++) {
            float dx = rx[i], dy = ry[i];

            rx[i] = dx * cs - dy * sn;
            ry[i] = dx * sn + dy * cs;
        }
    }
    if (attr & NJD_SPRITE_SCALE) {
        NJS_POINT3 v;
        float inv, cx, cy;

        njCalcPoint(NULL, &sprite->p, &v);
        v.z += sprite_depth;
        if (!(v.z > _nj_near_clip_) || v.z > _nj_far_clip_ * zdraw_scale) {
            return;
        }
        inv = 1.0F / v.z;
        cx = _nj_screen_.cx + v.x * scale_x * inv;
        cy = _nj_screen_.cy + v.y * scale_y * inv;
        for (i = 0; i < 4; i++) {
            px[i] = cx + rx[i] * scale_x * inv;
            py[i] = cy + ry[i] * scale_y * inv;
            pz[i] = inv;
        }
    } else {
        int behind = 0, far_out = 0;
        float far = _nj_far_clip_ * zdraw_scale;

        for (i = 0; i < 4; i++) {
            NJS_POINT3 lp, vp;
            float zv, inv;

            lp.x = sprite->p.x + rx[i];
            lp.y = sprite->p.y + ry[i];
            lp.z = sprite->p.z;
            njCalcPoint(NULL, &lp, &vp);
            if (!(vp.z > _nj_near_clip_)) {
                behind++;
            }
            if (vp.z > far) {
                far_out++;
            }
            zv = vp.z > _nj_near_clip_ ? vp.z : _nj_near_clip_;
            inv = 1.0F / zv;
            px[i] = _nj_screen_.cx + vp.x * scale_x * inv;
            py[i] = _nj_screen_.cy + vp.y * scale_y * inv;
            pz[i] = inv;
        }
        if (behind == 4 || far_out == 4) {
            return;
        }
    }
    u1 = t->u1 * (1.0F / 256.0F);
    v1 = t->v1 * (1.0F / 256.0F);
    u2 = t->u2 * (1.0F / 256.0F);
    v2 = t->v2 * (1.0F / 256.0F);
    if (attr & NJD_SPRITE_HFLIP) { float s = u1; u1 = u2; u2 = s; }
    if (attr & NJD_SPRITE_VFLIP) { float s = v1; v1 = v2; v2 = s; }
    if (attr & NJD_SPRITE_COLOR) {
        extern NJS_ARGB _nj_constant_material_;
        NJS_ARGB *m = &_nj_constant_material_;

        c = ((Uint32)(clampf(m->a, 0, 1) * 255) << 24) |
            ((Uint32)(clampf(m->r, 0, 1) * 255) << 16) |
            ((Uint32)(clampf(m->g, 0, 1) * 255) << 8) |
            (Uint32)(clampf(m->b, 0, 1) * 255);
    }
    {
        NJS_TEXLIST *saved = _nj_current_texlist;

        _nj_current_texlist = sprite->tlist;
        if (bind_texture((Uint32)t->texid)) {
            zstrip_use_texture();
        } else {
            zstrip_no_texture();
        }
        _nj_current_texlist = saved;
    }
    if (attr & NJD_SPRITE_ALPHA) {
        if (&_nj_current_ctx_ != 0 && _nj_current_ctx_ != 0) {
            zstrip_blend_mode(_nj_current_ctx_->SRCBlendingMode,
                              _nj_current_ctx_->DSTBlendingMode);
        } else {
            zstrip_blend_pvr(4, 5);
        }
        zstrip_blend(1);
    } else {
        zstrip_blend(0);
    }
    zstrip_sprite_3d(1);
    zstrip_begin();
    zstrip_vertex(px[0], py[0], pz[0], u1, v1, c);
    zstrip_vertex(px[1], py[1], pz[1], u2, v1, c);
    zstrip_vertex(px[2], py[2], pz[2], u1, v2, c);
    zstrip_vertex(px[3], py[3], pz[3], u2, v2, c);
    zstrip_end();
    zstrip_sprite_3d(0);
    zstrip_blend_pvr(4, 5);
    zstrip_blend(0);
}

/* ============================================================================
 * T25 + T26: Consulta segura de features de fase/CPU e LOD logico do Tails
 * ============================================================================ */
#include "system/task.h"
#include "zfeat.h"

extern int demo_playing;
extern int event_in_control(void);
extern struct task *npc_task;
extern struct task_work *player_work[];
unsigned int zfeat_frame_seq;

int zfeat_mode(int id)
{
    if (__builtin_expect(demo_playing != 0 || event_in_control() != 0, 0)) {
        return 0;
    }
    return zstrip_feat_raw(id);
}

int znpc_skip_world_p2(void)
{
    struct task_work *p2;
    int mode;

    if (__builtin_expect(demo_playing != 0 || event_in_control() != 0, 0)) {
        return 0;
    }
    p2 = player_work[1];
    if (p2 == 0) {
        return 0;
    }
    /* Em NPC_WAIT / NPC_HIDDEN / NPC_GONE o Tails fica estacionado em y = +1.000.000:
     * evita dobrar a varredura de world_collect_near_players sem nenhum efeito em jogo! */
    if (p2->pos.y > 100000.0F) {
        return 1;
    }
    mode = zstrip_feat_raw(ZFEAT_PARTNER_AI);
    if (mode >= 2 && npc_task != 0 && npc_task->work != 0 && npc_task->work->mode != 5) {
        return 1;
    }
    if (mode == 1 && npc_task != 0 && npc_task->work != 0 &&
        npc_task->work->mode != 5 && *(Uint16 *)&npc_task->work->vars > 10u) {
        return 1;
    }
    return 0;
}

int znpc_skip_tails_step(void)
{
    struct task_work *p2;
    int mode;

    if (__builtin_expect(demo_playing != 0 || event_in_control() != 0, 0)) {
        return 0;
    }
    if (npc_task == 0 || npc_task->work == 0) {
        return 0; /* Campanha do proprio Tails (player 0): nunca pula! */
    }
    p2 = player_work[1];
    if (p2 == 0) {
        return 0;
    }
    if (p2->pos.y > 100000.0F) {
        return 1; /* Estacionado em NPC_WAIT/NPC_HIDDEN/NPC_GONE */
    }
    mode = zstrip_feat_raw(ZFEAT_PARTNER_AI);
    if (mode == 1 && npc_task->work->mode != 5 && *(Uint16 *)&npc_task->work->vars > 10u) {
        return (zfeat_frame_seq & 3u) != 0u; /* Fora de tela: roda fisica 1 a cada 4 quadros (-75% CPU) */
    }
    return 0;
}
