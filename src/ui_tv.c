/*
 * Presentation « tele » des matchs :
 *   - avant-match : survol du stade, entree des joueurs depuis le tunnel, alignement et compositions ;
 *   - mi-temps et fin de match : plan large, bandeau du score, buteurs et statistiques comparees ;
 *   - bandeau de but (minute, buteur, nombre de buts) apres la celebration ;
 *   - ceremonie du trophee en fin de saison (coupe ou bouclier en 3D, joueurs en arc, confettis).
 * Les sequences travaillent sur une copie du match (tv_m) : le vrai match n'est jamais modifie.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define T_FLY    3.2f      /* survol du stade */
#define T_WALK   7.0f      /* fin de l'entree des joueurs */
#define T_INTRO  11.4f     /* fin des compositions */
#define T_HALF   6.0f
#define T_FULL   5.5f
#define T_LOWER  3.6f      /* bandeau de but */

typedef enum { TV_NONE, TV_INTRO, TV_HALF, TV_FULL } TvSeq;

static Match tv_m;
static TvSeq seq;
static float seq_t;
static int pending, half_done, full_done;
static float prev_time;
static char title[56] = "Match amical";
static float start_x[MAX_PLAYERS], start_z[MAX_PLAYERS], line_x[MAX_PLAYERS];
static float line_z;

/* bandeau de but */
static float lower_t;
static int lower_wait;
static char lower_name[40], lower_info[40];
static uint32_t lower_col;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

/* Copie du match sans animation en cours ni repere de controle : base des plans tele. */
static void freeze_players(void)
{
    tv_m.human = -1;
    tv_m.setpiece = 0;
    tv_m.state = STATE_RESTART;
    tv_m.ball.held_by = -1;
    for (int i = 0; i < tv_m.num_players; i++) {
        Player *p = &tv_m.players[i];
        p->vx = p->vz = 0.0f;
        p->kick_anim = p->tackle_timer = p->skill_timer = p->stumble_timer = 0.0f;
        p->action_timer = p->throw_anim = p->dive_timer = 0.0f;
        p->keeper_action = GK_NONE;
        p->shielding = p->jockey = 0;
        p->turn_rate = 0.0f;
    }
}

static void freeze_copy(const Match *m)
{
    tv_m = *m;
    freeze_players();
}

/* Pas de sequences tele en reseau : les deux consoles doivent avancer ensemble. */
static int tv_on(void) { return options.tv && !modes_net_active(); }

void tv_set_title(const char *t) { snprintf(title, sizeof title, "%s", t); }
const char *tv_title(void) { return title; }

void tv_match_start(MatchContext ctx)
{
    pending = 1;
    seq = TV_NONE;
    half_done = full_done = 0;
    lower_t = 0.0f;
    lower_wait = 0;
    render_set_cine(NULL);
    if (ctx != CTX_CAREER) tv_set_title("Match amical");
}

int tv_active(void) { return seq != TV_NONE; }

void tv_cancel_intro(void) { pending = 0; }

static void begin(TvSeq s)
{
    seq = s;
    seq_t = 0.0f;
}

static void finish(void)
{
    seq = TV_NONE;
    render_set_cine(NULL);
}

/* ---------- avant-match ---------- */

static void intro_setup(void)
{
    freeze_copy(&game);
    int n = tv_m.num_players, ts = tv_m.team_size;
    line_z = tv_m.hw * 0.3f;
    for (int i = 0; i < n; i++) {
        int t = tv_m.players[i].team, k = t == 0 ? i : i - ts;
        float x = (t == 0 ? -1.0f : 1.0f) * (0.9f + k * 1.05f);
        line_x[i] = x;
        /* sortie du tunnel (cote oppose a la camera), en file, une equipe de chaque cote */
        start_x[i] = (t == 0 ? -0.7f : 0.7f);
        start_z[i] = -tv_m.hw - 2.0f - k * 1.6f;
        tv_m.players[i].x = start_x[i];
        tv_m.players[i].z = start_z[i];
        tv_m.players[i].face = 0.0f;
    }
}

static void intro_pose(float t)
{
    for (int i = 0; i < tv_m.num_players; i++) {
        Player *p = &tv_m.players[i];
        float u = (t - T_FLY) / (T_WALK - T_FLY - 0.6f) - (float)(i % tv_m.team_size) * 0.04f;
        float s = smooth(u);
        float nx = start_x[i] + (line_x[i] - start_x[i]) * s, nz = start_z[i] + (line_z - start_z[i]) * s;
        float dx = nx - p->x, dz = nz - p->z;
        if (t > T_FLY && u > 0.0f && u < 1.0f) {
            p->face = atan2f(line_x[i] - start_x[i], line_z - start_z[i]);
            p->vx = dx * 60.0f;
            p->vz = dz * 60.0f;
            /* allure de marche moderee pour l'animation */
            float v = sqrtf(p->vx * p->vx + p->vz * p->vz);
            if (v > 4.0f) { p->vx *= 4.0f / v; p->vz *= 4.0f / v; }
        } else {
            p->vx = p->vz = 0.0f;
            if (u >= 1.0f) p->face = 0.0f;     /* face a la tribune */
        }
        p->x = nx;
        p->z = nz;
    }
}

static void intro_camera(float t, RenderCine *c)
{
    float hl = tv_m.hl;
    if (t < T_FLY) {
        float k = t / T_FLY, a = -1.0f + k * 0.8f, r = hl * 0.75f + 5.0f;
        c->eye[0] = sinf(a) * r; c->eye[1] = 11.0f - 5.0f * k; c->eye[2] = cosf(a) * r;
        c->at[0] = 0.0f; c->at[1] = 0.0f; c->at[2] = 0.0f;
    } else if (t < T_WALK) {
        float k = smooth((t - T_FLY) / (T_WALK - T_FLY));
        c->eye[0] = -6.0f + 6.0f * k; c->eye[1] = 4.5f - 2.0f * k; c->eye[2] = line_z + 12.0f - 4.0f * k;
        c->at[0] = 0.0f; c->at[1] = 1.0f; c->at[2] = line_z - 4.0f * (1.0f - k);
    } else {
        float span = fabsf(line_x[tv_m.team_size - 1]) + 1.0f;
        float k = smooth((t - T_WALK) / (T_INTRO - T_WALK));
        float px = -span + 2.0f * span * k;
        c->eye[0] = px; c->eye[1] = 2.1f; c->eye[2] = line_z + 6.0f;
        c->at[0] = px * 0.92f; c->at[1] = 1.15f; c->at[2] = line_z;
    }
}

/* ---------- mi-temps et fin de match ---------- */

static void wide_camera(float t, RenderCine *c, float focus_x)
{
    float a = -0.35f + t * 0.06f, r = tv_m.hl * 0.65f + 6.0f;
    c->at[0] = focus_x; c->at[1] = 0.6f; c->at[2] = -1.5f;
    c->eye[0] = focus_x + sinf(a) * r; c->eye[1] = 8.0f - t * 0.4f; c->eye[2] = cosf(a) * r;
}

static void full_setup(void)
{
    freeze_copy(&game);
    int w = match_winner(&game);
    for (int i = 0; i < tv_m.num_players; i++) {
        Player *p = &tv_m.players[i];
        if (w >= 0 && p->team == w && p->role == ROLE_FIELD) p->face = 0.0f;
    }
}

static void build_cine(RenderCine *c)
{
    memset(c, 0, sizeof *c);
    for (int i = 0; i < MAX_PLAYERS; i++) c->pose[i] = CINE_POSE_ENGINE;
    c->hide_ball = 1;
    if (seq == TV_INTRO) {
        intro_camera(seq_t, c);
    } else if (seq == TV_HALF) {
        wide_camera(seq_t, c, 0.0f);
        c->hide_ball = 0;
    } else {
        int w = match_winner(&game);
        float fx = 0.0f;
        int n = 0;
        if (w >= 0) {
            for (int i = 0; i < tv_m.num_players; i++)
                if (tv_m.players[i].team == w) { fx += tv_m.players[i].x; n++; }
            if (n) fx /= (float)n;
            c->pose_on = 1;
            c->pose_t = seq_t;
            for (int i = 0; i < tv_m.num_players; i++)
                if (tv_m.players[i].team == w && tv_m.players[i].role == ROLE_FIELD) c->pose[i] = (signed char)(i % 2 ? 3 : 0);
        }
        wide_camera(seq_t * 0.6f, c, fx * 0.6f);
    }
}

/* ---------- mise a jour ---------- */

void tv_halftime_check(const Match *m)
{
    float half = m->settings.duration_min * 30.0f;
    if (!tv_on() || half_done || seq != TV_NONE || match_ctx == CTX_TUTORIAL || career_in_drill()) {
        prev_time = m->time_left;
        return;
    }
    /* 8.1 : la sequence de mi-temps attend la fin du temps additionnel de la premiere periode */
    (void)half;
    if (m->second_half && !m->golden_goal && !m->shootout && m->state != STATE_ENDED) {
        half_done = 1;
        freeze_copy(m);
        begin(TV_HALF);
        career_ht_reset();
        synth_play(SFX_WHISTLE_END, 0.8f, 0.0f);
    }
    prev_time = m->time_left;
}

int tv_fulltime_pending(void)
{
    if (full_done || !tv_on() || match_ctx == CTX_TUTORIAL || career_in_drill()) return 0;
    full_done = 1;
    full_setup();
    begin(TV_FULL);
    return 1;
}

void tv_goal_scored(const Match *m)
{
    if (m->so_live) return;
    int t = m->last_scorer_team;
    float total = m->settings.duration_min * 60.0f;
    int minute = (int)((total - m->time_left) / total * 90.0f) + 1;
    if (minute > 90) minute = 90;
    lower_col = m->teams[t].shirt;
    if (m->scorer >= 0) {
        const Player *p = &m->players[m->scorer];
        int goals = m->teams[t].stats[p->squad_index].goals;
        snprintf(lower_name, sizeof lower_name, "%d  %s", p->data.number, p->data.name);
        if (goals >= 3) snprintf(lower_info, sizeof lower_info, "%d'%s  -  coup du chapeau !", minute, m->golden_goal ? "+" : "");
        else if (goals == 2) snprintf(lower_info, sizeof lower_info, "%d'%s  -  doublé", minute, m->golden_goal ? "+" : "");
        else snprintf(lower_info, sizeof lower_info, "%d'%s  -  %s", minute, m->golden_goal ? "+" : "", m->teams[t].abbr);
    } else {
        snprintf(lower_name, sizeof lower_name, "%s", m->teams[t].name);
        snprintf(lower_info, sizeof lower_info, "%d'  -  contre son camp", minute);
    }
    lower_wait = 1;
    lower_t = 0.0f;
}

int tv_update(const InputState *in, float dt)
{
    if (pending) {
        pending = 0;
        prev_time = game.time_left;
        half_done = game.time_left <= game.settings.duration_min * 30.0f;   /* entree en jeu a la mi-temps */
        if (tv_on() && match_ctx != CTX_TUTORIAL && !career_in_drill() &&
            game.time_left >= game.settings.duration_min * 60.0f - 0.5f) {
            intro_setup();
            begin(TV_INTRO);
        }
    }
    if (lower_wait && game.state != STATE_GOAL) { lower_wait = 0; lower_t = T_LOWER; }
    if (lower_t > 0.0f && seq == TV_NONE) lower_t -= dt;
    if (seq == TV_NONE) return 0;
    seq_t += dt;
    if (seq == TV_INTRO) {
        intro_pose(seq_t);
        synth_set_crowd(0.35f + 0.25f * smooth((seq_t - T_FLY) / 2.0f));
    }
    float len = seq == TV_INTRO ? T_INTRO : seq == TV_HALF ? T_HALF : T_FULL;
    if (seq == TV_HALF && career_ht_mode()) {
        /* carriere : la seconde periode attend la causerie (ou le mot du coach) */
        if (seq_t > 0.4f && career_ht_update(in)) { finish(); return 1; }
        return 1;
    }
    if (in->confirm || in->back || seq_t >= len) {
        if (in->confirm || in->back) sfx(SFX_MENU_OK);
        if (seq == TV_INTRO) synth_play(SFX_WHISTLE, 1.0f, 0.0f);
        finish();
        return 1;   /* la touche ne part pas dans le match */
    }
    return 1;
}

/* ---------- dessin ---------- */

static void team_strip(int x, int y, int w, const MatchTeam *t, int right)
{
    unsigned int c = render_rgb(t->shirt);
    ui_slant(x, y, w, 20, 6, ui_shade(c, 25), ui_shade(c, -55));
    int tx = right ? x + w - 12 - render_text_width(t->name, 1) : x + 12;
    render_text(tx, y + 6, 1, WHITE, t->name);
}

/* Barres comparees : possession, tirs, passes, tacles. */
static void stat_bars(const Match *m, int x, int y, int w, float k)
{
    unsigned v[2][8];
    ui_team_stats(m, v);
    static const char *const labels[4] = { "Possession", "Tirs", "Passes réussies", "Tacles" };
    static const int idx[4] = { 0, 1, 3, 4 };
    unsigned int c0 = render_rgb(m->teams[0].shirt), c1 = render_rgb(m->teams[1].shirt);
    char buf[16];
    for (int r = 0; r < 4; r++) {
        int ry = y + r * 22;
        unsigned a = v[0][idx[r]], b = v[1][idx[r]];
        render_text(x + (w - render_text_width(labels[r], 1)) / 2, ry, 1, GREY, labels[r]);
        snprintf(buf, sizeof buf, r == 0 ? "%u%%" : "%u", a);
        render_text(x, ry, 1, WHITE, buf);
        snprintf(buf, sizeof buf, r == 0 ? "%u%%" : "%u", b);
        render_text(x + w - render_text_width(buf, 1), ry, 1, WHITE, buf);
        float f = a + b > 0 ? (float)a / (float)(a + b) : 0.5f;
        int half = w / 2, la = (int)(half * f * k), lb = (int)(half * (1.0f - f) * k);
        render_rect(x, ry + 11, w, 4, RGBA(255, 255, 255, 40));
        render_rect(x + half - la, ry + 11, la, 4, c0);
        render_rect(x + half, ry + 11, lb, 4, c1);
    }
}

/* Buteurs d'une equipe, une ligne (noms abreges si besoin). */
static void scorers_line(const Match *m, int t, char *out, int n)
{
    out[0] = 0;
    int len = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        int g = m->teams[t].stats[k].goals;
        if (!g) continue;
        const char *nm = NULL;
        if (m->teams[t].club) nm = m->teams[t].club->squad[k].name;
        else for (int i = 0; i < m->num_players; i++)
            if (m->players[i].team == t && m->players[i].squad_index == k) nm = m->players[i].data.name;
        if (!nm) continue;
        int w = g > 1 ? snprintf(out + len, (size_t)(n - len), "%s%s x%d", len ? ", " : "", nm, g)
                      : snprintf(out + len, (size_t)(n - len), "%s%s", len ? ", " : "", nm);
        if (w < 0 || len + w >= n - 1) break;
        len += w;
    }
}

static void score_band(const Match *m, const char *head, float k)
{
    char buf[64];
    int y = 22 - (int)((1.0f - k) * 16);
    int al = (int)(235 * k);
    ui_slant(SCR_WIDTH / 2 - 70, y, 140, 18, 6, ui_shade(ACCENT, 15), ui_shade(ACCENT, -45));
    render_text(SCR_WIDTH / 2 - render_text_width(head, 1) / 2, y + 5, 1, RGBA(18, 18, 24, 255), head);
    y += 22;
    ui_grad(40, y, SCR_WIDTH - 80, 30, RGBA(8, 14, 34, al), RGBA(2, 4, 14, al));
    team_strip(44, y + 5, 150, &m->teams[0], 0);
    team_strip(SCR_WIDTH - 194, y + 5, 150, &m->teams[1], 1);
    snprintf(buf, sizeof buf, "%d - %d", m->score[0], m->score[1]);
    render_text(SCR_WIDTH / 2 - render_text_width(buf, 2) / 2, y + 7, 2, WHITE, buf);
    if (m->shootout) {
        snprintf(buf, sizeof buf, "T.a.b. %d - %d", m->pens[0], m->pens[1]);
        render_text_centered(y + 34, 1, ACCENT, buf);
    }
}

static void draw_lineups(float t)
{
    /* compositions : equipe a domicile puis a l'exterieur, a mesure que la camera longe la ligne */
    float k = (t - T_WALK) / (T_INTRO - T_WALK);
    int team = k < 0.5f ? 0 : 1;
    float e = smooth(fminf((k - team * 0.5f) * 8.0f, (team * 0.5f + 0.5f - k) * 8.0f));
    const MatchTeam *mt = &tv_m.teams[team];
    int w = 170, h = 34 + tv_m.team_size * 13;
    if (e < 0.05f) return;
    int x = team == 0 ? 12 - (int)((1.0f - e) * 10) : SCR_WIDTH - w - 12 + (int)((1.0f - e) * 10);
    int y = 60;
    ui_grad(x, y, w, h, RGBA(8, 14, 34, 225), RGBA(2, 4, 14, 235));
    team_strip(x, y, w, mt, team);
    render_text(x + 10, y + 24, 1, DIM, "Composition");
    char buf[48];
    for (int k2 = 0; k2 < tv_m.team_size; k2++) {
        const Player *p = &tv_m.players[team * tv_m.team_size + k2];
        int yy = y + 36 + k2 * 13;
        snprintf(buf, sizeof buf, "%2d", p->data.number);
        render_text(x + 10, yy, 1, ACCENT, buf);
        render_text(x + 30, yy, 1, WHITE, p->data.name);
        static const char *const abbr[POS_COUNT] = { "G", "D", "M", "A" };
        const char *pos = p->role == ROLE_GOALKEEPER ? "G" : abbr[p->data.position % POS_COUNT];
        render_text(x + w - 16, yy, 1, GREY, pos);
    }
}

void tv_draw(float dt)
{
    RenderCine c;
    build_cine(&c);
    if (seq == TV_INTRO && seq_t < T_FLY) {
        /* survol : stade vide */
        int n = tv_m.num_players;
        tv_m.num_players = 0;
        render_set_cine(&c);
        render_scene(&tv_m, dt);
        tv_m.num_players = n;
    } else {
        render_set_cine(&c);
        render_scene(&tv_m, dt);
    }
    render_set_cine(NULL);      /* les autres ecrans (pause) gardent la camera du match */
    /* bandes cinema */
    ui_grad(0, 0, SCR_WIDTH, 16, RGBA(0, 0, 0, 230), RGBA(0, 0, 0, 170));
    ui_grad(0, SCR_HEIGHT - 16, SCR_WIDTH, 16, RGBA(0, 0, 0, 170), RGBA(0, 0, 0, 230));
    char buf[96];
    if (seq == TV_INTRO) {
        if (seq_t < T_WALK) {
            float k = smooth(seq_t * 2.0f) * smooth((T_WALK - seq_t) * 2.0f);
            int y = SCR_HEIGHT - 78 + (int)((1.0f - k) * 20);
            ui_grad(0, y, SCR_WIDTH, 46, RGBA(6, 10, 28, 225), RGBA(2, 4, 12, 235));
            render_rect(0, y, SCR_WIDTH, 2, ACCENT);
            ui_slant(16, y - 12, render_text_width(title, 1) + 24, 14, 4, ui_shade(ACCENT, 15), ui_shade(ACCENT, -45));
            render_text(28, y - 9, 1, RGBA(18, 18, 24, 255), title);
            team_strip(16, y + 13, 190, &tv_m.teams[0], 0);
            team_strip(SCR_WIDTH - 206, y + 13, 190, &tv_m.teams[1], 1);
            render_text(SCR_WIDTH / 2 - render_text_width("contre", 1) / 2, y + 19, 1, ACCENT, "contre");
        } else {
            draw_lineups(seq_t);
        }
        render_text(10, SCR_HEIGHT - 13, 1, GREY, "X : passer la présentation");
    } else if (seq == TV_HALF || seq == TV_FULL) {
        float k = smooth(seq_t * 3.0f);
        score_band(&game, seq == TV_HALF ? "MI-TEMPS" : game.golden_goal && !game.shootout ? "BUT EN OR !" : "FIN DU MATCH", k);
        char s0[80], s1[80];
        scorers_line(&game, 0, s0, sizeof s0);
        scorers_line(&game, 1, s1, sizeof s1);
        int y = 82;
        if (s0[0] || s1[0]) {
            ui_grad(40, y, SCR_WIDTH - 80, 16, RGBA(4, 8, 22, 200), RGBA(4, 8, 22, 200));
            if (s0[0]) render_text(48, y + 4, 1, GREY, s0);
            if (s1[0]) render_text(SCR_WIDTH - 48 - render_text_width(s1, 1), y + 4, 1, GREY, s1);
        }
        /* temps forts (10.0) : premiere periode a la mi-temps, tout le match a la fin */
        {
            int mw = 300, mx = (SCR_WIDTH - mw) / 2;
            ui_momentum(&game, mx, 104, mw, 40, seq == TV_HALF ? 0.5f : 1.0f);
        }
        int ht = seq == TV_HALF && career_ht_mode();
        int bx = ht ? SCR_WIDTH - 236 : SCR_WIDTH / 2 - 120, bw = ht ? 220 : 240;
        ui_grad(bx - 10, 150, bw + 20, 96, RGBA(6, 10, 28, (int)(215 * k)), RGBA(2, 4, 12, (int)(230 * k)));
        stat_bars(&game, bx, 156, bw, smooth(seq_t * 1.2f - 0.2f));
        if (ht) career_ht_draw(16, 150, 210, 96);
        snprintf(buf, sizeof buf, "%s", !ht ? (seq == TV_HALF ? "X : reprendre" : "X : continuer")
                 : career_ht_mode() == 1 ? "Haut/Bas : causerie   X : valider   Rond : sans causerie" : "X : reprendre");
        render_text(10, SCR_HEIGHT - 13, 1, GREY, buf);
    }
}

/* Bandeau de but en bas a gauche, apres la celebration et le ralenti. */
void tv_draw_hud(void)
{
    if (lower_t <= 0.0f || !options.tv) return;
    float k = smooth((T_LOWER - lower_t) * 5.0f) * smooth(lower_t * 4.0f);
    if (k < 0.05f) return;
    int x = 10 - (int)((1.0f - k) * 8), y = SCR_HEIGHT - 66;
    unsigned int c = render_rgb(lower_col);
    int w = render_text_width(lower_name, 1);
    int wi = render_text_width(lower_info, 1);
    if (wi > w) w = wi;
    w += 54;
    ui_slant(x, y, 30, 30, 6, ui_shade(c, 25), ui_shade(c, -55));
    render_text(x + 6, y + 11, 1, WHITE, "BUT");
    ui_grad(x + 32, y, w - 32, 30, RGBA(248, 248, 252, 240), RGBA(200, 205, 216, 240));
    render_text(x + 40, y + 4, 1, RGBA(16, 20, 34, 255), lower_name);
    render_text(x + 40, y + 17, 1, RGBA(90, 60, 10, 255), lower_info);
    render_rect(x, y + 30, w, 2, ACCENT);
}

/* ---------- ceremonie du trophee ---------- */

static float trophy_t, next_cheer;
static int trophy_kind;
static char trophy_head[40], trophy_sub[64];
static uint32_t trophy_cols[2];
static void (*trophy_done)(void);

void tv_trophy_open(const ClubData *club, int kind, const char *head, const char *sub, void (*done)(void))
{
    MatchSettings s;
    settings_default(&s);
    s.team_size = 6;
    s.surface = SURFACE_SYNTHETIC;
    s.bounds = BOUNDS_OUTS;
    TeamSetup h, a;
    team_setup_from_club(&h, club, 6, 1);
    team_setup_from_club(&a, club, 6, 1);
    match_init(&tv_m, &s, &h, &a, 77u);
    freeze_players();
    tv_m.num_players = tv_m.team_size;      /* seulement les vainqueurs */
    int n = tv_m.num_players;
    for (int i = 0; i < n; i++) {
        /* arc de cercle derriere le trophee, le capitaine au centre */
        float u = n > 1 ? (float)i / (float)(n - 1) : 0.5f;
        float a2 = (u - 0.5f) * 2.4f;
        Player *p = &tv_m.players[i];
        p->x = sinf(a2) * 2.6f;
        p->z = -cosf(a2) * 1.6f - 0.6f;
        p->face = -a2 * 0.3f;
    }
    trophy_kind = kind;
    snprintf(trophy_head, sizeof trophy_head, "%s", head);
    snprintf(trophy_sub, sizeof trophy_sub, "%s", sub);
    trophy_cols[0] = tv_m.teams[0].shirt;
    trophy_cols[1] = tv_m.teams[0].second;
    trophy_done = done;
    trophy_t = 0.0f;
    next_cheer = 4.0f;
    go(SCREEN_CAREER_TROPHY);
    synth_play(SFX_CHEER, 1.0f, 0.0f);
    synth_set_crowd(0.8f);
}

void tv_trophy_update(const InputState *in, float dt)
{
    trophy_t += dt;
    if (trophy_t >= next_cheer) { next_cheer += 5.0f; synth_play(SFX_CHEER, 0.7f, 0.0f); }
    if ((in->confirm || in->start || in->back) && trophy_t > 0.4f) {
        sfx(SFX_MENU_OK);
        render_set_cine(NULL);
        synth_set_crowd(0.0f);
        if (trophy_done) trophy_done();
    }
}

void tv_trophy_draw(float dt)
{
    RenderCine c;
    memset(&c, 0, sizeof c);
    float t = trophy_t, a = sinf(t * 0.35f) * 0.75f, r = 7.5f - 1.5f * smooth(t * 0.4f);
    c.eye[0] = sinf(a) * r; c.eye[1] = 2.2f + 0.7f * sinf(t * 0.5f); c.eye[2] = cosf(a) * r;
    c.at[0] = 0.0f; c.at[1] = 1.1f; c.at[2] = -0.4f;
    c.hide_ball = 1;
    c.pose_on = 1;
    c.pose_t = t;
    static const signed char poses[6] = { 3, 0, 2, 0, 3, 1 };
    for (int i = 0; i < MAX_PLAYERS; i++) c.pose[i] = poses[i % 6];
    c.trophy = trophy_kind;
    c.trophy_pos[0] = 0.0f; c.trophy_pos[1] = 0.0f; c.trophy_pos[2] = 0.9f;
    c.trophy_scale = 1.5f;
    c.trophy_color = trophy_kind == 2 ? 0xD8DCE4 : 0xE8B830;
    c.confetti = 90;
    c.confetti_col[0] = trophy_cols[0];
    c.confetti_col[1] = trophy_cols[1] == trophy_cols[0] ? 0xF0C020 : trophy_cols[1];
    render_set_cine(&c);
    render_scene(&tv_m, dt);
    render_set_cine(NULL);
    ui_grad(0, 0, SCR_WIDTH, 16, RGBA(0, 0, 0, 230), RGBA(0, 0, 0, 170));
    ui_grad(0, SCR_HEIGHT - 16, SCR_WIDTH, 16, RGBA(0, 0, 0, 170), RGBA(0, 0, 0, 230));
    float k = smooth(t * 1.5f);
    int y = 26 - (int)((1.0f - k) * 20);
    int sc = render_text_width(trophy_head, 3) > 380 ? 2 : 3;
    int w = render_text_width(trophy_head, sc) + 60;
    ui_slant((SCR_WIDTH - w) / 2, y, w, 34, 10, ui_shade(ACCENT, 20), ui_shade(ACCENT, -50));
    render_text_centered(y + (sc == 3 ? 6 : 10), sc, RGBA(18, 18, 24, 255), trophy_head);
    int ws = render_text_width(trophy_sub, 1) + 30;
    ui_grad((SCR_WIDTH - ws) / 2, y + 38, ws, 16, RGBA(6, 10, 28, (int)(220 * k)), RGBA(2, 4, 12, (int)(235 * k)));
    render_text_centered(y + 42, 1, WHITE, trophy_sub);
    if (t > 1.0f) render_text(10, SCR_HEIGHT - 13, 1, GREY, "X : continuer");
}
