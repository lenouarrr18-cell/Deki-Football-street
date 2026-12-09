/*
 * Carriere equipe (§3.2) : effectif (12 places, capitaine, contrats, entrainement individuel),
 * tactique (dispositif, mentalite, style, tireurs), transferts (recherche, offres,
 * contre-propositions), offres recues et contrats, club (finances, installations, staff),
 * recrutement (recruteur, centre de formation), entrainement collectif.
 * L'ecran des offres sert aussi a la carriere joueur (transferts, prolongations, prets).
 */
#include <stdio.h>
#include <string.h>
#include "ui_career_internal.h"

#define ALL_SLOTS (SQUAD_SIZE + RESERVE_SIZE)

static int confirm_slot = -1, confirm_what = 0;

static const PlayerData *slot_player(int slot) { return career_player_c(&career, career_squad_code(&career, slot)); }
static const PlayerCareer *slot_pc(int slot) { return career_pcareer_c(&career, career_squad_code(&career, slot)); }

/* Liste des 12 places du club (effectif puis reserve). */
static void draw_slots(int x, int y, int count, int sel, int marked)
{
    for (int i = 0; i < count; i++) {
        const PlayerData *p = slot_player(i);
        const PlayerCareer *pc = slot_pc(i);
        int yy = y + i * 14 + (i >= STARTERS ? 8 : 0) + (i >= SQUAD_SIZE ? 8 : 0);
        if (i == STARTERS) render_text(x, yy - 10, 1, DIM, "Remplaçants");
        if (i == SQUAD_SIZE) render_text(x, yy - 10, 1, DIM, "Réserve");
        if (i == sel) draw_select(x - 4, yy - 3, 226, 13);
        if (i == marked) render_rect(x - 4, yy - 3, 3, 13, GOOD);
        if (!p->name[0]) { render_text(x, yy, 1, DIM, "  -- place libre --"); continue; }
        int unavailable = pc->injury || pc->suspension;
        int avatar = cplayer_mode() && i == career.avatar;
        unsigned col = avatar ? ACCENT : unavailable ? BAD : i == sel ? WHITE : GREY;
        textr(x + 14, yy, col, "%d", p->number);
        textf(x + 20, yy, col, "%.15s", p->name);
        textf(x + 128, yy, GREY, "%.3s", position_names[p->position]);
        textr(x + 180, yy, col, "%d", player_overall(p));
        if (!cplayer_mode() && i == career.captain) render_text(x + 196, yy, 1, ACCENT, "C");
        if (pc->injury) render_text(x + 206, yy, 1, BAD, "+");
        else if (pc->contract == 0) render_text(x + 206, yy, 1, ACCENT, "!");
    }
}

/* ---------- effectif ---------- */

void squad_update(const InputState *in)
{
    int count = cplayer_mode() ? SQUAD_SIZE : ALL_SLOTS;
    int prev = cursor;
    if (in->up || in->down) menu_move(in, count);
    if (cursor != prev) confirm_slot = -1;
    if (in->back) {
        if (sub_cursor >= 0) { sub_cursor = -1; return; }
        back_to_hub();
        return;
    }
    if (cplayer_mode()) return;
    const PlayerData *p = slot_player(cursor);
    PlayerCareer *pc = career_pcareer(&career, career_squad_code(&career, cursor));
    if (in->left || in->right) {
        if (!p->name[0]) return;
        int f = pc->focus + (in->right ? 1 : -1);
        pc->focus = (uint8_t)wrap(f, ATTR_COUNT + 1);
        sfx(SFX_MENU_MOVE);
    }
    if (in->confirm) {
        if (sub_cursor < 0) sub_cursor = cursor;
        else {
            if (sub_cursor != cursor && !career_swap_slots(&career, sub_cursor, cursor)) toast("Échange impossible");
            sub_cursor = -1;
        }
        sfx(SFX_MENU_OK);
    }
    if (in->triangle && cursor < SQUAD_SIZE) {
        career.captain = (uint8_t)cursor;
        ctoast("%s est le nouveau capitaine", p->name);
        sfx(SFX_MENU_OK);
    }
    if (in->square && p->name[0]) {
        if (pc->contract >= 3) { toast("Contrat déjà au maximum (3 ans)"); return; }
        int cost = career_extension_cost(&career, cursor);
        if (confirm_slot != cursor || confirm_what != 1) {
            confirm_slot = cursor; confirm_what = 1;
            ctoast("Carré encore : prolonger 3 ans pour %d F", cost);
            return;
        }
        confirm_slot = -1;
        int r = career_extend_contract(&career, cursor);
        if (r > 0) { ctoast("%s prolonge de 3 ans", p->name); csave(); }
        else if (r < 0) toast(career_transfer_requested(&career, cursor) ? "Le joueur refuse : il veut partir" : "Le joueur refuse : moral trop bas");
        else toast("Budget insuffisant");
    }
    if (in->start && cursor >= SQUAD_SIZE && p->name[0]) {
        if (confirm_slot != cursor || confirm_what != 2) {
            confirm_slot = cursor; confirm_what = 2;
            toast("Start encore : libérer ce réserviste");
            return;
        }
        confirm_slot = -1;
        if (career_release(&career, cursor)) { toast("Joueur libéré"); csave(); }
    }
}

void squad_draw(void)
{
    char buf[64];
    int count = cplayer_mode() ? SQUAD_SIZE : ALL_SLOTS;
    draw_panel(8, 8, 464, 252);
    render_text(20, 14, 2, ACCENT, cplayer_mode() ? uclub()->name : TR(S_SQUAD));
    render_text(20, 34, 1, DIM, "Titulaires");
    draw_slots(20, 48, count, cursor, sub_cursor);
    const PlayerData *p = slot_player(cursor);
    if (p->name[0]) {
        const PlayerCareer *pc = slot_pc(cursor);
        draw_player_card(p, pc, 250, 14, 0);
        if (!cplayer_mode()) {
            snprintf(buf, sizeof buf, "Salaire %d F/sem   Valeur %d F", pc->wage,
                     career_player_value(&career, career_squad_code(&career, cursor)));
            render_text(250, 198, 1, GREY, buf);
            snprintf(buf, sizeof buf, "< Entraînement perso : %s >", pc->focus ? attr_names[(pc->focus - 1) % ATTR_COUNT] : "aucun");
            render_text(250, 211, 1, pc->focus ? GOOD : DIM, buf);
            if (cursor < SQUAD_SIZE) {
                /* vestiaire (9.0) : humeur liee au temps de jeu */
                static const unsigned int mood_col[4] = { GOOD, GREY, ACCENT, BAD };
                int md = career_player_mood(&career, cursor);
                snprintf(buf, sizeof buf, "Humeur : %s%s", mood_names[md],
                         career_transfer_requested(&career, cursor) ? " (transfert demandé)" : "");
                render_text(250, 224, 1, mood_col[md], buf);
            }
        }
    }
    if (cplayer_mode()) draw_help("Haut/Bas : joueur   Rond : retour");
    else draw_help("X : échanger  G/D : perso  Tri : capitaine  Carré : prolonger  Start : libérer");
}

/* ---------- tactique ---------- */

enum { T_FORMATION, T_MENTALITY, T_STYLE, T_PEN, T_FK, T_CORNER, T_CAPTAIN, T_COUNT };

void tactics_update(const InputState *in)
{
    menu_move(in, T_COUNT);
    if (in->back || in->confirm) { back_to_hub(); return; }
    int d = in->right ? 1 : in->left ? -1 : 0;
    if (!d) return;
    sfx(SFX_MENU_MOVE);
    ClubData *c = &career.clubs[career.club];
    switch (cursor) {
    case T_FORMATION: career.formation = (uint8_t)wrap(career.formation + d, FORMATION_COUNT); break;
    case T_MENTALITY: career.mentality = (uint8_t)clampi(career.mentality + d, 0, 2); break;
    case T_STYLE:     c->style = (uint8_t)wrap(c->style + d, STYLE_COUNT); break;
    case T_PEN: case T_FK: case T_CORNER: {
        int t = cursor - T_PEN;
        career.takers[t] = (uint8_t)wrap(career.takers[t] + d, SQUAD_SIZE + 1);
        break;
    }
    case T_CAPTAIN:   career.captain = (uint8_t)wrap(career.captain + d, SQUAD_SIZE); break;
    }
}

void tactics_draw(void)
{
    /* dispositifs a 4 joueurs de champ (x vers le but adverse, z lateral), comme dans le moteur */
    static const float shape[FORMATION_COUNT][4][2] = {
        { { -0.55f, -0.40f }, { -0.55f, 0.40f }, { -0.15f, -0.30f }, { -0.08f, 0.20f } },
        { { -0.60f, 0.0f }, { -0.30f, -0.45f }, { -0.30f, 0.45f }, { -0.08f, 0.0f } },
        { { -0.55f, -0.40f }, { -0.55f, 0.40f }, { -0.28f, 0.0f }, { -0.08f, 0.0f } },
        { { -0.55f, 0.0f }, { -0.30f, 0.0f }, { -0.10f, -0.32f }, { -0.10f, 0.32f } },
    };
    char buf[64];
    const ClubData *c = uclub();
    draw_window(8, 8, 464, 252, "Tactique");
    const char *labels[T_COUNT] = { "Dispositif", "Mentalité", "Style", "Penalty", "Coup franc", "Corner", "Capitaine" };
    for (int i = 0; i < T_COUNT; i++) {
        int y = 40 + i * 20, sel = i == cursor;
        const char *v = "";
        switch (i) {
        case T_FORMATION: v = formation_names[career.formation % FORMATION_COUNT]; break;
        case T_MENTALITY: v = mentality_names[career.mentality % 3]; break;
        case T_STYLE:     v = style_names[c->style % STYLE_COUNT]; break;
        case T_PEN: case T_FK: case T_CORNER: {
            int t = career.takers[i - T_PEN];
            v = t ? c->squad[(t - 1) % SQUAD_SIZE].name : "automatique";
            break;
        }
        case T_CAPTAIN:   v = c->squad[career.captain % SQUAD_SIZE].name; break;
        }
        snprintf(buf, sizeof buf, "%s", v);
        draw_row(y, sel, labels[i], buf, 24, 262);
    }
    /* terrain */
    int px = 280, py = 40, pw = 176, ph = 120;
    render_rect(px, py, pw, ph, RGBA(30, 110, 50, 220));
    render_rect(px + pw / 2, py, 1, ph, ui_alpha(WHITE, 120));
    render_rect(px, py, 2, ph, ui_alpha(WHITE, 160));
    render_rect(px + pw - 2, py, 2, ph, ui_alpha(WHITE, 160));
    float m = ((int)career.mentality - 1) * 0.1f;
    render_rect(px + 6, py + ph / 2 - 4, 8, 8, ACCENT);   /* gardien */
    for (int k = 0; k < 4; k++) {
        float fx = shape[career.formation % FORMATION_COUNT][k][0] + m;
        float fz = shape[career.formation % FORMATION_COUNT][k][1];
        int x = px + pw / 2 + (int)(fx * pw / 2), y = py + ph / 2 + (int)(fz * ph / 2);
        render_rect(x - 4, y - 4, 8, 8, render_rgb(kit_rgb(c->shirt_home)));
        render_rect(x - 4, y - 4, 8, 1, WHITE);
    }
    static const char *style_help[STYLE_COUNT] = {
        "Équilibre entre attaque et défense.", "Passes courtes, on garde le ballon.",
        "Pressing haut, récupération rapide.", "Bloc bas, contres rapides.",
        "Longs ballons, frappes de loin.", "Bloc compact, peu d'espaces.",
    };
    render_text(280, 168, 1, GREY, style_help[c->style % STYLE_COUNT]);
    render_text(280, 182, 1, DIM, "La mentalité avance ou recule");
    render_text(280, 194, 1, DIM, "le bloc. Réglable aussi en");
    render_text(280, 206, 1, DIM, "match (pause > Tactique).");
    draw_help("Haut/Bas : réglage   Gauche/Droite : changer   Rond : retour");
}

/* ---------- transferts ---------- */

#define MARKET_MAX 40
#define MARKET_SCAN 240
static uint16_t m_codes[MARKET_MAX];
static int m_count = 0, m_pos = -1, m_phase = 0, m_pick = 0, m_afford = 1;
static int32_t m_fee = 0;

/* un joueur ne descend pas de plus d'une division */
static int reachable(int code)
{
    return code >= CODE_RESERVE || career.cs[code / SQUAD_SIZE].division <= udiv() + 1;
}

/* Recherche : par poste, et par defaut seulement les joueurs abordables et prets a venir (Triangle : tous). */
static void market_search(void)
{
    static uint16_t all[MARKET_SCAN];
    int n = career_market_search(&career, m_pos, all, MARKET_SCAN);
    m_count = 0;
    for (int i = 0; i < n && m_count < MARKET_MAX; i++)
        if (!m_afford || (career_asking_price(&career, all[i]) <= career.money && reachable(all[i]))) m_codes[m_count++] = all[i];
    if (cursor >= m_count) cursor = m_count ? m_count - 1 : 0;
}

void market_open(void)
{
    m_phase = 0;
    m_pos = -1;
    cursor = 0;
    list_scroll = 0;
    market_search();
    go(SCREEN_CAREER_MARKET);
}

static int fee_step(int ask) { int s = ask / 20; return s < 10 ? 10 : s / 10 * 10; }

void market_update(const InputState *in)
{
    if (m_phase == 0) {
        if (in->left || in->right) {
            m_pos = wrap(m_pos + 1 + (in->right ? 1 : -1), POS_COUNT + 1) - 1;
            cursor = 0;
            list_scroll = 0;
            market_search();
            sfx(SFX_MENU_MOVE);
        }
        if (in->triangle) { m_afford ^= 1; cursor = 0; list_scroll = 0; market_search(); sfx(SFX_MENU_MOVE); }
        if (m_count) menu_move(in, m_count);
        if (in->back) { back_to_hub(); return; }
        if (in->confirm && m_count) {
            if (!career_window_open(&career)) { toast("Mercato fermé (semaines 1-3, 6-7 et intersaison)"); return; }
            int code = m_codes[cursor];
            m_pick = cursor;
            int ask = career_asking_price(&career, code);
            m_fee = career.counter_code == code + 1 ? career.counter_fee : ask;
            m_phase = 1;
            sfx(SFX_MENU_OK);
        }
    } else if (m_phase == 1) {
        int code = m_codes[m_pick];
        int ask = career_asking_price(&career, code);
        if (in->left) { m_fee -= fee_step(ask); if (m_fee < 0) m_fee = 0; sfx(SFX_MENU_MOVE); }
        if (in->right) { m_fee += fee_step(ask); sfx(SFX_MENU_MOVE); }
        if (in->back) { m_phase = 0; cursor = m_pick; return; }
        if (in->confirm) {
            if (m_fee > career.money) { toast("Budget insuffisant"); return; }
            m_phase = 2;
            cursor = ALL_SLOTS - 1;
            for (int s = SQUAD_SIZE; s < ALL_SLOTS; s++) if (!slot_player(s)->name[0]) { cursor = s; break; }
            sfx(SFX_MENU_OK);
        }
    } else {
        menu_move(in, ALL_SLOTS);
        if (in->back) { m_phase = 1; return; }
        if (in->confirm) {
            int code = m_codes[m_pick];
            char name[NAME_LEN];
            snprintf(name, sizeof name, "%s", career_player_c(&career, code)->name);
            DealResult r = career_make_offer(&career, code, m_fee, cursor);
            switch (r) {
            case DEAL_ACCEPTED:
                ctoast("%s rejoint le club !", name);
                sfx(SFX_MENU_OK);
                csave();
                m_phase = 0;
                market_search();
                cursor = 0;
                return;
            case DEAL_COUNTER:
                ctoast("Contre-proposition : %ld F", (long)career.counter_fee);
                m_fee = career.counter_fee;
                m_phase = 1;
                return;
            case DEAL_REFUSED_CLUB:   toast("Offre rejetée par le club"); break;
            case DEAL_REFUSED_PLAYER: toast("Le joueur refuse de venir"); break;
            case DEAL_NO_MONEY:       toast("Budget insuffisant"); break;
            case DEAL_CLOSED:         toast("Mercato fermé"); break;
            default:                  toast("Offre impossible"); break;
            }
            m_phase = 0;
            cursor = m_pick;
        }
    }
}

void market_draw(void)
{
    static const char *pos_short[POS_COUNT + 1] = { "Tous", "Gardiens", "Défenseurs", "Milieux", "Attaquants" };
    char buf[80], mb[32];
    draw_panel(8, 8, 464, 252);
    render_text(20, 12, 2, ACCENT, "Transferts");
    snprintf(buf, sizeof buf, "Budget %s - %s", money_str(career.money, mb, sizeof mb),
             career_window_open(&career) ? "mercato ouvert" : "mercato fermé");
    render_text(20, 32, 1, career_window_open(&career) ? GOOD : BAD, buf);
    if (m_phase == 0) {
        snprintf(buf, sizeof buf, "< %s >  %d joueur%s%s", pos_short[m_pos + 1], m_count, m_count > 1 ? "s" : "",
                 m_afford ? " accessibles" : "");
        render_text(20, 46, 1, WHITE, buf);
        scroll_fit(cursor, m_count, 12);
        for (int i = list_scroll; i < m_count && i < list_scroll + 12; i++) {
            int code = m_codes[i];
            const PlayerData *p = career_player_c(&career, code);
            int y = 62 + (i - list_scroll) * 14;
            if (i == cursor) draw_select(16, y - 3, 226, 13);
            const char *club = code >= CODE_FREE ? "libre" : career.clubs[code / SQUAD_SIZE].abbr;
            int price = career_asking_price(&career, code);
            unsigned col = price > career.money ? BAD : i == cursor ? WHITE : GREY;
            textf(20, y, col, "%.14s", p->name);
            textf(110, y, GREY, "%.3s", position_names[p->position]);
            textr(150, y, col, "%d", player_overall(p));
            textf(156, y, DIM, "%s", club);
            textr(238, y, col, "%d", price);
        }
        if (!m_count) render_text(20, 66, 1, GREY, m_afford ? "Aucun joueur accessible (Triangle : tous)." : "Aucun joueur.");
        if (m_count) {
            int code = m_codes[cursor];
            draw_player_card(career_player_c(&career, code), career_pcareer_c(&career, code), 250, 12, 0);
            const char *club = code >= CODE_FREE ? "Agent libre" : career.clubs[code / SQUAD_SIZE].name;
            render_text(250, 198, 1, GREY, club);
            if (career.counter_code == code + 1) {
                snprintf(buf, sizeof buf, "Contre-proposition : %ld F", (long)career.counter_fee);
                render_text(250, 211, 1, ACCENT, buf);
            }
        }
        draw_help("G/D : poste   Triangle : accessibles / tous   X : faire une offre   Rond : retour");
    } else if (m_phase == 1) {
        int code = m_codes[m_pick];
        const PlayerData *p = career_player_c(&career, code);
        draw_player_card(p, career_pcareer_c(&career, code), 250, 12, 0);
        snprintf(buf, sizeof buf, "Offre pour %s", p->name);
        render_text(20, 48, 1, WHITE, buf);
        int ask = career_asking_price(&career, code);
        snprintf(buf, sizeof buf, "Prix demandé : %s", money_str(ask, mb, sizeof mb));
        render_text(20, 64, 1, GREY, buf);
        snprintf(buf, sizeof buf, "< %s >", money_str(m_fee, mb, sizeof mb));
        render_text(20, 90, 2, m_fee >= ask ? GOOD : m_fee * 10 >= ask * 8 ? ACCENT : BAD, buf);
        render_text(20, 124, 1, DIM, "Sous 80 % du prix : refus.");
        render_text(20, 136, 1, DIM, "Entre 80 et 100 % : le club");
        render_text(20, 148, 1, DIM, "fait une contre-proposition.");
        snprintf(buf, sizeof buf, "Salaire prévu : %d F/sem", career_wage_for(p, udiv()));
        render_text(20, 170, 1, GREY, buf);
        draw_help("Gauche/Droite : montant   X : choisir le joueur cédé   Rond : retour");
    } else {
        render_text(20, 46, 1, ACCENT, "Place libérée (le joueur part en échange) :");
        draw_slots(20, 62, ALL_SLOTS, cursor, -1);
        const PlayerData *p = slot_player(cursor);
        if (p->name[0]) draw_player_card(p, slot_pc(cursor), 250, 12, 0);
        else render_text(250, 60, 1, GOOD, "Place libre de la réserve");
        draw_help("X : confirmer l'offre   Rond : retour");
    }
}

/* ---------- offres ---------- */

static const char *offer_title(const Offer *o, char *buf, int n)
{
    const char *club = career.clubs[o->club % WORLD_CLUBS].name;
    switch (o->kind) {
    case OFFER_TRANSFER:  snprintf(buf, (size_t)n, "Transfert : %s", club); break;
    case OFFER_EXTENSION: snprintf(buf, (size_t)n, "Prolongation : %s", club); break;
    case OFFER_LOAN:      snprintf(buf, (size_t)n, "Prêt : %s", club); break;
    case OFFER_BID:       snprintf(buf, (size_t)n, "Offre du %s", club); break;
    default:              snprintf(buf, (size_t)n, "Poste d'entraîneur : %s", club); break;
    }
    return buf;
}

void offers_update(const InputState *in)
{
    int n = career.offer_count;
    if (n) menu_move(in, n);
    if (in->back) {
        if (career.phase == PHASE_SACKED) { go(SCREEN_CAREER_HUB); cursor = 0; return; }
        back_to_hub();
        return;
    }
    if (!n) return;
    if (in->confirm) {
        Offer o = career.offers[cursor];
        if (career_accept_offer(&career, cursor)) {
            char t[64];
            ctoast("Accepté : %s", offer_title(&o, t, sizeof t));
            sfx(SFX_MENU_OK);
            csave();
            if (o.kind == OFFER_JOB || o.kind == OFFER_TRANSFER || o.kind == OFFER_LOAN) { go(SCREEN_CAREER_HUB); cursor = 0; return; }
        } else toast("Impossible");
        if (cursor >= career.offer_count) cursor = career.offer_count ? career.offer_count - 1 : 0;
    }
    if (in->square) {
        if (career.offers[cursor].kind == OFFER_JOB && career.offer_count == 1) { toast("Il vous faut un club"); return; }
        career_decline_offer(&career, cursor);
        toast("Offre refusée");
        csave();
        if (cursor >= career.offer_count) cursor = career.offer_count ? career.offer_count - 1 : 0;
    }
}

void offers_draw(void)
{
    char buf[96], mb[32];
    draw_window(8, 8, 464, 252, career.phase == PHASE_SACKED ? "Offres d'emploi" : "Offres");
    int n = career.offer_count;
    if (!n) {
        render_text(24, 44, 1, GREY, "Aucune offre pour le moment.");
        render_text(24, 60, 1, DIM, cplayer_mode() ? "Brillez : les clubs vous observent."
                                                    : "Les clubs font des offres pendant le mercato.");
        draw_help("Rond : retour");
        return;
    }
    for (int i = 0; i < n; i++) {
        const Offer *o = &career.offers[i];
        int y = 40 + i * 44, sel = i == cursor;
        if (sel) draw_select(18, y - 4, 444, 42);
        draw_club_badge(&career.clubs[o->club % WORLD_CLUBS], 24, y, 20);
        render_text(52, y, 1, sel ? ACCENT : WHITE, offer_title(o, buf, sizeof buf));
        const ClubState *cs = &career.cs[o->club % WORLD_CLUBS];
        switch (o->kind) {
        case OFFER_BID:
            snprintf(buf, sizeof buf, "Pour %s : %s", uclub()->squad[o->arg % SQUAD_SIZE].name, money_str(o->fee, mb, sizeof mb));
            break;
        case OFFER_JOB:
            snprintf(buf, sizeof buf, "%s, note %d, réputation %d", tier_names[cs->division % DIVISIONS],
                     career_club_overall(&career, o->club % WORLD_CLUBS), cs->reputation);
            break;
        default:
            snprintf(buf, sizeof buf, "%s, %d an%s, %ld F/sem, statut promis : %s", tier_names[cs->division % DIVISIONS],
                     o->years, o->years > 1 ? "s" : "", (long)o->wage, status_names[o->arg % STATUS_COUNT]);
            break;
        }
        render_text(52, y + 13, 1, GREY, buf);
        if (o->kind == OFFER_BID) {
            snprintf(buf, sizeof buf, "Valeur estimée : %d F",
                     career_player_value(&career, career.club * SQUAD_SIZE + o->arg % SQUAD_SIZE));
            render_text(52, y + 25, 1, DIM, buf);
        }
    }
    draw_help("X : accepter   Carré : refuser   Rond : retour");
}

/* ---------- club ---------- */

enum { C_FAC0, C_STAFF0 = C_FAC0 + FAC_COUNT, C_ROWS = C_STAFF0 + STAFF_COUNT };

void club_update(const InputState *in)
{
    menu_move(in, C_ROWS);
    if (in->back) { back_to_hub(); return; }
    if (!in->confirm) return;
    int ok, cost;
    if (cursor < C_STAFF0) {
        int f = cursor - C_FAC0;
        if (career.facilities[f] >= 3) { toast("Niveau maximum"); return; }
        cost = career_facility_cost(&career, f);
        ok = career_upgrade_facility(&career, f);
        if (ok) ctoast("%s : niveau %d (%d F)", facility_names[f], career.facilities[f], cost);
    } else {
        int s = cursor - C_STAFF0;
        if (career.staff[s] >= 3) { toast("Niveau maximum"); return; }
        cost = career_staff_cost(&career, s);
        ok = career_upgrade_staff(&career, s);
        if (ok) ctoast("%s : niveau %d (%d F)", staff_names[s], career.staff[s], cost);
    }
    if (ok) { sfx(SFX_MENU_OK); csave(); }
    else toast("Budget insuffisant");
}

void club_draw(void)
{
    static const char *in_names[4] = { "Billetterie", "Sponsors", "Primes", "Ventes" };
    static const char *out_names[3] = { "Salaires", "Achats", "Club" };
    static const char *fac_help[FAC_COUNT] = { "+supporters, avantage à domicile", "progression des joueurs",
                                               "qualité des jeunes", "recettes de billetterie" };
    static const char *staff_help[STAFF_COUNT] = { "moins de blessures, récupération", "rapports plus rapides et précis",
                                                   "blessures plus courtes" };
    char buf[80], mb[32];
    draw_window(8, 8, 464, 252, "Club et finances");
    snprintf(buf, sizeof buf, "Budget %s   Salaires %d F/sem", money_str(career.money, mb, sizeof mb),
             career_weekly_wages(&career));
    render_text(20, 32, 1, career.money < 0 ? BAD : WHITE, buf);
    for (int i = 0; i < 4; i++) {
        snprintf(buf, sizeof buf, "%-12s %s", in_names[i], money_str(career.ledger_in[i], mb, sizeof mb));
        render_text(20, 48 + i * 12, 1, GOOD, buf);
    }
    for (int i = 0; i < 3; i++) {
        snprintf(buf, sizeof buf, "%-12s %s", out_names[i], money_str(career.ledger_out[i], mb, sizeof mb));
        render_text(180, 48 + i * 12, 1, BAD, buf);
    }
    render_text(340, 48, 1, DIM, "Président");
    draw_bar(340, 60, 110, 7, career.president / 100.0f, career.president >= 50 ? GOOD : career.president >= 25 ? ACCENT : BAD);
    render_text(340, 72, 1, DIM, "Supporters");
    draw_bar(340, 84, 110, 7, career.fans / 100.0f, TEAL);
    render_text(340, 96, 1, DIM, "Cohésion");
    draw_bar(340, 108, 110, 7, career.cohesion / 100.0f, ACCENT);
    render_text(20, 104, 1, DIM, "Saison en cours (recettes / dépenses)");
    render_rect(16, 120, 448, 1, ui_alpha(ACCENT, 120));
    for (int r = 0; r < C_ROWS; r++) {
        int y = 128 + r * 15, sel = r == cursor;
        int fac = r < C_STAFF0;
        int idx = fac ? r : r - C_STAFF0;
        int lv = fac ? career.facilities[idx] : career.staff[idx];
        int cost = fac ? career_facility_cost(&career, idx) : career_staff_cost(&career, idx);
        if (sel) draw_select(16, y - 3, 448, 14);
        render_text(22, y, 1, sel ? ACCENT : WHITE, fac ? facility_names[idx] : staff_names[idx]);
        for (int k = 0; k < 3; k++) render_rect(170 + k * 12, y, 9, 8, k < lv ? GOOD : ui_alpha(WHITE, 50));
        if (lv < 3) snprintf(buf, sizeof buf, "%d F", cost);
        else snprintf(buf, sizeof buf, "max");
        render_text(214, y, 1, lv < 3 && cost > career.money ? BAD : GREY, buf);
        render_text(270, y, 1, DIM, fac ? fac_help[idx] : staff_help[idx]);
    }
    draw_help("X : améliorer   Rond : retour");
}

/* ---------- recrutement ---------- */

/* lignes : 5 regions, puis prospects, puis jeunes du centre */
static int scout_rows(void) { return 5 + career.prospect_count + career.youth_count; }

void scout_update(const InputState *in)
{
    if (sub_cursor >= 0) {
        /* choix de la place de reserve */
        int prev = cursor;
        menu_move(in, RESERVE_SIZE);
        (void)prev;
        if (in->back) { cursor = sub_cursor; sub_cursor = -1; return; }
        if (in->confirm) {
            int row = sub_cursor, slot = SQUAD_SIZE + cursor, ok;
            if (row < 5 + career.prospect_count) ok = career_sign_prospect(&career, row - 5, slot);
            else ok = career_sign_youth(&career, row - 5 - career.prospect_count, slot);
            if (ok) { toast("Signé en réserve"); sfx(SFX_MENU_OK); csave(); }
            else toast("Budget insuffisant");
            sub_cursor = -1;
            cursor = 0;
        }
        return;
    }
    menu_move(in, scout_rows());
    if (in->back) { back_to_hub(); return; }
    if (!in->confirm) return;
    if (cursor < 5) {
        career_send_scout(&career, cursor);
        ctoast("Recruteur envoyé : %s (%d sem.)", region_names[cursor], career.scout_weeks);
        sfx(SFX_MENU_OK);
        csave();
    } else {
        sub_cursor = cursor;
        cursor = 0;
        for (int k = 0; k < RESERVE_SIZE; k++) if (!career.reserve[k].name[0]) { cursor = k; break; }
        sfx(SFX_MENU_OK);
    }
}

void scout_draw(void)
{
    char buf[80];
    draw_window(8, 8, 464, 252, "Recrutement et centre de formation");
    if (sub_cursor >= 0) {
        render_text(20, 34, 1, ACCENT, "Place de réserve (le réserviste actuel est libéré) :");
        for (int k = 0; k < RESERVE_SIZE; k++) {
            const PlayerData *p = &career.reserve[k];
            int y = 54 + k * 16;
            if (k == cursor) draw_select(16, y - 3, 300, 15);
            if (p->name[0]) snprintf(buf, sizeof buf, "%-14.14s %.3s %2d  pot. %d", p->name, position_names[p->position],
                                     player_overall(p), career_potential(p));
            else snprintf(buf, sizeof buf, "-- place libre --");
            render_text(22, y, 1, k == cursor ? ACCENT : WHITE, buf);
        }
        draw_help("X : signer   Rond : retour");
        return;
    }
    if (career.scout_weeks) snprintf(buf, sizeof buf, "Recruteur en mission (%s) : rapport dans %d sem.",
                                     region_names[career.scout_region % 5], career.scout_weeks);
    else snprintf(buf, sizeof buf, "Envoyer le recruteur (niveau %d) :", career.staff[STAFF_SCOUT]);
    render_text(20, 32, 1, GREY, buf);
    for (int r = 0; r < 5; r++) {
        int y = 48 + r * 14;
        if (r == cursor) draw_select(16, y - 3, 220, 13);
        render_text(22, y, 1, r == cursor ? ACCENT : WHITE, region_names[r]);
    }
    int y = 124;
    render_text(20, y, 1, DIM, career.prospect_count ? "Prospects repérés" : "Aucun prospect pour l'instant.");
    y += 13;
    const PlayerData *shown = NULL;
    for (int i = 0; i < career.prospect_count; i++) {
        const PlayerData *p = &career.prospects[i];
        int row = 5 + i, lo, hi;
        career_potential_range(&career, p, &lo, &hi);
        if (row == cursor) { draw_select(16, y - 3, 226, 13); shown = p; }
        unsigned col = row == cursor ? ACCENT : WHITE;
        textf(22, y, col, "%.13s", p->name);
        textf(106, y, GREY, "%.3s %d", position_names[p->position], player_overall(p));
        textf(150, y, GOOD, "%d-%d", lo, hi);
        textr(238, y, career_prospect_price(p) > career.money ? BAD : GREY, "%d F", career_prospect_price(p));
        y += 13;
    }
    y += 4;
    render_text(20, y, 1, DIM, career.youth_count ? "Jeunes du centre (gratuits)" : "Centre : nouvelle promotion en fin de saison.");
    y += 13;
    for (int i = 0; i < career.youth_count; i++) {
        const PlayerData *p = &career.youth[i];
        int row = 5 + career.prospect_count + i, lo, hi;
        career_potential_range(&career, p, &lo, &hi);
        if (row == cursor) { draw_select(16, y - 3, 226, 13); shown = p; }
        unsigned col = row == cursor ? ACCENT : WHITE;
        textf(22, y, col, "%.13s", p->name);
        textf(106, y, GREY, "%.3s %d", position_names[p->position], player_overall(p));
        textf(150, y, GOOD, "pot. %d-%d", lo, hi);
        y += 13;
    }
    if (shown) draw_player_card(shown, NULL, 252, 32, 0);
    draw_help("X : envoyer / signer   Rond : retour");
}

/* ---------- entrainement collectif ---------- */

void training_update(const InputState *in)
{
    menu_move(in, TRAIN_COUNT + 1);
    if (in->back) { back_to_hub(); return; }
    if (cursor == TRAIN_COUNT) {
        if (in->left || in->right) {
            career.intensity = (uint8_t)clampi(career.intensity + (in->right ? 1 : -1), 0, 2);
            sfx(SFX_MENU_MOVE);
        }
        return;
    }
    if (in->confirm) { career.training = (uint8_t)cursor; sfx(SFX_MENU_OK); csave(); }
}

void training_draw(void)
{
    static const char *desc[TRAIN_COUNT] = {
        "Tous les attributs progressent un peu.",
        "Tir, précision, puissance, contrôle.",
        "Défense, équilibre, endurance, contrôle.",
        "Vitesse, accélération, endurance, équilibre.",
        "Technique, contrôle, passe, précision.",
    };
    static const char *intens[3] = { "légère (fraîcheur)", "normale", "intense (progrès, risque)" };
    char buf[64];
    draw_window(40, 20, 400, 232, TR(S_TRAINING));
    for (int i = 0; i < TRAIN_COUNT; i++) {
        int y = 48 + i * 28, sel = i == cursor;
        if (sel) draw_select(52, y - 4, 376, 26);
        render_text(62, y, 1, i == career.training ? GOOD : sel ? ACCENT : WHITE, training_names[i]);
        render_text(62, y + 11, 1, GREY, desc[i]);
    }
    int y = 48 + TRAIN_COUNT * 28;
    snprintf(buf, sizeof buf, cursor == TRAIN_COUNT ? "< %s >" : "%s", intens[career.intensity % 3]);
    draw_row(y, cursor == TRAIN_COUNT, "Intensité", buf, 62, 420);
    render_text_centered(y + 20, 1, DIM, "Entraînement individuel : écran Effectif (Gauche/Droite).");
    draw_help("X : choisir   Gauche/Droite : intensité   Rond : retour");
}
