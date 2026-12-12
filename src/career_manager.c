/*
 * Carriere manager approfondie (9.0) : causerie d'avant-match selon le contexte, rapport d'observation de
 * l'adversaire et lecture tactique des styles, vie du vestiaire (temps de jeu, frustration, demandes de
 * transfert), rapport hebdomadaire du staff.
 *
 * Stockage sans changer la sauvegarde : octets libres de Career (pad0) et de PlayerCareer (pad).
 *   pad0[0] : causerie choisie pour le prochain match (bits 0-2) et causerie du match precedent (bits 3-5)
 *   pc.pad[0] : semaines de frustration (titulaire attendu qui n'a pas joue)
 *   pc.pad[1] : bit 0 demande de transfert, bit 1 temps de jeu promis
 */
#include <stdio.h>
#include <string.h>
#include "career_internal.h"

const char *const talk_names[TALK_COUNT] = { "Aucune", "Confiance", "Exigence", "Sans pression", "Galvaniser" };
const char *const talk_desc[TALK_COUNT] = {
    "Pas de discours particulier.",
    "Rassurer : quand le groupe doute ou face à plus fort.",
    "Hausser le ton : évite le relâchement d'un favori.",
    "Libérer : l'outsider d'un grand match, une série noire.",
    "Enflammer : derby, match couperet. S'use si répété.",
};
const char *const mood_names[4] = { "Épanoui", "Correct", "Frustré", "Veut partir" };

/* ---------- causerie ---------- */

int career_talk(const Career *c) { return c->pad0[0] & 7; }
static int last_talk(const Career *c) { return (c->pad0[0] >> 3) & 7; }

static int squad_morale_avg(const Career *c)
{
    int s = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) s += c->pc[c->club][k].morale;
    return s / SQUAD_SIZE;
}

static const char *const reactions[] = {
    "Les joueurs se préparent dans le calme.",
    "Rassurés, les joueurs retrouvent confiance.",
    "Le groupe se sent capable de rivaliser.",
    "Discours apprécié, mais l'équipe manque un peu de mordant.",
    "Les joueurs abordent le match sereinement.",
    "Le ton passe mal : certains joueurs baissent la tête.",
    "Message reçu : pas question de prendre l'adversaire de haut.",
    "Piqués au vif, les joueurs veulent réagir.",
    "Les joueurs écoutent sans broncher.",
    "Libérés, les joueurs n'ont rien à perdre.",
    "La tension retombe, le vestiaire respire.",
    "Trop détendus : l'équipe risque de se relâcher.",
    "Ambiance décontractée avant le match.",
    "Le vestiaire est en feu, prêt à tout donner !",
    "L'envie est là malgré les doutes.",
    "Gonflés à bloc, les joueurs piaffent d'impatience.",
    "Le discours tombe un peu à plat.",
    "Les joueurs ont déjà entendu ce discours : effet limité.",
};
#define REACTIONS ((int)(sizeof reactions / sizeof reactions[0]))

/* effet (-1..+2) et reaction du vestiaire selon le contexte du match */
static int talk_eval(const Career *c, const Fixture *f, int talk, int *reaction)
{
    *reaction = 0;
    if (c->mode != CAREER_TEAM || !f || f->comp == COMP_INTL || talk <= TALK_NONE || talk >= TALK_COUNT) return 0;
    int my = career_club_overall(c, c->club), op = career_club_overall(c, f->opp);
    int fav = my >= op + 3, under = op >= my + 3;
    int mor = squad_morale_avg(c);
    int big = f->derby || f->knockout;
    int losing = c_loss_streak(c) >= 2;
    int e = 0, r = 0;
    switch (talk) {
    case TALK_CALM:
        if (mor < 45 || losing) { e = 2; r = 1; }
        else if (under) { e = 1; r = 2; }
        else if (fav) { e = 0; r = 3; }
        else { e = 1; r = 4; }
        break;
    case TALK_DEMAND:
        if (mor < 40) { e = -1; r = 5; }
        else if (fav) { e = 2; r = 6; }
        else if (losing) { e = 1; r = 7; }
        else { e = 0; r = 8; }
        break;
    case TALK_NOPRESSURE:
        if (under && big) { e = 2; r = 9; }
        else if (losing) { e = 1; r = 10; }
        else if (fav) { e = -1; r = 11; }
        else { e = 0; r = 12; }
        break;
    case TALK_FIRE:
        if (big && mor >= 40) { e = 2; r = 13; }
        else if (big) { e = 1; r = 14; }
        else if (mor >= 70) { e = 1; r = 15; }
        else { e = 0; r = 16; }
        break;
    }
    /* le meme discours deux fois de suite perd de sa force */
    if (talk == last_talk(c) && e > 0) { e--; r = 17; }
    *reaction = r;
    return e;
}

void career_set_talk(Career *c, const Fixture *f, int talk)
{
    if (talk < 0 || talk >= TALK_COUNT) talk = TALK_NONE;
    int r;
    int e = talk_eval(c, f, talk, &r);
    c->pad0[0] = (uint8_t)((c->pad0[0] & ~7u) | (unsigned)talk);
    c->pad0[1] = talk ? (uint8_t)((e + 2) | (r << 3)) : 0;
}

int career_talk_effect(const Career *c, const char **reaction)
{
    int v = c->pad0[1];
    if (reaction) *reaction = reactions[c_clamp(v >> 3, 0, REACTIONS - 1)];
    if (!career_talk(c) || !v) return 0;
    return (v & 7) - 2;
}

/* applique les suites d'une causerie apres le match (moral) et la memorise */
static void talk_after_match(Career *c, const MatchReport *r)
{
    int talk = career_talk(c);
    if (talk != TALK_NONE) {
        const char *re;
        int e = career_talk_effect(c, &re);
        int result = r->winner == 0 ? 0 : r->winner < 0 ? 1 : 2;
        int d = e * 2 + (result == 0 ? 2 : result == 2 ? -2 : 0);
        for (int k = 0; k < SQUAD_SIZE; k++)
            c->pc[c->club][k].morale = (uint8_t)c_clamp(c->pc[c->club][k].morale + d, 0, 100);
        career_message(c, MSG_INFO, "Causerie (%s) : %s", talk_names[talk], re);
    }
    c->pad0[0] = (uint8_t)((unsigned)talk << 3);   /* memorise, et remet la causerie a zero */
    c->pad0[1] = 0;
}

/* ---------- lecture tactique ---------- */

/* +1 : le style a contre le style b ; -1 : il en est la victime ; 0 : neutre */
int career_style_matchup(int a, int b)
{
    static const int8_t beats[STYLE_COUNT][STYLE_COUNT] = {
        /*               BAL POS PRE CTR DIR CMP */
        /* BALANCED */ { 0, 0, 0, 0, 0, 0 },
        /* POSSESS  */ { 0, 0, 0, 1, 1, 0 },
        /* PRESSING */ { 0, 1, 0, 0, 0, 0 },
        /* COUNTER  */ { 0, 0, 1, 0, 0, 0 },
        /* DIRECT   */ { 0, 0, 1, 0, 0, 1 },
        /* COMPACT  */ { 0, 1, 0, 0, 0, 0 },
    };
    if (a < 0 || a >= STYLE_COUNT || b < 0 || b >= STYLE_COUNT) return 0;
    return beats[a][b] ? 1 : beats[b][a] ? -1 : 0;
}

int career_counter_style(int theirs)
{
    for (int s = 1; s < STYLE_COUNT; s++) if (career_style_matchup(s, theirs) > 0) return s;
    return STYLE_BALANCED;
}

static int line_avg(const ClubData *cl, int pos, const int *attrs, int na)
{
    int s = 0, n = 0;
    for (int k = 0; k < STARTERS && k < SQUAD_SIZE; k++) {
        if (cl->squad[k].position != pos) continue;
        for (int i = 0; i < na; i++) s += cl->squad[k].attr[attrs[i]];
        n += na;
    }
    return n ? s / n : 0;
}

void career_scout_report(const Career *c, const Fixture *f, ScoutReport *r)
{
    memset(r, 0, sizeof *r);
    if (!f || f->comp == COMP_INTL) return;
    const ClubData *me = &c->clubs[c->club], *op = &c->clubs[f->opp];
    r->valid = 1;
    r->my_ov = club_overall(me);
    r->opp_ov = club_overall(op);
    r->opp_style = op->style % STYLE_COUNT;
    r->my_style = me->style % STYLE_COUNT;
    r->matchup = career_style_matchup(r->my_style, r->opp_style);
    r->counter = career_counter_style(r->opp_style);
    /* forme : points sur les 5 derniers matchs */
    uint16_t f5 = c->cs[f->opp].form5;
    for (int i = 0; i < 5; i++) {
        int v = (f5 >> (2 * i)) & 3;
        r->form_pts += v == 1 ? 3 : v == 2 ? 1 : 0;
        r->form_n += v != 0;
    }
    int best = -1, bv = -1;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        const PlayerCareer *pc = &c->pc[f->opp][k];
        if (pc->injury || pc->suspension) { r->opp_missing++; continue; }
        int ov = player_overall(&op->squad[k]);
        if (ov > bv) { bv = ov; best = k; }
    }
    if (best >= 0) {
        snprintf(r->key_name, sizeof r->key_name, "%s", op->squad[best].name);
        r->key_ov = bv;
        r->key_pos = op->squad[best].position;
    }
    static const int att[3] = { ATTR_SHOT, ATTR_ACCURACY, ATTR_SPEED };
    static const int mid[3] = { ATTR_PASS, ATTR_CONTROL, ATTR_TECHNIQUE };
    static const int def[3] = { ATTR_DEFENSE, ATTR_BALANCE, ATTR_STAMINA };
    int la = line_avg(op, POS_ATT, att, 3), lm = line_avg(op, POS_MID, mid, 3), ld = line_avg(op, POS_DEF, def, 3);
    r->strength = la >= lm && la >= ld ? 0 : lm >= ld ? 1 : 2;
    r->weakness = (ld && ld <= la && ld <= lm) ? 2 : (lm && lm <= la) ? 1 : 0;
    int gap = r->my_ov - r->opp_ov;
    static const char *const adv_strength[3] = {
        "Leur attaque est dangereuse : un bloc compact limitera les espaces.",
        "Leur milieu fait circuler le ballon : un pressing haut peut les gêner.",
        "Leur défense est solide : patience, ou frappes de loin.",
    };
    if (r->matchup < 0)
        snprintf(r->advice, sizeof r->advice, "Votre style %s est contré par le leur : passez en %s.",
                 style_names[r->my_style], style_names[r->counter]);
    else if (r->matchup > 0)
        snprintf(r->advice, sizeof r->advice, "Votre style %s prend le dessus sur le leur. Gardez le cap.",
                 style_names[r->my_style]);
    else if (gap <= -4)
        snprintf(r->advice, sizeof r->advice, "Adversaire supérieur : mentalité défensive et contres conseillés.");
    else if (gap >= 4)
        snprintf(r->advice, sizeof r->advice, "Vous êtes favoris : imposez le jeu, mentalité offensive.");
    else
        snprintf(r->advice, sizeof r->advice, "%s", adv_strength[r->strength]);
}

/* ---------- vestiaire ---------- */

static int expected_starter(const Career *c, int slot)
{
    /* titulaire attendu : parmi les cinq meilleurs joueurs disponibles de l'effectif */
    const ClubData *cl = &c->clubs[c->club];
    int ov = player_overall(&cl->squad[slot]), better = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        if (k == slot || !career_slot_available(c, k)) continue;
        int o = player_overall(&cl->squad[k]);
        if (o > ov || (o == ov && k < slot)) better++;
    }
    return better < STARTERS;
}

int career_player_mood(const Career *c, int slot)
{
    if (slot < 0 || slot >= SQUAD_SIZE) return 1;
    const PlayerCareer *pc = &c->pc[c->club][slot];
    if (pc->pad[1] & 1) return 3;
    if (pc->morale < 35 || pc->pad[0] >= 2) return 2;
    if (pc->morale < 65) return 1;
    return 0;
}

int career_transfer_requested(const Career *c, int slot)
{
    return slot >= 0 && slot < SQUAD_SIZE && (c->pc[c->club][slot].pad[1] & 1);
}

void career_promise_time(Career *c, int slot)
{
    if (slot < 0 || slot >= SQUAD_SIZE) return;
    PlayerCareer *pc = &c->pc[c->club][slot];
    pc->pad[0] = 0;
    pc->pad[1] = (uint8_t)((pc->pad[1] & ~1u) | 2u);
}

static void transfer_bid(Career *c, int slot)
{
    if (c->offer_count >= MAX_OFFERS) return;
    int code = c->club * SQUAD_SIZE + slot;
    for (int t = 0; t < 20; t++) {
        int w = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
        if (w == c->club) continue;
        Offer *o = &c->offers[c->offer_count++];
        memset(o, 0, sizeof *o);
        o->kind = OFFER_BID; o->club = (uint8_t)w; o->arg = (uint8_t)slot;
        o->fee = career_player_value(c, code) / 10 * 8;   /* joueur qui veut partir : prix en baisse */
        career_message(c, MSG_OFFER, "Le %s propose %ld F pour %s, qui veut partir.", c->clubs[w].name, (long)o->fee,
                       c->clubs[c->club].squad[slot].name);
        return;
    }
}

static void dressing_room_week(Career *c, const MatchReport *r)
{
    const ClubData *cl = &c->clubs[c->club];
    int unhappy = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        PlayerCareer *pc = &c->pc[c->club][k];
        if (pc->injury || pc->suspension) continue;
        int played = r && r->played[k];
        int promised = pc->pad[1] & 2;
        if (played) {
            if (pc->pad[0]) pc->pad[0]--;
            pc->morale = (uint8_t)c_clamp(pc->morale + 2, 0, 100);
            if ((pc->pad[1] & 1) && pc->pad[0] == 0 && pc->morale >= 50) {
                pc->pad[1] &= (uint8_t)~1u;
                career_message(c, MSG_INFO, "%s a retrouvé le sourire et retire sa demande de transfert.", cl->squad[k].name);
            }
            pc->pad[1] &= (uint8_t)~2u;   /* promesse tenue */
        } else if (expected_starter(c, k)) {
            pc->pad[0] = (uint8_t)c_clamp(pc->pad[0] + (promised ? 2 : 1), 0, 9);
            pc->morale = (uint8_t)c_clamp(pc->morale - (promised ? 10 : 5), 0, 100);
            if (promised) {
                pc->pad[1] &= (uint8_t)~2u;
                career_message(c, MSG_AGENT, "%s : « On m'avait promis du temps de jeu. » Le vestiaire s'en souviendra.",
                               cl->squad[k].name);
                c->cohesion = (uint8_t)c_clamp(c->cohesion - 4, 0, 100);
            }
            if (pc->pad[0] >= 3 && !(pc->pad[1] & 1)) {
                pc->pad[1] |= 1;
                career_message(c, MSG_AGENT, "L'agent de %s : son joueur ne joue pas assez et demande son transfert.",
                               cl->squad[k].name);
                transfer_bid(c, k);
            }
        } else if (cl->squad[k].age >= 29 && pc->morale > 40) {
            pc->morale = (uint8_t)c_clamp(pc->morale - 1, 0, 100);   /* cadre vieillissant sur le banc */
        }
        if (pc->pad[1] & 1) {
            unhappy++;
            if (pc->morale > 40) pc->morale = 40;
        }
    }
    if (unhappy) c->cohesion = (uint8_t)c_clamp(c->cohesion - unhappy, 0, 100);
    /* un capitaine epanoui tire le groupe vers le haut */
    if (c->captain < SQUAD_SIZE && c->pc[c->club][c->captain].morale >= 75)
        c->cohesion = (uint8_t)c_clamp(c->cohesion + 1, 0, 100);
}

/* ---------- rapport du staff ---------- */

void career_staff_report(Career *c, const int grew[SQUAD_SIZE + RESERVE_SIZE], const int grew_attr[SQUAD_SIZE + RESERVE_SIZE])
{
    if (c->mode != CAREER_TEAM) return;
    char buf[MSG_LEN];
    int n = 0, len = 0;
    len = snprintf(buf, sizeof buf, "Staff : progrès de ");
    for (int s = 0; s < SQUAD_SIZE + RESERVE_SIZE && n < 2; s++) {
        if (!grew[s]) continue;
        const PlayerData *p = career_player_c(c, career_squad_code(c, s));
        len += snprintf(buf + len, sizeof buf - (size_t)len, "%s%s (+%s)", n ? ", " : "", p->name,
                        attr_short[grew_attr[s] % ATTR_COUNT]);
        if (len >= (int)sizeof buf) break;
        n++;
    }
    if (n) career_message(c, MSG_INFO, "%s", buf);
    /* alerte fraicheur : titulaires a bout de souffle avant le prochain match */
    int tired = -1, tf = 101;
    for (int k = 0; k < STARTERS; k++) {
        const PlayerCareer *pc = &c->pc[c->club][k];
        if (pc->injury == 0 && pc->fitness < 60 && pc->fitness < tf) { tf = pc->fitness; tired = k; }
    }
    if (tired >= 0)
        career_message(c, MSG_INFO, "Préparateur : %s est à %d%% de fraîcheur, un repos est conseillé.",
                       c->clubs[c->club].squad[tired].name, tf);
}

/* ---------- semaine ---------- */

void career_manager_week(Career *c, const MatchReport *r, const Fixture *f)
{
    if (c->mode != CAREER_TEAM || !f || f->comp == COMP_INTL) { c->pad0[0] = c->pad0[1] = 0; return; }
    talk_after_match(c, r);
    dressing_room_week(c, r);
}

/* ======================================================================================================
 * Carriere joueur approfondie (9.0) : ambition de saison, demandes au coach, Ballon d'Or africain.
 * ====================================================================================================== */

const char *const ambition_names[AMB_COUNT] = {
    "Aucune", "Titulaire indiscutable", "Buteur", "Régularité", "Soulever un trophée", "Porter le maillot national",
    "Top 10 du Ballon d'Or",
};
const char *const request_names[REQUEST_COUNT] = { "Plus de temps de jeu", "Une augmentation", "Un transfert" };

static const PlayerData *avatar_c(const Career *c) { return &c->clubs[c->club].squad[c->avatar]; }
static const PlayerCareer *avatar_pc(const Career *c) { return &c->pc[c->club][c->avatar]; }

int career_ambition_open(const Career *c)
{
    return c->mode == CAREER_PLAYER && c->phase == PHASE_SEASON && c->week <= 2 && c->ext.ambition == AMB_NONE;
}

int career_ambition_allowed(const Career *c, int amb)
{
    if (amb <= AMB_NONE || amb >= AMB_COUNT) return 0;
    if (amb == AMB_GOALS && avatar_c(c)->position == POS_GK) return 0;   /* un gardien vise la regularite */
    return 1;
}

int career_ambition_target(const Career *c, int amb)
{
    int d = c_user_division(c);
    switch (amb) {
    case AMB_GOALS: {
        int pos = avatar_c(c)->position;
        return pos == POS_ATT ? 5 + d / 2 : pos == POS_MID ? 3 + d / 3 : 2;
    }
    case AMB_RATING: return 70;              /* moyenne de 7,0 */
    case AMB_STARTER: return 70;             /* 70 % des matchs joues, statut de titulaire */
    case AMB_BDO: return 10;
    default: return 1;
    }
}

int career_set_ambition(Career *c, int amb)
{
    if (!career_ambition_open(c) || !career_ambition_allowed(c, amb)) return 0;
    c->ext.ambition = (uint8_t)amb;
    c->ext.amb_target = (uint8_t)career_ambition_target(c, amb);
    c->ext.amb_result = 0;
    career_message(c, MSG_INFO, "Ambition de la saison : %s. Le vestiaire vous attend au tournant.", ambition_names[amb]);
    return 1;
}

static int season_played_pct(const Career *c)
{
    int club_matches = c->result_count > 0 ? c->result_count : 1;
    return c_clamp(100 * avatar_pc(c)->s_matches / club_matches, 0, 100);
}

const char *career_ambition_text(const Career *c, int amb, char *buf, int n)
{
    const PlayerCareer *pc = avatar_pc(c);
    int t = c->ext.ambition == amb ? c->ext.amb_target : career_ambition_target(c, amb);
    float avg = career_avg_rating(pc);
    int rank = 0;
    switch (amb) {
    case AMB_STARTER:
        snprintf(buf, (size_t)n, "%d %% des matchs, statut titulaire (%d %%, %s)", t, season_played_pct(c),
                 status_names[c->status % STATUS_COUNT]);
        break;
    case AMB_GOALS: snprintf(buf, (size_t)n, "Marquer %d buts en championnat et coupe (%d)", t, pc->s_goals); break;
    case AMB_RATING: snprintf(buf, (size_t)n, "Moyenne de 7,0 sur la saison (%.1f)", avg); break;
    case AMB_TROPHY: snprintf(buf, (size_t)n, "Gagner le championnat ou la coupe"); break;
    case AMB_NATIONAL: snprintf(buf, (size_t)n, "Être appelé en sélection en fin de saison"); break;
    case AMB_BDO:
        rank = career_bdo_rank(c, NULL, NULL);
        if (rank) snprintf(buf, (size_t)n, "Finir dans les 10 premiers du Ballon d'Or (%de)", rank);
        else snprintf(buf, (size_t)n, "Finir dans les 10 premiers du Ballon d'Or (non classé)");
        break;
    default: snprintf(buf, (size_t)n, "Aucune ambition choisie"); break;
    }
    return buf;
}

/* ---------- Ballon d'Or africain ---------- */

static int bdo_score(const Career *c, int world, int slot)
{
    const PlayerCareer *pc = &c->pc[world][slot];
    if (pc->s_matches < 3) return -1;
    int avg10 = pc->s_rating / pc->s_matches;                 /* note moyenne en dixiemes */
    int div = c->cs[world].division;
    int s = avg10 * 4 + pc->s_goals * 9 + pc->s_assists * 6 + pc->s_motm * 10 + div * 40 + pc->s_matches * 2;
    if (career_league_position(c, world) == 1) s += 25;
    return s;
}

int career_bdo_rank(const Career *c, int *leader_code, int *total)
{
    int me = bdo_score(c, c->club, c->avatar), rank = 1, best = -1, bc = -1, n = 0;
    for (int w = 0; w < WORLD_CLUBS; w++)
        for (int k = 0; k < SQUAD_SIZE; k++) {
            int s = bdo_score(c, w, k);
            if (s < 0) continue;
            n++;
            if (s > best) { best = s; bc = w * SQUAD_SIZE + k; }
            if (!(w == c->club && k == c->avatar) && s > me) rank++;
        }
    if (leader_code) *leader_code = bc;
    if (total) *total = n;
    return c->mode == CAREER_PLAYER && me >= 0 ? rank : 0;
}

/* ---------- demandes au coach ---------- */

int career_request(Career *c, int kind, char *out, int n)
{
    if (c->mode != CAREER_PLAYER || c->phase != PHASE_SEASON || kind < 0 || kind >= REQUEST_COUNT) {
        snprintf(out, (size_t)n, "Pas de rendez-vous possible maintenant.");
        return -1;
    }
    if (c->ext.request_cd) {
        snprintf(out, (size_t)n, "Le coach vous a déjà reçu : revenez dans %d semaine%s.", c->ext.request_cd,
                 c->ext.request_cd > 1 ? "s" : "");
        return -1;
    }
    c->ext.request_cd = 3;
    c->ext.requests++;
    const PlayerData *av = avatar_c(c);
    PlayerCareer *pc = &c->pc[c->club][c->avatar];
    float avg = career_avg_rating(pc);
    int ok = 0;
    switch (kind) {
    case 0: {
        /* le coach ecoute un joueur qui brille quand il joue ; il n'aime pas qu'on reclame sans resultat */
        float chance = 0.25f + 0.006f * (float)c->coach + (avg >= 7.0f ? 0.25f : avg >= 6.5f ? 0.1f : -0.15f);
        if (c->status >= STATUS_KEY) chance = 0.0f;
        ok = c_frand(&c->seed) < chance;
        if (c->status >= STATUS_KEY) snprintf(out, (size_t)n, "« Tu joues déjà tout, concentre-toi sur le terrain. »");
        else if (ok) {
            c->coach = (uint8_t)c_clamp(c->coach + 10, 0, 100);
            c->status = (uint8_t)career_status_of(c->coach);
            snprintf(out, (size_t)n, "« D'accord, tu auras ta chance. À toi de la saisir. »");
        } else {
            c->coach = (uint8_t)c_clamp(c->coach - 6, 0, 100);
            c->status = (uint8_t)career_status_of(c->coach);
            snprintf(out, (size_t)n, "« Montre-moi d'abord à l'entraînement. » Le coach est agacé.");
        }
        break;
    }
    case 1: {
        int deserved = c->popularity >= 45 && c->coach >= 60 && avg >= 6.6f;
        ok = deserved && c_frand(&c->seed) < 0.75f;
        if (ok) {
            int32_t raise = c->wage / 5 + 10;
            c->wage += raise;
            pc->wage = (uint16_t)c_clamp((int)c->wage, 0, 65535);
            pc->morale = (uint8_t)c_clamp(pc->morale + 8, 0, 100);
            snprintf(out, (size_t)n, "Le président accepte : +%ld F par semaine !", (long)raise);
        } else {
            c->coach = (uint8_t)c_clamp(c->coach - 3, 0, 100);
            pc->morale = (uint8_t)c_clamp(pc->morale - 5, 0, 100);
            snprintf(out, (size_t)n, deserved ? "Le président refuse : les caisses sont vides."
                                              : "Refus : il faudra d'abord briller davantage.");
        }
        break;
    }
    case 2: {
        c->coach = (uint8_t)c_clamp(c->coach - 8, 0, 100);
        c->status = (uint8_t)career_status_of(c->coach);
        c->ext.transfer_wish = 1;
        if (career_window_open(c)) {
            c_player_offers(c);
            int t = 0;
            for (int i = 0; i < c->offer_count; i++) t += c->offers[i].kind == OFFER_TRANSFER;
            ok = t > 0;
            snprintf(out, (size_t)n, ok ? "Votre agent a reçu %d offre%s : voyez la rubrique Offres."
                                        : "Aucun club ne s'est manifesté pour l'instant.", t, t > 1 ? "s" : "");
        } else {
            snprintf(out, (size_t)n, "Le club écoutera les offres au prochain mercato. Le coach fait la tête.");
        }
        break;
    }
    }
    (void)av;
    career_message(c, MSG_AGENT, "Demande au coach (%s) : %s", request_names[kind], out);
    return ok;
}

/* ---------- semaine et saison ---------- */

/* ---------- concurrent au poste (11.0) ----------
 * ext.pad[2] : duel avec le concurrent, 1..19 (10 = egalite, 0 = pas encore commence -> 10). */

int career_rival(const Career *c)
{
    if (c->mode != CAREER_PLAYER) return -1;
    const ClubData *cl = &c->clubs[c->club];
    int pos = cl->squad[c->avatar].position, best = -1, bov = -1;
    for (int i = 0; i < SQUAD_SIZE; i++) {
        if (i == c->avatar || cl->squad[i].position != pos) continue;
        int ov = player_overall(&cl->squad[i]);
        if (ov > bov) { bov = ov; best = i; }
    }
    return best;
}

int career_rival_duel(const Career *c)
{
    int d = c->ext.pad[2] ? c->ext.pad[2] : 10;
    return c_clamp(d, 1, 19) - 10;
}

void career_rival_reset(Career *c) { c->ext.pad[2] = 10; }

static void rival_week(Career *c, const MatchReport *r)
{
    int rv = career_rival(c);
    if (rv < 0 || !r) return;
    const ClubData *cl = &c->clubs[c->club];
    int before = career_rival_duel(c), duel = before;
    int ap = r->played[c->avatar], rp = r->played[rv];
    float ar = r->rating[c->avatar], rr = r->rating[rv];
    if (ap && rp) duel += ar >= rr + 0.5f ? 1 : rr >= ar + 0.5f ? -1 : 0;
    else if (ap && ar >= 6.5f) duel += 1;
    else if (rp && rr >= 6.5f) duel -= 1;
    /* un concurrent nettement plus fort pese sur la hierarchie */
    int gap = player_overall(&cl->squad[rv]) - player_overall(&cl->squad[c->avatar]);
    if (gap >= 5 && duel > -9 && (c->week & 3) == 0) duel--;
    duel = c_clamp(duel, -9, 9);
    c->ext.pad[2] = (uint8_t)(duel + 10);
    const char *nm = cl->squad[rv].name;
    if (duel >= 3 && before < 3) {
        c->coach = (uint8_t)c_clamp(c->coach + 4, 0, 100);
        c->status = (uint8_t)career_status_of(c->coach);
        career_message(c, MSG_INFO, "Concurrence : vous prenez l'ascendant sur %s. Le coach compte sur vous.", nm);
    } else if (duel <= -3 && before > -3) {
        c->coach = (uint8_t)c_clamp(c->coach - 4, 0, 100);
        c->status = (uint8_t)career_status_of(c->coach);
        career_message(c, MSG_INFO, "Concurrence : %s vous passe devant dans la hiérarchie. Réagissez !", nm);
    } else if (duel >= 6 && before < 6) {
        c->coach = (uint8_t)c_clamp(c->coach + 3, 0, 100);
        c->status = (uint8_t)career_status_of(c->coach);
        career_message(c, MSG_PRESS, "La presse tranche : vous avez gagné la bataille du poste face à %s.", nm);
    } else if (duel <= -6 && before > -6) {
        PlayerCareer *pc = &c->pc[c->club][c->avatar];
        pc->morale = (uint8_t)c_clamp(pc->morale - 6, 0, 100);
        career_message(c, MSG_PRESS, "La presse tranche : %s a gagné la bataille du poste. Votre moral en prend un coup.", nm);
    }
}

void career_player_week(Career *c, const MatchReport *r)
{
    if (c->mode != CAREER_PLAYER) return;
    if (c->ext.request_cd) c->ext.request_cd--;
    rival_week(c, r);
    /* le classement du Ballon d'Or se commente a mi-saison */
    if (c->week == SEASON_WEEKS / 2) {
        int lead, tot, rank = career_bdo_rank(c, &lead, &tot);
        if (rank && rank <= 10)
            career_message(c, MSG_PRESS, "Ballon d'Or africain : vous êtes %de à mi-saison. Le continent vous regarde.", rank);
        else if (lead >= 0)
            career_message(c, MSG_PRESS, "Ballon d'Or africain : %s mène la course à mi-saison.", career_player_c(c, lead)->name);
    }
}

static int ambition_met(const Career *c)
{
    const PlayerCareer *pc = avatar_pc(c);
    const SeasonRecord *h = c->history_count ? &c->history[c->history_count - 1] : NULL;
    switch (c->ext.ambition) {
    case AMB_STARTER: return c->status >= STATUS_STARTER && season_played_pct(c) >= c->ext.amb_target;
    case AMB_GOALS: return pc->s_goals >= c->ext.amb_target;
    case AMB_RATING: return pc->s_matches >= 3 && pc->s_rating >= 70 * pc->s_matches;
    case AMB_TROPHY: return h && (h->league_pos == 1 || h->cup == 3);
    case AMB_NATIONAL: return c->national != 0;
    case AMB_BDO: return c->ext.bdo_rank && c->ext.bdo_rank <= 10;
    default: return 0;
    }
}

void career_player_season(Career *c)
{
    if (c->mode != CAREER_PLAYER) return;
    int lead, tot;
    int rank = career_bdo_rank(c, &lead, &tot);
    c->ext.bdo_rank = (uint8_t)c_clamp(rank, 0, 255);
    if (rank && (c->ext.bdo_best == 0 || rank < c->ext.bdo_best)) c->ext.bdo_best = (uint8_t)rank;
    if (rank == 1) {
        c->ext.bdo_wins++;
        c->awards++;
        c->popularity = (uint8_t)c_clamp(c->popularity + 15, 0, 100);
        c->attr_points = (uint16_t)(c->attr_points + 4);
        career_message(c, MSG_AWARD, "BALLON D'OR AFRICAIN ! Vous êtes sacré meilleur joueur du continent !");
    } else if (rank) {
        career_message(c, MSG_AWARD, "Ballon d'Or africain : vous terminez %de. Lauréat : %s.", rank,
                       lead >= 0 ? career_player_c(c, lead)->name : "?");
    } else if (lead >= 0) {
        career_message(c, MSG_AWARD, "Ballon d'Or africain : %s est sacré.", career_player_c(c, lead)->name);
    }
    if (c->ext.ambition != AMB_NONE && c->ext.amb_result == 0) {
        int met = ambition_met(c);
        c->ext.amb_result = met ? 1 : 2;
        PlayerCareer *pc = &c->pc[c->club][c->avatar];
        if (met) {
            c->attr_points = (uint16_t)(c->attr_points + 3);
            c->xp = (uint16_t)(c->xp + 50);
            c->popularity = (uint8_t)c_clamp(c->popularity + 8, 0, 100);
            c->coach = (uint8_t)c_clamp(c->coach + 5, 0, 100);
            pc->morale = (uint8_t)c_clamp(pc->morale + 15, 0, 100);
            career_message(c, MSG_AWARD, "Ambition accomplie : %s ! +3 points d'attribut.", ambition_names[c->ext.ambition]);
        } else {
            c->popularity = (uint8_t)c_clamp(c->popularity - 4, 0, 100);
            pc->morale = (uint8_t)c_clamp(pc->morale - 10, 0, 100);
            career_message(c, MSG_INFO, "Ambition manquée : %s. Il faudra rebondir.", ambition_names[c->ext.ambition]);
        }
    }
}

/* ---------- conference de presse d'apres-match (9.1) ---------- */

const char *const press_tone_names[PRESS_TONES] = { "Humble", "Ambitieux", "Exigeant" };

enum { PT_BIGWIN, PT_WIN, PT_DRAW, PT_LOSS, PT_HEAVY, PT_DERBY_WIN, PT_DERBY_LOSS,
       PT_HAT, PT_SCORED, PT_GOOD, PT_BAD, PT_BENCHED, PT_TEAM, PT_COUNT };

typedef struct {
    const char *q;                      /* %s : adversaire, ou score */
    const char *a[PRESS_TONES];
    short fx[PRESS_TONES][3];           /* manager : moral, president, supporters ; joueur : coach, popularite, moral */
} PressTopic;

static const PressTopic press_topics[PT_COUNT] = {
    [PT_BIGWIN] = { "Large victoire %s : êtes-vous la meilleure équipe du pays ?",
        { "Tout le mérite revient aux joueurs.", "Oui, et ce n'est qu'un début.", "Il reste beaucoup à corriger." },
        { { 4, 0, 1 }, { 2, 1, 4 }, { -1, 2, 0 } } },
    [PT_WIN] = { "Victoire contre %s. Quel est le secret ?",
        { "Le travail collectif, rien d'autre.", "Notre plan de jeu a fait la différence.", "On peut faire bien mieux." },
        { { 3, 0, 1 }, { 1, 1, 2 }, { -1, 2, 0 } } },
    [PT_DRAW] = { "Nul contre %s : deux points perdus ?",
        { "Un point mérité, on respecte l'adversaire.", "On gagnera le prochain, c'est promis.", "Inacceptable, les joueurs le savent." },
        { { 2, -1, -1 }, { 1, 0, 2 }, { -3, 2, 0 } } },
    [PT_LOSS] = { "Défaite contre %s. Votre poste est-il menacé ?",
        { "J'assume, c'est ma responsabilité.", "Un accident, on va rebondir.", "Certains joueurs ne sont pas au niveau." },
        { { 3, 0, 1 }, { 1, -1, 2 }, { -5, 1, -1 } } },
    [PT_HEAVY] = { "Lourde défaite %s : que s'est-il passé ?",
        { "Je m'excuse auprès des supporters.", "Ce match ne veut rien dire.", "Il y aura des changements." },
        { { 2, -1, 1 }, { 0, -3, -1 }, { -6, 2, 1 } } },
    [PT_DERBY_WIN] = { "Le derby contre %s est pour vous ! Un mot pour les supporters ?",
        { "Cette victoire est pour eux.", "La ville nous appartient.", "Un derby ne fait pas une saison." },
        { { 2, 0, 5 }, { 3, 0, 6 }, { 0, 2, 1 } } },
    [PT_DERBY_LOSS] = { "Derby perdu contre %s : les supporters sont furieux.",
        { "Je comprends leur colère.", "On prendra notre revanche.", "Les joueurs ont trahi le maillot." },
        { { 1, 0, 2 }, { 1, -1, 3 }, { -6, 1, 1 } } },
    [PT_HAT] = { "Triplé contre %s ! Vous rêvez du Ballon d'Or ?",
        { "Je remercie mes coéquipiers.", "Oui, je le veux.", "Ce n'est pas encore assez." },
        { { 2, 3, 2 }, { 0, 6, 3 }, { 3, 2, 1 } } },
    [PT_SCORED] = { "Votre but contre %s a pesé lourd. Vos impressions ?",
        { "Le plus important, c'est l'équipe.", "Donnez-moi le ballon, je marque.", "J'aurais dû en mettre un deuxième." },
        { { 2, 2, 1 }, { -1, 4, 2 }, { 2, 1, 0 } } },
    [PT_GOOD] = { "Grosse prestation contre %s. Vous méritez d'être titulaire ?",
        { "C'est au coach de décider.", "Je suis le meilleur à mon poste.", "Je dois le confirmer chaque semaine." },
        { { 3, 1, 1 }, { -2, 4, 2 }, { 2, 1, 0 } } },
    [PT_BAD] = { "Match difficile pour vous contre %s. Que s'est-il passé ?",
        { "J'assume, je vais travailler.", "Un jour sans, ça arrive.", "Le système de jeu ne m'aide pas." },
        { { 3, 0, 0 }, { 0, -1, 1 }, { -5, 2, -1 } } },
    [PT_BENCHED] = { "Vous n'avez pas joué contre %s. Êtes-vous frustré ?",
        { "Je respecte les choix du coach.", "Je mérite de jouer, je vais le prouver.", "Si ça continue, je partirai." },
        { { 3, 0, -1 }, { 1, 2, 1 }, { -6, 3, -2 } } },
    [PT_TEAM] = { "Match contre %s : votre analyse ?",
        { "On avance ensemble.", "Nous visons le titre.", "Il faut plus d'exigence." },
        { { 2, 1, 1 }, { 0, 3, 1 }, { 1, 0, 0 } } },
};

/* ext.pad[0] : dernier ton + 1 (bits 0-1), repetitions (bits 2-4) ; ext.pad[1] : promesse de victoire en cours */
static int press_repeat(const Career *c, int tone)
{
    int last = (c->ext.pad[0] & 3) - 1;
    return last == tone ? (c->ext.pad[0] >> 2) & 7 : 0;
}

int career_press_begin(Career *c, const MatchReport *r, const Fixture *f, const char *opp_name, PressConf *pc)
{
    memset(pc, 0, sizeof *pc);
    if (!c || !r || !f || f->comp == COMP_INTL) return 0;
    const char *opp = opp_name ? opp_name : "l'adversaire";
    char score[24];
    snprintf(score, sizeof score, "(%d-%d)", r->gf, r->ga);
    int diff = r->gf - r->ga;
    int t;
    if (c->mode == CAREER_PLAYER) {
        int s = c->avatar % SQUAD_SIZE;
        if (!r->played[s]) t = PT_BENCHED;
        else if (r->goals[s] >= 3) t = PT_HAT;
        else if (r->goals[s] >= 1) t = PT_SCORED;
        else if (r->rating[s] >= 7.5f) t = PT_GOOD;
        else if (r->rating[s] < 5.5f) t = PT_BAD;
        else t = PT_TEAM;
    } else {
        if (f->derby && r->winner == 0) t = PT_DERBY_WIN;
        else if (f->derby && r->winner == 1) t = PT_DERBY_LOSS;
        else if (r->winner == 0) t = diff >= 3 ? PT_BIGWIN : PT_WIN;
        else if (r->winner == 1) t = diff <= -3 ? PT_HEAVY : PT_LOSS;
        else t = PT_DRAW;
    }
    pc->topic = t;
    const PressTopic *pt = &press_topics[t];
    snprintf(pc->question, sizeof pc->question, pt->q, (t == PT_BIGWIN || t == PT_HEAVY) ? score : opp);
    for (int k = 0; k < PRESS_TONES; k++) pc->answers[k] = pt->a[k];
    /* promesse de victoire faite apres le dernier nul */
    if (c->mode == CAREER_TEAM && c->ext.pad[1]) {
        c->ext.pad[1] = 0;
        if (r->winner == 0) {
            c->fans = (uint8_t)c_clamp(c->fans + 3, 0, 100);
            snprintf(pc->note, sizeof pc->note, "Promesse tenue : les supporters apprécient (+3).");
        } else {
            c->fans = (uint8_t)c_clamp(c->fans - 3, 0, 100);
            c->president = (uint8_t)c_clamp(c->president - 3, 0, 100);
            snprintf(pc->note, sizeof pc->note, "Promesse non tenue : on vous la rappelle (-3).");
        }
    }
    return 1;
}

void career_press_answer(Career *c, const PressConf *pc, int tone, char *out, int n)
{
    if (!c || !pc || tone < 0 || tone >= PRESS_TONES || pc->topic < 0 || pc->topic >= PT_COUNT) {
        if (out && n > 0) out[0] = 0;
        return;
    }
    const PressTopic *pt = &press_topics[pc->topic];
    int rep = press_repeat(c, tone);
    int fx[3];
    for (int k = 0; k < 3; k++) {
        fx[k] = pt->fx[tone][k];
        /* discours repete : les effets positifs s'usent (moitie a la 3e fois, plus rien ensuite) */
        if (fx[k] > 0 && rep >= 2) fx[k] = rep >= 3 ? 0 : fx[k] / 2;
    }
    int cnt = rep + 1 > 7 ? 7 : rep + 1;
    c->ext.pad[0] = (uint8_t)((tone + 1) | (cnt << 2));
    const char *who;
    if (c->mode == CAREER_PLAYER) {
        PlayerCareer *me = &c->pc[c->club][c->avatar % SQUAD_SIZE];
        c->coach = (uint8_t)c_clamp(c->coach + fx[0], 0, 100);
        c->popularity = (uint8_t)c_clamp(c->popularity + fx[1], 0, 100);
        me->morale = (uint8_t)c_clamp(me->morale + fx[2] * 2, 0, 100);
        if (pc->topic == PT_BENCHED && tone == 2) c->ext.transfer_wish = 1;
        snprintf(out, (size_t)n, "Coach %+d, popularité %+d, moral %+d%s", fx[0], fx[1], fx[2] * 2,
                 rep >= 2 ? " (discours répétitif)" : "");
        who = "Vous";
    } else {
        for (int k = 0; k < SQUAD_SIZE; k++)
            c->pc[c->club][k].morale = (uint8_t)c_clamp(c->pc[c->club][k].morale + fx[0], 0, 100);
        c->president = (uint8_t)c_clamp(c->president + fx[1], 0, 100);
        c->fans = (uint8_t)c_clamp(c->fans + fx[2], 0, 100);
        if (pc->topic == PT_DRAW && tone == 1) c->ext.pad[1] = 1;
        snprintf(out, (size_t)n, "Moral %+d, président %+d, supporters %+d%s", fx[0], fx[1], fx[2],
                 rep >= 2 ? " (discours répétitif)" : "");
        who = "L'entraîneur";
    }
    career_message(c, MSG_PRESS, "%s en conférence de presse : « %s »", who, pt->a[tone]);
}

/* ---------- causerie de mi-temps (10.0) ---------- */

const char *const ht_talk_names[HT_TALK_COUNT] = { "Continuez comme ça", "Réveillez-vous !", "Restez concentrés", "Lâchez-vous" };
const char *const ht_talk_desc[HT_TALK_COUNT] = {
    "Encourager : quand tout va bien.",
    "Secouer : pour réagir quand on est mené.",
    "Calmer : protéger un avantage.",
    "Libérer : prendre des risques pour marquer.",
};

int career_halftime_effect(const Career *c, int diff, int talk, const char **reaction)
{
    static const short table[3][HT_TALK_COUNT] = {
        /*            continuez reveillez concentres lachez */
        /* mene  */ {    -1,       2,        0,        1 },
        /* egal  */ {     0,       1,        0,        1 },
        /* devant*/ {     1,      -1,        2,        0 },
    };
    static const char *const re_good[3] = { "Piqués au vif, les joueurs repartent le couteau entre les dents.",
                                            "Le message passe : l'équipe veut faire la différence.",
                                            "Concentrés, les joueurs savent ce qu'ils ont à faire." };
    static const char *const re_bad = "Le discours tombe à plat, le vestiaire ne comprend pas.";
    static const char *const re_neutral = "Les joueurs écoutent sans broncher.";
    if (talk < 0 || talk >= HT_TALK_COUNT) talk = 0;
    int row = diff < 0 ? 0 : diff == 0 ? 1 : 2;
    int e = table[row][talk];
    if (diff <= -3 && talk == 1) e = 1;          /* trop d'ecart : le sursaut est plus limite */
    if (diff == 1 && talk == 2) e = 2;
    if (diff >= 3 && talk == 2) e = 1;           /* match plie : peu d'enjeu */
    if (c && c->mode == CAREER_TEAM) {
        int mor = squad_morale_avg(c);
        if (talk == 1 && mor < 35 && e > 0) e--;   /* groupe fragile : secouer le braque */
        if (talk == 0 && mor > 75 && e < 2) e++;   /* groupe en confiance : l'encouragement porte */
        /* meme registre qu'a l'avant-match : le message s'use */
        if (talk == 1 && career_talk(c) == TALK_FIRE && e > 0) e--;
    }
    if (reaction) *reaction = e >= 1 ? re_good[row] : e < 0 ? re_bad : re_neutral;
    return e;
}

const char *career_halftime_coach(float rating, int played)
{
    if (!played) return "Le coach : « Échauffe-toi, tu vas peut-être entrer. »";
    if (rating >= 7.5f) return "Le coach : « Tu es notre meilleur joueur, continue ! »";
    if (rating >= 6.5f) return "Le coach : « Bonne première période, ose davantage. »";
    if (rating >= 5.5f) return "Le coach : « Il faut te montrer plus, demande le ballon. »";
    return "Le coach : « Tu passes à côté. Simplifie ton jeu ou je te sors. »";
}
