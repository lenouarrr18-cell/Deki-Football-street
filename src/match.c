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
#define TURN_RATE        11.0f      /* rotation max a l'arret (rad/s) */
#define STAND_TACKLE_R   1.00f      /* portee du tacle debout */
#define SLIDE_TACKLE_R   1.45f      /* portee du tacle glisse */
#define SINBIN_RED       45.0f      /* exclusion temporaire (football de rue) */
#define SINBIN_2YELLOW   30.0f

/* ---------- utilitaires ---------- */

static int keeper_of(const Match *m, int team);
static int try_cross(Match *m, int pi);
static void clamp_player(Match *m, Player *p);
static const InputState *cur_in;     /* commandes de l'image en cours (volee du joueur humain) */
static int press_mate = -1;          /* coequipier envoye au pressing (Rond maintenu) */
static int nearest_opponent(Match *m, int pi, float *dist);
static int nearest_of_team(Match *m, int team, float x, float z, int allow_keeper);
static void begin_setpiece(Match *m);
static void setpiece_hold(Match *m, int i);
static void so_result(Match *m, int scored);

/* joueur sur le terrain (pas exclu temporairement) */
static int active(const Player *p) { return p->sinbin_timer <= 0.0f; }

static void highlight(Match *m, int id, int player)
{
    m->highlight = id;
    m->highlight_player = player;
}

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
    static PlayerStats ignored;   /* tirs au but : hors statistiques du match */
    if (m->so_live) { memset(&ignored, 0, sizeof ignored); return &ignored; }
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

/* Exclu temporairement : attend au bord du terrain, cote tribune du fond, dans sa moitie. */
static void sinbin_spot(const Match *m, Player *p)
{
    p->x = -attack_dir(p->team) * (1.2f + 0.7f * (float)(p - m->players) / (float)m->num_players);
    p->z = -(m->hw - 0.35f);
    p->vx = p->vz = 0.0f;
    p->face = 0.0f;
    p->tackle_timer = p->skill_timer = p->dive_timer = 0.0f;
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
        p->stumble_timer = p->action_timer = p->run_timer = p->turn_rate = 0.0f;
        p->jockey = 0;
        p->keeper_action = GK_NONE;
        p->tackle_kind = 0;
        if (!active(p)) sinbin_spot(m, p);
    }
    int tk = kt * m->team_size + m->team_size - 1;
    if (!active(&m->players[tk]) || m->players[tk].role != ROLE_FIELD) tk = nearest_of_team(m, kt, 0.0f, 0.0f, 0);
    if (tk >= 0) {
        m->players[tk].x = -attack_dir(kt) * 0.6f;
        m->players[tk].z = 0.0f;
    }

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
    m->give_go_from = -1;
    m->give_go_timer = 0.0f;
    m->shot_live = 0;
    /* coup d'envoi : balle arretee au centre, le tireur doit faire une passe */
    m->restart_type = RESTART_KICKOFF;
    m->restart_team = kt;
    m->restart_taker = tk;
    m->restart_x = m->restart_z = 0.0f;
    m->wall_n = 0;
    if (tk >= 0) begin_setpiece(m);
    else m->setpiece = 0;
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
    m->last_card_player = -1;
    m->highlight_player = -1;
    m->give_go_from = -1;
    m->passive_team = -1;
    m->scorer = -1;
    m->last_scorer_team = -1;
    m->rng = seed ? seed : 1u;
    reset_positions(m);
}

/* Maillots des gardiens : deux couleurs distinctes, loin des maillots des deux equipes. */
void match_keeper_colors(const Match *m, uint32_t out[2])
{
    static const uint32_t cand[5] = { 0x102D5A, 0xA81A3A, 0x30C0C0, 0xE0E040, 0x9040C0 };
    int used = -1;
    for (int t = 0; t < 2; t++) {
        int best = 0;
        float bd = -1.0f;
        for (int k = 0; k < 5; k++) {
            if (k == used) continue;
            float d0 = color_distance(cand[k], m->teams[0].shirt), d1 = color_distance(cand[k], m->teams[1].shirt);
            float d = d0 < d1 ? d0 : d1;
            if (d > bd) { bd = d; best = k; }
        }
        out[t] = cand[best];
        used = best;
    }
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
    /* premiere touche apres une remise en jeu : le ballon redevient libre */
    int from_setpiece = m->setpiece && pi == m->restart_taker;
    if (m->setpiece) {
        m->setpiece = 0;
        if (m->so_live) { m->so_kicked = 1; m->so_timer = 0.0f; }
    }
    b->vx = dx * power;
    b->vz = dz * power;
    b->vy = loft;
    b->curl = 0.0f;
    b->held_by = -1;
    b->last_team = p->team;
    /* le ballon part de la ou il est (au pied) ; s'il est trop loin, il est ramene devant le joueur */
    if (dist2d(b->x, b->z, p->x, p->z) > 0.8f || b->held_by >= 0) {
        b->x = p->x + dx * 0.4f;
        b->z = p->z + dz * 0.4f;
    }
    if (b->y < BALL_RADIUS) b->y = BALL_RADIUS;
    if (b->last_kicker != pi) b->prev_kicker = b->last_kicker;
    b->last_kicker = pi;
    b->last_was_pass = 0;
    b->receiver = -1;
    m->shot_live = 0;
    p->kick_cooldown = from_setpiece ? 0.7f : 0.35f;   /* pas de double touche du tireur */
    p->kick_anim = KICK_ANIM;
    p->kick_type = KICK_FOOT;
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
/* Pression sur le tireur : adversaires proches, de 0 (seul) a 1 (au contact). */
static float pressure_on(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float pr = 0.0f;
    for (int j = 0; j < m->num_players; j++) {
        Player *o = &m->players[j];
        if (o->team == p->team || !active(o) || o->role == ROLE_GOALKEEPER) continue;
        float d = dist2d(o->x, o->z, p->x, p->z);
        if (d < 2.2f) pr += (2.2f - d) / 2.2f;
    }
    return clampf(pr, 0.0f, 1.0f);
}

/* Tir vise (§6.2). aim_z : visee laterale de -1 (poteau cote -z) a +1, ou > 1.5 = visee automatique.
 * charge 0..1 : puissance (et hauteur). mode : 0 frappe normale, 1 tir place enroule, 2 pique. */
static void shoot_aimed(Match *m, int pi, float aim_z, float charge, int mode)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(p->team);
    float gx = s * m->hl;
    float ghw = m->goal_hw, gh = m->goal_h;
    if (aim_z > 1.5f) {
        /* visee automatique : du cote oppose au gardien, sinon le poteau le plus loin */
        int k = keeper_of(m, 1 - p->team);
        float kz = k >= 0 ? m->players[k].z : 0.0f;
        aim_z = kz > 0.15f ? -0.75f : kz < -0.15f ? 0.75f : (p->z > 0.0f ? -0.7f : 0.7f);
    }
    float tz = clampf(aim_z, -1.0f, 1.0f) * (ghw - 0.28f);
    float dx = gx - b->x, dz = tz - b->z;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist < 0.5f) dist = 0.5f;

    float acc = A(p, ATTR_ACCURACY), pow_a = A(p, ATTR_POWER);
    float spd = sqrtf(p->vx * p->vx + p->vz * p->vz);
    float err = (1.0f - acc) * 0.085f + 0.015f;
    err *= 1.0f + 0.9f * pressure_on(m, pi) + 0.35f * fmaxf(0.0f, spd - 6.0f) / 3.0f;
    if ((p->data.foot == 1) != (aim_z * s > 0.0f) && rnd(m) < 0.3f) err *= 1.35f;   /* mauvais pied */
    err *= 0.7f + 0.6f * charge * charge;                                            /* frappe en force */
    if (!m->has_keeper) err *= 0.75f;   /* petit but : frappe a ras de terre, plus facile a cadrer */

    float power, height;
    if (mode == 2) {                    /* pique : leve par-dessus le gardien, retombe sous la barre */
        power = clampf(dist * 0.75f + 4.5f, 8.0f, 13.5f);
        height = gh * 0.72f;
        err *= 0.8f;
    } else if (mode == 1) {             /* tir place : enroule, moins fort, plus precis */
        power = (15.0f + 5.0f * pow_a) * (0.8f + 0.2f * charge);
        height = gh * (0.25f + 0.35f * charge);
        err *= 0.55f;
    } else {
        power = (17.0f + 8.0f * pow_a) * (0.62f + 0.48f * charge);
        height = gh * (0.12f + 0.75f * charge * charge);   /* jauge pleine : risque au-dessus */
    }
    if (!m->has_keeper) height = fminf(height, gh * 0.6f);
    float ux = dx / dist, uz = dz / dist;
    rotate(&ux, &uz, (rnd(m) * 2.0f - 1.0f) * err);
    float t = dist / power;
    float vy = (height + (rnd(m) - 0.5f) * err * 6.0f * gh - b->y) / t + 0.5f * GRAVITY * t;
    if (mode != 2) vy = clampf(vy, 0.0f, 9.0f);
    if (mode == 1) {
        /* part vers l'exterieur puis revient vers le cadre */
        float side = tz * s >= 0.0f ? 1.0f : -1.0f;
        if (fabsf(tz) < 0.3f) side = p->z > 0.0f ? -1.0f : 1.0f;
        float ang = 0.13f * side * s;
        rotate(&ux, &uz, -ang);
        kick(m, pi, ux, uz, power, vy);
        b->curl = 2.0f * ang * power / dist;
    } else {
        kick(m, pi, ux, uz, power, vy);
        if (charge > 0.9f && mode == 0) b->curl = (rnd(m) - 0.5f) * 0.25f;     /* ballon flottant */
    }
    p->kick_type = mode == 2 ? KICK_CHIP : KICK_FOOT;
    m->shot_live = 1;
    PlayerStats *st = stats_of(m, pi);
    st->shots++;
    if (fabsf(tz + uz * 0.0f) < ghw && err < 0.08f) st->shots_on++;
    m->events |= EV_CHANCE;
    highlight(m, mode == 2 ? HL_CHIP : HL_SHOT, pi);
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
        if (i == pi || q->team != p->team || q->role == ROLE_GOALKEEPER || !active(q)) continue;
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
            if (q->run_timer > 0.0f) score += 2.5f;              /* appel en profondeur */
            if (i == m->give_go_from && m->give_go_timer > 0.0f) score += 6.0f;
        }
        for (int j = 0; j < m->num_players; j++) {
            Player *o = &m->players[j];
            if (o->team == p->team || !active(o)) continue;
            if (dist2d(o->x, o->z, q->x, q->z) < 1.5f) score -= 4.0f;
            /* adversaire sur la trajectoire de la passe */
            float ox = o->x - p->x, oz = o->z - p->z;
            float along = (ox * dx + oz * dz) / d;
            if (along > 0.5f && along < d - 0.5f) {
                float lat = fabsf(ox * dz - oz * dx) / d;
                if (lat < 0.9f) score -= 3.0f;
            }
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
        if (o->team == p->team || !active(o)) continue;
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

/* Gestes techniques (§6.3). Le type se choisit avec le stick, relativement a la course du joueur :
 * sans direction = feinte de frappe, devant = acceleration (ou sombrero avec R), sur le cote = passement
 * de jambes, en arriere = roulette ; face a un defenseur tout proche, vers l'avant = petit pont.
 * La reussite depend de la Technique et de l'endurance ; seuls les defenseurs face au geste sont
 * desequilibres. */
static int skill_kind(Match *m, int pi, float dx, float dz, int modifier)
{
    Player *p = &m->players[pi];
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.2f) return SKILL_FAKE;
    float fx = sinf(p->face), fz = cosf(p->face);
    float dot = (dx * fx + dz * fz) / l;
    if (dot < -0.5f) return SKILL_ROULETTE;
    if (dot < 0.5f) return SKILL_STEPOVER;
    if (modifier) return SKILL_FLICK;
    float od;
    int o = nearest_opponent(m, pi, &od);
    if (o >= 0 && od < 1.4f) {
        Player *q = &m->players[o];
        float ax = (q->x - p->x) / od, az = (q->z - p->z) / od;
        if (ax * fx + az * fz > 0.6f) return SKILL_NUTMEG;
    }
    return SKILL_KNOCK;
}

static void do_skill_type(Match *m, int pi, float dx, float dz, int type)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float fx = sinf(p->face), fz = cosf(p->face);
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.1f) { dx = fx; dz = fz; l = 1.0f; }
    dx /= l; dz /= l;
    static const float difficulty[SKILL_COUNT] = { 0.15f, 0.1f, 0.05f, 0.0f, 0.3f, 0.35f };
    float success = 0.45f + 0.25f * p->stamina + 0.45f * A(p, ATTR_TECHNIQUE) - difficulty[type];
    p->skill_cooldown = 1.0f;
    p->stamina = fmaxf(0.0f, p->stamina - (type == SKILL_FAKE ? 0.06f : 0.14f));
    if (rnd(m) > success) {
        /* rate : touche trop longue, le ballon s'echappe */
        kick(m, pi, dx + (rnd(m) - 0.5f), dz + (rnd(m) - 0.5f), 4.5f, 0.2f);
        p->kick_cooldown = 0.5f;
        p->kick_anim = 0.0f;
        return;
    }
    p->skill_type = type;
    p->skill_timer = 0.3f;
    float sx = dx, sz = dz, speed = SKILL_SPEED;
    switch (type) {
    case SKILL_FAKE:      sx = fx; sz = fz; speed = 0.5f; p->skill_timer = 0.35f; p->kick_anim = KICK_ANIM * 0.6f; break;
    case SKILL_ROULETTE:  speed = SKILL_SPEED * 0.6f; p->skill_timer = 0.4f; p->face = atan2f(dx, dz); break;
    case SKILL_STEPOVER:  speed = SKILL_SPEED; p->face = atan2f(dx * 0.6f + fx * 0.4f, dz * 0.6f + fz * 0.4f); break;
    case SKILL_KNOCK:
        /* pousse le ballon loin devant et sprinte */
        kick(m, pi, dx, dz, 9.0f, 0.1f);
        p->kick_cooldown = 0.25f;
        p->kick_anim = 0.0f;
        speed = PLAYER_SPRINT * 1.05f;
        p->face = atan2f(dx, dz);
        break;
    case SKILL_FLICK:
        /* sombrero : ballon leve au-dessus du defenseur, on le recupere derriere */
        kick(m, pi, dx, dz, 4.5f, 6.0f);
        p->kick_cooldown = 0.2f;
        p->kick_anim = 0.0f;
        speed = 6.0f;
        break;
    case SKILL_NUTMEG:
        kick(m, pi, dx, dz, 6.5f, 0.0f);
        p->kick_cooldown = 0.2f;
        p->kick_anim = 0.0f;
        speed = 7.0f;
        break;
    }
    p->skill_dx = sx * speed / SKILL_SPEED;
    p->skill_dz = sz * speed / SKILL_SPEED;
    p->vx = sx * speed;
    p->vz = sz * speed;
    (void)b;
    /* defenseurs face au geste : desequilibres (le petit pont et le sombrero passent le plus proche) */
    int beaten = 0;
    for (int j = 0; j < m->num_players; j++) {
        Player *o = &m->players[j];
        if (o->team == p->team || o->role == ROLE_GOALKEEPER || !active(o)) continue;
        float d = dist2d(o->x, o->z, p->x, p->z);
        if (d > 2.0f) continue;
        float ox = (o->x - p->x) / (d + 0.01f), oz = (o->z - p->z) / (d + 0.01f);
        if (ox * fx + oz * fz < 0.2f) continue;            /* derriere ou sur le cote : pas concerne */
        float fool = (type == SKILL_FAKE ? 0.75f : 0.9f) - 0.55f * A(o, ATTR_BALANCE) + 0.3f * A(p, ATTR_TECHNIQUE);
        if (rnd(m) < fool) {
            o->kick_cooldown = fmaxf(o->kick_cooldown, type == SKILL_FAKE ? 0.45f : 0.65f);
            o->tackle_timer = 0.0f;
            o->stumble_timer = fmaxf(o->stumble_timer, type == SKILL_NUTMEG || type == SKILL_FLICK ? 0.5f : 0.3f);
            o->stumble_dir = -1.0f;
            o->vx *= 0.2f;
            o->vz *= 0.2f;
            beaten++;
        }
    }
    m->events |= EV_SKILL;
    m->ev_x = p->x;
    if (beaten || type == SKILL_ROULETTE) highlight(m, HL_SKILL_STEPOVER + type, pi);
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
        if (p->team != team || !active(p)) continue;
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
        if (p->team != team || p->role == ROLE_GOALKEEPER || !active(p)) continue;
        int v = p->data.attr[ATTR_SHOT] + p->data.attr[ATTR_ACCURACY];
        if (v > bv) { bv = v; best = i; }
    }
    return best;
}

static int keeper_of(const Match *m, int team)
{
    return m->has_keeper ? team * m->team_size : -1;
}

/* Mur : 2 ou 3 defenseurs a 3,5 m du ballon, sur la ligne ballon-but, si le coup franc est a portee de tir. */
static void setup_wall(Match *m, int team, float x, float z)
{
    int def = 1 - team;
    float gx = attack_dir(team) * m->hl;
    float dx = gx - x, dz = -z, d = sqrtf(dx * dx + dz * dz);
    float range = (m->has_keeper ? 17.0f : 12.0f) * fmaxf(0.6f, field_scale(m));
    m->wall_n = 0;
    if (d > range || d < 4.5f) return;
    dx /= d; dz /= d;
    int field = 0;
    for (int i = 0; i < m->num_players; i++)
        if (m->players[i].team == def && m->players[i].role == ROLE_FIELD && active(&m->players[i])) field++;
    int n = d < range * 0.6f ? 3 : 2;
    if (n > field - 1) n = field - 1;   /* au moins un defenseur reste libre */
    if (n <= 0) return;
    float wd = fminf(3.5f, d * 0.45f);
    float cx = x + dx * wd, cz = z + dz * wd;
    for (int k = 0; k < n; k++) {
        float off = ((float)k - (float)(n - 1) * 0.5f) * 0.55f;
        float wx = cx - dz * off, wz = cz + dx * off;
        int best = -1;
        float bd = 1e9f;
        for (int i = 0; i < m->num_players; i++) {
            Player *p = &m->players[i];
            if (p->team != def || p->role != ROLE_FIELD || !active(p)) continue;
            int used = 0;
            for (int j = 0; j < m->wall_n; j++) used |= m->wall[j] == i;
            if (used) continue;
            float dd = dist2d(p->x, p->z, wx, wz);
            if (dd < bd) { bd = dd; best = i; }
        }
        if (best < 0) break;
        m->wall[m->wall_n] = best;
        m->wall_x[m->wall_n] = wx;
        m->wall_z[m->wall_n] = clampf(wz, -m->hw + 0.4f, m->hw - 0.4f);
        m->wall_n++;
    }
}

static void start_restart(Match *m, RestartType type, int team, float x, float z, int taker)
{
    /* seance de tirs au but : un ballon sorti apres le tir compte comme un tir manque */
    if (m->so_live && type != RESTART_PENALTY) { so_result(m, 0); return; }
    m->setpiece = 0;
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
    m->wall_n = 0;
    if (type == RESTART_FREEKICK) setup_wall(m, team, x, z);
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

/* Faute : coup franc ou penalty ; carton selon la gravite (0 legere, 1 imprudente, 2 dangereuse).
 * Rouge = exclusion temporaire, comme au football de rue. */
static void commit_foul_sev(Match *m, int tackler, int victim, int severity)
{
    Player *v = &m->players[victim];
    Player *t = &m->players[tackler];
    int defending = t->team;
    stats_of(m, tackler)->fouls++;
    m->events |= EV_FOUL;
    int card = 0;   /* 1 jaune, 2 rouge */
    if (severity >= 2) card = rnd(m) < 0.22f ? 2 : 1;
    else if (severity == 1 && rnd(m) < 0.45f) card = 1;
    if (card == 1 && t->yellow >= 1) card = 2;
    if (card) {
        stats_of(m, tackler)->cards++;
        m->last_card_player = tackler;
        m->last_card_red = card == 2;
        m->events |= EV_CARD;
        highlight(m, card == 2 ? HL_RED : HL_YELLOW, tackler);
        if (card == 1) t->yellow++;
        else {
            t->sinbin_timer = t->yellow >= 1 ? SINBIN_2YELLOW : SINBIN_RED;
            t->yellow = 0;
            t->tackle_timer = 0.0f;
            if (tackler == m->human && !m->lock_human) {
                int c = -1;
                float bd = 1e9f;
                for (int i = 0; i < m->num_players; i++) {
                    Player *q = &m->players[i];
                    if (i == tackler || q->team != t->team || q->role != ROLE_FIELD || !active(q)) continue;
                    float d = dist2d(q->x, q->z, v->x, v->z);
                    if (d < bd) { bd = d; c = i; }
                }
                if (c >= 0) { m->human = c; m->switch_flash = 0.0f; }
            }
        }
    }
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
        if (m->restart_type == RESTART_THROWIN) { *tx = bx; *tz = bz; }   /* touche : sur la ligne */
        return;
    }
    for (int k = 0; k < m->wall_n; k++)
        if (m->wall[k] == i) { *tx = m->wall_x[k]; *tz = m->wall_z[k]; return; }
    if (p->role == ROLE_GOALKEEPER) { *tx = p->home_x; *tz = 0.0f; return; }
    if (m->so_live) {
        /* tirs au but : les autres joueurs attendent dans le rond central */
        float a = (float)i * 0.785f + (p->team ? 0.39f : 0.0f);
        *tx = cosf(a) * 2.4f;
        *tz = sinf(a) * 2.4f;
        return;
    }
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
        Player *p = &m->players[i];
        if (!active(p)) { sinbin_spot(m, p); continue; }
        restart_target(m, i, &tx, &tz);
        p->x = tx; p->z = tz;
        clamp_player(m, p);
        p->vx = p->vz = 0.0f;
        p->stumble_timer = 0.0f;
        p->tackle_timer = 0.0f;
        p->kick_cooldown = 0.0f;
        p->kick_anim = p->dive_timer = 0.0f;
    }
    m->state = STATE_PLAYING;
    m->protect_timer = 0.0f;
    int t = m->restart_taker;
    if (t < 0) return;
    Player *p = &m->players[t];
    p->face = atan2f(b->x - p->x, b->z - p->z);
    if (m->restart_type == RESTART_THROWIN) p->face = atan2f(0.3f * attack_dir(p->team), -signf(b->z));
    begin_setpiece(m);
}

static void ai_shoot(Match *m, int pi)
{
    Player *p = &m->players[pi];
    int k = keeper_of(m, 1 - p->team);
    float aim;
    if (k >= 0) {
        /* vise le cote oppose au gardien, plus ou moins pres du poteau selon la precision */
        float kz = m->players[k].z / (m->goal_hw + 0.01f);
        float side = kz > 0.1f ? -1.0f : kz < -0.1f ? 1.0f : (rnd(m) < 0.5f ? -1.0f : 1.0f);
        aim = side * (0.72f + 0.28f * rnd(m));
    } else {
        aim = (rnd(m) * 2.0f - 1.0f) * 0.8f;
    }
    float s = attack_dir(p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    int mode = 0;
    float charge = 0.55f + 0.35f * rnd(m);
    /* gardien avance face a un tireur proche : pique ; position excentree : tir place */
    if (k >= 0 && dg < 10.0f && fabsf(m->players[k].x - s * m->hl) > 0.9f && rnd(m) < 0.3f * A(p, ATTR_TECHNIQUE)) mode = 2;
    else if (rnd(m) < 0.3f + 0.3f * A(p, ATTR_TECHNIQUE)) mode = 1;
    /* la difficulte degrade la visee */
    aim *= clampf(0.6f + 0.4f * skill(m, p->team), 0.4f, 1.0f);
    shoot_aimed(m, pi, aim, charge, mode);
}

static void ai_on_ball(Match *m, int pi)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    float shoot_range = (m->has_keeper ? 13.0f : 9.0f) * fmaxf(0.6f, field_scale(m));
    if (pers_of(p) == PERS_FINISHER) shoot_range *= 1.25f;
    if (style_of(m, p->team) == STYLE_DIRECT) shoot_range *= 1.15f;
    if (style_of(m, p->team) == STYLE_POSSESSION) shoot_range *= 0.9f;
    float od;
    int o = nearest_opponent(m, pi, &od);
    int pressured = od < 2.0f;

    /* une-deux : remise immediate dans la course du joueur qui a fait l'appel */
    if (m->give_go_timer > 0.0f && m->give_go_from >= 0 && m->give_go_from != pi &&
        m->players[m->give_go_from].team == p->team && p->kick_cooldown <= 0.0f) {
        Player *q = &m->players[m->give_go_from];
        float lead = 0.6f;
        pass_to_point(m, pi, m->give_go_from, q->x + q->vx * lead, q->z + q->vz * lead, 0.3f);
        m->give_go_timer = 0.0f;
        return;
    }

    /* tir : angle ouvert et pas de defenseur sur la trajectoire, ou tres pres du but */
    if (dg < shoot_range && fabsf(p->z) < m->hw * 0.65f) {
        int blocked = 0;
        float gx = s * m->hl - p->x, gz = -p->z, gl = sqrtf(gx * gx + gz * gz) + 0.01f;
        for (int j = 0; j < m->num_players; j++) {
            Player *q = &m->players[j];
            if (q->team == p->team || !active(q) || q->role == ROLE_GOALKEEPER) continue;
            float ox = q->x - p->x, oz = q->z - p->z;
            float along = (ox * gx + oz * gz) / gl;
            if (along > 0.3f && along < gl && fabsf(ox * gz - oz * gx) / gl < 0.7f) blocked = 1;
        }
        /* de pres : on frappe ; de loin : seulement si l'angle est ouvert (environ deux fois par seconde) */
        float urge = dg < shoot_range * 0.45f ? (blocked ? 0.15f : 1.0f) : blocked ? 0.006f : 0.035f;
        if (pressured) urge *= 1.6f;
        if (rnd(m) < urge) {
            ai_shoot(m, pi);
            return;
        }
    }
    float skill_rate = 0.025f * (pers_of(p) == PERS_DRIBBLER ? 2.5f : 1.0f) * (0.5f + A(p, ATTR_TECHNIQUE));
    if (o >= 0 && od < 1.6f && p->skill_cooldown <= 0.0f && p->stamina > 0.35f &&
        rnd(m) < skill_rate * skill(m, p->team)) {
        Player *q = &m->players[o];
        float ax = s - (q->x - p->x) / od * 0.8f, az = -(q->z - p->z) / od * 0.8f;
        int type = skill_kind(m, pi, ax, az, rnd(m) < 0.15f);
        if (rnd(m) < 0.3f) type = (int)(rnd(m) * SKILL_COUNT) % SKILL_COUNT;
        do_skill_type(m, pi, ax, az, type);
        return;
    }
    /* passe en profondeur vers un coequipier lance dans le dos de la defense */
    for (int j = 0; j < m->num_players; j++) {
        Player *q = &m->players[j];
        if (q->team != p->team || j == pi || q->run_timer <= 0.0f || !active(q)) continue;
        if ((q->x - p->x) * s < 1.0f) continue;
        if (rnd(m) < 0.08f * pass_rate_factor(m, p)) {
            float tx = clampf(q->run_x, -m->hl + 1.0f, m->hl - 1.0f), tz = q->run_z;
            pass_to_point(m, pi, j, (tx + q->x) * 0.5f + q->vx * 0.5f, (tz + q->z) * 0.5f + q->vz * 0.5f, 0.3f);
            return;
        }
    }
    /* centre depuis le couloir */
    if (fabsf(p->z) > m->hw * 0.55f && p->x * s > m->hl * 0.55f && rnd(m) < 0.04f && try_cross(m, pi)) return;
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
            /* passe et va : appel apres la passe */
            if (gain > 0.0f && rnd(m) < 0.3f) {
                m->give_go_from = pi;
                m->give_go_timer = 1.8f;
                p->run_timer = 1.8f;
                p->run_x = clampf(p->x + s * 5.0f, -m->hl + 1.5f, m->hl - 1.5f);
                p->run_z = clampf(p->z * 0.7f, -m->hw + 1.0f, m->hw - 1.0f);
            }
            return;
        }
    }
    (void)b;
    dribble(m, pi);
}

static int last_defender(Match *m, int team)
{
    int best = -1;
    float bx = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *q = &m->players[i];
        if (q->team != team || q->role == ROLE_GOALKEEPER || i == m->human || !active(q)) continue;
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

static void ai_field_target_raw(Match *m, int pi, float *tx, float *tz, float *speed)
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
        if (q->team != p->team || q->role == ROLE_GOALKEEPER || i == m->human || !active(q)) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < d1) { d2 = d1; second = first; d1 = d; first = i; }
        else if (d < d2) { d2 = d; second = i; }
    }
    int team_has_ball = b->controller >= 0 && m->players[b->controller].team == p->team;
    int defending = b->last_team != p->team;
    int chaser = pi == first;
    if (st == STYLE_PRESSING && pi == second && defending) chaser = 1;
    if (pers_of(p) == PERS_AGGRESSIVE && defending && dist2d(p->x, p->z, b->x, b->z) < 4.0f) chaser = 1;

    if (pi == press_mate) chaser = 1;
    /* appel en profondeur (une-deux, course demandee) */
    if (p->run_timer > 0.0f && team_has_ball && pi != b->controller) {
        *tx = p->run_x; *tz = p->run_z;
        *speed = run_speed(m, p, AI_SPEED * 1.25f);
        return;
    }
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
    /* attaquant : appel dans le dos de la defense quand le porteur leve la tete */
    if (team_has_ball && forward && p->run_timer <= 0.0f && rnd(m) < 0.25f * m->frame_dt * (pers_of(p) == PERS_FAST ? 2.0f : 1.0f)) {
        Player *c = &m->players[b->controller];
        if ((c->x - p->x) * s < 2.0f && p->x * s < m->hl - 4.0f) {
            p->run_timer = 1.6f;
            p->run_x = clampf(p->x + s * (5.0f + 3.0f * rnd(m)), -m->hl + 2.0f, m->hl - 2.0f);
            p->run_z = clampf(p->z * 0.6f + (rnd(m) - 0.5f) * 4.0f, -m->hw + 1.0f, m->hw - 1.0f);
        }
    }
    /* defense : marquage de l'attaquant adverse le plus proche de sa zone, cote but */
    if (defending && !team_has_ball && st != STYLE_PRESSING) {
        int mk = -1;
        float md = 6.0f * fmaxf(0.8f, k);
        float hx = p->home_x * 0.8f + b->x * 0.4f, hz = p->home_z;
        for (int j = 0; j < m->num_players; j++) {
            Player *o = &m->players[j];
            if (o->team == p->team || !active(o) || o->role == ROLE_GOALKEEPER || j == b->controller) continue;
            float d = dist2d(o->x, o->z, hx, hz);
            if (d < md) { md = d; mk = j; }
        }
        if (mk >= 0) {
            Player *o = &m->players[mk];
            float own_x = -s * m->hl;
            float gx = own_x - o->x, gz = -o->z, gl = sqrtf(gx * gx + gz * gz) + 0.01f;
            *tx = clampf(o->x + gx / gl * 1.2f + (b->x - o->x) * 0.08f, -m->hl + 1.5f, m->hl - 1.5f);
            *tz = clampf(o->z + gz / gl * 1.2f + (b->z - o->z) * 0.08f, -m->hw + 1.0f, m->hw - 1.0f);
            *speed = run_speed(m, p, AI_SPEED * 0.95f);
            return;
        }
    }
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

/* Le gardien adverse a le ballon en main : on s'ecarte d'au moins 5 m pour le laisser relancer. */
static void ai_field_target(Match *m, int pi, float *tx, float *tz, float *speed)
{
    ai_field_target_raw(m, pi, tx, tz, speed);
    Ball *b = &m->ball;
    Player *p = &m->players[pi];
    if (b->held_by < 0 || m->players[b->held_by].team == p->team) return;
    Player *k = &m->players[b->held_by];
    float dx = *tx - k->x, dz = *tz - k->z, d = sqrtf(dx * dx + dz * dz);
    const float keep = 5.5f;
    if (d < keep) {
        if (d < 0.1f) { dx = attack_dir(k->team); dz = 0.0f; d = 1.0f; }
        *tx = clampf(k->x + dx / d * keep, -m->hl + 1.0f, m->hl - 1.0f);
        *tz = clampf(k->z + dz / d * keep, -m->hw + 1.0f, m->hw - 1.0f);
    }
}

/* Prise de balle par le gardien. */
static void keeper_catch(Match *m, int pi, float hold, int was_shot)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (was_shot && spd >= 6.0f) {
        stats_of(m, pi)->saves++;
        m->events |= EV_SAVE;
        m->last_save_keeper = pi;
        highlight(m, HL_SAVE, pi);
    }
    b->held_by = pi;
    b->hold_timer = hold;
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
    float s = attack_dir(p->team);            /* sens qui eloigne du but */
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    int was_shot = m->shot_live && b->last_team != p->team;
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
static void keeper_start_dive(Match *m, int pi, float zc, float yc, float t)
{
    Player *p = &m->players[pi];
    float dz = zc - p->z;
    p->dive_timer = DIVE_TIME;
    p->dive_dir = dz > 0.0f ? 1.0f : -1.0f;
    float need = fabsf(dz) - 0.55f;
    float tt = fmaxf(0.12f, fminf(t, DIVE_LAND) - DIVE_PUSH * 0.5f);
    p->dive_speed = clampf(need / tt, 1.5f, 2.6f + 2.0f * A(p, ATTR_ACCEL));
    p->dive_height = clampf((yc - 0.35f) / 1.5f, 0.0f, 1.0f);
    p->face = attack_dir(p->team) > 0.0f ? 1.5708f : -1.5708f;
    p->vx = 0.0f;
    p->keeper_action = GK_NONE;
}

/* Gardien (§6.4) : se place sur la bissectrice de l'angle de tir et avance quand le ballon approche,
 * recule sur les ballons aeriens, sort dans les pieds sur un face-a-face, capte les centres, plonge
 * avec une trajectoire recalculee a chaque image. */
static void keeper_update(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(p->team);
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
        if (!covered && cd < 8.0f * fmaxf(0.8f, k) && fabsf(c->z) < m->goal_hw + 3.0f &&
            in_penalty_zone(m, p->team, c->x, c->z)) {
            *tx = b->x; *tz = b->z;
            *speed = run_speed(m, p, PLAYER_SPRINT * 1.05f);
            float d = dist2d(p->x, p->z, b->x, b->z);
            if (d < 1.25f && p->kick_cooldown <= 0.0f) {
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
                keeper_catch(m, pi, 1.6f, 0);    /* passe en retrait / ballon libre : prise facile */
                return;
            }
            keeper_touch(m, pi, keeper_handling(m, p), 1.6f);
        }
    }
}

/* Plongeon en cours : appel, envol lateral, reception, relevement ; parade ou prise du ballon. */
/* Plongeon en cours : appel, envol lateral, reception, relevement ; prise, parade ou claquette. */
static void keeper_dive(Match *m, int pi, float dt)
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
    if (b->held_by < 0 && p->kick_cooldown > 0.0f && b->vx * attack_dir(p->team) > 0.0f)
        b->vz = fabsf(b->vz) * p->dive_dir;         /* parade dans le sens du plongeon */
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
        if (q->team != team || q->role == ROLE_GOALKEEPER || i == m->human || !active(q)) continue;
        float s = dist2d(q->x, q->z, bx, bz);
        /* deja en course vers le ballon : avantage */
        float dx = bx - q->x, dz = bz - q->z, d = sqrtf(dx * dx + dz * dz) + 0.01f;
        s -= 0.25f * (q->vx * dx + q->vz * dz) / d;
        if (defending && fabsf(q->x - own_x) < fabsf(bx - own_x)) s -= 1.5f;
        if (s < best_s) { best_s = s; best = i; }
    }
    return best;
}

/* L + stick : le coequipier situe dans la direction indiquee (le plus proche dans un cone de 50 degres). */
static int directional_candidate(const Match *m, float dx, float dz)
{
    const Player *h = &m->players[m->human];
    float l = sqrtf(dx * dx + dz * dz);
    dx /= l; dz /= l;
    int best = -1;
    float bs = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        const Player *q = &m->players[i];
        if (q->team != h->team || q->role == ROLE_GOALKEEPER || i == m->human || !active(q)) continue;
        float ox = q->x - h->x, oz = q->z - h->z, d = sqrtf(ox * ox + oz * oz) + 0.01f;
        float c = (ox * dx + oz * dz) / d;
        if (c < 0.64f) continue;
        float sc = d * (2.0f - c);
        if (sc < bs) { bs = sc; best = i; }
    }
    return best;
}

static void auto_switch(Match *m, const InputState *in, float dt)
{
    m->switch_flash += dt;
    if (m->switch_cooldown > 0.0f) m->switch_cooldown -= dt;
    if (m->human < 0 || m->lock_human || !in) return;
    if (m->setpiece && m->human == m->restart_taker) return;   /* le tireur garde la main */
    if (m->so_live) return;
    Ball *b = &m->ball;
    int team = m->players[m->human].team;
    if (!active(&m->players[m->human])) { set_human(m, match_switch_candidate(m)); return; }
    if (in->switch_player && b->controller != m->human) {
        int c = -1;
        if (in->move_x * in->move_x + in->move_z * in->move_z > 0.25f) c = directional_candidate(m, in->move_x, in->move_z);
        if (c < 0) c = match_switch_candidate(m);
        set_human(m, c);
        m->switch_cooldown = 1.0f;
        return;
    }
    /* une-deux en cours : on garde le joueur qui fait l'appel */
    int give_go = m->give_go_timer > 0.0f && m->give_go_from == m->human;
    if (m->switch_mode >= SWITCH_SEMI && !give_go && b->controller >= 0 && b->controller != m->human &&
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
        /* le joueur court deja vers le ballon : on ne lui vole pas le controle */
        int chasing = 0;
        if (!idle && dh > 0.1f) {
            float ux = (b->x - h->x) / dh, uz = (b->z - h->z) / dh;
            float l = sqrtf(in->move_x * in->move_x + in->move_z * in->move_z);
            chasing = (in->move_x * ux + in->move_z * uz) / l > 0.7f;
        }
        if (dq < dh - (idle ? 1.5f : chasing ? 6.0f : 3.5f)) { set_human(m, c); m->switch_cooldown = 1.2f; }
    }
}

/* ---------- mise a jour ---------- */

static void score_goal(Match *m, int scorer_team)
{
    Ball *b = &m->ball;
    if (m->so_live) {
        /* tir au but reussi : courte celebration, pas de but au score */
        m->last_scorer_team = scorer_team;
        m->scorer = m->restart_taker;
        m->celebration = (int)(rnd(m) * 3.0f);
        m->state = STATE_GOAL;
        m->state_timer = 1.6f;
        m->events |= EV_GOAL;
        m->ev_x = b->x;
        b->vx = b->vz = 0.0f;
        return;
    }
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

/* Poteaux et barre transversale : rebond sur des cylindres de 6 cm de rayon. */
static int goal_frame_collision(Match *m)
{
    Ball *b = &m->ball;
    if (m->post_hit > 0) return 0;
    float sx = b->x > 0.0f ? 1.0f : -1.0f;
    float gx = sx * m->hl;
    if (fabsf(b->x - gx) > 0.5f) return 0;
    const float rr = BALL_RADIUS + 0.06f;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f, pen = 0.0f;
    int hit = 0;
    /* poteaux verticaux */
    for (int side = -1; side <= 1; side += 2) {
        float pz = side * m->goal_hw;
        float dx = b->x - gx, dz = b->z - pz;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < rr && b->y < m->goal_h + 0.06f && d > 0.0001f) {
            nx = dx / d; nz = dz / d; ny = 0.0f; pen = rr - d; hit = 1;
        }
    }
    /* barre */
    if (!hit && fabsf(b->z) < m->goal_hw) {
        float dx = b->x - gx, dy = b->y - m->goal_h;
        float d = sqrtf(dx * dx + dy * dy);
        if (d < rr && d > 0.0001f) { nx = dx / d; ny = dy / d; nz = 0.0f; pen = rr - d; hit = 1; }
    }
    if (!hit) return 0;
    float vn = b->vx * nx + b->vy * ny + b->vz * nz;
    if (vn >= 0.0f) return 0;                        /* deja en train de s'eloigner */
    float e = 1.0f + 0.65f;                          /* coefficient de restitution 0,65 */
    b->vx -= e * vn * nx;
    b->vy -= e * vn * ny;
    b->vz -= e * vn * nz;
    b->x += nx * pen; b->y += ny * pen; b->z += nz * pen;
    b->curl = 0.0f;
    m->post_hit = 6;
    m->events |= EV_POST | EV_CHANCE;
    m->ev_power = fminf(1.0f, -vn / 15.0f);
    m->ev_x = b->x;
    if (m->shot_live) highlight(m, HL_POST, b->last_kicker);
    m->shot_live = 0;
    return 0;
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

    /* effet : la trajectoire s'incurve (tir enroule), puis l'effet s'eteint au sol */
    if (b->curl != 0.0f) {
        rotate(&b->vx, &b->vz, b->curl * dt);
        if (b->y <= BALL_RADIUS + 0.01f) b->curl *= 1.0f - 3.0f * dt;
        if (b->vx * b->vx + b->vz * b->vz < 9.0f) b->curl = 0.0f;
    }
    b->vy -= GRAVITY * dt;
    float prev_x = b->x;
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

    if (m->post_hit > 0) m->post_hit--;
    if (goal_frame_collision(m)) return;
    /* tir qui passe a cote ou au-dessus */
    if (m->shot_live && fabsf(b->x) > hl - 0.3f && fabsf(prev_x) <= hl - 0.3f) {
        int over = fabsf(b->z) < m->goal_hw && b->y >= m->goal_h;
        int wide = fabsf(b->z) >= m->goal_hw;
        if (over || wide) {
            highlight(m, over ? HL_OVER : HL_WIDE, b->last_kicker);
            m->shot_live = 0;
            m->events |= EV_CHANCE;
        }
    }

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

/* kind 0 : tacle debout (court, on reste sur ses appuis) ; 1 : tacle glisse (long, au sol). */
static void start_tackle(Player *p, float speed, int kind)
{
    p->tackle_kind = kind;
    p->tackle_timer = kind ? 0.45f : 0.3f;
    if (!kind) speed *= 0.6f;
    p->vx = sinf(p->face) * speed;
    p->vz = cosf(p->face) * speed;
}

/* Ballon aerien : tete (de 1,35 a 2,4 m) ou controle de la poitrine (de 0,8 a 1,35 m).
 * Le joueur le mieux place (Equilibre pour les duels) prend le ballon. */
static void aerial_duel(Match *m)
{
    Ball *b = &m->ball;
    if (b->y < 0.8f || b->y > 2.4f) return;
    int best = -1;
    float bs = -1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (p->kick_cooldown > 0.0f || p->role == ROLE_GOALKEEPER || !active(p) || p->stumble_timer > 0.0f ||
            p->tackle_timer > 0.0f || p->dive_timer > 0.0f) continue;
        if (m->protect_timer > 0.0f && p->team != m->restart_team) continue;
        if (m->so_live) continue;
        float d = dist2d(p->x, p->z, b->x, b->z);
        float reach = b->y > 1.35f ? 0.75f + 0.25f * A(p, ATTR_BALANCE) : 0.6f;
        if (d > reach) continue;
        float sc = -d + 0.6f * A(p, ATTR_BALANCE) + 0.4f * rnd(m);
        if (sc > bs) { bs = sc; best = i; }
    }
    if (best < 0) return;
    Player *p = &m->players[best];
    float s = attack_dir(p->team);
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (b->y <= 1.35f && spd < 13.0f + 5.0f * A(p, ATTR_CONTROL)) {
        /* amorti de la poitrine : le ballon retombe au pied */
        b->vx = p->vx * 0.8f + sinf(p->face) * 1.0f;
        b->vz = p->vz * 0.8f + cosf(p->face) * 1.0f;
        b->vy = -1.0f;
        b->curl = 0.0f;
        b->last_team = p->team;
        b->receiver = -1;
        b->last_was_pass = 0;
        m->events |= EV_TOUCH;
        m->ev_x = b->x;
        return;
    }
    if (b->y <= 1.35f) return;
    /* tete : vers le but en zone de frappe, sinon degagement loin de son but */
    float gx = s * m->hl;
    float dg = dist2d(p->x, p->z, gx, 0.0f);
    int goal_side = b->last_team == p->team || b->last_was_pass || dg < 9.0f;
    if (dg < 9.0f * fmaxf(0.8f, field_scale(m)) && (p->x * s) > 0.0f && goal_side) {
        float tz = (rnd(m) * 2.0f - 1.0f) * (m->goal_hw - 0.3f);
        float dx = gx - p->x, dz = tz - p->z;
        rotate(&dx, &dz, (rnd(m) - 0.5f) * 0.3f * (1.3f - A(p, ATTR_ACCURACY)));
        float power = 10.0f + 5.0f * A(p, ATTR_SHOT) + 0.25f * spd;
        float dist = sqrtf(dx * dx + dz * dz);
        float t = dist / power;
        float vy = (m->goal_h * (0.15f + 0.5f * rnd(m)) - b->y) / t + 0.5f * GRAVITY * t;
        kick(m, best, dx, dz, power, clampf(vy, -4.0f, 6.0f));
        m->shot_live = 1;
        stats_of(m, best)->shots++;
        m->events |= EV_CHANCE;
    } else {
        int r = choose_receiver(m, best, s, 0.0f, 0);
        if (r >= 0 && rnd(m) < 0.5f) {
            Player *q = &m->players[r];
            kick(m, best, q->x - p->x, q->z - p->z, fminf(11.0f, 4.0f + dist2d(q->x, q->z, p->x, p->z) * 0.7f), 3.0f);
            b->last_was_pass = 1;
            b->receiver = r;
        } else {
            kick(m, best, s, (rnd(m) - 0.5f) * 1.2f, 9.0f + 3.0f * A(p, ATTR_POWER), 4.0f);
        }
    }
    p->kick_type = KICK_HEADER;
    p->kick_anim = KICK_ANIM;
    highlight(m, HL_HEADER, best);
    m->events |= EV_TOUCH;
}

/* Volee : ballon qui arrive en l'air a hauteur de jambe pres d'un attaquant en zone de frappe. */
static int try_volley(Match *m, int pi)
{
    Ball *b = &m->ball;
    Player *p = &m->players[pi];
    if (b->y < 0.3f || b->y > 0.95f || fabsf(b->vy) < 1.0f || p->role == ROLE_GOALKEEPER) return 0;
    if (b->last_team != p->team && !b->last_was_pass) return 0;
    float s = attack_dir(p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    if (dg > 11.0f * fmaxf(0.8f, field_scale(m)) || fabsf(p->z) > m->hw * 0.7f) return 0;
    int wants = pi == m->human && cur_in ? (cur_in->shoot || cur_in->shoot_held) : rnd(m) < 0.45f;
    if (!wants) return 0;
    float aim = 2.0f;
    if (pi == m->human && cur_in && (cur_in->move_x * cur_in->move_x + cur_in->move_z * cur_in->move_z) > 0.04f)
        aim = clampf(cur_in->move_z * 1.4f * s, -1.0f, 1.0f) * s;
    shoot_aimed(m, pi, aim, 0.75f, 0);
    rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 0.12f * (1.3f - A(p, ATTR_TECHNIQUE)));
    p->kick_type = KICK_VOLLEY;
    highlight(m, HL_VOLLEY, pi);
    m->shot_charge = -1.0f;
    return 1;
}

/* Le ballon touche un joueur trop vite pour etre controle : il est devie, sans revenir vers le tireur. */
static void deflect_ball(Match *m, int pi)
{
    Ball *b = &m->ball;
    Player *p = &m->players[pi];
    rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 1.6f);
    b->vx *= 0.55f; b->vz *= 0.55f;
    b->vy = fabsf(b->vy) * 0.3f + rnd(m) * 2.0f;
    b->curl = 0.0f;
    if (b->last_kicker != pi) b->prev_kicker = b->last_kicker;
    b->last_kicker = pi;
    b->last_team = p->team;
    b->last_was_pass = 0;
    b->receiver = -1;
    p->kick_cooldown = 0.25f;
    m->shot_live = 0;
    m->events |= EV_TOUCH;
    m->ev_x = b->x;
}

static void resolve_control(Match *m)
{
    Ball *b = &m->ball;
    b->controller = -1;
    if (m->setpiece) { b->controller = m->restart_taker; return; }   /* balle arretee : au tireur */
    if (b->held_by >= 0) return;
    if (b->y >= 0.8f) { aerial_duel(m); return; }

    float best = 1e9f;
    int tackler = -1, interceptor = -1;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (p->kick_cooldown > 0.0f || p->role == ROLE_GOALKEEPER || !active(p) || p->stumble_timer > 0.0f) continue;
        if (m->protect_timer > 0.0f && p->team != m->restart_team) continue;
        if (m->so_live) continue;   /* tirs au but : seul le gardien peut toucher le ballon apres le tir */
        float d = dist2d(p->x, p->z, b->x, b->z);
        if (p->tackle_timer > 0.0f) {
            /* le ballon doit etre devant le tacleur */
            float tr = p->tackle_kind ? SLIDE_TACKLE_R : STAND_TACKLE_R;
            float fx = sinf(p->face), fz = cosf(p->face);
            float front = d > 0.01f ? ((b->x - p->x) * fx + (b->z - p->z) * fz) / d : 1.0f;
            if (d < tr && front > (p->tackle_kind ? -0.1f : 0.25f)) tackler = i;
            continue;
        }
        float radius = CONTROL_RADIUS * (0.85f + 0.3f * A(p, ATTR_CONTROL));
        /* interception : sur une passe adverse, un defenseur attentif allonge la jambe */
        if (b->last_was_pass && b->last_team != p->team && b->y < 0.6f) {
            float ir = radius * (1.25f + 0.45f * A(p, ATTR_DEFENSE)) * (p->jockey ? 1.15f : 1.0f);
            if (d < ir && d >= radius) { if (interceptor < 0) interceptor = i; continue; }
        }
        if (d < radius && d < best) { best = d; b->controller = i; }
    }

    if (b->controller < 0 && interceptor >= 0) {
        Player *p = &m->players[interceptor];
        float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
        float clean = clampf(0.25f + 0.55f * A(p, ATTR_DEFENSE) + 0.2f * A(p, ATTR_CONTROL) - spd * 0.02f, 0.1f, 0.9f);
        float chance = (0.35f + 0.45f * A(p, ATTR_DEFENSE)) * skill(m, p->team);
        if (rnd(m) < chance) {
            stats_of(m, interceptor)->interceptions++;
            highlight(m, HL_INTERCEPT, interceptor);
            if (rnd(m) < clean) {
                b->controller = interceptor;
                b->vx *= 0.25f; b->vz *= 0.25f;
                b->last_team = p->team;
                b->last_was_pass = 0;
                b->receiver = -1;
            } else {
                deflect_ball(m, interceptor);
            }
        } else {
            p->kick_cooldown = 0.2f;   /* jambe tendue trop tard */
        }
    }

    if (tackler >= 0) {
        Player *t = &m->players[tackler];
        int c = b->controller;
        if (c < 0 || m->players[c].team != t->team) {
            int won = 1;
            int slide = t->tackle_kind;
            if (c >= 0) {
                Player *v = &m->players[c];
                float p_ok = 0.55f + 0.6f * (A(t, ATTR_DEFENSE) - A(v, ATTR_BALANCE)) - (v->shielding ? 0.25f : 0.0f);
                if (slide) p_ok += 0.1f;
                if (v->skill_timer > 0.0f) p_ok -= 0.2f;
                won = rnd(m) < clampf(p_ok, 0.15f, 0.92f);
                float dot = sinf(t->face) * sinf(v->face) + cosf(t->face) * cosf(v->face);
                if (!won) {
                    t->tackle_timer = 0.0f;
                    t->kick_cooldown = slide ? 0.9f : 0.5f;  /* tacle rate : le defenseur est hors du coup */
                    if (slide) { t->stumble_timer = 0.5f; t->stumble_dir = -1.0f; }
                    if (m->settings.fouls) {
                        float p_foul = dot > 0.4f ? 0.8f : (slide ? 0.4f : 0.2f);   /* tacle par derriere */
                        if (rnd(m) < p_foul) {
                            commit_foul_sev(m, tackler, c, dot > 0.4f ? (slide ? 2 : 1) : (slide ? 1 : 0));
                            return;
                        }
                    }
                } else if (m->settings.fouls && slide && dot > 0.6f && rnd(m) < 0.25f) {
                    /* glissade par derriere : faute meme si le ballon est touche */
                    t->tackle_timer = 0.0f;
                    commit_foul_sev(m, tackler, c, 2);
                    return;
                }
            }
            if (won) {
                if (c >= 0) {
                    Player *v = &m->players[c];
                    v->kick_cooldown = 0.6f;
                    if (slide) { v->stumble_timer = 0.45f; v->stumble_dir = 1.0f; }
                }
                float fx = sinf(t->face), fz = cosf(t->face);
                b->curl = 0.0f;
                b->last_team = t->team;
                b->receiver = -1;
                b->last_was_pass = 0;
                if (b->last_kicker != tackler) b->prev_kicker = b->last_kicker;
                b->last_kicker = tackler;
                stats_of(m, tackler)->tackles++;
                m->events |= EV_TACKLE;
                m->ev_x = t->x;
                highlight(m, HL_TACKLE, tackler);
                if (!slide && rnd(m) < 0.25f + 0.5f * A(t, ATTR_CONTROL)) {
                    /* tacle debout propre : le defenseur repart avec le ballon */
                    t->tackle_timer = 0.0f;
                    b->vx = t->vx + fx * 1.0f;
                    b->vz = t->vz + fz * 1.0f;
                    b->controller = tackler;
                } else {
                    /* ballon arrache : il file devant, libre */
                    float side = (rnd(m) - 0.5f) * 1.0f;
                    b->vx = fx * (4.0f + 2.0f * rnd(m)) + fz * side * 3.0f;
                    b->vz = fz * (4.0f + 2.0f * rnd(m)) - fx * side * 3.0f;
                    b->vy = 0.5f;
                    t->kick_cooldown = 0.2f;
                    b->controller = -1;
                }
            }
        }
    }

    if (b->controller >= 0) {
        float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
        Player *c = &m->players[b->controller];
        float limit = 11.0f + 6.0f * A(c, ATTR_CONTROL);
        if (b->controller != m->last_controller && try_volley(m, b->controller)) {
            b->controller = -1;
        } else if (spd > limit && b->last_team != c->team) {
            deflect_ball(m, b->controller);
            b->controller = -1;
        } else if (spd > limit + 4.0f && b->controller != m->last_controller) {
            /* passe trop appuyee : premiere touche longue */
            deflect_ball(m, b->controller);
            b->vx *= 0.7f; b->vz *= 0.7f;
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
        b->curl = 0.0f;
        m->shot_live = 0;
        m->events |= EV_TOUCH;
        m->ev_x = b->x;
    }
    m->last_controller = b->controller;
}

/* Centre (R + Rond depuis un couloir) : ballon leve vers le coequipier le mieux place devant le but. */
static int try_cross(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float s = attack_dir(p->team);
    if (fabsf(p->z) < m->hw * 0.4f || p->x * s < m->hl * 0.25f) return 0;
    int best = -1;
    float bs = 1e9f;
    for (int j = 0; j < m->num_players; j++) {
        Player *q = &m->players[j];
        if (j == pi || q->team != p->team || q->role == ROLE_GOALKEEPER || !active(q)) continue;
        float d = dist2d(q->x, q->z, s * (m->hl - 3.0f), 0.0f);
        if (d < bs) { bs = d; best = j; }
    }
    float tx = s * (m->hl - 2.5f - 1.5f * rnd(m));
    float tz = (rnd(m) - 0.5f) * 2.0f;
    if (best >= 0) {
        tx = clampf(m->players[best].x + m->players[best].vx * 0.6f, -m->hl + 1.5f, m->hl - 1.5f);
        tz = m->players[best].z + m->players[best].vz * 0.6f;
    }
    float dx = tx - p->x, dz = tz - p->z;
    float d = sqrtf(dx * dx + dz * dz);
    float acc = (1.0f - A(p, ATTR_PASS)) * 0.12f;
    rotate(&dx, &dz, (rnd(m) - 0.5f) * acc);
    float power = clampf(d * 0.9f + 3.0f, 8.0f, 17.0f);
    float t = d / power;
    kick(m, pi, dx, dz, power, 0.5f * GRAVITY * t + 1.2f / t);
    m->ball.last_was_pass = 1;
    m->ball.receiver = best;
    m->ball.receiver_timer = 2.0f;
    m->ball.target_x = tx;
    m->ball.target_z = tz;
    stats_of(m, pi)->passes++;
    return 1;
}

/* Commandes du joueur humain (prereglage A : Carre tir/tacle, Croix passe/jockey, Rond profondeur/pressing,
 * Triangle geste, R sprint/modificateur, L changement/modificateur). */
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
    p->jockey = 0;

    if (in->sprint && moving && p->stamina > 0.0f) {
        float f = p->stamina < 0.25f ? p->stamina / 0.25f : 1.0f;
        *speed = base + (sprint - base) * f;
    }

    if (b->controller == i) {
        if (in->sprint && !moving && m->shot_charge < 0.0f) {
            p->shielding = 1;      /* R sans direction : protection du ballon */
            *speed = 1.5f;
        }
        float fx = sinf(p->face), fz = cosf(p->face);
        float ax = fx, az = fz;    /* direction visee : le stick, sinon le regard */
        if (moving) {
            float l = sqrtf(*dirx * *dirx + *dirz * *dirz);
            ax = *dirx / l; az = *dirz / l;
        }
        if (in->shoot && m->shot_charge < 0.0f) m->shot_charge = 0.0f;   /* debut de la jauge */
        if (m->shot_charge >= 0.0f) {
            /* maintenir pour charger, relacher pour tirer ; tir automatique jauge pleine */
            if (in->shoot_held && m->shot_charge < 1.0f) {
                m->shot_charge = fminf(1.0f, m->shot_charge + m->frame_dt * 1.7f);
                *speed *= 0.8f;
                dribble(m, i);
            } else {
                /* visee au relachement : stick vers le cadre ; L = pique, R = tir place enroule */
                float s = attack_dir(p->team);
                float aim = 2.0f;
                if (moving && ax * s > 0.05f) {
                    float t = (s * m->hl - b->x) / ax;
                    aim = clampf((b->z + az * t) / (m->goal_hw - 0.3f), -1.0f, 1.0f);
                } else if (moving) {
                    aim = clampf(az * s * 1.5f, -1.0f, 1.0f) * s;
                }
                if (!moving) {
                    float t = (s * m->hl - b->x) / (fabsf(fx) > 0.05f ? fx : s * 0.05f);
                    if (fx * s > 0.05f) aim = clampf((b->z + fz * t) / (m->goal_hw - 0.3f), -1.0f, 1.0f);
                }
                int mode = in->switch_held ? 2 : (in->sprint ? 1 : 0);
                shoot_aimed(m, i, aim, m->shot_charge, mode);
                m->shot_charge = -1.0f;
            }
        } else if (in->pass) {
            int r = choose_receiver(m, i, ax, az, 1);
            if (r >= 0) {
                Player *q = &m->players[r];
                pass_to_point(m, i, r, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f, 0.5f);
                if (in->switch_held) {
                    /* L + Croix : une-deux, on garde le passeur qui part dans l'espace */
                    float s = attack_dir(p->team);
                    m->give_go_from = i;
                    m->give_go_timer = 2.5f;
                    p->run_timer = 2.5f;
                    p->run_x = clampf(p->x + s * 6.0f, -m->hl + 1.5f, m->hl - 1.5f);
                    p->run_z = clampf(p->z + (q->z > p->z ? -1.0f : 1.0f), -m->hw + 1.0f, m->hw - 1.0f);
                    highlight(m, HL_GIVE_GO, i);
                } else {
                    set_human(m, r);
                }
            } else {
                kick(m, i, ax, az, 11.0f, 0.5f);
            }
        } else if (in->lob) {
            if (in->sprint) {
                if (!try_cross(m, i)) kick(m, i, ax, az, 11.0f, 7.0f);    /* R + Rond : centre ou passe lobee */
            } else {
                /* Rond : passe en profondeur dans la course d'un coequipier */
                int r = choose_receiver(m, i, ax, az, 1);
                if (r < 0) r = choose_receiver(m, i, 0, 0, 0);
                if (r >= 0) {
                    Player *q = &m->players[r];
                    float s = attack_dir(p->team);
                    float tx = clampf(q->x + s * 4.0f + q->vx * 0.5f, -m->hl + 1.0f, m->hl - 1.0f);
                    float tz = clampf(q->z + q->vz * 0.5f, -m->hw + 1.0f, m->hw - 1.0f);
                    pass_to_point(m, i, r, tx, tz, 0.3f);
                    set_human(m, r);
                } else {
                    kick(m, i, ax, az, 12.0f, 0.3f);
                }
            }
        } else if (in->skill && p->skill_cooldown <= 0.0f && p->stamina >= 0.15f) {
            do_skill_type(m, i, *dirx, *dirz, skill_kind(m, i, *dirx, *dirz, in->sprint));
            if (p->skill_timer > 0.0f) *skip = 1;
        } else {
            dribble(m, i);
        }
    } else if (in->shoot) {
        /* Carre : tacle debout ; R + Carre : tacle glisse */
        m->shot_charge = -1.0f;
        start_tackle(p, 9.0f + 2.0f * A(p, ATTR_ACCEL), in->sprint ? 1 : 0);
        *skip = 1;
    } else if (in->switch_player && m->lock_human) {
        /* carriere joueur : L = demander la passe */
        int c = b->controller;
        if (c >= 0 && m->players[c].team == p->team && rnd(m) < 0.4f + 0.6f * A(&m->players[c], ATTR_PASS))
            pass_to_point(m, c, i, p->x + p->vx * 0.4f, p->z + p->vz * 0.4f, 0.5f);
    } else if (in->pass_held && b->controller >= 0 && m->players[b->controller].team != p->team) {
        /* Croix maintenue : jockey, on reste face au porteur entre lui et le but, en pas chasses */
        Player *c = &m->players[b->controller];
        float own_x = -attack_dir(p->team) * m->hl;
        p->jockey = 1;
        if (!moving) {
            float gx = own_x - c->x, gz = -c->z;
            float gl = sqrtf(gx * gx + gz * gz) + 0.01f;
            float tx = c->x + gx / gl * 1.3f, tz = c->z + gz / gl * 1.3f;
            float dx = tx - p->x, dz = tz - p->z, dl = sqrtf(dx * dx + dz * dz);
            if (dl > 0.15f) { *dirx = dx / dl; *dirz = dz / dl; }
            else { *dirx = *dirz = 0.0f; }
        }
        *speed = base * 0.62f;
    }
    if (in->lob_held && b->controller >= 0 && m->players[b->controller].team != p->team) {
        /* Rond maintenu : le coequipier le plus proche du porteur va presser */
        Player *c = &m->players[b->controller];
        float bd = 1e9f;
        press_mate = -1;
        for (int j = 0; j < m->num_players; j++) {
            Player *q = &m->players[j];
            if (j == i || q->team != p->team || q->role != ROLE_FIELD || !active(q)) continue;
            float d = dist2d(q->x, q->z, c->x, c->z);
            if (d < bd) { bd = d; press_mate = j; }
        }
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

static float wrap_angle(float a)
{
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

/* Duel d'epaule entre deux adversaires au contact : Equilibre et vitesse decident ; le perdant
 * titube, et s'il portait le ballon il peut le perdre. */
static void shoulder_duel(Match *m, int i, int j)
{
    Player *a = &m->players[i], *c = &m->players[j];
    Ball *b = &m->ball;
    float va = sqrtf(a->vx * a->vx + a->vz * a->vz), vc = sqrtf(c->vx * c->vx + c->vz * c->vz);
    float sa = A(a, ATTR_BALANCE) * 1.2f + va * 0.06f + (a->shielding ? 0.4f : 0.0f) + rnd(m) * 0.8f;
    float sc = A(c, ATTR_BALANCE) * 1.2f + vc * 0.06f + (c->shielding ? 0.4f : 0.0f) + rnd(m) * 0.8f;
    if (fabsf(sa - sc) < 0.25f) return;                 /* epaule contre epaule, personne ne cede */
    int loser = sa > sc ? j : i, winner = sa > sc ? i : j;
    Player *l = &m->players[loser], *w = &m->players[winner];
    float dx = l->x - w->x, dz = l->z - w->z, d = sqrtf(dx * dx + dz * dz) + 0.001f;
    l->stumble_timer = 0.3f + 0.2f * rnd(m);
    l->stumble_dir = 0.0f;
    l->vx = dx / d * 2.5f + l->vx * 0.3f;
    l->vz = dz / d * 2.5f + l->vz * 0.3f;
    if (b->controller == loser) {
        b->controller = -1;
        b->vx = w->vx * 0.5f + (rnd(m) - 0.5f) * 3.0f;
        b->vz = w->vz * 0.5f + (rnd(m) - 0.5f) * 3.0f;
        l->kick_cooldown = 0.5f;
        m->events |= EV_TACKLE;
        m->ev_x = l->x;
    }
}


/* ---------- balles arretees ---------- */

/* Orientation permise au tireur : vers le terrain pour une touche ou un corner, vers le but pour un penalty. */
static void setpiece_face_limit(const Match *m, float *face)
{
    float s = attack_dir(m->restart_team);
    float ia, lim;
    switch (m->restart_type) {
    case RESTART_THROWIN:  ia = atan2f(0.0f, -signf(m->restart_z)); lim = 1.35f; break;
    case RESTART_CORNER:   ia = atan2f(-signf(m->restart_x), -signf(m->restart_z)); lim = 0.8f; break;
    case RESTART_PENALTY:  ia = atan2f(s, 0.0f); lim = 0.6f; break;
    case RESTART_GOALKICK: ia = atan2f(s, 0.0f); lim = 1.3f; break;
    default: return;
    }
    float d = wrap_angle(*face - ia);
    *face = wrap_angle(ia + clampf(d, -lim, lim));
}

/* Le tireur reste colle au ballon immobile : il tourne autour pour viser (touche : ballon tenu a deux mains
 * au-dessus de la tete). */
static void setpiece_hold(Match *m, int i)
{
    if (i < 0) return;
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    setpiece_face_limit(m, &p->face);
    float fx = sinf(p->face), fz = cosf(p->face);
    float bx = m->restart_x, bz = m->restart_z;
    if (m->restart_type == RESTART_THROWIN) {
        p->x = bx; p->z = bz;
        b->x = bx - fx * 0.12f; b->z = bz - fz * 0.12f;
        b->y = 2.05f;
    } else {
        b->x = bx; b->z = bz;
        b->y = BALL_RADIUS;
        p->x = bx - fx * 0.55f; p->z = bz - fz * 0.55f;
    }
    p->vx = p->vz = 0.0f;
    p->turn_rate = 0.0f;
    p->shielding = 0;
    p->jockey = 0;
    b->vx = b->vy = b->vz = 0.0f;
    b->curl = 0.0f;
    b->held_by = -1;
    b->receiver = -1;
    b->controller = i;
    b->last_team = p->team;
}

static void begin_setpiece(Match *m)
{
    m->setpiece = 1;
    m->setpiece_timer = 0.0f;
    m->setpiece_delay = (m->restart_type == RESTART_PENALTY ? 1.1f : 0.6f) + 0.6f * rnd(m);
    m->shot_charge = -1.0f;
    setpiece_hold(m, m->restart_taker);
}

/* Touche : le ballon part des deux mains, en cloche, moins fort qu'au pied. */
static void throw_release(Match *m, int i)
{
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    float h = sqrtf(b->vx * b->vx + b->vz * b->vz);
    float cap = 9.0f + 4.0f * A(p, ATTR_POWER);
    if (h > cap) { b->vx *= cap / h; b->vz *= cap / h; }
    if (b->vy < 1.5f) b->vy = 1.5f;
    b->curl = 0.0f;
    p->kick_anim = 0.0f;
    p->throw_anim = 0.4f;
}

/* Penalty : le gardien doit choisir son cote au moment de la frappe (le joueur humain avec le stick). */
static void penalty_keeper(Match *m)
{
    int def = 1 - m->restart_team;
    int gk = keeper_of(m, def);
    Ball *b = &m->ball;
    if (gk < 0 || !m->shot_live) return;
    Player *k = &m->players[gk];
    float s = attack_dir(m->restart_team);
    float to_goal = b->vx * s;
    if (to_goal < 1.0f) return;
    float t = (s * m->hl - b->x) * s / to_goal;
    float zc = b->z + b->vz * t + 0.5f * b->curl * b->vx * t * t;
    float yc = fmaxf(0.3f, b->y + b->vy * t - 0.5f * GRAVITY * t * t);
    float side;
    if (m->human >= 0 && m->players[m->human].team == def && cur_in) {
        if (fabsf(cur_in->move_z) < 0.35f) return;      /* reste au centre */
        side = cur_in->move_z > 0.0f ? 1.0f : -1.0f;
        if (side * zc > 0.0f) {
            keeper_start_dive(m, gk, zc, yc, t);
        } else {
            keeper_start_dive(m, gk, side * m->goal_hw * 0.7f, yc, t);
        }
        return;
    }
    /* le gardien IA devine : bon cote un peu plus d'une fois sur trois, sans connaitre la hauteur exacte */
    float r = rnd(m);
    float good = 0.28f + 0.12f * A(k, ATTR_DEFENSE);
    float ry = 0.3f + 1.2f * rnd(m);
    if (r < 0.1f) { k->action_timer = 0.2f; return; }   /* reste debout, attend de lire la frappe */
    if (r < 0.1f + good) {
        /* bon cote ; encore faut-il partir a temps, sinon il reste sur ses appuis */
        if (rnd(m) < 0.4f + 0.2f * A(k, ATTR_BALANCE)) keeper_start_dive(m, gk, zc, ry, t);
        else k->action_timer = 0.35f;
    } else {
        keeper_start_dive(m, gk, (zc > 0.0f ? -1.0f : 1.0f) * m->goal_hw * 0.7f, ry, t);
    }
}

/* Tireur IA : un temps pour viser, puis frappe directe, centre ou passe selon le type et la distance. */
static void setpiece_ai(Match *m, int i)
{
    Player *p = &m->players[i];
    float s = attack_dir(p->team);
    RestartType rt = m->restart_type;
    if (rt == RESTART_PENALTY) {
        if (m->has_keeper) ai_shoot(m, i);
        else {
            /* petit but vide : on vise pres d'un poteau, la precision decide */
            float side = rnd(m) < 0.5f ? -1.0f : 1.0f;
            shoot_aimed(m, i, side * (0.75f + 0.25f * rnd(m)), 0.5f + 0.4f * rnd(m), 0);
        }
        return;
    }
    if (rt == RESTART_FREEKICK && p->role == ROLE_FIELD) {
        float dg = dist2d(m->restart_x, m->restart_z, s * m->hl, 0.0f);
        float range = (m->has_keeper ? 15.0f : 10.0f) * fmaxf(0.6f, field_scale(m));
        if (dg < range && fabsf(m->restart_z) < m->hw * 0.6f) {
            /* frappe enroulee par-dessus ou autour du mur, du cote oppose au gardien */
            int k = keeper_of(m, 1 - p->team);
            float kz = k >= 0 ? m->players[k].z : 0.0f;
            float side = kz > 0.1f ? -1.0f : kz < -0.1f ? 1.0f : (rnd(m) < 0.5f ? -1.0f : 1.0f);
            float aim = side * (0.6f + 0.35f * rnd(m)) * clampf(0.6f + 0.4f * skill(m, p->team), 0.4f, 1.0f);
            int mode = (m->wall_n > 0 || rnd(m) < 0.5f + 0.4f * A(p, ATTR_TECHNIQUE)) ? 1 : 0;
            shoot_aimed(m, i, aim, 0.6f + 0.3f * rnd(m), mode);
            return;
        }
    }
    if (rt == RESTART_CORNER && try_cross(m, i)) return;
    int r = choose_receiver(m, i, 0, 0, 0);
    if (r >= 0) {
        Player *q = &m->players[r];
        float d = dist2d(p->x, p->z, q->x, q->z);
        float loft = (rt == RESTART_CORNER || d > 15.0f) ? 3.0f : 0.5f;
        pass_to_point(m, i, r, q->x, q->z, loft);
    } else {
        kick(m, i, s, 0.0f, 11.0f, 2.0f);
    }
}

#define SETPIECE_AUTO 10.0f   /* le joueur humain qui ne joue pas : l'IA tire a sa place */

/* Image du tireur pendant une balle arretee. */
static void setpiece_taker(Match *m, int i, const InputState *in, int is_human, float dt)
{
    Player *p = &m->players[i];
    RestartType rt = m->restart_type;
    m->setpiece_timer += dt;
    if (is_human && m->setpiece_timer < SETPIECE_AUTO) {
        /* le stick fait pivoter le tireur autour du ballon : il vise mais ne peut pas conduire */
        if (in->move_x * in->move_x + in->move_z * in->move_z > 0.09f) {
            float want = atan2f(in->move_x, in->move_z);
            float da = wrap_angle(want - p->face);
            float st = 4.5f * dt;
            p->face = wrap_angle(p->face + clampf(da, -st, st));
        }
        setpiece_hold(m, i);
        InputState si = *in;
        si.skill = 0;
        if (rt == RESTART_THROWIN || rt == RESTART_KICKOFF) { si.shoot = si.shoot_held = 0; m->shot_charge = -1.0f; }
        if (rt == RESTART_PENALTY) { si.pass = si.lob = 0; }
        float dx, dz, sp;
        int sk = 0;
        human_actions(m, i, &si, &dx, &dz, &sp, &sk);
    } else if (m->setpiece_timer >= (is_human ? SETPIECE_AUTO : m->setpiece_delay)) {
        setpiece_hold(m, i);
        setpiece_ai(m, i);
    }
    if (m->setpiece) {
        setpiece_hold(m, i);
    } else {
        if (rt == RESTART_THROWIN) throw_release(m, i);
        if (rt == RESTART_PENALTY) penalty_keeper(m);
        p->vx = p->vz = 0.0f;
    }
    p->shielding = 0;
}

/* Joueurs sans ballon pendant une balle arretee : le mur et, sur penalty ou tirs au but, tout le monde reste
 * en place. */
static int setpiece_spot(Match *m, int i, float *tx, float *tz)
{
    Player *p = &m->players[i];
    if (p->role != ROLE_FIELD || (!m->setpiece && !m->so_live)) return 0;
    if (m->setpiece)
        for (int k = 0; k < m->wall_n; k++)
            if (m->wall[k] == i) { *tx = m->wall_x[k]; *tz = m->wall_z[k]; return 1; }
    if (m->so_live || m->restart_type == RESTART_PENALTY) { restart_target(m, i, tx, tz); return 1; }
    return 0;
}

/* Distance reglementaire : les adversaires (et tout le monde sur penalty) restent loin du ballon arrete ;
 * au coup d'envoi, chacun dans son camp. */
static void setpiece_distances(Match *m)
{
    if (!m->setpiece) return;
    float bx = m->restart_x, bz = m->restart_z;
    int pen = m->restart_type == RESTART_PENALTY, ko = m->restart_type == RESTART_KICKOFF;
    float r = pen ? 4.0f : 3.4f;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (i == m->restart_taker || !active(p) || p->role == ROLE_GOALKEEPER) continue;
        int is_wall = 0;
        for (int k = 0; k < m->wall_n; k++) is_wall |= m->wall[k] == i;
        if (ko) {
            float s = attack_dir(p->team);
            if (p->x * s > -0.3f) p->x = -s * 0.3f;
        }
        if ((p->team != m->restart_team || pen) && !is_wall) {
            float dx = p->x - bx, dz = p->z - bz, d = sqrtf(dx * dx + dz * dz);
            if (d < r) {
                if (d < 0.01f) { dx = -attack_dir(m->restart_team); dz = 0.0f; d = 1.0f; }
                p->x = bx + dx / d * r;
                p->z = bz + dz / d * r;
                clamp_player(m, p);
            }
        }
    }
}

/* ---------- tirs au but ---------- */

/* Tireur suivant : les meilleurs frappeurs d'abord, puis on recommence. */
static int so_taker(Match *m, int team, int n)
{
    int idx[MAX_TEAM_SIZE], c = 0;
    for (int i = team * m->team_size; i < (team + 1) * m->team_size; i++)
        if (m->players[i].role == ROLE_FIELD && active(&m->players[i])) idx[c++] = i;
    if (c == 0) return -1;
    for (int a = 1; a < c; a++)
        for (int b = a; b > 0; b--) {
            const PlayerData *x = &m->players[idx[b]].data, *y = &m->players[idx[b - 1]].data;
            if (x->attr[ATTR_SHOT] + x->attr[ATTR_ACCURACY] <= y->attr[ATTR_SHOT] + y->attr[ATTR_ACCURACY]) break;
            int t = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = t;
        }
    return idx[n % c];
}

static void so_next(Match *m)
{
    int t = m->so_team;
    float gx = attack_dir(t) * m->hl;
    m->so_kicked = 0;
    m->so_timer = 0.0f;
    m->shot_live = 0;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        p->dive_timer = 0.0f;
        p->keeper_action = GK_NONE;
        p->action_timer = 0.0f;
    }
    start_restart(m, RESTART_PENALTY, t, gx - attack_dir(t) * penalty_distance(m), 0.0f, so_taker(m, t, m->so_taken[t]));
}

static void so_finish(Match *m)
{
    m->so_live = 0;
    m->setpiece = 0;
    m->state = STATE_ENDED;
    m->events |= EV_END;
}

/* Resultat d'un tir au but : 5 tirs chacun (arret des qu'une equipe ne peut plus revenir), puis mort subite. */
static void so_result(Match *m, int scored)
{
    int t = m->so_team;
    if (m->so_taken[t] < SO_MAX) m->so_marks[t][m->so_taken[t]] = scored ? 1 : 2;
    m->so_taken[t]++;
    if (scored) m->pens[t]++;
    int n0 = m->so_taken[0], n1 = m->so_taken[1];
    int done = 0;
    if (n0 <= 5 && n1 <= 5) {
        int r0 = 5 - n0, r1 = 5 - n1;
        if (m->pens[0] + r0 < m->pens[1] || m->pens[1] + r1 < m->pens[0]) done = 1;
    }
    if (n0 >= 5 && n0 == n1 && m->pens[0] != m->pens[1]) done = 1;
    if (!done && n0 >= SO_MAX && n1 >= SO_MAX) { m->pens[rnd(m) < 0.5f ? 0 : 1]++; done = 1; }
    if (done) { so_finish(m); return; }
    m->so_team = 1 - t;
    so_next(m);
}

/* Fin d'un tir au but sans but : arret capte, ballon qui repart ou s'immobilise, ou delai ecoule. */
static void so_watch(Match *m, float dt)
{
    if (!m->so_live || !m->so_kicked || m->state != STATE_PLAYING) return;
    Ball *b = &m->ball;
    m->so_timer += dt;
    float s = attack_dir(m->so_team);
    float v = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (b->held_by >= 0 || m->so_timer > 3.0f || (m->so_timer > 0.5f && (b->vx * s < 0.5f || v < 1.0f)))
        so_result(m, 0);
}

static void start_shootout(Match *m)
{
    m->shootout = 1;
    m->so_live = 1;
    m->pens[0] = m->pens[1] = 0;
    m->so_taken[0] = m->so_taken[1] = 0;
    memset(m->so_marks, 0, sizeof m->so_marks);
    m->so_team = 0;
    m->events |= EV_WHISTLE;
    so_next(m);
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
        if (m->so_live && !(m->setpiece && i == m->restart_taker)) is_human = 0;   /* tirs au but : en attente */

        if (!active(p)) {
            /* exclusion temporaire : attend au bord du terrain */
            p->sinbin_timer -= dt;
            sinbin_spot(m, p);
            if (p->sinbin_timer <= 0.0f) {
                p->sinbin_timer = 0.0f;
                p->z = -(m->hw - 0.6f);
            }
            continue;
        }
        if (p->kick_cooldown > 0.0f) p->kick_cooldown -= dt;
        if (p->skill_cooldown > 0.0f) p->skill_cooldown -= dt;
        if (p->kick_anim > 0.0f) p->kick_anim -= dt;
        if (p->dive_timer > 0.0f) p->dive_timer -= dt;
        if (p->action_timer > 0.0f) { p->action_timer -= dt; if (p->action_timer <= 0.0f) p->keeper_action = GK_NONE; }
        if (p->run_timer > 0.0f) p->run_timer -= dt;
        if (p->throw_anim > 0.0f) p->throw_anim -= dt;
        p->jockey = is_human ? p->jockey : 0;

        if (m->setpiece && i == m->restart_taker) {
            setpiece_taker(m, i, in, is_human, dt);
            if (m->state != STATE_PLAYING) return;
            p->stamina = fminf(1.0f, p->stamina + 0.07f * dt);
            continue;
        }

        if (p->stumble_timer > 0.0f) {
            /* desequilibre : le joueur titube, freine et ne peut rien faire */
            p->stumble_timer -= dt;
            p->vx *= fmaxf(0.0f, 1.0f - 4.0f * dt);
            p->vz *= fmaxf(0.0f, 1.0f - 4.0f * dt);
            p->turn_rate = 0.0f;
            goto integrate;
        }

        if (p->role == ROLE_GOALKEEPER && p->dive_timer > 0.0f) {
            keeper_dive(m, i, dt);
            goto integrate;
        }
        if (p->tackle_timer > 0.0f) {
            p->tackle_timer -= dt;
            float fr = p->tackle_kind ? 2.2f : 6.0f;
            p->vx *= (1.0f - fr * dt);
            p->vz *= (1.0f - fr * dt);
            if (p->tackle_timer <= 0.0f && p->tackle_kind) {
                p->kick_cooldown = fmaxf(p->kick_cooldown, 0.35f);   /* se relever apres une glissade */
                p->stumble_timer = 0.25f;
                p->stumble_dir = 0.0f;
            }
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
        } else if (setpiece_spot(m, i, &tx, &tz)) {
            speed = 3.5f;   /* mur, penalty, tirs au but : on reste en place */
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
                    /* relance : a la main vers un partenaire demarque proche, sinon degagement au pied */
                    int r = choose_receiver(m, i, 0, 0, 0);
                    b->held_by = -1;
                    float rd = r >= 0 ? dist2d(m->players[r].x, m->players[r].z, p->x, p->z) : 1e9f;
                    float od = 1e9f;
                    if (r >= 0)
                        for (int j = 0; j < m->num_players; j++) {
                            Player *o = &m->players[j];
                            if (o->team == p->team || !active(o)) continue;
                            float d = dist2d(o->x, o->z, m->players[r].x, m->players[r].z);
                            if (d < od) od = d;
                        }
                    if (r >= 0 && rd < 16.0f && od > 3.0f) {
                        p->keeper_action = GK_THROW;
                        p->action_timer = 0.4f;
                        pass_to_point(m, i, r, m->players[r].x + m->players[r].vx * 0.3f,
                                      m->players[r].z + m->players[r].vz * 0.3f, rd > 9.0f ? 3.0f : 0.6f);
                        b->vx *= 1.25f; b->vz *= 1.25f;   /* lancer a la main : tendu */
                    } else if (r >= 0) {
                        pass_to_point(m, i, r, m->players[r].x, m->players[r].z, 4.0f);
                    } else {
                        kick(m, i, attack_dir(p->team), (rnd(m) - 0.5f) * 0.6f, 15.0f, 6.0f);
                    }
                    p->kick_cooldown = 1.0f;
                }
            }
        } else {
            if (b->controller == i) ai_on_ball(m, i);
            if (p->skill_timer > 0.0f) goto integrate;
            ai_field_target(m, i, &tx, &tz, &speed);
            if (b->controller >= 0 && m->players[b->controller].team != p->team && m->protect_timer <= 0.0f &&
                !m->setpiece) {
                Player *c = &m->players[b->controller];
                float rate = 0.5f * (0.6f + 0.8f * A(p, ATTR_DEFENSE));
                if (pers_of(p) == PERS_AGGRESSIVE) rate *= 1.8f;
                if (style_of(m, p->team) == STYLE_PRESSING) rate *= 1.3f;
                float cd = dist2d(p->x, p->z, c->x, c->z);
                int close_tackle = cd < 1.0f || rnd(m) < 0.6f;
                if (cd < (close_tackle ? 1.1f : 1.6f) && rnd(m) < rate * skill(m, p->team) * dt) {
                    p->face = atan2f(b->x - p->x, b->z - p->z);
                    start_tackle(p, 8.0f + 2.0f * A(p, ATTR_ACCEL), close_tackle ? 0 : 1);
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
            /* inertie : on tourne d'autant moins vite qu'on court vite (et encore moins balle au pied) */
            float v = sqrtf(p->vx * p->vx + p->vz * p->vz);
            float has_ball = b->controller == i ? 0.75f : 1.0f;
            float max_turn = (7.0f + 5.0f * A(p, ATTR_ACCEL)) * (1.0f - 0.45f * fminf(1.0f, v / 8.0f)) * has_ball;
            float old = p->face;
            if (p->jockey) {
                /* jockey : regard fixe sur le porteur, deplacement en pas chasses */
                if (b->controller >= 0) {
                    Player *c = &m->players[b->controller];
                    p->face = atan2f(c->x - p->x, c->z - p->z);
                }
            } else if (dirx * dirx + dirz * dirz > 0.01f) {
                float want = atan2f(dirx, dirz);
                float da = wrap_angle(want - p->face);
                float step = max_turn * dt;
                p->face = wrap_angle(p->face + clampf(da, -step, step));
                /* on court dans le sens du corps : la course s'incurve au lieu de pivoter sur place */
                if (fabsf(da) > 0.05f && v > 2.0f && fabsf(da) < 2.4f) {
                    float bx = sinf(p->face), bz = cosf(p->face);
                    float mix = 0.55f;
                    dirx = dirx * (1.0f - mix) + bx * mix;
                    dirz = dirz * (1.0f - mix) + bz * mix;
                    float l = sqrtf(dirx * dirx + dirz * dirz);
                    if (l > 0.01f) { dirx /= l; dirz /= l; }
                }
            }
            p->turn_rate += (wrap_angle(p->face - old) / fmaxf(dt, 0.001f) - p->turn_rate) * clampf(10.0f * dt, 0.0f, 1.0f);
            float accel = PLAYER_ACCEL * (0.7f + 0.6f * A(p, ATTR_ACCEL));
            /* demi-tour : freinage appuye */
            if (p->vx * dirx + p->vz * dirz < -0.5f * v) accel *= 1.6f;
            float a = clampf(accel * dt, 0.0f, 1.0f);
            p->vx += (dirx * speed - p->vx) * a;
            p->vz += (dirz * speed - p->vz) * a;
        }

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
            if (!active(a) || !active(c)) continue;
            float dx = c->x - a->x, dz = c->z - a->z;
            float d = sqrtf(dx * dx + dz * dz);
            float min_d = PLAYER_RADIUS * 2.0f;
            if (d < min_d && d > 0.0001f) {
                dx /= d; dz /= d;
                /* le plus lourd/equilibre pousse davantage */
                float wa = 0.5f + 0.5f * A(a, ATTR_BALANCE), wc = 0.5f + 0.5f * A(c, ATTR_BALANCE);
                float pa = (min_d - d) * wc / (wa + wc), pc = (min_d - d) * wa / (wa + wc);
                a->x -= dx * pa; a->z -= dz * pa;
                c->x += dx * pc; c->z += dz * pc;
                if (a->team != c->team && a->role == ROLE_FIELD && c->role == ROLE_FIELD &&
                    a->stumble_timer <= 0.0f && c->stumble_timer <= 0.0f && rnd(m) < 3.0f * dt)
                    shoulder_duel(m, i, j);
            }
        }
    }
    for (int i = 0; i < m->num_players; i++)
        if (active(&m->players[i]) && !(m->setpiece && i == m->restart_taker)) clamp_player(m, &m->players[i]);
    setpiece_distances(m);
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
    if (m->settings.knockout && draw) { start_shootout(m); return; }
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
    m->highlight = HL_NONE;
    m->frame_dt = dt;
    cur_in = in;
    press_mate = -1;
    if (m->human >= 0 && m->ball.controller != m->human) m->shot_charge = -1.0f;
    switch (m->state) {
    case STATE_PLAYING:
        /* tutoriel : pas de coup d'envoi a jouer, le joueur part balle au pied */
        if (m->passive_team >= 0 && m->setpiece && m->restart_type == RESTART_KICKOFF) m->setpiece = 0;
        auto_switch(m, in, dt);
        if (!m->so_live) {
            m->time_left -= dt;
            if (m->time_left <= 0.0f) { end_of_time(m); if (m->state != STATE_PLAYING) return; }
        }
        if (m->give_go_timer > 0.0f) m->give_go_timer -= dt;
        update_players(m, in, dt);
        if (m->state == STATE_PLAYING && !m->setpiece) update_ball(m, dt);
        so_watch(m, dt);
        if (m->so_live) { /* tirs au but : pas de possession */ }
        else if (m->ball.controller >= 0) m->possession[m->players[m->ball.controller].team] += dt;
        else if (m->ball.held_by >= 0) m->possession[m->players[m->ball.held_by].team] += dt;
        ai_substitutions(m, dt);
        break;

    case STATE_GOAL:
        m->state_timer -= dt;
        /* le joueur choisit sa celebration (§6.2) */
        if (in && in->skill && m->human >= 0 && m->last_scorer_team == 0) m->celebration = (m->celebration + 1) % 3;
        update_celebration(m, dt);
        if (m->state_timer <= 0.0f) {
            if (m->so_live) { so_result(m, 1); break; }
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
            if (!active(&m->players[i])) {
                Player *p = &m->players[i];
                sinbin_spot(m, p);
                continue;
            }
            restart_target(m, i, &tx, &tz);
            m->players[i].stumble_timer = 0.0f;
            m->players[i].tackle_timer = 0.0f;
            m->players[i].jockey = 0;
            move_toward(&m->players[i], tx, tz, 7.0f, 10.0f, dt);
            clamp_player(m, &m->players[i]);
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
