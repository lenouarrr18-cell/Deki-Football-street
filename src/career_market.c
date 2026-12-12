/*
 * Carrieres : transferts (marche, offres, contre-propositions, offres recues), contrats,
 * agents libres, recruteurs et centre de formation, transferts entre clubs de l'IA,
 * finances (billetterie, sponsors, primes, salaires), installations et staff, president.
 */
#include <string.h>
#include <stdio.h>
#include "career_internal.h"

/* Mercato : debut de saison (semaines 0 a 2), mi-saison (semaines 5 et 6) et intersaison. */
int career_window_open(const Career *c)
{
    if (c->phase == PHASE_SEASON_END) return 1;
    return c->phase == PHASE_SEASON && (c->week <= 2 || c->week == 5 || c->week == 6);
}

static int user_has(const Career *c, int code)
{
    if (code >= CODE_RESERVE && code < CODE_FREE) return 1;
    return c_code_club(code) == c->club;
}

int career_market_search(const Career *c, int pos, uint16_t out[], int max)
{
    int n = 0;
    for (int code = 0; code < CODE_FREE + FREE_AGENTS && n < 400; code++) {
        if (code >= CODE_RESERVE && code < CODE_FREE) continue;
        if (user_has(c, code) || c_is_avatar(c, code)) continue;
        const PlayerData *p = career_player_c(c, code);
        if (!p->name[0]) continue;
        if (pos >= 0 && p->position != pos) continue;
        int ov = player_overall(p);
        int j = n < max ? n++ : max;
        if (j == max) {
            if (player_overall(career_player_c(c, out[max - 1])) >= ov) continue;
            j = max - 1;
        }
        while (j > 0 && player_overall(career_player_c(c, out[j - 1])) < ov) { out[j] = out[j - 1]; j--; }
        out[j] = (uint16_t)code;
    }
    return n;
}

int career_asking_price(const Career *c, int code)
{
    if (code >= CODE_FREE) return 0;
    int v = career_player_value(c, code);
    int slot = c_code_slot(code), club = c_code_club(code);
    float k = 1.1f;
    if (slot >= 0 && slot < STARTERS) k += 0.25f;
    if (club >= 0 && c->cs[club].division > c_user_division(c)) k += 0.15f;
    return (int)((float)v * k) / 10 * 10;
}

static void move_player(Career *c, int code_in, int out_slot, int new_contract)
{
    int user_code = career_squad_code(c, out_slot);
    PlayerData *dst = career_player(c, user_code);
    PlayerCareer *dpc = career_pcareer(c, user_code);
    PlayerData *src = career_player(c, code_in);
    PlayerCareer *spc = career_pcareer(c, code_in);
    PlayerData leaving = *dst;
    PlayerCareer leaving_pc = *dpc;
    int number = dst->number;
    *dst = *src;
    *dpc = *spc;
    if (number) dst->number = (uint8_t)number;
    dpc->contract = (uint8_t)new_contract;
    dpc->wage = (uint16_t)career_wage_for(dst, c_user_division(c));
    dpc->morale = 75;
    /* le joueur cede rejoint le club vendeur (ou les agents libres) */
    int src_number = src->number;
    *src = leaving;
    *spc = leaving_pc;
    if (src_number && code_in < CODE_RESERVE) src->number = (uint8_t)src_number;
    if (!src->name[0] && code_in < CODE_RESERVE) {
        int club = c_code_club(code_in);
        c_make_youth(src, &c->seed, c->cs[club].division, POS_MID, 20, 0);
        c_init_player(c, src, spc, c->cs[club].division, &c->seed);
    }
    spc->contract = 2;
    if (code_in < CODE_RESERVE) spc->wage = (uint16_t)career_wage_for(src, c->cs[c_code_club(code_in)].division);
    c->cohesion = (uint8_t)c_clamp(c->cohesion - 8, 0, 100);
}

DealResult career_make_offer(Career *c, int code, int32_t fee, int out_slot)
{
    if (c->mode != CAREER_TEAM) return DEAL_INVALID;
    if (code < 0 || code >= CODE_FREE + FREE_AGENTS || user_has(c, code)) return DEAL_INVALID;
    if (out_slot < 0 || out_slot >= SQUAD_SIZE + RESERVE_SIZE) return DEAL_INVALID;
    if (!career_window_open(c)) return DEAL_CLOSED;
    if (fee < 0) fee = 0;
    if (c->money < fee) return DEAL_NO_MONEY;
    const PlayerData *p = career_player_c(c, code);
    int ov = player_overall(p);
    int ud = c_user_division(c);
    int pd = code < CODE_RESERVE ? c->cs[c_code_club(code)].division : ud;
    /* le joueur : ne descend pas de deux niveaux ; hesite a descendre d'un niveau */
    int club_ov = career_club_overall(c, c->club);
    if (ud < pd - 1) return DEAL_REFUSED_PLAYER;
    if (ud < pd && ov > club_ov + 6 && c_frand(&c->seed) < 0.6f) return DEAL_REFUSED_PLAYER;
    if (code >= CODE_FREE) {
        move_player(c, code, out_slot, 2);
        career_message(c, MSG_TRANSFER, "%s signe libre au club.", career_player_c(c, career_squad_code(c, out_slot))->name);
        return DEAL_ACCEPTED;
    }
    int ask = career_asking_price(c, code);
    if (c->counter_code == code + 1 && fee >= c->counter_fee) ask = c->counter_fee;
    if (fee >= ask) {
        int club = c_code_club(code);
        c->money -= fee;
        c->ledger_out[1] += fee;
        c->cs[club].budget += fee;
        move_player(c, code, out_slot, 3);
        c->counter_code = 0;
        career_message(c, MSG_TRANSFER, "Transfert : %s arrive du %s pour %ld F.",
                       career_player_c(c, career_squad_code(c, out_slot))->name, c->clubs[club].name, (long)fee);
        return DEAL_ACCEPTED;
    }
    if (fee * 10 >= ask * 8) {
        c->counter_code = (uint16_t)(code + 1);
        c->counter_fee = ask;
        return DEAL_COUNTER;
    }
    return DEAL_REFUSED_CLUB;
}

/* ---------- offres recues, contrats ---------- */

static void add_offer(Career *c, int kind, int club, int years, int arg, int32_t wage, int32_t fee)
{
    if (c->offer_count >= MAX_OFFERS) return;
    Offer *o = &c->offers[c->offer_count++];
    o->kind = (uint8_t)kind; o->club = (uint8_t)club; o->years = (uint8_t)years; o->arg = (uint8_t)arg;
    o->wage = wage; o->fee = fee;
}

static void remove_offer(Career *c, int i)
{
    if (i < 0 || i >= c->offer_count) return;
    memmove(&c->offers[i], &c->offers[i + 1], sizeof c->offers[0] * (size_t)(c->offer_count - 1 - i));
    c->offer_count--;
}

/* Carriere joueur : l'avatar rejoint le club world a la place d'un joueur du meme poste. */
static void avatar_join(Career *c, int world, int status_promised, int32_t wage, int years, int loan)
{
    int from = c->club;
    PlayerData av = c->clubs[from].squad[c->avatar];
    PlayerCareer apc = c->pc[from][c->avatar];
    int slot = av.position == POS_GK ? 0 : -1;
    for (int k = 1; k < STARTERS && slot < 0; k++) if (c->clubs[world].squad[k].position == av.position) slot = k;
    if (slot < 0) slot = STARTERS - 1;
    c->clubs[from].squad[c->avatar] = c->clubs[world].squad[slot];
    c->pc[from][c->avatar] = c->pc[world][slot];
    c->clubs[world].squad[slot] = av;
    c->pc[world][slot] = apc;
    c->pc[world][slot].contract = (uint8_t)years;
    c->pc[world][slot].wage = (uint16_t)c_clamp(wage, 0, 65000);
    c->wage = wage;
    c->club = (uint8_t)world;
    c->avatar = (uint8_t)slot;
    static const uint8_t coach_for[STATUS_COUNT] = { 15, 38, 62, 80, 92 };
    c->coach = coach_for[c_clamp(status_promised, 0, STATUS_COUNT - 1)];
    c->status = (uint8_t)career_status_of(c->coach);
    c->seasons_at_club = 0;
    c->loan_from = loan ? (uint8_t)(from + 1) : 0;
    career_rival_reset(c);
    c->captain = 0;
}

int career_accept_offer(Career *c, int i)
{
    if (i < 0 || i >= c->offer_count) return 0;
    Offer o = c->offers[i];
    switch (o.kind) {
    case OFFER_TRANSFER:
    case OFFER_LOAN:
        avatar_join(c, o.club, o.arg, o.wage, o.years, o.kind == OFFER_LOAN);
        career_message(c, MSG_AGENT, "%s au %s (%s promis).", o.kind == OFFER_LOAN ? "Prêt" : "Signature",
                       c->clubs[o.club].name, status_names[o.arg % STATUS_COUNT]);
        c->offer_count = 0;
        return 1;
    case OFFER_EXTENSION: {
        PlayerCareer *pc = &c->pc[c->club][c->avatar];
        pc->contract = o.years;
        pc->wage = (uint16_t)c_clamp(o.wage, 0, 65000);
        c->wage = o.wage;
        pc->morale = (uint8_t)c_clamp(pc->morale + 10, 0, 100);
        career_message(c, MSG_AGENT, "Prolongation signée : %d saisons, %ld F par semaine.", o.years, (long)o.wage);
        remove_offer(c, i);
        return 1;
    }
    case OFFER_BID: {
        int slot = o.arg;
        if (slot >= SQUAD_SIZE) { remove_offer(c, i); return 0; }
        int buyer = o.club;
        /* le club acheteur cede son joueur le plus faible au meme poste en echange */
        const PlayerData *sold = &c->clubs[c->club].squad[slot];
        int ex = -1, worst = 999;
        for (int k = 0; k < SQUAD_SIZE; k++) {
            const PlayerData *q = &c->clubs[buyer].squad[k];
            int ov = player_overall(q);
            if (q->position == sold->position && ov < worst) { worst = ov; ex = k; }
        }
        if (ex < 0) ex = SQUAD_SIZE - 1;
        char name[NAME_LEN];
        snprintf(name, sizeof name, "%s", sold->name);
        move_player(c, buyer * SQUAD_SIZE + ex, slot, 2);
        c->money += o.fee;
        c->ledger_in[3] += o.fee;
        c->cs[buyer].budget -= o.fee;
        c->fans = (uint8_t)c_clamp(c->fans - (o.fee > 4000 ? 6 : 2), 0, 100);
        career_message(c, MSG_TRANSFER, "%s vendu au %s pour %ld F.", name, c->clubs[buyer].name, (long)o.fee);
        remove_offer(c, i);
        return 1;
    }
    case OFFER_JOB: {
        c->club = o.club;
        c->phase = PHASE_SEASON_END;
        c->president = 55;
        c->cohesion = 50;
        c->captain = 0;
        memset(c->takers, 0, sizeof c->takers);
        c->money = 1500 + 800 * c->cs[o.club].division;
        for (int k = 0; k < SQUAD_SIZE; k++) if (c->pc[o.club][k].contract < 1) c->pc[o.club][k].contract = 1;
        career_message(c, MSG_BOARD, "Nouveau défi : vous prenez les rênes du %s.", c->clubs[o.club].name);
        c->offer_count = 0;
        c->seasons_at_club = 0;
        return 1;
    }
    default:
        break;
    }
    return 0;
}

void career_decline_offer(Career *c, int i)
{
    if (i < 0 || i >= c->offer_count) return;
    if (c->offers[i].kind == OFFER_JOB && c->offer_count == 1) return;   /* il faut un club */
    if (c->offers[i].kind == OFFER_BID) {
        int slot = c->offers[i].arg;
        if (slot < SQUAD_SIZE) {
            PlayerCareer *pc = &c->pc[c->club][slot];
            pc->morale = (uint8_t)c_clamp(pc->morale - 8, 0, 100);
        }
    }
    remove_offer(c, i);
}

int career_extension_cost(const Career *c, int slot)
{
    const PlayerData *p = career_player_c(c, career_squad_code(c, slot));
    return career_wage_for(p, c_user_division(c)) * 6;
}

int career_extend_contract(Career *c, int slot)
{
    if (c->mode != CAREER_TEAM || slot < 0 || slot >= SQUAD_SIZE + RESERVE_SIZE) return 0;
    int code = career_squad_code(c, slot);
    PlayerData *p = career_player(c, code);
    PlayerCareer *pc = career_pcareer(c, code);
    if (!p->name[0] || pc->contract >= 3) return 0;
    int cost = career_extension_cost(c, slot);
    if (c->money < cost) return 0;
    if (pc->morale < 25) return -1;   /* refuse : moral trop bas */
    if (slot < SQUAD_SIZE && career_transfer_requested(c, slot)) return -1;   /* veut partir (9.0) */
    c->money -= cost;
    c->ledger_out[2] += cost;
    pc->contract = 3;
    pc->wage = (uint16_t)(career_wage_for(p, c_user_division(c)) * 11 / 10);
    pc->morale = (uint8_t)c_clamp(pc->morale + 10, 0, 100);
    return 1;
}

int career_release(Career *c, int slot)
{
    if (slot < SQUAD_SIZE || slot >= SQUAD_SIZE + RESERVE_SIZE) return 0;
    int k = slot - SQUAD_SIZE;
    if (!c->reserve[k].name[0]) return 0;
    int f = c_irand(&c->seed, 0, FREE_AGENTS - 1);
    c->free_agents[f] = c->reserve[k];
    c->free_pc[f] = c->reserve_pc[k];
    memset(&c->reserve[k], 0, sizeof c->reserve[k]);
    memset(&c->reserve_pc[k], 0, sizeof c->reserve_pc[k]);
    return 1;
}

/* ---------- club : installations, staff ---------- */

int career_facility_cost(const Career *c, int f)
{
    int lv = c->facilities[f % FAC_COUNT];
    return lv >= 3 ? 0 : 1800 * (lv + 1) * (lv + 1);
}

int career_upgrade_facility(Career *c, int f)
{
    if (f < 0 || f >= FAC_COUNT || c->facilities[f] >= 3) return 0;
    int cost = career_facility_cost(c, f);
    if (c->money < cost) return 0;
    c->money -= cost;
    c->ledger_out[2] += cost;
    c->facilities[f]++;
    if (f == FAC_PITCH) c->fans = (uint8_t)c_clamp(c->fans + 5, 0, 100);
    return 1;
}

int career_staff_cost(const Career *c, int s)
{
    int lv = c->staff[s % STAFF_COUNT];
    return lv >= 3 ? 0 : 600 * (lv + 1);
}

int career_upgrade_staff(Career *c, int s)
{
    if (s < 0 || s >= STAFF_COUNT || c->staff[s] >= 3) return 0;
    int cost = career_staff_cost(c, s);
    if (c->money < cost) return 0;
    c->money -= cost;
    c->ledger_out[2] += cost;
    c->staff[s]++;
    return 1;
}

int career_weekly_wages(const Career *c)
{
    if (c->mode != CAREER_TEAM) return 0;
    int sum = 0;
    for (int slot = 0; slot < SQUAD_SIZE + RESERVE_SIZE; slot++) {
        int code = career_squad_code(c, slot);
        if (career_player_c(c, code)->name[0]) sum += career_pcareer_c(c, code)->wage;
    }
    for (int s = 0; s < STAFF_COUNT; s++) sum += c->staff[s] * 25;
    return sum;
}

/* ---------- recruteur, centre de formation ---------- */

void career_send_scout(Career *c, int region)
{
    c->scout_region = (uint8_t)(region % 5);
    c->scout_weeks = (uint8_t)(c->staff[STAFF_SCOUT] >= 2 ? 1 : 2);
    c->prospect_count = 0;
}

int career_prospect_price(const PlayerData *p)
{
    int v = player_overall(p) * 12 + (career_potential(p) - player_overall(p)) * 15;
    return v / 10 * 10;
}

void career_potential_range(const Career *c, const PlayerData *p, int *lo, int *hi)
{
    int pot = career_potential(p);
    int spread = 12 - 3 * c->staff[STAFF_SCOUT];
    /* estimation deterministe (la meme a chaque affichage) */
    int bias = (int)((p->name[0] + p->name[3] + p->age) % (unsigned)(spread + 1)) - spread / 2;
    *lo = c_clamp(pot - spread / 2 + bias / 2, 30, 99);
    *hi = c_clamp(pot + spread / 2 + bias / 2, *lo, 99);
}

static int sign_into_reserve(Career *c, const PlayerData *p, int slot)
{
    if (slot < SQUAD_SIZE || slot >= SQUAD_SIZE + RESERVE_SIZE) return 0;
    int k = slot - SQUAD_SIZE;
    if (c->reserve[k].name[0]) career_release(c, slot);
    c->reserve[k] = *p;
    c_init_player(c, &c->reserve[k], &c->reserve_pc[k], c_user_division(c), &c->seed);
    c->reserve_pc[k].contract = 3;
    c->reserve[k].number = (uint8_t)(13 + k);
    return 1;
}

int career_sign_prospect(Career *c, int i, int slot)
{
    if (i < 0 || i >= c->prospect_count) return 0;
    int price = career_prospect_price(&c->prospects[i]);
    if (c->money < price) return 0;
    if (!sign_into_reserve(c, &c->prospects[i], slot)) return 0;
    c->money -= price;
    c->ledger_out[1] += price;
    career_message(c, MSG_TRANSFER, "La pépite %s rejoint la réserve.", c->prospects[i].name);
    memmove(&c->prospects[i], &c->prospects[i + 1], sizeof c->prospects[0] * (size_t)(c->prospect_count - 1 - i));
    c->prospect_count--;
    return 1;
}

int career_sign_youth(Career *c, int i, int slot)
{
    if (i < 0 || i >= c->youth_count) return 0;
    if (!sign_into_reserve(c, &c->youth[i], slot)) return 0;
    career_message(c, MSG_INFO, "%s, formé au club, signe son premier contrat.", c->youth[i].name);
    memmove(&c->youth[i], &c->youth[i + 1], sizeof c->youth[0] * (size_t)(c->youth_count - 1 - i));
    c->youth_count--;
    return 1;
}

/* ---------- semaine et saison ---------- */

void career_market_week(Career *c)
{
    /* recruteur */
    int report = 0;
    if (c->scout_weeks > 0) { c->scout_weeks--; report = c->scout_weeks == 0; }
    if (report) {
        int d = c_user_division(c);
        c->prospect_count = PROSPECTS;
        for (int i = 0; i < PROSPECTS; i++) {
            c_make_youth(&c->prospects[i], &c->seed, d, 1 + c_irand(&c->seed, 0, 2), 30 + i, 1 + c->staff[STAFF_SCOUT]);
            if (c_frand(&c->seed) < 0.15f) c->prospects[i].pad = (uint8_t)c_clamp(c->prospects[i].pad + 8, 0, 95);
        }
        career_message(c, MSG_INFO, "Rapport du recruteur (%s) : %d jeunes prometteurs repérés.",
                       region_names[c->scout_region % 5], PROSPECTS);
    }
    /* offres recues pour les meilleurs joueurs (carriere equipe, mercato ouvert) */
    if (c->mode == CAREER_TEAM && career_window_open(c) && c_frand(&c->seed) < 0.22f && c->offer_count < MAX_OFFERS) {
        int best = -1, bv = -1;
        for (int k = 0; k < SQUAD_SIZE; k++) {
            int ov = player_overall(&c->clubs[c->club].squad[k]) + c_irand(&c->seed, 0, 6);
            if (ov > bv) { bv = ov; best = k; }
        }
        int ud = c_user_division(c);
        int buyer = -1;
        for (int t = 0; t < 12 && buyer < 0; t++) {
            int w = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
            if (w != c->club && c->cs[w].division >= ud && c->cs[w].division <= ud + 1) buyer = w;
        }
        if (best >= 0 && buyer >= 0) {
            int code = c->club * SQUAD_SIZE + best;
            int fee = career_player_value(c, code) * (12 + c_irand(&c->seed, 0, 5)) / 10 / 10 * 10;
            for (int i = 0; i < c->offer_count; i++) if (c->offers[i].kind == OFFER_BID && c->offers[i].arg == best) fee = 0;
            if (fee > 0) {
                add_offer(c, OFFER_BID, buyer, 0, best, 0, fee);
                career_message(c, MSG_OFFER, "Le %s propose %d F pour %s.", c->clubs[buyer].name, fee,
                               c->clubs[c->club].squad[best].name);
            }
        }
    }
}

/* Transferts entre clubs de l'IA : les meilleurs joueurs montent vers les divisions superieures. */
static void ai_transfers(Career *c)
{
    for (int t = 0; t < 14; t++) {
        int buyer = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
        int bd = c->cs[buyer].division;
        if (buyer == c->club || bd == 0) continue;
        int slot = c_irand(&c->seed, 1, STARTERS - 1);
        const PlayerData *weak = &c->clubs[buyer].squad[slot];
        int wov = player_overall(weak);
        int best = -1, bov = wov + 3;
        for (int w = 0; w < WORLD_CLUBS; w++) {
            if (w == c->club || c->cs[w].division != bd - 1) continue;
            for (int k = 0; k < SQUAD_SIZE; k++) {
                const PlayerData *p = &c->clubs[w].squad[k];
                int ov = player_overall(p);
                if (p->position == weak->position && ov > bov && p->age <= 30) { bov = ov; best = w * SQUAD_SIZE + k; }
            }
        }
        if (best < 0) continue;
        int fee = career_player_value(c, best);
        if (c->cs[buyer].budget < fee) continue;
        int seller = best / SQUAD_SIZE, sk = best % SQUAD_SIZE;
        PlayerData tp = c->clubs[buyer].squad[slot];
        PlayerCareer tc = c->pc[buyer][slot];
        int n_buyer = tp.number, n_seller = c->clubs[seller].squad[sk].number;
        c->clubs[buyer].squad[slot] = c->clubs[seller].squad[sk];
        c->pc[buyer][slot] = c->pc[seller][sk];
        c->clubs[buyer].squad[slot].number = (uint8_t)n_buyer;
        c->clubs[seller].squad[sk] = tp;
        c->pc[seller][sk] = tc;
        c->clubs[seller].squad[sk].number = (uint8_t)n_seller;
        c->pc[buyer][slot].contract = 3;
        c->pc[buyer][slot].wage = (uint16_t)career_wage_for(&c->clubs[buyer].squad[slot], bd);
        c->cs[buyer].budget -= fee;
        c->cs[seller].budget += fee;
        if (bd >= c_user_division(c) || bd >= 3)
            career_message(c, MSG_PRESS, "Mercato : %s quitte le %s pour le %s (%d F).",
                           c->clubs[buyer].squad[slot].name, c->clubs[seller].name, c->clubs[buyer].name, fee);
    }
}

void career_market_new_season(Career *c)
{
    ai_transfers(c);
    for (int w = 0; w < WORLD_CLUBS; w++) {
        ClubState *s = &c->cs[w];
        s->budget += 1500 * (s->division + 1);
        if (s->budget > 60000) s->budget = 60000;
        int rep = s->division * 20 + (9 - s->last_pos) * 2;
        s->reputation = (uint8_t)c_clamp((s->reputation * 2 + rep) / 3, 0, 100);
    }
    /* agents libres : la moitie de la liste est renouvelee */
    for (int k = 0; k < FREE_AGENTS; k += 2) {
        Rng r = { c->seed ^ (uint32_t)(k * 2654435761u) };
        player_generate(&c->free_agents[k], &r, c_irand(&c->seed, 0, 3), (Position)c_irand(&c->seed, 0, 3), 20 + k);
        c->seed ^= r.s;
        c->free_agents[k].age = (uint8_t)c_irand(&c->seed, 23, 33);
        c_init_player(c, &c->free_agents[k], &c->free_pc[k], 1, &c->seed);
    }
    /* centre de formation du club du joueur */
    if (c->mode == CAREER_TEAM) {
        c->youth_count = YOUTH_INTAKE;
        for (int i = 0; i < YOUTH_INTAKE; i++)
            c_make_youth(&c->youth[i], &c->seed, c_user_division(c), 1 + c_irand(&c->seed, 0, 2), 40 + i,
                         c->facilities[FAC_ACADEMY]);
        career_message(c, MSG_INFO, "Centre de formation : %d jeunes sont prêts à signer (Recrutement).", YOUTH_INTAKE);
    }
}

void career_finance_week(Career *c, int home_match)
{
    int d = c_user_division(c);
    if (c->mode == CAREER_PLAYER) {
        c->money += c->wage;
        return;
    }
    int wages = career_weekly_wages(c);
    c->money -= wages;
    c->ledger_out[0] += wages;
    if (home_match) {
        int gate = (int)((float)(140 + 130 * d * d + 120 * d) * (1.0f + 0.35f * (float)c->facilities[FAC_STANDS])
                         * (0.55f + (float)c->fans / 110.0f));
        c->money += gate;
        c->ledger_in[0] += gate;
    }
}

void career_finance_season(Career *c, int league_pos, int cup_result)
{
    int d = c_user_division(c);
    if (cup_result < 0) {
        /* debut de saison : sponsors */
        if (c->mode == CAREER_TEAM) {
            int sp = (int)(900.0f * (float)(d + 1) * (1.0f + (float)c->cs[c->club].reputation / 150.0f));
            c->money += sp;
            c->ledger_in[1] += sp;
        } else if (c->popularity >= 30) {
            int sp = 150 * (c->popularity / 15) * (d + 1);
            c->money += sp;
            career_message(c, MSG_AGENT, "Contrat de sponsor personnel : %d F cette saison.", sp);
        }
        return;
    }
    if (c->mode != CAREER_TEAM) return;
    int prize = 0;
    if (league_pos == 1) prize += 2200 * (d + 1);
    else if (league_pos == 2) prize += 1300 * (d + 1);
    else if (league_pos <= 4) prize += 500 * (d + 1);
    if (cup_result == 3) prize += 1300 * (d + 1);
    else if (cup_result == 2) prize += 500 * (d + 1);
    c->money += prize;
    c->ledger_in[2] += prize;
}

/* ---------- president ---------- */

void c_president_objective(Career *c)
{
    int clubs[DIV_CLUBS];
    c_div_clubs(c, c_user_division(c), clubs);
    int mine = career_club_overall(c, c->club), rank = 1;
    for (int i = 0; i < DIV_CLUBS; i++) if (clubs[i] != c->club && career_club_overall(c, clubs[i]) > mine) rank++;
    c->objective = (uint8_t)(rank <= 2 ? 1 : rank <= 4 ? 2 : rank <= 6 ? 4 : 6);
}

const char *career_objective(const Career *c)
{
    static char buf[64];
    if (c->mode == CAREER_PLAYER) {
        snprintf(buf, sizeof buf, "%s : gagner la confiance du coach", status_names[c->status % STATUS_COUNT]);
        return buf;
    }
    int top = c_user_division(c) == DIVISIONS - 1;
    switch (c->objective) {
    case 1:  return top ? "Être champion d'Afrique" : "Être champion";
    case 2:  return top ? "Finir dans les 2 premiers" : "Monter (2 premiers)";
    case 4:  return "Finir dans la première moitié";
    default: return c_user_division(c) == 0 ? "Finir dans les 6 premiers" : "Se maintenir";
    }
}

void c_job_offers(Career *c)
{
    c->offer_count = 0;
    int d = c_user_division(c);
    for (int t = 0; t < 40 && c->offer_count < 3; t++) {
        int w = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
        int wd = c->cs[w].division;
        if (w == c->club || wd > d || wd < d - 1) continue;
        int dup = 0;
        for (int i = 0; i < c->offer_count; i++) dup |= c->offers[i].club == w;
        if (!dup) add_offer(c, OFFER_JOB, w, 2, 0, 0, 0);
    }
    if (c->offer_count == 0) add_offer(c, OFFER_JOB, c->club == 0 ? 1 : 0, 2, 0, 0, 0);
}

/* ---------- carriere joueur : offres de fin de saison ---------- */

void c_player_offers(Career *c)
{
    c->offer_count = 0;
    const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
    int ov = player_overall(av);
    const PlayerCareer *apc = &c->pc[c->club][c->avatar];
    float avg = career_avg_rating(apc);
    int d = c_user_division(c);
    if (c->loan_from) return;   /* fin de pret : retour automatique */
    /* prolongation proposee par le club actuel */
    if (c->coach >= 30) {
        int wage = career_wage_for(av, d) * (10 + c->status * 2) / 10;
        if (wage < c->wage) wage = c->wage + 5;
        add_offer(c, OFFER_EXTENSION, c->club, 3, c->status, wage, 0);
    }
    /* clubs interesses selon la note et la saison */
    int target = c_clamp((ov - 44) / 8, 0, DIVISIONS - 1);
    if (avg >= 7.2f) target++;
    if (avg > 0.0f && avg < 6.0f) target--;
    target = c_clamp(target, 0, DIVISIONS - 1);
    for (int t = 0; t < 60 && c->offer_count < 3; t++) {
        int w = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
        int wd = c->cs[w].division;
        if (w == c->club || wd < target - 1 || wd > target) continue;
        if (wd < d - 1) continue;
        int dup = 0;
        for (int i = 0; i < c->offer_count; i++) dup |= c->offers[i].club == w;
        if (dup) continue;
        /* statut promis : plus eleve dans un club plus faible */
        int club_ov = career_club_overall(c, w);
        int st = ov >= club_ov + 6 ? STATUS_KEY : ov >= club_ov - 2 ? STATUS_STARTER : STATUS_ROTATION;
        int wage = career_wage_for(av, wd) * (10 + st * 2) / 10;
        add_offer(c, OFFER_TRANSFER, w, c_irand(&c->seed, 2, 4), st, wage, 0);
    }
    /* peu de temps de jeu : pret propose dans une division inferieure */
    if (c->status <= STATUS_ROTATION && d > 0 && c->offer_count < MAX_OFFERS) {
        for (int t = 0; t < 30; t++) {
            int w = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
            if (c->cs[w].division == d - 1) {
                add_offer(c, OFFER_LOAN, w, 1, STATUS_KEY, c->wage, 0);
                break;
            }
        }
    }
    if (c->offer_count > 1 || (c->offer_count == 1 && c->offers[0].kind != OFFER_EXTENSION))
        career_message(c, MSG_AGENT, "Votre agent : %d proposition%s de contrat sur la table (Offres).",
                       c->offer_count, c->offer_count > 1 ? "s" : "");
}

void c_national_selection(Career *c)
{
    const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
    float avg = career_avg_rating(&c->pc[c->club][c->avatar]);
    int ov = player_overall(av);
    c->national = (ov >= 68 && avg >= 6.4f) || (ov >= 74) || (c->caps > 0 && ov >= 66 && avg >= 6.8f);
    if (c->national) {
        c->popularity = (uint8_t)c_clamp(c->popularity + 3, 0, 100);
        career_message(c, MSG_AWARD, c->season % 2 == 1 ? "Convoqué avec la %s pour la coupe des nations !"
                                                        : "Convoqué avec la %s pour un match amical.", nation_names[0]);
    }
}
