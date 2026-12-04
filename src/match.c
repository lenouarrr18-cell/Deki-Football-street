/*
 * Logique de match : formats 2v2 a 6v6, buts de handball (avec gardien) ou petit poteau (sans gardien).
 */
#include <math.h>
#include <stddef.h>
#include "match.h"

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

/* Echelle des distances de l'IA par rapport au terrain de reference (5v5, 40 m). */
static float field_scale(const Match *m)
{
    return m->hl / 20.0f;
}

/* Facteur de niveau : la difficulte s'applique a l'equipe adverse (equipe 1). */
static float skill(const Match *m, int team)
{
    static const float f[3] = { 0.85f, 1.0f, 1.12f };
    return team == 1 ? f[m->settings.difficulty] : 1.0f;
}

/* ---------- reglages et formations ---------- */

void settings_default(MatchSettings *s)
{
    s->team_size = 5;
    s->goal_type = GOAL_HANDBALL;
    s->duration_min = 3;
    s->difficulty = DIFF_NORMAL;
    s->surface = SURFACE_CONCRETE;
}

/* Positions des joueurs de champ (fraction de hl, fraction de hw) pour l'equipe qui attaque vers +x.
 * Le dernier de chaque ligne est le plus proche du rond central : il donne le coup d'envoi. */
static const float formations[MAX_TEAM_SIZE][MAX_TEAM_SIZE][2] = {
    { { -0.15f, 0.0f } },
    { { -0.55f, 0.0f }, { -0.10f, 0.15f } },
    { { -0.55f, 0.0f }, { -0.15f, -0.40f }, { -0.10f, 0.35f } },
    { { -0.55f, -0.40f }, { -0.55f, 0.40f }, { -0.15f, -0.30f }, { -0.08f, 0.20f } },
    { { -0.60f, 0.0f }, { -0.40f, -0.50f }, { -0.40f, 0.50f }, { -0.15f, -0.25f }, { -0.08f, 0.20f } },
    { { -0.60f, -0.30f }, { -0.60f, 0.30f }, { -0.35f, -0.55f }, { -0.35f, 0.55f }, { -0.15f, -0.20f }, { -0.08f, 0.20f } },
};

static void reset_positions(Match *m)
{
    int kt = m->kickoff_team;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        float s = attack_dir(p->team);
        p->x = p->home_x;
        p->z = p->home_z;
        /* adversaires a au moins 3,5 m du ballon au coup d'envoi */
        if (p->team != kt && p->role == ROLE_FIELD && dist2d(p->x, p->z, 0.0f, 0.0f) < 3.5f)
            p->x = -s * 3.5f;
        p->vx = p->vz = 0.0f;
        p->face = p->team == 0 ? 1.5708f : -1.5708f;
        p->kick_cooldown = 0.0f;
        p->tackle_timer = 0.0f;
        p->skill_timer = 0.0f;
        p->skill_cooldown = 0.0f;
    }
    /* le dernier joueur de l'equipe qui engage se place derriere le ballon */
    Player *taker = &m->players[kt * m->team_size + m->team_size - 1];
    taker->x = -attack_dir(kt) * 0.6f;
    taker->z = 0.0f;

    Ball *b = &m->ball;
    b->x = 0.0f; b->y = BALL_RADIUS; b->z = 0.0f;
    b->vx = b->vy = b->vz = 0.0f;
    b->held_by = -1;
    b->hold_timer = 0.0f;
    b->last_team = -1;
    b->controller = -1;
}

void match_init(Match *m, const MatchSettings *s, unsigned int seed)
{
    static const float half_length[MAX_TEAM_SIZE + 1] = { 0, 0, 12.0f, 14.0f, 16.0f, 20.0f, 22.0f };

    m->settings = *s;
    m->team_size = (int)clampf((float)s->team_size, MIN_TEAM_SIZE, MAX_TEAM_SIZE);
    m->settings.team_size = m->team_size;
    m->num_players = m->team_size * 2;
    m->has_keeper = s->goal_type == GOAL_HANDBALL;
    m->hl = half_length[m->team_size];
    m->hw = floorf(m->hl * 0.6f);
    m->goal_hw = m->has_keeper ? HANDBALL_GOAL_HALF_WIDTH : SMALL_GOAL_HALF_WIDTH;
    m->goal_h = m->has_keeper ? HANDBALL_GOAL_HEIGHT : SMALL_GOAL_HEIGHT;

    int field = m->team_size - (m->has_keeper ? 1 : 0);
    for (int t = 0; t < 2; t++) {
        for (int k = 0; k < m->team_size; k++) {
            Player *p = &m->players[t * m->team_size + k];
            p->team = t;
            if (m->has_keeper && k == 0) {
                p->role = ROLE_GOALKEEPER;
                p->home_x = (-m->hl + 0.8f) * attack_dir(t);
                p->home_z = 0.0f;
            } else {
                int f = m->has_keeper ? k - 1 : k;
                p->role = ROLE_FIELD;
                p->home_x = formations[field - 1][f][0] * m->hl * attack_dir(t);
                p->home_z = formations[field - 1][f][1] * m->hw * attack_dir(t);
            }
        }
    }
    m->score[0] = m->score[1] = 0;
    m->time_left = (float)s->duration_min * 60.0f;
    m->state = STATE_PLAYING;
    m->state_timer = 0.0f;
    m->human = m->team_size - 1;   /* le joueur qui donne le coup d'envoi */
    m->kickoff_team = 0;
    m->last_scorer_team = -1;
    m->rng = seed ? seed : 1u;
    m->events = 0;
    m->last_controller = -1;
    for (int i = 0; i < m->num_players; i++) m->players[i].stamina = 1.0f;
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
    b->x = p->x + dx * 0.5f;
    b->z = p->z + dz * 0.5f;
    if (b->y < BALL_RADIUS) b->y = BALL_RADIUS;
    p->kick_cooldown = 0.35f;
    m->events |= EV_KICK;
    m->ev_power = power / 19.0f;
    m->ev_x = p->x;
}

static void pass_to_point(Match *m, int pi, float tx, float tz, float loft)
{
    Player *p = &m->players[pi];
    float d = dist2d(p->x, p->z, tx, tz);
    float power = clampf(d * 1.3f + 4.0f, 7.0f, 17.0f);
    kick(m, pi, tx - p->x, tz - p->z, power, loft);
}

/* Meilleur coequipier pour une passe : dans la direction donnee (humain) ou vers l'avant (IA). */
static int choose_receiver(Match *m, int pi, float dirx, float dirz, int use_cone)
{
    Player *p = &m->players[pi];
    int best = -1;
    float best_score = -1e9f;
    float max_d = 22.0f * field_scale(m) + 4.0f;
    for (int i = 0; i < m->num_players; i++) {
        Player *q = &m->players[i];
        if (i == pi || q->team != p->team || q->role == ROLE_GOALKEEPER) continue;
        float dx = q->x - p->x, dz = q->z - p->z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 2.0f || d > max_d) continue;
        float score;
        if (use_cone) {
            float dot = (dx * dirx + dz * dirz) / d;
            if (dot < 0.5f) continue;
            score = dot * 10.0f - d * 0.2f;
        } else {
            score = dx * attack_dir(p->team) - d * 0.3f;
        }
        for (int j = 0; j < m->num_players; j++) {
            Player *o = &m->players[j];
            if (o->team == p->team) continue;
            if (dist2d(o->x, o->z, q->x, q->z) < 1.5f) score -= 4.0f;
        }
        if (score > best_score) { best_score = score; best = i; }
    }
    return best;
}

static int opponent_within(Match *m, int pi, float radius)
{
    Player *p = &m->players[pi];
    for (int j = 0; j < m->num_players; j++) {
        Player *o = &m->players[j];
        if (o->team != p->team && dist2d(o->x, o->z, p->x, p->z) < radius) return 1;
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

static int nearest_opponent(Match *m, int pi, float *dist)
{
    Player *p = &m->players[pi];
    int best = -1;
    float bd = 1e9f;
    for (int j = 0; j < m->num_players; j++) {
        Player *o = &m->players[j];
        if (o->team == p->team) continue;
        float d = dist2d(o->x, o->z, p->x, p->z);
        if (d < bd) { bd = d; best = j; }
    }
    if (dist) *dist = bd;
    return best;
}

/*
 * Geste technique (crochet / feinte, §6.3) : changement de direction explosif balle au pied.
 * Les adversaires proches sont desequilibres. Limite par l'endurance et un temps de recharge ;
 * la reussite depend de l'endurance restante.
 */
#define SKILL_SPEED 9.0f
static void do_skill(Match *m, int pi, float dx, float dz)
{
    Player *p = &m->players[pi];
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.1f) {
        /* sans direction : crochet a 90 degres, du cote oppose a l'adversaire le plus proche */
        float px = -cosf(p->face), pz = sinf(p->face);
        int o = nearest_opponent(m, pi, NULL);
        if (o >= 0 && (m->players[o].x - p->x) * px + (m->players[o].z - p->z) * pz > 0.0f) {
            px = -px; pz = -pz;
        }
        dx = px; dz = pz; l = 1.0f;
    }
    dx /= l; dz /= l;
    float success = 0.45f + 0.5f * p->stamina;
    p->skill_cooldown = 1.2f;
    p->stamina = fmaxf(0.0f, p->stamina - 0.2f);
    if (rnd(m) > success) {
        /* rate : touche trop longue, le ballon s'echappe */
        kick(m, pi, dx + (rnd(m) - 0.5f), dz + (rnd(m) - 0.5f), 4.5f, 0.2f);
        p->kick_cooldown = 0.5f;
        return;
    }
    p->skill_timer = 0.3f;
    p->skill_dx = dx;
    p->skill_dz = dz;
    p->face = atan2f(dx, dz);
    p->vx = dx * SKILL_SPEED;
    p->vz = dz * SKILL_SPEED;
    for (int j = 0; j < m->num_players; j++) {
        Player *o = &m->players[j];
        if (o->team == p->team || o->role == ROLE_GOALKEEPER) continue;
        if (dist2d(o->x, o->z, p->x, p->z) < 1.8f) {
            o->kick_cooldown = fmaxf(o->kick_cooldown, 0.6f);
            o->tackle_timer = 0.0f;
            o->vx *= 0.3f;
            o->vz *= 0.3f;
        }
    }
    m->events |= EV_SKILL;
    m->ev_x = p->x;
}

/* ---------- IA ---------- */

static void ai_shoot(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float goal_x = attack_dir(p->team) * m->hl;
    float tz = (rnd(m) * 2.0f - 1.0f) * (m->goal_hw - 0.25f);
    /* imprecision : plus forte en facile, plus faible en difficile */
    float spread = m->has_keeper ? 0.09f : 0.16f;   /* viser un petit but est plus dur */
    float err = (rnd(m) * 2.0f - 1.0f) * spread / skill(m, p->team);
    float dx = goal_x - p->x, dz = tz - p->z;
    float c = cosf(err), s = sinf(err);
    float rx = dx * c - dz * s, rz = dx * s + dz * c;
    float loft = m->has_keeper ? 1.0f + rnd(m) * 2.0f : 0.3f + rnd(m) * 0.8f;
    kick(m, pi, rx, rz, 15.0f + rnd(m) * 4.0f, loft);
}

static void ai_on_ball(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float s = attack_dir(p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    float shoot_range = m->has_keeper ? 13.0f : 9.0f;
    shoot_range *= fmaxf(0.6f, field_scale(m));

    if (dg < shoot_range && fabsf(p->z) < m->hw * 0.65f) {
        ai_shoot(m, pi);
        return;
    }
    /* geste technique pour eliminer un adversaire tout proche */
    float od;
    int o = nearest_opponent(m, pi, &od);
    if (o >= 0 && od < 1.6f && p->skill_cooldown <= 0.0f && p->stamina > 0.35f &&
        rnd(m) < 0.025f * skill(m, p->team)) {
        Player *q = &m->players[o];
        float ax = s - (q->x - p->x) / od * 0.8f;
        float az = -(q->z - p->z) / od * 0.8f;
        do_skill(m, pi, ax, az);
        return;
    }
    int pressured = opponent_within(m, pi, 2.0f);
    int r = choose_receiver(m, pi, 0, 0, 0);
    if (r >= 0) {
        Player *q = &m->players[r];
        float gain = (q->x - p->x) * s;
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

/* Le joueur de champ le plus en retrait : couvre le but quand il n'y a pas de gardien. */
static int last_defender(Match *m, int team)
{
    int best = -1;
    float bx = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *q = &m->players[i];
        if (q->team != team || q->role == ROLE_GOALKEEPER || i == m->human) continue;
        float x = q->home_x * attack_dir(team);
        if (x < bx) { bx = x; best = i; }
    }
    return best;
}

static void ai_field_target(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(p->team);
    float k = field_scale(m);
    float sk = skill(m, p->team);

    int chaser = -1;
    float best = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *q = &m->players[i];
        if (q->team != p->team || q->role == ROLE_GOALKEEPER || i == m->human) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < best) { best = d; chaser = i; }
    }
    int team_has_ball = b->controller >= 0 && m->players[b->controller].team == p->team;
    int defending = b->last_team != p->team;

    if (pi == chaser && !team_has_ball) {
        *tx = b->x + b->vx * 0.3f;
        *tz = b->z + b->vz * 0.3f;
        *speed = AI_SPEED * 1.1f * sk;
        return;
    }
    if (pi == b->controller) {
        *tx = s * m->hl;
        *tz = p->z * 0.7f;
        *speed = AI_SPEED * 0.85f * sk;
        return;
    }
    /* sans gardien, le dernier defenseur garde le petit but */
    if (!m->has_keeper && defending && pi == last_defender(m, p->team)) {
        float own_x = -s * m->hl;
        *tx = own_x + s * 2.0f;
        *tz = clampf(b->z * 0.3f, -1.5f, 1.5f);
        *speed = AI_SPEED * sk;
        return;
    }
    int forward = p->home_x * s > -0.3f * m->hl;
    if (!defending) {
        *tx = b->x + s * (forward ? fmaxf(3.0f, 7.0f * k) : -3.0f * k) + p->home_x * 0.2f;
        *tz = p->home_z * 1.3f + b->z * 0.2f;
    } else {
        *tx = p->home_x * 0.8f + b->x * 0.5f - s * 1.5f * k;
        *tz = p->home_z * 0.7f + b->z * 0.4f;
    }
    *tx = clampf(*tx, -m->hl + 1.5f, m->hl - 1.5f);
    *tz = clampf(*tz, -m->hw + 1.0f, m->hw - 1.0f);
    *speed = AI_SPEED * 0.85f * sk;
}

static void keeper_update(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float own_goal_x = -attack_dir(p->team) * m->hl;
    float line_x = own_goal_x + attack_dir(p->team) * 0.7f;

    *tx = line_x;
    *tz = clampf(b->z * 0.6f, -m->goal_hw + 0.2f, m->goal_hw - 0.2f);
    if (fabsf(b->x - own_goal_x) < 7.0f)
        *tx = line_x + attack_dir(p->team) * 1.0f;
    *speed = AI_SPEED * skill(m, p->team);

    if (b->held_by == pi)
        return;
    if (b->held_by < 0 && p->kick_cooldown <= 0.0f) {
        float d = dist2d(p->x, p->z, b->x, b->z);
        if (d < KEEPER_REACH && b->y < m->goal_h + 0.3f) {
            float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
            float catch_p = (spd < 10.0f ? 0.95f : 0.55f) * skill(m, p->team);
            if (rnd(m) < catch_p) {
                b->held_by = pi;
                m->events |= EV_CATCH;
                b->hold_timer = 1.0f;
                b->vx = b->vy = b->vz = 0.0f;
                b->last_team = p->team;
            } else {
                p->kick_cooldown = 0.5f;
                b->vx *= 0.7f; b->vz *= 0.7f;
            }
        }
    }
}

/* ---------- mise a jour ---------- */

static void switch_to_nearest(Match *m)
{
    Ball *b = &m->ball;
    int best = m->human;
    float bd = 1e9f;
    for (int i = 0; i < m->team_size; i++) {
        Player *q = &m->players[i];
        if (q->role == ROLE_GOALKEEPER || i == m->human) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < bd) { bd = d; best = i; }
    }
    m->human = best;
}

static void update_ball(Match *m, float dt)
{
    Ball *b = &m->ball;
    float hl = m->hl, hw = m->hw;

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
    float bounce = 0.0f;
    if (b->z > hw - BALL_RADIUS)  { b->z = hw - BALL_RADIUS;  bounce = fabsf(b->vz); b->vz = -b->vz * 0.6f; }
    if (b->z < -hw + BALL_RADIUS) { b->z = -hw + BALL_RADIUS; bounce = fabsf(b->vz); b->vz = -b->vz * 0.6f; }

    /* lignes de fond : but ou rebond */
    int in_mouth = fabsf(b->z) < m->goal_hw - BALL_RADIUS && b->y < m->goal_h;
    if (fabsf(b->x) > hl - BALL_RADIUS) {
        if (in_mouth) {
            if (fabsf(b->x) > hl + BALL_RADIUS) {
                int scorer = b->x > 0 ? 0 : 1;
                m->score[scorer]++;
                m->last_scorer_team = scorer;
                m->kickoff_team = 1 - scorer;
                m->state = STATE_GOAL;
                m->state_timer = 2.0f;
                m->events |= EV_GOAL;
                m->ev_x = b->x;
                b->vx = b->vz = 0.0f;
            }
        } else {
            float sx = b->x > 0 ? 1.0f : -1.0f;
            b->x = sx * (hl - BALL_RADIUS);
            bounce = fmaxf(bounce, fabsf(b->vx));
            b->vx = -b->vx * 0.6f;
        }
    }
    if (bounce > 2.0f) {
        m->events |= EV_BOUNCE;
        m->ev_power = bounce / 15.0f;
        m->ev_x = b->x;
    }
}

static void start_tackle(Player *p, float speed)
{
    p->tackle_timer = 0.3f;
    p->vx = sinf(p->face) * speed;
    p->vz = cosf(p->face) * speed;
}

static void update_players(Match *m, const InputState *in, float dt)
{
    Ball *b = &m->ball;

    /* 1. qui controle le ballon ? (tacles prioritaires) */
    b->controller = -1;
    if (b->held_by < 0 && b->y < 0.8f) {
        float best = 1e9f;
        int best_tackler = -1;
        for (int i = 0; i < m->num_players; i++) {
            Player *p = &m->players[i];
            if (p->kick_cooldown > 0.0f || p->role == ROLE_GOALKEEPER) continue;
            float d = dist2d(p->x, p->z, b->x, b->z);
            if (p->tackle_timer > 0.0f && d < TACKLE_RADIUS) best_tackler = i;
            if (d < CONTROL_RADIUS && d < best) { best = d; b->controller = i; }
        }
        if (best_tackler >= 0 && (b->controller < 0 ||
            m->players[b->controller].team != m->players[best_tackler].team)) {
            Player *t = &m->players[best_tackler];
            if (b->controller >= 0) m->players[b->controller].kick_cooldown = 0.6f;
            b->vx = sinf(t->face) * 3.0f;
            b->vz = cosf(t->face) * 3.0f;
            b->last_team = t->team;
            t->tackle_timer = 0.0f;
            b->controller = best_tackler;
            m->events |= EV_TACKLE;
            m->ev_x = t->x;
        }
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
    if (b->controller >= 0 && b->controller != m->last_controller) {
        m->events |= EV_TOUCH;
        m->ev_x = b->x;
    }
    m->last_controller = b->controller;

    /* 2. intentions de chaque joueur */
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        float tx = p->x, tz = p->z, speed = 0.0f;
        float dirx = 0.0f, dirz = 0.0f;
        int has_dir = 0;

        if (p->kick_cooldown > 0.0f) p->kick_cooldown -= dt;
        if (p->skill_cooldown > 0.0f) p->skill_cooldown -= dt;
        if (!(i == m->human && in && in->sprint))
            p->stamina = fminf(1.0f, p->stamina + 0.07f * dt);

        if (p->tackle_timer > 0.0f) {
            p->tackle_timer -= dt;
            p->vx *= (1.0f - 3.0f * dt);
            p->vz *= (1.0f - 3.0f * dt);
            goto integrate;
        }
        if (p->skill_timer > 0.0f) {
            p->skill_timer -= dt;
            p->vx = p->skill_dx * SKILL_SPEED;
            p->vz = p->skill_dz * SKILL_SPEED;
            if (b->controller == i) dribble(m, i);
            goto integrate;
        }

        if (i == m->human && in) {
            dirx = in->move_x; dirz = in->move_z;
            speed = PLAYER_SPEED;
            if (in->sprint && dirx * dirx + dirz * dirz > 0.04f && p->stamina > 0.0f) {
                /* le sprint s'essouffle quand l'endurance est basse */
                float f = p->stamina < 0.25f ? p->stamina / 0.25f : 1.0f;
                speed = PLAYER_SPEED + (PLAYER_SPRINT - PLAYER_SPEED) * f;
                p->stamina = fmaxf(0.0f, p->stamina - 0.12f * dt);
            } else if (in->sprint) {
                p->stamina = fminf(1.0f, p->stamina + 0.07f * dt);
            }
            has_dir = 1;
            if (b->controller == i) {
                if (in->shoot) {
                    float loft = m->has_keeper ? 2.5f : 0.8f;
                    kick(m, i, sinf(p->face), cosf(p->face), 17.0f, loft);
                } else if (in->pass) {
                    int r = choose_receiver(m, i, sinf(p->face), cosf(p->face), 1);
                    if (r >= 0) {
                        Player *q = &m->players[r];
                        pass_to_point(m, i, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f, 0.5f);
                        m->human = r;   /* le controle suit le receveur */
                    } else {
                        kick(m, i, sinf(p->face), cosf(p->face), 11.0f, 0.5f);
                    }
                } else if (in->lob) {
                    kick(m, i, sinf(p->face), cosf(p->face), 11.0f, 7.0f);
                } else if (in->skill && p->skill_cooldown <= 0.0f && p->stamina >= 0.15f) {
                    do_skill(m, i, dirx, dirz);
                    if (p->skill_timer > 0.0f) goto integrate;
                } else {
                    dribble(m, i);
                }
            } else if (in->shoot) {
                start_tackle(p, 10.0f);
                goto integrate;
            }
        } else if (p->role == ROLE_GOALKEEPER) {
            keeper_update(m, i, &tx, &tz, &speed);
            if (b->held_by == i) {
                b->hold_timer -= dt;
                if (b->hold_timer <= 0.0f) {
                    int r = choose_receiver(m, i, 0, 0, 0);
                    b->held_by = -1;
                    if (r >= 0) pass_to_point(m, i, m->players[r].x, m->players[r].z, 2.5f);
                    else kick(m, i, attack_dir(p->team), 0.0f, 12.0f, 3.0f);
                    p->kick_cooldown = 1.0f;
                }
            }
        } else {
            if (b->controller == i) ai_on_ball(m, i);
            if (p->skill_timer > 0.0f) goto integrate;
            ai_field_target(m, i, &tx, &tz, &speed);
            if (b->controller >= 0 && m->players[b->controller].team != p->team) {
                Player *c = &m->players[b->controller];
                if (dist2d(p->x, p->z, c->x, c->z) < 1.3f && rnd(m) < 0.5f * skill(m, p->team) * dt) {
                    p->face = atan2f(b->x - p->x, b->z - p->z);
                    start_tackle(p, 9.0f);
                    goto integrate;
                }
            }
        }

        if (!has_dir) {
            float dx = tx - p->x, dz = tz - p->z;
            float d = sqrtf(dx * dx + dz * dz);
            if (d > 0.3f) { dirx = dx / d; dirz = dz / d; }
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
            float gx = -attack_dir(p->team) * m->hl;
            if (gx < 0) p->x = clampf(p->x, -m->hl + 0.3f, -m->hl + 4.0f);
            else        p->x = clampf(p->x, m->hl - 4.0f, m->hl - 0.3f);
        }
        p->x = clampf(p->x, -m->hl + PLAYER_RADIUS, m->hl - PLAYER_RADIUS);
        p->z = clampf(p->z, -m->hw + PLAYER_RADIUS, m->hw - PLAYER_RADIUS);
    }

    /* 3. separation des joueurs */
    for (int i = 0; i < m->num_players; i++) {
        for (int j = i + 1; j < m->num_players; j++) {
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
    m->events = 0;
    switch (m->state) {
    case STATE_PLAYING:
        if (in && in->switch_player && m->human >= 0) switch_to_nearest(m);
        m->time_left -= dt;
        if (m->time_left <= 0.0f) {
            m->time_left = 0.0f;
            m->state = STATE_ENDED;
            m->events |= EV_END;
            return;
        }
        update_players(m, in, dt);
        update_ball(m, dt);
        break;

    case STATE_GOAL:
        m->state_timer -= dt;
        if (m->state_timer <= 0.0f) {
            reset_positions(m);
            if (m->human >= 0) {
                /* l'humain reprend le joueur le plus proche du ballon */
                m->human = m->team_size - 1;
            }
            m->state = STATE_PLAYING;
            m->events |= EV_KICKOFF;
        }
        break;

    case STATE_ENDED:
        break;
    }
}
