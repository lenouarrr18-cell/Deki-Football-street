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
#include "match_internal.h"

/* ---------- utilitaires ---------- */

const InputState *cur_in;            /* commandes de l'image en cours (volee du joueur humain) */
static int nearest_opponent(Match *m, int pi, float *dist);
static void reset_humans(Match *m);

PlayerStats *stats_of(Match *m, int slot)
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
    s->modifiers = 0;
    s->weather = WEATHER_CLEAR;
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

/* Dispositions des 4 joueurs de champ (carriere : 1-2-1, 2-1-1, 1-1-2 ; le 2-2 est la table ci-dessus). */
static const float formations4[3][4][2] = {
    { { -0.60f, 0.0f }, { -0.30f, -0.45f }, { -0.30f, 0.45f }, { -0.08f, 0.0f } },
    { { -0.55f, -0.40f }, { -0.55f, 0.40f }, { -0.28f, 0.0f }, { -0.08f, 0.0f } },
    { { -0.55f, 0.0f }, { -0.30f, 0.0f }, { -0.10f, -0.32f }, { -0.10f, 0.32f } },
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
        for (int i = 0; i < 3; i++) mt->takers[i] = setup->takers[i] >= 0 && setup->takers[i] <= SQUAD_SIZE ? setup->takers[i] : 0;
        mt->mentality = setup->mentality < -1 ? -1 : setup->mentality > 1 ? 1 : setup->mentality;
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
            p->traits = setup->traits[idx];
        } else {
            p->squad_index = k;
            generic_player(&p->data, t, k);
        }
        mt->played[p->squad_index] = 1;
        if (m->has_keeper && k == 0) {
            p->role = ROLE_GOALKEEPER;
            p->home_x = (-m->hl + 0.8f) * attack_dir(m, t);
            p->home_z = 0.0f;
        } else {
            int f = m->has_keeper ? k - 1 : k;
            p->role = ROLE_FIELD;
            int fm = c && field == 4 && setup->formation > 0 && setup->formation <= 3 ? setup->formation : 0;
            const float *pos = fm ? formations4[fm - 1][f] : formations[field - 1][f];
            p->home_x = pos[0] * m->hl * attack_dir(m, t);
            p->home_z = pos[1] * m->hw * attack_dir(m, t);
            p->home_x += (float)mt->mentality * 0.1f * m->hl * attack_dir(m, t);
        }
        p->stamina = 1.0f;
    }
}

/* Exclu temporairement : attend au bord du terrain, cote tribune du fond, dans sa moitie. */
void sinbin_spot(const Match *m, Player *p)
{
    p->x = -attack_dir(m, p->team) * (1.2f + 0.7f * (float)(p - m->players) / (float)m->num_players);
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
        float s = attack_dir(m, p->team);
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
        p->acro_timer = 0.0f;
        p->jockey = 0;
        p->keeper_action = GK_NONE;
        p->tackle_kind = 0;
        if (!active(p)) sinbin_spot(m, p);
    }
    int tk = kt * m->team_size + m->team_size - 1;
    if (!active(&m->players[tk]) || m->players[tk].role != ROLE_FIELD) tk = nearest_of_team(m, kt, 0.0f, 0.0f, 0);
    if (tk >= 0) {
        m->players[tk].x = -attack_dir(m, kt) * 0.6f;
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
    m->adv_timer = 0.0f;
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
    m->has_keeper = s->goal_type == GOAL_HANDBALL && !(s->modifiers & MOD_NO_KEEPER);
    m->hl = half_length[m->team_size];
    m->hw = floorf(m->hl * 0.6f);
    m->goal_hw = s->goal_type == GOAL_HANDBALL ? HANDBALL_GOAL_HALF_WIDTH : SMALL_GOAL_HALF_WIDTH;
    m->goal_h = s->goal_type == GOAL_HANDBALL ? HANDBALL_GOAL_HEIGHT : SMALL_GOAL_HEIGHT;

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
    m->human2 = -1;
    if (s->modifiers & MOD_SUDDEN) m->golden_goal = 1;   /* le premier but termine le match */
    m->switch_mode = SWITCH_SEMI;
    m->shot_charge = m->shot_charge2 = -1.0f;
    m->last_save_keeper = -1;
    m->last_card_player = -1;
    m->highlight_player = -1;
    m->give_go_from = -1;
    m->passive_team = -1;
    m->training = 0;
    m->assist_pass = m->assist_shot = 0;
    m->oriented_player = m->offside_player = -1;
    m->oriented_timer = 0.0f;
    m->ft_player = -1;
    m->ft_timer = 0.0f;
    m->offsides[0] = m->offsides[1] = 0;
    m->scorer = -1;
    m->last_scorer_team = -1;
    m->shot_taker = -1;
    m->press_mate[0] = m->press_mate[1] = m->press_next[0] = m->press_next[1] = -1;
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


/* ---------- actions sur le ballon ---------- */

void kick(Match *m, int pi, float dx, float dz, float power, float loft)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.001f) { dx = sinf(p->face); dz = cosf(p->face); l = 1.0f; }
    dx /= l; dz /= l;
    /* premiere touche apres une remise en jeu : le ballon redevient libre */
    int from_setpiece = m->setpiece && pi == m->restart_taker;
    b->kick_x = p->x;
    if (m->setpiece) {
        m->setpiece = 0;
        if (m->so_live) { m->so_kicked = 1; m->so_timer = 0.0f; }
    }
    b->vx = dx * power;
    b->vz = dz * power;
    b->vy = loft;
    b->curl = 0.0f;
    int was_held = b->held_by >= 0;
    b->held_by = -1;
    b->last_team = p->team;
    b->inter_mask = 0;
    /* le ballon part de la ou il est (au pied) ; s'il est trop loin ou dans les mains, il est ramene devant */
    if (dist2d(b->x, b->z, p->x, p->z) > 0.8f || was_held) {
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
/* Hors-jeu (7.0) : regle actif ? (option, sorties, au moins 4 contre 4, pas pendant les tirs au but) */
static int offside_on(const Match *m)
{
    return m->settings.offside && m->settings.bounds == BOUNDS_OUTS && m->team_size >= 4 && !m->so_live;
}

/* Le receveur est-il hors-jeu au depart de la passe ? Dans la moitie adverse, devant le ballon et devant
 * l'avant-dernier adversaire (gardien compris). */
static int offside_position(const Match *m, int r, float passer_x)
{
    if (!offside_on(m)) return 0;
    const Player *q = &m->players[r];
    float s = attack_dir(m, q->team);
    float qx = q->x * s;
    if (qx <= 0.0f || qx <= passer_x * s + 0.2f) return 0;
    float last = -1e9f, second = -1e9f;
    for (int j = 0; j < m->num_players; j++) {
        const Player *o = &m->players[j];
        if (o->team == q->team || !active(o)) continue;
        float ox = o->x * s;
        if (ox > last) { second = last; last = ox; }
        else if (ox > second) second = ox;
    }
    return qx > second + 0.3f;
}

static float pressure_on(Match *m, int pi);

/* frottement du ballon au sol (taux de decroissance de sa vitesse, par seconde) selon la surface et la meteo */
static const float surf_friction[SURFACE_COUNT] = { 1.4f, 1.9f, 1.2f, 1.4f };
static float fric_mod(const Match *m)
{
    float k = m->settings.weather == WEATHER_RAIN ? 0.7f : m->settings.weather == WEATHER_DUST ? 1.15f : 1.0f;
    if (m->settings.modifiers & MOD_CRAZY_BALL) k *= 0.8f;
    return k;
}
static float ground_friction(const Match *m)
{
    int surf = m->settings.surface < SURFACE_COUNT ? m->settings.surface : 0;
    return surf_friction[surf] * fric_mod(m);
}

void pass_to_point(Match *m, int pi, int receiver, float tx, float tz, float loft)
{
    Player *p = &m->players[pi];
    float d = dist2d(p->x, p->z, tx, tz);
    float dx = tx - p->x, dz = tz - p->z;
    /* precision selon la qualite (9.0) : un bon passeur met le ballon dans la course et a la bonne vitesse ;
     * un joueur moyen, surtout presse et sur une longue passe, se trompe de direction et de dosage.
     * L'ecart suit une loi en cloche (somme de deux tirages) : la plupart des passes sont proches du geste voulu. */
    float q = A(p, ATTR_PASS);
    float miss = 1.0f - q;
    float pr = pressure_on(m, pi);
    float sigma = (0.01f + 0.45f * miss * miss + 0.05f * miss) * (1.0f + 0.9f * pr) * (0.8f + 0.012f * fminf(d, 30.0f)) *
                  ((p->traits & TRAIT_VISION) ? 0.7f : 1.0f);
    rotate(&dx, &dz, (rnd(m) + rnd(m) - 1.0f) * 1.6f * sigma);
    /* dosage : vitesse au depart = vitesse d'arrivee voulue + perte par frottement sur la distance */
    float arrive = 5.5f + 2.5f * q;
    float power = clampf(arrive + ground_friction(m) * d + 0.3f, 6.0f, 22.0f);
    if (loft > 2.0f) power = clampf(d * 0.95f + 3.0f, 6.0f, 15.0f);
    power *= 1.0f + (rnd(m) + rnd(m) - 1.0f) * (0.04f + 0.3f * miss) * (1.0f + 0.6f * pr);
    /* pas de hors-jeu sur corner, touche ni six metres (8.0) */
    int no_offside = m->setpiece && pi == m->restart_taker &&
                     (m->restart_type == RESTART_CORNER || m->restart_type == RESTART_THROWIN ||
                      m->restart_type == RESTART_GOALKICK);
    kick(m, pi, dx, dz, power, loft);
    Ball *b = &m->ball;
    b->last_was_pass = 1;
    b->receiver = receiver;
    b->target_x = tx;
    b->target_z = tz;
    b->receiver_timer = 2.0f;
    stats_of(m, pi)->passes++;
    m->offside_player = receiver >= 0 && !no_offside && offside_position(m, receiver, p->x) ? receiver : -1;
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
/* tranche du temps reglementaire en cours pour les temps forts (10.0) */
static int mom_bin(const Match *m)
{
    float total = (float)m->settings.duration_min * 60.0f;
    if (m->golden_goal || total <= 0.0f) return MOM_BINS - 1;
    int b = (int)((total - m->time_left) / total * (float)MOM_BINS);
    return b < 0 ? 0 : b >= MOM_BINS ? MOM_BINS - 1 : b;
}

void shoot_aimed(Match *m, int pi, float aim_z, float charge, int mode)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(m, p->team);
    float gx = s * m->hl;
    float ghw = m->goal_hw, gh = m->goal_h;
    if (aim_z > 1.5f) {
        /* visee automatique : du cote oppose au gardien, sinon le poteau le plus loin */
        int k = keeper_of(m, 1 - p->team);
        float kz = k >= 0 ? m->players[k].z : 0.0f;
        aim_z = kz > 0.15f ? -0.75f : kz < -0.15f ? 0.75f : (p->z > 0.0f ? -0.7f : 0.7f);
    }
    float tz = clampf(aim_z, -1.0f, 1.0f) * (ghw - 0.28f);
    if (fabsf(aim_z) > 1.0f && aim_z < 1.5f) {
        /* visee manuelle au-dela du poteau : la frappe sort du cadre */
        float over = fminf(fabsf(aim_z), 1.4f) - 1.0f;
        tz += (aim_z > 0.0f ? 1.0f : -1.0f) * over * ghw * 1.5f;
    }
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
    if (p->traits & TRAIT_FINISHER) err *= 0.75f;
    if (m->assist_shot && pi == m->human) err *= 0.85f;   /* visee manuelle : plus de risque, plus de precision */
    if ((p->traits & TRAIT_PENALTY) && (m->so_live || (m->setpiece && m->restart_type == RESTART_PENALTY))) err *= 0.5f;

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
        b->curl = 2.0f * ang * power / dist * ((p->traits & TRAIT_CURLER) ? 1.35f : 1.0f);
    } else {
        kick(m, pi, ux, uz, power, vy);
        if (charge > 0.9f && mode == 0) b->curl = (rnd(m) - 0.5f) * 0.25f;     /* ballon flottant */
    }
    p->kick_type = mode == 2 ? KICK_CHIP : KICK_FOOT;
    m->shot_live = 1;
    m->shot_taker = pi;
    stats_of(m, pi)->shots++;   /* le tir cadre est compte a l'arrivee : but ou arret du gardien */
    if (!m->so_live) m->momentum[p->team][mom_bin(m)] += 1.5f;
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

/* Ligne de passe vers (tx, tz) : penalite pour chaque adversaire capable de couper le ballon avant
 * qu'il arrive (sa distance a la trajectoire comparee au temps de vol du ballon), et pour le marquage
 * serre du receveur. 0 = ligne libre, environ -6 par adversaire dans la ligne. */
/* Temps de vol d'une passe au sol de longueur d (dosage moyen de pass_to_point) : v(t) = v0 e^(-r t). */
static float pass_flight_time(const Match *m, float d)
{
    float r = ground_friction(m), va = 6.8f;
    float v0 = clampf(va + r * d + 0.3f, 6.0f, 22.0f);
    float x = 1.0f - r * d / v0;
    return x > 0.05f ? -logf(x) / r : 3.0f;
}

static float pass_lane(Match *m, int pi, float tx, float tz)
{
    Player *p = &m->players[pi];
    float dx = tx - p->x, dz = tz - p->z, d = sqrtf(dx * dx + dz * dz) + 0.01f;
    float v = d / fmaxf(0.1f, pass_flight_time(m, d));    /* vitesse moyenne du ballon (pass_to_point) */
    float pen = 0.0f;
    for (int j = 0; j < m->num_players; j++) {
        Player *o = &m->players[j];
        if (o->team == p->team || !active(o) || o->stumble_timer > 0.3f) continue;
        float ox = o->x - p->x, oz = o->z - p->z;
        float along = (ox * dx + oz * dz) / d;
        if (along < -0.3f || along > d + 0.8f) continue;     /* un adversaire colle devant le passeur compte */
        float lat = along > d ? dist2d(o->x, o->z, tx, tz) : fabsf(ox * dz - oz * dx) / d;
        float t = fmaxf(0.0f, fminf(along, d)) / v;
        float reach = 0.95f + (o->role == ROLE_GOALKEEPER ? 0.4f : 0.0f) + 4.5f * fminf(t, 0.7f) * 0.55f;
        if (along < 1.2f && lat < 0.8f) pen -= 10.0f;           /* adversaire colle dans l'axe : passe contree */
        else if (lat < reach) pen -= 6.0f * (1.0f - 0.6f * lat / reach);
        else if (lat < reach + 1.0f) pen -= 1.0f;
    }
    return pen;
}

/* Point de passe vers un coequipier en mouvement : sa position au moment ou le ballon arrive. */
static void pass_lead(const Match *m, int pi, int r, float *tx, float *tz)
{
    const Player *p = &m->players[pi], *q = &m->players[r];
    float d = dist2d(p->x, p->z, q->x, q->z);
    float t = clampf(pass_flight_time(m, d), 0.2f, 1.4f);
    *tx = clampf(q->x + q->vx * t, -m->hl + 0.8f, m->hl - 0.8f);
    *tz = clampf(q->z + q->vz * t, -m->hw + 0.8f, m->hw - 0.8f);
}

/* Meilleur coequipier pour une passe : dans la direction donnee (humain) ou selon l'IA. */
static float last_receiver_score;   /* score du dernier choix (ligne de passe et demarquage) */

int choose_receiver(Match *m, int pi, float dirx, float dirz, int use_cone)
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
            if (dot < (use_cone == 2 ? 0.82f : 0.5f)) continue;   /* 2 : passes semi-assistees, cone serre */
            score = dot * 10.0f - d * 0.2f;
        } else {
            score = dx * attack_dir(m, p->team) * gain_w - d * 0.3f;
            if (m->lock_human && i == m->human) score += 3.0f;   /* l'IA cherche l'avatar */
            if (q->run_timer > 0.0f) score += 2.5f;              /* appel en profondeur */
            if (i == m->give_go_from && m->give_go_timer > 0.0f) score += 6.0f;
        }
        /* adversaires dans la ligne de passe ou au marquage du receveur (point vise : course anticipee) */
        /* l'IA lit le jeu selon la qualite de passe du porteur (9.0) : un bon passeur evite les lignes coupees et
         * les passes longues risquees ; un joueur moyen tente plus souvent la passe impossible */
        float read = use_cone ? 0.5f : 0.7f + 0.8f * A(p, ATTR_PASS) + ((p->traits & TRAIT_VISION) ? 0.2f : 0.0f);
        if (!use_cone) score -= d * 0.25f * (1.0f - A(p, ATTR_PASS));
        score += pass_lane(m, pi, q->x + q->vx * 0.4f, q->z + q->vz * 0.4f) * read;
        if (score > best_score) { best_score = score; best = i; }
    }
    last_receiver_score = best_score;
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
    /* plus on court vite, plus la touche est longue (le ballon s'ecarte du pied : plus facile a chiper) */
    float pv = sqrtf(p->vx * p->vx + p->vz * p->vz);
    float reach = 0.55f + 0.06f * fmaxf(0.0f, pv - 6.0f);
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
    if (p->traits & TRAIT_DRIBBLER) { success += 0.12f; p->skill_cooldown = 0.7f; }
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

float penalty_distance(const Match *m)
{
    return m->has_keeper ? fminf(7.0f, m->hl * 0.35f) : fminf(5.0f, m->hl * 0.3f);
}

int in_penalty_zone(const Match *m, int defending_team, float x, float z)
{
    float gx = -attack_dir(m, defending_team) * m->hl;
    float r = m->has_keeper ? fminf(5.0f, m->hw * 0.45f) : 3.0f;
    return dist2d(x, z, gx, 0.0f) < r;
}

int nearest_of_team(Match *m, int team, float x, float z, int allow_keeper)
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

int best_shooter(Match *m, int team)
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

int keeper_of(const Match *m, int team)
{
    return m->has_keeper ? team * m->team_size : -1;
}


/* Faute : coup franc ou penalty ; carton selon la gravite (0 legere, 1 imprudente, 2 dangereuse).
 * Rouge = exclusion temporaire, comme au football de rue. */
/* Occasion de but manifeste (9.1) : la victime file au but avec le ballon, dans la moitie adverse,
 * et aucun autre defenseur de champ ne couvre la trajectoire vers le but. */
static int clear_chance(const Match *m, int tackler, int victim)
{
    const Player *v = &m->players[victim];
    const Ball *b = &m->ball;
    float s = attack_dir(m, v->team);
    if (v->x * s < 0.0f) return 0;
    if (b->controller != victim && dist2d(b->x, b->z, v->x, v->z) > 1.2f) return 0;
    float gx = s * m->hl, dx = gx - v->x, dz = -v->z, dg = sqrtf(dx * dx + dz * dz) + 0.01f;
    if (dg > fmaxf(8.0f, m->hl * 0.6f)) return 0;
    /* il doit filer vers le but, pas jouer dos au but ou en travers */
    if ((v->vx * dx + v->vz * dz) / dg < 2.0f) return 0;
    for (int i = 0; i < m->num_players; i++) {
        const Player *q = &m->players[i];
        if (i == tackler || q->team == v->team || q->role != ROLE_FIELD || !active(q)) continue;
        float qx = q->x - v->x, qz = q->z - v->z;
        float t = (qx * dx + qz * dz) / (dg * dg);
        if (t < -0.05f || t > 1.0f) continue;
        float lat = fabsf(qx * dz - qz * dx) / dg;
        if (lat < 2.5f) return 0;   /* un defenseur couvre encore */
    }
    return 1;
}

/* Avantage (9.1) : l'equipe qui a subi la faute perd le ballon dans les 3 s, ou il sort : retour a la
 * faute (coup franc a l'endroit de la faute). Renvoie 1 si le jeu est arrete. */
static int advantage_watch(Match *m, float dt)
{
    if (m->state != STATE_PLAYING || m->setpiece || m->so_live) { m->adv_timer = 0.0f; return 0; }
    m->adv_timer -= dt;
    if (m->shot_live) { m->adv_timer = 0.0f; return 0; }   /* l'action est allee au bout : avantage joue */
    const Ball *b = &m->ball;
    int lost = (b->controller >= 0 && m->players[b->controller].team != m->adv_team) ||
               (b->held_by >= 0 && m->players[b->held_by].team != m->adv_team);
    if (!lost) return 0;
    m->adv_timer = 0.0f;
    m->stop_events++;
    highlight(m, HL_ADV_BACK, m->adv_victim);
    start_restart(m, RESTART_FREEKICK, m->adv_team, m->adv_x, m->adv_z, m->adv_victim);
    return 1;
}

void commit_foul_sev(Match *m, int tackler, int victim, int severity)
{
    Player *v = &m->players[victim];
    Player *t = &m->players[tackler];
    int defending = t->team;
    stats_of(m, tackler)->fouls++;
    m->events |= EV_FOUL;
    int card = 0;   /* 1 jaune, 2 rouge */
    /* bareme 9.1 : environ une faute sur six sanctionnee, comme dans un vrai match (avant : une sur deux) */
    int dogso = severity >= 1 && clear_chance(m, tackler, victim);   /* fautes de face : le defenseur couvrait */
    if (dogso) {
        /* occasion de but manifeste : rouge ; dans la surface, une tentative de jouer le ballon (pas une
         * glissade par derriere) ne vaut qu'un jaune, le penalty reparant deja l'occasion (loi 12) */
        card = (in_penalty_zone(m, defending, v->x, v->z) && severity < 2) ? 1 : 2;
    } else if (severity >= 2) { float r = rnd(m); card = r < 0.06f ? 2 : r < 0.75f ? 1 : 0; }
    else if (severity == 1 && rnd(m) < (pers_of(t) == PERS_AGGRESSIVE ? 0.22f : 0.12f)) card = 1;
    int accumulated = 0;
    if (!card && stats_of(m, tackler)->fouls >= 3 && stats_of(m, tackler)->fouls % 3 == 0) { card = 1; accumulated = 1; }
    if (card == 1 && t->yellow >= 1) card = 2;
    if (card) {
        stats_of(m, tackler)->cards++;
        m->last_card_player = tackler;
        m->last_card_red = card == 2;
        m->events |= EV_CARD;
        m->stop_events++;
        highlight(m, card == 2 ? HL_RED : HL_YELLOW, tackler);
        if (accumulated) highlight(m, HL_FOULS, tackler);
        if (dogso) highlight(m, HL_DOGSO, tackler);
        if (card == 1) t->yellow++;
        else {
            stats_of(m, tackler)->reds++;
            /* avec les sorties (format officiel) : expulsion definitive, l'equipe finit a un de moins (8.1) ;
             * avec les murets : exclusion temporaire, comme au football de rue */
            if (m->settings.bounds == BOUNDS_OUTS) t->sinbin_timer = SINBIN_FOREVER;
            else t->sinbin_timer = t->yellow >= 1 ? SINBIN_2YELLOW : SINBIN_RED;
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
                if (c >= 0 && c != m->human2) { m->human = c; m->switch_flash = 0.0f; }
            }
        }
    }
    /* avantage : l'equipe qui subit la faute garde le ballon en attaque, l'arbitre laisse jouer */
    if (!dogso && !in_penalty_zone(m, defending, v->x, v->z) && severity < 2 && v->x * attack_dir(m, v->team) > 0.0f) {
        const Ball *bb = &m->ball;
        for (int i = 0; i < m->num_players; i++) {
            const Player *q = &m->players[i];
            if (i == victim || q->team != v->team || q->role != ROLE_FIELD || !active(q) || q->stumble_timer > 0.0f) continue;
            if (dist2d(q->x, q->z, bb->x, bb->z) < 1.8f) {
                if (!card) highlight(m, HL_ADVANTAGE, victim);
                /* l'arbitre attend quelques secondes : si l'avantage ne profite pas, il revient a la faute */
                m->adv_timer = 3.0f;
                m->adv_team = v->team;
                m->adv_victim = victim;
                m->adv_x = clampf(v->x, -m->hl + 1.0f, m->hl - 1.0f);
                m->adv_z = clampf(v->z, -m->hw + 0.5f, m->hw - 0.5f);
                return;
            }
        }
    }
    if (in_penalty_zone(m, defending, v->x, v->z)) {
        float gx = -attack_dir(m, defending) * m->hl;
        start_restart(m, RESTART_PENALTY, v->team, gx + attack_dir(m, defending) * penalty_distance(m), 0.0f, -1);
    } else {
        float x = clampf(v->x, -m->hl + 1.0f, m->hl - 1.0f);
        float z = clampf(v->z, -m->hw + 0.5f, m->hw - 0.5f);
        start_restart(m, RESTART_FREEKICK, v->team, x, z, victim);
    }
}



void ai_shoot(Match *m, int pi)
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
    float s = attack_dir(m, p->team);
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
    float s = attack_dir(m, p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    float shoot_range = (m->has_keeper ? 13.0f : 9.0f) * fmaxf(0.6f, field_scale(m));
    if (pers_of(p) == PERS_FINISHER) shoot_range *= 1.25f;
    if (style_of(m, p->team) == STYLE_DIRECT) shoot_range *= 1.15f;
    if (style_of(m, p->team) == STYLE_POSSESSION) shoot_range *= 0.9f;
    const MatchTeam *mt = &m->teams[p->team];
    shoot_range *= 1.0f + 0.15f * mt->urgency;
    if (mt->phase == TP_BUILD && m->score[p->team] > m->score[1 - p->team] && m->time_left < 30.0f) shoot_range *= 0.8f;
    float od;
    int o = nearest_opponent(m, pi, &od);
    int pressured = od < 2.0f;

    /* une-deux : remise immediate dans la course du joueur qui a fait l'appel */
    if (m->give_go_timer > 0.0f && m->give_go_from >= 0 && m->give_go_from != pi &&
        m->players[m->give_go_from].team == p->team && p->kick_cooldown <= 0.0f) {
        float px, pz;
        pass_lead(m, pi, m->give_go_from, &px, &pz);
        m->give_go_timer = 0.0f;
        if (pass_lane(m, pi, px, pz) > -3.0f) {          /* remise seulement si la ligne est ouverte */
            pass_to_point(m, pi, m->give_go_from, px, pz, 0.3f);
            return;
        }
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
            float px = clampf((tx + q->x) * 0.5f + q->vx * 0.5f, -m->hl + 0.8f, m->hl - 0.8f);
            float pz = clampf((tz + q->z) * 0.5f + q->vz * 0.5f, -m->hw + 0.8f, m->hw - 0.8f);
            if (pass_lane(m, pi, px, pz) > -3.0f) {
                pass_to_point(m, pi, j, px, pz, 0.3f);
                return;
            }
        }
    }
    /* centre depuis le couloir */
    if (fabsf(p->z) > m->hw * 0.55f && p->x * s > m->hl * 0.55f && rnd(m) < 0.04f && try_cross(m, pi)) return;
    int r = choose_receiver(m, pi, 0, 0, 0);
    /* ligne fermee : on garde le ballon (sauf sous pression, ou on tente la moins mauvaise passe) */
    if (r >= 0 && last_receiver_score - (m->players[r].x - p->x) * s < (pressured ? -7.0f : -4.0f)) r = -1;
    /* passe en retrait au gardien (4.1) : presse dans son camp sans solution, on remet au gardien qui relance
     * (avant, le gardien n'etait jamais une option : le defenseur s'enfermait et perdait le ballon) */
    if (r < 0 && pressured && m->has_keeper && p->x * s < -m->hl * 0.15f && rnd(m) < 0.05f) {
        int k = keeper_of(m, p->team);
        Player *g = &m->players[k];
        float kd = dist2d(p->x, p->z, g->x, g->z);
        if (active(g) && kd > 3.0f && kd < 14.0f && b->held_by < 0 && pass_lane(m, pi, g->x, g->z) > -2.0f) {
            pass_to_point(m, pi, k, g->x + attack_dir(m, p->team) * 0.3f, g->z, 0.3f);
            return;
        }
    }
    if (r >= 0) {
        Player *q = &m->players[r];
        float gain = (q->x - p->x) * s;
        float rate;
        if (gain > 3.0f) rate = pressured ? 0.06f : 0.02f;
        else             rate = pressured ? 0.015f : 0.002f;
        if (mt->phase == TP_COUNTER && gain > 3.0f) rate *= 1.8f;   /* contre : on joue vite vers l'avant */
        rate *= pass_rate_factor(m, p);
        if (rnd(m) < rate) {
            float loft = style_of(m, p->team) == STYLE_DIRECT && gain > 8.0f ? 3.5f : 0.5f;
            float px, pz;
            pass_lead(m, pi, r, &px, &pz);
            pass_to_point(m, pi, r, px, pz, loft);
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
        if (q->team != team || q->role == ROLE_GOALKEEPER || i == m->human || i == m->human2 || !active(q)) continue;
        float x = q->home_x * attack_dir(m, team);
        if (x < bx) { bx = x; best = i; }
    }
    return best;
}

float run_speed(const Match *m, const Player *p, float base)
{
    float v = base * (0.85f + 0.3f * A(p, ATTR_SPEED)) * ((p->traits & TRAIT_ROCKET) ? 1.04f : 1.0f);
    if (p->stamina < 0.35f) v *= 0.75f + 0.25f * (p->stamina / 0.35f);
    /* la difficulte joue aux trois quarts sur la vitesse (Legende : +15 %, au lieu de +20 % qui, avec le sprint, donnait 10 m/s) */
    return v * (1.0f + 0.75f * (skill(m, p->team) - 1.0f));
}

/* Sprint de l'IA (4.1) : comme un joueur humain, elle accelere quand l'action le demande et le paie en
 * endurance ; sans reserve, elle trottine. Avant, l'IA ne depassait jamais 6,5 m/s contre 8,5 m/s pour
 * un humain qui sprinte : impossible de rattraper un porteur humain. */
static float ai_sprint(const Match *m, const Player *p, float trot)
{
    if (p->stamina < 0.4f) return run_speed(m, p, trot);
    float f = clampf((p->stamina - 0.4f) / 0.2f, 0.0f, 1.0f);
    return run_speed(m, p, trot + (PLAYER_SPRINT * 0.96f - trot) * f);
}

/* Phase de jeu de chaque equipe : contre-attaque apres une recuperation quand l'adversaire est monte,
 * pressing haut, bloc bas pour garder un avantage, urgence quand on est mene en fin de match. */
static void team_tactics(Match *m, float dt)
{
    const Ball *b = &m->ball;
    float total = m->settings.duration_min * 60.0f;
    for (int t = 0; t < 2; t++) {
        MatchTeam *mt = &m->teams[t];
        float s = attack_dir(m, t);
        int has = (b->controller >= 0 && m->players[b->controller].team == t) || (b->held_by >= 0 && m->players[b->held_by].team == t);
        int diff = m->score[t] - m->score[1 - t];
        float late = total > 0.0f ? 1.0f - m->time_left / total : 0.0f;
        float want = diff < 0 ? clampf((late - 0.55f) * 2.5f, 0.0f, 1.0f) * (diff <= -2 ? 1.0f : 0.8f) : 0.0f;
        if (m->golden_goal) want = 0.5f;
        mt->urgency += (want - mt->urgency) * clampf(dt * 0.8f, 0.0f, 1.0f);
        if (mt->counter_timer > 0.0f) mt->counter_timer -= dt;
        if (has && !mt->had_ball && tactical(m, t)) {
            /* recuperation : si au moins la moitie des adversaires est devant le ballon, on contre */
            int ahead = 0, n = 0;
            for (int i = 0; i < m->num_players; i++) {
                const Player *q = &m->players[i];
                if (q->team == t || q->role != ROLE_FIELD || !active(q)) continue;
                n++;
                if ((q->x - b->x) * s < 0.0f) ahead++;
            }
            if (n >= 2 && ahead * 3 >= n * 2 && b->x * s < 0.0f) {
                mt->counter_timer = 3.0f;
                if (b->controller >= 0) highlight(m, HL_COUNTER, b->controller);
            }
        }
        mt->had_ball = has;
        if (has) mt->phase = mt->counter_timer > 0.0f ? TP_COUNTER : TP_BUILD;
        else {
            mt->counter_timer = 0.0f;
            int ball_high = b->x * s > m->hl * 0.25f;     /* ballon dans le camp adverse */
            if (diff > 0 && late > 0.7f && tactical(m, t)) mt->phase = TP_LOW_BLOCK;
            else if (tactical(m, t) && ball_high && (mt->style == STYLE_PRESSING || mt->urgency > 0.4f ||
                                                     (t == 1 && m->settings.difficulty >= DIFF_LEGEND)))
                mt->phase = TP_PRESS;
            else mt->phase = TP_DEFEND;
        }
    }
}

/* Premier point de la trajectoire du ballon que le joueur peut atteindre a la vitesse sp (sinon le point vise). */
static void receiver_meet(const Match *m, int pi, float sp, float *tx, float *tz)
{
    const Player *p = &m->players[pi];
    const Ball *b = &m->ball;
    float fr = 1.0f;
    *tx = b->target_x; *tz = b->target_z;
    for (int k = 1; k < 16; k++) {
        float t = 0.1f * (float)k;
        fr *= 1.0f - ground_friction(m) * 0.1f;   /* frottement du ballon au sol */
        float px = b->x + b->vx * t * (1.0f + fr) * 0.5f, pz = b->z + b->vz * t * (1.0f + fr) * 0.5f;
        if (fabsf(px) > m->hl || fabsf(pz) > m->hw) break;
        if (dist2d(p->x, p->z, px, pz) < sp * t + 0.4f) { *tx = px; *tz = pz; break; }
    }
}

/* Demarquage (10.0) : autour de sa position de base, le joueur sans ballon cherche un espace libre ou le
 * porteur peut lui donner le ballon (ligne de passe ouverte, adversaires loin, sans se coller a un
 * coequipier ni au porteur). Le choix est revu toutes les 0,3 a 0,7 s (plus souvent pour un joueur qui lit
 * bien le jeu), avec une marge pour ne pas hesiter d'une image a l'autre. */
static float support_score(Match *m, int pi, int carrier, float x, float z, float bx, float bz)
{
    const Player *p = &m->players[pi], *c = &m->players[carrier];
    float s = attack_dir(m, p->team);
    float open = 5.0f;
    for (int j = 0; j < m->num_players; j++) {
        const Player *o = &m->players[j];
        if (!active(o) || j == pi) continue;
        float d = dist2d(o->x, o->z, x, z);
        if (o->team != p->team) { if (o->role == ROLE_FIELD && d < open) open = d; }
        else if (j != carrier && d < 2.5f) open -= (2.5f - d) * 0.8f;   /* pas deux joueurs dans le meme espace */
    }
    float dc = dist2d(c->x, c->z, x, z);
    float score = open * 1.5f + 0.5f * pass_lane(m, carrier, x, z);
    if (dc < 3.0f) score -= (3.0f - dc) * 1.5f;            /* trop pres du porteur : on l'encombre */
    if (dc > 14.0f) score -= (dc - 14.0f) * 0.5f;          /* trop loin pour une passe sure */
    score += 0.12f * (x - c->x) * s;                        /* une option vers l'avant vaut plus */
    score -= 0.15f * dist2d(x, z, bx, bz);                  /* garder son poste */
    if (s * x > m->hl - 1.5f) score -= 2.0f;                /* pas sur la ligne de but */
    return score;
}

#ifndef LANE_W0
#define LANE_W0 0.15f
#endif
#ifndef LANE_W1
#define LANE_W1 0.35f
#endif

static void support_spot(Match *m, int pi, float *tx, float *tz)
{
    Player *p = &m->players[pi];
    const Ball *b = &m->ball;
    int c = b->controller;
    if (c < 0 || c == pi || m->players[c].team != p->team) return;
    float bx = clampf(*tx, -m->hl + 1.5f, m->hl - 1.5f), bz = clampf(*tz, -m->hw + 1.0f, m->hw - 1.0f);
    p->sup_timer -= m->frame_dt;
    if (p->sup_timer <= 0.0f) {
        float q = 0.5f * (A(p, ATTR_PASS) + A(p, ATTR_TECHNIQUE));
        p->sup_timer = 0.3f + 0.4f * (1.0f - q);
        float r = 2.6f * fmaxf(0.8f, field_scale(m));
        float best_x = bx, best_z = bz, best = support_score(m, pi, c, bx, bz, bx, bz);
        /* l'espace choisi la derniere fois, s'il est toujours proche du poste, garde un bonus de 0,5 */
        if (dist2d(p->sup_x, p->sup_z, bx, bz) < r * 1.6f) {
            float keep = support_score(m, pi, c, p->sup_x, p->sup_z, bx, bz) + 0.5f;
            if (keep > best) { best = keep; best_x = p->sup_x; best_z = p->sup_z; }
        }
        for (int k = 0; k < 8; k++) {
            float a = (float)k * 0.7853982f;
            float x = clampf(bx + cosf(a) * r, -m->hl + 1.5f, m->hl - 1.5f);
            float z = clampf(bz + sinf(a) * r, -m->hw + 1.0f, m->hw - 1.0f);
            float sc = support_score(m, pi, c, x, z, bx, bz);
            if (sc > best) { best = sc; best_x = x; best_z = z; }
        }
        p->sup_x = best_x;
        p->sup_z = best_z;
    }
    if (dist2d(p->sup_x, p->sup_z, bx, bz) < 6.0f) { *tx = p->sup_x; *tz = p->sup_z; }
}

static void ai_field_target_raw(Match *m, int pi, float *tx, float *tz, float *speed)
{
    Player *p = &m->players[pi];
    Ball *b = &m->ball;
    float s = attack_dir(m, p->team);
    float k = field_scale(m);
    int st = style_of(m, p->team);

    /* destinataire d'une passe : vient au-devant du ballon, au premier point de sa trajectoire qu'il peut
     * atteindre (avant : milieu entre le point vise et le ballon, souvent coupe par le marqueur) */
    if (pi == b->receiver && b->receiver_timer > 0.0f && b->controller < 0) {
        float sp = ai_sprint(m, p, AI_SPEED * 1.15f);
        receiver_meet(m, pi, sp, tx, tz);
        *speed = sp;
        return;
    }

    /* les plus proches du ballon vont le chercher */
    int first = -1, second = -1;
    float d1 = 1e9f, d2 = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        Player *q = &m->players[i];
        if (q->team != p->team || q->role == ROLE_GOALKEEPER || i == m->human || i == m->human2 || !active(q)) continue;
        float d = dist2d(q->x, q->z, b->x, b->z);
        if (d < d1) { d2 = d1; second = first; d1 = d; first = i; }
        else if (d < d2) { d2 = d; second = i; }
    }
    int team_has_ball = b->controller >= 0 && m->players[b->controller].team == p->team;
    int defending = b->last_team != p->team;
    int chaser = pi == first;
    const MatchTeam *mt = &m->teams[p->team];
    if ((st == STYLE_PRESSING || mt->phase == TP_PRESS) && pi == second && defending) chaser = 1;
    if (pers_of(p) == PERS_AGGRESSIVE && defending && dist2d(p->x, p->z, b->x, b->z) < 4.0f) chaser = 1;

    if (pi == m->press_mate[p->team]) chaser = 1;
    /* appel en profondeur (une-deux, course demandee) */
    if (p->run_timer > 0.0f && team_has_ball && pi != b->controller) {
        *tx = p->run_x; *tz = p->run_z;
        *speed = ai_sprint(m, p, AI_SPEED * 1.25f);
        return;
    }
    if (chaser && !team_has_ball) {
        float trot = AI_SPEED * (mt->phase == TP_PRESS ? 1.14f : 1.1f);
        float bd = dist2d(p->x, p->z, b->x, b->z);
        if (b->controller >= 0) {
            /* porteur adverse : on va au contact, cote but, au lieu de courir a cote de lui */
            Player *c = &m->players[b->controller];
            float own_x = -s * m->hl;
            float gx = own_x - c->x, gz = -c->z, gl = sqrtf(gx * gx + gz * gz) + 0.01f;
            float off = bd > 2.0f ? 0.6f : 0.25f;
            *tx = c->x + c->vx * 0.2f + gx / gl * off;
            *tz = c->z + c->vz * 0.2f + gz / gl * off;
        } else {
            *tx = b->x + b->vx * 0.3f;
            *tz = b->z + b->vz * 0.3f;
        }
        /* sprint pour une course qui compte : ballon dans notre moitie, pressing, ou ballon libre proche */
        int urgent = b->x * s < 0.0f || mt->phase == TP_PRESS || (b->controller < 0 && bd < 8.0f);
        *speed = urgent && bd > 1.2f ? ai_sprint(m, p, trot) : run_speed(m, p, trot);
        return;
    }
    if (pi == b->controller) {
        *tx = s * m->hl;
        *tz = p->z * 0.7f;
        /* adversaire juste devant : le porteur l'evite par le cote le plus libre au lieu de lui foncer dessus
         * (avant, il conduisait droit dans le defenseur et perdait le ballon) */
        float od;
        int o = nearest_opponent(m, pi, &od);
        if (o >= 0 && od < 2.6f && m->players[o].role == ROLE_FIELD) {
            Player *q = &m->players[o];
            float ox = (q->x - p->x) / (od + 0.01f), oz = (q->z - p->z) / (od + 0.01f);
            if (ox * s > 0.35f) {
                float side = oz > 0.0f ? -1.0f : 1.0f;
                if (fabsf(p->z + side * 2.0f) > m->hw - 1.0f) side = -side;   /* pas contre le muret */
                *tx = p->x + s * 1.2f;
                *tz = p->z + side * 2.2f;
            }
        }
        /* contre-attaque : le porteur file vers le but */
        *speed = mt->phase == TP_COUNTER ? ai_sprint(m, p, AI_SPEED) * 0.88f : run_speed(m, p, AI_SPEED * 0.85f);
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
    /* couverture (4.1) : porteur adverse dans notre moitie, ce joueur est le dernier defenseur de champ (hors
     * presseur) : il se place entre le porteur et le but, a distance de tacle, et recule avec lui. Avant, il
     * cherchait un autre attaquant a marquer et laissait le porteur filer seul vers le gardien. */
    if (defending && b->controller >= 0 && m->players[b->controller].team != p->team && b->x * s < m->hl * 0.15f) {
        int cover = -1;
        float cx_best = 1e9f;
        for (int i = 0; i < m->num_players; i++) {
            const Player *q = &m->players[i];
            if (q->team != p->team || q->role != ROLE_FIELD || i == first || i == m->human || i == m->human2 || !active(q))
                continue;
            float x = q->x * s;
            if (x < cx_best) { cx_best = x; cover = i; }
        }
        if (cover == pi) {
            Player *c = &m->players[b->controller];
            float own_x = -s * m->hl;
            float gx = own_x - c->x, gz = -c->z, gl = sqrtf(gx * gx + gz * gz) + 0.01f;
            float gap = clampf(gl * 0.3f, 1.4f, 3.0f);
            *tx = clampf(c->x + gx / gl * gap, -m->hl + 1.0f, m->hl - 1.0f);
            *tz = clampf(c->z + gz / gl * gap, -m->hw + 1.0f, m->hw - 1.0f);
            *speed = (p->x - c->x) * s > -0.5f ? ai_sprint(m, p, AI_SPEED) : run_speed(m, p, AI_SPEED);
            return;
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
            /* suivi des appels (7.0) : l'IA attentive (Difficile, Legende, ou equipe du joueur) lit la course */
            float ox = o->x, oz = o->z;
            if (o->run_timer > 0.0f && (p->team == 0 || m->settings.difficulty >= DIFF_HARD)) {
                ox = o->x * 0.4f + o->run_x * 0.6f;
                oz = o->z * 0.4f + o->run_z * 0.6f;
            }
            float gx = own_x - ox, gz = -oz, gl = sqrtf(gx * gx + gz * gz) + 0.01f;
            float px = ox + gx / gl * 1.2f + (b->x - ox) * 0.08f, pz = oz + gz / gl * 1.2f + (b->z - oz) * 0.08f;
            /* 11.0 : coupe la ligne de passe. Un porteur adverse a portee de passe de l'attaquant marque : le
             * defenseur se decale vers la trajectoire porteur -> attaquant, d'autant plus qu'il lit bien le jeu
             * (Defense), sans lacher le cote but. */
            if (b->controller >= 0 && m->players[b->controller].team != p->team) {
                const Player *c = &m->players[b->controller];
                float cd = dist2d(c->x, c->z, ox, oz);
                if (cd > 2.5f && cd < 14.0f) {
                    float lx = ox + (c->x - ox) * (1.6f / cd), lz = oz + (c->z - oz) * (1.6f / cd);
                    float w = LANE_W0 + LANE_W1 * A(p, ATTR_DEFENSE);
                    px = px * (1.0f - w) + lx * w;
                    pz = pz * (1.0f - w) + lz * w;
                }
            }
            *tx = clampf(px, -m->hl + 1.5f, m->hl - 1.5f);
            *tz = clampf(pz, -m->hw + 1.0f, m->hw - 1.0f);
            /* depasse par l'action (le ballon est plus pres de notre but que lui) : repli au sprint */
            *speed = (p->x - b->x) * s > 1.5f ? ai_sprint(m, p, AI_SPEED * 0.95f) : run_speed(m, p, AI_SPEED * 0.95f);
            return;
        }
    }
    float pace = 0.85f;
    if (!defending) {
        float push = forward ? fmaxf(3.0f, 7.0f * k) : -3.0f * k;
        if (pers_of(p) == PERS_FAST) push += 2.0f;
        if (pers_of(p) == PERS_FINISHER && forward) push += 1.0f;
        if (mt->phase == TP_COUNTER) { push += forward ? 3.5f * k : 2.0f * k; pace = 1.08f; }   /* projection rapide */
        push += mt->urgency * 2.0f * k;                                                       /* tout le monde monte */
        *tx = b->x + s * push + p->home_x * 0.2f;
        *tz = p->home_z * (mt->phase == TP_COUNTER ? 1.5f : 1.3f) + b->z * 0.2f;
        if (team_has_ball) support_spot(m, pi, tx, tz);
    } else {
        float depth = -1.5f * k;
        if (st == STYLE_COUNTER) depth = forward ? 2.0f * k : -3.0f * k;
        if (st == STYLE_COMPACT) depth = -2.5f * k;
        if (st == STYLE_PRESSING) depth = 1.0f * k;
        if (mt->phase == TP_PRESS) { depth += 2.0f * k; pace = 1.0f; }    /* bloc haut */
        if (mt->phase == TP_LOW_BLOCK) depth -= 2.5f * k;                  /* bloc bas */
        depth += mt->urgency * 1.5f * k;
        float tight = st == STYLE_COMPACT || mt->phase == TP_LOW_BLOCK ? 0.45f : 0.7f;
        *tx = p->home_x * 0.8f + b->x * 0.5f + s * depth;
        *tz = p->home_z * tight + b->z * 0.4f;
    }
    *tx = clampf(*tx, -m->hl + 1.5f, m->hl - 1.5f);
    *tz = clampf(*tz, -m->hw + 1.0f, m->hw - 1.0f);
    int beaten = defending && (p->x - b->x) * s > 1.5f;
    *speed = beaten ? ai_sprint(m, p, AI_SPEED * pace) : run_speed(m, p, AI_SPEED * pace);
}

/* Relance de notre gardien (main ou six metres) : le bloc s'ouvre. Les defenseurs s'ecartent vers les
 * couloirs au bord de la surface, les milieux decrochent pour se montrer, les attaquants restent hauts
 * (avant : les defenseurs venaient se coller au gardien et toutes ses relances etaient risquees). */
void buildup_target(const Match *m, int i, float *tx, float *tz)
{
    const Player *p = &m->players[i];
    float s = attack_dir(m, p->team);
    float rel = p->home_x * s / m->hl;          /* -1 pres de notre but, +1 pres du but adverse */
    float side = fabsf(p->home_z) > 0.6f ? signf(p->home_z) : ((i & 1) ? 1.0f : -1.0f);
    float own_x = -s * m->hl;
    if (rel < -0.3f) {
        *tx = own_x + s * m->hl * 0.36f;
        *tz = side * fmaxf(fabsf(p->home_z) * 1.5f, m->hw * 0.6f);
    } else if (rel < 0.15f) {
        *tx = own_x + s * m->hl * 0.72f;
        *tz = p->home_z * 1.25f + side * 1.0f;
    } else {
        *tx = s * m->hl * 0.12f;
        *tz = p->home_z * 1.1f;
    }
    *tx = clampf(*tx, -m->hl + 1.0f, m->hl - 1.0f);
    *tz = clampf(*tz, -m->hw * 0.88f, m->hw * 0.88f);
}

/* Le gardien adverse a le ballon en main : on s'ecarte d'au moins 5 m pour le laisser relancer. */
static void ai_field_target(Match *m, int pi, float *tx, float *tz, float *speed)
{
    ai_field_target_raw(m, pi, tx, tz, speed);
    Ball *b = &m->ball;
    Player *p = &m->players[pi];
    if (b->held_by >= 0 && b->held_by != pi && m->players[b->held_by].team == p->team) {
        buildup_target(m, pi, tx, tz);
        *speed = ai_sprint(m, p, AI_SPEED * 1.1f);   /* on se demarque vite */
        return;
    }
    if (b->held_by < 0 || m->players[b->held_by].team == p->team) return;
    Player *k = &m->players[b->held_by];
    float dx = *tx - k->x, dz = *tz - k->z, d = sqrtf(dx * dx + dz * dz);
    const float keep = 5.5f;
    if (d < keep) {
        if (d < 0.1f) { dx = attack_dir(m, k->team); dz = 0.0f; d = 1.0f; }
        *tx = clampf(k->x + dx / d * keep, -m->hl + 1.0f, m->hl - 1.0f);
        *tz = clampf(k->z + dz / d * keep, -m->hw + 1.0f, m->hw - 1.0f);
    }
}

void set_human(Match *m, int i)
{
    if (i < 0 || i == m->human || i == m->human2 || m->lock_human || m->human < 0) return;   /* pas le joueur de l'autre humain */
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
    float own_x = -attack_dir(m, team) * m->hl;
    int best = -1;
    float best_s = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        const Player *q = &m->players[i];
        if (q->team != team || q->role == ROLE_GOALKEEPER || i == m->human || i == m->human2 || !active(q)) continue;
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
        if (q->team != h->team || q->role == ROLE_GOALKEEPER || i == m->human || i == m->human2 || !active(q)) continue;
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
    if (b->held_by >= 0 && b->held_by == m->human) return;     /* gardien humain ballon en main */
    if (m->players[m->human].role == ROLE_GOALKEEPER) {
        /* relance faite : la main revient a un joueur de champ */
        int c = match_switch_candidate(m);
        if (c >= 0 && c != m->human2) { m->human = c; m->shot_charge = -1.0f; m->events |= EV_SWITCH; }
        return;
    }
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
    if (in->cancel) return;    /* super annulation : pas de changement automatique */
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
    m->stop_events++;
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
    /* but de loin (au-dela de 45 % de la longueur depuis le but adverse) : double avec le theme */
    m->long_goal = (m->settings.modifiers & MOD_LONG_DOUBLE) &&
                   fabsf(b->kick_x - attack_dir(m, scorer_team) * m->hl) > m->hl * 0.9f;
    m->score[scorer_team] += m->long_goal ? 2 : 1;
    m->last_scorer_team = scorer_team;
    m->kickoff_team = 1 - scorer_team;
    m->state = STATE_GOAL;
    m->state_timer = GOAL_PAUSE;
    m->events |= EV_GOAL;
    m->ev_x = b->x;
    m->scorer = -1;
    int k = b->last_kicker;
    /* gardien qui touche le tir sans pouvoir le sortir : le but revient au tireur, pas un contre son camp
     * (11.0 ; avant, le gardien etait note buteur contre son camp) */
    if (k >= 0 && m->players[k].role == ROLE_GOALKEEPER && m->players[k].team != scorer_team &&
        b->prev_kicker >= 0 && m->players[b->prev_kicker].team == scorer_team) {
        k = b->prev_kicker;
        b->last_kicker = k;
        b->prev_kicker = -1;
    }
    if (k >= 0 && m->players[k].team == scorer_team) {
        m->scorer = k;
        stats_of(m, k)->goals++;
        /* tout but est un tir cadre (avant : seulement si le tir etait encore "vivant", d'ou plus de buts que
         * de tirs cadres apres un poteau, une deviation ou un ballon pousse au fond) */
        PlayerStats *ks = stats_of(m, k);
        ks->shots_on++;
        if (ks->shots < ks->shots_on) ks->shots = ks->shots_on;
        int a = b->prev_kicker;
        if (a >= 0 && a != k && m->players[a].team == scorer_team) stats_of(m, a)->assists++;
        if (m->players[k].acro_timer > 0.0f && m->players[k].acro_kind != 3) m->acro_goals[scorer_team]++;
    } else {
        /* contre son camp : le joueur adverse le plus proche celebre */
        m->scorer = nearest_of_team(m, scorer_team, b->x, b->z, 0);
    }
    for (int t = 0; t < 2; t++)
        if (m->score[1 - t] - m->score[t] > m->max_deficit[t]) m->max_deficit[t] = m->score[1 - t] - m->score[t];
    if (m->goal_count < MATCH_GOAL_LOG) {
        int el = (int)((float)m->settings.duration_min * 60.0f - m->time_left);
        if (m->golden_goal && !(m->settings.modifiers & MOD_SUDDEN))   /* prolongation d'une minute */
            el = m->settings.duration_min * 60 + (int)(60.0f - m->time_left);
        m->goal_log[m->goal_count].team = (uint8_t)scorer_team;
        m->goal_log[m->goal_count].squad = (int8_t)(k >= 0 && m->players[k].team == scorer_team ? m->players[k].squad_index : -1);
        m->goal_log[m->goal_count].golden = (uint8_t)(m->golden_goal ? 1 : 0);
        m->goal_log[m->goal_count].sec = (uint16_t)(el < 0 ? 0 : el > 65535 ? 65535 : el);
        m->goal_count++;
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
    static const float restitution[SURFACE_COUNT] = { 0.55f, 0.35f, 0.45f, 0.5f };
    Ball *b = &m->ball;
    float hl = m->hl, hw = m->hw;
    int surf = m->settings.surface < SURFACE_COUNT ? m->settings.surface : 0;
    /* meteo et ballon fou : sol glissant sous la pluie (le ballon file, rebondit moins), poussiere qui freine */
    float fric_k = fric_mod(m);
    float rest_k = m->settings.weather == WEATHER_RAIN ? 0.75f : 1.0f;
    float grav_k = 1.0f;
    if (m->settings.modifiers & MOD_CRAZY_BALL) { rest_k *= 1.45f; grav_k = 0.75f; }

    if (b->receiver_timer > 0.0f) b->receiver_timer -= dt;
    if (b->held_by >= 0) {
        Player *k = &m->players[b->held_by];
        b->x = k->x + attack_dir(m, k->team) * 0.4f;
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
    b->vy -= GRAVITY * grav_k * dt;
    float prev_x = b->x;
    b->x += b->vx * dt;
    b->y += b->vy * dt;
    b->z += b->vz * dt;

    int on_ground = 0;
    if (b->y <= BALL_RADIUS) {
        b->y = BALL_RADIUS;
        if (b->vy < -1.5f) {
            b->vy = -b->vy * fminf(0.85f, restitution[surf] * rest_k);
            /* au rebond le ballon perd aussi de la vitesse horizontale (frottement au contact) */
            static const float keep[SURFACE_COUNT] = { 0.93f, 0.86f, 0.9f, 0.94f };
            b->vx *= keep[surf];
            b->vz *= keep[surf];
            if (surf == SURFACE_DIRT) {   /* rebond irregulier sur la terre */
                b->vx += (rnd(m) - 0.5f) * 0.6f;
                b->vz += (rnd(m) - 0.5f) * 0.6f;
            }
        } else { b->vy = 0.0f; on_ground = 1; }
    }
    float k = on_ground ? (1.0f - surf_friction[surf] * fric_k * dt) : (1.0f - 0.1f * dt);
    b->vx *= k;
    b->vz *= k;
    if (!on_ground) {
        /* trainee de l'air, en carre de la vitesse : une frappe lourde ralentit sur sa fin de course */
        float sp = sqrtf(b->vx * b->vx + b->vy * b->vy + b->vz * b->vz);
        if (sp > 12.0f) {
            float d = 0.004f * (sp - 12.0f) * dt;
            b->vx -= b->vx * d; b->vy -= b->vy * d; b->vz -= b->vz * d;
        }
    } else {
        /* resistance au roulement : decelaration constante, le ballon finit par s'arreter net */
        float sp = sqrtf(b->vx * b->vx + b->vz * b->vz);
        if (sp > 0.0f) {
            float ns = fmaxf(0.0f, sp - 0.3f * fric_k * dt);
            b->vx *= ns / sp; b->vz *= ns / sp;
        }
    }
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
    int pos_team = attack_dir(m, 0) > 0.0f ? 0 : 1;   /* equipe qui attaque vers +x (change a la mi-temps) */
    if (m->settings.bounds == BOUNDS_OUTS) {
        if (fabsf(b->x) > hl + BALL_RADIUS && in_mouth && m->throw_live && b->last_kicker == m->throw_taker &&
            b->last_kicker >= 0) {
            /* but direct sur touche : refuse (8.1). Dans le but adverse : six metres ; dans son propre but : corner */
            int defending = b->x > 0 ? 1 - pos_team : pos_team;
            m->throw_live = 0;
            if (m->players[b->last_kicker].team != defending)
                start_restart(m, RESTART_GOALKICK, defending, signf(b->x) * (hl - 2.0f), 0.0f, -1);
            else
                start_restart(m, RESTART_CORNER, 1 - defending, signf(b->x) * (hl - 0.3f), signf(b->z) * (hw - 0.3f), -1);
            return;
        }
        if (fabsf(b->x) > hl + BALL_RADIUS && in_mouth) { score_goal(m, b->x > 0 ? pos_team : 1 - pos_team); return; }
        if (fabsf(b->z) > hw + BALL_RADIUS) {
            int team = b->last_team >= 0 ? 1 - b->last_team : (b->x > 0.0f ? 1 - pos_team : pos_team);
            start_restart(m, RESTART_THROWIN, team, clampf(b->x, -hl + 0.6f, hl - 0.6f), signf(b->z) * (hw - 0.2f), -1);
            return;
        }
        if (fabsf(b->x) > hl + BALL_RADIUS) {
            int defending = b->x > 0 ? 1 - pos_team : pos_team;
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
            if (fabsf(b->x) > hl + BALL_RADIUS) { score_goal(m, b->x > 0 ? pos_team : 1 - pos_team); return; }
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
    float s = attack_dir(m, p->team);
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    /* 7.0 : retourne ou ciseau sur un ballon a mi-hauteur pres du but adverse */
    {
        float gx0 = s * m->hl;
        float dg0 = dist2d(p->x, p->z, gx0, 0.0f);
        int attacking = (b->last_team == p->team || b->last_was_pass) && p->x * s > 0.0f;
        if (attacking && b->y > 0.95f && b->y < 1.75f && dg0 < 10.0f * fmaxf(0.8f, field_scale(m)) &&
            fabsf(p->z) < m->hw * 0.6f) {
            int wants = best == m->human && cur_in ? (cur_in->shoot || cur_in->shoot_held || (m->ft_player == best && m->ft_kind == 1))
                                                   : rnd(m) < 0.25f * A(p, ATTR_TECHNIQUE);
            if (wants) {
                float facing = sinf(p->face) * s;    /* > 0 : face au but adverse */
                int bicycle = facing < -0.2f;
                float aim = 2.0f;
                if (best == m->human && cur_in && cur_in->move_z * cur_in->move_z > 0.04f)
                    aim = clampf(cur_in->move_z * 1.4f * s, -1.0f, 1.0f) * s;
                shoot_aimed(m, best, aim, 0.7f, 0);
                rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * (bicycle ? 0.35f : 0.22f) * (1.3f - A(p, ATTR_TECHNIQUE)));
                p->kick_type = KICK_VOLLEY;
                p->acro_kind = bicycle ? 1 : 2;
                p->acro_timer = ACRO_ANIM;
                p->kick_cooldown = 0.9f;
                p->stumble_timer = 0.0f;
                highlight(m, bicycle ? HL_BICYCLE : HL_SCISSORS, best);
                if (best == m->human) m->shot_charge = -1.0f;
                return;
            }
        }
    }
    /* receveur d'une passe aerienne de son equipe, sans adversaire au contact : amorti de la poitrine ou de
     * la tete selon sa technique (9.0 ; avant, au-dessus de 1,35 m il remettait de la tete ou degageait au
     * hasard, et la passe etait perdue) */
    int cushion = 0;
    if (b->last_was_pass && b->last_team == p->team && b->y <= 2.0f) {
        float od = 9.0f;
        for (int j = 0; j < m->num_players; j++) {
            const Player *o = &m->players[j];
            if (o->team != p->team && active(o)) od = fminf(od, dist2d(o->x, o->z, p->x, p->z));
        }
        float qc = A(p, ATTR_CONTROL);
        float ok = 0.45f + 0.5f * qc - (b->y > 1.35f ? 0.15f : 0.0f) - (od < 1.5f ? 0.3f * (1.5f - od) / 1.5f : 0.0f) -
                   0.02f * fmaxf(0.0f, spd - 9.0f);
        cushion = b->y > 1.35f && rnd(m) < ok;
        if (!cushion && b->y <= 1.35f) cushion = spd < 13.0f + 5.0f * qc;
    }
    if (cushion || (b->y <= 1.35f && spd < 13.0f + 5.0f * A(p, ATTR_CONTROL))) {
        /* amorti de la poitrine : le ballon retombe au pied */
        if (b->last_was_pass && b->last_team == p->team && b->last_kicker >= 0 && b->last_kicker != best)
        {
            stats_of(m, b->last_kicker)->passes_ok++;   /* passe aerienne amortie : reussie */
            b->last_was_pass = 0;                       /* pas comptee une seconde fois au controle */
        }
        p->acro_kind = 3;
        p->acro_timer = CHEST_ANIM;
        b->vx = p->vx * 0.8f + sinf(p->face) * 1.0f;
        b->vz = p->vz * 0.8f + cosf(p->face) * 1.0f;
        b->vy = -1.0f;
        b->curl = 0.0f;
        if (b->last_kicker != best) b->prev_kicker = b->last_kicker;
        b->last_kicker = best;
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
        m->shot_taker = best;
        stats_of(m, best)->shots++;
        m->events |= EV_CHANCE;
    } else {
        int r = choose_receiver(m, best, s, 0.0f, 0);
        int own_pass = b->last_was_pass && b->last_team == p->team;
        if (r >= 0 && (own_pass || rnd(m) < 0.5f)) {
            Player *q = &m->players[r];
            kick(m, best, q->x - p->x, q->z - p->z, fminf(11.0f, 4.0f + dist2d(q->x, q->z, p->x, p->z) * 0.7f), 3.0f);
            /* remise de la tete apres une passe de son equipe : une passe tentee ; sur un ballon adverse,
             * c'est un degagement de la tete vers un partenaire, pas une passe (11.0) */
            b->last_was_pass = own_pass;
            b->receiver = own_pass ? r : -1;
            if (own_pass) stats_of(m, best)->passes++;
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
    float s = attack_dir(m, p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    if (dg > 11.0f * fmaxf(0.8f, field_scale(m)) || fabsf(p->z) > m->hw * 0.7f) return 0;
    int wants = pi == m->human && cur_in ? (cur_in->shoot || cur_in->shoot_held || (m->ft_player == pi && m->ft_kind == 1))
                                         : rnd(m) < 0.45f;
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

/* Jeu en une touche au sol (8.0) : reprise directe (tap-in), passe ou lob instantanes a la reception.
 * Humain : demande enregistree avant l'arrivee du ballon (Carre / Croix / Rond) ou Carre maintenu.
 * IA : reprise automatique pres du but sur une passe ou un centre d'un coequipier. */
static int try_first_time(Match *m, int pi)
{
    Ball *b = &m->ball;
    Player *p = &m->players[pi];
    if (b->y >= 0.3f || p->role == ROLE_GOALKEEPER || m->setpiece || m->so_live) return 0;
    if (b->last_team != p->team || b->last_kicker == pi) return 0;
    float s = attack_dir(m, p->team);
    float dg = dist2d(p->x, p->z, s * m->hl, 0.0f);
    float k = fmaxf(0.8f, field_scale(m));
    int kind = 0;
    float ax = sinf(p->face), az = cosf(p->face);
    if (pi == m->human || pi == m->human2) {
        if (m->ft_player == pi && m->ft_timer > 0.0f) {
            kind = m->ft_kind;
            if (m->ft_x * m->ft_x + m->ft_z * m->ft_z > 0.04f) { ax = m->ft_x; az = m->ft_z; }
        } else if (pi == m->human && cur_in && cur_in->shoot_held && dg < 20.0f * k) {
            kind = 1;
        }
    } else if (b->last_was_pass && dg < 9.0f * k && fabsf(p->z) < m->goal_hw * 2.6f && p->x * s > 0.0f) {
        float ch = 0.35f + 0.4f * A(p, ATTR_SHOT) + (dg < 5.0f * k ? 0.25f : 0.0f);
        if (rnd(m) < ch) kind = 1;
    }
    if (!kind) return 0;
    m->ft_player = -1;
    m->ft_timer = 0.0f;
    m->shot_charge = -1.0f;
    if (kind == 1) {
        float aim = 2.0f;
        float al = sqrtf(ax * ax + az * az);
        if ((pi == m->human || pi == m->human2) && al > 0.2f && fabsf(az / al) > 0.25f)
            aim = clampf(az / al * 1.4f * s, -1.0f, 1.0f) * s;
        /* plus on est pres, plus on place ; de loin, on frappe fort */
        float charge = dg < 7.0f * k ? 0.66f : 0.8f;
        shoot_aimed(m, pi, aim, charge, dg < 3.5f * k ? 1 : 0);
        rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 0.10f * (1.3f - A(p, ATTR_TECHNIQUE)));
        highlight(m, HL_VOLLEY, pi);
    } else {
        int r = choose_receiver(m, pi, ax, az, m->assist_pass == 2 ? 0 : 1);
        if (r < 0) r = choose_receiver(m, pi, 0, 0, 0);
        if (r < 0) return 0;
        Player *q = &m->players[r];
        float tx = clampf(q->x + q->vx * 0.4f + s * (kind == 3 ? 3.0f : 1.0f), -m->hl + 1.0f, m->hl - 1.0f);
        float tz = clampf(q->z + q->vz * 0.4f, -m->hw + 1.0f, m->hw - 1.0f);
        pass_to_point(m, pi, r, tx, tz, kind == 3 ? 5.0f : 0.3f);
        rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 0.12f * (1.2f - A(p, ATTR_PASS)));
        if (pi == m->human) set_human(m, r);
    }
    return 1;
}

/* Le ballon touche un joueur trop vite pour etre controle : il est devie, sans revenir vers le tireur. */
static void deflect_ball(Match *m, int pi)
{
    Ball *b = &m->ball;
    Player *p = &m->players[pi];
    rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 1.6f);
    b->vx *= 0.55f; b->vz *= 0.55f;
    /* un gardien touche par le ballon ne le devie jamais vers son propre but */
    if (p->role == ROLE_GOALKEEPER && b->vx * attack_dir(m, p->team) < 0.0f) b->vx = -b->vx;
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

/* Controle oriente (7.0) : a la reception, le joueur humain qui tient une direction oriente sa premiere
 * touche ; avec R, il pousse le ballon loin dans sa course (plus risque, plus rapide). */
static void oriented_control(Match *m, int ci)
{
    Ball *b = &m->ball;
    Player *c = &m->players[ci];
    if (ci != m->human || !cur_in || m->setpiece || m->so_live) return;
    if (m->oriented_timer > 0.0f && m->oriented_player == ci) return;
    float mx = cur_in->move_x, mz = cur_in->move_z, l = sqrtf(mx * mx + mz * mz);
    if (l < 0.35f) return;
    mx /= l; mz /= l;
    float ctl = A(c, ATTR_CONTROL);
    /* demi-tour complet : plus difficile, la touche est moins propre */
    float turn = mx * sinf(c->face) + mz * cosf(c->face);
    m->oriented_player = ci;
    m->oriented_timer = 0.7f;
    c->face = atan2f(mx, mz);
    if (cur_in->sprint && c->stamina > 0.1f) {
        float push = (5.5f + 2.5f * ctl) * (turn < -0.3f ? 0.8f : 1.0f);
        b->vx = mx * push; b->vz = mz * push; b->vy = 0.0f;
        rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 0.35f * (1.1f - ctl));
        b->controller = -1;
        c->kick_cooldown = 0.18f;
        c->vx = mx * fmaxf(4.0f, sqrtf(c->vx * c->vx + c->vz * c->vz));
        c->vz = mz * fmaxf(4.0f, sqrtf(c->vx * c->vx + c->vz * c->vz));
        highlight(m, HL_ORIENTED, ci);
    } else {
        /* touche courte : ballon place devant le pied, dans la nouvelle direction */
        b->vx = mx * 2.2f + c->vx * 0.3f;
        b->vz = mz * 2.2f + c->vz * 0.3f;
        b->vy = 0.0f;
    }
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
        /* ballon frappe qui s'eloigne deja du joueur : il ne peut plus l'attraper (avant, un adversaire place a
         * cote du passeur captait le ballon des la premiere image) */
        {
            float bvx = b->vx, bvz = b->vz, bs = bvx * bvx + bvz * bvz;
            if (i != m->last_controller && i != b->receiver && bs > 36.0f && d > 0.25f && ((p->x - b->x) * bvx + (p->z - b->z) * bvz) < -0.15f * sqrtf(bs) * d)
                continue;
        }
        /* interception : sur une passe adverse, un defenseur attentif allonge la jambe ; un seul essai par
         * defenseur et par passe (avant : un tirage a chaque image, soit 60 essais par seconde) */
        if (b->last_was_pass && b->last_team != p->team && b->y < 0.6f && !(b->inter_mask & (1u << i))) {
            float ir = radius * (1.25f + 0.45f * A(p, ATTR_DEFENSE)) * (p->jockey ? 1.15f : 1.0f);
            /* aussi a portee directe (9.0) : un defenseur colle sur la ligne ne capte plus d'office une passe
             * appuyee ; il la coupe ou la manque sur un seul essai, puis la recupere si elle meurt dans ses pieds */
            if (d < ir) {
                if (interceptor < 0 || d < dist2d(m->players[interceptor].x, m->players[interceptor].z, b->x, b->z))
                    interceptor = i;
                continue;
            }
        }
        if (d < radius && d < best) { best = d; b->controller = i; }
    }

    if (b->controller < 0 && interceptor >= 0) {
        Player *p = &m->players[interceptor];
        b->inter_mask |= 1u << interceptor;
        float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
        float clean = clampf(0.25f + 0.55f * A(p, ATTR_DEFENSE) + 0.2f * A(p, ATTR_CONTROL) - spd * 0.02f, 0.1f, 0.9f);
        /* essai unique a l'entree dans la zone : la chance depend de l'ecart entre la trajectoire et le joueur */
        float vl = spd + 0.01f;
        float lat = fabsf((p->x - b->x) * b->vz - (p->z - b->z) * b->vx) / vl;
        float ir = CONTROL_RADIUS * (0.85f + 0.3f * A(p, ATTR_CONTROL)) * (1.25f + 0.45f * A(p, ATTR_DEFENSE));
        float closeness = clampf(1.15f - lat / (ir + 0.01f), 0.25f, 1.0f);
        /* passe precise et appuyee d'un bon passeur : plus dure a couper */
        float qp = b->last_kicker >= 0 ? A(&m->players[b->last_kicker], ATTR_PASS) : 0.5f;
        float chance = (0.35f + 0.45f * A(p, ATTR_DEFENSE)) * skill(m, p->team) * closeness *
                       (1.6f - 1.1f * qp) * clampf(1.25f - 0.025f * spd, 0.6f, 1.1f);
        if (rnd(m) < chance) {
            stats_of(m, interceptor)->interceptions++;
            m->q_inter[1 - p->team]++;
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
                if (v->vx * v->vx + v->vz * v->vz > 49.0f) p_ok += 0.08f;   /* porteur lance : touche longue */
                if (t->traits & TRAIT_WALL) p_ok += 0.1f;
                won = rnd(m) < clampf(p_ok, 0.15f, 0.92f);
                /* tacle par derriere : le tacleur est dans le dos du porteur (position, et non plus simple regard
                 * parallele, qui comptait aussi les duels cote a cote) */
                float tvx = t->x - v->x, tvz = t->z - v->z, tvd = sqrtf(tvx * tvx + tvz * tvz) + 0.01f;
                float dot = -(tvx * sinf(v->face) + tvz * cosf(v->face)) / tvd;
                if (!won) {
                    t->tackle_timer = 0.0f;
                    t->kick_cooldown = slide ? 0.9f : 0.5f;  /* tacle rate : le defenseur est hors du coup */
                    if (slide) { t->stumble_timer = 0.5f; t->stumble_dir = -1.0f; }
                    if (m->settings.fouls) {
                        /* par derriere : souvent faute ; de face, un tacle debout rate est rarement siffle */
                        float p_foul = dot > 0.4f ? 0.65f : (slide ? 0.3f : 0.1f);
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
        int pk = b->last_kicker, pwas = b->last_was_pass && b->last_team == c->team;
        if (b->controller != m->last_controller && (try_volley(m, b->controller) || try_first_time(m, b->controller))) {
            /* passe jouee en une touche par le coequipier : elle est reussie (9.0 ; avant, non comptee) */
            if (pwas && pk >= 0 && pk != b->controller) stats_of(m, pk)->passes_ok++;
            b->controller = -1;
        } else if (spd > limit && b->last_team != c->team) {
            m->q_deflect[c->team]++;
            deflect_ball(m, b->controller);
            b->controller = -1;
        } else if (b->controller != m->last_controller && b->last_team == c->team && b->last_kicker != b->controller) {
            /* qualite de la premiere touche (9.0) : un ballon rapide, un receveur presse ou un sol mouille font
             * rater le controle d'un joueur moyen ; un bon technicien amortit presque tout */
            float qc = A(c, ATTR_CONTROL);
            float bad = (spd - (3.5f + 15.0f * qc)) * 0.06f + pressure_on(m, b->controller) * 0.25f * (1.0f - qc) +
                        (m->settings.weather == WEATHER_RAIN ? 0.04f : 0.0f) - ((c->traits & TRAIT_DRIBBLER) ? 0.03f : 0.0f);
            if (rnd(m) < clampf(bad, 0.0f, 0.7f)) {
                m->q_heavy[c->team]++;
                deflect_ball(m, b->controller);
                b->vx *= 0.7f; b->vz *= 0.7f;
                b->controller = -1;
            }
        }
    }
    if (b->controller >= 0 && b->controller != m->last_controller && b->controller == m->offside_player &&
        b->last_was_pass && b->last_team == m->players[b->controller].team) {
        /* hors-jeu : coup franc indirect pour l'adversaire a l'endroit du receveur */
        Player *c = &m->players[b->controller];
        int t = 1 - c->team;
        m->offsides[c->team]++;
        m->offside_player = -1;
        highlight(m, HL_OFFSIDE, b->controller);
        m->last_controller = -1;
        start_restart(m, RESTART_FREEKICK, t, clampf(c->x, -m->hl + 1.0f, m->hl - 1.0f),
                      clampf(c->z, -m->hw + 0.8f, m->hw - 0.8f), -1);
        return;
    }
    if (b->controller >= 0) m->throw_live = 0;
    if (b->controller >= 0 && b->controller != m->last_controller) {
        Player *c = &m->players[b->controller];
        if (b->controller != m->offside_player) m->offside_player = -1;
        if (b->last_was_pass && b->last_kicker >= 0 && m->players[b->last_kicker].team == c->team &&
            b->last_kicker != b->controller)
            stats_of(m, b->last_kicker)->passes_ok++;
        b->last_was_pass = 0;
        b->receiver = -1;
        b->curl = 0.0f;
        m->shot_live = 0;
        m->events |= EV_TOUCH;
        m->ev_x = b->x;
        oriented_control(m, b->controller);
    }
    m->last_controller = b->controller;
}

/* Centre (R + Rond depuis un couloir) : ballon leve vers le coequipier le mieux place devant le but. */
int try_cross(Match *m, int pi)
{
    Player *p = &m->players[pi];
    float s = attack_dir(m, p->team);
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
    float acc = (1.0f - A(p, ATTR_PASS)) * 0.12f * ((p->traits & TRAIT_VISION) ? 0.7f : 1.0f);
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

/* Relance du gardien (8.0) : on cherche un partenaire demarque, de preference ecarte sur un cote ; dans
 * l'axe de sa propre moitie, il faut qu'il soit tres libre. Sinon, degagement long vers le cote le moins
 * garni, dans la zone de l'attaquant le plus haut. hand : ballon a la main (lancer possible). */
void keeper_distribute(Match *m, int i, int hand)
{
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    float s = attack_dir(m, p->team);
    int best = -1;
    float bs = -1e9f;
    for (int j = 0; j < m->num_players; j++) {
        Player *q = &m->players[j];
        if (q->team != p->team || j == i || q->role != ROLE_FIELD || !active(q)) continue;
        float d = dist2d(p->x, p->z, q->x, q->z);
        if (d < 4.0f || d > 30.0f) continue;
        float open = 1e9f;
        for (int k = 0; k < m->num_players; k++) {
            Player *o = &m->players[k];
            if (o->team == p->team || !active(o)) continue;
            float od = dist2d(o->x, o->z, q->x, q->z);
            if (od < open) open = od;
        }
        float own_half = q->x * s < 0.0f;
        int central = fabsf(q->z) < m->hw * 0.35f;
        float need = central && own_half ? 7.0f : 4.0f;
        if (open < need) continue;
        float sc = fminf(open, 10.0f) + pass_lane(m, i, q->x, q->z) * 1.5f + (central ? -3.0f : 1.5f) +
                   q->x * s * 0.08f;
        if (sc > bs) { bs = sc; best = j; }
    }
    p->kick_cooldown = 1.0f;
    if (best >= 0 && bs > 2.0f) {
        Player *q = &m->players[best];
        float px, pz;
        pass_lead(m, i, best, &px, &pz);
        float d = dist2d(p->x, p->z, px, pz);
        if (hand && d < 16.0f) {
            /* lancer a la main, a ras du sol et tendu */
            p->keeper_action = GK_THROW;
            p->action_timer = 0.4f;
            pass_to_point(m, i, best, px, pz, 0.6f);
            b->vx *= 1.1f; b->vz *= 1.1f;
        } else {
            pass_to_point(m, i, best, px, pz, d > 15.0f ? 4.5f : 0.4f);
        }
        (void)q;
        return;
    }
    /* degagement long (11.0) : vers le partenaire du camp adverse le plus libre (avant : toujours le plus haut,
     * meme marque, 12 % de reussite), dans l'espace qui l'eloigne de son marqueur ; sans partenaire dans le
     * camp adverse, degagement vers le cote le moins garni (ce n'est pas une passe) */
    int fw = -1;
    float fbest = -1e9f, fx = 0.0f;
    for (int j = 0; j < m->num_players; j++) {
        Player *q = &m->players[j];
        if (q->team != p->team || q->role != ROLE_FIELD || !active(q) || q->x * s <= 0.0f) continue;
        float od = 6.0f;
        for (int k = 0; k < m->num_players; k++) {
            const Player *o = &m->players[k];
            if (o->team == p->team || !active(o)) continue;
            float d = dist2d(o->x, o->z, q->x, q->z);
            if (d < od) od = d;
        }
        float sc = od + 0.12f * q->x * s;
        if (sc > fbest) { fbest = sc; fw = j; fx = q->x * s; }
    }
    float side = 0.0f;
    for (int k = 0; k < m->num_players; k++)
        if (m->players[k].team != p->team && active(&m->players[k])) side += m->players[k].z;
    float tz = (side > 0.0f ? -1.0f : 1.0f) * m->hw * 0.55f;
    float tx = s * m->hl * 0.25f;
    if (fw >= 0) {
        const Player *q = &m->players[fw];
        float od;
        int o = nearest_opponent(m, fw, &od);
        tx = q->x; tz = q->z;
        if (o >= 0 && od < 4.0f) {   /* dans l'espace, a l'oppose du marqueur */
            const Player *mk = &m->players[o];
            tx += (q->x - mk->x) / (od + 0.01f) * 1.2f;
            tz += (q->z - mk->z) / (od + 0.01f) * 1.2f;
        }
        tx = clampf(tx, -m->hl + 2.0f, m->hl - 2.0f);
        tz = clampf(tz, -m->hw + 2.0f, m->hw - 2.0f);
    }
    float dx = tx - p->x, dz = tz - p->z, dl = sqrtf(dx * dx + dz * dz) + 0.01f;
    float pw = clampf(dl * 0.62f + 6.0f, 13.0f, 21.0f) * (0.92f + 0.12f * A(p, ATTR_POWER));
    float t = dl / (pw * 0.8f);
    kick(m, i, dx, dz, pw, clampf(0.5f * GRAVITY * t * 0.8f, 4.0f, 9.0f));
    rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 0.18f);
    (void)fx;
    if (fw >= 0) {
        b->receiver = fw; b->receiver_timer = 2.5f; b->target_x = tx; b->target_z = tz;
        b->last_was_pass = 1;
        stats_of(m, i)->passes++;   /* relance longue vers un partenaire : passe tentee (10.0) */
    } else {
        b->last_was_pass = 0;
    }
}

/* Commandes du joueur humain (prereglage A : Carre tir/tacle, Croix passe/jockey, Rond profondeur/pressing,
 * Triangle geste, R sprint/modificateur, L changement/modificateur). */
/* Receveur d'une passe humaine selon l'assistance : assistee (cone large), semi (cone serre), manuelle (aucun). */
static int human_receiver(Match *m, int i, float ax, float az)
{
    if (m->assist_pass == 2) return -1;
    return choose_receiver(m, i, ax, az, m->assist_pass == 1 ? 2 : 1);
}

/* Ballon libre joue par un coequipier qui arrive vers le joueur (passe, centre, corner, touche). */
static int own_ball_coming(const Match *m, int i)
{
    const Ball *b = &m->ball;
    const Player *p = &m->players[i];
    if (b->controller >= 0 || b->held_by >= 0 || b->last_team != p->team || b->last_kicker == i) return 0;
    if (b->receiver == i && b->receiver_timer > 0.0f) return 1;
    float dx = p->x - b->x, dz = p->z - b->z, d = sqrtf(dx * dx + dz * dz);
    float v = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (d > 25.0f || v < 3.0f) return 0;
    /* le ballon se dirige vers lui (cone d'environ 35 degres) */
    return (b->vx * dx + b->vz * dz) > 0.8f * v * d;
}

/* Gardien humain ballon en main (8.0) : il se deplace dans sa surface et relance comme il veut.
 * Croix : lancer a la main / passe vers le stick ; Rond : passe longue lobee vers le stick ;
 * Carre : degagement de volee loin devant (dans la direction du stick) ; sans action, relance auto. */
static void keeper_human(Match *m, int i, const InputState *in, float *dirx, float *dirz, float *speed, float dt)
{
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    float s = attack_dir(m, p->team);
    float mx = in->move_x, mz = in->move_z, ml = sqrtf(mx * mx + mz * mz);
    *dirx = *dirz = 0.0f;
    *speed = 2.6f;
    if (ml > 0.2f) {
        float nx = p->x + mx / ml * 0.5f, nz = p->z + mz / ml * 0.5f;
        if (in_penalty_zone(m, p->team, nx, nz)) { *dirx = mx; *dirz = mz; }
        p->face = atan2f(mx, mz);
    }
    float ax = ml > 0.2f ? mx / ml : s, az = ml > 0.2f ? mz / ml : 0.0f;
    b->hold_timer -= dt;
    int r = -1, done = 0;
    if (in->pass || in->lob) {
        r = human_receiver(m, i, ax, az);
        if (r < 0) r = choose_receiver(m, i, ax, az, 1);
        if (r < 0) r = choose_receiver(m, i, 0, 0, 0);
        if (r >= 0) {
            float px, pz;
            pass_lead(m, i, r, &px, &pz);
            b->held_by = -1;
            if (in->pass && dist2d(p->x, p->z, px, pz) < 18.0f) {
                p->keeper_action = GK_THROW;
                p->action_timer = 0.4f;
                pass_to_point(m, i, r, px, pz, 0.6f);
                b->vx *= 1.1f; b->vz *= 1.1f;
            } else {
                pass_to_point(m, i, r, px, pz, in->lob ? 5.5f : 2.5f);
            }
            done = 1;
        }
    } else if (in->shoot) {
        /* degagement de volee : loin, haut, vers le stick (devant par defaut) */
        b->held_by = -1;
        if (ax * s < 0.2f) { ax = s * 0.8f; az = az >= 0.0f ? 0.6f : -0.6f; }
        float pw = 19.0f * (0.92f + 0.12f * A(p, ATTR_POWER));
        kick(m, i, ax, az, pw, 8.0f);
        rotate(&b->vx, &b->vz, (rnd(m) - 0.5f) * 0.15f);
        done = 1;
    } else if (b->hold_timer <= 0.0f) {
        b->held_by = -1;
        keeper_distribute(m, i, 1);
        r = b->receiver;
        done = 1;
    }
    if (!done) return;
    p->kick_cooldown = 1.0f;
    *dirx = *dirz = 0.0f;
    if (r < 0 || r == i) r = match_switch_candidate(m);
    if (r >= 0 && r != m->human2) { m->human = r; m->shot_charge = -1.0f; m->events |= EV_SWITCH; }
}

void human_actions(Match *m, int i, const InputState *in, float *dirx, float *dirz, float *speed, int *skip)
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
        if (b->controller == i) *speed *= 0.92f;   /* balle au pied, on sprinte un peu moins vite */
    }

    /* destinataire d'une passe, stick au neutre : il va au-devant du ballon tout seul (8.0) ; une direction
     * tenue reprend la main (appel en profondeur, decrochage...) */
    if (!moving && b->receiver == i && b->receiver_timer > 0.0f && b->controller < 0 && b->held_by < 0) {
        float sp = in->sprint && p->stamina > 0.0f ? sprint : base * 1.05f;
        float tx, tz;
        receiver_meet(m, i, sp, &tx, &tz);
        float dx = tx - p->x, dz = tz - p->z, dl = sqrtf(dx * dx + dz * dz);
        if (dl > 0.25f) { *dirx = dx / dl; *dirz = dz / dl; *speed = sp; }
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
        if (in->cancel) {
            /* L + R : super annulation. La frappe en preparation est abandonnee et le joueur arrete le
             * ballon sous la semelle, pour repartir dans la direction voulue. */
            m->shot_charge = -1.0f;
            *speed = moving ? base * 0.45f : 0.0f;
            dribble(m, i);
            return;
        }
        if (in->shoot && m->shot_charge < 0.0f) m->shot_charge = 0.0f;   /* debut de la jauge */
        if (m->shot_charge >= 0.0f) {
            /* maintenir pour charger, relacher pour tirer ; tir automatique jauge pleine */
            if (in->pass && p->skill_cooldown <= 0.0f) {
                /* feinte de frappe (7.0) : tir arme puis passe pendant la charge, le joueur s'arrete et repart */
                m->shot_charge = -1.0f;
                do_skill_type(m, i, *dirx, *dirz, SKILL_FAKE);
                highlight(m, HL_FAKE_SHOT, i);
                if (p->skill_timer > 0.0f) *skip = 1;
                return;
            }
            if (in->shoot_held && m->shot_charge < 1.0f) {
                m->shot_charge = fminf(1.0f, m->shot_charge + m->frame_dt * 1.7f);
                *speed *= 0.8f;
                dribble(m, i);
            } else {
                /* visee au relachement : stick vers le cadre ; L = pique, R = tir place enroule */
                float s = attack_dir(m, p->team);
                float aim = 2.0f;
                float lim = m->assist_shot ? 1.4f : 1.0f;   /* manuelle : on peut viser a cote */
                if (moving && ax * s > 0.05f) {
                    float t = (s * m->hl - b->x) / ax;
                    aim = clampf((b->z + az * t) / (m->goal_hw - 0.3f), -lim, lim);
                } else if (moving) {
                    aim = clampf(az * s * 1.5f, -lim, lim) * s;
                }
                if (!moving) {
                    float t = (s * m->hl - b->x) / (fabsf(fx) > 0.05f ? fx : s * 0.05f);
                    if (fx * s > 0.05f) aim = clampf((b->z + fz * t) / (m->goal_hw - 0.3f), -lim, lim);
                }
                if (m->assist_shot && aim > 1.5f) aim = clampf(b->z / (m->goal_hw - 0.3f), -lim, lim);   /* droit devant */
                int mode = in->switch_held ? 2 : (in->sprint ? 1 : 0);
                shoot_aimed(m, i, aim, m->shot_charge, mode);
                m->shot_charge = -1.0f;
            }
        } else if (in->pass) {
            int r = human_receiver(m, i, ax, az);
            if (r >= 0) {
                Player *q = &m->players[r];
                float px, pz;
                pass_lead(m, i, r, &px, &pz);
                pass_to_point(m, i, r, px, pz, 0.5f);
                if (in->switch_held) {
                    /* L + Croix : une-deux, on garde le passeur qui part dans l'espace */
                    float s = attack_dir(m, p->team);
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
                kick(m, i, ax, az, m->assist_pass == 2 ? 13.0f : 11.0f, 0.5f);
            }
        } else if (in->cross && in->switch_held) {
            /* L + centre (7.0) : appel en profondeur commande, le coequipier le mieux place part dans le dos
             * de la defense sans que le porteur lache le ballon */
            float sd = attack_dir(m, p->team);
            int best = -1;
            float bs = -1e9f;
            for (int j = 0; j < m->num_players; j++) {
                Player *q = &m->players[j];
                if (j == i || q->team != p->team || q->role != ROLE_FIELD || !active(q) || j == m->human2) continue;
                float sc = q->x * sd - fabsf(q->z - p->z) * 0.3f;
                if (sc > bs) { bs = sc; best = j; }
            }
            if (best >= 0) {
                Player *q = &m->players[best];
                q->run_timer = 2.6f;
                q->run_x = clampf(q->x + sd * 9.0f, -m->hl + 2.0f, m->hl - 2.0f);
                q->run_z = clampf(q->z * 0.7f, -m->hw + 1.5f, m->hw - 1.5f);
                highlight(m, HL_RUN_CALL, best);
            }
            dribble(m, i);
        } else if (in->cross) {
            /* centre depuis un couloir, sinon passe lobee dans la direction visee (manuel : toujours vise) */
            if (m->assist_pass != 2 && try_cross(m, i)) {
                /* la main passe au joueur vise par le centre (avant : on gardait le centreur) */
                if (b->receiver >= 0) set_human(m, b->receiver);
            } else {
                int r = human_receiver(m, i, ax, az);
                if (r >= 0) {
                    Player *q = &m->players[r];
                    pass_to_point(m, i, r, q->x + q->vx * 0.6f, q->z + q->vz * 0.6f, 7.0f);
                    set_human(m, r);
                } else {
                    kick(m, i, ax, az, m->assist_pass == 2 ? 14.0f : 11.0f, 7.0f);
                }
            }
        } else if (in->lob) {
            /* passe en profondeur dans la course d'un coequipier ; L + : lobee par-dessus la defense */
            int lofted = in->switch_held;
            int r = human_receiver(m, i, ax, az);
            if (r < 0 && m->assist_pass == 0) r = choose_receiver(m, i, 0, 0, 0);
            if (r >= 0) {
                Player *q = &m->players[r];
                float s = attack_dir(m, p->team);
                float lead = lofted ? 5.0f : 4.0f;
                float tx = clampf(q->x + s * lead + q->vx * 0.5f, -m->hl + 1.0f, m->hl - 1.0f);
                float tz = clampf(q->z + q->vz * 0.5f, -m->hw + 1.0f, m->hw - 1.0f);
                pass_to_point(m, i, r, tx, tz, lofted ? 5.5f : 0.3f);
                set_human(m, r);
            } else {
                kick(m, i, ax, az, m->assist_pass == 2 ? 15.0f : 12.0f, lofted ? 5.5f : 0.3f);
            }
        } else if (in->skill && p->skill_cooldown <= 0.0f && p->stamina >= 0.15f) {
            do_skill_type(m, i, *dirx, *dirz, skill_kind(m, i, *dirx, *dirz, in->sprint));
            if (p->skill_timer > 0.0f) *skip = 1;
        } else {
            dribble(m, i);
        }
    } else if ((in->shoot || in->pass || in->lob) && !in->slide && own_ball_coming(m, i)) {
        /* ballon d'un coequipier en route (passe, centre, corner, touche) : Carre / Croix / Rond demandent une
         * reprise, une remise ou un lob en une touche, au lieu d'un tacle dans le vide (8.0) */
        m->ft_player = i;
        m->ft_kind = in->shoot ? 1 : (in->lob ? 3 : 2);
        m->ft_timer = 0.9f;
        m->ft_x = moving ? *dirx : 0.0f;
        m->ft_z = moving ? *dirz : 0.0f;
    } else if (in->slide || in->shoot) {
        /* tacle glisse (Rond ; classique : R + Carre) ou tacle debout / interception (Carre) */
        m->shot_charge = -1.0f;
        start_tackle(p, 9.0f + 2.0f * A(p, ATTR_ACCEL), in->slide ? 1 : 0);
        *skip = 1;
    } else if (in->switch_player && m->lock_human) {
        /* carriere joueur : L = demander la passe */
        int c = b->controller;
        m->call_flash = 1.0f;
        if (c >= 0 && m->players[c].team == p->team && rnd(m) < 0.4f + 0.6f * A(&m->players[c], ATTR_PASS))
            pass_to_point(m, c, i, p->x + p->vx * 0.4f, p->z + p->vz * 0.4f, 0.5f);
    } else if (in->pass_held && !in->cancel && b->controller >= 0 && m->players[b->controller].team != p->team) {
        /* Croix maintenue : pression. Loin du porteur, le joueur fonce se placer cote but (au sprint avec R) ;
         * a moins de 3 m, il passe en jockey : face au porteur, en pas chasses, a distance de tacle. */
        Player *c = &m->players[b->controller];
        float own_x = -attack_dir(m, p->team) * m->hl;
        float gx = own_x - c->x, gz = -c->z;
        float gl = sqrtf(gx * gx + gz * gz) + 0.01f;
        float tx = c->x + gx / gl * 1.2f, tz = c->z + gz / gl * 1.2f;
        float dc = dist2d(p->x, p->z, c->x, c->z);
        if (!moving) {
            float dx = tx - p->x, dz = tz - p->z, dl = sqrtf(dx * dx + dz * dz);
            if (dl > 0.15f) { *dirx = dx / dl; *dirz = dz / dl; }
            else { *dirx = *dirz = 0.0f; }
        }
        if (dc < 3.0f) {
            p->jockey = 1;
            *speed = base * 0.62f;
        } else if (!in->sprint) {
            *speed = base;
        }
    }
    if (in->keeper_rush && b->controller != i) m->keeper_rush[p->team] = 0.12f;   /* Triangle : sortie du gardien */
    if (in->team_press && b->controller >= 0 && m->players[b->controller].team != p->team) {
        /* Rond maintenu : le coequipier le plus proche du porteur va presser */
        Player *c = &m->players[b->controller];
        float bd = 1e9f;
        for (int j = 0; j < m->num_players; j++) {
            Player *q = &m->players[j];
            if (j == i || j == m->human2 || q->team != p->team || q->role != ROLE_FIELD || !active(q)) continue;
            float d = dist2d(q->x, q->z, c->x, c->z);
            if (d < bd) { bd = d; m->press_next[p->team] = j; }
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

void clamp_player(Match *m, Player *p)
{
    float ext = m->settings.bounds == BOUNDS_OUTS ? 0.6f : -PLAYER_RADIUS;
    if (p->role == ROLE_GOALKEEPER) {
        float gx = -attack_dir(m, p->team) * m->hl;
        if (gx < 0) p->x = clampf(p->x, -m->hl + 0.3f, -m->hl + 4.0f);
        else        p->x = clampf(p->x, m->hl - 4.0f, m->hl - 0.3f);
    }
    p->x = clampf(p->x, -m->hl - ext, m->hl + ext);
    p->z = clampf(p->z, -m->hw - ext, m->hw + ext);
}

float wrap_angle(float a)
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
    float sa = A(a, ATTR_BALANCE) * 1.2f + va * 0.06f + (a->shielding ? 0.4f : 0.0f) + rnd(m) * 0.8f
             + ((a->traits & TRAIT_WALL) ? 0.35f : 0.0f);
    float sc = A(c, ATTR_BALANCE) * 1.2f + vc * 0.06f + (c->shielding ? 0.4f : 0.0f) + rnd(m) * 0.8f
             + ((c->traits & TRAIT_WALL) ? 0.35f : 0.0f);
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




/* Un joueur pour une image ; renvoie 0 si le jeu s'arrete (faute, remise en jeu). */
static int update_player(Match *m, int i, const InputState *in, float dt)
{
    Ball *b = &m->ball;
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
        return 1;
    }
    if (p->kick_cooldown > 0.0f) p->kick_cooldown -= dt;
    if (p->skill_cooldown > 0.0f) p->skill_cooldown -= dt;
    if (p->kick_anim > 0.0f) p->kick_anim -= dt;
    if (p->dive_timer > 0.0f) p->dive_timer -= dt;
    if (p->action_timer > 0.0f) { p->action_timer -= dt; if (p->action_timer <= 0.0f) p->keeper_action = GK_NONE; }
    if (p->run_timer > 0.0f) p->run_timer -= dt;
    if (p->throw_anim > 0.0f) p->throw_anim -= dt;
    if (p->acro_timer > 0.0f) p->acro_timer -= dt;
    p->jockey = is_human ? p->jockey : 0;

    if (m->setpiece && i == m->restart_taker) {
        setpiece_taker(m, i, in, is_human, dt);
        if (m->state != STATE_PLAYING) return 0;
        p->stamina = fminf(1.0f, p->stamina + 0.07f * dt);
        return 1;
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

    if (is_human && b->held_by == i) {
        keeper_human(m, i, in, &dirx, &dirz, &speed, dt);
        has_dir = 1;
    } else if (is_human) {
        human_actions(m, i, in, &dirx, &dirz, &speed, &skip);
        if (m->state != STATE_PLAYING) return 0;
        has_dir = 1;
        if (skip) goto integrate;
    } else if (setpiece_spot(m, i, &tx, &tz)) {
        speed = 3.5f;   /* mur, penalty, tirs au but : on reste en place */
    } else if (p->team == m->passive_team && !(m->training && p->role == ROLE_GOALKEEPER)) {
        /* tutoriel : les adversaires ne jouent pas, le porteur avance doucement */
        if (b->controller == i) {
            tx = attack_dir(m, p->team) * m->hl;
            tz = 0.0f;
            speed = 2.0f;
            dribble(m, i);
        }
    } else if (p->role == ROLE_GOALKEEPER) {
        keeper_update(m, i, &tx, &tz, &speed);
        if (b->held_by == i) {
            b->hold_timer -= dt;
            if (b->hold_timer <= 0.0f) {
                /* relance : partenaire demarque sur un cote, sinon degagement long */
                b->held_by = -1;
                keeper_distribute(m, i, 1);
            }
        }
    } else {
        if (b->controller == i) ai_on_ball(m, i);
        if (p->skill_timer > 0.0f) goto integrate;
        ai_field_target(m, i, &tx, &tz, &speed);
        if (b->controller >= 0 && m->players[b->controller].team != p->team && m->protect_timer <= 0.0f &&
            !m->setpiece) {
            Player *c = &m->players[b->controller];
            /* tacles par seconde au contact ; plus decide pres de son but (avant : 0,6 par seconde, le
             * defenseur accompagnait le porteur sur 10 m sans intervenir) */
            float rate = 1.1f * (0.6f + 0.8f * A(p, ATTR_DEFENSE));
            if (pers_of(p) == PERS_AGGRESSIVE) rate *= 1.5f;
            if (style_of(m, p->team) == STYLE_PRESSING) rate *= 1.2f;
            if (c->x * attack_dir(m, p->team) < 0.0f) rate *= 1.3f;
            float cd = dist2d(p->x, p->z, c->x, c->z);
            int close_tackle = cd < 1.05f || rnd(m) < 0.8f;
            /* dans le dos du porteur, on ne tacle qu'en dernier recours (faute probable) */
            if ((p->x - c->x) * sinf(c->face) + (p->z - c->z) * cosf(c->face) < -0.3f * cd) rate *= 0.45f;
            if (cd < (close_tackle ? 1.15f : 1.6f) && rnd(m) < rate * skill(m, p->team) * dt) {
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
        float eff = (1.3f - 0.6f * A(p, ATTR_STAMINA)) * ((p->traits & TRAIT_ENGINE) ? 0.7f : 1.0f);
        if (is_human && in->sprint && v > 6.2f)
            p->stamina = fmaxf(0.0f, p->stamina - 0.12f * eff * dt);
        else if (!is_human && v > 6.6f)
            p->stamina = fmaxf(0.0f, p->stamina - 0.08f * eff * dt);       /* sprint de l'IA */
        else if (!is_human && v > 5.0f)
            p->stamina = fmaxf(0.0f, p->stamina - 0.02f * eff * (v / 6.0f) * dt);
        else
            p->stamina = fminf(1.0f, p->stamina + (v < 3.0f ? 0.07f : 0.03f) * dt);
    }
    p->x += p->vx * dt;
    p->z += p->vz * dt;
    clamp_player(m, p);
    return 1;
}

/* Le second joueur humain prend temporairement la place du premier (m->human et son etat). */
static void swap_humans(Match *m)
{
    int h = m->human; m->human = m->human2; m->human2 = h;
    float t = m->shot_charge; m->shot_charge = m->shot_charge2; m->shot_charge2 = t;
    t = m->switch_flash; m->switch_flash = m->switch_flash2; m->switch_flash2 = t;
    t = m->switch_cooldown; m->switch_cooldown = m->switch_cooldown2; m->switch_cooldown2 = t;
}

static void update_players(Match *m, const InputState *in, const InputState *in2, float dt)
{
    if (m->protect_timer > 0.0f) m->protect_timer -= dt;
    resolve_control(m);
    if (m->state != STATE_PLAYING) return;   /* faute sifflee */

    for (int i = 0; i < m->num_players; i++) {
        int ok;
        if (in2 && i == m->human2) {
            swap_humans(m);
            cur_in = in2;
            ok = update_player(m, i, in2, dt);
            cur_in = in;
            swap_humans(m);
        } else {
            ok = update_player(m, i, in, dt);
        }
        if (!ok) return;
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
    if (!active(p)) return 0;   /* un joueur exclu ne peut pas etre remplace (8.1) */
    m->stop_events++;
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
    /* comme au vrai football : on ne change qu'a l'arret du jeu (balle arretee ou ballon dans les mains
     * du gardien), jamais en pleine action */
    if (!m->setpiece && m->ball.held_by < 0) return;
    m->sub_check_timer = 4.0f;
    for (int t = 0; t < 2; t++) {
        MatchTeam *mt = &m->teams[t];
        if (!mt->ai_subs || mt->subs_left <= 0 || mt->bench_count == 0) continue;
        int worst = -1;
        float ws = 0.3f;
        for (int k = 0; k < m->team_size; k++) {
            int slot = t * m->team_size + k;
            Player *p = &m->players[slot];
            if (p->role == ROLE_GOALKEEPER || slot == m->human || slot == m->human2 || !active(p)) continue;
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

void match_set_training(Match *m)
{
    m->passive_team = 1;
    m->training = 1;
}

void match_begin_shootout(Match *m)
{
    m->settings.knockout = 1;
    m->golden_goal = 1;
    m->time_left = 0.0f;
    m->setpiece = 0;
    m->state = STATE_PLAYING;
    start_shootout(m);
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
            float s = attack_dir(m, p->team);
            float tx = s * (m->hl - 2.5f), tz = signf(p->z) * (m->hw - 2.5f);
            if (elapsed < 1.4f) move_toward(p, tx, tz, 6.5f, 8.0f, dt);
            else { p->vx *= 0.9f; p->vz *= 0.9f; }
        } else if (sc >= 0 && p->team == m->players[sc].team && p->role == ROLE_FIELD) {
            Player *q = &m->players[sc];
            move_toward(p, q->x - attack_dir(m, p->team) * 1.0f, q->z + (i % 3 - 1) * 0.8f, 5.5f, 6.0f, dt);
        } else {
            move_toward(p, p->home_x, p->home_z, 2.5f, 4.0f, dt);
        }
        clamp_player(m, p);
    }
}

/* Mi-temps : les equipes changent de cote (8.1) et l'autre equipe engage au centre. */
void match_begin_second_half(Match *m)
{
    m->second_half = 1;
    m->sides_swapped = 1;
    for (int i = 0; i < m->num_players; i++) m->players[i].home_x = -m->players[i].home_x;
    m->kickoff_team = 1;
    reset_positions(m);
    reset_humans(m);
    m->events |= EV_HALFTIME | EV_KICKOFF;
}

static void match_step(Match *m, const InputState *in, const InputState *in2, float dt)
{
    m->events = 0;
    m->highlight = HL_NONE;
    m->frame_dt = dt;
    cur_in = in;
    /* pressing demande par un humain a l'image precedente (tous les coequipiers le voient, quel que soit
     * leur ordre de mise a jour) */
    for (int t = 0; t < 2; t++) {
        m->press_mate[t] = m->press_next[t]; m->press_next[t] = -1;
        if (m->keeper_rush[t] > 0.0f) m->keeper_rush[t] -= dt;
    }
    if (m->oriented_timer > 0.0f) m->oriented_timer -= dt;
    if (m->ft_timer > 0.0f) {
        m->ft_timer -= dt;
        if (m->ft_timer <= 0.0f) m->ft_player = -1;
    }
    if (m->human >= 0 && m->ball.controller != m->human) m->shot_charge = -1.0f;
    if (m->human2 >= 0 && m->ball.controller != m->human2) m->shot_charge2 = -1.0f;
    if (m->call_flash > 0.0f) m->call_flash -= dt;
    switch (m->state) {
    case STATE_PLAYING:
        /* tutoriel : pas de coup d'envoi a jouer, le joueur part balle au pied */
        if (m->passive_team >= 0 && m->setpiece && m->restart_type == RESTART_KICKOFF) m->setpiece = 0;
        team_tactics(m, dt);
        auto_switch(m, in, dt);
        if (in2 && m->human2 >= 0) { swap_humans(m); cur_in = in2; auto_switch(m, in2, dt); cur_in = in; swap_humans(m); }
        if (!m->so_live && !m->training) {
            float half = (float)m->settings.duration_min * 30.0f;
            int has_half = !m->golden_goal && !(m->settings.modifiers & MOD_SUDDEN) && m->passive_team < 0;
            /* borne de la periode : la mi-temps tant qu'on ne l'a pas passee (un match repris a la mi-temps,
             * entree de l'avatar en carriere, commence directement en seconde periode) */
            float bound = (!m->second_half && has_half && (m->time_left > half || m->added_left > 0.0f)) ? half : 0.0f;
            if (m->added_left > 0.0f) {
                /* temps additionnel (8.1) : le chrono reste a la borne, le quatrieme arbitre a leve son panneau */
                m->added_left -= dt;
                if (m->added_left <= 0.0f) {
                    m->added_left = 0.0f;
                    if (bound > 0.0f) {
                        match_begin_second_half(m);
                        return;
                    }
                    m->time_left = 0.0f;
                    end_of_time(m);
                    if (m->state != STATE_PLAYING) return;
                }
            } else {
                float before = m->time_left;
                m->time_left -= dt;
                if (before > bound && m->time_left <= bound) {
                    m->time_left = bound;
                    if (!m->golden_goal && m->passive_team < 0 && !m->added_done[bound > 0.0f ? 0 : 1]) {
                        /* panneau : un peu de temps pour les buts, cartons, fautes et changements de la periode */
                        float k = 0.03f + 0.012f * (float)m->stop_events;
                        if (k > 0.10f) k = 0.10f;
                        m->added_total = m->added_left = fmaxf(4.0f, half * k);
                        m->added_done[bound > 0.0f ? 0 : 1] = 1;
                        m->stop_events = 0;
                        m->events |= EV_ADDED;
                    } else if (bound > 0.0f) {
                        match_begin_second_half(m);
                        return;
                    } else {
                        end_of_time(m);
                        if (m->state != STATE_PLAYING) return;
                    }
                }
            }
        }
        if (m->give_go_timer > 0.0f) m->give_go_timer -= dt;
        if (m->adv_timer > 0.0f && advantage_watch(m, dt)) return;
        update_players(m, in, in2, dt);
        if (m->state == STATE_PLAYING && !m->setpiece) update_ball(m, dt);
        so_watch(m, dt);
        if (!m->so_live && m->state == STATE_PLAYING) {
            /* temps forts : la possession compte peu dans son camp, beaucoup pres du but adverse */
            int ow = m->ball.controller >= 0 ? m->players[m->ball.controller].team
                   : m->ball.held_by >= 0 ? m->players[m->ball.held_by].team : -1;
            if (ow >= 0) {
                float depth = m->ball.x * attack_dir(m, ow) / (m->hl + 0.01f);
                m->momentum[ow][mom_bin(m)] += dt * (0.25f + 1.2f * fmaxf(0.0f, depth));
            }
        }
        if (m->so_live) { /* tirs au but : pas de possession */ }
        else if (m->ball.controller >= 0) m->possession[m->players[m->ball.controller].team] += dt;
        else if (m->ball.held_by >= 0) m->possession[m->players[m->ball.held_by].team] += dt;
        ai_substitutions(m, dt);
        break;

    case STATE_GOAL:
        m->state_timer -= dt;
        /* le joueur choisit sa celebration (§6.2) */
        if (in && in->skill && m->human >= 0 && m->last_scorer_team == m->players[m->human].team)
            m->celebration = (m->celebration + 1) % 3;
        if (in2 && in2->skill && m->human2 >= 0 && m->last_scorer_team == m->players[m->human2].team &&
            m->last_scorer_team != (m->human >= 0 ? m->players[m->human].team : -1))
            m->celebration = (m->celebration + 1) % 3;
        update_celebration(m, dt);
        if (m->state_timer <= 0.0f) {
            if (m->so_live) { so_result(m, 1); break; }
            if (m->golden_goal) {
                m->state = STATE_ENDED;
                m->events |= EV_END;
                break;
            }
            reset_positions(m);
            reset_humans(m);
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

/* Pas de simulation fixe : une image longue (PSP sous 60 images/s, ralenti) est decoupee en pas de
 * 1/60 s au plus, pour une physique identique quel que soit le framerate. Les appuis (fronts) ne
 * comptent qu'au premier pas ; evenements et fait de jeu sont cumules sur l'image. */
void match_set_mentality(Match *m, int team, int mentality)
{
    if (team < 0 || team > 1) return;
    mentality = mentality < -1 ? -1 : mentality > 1 ? 1 : mentality;
    MatchTeam *mt = &m->teams[team];
    float shift = (float)(mentality - mt->mentality) * 0.1f * m->hl * attack_dir(m, team);
    for (int i = team * m->team_size; i < (team + 1) * m->team_size; i++)
        if (m->players[i].role == ROLE_FIELD) m->players[i].home_x += shift;
    mt->mentality = mentality;
}

/* Apres un but : chaque humain reprend un joueur de champ actif de son equipe (avant : des indices fixes,
 * qui pouvaient designer le gardien en duo a petit effectif, ou un joueur exclu). */
static int pick_field(const Match *m, int team, int prefer, int avoid)
{
    if (prefer >= 0 && prefer != avoid && m->players[prefer].role == ROLE_FIELD && active(&m->players[prefer])) return prefer;
    for (int i = (team + 1) * m->team_size - 1; i >= team * m->team_size; i--)
        if (i != avoid && m->players[i].role == ROLE_FIELD && active(&m->players[i])) return i;
    return prefer;
}

static void reset_humans(Match *m)
{
    if (m->human >= 0 && !m->lock_human) {
        int t = m->players[m->human].team;
        m->human = pick_field(m, t, (t + 1) * m->team_size - 1, m->human2);
    }
    if (m->human2 >= 0) {
        int t = m->players[m->human2].team;
        m->human2 = pick_field(m, t, t == 0 ? m->team_size - 2 : 2 * m->team_size - 1, m->human);
    }
    m->shot_charge = m->shot_charge2 = -1.0f;
}

void match_set_second_human(Match *m, int team)
{
    if (team == 0) {
        m->human2 = m->team_size - 2;
        if (m->human2 == m->human || m->players[m->human2].role == ROLE_GOALKEEPER) m->human2 = m->team_size - 1;
        if (m->human2 == m->human) m->human = m->team_size - 2;
    } else {
        m->human2 = 2 * m->team_size - 1;
    }
    m->shot_charge2 = -1.0f;
}

void match_update(Match *m, const InputState *in, float dt) { match_update2(m, in, NULL, dt); }

void match_update2(Match *m, const InputState *in, const InputState *in2, float dt)
{
    const float max_step = 1.0f / 60.0f + 1e-4f;
    int steps = (int)ceilf(dt / max_step);
    if (steps < 1) steps = 1;
    if (steps > 6) steps = 6;
    float h = dt / (float)steps;
    unsigned int events = 0;
    int hl = HL_NONE, hl_player = -1;
    InputState held, held2;
    if (in) {
        held = *in;
        held.pass = held.shoot = held.lob = held.skill = held.switch_player = 0;
        held.start = held.select = held.confirm = held.back = 0;
    }
    if (in2) {
        held2 = *in2;
        held2.pass = held2.shoot = held2.lob = held2.skill = held2.switch_player = 0;
        held2.start = held2.select = held2.confirm = held2.back = 0;
    }
    for (int k = 0; k < steps; k++) {
        match_step(m, in ? (k == 0 ? in : &held) : NULL, in2 ? (k == 0 ? in2 : &held2) : NULL, h);
        events |= m->events;
        if (hl == HL_NONE && m->highlight != HL_NONE) { hl = m->highlight; hl_player = m->highlight_player; }
        if (m->state == STATE_ENDED) break;
    }
    m->events = events;
    m->highlight = hl;
    if (hl != HL_NONE) m->highlight_player = hl_player;
}
