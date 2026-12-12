/*
 * Interface principale (§10) : menu, exhibition, options, commandes, credits,
 * match (HUD, sons), pause, remplacements, resultat et tutoriel.
 * Derriere les menus tourne un match de demonstration IA contre IA.
 */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "modes.h"

Screen screen = SCREEN_MAIN;
int cursor = 0;
Options options;
Match game;
MatchContext match_ctx = CTX_EXHIBITION;
ClubData db[DB_CLUBS];
CustomClubs custom;
unsigned int seed_counter;

static Match demo;
static Screen controls_return = SCREEN_MAIN;
static float toast_timer = 0.0f;
/* ralenti et bandeau apres une parade spectaculaire */
static float slowmo_timer = 0.0f, match_scale = 1.0f;
static const char *toast_text = "";
static MatchSettings last_settings;
static TeamSetup last_home, last_away;
static int sub_phase = 0, sub_slot = 0;

/* ---------- outils ---------- */

int wrap(int v, int n) { return n <= 0 ? 0 : (v % n + n) % n; }
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void sfx(SfxId id) { synth_play(id, 1.0f, 0.0f); }

void toast(const char *text)
{
    toast_text = text;
    toast_timer = 2.5f;
}

static void apply_settings(void)
{
    synth_set_volumes(options.vol_master, options.vol_music, options.vol_sfx);
    render_set_camera(options.cam_distance, options.cam_height, options.cam_speed);
    render_set_ambience(options.stadium, options.crowd, kit_rgb(options.banner));
    render_set_ball_style(options.ball_style);
    input_set_preset(options.control_preset);
}

void persist_options(void)
{
    if (save_write_options(&options) != SAVE_OK) toast(TR(S_SAVE_ERROR));
}

int menu_move(const InputState *in, int count)
{
    int before = cursor;
    if (in->up) cursor = wrap(cursor - 1, count);
    if (in->down) cursor = wrap(cursor + 1, count);
    if (cursor != before) sfx(SFX_MENU_MOVE);
    return cursor;
}

const ClubData *club_by_index(int idx)
{
    if (idx < 0) return NULL;
    if (idx < DB_CLUBS) return &db[idx];
    idx -= DB_CLUBS;
    return idx < custom.count ? &custom.clubs[idx] : NULL;
}

int club_index_count(void) { return 1 + DB_CLUBS + custom.count; }

static int in_menus(Screen s)
{
    return s != SCREEN_MATCH && s != SCREEN_PAUSE && s != SCREEN_SUBS;
}

/* transition animee entre deux ecrans de menu : volet oblique qui balaie l'ecran */
#define WIPE_TIME 0.32f
static float wipe_t;

static void draw_wipe(float dt)
{
    if (wipe_t <= 0.0f) return;
    float k = 1.0f - wipe_t / WIPE_TIME;      /* 0 -> 1 */
    wipe_t -= dt;
    float x = -140.0f + k * (SCR_WIDTH + 280.0f);
    int al = (int)(200 * (1.0f - k));
    /* ombre du volet derriere lui, bande doree, bande turquoise */
    float q[8] = { x - 220.0f, 0.0f, x, 0.0f, x - 60.0f, (float)SCR_HEIGHT, x - 280.0f, (float)SCR_HEIGHT };
    unsigned int qc[4] = { RGBA(4, 8, 22, 0), RGBA(4, 8, 22, al), RGBA(4, 8, 22, al), RGBA(4, 8, 22, 0) };
    render_quad(q, qc);
    float b[8] = { x, 0.0f, x + 14.0f, 0.0f, x - 46.0f, (float)SCR_HEIGHT, x - 60.0f, (float)SCR_HEIGHT };
    unsigned int bc[4] = { ACCENT, ACCENT, ui_shade(ACCENT, -40), ui_shade(ACCENT, -40) };
    render_quad(b, bc);
    float t[8] = { x + 20.0f, 0.0f, x + 25.0f, 0.0f, x - 35.0f, (float)SCR_HEIGHT, x - 40.0f, (float)SCR_HEIGHT };
    unsigned int tc[4] = { TEAL, TEAL, TEAL, TEAL };
    render_quad(t, tc);
}

/* horloge des animations de menu (7.0) : age de l'ecran courant et temps continu */
static float screen_age, menu_clock;
float ui_screen_age(void) { return screen_age; }

void go(Screen s)
{
    if (s != screen) screen_age = 0.0f;
    if (s != screen && in_menus(s) && in_menus(screen)) wipe_t = WIPE_TIME;
    if (s == SCREEN_MAIN && screen != SCREEN_MAIN) home_reset_anim();
    screen = s;
    cursor = 0;
    synth_set_music(in_menus(s) && s != SCREEN_RESULT ? 1 : (s == SCREEN_MATCH && options.match_music ? 2 : 0));
    if (s == SCREEN_RESULT) synth_set_music(1);
    if (s == SCREEN_PAUSE || s == SCREEN_SUBS) synth_set_crowd(0.05f);
    else if (s != SCREEN_MATCH) synth_set_crowd(0.0f);
}

/* ---------- son du match ---------- */

static void play_match_sounds(const Match *m)
{
    unsigned int ev = m->events;
    if (!ev) return;
    float pan = m->ev_x / m->hl;
    if (ev & EV_KICK)    synth_play(SFX_KICK, m->ev_power, pan);
    if (ev & EV_TOUCH)   synth_play(SFX_TOUCH, 0.5f, pan);
    if (ev & EV_BOUNCE)  synth_play(SFX_BOUNCE, m->ev_power, pan);
    if (ev & EV_CATCH)   synth_play(SFX_TOUCH, 1.0f, pan);
    if (ev & EV_TACKLE)  synth_play(SFX_BOUNCE, 0.4f, pan);
    if (ev & EV_SKILL)   synth_play(SFX_SKILL, 1.0f, pan);
    if (ev & EV_WHISTLE) synth_play(SFX_WHISTLE, 0.7f, 0.0f);
    if (ev & EV_SUB)     synth_play(SFX_MENU_OK, 0.6f, 0.0f);
    if (ev & EV_GOAL)    { synth_play(SFX_CHEER, 1.0f, 0.0f); synth_play(SFX_WHISTLE, 1.0f, 0.0f); }
    if (ev & EV_HALFTIME) synth_play(SFX_WHISTLE_END, 1.0f, 0.0f);
    else if (ev & EV_KICKOFF) synth_play(SFX_WHISTLE, 1.0f, 0.0f);
    if (ev & EV_END)     synth_play(SFX_WHISTLE_END, 1.0f, 0.0f);
    if (ev & EV_POST)    { synth_play(SFX_BOUNCE, 1.0f, pan); synth_play(SFX_CHEER, 0.35f, 0.0f); }
    if (ev & EV_CARD)    synth_play(SFX_WHISTLE, 1.0f, 0.0f);
}

/* ---------- presentation : commentaire, cartons, coup d'envoi ---------- */

#define COMMENT_TIME 2.4f
static char comment_text[64];
static float comment_timer, card_timer, kickoff_timer, crowd_boost, save_popup_clock;
static int card_player = -1, card_red;
/* commentaire enrichi : phrase de contexte apres un but, ambiance pendant les temps calmes, reperes du chrono */
static char goal_comment[64];
static float quiet_timer;
static int ambient_i, trailed[2], cue_last, prev_golden, prev_shootout;
static int acro_seen[2], stakes_said, offside_seen[2];

static void comment_reset(void)
{
    goal_comment[0] = 0;
    quiet_timer = 0.0f;
    ambient_i = trailed[0] = trailed[1] = cue_last = prev_golden = prev_shootout = 0;
    acro_seen[0] = acro_seen[1] = stakes_said = offside_seen[0] = offside_seen[1] = 0;
    comment_text[0] = 0;
    comment_timer = card_timer = crowd_boost = 0.0f;
    kickoff_timer = 1.6f;
    card_player = -1;
    save_popup_clock = 1e9f;
}

/* nom d'equipe pour le commentaire : abreviation si le nom est trop long pour le bandeau */
static const char *team_label(const Match *m, int t)
{
    return render_text_width(m->teams[t].name, 1) > 110 ? m->teams[t].abbr : m->teams[t].name;
}

static void comment_say(const char *text)
{
    snprintf(comment_text, sizeof comment_text, "%s", text);
    comment_timer = COMMENT_TIME + 0.6f;
    quiet_timer = 0.0f;
}

/* Phrase de contexte d'un but : affichee une fois la celebration (et le ralenti) terminee. */
static void goal_context(const Match *m)
{
    int t = m->last_scorer_team, o = 1 - t;
    int st = m->score[t], so = m->score[o];
    float total = m->settings.duration_min * 60.0f;
    const char *team = team_label(m, t);
    int tally = m->scorer >= 0 ? m->teams[t].stats[m->players[m->scorer].squad_index].goals : 0;
    const char *who = m->scorer >= 0 ? m->players[m->scorer].data.name : team;
    int acro = m->acro_goals[t] > acro_seen[t];
    acro_seen[t] = m->acro_goals[t];
    if (m->scorer < 0) snprintf(goal_comment, sizeof goal_comment, "Contre son camp ! Cadeau pour %s", team);
    else if (acro) snprintf(goal_comment, sizeof goal_comment, "But acrobatique de %s ! Somptueux", who);
    else if (m->long_goal) snprintf(goal_comment, sizeof goal_comment, "De loin ! Le but de %s compte double", who);
    else if (tally >= 3) snprintf(goal_comment, sizeof goal_comment, "Coup du chapeau pour %s !", who);
    else if (trailed[t] && st == so + 1) snprintf(goal_comment, sizeof goal_comment, "Quel retournement de %s !", team);
    else if (tally == 2) snprintf(goal_comment, sizeof goal_comment, "Doublé de %s !", who);
    else if (st == so) snprintf(goal_comment, sizeof goal_comment, "%s égalise ! Tout est à refaire", team);
    else if (m->time_left < total * 0.15f && st == so + 1) snprintf(goal_comment, sizeof goal_comment, "But tardif ! %s passe devant", team);
    else if (st == so + 1) snprintf(goal_comment, sizeof goal_comment, "%s prend l'avantage !", team);
    else if (st >= so + 3) snprintf(goal_comment, sizeof goal_comment, "Festival de %s !", team);
    else if (st < so) snprintf(goal_comment, sizeof goal_comment, "%s réduit l'écart", team);
    else snprintf(goal_comment, sizeof goal_comment, "%s fait le break", team);
    if (so > st) trailed[t] = 1;
    if (st > so) trailed[o] = 1;
}

/* Temps calme : une phrase d'ambiance selon la physionomie du match. */
static void comment_ambient(const Match *m)
{
    unsigned v[2][8];
    ui_team_stats(m, v);
    float total = m->settings.duration_min * 60.0f, el = total - m->time_left;
    char buf[64];
    static const char *const generic[4] = { "Le public pousse derrière son équipe", "Ça joue vite sur ce terrain !",
                                            "Les entraîneurs donnent de la voix", "Le match cherche son rythme" };
    int dom = v[0][0] >= 62 ? 0 : v[1][0] >= 62 ? 1 : -1;
    int lead = m->score[0] > m->score[1] ? 0 : m->score[1] > m->score[0] ? 1 : -1;
    /* enjeu du match (mode, journee, finale) : une fois, au premier temps calme */
    const char *title = tv_title();
    if (!stakes_said && title && title[0] && strcmp(title, "Match amical") != 0) {
        stakes_said = 1;
        snprintf(buf, sizeof buf, "Enjeu : %s", title);
        comment_say(buf);
        return;
    }
    /* infériorite numerique (exclusion temporaire) */
    for (int t = 0; t < 2; t++) {
        int out = 0;
        for (int i = 0; i < m->num_players; i++) out += m->players[i].team == t && m->players[i].sinbin_timer > 0.0f;
        if (out > 0) { snprintf(buf, sizeof buf, "%s joue en infériorité numérique", team_label(m, t)); comment_say(buf); return; }
    }
    /* piege du hors-jeu : la defense adverse monte bien */
    for (int t = 0; t < 2; t++)
        if (m->offsides[t] >= 2 && m->offsides[t] > offside_seen[t]) {
            offside_seen[t] = m->offsides[t];
            snprintf(buf, sizeof buf, "%s tombe encore dans le piège du hors-jeu", team_label(m, t));
            comment_say(buf);
            return;
        }
    switch (ambient_i++ % 4) {
    case 0:
        if (dom >= 0) { snprintf(buf, sizeof buf, "%s confisque le ballon", team_label(m, dom)); comment_say(buf); return; }
        break;
    case 1:
        if (lead >= 0) { snprintf(buf, sizeof buf, "%s gère son avance", team_label(m, lead)); comment_say(buf); return; }
        if (el > total * 0.4f && m->score[0] == 0 && m->score[1] == 0) { comment_say("Toujours 0-0, les défenses tiennent"); return; }
        break;
    case 2:
        for (int t = 0; t < 2; t++)
            if (v[1 - t][1] >= v[t][1] + 4) {
                snprintf(buf, sizeof buf, "Le gardien de %s est très sollicité", team_label(m, t));
                comment_say(buf);
                return;
            }
        break;
    default:
        break;
    }
    comment_say(generic[(ambient_i / 4) % 4]);
}

/* Temps additionnel affiche en minutes d'un match de 90 minutes (panneau du quatrieme arbitre). */
static int added_minutes(const Match *m)
{
    float half = (float)m->settings.duration_min * 30.0f;
    if (half <= 0.0f) return 1;
    int n = (int)ceilf(m->added_total / half * 45.0f);
    return n < 1 ? 1 : n;
}

/* Une phrase courte pour chaque fait de jeu (bandeau de commentaire). */
static void comment_update(const Match *m, float dt)
{
    if (m->events & EV_GOAL && !m->so_live) goal_context(m);
    if (goal_comment[0] && m->state != STATE_GOAL) { comment_say(goal_comment); goal_comment[0] = 0; }
    if (m->golden_goal && !prev_golden && !m->shootout) comment_say("Prolongation : le prochain but est en or !");
    if (m->shootout && !prev_shootout) comment_say("Place à la séance de tirs au but !");
    if (m->events & EV_HALFTIME) {
        char hb[64];
        snprintf(hb, sizeof hb, "Mi-temps ! Changement de côté, %s engage", team_label(m, m->kickoff_team));
        comment_say(hb);
    }
    if (m->events & EV_ADDED) {
        static char ab[64];
        snprintf(ab, sizeof ab, "Le 4e arbitre annonce %d minute%s de plus", added_minutes(m),
                 added_minutes(m) > 1 ? "s" : "");
        comment_say(ab);
    }
    prev_golden = m->golden_goal;
    prev_shootout = m->shootout;
    /* reperes du chrono : derniere minute, dernieres secondes */
    if (m->state == STATE_PLAYING && !m->golden_goal && !m->shootout) {
        int cue = m->time_left <= 10.0f ? 2 : m->time_left <= 60.0f && m->settings.duration_min > 1 ? 1 : 0;
        if (cue > cue_last) comment_say(cue == 2 ? "Dernières secondes !" : "Plus qu'une minute à jouer !");
        cue_last = cue;
    }
    quiet_timer += dt;
    if (quiet_timer > 11.0f && comment_timer <= 0.0f && m->state == STATE_PLAYING && !m->setpiece && !m->shootout)
        comment_ambient(m);
    if (comment_timer > 0.0f) comment_timer -= dt;
    if (card_timer > 0.0f) card_timer -= dt;
    if (kickoff_timer > 0.0f) kickoff_timer -= dt;
    crowd_boost *= 1.0f - fminf(1.0f, 1.2f * dt);
    if (m->events & EV_KICKOFF) kickoff_timer = 1.6f;
    if (m->events & EV_CHANCE) crowd_boost = fmaxf(crowd_boost, 0.35f);
    if (m->events & EV_CARD) {
        card_player = m->last_card_player;
        card_red = m->last_card_red;
        card_timer = 2.6f;
    }
    if (m->highlight == HL_NONE || m->highlight_player < 0) return;
    static const char *const fmt[HL_COUNT] = {
        [HL_SHOT] = "Frappe de %s !", [HL_SAVE] = "Arrêt de %s !", [HL_PARRY] = "Parade de %s !",
        [HL_POST] = "Sur le poteau ! %s n'a pas de chance", [HL_OVER] = "%s envoie au-dessus",
        [HL_WIDE] = "C'est à côté pour %s", [HL_TACKLE] = "Beau tacle de %s",
        [HL_INTERCEPT] = "Interception de %s", [HL_SKILL_STEPOVER] = "Passement de jambes de %s !",
        [HL_SKILL_ROULETTE] = "Roulette de %s !", [HL_SKILL_KNOCK] = "%s pousse et s'envole !",
        [HL_SKILL_FAKE] = "Feinte de frappe de %s !", [HL_SKILL_FLICK] = "Sombrero de %s !",
        [HL_SKILL_NUTMEG] = "Petit pont de %s !", [HL_HEADER] = "Tête de %s !",
        [HL_VOLLEY] = "Reprise de volée de %s !", [HL_YELLOW] = "Carton jaune pour %s",
        [HL_RED] = "Carton rouge : %s exclu !", [HL_PUNCH] = "%s boxe le ballon",
        [HL_SMOTHER] = "%s plonge dans les pieds !", [HL_CHIP] = "Piqué de %s !",
        [HL_GIVE_GO] = "Une-deux pour %s", [HL_RUN_CALL] = "Appel en profondeur de %s",
        [HL_ORIENTED] = "Contrôle orienté de %s", [HL_OFFSIDE] = "Hors-jeu de %s", [HL_FAKE_SHOT] = "Feinte de frappe de %s",
        [HL_BICYCLE] = "Retourné acrobatique de %s !", [HL_SCISSORS] = "Ciseau de %s !", [HL_ADVANTAGE] = "Avantage ! %s peut continuer",
        [HL_ADV_BACK] = "L'avantage n'a rien donné : l'arbitre revient à la faute sur %s",
        [HL_DOGSO] = "Occasion de but manifeste annulée par %s !",
        [HL_COUNTER] = "Contre-attaque menée par %s !", [HL_FOULS] = "Jaune pour %s : trop de fautes",
    };
    const char *f = fmt[m->highlight];
    if (!f) return;
    /* une frappe banale n'ecrase pas un commentaire plus fort encore affiche */
    if (m->highlight == HL_SHOT && comment_timer > 1.2f) return;
    snprintf(comment_text, sizeof comment_text, f, m->players[m->highlight_player].data.name);
    comment_timer = COMMENT_TIME;
    quiet_timer = 0.0f;
}

static void draw_comment(const Match *m)
{
    if (comment_timer <= 0.0f || m->state == STATE_GOAL || !comment_text[0]) return;
    float k = fminf(1.0f, (COMMENT_TIME - comment_timer) * 6.0f) * fminf(1.0f, comment_timer * 4.0f);
    int w = render_text_width(comment_text, 1) + 24;
    if (w > SCR_WIDTH - 200) w = SCR_WIDTH - 200;
    int x = SCR_WIDTH - w - 8, y = 10;
    int al = (int)(255 * k);
    ui_slant(x, y, w, 15, 4, RGBA(10, 18, 42, al * 225 / 255), RGBA(3, 6, 18, al * 235 / 255));
    render_rect(x + 4, y + 13, (int)((w - 8) * k), 2, TEAL);
    render_text(x + 12, y + 3, 1, RGBA(255, 255, 255, al), comment_text);
}

/* Carton brandi (en haut a droite) et compteur des joueurs exclus sous le tableau d'affichage. */
static void draw_cards(const Match *m)
{
    if (card_timer > 0.0f && card_player >= 0) {
        const Player *p = &m->players[card_player];
        float k = fminf(1.0f, (2.6f - card_timer) * 5.0f);
        int x = SCR_WIDTH - 150, y = 32;
        ui_grad(x, y, 142, 30, RGBA(10, 16, 36, (int)(225 * k)), RGBA(3, 6, 18, (int)(235 * k)));
        unsigned int cc = card_red ? RGBA(220, 30, 30, 255) : RGBA(250, 210, 30, 255);
        render_rect(x + 8, y + 4 + (int)((1.0f - k) * 8), 14, 21, RGBA(0, 0, 0, 160));
        render_rect(x + 7, y + 3 + (int)((1.0f - k) * 8), 14, 21, cc);
        render_text(x + 30, y + 4, 1, cc, card_red ? "CARTON ROUGE" : "CARTON JAUNE");
        char buf[40];
        snprintf(buf, sizeof buf, "%d %s (%s)", p->data.number, p->data.name, m->teams[p->team].abbr);
        render_text(x + 30, y + 17, 1, WHITE, buf);
    }
    int line = 0;
    for (int i = 0; i < m->num_players; i++) {
        const Player *p = &m->players[i];
        if (p->sinbin_timer <= 0.0f) continue;
        char buf[40];
        if (p->sinbin_timer > 1.0e6f) snprintf(buf, sizeof buf, "%s  %d  expulsé", m->teams[p->team].abbr, p->data.number);
        else snprintf(buf, sizeof buf, "%s  %d  %ds", m->teams[p->team].abbr, p->data.number, (int)(p->sinbin_timer + 0.99f));
        int y = 30 + line * 12 + (m->golden_goal ? 12 : 0);
        ui_slant(8, y, render_text_width(buf, 1) + 22, 11, 3, RGBA(120, 16, 16, 220), RGBA(60, 6, 6, 230));
        render_rect(12, y + 2, 5, 7, RGBA(230, 40, 40, 255));
        render_text(20, y + 1, 1, WHITE, buf);
        line++;
    }
}


/* Nom du bouton d'une action selon le prereglage (A : facon PES, B : classique 5.0). */
const char *btn_name(int action)
{
    static const char *const names[2][BTN_COUNT] = {
        { "Carré", "X", "Triangle", "Rond", "L (bref)", "R + L", "Carré", "Rond", "X maintenu", "Carré maintenu",
          "Triangle maintenu", "L + R", "L + Triangle" },
        { "Carré", "X", "Rond", "R + Rond", "Triangle", "R + Triangle", "Carré", "R + Carré", "X maintenu",
          "Rond maintenu", "Triangle maintenu", "-", "L + Rond" },
    };
    int p = options.control_preset ? 1 : 0;
    return action >= 0 && action < BTN_COUNT ? names[p][action] : "?";
}

/* Balle arretee : rappel des commandes du tireur humain ; penalty adverse : plongeon du gardien. */
static void draw_setpiece_hint(const Match *m)
{
    if (!m->setpiece || m->state != STATE_PLAYING || m->human < 0 || match_ctx == CTX_TUTORIAL) return;
    if (m->restart_type == RESTART_KICKOFF && kickoff_timer > 0.0f) return;   /* apres le bandeau COUP D'ENVOI */
    const char *k[4] = { btn_name(BTN_SHOOT), btn_name(BTN_PASS), btn_name(BTN_THROUGH), btn_name(BTN_CROSS) };
    char title[40], line[96];
    title[0] = line[0] = 0;
    int human_team = m->players[m->human].team;
    if (m->human == m->restart_taker) {
        switch (m->restart_type) {
        case RESTART_FREEKICK:
            snprintf(title, sizeof title, "COUP FRANC");
            snprintf(line, sizeof line, "Stick viser | %s passe | %s lobée | %s tir", k[1], k[3], k[0]);
            break;
        case RESTART_CORNER:
            snprintf(title, sizeof title, "CORNER");
            snprintf(line, sizeof line, "Stick viser | %s passe | %s centre | %s tir", k[1], k[3], k[0]);
            break;
        case RESTART_THROWIN:
            snprintf(title, sizeof title, "TOUCHE");
            snprintf(line, sizeof line, "Stick viser | %s touche courte | %s longue", k[1], k[2]);
            break;
        case RESTART_PENALTY:
            snprintf(title, sizeof title, m->so_live ? "TIR AU BUT" : "PENALTY");
            snprintf(line, sizeof line, "Stick viser | %s maintenu : tir | L+%s piqué", k[0], k[0]);
            break;
        case RESTART_GOALKICK:
            snprintf(title, sizeof title, "SORTIE DE BUT");
            snprintf(line, sizeof line, "Stick viser | %s passe | %s dégagement", k[1], k[2]);
            break;
        default:
            snprintf(title, sizeof title, "COUP D'ENVOI");
            snprintf(line, sizeof line, "Stick viser | %s passe | %s passe longue", k[1], k[2]);
            break;
        }
    } else if (m->restart_type == RESTART_PENALTY && m->restart_team != human_team && m->has_keeper) {
        snprintf(title, sizeof title, m->so_live ? "TIR AU BUT ADVERSE" : "PENALTY ADVERSE");
        snprintf(line, sizeof line, "Stick vers un côté au tir : plongeon du gardien");
    } else {
        return;
    }
    int w = render_text_width(line, 1) + 28;
    if (w > SCR_WIDTH - 16) w = SCR_WIDTH - 16;
    int x = (SCR_WIDTH - w) / 2, y = m->so_live ? 84 : 30;   /* sous le tableau de score (sous le panneau des tirs au but) */
    ui_slant(x, y, w, 30, 6, RGBA(10, 18, 42, 215), RGBA(3, 6, 18, 230));
    render_rect(x + 6, y + 28, w - 12, 2, ACCENT);
    render_text_centered(y + 4, 1, ACCENT, title);
    render_text_centered(y + 16, 1, WHITE, line);
}

/* Seance de tirs au but : tirs de chaque equipe (rond plein = marque, croix = manque). */
static void draw_shootout(const Match *m)
{
    if (!m->shootout || m->state == STATE_ENDED) return;
    int n = m->so_taken[0] > m->so_taken[1] ? m->so_taken[0] : m->so_taken[1];
    if (n < 5) n = 5;
    int first = n > 8 ? n - 8 : 0;
    int shown = n - first;
    int w = 70 + shown * 14 + 40;
    int x = (SCR_WIDTH - w) / 2, y = 44;
    render_text_centered(y - 12, 1, ACCENT, "TIRS AU BUT");
    ui_grad(x, y, w, 36, RGBA(10, 16, 36, 225), RGBA(3, 6, 18, 235));
    render_rect(x, y, w, 2, ACCENT);
    for (int t = 0; t < 2; t++) {
        int ry = y + 5 + t * 15;
        render_rect(x + 4, ry, 4, 11, render_rgb(m->teams[t].shirt));
        render_text(x + 12, ry + 2, 1, m->so_live && m->so_team == t ? ACCENT : WHITE, m->teams[t].abbr);
        for (int k = 0; k < shown; k++) {
            int idx = first + k;
            int cx = x + 52 + k * 14;
            int mark = idx < SO_MAX && idx < m->so_taken[t] ? m->so_marks[t][idx] : 0;
            unsigned int c = mark == 1 ? GOOD : mark == 2 ? BAD : RGBA(70, 78, 100, 255);
            render_rect(cx, ry + 1, 10, 10, RGBA(0, 0, 0, 140));
            render_rect(cx + 1, ry + 2, 8, 8, c);
            if (mark == 2) render_text(cx + 1, ry + 2, 1, WHITE, "x");
        }
        char buf[8];
        snprintf(buf, sizeof buf, "%d", m->pens[t]);
        render_text(x + w - 22, ry + 2, 1, WHITE, buf);
    }
}

static void draw_kickoff_banner(const Match *m)
{
    if (kickoff_timer <= 0.0f || m->state != STATE_PLAYING || match_ctx == CTX_TUTORIAL) return;
    float k = fmaxf(0.0f, fminf(1.0f, (1.6f - kickoff_timer) * 5.0f) * fminf(1.0f, kickoff_timer * 4.0f));
    const char *t = "COUP D'ENVOI";
    int w = render_text_width(t, 2) + 44;
    int x = (SCR_WIDTH - w) / 2;
    int y = 52 - (int)((1.0f - k) * 30);
    ui_slant(x, y, w, 24, 8, RGBA(18, 28, 60, (int)(230 * k)), RGBA(4, 8, 22, (int)(240 * k)));
    ui_slant(x - 2, y + 24, w, 3, 1, TEAL, TEAL);
    render_text_centered(y + 5, 2, WHITE, t);
}

static void update_crowd(const Match *m)
{
    float d = m->hl - fabsf(m->ball.x);
    float close = 1.0f - d / (m->hl * 0.6f);
    if (close < 0.0f) close = 0.0f;
    static const float density[3] = { 0.6f, 1.0f, 1.3f };
    float k = density[clampi(options.crowd, 0, 2)];
    /* humeur du public (7.0) : il se tait quand son equipe (0) est largement menee, s'enflamme en fin de match serree */
    int diff = m->score[0] - m->score[1];
    float total = m->settings.duration_min * 60.0f;
    float mood = diff <= -2 ? 0.7f : 1.0f;
    if (!m->training && diff >= -1 && diff <= 1 && (m->golden_goal || m->time_left < total * 0.2f)) mood = 1.25f;
    synth_set_crowd(fminf(0.8f, (0.10f + 0.25f * close + crowd_boost) * k * mood));
}

/* Chant selon le score (7.0) : le public est celui de l'equipe 0 (a domicile).
 * Large avance : chant de victoire ; mene de deux buts : sifflets ; fin serree : tambours. */
SfxId crowd_chant_choice(const Match *m, int after_goal, unsigned int salt)
{
    int diff = m->score[0] - m->score[1];
    float total = m->settings.duration_min * 60.0f;
    int late = !m->training && (m->golden_goal || m->time_left < fmaxf(45.0f, total * 0.2f));
    if (after_goal) return m->last_scorer_team == 1 && diff <= -2 ? SFX_CHANT_WHISTLES :
                           diff >= 2 ? SFX_CHANT_VICTORY : SFX_CHANT_SING;
    if (diff >= 2) return salt % 2 ? SFX_CHANT_VICTORY : SFX_CHANT_SING;
    if (diff <= -2) return salt % 3 ? SFX_CHANT_WHISTLES : SFX_CHANT_CLAP;
    if (late && diff >= -1 && diff <= 1) return salt % 3 ? SFX_CHANT_DRUMS : SFX_CHANT_CLAP;
    if (diff == 1) return salt % 2 ? SFX_CHANT_SING : SFX_CHANT_CLAP;
    return SFX_CHANT_CLAP;
}

/* Chants de tribune (4.0) : claps reguliers, chant "o-le" quand l'equipe mene ou vient de marquer. */
static float chant_timer = 12.0f;
static int chant_after_goal;
static void crowd_chants(const Match *m, float dt)
{
    if (options.crowd <= 0 && chant_timer > 30.0f) chant_timer = 30.0f;
    if (m->events & EV_GOAL) { chant_after_goal = 1; chant_timer = 3.5f; }
    if (m->state != STATE_PLAYING && !chant_after_goal) return;
    chant_timer -= dt;
    if (chant_timer > 0.0f) return;
    float strength = 0.45f + 0.25f * (float)clampi(options.crowd, 0, 2);
    SfxId id = crowd_chant_choice(m, chant_after_goal, seed_counter + (unsigned)m->time_left);
    synth_play(id, strength, 0.0f);
    chant_after_goal = 0;
    static const float gap[3] = { 45.0f, 26.0f, 16.0f };
    chant_timer = gap[clampi(options.crowd, 0, 2)] + (float)((seed_counter * 7u + (unsigned)(m->time_left * 10.0f)) % 9u);
    /* fin de match serree : la tribune ne lache plus */
    if (id == SFX_CHANT_DRUMS) chant_timer *= 0.45f;
}

/* ---------- match de demonstration ---------- */

static void restart_demo(void)
{
    TeamSetup h, a;
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    s.modifiers = 0;
    const ClubData *ch = club_by_index(options.home_club), *ca = club_by_index(options.away_club);
    team_setup_from_club(&h, ch, s.team_size, s.goal_type == GOAL_HANDBALL);
    team_setup_from_club(&a, ca, s.team_size, s.goal_type == GOAL_HANDBALL);
    match_init(&demo, &s, &h, &a, ++seed_counter);
    demo.human = -1;
}

static void run_demo(float dt)
{
    match_update(&demo, NULL, dt);
    if (demo.state == STATE_ENDED) restart_demo();
}

void draw_backdrop(float dt)
{
    /* le stade en 3D survole par une camera de grue, derriere les menus */
    render_set_flyover(1);
    render_scene(&demo, dt);
    render_set_flyover(0);
    /* voile : dense a gauche (lisibilite des menus), leger a droite ; bandes sombres en haut et en bas */
    float xy[8] = { 0.0f, 0.0f, (float)SCR_WIDTH, 0.0f, (float)SCR_WIDTH, (float)SCR_HEIGHT, 0.0f, (float)SCR_HEIGHT };
    unsigned int c[4] = { RGBA(4, 10, 30, 175), RGBA(4, 10, 30, 70), RGBA(4, 10, 30, 70), RGBA(4, 10, 30, 175) };
    render_quad(xy, c);
    ui_grad(0, 0, SCR_WIDTH, 60, RGBA(2, 6, 20, 140), RGBA(2, 6, 20, 0));
    ui_grad(0, SCR_HEIGHT - 70, SCR_WIDTH, 70, RGBA(2, 6, 20, 0), RGBA(2, 6, 20, 170));
    /* 8.0 : faisceaux de lumiere obliques qui balaient l'ecran et poussieres dorees en suspension */
    for (int k = 0; k < 3; k++) {
        float span = (float)SCR_WIDTH + 260.0f;
        float bx = fmodf(menu_clock * (22.0f + 9.0f * (float)k) + (float)k * 190.0f, span) - 160.0f;
        float bw = 34.0f + 22.0f * (float)k;
        float q[8] = { bx + 90.0f, 0.0f, bx + 90.0f + bw, 0.0f, bx + bw, (float)SCR_HEIGHT, bx, (float)SCR_HEIGHT };
        unsigned int a0 = RGBA(255, 236, 170, 0), a1 = RGBA(255, 236, 170, 16 - 4 * k);
        unsigned int qc[4] = { a0, a1, a0, a1 };
        render_quad(q, qc);
    }
    for (int k = 0; k < 26; k++) {
        unsigned hsh = (unsigned)k * 2654435761u;
        float sp = 6.0f + (float)(hsh % 13u);
        float px = (float)(hsh % (unsigned)SCR_WIDTH) + 10.0f * sinf(menu_clock * 0.7f + (float)k);
        float py = (float)SCR_HEIGHT - fmodf(menu_clock * sp + (float)((hsh >> 8) % (unsigned)SCR_HEIGHT), (float)SCR_HEIGHT + 10.0f);
        int a = 60 + (int)(60.0f * (0.5f + 0.5f * sinf(menu_clock * 2.0f + (float)k)));
        render_rect((int)px, (int)py, k % 3 == 0 ? 2 : 1, k % 3 == 0 ? 2 : 1, RGBA(255, 220, 120, a));
    }
}

/* ---------- style ---------- */

unsigned int ui_alpha(unsigned int c, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (c & 0x00FFFFFFu) | ((unsigned)a << 24);
}

unsigned int ui_shade(unsigned int c, int add)
{
    int r = (int)(c & 255) + add, g = (int)((c >> 8) & 255) + add, b = (int)((c >> 16) & 255) + add;
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return (c & 0xFF000000u) | ((unsigned)b << 16) | ((unsigned)g << 8) | (unsigned)r;
}

void ui_grad(int x, int y, int w, int h, unsigned int top, unsigned int bottom)
{
    float xy[8] = { (float)x, (float)y, (float)(x + w), (float)y, (float)(x + w), (float)(y + h), (float)x, (float)(y + h) };
    unsigned int c[4] = { top, top, bottom, bottom };
    render_quad(xy, c);
}

void ui_hgrad(int x, int y, int w, int h, unsigned int left, unsigned int right)
{
    float xy[8] = { (float)x, (float)y, (float)(x + w), (float)y, (float)(x + w), (float)(y + h), (float)x, (float)(y + h) };
    unsigned int c[4] = { left, right, right, left };
    render_quad(xy, c);
}

/* parallelogramme penche vers la droite : le haut est decale de skew pixels */
void ui_slant(int x, int y, int w, int h, int skew, unsigned int top, unsigned int bottom)
{
    float xy[8] = { (float)(x + skew), (float)y, (float)(x + w + skew), (float)y, (float)(x + w), (float)(y + h),
                    (float)x, (float)(y + h) };
    unsigned int c[4] = { top, top, bottom, bottom };
    render_quad(xy, c);
}

/* ---------- dessin commun ---------- */

void draw_panel(int x, int y, int w, int h)
{
    render_rect(x + 3, y + 3, w, h, RGBA(0, 0, 0, 80));             /* ombre portee */
    ui_grad(x, y, w, h, NAVY_T, NAVY_B);
    ui_grad(x, y, w, h / 3, RGBA(255, 255, 255, 18), RGBA(255, 255, 255, 0));   /* reflet */
    render_rect(x, y, w, 2, ACCENT);
    ui_slant(x + w - 46, y + 2, 40, 3, 3, TEAL, TEAL);              /* liseré */
    render_rect(x, y + h - 1, w, 1, RGBA(255, 255, 255, 30));
}

/* fenetre avec un bandeau de titre incline */
void draw_window(int x, int y, int w, int h, const char *title)
{
    draw_panel(x, y, w, h);
    if (!title) return;
    int tw = render_text_width(title, 1) + 26;
    ui_slant(x, y + 2, tw, 16, 8, ui_shade(ACCENT, 20), ui_shade(ACCENT, -40));
    render_text(x + 8, y + 6, 1, RGBA(18, 18, 24, 255), title);
}

/* titre d'ecran : grand bandeau incline en haut a gauche */
void draw_screen_title(const char *title, const char *sub)
{
    int tw = render_text_width(title, 2) + 36;
    /* entree du bandeau (7.0) : il glisse depuis la gauche, le sous-titre apparait ensuite */
    float k = fminf(1.0f, screen_age * 5.0f);
    k = 1.0f - (1.0f - k) * (1.0f - k);
    int ox = (int)((1.0f - k) * (float)(-tw - 20));
    ui_slant(-10 + ox, 6, tw + 10, 26, 10, RGBA(10, 18, 40, 235), RGBA(4, 8, 20, 245));
    ui_slant(tw - 4 + ox, 6, 6, 26, 10, ACCENT, ui_shade(ACCENT, -50));
    ui_slant(tw + 6 + ox, 6, 3, 26, 10, TEAL, TEAL);
    render_text(12 + ox, 11, 2, WHITE, title);
    float ks = fmaxf(0.0f, fminf(1.0f, screen_age * 4.0f - 0.6f));
    if (sub && ks > 0.0f) render_text(tw + 22, 16, 1, ui_alpha(GREY, (int)(255.0f * ks)), sub);
}

/* barre de selection : degrade dore qui s'efface vers la droite, avec un repere a gauche.
 * 8.0 : la barre glisse d'une ligne a l'autre (ressort amorti), halo exterieur, chevron qui bat la
 * mesure et eclat bref a chaque changement de ligne. */
static int select_calls;
static float sel_gy = -1.0f, sel_gx, sel_flash;
static int sel_last_y = -9999, sel_last_x = -9999;

void draw_select(int x, int y, int w, int h)
{
    int first = select_calls++ == 0;
    if (first) {
        if (y != sel_last_y || x != sel_last_x) {
            if (sel_gy < 0.0f || abs(y - sel_last_y) > 90 || abs(x - sel_last_x) > 120) { sel_gy = (float)y; sel_gx = (float)x; }
            sel_flash = 1.0f;
            sel_last_y = y; sel_last_x = x;
        }
        sel_gy += ((float)y - sel_gy) * 0.38f;
        sel_gx += ((float)x - sel_gx) * 0.38f;
        if (fabsf(sel_gy - (float)y) < 0.5f) sel_gy = (float)y;
        if (fabsf(sel_gx - (float)x) < 0.5f) sel_gx = (float)x;
        y = (int)(sel_gy + 0.5f);
        x = (int)(sel_gx + 0.5f);
        sel_flash *= 0.88f;
    }
    float pulse = 0.5f + 0.5f * sinf(menu_clock * 3.2f);
    /* halo */
    ui_hgrad(x - 2, y - 2, w + 4, 2, RGBA(255, 200, 40, 40 + (int)(30.0f * pulse)), RGBA(255, 200, 40, 0));
    ui_hgrad(x - 2, y + h, w + 4, 2, RGBA(255, 200, 40, 40 + (int)(30.0f * pulse)), RGBA(255, 200, 40, 0));
    ui_hgrad(x, y, w, h, RGBA(255, 200, 40, 130 + (int)(30.0f * pulse) + (first ? (int)(90.0f * sel_flash) : 0)),
             RGBA(255, 200, 40, 10));
    render_rect(x, y, 3, h, ACCENT);
    render_rect(x, y, w, 1, RGBA(255, 230, 140, 90));
    /* chevron anime a gauche de la barre */
    {
        float cx = (float)x - 7.0f + 2.0f * sinf(menu_clock * 6.0f), cy = (float)y + (float)h * 0.5f;
        float tri[8] = { cx - 3.0f, cy - 4.0f, cx + 2.0f, cy, cx + 2.0f, cy, cx - 3.0f, cy + 4.0f };
        unsigned int tc[4] = { ACCENT, ACCENT, ACCENT, ACCENT };
        if (x > 8) render_quad(tri, tc);
    }
    float sweep = fmodf(menu_clock * 0.9f, 1.6f);
    if (sweep < 1.0f && w > 24) {
        int sx = x + (int)((float)(w - 24) * sweep);
        ui_hgrad(sx, y + 1, 12, h - 1, RGBA(255, 255, 255, 0), RGBA(255, 255, 255, 46));
        ui_hgrad(sx + 12, y + 1, 12, h - 1, RGBA(255, 255, 255, 46), RGBA(255, 255, 255, 0));
    }
}

/* titre centre en blanc, encadre de deux bandeaux inclines (dore a gauche, turquoise a droite) */
void draw_heading(int y, const char *text)
{
    int tw = render_text_width(text, 2);
    int x0 = (SCR_WIDTH - tw) / 2;
    float l[8] = { x0 - 60.0f, y + 4.0f, x0 - 10.0f, y + 4.0f, x0 - 14.0f, y + 12.0f, x0 - 64.0f, y + 12.0f };
    unsigned int lc[4] = { ui_alpha(ACCENT, 0), ACCENT, ACCENT, ui_alpha(ACCENT, 0) };
    render_quad(l, lc);
    float r[8] = { x0 + tw + 14.0f, y + 4.0f, x0 + tw + 64.0f, y + 4.0f, x0 + tw + 60.0f, y + 12.0f, x0 + tw + 10.0f, y + 12.0f };
    unsigned int rc[4] = { TEAL, ui_alpha(TEAL, 0), ui_alpha(TEAL, 0), TEAL };
    render_quad(r, rc);
    render_text_centered(y, 2, WHITE, text);
}

void draw_menu_list(const char *const *items, int count, int y, int width, int spacing)
{
    int x = (SCR_WIDTH - width) / 2;
    for (int i = 0; i < count; i++) {
        int iy = y + i * spacing;
        if (i == cursor) draw_select(x, iy - 4, width, 16);
        render_text_centered(iy, 1, i == cursor ? WHITE : GREY, items[i]);
    }
}

void draw_bar(int x, int y, int w, int h, float frac, unsigned int color)
{
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    render_rect(x, y, w, h, RGBA(0, 0, 0, 180));
    int fw = (int)((w - 2) * frac);
    ui_grad(x + 1, y + 1, fw, h - 2, ui_shade(color, 50), ui_shade(color, -40));
    if (h > 4) render_rect(x + 1, y + 1, fw, 1, RGBA(255, 255, 255, 70));
}

void draw_row(int y, int sel, const char *label, const char *value, int x0, int x1)
{
    char line[64];
    if (sel) draw_select(x0 - 8, y - 4, x1 - x0 + 16, 15);
    render_text(x0, y, 1, sel ? WHITE : GREY, label);
    if (value) {
        snprintf(line, sizeof line, sel ? "< %s >" : "%s", value);
        render_text(x1 - render_text_width(line, 1), y, 1, WHITE, line);
    }
}

void draw_help(const char *text)
{
    render_text_centered(SCR_HEIGHT - 13, 1, GREY, text);
}

/* ---------- lancement d'un match ---------- */

static void replay_reset(void);

void start_game(const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, MatchContext ctx)
{
    start_game_seeded(s, home, away, ctx, 0);
}

void start_game_seeded(const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, MatchContext ctx, uint32_t seed)
{
    replay_reset();
    last_settings = *s;
    if (home) last_home = *home; else memset(&last_home, 0, sizeof last_home);
    if (away) last_away = *away; else memset(&last_away, 0, sizeof last_away);
    match_ctx = ctx;
    ++seed_counter;
    match_init(&game, s, home, away, seed ? seed : seed_counter * 7919u);
    game.switch_mode = options.switch_mode;
    game.assist_pass = options.pass_assist;
    game.assist_shot = options.shot_assist;
    slowmo_timer = 0.0f;
    comment_reset();
    tv_match_start(ctx);
    go(SCREEN_MATCH);
    update_crowd(&game);
    sfx(SFX_WHISTLE);
}

static void restart_game(void)
{
    TeamSetup h = last_home, a = last_away;
    start_game(&last_settings, &h, &a, match_ctx);
}

static void start_exhibition(void)
{
    persist_options();
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    s.modifiers = 0;            /* les themes sont reserves au mode "Match a theme" */
    int keeper = s.goal_type == GOAL_HANDBALL;
    TeamSetup h, a;
    team_setup_from_club(&h, club_by_index(options.home_club), s.team_size, keeper);
    team_setup_from_club(&a, club_by_index(options.away_club), s.team_size, keeper);
    a.away_kit = options.home_club == options.away_club && options.home_club >= 0;
    a.ai_subs = 1;
    start_game(&s, &h, &a, CTX_EXHIBITION);
}

/* ---------- reglages d'exhibition ---------- */

enum { ROW_HOME, ROW_AWAY, ROW_FORMAT, ROW_GOALS, ROW_SURFACE, ROW_DURATION, ROW_DIFFICULTY,
       ROW_BOUNDS, ROW_FOULS, ROW_OFFSIDE, ROW_WEATHER, ROW_START, ROW_COUNT };
static const char *const weather_labels[WEATHER_COUNT] = { "Temps clair", "Pluie", "Vent de poussière", "Soirée" };
static const int durations[] = { 2, 3, 5, 8 };
#define DURATION_COUNT 4

static int duration_index(void)
{
    for (int i = 0; i < DURATION_COUNT; i++)
        if (durations[i] == options.exhibition.duration_min) return i;
    return 1;
}

static int next_club(int idx, int delta)
{
    int n = club_index_count();
    return wrap(idx + 1 + delta, n) - 1;
}

static void change_setting(int row, int delta)
{
    MatchSettings *s = &options.exhibition;
    switch (row) {
    case ROW_HOME: options.home_club = next_club(options.home_club, delta); break;
    case ROW_AWAY: options.away_club = next_club(options.away_club, delta); break;
    case ROW_FORMAT:
        s->team_size = MIN_TEAM_SIZE + wrap(s->team_size - MIN_TEAM_SIZE + delta, MAX_TEAM_SIZE - MIN_TEAM_SIZE + 1);
        break;
    case ROW_GOALS:      s->goal_type = (GoalType)wrap(s->goal_type + delta, 2); break;
    case ROW_SURFACE:    s->surface = (Surface)wrap(s->surface + delta, SURFACE_COUNT); break;
    case ROW_DURATION:   s->duration_min = durations[wrap(duration_index() + delta, DURATION_COUNT)]; break;
    case ROW_DIFFICULTY: s->difficulty = (Difficulty)wrap(s->difficulty + delta, DIFF_COUNT); break;
    case ROW_BOUNDS:     s->bounds = (Bounds)wrap(s->bounds + delta, 2); break;
    case ROW_FOULS:      s->fouls = !s->fouls; break;
    case ROW_OFFSIDE:    s->offside = !s->offside; break;
    case ROW_WEATHER:    s->weather = wrap(s->weather + delta, WEATHER_COUNT); break;
    default: return;
    }
    sfx(SFX_MENU_MOVE);
    restart_demo();
}

static const char *club_label(int idx, char *buf, int n)
{
    const ClubData *c = club_by_index(idx);
    if (!c) return TR(S_GENERIC_TEAM);
    snprintf(buf, n, "%s", c->name);   /* la note est dans la fenetre du face-a-face */
    return buf;
}

/* Fenetre du face-a-face : logos, noms, notes et etoiles des deux equipes. */
static void draw_team_card(int x, int y, int w, int idx, unsigned int fallback)
{
    char name[20];
    const ClubData *c = club_by_index(idx);
    if (c) {
        render_logo(x + w / 2, y + 18, 30, c->logo_shape, kit_rgb(c->logo_c1), kit_rgb(c->logo_c2));
        snprintf(name, sizeof name, "%.16s", c->name);
    } else {
        render_rect(x + w / 2 - 14, y + 4, 28, 28, fallback);
        snprintf(name, sizeof name, "%.16s", TR(S_GENERIC_TEAM));
    }
    render_text(x + (w - render_text_width(name, 1)) / 2, y + 40, 1, WHITE, name);
    if (c) {
        int ov = club_overall(c), stars = clampi((ov - 30) / 12 + 1, 1, 5);
        for (int k = 0; k < 5; k++)
            render_rect(x + w / 2 - 34 + k * 14, y + 54, 10, 10, k < stars ? ACCENT : RGBA(80, 80, 80, 200));
        char buf[16];
        snprintf(buf, sizeof buf, "Note %d", ov);
        render_text(x + (w - render_text_width(buf, 1)) / 2, y + 68, 1, GREY, buf);
    }
}

static void draw_versus(int x, int y, int w, int h)
{
    draw_panel(x, y, w, h);
    render_text(x + (w - render_text_width("FACE-À-FACE", 1)) / 2, y + 8, 1, ACCENT, "FACE-À-FACE");
    draw_team_card(x, y + 22, w, options.home_club, RGBA(230, 120, 30, 255));
    render_text(x + (w - 32) / 2, y + 104, 2, ACCENT, "VS");
    draw_team_card(x, y + 124, w, options.away_club, RGBA(40, 90, 200, 255));
    char buf[24];
    snprintf(buf, sizeof buf, "%dv%d", options.exhibition.team_size, options.exhibition.team_size);
    render_text(x + (w - render_text_width(buf, 1)) / 2, y + h - 18, 1, WHITE, buf);
}

static const char *setting_label(int row, char *buf, int n)
{
    static const StrId surfaces[SURFACE_COUNT] = { S_SURF_CONCRETE, S_SURF_DIRT, S_SURF_SYNTH, S_SURF_URBAN };
    static const StrId diffs[DIFF_COUNT] = { S_EASY, S_NORMAL, S_HARD, S_LEGEND };
    const MatchSettings *s = &options.exhibition;
    switch (row) {
    case ROW_HOME:       return club_label(options.home_club, buf, n);
    case ROW_AWAY:       return club_label(options.away_club, buf, n);
    case ROW_FORMAT:     snprintf(buf, n, "%d contre %d", s->team_size, s->team_size); return buf;
    case ROW_GOALS:      return TR(s->goal_type == GOAL_HANDBALL ? S_GOALS_HANDBALL : S_GOALS_SMALL);
    case ROW_SURFACE:    return TR(surfaces[s->surface]);
    case ROW_DURATION:   snprintf(buf, n, "%d minutes", s->duration_min); return buf;
    case ROW_DIFFICULTY: return TR(diffs[s->difficulty]);
    case ROW_BOUNDS:     return TR(s->bounds == BOUNDS_WALLS ? S_WALLS : S_OUTS);
    case ROW_FOULS:      return TR(s->fouls ? S_YES : S_NO);
    case ROW_OFFSIDE:
        if (s->offside && (s->bounds != BOUNDS_OUTS || s->team_size < 4)) return "Oui (sorties, 4v4 et +)";
        return TR(s->offside ? S_YES : S_NO);
    case ROW_WEATHER:    return weather_labels[clampi(s->weather, 0, WEATHER_COUNT - 1)];
    default:             return "";
    }
}

/* ---------- options ---------- */

enum { OPT_MASTER, OPT_MUSIC, OPT_SFX, OPT_FPS, OPT_CAM_DIST, OPT_CAM_HEIGHT, OPT_CAM_SPEED, OPT_PRESET,
       OPT_SWITCH, OPT_PASS, OPT_SHOT, OPT_RADAR, OPT_REPLAY, OPT_TV, OPT_STADIUM, OPT_BALL, OPT_CROWD, OPT_BANNER, OPT_MMUSIC, OPT_BACK, OPT_COUNT };
static const char *const stadium_names[STADIUM_THEMES] = { "Quartier", "Marché", "Front de mer", "Cité",
                                                            "Stade des champions" };
static const char *const crowd_names[3] = { "Clairsemé", "Normal", "Plein à craquer" };

static const char *const switch_names[3] = { "Manuel", "Semi-assisté", "Assisté" };

static void change_option(int row, int delta)
{
    switch (row) {
    case OPT_MASTER:     options.vol_master = clampi(options.vol_master + delta, 0, 10); break;
    case OPT_MUSIC:      options.vol_music = clampi(options.vol_music + delta, 0, 10); break;
    case OPT_SFX:        options.vol_sfx = clampi(options.vol_sfx + delta, 0, 10); break;
    case OPT_FPS:        options.show_fps = !options.show_fps; break;
    case OPT_CAM_DIST:   options.cam_distance = clampi(options.cam_distance + delta, 0, 4); break;
    case OPT_CAM_HEIGHT: options.cam_height = clampi(options.cam_height + delta, 0, 4); break;
    case OPT_CAM_SPEED:  options.cam_speed = clampi(options.cam_speed + delta, 0, 4); break;
    case OPT_PRESET:     options.control_preset = !options.control_preset; break;
    case OPT_SWITCH:     options.switch_mode = wrap(options.switch_mode + delta, 3); break;
    case OPT_PASS:       options.pass_assist = wrap(options.pass_assist + delta, 3); break;
    case OPT_SHOT:       options.shot_assist = !options.shot_assist; break;
    case OPT_RADAR:      options.show_radar = !options.show_radar; break;
    case OPT_REPLAY:     options.replays = !options.replays; break;
    case OPT_TV:         options.tv = !options.tv; break;
    case OPT_STADIUM:    /* les decors verrouilles (recompenses) sont sautes */
        do options.stadium = wrap(options.stadium + delta, STADIUM_THEMES);
        while (!stadium_unlocked(options.achievements, options.stadium));
        break;
    case OPT_BALL:
        do options.ball_style = wrap(options.ball_style + delta, BALL_STYLES);
        while (!ball_unlocked(options.achievements, options.ball_style));
        break;
    case OPT_CROWD:      options.crowd = clampi(options.crowd + delta, 0, 2); break;
    case OPT_BANNER:     options.banner = wrap(options.banner + delta, KIT_COLORS); break;
    case OPT_MMUSIC:     options.match_music = !options.match_music; break;
    default: return;
    }
    apply_settings();
    sfx(SFX_MENU_MOVE);
}

static void draw_options(void)
{
    static const StrId names[OPT_SWITCH] = { S_VOL_MASTER, S_VOL_MUSIC, S_VOL_SFX, S_SHOW_FPS, S_CAM_DISTANCE,
                                             S_CAM_HEIGHT, S_CAM_SPEED, S_PRESET };
    const int vals[OPT_COUNT] = { options.vol_master, options.vol_music, options.vol_sfx, 0,
                                  options.cam_distance, options.cam_height, options.cam_speed, 0, 0, 0, 0, 0,
                                  0, 0, 0, 0, 0, 0, 0, 0 };
    char buf[32];
    draw_panel(40, 14, 400, 244);
    draw_heading(20, TR(S_OPTIONS));
    /* 8.0 : liste defilante a lignes aerees (15 px) avec barre de defilement, au lieu de 20 lignes
     * serrees qui se chevauchaient */
    enum { ROWS_VIS = 13, ROW_H = 15, TOP = 46 };
    static float scroll;
    int want = cursor - ROWS_VIS / 2;
    if (want < 0) want = 0;
    if (want > OPT_COUNT - ROWS_VIS) want = OPT_COUNT - ROWS_VIS;
    scroll += ((float)want - scroll) * 0.3f;
    if (fabsf(scroll - (float)want) < 0.02f) scroll = (float)want;
    {
        int th = ROWS_VIS * ROW_H;
        int bh = th * ROWS_VIS / OPT_COUNT;
        int by = TOP - 2 + (int)((float)(th - bh) * scroll / (float)(OPT_COUNT - ROWS_VIS));
        render_rect(432, TOP - 2, 3, th, RGBA(255, 255, 255, 30));
        render_rect(432, by, 3, bh, ACCENT);
    }
    for (int i = 0; i < OPT_COUNT; i++) {
        int y = TOP + (int)(((float)i - scroll) * (float)ROW_H + 0.5f);
        if (y < TOP - 4 || y > TOP + (ROWS_VIS - 1) * ROW_H + 4) continue;
        int sel = i == cursor;
        if (sel) draw_select(50, y - 3, 376, 14);
        if (i == OPT_BACK) { render_text_centered(y, 1, sel ? ACCENT : WHITE, TR(S_BACK)); continue; }
        const char *label = i == OPT_SWITCH ? "Changement de joueur" : i == OPT_PASS ? "Passes"
                          : i == OPT_SHOT ? "Visée des tirs" : i == OPT_RADAR ? "Radar du terrain"
                          : i == OPT_REPLAY ? "Ralenti après un but" : i == OPT_TV ? "Présentation télé"
                          : i == OPT_STADIUM ? "Décor du stade" : i == OPT_BALL ? "Ballon" : i == OPT_CROWD ? "Public"
                          : i == OPT_BANNER ? "Couleur des banderoles" : i == OPT_MMUSIC ? "Musique pendant le match"
                          : TR(names[i]);
        render_text(62, y, 1, sel ? WHITE : GREY, label);
        if (i == OPT_STADIUM) {
            render_text(330, y, 1, WHITE, stadium_names[clampi(options.stadium, 0, STADIUM_THEMES - 1)]);
        } else if (i == OPT_BALL) {
            int got = 0;
            for (int k = 0; k < BALL_STYLES; k++) got += ball_unlocked(options.achievements, k);
            snprintf(buf, sizeof buf, "%s  (%d/%d)", ball_style_names[clampi(options.ball_style, 0, 3)], got, BALL_STYLES);
            render_text(330, y, 1, WHITE, buf);
        } else if (i == OPT_CROWD) {
            render_text(330, y, 1, WHITE, crowd_names[clampi(options.crowd, 0, 2)]);
        } else if (i == OPT_BANNER) {
            render_rect(312, y - 1, 12, 10, render_rgb(kit_rgb(options.banner)));
            render_text(330, y, 1, WHITE, kit_color_names[clampi(options.banner, 0, KIT_COLORS - 1)]);
        } else if (i == OPT_MMUSIC) {
            render_text(330, y, 1, WHITE, TR(options.match_music ? S_YES : S_NO));
        } else if (i == OPT_RADAR || i == OPT_REPLAY || i == OPT_TV) {
            int on = i == OPT_RADAR ? options.show_radar : i == OPT_REPLAY ? options.replays : options.tv;
            render_text(330, y, 1, WHITE, TR(on ? S_YES : S_NO));
        } else if (i == OPT_SWITCH) {
            render_text(330, y, 1, WHITE, switch_names[clampi(options.switch_mode, 0, 2)]);
        } else if (i == OPT_PASS) {
            static const char *const pn[3] = { "Assistées", "Semi-assistées", "Manuelles" };
            render_text(330, y, 1, options.pass_assist ? ACCENT : WHITE, pn[clampi(options.pass_assist, 0, 2)]);
        } else if (i == OPT_SHOT) {
            render_text(330, y, 1, options.shot_assist ? ACCENT : WHITE, options.shot_assist ? "Manuelle" : "Assistée");
        } else if (i == OPT_FPS) {
            render_text(330, y, 1, WHITE, TR(options.show_fps ? S_YES : S_NO));
        } else if (i == OPT_PRESET) {
            render_text(330, y, 1, WHITE, options.control_preset ? "B : classique" : "A : façon PES");
        } else {
            int max = i <= OPT_SFX ? 10 : 4;
            draw_bar(250, y, 120, 9, vals[i] / (float)max, sel ? ACCENT : WHITE);
            snprintf(buf, sizeof buf, "%d", vals[i]);
            render_text(384, y, 1, WHITE, buf);
        }
    }
    draw_help("Gauche/Droite : régler   Rond : retour");
}

static void draw_controls(void)
{
    char l[14][2][48];
    int n = 0;
#define CL(a, b) do { snprintf(l[n][0], 48, "%s", a); snprintf(l[n][1], 48, "%s", b); n++; } while (0)
    char t[48];
    CL("", "AVEC LE BALLON");
    CL(btn_name(BTN_PASS), "passe ; L + : une-deux");
    snprintf(t, sizeof t, "%s / R + / L +", btn_name(BTN_SHOOT));
    CL(t, "tir (jauge, stick) / enroulé / piqué");
    snprintf(t, sizeof t, "%s / %s", btn_name(BTN_THROUGH), btn_name(BTN_LOFTED));
    CL(t, "passe en profondeur / lobée");
    CL(btn_name(BTN_CROSS), "centre (passe lobée hors des couloirs)");
    snprintf(t, sizeof t, "%s + stick / %s", btn_name(BTN_SKILL), btn_name(BTN_FLICK));
    CL(t, "geste technique / sombrero");
    snprintf(t, sizeof t, "R / %s", btn_name(BTN_CANCEL));
    CL(t, "sprint (immobile : protéger) / annulation");
    CL("", "SANS LE BALLON");
    snprintf(t, sizeof t, "%s / %s", btn_name(BTN_PRESS), btn_name(BTN_TEAM_PRESS));
    CL(t, "pression / second défenseur");
    snprintf(t, sizeof t, "%s / %s", btn_name(BTN_TACKLE), btn_name(BTN_SLIDE));
    CL(t, "interception, tacle debout / glissé");
    CL(btn_name(BTN_RUSH), "sortie du gardien");
    CL("L (+ stick)", "changer de joueur ; carrière : appel");
#undef CL
    draw_panel(14, 12, 452, 248);
    draw_heading(20, TR(S_CONTROLS));
    render_text_centered(38, 1, GREY, options.control_preset ? "Préréglage B : classique" : "Préréglage A : façon PES");
    for (int i = 0; i < n; i++) {
        int y = 52 + i * 13;
        if (!l[i][0][0]) { render_text(26, y, 1, TEAL, l[i][1]); continue; }
        render_text(26, y, 1, ACCENT, l[i][0]);
        render_text(196, y, 1, WHITE, l[i][1]);
    }
    render_text_centered(228, 1, GREY, "Gauche/Droite : changer de préréglage   START : pause");
    render_text_centered(242, 1, GREY, "Menus : X valider, Rond retour");
}

static void draw_credits(void)
{
    static const char *lines[] = {
        "DEKI FOOTBALL STREET - version 12.0",
        "",
        "Conception : cahier des charges DEKI",
        "Programmation, sons et musique : générés pour le projet",
        "Outils : PSPSDK / pspdev (licences libres)",
        "Corps des joueurs : MakeHuman (CC0), Blender",
        "",
        "Musique et effets entièrement synthétisés par le jeu.",
        "Clubs, joueurs, villes et compétitions : fictifs.",
        "Aucune marque, aucun joueur réel.",
        "",
        "Détails : docs/credits-licences.md",
    };
    draw_panel(30, 30, 420, 212);
    draw_heading(40, TR(S_CREDITS));
    for (int i = 0; i < 11; i++) render_text_centered(70 + i * 14, 1, i == 0 ? ACCENT : WHITE, lines[i]);
    draw_help("X : retour");
}

/* ---------- tutoriel (§10.2) ---------- */

typedef struct { const char *title, *text; } TutoStep;
static const TutoStep tuto_steps[] = {
    { "Se déplacer", "Utilisez le stick ou la croix pour courir." },
    { "Sprinter", "Maintenez R en courant (l'endurance baisse)." },
    { "Passer", "Avec le ballon, visez un coéquipier et faites une passe." },
    { "Geste technique", "Geste (préréglage A : L bref) + stick : feinte, crochet, roulette." },
    { "Tirer", "Maintenez tir, visez au stick, relâchez. Marquez !" },
    { "Tacler", "Sans le ballon : Carré tacle debout ; glissé : Rond (B : R + Carré)." },
    { "Changer de joueur", "L (+ stick) pour contrôler un autre joueur." },
};
#define TUTO_COUNT 7
static int tuto_step;
static float tuto_progress, tuto_done_timer;
static int tuto_prev_human, tuto_prev_score;
static unsigned tuto_prev_passes, tuto_prev_tackles;

static unsigned team_stat_sum(const Match *m, int team, int which)
{
    unsigned s = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        const PlayerStats *st = &m->teams[team].stats[k];
        s += which == 0 ? st->passes_ok : st->tackles;
    }
    return s;
}

static void tuto_begin_step(void)
{
    tuto_progress = 0.0f;
    tuto_prev_human = game.human;
    tuto_prev_score = game.score[0];
    tuto_prev_passes = team_stat_sum(&game, 0, 0);
    tuto_prev_tackles = team_stat_sum(&game, 0, 1);
    if (tuto_step == 5) {
        /* le ballon est donne a un adversaire qui avance doucement */
        Player *o = &game.players[game.team_size + 2];
        Player *h = &game.players[game.human];
        o->x = h->x + 4.0f; o->z = h->z;
        game.ball.x = o->x - 0.5f; game.ball.z = o->z; game.ball.y = BALL_RADIUS;
        game.ball.vx = game.ball.vz = 0.0f;
        game.ball.last_team = 1;
        game.ball.held_by = -1;
    }
}

static void start_tutorial(void)
{
    MatchSettings s;
    settings_default(&s);
    s.team_size = 4;
    s.fouls = 0;
    s.duration_min = 99;
    s.difficulty = DIFF_EASY;
    start_game(&s, NULL, NULL, CTX_TUTORIAL);
    game.passive_team = 1;
    tuto_step = 0;
    tuto_done_timer = 0.0f;
    tuto_begin_step();
}

static void update_tutorial(const InputState *in, float dt)
{
    if (tuto_step >= TUTO_COUNT) {
        tuto_done_timer += dt;
        if (tuto_done_timer > 3.0f || in->confirm) {
            options.tutorial_done = 1;
            persist_options();
            restart_demo();
            go(SCREEN_MAIN);
        }
        return;
    }
    const Player *h = &game.players[game.human];
    float v = sqrtf(h->vx * h->vx + h->vz * h->vz);
    int done = 0;
    switch (tuto_step) {
    case 0: tuto_progress += v * dt / 12.0f; done = tuto_progress >= 1.0f; break;
    case 1: if (in->sprint && v > 6.5f) tuto_progress += dt / 1.5f; done = tuto_progress >= 1.0f; break;
    case 2: done = team_stat_sum(&game, 0, 0) > tuto_prev_passes; break;
    case 3: done = (game.events & EV_SKILL) != 0; break;
    case 4: done = game.score[0] > tuto_prev_score; break;
    case 5: tuto_progress += dt;
            done = team_stat_sum(&game, 0, 1) > tuto_prev_tackles ||
                   (tuto_progress > 0.5f && game.ball.controller >= 0 && game.players[game.ball.controller].team == 0);
            break;
    case 6: done = game.human != tuto_prev_human; break;
    }
    if (done && game.state != STATE_GOAL) {
        sfx(SFX_MENU_OK);
        tuto_step++;
        if (tuto_step < TUTO_COUNT) tuto_begin_step();
    }
}

static void draw_tutorial(void)
{
    char buf[48];
    draw_panel(40, 6, 400, 50);
    if (tuto_step >= TUTO_COUNT) {
        draw_heading(14, "TUTORIEL TERMINÉ !");
        render_text_centered(36, 1, WHITE, "Vous êtes prêt pour la rue.");
        return;
    }
    snprintf(buf, sizeof buf, "Étape %d/%d : %s", tuto_step + 1, TUTO_COUNT, tuto_steps[tuto_step].title);
    render_text_centered(12, 1, ACCENT, buf);
    render_text_centered(28, 1, WHITE, tuto_steps[tuto_step].text);
    if (tuto_step <= 1) draw_bar(160, 42, 160, 7, tuto_progress, GOOD);
    else {
        char hint[96];
        snprintf(hint, sizeof hint, "%s passe   %s tir / tacle   %s geste", btn_name(BTN_PASS), btn_name(BTN_SHOOT),
                 btn_name(BTN_SKILL));
        render_text_centered(42, 1, GREY, hint);
    }
}

/* ---------- HUD ---------- */

/* ---------- ralenti apres un but ----------
 * Chaque image du match est copiee dans un tampon circulaire (le Match ne fait que quelques Ko).
 * Apres le bandeau du but, les dernieres secondes sont rejouees au ralenti avec une camera TV. */
#define REPLAY_FRAMES 240           /* 4 s a 60 images/s */
#define GOAL_BANNER_TIME GOAL_PAUSE
static Match replay_buf[REPLAY_FRAMES];
static int replay_head, replay_count;
static int replay_on, replay_done, replay_prev_state, replay_pass, replay_angle;
static float replay_pos, replay_len, replay_blink, replay_angle_t;
static const char *const angle_names[REPLAY_CAM_COUNT] = { "", "Bord du terrain", "Derrière le but", "Plan large",
                                                            "Gros plan", "Caméra aérienne", "Vue du gardien",
                                                            "Caméra tournante" };

static int replay_active(void) { return replay_on; }

static void replay_reset(void)
{
    replay_count = replay_on = replay_done = 0;
    replay_prev_state = STATE_RESTART;
    render_set_replay_camera(0);
}

static void replay_record(const Match *m)
{
    if (m->state == STATE_PLAYING && replay_prev_state != STATE_PLAYING) replay_count = 0;   /* nouvelle action */
    replay_prev_state = m->state;
    if (m->state != STATE_PLAYING && !(m->state == STATE_GOAL && m->state_timer > GOAL_PAUSE - 0.7f)) return;
    replay_buf[replay_head] = *m;
    replay_head = (replay_head + 1) % REPLAY_FRAMES;
    if (replay_count < REPLAY_FRAMES) replay_count++;
}

static const Match *replay_frame(void)
{
    int k = (int)replay_pos;
    if (k >= replay_count) k = replay_count - 1;
    return &replay_buf[(replay_head - replay_count + k + REPLAY_FRAMES) % REPLAY_FRAMES];
}

static void replay_stop(void)
{
    replay_on = 0;
    replay_done = 1;
    render_set_replay_camera(0);
}

/* renvoie 1 tant que le ralenti occupe l'ecran (le match est alors fige) */
static int replay_update(const InputState *in, float dt)
{
    if (game.state != STATE_GOAL) replay_done = 0;
    if (!replay_on) {
        if (game.state == STATE_GOAL && !replay_done && options.replays && match_ctx != CTX_TUTORIAL && !modes_net_active() &&
            game.state_timer < GOAL_PAUSE - 1.6f && replay_count > 60) {
            replay_on = 1;
            replay_pos = 0.0f;
            replay_len = (float)replay_count;
            replay_blink = 0.0f;
            replay_pass = 0;
            replay_angle = REPLAY_CAM_SIDE;
            replay_angle_t = 0.0f;
            render_set_replay_camera(replay_angle);
        }
        return replay_on;
    }
    replay_blink += dt;
    replay_angle_t += dt;
    /* Gauche / Droite : changer d'angle a tout moment */
    if (in->left || in->right) {
        replay_angle = wrap(replay_angle - 1 + (in->right ? 1 : -1), REPLAY_CAM_COUNT - 1) + 1;
        replay_angle_t = 0.0f;
        render_set_replay_camera(replay_angle);
        sfx(SFX_MENU_MOVE);
    }
    /* premier passage au ralenti a 45 %, second passage plus lent sur la fin de l'action, sous un autre angle */
    replay_pos += dt * 60.0f * (replay_pass ? 0.35f : 0.45f);
    if (replay_pos >= replay_len - 1.0f && replay_pass == 0 && replay_len > 90.0f) {
        replay_pass = 1;
        replay_pos = replay_len * 0.6f;
        /* second angle varie d'un but a l'autre (7.0) */
        static const int second[5] = { REPLAY_CAM_GOAL, REPLAY_CAM_KEEPER, REPLAY_CAM_CLOSE, REPLAY_CAM_SPIDER, REPLAY_CAM_ORBIT };
        int pick = second[(game.goal_count + (int)(seed_counter % 5u)) % 5];
        replay_angle = pick == replay_angle ? REPLAY_CAM_GOAL : pick;
        replay_angle_t = 0.0f;
        render_set_replay_camera(replay_angle);
    }
    if (in->confirm || in->back || in->start || replay_pos >= replay_len - 1.0f) {
        if (in->confirm || in->start) sfx(SFX_MENU_OK);
        replay_stop();
        return 0;
    }
    return 1;
}

static void draw_replay_overlay(void)
{
    /* bandes cinema, logo REPLAY qui tourne et rappel du bouton */
    ui_grad(0, 0, SCR_WIDTH, 22, RGBA(0, 0, 0, 240), RGBA(0, 0, 0, 200));
    ui_grad(0, SCR_HEIGHT - 22, SCR_WIDTH, 22, RGBA(0, 0, 0, 200), RGBA(0, 0, 0, 240));
    int x = SCR_WIDTH - 120;
    ui_slant(x, 30, 108, 22, 8, ui_shade(ACCENT, 20), ui_shade(ACCENT, -50));
    ui_slant(x - 10, 30, 6, 22, 8, TEAL, TEAL);
    if ((int)(replay_blink * 2.5f) % 2 == 0) render_rect(x + 10, 37, 7, 7, RGBA(220, 30, 30, 255));
    render_text(x + 24, 35, 1, RGBA(18, 18, 24, 255), "RALENTI");
    render_text(12, SCR_HEIGHT - 16, 1, GREY, "X : passer   Gauche/Droite : angle");
    /* nom de l'angle : apparait a chaque changement de plan */
    if (replay_angle_t < 2.0f) {
        float k = fminf(1.0f, replay_angle_t * 6.0f) * fminf(1.0f, (2.0f - replay_angle_t) * 3.0f);
        const char *an = angle_names[replay_angle % REPLAY_CAM_COUNT];
        int w = render_text_width(an, 1) + 20;
        ui_slant(12, 30, w, 16, 4, RGBA(10, 18, 42, (int)(225 * k)), RGBA(3, 6, 18, (int)(235 * k)));
        render_text(22, 34, 1, RGBA(255, 255, 255, (int)(255 * k)), an);
    }
    render_text(SCR_WIDTH - 12 - render_text_width("Passage 1/2", 1), 60, 1, DIM, replay_pass ? "Passage 2/2" : "Passage 1/2");
    float f = replay_len > 1.0f ? replay_pos / (replay_len - 1.0f) : 1.0f;
    render_rect(SCR_WIDTH - 132, SCR_HEIGHT - 12, 120, 3, RGBA(255, 255, 255, 60));
    render_rect(SCR_WIDTH - 132, SCR_HEIGHT - 12, (int)(120 * fminf(1.0f, f)), 3, ACCENT);
}

/* Tableau de score facon retransmission, en haut a gauche :
 * [couleur][ABR][ 1 - 0 ][ABR][couleur][chrono] */
static void draw_scoreboard(const Match *m)
{
    char buf[32];
    int secs = (int)(m->time_left + 0.999f);
    unsigned int c0 = render_rgb(m->teams[0].shirt), c1 = render_rgb(m->teams[1].shirt);
    const int x = 8, y = 8, h = 18, ty = y + 5;
    unsigned int light_t = RGBA(248, 248, 252, 245), light_b = RGBA(196, 202, 214, 245);
    unsigned int ink = RGBA(16, 20, 34, 255);
    render_rect(x + 2, y + 2, 180, h, RGBA(0, 0, 0, 90));
    render_rect(x, y, 4, h, c0);
    ui_grad(x + 4, y, 38, h, light_t, light_b);
    render_text(x + 4 + (38 - render_text_width(m->teams[0].abbr, 1)) / 2, ty, 1, ink, m->teams[0].abbr);
    ui_grad(x + 42, y, 44, h, RGBA(26, 40, 78, 248), RGBA(8, 12, 30, 248));
    snprintf(buf, sizeof buf, "%d - %d", m->score[0], m->score[1]);
    render_text(x + 42 + (44 - render_text_width(buf, 1)) / 2, ty, 1, WHITE, buf);
    ui_grad(x + 86, y, 38, h, light_t, light_b);
    render_text(x + 86 + (38 - render_text_width(m->teams[1].abbr, 1)) / 2, ty, 1, ink, m->teams[1].abbr);
    render_rect(x + 124, y, 4, h, c1);
    /* chrono : bloc dore au bord droit incline */
    float q[8] = { x + 128.0f, (float)y, x + 182.0f, (float)y, x + 176.0f, (float)(y + h), x + 128.0f, (float)(y + h) };
    int urgent = secs <= 10 || m->golden_goal;
    unsigned int ct = urgent ? RGBA(250, 90, 60, 250) : ACCENT;
    unsigned int qc[4] = { ui_shade(ct, 20), ui_shade(ct, 20), ui_shade(ct, -50), ui_shade(ct, -50) };
    render_quad(q, qc);
    if (m->shootout) snprintf(buf, sizeof buf, "T.A.B.");
    else snprintf(buf, sizeof buf, "%d:%02d", secs / 60, secs % 60);
    render_text(x + 132 + (42 - render_text_width(buf, 1)) / 2, ty, 1, ink, buf);
    render_rect(x, y, 182, 1, RGBA(255, 255, 255, 90));
    if (m->added_left > 0.0f && !m->shootout) {
        /* panneau lumineux du quatrieme arbitre, puis decompte du temps additionnel */
        int as = (int)(m->added_left + 0.999f);
        snprintf(buf, sizeof buf, "+%d'  %d:%02d", added_minutes(m), as / 60, as % 60);
        ui_slant(x + 112, y + h, 70, 12, 0, RGBA(20, 24, 30, 240), RGBA(6, 8, 12, 240));
        render_text(x + 118, y + h + 2, 1, RGBA(120, 255, 120, 255), buf);
    }
    if (m->golden_goal && !m->shootout) {
        ui_slant(x + 86, y + h, 96, 12, 0, RGBA(200, 40, 40, 235), RGBA(120, 20, 20, 235));
        render_text(x + 92, y + h + 2, 1, WHITE, TR(S_GOLDEN_GOAL));
    }
}

/* Radar du terrain (en bas au centre) : joueurs, ballon et joueur controle. */
static int radar_top = SCR_HEIGHT;

static void draw_radar(const Match *m)
{
    int rw = 84;   /* compact et translucide : le bas du terrain reste visible */
    int rh = (int)(rw * m->hw / m->hl);
    if (rh < 36) rh = 36;
    if (rh > 52) rh = 52;
    int x = (SCR_WIDTH - rw) / 2, y = SCR_HEIGHT - rh - 6;
    radar_top = y;
    float cx = x + rw * 0.5f, cy = y + rh * 0.5f;
    render_rect(x - 1, y - 1, rw + 2, rh + 2, RGBA(0, 0, 0, 80));
    ui_grad(x, y, rw, rh, RGBA(20, 60, 40, 85), RGBA(8, 30, 20, 115));
    unsigned int ln = RGBA(255, 255, 255, 80);
    render_rect(x, y, rw, 1, ln);
    render_rect(x, y + rh - 1, rw, 1, ln);
    render_rect(x, y, 1, rh, ln);
    render_rect(x + rw - 1, y, 1, rh, ln);
    render_rect((int)cx, y, 1, rh, ln);
    render_rect((int)cx - 4, (int)cy - 4, 9, 1, ln);
    render_rect((int)cx - 4, (int)cy + 4, 9, 1, ln);
    render_rect((int)cx - 4, (int)cy - 4, 1, 9, ln);
    render_rect((int)cx + 4, (int)cy - 4, 1, 9, ln);
    int gh = (int)(rh * 0.5f * m->goal_hw / m->hw) + 1;
    render_rect(x - 3, (int)cy - gh, 3, gh * 2, WHITE);
    render_rect(x + rw, (int)cy - gh, 3, gh * 2, WHITE);
    uint32_t kc[2];
    match_keeper_colors(m, kc);
    for (int i = 0; i < m->num_players; i++) {
        const Player *p = &m->players[i];
        if (p->sinbin_timer > 0.0f) continue;
        int px = (int)(cx + p->x / m->hl * (rw * 0.5f)), py = (int)(cy + p->z / m->hw * (rh * 0.5f));
        unsigned int c = render_rgb(p->role == ROLE_GOALKEEPER ? kc[p->team] : m->teams[p->team].shirt);
        if (i == m->human || i == m->human2) {
            int a = 180 + (int)(75 * sinf(m->time_left * 8.0f));
            render_rect(px - 4, py - 4, 8, 8, i == m->human ? RGBA(255, 255, 255, a) : RGBA(255, 140, 30, a));
        }
        render_rect(px - 3, py - 3, 6, 6, RGBA(0, 0, 0, 200));
        render_rect(px - 2, py - 2, 4, 4, c);
    }
    int bx = (int)(cx + m->ball.x / m->hl * (rw * 0.5f)), by = (int)(cy + m->ball.z / m->hw * (rh * 0.5f));
    render_rect(bx - 2, by - 2, 4, 4, RGBA(0, 0, 0, 220));
    render_rect(bx - 1, by - 1, 2 + (m->ball.y > 1.0f), 2 + (m->ball.y > 1.0f), WHITE);
}

/* Etiquette au-dessus du joueur controle : numero, nom et endurance (tag : "J1"/"J2" a deux). */
static void draw_name_tag_of(const Match *m, int who, const char *tag, float flash_t)
{
    if (who < 0 || m->state == STATE_GOAL) return;
    const Player *h = &m->players[who];
    float sx, sy;
    if (!render_project(h->x, 2.05f, h->z, &sx, &sy)) return;
    char buf[48];
    if (tag) snprintf(buf, sizeof buf, "%s  %d %s", tag, h->data.number, h->data.name);
    else snprintf(buf, sizeof buf, "%d  %s", h->data.number, h->data.name);
    int tw = render_text_width(buf, 1);
    int w = tw + 14, bh = 13;
    int x = (int)sx - w / 2, y = (int)sy - bh - 8;
    if (x < 2) x = 2;
    if (x + w > SCR_WIDTH - 2) x = SCR_WIDTH - 2 - w;
    if (y < 30) y = 30;
    float flash = flash_t < 0.3f ? (0.3f - flash_t) / 0.3f : 0.0f;
    unsigned int team = tag && who == m->human2 ? RGBA(255, 140, 30, 255) : render_rgb(m->teams[h->team].shirt);
    ui_grad(x, y, w, bh, RGBA(20, 30, 60, 220), RGBA(6, 10, 24, 230));
    if (flash > 0.0f) render_rect(x, y, w, bh, RGBA(255, 255, 255, (int)(160 * flash)));
    render_rect(x, y, 3, bh, team);
    render_text(x + 8, y + 3, 1, WHITE, buf);
    /* endurance sous le nom */
    float st = h->stamina;
    unsigned int c = st > 0.5f ? GOOD : st > 0.25f ? ACCENT : BAD;
    render_rect(x, y + bh, w, 3, RGBA(0, 0, 0, 200));
    render_rect(x, y + bh, (int)(w * fmaxf(0.0f, fminf(1.0f, st))), 3, c);
    /* pointe vers le joueur */
    float tip[8] = { sx - 4.0f, (float)(y + bh + 3), sx + 4.0f, (float)(y + bh + 3), sx, (float)(y + bh + 8), sx, (float)(y + bh + 8) };
    unsigned int tc[4] = { ACCENT, ACCENT, ACCENT, ACCENT };
    if (sx > x + 4 && sx < x + w - 4) render_quad(tip, tc);
    /* carriere joueur : demande de passe (L) */
    if (who == m->human && m->call_flash > 0.0f) {
        const char *call = "Passe !";
        int cw = render_text_width(call, 1) + 12;
        int cx = (int)sx - cw / 2, cy = y - 17;
        if (cx < 2) cx = 2;
        if (cx + cw > SCR_WIDTH - 2) cx = SCR_WIDTH - 2 - cw;
        int a = (int)(230 * fminf(1.0f, m->call_flash * 2.0f));
        render_rect(cx, cy, cw, 13, RGBA(255, 255, 255, a));
        render_text(cx + 6, cy + 3, 1, RGBA(20, 20, 20, 255), call);
    }
}

static void draw_name_tag(const Match *m)
{
    int two = m->human2 >= 0;
    draw_name_tag_of(m, m->human, two ? "J1" : NULL, m->switch_flash);
    if (two) draw_name_tag_of(m, m->human2, "J2", m->switch_flash2);
}

static void draw_hud(const Match *m, float fps)
{
    char buf[64];
    if (match_ctx == CTX_TUTORIAL) draw_tutorial();
    else draw_scoreboard(m);

    if (match_ctx != CTX_TUTORIAL) {
        draw_cards(m); draw_comment(m); draw_kickoff_banner(m); draw_setpiece_hint(m); draw_shootout(m);
        tv_draw_hud();
        if (match_ctx == CTX_MODE) modes_draw_hud();
    }
    radar_top = SCR_HEIGHT;
    if (options.show_radar && match_ctx != CTX_TUTORIAL) draw_radar(m);
    draw_name_tag(m);
    if (m->human >= 0 && m->lock_human) {
        render_text(8, SCR_HEIGHT - 13, 1, DIM, "L : demander la passe");
        if (match_ctx == CTX_CAREER && !career_in_drill()) {
            /* note du match en direct de l'avatar */
            const Player *h = &m->players[m->human];
            float r = match_rating(m, h->team, h->squad_index);
            snprintf(buf, sizeof buf, "Note %.1f", r);
            int w = render_text_width(buf, 1) + 12;
            int x = SCR_WIDTH - w - 6, y = radar_top - 18;
            ui_slant(x, y, w, 13, 3, RGBA(10, 16, 36, 220), RGBA(4, 6, 16, 230));
            render_text(x + 6, y + 3, 1, r >= 7.0f ? GOOD : r < 5.5f ? BAD : WHITE, buf);
        }
    }

    /* jauge de puissance du tir, au-dessus du radar */
    if (m->shot_charge >= 0.0f && m->human >= 0) {
        float c = m->shot_charge;
        unsigned int col = c < 0.5f ? GOOD : c < 0.85f ? ACCENT : BAD;
        int by = radar_top - 16;
        int bx = SCR_WIDTH / 2 - 70;
        ui_slant(bx - 6, by - 3, 152, 14, 4, RGBA(10, 16, 36, 220), RGBA(4, 6, 16, 230));
        render_text(bx, by, 1, WHITE, "TIR");
        draw_bar(bx + 28, by, 112, 8, c, col);
    }
    if (m->shot_charge2 >= 0.0f && m->human2 >= 0) {   /* jauge du joueur 2, a droite */
        float c = m->shot_charge2;
        int by = radar_top - 32;
        int bx = SCR_WIDTH / 2 - 70;
        ui_slant(bx - 6, by - 3, 152, 14, 4, RGBA(40, 20, 6, 220), RGBA(16, 8, 2, 230));
        render_text(bx, by, 1, RGBA(255, 140, 30, 255), "J2");
        draw_bar(bx + 28, by, 112, 8, c, c < 0.5f ? GOOD : c < 0.85f ? ACCENT : BAD);
    }

    if (options.show_fps) {
        snprintf(buf, sizeof buf, "%2.0f fps", fps);
        render_text(SCR_WIDTH - 60, SCR_HEIGHT - 12, 1, RGBA(140, 255, 140, 255), buf);
    }

    if (m->state == STATE_RESTART && !m->so_live) {
        static const StrId labels[] = { S_GOAL, S_THROWIN, S_CORNER, S_GOALKICK, S_FREEKICK, S_PENALTY };
        const char *t = TR(labels[m->restart_type]);
        int w = render_text_width(t, 2) + 40;
        int x = (SCR_WIDTH - w) / 2;
        ui_slant(x, 44, w, 24, 8, RGBA(18, 28, 60, 230), RGBA(4, 8, 22, 240));
        ui_slant(x - 2, 68, w, 3, 1, m->restart_type >= RESTART_FREEKICK ? ACCENT : TEAL,
                 m->restart_type >= RESTART_FREEKICK ? ACCENT : TEAL);
        render_text_centered(49, 2, m->restart_type >= RESTART_FREEKICK ? ACCENT : WHITE, t);
    }

    if (m->state == STATE_GOAL && !replay_active()) {
        /* bandeau de but : entre par la gauche, couleur de l'equipe qui marque */
        float e = (GOAL_BANNER_TIME - m->state_timer) * 4.0f;
        if (e > 1.0f) e = 1.0f;
        if (e < 0.0f) e = 0.0f;
        int off = (int)((1.0f - e) * (1.0f - e) * -SCR_WIDTH);
        unsigned int team = render_rgb(m->teams[m->last_scorer_team].shirt);
        ui_grad(off, 98, SCR_WIDTH, 66, RGBA(6, 10, 26, 215), RGBA(2, 4, 12, 235));
        ui_slant(off - 20, 98, 170, 66, 22, ui_shade(team, 30), ui_shade(team, -60));
        ui_slant(off + 150, 98, 8, 66, 22, ACCENT, ACCENT);
        ui_slant(off + 164, 98, 3, 66, 22, TEAL, TEAL);
        render_rect(off, 98, SCR_WIDTH, 2, ACCENT);
        render_rect(off, 162, SCR_WIDTH, 2, ACCENT);
        render_logo(off + 50, 110, 40, m->teams[m->last_scorer_team].club ? m->teams[m->last_scorer_team].club->logo_shape : 0,
                    0xFFFFFF, m->teams[m->last_scorer_team].shirt);
        render_text(off + 190, 106, 4, WHITE, TR(S_GOAL));
        if (m->scorer >= 0) snprintf(buf, sizeof buf, "%d  %s", m->players[m->scorer].data.number, m->players[m->scorer].data.name);
        else snprintf(buf, sizeof buf, "%s", m->teams[m->last_scorer_team].name);
        render_text(off + 192, 146, 1, ACCENT, buf);
        snprintf(buf, sizeof buf, "%s %d - %d %s", m->teams[0].abbr, m->score[0], m->score[1], m->teams[1].abbr);
        render_text(off + SCR_WIDTH - 12 - render_text_width(buf, 1), 146, 1, WHITE, buf);
    }
}

/* ---------- statistiques en direct (fenetre de la pause) ---------- */

/* Statistiques comparees des deux equipes : possession (%), tirs (cadres), passes, tacles,
 * interceptions, arrets, cartons. */
void ui_team_stats(const Match *m, unsigned v[2][8])
{
    memset(v, 0, sizeof(unsigned) * 16);
    float pt = m->possession[0] + m->possession[1];
    for (int t = 0; t < 2; t++) {
        v[t][0] = pt > 0.0f ? (unsigned)(100.0f * m->possession[t] / pt + 0.5f) : 50u;
        for (int k = 0; k < SQUAD_SIZE; k++) {
            const PlayerStats *st = &m->teams[t].stats[k];
            v[t][1] += st->shots; v[t][2] += st->shots_on; v[t][3] += st->passes_ok;
            v[t][4] += st->tackles; v[t][5] += st->interceptions; v[t][6] += st->saves; v[t][7] += st->cards;
        }
    }
    if (pt > 0.0f) v[1][0] = 100u - v[0][0];
}

static void draw_live_stats(const Match *m, int x, int y, int w, int h)
{
    unsigned v[2][8];
    ui_team_stats(m, v);
    static const char *const labels[6] = { "Possession", "Tirs (cadrés)", "Passes réussies", "Tacles", "Interceptions", "Arrêts" };
    static const int idx[6] = { 0, 1, 3, 4, 5, 6 };
    draw_panel(x, y, w, h);
    render_text(x + (w - render_text_width("STATISTIQUES", 1)) / 2, y + 8, 1, ACCENT, "STATISTIQUES");
    render_rect(x + 10, y + 24, 6, 10, render_rgb(m->teams[0].shirt));
    render_text(x + 20, y + 25, 1, WHITE, m->teams[0].abbr);
    render_text(x + w - 20 - render_text_width(m->teams[1].abbr, 1), y + 25, 1, WHITE, m->teams[1].abbr);
    render_rect(x + w - 16, y + 24, 6, 10, render_rgb(m->teams[1].shirt));
    int step = (h - 50) / 6;
    for (int r = 0; r < 6; r++) {
        unsigned a = v[0][idx[r]], b = v[1][idx[r]];
        int ry = y + 42 + r * step;
        char buf[16];
        render_text(x + (w - render_text_width(labels[r], 1)) / 2, ry, 1, GREY, labels[r]);
        if (r == 0) snprintf(buf, sizeof buf, "%u%%", a);
        else if (r == 1) snprintf(buf, sizeof buf, "%u (%u)", a, v[0][2]);
        else snprintf(buf, sizeof buf, "%u", a);
        render_text(x + 10, ry, 1, WHITE, buf);
        if (r == 0) snprintf(buf, sizeof buf, "%u%%", b);
        else if (r == 1) snprintf(buf, sizeof buf, "%u (%u)", b, v[1][2]);
        else snprintf(buf, sizeof buf, "%u", b);
        render_text(x + w - 10 - render_text_width(buf, 1), ry, 1, WHITE, buf);
        float f = a + b > 0 ? (float)a / (float)(a + b) : 0.5f;
        int bw = w - 20, aw = (int)(bw * f);
        render_rect(x + 10, ry + 11, aw, 4, render_rgb(m->teams[0].shirt));
        render_rect(x + 10 + aw, ry + 11, bw - aw, 4, render_rgb(m->teams[1].shirt));
    }
}

/* ---------- pause ---------- */

typedef enum { P_RESUME, P_RESTART, P_SUBS, P_TACTICS, P_CONTROLS, P_QUIT } PauseAction;
static PauseAction pause_items[6];
static int pause_count;

static int subs_available(void)
{
    if (match_ctx == CTX_TUTORIAL || !game.teams[0].club) return 0;
    if (match_ctx == CTX_CAREER && career_is_player_mode()) return 0;
    return 1;
}

static void build_pause(void)
{
    pause_count = 0;
    pause_items[pause_count++] = P_RESUME;
    if (match_ctx == CTX_EXHIBITION) pause_items[pause_count++] = P_RESTART;
    if (subs_available()) pause_items[pause_count++] = P_SUBS;
    if (match_ctx == CTX_CAREER && !career_is_player_mode() && !career_in_drill()) pause_items[pause_count++] = P_TACTICS;
    pause_items[pause_count++] = P_CONTROLS;
    pause_items[pause_count++] = P_QUIT;
}

static const char *pause_label(PauseAction a)
{
    switch (a) {
    case P_RESUME:   return TR(S_RESUME);
    case P_RESTART:  return TR(S_RESTART);
    case P_SUBS:     return TR(S_SUBSTITUTIONS);
    case P_TACTICS: {
        static char buf[48];
        static const char *ment[3] = { "défensive", "équilibrée", "offensive" };
        snprintf(buf, sizeof buf, "Tactique : %s, %s", ment[game.teams[0].mentality + 1], style_names[game.teams[0].style % STYLE_COUNT]);
        return buf;
    }
    case P_CONTROLS: return TR(S_CONTROLS);
    default:         return match_ctx == CTX_CAREER ? TR(S_QUIT_FORFEIT) : TR(S_QUIT);
    }
}

/* ---------- resultat ---------- */

static int result_page;  /* ecran de resultat : 0 resume, 1 statistiques detaillees (7.0) */

/* Nom d'un joueur de l'effectif (squad_index) pour les ecrans d'apres-match. */
static const char *squad_name(int t, int k)
{
    if (k < 0 || k >= SQUAD_SIZE) return "?";
    if (game.teams[t].club) return game.teams[t].club->squad[k].name;
    for (int i = 0; i < game.num_players; i++)
        if (game.players[i].team == t && game.players[i].squad_index == k) return game.players[i].data.name;
    return "?";
}

void ui_momentum(const Match *m, int x, int y, int w, int h, float upto)
{
    float v[MOM_BINS], mx = 1.0f;
    int n = (int)(upto * (float)MOM_BINS + 0.5f);
    if (n > MOM_BINS) n = MOM_BINS;
    for (int i = 0; i < MOM_BINS; i++) {
        /* lissage leger sur les tranches voisines */
        float a = 0.0f, wsum = 0.0f;
        for (int k = -1; k <= 1; k++) {
            int j = i + k;
            if (j < 0 || j >= n) continue;
            float wk = k == 0 ? 0.5f : 0.25f;
            a += wk * (m->momentum[0][j] - m->momentum[1][j]);
            wsum += wk;
        }
        v[i] = wsum > 0.0f ? a / wsum : 0.0f;
        if (i < n && fabsf(v[i]) > mx) mx = fabsf(v[i]);
    }
    int mid = y + h / 2, half = h / 2 - 2;
    ui_grad(x, y, w, h, RGBA(4, 8, 22, 200), RGBA(2, 4, 12, 210));
    render_rect(x, mid, w, 1, RGBA(255, 255, 255, 60));
    render_rect(x + w / 2, y + 2, 1, h - 4, RGBA(255, 255, 255, 40));   /* mi-temps */
    unsigned int c0 = render_rgb(m->teams[0].shirt), c1 = render_rgb(m->teams[1].shirt);
    float bw = (float)w / (float)MOM_BINS;
    for (int i = 0; i < n; i++) {
        int bh = (int)(fabsf(v[i]) / mx * (float)half + 0.5f);
        if (bh < 1) continue;
        int bx = x + (int)((float)i * bw) + 1, bwi = (int)bw - 1 < 1 ? 1 : (int)bw - 1;
        if (v[i] > 0.0f) render_rect(bx, mid - bh, bwi, bh, c0);
        else render_rect(bx, mid + 1, bwi, bh, c1);
    }
    float total = (float)m->settings.duration_min * 60.0f;
    for (int g = 0; g < m->goal_count; g++) {
        float f = total > 0.0f ? (float)m->goal_log[g].sec / total : 1.0f;
        if (f > upto + 0.01f) continue;
        if (f > 1.0f) f = 1.0f;
        int gx = x + (int)(f * (float)(w - 4)), t = m->goal_log[g].team;
        int gy = t == 0 ? y + 2 : y + h - 7;
        render_rect(gx, gy, 5, 5, WHITE);
        render_rect(gx + 1, gy + 1, 3, 3, t == 0 ? c0 : c1);
    }
    render_text(x + 4, y + 2, 1, DIM, "Temps forts");
}

static void draw_result_details(void)
{
    char buf[64];
    draw_panel(30, 14, 420, 244);
    snprintf(buf, sizeof buf, "%s %d - %d %s", game.teams[0].abbr, game.score[0], game.score[1], game.teams[1].abbr);
    render_text_centered(22, 2, ACCENT, buf);
    /* --- statistiques comparees --- */
    unsigned tot[2][12];
    memset(tot, 0, sizeof tot);
    float pt = game.possession[0] + game.possession[1];
    for (int t = 0; t < 2; t++) {
        for (int k = 0; k < SQUAD_SIZE; k++) {
            const PlayerStats *st = &game.teams[t].stats[k];
            tot[t][1] += st->shots; tot[t][2] += st->shots_on; tot[t][3] += st->passes; tot[t][4] += st->passes_ok;
            tot[t][6] += st->tackles; tot[t][7] += st->interceptions; tot[t][8] += st->saves; tot[t][9] += st->fouls;
            tot[t][11] += st->cards;
        }
        tot[t][0] = pt > 0.0f ? (unsigned)(100.0f * game.possession[t] / pt + 0.5f) : 50u;
        tot[t][5] = tot[t][3] ? (100u * tot[t][4] + tot[t][3] / 2u) / tot[t][3] : 0u;
        tot[t][10] = (unsigned)game.offsides[t];
    }
    if (pt > 0.0f) tot[1][0] = 100u - tot[0][0];
    static const char *const labels[12] = { "Possession", "Tirs", "Tirs cadrés", "Passes", "Passes réussies", "Précision",
                                            "Tacles", "Interceptions", "Arrêts", "Fautes", "Hors-jeu", "Cartons" };
    int x = 42, w = 236;
    render_rect(x, 44, 6, 10, render_rgb(game.teams[0].shirt));
    render_text(x + 10, 45, 1, WHITE, game.teams[0].abbr);
    render_text(x + w - 10 - render_text_width(game.teams[1].abbr, 1), 45, 1, WHITE, game.teams[1].abbr);
    render_rect(x + w - 6, 44, 6, 10, render_rgb(game.teams[1].shirt));
    for (int r = 0; r < 12; r++) {
        int ry = 60 + r * 15;
        unsigned a = tot[0][r], b = tot[1][r];
        render_text(x + (w - render_text_width(labels[r], 1)) / 2, ry, 1, GREY, labels[r]);
        const char *fmt = r == 0 || r == 5 ? "%u%%" : "%u";
        snprintf(buf, sizeof buf, fmt, a);
        render_text(x, ry, 1, a > b ? WHITE : GREY, buf);
        snprintf(buf, sizeof buf, fmt, b);
        render_text(x + w - render_text_width(buf, 1), ry, 1, b > a ? WHITE : GREY, buf);
        float f = a + b > 0 ? (float)a / (float)(a + b) : 0.5f;
        int aw = (int)((float)w * f);
        render_rect(x, ry + 10, aw, 3, render_rgb(game.teams[0].shirt));
        render_rect(x + aw, ry + 10, w - aw, 3, render_rgb(game.teams[1].shirt));
    }
    /* --- deroule des buts --- */
    int gx = 292;
    render_text(gx, 45, 1, ACCENT, "BUTS");
    render_rect(gx, 56, 146, 1, RGBA(255, 255, 255, 40));
    if (game.goal_count == 0) render_text(gx, 64, 1, DIM, "Aucun but");
    for (int g = 0; g < game.goal_count && g < 6; g++) {
        int ty = 64 + g * 14, t = game.goal_log[g].team, sec = game.goal_log[g].sec;
        render_rect(gx, ty, 4, 9, render_rgb(game.teams[t].shirt));
        const char *who = game.goal_log[g].squad < 0 ? "c.s.c." : squad_name(t, game.goal_log[g].squad);
        snprintf(buf, sizeof buf, "%d:%02d %.13s%s", sec / 60, sec % 60, who, game.goal_log[g].golden ? " (or)" : "");
        render_text(gx + 8, ty, 1, WHITE, buf);
    }
    if (game.goal_count > 6) {
        snprintf(buf, sizeof buf, "+ %d autre%s", game.goal_count - 6, game.goal_count > 7 ? "s" : "");
        render_text(gx + 8, 64 + 6 * 14, 1, DIM, buf);
    }
    if (game.shootout) {
        snprintf(buf, sizeof buf, "Tirs au but %d - %d", game.pens[0], game.pens[1]);
        render_text(gx, 64 + 7 * 14 + 2, 1, ACCENT, buf);
    }
    ui_momentum(&game, gx, 170, 146, 70, 1.0f);
    draw_help("Carré : résumé   X : continuer");
}

static void finish_match(void)
{
    result_page = 0;
    if (match_ctx == CTX_CAREER) career_match_finished();
    if (match_ctx == CTX_MODE) modes_match_finished();
    if (match_ctx == CTX_EXHIBITION && game.human2 < 0) records_match_end(1);
    go(SCREEN_RESULT);
}

static void draw_result(void)
{
    char buf[64];
    if (result_page) { draw_result_details(); return; }
    int w = match_winner(&game);
    const char *title = w == 0 ? TR(S_WIN) : w == 1 ? TR(S_LOSS) : TR(S_DRAW);
    if (match_ctx == CTX_MODE && modes_result_title(w)) title = modes_result_title(w);
    draw_panel(30, 14, 420, 244);
    render_text_centered(22, 3, ACCENT, title);
    snprintf(buf, sizeof buf, "%s %d - %d %s", game.teams[0].name, game.score[0], game.score[1], game.teams[1].name);
    render_text_centered(52, 1, WHITE, buf);
    if (game.shootout) {
        snprintf(buf, sizeof buf, "Tirs au but : %d - %d", game.pens[0], game.pens[1]);
        render_text_centered(64, 1, ACCENT, buf);
    }

    /* homme du match : meilleure note des deux equipes */
    float best = 0.0f;
    const char *best_name = NULL;
    for (int t = 0; t < 2; t++) {
        for (int k = 0; k < SQUAD_SIZE; k++) {
            float r = match_rating(&game, t, k);
            if (r <= best) continue;
            const char *nm = NULL;
            if (game.teams[t].club) nm = game.teams[t].club->squad[k].name;
            else for (int i = 0; i < game.num_players; i++)
                if (game.players[i].team == t && game.players[i].squad_index == k) nm = game.players[i].data.name;
            if (nm) { best = r; best_name = nm; }
        }
    }
    if (best_name) {
        snprintf(buf, sizeof buf, "%s : %s (%.1f)", TR(S_MAN_OF_MATCH), best_name, best);
        render_text_centered(74, 1, GOOD, buf);
    }

    /* resume du match : possession, tirs (cadres), cartons */
    {
        unsigned v[2][8];
        ui_team_stats(&game, v);
        snprintf(buf, sizeof buf, "Possession %u%% - %u%%   Tirs %u (%u) - %u (%u)   Cartons %u - %u",
                 v[0][0], v[1][0], v[0][1], v[0][2], v[1][1], v[1][2], v[0][7], v[1][7]);
        render_text_centered(88, 1, GREY, buf);
    }
    /* notes de l'equipe du joueur (§3.3) */
    render_text(60, 100, 1, DIM, "Joueur");
    render_text(270, 100, 1, DIM, "B   P   Tac  Note");
    int line = 0;
    for (int k = 0; k < SQUAD_SIZE && line < 8; k++) {
        float r = match_rating(&game, 0, k);
        if (r <= 0.0f) continue;
        const PlayerStats *s = &game.teams[0].stats[k];
        const char *nm = "";
        int num = 0;
        if (game.teams[0].club) { nm = game.teams[0].club->squad[k].name; num = game.teams[0].club->squad[k].number; }
        else for (int i = 0; i < game.team_size; i++)
            if (game.players[i].squad_index == k) { nm = game.players[i].data.name; num = game.players[i].data.number; }
        int y = 113 + line * 12;
        snprintf(buf, sizeof buf, "%2d %s", num, nm);
        int avatar = match_ctx == CTX_CAREER && game.lock_human && game.players[game.human].squad_index == k;
        render_text(60, y, 1, avatar ? ACCENT : WHITE, buf);
        snprintf(buf, sizeof buf, "%d   %d   %d", s->goals, s->assists, s->tackles);
        render_text(270, y, 1, GREY, buf);
        snprintf(buf, sizeof buf, "%.1f", r);
        render_text(398, y, 1, r >= 7.0f ? GOOD : r < 5.5f ? BAD : WHITE, buf);
        line++;
    }

    if (match_ctx == CTX_MODE && modes_result_note()) render_text_centered(202, 1, ACCENT, modes_result_note());
    if (match_ctx == CTX_CAREER || (match_ctx == CTX_MODE && !modes_can_replay())) {
        static const char *items[1];
        items[0] = TR(S_CONTINUE);
        draw_menu_list(items, 1, 222, 260, 18);
    } else {
        static const char *items[2];
        items[0] = TR(S_REPLAY);
        items[1] = match_ctx == CTX_MODE ? "Modes de jeu" : TR(S_MAIN_MENU);
        draw_menu_list(items, 2, 214, 260, 18);
    }
    render_text(444 - render_text_width("Carré : détails", 1), 18, 1, DIM, "Carré : détails");
}

/* ---------- remplacements ---------- */

static void draw_subs(void)
{
    char buf[64];
    const MatchTeam *t = &game.teams[0];
    draw_panel(40, 18, 400, 236);
    draw_heading(26, TR(S_SUBSTITUTIONS));
    snprintf(buf, sizeof buf, "Remplacements restants : %d", t->subs_left);
    render_text_centered(46, 1, GREY, buf);
    if (sub_phase == 0) {
        render_text(56, 62, 1, DIM, "Qui sort ?");
        for (int k = 0; k < game.team_size; k++) {
            const Player *p = &game.players[k];
            int y = 76 + k * 16, sel = k == cursor;
            if (sel) draw_select(50, y - 4, 380, 15);
            snprintf(buf, sizeof buf, "%2d %-15s %s", p->data.number, p->data.name, position_names[p->data.position]);
            render_text(56, y, 1, sel ? ACCENT : WHITE, buf);
            draw_bar(340, y, 80, 8, p->stamina, p->stamina > 0.5f ? GOOD : p->stamina > 0.25f ? ACCENT : BAD);
        }
    } else {
        snprintf(buf, sizeof buf, "Qui entre à la place de %s ?", game.players[sub_slot].data.name);
        render_text(56, 62, 1, DIM, buf);
        for (int b = 0; b < t->bench_count; b++) {
            const PlayerData *p = &t->club->squad[t->bench[b]];
            int y = 76 + b * 16, sel = b == cursor;
            if (sel) draw_select(50, y - 4, 380, 15);
            snprintf(buf, sizeof buf, "%2d %-15s %-10s %d", p->number, p->name, position_names[p->position], player_overall(p));
            render_text(56, y, 1, sel ? ACCENT : WHITE, buf);
        }
        if (t->bench_count == 0) render_text(56, 76, 1, GREY, "Plus personne sur le banc");
    }
    draw_help("X : choisir   Rond : retour");
}

static void update_subs(const InputState *in)
{
    MatchTeam *t = &game.teams[0];
    if (sub_phase == 0) {
        menu_move(in, game.team_size);
        if (in->confirm) {
            if (t->subs_left <= 0 || t->bench_count == 0) { toast("Aucun remplacement possible"); return; }
            sub_slot = cursor;
            sub_phase = 1;
            cursor = 0;
            sfx(SFX_MENU_OK);
        }
        if (in->back || in->start) { go(SCREEN_PAUSE); build_pause(); }
    } else {
        menu_move(in, t->bench_count > 0 ? t->bench_count : 1);
        if (in->confirm && t->bench_count > 0) {
            if (match_substitute(&game, 0, sub_slot, cursor)) sfx(SFX_MENU_OK);
            sub_phase = 0;
            cursor = sub_slot;
        }
        if (in->back) { sub_phase = 0; cursor = sub_slot; }
    }
}

/* ---------- boucle ---------- */

void ui_init(unsigned int seed)
{
    seed_counter = seed;
    database_generate(db);
    SaveResult r = save_load_options(&options);
    if (r == SAVE_INVALID) toast(TR(S_SAVE_INVALID));
    save_load_clubs(&custom);
    if (options.home_club >= club_index_count() - 1) options.home_club = -1;
    if (options.away_club >= club_index_count() - 1) options.away_club = -1;
    lang_set(0);
    apply_settings();
    restart_demo();
    go(SCREEN_MAIN);
}


static int is_career_screen(Screen s) { return s >= SCREEN_CAREER_MENU && s <= SCREEN_CAREER_LEGEND; }
static int is_editor_screen(Screen s) { return s >= SCREEN_EDITOR_MENU && s <= SCREEN_KEYBOARD; }
static int is_modes_screen(Screen s) { return s >= SCREEN_MODES && s <= SCREEN_MODES_TROPHY; }

void ui_update(const InputState *in, float dt)
{
    if (toast_timer > 0.0f) toast_timer -= dt;

    if (is_career_screen(screen)) { run_demo(dt); career_update(in, dt); return; }
    if (is_editor_screen(screen)) { run_demo(dt); editor_update(in, dt); return; }
    if (is_modes_screen(screen)) { run_demo(dt); modes_update(in, dt); return; }

    switch (screen) {
    case SCREEN_MAIN:
        run_demo(dt);
        home_navigate(in);
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            switch (cursor) {
            case MAIN_EXHIBITION:    go(SCREEN_EXHIBITION); break;
            case MAIN_MODES:         modes_open(); break;
            case MAIN_TEAM_CAREER:   career_open(CAREER_TEAM); break;
            case MAIN_PLAYER_CAREER: career_open(CAREER_PLAYER); break;
            case MAIN_TUTORIAL:      start_tutorial(); break;
            case MAIN_EDITOR:        editor_open(); break;
            case MAIN_OPTIONS:       go(SCREEN_OPTIONS); break;
            case MAIN_CONTROLS:      controls_return = SCREEN_MAIN; go(SCREEN_CONTROLS); break;
            default:                 go(SCREEN_CREDITS); break;
            }
        }
        break;

    case SCREEN_EXHIBITION:
        run_demo(dt);
        menu_move(in, ROW_COUNT);
        if (in->left) change_setting(cursor, -1);
        if (in->right) change_setting(cursor, +1);
        if ((in->confirm && cursor == ROW_START) || in->start) start_exhibition();
        else if (in->back) { sfx(SFX_MENU_OK); persist_options(); go(SCREEN_MAIN); }
        break;

    case SCREEN_OPTIONS:
        run_demo(dt);
        menu_move(in, OPT_COUNT);
        if (in->left) change_option(cursor, -1);
        if (in->right) change_option(cursor, +1);
        if (in->confirm && (cursor == OPT_FPS || cursor == OPT_PRESET || cursor == OPT_SWITCH || cursor == OPT_PASS ||
                            cursor == OPT_SHOT ||
                             cursor == OPT_RADAR || cursor == OPT_REPLAY || cursor == OPT_TV || cursor == OPT_STADIUM ||
                             cursor == OPT_CROWD || cursor == OPT_BANNER || cursor == OPT_MMUSIC)) change_option(cursor, 1);
        if (in->back || in->start || (in->confirm && cursor == OPT_BACK)) {
            sfx(SFX_MENU_OK);
            persist_options();
            go(SCREEN_MAIN);
            cursor = MAIN_OPTIONS;
        }
        break;

    case SCREEN_CONTROLS:
        if (controls_return == SCREEN_MAIN) run_demo(dt);
        if (in->left || in->right) {
            options.control_preset = !options.control_preset;
            apply_settings();
            sfx(SFX_MENU_MOVE);
        }
        if (in->back || in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            persist_options();
            go(controls_return);
            if (controls_return == SCREEN_PAUSE) { build_pause(); synth_set_music(0); }
            else cursor = MAIN_CONTROLS;
        }
        break;

    case SCREEN_CREDITS:
        run_demo(dt);
        if (in->back || in->confirm || in->start) { sfx(SFX_MENU_OK); go(SCREEN_MAIN); cursor = MAIN_CREDITS; }
        break;

    case SCREEN_MATCH:
        if (modes_net_active()) { if (modes_match_input(in)) break; }
        else if (in->start) { sfx(SFX_MENU_OK); go(SCREEN_PAUSE); build_pause(); break; }
        if (tv_update(in, dt)) break;         /* sequence tele (avant-match, mi-temps, fin) */
        if (game.state == STATE_ENDED && match_ctx != CTX_TUTORIAL) { finish_match(); break; }
        if (replay_update(in, dt)) break;     /* ralenti en cours : le match attend */
        if (modes_net_active()) slowmo_timer = 0.0f;   /* en reseau, le temps ne ralentit pas */
        match_scale = slowmo_timer > 0.0f ? 0.3f : 1.0f;
        if (match_ctx == CTX_MODE) modes_match_update(in, dt * match_scale);
        else match_update(&game, in, dt * match_scale);
        if (screen != SCREEN_MATCH) break;   /* match ad hoc interrompu */
        if (game.events & EV_GOAL) tv_goal_scored(&game);
        tv_halftime_check(&game);
        replay_record(&game);
        if (slowmo_timer > 0.0f) slowmo_timer -= dt;
        comment_update(&game, dt);
        if (save_popup_clock < 1e8f) save_popup_clock += dt;
        if ((game.events & EV_SAVE) && game.last_save_keeper >= 0 && save_popup_clock > 12.0f) {
            save_popup_clock = 0.0f;
            slowmo_timer = 0.7f;   /* l'arret est annonce par le bandeau de commentaire */
            synth_play(SFX_CHEER, 0.55f, 0.0f);
        }
        play_match_sounds(&game);
        update_crowd(&game);
        crowd_chants(&game, dt);
        if (match_ctx == CTX_TUTORIAL) update_tutorial(in, dt);
        else if (game.state == STATE_ENDED && !tv_fulltime_pending()) finish_match();
        break;

    case SCREEN_PAUSE:
        menu_move(in, pause_count);
        if (in->start || in->back) { go(SCREEN_MATCH); break; }
        if ((in->left || in->right) && pause_items[cursor] == P_TACTICS) {
            game.teams[0].style = wrap(game.teams[0].style + (in->right ? 1 : -1), STYLE_COUNT);
            career_tactics_changed(game.teams[0].mentality, game.teams[0].style);
            sfx(SFX_MENU_MOVE);
        }
        if (in->confirm) {
            sfx(SFX_MENU_OK);
            switch (pause_items[cursor]) {
            case P_RESUME:   go(SCREEN_MATCH); break;
            case P_RESTART:  restart_game(); break;
            case P_SUBS:     go(SCREEN_SUBS); sub_phase = 0; break;
            case P_TACTICS: {
                /* X : mentalite suivante ; la ligne affiche aussi le style (Gauche/Droite) */
                int ment = game.teams[0].mentality + 1;
                if (ment > 1) ment = -1;
                match_set_mentality(&game, 0, ment);
                career_tactics_changed(ment, game.teams[0].style);
                break;
            }
            case P_CONTROLS: controls_return = SCREEN_PAUSE; go(SCREEN_CONTROLS); break;
            case P_QUIT:
                if (match_ctx == CTX_CAREER) career_forfeit();
                else if (match_ctx == CTX_MODE) { restart_demo(); modes_quit_match(); }
                else { restart_demo(); go(SCREEN_MAIN); }
                break;
            }
        }
        break;

    case SCREEN_SUBS:
        update_subs(in);
        break;

    case SCREEN_RESULT:
        if (in->square) { result_page = !result_page; sfx(SFX_MENU_MOVE); break; }
        if (match_ctx == CTX_CAREER) {
            if (in->confirm || in->start) { sfx(SFX_MENU_OK); restart_demo(); career_after_result(); }
            break;
        }
        if (match_ctx == CTX_MODE && !modes_can_replay()) {
            if (in->confirm || in->start) { sfx(SFX_MENU_OK); restart_demo(); modes_after_result(); }
            break;
        }
        menu_move(in, 2);
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            if (match_ctx == CTX_MODE) {
                if (cursor == 0) modes_replay();
                else { restart_demo(); modes_after_result(); }
            }
            else if (cursor == 0) restart_game();
            else { restart_demo(); go(SCREEN_MAIN); }
        }
        break;

    default:
        break;
    }
}

void ui_draw(float dt, float fps)
{
    render_begin();
    select_calls = 0;
    screen_age += dt;
    menu_clock += dt;
    if (menu_clock > 1000.0f) menu_clock -= 1000.0f;

    if (is_career_screen(screen)) career_draw(dt);
    else if (is_editor_screen(screen)) editor_draw(dt);
    else if (is_modes_screen(screen)) modes_draw(dt);
    else switch (screen) {
    case SCREEN_MAIN: {
        const char *items[MAIN_COUNT] = { TR(S_EXHIBITION), "Modes de jeu", TR(S_TEAM_CAREER), TR(S_PLAYER_CAREER), TR(S_TUTORIAL),
                                          TR(S_EDITOR), TR(S_OPTIONS), TR(S_CONTROLS), TR(S_CREDITS) };
        home_draw(dt, items);
        break;
    }

    case SCREEN_EXHIBITION: {
        static const StrId names[ROW_COUNT] = { S_HOME, S_AWAY, S_FORMAT, S_GOALS, S_SURFACE, S_DURATION,
                                                S_DIFFICULTY, S_BOUNDS, S_FOULS, S_FOULS, S_FOULS, S_START_MATCH };
        char buf[48];
        draw_backdrop(dt);
        /* fenetre des reglages a gauche */
        draw_panel(8, 10, 316, 238);
        render_text(20, 18, 2, ACCENT, TR(S_EXHIBITION));
        for (int i = 0; i < ROW_COUNT; i++) {
            int y = 40 + i * 17;
            int sel = i == cursor;
            if (i == ROW_START) {
                if (sel) draw_select(16, y - 2, 300, 20);
                render_text(166 - render_text_width(TR(names[i]), 2) / 2, y, 2, sel ? ACCENT : WHITE, TR(names[i]));
            } else {
                draw_row(y, sel, i == ROW_WEATHER ? "Météo" : i == ROW_OFFSIDE ? "Hors-jeu" : TR(names[i]),
                         setting_label(i, buf, sizeof buf), 24, 308);
            }
        }
        draw_versus(330, 10, 142, 238);
        draw_help(TR(S_HELP_SETTINGS));
        break;
    }

    case SCREEN_OPTIONS:
        draw_backdrop(dt);
        draw_options();
        break;

    case SCREEN_CONTROLS:
        if (controls_return == SCREEN_PAUSE) render_scene(&game, 0.0f);
        else draw_backdrop(dt);
        draw_controls();
        break;

    case SCREEN_CREDITS:
        draw_backdrop(dt);
        draw_credits();
        break;

    case SCREEN_MATCH:
        if (tv_active()) { tv_draw(dt); break; }
        if (replay_on) {
            render_scene(replay_frame(), dt * 0.45f);
            draw_replay_overlay();
            break;
        }
        render_scene(&game, dt * match_scale);
        draw_hud(&game, fps);
        break;

    case SCREEN_PAUSE: {
        const char *items[6] = { 0 };
        if (pause_count > 6) pause_count = 6;
        for (int i = 0; i < pause_count; i++) items[i] = pause_label(pause_items[i]);
        render_scene(&game, 0.0f);
        draw_hud(&game, fps);
        render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, RGBA(0, 0, 0, 60));
        draw_panel(20, 52, 190, 40 + pause_count * 20);
        render_text(32, 60, 2, ACCENT, TR(S_PAUSE));
        for (int i = 0; i < pause_count; i++) {
            int y = 86 + i * 20;
            if (i == cursor) draw_select(26, y - 4, 178, 16);
            render_text(36, y, 1, i == cursor ? ACCENT : WHITE, items[i]);
        }
        draw_live_stats(&game, 222, 52, 238, 168);
        break;
    }

    case SCREEN_SUBS:
        render_scene(&game, 0.0f);
        draw_subs();
        break;

    case SCREEN_RESULT:
        render_scene(&game, 0.0f);
        draw_result();
        break;

    default:
        break;
    }

    draw_wipe(dt);
    if (toast_timer > 0.0f) {
        int w = render_text_width(toast_text, 1) + 16;
        render_rect((SCR_WIDTH - w) / 2, 236, w, 16, RGBA(150, 30, 20, 220));
        render_text_centered(240, 1, WHITE, toast_text);
    }

    render_end();
}
