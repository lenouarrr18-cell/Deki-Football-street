/*
 * Logique de match du prototype (Phases 1-2 du cahier des charges, version minimale).
 * Variante de but : A (buts de handball avec gardien). La variante B (petit poteau) viendra en Phase 3.
 */
#include <math.h>
#include "match.h"

#define L FIELD_HALF_LENGTH
#define W FIELD_HALF_WIDTH

#define GRAVITY          20.0f
#define PLAYER_SPEED     6.0f
#define PLAYER_SPRINT    8.5f
#define AI_SPEED         5.4f
#define PLAYER_ACCEL     8.0f
#define CONTROL_RADIUS   0.70f
#define TACKLE_RADIUS    1.10f
#define PLAYER_RADIUS    0.30f
#define KEEPER_REACH     1.10f

/* ---------- utilitaires ---------- */

static float rnd(Match *m)
{
    m->rng = m->rng * 1664525u + 1013904223u;
    return (float)(m->rng >> 8) / 16777216.0f;
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float attack_dir(int team)
{
    return team == 0 ? 1.0f : -1.0f;
}

static float dist2d(float ax, float az, float bx, float bz)
{
    float dx = ax - bx, dz = az - bz;
    return sqrtf(dx * dx + dz * dz);
}

/* ---------- initialisation ---------- */

static void reset_positions(Match *m)
{
    for (int i = 0; i < NUM_PLAYERS; i++) {
        Player *p = &m->players[i];
        p->x = p->home_x;
        p->z = p->home_z;
        p->vx = p->vz = 0.0f;
        p->face = p->team == 0 ? 1.5708f : -1.5708f;
        p->kick_cooldown = 0.0f;
        p->tackle_timer = 0.0f;
    }
    Ball *b = &m->ball;
    b->x = 0.0f; b->y = BALL_RADIUS; b->z = 0.0f;
    b->vx = b->vy = b->vz = 0.0f;
    b->held_by = -1;
    b->hold_timer = 0.0f;
    b->last_team = -1;
    b->controller = -1;
}

void match_init(Match *m, unsigned int seed)
{
    /* Formation 1-2-2 pour l'equipe qui attaque vers +x ; l'autre est symetrique. */
    static const float form[TEAM_SIZE][2] = {
        { -L + 0.8f,  0.0f },  /* gardien */
        { -11.0f,    -5.0f },
        { -11.0f,     5.0f },
        {  -3.0f,    -4.0f },
        {  -1.5f,     2.5f },
    };

    for (int t = 0; t < 2; t++) {
        for (int k = 0; k < TEAM_SIZE; k++) {
            Player *p = &m->players[t * TEAM_SIZE + k];
            p->team = t;
            p->role = k == 0 ? ROLE_GOALKEEPER : ROLE_FIELD;
            p->home_x = form[k][0] * attack_dir(t);
            p->home_z = form[k][1] * attack_dir(t);
        }
    }
    m->score[0] = m->score[1] = 0;
    m->time_left = MATCH_DURATION;
    m->state = STATE_PLAYING;
    m->state_timer = 0.0f;
    m->human = 4;   /* attaquant de l'equipe domicile, le plus proche du ballon au coup d'envoi */
    m->last_scorer_team = -1;
    m->rng = seed ? seed : 1u;
    reset_positions(m);
}

/* ---------- actions sur le ballon ---------- */

static void kick(Match *m, int pi, float dx, float dz, float power, float loft)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.001f) { dx = sinf(p->face); dz = cosf(p->face); l = 1.0f; }
    dx /= l; dz /= l;
    b->vx = dx * power;
    b->vz = dz * power;
    b->vy = loft;
    b->held_by = -1;
    b->last_team = p->team;
    /* place le ballon juste devant le joueur pour eviter de le "retoucher" */
    b->x = p->x + dx * 0.5f;
    b->z = p->z + dz * 0.5f;
    if (b->y < BALL_RADIUS) b->y = BALL_RADIUS;
    p->kick_cooldown = 0.35f;
}

/* Frappe vers un point en dosant la puissance selon la distance (passe au sol). */
static void pass_to_point(Match *m, int pi, float tx, float tz, float loft)
{
    Player *p = &m->players[pi];
    float d = dist2d(p->x, p->z, tx, tz);
    float power = clampf(d * 1.3f + 4.0f, 7.0f, 17.0f);
    kick(m, pi, tx - p->x, tz - p->z, power, loft);
}

/* Meilleur coequipier pour une passe : vers l'avant, si possible dans la direction donnee. */
static int choose_receiver(Match *m, int pi, float dirx, float dirz, int use_cone)
{
    Player *p = &m->players[pi];
    int best = -1;
    float best_score = -1e9f;
    for (int i = 0; i < NUM_PLAYERS; i++) {
        Player *q = &m->players[i];
        if (i == pi || q->team != p->team || q->role == ROLE_GOALKEEPER) continue;
        float dx = q->x - p->x, dz = q->z - p->z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 2.0f || d > 22.0f) continue;
        float score;
        if (use_cone) {
            float dot = (dx * dirx + dz * dirz) / d;
            if (dot < 0.5f) continue;
            score = dot * 10.0f - d * 0.2f;
        } else {
            score = dx * attack_dir(p->team) - d * 0.3f;
        }
        /* penalise les receveurs marques */
        for (int j = 0; j < NUM_PLAYERS; j++) {
            Player *o = &m->players[j];
            if (o->team == p->team) continue;
            if (dist2d(o->x, o->z, q->x, q->z) < 1.5f) score -= 4.0f;
        }
        if (score > best_score) { best_score = score; best = i; }
    }
    return best;
}

static int nearest_opponent_dist_below(Match *m, int pi, float radius)
{
    Player *p = &m->players[pi];
    for (int j = 0; j < NUM_PLAYERS; j++) {
        Player *o = &m->players[j];
        if (o->team == p->team) continue;
        if (dist2d(o->x, o->z, p->x, p->z) < radius) return 1;
    }
    return 0;
}

static void dribble(Match *m, int pi)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float tx = p->x + sinf(p->face) * 0.55f;
    float tz = p->z + cosf(p->face) * 0.55f;
    b->vx = p->vx + (tx - b->x) * 10.0f;
    b->vz = p->vz + (tz - b->z) * 10.0f;
    b->last_team = p->team;
}

/* ---------- decisions ---------- */

/* IA d'un joueur de champ qui a le ballon. */
static void ai_on_ball(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float s = attack_dir(p->team);
    float goal_x = s * L;
    float dg = dist2d(p->x, p->z, goal_x, 0.0f);

    if (dg < 13.0f && fabsf(p->z) < 8.0f) {
        float tz = (rnd(m) * 2.0f - 1.0f) * (GOAL_HALF_WIDTH - 0.3f);
        kick(m, pi, goal_x - p->x, tz - p->z, 15.0f + rnd(m) * 4.0f, 1.0f + rnd(m) * 2.0f);
        return;
    }
    int pressured = nearest_opponent_dist_below(m, pi, 2.0f);
    int r = choose_receiver(m, pi, 0, 0, 0);
    if (r >= 0) {
        Player *q = &m->players[r];
        float gain = (q->x - p->x) * s;          /* metres gagnes vers le but adverse */
        float rate;
        if (gain > 3.0f) rate = pressured ? 0.06f : 0.02f;
        else             rate = pressured ? 0.015f : 0.002f;
        if (rnd(m) < rate) {
            pass_to_point(m, pi, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f, 0.5f);
            return;
        }
    }
    dribble(m, pi);
}

/* Vitesse souhaitee d'un joueur de champ controle par l'IA. */
static void ai_field_target(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(p->team);

    /* le plus proche du ballon de son equipe va le chercher */
    int chaser = -1;
    float best = 1e9f;
    for (int i = 0; i < NUM_PLAYERS; i++) {
        Player *q = &m->players[i];
        if (q->team != p->team || q->role == ROLE_GOALKEEPER || i == m->human) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < best) { best = d; chaser = i; }
    }
    int team_has_ball = b->controller >= 0 && m->players[b->controller].team == p->team;

    if (pi == chaser && !team_has_ball) {
        *tx = b->x + b->vx * 0.3f;
        *tz = b->z + b->vz * 0.3f;
        *speed = AI_SPEED * 1.1f;
        return;
    }
    if (pi == b->controller) {
        /* avance vers le but adverse */
        *tx = s * L;
        *tz = p->z * 0.7f;
        *speed = AI_SPEED * 0.85f;
        return;
    }
    /* soutien / repli : position de formation decalee vers le ballon */
    int forward = p->home_x * s > -6.0f;
    if (b->last_team == p->team) {
        /* attaque : les attaquants se projettent devant le porteur, les defenseurs suivent */
        *tx = b->x + s * (forward ? 7.0f : -3.0f) + p->home_x * 0.2f;
        *tz = p->home_z * 1.3f + b->z * 0.2f;
    } else {
        /* defense : repli entre le ballon et son but */
        *tx = p->home_x * 0.8f + b->x * 0.5f - s * 1.5f;
        *tz = p->home_z * 0.7f + b->z * 0.4f;
    }
    *tx = clampf(*tx, -L + 2.0f, L - 2.0f);
    *tz = clampf(*tz, -W + 1.0f, W - 1.0f);
    *speed = AI_SPEED * 0.85f;
}

static void keeper_update(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float own_goal_x = -attack_dir(p->team) * L;
    float line_x = own_goal_x + attack_dir(p->team) * 0.7f;

    *tx = line_x;
    *tz = clampf(b->z * 0.6f, -GOAL_HALF_WIDTH + 0.2f, GOAL_HALF_WIDTH - 0.2f);
    /* sort legerement quand le ballon approche */
    if (fabsf(b->x - own_goal_x) < 7.0f)
        *tx = line_x + attack_dir(p->team) * 1.0f;
    *speed = AI_SPEED;

    if (b->held_by == pi)
        return;   /* la relance est geree dans update_players */
    /* arret */
    if (b->held_by < 0 && p->kick_cooldown <= 0.0f) {
        float d = dist2d(p->x, p->z, b->x, b->z);
        if (d < KEEPER_REACH && b->y < GOAL_HEIGHT + 0.3f) {
            float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
            float catch_p = spd < 10.0f ? 0.95f : 0.55f;
            if (rnd(m) < catch_p) {
                b->held_by = pi;
                b->hold_timer = 1.0f;
                b->vx = b->vy = b->vz = 0.0f;
                b->last_team = p->team;
            } else {
                /* rate : ne peut pas retenter tout de suite */
                p->kick_cooldown = 0.5f;
                b->vx *= 0.7f; b->vz *= 0.7f;
            }
        }
    }
}

/* ---------- mise a jour ---------- */

static void switch_to_nearest(Match *m, int exclude_current)
{
    Ball *b = &m->ball;
    int best = m->human;
    float bd = 1e9f;
    for (int i = 0; i < TEAM_SIZE; i++) {
        Player *q = &m->players[i];
        if (q->role == ROLE_GOALKEEPER) continue;
        if (exclude_current && i == m->human) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < bd) { bd = d; best = i; }
    }
    m->human = best;
}

static void update_ball(Match *m, float dt)
{
    Ball *b = &m->ball;

    if (b->held_by >= 0) {
        Player *k = &m->players[b->held_by];
        b->x = k->x + attack_dir(k->team) * 0.4f;
        b->z = k->z;
        b->y = 1.0f;
        b->vx = b->vy = b->vz = 0.0f;
        return;
    }

    b->vy -= GRAVITY * dt;
    b->x += b->vx * dt;
    b->y += b->vy * dt;
    b->z += b->vz * dt;

    int on_ground = 0;
    if (b->y <= BALL_RADIUS) {
        b->y = BALL_RADIUS;
        if (b->vy < -1.5f) b->vy = -b->vy * 0.5f;
        else { b->vy = 0.0f; on_ground = 1; }
    }
    float k = on_ground ? (1.0f - 1.4f * dt) : (1.0f - 0.1f * dt);
    b->vx *= k;
    b->vz *= k;

    b->roll += sqrtf(b->vx * b->vx + b->vz * b->vz) * dt / BALL_RADIUS;
    if (b->roll > 6.2832f) b->roll -= 6.2832f;

    /* murs lateraux */
    if (b->z > W - BALL_RADIUS)  { b->z = W - BALL_RADIUS;  b->vz = -b->vz * 0.6f; }
    if (b->z < -W + BALL_RADIUS) { b->z = -W + BALL_RADIUS; b->vz = -b->vz * 0.6f; }

    /* lignes de fond : but ou rebond */
    int in_mouth = fabsf(b->z) < GOAL_HALF_WIDTH - BALL_RADIUS && b->y < GOAL_HEIGHT;
    if (fabsf(b->x) > L - BALL_RADIUS) {
        if (in_mouth) {
            if (fabsf(b->x) > L + BALL_RADIUS) {
                int scorer = b->x > 0 ? 0 : 1;
                m->score[scorer]++;
                m->last_scorer_team = scorer;
                m->state = STATE_GOAL;
                m->state_timer = 2.0f;
                b->vx = b->vz = 0.0f;
            }
        } else {
            float sx = b->x > 0 ? 1.0f : -1.0f;
            b->x = sx * (L - BALL_RADIUS);
            b->vx = -b->vx * 0.6f;
        }
    }
}

static void update_players(Match *m, const InputState *in, float dt)
{
    Ball *b = &m->ball;

    /* 1. qui controle le ballon ? (tacles prioritaires) */
    b->controller = -1;
    if (b->held_by < 0 && b->y < 0.8f) {
        float best = 1e9f;
        int best_tackler = -1;
        for (int i = 0; i < NUM_PLAYERS; i++) {
            Player *p = &m->players[i];
            if (p->kick_cooldown > 0.0f || p->role == ROLE_GOALKEEPER) continue;
            float d = dist2d(p->x, p->z, b->x, b->z);
            if (p->tackle_timer > 0.0f && d < TACKLE_RADIUS) best_tackler = i;
            if (d < CONTROL_RADIUS && d < best) { best = d; b->controller = i; }
        }
        if (best_tackler >= 0 && (b->controller < 0 ||
            m->players[b->controller].team != m->players[best_tackler].team)) {
            /* tacle reussi : le tacleur recupere le ballon */
            Player *t = &m->players[best_tackler];
            if (b->controller >= 0) m->players[b->controller].kick_cooldown = 0.6f;
            b->vx = sinf(t->face) * 3.0f;
            b->vz = cosf(t->face) * 3.0f;
            b->last_team = t->team;
            t->tackle_timer = 0.0f;
            b->controller = best_tackler;
        }
        /* un tir tres puissant n'est pas controle, il est devie */
        if (b->controller >= 0) {
            float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
            Player *c = &m->players[b->controller];
            if (spd > 14.0f && b->last_team != c->team) {
                b->vx *= -0.3f; b->vz *= -0.3f;
                c->kick_cooldown = 0.25f;
                b->controller = -1;
            }
        }
    }

    /* 2. intentions de chaque joueur */
    for (int i = 0; i < NUM_PLAYERS; i++) {
        Player *p = &m->players[i];
        float tx = p->x, tz = p->z, speed = 0.0f;
        float dirx = 0.0f, dirz = 0.0f;
        int has_dir = 0;

        if (p->kick_cooldown > 0.0f) p->kick_cooldown -= dt;

        if (p->tackle_timer > 0.0f) {
            p->tackle_timer -= dt;
            p->vx *= (1.0f - 3.0f * dt);
            p->vz *= (1.0f - 3.0f * dt);
            goto integrate;
        }

        if (i == m->human && in) {
            dirx = in->move_x; dirz = in->move_z;
            speed = in->sprint ? PLAYER_SPRINT : PLAYER_SPEED;
            has_dir = 1;
            if (b->controller == i) {
                if (in->shoot) {
                    kick(m, i, sinf(p->face), cosf(p->face), 17.0f, 2.5f);
                } else if (in->pass) {
                    int r = choose_receiver(m, i, sinf(p->face), cosf(p->face), 1);
                    if (r >= 0) {
                        Player *q = &m->players[r];
                        pass_to_point(m, i, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f, 0.5f);
                        m->human = r;   /* la camera et le controle suivent le receveur */
                    } else {
                        kick(m, i, sinf(p->face), cosf(p->face), 11.0f, 0.5f);
                    }
                } else if (in->lob) {
                    kick(m, i, sinf(p->face), cosf(p->face), 11.0f, 7.0f);
                } else {
                    dribble(m, i);
                }
            } else if (in->shoot) {
                /* sans ballon, Carre = tacle */
                p->tackle_timer = 0.3f;
                p->vx = sinf(p->face) * 10.0f;
                p->vz = cosf(p->face) * 10.0f;
                goto integrate;
            }
        } else if (p->role == ROLE_GOALKEEPER) {
            keeper_update(m, i, &tx, &tz, &speed);
            if (b->held_by == i) {
                b->hold_timer -= dt;
                if (b->hold_timer <= 0.0f) {
                    int r = choose_receiver(m, i, 0, 0, 0);
                    if (r >= 0) {
                        Player *q = &m->players[r];
                        b->held_by = -1;
                        pass_to_point(m, i, q->x, q->z, 2.5f);
                    } else {
                        b->held_by = -1;
                        kick(m, i, attack_dir(p->team), 0.0f, 12.0f, 3.0f);
                    }
                    p->kick_cooldown = 1.0f;
                }
            }
        } else {
            if (b->controller == i) ai_on_ball(m, i);
            ai_field_target(m, i, &tx, &tz, &speed);
            /* tacle de l'IA sur le porteur adverse */
            if (b->controller >= 0 && m->players[b->controller].team != p->team) {
                Player *c = &m->players[b->controller];
                if (dist2d(p->x, p->z, c->x, c->z) < 1.3f && rnd(m) < 0.5f * dt) {
                    p->face = atan2f(b->x - p->x, b->z - p->z);
                    p->tackle_timer = 0.3f;
                    p->vx = sinf(p->face) * 9.0f;
                    p->vz = cosf(p->face) * 9.0f;
                    goto integrate;
                }
            }
        }

        if (!has_dir) {
            float dx = tx - p->x, dz = tz - p->z;
            float d = sqrtf(dx * dx + dz * dz);
            if (d > 0.3f) { dirx = dx / d; dirz = dz / d; }
            else { dirx = dirz = 0.0f; }
        }
        {
            float a = clampf(PLAYER_ACCEL * dt, 0.0f, 1.0f);
            p->vx += (dirx * speed - p->vx) * a;
            p->vz += (dirz * speed - p->vz) * a;
        }
        if (dirx * dirx + dirz * dirz > 0.01f)
            p->face = atan2f(dirx, dirz);

integrate:
        p->x += p->vx * dt;
        p->z += p->vz * dt;
        if (p->role == ROLE_GOALKEEPER) {
            float gx = -attack_dir(p->team) * L;
            p->x = clampf(p->x, gx < 0 ? -L + 0.3f : L - 4.0f, gx < 0 ? -L + 4.0f : L - 0.3f);
        }
        p->x = clampf(p->x, -L + PLAYER_RADIUS, L - PLAYER_RADIUS);
        p->z = clampf(p->z, -W + PLAYER_RADIUS, W - PLAYER_RADIUS);
    }

    /* 3. separation des joueurs (collisions simples) */
    for (int i = 0; i < NUM_PLAYERS; i++) {
        for (int j = i + 1; j < NUM_PLAYERS; j++) {
            Player *a = &m->players[i], *c = &m->players[j];
            float dx = c->x - a->x, dz = c->z - a->z;
            float d = sqrtf(dx * dx + dz * dz);
            float min_d = PLAYER_RADIUS * 2.0f;
            if (d < min_d && d > 0.0001f) {
                float push = (min_d - d) * 0.5f;
                dx /= d; dz /= d;
                a->x -= dx * push; a->z -= dz * push;
                c->x += dx * push; c->z += dz * push;
            }
        }
    }
}

void match_update(Match *m, const InputState *in, float dt)
{
    switch (m->state) {
    case STATE_PLAYING:
        if (in && in->start) { m->state = STATE_PAUSED; return; }
        if (in && in->switch_player) switch_to_nearest(m, 1);
        m->time_left -= dt;
        if (m->time_left <= 0.0f) {
            m->time_left = 0.0f;
            m->state = STATE_ENDED;
            return;
        }
        update_players(m, in, dt);
        update_ball(m, dt);
        break;

    case STATE_GOAL:
        m->state_timer -= dt;
        if (m->state_timer <= 0.0f) {
            reset_positions(m);
            if (m->human >= 0) m->human = 4;
            m->state = STATE_PLAYING;
        }
        break;

    case STATE_PAUSED:
        if (in && in->start) m->state = STATE_PLAYING;
        else if (in && in->select) match_init(m, m->rng);
        break;

    case STATE_ENDED:
        if (in && in->start) match_init(m, m->rng);
        break;
    }
}
