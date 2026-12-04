/*
 * Logique de match (§4, §6, §7).
 * Formats 2v2 a 6v6, buts de handball avec gardien ou petit poteau sans gardien,
 * murets ou sorties avec remises en jeu, fautes, prolongation et tirs au but.
 * Les attributs, personnalites et styles collectifs influencent l'IA (§7.2 a §7.5).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "match.h"
#include "anim.h"

#define KICK_ANIM 0.3f      /* duree de l'animation de frappe (s) */
#define GRAVITY          20.0f
#define PLAYER_SPEED     6.0f
#define PLAYER_SPRINT    8.5f
#define AI_SPEED         5.4f
#define PLAYER_ACCEL     8.0f
#define CONTROL_RADIUS   0.70f
#define TACKLE_RADIUS    1.10f
#define PLAYER_RADIUS    0.30f
#define KEEPER_REACH     1.10f
#define SKILL_SPEED      9.0f
#define RESTART_TIME     1.4f

/* ---------- utilitaires ---------- */

static float rnd(Match *m)
{
    m->rng = m->rng * 1664525u + 1013904223u;
    return (float)(m->rng >> 8) / 16777216.0f;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float attack_dir(int team) { return team == 0 ? 1.0f : -1.0f; }
static float signf(float v) { return v < 0.0f ? -1.0f : 1.0f; }

static float dist2d(float ax, float az, float bx, float bz)
{
    float dx = ax - bx, dz = az - bz;
    return sqrtf(dx * dx + dz * dz);
}

static float field_scale(const Match *m) { return m->hl / 20.0f; }

/* attribut normalise 0..1 */
static float A(const Player *p, int attr) { return p->data.attr[attr] / 100.0f; }

/* La difficulte s'applique a l'equipe adverse (equipe 1). */
static float skill(const Match *m, int team)
{
    static const float f[3] = { 0.85f, 1.0f, 1.12f };
    return team == 1 ? f[m->settings.difficulty] : 1.0f;
}

static int style_of(const Match *m, int team) { return m->teams[team].style; }
static int pers_of(const Player *p) { return p->data.personality; }

static PlayerStats *stats_of(Match *m, int slot)
{
    Player *p = &m->players[slot];
    int idx = p->squad_index;
    if (idx < 0 || idx >= SQUAD_SIZE) idx = 0;
    return &m->teams[p->team].stats[idx];
}

/* ---------- reglages et composition ---------- */

void settings_default(MatchSettings *s)
{
    s->team_size = 5;
    s->goal_type = GOAL_HANDBALL;
    s->duration_min = 3;
    s->difficulty = DIFF_NORMAL;
    s->surface = SURFACE_CONCRETE;
    s->bounds = BOUNDS_WALLS;
    s->fouls = 1;
    s->knockout = 0;
}

void team_setup_from_club(TeamSetup *t, const ClubData *club, int team_size, int has_keeper)
{
    memset(t, 0, sizeof *t);
    t->club = club;
    int used[SQUAD_SIZE] = { 0 };
    int n = 0;
    if (club) {
        if (has_keeper) {
            int gk = 0;
            for (int i = 0; i < SQUAD_SIZE; i++)
                if (club->squad[i].position == POS_GK) { gk = i; break; }
            t->lineup[n++] = gk;
            used[gk] = 1;
        }
        /* titulaires de champ, puis remplacants si le format le demande */
        for (int pass = 0; pass < 2 && n < team_size; pass++) {
            for (int i = 0; i < SQUAD_SIZE && n < team_size; i++) {
                if (used[i]) continue;
                int starter = i < STARTERS;
                int is_gk = club->squad[i].position == POS_GK;
                if ((pass == 0 && starter && !is_gk) || (pass == 1)) {
                    if (pass == 1 && is_gk && has_keeper) continue;
                    t->lineup[n++] = i;
                    used[i] = 1;
                }
            }
        }
        for (int i = 0; i < SQUAD_SIZE; i++)
            if (!used[i]) t->bench[t->bench_count++] = i;
    } else {
        for (int i = 0; i < team_size; i++) t->lineup[i] = i;
    }
}

/* Positions des joueurs de champ (fraction de hl, fraction de hw) pour l'equipe qui attaque vers +x. */
static const float formations[MAX_TEAM_SIZE][MAX_TEAM_SIZE][2] = {
    { { -0.15f, 0.0f } },
    { { -0.55f, 0.0f }, { -0.10f, 0.15f } },
    { { -0.55f, 0.0f }, { -0.15f, -0.40f }, { -0.10f, 0.35f } },
    { { -0.55f, -0.40f }, { -0.55f, 0.40f }, { -0.15f, -0.30f }, { -0.08f, 0.20f } },
    { { -0.60f, 0.0f }, { -0.40f, -0.50f }, { -0.40f, 0.50f }, { -0.15f, -0.25f }, { -0.08f, 0.20f } },
    { { -0.60f, -0.30f }, { -0.60f, 0.30f }, { -0.35f, -0.55f }, { -0.35f, 0.55f }, { -0.15f, -0.20f }, { -0.08f, 0.20f } },
};

static void generic_player(PlayerData *d, int team, int k)
{
    memset(d, 0, sizeof *d);
    snprintf(d->name, NAME_LEN, "Joueur %d", (k + 1) % 100);
    d->number = (uint8_t)(k + 1);
    d->position = k == 0 ? POS_GK : (k < 3 ? POS_DEF : POS_ATT);
    d->skin = (uint8_t)((k * 2 + team) % SKIN_TONES);
    d->hair = (uint8_t)(k % HAIR_STYLES);
    for (int a = 0; a < ATTR_COUNT; a++) d->attr[a] = 60;
}

static float color_distance(uint32_t a, uint32_t b)
{
    float dr = (float)((a >> 16) & 255) - (float)((b >> 16) & 255);
    float dg = (float)((a >> 8) & 255) - (float)((b >> 8) & 255);
    float db = (float)(a & 255) - (float)(b & 255);
    return sqrtf(dr * dr + dg * dg + db * db);
}

static void setup_team(Match *m, int t, const TeamSetup *setup)
{
    static const uint32_t generic_shirt[2] = { 0x1E9C2E, 0xF2C81F };
    static const char *generic_names[2] = { "VERTS", "JAUNES" };
    MatchTeam *mt = &m->teams[t];
    memset(mt, 0, sizeof *mt);
    const ClubData *c = setup ? setup->club : NULL;
    mt->club = c;
    if (c) {
        snprintf(mt->name, CLUB_NAME_LEN, "%s", c->name);
        memcpy(mt->abbr, c->abbr, 4);
        int away = setup->away_kit;
        mt->shirt = kit_rgb(away ? c->shirt_away : c->shirt_home);
        mt->shorts = kit_rgb(away ? c->shorts_away : c->shorts_home);
        mt->style = c->style;
        mt->kit_pattern = c->kit_pattern % KIT_PATTERNS;
        for (int i = 0; i < setup->bench_count; i++) mt->bench[i] = setup->bench[i];
        mt->bench_count = setup->bench_count;
        mt->subs_left = 3;
        mt->ai_subs = setup->ai_subs;
    } else {
        snprintf(mt->name, CLUB_NAME_LEN, "%s", generic_names[t]);
        memcpy(mt->abbr, t == 0 ? "VER" : "JAU", 4);
        mt->shirt = generic_shirt[t];
        mt->shorts = 0x202020;
        mt->style = STYLE_BALANCED;
    }

    int field = m->team_size - (m->has_keeper ? 1 : 0);
    for (int k = 0; k < m->team_size; k++) {
        Player *p = &m->players[t * m->team_size + k];
        memset(p, 0, sizeof *p);
        p->team = t;
        if (c) {
            int idx = setup->lineup[k];
            if (idx < 0 || idx >= SQUAD_SIZE) idx = k % SQUAD_SIZE;
            p->squad_index = idx;
            p->data = c->squad[idx];
        } else {
            p->squad_index = k;
            generic_player(&p->data, t, k);
        }
        mt->played[p->squad_index] = 1;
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
        p->stamina = 1.0f;
    }
}

static void reset_positions(Match *m)
{
    int kt = m->kickoff_team;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        float s = attack_dir(p->team);
        p->x = p->home_x;
        p->z = p->home_z;
        if (p->team != kt && p->role == ROLE_FIELD && dist2d(p->x, p->z, 0.0f, 0.0f) < 3.5f)
            p->x = -s * 3.5f;
        p->vx = p->vz = 0.0f;
        p->face = p->team == 0 ? 1.5708f : -1.5708f;
        p->kick_cooldown = 0.0f;
        p->tackle_timer = 0.0f;
        p->kick_anim = p->dive_timer = 0.0f;
        p->skill_timer = 0.0f;
        p->skill_cooldown = 0.0f;
        p->shielding = 0;
    }
    Player *taker = &m->players[kt * m->team_size + m->team_size - 1];
    taker->x = -attack_dir(kt) * 0.6f;
    taker->z = 0.0f;

    Ball *b = &m->ball;
    memset(b, 0, sizeof *b);
    b->y = BALL_RADIUS;
    b->held_by = -1;
    b->last_team = -1;
    b->controller = -1;
    b->last_kicker = b->prev_kicker = -1;
    b->receiver = -1;
    m->last_controller = -1;
    m->protect_timer = 0.0f;
}

void match_init(Match *m, const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, unsigned int seed)
{
    static const float half_length[MAX_TEAM_SIZE + 1] = { 0, 0, 12.0f, 14.0f, 16.0f, 20.0f, 22.0f };
    memset(m, 0, sizeof *m);
    m->settings = *s;
    m->team_size = (int)clampf((float)s->team_size, MIN_TEAM_SIZE, MAX_TEAM_SIZE);
    m->settings.team_size = m->team_size;
    m->num_players = m->team_size * 2;
    m->has_keeper = s->goal_type == GOAL_HANDBALL;
    m->hl = half_length[m->team_size];
    m->hw = floorf(m->hl * 0.6f);
    m->goal_hw = m->has_keeper ? HANDBALL_GOAL_HALF_WIDTH : SMALL_GOAL_HALF_WIDTH;
    m->goal_h = m->has_keeper ? HANDBALL_GOAL_HEIGHT : SMALL_GOAL_HEIGHT;

    setup_team(m, 0, home);
    setup_team(m, 1, away);
    /* maillots trop proches : l'exterieur passe a sa tenue alternative, sinon blanc ou noir */
    if (color_distance(m->teams[0].shirt, m->teams[1].shirt) < 120.0f) {
        if (away && away->club && !away->away_kit)
            m->teams[1].shirt = kit_rgb(away->club->shirt_away);
        if (color_distance(m->teams[0].shirt, m->teams[1].shirt) < 120.0f)
            m->teams[1].shirt = color_distance(m->teams[0].shirt, 0xF2F2F2) > 200.0f ? 0xF2F2F2 : 0x202020;
    }
    /* couleur secondaire du maillot : celle du short si elle contraste, sinon blanc ou noir */
    for (int t = 0; t < 2; t++) {
        MatchTeam *mt = &m->teams[t];
        if (color_distance(mt->shirt, mt->shorts) > 110.0f) mt->second = mt->shorts;
        else mt->second = color_distance(mt->shirt, 0xF2F2F2) > 220.0f ? 0xF2F2F2 : 0x1A1A1A;
    }

    m->time_left = (float)s->duration_min * 60.0f;
    m->state = STATE_PLAYING;
    m->human = m->team_size - 1;
    m->switch_mode = SWITCH_SEMI;
    m->shot_charge = -1.0f;
    m->last_save_keeper = -1;
    m->passive_team = -1;
    m->scorer = -1;
    m->last_scorer_team = -1;
    m->rng = seed ? seed : 1u;
    reset_positions(m);
}

static void set_human(Match *m, int i);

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
    if (b->last_kicker != pi) b->prev_kicker = b->last_kicker;
    b->last_kicker = pi;
    b->last_was_pass = 0;
    b->receiver = -1;
    p->kick_cooldown = 0.35f;
    p->kick_anim = KICK_ANIM;
    m->events |= EV_KICK;
    m->ev_power = power / 19.0f;
    m->ev_x = p->x;
}

static void rotate(float *dx, float *dz, float angle)
{
    float c = cosf(angle), s = sinf(angle);
    float x = *dx * c - *dz * s, z = *dx * s + *dz * c;
    *dx = x; *dz = z;
}

/* Passe vers un point ; la precision depend de l'attribut Passe. */
static void pass_to_point(Match *m, int pi, int receiver, float tx, float tz, float loft)
{
    Player *p = &m->players[pi];
    float d = dist2d(p->x, p->z, tx, tz);
    float dx = tx - p->x, dz = tz - p->z;
    rotate(&dx, &dz, (rnd(m) * 2.0f - 1.0f) * 0.15f * (1.0f - A(p, ATTR_PASS)));
    float power = clampf(d * 1.3f + 4.0f, 7.0f, 17.0f);
    if (loft > 2.0f) power = clampf(d * 0.95f + 3.0f, 6.0f, 15.0f);
    kick(m, pi, dx, dz, power, loft);
    Ball *b = &m->ball;
    b->last_was_pass = 1;
    b->receiver = receiver;
    b->target_x = tx;
    b->target_z = tz;
    b->receiver_timer = 2.0f;
    stats_of(m, pi)->passes++;
}

/* charge : 0..1 (jauge du joueur humain) ; l'IA tire a 0.8, la puissance d'origine. */
static void shoot_charged(Match *m, int pi, float dx, float dz, float loft, float charge)
{
    Player *p = &m->players[pi];
    float power = (15.0f + 5.0f * A(p, ATTR_POWER)) * (0.62f + 0.48f * charge);
    loft *= 0.6f + 0.5f * charge;
    rotate(&dx, &dz, (rnd(m) * 2.0f - 1.0f) * 0.08f * (1.0f - A(p, ATTR_ACCURACY)));
    kick(m, pi, dx, dz, power, loft);
    stats_of(m, pi)->shots++;
}

static void shoot(Match *m, int pi, float dx, float dz, float loft)
{
    shoot_charged(m, pi, dx, dz, loft, 0.8f);
}

static float pass_rate_factor(const Match *m, const Player *p)
{
    float f = 1.0f;
    switch (style_of(m, p->team)) {
    case STYLE_POSSESSION: f *= 1.5f; break;
    case STYLE_DIRECT:     f *= 1.2f; break;
    case STYLE_COUNTER:    f *= 1.1f; break;
    default: break;
    }
    switch (pers_of(p)) {
    case PERS_PASSER:    f *= 1.6f; break;
    case PERS_PLAYMAKER: f *= 1.3f; break;
    case PERS_DRIBBLER:  f *= 0.6f; break;
    default: break;
    }
    return f;
}

/* Meilleur coequipier pour une passe : dans la direction donnee (humain) ou selon l'IA. */
static int choose_receiver(Match *m, int pi, float dirx, float dirz, int use_cone)
{
    Player *p = &m->players[pi];
    int st = style_of(m, p->team);
    int best = -1;
    float best_score = -1e9f;
    float max_d = 22.0f * field_scale(m) + 4.0f;
    if (!use_cone && st == STYLE_POSSESSION) max_d = 12.0f * field_scale(m) + 3.0f;
    float gain_w = (st == STYLE_DIRECT || pers_of(p) == PERS_PLAYMAKER) ? 1.5f : 1.0f;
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
            score = dx * attack_dir(p->team) * gain_w - d * 0.3f;
            if (m->lock_human && i == m->human) score += 3.0f;   /* l'IA cherche l'avatar */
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

static void dribble(Match *m, int pi)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float ox = sinf(p->face), oz = cosf(p->face);
    float reach = 0.55f;
    if (p->shielding) {
        /* protection : le corps entre l'adversaire et le ballon */
        int o = nearest_opponent(m, pi, NULL);
        if (o >= 0) {
            float dx = p->x - m->players[o].x, dz = p->z - m->players[o].z;
            float d = sqrtf(dx * dx + dz * dz);
            if (d > 0.01f) { ox = dx / d; oz = dz / d; }
        }
        reach = 0.45f;
    }
    float tx = p->x + ox * reach;
    float tz = p->z + oz * reach;
    float k = 8.0f + 4.0f * A(p, ATTR_CONTROL);
    b->vx = p->vx + (tx - b->x) * k;
    b->vz = p->vz + (tz - b->z) * k;
    b->last_team = p->team;
}

/* Geste technique (§6.3) : crochet balle au pied qui desequilibre les adversaires proches. */
static void do_skill(Match *m, int pi, float dx, float dz)
{
    Player *p = &m->players[pi];
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.1f) {
        float px = -cosf(p->face), pz = sinf(p->face);
        int o = nearest_opponent(m, pi, NULL);
        if (o >= 0 && (m->players[o].x - p->x) * px + (m->players[o].z - p->z) * pz > 0.0f) { px = -px; pz = -pz; }
        dx = px; dz = pz; l = 1.0f;
    }
    dx /= l; dz /= l;
    float success = 0.3f + 0.4f * p->stamina + 0.3f * A(p, ATTR_TECHNIQUE);
    p->skill_cooldown = 1.2f;
    p->stamina = fmaxf(0.0f, p->stamina - 0.2f);
    if (rnd(m) > success) {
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
        if (dist2d(o->x, o->z, p->x, p->z) < 1.8f && rnd(m) < 1.0f - 0.5f * A(o, ATTR_BALANCE)) {
            o->kick_cooldown = fmaxf(o->kick_cooldown, 0.6f);
            o->tackle_timer = 0.0f;
            o->vx *= 0.3f;
            o->vz *= 0.3f;
        }
    }
    m->events |= EV_SKILL;
    m->ev_x = p->x;
}

/* ---------- remises en jeu, fautes ---------- */

static float penalty_distance(const Match *m)
{
    return m->has_keeper ? fminf(7.0f, m->hl * 0.35f) : fminf(5.0f, m->hl * 0.3f);
}

static int in_penalty_zone(const Match *m, int defending_team, float x, float z)
{
    float gx = -attack_dir(defending_team) * m->hl;
    float r = m->has_keeper ? fminf(5.0f, m->hw * 0.45f) : 3.0f;
    return dist2d(x, z, gx, 0.0f) < r;
}

static int nearest_of_team(Match *m, int team, float x, float z, int allow_keeper)
{
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (p->team != team) continue;
        if (p->role == ROLE_GOALKEEPER && !allow_keeper) continue;
        float d = dist2d(p->x, p->z, x, z);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static int best_shooter(Match *m, int team)
{
    int best = -1, bv = -1;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (p->team != team || p->role == ROLE_GOALKEEPER) continue;
        int v = p->data.attr[ATTR_SHOT] + p->data.attr[ATTR_ACCURACY];
        if (v > bv) { bv = v; best = i; }
    }
    return best;
}

static int keeper_of(const Match *m, int team)
{
    return m->has_keeper ? team * m->team_size : -1;
}

static void start_restart(Match *m, RestartType type, int team, float x, float z, int taker)
{
    m->state = STATE_RESTART;
    m->state_timer = RESTART_TIME;
    m->restart_type = type;
    m->restart_team = team;
    m->restart_x = x;
    m->restart_z = z;
    if (taker < 0) {
        if (type == RESTART_GOALKICK && m->has_keeper) taker = keeper_of(m, team);
        else if (type == RESTART_PENALTY) taker = best_shooter(m, team);
        else taker = nearest_of_team(m, team, x, z, 0);
    }
    m->restart_taker = taker;
    Ball *b = &m->ball;
    b->vx = b->vy = b->vz = 0.0f;
    b->held_by = -1;
    b->controller = -1;
    b->receiver = -1;
    m->events |= EV_WHISTLE;
    /* le controle humain passe au tireur de son equipe */
    if (m->human >= 0 && !m->lock_human && team == 0 && taker >= 0 &&
        m->players[taker].role == ROLE_FIELD)
        set_human(m, taker);
}

static void commit_foul(Match *m, int tackler, int victim)
{
    Player *v = &m->players[victim];
    int defending = m->players[tackler].team;
    stats_of(m, tackler)->fouls++;
    m->events |= EV_FOUL;
    if (in_penalty_zone(m, defending, v->x, v->z)) {
        float gx = -attack_dir(defending) * m->hl;
        start_restart(m, RESTART_PENALTY, v->team, gx + attack_dir(defending) * penalty_distance(m), 0.0f, -1);
    } else {
        float x = clampf(v->x, -m->hl + 1.0f, m->hl - 1.0f);
        float z = clampf(v->z, -m->hw + 0.5f, m->hw - 0.5f);
        start_restart(m, RESTART_FREEKICK, v->team, x, z, victim);
    }
}

/* Position cible de chaque joueur pendant la preparation d'une remise en jeu. */
static void restart_target(Match *m, int i, float *tx, float *tz)
{
    Player *p = &m->players[i];
    float bx = m->restart_x, bz = m->restart_z;
    int rt = m->restart_team;
    float s_rt = attack_dir(rt);
    if (i == m->restart_taker) {
        /* derriere le ballon, face au but adverse (ou vers le terrain pour une touche) */
        float dx = s_rt, dz = 0.0f;
        if (m->restart_type == RESTART_THROWIN) { dx = 0.3f * s_rt; dz = -signf(bz); }
        if (m->restart_type == RESTART_CORNER) { dx = -signf(bx) * 0.7f; dz = -signf(bz) * 0.7f; }
        float l = sqrtf(dx * dx + dz * dz);
        *tx = bx - dx / l * 0.55f;
        *tz = bz - dz / l * 0.55f;
        return;
    }
    if (p->role == ROLE_GOALKEEPER) { *tx = p->home_x; *tz = 0.0f; return; }
    if (m->restart_type == RESTART_PENALTY) {
        /* tout le monde derriere le point de penalty, hors de la zone */
        float gx = s_rt * m->hl;   /* but attaque par l'equipe qui tire */
        float line = gx - s_rt * (penalty_distance(m) + 3.0f);
        *tx = line - s_rt * (float)(i % 3);
        *tz = ((i % 5) - 2) * 1.6f;
        return;
    }
    float s = attack_dir(p->team);
    *tx = clampf(p->home_x + bx * 0.5f + (p->team == rt ? s * 2.0f : -s * 1.0f), -m->hl + 1.0f, m->hl - 1.0f);
    *tz = clampf(p->home_z + bz * 0.3f, -m->hw + 0.8f, m->hw - 0.8f);
    if (p->team != rt) {
        float d = dist2d(*tx, *tz, bx, bz);
        if (d < 3.5f) {
            float dx = *tx - bx, dz = *tz - bz;
            if (d < 0.01f) { dx = -s_rt; dz = 0.0f; d = 1.0f; }
            *tx = bx + dx / d * 3.6f;
            *tz = bz + dz / d * 3.6f;
        }
    }
}

static void end_restart(Match *m)
{
    Ball *b = &m->ball;
    b->x = m->restart_x;
    b->z = m->restart_z;
    b->y = BALL_RADIUS;
    b->vx = b->vy = b->vz = 0.0f;
    b->last_team = m->restart_team;
    for (int i = 0; i < m->num_players; i++) {
        float tx, tz;
        restart_target(m, i, &tx, &tz);
        Player *p = &m->players[i];
        p->x = tx; p->z = tz;
        p->vx = p->vz = 0.0f;
        p->tackle_timer = 0.0f;
        p->kick_cooldown = 0.0f;
        p->kick_anim = p->dive_timer = 0.0f;
    }
    m->state = STATE_PLAYING;
    m->protect_timer = 1.0f;
    int t = m->restart_taker;
    if (t < 0) return;
    Player *p = &m->players[t];
    p->face = atan2f(b->x - p->x, b->z - p->z);
    if (t == m->human) return;   /* le joueur humain joue lui-meme */
    float s = attack_dir(p->team);
    if (m->restart_type == RESTART_PENALTY) {
        float tz = (rnd(m) * 2.0f - 1.0f) * (m->goal_hw - 0.25f);
        shoot(m, t, s * m->hl - b->x, tz - b->z, m->has_keeper ? 1.0f : 0.3f);
        return;
    }
    if (p->role == ROLE_GOALKEEPER || m->restart_type != RESTART_FREEKICK) {
        int r = choose_receiver(m, t, 0, 0, 0);
        if (r >= 0) {
            Player *q = &m->players[r];
            pass_to_point(m, t, r, q->x, q->z, m->restart_type == RESTART_CORNER ? 3.0f : 0.5f);
        } else {
            kick(m, t, s, 0.0f, 11.0f, 2.0f);
        }
    }
}

/* ---------- IA ---------- */

static void ai_shoot(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float goal_x = attack_dir(p->team) * m->hl;
    float tz = (rnd(m) * 2.0f - 1.0f) * (m->goal_hw - 0.25f);
    float spread = (m->has_keeper ? 0.09f : 0.16f) * (1.5f - A(p, ATTR_ACCURACY));
    float dx = goal_x - p->x, dz = tz - p->z;
    rotate(&dx, &dz, (rnd(m) * 2.0f - 1.0f) * spread / skill(m, p->team));
    float loft = m->has_keeper ? 1.0f + rnd(m) * 2.0f : 0.3f + rnd(m) * 0.8f;
    shoot(m, pi, dx, dz, loft);
}

static void ai_on_ball(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float s = attack_dir(p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    float shoot_range = (m->has_keeper ? 13.0f : 9.0f) * fmaxf(0.6f, field_scale(m));
    if (pers_of(p) == PERS_FINISHER) shoot_range *= 1.25f;
    if (style_of(m, p->team) == STYLE_DIRECT) shoot_range *= 1.15f;
    if (style_of(m, p->team) == STYLE_POSSESSION) shoot_range *= 0.9f;

    if (dg < shoot_range && fabsf(p->z) < m->hw * 0.65f) {
        ai_shoot(m, pi);
        return;
    }
    float od;
    int o = nearest_opponent(m, pi, &od);
    float skill_rate = 0.025f * (pers_of(p) == PERS_DRIBBLER ? 2.5f : 1.0f) * (0.5f + A(p, ATTR_TECHNIQUE));
    if (o >= 0 && od < 1.6f && p->skill_cooldown <= 0.0f && p->stamina > 0.35f &&
        rnd(m) < skill_rate * skill(m, p->team)) {
        Player *q = &m->players[o];
        do_skill(m, pi, s - (q->x - p->x) / od * 0.8f, -(q->z - p->z) / od * 0.8f);
        return;
    }
    int pressured = od < 2.0f;
    int r = choose_receiver(m, pi, 0, 0, 0);
    if (r >= 0) {
        Player *q = &m->players[r];
        float gain = (q->x - p->x) * s;
        float rate;
        if (gain > 3.0f) rate = pressured ? 0.06f : 0.02f;
        else             rate = pressured ? 0.015f : 0.002f;
        rate *= pass_rate_factor(m, p);
        if (rnd(m) < rate) {
            float loft = style_of(m, p->team) == STYLE_DIRECT && gain > 8.0f ? 3.5f : 0.5f;
            pass_to_point(m, pi, r, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f, loft);
            return;
        }
    }
    dribble(m, pi);
}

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

static float run_speed(const Match *m, const Player *p, float base)
{
    float v = base * (0.85f + 0.3f * A(p, ATTR_SPEED));
    if (p->stamina < 0.35f) v *= 0.75f + 0.25f * (p->stamina / 0.35f);
    return v * skill(m, p->team);
}

static void ai_field_target(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(p->team);
    float k = field_scale(m);
    int st = style_of(m, p->team);

    /* destinataire d'une passe : va au ballon */
    if (pi == b->receiver && b->receiver_timer > 0.0f && b->controller < 0) {
        float bt = 0.35f;
        *tx = (b->target_x + b->x + b->vx * bt) * 0.5f;
        *tz = (b->target_z + b->z + b->vz * bt) * 0.5f;
        *speed = run_speed(m, p, AI_SPEED * 1.15f);
        return;
    }

    /* les plus proches du ballon vont le chercher */
    int first = -1, second = -1;
    float d1 = 1e9f, d2 = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *q = &m->players[i];
        if (q->team != p->team || q->role == ROLE_GOALKEEPER || i == m->human) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < d1) { d2 = d1; second = first; d1 = d; first = i; }
        else if (d < d2) { d2 = d; second = i; }
    }
    int team_has_ball = b->controller >= 0 && m->players[b->controller].team == p->team;
    int defending = b->last_team != p->team;
    int chaser = pi == first;
    if (st == STYLE_PRESSING && pi == second && defending) chaser = 1;
    if (pers_of(p) == PERS_AGGRESSIVE && defending && dist2d(p->x, p->z, b->x, b->z) < 4.0f) chaser = 1;

    if (chaser && !team_has_ball) {
        *tx = b->x + b->vx * 0.3f;
        *tz = b->z + b->vz * 0.3f;
        *speed = run_speed(m, p, AI_SPEED * 1.1f);
        return;
    }
    if (pi == b->controller) {
        *tx = s * m->hl;
        *tz = p->z * 0.7f;
        *speed = run_speed(m, p, AI_SPEED * 0.85f);
        return;
    }
    if (!m->has_keeper && defending && pi == last_defender(m, p->team)) {
        *tx = -s * m->hl + s * 2.0f;
        *tz = clampf(b->z * 0.3f, -1.5f, 1.5f);
        *speed = run_speed(m, p, AI_SPEED);
        return;
    }
    int forward = p->home_x * s > -0.3f * m->hl;
    if (!defending) {
        float push = forward ? fmaxf(3.0f, 7.0f * k) : -3.0f * k;
        if (pers_of(p) == PERS_FAST) push += 2.0f;
        if (pers_of(p) == PERS_FINISHER && forward) push += 1.0f;
        *tx = b->x + s * push + p->home_x * 0.2f;
        *tz = p->home_z * 1.3f + b->z * 0.2f;
    } else {
        float depth = -1.5f * k;
        if (st == STYLE_COUNTER) depth = forward ? 2.0f * k : -3.0f * k;
        if (st == STYLE_COMPACT) depth = -2.5f * k;
        if (st == STYLE_PRESSING) depth = 1.0f * k;
        *tx = p->home_x * 0.8f + b->x * 0.5f + s * depth;
        *tz = p->home_z * (st == STYLE_COMPACT ? 0.45f : 0.7f) + b->z * 0.4f;
    }
    *tx = clampf(*tx, -m->hl + 1.5f, m->hl - 1.5f);
    *tz = clampf(*tz, -m->hw + 1.0f, m->hw - 1.0f);
    *speed = run_speed(m, p, AI_SPEED * 0.85f);
}

static void keeper_update(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float own_goal_x = -attack_dir(p->team) * m->hl;
    float line_x = own_goal_x + attack_dir(p->team) * 0.7f;

    *tx = line_x;
    *tz = clampf(b->z * 0.6f, -m->goal_hw + 0.2f, m->goal_hw - 0.2f);
    if (fabsf(b->x - own_goal_x) < 7.0f) *tx = line_x + attack_dir(p->team) * 1.0f;
    *speed = run_speed(m, p, AI_SPEED);

    if (b->held_by == pi) return;

    /* plongeon : tir rapide vers le but qui passera hors de portee immediate */
    float to_goal = -b->vx * attack_dir(p->team);   /* vitesse du ballon vers notre but */
    if (b->held_by < 0 && !b->last_was_pass && b->last_team >= 0 && b->last_team != p->team && to_goal > 7.0f &&
        fabsf(b->x - own_goal_x) < 10.0f) {
        float t = fabsf(b->x - p->x) / to_goal;
        float zc = b->z + b->vz * t;
        float yc = fmaxf(0.0f, b->y + b->vy * t - 0.5f * GRAVITY * t * t);
        float dz = zc - p->z;
        if (t < 0.8f && fabsf(dz) > 0.6f && fabsf(zc) < m->goal_hw + 0.6f && yc < m->goal_h + 0.4f) {
            p->dive_timer = DIVE_TIME;
            p->dive_dir = dz > 0.0f ? 1.0f : -1.0f;
            p->dive_speed = clampf(fabsf(dz) / ((DIVE_LAND - DIVE_PUSH) * 0.85f), 2.5f,
                                   5.5f + 2.5f * A(p, ATTR_ACCEL));
            p->dive_height = clampf((yc - 0.35f) / 1.5f, 0.0f, 1.0f);
            p->face = attack_dir(p->team) > 0.0f ? 1.5708f : -1.5708f;
            p->vx = 0.0f;
            return;
        }
    }

    if (b->held_by < 0 && p->kick_cooldown <= 0.0f) {
        float reach = KEEPER_REACH * (0.9f + 0.3f * A(p, ATTR_BALANCE));
        float d = dist2d(p->x, p->z, b->x, b->z);
        if (d < reach && b->y < m->goal_h + 0.3f) {
            float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
            int shot_by_opponent = b->last_team >= 0 && b->last_team != p->team;
            float catch_p = (spd < 10.0f ? 0.95f : 0.55f) * (0.75f + 0.4f * A(p, ATTR_DEFENSE)) * skill(m, p->team);
            if (rnd(m) < catch_p) {
                b->held_by = pi;
                b->hold_timer = 1.0f;
                b->vx = b->vy = b->vz = 0.0f;
                b->last_team = p->team;
                b->receiver = -1;
                if (spd >= 6.0f && shot_by_opponent) stats_of(m, pi)->saves++;
                m->events |= EV_CATCH;
            } else {
                p->kick_cooldown = 0.5f;
                b->vx *= 0.7f; b->vz *= 0.7f;
            }
        }
    }
}

/* Plongeon en cours : appel, envol lateral, reception, relevement ; parade ou prise du ballon. */
static void keeper_dive(Match *m, int pi, float dt)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float e = DIVE_TIME - p->dive_timer;
    p->vx = 0.0f;
    if (e < DIVE_PUSH) p->vz = p->dive_dir * p->dive_speed * 0.35f * (e / DIVE_PUSH);
    else if (e < DIVE_LAND) p->vz = p->dive_dir * p->dive_speed;
    else p->vz *= fmaxf(0.0f, 1.0f - 7.0f * dt);   /* glisse puis s'arrete au sol */

    if (b->held_by >= 0 || p->kick_cooldown > 0.0f || e < DIVE_PUSH * 0.5f || e > DIVE_LAND + 0.12f) return;
    /* les mains sont en bout de corps, du cote du plongeon, a la hauteur choisie */
    float hz = p->z + p->dive_dir * 0.6f;
    float hy = 0.3f + 1.45f * p->dive_height;
    float reach = 0.85f + 0.35f * A(p, ATTR_BALANCE);
    if (dist2d(p->x, hz, b->x, b->z) > reach || fabsf(b->y - hy) > 0.95f) return;

    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    int shot_by_opponent = b->last_team >= 0 && b->last_team != p->team;
    if (spd >= 6.0f && shot_by_opponent) {
        stats_of(m, pi)->saves++;
        m->events |= EV_SAVE;
        m->last_save_keeper = pi;
    }
    float catch_p = (spd < 12.0f ? 0.8f : 0.4f) * (0.7f + 0.5f * A(p, ATTR_DEFENSE)) * skill(m, p->team);
    if (rnd(m) < catch_p) {
        b->held_by = pi;
        b->hold_timer = 1.4f;
        b->vx = b->vy = b->vz = 0.0f;
        m->events |= EV_CATCH;
    } else {
        /* parade : le ballon est detourne sur le cote, loin du but */
        float s = attack_dir(p->team);
        b->vx = s * (2.0f + fabsf(b->vx) * 0.25f);
        b->vz = p->dive_dir * (3.0f + 3.0f * rnd(m));
        b->vy = 2.5f + 2.5f * rnd(m);
        b->controller = -1;
        b->last_kicker = pi;
        p->kick_cooldown = 0.8f;
        m->events |= EV_TOUCH;
    }
    b->last_team = p->team;
    b->receiver = -1;
}

static void set_human(Match *m, int i)
{
    if (i < 0 || i == m->human || m->lock_human || m->human < 0) return;
    m->human = i;
    m->switch_flash = 0.0f;
    m->shot_charge = -1.0f;
    m->events |= EV_SWITCH;
}

/* Meilleur coequipier a controler : celui qui atteint le plus vite le ballon (position anticipee) ;
 * en defense, avantage a ceux places entre le ballon et notre but. */
int match_switch_candidate(const Match *m)
{
    if (m->human < 0 || m->lock_human) return -1;
    const Ball *b = &m->ball;
    int team = m->players[m->human].team;
    float bx = clampf(b->x + b->vx * 0.45f, -m->hl, m->hl);
    float bz = clampf(b->z + b->vz * 0.45f, -m->hw, m->hw);
    int defending = b->controller < 0 || m->players[b->controller].team != team;
    float own_x = -attack_dir(team) * m->hl;
    int best = -1;
    float best_s = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        const Player *q = &m->players[i];
        if (q->team != team || q->role == ROLE_GOALKEEPER || i == m->human) continue;
        float s = dist2d(q->x, q->z, bx, bz);
        /* deja en course vers le ballon : avantage */
        float dx = bx - q->x, dz = bz - q->z, d = sqrtf(dx * dx + dz * dz) + 0.01f;
        s -= 0.25f * (q->vx * dx + q->vz * dz) / d;
        if (defending && fabsf(q->x - own_x) < fabsf(bx - own_x)) s -= 1.5f;
        if (s < best_s) { best_s = s; best = i; }
    }
    return best;
}

static void auto_switch(Match *m, const InputState *in, float dt)
{
    m->switch_flash += dt;
    if (m->switch_cooldown > 0.0f) m->switch_cooldown -= dt;
    if (m->human < 0 || m->lock_human || !in) return;
    Ball *b = &m->ball;
    int team = m->players[m->human].team;
    if (in->switch_player) { set_human(m, match_switch_candidate(m)); m->switch_cooldown = 1.0f; return; }
    if (m->switch_mode >= SWITCH_SEMI && b->controller >= 0 && b->controller != m->human &&
        m->players[b->controller].team == team && m->players[b->controller].role == ROLE_FIELD) {
        set_human(m, b->controller);   /* un coequipier recupere le ballon : on le prend */
        return;
    }
    if (m->switch_mode == SWITCH_ASSISTED && m->switch_cooldown <= 0.0f &&
        (b->controller < 0 || m->players[b->controller].team != team)) {
        int c = match_switch_candidate(m);
        if (c < 0) return;
        const Player *h = &m->players[m->human], *q = &m->players[c];
        float dh = dist2d(h->x, h->z, b->x, b->z), dq = dist2d(q->x, q->z, b->x, b->z);
        int idle = in->move_x * in->move_x + in->move_z * in->move_z < 0.04f;
        if (dq < dh - (idle ? 1.5f : 3.5f)) { set_human(m, c); m->switch_cooldown = 1.2f; }
    }
}

/* ---------- mise a jour ---------- */

static void score_goal(Match *m, int scorer_team)
{
    Ball *b = &m->ball;
    m->score[scorer_team]++;
    m->last_scorer_team = scorer_team;
    m->kickoff_team = 1 - scorer_team;
    m->state = STATE_GOAL;
    m->state_timer = GOAL_PAUSE;
    m->events |= EV_GOAL;
    m->ev_x = b->x;
    m->scorer = -1;
    int k = b->last_kicker;
    if (k >= 0 && m->players[k].team == scorer_team) {
        m->scorer = k;
        stats_of(m, k)->goals++;
        int a = b->prev_kicker;
        if (a >= 0 && a != k && m->players[a].team == scorer_team) stats_of(m, a)->assists++;
    } else {
        /* contre son camp : le joueur adverse le plus proche celebre */
        m->scorer = nearest_of_team(m, scorer_team, b->x, b->z, 0);
    }
    m->celebration = (int)(rnd(m) * 3.0f);
    b->vx = b->vz = 0.0f;
}

static void update_ball(Match *m, float dt)
{
    static const float friction[SURFACE_COUNT] = { 1.4f, 1.9f, 1.2f, 1.4f };
    static const float restitution[SURFACE_COUNT] = { 0.55f, 0.35f, 0.45f, 0.5f };
    Ball *b = &m->ball;
    float hl = m->hl, hw = m->hw;
    int surf = m->settings.surface < SURFACE_COUNT ? m->settings.surface : 0;

    if (b->receiver_timer > 0.0f) b->receiver_timer -= dt;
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
        if (b->vy < -1.5f) {
            b->vy = -b->vy * restitution[surf];
            if (surf == SURFACE_DIRT) {   /* rebond irregulier sur la terre */
                b->vx += (rnd(m) - 0.5f) * 0.6f;
                b->vz += (rnd(m) - 0.5f) * 0.6f;
            }
        } else { b->vy = 0.0f; on_ground = 1; }
    }
    float k = on_ground ? (1.0f - friction[surf] * dt) : (1.0f - 0.1f * dt);
    b->vx *= k;
    b->vz *= k;
    b->roll += sqrtf(b->vx * b->vx + b->vz * b->vz) * dt / BALL_RADIUS;
    if (b->roll > 6.2832f) b->roll -= 6.2832f;

    int in_mouth = fabsf(b->z) < m->goal_hw - BALL_RADIUS && b->y < m->goal_h;
    if (m->settings.bounds == BOUNDS_OUTS) {
        if (fabsf(b->x) > hl + BALL_RADIUS && in_mouth) { score_goal(m, b->x > 0 ? 0 : 1); return; }
        if (fabsf(b->z) > hw + BALL_RADIUS) {
            int team = b->last_team >= 0 ? 1 - b->last_team : 0;
            start_restart(m, RESTART_THROWIN, team, clampf(b->x, -hl + 0.6f, hl - 0.6f), signf(b->z) * (hw - 0.2f), -1);
            return;
        }
        if (fabsf(b->x) > hl + BALL_RADIUS) {
            int defending = b->x > 0 ? 1 : 0;
            if (b->last_team == defending)
                start_restart(m, RESTART_CORNER, 1 - defending, signf(b->x) * (hl - 0.3f), signf(b->z) * (hw - 0.3f), -1);
            else
                start_restart(m, RESTART_GOALKICK, defending, signf(b->x) * (hl - 2.0f), 0.0f, -1);
            return;
        }
        return;
    }

    /* murets : rebonds */
    float bounce = 0.0f;
    if (b->z > hw - BALL_RADIUS)  { b->z = hw - BALL_RADIUS;  bounce = fabsf(b->vz); b->vz = -b->vz * 0.6f; }
    if (b->z < -hw + BALL_RADIUS) { b->z = -hw + BALL_RADIUS; bounce = fabsf(b->vz); b->vz = -b->vz * 0.6f; }
    if (fabsf(b->x) > hl - BALL_RADIUS) {
        if (in_mouth) {
            if (fabsf(b->x) > hl + BALL_RADIUS) { score_goal(m, b->x > 0 ? 0 : 1); return; }
        } else {
            b->x = signf(b->x) * (hl - BALL_RADIUS);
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

static void resolve_control(Match *m)
{
    Ball *b = &m->ball;
    b->controller = -1;
    if (b->held_by >= 0 || b->y >= 0.8f) return;

    float best = 1e9f;
    int tackler = -1;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (p->kick_cooldown > 0.0f || p->role == ROLE_GOALKEEPER) continue;
        if (m->protect_timer > 0.0f && p->team != m->restart_team) continue;
        float d = dist2d(p->x, p->z, b->x, b->z);
        if (p->tackle_timer > 0.0f && d < TACKLE_RADIUS) tackler = i;
        float radius = CONTROL_RADIUS * (0.85f + 0.3f * A(p, ATTR_CONTROL));
        if (d < radius && d < best) { best = d; b->controller = i; }
    }

    if (tackler >= 0) {
        Player *t = &m->players[tackler];
        int c = b->controller;
        if (c < 0 || m->players[c].team != t->team) {
            int won = 1;
            if (c >= 0) {
                Player *v = &m->players[c];
                float p_ok = 0.55f + 0.6f * (A(t, ATTR_DEFENSE) - A(v, ATTR_BALANCE)) - (v->shielding ? 0.25f : 0.0f);
                won = rnd(m) < clampf(p_ok, 0.15f, 0.92f);
                if (!won) {
                    t->tackle_timer = 0.0f;
                    t->kick_cooldown = 0.7f;   /* tacle rate : le defenseur est hors du coup */
                    if (m->settings.fouls) {
                        float dot = sinf(t->face) * sinf(v->face) + cosf(t->face) * cosf(v->face);
                        float p_foul = dot > 0.4f ? 0.8f : 0.35f;   /* tacle par derriere */
                        if (rnd(m) < p_foul) { commit_foul(m, tackler, c); return; }
                    }
                }
            }
            if (won) {
                if (c >= 0) m->players[c].kick_cooldown = 0.6f;
                b->vx = sinf(t->face) * 3.0f;
                b->vz = cosf(t->face) * 3.0f;
                b->last_team = t->team;
                b->receiver = -1;
                t->tackle_timer = 0.0f;
                b->controller = tackler;
                stats_of(m, tackler)->tackles++;
                m->events |= EV_TACKLE;
                m->ev_x = t->x;
            }
        }
    }

    if (b->controller >= 0) {
        float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
        Player *c = &m->players[b->controller];
        float limit = 11.0f + 6.0f * A(c, ATTR_CONTROL);
        if (spd > limit && b->last_team != c->team) {
            b->vx *= -0.3f; b->vz *= -0.3f;
            c->kick_cooldown = 0.25f;
            b->controller = -1;
        }
    }
    if (b->controller >= 0 && b->controller != m->last_controller) {
        Player *c = &m->players[b->controller];
        if (b->last_was_pass && b->last_kicker >= 0 && m->players[b->last_kicker].team == c->team &&
            b->last_kicker != b->controller)
            stats_of(m, b->last_kicker)->passes_ok++;
        b->last_was_pass = 0;
        b->receiver = -1;
        m->events |= EV_TOUCH;
        m->ev_x = b->x;
    }
    m->last_controller = b->controller;
}

static void human_actions(Match *m, int i, const InputState *in, float *dirx, float *dirz, float *speed, int *skip)
{
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    *dirx = in->move_x;
    *dirz = in->move_z;
    int moving = *dirx * *dirx + *dirz * *dirz > 0.04f;
    float base = PLAYER_SPEED * (0.88f + 0.24f * A(p, ATTR_SPEED));
    float sprint = PLAYER_SPRINT * (0.88f + 0.24f * A(p, ATTR_SPEED));
    *speed = base;
    p->shielding = 0;

    if (in->sprint && moving && p->stamina > 0.0f) {
        float f = p->stamina < 0.25f ? p->stamina / 0.25f : 1.0f;
        *speed = base + (sprint - base) * f;
    }

    if (b->controller == i) {
        if (in->sprint && !moving) {
            p->shielding = 1;      /* R sans direction : protection du ballon */
            *speed = 1.5f;
        }
        float fx = sinf(p->face), fz = cosf(p->face);
        if (in->shoot && m->shot_charge < 0.0f) m->shot_charge = 0.0f;   /* debut de la jauge */
        if (m->shot_charge >= 0.0f) {
            /* maintenir pour charger, relacher pour tirer ; tir automatique jauge pleine */
            if (in->shoot_held && m->shot_charge < 1.0f) {
                m->shot_charge = fminf(1.0f, m->shot_charge + m->frame_dt * 1.7f);
                dribble(m, i);
            } else {
                shoot_charged(m, i, fx, fz, m->has_keeper ? 2.5f : 0.8f, m->shot_charge);
                m->shot_charge = -1.0f;
            }
        } else if (in->pass) {
            int r = choose_receiver(m, i, fx, fz, 1);
            if (r >= 0) {
                Player *q = &m->players[r];
                pass_to_point(m, i, r, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f, 0.5f);
                set_human(m, r);
            } else {
                kick(m, i, fx, fz, 11.0f, 0.5f);
            }
        } else if (in->lob) {
            if (in->sprint) {
                kick(m, i, fx, fz, 11.0f, 7.0f);          /* R + Rond : passe lobee */
            } else {
                /* Rond : passe en profondeur dans la course d'un coequipier */
                int r = choose_receiver(m, i, fx, fz, 1);
                if (r < 0) r = choose_receiver(m, i, 0, 0, 0);
                if (r >= 0) {
                    Player *q = &m->players[r];
                    float s = attack_dir(p->team);
                    float tx = clampf(q->x + s * 4.0f + q->vx * 0.5f, -m->hl + 1.0f, m->hl - 1.0f);
                    float tz = clampf(q->z + q->vz * 0.5f, -m->hw + 1.0f, m->hw - 1.0f);
                    pass_to_point(m, i, r, tx, tz, 0.3f);
                    set_human(m, r);
                } else {
                    kick(m, i, fx, fz, 12.0f, 0.3f);
                }
            }
        } else if (in->skill && p->skill_cooldown <= 0.0f && p->stamina >= 0.15f) {
            do_skill(m, i, *dirx, *dirz);
            if (p->skill_timer > 0.0f) *skip = 1;
        } else {
            dribble(m, i);
        }
    } else if (in->shoot) {
        m->shot_charge = -1.0f;
        start_tackle(p, 9.0f + 2.0f * A(p, ATTR_ACCEL));
        *skip = 1;
    } else if (in->switch_player && m->lock_human) {
        /* carriere joueur : L = demander la passe */
        int c = b->controller;
        if (c >= 0 && m->players[c].team == p->team && rnd(m) < 0.4f + 0.6f * A(&m->players[c], ATTR_PASS))
            pass_to_point(m, c, i, p->x + p->vx * 0.4f, p->z + p->vz * 0.4f, 0.5f);
    }
}

static void move_toward(Player *p, float tx, float tz, float speed, float accel, float dt)
{
    float dx = tx - p->x, dz = tz - p->z;
    float d = sqrtf(dx * dx + dz * dz);
    float dirx = 0.0f, dirz = 0.0f;
    if (d > 0.3f) { dirx = dx / d; dirz = dz / d; }
    float a = clampf(accel * dt, 0.0f, 1.0f);
    p->vx += (dirx * speed - p->vx) * a;
    p->vz += (dirz * speed - p->vz) * a;
    if (dirx * dirx + dirz * dirz > 0.01f) p->face = atan2f(dirx, dirz);
    p->x += p->vx * dt;
    p->z += p->vz * dt;
}

static void clamp_player(Match *m, Player *p)
{
    float ext = m->settings.bounds == BOUNDS_OUTS ? 0.6f : -PLAYER_RADIUS;
    if (p->role == ROLE_GOALKEEPER) {
        float gx = -attack_dir(p->team) * m->hl;
        if (gx < 0) p->x = clampf(p->x, -m->hl + 0.3f, -m->hl + 4.0f);
        else        p->x = clampf(p->x, m->hl - 4.0f, m->hl - 0.3f);
    }
    p->x = clampf(p->x, -m->hl - ext, m->hl + ext);
    p->z = clampf(p->z, -m->hw - ext, m->hw + ext);
}

static void update_players(Match *m, const InputState *in, float dt)
{
    Ball *b = &m->ball;
    if (m->protect_timer > 0.0f) m->protect_timer -= dt;
    resolve_control(m);
    if (m->state != STATE_PLAYING) return;   /* faute sifflee */

    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        float tx = p->x, tz = p->z, speed = 0.0f;
        float dirx = 0.0f, dirz = 0.0f;
        int has_dir = 0, skip = 0;
        int is_human = i == m->human && in;

        if (p->kick_cooldown > 0.0f) p->kick_cooldown -= dt;
        if (p->skill_cooldown > 0.0f) p->skill_cooldown -= dt;
        if (p->kick_anim > 0.0f) p->kick_anim -= dt;
        if (p->dive_timer > 0.0f) p->dive_timer -= dt;

        if (p->role == ROLE_GOALKEEPER && p->dive_timer > 0.0f) {
            keeper_dive(m, i, dt);
            goto integrate;
        }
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

        if (is_human) {
            human_actions(m, i, in, &dirx, &dirz, &speed, &skip);
            if (m->state != STATE_PLAYING) return;
            has_dir = 1;
            if (skip) goto integrate;
        } else if (p->team == m->passive_team) {
            /* tutoriel : les adversaires ne jouent pas, le porteur avance doucement */
            if (b->controller == i) {
                tx = attack_dir(p->team) * m->hl;
                tz = 0.0f;
                speed = 2.0f;
                dribble(m, i);
            }
        } else if (p->role == ROLE_GOALKEEPER) {
            keeper_update(m, i, &tx, &tz, &speed);
            if (b->held_by == i) {
                b->hold_timer -= dt;
                if (b->hold_timer <= 0.0f) {
                    int r = choose_receiver(m, i, 0, 0, 0);
                    b->held_by = -1;
                    if (r >= 0) pass_to_point(m, i, r, m->players[r].x, m->players[r].z, 2.5f);
                    else kick(m, i, attack_dir(p->team), 0.0f, 12.0f, 3.0f);
                    p->kick_cooldown = 1.0f;
                }
            }
        } else {
            if (b->controller == i) ai_on_ball(m, i);
            if (p->skill_timer > 0.0f) goto integrate;
            ai_field_target(m, i, &tx, &tz, &speed);
            if (b->controller >= 0 && m->players[b->controller].team != p->team && m->protect_timer <= 0.0f) {
                Player *c = &m->players[b->controller];
                float rate = 0.5f * (0.6f + 0.8f * A(p, ATTR_DEFENSE));
                if (pers_of(p) == PERS_AGGRESSIVE) rate *= 1.8f;
                if (style_of(m, p->team) == STYLE_PRESSING) rate *= 1.3f;
                if (dist2d(p->x, p->z, c->x, c->z) < 1.3f && rnd(m) < rate * skill(m, p->team) * dt) {
                    p->face = atan2f(b->x - p->x, b->z - p->z);
                    start_tackle(p, 8.0f + 2.0f * A(p, ATTR_ACCEL));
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
            float accel = PLAYER_ACCEL * (0.7f + 0.6f * A(p, ATTR_ACCEL));
            float a = clampf(accel * dt, 0.0f, 1.0f);
            p->vx += (dirx * speed - p->vx) * a;
            p->vz += (dirz * speed - p->vz) * a;
        }
        if (dirx * dirx + dirz * dirz > 0.01f) p->face = atan2f(dirx, dirz);

integrate:
        {
            /* endurance : se vide en courant vite, remonte au calme (§6.1) */
            float v = sqrtf(p->vx * p->vx + p->vz * p->vz);
            float eff = 1.3f - 0.6f * A(p, ATTR_STAMINA);
            if (is_human && in->sprint && v > 6.2f)
                p->stamina = fmaxf(0.0f, p->stamina - 0.12f * eff * dt);
            else if (!is_human && v > 5.0f)
                p->stamina = fmaxf(0.0f, p->stamina - 0.02f * eff * (v / 6.0f) * dt);
            else
                p->stamina = fminf(1.0f, p->stamina + (v < 3.0f ? 0.07f : 0.03f) * dt);
        }
        p->x += p->vx * dt;
        p->z += p->vz * dt;
        clamp_player(m, p);
    }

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
    for (int i = 0; i < m->num_players; i++) clamp_player(m, &m->players[i]);
}

/* ---------- remplacements ---------- */

int match_substitute(Match *m, int team, int slot, int bench_pos)
{
    MatchTeam *t = &m->teams[team];
    if (!t->club || t->subs_left <= 0 || bench_pos < 0 || bench_pos >= t->bench_count) return 0;
    if (slot < team * m->team_size || slot >= (team + 1) * m->team_size) return 0;
    Player *p = &m->players[slot];
    int incoming = t->bench[bench_pos];
    p->squad_index = incoming;
    p->data = t->club->squad[incoming];
    p->stamina = 1.0f;
    t->played[incoming] = 1;
    t->bench[bench_pos] = t->bench[t->bench_count - 1];
    t->bench_count--;
    t->subs_left--;
    if (m->human == slot && m->ball.controller == slot) m->ball.controller = -1;
    m->events |= EV_SUB;
    return 1;
}

static void ai_substitutions(Match *m, float dt)
{
    m->sub_check_timer -= dt;
    if (m->sub_check_timer > 0.0f) return;
    m->sub_check_timer = 4.0f;
    for (int t = 0; t < 2; t++) {
        MatchTeam *mt = &m->teams[t];
        if (!mt->ai_subs || mt->subs_left <= 0 || mt->bench_count == 0) continue;
        int worst = -1;
        float ws = 0.35f;
        for (int k = 0; k < m->team_size; k++) {
            int slot = t * m->team_size + k;
            Player *p = &m->players[slot];
            if (p->role == ROLE_GOALKEEPER || slot == m->human) continue;
            if (p->stamina < ws) { ws = p->stamina; worst = slot; }
        }
        if (worst < 0) continue;
        int pos = m->players[worst].data.position;
        int pick = -1;
        for (int b = 0; b < mt->bench_count; b++) {
            int pp = mt->club->squad[mt->bench[b]].position;
            if (pp == POS_GK) continue;
            if (pick < 0 || pp == pos) pick = b;
        }
        if (pick >= 0) match_substitute(m, t, worst, pick);
    }
}

/* ---------- fin de match ---------- */

static void simulate_shootout(Match *m)
{
    m->shootout = 1;
    m->pens[0] = m->pens[1] = 0;
    int order[2] = { 0, 0 };
    for (int round = 0; round < 20; round++) {
        for (int t = 0; t < 2; t++) {
            int field = m->team_size - (m->has_keeper ? 1 : 0);
            int slot = t * m->team_size + (m->has_keeper ? 1 : 0) + (order[t]++ % field);
            Player *p = &m->players[slot];
            float pk = m->has_keeper ? 0.72f : 0.85f;
            pk += 0.2f * (A(p, ATTR_ACCURACY) - 0.5f);
            int gk = keeper_of(m, 1 - t);
            if (gk >= 0) pk -= 0.2f * (A(&m->players[gk], ATTR_DEFENSE) - 0.5f);
            if (rnd(m) < pk) m->pens[t]++;
        }
        if (round >= 4 && m->pens[0] != m->pens[1]) break;
    }
    if (m->pens[0] == m->pens[1]) m->pens[rnd(m) < 0.5f ? 0 : 1]++;
}

static void end_of_time(Match *m)
{
    m->time_left = 0.0f;
    int draw = m->score[0] == m->score[1];
    if (m->settings.knockout && draw && !m->golden_goal) {
        m->golden_goal = 1;
        m->time_left = 60.0f;
        m->events |= EV_EXTRA | EV_WHISTLE;
        return;
    }
    if (m->settings.knockout && draw) simulate_shootout(m);
    m->state = STATE_ENDED;
    m->events |= EV_END;
}

int match_winner(const Match *m)
{
    if (m->score[0] != m->score[1]) return m->score[0] > m->score[1] ? 0 : 1;
    if (m->shootout) return m->pens[0] > m->pens[1] ? 0 : 1;
    return -1;
}

float match_rating(const Match *m, int team, int squad_index)
{
    if (squad_index < 0 || squad_index >= SQUAD_SIZE || !m->teams[team].played[squad_index]) return 0.0f;
    const PlayerStats *s = &m->teams[team].stats[squad_index];
    float r = 6.0f + 1.0f * s->goals + 0.7f * s->assists + 0.25f * s->tackles + 0.04f * s->passes_ok
            + 0.3f * s->saves - 0.2f * s->fouls;
    int w = match_winner(m);
    if (w == team) r += 0.5f;
    else if (w >= 0) r -= 0.4f;
    return clampf(r, 3.0f, 10.0f);
}

/* Pendant la pause apres un but : celebration du buteur (§6.2), les coequipiers le rejoignent. */
static void update_celebration(Match *m, float dt)
{
    int sc = m->scorer;
    float elapsed = GOAL_PAUSE - m->state_timer;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        p->tackle_timer = 0.0f;
        p->skill_timer = 0.0f;
        if (i == sc) {
            float s = attack_dir(p->team);
            float tx = s * (m->hl - 2.5f), tz = signf(p->z) * (m->hw - 2.5f);
            if (elapsed < 1.4f) move_toward(p, tx, tz, 6.5f, 8.0f, dt);
            else { p->vx *= 0.9f; p->vz *= 0.9f; }
        } else if (sc >= 0 && p->team == m->players[sc].team && p->role == ROLE_FIELD) {
            Player *q = &m->players[sc];
            move_toward(p, q->x - attack_dir(p->team) * 1.0f, q->z + (i % 3 - 1) * 0.8f, 5.5f, 6.0f, dt);
        } else {
            move_toward(p, p->home_x, p->home_z, 2.5f, 4.0f, dt);
        }
        clamp_player(m, p);
    }
}

void match_update(Match *m, const InputState *in, float dt)
{
    m->events = 0;
    m->frame_dt = dt;
    if (m->human >= 0 && m->ball.controller != m->human) m->shot_charge = -1.0f;
    switch (m->state) {
    case STATE_PLAYING:
        auto_switch(m, in, dt);
        m->time_left -= dt;
        if (m->time_left <= 0.0f) { end_of_time(m); if (m->state == STATE_ENDED) return; }
        update_players(m, in, dt);
        if (m->state == STATE_PLAYING) update_ball(m, dt);
        ai_substitutions(m, dt);
        break;

    case STATE_GOAL:
        m->state_timer -= dt;
        /* le joueur choisit sa celebration (§6.2) */
        if (in && in->skill && m->human >= 0 && m->last_scorer_team == 0) m->celebration = (m->celebration + 1) % 3;
        update_celebration(m, dt);
        if (m->state_timer <= 0.0f) {
            if (m->golden_goal) {
                m->state = STATE_ENDED;
                m->events |= EV_END;
                break;
            }
            reset_positions(m);
            if (m->human >= 0 && !m->lock_human) m->human = m->team_size - 1;
            m->state = STATE_PLAYING;
            m->events |= EV_KICKOFF;
        }
        break;

    case STATE_RESTART:
        m->state_timer -= dt;
        /* chronometre arrete pendant les remises en jeu */
        for (int i = 0; i < m->num_players; i++) {
            float tx, tz;
            restart_target(m, i, &tx, &tz);
            move_toward(&m->players[i], tx, tz, 7.0f, 10.0f, dt);
        }
        m->ball.vx = m->ball.vz = 0.0f;
        m->ball.x += (m->restart_x - m->ball.x) * fminf(1.0f, 6.0f * dt);
        m->ball.z += (m->restart_z - m->ball.z) * fminf(1.0f, 6.0f * dt);
        m->ball.y = BALL_RADIUS;
        if (m->state_timer <= 0.0f) end_restart(m);
        break;

    case STATE_ENDED:
        break;
    }
}
