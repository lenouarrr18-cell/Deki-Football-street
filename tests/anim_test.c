/* Tests du squelette et des maillages : valeurs finies, pieds au sol, tete en haut, budget de sommets. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "anim.h"
#include "mesh.h"
#include "data.h"
#include "player_assets.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("ECHEC : "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static AnimInput base(void)
{
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.kick = a.tackle = a.skill = a.dive = a.stumble = a.acro = -1.0f;
    a.celebrate = -1;
    return a;
}

static float foot_y(const Skeleton *s, Bone b) { return s->bone[b].m[13]; }

/* Maillage realiste (12.0) : index valides, poids normalises (128), palette <= 8 os connus. */
static int check_piece(const SkinPiece *p, const char *name)
{
    if (!p->nidx) return 0;
    CHECK(p->nidx % 3 == 0, "%s : index %d", name, p->nidx);
    CHECK(p->npal >= 1 && p->npal <= 8, "%s : palette %d", name, p->npal);
    for (int k = 0; k < p->npal; k++) CHECK(p->palette[k] < SKIN_BONES, "%s : os %d", name, p->palette[k]);
    for (int i = 0; i < p->nidx; i++)
        if (p->idx[i] >= p->nvtx) { CHECK(0, "%s : index %d hors bornes", name, p->idx[i]); break; }
    for (int v = 0; v < p->nvtx; v++) {
        int sum = 0;
        for (int k = 0; k < 8; k++) sum += p->vtx[v].w[k];
        if (sum != 128) { CHECK(0, "%s : poids %d au sommet %d", name, sum, v); break; }
        if (!isfinite(p->vtx[v].p[0] + p->vtx[v].p[1] + p->vtx[v].p[2])) { CHECK(0, "%s : position", name); break; }
    }
    return p->nidx / 3;
}

static void check_skin_assets(void)
{
    static const char *const names[SP_COUNT] = { "tete", "yeux", "cheveux", "bras", "mains", "jambes", "maillot",
                                                 "short", "chaussettes", "chaussures" };
    int full = 0, lod = 0, hair = 0, hair_lod = 0;
    for (int i = 0; i < SP_COUNT; i++) {
        full += check_piece(&skin_pieces[i], names[i]);
        lod += check_piece(&skin_pieces_lod[i], names[i]);
    }
    int head = 0, head_lod = 0;
    for (int f = 0; f < SKIN_FACES; f++) {
        int a = check_piece(&skin_heads[f], "visage"), b = check_piece(&skin_heads_lod[f], "visage allege");
        if (a > head) head = a;
        if (b > head_lod) head_lod = b;
    }
    for (int s = 0; s < SKIN_HAIR_STYLES; s++) {
        int a = 0, b = 0;
        CHECK(skin_hair_styles[s].n <= 3, "coiffure %d : %d pieces", s, skin_hair_styles[s].n);
        for (int k = 0; k < skin_hair_styles[s].n; k++) {
            int id = skin_hair_styles[s].piece[k];
            CHECK(id >= 0 && id < SKIN_HAIR_PIECES, "coiffure %d : piece %d", s, id);
            a += check_piece(&skin_hair_pieces[id], "coiffure");
            b += check_piece(&skin_hair_pieces_lod[id], "coiffure allegee");
        }
        if (a > hair) hair = a;
        if (b > hair_lod) hair_lod = b;
    }
    full += head + hair;
    lod += head_lod + hair_lod;
    printf("Joueur realiste : %d triangles (proche), %d (lointain et ombre)\n", full, lod);
    /* 10 joueurs de champ + 2 gardiens, ombres comprises, a 60 images/s */
    CHECK(full < 3600, "budget proche %d", full);
    CHECK(lod < 1000, "budget lointain %d", lod);
}

int main(void)
{
    check_skin_assets();
    mesh_build_all();
    int total = mesh_vertex_total();
    /* bibliotheque complete (reserve de 9000 sommets) ; un joueur n'en dessine qu'une partie (une coiffure) */
    CHECK(total > 500 && total < 8500, "bibliotheque de sommets %d", total);
    int per = 0;
    for (int hair = 0; hair < HAIR_STYLES; hair++)
        for (int acc = 0; acc < 3; acc++)
            for (int gk = 0; gk < 2; gk++) {
                BodyPart parts[56];
                int n = mesh_body_parts(hair, acc, gk, parts, 56), sum = 0;
                for (int k = 0; k < n; k++) sum += mesh_get(parts[k].mesh)->count;
                if (sum > per) per = sum;
            }
    printf("Sommets : bibliotheque %d, par joueur (maximum) %d\n", total, per);
    CHECK(per > 500 && per < 5000, "budget de sommets par joueur %d", per);
    for (int id = 0; id < M_COUNT; id++) {
        const Mesh *me = mesh_get((MeshId)id);
        CHECK(me->count >= 3, "maillage %d vide", id);
        for (int k = 0; k < me->count; k++) {
            const NVtx *v = &me->v[k];
            float l = sqrtf(v->nx * v->nx + v->ny * v->ny + v->nz * v->nz);
            CHECK(isfinite(v->x) && isfinite(v->y) && isfinite(v->z) && fabsf(l - 1.0f) < 0.02f,
                  "maillage %d sommet %d invalide", id, k);
            if (failures > 10) return 1;
        }
    }
    int bc;
    mesh_ball(&bc);
    CHECK(bc > 50, "ballon");

    /* toutes les poses sur une grille de parametres */
    int poses = 0;
    for (int kind = 0; kind < 30; kind++)
        for (int f = 0; f <= 20; f++) {
            AnimInput a = base();
            float t = f / 20.0f;
            a.time = t * 3.0f;
            switch (kind) {
            case 0: a.speed = 0.0f; break;
            case 1: a.speed = 7.0f; a.phase = t * 6.2832f; break;
            case 2: a.kick = t; break;
            case 3: a.kick = t; a.kick_left = 1; break;
            case 4: a.tackle = t; break;
            case 5: a.skill = t; break;
            case 6: a.shielding = 1; break;
            case 7: a.keeper = 1; a.holding = f & 1; break;
            case 8: a.keeper = 1; a.dive = t; a.dive_side = (f & 1) ? 1.0f : -1.0f; break;
            case 9: case 10: case 11: case 12: a.celebrate = kind - 9; a.celebrate_t = t * 2.8f; break;
            case 13: case 14: case 15: case 16: a.kick = t; a.kick_type = kind - 12; break;   /* tete, volee, pique, pied tendu */
            case 17: a.tackle = t; a.tackle_kind = 1; break;
            case 18: a.stumble = t; a.speed = 3.0f; break;
            case 19: a.jockey = 1; a.speed = 2.0f; a.phase = t * 6.2832f; break;
            case 20: a.speed = 7.0f; a.phase = t * 6.2832f; a.lean = (f & 1) ? 0.4f : -0.4f; break;
            case 21: case 22: a.skill = t; a.skill_type = kind == 21 ? 1 : 4; break;
            case 26: a.throwin = 1.0f + t; break;                                              /* touche */
            case 27: case 28: case 29: a.acro = t; a.acro_kind = kind - 26; a.kick_left = f & 1; break;   /* 7.0 */
            default: a.keeper = 1; a.keeper_action = kind - 22; a.action = t; break;   /* poing, sortie, relance */
            }
            Skeleton s;
            anim_skeleton(&a, &s);
            for (int b = 0; b < B_COUNT; b++)
                for (int k = 0; k < 16; k++) CHECK(isfinite(s.bone[b].m[k]), "pose %d/%d os %d non fini", kind, f, b);
            /* les os restent des rotations pures (normales valides) */
            for (int b = 0; b < B_COUNT; b++)
                for (int c = 0; c < 3; c++) {
                    const float *v = &s.bone[b].m[c * 4];
                    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                    CHECK(fabsf(l - 1.0f) < 0.01f, "pose %d os %d echelle %f", kind, b, l);
                }
            float head = s.bone[B_HEAD].m[13];
            if (kind == 26 && f == 0) {
                /* touche : les deux mains au-dessus de la tete */
                for (int b = B_FARM_L; b <= B_FARM_R; b += 2) {
                    float hy = s.bone[b].m[13] - SK_FARM * s.bone[b].m[5];
                    CHECK(hy > head, "touche : main %d sous la tete (%f < %f)", b, hy, head);
                }
            }
            if (kind <= 3 || kind == 6 || kind == 7 || kind == 20)
                CHECK(head > (kind == 7 ? 1.2f : 1.35f) && head < 1.9f, "pose %d/%d tete a %f m", kind, f, head);
            float fl = foot_y(&s, B_FOOT_L), fr = foot_y(&s, B_FOOT_R);
            CHECK(fl > -0.15f && fr > -0.15f, "pose %d/%d pied sous le sol (%f, %f)", kind, f, fl, fr);
            if (kind == 0 || kind == 7) CHECK(fminf(fl, fr) < 0.2f, "pose %d : pieds en l'air", kind);
            poses++;
            if (failures > 10) return 1;
        }
    /* 9.0 : melange inertiel. Fin d'un tacle glisse puis course : sans etat, la pose saute d'une image a
     * l'autre ; avec l'etat, chaque image ne deplace un pied que de quelques centimetres de plus que la course. */
    {
        AnimState st;
        memset(&st, 0, sizeof st);
        Skeleton prev, cur, raw0, raw1;
        float worst = 0.0f, raw_jump = 0.0f;
        for (int f = 0; f < 60; f++) {
            AnimInput a = base();
            a.speed = 6.0f; a.phase = f * 0.25f; a.time = f / 60.0f;
            a.accel = f < 30 ? 4.0f : -6.0f;
            a.back = f > 45 ? 1.0f : 0.0f;
            if (f < 20) { a.tackle = f / 20.0f; a.tackle_kind = 1; }
            anim_skeleton_ex(&a, &st, 1.0f / 60.0f, &cur);
            anim_skeleton(&a, f == 20 ? &raw1 : &raw0);
            if (f == 19) prev = cur;
            if (f == 20) {
                AnimInput b = base(); b.speed = 6.0f; b.phase = 19 * 0.25f; b.tackle = 0.95f; b.tackle_kind = 1;
                anim_skeleton(&b, &raw0);
                for (int k = B_FOOT_L; k <= B_FOOT_R; k += 3)
                    raw_jump = fmaxf(raw_jump, hypotf(raw1.bone[k].m[12] - raw0.bone[k].m[12], raw1.bone[k].m[13] - raw0.bone[k].m[13]));
                for (int k = B_FOOT_L; k <= B_FOOT_R; k += 3)
                    worst = fmaxf(worst, hypotf(cur.bone[k].m[12] - prev.bone[k].m[12], cur.bone[k].m[13] - prev.bone[k].m[13]));
            }
            for (int b = 0; b < B_COUNT; b++)
                for (int q = 0; q < 16; q++) CHECK(isfinite(cur.bone[b].m[q]), "melange inertiel : valeur non finie");
        }
        CHECK(raw_jump > 0.25f, "test du melange : la fin du tacle devrait sauter sans etat (%.2f m)", raw_jump);
        CHECK(worst < 0.5f * raw_jump, "melange inertiel : saut de %.2f m (sans etat %.2f m)", worst, raw_jump);
        printf("Melange inertiel : saut de pose %.2f m -> %.2f m a la fin d'un tacle\n", raw_jump, worst);
    }
    printf("Poses verifiees : %d\n", poses);
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
