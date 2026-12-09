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
