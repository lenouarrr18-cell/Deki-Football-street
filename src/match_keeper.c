/*
 * Gardiens de but : placement sur l'angle, sorties dans les pieds, centres (prise ou poing),
 * plongeons recalcules a chaque image, prises, parades et relance.
 */
#include "match_internal.h"

/* Prise de balle par le gardien. */
static void keeper_catch(Match *m, int pi, float hold, int was_shot)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (was_shot && m->shot_live && m->shot_taker >= 0) stats_of(m, m->shot_taker)->shots_on++;
    /* passe en retrait captee : passe reussie pour le passeur */
    if (b->last_was_pass && b->last_kicker >= 0 && b->last_kicker != pi && m->players[b->last_kicker].team == p->team)
        stats_of(m, b->last_kicker)->passes_ok++;
    b->last_was_pass = 0;
    if (was_shot && spd >= 6.0f) {
        stats_of(m, pi)->saves++;
        m->events |= EV_SAVE;
        m->last_save_keeper = pi;
        highlight(m, HL_SAVE, pi);
    }
    b->held_by = pi;
    /* le temps que le bloc s'ecarte (8.0) ; l'humain prend la main du gardien et relance lui-meme */
    b->hold_timer = fmaxf(hold, 2.0f);
    if (!m->lock_human && !m->training && !m->so_live) {
        if (m->human >= 0 && m->players[m->human].team == p->team) {
            m->human = pi;
            m->shot_charge = -1.0f;
            m->events |= EV_SWITCH;
            b->hold_timer = 6.0f;
        } else if (m->human2 >= 0 && m->players[m->human2].team == p->team) {
            m->human2 = pi;
            m->shot_charge2 = -1.0f;
            b->hold_timer = 6.0f;
        }
    }
    b->vx = b->vy = b->vz = 0.0f;
    b->curl = 0.0f;
    b->last_team = p->team;
    b->receiver = -1;
    b->controller = -1;
    m->shot_live = 0;
    m->events |= EV_CATCH;
}

/* Ballon repousse par le gardien. Il ne continue jamais vers le but :
 * kind 0 = parade sur le cote, 1 = claquette au-dessus de la barre, 2 = relache devant lui, 3 = poing. */
static void keeper_deflect(Match *m, int pi, int kind, float side)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(m, p->team);            /* sens qui eloigne du but */
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    int was_shot = m->shot_live && b->last_team != p->team;
    if (was_shot && m->shot_taker >= 0) stats_of(m, m->shot_taker)->shots_on++;
    if (side == 0.0f) side = b->z >= p->z ? 1.0f : -1.0f;
    switch (kind) {
    case 1:     /* par-dessus : vers la ligne de but mais au-dessus de la barre */
        b->vx = -s * 2.5f;
        b->vz = side * 1.5f;
        b->vy = 7.0f + 1.5f * rnd(m);
        if (b->y < 1.2f) b->y = 1.2f;
        break;
    case 2:     /* relache : le ballon roule a un ou deux metres devant */
        b->vx = s * (1.5f + 2.0f * rnd(m));
        b->vz = side * rnd(m) * 1.5f;
        b->vy = 1.0f;
        break;
    case 3:     /* poing : degagement loin devant */
        b->vx = s * (7.0f + 4.0f * rnd(m));
        b->vz = side * (2.0f + 4.0f * rnd(m));
        b->vy = 4.5f + 2.0f * rnd(m);
        p->keeper_action = GK_PUNCH;
        p->action_timer = 0.35f;
        highlight(m, HL_PUNCH, pi);
        break;
    default:    /* parade : detourne loin du cadre, vers l'exterieur */
        b->vx = s * (2.0f + spd * 0.2f * rnd(m));
        b->vz = side * (3.5f + spd * 0.25f + 2.0f * rnd(m));
        b->vy = 1.5f + 3.0f * rnd(m);
        break;
    }
    b->curl = 0.0f;
    b->controller = -1;
    b->held_by = -1;
    if (b->last_kicker != pi) b->prev_kicker = b->last_kicker;
    b->last_kicker = pi;
    b->last_team = p->team;
    b->receiver = -1;
    p->kick_cooldown = 0.6f;
    m->shot_live = 0;
    m->events |= EV_TOUCH;
    if (was_shot && spd >= 6.0f) {
        stats_of(m, pi)->saves++;
        m->events |= EV_SAVE;
        m->last_save_keeper = pi;
        if (kind != 3) highlight(m, HL_PARRY, pi);
    }
}

/* Contact du gardien avec le ballon (debout, plonge ou en sortie aerienne).
 * handling 0..1 : qualite de la prise. Les parades sortent du cadre. */
static void keeper_touch(Match *m, int pi, float handling, float hold)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz + b->vy * b->vy * 0.3f);
    int was_shot = b->last_team >= 0 && b->last_team != p->team && !b->last_was_pass;
    float catch_p = handling * (spd < 9.0f ? 1.0f : spd < 14.0f ? 0.75f : spd < 18.0f ? 0.55f : 0.4f);
    if (rnd(m) < catch_p) { keeper_catch(m, pi, hold, was_shot); return; }
    if (b->y > m->goal_h * 0.72f && spd > 9.0f) keeper_deflect(m, pi, 1, 0.0f);
    else if (spd < 11.0f && rnd(m) < 0.5f) keeper_deflect(m, pi, 2, 0.0f);
    else keeper_deflect(m, pi, 0, 0.0f);
}

static float keeper_handling(const Match *m, const Player *p)
{
    float h = 0.62f + 0.22f * A(p, ATTR_DEFENSE) + 0.16f * A(p, ATTR_CONTROL);
    return clampf(h * (0.75f + 0.25f * skill(m, p->team)), 0.3f, 0.98f);
}

/* Lance un plongeon vers (zc, yc), atteint dans t secondes. */
void keeper_start_dive(Match *m, int pi, float zc, float yc, float t)
{
    Player *p = &m->players[pi];
    float dz = zc - p->z;
    p->dive_timer = DIVE_TIME;
    p->dive_dir = dz > 0.0f ? 1.0f : -1.0f;
    float need = fabsf(dz) - 0.55f;
    float tt = fmaxf(0.12f, fminf(t, DIVE_LAND) - DIVE_PUSH * 0.5f);
    p->dive_speed = clampf(need / tt, 1.5f, 2.6f + 2.0f * A(p, ATTR_ACCEL));
    p->dive_height = clampf((yc - 0.35f) / 1.5f, 0.0f, 1.0f);
    p->face = attack_dir(m, p->team) > 0.0f ? 1.5708f : -1.5708f;
    p->vx = 0.0f;
    p->keeper_action = GK_NONE;
}

/* Gardien (§6.4) : se place sur la bissectrice de l'angle de tir et avance quand le ballon approche,
 * recule sur les ballons aeriens, sort dans les pieds sur un face-a-face, capte les centres, plonge
 * avec une trajectoire recalculee a chaque image. */
/* Tir adverse rapide en cours : le gardien reste sur sa ligne pour plonger. */
static int opp_shot_fast(const Match *m, const Player *p)
{
    const Ball *b = &m->ball;
    return b->last_team >= 0 && b->last_team != p->team && !b->last_was_pass &&
           b->vx * b->vx + b->vz * b->vz > 64.0f;
}

void keeper_update(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(m, p->team);
    float own_goal_x = -s * m->hl;
    float bd = dist2d(b->x, b->z, own_goal_x, 0.0f);
    float k = field_scale(m);
    *speed = run_speed(m, p, AI_SPEED * 1.1f);
    if (p->action_timer > 0.0f) { *tx = p->x; *tz = p->z; *speed = 0.0f; return; }

    /* placement : sur l'axe but-ballon, d'autant plus avance que le ballon est proche et central */
    float adv = clampf(0.5f + (14.0f * k - bd) * 0.06f, 0.5f, 1.2f);
    if (bd > 18.0f * k) adv = 1.0f + 0.6f * k;
    float ux = (b->x - own_goal_x) / (bd + 0.01f), uz = b->z / (bd + 0.01f);
    if (ux * s < 0.2f) { ux = s * 0.2f; uz = uz > 0.0f ? 0.98f : -0.98f; }
    *tx = own_goal_x + ux * adv;
    *tz = clampf(uz * adv * 1.2f + b->z * 0.12f, -m->goal_hw + 0.25f, m->goal_hw - 0.25f);

    if (b->held_by == pi || m->setpiece) return;   /* balle arretee : le gardien se place et attend */
    int opp_shot = b->held_by < 0 && b->last_team >= 0 && b->last_team != p->team;

    /* ballon aerien qui retombe pres du but : recule (lob) ou va le capter (centre) */
    if (b->held_by < 0 && b->controller < 0 && b->y > 1.0f && b->vy > -12.0f && !m->shot_live) {
        float disc = b->vy * b->vy + 2.0f * GRAVITY * (b->y - 1.9f);
        float tl = disc > 0.0f ? (b->vy + sqrtf(disc)) / GRAVITY : 0.0f;   /* temps pour redescendre a 1.9 m */
        float lx = b->x + b->vx * tl, lz = b->z + b->vz * tl;
        float dl = fabsf(lx - own_goal_x);
        if (dl < 4.5f * fmaxf(0.8f, k) && fabsf(lz) < m->goal_hw + 2.5f && (lx - own_goal_x) * s > -0.3f) {
            float dk = dist2d(p->x, p->z, lx, lz);
            if (dk < run_speed(m, p, PLAYER_SPRINT) * tl + 1.0f && dl > 0.8f) {
                *tx = lx; *tz = lz;                         /* sort capter le centre */
                *speed = run_speed(m, p, PLAYER_SPRINT);
            } else {
                *tx = own_goal_x + s * 0.4f;                /* lob : retour sur la ligne */
                *tz = clampf(lz, -m->goal_hw + 0.3f, m->goal_hw - 0.3f);
                *speed = run_speed(m, p, PLAYER_SPRINT);
            }
        }
    }

    /* face-a-face : un adversaire file seul vers le but, le gardien sort dans ses pieds */
    if (b->controller >= 0 && m->players[b->controller].team != p->team) {
        Player *c = &m->players[b->controller];
        float cd = dist2d(c->x, c->z, own_goal_x, 0.0f);
        int covered = 0;
        for (int j = 0; j < m->num_players; j++) {
            Player *q = &m->players[j];
            if (q->team != p->team || j == pi || !active(q)) continue;
            if ((q->x - c->x) * s < 0.0f && dist2d(q->x, q->z, c->x, c->z) < cd * 0.8f &&
                fabsf(q->z - c->z) < 2.0f) covered = 1;
        }
        /* Triangle maintenu par l'humain : le gardien sort sur le porteur, ou qu'il soit */
        int rush = m->keeper_rush[p->team] > 0.0f;
        if (rush || (!covered && cd < 8.0f * fmaxf(0.8f, k) && fabsf(c->z) < m->goal_hw + 3.0f &&
            in_penalty_zone(m, p->team, c->x, c->z))) {
            *tx = b->x; *tz = b->z;
            *speed = run_speed(m, p, PLAYER_SPRINT * 1.05f);
            float d = dist2d(p->x, p->z, b->x, b->z);
            /* hors de sa surface, le gardien ne peut pas se jeter avec les mains : il bloque seulement */
            if (d < 1.25f && p->kick_cooldown <= 0.0f && in_penalty_zone(m, p->team, p->x, p->z)) {
                /* plongeon dans les pieds : reussite selon les reflexes face a la technique du porteur */
                float win = 0.35f + 0.4f * A(p, ATTR_DEFENSE) + 0.2f * A(p, ATTR_ACCEL) -
                            0.35f * A(c, ATTR_TECHNIQUE) - 0.15f * A(c, ATTR_CONTROL);
                p->keeper_action = GK_SMOTHER;
                p->action_timer = 0.45f;
                p->face = atan2f(b->x - p->x, b->z - p->z);
                if (rnd(m) < clampf(win, 0.15f, 0.8f) * skill(m, p->team)) {
                    keeper_catch(m, pi, 1.2f, 0);
                    c->kick_cooldown = 0.6f;
                    highlight(m, HL_SMOTHER, pi);
                } else {
                    p->kick_cooldown = 0.9f;               /* efface : le gardien est au sol */
                }
                return;
            }
        }
    }

    /* sortie demandee sur un ballon libre : le gardien va le chercher */
    if (m->keeper_rush[p->team] > 0.0f && b->controller < 0 && b->held_by < 0 && !opp_shot_fast(m, p)) {
        *tx = b->x; *tz = b->z;
        *speed = run_speed(m, p, PLAYER_SPRINT * 1.05f);
    }

    /* plongeon : trajectoire du ballon projetee sur la ligne du gardien, recalculee a chaque image */
    float to_goal = -b->vx * s;
    if (opp_shot && !b->last_was_pass && to_goal > 5.0f && fabsf(b->x - own_goal_x) < 16.0f) {
        float t = (b->x - p->x) * -s / to_goal;
        if (t > 0.0f && t < 1.1f) {
            float zc = b->z + b->vz * t + 0.5f * b->curl * b->vx * t * t;
            float yc = fmaxf(0.0f, b->y + b->vy * t - 0.5f * GRAVITY * t * t);
            float dz = zc - p->z;
            /* temps de reaction : un gardien rapide attend moins pour partir */
            float react = 0.24f - 0.1f * A(p, ATTR_DEFENSE) + 0.05f * (1.0f - skill(m, p->team));
            float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
            float travelled = dist2d(b->x, b->z, m->players[b->last_kicker >= 0 ? b->last_kicker : pi].x,
                                     m->players[b->last_kicker >= 0 ? b->last_kicker : pi].z) / (spd + 0.1f);
            if (travelled < react) { *tx = p->x; *tz = p->z; *speed = 0.0f; return; }   /* lit la frappe */
            if (fabsf(dz) > 0.42f && fabsf(zc) < m->goal_hw + 0.8f && yc < m->goal_h + 0.5f) {
                keeper_start_dive(m, pi, zc, yc, t);
                return;
            }
            /* tir sur lui : pas chasses pour se replacer dans l'axe */
            *tz = clampf(zc, -m->goal_hw, m->goal_hw);
            *tx = p->x;
            *speed = 1.0f + 0.8f * A(p, ATTR_ACCEL);
        }
    }

    /* contact (prise, claquette, poing sur un centre) */
    if (b->held_by < 0 && p->kick_cooldown <= 0.0f && b->controller != pi) {
        /* sans plonger, le gardien ne couvre que son corps et ses bras (le plongeon fait le reste) */
        float reach = opp_shot && sqrtf(b->vx * b->vx + b->vz * b->vz) > 8.0f ?
                      0.36f + 0.16f * A(p, ATTR_BALANCE) : KEEPER_REACH * (0.95f + 0.3f * A(p, ATTR_BALANCE));
        float jump = 2.35f + 0.4f * A(p, ATTR_BALANCE);           /* hauteur atteinte bras tendus */
        float d = dist2d(p->x, p->z, b->x, b->z);
        if (d < reach && b->y < jump && in_penalty_zone(m, p->team, p->x, p->z)) {
            if (b->y > 1.4f && !opp_shot) return;                 /* passe d'un coequipier : la laisse */
            if (b->y > 1.4f && !m->shot_live) {
                /* duel aerien : un attaquant au contact pousse au poing */
                int contested = 0;
                for (int j = 0; j < m->num_players; j++) {
                    Player *q = &m->players[j];
                    if (q->team != p->team && active(q) && dist2d(q->x, q->z, b->x, b->z) < 1.2f) contested = 1;
                }
                float h = keeper_handling(m, p) * (contested ? 0.6f : 0.95f);
                if (rnd(m) < h) keeper_catch(m, pi, 1.6f, 0);
                else keeper_deflect(m, pi, 3, b->z >= 0.0f ? 1.0f : -1.0f);
                return;
            }
            if (!opp_shot) {
                /* passe en retrait au pied d'un coequipier : interdit de la prendre a la main (8.0), le
                 * gardien la joue en une touche ; ballon libre : prise facile */
                if (b->last_team == p->team && b->last_was_pass && b->last_kicker >= 0 && b->last_kicker != pi &&
                    b->y < 0.6f && !m->training) {
                    p->face = atan2f(attack_dir(m, p->team), 0.0f);
                    keeper_distribute(m, pi, 0);
                    p->kick_cooldown = 0.5f;
                    return;
                }
                keeper_catch(m, pi, 1.6f, 0);
                return;
            }
            keeper_touch(m, pi, keeper_handling(m, p), 1.6f);
        }
    }
}

/* Plongeon en cours : appel, envol lateral, reception, relevement ; parade ou prise du ballon. */
/* Plongeon en cours : appel, envol lateral, reception, relevement ; prise, parade ou claquette. */
void keeper_dive(Match *m, int pi, float dt)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float e = DIVE_TIME - p->dive_timer;
    p->vx = 0.0f;
    if (e < DIVE_PUSH) p->vz = p->dive_dir * p->dive_speed * 0.35f * (e / DIVE_PUSH);
    else if (e < DIVE_LAND) p->vz = p->dive_dir * p->dive_speed;
    else p->vz *= fmaxf(0.0f, 1.0f - 7.0f * dt);   /* glisse puis s'arrete au sol */

    if (b->held_by >= 0 || p->kick_cooldown > 0.0f || e > DIVE_LAND + 0.15f) return;
    /* tout le corps est allonge du cote du plongeon ; les mains au bout, a la hauteur choisie */
    float hy = 0.3f + 1.45f * p->dive_height;
    float reach = 0.4f + 0.3f * A(p, ATTR_BALANCE);
    float best = 1e9f;
    for (int i = 0; i <= 3; i++) {                  /* pieds -> mains */
        float bz = p->z + p->dive_dir * (0.6f * i / 3.0f) * fminf(1.0f, e / DIVE_PUSH + 0.3f);
        float dd = dist2d(p->x, bz, b->x, b->z) - (i == 3 ? reach : 0.38f);
        if (dd < best) best = dd;
    }
    if (best > 0.0f || fabsf(b->y - hy) > 1.0f) return;
    /* prise plus difficile en extension maximale ou sur une frappe lourde */
    float handling = keeper_handling(m, p) * (e < DIVE_LAND ? 0.8f : 0.6f);
    keeper_touch(m, pi, handling, 1.8f);
    if (b->held_by < 0 && p->kick_cooldown > 0.0f && b->vx * attack_dir(m, p->team) > 0.0f)
        b->vz = fabsf(b->vz) * p->dive_dir;         /* parade dans le sens du plongeon */
}
