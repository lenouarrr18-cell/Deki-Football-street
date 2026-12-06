/*
 * Construction des maillages : ellipsoides et capsules effilees a section elliptique,
 * avec normales analytiques (eclairage lisse), emis en bandes de triangles.
 */
#include <math.h>
#include <string.h>
#include "mesh.h"
#include "config.h"

#define PI 3.14159265f
#define POOL_VERTS 9000
#define BALL_SEGS 20
#define BALL_RINGS 14

static NVtx __attribute__((aligned(16))) pool[POOL_VERTS];
static int pool_used = 0;
static Mesh meshes[M_COUNT];
static CNVtx __attribute__((aligned(16))) ball[BALL_RINGS * (2 * (BALL_SEGS + 1) + 2)];
static unsigned char ball_class[BALL_RINGS * (2 * (BALL_SEGS + 1) + 2)];   /* 0 panneau, 1 pentagone, +2 couture */
static int ball_style_cur;
static int ball_count = 0;
#define TORSO_SEGS 16
#define TORSO_RINGS 9
static TNVtx __attribute__((aligned(16))) torso_tex[TORSO_RINGS * (2 * (TORSO_SEGS + 1) + 2)];
static int torso_tex_count = 0;

typedef enum { SH_ELLIPSOID, SH_CAPSULE } ShapeType;

typedef struct {
    ShapeType type;
    float cx, cy, cz;
    /* ellipsoide */
    float rx, ry, rz, v0, v1;
    /* capsule : de y0 (extremite haute) a y1, rayon ra puis rb, aplatissement ez, hauteur des calottes */
    float y0, y1, ra, rb, ez, cap;
    /* inclinaison autour du centre (8.0) : tangage (axe x) puis roulis (axe z), en radians */
    float pitch, roll;
} Shape;

static void normalize(float v[3])
{
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l < 1e-6f) { v[0] = 0.0f; v[1] = 1.0f; v[2] = 0.0f; return; }
    v[0] /= l; v[1] /= l; v[2] /= l;
}

/* Point et normale de la surface ; u = tour (0..1), ring = anneau 0..rings. */
static void eval_shape(const Shape *s, float u, int ring, int rings, float p[3], float n[3])
{
    float th = u * 2.0f * PI;
    float ct = cosf(th), st = sinf(th);
    if (s->type == SH_ELLIPSOID) {
        float v = s->v0 + (s->v1 - s->v0) * (float)ring / rings;
        float ph = v * PI;
        float sp = sinf(ph), cp = cosf(ph);
        p[0] = s->cx + s->rx * sp * ct;
        p[1] = s->cy + s->ry * cp;
        p[2] = s->cz + s->rz * sp * st;
        n[0] = sp * ct / s->rx;
        n[1] = cp / s->ry;
        n[2] = sp * st / s->rz;
        normalize(n);
        return;
    }
    /* capsule : 2 anneaux par calotte, le reste pour le corps */
    int cr = 2;
    float d = s->y1 < s->y0 ? -1.0f : 1.0f;
    float len = fabsf(s->y1 - s->y0);
    float rad, y;
    float nr, ny;   /* composantes radiale et axiale de la normale (avant aplatissement) */
    if (ring <= cr) {
        float ph = (float)ring / cr * PI * 0.5f;    /* 0 au pole, pi/2 a l'equateur */
        rad = s->ra * sinf(ph);
        y = s->y0 - d * s->ra * s->cap * cosf(ph);
        nr = sinf(ph);
        ny = -d * cosf(ph) / (s->cap > 0.05f ? s->cap : 0.05f);
    } else if (ring >= rings - cr) {
        float ph = (float)(rings - ring) / cr * PI * 0.5f;
        rad = s->rb * sinf(ph);
        y = s->y1 + d * s->rb * s->cap * cosf(ph);
        nr = sinf(ph);
        ny = d * cosf(ph) / (s->cap > 0.05f ? s->cap : 0.05f);
    } else {
        float t = (float)(ring - cr) / (rings - 2 * cr);
        rad = s->ra + (s->rb - s->ra) * t;
        y = s->y0 + (s->y1 - s->y0) * t;
        nr = 1.0f;
        ny = len > 0.0f ? d * (s->ra - s->rb) / len : 0.0f;
    }
    p[0] = s->cx + rad * ct;
    p[1] = s->cy + y;
    p[2] = s->cz + rad * s->ez * st;
    n[0] = nr * ct;
    n[1] = ny;
    n[2] = nr * st / s->ez;
    normalize(n);
}

static void rot_apply(const Shape *s, float p[3], float n[3])
{
    if (s->pitch == 0.0f && s->roll == 0.0f) return;
    float cp = cosf(s->pitch), sp = sinf(s->pitch), cr = cosf(s->roll), sr = sinf(s->roll);
    float x = p[0] - s->cx, y = p[1] - s->cy, z = p[2] - s->cz;
    float y1 = y * cp - z * sp, z1 = y * sp + z * cp;
    float x2 = x * cr - y1 * sr, y2 = x * sr + y1 * cr;
    p[0] = s->cx + x2; p[1] = s->cy + y2; p[2] = s->cz + z1;
    float ny1 = n[1] * cp - n[2] * sp, nz1 = n[1] * sp + n[2] * cp;
    float nx2 = n[0] * cr - ny1 * sr, ny2 = n[0] * sr + ny1 * cr;
    n[0] = nx2; n[1] = ny2; n[2] = nz1;
}

static int strip_size(int segs, int rings) { return rings * (2 * (segs + 1) + 2); }

static void build(MeshId id, const Shape *s, int segs, int rings)
{
    int need = strip_size(segs, rings);
    if (pool_used + need > POOL_VERTS) { meshes[id].v = pool; meshes[id].count = 0; return; }
    NVtx *out = &pool[pool_used];
    int k = 0;
    for (int r = 0; r < rings; r++) {
        for (int i = 0; i <= segs; i++) {
            for (int h = 0; h < 2; h++) {
                float p[3], n[3];
                eval_shape(s, (float)i / segs, r + h, rings, p, n);
                rot_apply(s, p, n);
                NVtx v = { n[0], n[1], n[2], p[0], p[1], p[2] };
                if (i == 0 && h == 0 && r > 0) out[k++] = v;   /* triangle degenere : raccord d'anneau */
                out[k++] = v;
            }
        }
        out[k] = out[k - 1];   /* triangle degenere en fin d'anneau */
        k++;
    }
    meshes[id].v = out;
    meshes[id].count = k;
    pool_used += k;
}

/* Plusieurs formes dans une seule bande (meches, pics, tresses) : raccords par triangles degeneres. */
static void build_multi(MeshId id, const Shape *list, int count, int segs, int rings)
{
    int need = count * (strip_size(segs, rings) + 1);
    if (pool_used + need > POOL_VERTS) { meshes[id].v = pool; meshes[id].count = 0; return; }
    NVtx *out = &pool[pool_used];
    int k = 0;
    for (int q = 0; q < count; q++) {
        const Shape *s = &list[q];
        for (int r = 0; r < rings; r++) {
            for (int i = 0; i <= segs; i++) {
                for (int h = 0; h < 2; h++) {
                    float p[3], n[3];
                    eval_shape(s, (float)i / segs, r + h, rings, p, n);
                    rot_apply(s, p, n);
                    NVtx v = { n[0], n[1], n[2], p[0], p[1], p[2] };
                    if (i == 0 && h == 0 && k > 0) out[k++] = v;
                    out[k++] = v;
                }
            }
            out[k] = out[k - 1];
            k++;
        }
    }
    meshes[id].v = out;
    meshes[id].count = k;
    pool_used += k;
}

static Shape tilt(Shape s, float pitch, float roll)
{
    s.pitch = pitch;
    s.roll = roll;
    return s;
}

/* Meme forme que build(), avec des coordonnees de texture (u inverse : texte a l'endroit). */
static void build_tex(const Shape *s, int segs, int rings, TNVtx *out, int *count)
{
    int k = 0;
    for (int r = 0; r < rings; r++) {
        for (int i = 0; i <= segs; i++) {
            for (int h = 0; h < 2; h++) {
                float p[3], n[3], u = (float)i / segs;
                eval_shape(s, u, r + h, rings, p, n);
                TNVtx v = { 1.0f - u, (float)(r + h) / rings, n[0], n[1], n[2], p[0], p[1], p[2] };
                if (i == 0 && h == 0 && r > 0) out[k++] = v;
                out[k++] = v;
            }
        }
        out[k] = out[k - 1];
        k++;
    }
    *count = k;
}

static Shape ellipsoid(float cx, float cy, float cz, float rx, float ry, float rz, float v0, float v1)
{
    Shape s;
    memset(&s, 0, sizeof s);
    s.type = SH_ELLIPSOID;
    s.cx = cx; s.cy = cy; s.cz = cz;
    s.rx = rx; s.ry = ry; s.rz = rz;
    s.v0 = v0; s.v1 = v1;
    return s;
}

static Shape capsule(float y0, float y1, float ra, float rb, float ez, float cap)
{
    Shape s;
    memset(&s, 0, sizeof s);
    s.type = SH_CAPSULE;
    s.y0 = y0; s.y1 = y1; s.ra = ra; s.rb = rb; s.ez = ez; s.cap = cap;
    return s;
}

static Shape capsule_at(float cx, float cz, float y0, float y1, float ra, float rb, float ez, float cap)
{
    Shape s = capsule(y0, y1, ra, rb, ez, cap);
    s.cx = cx; s.cz = cz;
    return s;
}

/* Ballon a l'ancienne (icosaedre tronque) : 12 pentagones noirs, 20 hexagones blancs, coutures grises. */
static void build_ball(void)
{
    static const float phi = 1.618034f;
    float pent[12][3] = {
        { 0, 1, phi }, { 0, -1, phi }, { 0, 1, -phi }, { 0, -1, -phi },
        { 1, phi, 0 }, { -1, phi, 0 }, { 1, -phi, 0 }, { -1, -phi, 0 },
        { phi, 0, 1 }, { -phi, 0, 1 }, { phi, 0, -1 }, { -phi, 0, -1 },
    };
    for (int i = 0; i < 12; i++) normalize(pent[i]);
    /* centres des hexagones : faces de l'icosaedre (trois sommets voisins deux a deux) */
    float hexa[20][3];
    int nh = 0;
    for (int a = 0; a < 12; a++)
        for (int b = a + 1; b < 12; b++)
            for (int c = b + 1; c < 12 && nh < 20; c++) {
                float ab = pent[a][0] * pent[b][0] + pent[a][1] * pent[b][1] + pent[a][2] * pent[b][2];
                float ac = pent[a][0] * pent[c][0] + pent[a][1] * pent[c][1] + pent[a][2] * pent[c][2];
                float bc = pent[b][0] * pent[c][0] + pent[b][1] * pent[c][1] + pent[b][2] * pent[c][2];
                if (ab > 0.4f && ac > 0.4f && bc > 0.4f) {
                    for (int k = 0; k < 3; k++) hexa[nh][k] = pent[a][k] + pent[b][k] + pent[c][k];
                    normalize(hexa[nh]);
                    nh++;
                }
            }
    const float cos_p = cosf(0.36f), cos_h = cosf(0.41f);   /* rayon angulaire des faces */
    Shape s = ellipsoid(0, 0, 0, BALL_RADIUS, BALL_RADIUS, BALL_RADIUS, 0.0f, 1.0f);
    int k = 0;
    for (int r = 0; r < BALL_RINGS; r++) {
        for (int i = 0; i <= BALL_SEGS; i++) {
            for (int h = 0; h < 2; h++) {
                float p[3], n[3];
                eval_shape(&s, (float)i / BALL_SEGS, r + h, BALL_RINGS, p, n);
                float best = -2.0f, second = -2.0f;
                int is_pent = 0;
                for (int d = 0; d < 12 + nh; d++) {
                    const float *c = d < 12 ? pent[d] : hexa[d - 12];
                    float sc = (n[0] * c[0] + n[1] * c[1] + n[2] * c[2]) / (d < 12 ? cos_p : cos_h);
                    if (sc > best) { second = best; best = sc; is_pent = d < 12; }
                    else if (sc > second) second = sc;
                }
                unsigned int col = is_pent ? 0xFF1E1E22u : 0xFFF6F6F6u;
                if (best - second < 0.01f) col = is_pent ? 0xFF505058u : 0xFFB8B8C0u;   /* couture */
                CNVtx v = { col, n[0], n[1], n[2], p[0], p[1], p[2] };
                unsigned char cls = (unsigned char)(is_pent + (best - second < 0.01f ? 2 : 0));
                if (i == 0 && h == 0 && r > 0) { ball_class[k] = cls; ball[k++] = v; }
                ball_class[k] = cls;
                ball[k++] = v;
            }
        }
        ball[k] = ball[k - 1];
        ball_class[k] = ball_class[k - 1];
        k++;
    }
    ball_count = k;
}

void mesh_build_all(void)
{
    pool_used = 0;
    Shape s;
    /* corps */
    s = ellipsoid(0, 0.03f, 0, 0.182f, 0.143f, 0.127f, 0.0f, 1.0f);                  build(M_PELVIS, &s, 10, 6);
    /* buste en V : epaules larges, taille plus fine */
    s = capsule(SK_TORSO - 0.03f, 0.0f, 0.212f, 0.162f, 0.6f, 0.35f);               build(M_TORSO, &s, 12, 8);
    build_tex(&s, TORSO_SEGS, TORSO_RINGS, torso_tex, &torso_tex_count);
    s = ellipsoid(0, SK_TORSO - 0.035f, 0.005f, 0.075f, 0.022f, 0.068f, 0.0f, 1.0f); build(M_COLLAR, &s, 8, 4);
    s = capsule(0.10f, -0.03f, 0.058f, 0.062f, 1.0f, 0.3f);                         build(M_NECK, &s, 7, 5);
    s = ellipsoid(0, 0.19f, 0.01f, 0.102f, 0.122f, 0.112f, 0.0f, 1.0f);              build(M_HEAD, &s, 12, 9);
    s = ellipsoid(0, 0.165f, 0.115f, 0.019f, 0.03f, 0.026f, 0.0f, 1.0f);             build(M_NOSE, &s, 6, 4);
    s = ellipsoid(0.038f, 0.21f, 0.1f, 0.018f, 0.014f, 0.012f, 0.0f, 1.0f);          build(M_EYE_L, &s, 6, 4);
    s = ellipsoid(-0.038f, 0.21f, 0.1f, 0.018f, 0.014f, 0.012f, 0.0f, 1.0f);         build(M_EYE_R, &s, 6, 4);
    s = ellipsoid(0.102f, 0.19f, 0.0f, 0.018f, 0.034f, 0.024f, 0.0f, 1.0f);          build(M_EAR_L, &s, 6, 4);
    s = ellipsoid(-0.102f, 0.19f, 0.0f, 0.018f, 0.034f, 0.024f, 0.0f, 1.0f);         build(M_EAR_R, &s, 6, 4);
    /* bras */
    s = capsule(0.03f, -0.13f, 0.08f, 0.073f, 1.0f, 0.5f);                          build(M_SLEEVE, &s, 8, 5);
    s = capsule(0.0f, -SK_UARM, 0.065f, 0.056f, 1.0f, 0.6f);                          build(M_UARM, &s, 7, 6);
    s = capsule(0.0f, -SK_FARM, 0.056f, 0.044f, 1.0f, 0.6f);                         build(M_FARM, &s, 7, 6);
    s = ellipsoid(0, -SK_FARM - 0.055f, 0.005f, 0.036f, 0.066f, 0.05f, 0.0f, 1.0f);  build(M_HAND, &s, 6, 5);
    s = ellipsoid(0, -SK_FARM - 0.06f, 0.005f, 0.053f, 0.081f, 0.064f, 0.0f, 1.0f);   build(M_GLOVE, &s, 7, 5);
    /* jambes */
    s = capsule(0.03f, -0.25f, 0.116f, 0.106f, 1.0f, 0.4f);                           build(M_SHORTS_LEG, &s, 8, 6);
    s = capsule(0.0f, -SK_THIGH, 0.11f, 0.074f, 1.0f, 0.5f);                          build(M_THIGH, &s, 8, 6);
    s = capsule(0.0f, -SK_SHIN, 0.075f, 0.052f, 1.0f, 0.5f);                          build(M_SHIN, &s, 7, 6);
    s = capsule(-0.13f, -SK_SHIN + 0.01f, 0.082f, 0.06f, 1.0f, 0.4f);               build(M_SOCK, &s, 8, 5);
    s = ellipsoid(0, -0.035f, 0.055f, 0.058f, 0.047f, 0.14f, 0.0f, 1.0f);           build(M_FOOT, &s, 8, 6);
    /* coiffures et accessoires (repere de la tete) */
    s = ellipsoid(0, 0.2f, -0.005f, 0.11f, 0.122f, 0.12f, 0.0f, 0.46f);              build(M_HAIR_SHORT, &s, 12, 5);
    s = ellipsoid(0, 0.245f, -0.015f, 0.158f, 0.138f, 0.16f, 0.0f, 0.68f);           build(M_HAIR_AFRO, &s, 12, 7);
    s = ellipsoid(0, 0.11f, -0.105f, 0.085f, 0.15f, 0.055f, 0.0f, 1.0f);             build(M_HAIR_TRESSES, &s, 8, 6);
    s = ellipsoid(0, 0.3f, -0.01f, 0.028f, 0.065f, 0.12f, 0.0f, 1.0f);               build(M_HAIR_CREST, &s, 8, 5);
    s = capsule_at(0, 0.008f, 0.24f, 0.205f, 0.112f, 0.116f, 1.1f, 0.15f);           build(M_HEADBAND, &s, 12, 5);
    s = capsule(-0.06f, -0.11f, 0.071f, 0.069f, 1.0f, 0.2f);                         build(M_ARMBAND, &s, 8, 5);
    /* details : revers de manche, semelle coloree, sourcils, bande des chaussettes */
    s = capsule(-0.112f, -0.138f, 0.083f, 0.08f, 1.0f, 0.15f);                     build(M_CUFF, &s, 8, 5);
    s = ellipsoid(0, -0.072f, 0.055f, 0.062f, 0.02f, 0.146f, 0.0f, 1.0f);            build(M_SOLE, &s, 8, 4);
    s = ellipsoid(0.04f, 0.236f, 0.103f, 0.026f, 0.008f, 0.012f, 0.0f, 1.0f);        build(M_BROW_L, &s, 6, 3);
    s = ellipsoid(-0.04f, 0.236f, 0.103f, 0.026f, 0.008f, 0.012f, 0.0f, 1.0f);       build(M_BROW_R, &s, 6, 3);
    s = capsule(-0.125f, -0.16f, 0.085f, 0.083f, 1.0f, 0.15f);                     build(M_SOCK_BAND, &s, 8, 5);
    /* bouche et bande laterale des chaussures */
    s = ellipsoid(0, 0.128f, 0.104f, 0.03f, 0.008f, 0.012f, 0.0f, 1.0f);            build(M_MOUTH, &s, 6, 3);
    s = ellipsoid(0.052f, -0.03f, 0.05f, 0.01f, 0.018f, 0.085f, 0.0f, 1.0f);         build(M_BOOT_STRIPE_L, &s, 6, 3);
    s = ellipsoid(-0.052f, -0.03f, 0.05f, 0.01f, 0.018f, 0.085f, 0.0f, 1.0f);        build(M_BOOT_STRIPE_R, &s, 6, 3);
    /* anatomie : mollet galbe, machoire, rotule */
    s = ellipsoid(0, -0.12f, -0.022f, 0.068f, 0.11f, 0.066f, 0.0f, 1.0f);           build(M_CALF, &s, 8, 6);
    s = ellipsoid(0, 0.105f, 0.045f, 0.074f, 0.05f, 0.068f, 0.0f, 1.0f);            build(M_JAW, &s, 8, 5);
    s = ellipsoid(0, -0.005f, 0.035f, 0.05f, 0.05f, 0.045f, 0.0f, 1.0f);           build(M_KNEE, &s, 6, 4);
    /* 7.0 : barbe, moustache, dreadlocks, coupe haute, chignon */
    s = ellipsoid(0, 0.085f, 0.06f, 0.082f, 0.06f, 0.07f, 0.0f, 0.62f);             build(M_BEARD, &s, 6, 3);
    s = ellipsoid(0, 0.142f, 0.108f, 0.034f, 0.009f, 0.012f, 0.0f, 1.0f);            build(M_MOUSTACHE, &s, 4, 2);
    s = ellipsoid(0.1f, 0.12f, -0.03f, 0.045f, 0.16f, 0.06f, 0.0f, 1.0f);            build(M_DREAD_L, &s, 5, 3);
    s = ellipsoid(-0.1f, 0.12f, -0.03f, 0.045f, 0.16f, 0.06f, 0.0f, 1.0f);           build(M_DREAD_R, &s, 5, 3);
    s = ellipsoid(0, 0.1f, -0.11f, 0.09f, 0.18f, 0.05f, 0.0f, 1.0f);                 build(M_DREAD_B, &s, 6, 4);
    s = ellipsoid(0, 0.27f, -0.01f, 0.118f, 0.13f, 0.125f, 0.0f, 0.62f);            build(M_HIGHTOP, &s, 8, 4);
    s = ellipsoid(0, 0.33f, -0.05f, 0.05f, 0.045f, 0.05f, 0.0f, 1.0f);               build(M_BUN, &s, 5, 3);
    /* 8.0 : coiffures stylees. Pics en eventail, crete longue, tresses plaquees, queue de cheval,
     * boucles, dessus decolore (deux tons). */
    {
        Shape l[8];
        for (int k = 0; k < 7; k++) {
            float a = ((float)k - 3.0f) * 0.32f;
            float zc = 0.06f - 0.035f * (float)(k % 3);
            l[k] = tilt(ellipsoid(sinf(a) * 0.065f, 0.3f + 0.012f * (float)(k % 2), zc - 0.02f, 0.024f, 0.07f, 0.026f, 0.0f, 1.0f),
                        -0.55f + 0.25f * (float)(k % 3), -a * 0.9f);
        }
        build_multi(M_HAIR_SPIKES, l, 7, 5, 3);
        /* crete longue : lame haute du front a la nuque, meche avant relevee */
        l[0] = ellipsoid(0, 0.3f, -0.01f, 0.03f, 0.075f, 0.135f, 0.0f, 1.0f);
        l[1] = tilt(ellipsoid(0, 0.37f, 0.08f, 0.028f, 0.075f, 0.045f, 0.0f, 1.0f), -0.7f, 0.0f);
        l[2] = tilt(ellipsoid(0, 0.33f, -0.12f, 0.026f, 0.06f, 0.04f, 0.0f, 1.0f), 0.6f, 0.0f);
        build_multi(M_HAIR_MOHAWK, l, 3, 7, 4);
        /* tresses plaquees : bandes en arc du front a la nuque, sur crane rase */
        for (int k = 0; k < 5; k++) {
            float x = ((float)k - 2.0f) * 0.037f;
            l[k] = tilt(ellipsoid(x * 0.9f, 0.205f, 0.0f, 0.017f, 0.122f - fabsf(x) * 0.25f, 0.124f, 0.0f, 0.44f),
                        0.0f, -x * 2.6f);
        }
        build_multi(M_CORNROWS, l, 5, 5, 4);
        l[0] = tilt(ellipsoid(0, 0.15f, -0.175f, 0.042f, 0.14f, 0.045f, 0.0f, 1.0f), 0.75f, 0.0f);
        l[1] = ellipsoid(0, 0.24f, -0.12f, 0.034f, 0.026f, 0.03f, 0.0f, 1.0f);                  /* elastique */
        build_multi(M_PONYTAIL, l, 2, 6, 4);
        for (int k = 0; k < 7; k++) {
            float a = (float)k * 0.9f;
            float rr = k == 6 ? 0.0f : 0.06f;
            l[k] = ellipsoid(cosf(a) * rr, 0.3f + (k == 6 ? 0.03f : 0.0f), sinf(a) * rr + 0.005f, 0.05f, 0.042f, 0.05f, 0.0f, 1.0f);
        }
        build_multi(M_CURLS, l, 7, 6, 3);
        s = ellipsoid(0, 0.255f, 0.0f, 0.108f, 0.07f, 0.118f, 0.0f, 0.5f);                    build(M_HAIR_TOP, &s, 10, 3);
    }
    build_ball();
}

const TNVtx *mesh_torso_tex(int *count)
{
    *count = torso_tex_count;
    return torso_tex;
}

const Mesh *mesh_get(MeshId id) { return &meshes[id]; }

void mesh_ball_style(int style)
{
    /* couleurs ABGR : panneau, pentagone, coutures du panneau et du pentagone */
    static const unsigned int pal[4][4] = {
        { 0xFFF6F6F6u, 0xFF1E1E22u, 0xFFB8B8C0u, 0xFF505058u },   /* classique */
        { 0xFFB4DCECu, 0xFF1E3C78u, 0xFF8AA8B4u, 0xFF14284Eu },   /* retro : cuir creme et brun */
        { 0xFF28FAE6u, 0xFF9628F0u, 0xFF1EBCACu, 0xFF701EB4u },   /* fluo */
        { 0xFF3CC4F0u, 0xFFF0FAFAu, 0xFF2C92B4u, 0xFFB4BCBCu },   /* or */
    };
    if (style < 0 || style > 3) style = 0;
    if (style == ball_style_cur) return;
    ball_style_cur = style;
    for (int k = 0; k < ball_count; k++) ball[k].color = pal[style][ball_class[k]];
}

const CNVtx *mesh_ball(int *count)
{
    *count = ball_count;
    return ball;
}

int mesh_body_parts(int hair, int accessory, int keeper, BodyPart *out, int cap)
{
    BodyPart list[56];
    int n = 0;
#define ADD(b, m, c) do { list[n].bone = (b); list[n].mesh = (m); list[n].color = (c); n++; } while (0)
    ADD(B_PELVIS, M_PELVIS, C_SHORTS);
    ADD(B_TORSO, M_TORSO, C_SHIRT);
    ADD(B_TORSO, M_COLLAR, C_TRIM);
    ADD(B_HEAD, M_NECK, C_SKIN);
    ADD(B_HEAD, M_HEAD, C_SKIN);
    ADD(B_HEAD, M_JAW, C_SKIN);
    ADD(B_HEAD, M_NOSE, C_SKIN);
    ADD(B_HEAD, M_EYE_L, C_EYE);
    ADD(B_HEAD, M_EYE_R, C_EYE);
    ADD(B_HEAD, M_EAR_L, C_SKIN);
    ADD(B_HEAD, M_EAR_R, C_SKIN);
    ADD(B_HEAD, M_BROW_L, C_HAIR);
    ADD(B_HEAD, M_BROW_R, C_HAIR);
    ADD(B_HEAD, M_MOUTH, C_HAIR);
    switch (hair) {
    case 0: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); break;
    case 2: ADD(B_HEAD, M_HAIR_AFRO, C_HAIR); break;
    case 3: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_HAIR_TRESSES, C_HAIR); break;
    case 4: ADD(B_HEAD, M_HAIR_CREST, C_HAIR); break;
    case 5: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_BEARD, C_HAIR); break;                 /* courts et barbe */
    case 6: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_DREAD_L, C_HAIR); ADD(B_HEAD, M_DREAD_R, C_HAIR);
            ADD(B_HEAD, M_DREAD_B, C_HAIR); break;                                                  /* dreadlocks */
    case 7: ADD(B_HEAD, M_HIGHTOP, C_HAIR); ADD(B_HEAD, M_MOUSTACHE, C_HAIR); break;                /* coupe haute */
    case 8: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_BUN, C_HAIR); break;                    /* chignon */
    case 9: ADD(B_HEAD, M_BEARD, C_HAIR); ADD(B_HEAD, M_MOUSTACHE, C_HAIR); break;                  /* rase, barbu */
    case 10: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_HAIR_SPIKES, C_HAIR2); break;          /* pics meches */
    case 11: ADD(B_HEAD, M_HAIR_MOHAWK, C_HAIR2); ADD(B_HEAD, M_BEARD, C_HAIR); break;               /* crete longue */
    case 12: ADD(B_HEAD, M_CORNROWS, C_HAIR); ADD(B_HEAD, M_BEARD, C_HAIR); break;                  /* tresses plaquees */
    case 13: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_PONYTAIL, C_HAIR); break;              /* queue de cheval */
    case 14: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_CURLS, C_HAIR); break;                 /* boucles */
    case 15: ADD(B_HEAD, M_HAIR_SHORT, C_HAIR); ADD(B_HEAD, M_HAIR_TOP, C_HAIR2);
             ADD(B_HEAD, M_MOUSTACHE, C_HAIR); break;                                                /* dessus decolore */
    default: break;   /* rase */
    }
    if (accessory == 1) ADD(B_HEAD, M_HEADBAND, C_WHITE);
    Bone ua[2] = { B_UARM_L, B_UARM_R }, fa[2] = { B_FARM_L, B_FARM_R };
    Bone th[2] = { B_THIGH_L, B_THIGH_R }, sh[2] = { B_SHIN_L, B_SHIN_R }, ft[2] = { B_FOOT_L, B_FOOT_R };
    for (int s = 0; s < 2; s++) {
        ADD(ua[s], M_SLEEVE, C_SHIRT);
        ADD(ua[s], M_UARM, C_SKIN);
        ADD(ua[s], M_CUFF, C_TRIM);
        ADD(fa[s], M_FARM, C_SKIN);
        if (keeper) ADD(fa[s], M_GLOVE, C_GLOVE);
        else ADD(fa[s], M_HAND, C_SKIN);
        ADD(th[s], M_SHORTS_LEG, C_SHORTS);
        ADD(th[s], M_THIGH, C_SKIN);
        ADD(sh[s], M_SHIN, C_SKIN);
        ADD(sh[s], M_CALF, C_SKIN);
        ADD(sh[s], M_KNEE, C_SKIN);
        ADD(sh[s], M_SOCK, C_SOCK);
        ADD(sh[s], M_SOCK_BAND, C_TRIM);
        ADD(ft[s], M_FOOT, C_BOOT);
        ADD(ft[s], M_SOLE, C_BOOT2);
        ADD(ft[s], s == 0 ? M_BOOT_STRIPE_L : M_BOOT_STRIPE_R, C_WHITE);
    }
    if (accessory == 2) ADD(B_UARM_L, M_ARMBAND, C_BAND);
#undef ADD
    if (n > cap) n = cap;
    memcpy(out, list, sizeof(BodyPart) * (size_t)n);
    return n;
}

int mesh_vertex_total(void) { return pool_used; }
