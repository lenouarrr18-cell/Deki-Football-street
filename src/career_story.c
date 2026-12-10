/*
 * Carrieres : messagerie, evenements a choix, recompenses de fin de saison, defis,
 * confiance du president et de l'entraineur, carriere joueur (objectifs de match, attributs,
 * traits, boutique, ateliers d'entrainement, retraite et legende).
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "career_internal.h"

const char *const trait_names[TRAIT_COUNT] = {
    "Finisseur", "Frappe enroulée", "Dribbleur de rue", "Infatigable",
    "Sang-froid", "Vision du jeu", "Fusée", "Mur"
};
const char *const trait_desc[TRAIT_COUNT] = {
    "Tirs plus précis (-25 % de dispersion).", "Tirs placés plus enroulés (+35 %).",
    "Gestes techniques plus réussis, plus souvent.", "Fatigue 30 % moins vite.",
    "Penalties beaucoup plus précis.", "Passes plus précises (-30 % d'erreur).",
    "Vitesse de pointe +4 %.", "Tacles et duels plus solides."
};
const char *const shop_names[SHOP_COUNT] = { "Chaussures de pro", "Coach personnel", "Kiné privé",
                                             "Maison pour la famille", "Voiture" };
const char *const shop_desc[SHOP_COUNT] = {
    "+2 au plafond de tir et de précision.", "+15 % d'expérience à chaque match.",
    "Récupération plus rapide, moins de blessures.", "Moral au beau fixe toute la carrière.",
    "Popularité +10 dans le quartier."
};
const int shop_prices[SHOP_COUNT] = { 900, 1600, 1300, 6000, 3500 };
const char *const drill_names[DRILL_COUNT] = { "Atelier finition", "Atelier conservation", "Atelier défense" };
const char *const drill_desc[DRILL_COUNT] = {
    "2 contre 2, 90 s : marquez 3 buts.", "2 contre 2, 90 s : gardez 60 % de possession.",
    "2 contre 2, 90 s : n'encaissez aucun but."
};
const char *const achievement_names[ACHIEVEMENT_COUNT] = {
    "Premier match", "Première victoire", "Premier trophée", "Doublé championnat-coupe",
    "Montée en division supérieure", "Arrivée au championnat national", "Élite africaine",
    "Champion d'Afrique des clubs", "Série de 5 victoires", "Invaincu toute une saison",
    "10 saisons de carrière", "Budget de 50 000 F", "Installations au maximum",
    "Pépite formée au club titulaire", "Premier but", "50 buts en carrière",
    "100 buts en carrière", "Homme du match 10 fois", "Capitaine de son club",
    "Première sélection", "Champion d'Afrique des nations", "Note de 85",
    "Meilleur buteur de la division", "Légende du football africain"
};

/* ---------- messagerie ---------- */

void career_message(Career *c, int kind, const char *fmt, ...)
{
    memmove(&c->inbox[1], &c->inbox[0], sizeof c->inbox[0] * (INBOX_SIZE - 1));
    Message *m = &c->inbox[0];
    m->week = c->week;
    m->season = c->season;
    m->kind = (uint8_t)(kind % MSG_KIND_COUNT);
    m->read = 0;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->text, MSG_LEN, fmt, ap); // NOLINT(clang-analyzer-valist.Uninitialized)
    va_end(ap);
    if (c->inbox_count < INBOX_SIZE) c->inbox_count++;
}

int career_unread(const Career *c)
{
    int n = 0;
    for (int i = 0; i < c->inbox_count; i++) n += !c->inbox[i].read;
    return n;
}

const Message *career_inbox_at(const Career *c, int i)
{
    return i >= 0 && i < c->inbox_count ? &c->inbox[i] : NULL;
}

void career_inbox_read(Career *c, int i)
{
    if (i >= 0 && i < c->inbox_count) c->inbox[i].read = 1;
}

/* ---------- evenements ---------- */

typedef struct {
    const char *title, *text;
    const char *choices[EVENT_CHOICES];
    uint8_t mode;           /* 0 equipe, 1 joueur, 2 les deux */
    uint8_t trigger;        /* 0 aleatoire, 1 derby a venir, 2 serie de victoires, 3 serie de defaites,
                               4 joueur malheureux, 5 grosse performance, 6 confiance haute,
                               7 mi-saison (reunion avec le president, force) */
} EventDef;

enum {
    EV_NONE, EV_UNHAPPY, EV_SPONSOR, EV_FANS_SIGNING, EV_TRIAL, EV_PRES_SELL, EV_FESTIVAL, EV_STORM, EV_CAMP,
    EV_LEGEND_STAFF, EV_DERBY_TALK, EV_WIN_STREAK, EV_CRISIS, EV_PRESS_COACH, EV_LOCAL_TV,
    EV_INTERVIEW, EV_BOOTS, EV_PARTY, EV_JEALOUS, EV_POSITION, EV_FOREIGN, EV_SCHOOL, EV_SOCIAL, EV_FAMILY,
    EV_KIDS, EV_ADVERT, EV_ARMBAND, EV_DERBY_PLAYER, EV_BOARD, EV_COUNT
};

static const EventDef events[EV_COUNT] = {
    [EV_UNHAPPY] = { "Joueur mécontent", "%s ne joue pas assez et le fait savoir dans le vestiaire.",
                     { "Lui promettre du temps de jeu", "Le mettre sur la liste des transferts", "L'ignorer" }, 0, 4 },
    [EV_SPONSOR] = { "Sponsor local", "Une boutique du quartier veut s'afficher sur le maillot contre 800 F.",
                     { "Accepter", "Refuser (garder un maillot pur)", NULL }, 0, 0 },
    [EV_FANS_SIGNING] = { "Les supporters s'impatientent", "Les supporters réclament une recrue avant la fin du mercato.",
                          { "Promettre une recrue", "Défendre le groupe actuel", NULL }, 0, 0 },
    [EV_TRIAL] = { "Un jeune à l'essai", "Un gamin du quartier impressionne à l'essai. On le signe en réserve ?",
                   { "Le signer (300 F)", "Le renvoyer", NULL }, 0, 0 },
    [EV_PRES_SELL] = { "Le président veut vendre", "Le président veut vendre %s pour renflouer les caisses.",
                       { "Accepter la vente", "Refuser fermement", NULL }, 0, 0 },
    [EV_FESTIVAL] = { "Fête du quartier", "On vous invite à un match de gala pendant la fête du quartier.",
                      { "Y aller avec l'équipe", "Préserver les joueurs", NULL }, 0, 0 },
    [EV_STORM] = { "Orage sur le terrain", "Un gros orage a abîmé le terrain. Réparer coûte 500 F.",
                   { "Réparer tout de suite", "Faire avec", NULL }, 0, 0 },
    [EV_CAMP] = { "Stage d'entraînement", "Un stage de 3 jours au bord de la mer est proposé pour 700 F.",
                  { "Partir en stage", "Rester au quartier", NULL }, 0, 0 },
    [EV_LEGEND_STAFF] = { "Une ancienne gloire", "Une ancienne gloire du club propose d'aider le staff bénévolement.",
                          { "Accepter avec plaisir", "Décliner poliment", NULL }, 0, 0 },
    [EV_DERBY_TALK] = { "Avant le derby", "Le derby approche. Que dire aux joueurs ?",
                        { "Discours enflammé", "Rester calme et concentré", NULL }, 0, 1 },
    [EV_WIN_STREAK] = { "Série de victoires", "Trois victoires de suite ! Le groupe veut fêter ça.",
                        { "Soirée d'équipe", "Rester concentrés", NULL }, 2, 2 },
    [EV_CRISIS] = { "Réunion de crise", "Trois défaites de suite. Le vestiaire est tendu.",
                    { "Recadrer le groupe", "Rassurer chacun", "Changer de méthode d'entraînement" }, 0, 3 },
    [EV_PRESS_COACH] = { "Conférence de presse", "Un journaliste demande si l'objectif est encore réaliste.",
                         { "« Nous y croyons »", "« Le classement ne ment pas »", NULL }, 0, 0 },
    [EV_LOCAL_TV] = { "Télévision locale", "La télé locale veut filmer un entraînement.",
                      { "Ouvrir les portes", "Huis clos", NULL }, 0, 0 },
    [EV_INTERVIEW] = { "Interview d'après-match", "Les micros se tendent après votre grand match.",
                       { "Humble : « l'équipe d'abord »", "Confiant : « ce n'est qu'un début »", "Provocateur" }, 1, 5 },
    [EV_BOOTS] = { "Équipementier", "Une marque de chaussures veut vous équiper contre 400 F.",
                   { "Signer", "Garder mes vieilles chaussures", NULL }, 1, 0 },
    [EV_PARTY] = { "Anniversaire", "Un ami fête son anniversaire la veille du match.",
                   { "Y aller jusqu'au bout de la nuit", "Passer une heure puis rentrer", "Rester à la maison" }, 1, 0 },
    [EV_JEALOUS] = { "Coéquipier jaloux", "Un coéquipier critique votre temps de jeu dans la presse.",
                     { "Lui parler en face", "Répondre sur le terrain", NULL }, 1, 0 },
    [EV_POSITION] = { "Demande du coach", "Le coach vous demande de dépanner à un autre poste.",
                      { "Accepter pour l'équipe", "Refuser", NULL }, 1, 0 },
    [EV_FOREIGN] = { "Rumeur", "Votre agent : un club d'une division supérieure se renseigne sur vous.",
                     { "Rester concentré", "Faire monter les enchères", NULL }, 1, 6 },
    [EV_SCHOOL] = { "École du quartier", "L'école où vous avez grandi vous invite à parler aux élèves.",
                    { "Y aller", "Pas le temps", NULL }, 1, 0 },
    [EV_SOCIAL] = { "Réseaux sociaux", "Un défenseur adverse vous provoque en ligne avant le match.",
                    { "L'ignorer", "Répondre avec humour", "Répondre sèchement" }, 1, 0 },
    [EV_FAMILY] = { "La famille", "La famille a besoin d'un coup de main de 300 F.",
                    { "Aider la famille", "Expliquer que c'est difficile", NULL }, 1, 0 },
    [EV_KIDS] = { "Tournoi des petits", "Les jeunes du quartier vous demandent de parrainer leur tournoi.",
                  { "Parrainer (200 F)", "Signer quelques autographes", NULL }, 1, 0 },
    [EV_ADVERT] = { "Publicité", "On vous propose de tourner une publicité pour une boisson.",
                    { "Accepter (600 F)", "Refuser, priorité au football", NULL }, 1, 0 },
    [EV_ARMBAND] = { "Le brassard", "Le coach vous propose le brassard de capitaine.",
                     { "Accepter avec fierté", "Pas encore prêt", NULL }, 1, 6 },
    [EV_DERBY_PLAYER] = { "Le derby", "Tout le quartier ne parle que du derby. La pression monte.",
                          { "S'entraîner en plus", "Se reposer", NULL }, 1, 1 },
    [EV_BOARD] = { "Réunion avec le président", "", /* texte construit selon le classement */
                   { "Demander un budget de transfert", "Renégocier l'objectif", "Maintenir le cap" }, 0, 7 },
};

static int unhappy_player(const Career *c)
{
    for (int k = 0; k < SQUAD_SIZE; k++) if (c->pc[c->club][k].morale < 30 && c->pc[c->club][k].injury == 0) return k;
    return -1;
}

static int best_player_slot(const Career *c)
{
    int best = 0, bv = -1;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        int ov = player_overall(&c->clubs[c->club].squad[k]);
        if (ov > bv) { bv = ov; best = k; }
    }
    return best;
}

static void trigger_event(Career *c, const MatchReport *r, const Fixture *last)
{
    (void)last;
    if (c->phase != PHASE_SEASON) return;
    /* mi-saison : le president convoque le coach, cette reunion passe avant tout autre evenement */
    if (c->mode == CAREER_TEAM && c->week == 4) {   /* 4e journee de championnat, jamais sautee */
        c->event_id = EV_BOARD;
        c->event_arg = (uint8_t)c_clamp(career_league_position(c, c->club), 1, DIV_CLUBS);
        return;
    }
    if (c->event_id) return;
    Fixture next;
    int has_next = career_next_fixture(c, &next);
    int cand[EV_COUNT], n = 0, forced = -1;
    for (int e = 1; e < EV_COUNT; e++) {
        const EventDef *d = &events[e];
        if (d->mode != 2 && d->mode != c->mode) continue;
        int ok = 0;
        switch (d->trigger) {
        case 0: ok = 1; break;
        case 1: ok = has_next && next.derby; break;
        case 2: ok = c_wins_streak(c) == 3; break;
        case 3: ok = c_loss_streak(c) == 3 && c->mode == CAREER_TEAM; break;
        case 4: ok = unhappy_player(c) >= 0; break;
        case 5: ok = c->mode == CAREER_PLAYER && r && r->played[c->avatar] && r->rating[c->avatar] >= 8.0f; break;
        case 6: ok = c->mode == CAREER_PLAYER && c->coach >= (e == EV_ARMBAND ? 88 : 75) &&
                     (e != EV_ARMBAND || c->status != STATUS_CAPTAIN); break;
        }
        if (e == EV_FANS_SIGNING && !career_window_open(c)) ok = 0;
        if (e == EV_PRES_SELL && (c->money > 1500 || !career_window_open(c))) ok = 0;
        if (!ok) continue;
        if (d->trigger != 0 && forced < 0) forced = e;
        cand[n++] = e;
    }
    int e = -1;
    if (forced >= 0 && c_frand(&c->seed) < 0.75f) e = forced;
    else if (n > 0 && c_frand(&c->seed) < 0.28f) e = cand[c_irand(&c->seed, 0, n - 1)];
    if (e <= 0) return;
    c->event_id = (uint8_t)e;
    c->event_arg = (uint8_t)(e == EV_UNHAPPY ? unhappy_player(c) : e == EV_PRES_SELL ? best_player_slot(c) : 0);
}

int career_event_view(const Career *c, EventView *v)
{
    static char text[128];
    if (!c->event_id || c->event_id >= EV_COUNT) return 0;
    const EventDef *d = &events[c->event_id];
    v->title = d->title;
    const char *name = c->clubs[c->club].squad[c->event_arg % SQUAD_SIZE].name;
    if (c->event_id == EV_BOARD) {
        int pos = c_clamp(c->event_arg, 1, DIV_CLUBS), obj = c->objective;
        char ps[8], os[8];
        if (pos == 1) snprintf(ps, sizeof ps, "1er"); else snprintf(ps, sizeof ps, "%de", pos);
        if (obj == 1) snprintf(os, sizeof os, "1re"); else snprintf(os, sizeof os, "%de", obj);
        snprintf(text, sizeof text, "Mi-saison : %s pour un objectif de %s place. %s", ps, os,
                 pos < obj ? "Le président est ravi." : pos == obj ? "Le président attend la suite."
                 : pos <= obj + 2 ? "Le président s'inquiète." : "Le président est furieux.");
    } else snprintf(text, sizeof text, d->text, name);
    v->text = text;
    v->n_choices = 0;
    for (int i = 0; i < EVENT_CHOICES; i++) {
        v->choices[i] = d->choices[i];
        if (d->choices[i]) v->n_choices++;
    }
    return 1;
}

static void adj(uint8_t *v, int d) { *v = (uint8_t)c_clamp(*v + d, 0, 100); }

static void squad_morale(Career *c, int d)
{
    for (int k = 0; k < SQUAD_SIZE; k++) adj(&c->pc[c->club][k].morale, d);
}

void career_event_choose(Career *c, int choice)
{
    int e = c->event_id;
    if (!e) return;
    c->event_id = 0;
    PlayerCareer *apc = &c->pc[c->club][c->mode == CAREER_PLAYER ? c->avatar : c->event_arg % SQUAD_SIZE];
    int slot = c->event_arg % SQUAD_SIZE;
    switch (e) {
    case EV_UNHAPPY:
        if (choice == 0) { adj(&c->pc[c->club][slot].morale, 25); adj(&c->cohesion, -2); career_promise_time(c, slot); }
        else if (choice == 1) {
            int code = c->club * SQUAD_SIZE + slot;
            for (int t = 0; t < 20 && c->offer_count < MAX_OFFERS; t++) {
                int w = c_irand(&c->seed, 0, WORLD_CLUBS - 1);
                if (w == c->club) continue;
                Offer *o = &c->offers[c->offer_count++];
                memset(o, 0, sizeof *o);
                o->kind = OFFER_BID; o->club = (uint8_t)w; o->arg = (uint8_t)slot;
                o->fee = career_player_value(c, code) / 10 * 9;
                career_message(c, MSG_OFFER, "Le %s fait une offre de %ld F pour %s.", c->clubs[w].name, (long)o->fee,
                               c->clubs[c->club].squad[slot].name);
                break;
            }
        } else { adj(&c->pc[c->club][slot].morale, -10); adj(&c->cohesion, -5); }
        break;
    case EV_SPONSOR:
        if (choice == 0) { c->money += 800; c->ledger_in[1] += 800; adj(&c->fans, -2); } else adj(&c->fans, 3);
        break;
    case EV_FANS_SIGNING:
        if (choice == 0) { adj(&c->fans, 6); adj(&c->president, -3); } else { adj(&c->fans, -5); adj(&c->cohesion, 6); }
        break;
    case EV_TRIAL:
        if (choice == 0 && c->money >= 300) {
            for (int k = 0; k < RESERVE_SIZE; k++) if (!c->reserve[k].name[0]) {
                c_make_youth(&c->reserve[k], &c->seed, c_user_division(c), 1 + c_irand(&c->seed, 0, 2), 13 + k, 2);
                c_init_player(c, &c->reserve[k], &c->reserve_pc[k], c_user_division(c), &c->seed);
                c->money -= 300;
                career_message(c, MSG_INFO, "%s rejoint la réserve après son essai.", c->reserve[k].name);
                break;
            }
        }
        break;
    case EV_PRES_SELL:
        if (choice == 0) {
            int code = c->club * SQUAD_SIZE + slot;
            Offer *o = c->offer_count < MAX_OFFERS ? &c->offers[c->offer_count++] : NULL;
            if (o) {
                int w = (c->club + 8 + c_irand(&c->seed, 0, 7)) % WORLD_CLUBS;
                memset(o, 0, sizeof *o);
                o->kind = OFFER_BID; o->club = (uint8_t)w; o->arg = (uint8_t)slot; o->fee = career_player_value(c, code) * 13 / 10;
                adj(&c->president, 8);
                career_message(c, MSG_OFFER, "Offre du %s pour %s : %ld F (Offres).", c->clubs[w].name,
                               c->clubs[c->club].squad[slot].name, (long)o->fee);
            }
        } else { adj(&c->president, -10); adj(&c->fans, 5); }
        break;
    case EV_FESTIVAL:
        if (choice == 0) { adj(&c->fans, 8); c->money += 300; for (int k = 0; k < SQUAD_SIZE; k++) adj(&c->pc[c->club][k].fitness, -10); }
        else adj(&c->fans, -2);
        break;
    case EV_STORM:
        if (choice == 0) { c->money -= 500; c->ledger_out[2] += 500; } else if (c->facilities[FAC_PITCH] > 0) c->facilities[FAC_PITCH]--;
        break;
    case EV_CAMP:
        if (choice == 0) { c->money -= 700; c->ledger_out[2] += 700; adj(&c->cohesion, 10); squad_morale(c, 5); }
        break;
    case EV_LEGEND_STAFF:
        if (choice == 0) { adj(&c->cohesion, 5); if (c->staff[STAFF_FITNESS] < 3) c->staff[STAFF_FITNESS]++; }
        break;
    case EV_DERBY_TALK:
        squad_morale(c, choice == 0 ? 8 : 3);
        if (choice == 0) adj(&c->fans, 4);
        break;
    case EV_WIN_STREAK:
        if (c->mode == CAREER_TEAM) { if (choice == 0) { squad_morale(c, 6); adj(&c->cohesion, 5); } else adj(&c->president, 3); }
        else { if (choice == 0) { adj(&apc->morale, 8); adj(&apc->fitness, -10); } else adj(&c->coach, 3); }
        break;
    case EV_CRISIS:
        if (choice == 0) { squad_morale(c, -4); adj(&c->president, 5); }
        else if (choice == 1) squad_morale(c, 8);
        else c->training = (uint8_t)((c->training + 1) % TRAIN_COUNT);
        break;
    case EV_PRESS_COACH:
        if (choice == 0) { adj(&c->fans, 4); squad_morale(c, 3); } else adj(&c->president, 2);
        break;
    case EV_LOCAL_TV:
        if (choice == 0) { adj(&c->fans, 6); adj(&c->cs[c->club].reputation, 2); } else adj(&c->cohesion, 2);
        break;
    case EV_INTERVIEW:
        if (choice == 0) { adj(&c->coach, 4); adj(&apc->morale, 3); }
        else if (choice == 1) { adj(&c->popularity, 4); }
        else { adj(&c->popularity, 7); adj(&c->coach, -6); }
        break;
    case EV_BOOTS:
        if (choice == 0) { c->money += 400; adj(&c->popularity, 2); }
        break;
    case EV_PARTY:
        if (choice == 0) { adj(&apc->fitness, -25); adj(&c->coach, -6); adj(&apc->morale, 8); }
        else if (choice == 1) adj(&apc->morale, 4);
        else adj(&c->coach, 2);
        break;
    case EV_JEALOUS:
        if (choice == 0) adj(&apc->morale, -3); else adj(&c->coach, 3);
        break;
    case EV_POSITION:
        if (choice == 0) adj(&c->coach, 6); else adj(&c->coach, -5);
        break;
    case EV_FOREIGN:
        if (choice == 0) adj(&c->coach, 3);
        else { adj(&c->coach, -4); c->wage += c->wage / 10; career_message(c, MSG_AGENT, "Votre club augmente votre salaire."); }
        break;
    case EV_SCHOOL:
        if (choice == 0) { adj(&c->popularity, 4); adj(&apc->morale, 5); }
        break;
    case EV_SOCIAL:
        if (choice == 1) adj(&c->popularity, 3);
        else if (choice == 2) { adj(&c->popularity, 2); adj(&c->coach, -4); }
        break;
    case EV_FAMILY:
        if (choice == 0) { c->money -= 300; adj(&apc->morale, 10); } else adj(&apc->morale, -6);
        break;
    case EV_KIDS:
        if (choice == 0) { c->money -= 200; adj(&c->popularity, 6); } else adj(&c->popularity, 1);
        break;
    case EV_ADVERT:
        if (choice == 0) { c->money += 600; adj(&c->popularity, 3); adj(&c->coach, -2); } else adj(&c->coach, 2);
        break;
    case EV_ARMBAND:
        if (choice == 0) { c->coach = (uint8_t)c_clamp(c->coach + 6, 92, 100); c->status = STATUS_CAPTAIN;
                           career_message(c, MSG_INFO, "Vous êtes le nouveau capitaine du %s !", c->clubs[c->club].name); }
        else adj(&c->coach, -2);
        break;
    case EV_BOARD: {
        int pos = c_clamp(c->event_arg, 1, DIV_CLUBS), obj = c_clamp(c->objective, 1, DIV_CLUBS);
        int ahead = pos <= obj;
        if (choice == 0) {
            /* budget : accorde si le president a confiance et que le club tient son rang */
            if (c->president >= 50 && pos <= obj + 1) {
                long bonus = 1200 + 300L * (obj - pos + 1);
                c->money += bonus;
                adj(&c->president, -3);
                career_message(c, MSG_INFO, "Le président débloque %ld F pour le mercato. Il attend des résultats.", bonus);
            } else {
                adj(&c->president, -4);
                career_message(c, MSG_INFO, "Le président refuse : « Pas un franc de plus avant d'avoir des résultats. »");
            }
        } else if (choice == 1) {
            if (ahead && obj > 1) {
                c->objective = (uint8_t)(obj - 1);
                adj(&c->president, 6); adj(&c->fans, 4);
                c->money += 800;
                if (obj - 1 == 1) career_message(c, MSG_INFO, "Objectif relevé : le titre ! Le président offre une prime de 800 F.");
                else career_message(c, MSG_INFO, "Objectif relevé : %de place. Le président offre une prime de 800 F.", obj - 1);
            } else if (!ahead && obj < DIV_CLUBS) {
                c->objective = (uint8_t)(obj + 1);
                adj(&c->president, -7); adj(&c->fans, -2);
                career_message(c, MSG_INFO, "Objectif revu à la baisse : %de place. Le président n'oubliera pas.", obj + 1);
            } else {
                adj(&c->president, -1);
                career_message(c, MSG_INFO, "Le président ne veut rien changer à l'objectif.");
            }
        } else {
            if (ahead) { adj(&c->president, 4); adj(&c->cohesion, 3); }
            else { adj(&c->president, -2); adj(&c->cohesion, 4); squad_morale(c, 2); }
            career_message(c, MSG_INFO, ahead ? "Vous maintenez le cap. Le président salue votre sérénité."
                                              : "Vous maintenez le cap. Le groupe apprécie, le président reste méfiant.");
        }
        break;
    }
    case EV_DERBY_PLAYER:
        if (choice == 0) { adj(&apc->fitness, -12); adj(&c->coach, 3); } else adj(&apc->fitness, 10);
        break;
    default:
        break;
    }
    if (c->mode == CAREER_PLAYER) c->status = (uint8_t)career_status_of(c->coach);
    if (c->shop & SHOP_HOUSE) adj(&apc->morale, 0);
}

/* ---------- semaine ---------- */

SquadStatus career_status_of(int coach)
{
    return coach >= 92 ? STATUS_CAPTAIN : coach >= 75 ? STATUS_KEY : coach >= 50 ? STATUS_STARTER
         : coach >= 25 ? STATUS_ROTATION : STATUS_SUB;
}

void career_story_week(Career *c, const MatchReport *r, const Fixture *f)
{
    int result = r->winner == 0 ? 0 : r->winner < 0 ? 1 : 2;
    career_manager_week(c, r, f);
    career_player_week(c, r);
    int opp_ov = career_club_overall(c, f->opp), my_ov = career_club_overall(c, c->club);
    if (c->mode == CAREER_TEAM) {
        int exp_win = my_ov >= opp_ov + 3, exp_loss = opp_ov >= my_ov + 3;
        int d = result == 0 ? (exp_win ? 2 : exp_loss ? 6 : 4) : result == 2 ? (exp_loss ? -2 : exp_win ? -6 : -4) : 0;
        if (f->derby) d += result == 0 ? 3 : result == 2 ? -3 : 0;
        if (c->money < -2000) d -= 3;
        adj(&c->president, d);
        adj(&c->fans, (result == 0 ? 3 : result == 2 ? -3 : 0) + (f->derby && result == 0 ? 5 : 0));
        adj(&c->cohesion, 2);
        if (c->captain < SQUAD_SIZE) adj(&c->pc[c->club][c->captain].morale, 1);
    } else {
        if (c->shop & SHOP_HOUSE) adj(&c->pc[c->club][c->avatar].morale, 3);
        if (c->shop & SHOP_PHYSIO) adj(&c->pc[c->club][c->avatar].fitness, 6);
    }
    /* la Une du journal de quartier apres les grands matchs */
    if (f->derby || (f->comp == COMP_CUP && f->round == CUP_ROUNDS - 1) || r->gf >= 4 || r->ga >= 4) {
        int top = -1, tg = 0;
        for (int k = 0; k < SQUAD_SIZE; k++) if (r->goals[k] > tg) { tg = r->goals[k]; top = k; }
        const char *club = c->clubs[c->club].name, *opp = c->clubs[f->opp].name;
        if (f->comp == COMP_CUP && f->round == CUP_ROUNDS - 1 && r->winner == 0)
            career_message(c, MSG_PRESS, "LA UNE : le %s soulève la %s !", club, cup_names[c_user_division(c)]);
        else if (top >= 0 && tg >= 2 && r->winner == 0)
            career_message(c, MSG_PRESS, "LA UNE : %s offre la victoire au %s (%d-%d) !",
                           c->clubs[c->club].squad[top].name, club, r->gf, r->ga);
        else if (f->derby)
            career_message(c, MSG_PRESS, "LA UNE : derby %s - %s, %d-%d. %s", club, opp, r->gf, r->ga,
                           r->winner == 0 ? "Le quartier est en fête !" : r->winner == 1 ? "Soirée amère." : "Personne ne cède.");
        else
            career_message(c, MSG_PRESS, "LA UNE : match fou entre le %s et le %s (%d-%d).", club, opp, r->gf, r->ga);
    }
    trigger_event(c, r, f);
}

/* ---------- fin de saison ---------- */

void career_awards(const Career *c, int division, int *best, int *scorer, int *young)
{
    int clubs[DIV_CLUBS];
    c_div_clubs(c, division, clubs);
    float bb = 0.0f, by = 0.0f;
    int bg = 0;
    *best = *scorer = *young = -1;
    for (int i = 0; i < DIV_CLUBS; i++)
        for (int k = 0; k < SQUAD_SIZE; k++) {
            const PlayerCareer *pc = &c->pc[clubs[i]][k];
            const PlayerData *p = &c->clubs[clubs[i]].squad[k];
            int code = clubs[i] * SQUAD_SIZE + k;
            float avg = career_avg_rating(pc);
            if (pc->s_matches >= 4 && avg > bb) { bb = avg; *best = code; }
            if (pc->s_goals > bg) { bg = pc->s_goals; *scorer = code; }
            if (p->age <= 21 && pc->s_matches >= 4 && avg > by) { by = avg; *young = code; }
        }
}

void career_story_season(Career *c)
{
    int d = c_user_division(c);
    int pos = c->cs[c->club].last_pos;
    int best, scorer, young;
    career_awards(c, d, &best, &scorer, &young);
    if (best >= 0) career_message(c, MSG_AWARD, "Meilleur joueur de la saison : %s (%s).",
                                  career_player_c(c, best)->name, c->clubs[c_code_club(best)].name);
    if (scorer >= 0) career_message(c, MSG_AWARD, "Meilleur buteur : %s, %d buts.", career_player_c(c, scorer)->name,
                                    career_pcareer_c(c, scorer)->s_goals);
    if (young >= 0) career_message(c, MSG_AWARD, "Révélation de la saison : %s.", career_player_c(c, young)->name);
    SeasonRecord *h = c->history_count ? &c->history[c->history_count - 1] : NULL;
    if (c->mode == CAREER_PLAYER) {
        int av = c->club * SQUAD_SIZE + c->avatar;
        int a = (best == av) | ((scorer == av) << 1) | ((young == av) << 2);
        if (h) h->award = (uint8_t)a;
        for (int b = 0; b < 3; b++) if (a & (1 << b)) { c->awards++; adj(&c->popularity, 8); }
        if (pos == 1) adj(&c->popularity, 6);
    } else {
        /* verdict du president */
        int target = c->objective ? c->objective : 6;
        if (d == 0 && target == 6) target = 6;
        int diff = target - pos;
        int delta = diff >= 0 ? 15 + 5 * diff : -12 * (-diff);
        if (c->cs[c->club].cup_alive) delta += 10;
        adj(&c->president, delta);
        career_message(c, MSG_BOARD, diff >= 0 ? "Le président est satisfait de la saison (%de, objectif %de)."
                                               : "Le président est déçu : %de place pour un objectif de %de.", pos, target);
        if (pos <= 2 && d < DIVISIONS - 1) career_message(c, MSG_BOARD, "MONTÉE ! Le club jouera en %s.", tier_names[d + 1]);
        if (pos >= DIV_CLUBS - 1 && d > 0) {
            career_message(c, MSG_BOARD, "Relégation en %s...", tier_names[d - 1]);
            adj(&c->fans, -10);
        }
        if (pos == 1) adj(&c->fans, 15);
    }
}

/* ---------- defis ---------- */

int career_achievement_done(const Career *c, int i)
{
    return i >= 0 && i < ACHIEVEMENT_COUNT && (c->achievements >> i) & 1u;
}

void career_check_achievements(Career *c)
{
    int done[ACHIEVEMENT_COUNT] = { 0 };
    int d = c_user_division(c);
    int matches = 0, wins = 0;
    for (int i = 0; i < c->result_count; i++) { matches++; wins += c->results[i].gf > c->results[i].ga || c->results[i].pens == 1; }
    int lost = 0;
    for (int i = 0; i < c->result_count; i++) lost += c->results[i].gf < c->results[i].ga && c->results[i].pens != 1;
    done[0] = matches > 0 || c->c_matches > 0 || c->history_count > 0;
    done[1] = wins > 0 || c->history_count > 0;
    done[2] = c->won_league + c->won_cup + c->won_intl > 0;
    for (int i = 0; i < c->history_count; i++) {
        const SeasonRecord *h = &c->history[i];
        if (h->league_pos == 1 && h->cup == 3) done[3] = 1;
        if (i > 0 && h->division > c->history[i - 1].division) done[4] = 1;
        if (h->division == DIVISIONS - 1 && h->league_pos == 1) done[7] = 1;
    }
    if (c->history_count && d > c->history[c->history_count - 1].division) done[4] = 1;
    done[5] = d >= 3;
    done[6] = d >= 4;
    done[8] = c_wins_streak(c) >= 5;
    done[9] = c->phase != PHASE_SEASON && c->result_count >= 7 && lost == 0;
    done[10] = c->season >= 10;
    if (c->mode == CAREER_TEAM) {
        done[11] = c->money >= 50000;
        done[12] = c->facilities[0] == 3 && c->facilities[1] == 3 && c->facilities[2] == 3 && c->facilities[3] == 3;
        for (int k = 0; k < STARTERS; k++) {
            const PlayerData *p = &c->clubs[c->club].squad[k];
            if (p->number >= 40 && p->number < 50) done[13] = 1;
        }
    } else {
        const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
        done[14] = c->c_goals >= 1;
        done[15] = c->c_goals >= 50;
        done[16] = c->c_goals >= 100;
        done[17] = c->c_motm >= 10;
        done[18] = c->status == STATUS_CAPTAIN;
        done[19] = c->caps >= 1;
        done[20] = c->won_intl >= 1;
        done[21] = player_overall(av) >= 85;
        for (int i = 0; i < c->history_count; i++) if (c->history[i].award & 2) done[22] = 1;
        done[23] = career_legend_score(c) >= 600;
    }
    for (int i = 0; i < ACHIEVEMENT_COUNT; i++)
        if (done[i] && !career_achievement_done(c, i)) {
            c->achievements |= 1u << i;
            career_message(c, MSG_AWARD, "Défi réussi : %s !", achievement_names[i]);
        }
}

/* ---------- carriere joueur ---------- */

int career_attr_cap(const Career *c, int attr)
{
    const PlayerData *p = &c->clubs[c->club].squad[c->avatar];
    int cap = 64 + c_user_division(c) * 6 + (c->season > 4 ? 4 : c->season);
    switch (p->personality) {
    case PERS_DRIBBLER:   if (attr == ATTR_TECHNIQUE || attr == ATTR_CONTROL) cap += 6; break;
    case PERS_PASSER:     if (attr == ATTR_PASS || attr == ATTR_ACCURACY) cap += 6; break;
    case PERS_FINISHER:   if (attr == ATTR_SHOT || attr == ATTR_POWER) cap += 6; break;
    case PERS_AGGRESSIVE: if (attr == ATTR_DEFENSE || attr == ATTR_BALANCE) cap += 6; break;
    case PERS_FAST:       if (attr == ATTR_SPEED || attr == ATTR_ACCEL) cap += 6; break;
    case PERS_PLAYMAKER:  if (attr == ATTR_PASS || attr == ATTR_TECHNIQUE) cap += 6; break;
    default: cap += 2; break;
    }
    if ((c->shop & SHOP_BOOTS) && (attr == ATTR_SHOT || attr == ATTR_ACCURACY)) cap += 2;
    if (p->age >= 31 && (attr == ATTR_SPEED || attr == ATTR_ACCEL || attr == ATTR_STAMINA)) cap -= (p->age - 30) * 2;
    return cap > 92 ? 92 : cap;
}

int career_spend_point(Career *c, int attr)
{
    if (c->attr_points == 0 || attr < 0 || attr >= ATTR_COUNT) return 0;
    uint8_t *v = &c->clubs[c->club].squad[c->avatar].attr[attr];
    if (*v >= career_attr_cap(c, attr)) return 0;
    (*v)++;
    c->attr_points--;
    return 1;
}

int career_buy_trait(Career *c, int t)
{
    if (t < 0 || t >= TRAIT_COUNT || (c->traits >> t) & 1) return 0;
    if (c->attr_points < TRAIT_COST) return 0;
    c->attr_points = (uint16_t)(c->attr_points - TRAIT_COST);
    c->traits |= (uint8_t)(1 << t);
    return 1;
}

int career_buy_shop(Career *c, int item)
{
    if (item < 0 || item >= SHOP_COUNT || (c->shop >> item) & 1) return 0;
    if (c->money < shop_prices[item]) return 0;
    c->money -= shop_prices[item];
    c->shop |= (uint8_t)(1 << item);
    if (item == 4) adj(&c->popularity, 10);
    return 1;
}

int career_drill_success(int drill, int score)
{
    switch (drill) {
    case 0:  return score >= 3;
    case 1:  return score >= 60;
    default: return score == 0;
    }
}

int career_drill_result(Career *c, int drill, int score, char *out, int n)
{
    static const uint8_t attrs[DRILL_COUNT][2] = {
        { ATTR_SHOT, ATTR_ACCURACY }, { ATTR_PASS, ATTR_CONTROL }, { ATTR_DEFENSE, ATTR_BALANCE }
    };
    if (c->drill_done) { snprintf(out, (size_t)n, "Atelier déjà fait cette semaine."); return 0; }
    c->drill_done = 1;
    int ok = career_drill_success(drill, score);
    int xp = ok ? 60 : 25;
    if (c->shop & SHOP_COACH) xp += xp / 6;
    int before = c->xp / 100;
    c->xp = (uint16_t)c_clamp(c->xp + xp, 0, 65000);
    c->attr_points = (uint16_t)(c->attr_points + (c->xp / 100 - before) * 2);
    int gained = 0;
    if (ok) {
        PlayerData *p = &c->clubs[c->club].squad[c->avatar];
        int a = attrs[drill % DRILL_COUNT][c_irand(&c->seed, 0, 1)];
        if (p->attr[a] < career_attr_cap(c, a)) { p->attr[a]++; gained = 1; }
        adj(&c->coach, 2);
        snprintf(out, (size_t)n, "Réussi ! +%d XP%s%s", xp, gained ? ", +1 " : "", gained ? attr_names[a] : "");
    } else {
        snprintf(out, (size_t)n, "Pas cette fois : +%d XP pour l'effort.", xp);
    }
    return ok;
}

const char *career_objective_text(int kind, int value, char *buf, int n)
{
    switch (kind) {
    case OBJ_GOALS:    snprintf(buf, (size_t)n, value > 1 ? "Marquer %d buts" : "Marquer %d but", value); break;
    case OBJ_ASSISTS:  snprintf(buf, (size_t)n, "Faire %d passe%s décisive%s", value, value > 1 ? "s" : "", value > 1 ? "s" : ""); break;
    case OBJ_RATING:   snprintf(buf, (size_t)n, "Note d'au moins %d.%d", value / 10, value % 10); break;
    case OBJ_TACKLES:  snprintf(buf, (size_t)n, "Réussir %d tacles", value); break;
    case OBJ_PASSES:   snprintf(buf, (size_t)n, "Réussir %d passes", value); break;
    case OBJ_SHOTS_ON: snprintf(buf, (size_t)n, "%d tirs cadrés", value); break;
    case OBJ_SAVES:    snprintf(buf, (size_t)n, "Faire %d arrêts", value); break;
    case OBJ_WIN:      snprintf(buf, (size_t)n, "Gagner le match"); break;
    default:           snprintf(buf, (size_t)n, "-"); break;
    }
    return buf;
}

void career_player_objectives(Career *c)
{
    c->obj_kind[0] = c->obj_kind[1] = OBJ_NONE;
    c->obj_value[0] = c->obj_value[1] = 0;
    c->sub_entry = 0;
    if (c->mode != CAREER_PLAYER) return;
    const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
    int st = c->status;
    /* temps de jeu selon le statut : remplacant = entree a la mi-temps, rotation = une fois sur deux */
    c->sub_entry = st == STATUS_SUB || (st == STATUS_ROTATION && c_frand(&c->seed) < 0.5f);
    int lvl = st >= STATUS_KEY ? 1 : 0;
    switch (av->position) {
    case POS_GK:
        c->obj_kind[0] = OBJ_SAVES; c->obj_value[0] = (uint8_t)(2 + lvl);
        c->obj_kind[1] = OBJ_RATING; c->obj_value[1] = (uint8_t)(64 + lvl * 4);
        break;
    case POS_DEF:
        c->obj_kind[0] = OBJ_TACKLES; c->obj_value[0] = (uint8_t)(2 + lvl);
        c->obj_kind[1] = c_frand(&c->seed) < 0.5f ? OBJ_PASSES : OBJ_RATING;
        c->obj_value[1] = (uint8_t)(c->obj_kind[1] == OBJ_PASSES ? 6 + lvl * 3 : 64 + lvl * 4);
        break;
    case POS_MID:
        c->obj_kind[0] = OBJ_PASSES; c->obj_value[0] = (uint8_t)(8 + lvl * 4);
        c->obj_kind[1] = c_frand(&c->seed) < 0.5f ? OBJ_ASSISTS : OBJ_RATING;
        c->obj_value[1] = (uint8_t)(c->obj_kind[1] == OBJ_ASSISTS ? 1 : 66 + lvl * 4);
        break;
    default:
        c->obj_kind[0] = OBJ_GOALS; c->obj_value[0] = (uint8_t)(1 + (lvl && c_frand(&c->seed) < 0.4f));
        c->obj_kind[1] = c_frand(&c->seed) < 0.5f ? OBJ_SHOTS_ON : OBJ_RATING;
        c->obj_value[1] = (uint8_t)(c->obj_kind[1] == OBJ_SHOTS_ON ? 2 + lvl : 66 + lvl * 4);
        break;
    }
    if (c->sub_entry && c->obj_kind[1] == OBJ_RATING) c->obj_value[1] = 62;
    if (c->sub_entry && c->obj_kind[0] == OBJ_PASSES) c->obj_value[0] = (uint8_t)(c->obj_value[0] / 2);
}

int career_can_retire(const Career *c)
{
    return c->mode == CAREER_PLAYER && c->phase != PHASE_RETIRED && c->clubs[c->club].squad[c->avatar].age >= 33;
}

void career_retire(Career *c)
{
    c->phase = PHASE_RETIRED;
    c->retired = 1;
    c->offer_count = 0;
    career_message(c, MSG_PRESS, "LA UNE : %s range ses crampons. Merci pour tout !",
                   c->clubs[c->club].squad[c->avatar].name);
    career_check_achievements(c);
}

int career_legend_score(const Career *c)
{
    return c->c_goals * 2 + c->c_assists + c->c_motm * 3 + (c->won_league + c->won_cup) * 25 + c->won_intl * 60
         + c->caps * 3 + c->awards * 20 + (c->history_count ? c->history[c->history_count - 1].division * 10 : 0);
}

const char *career_legend_title(const Career *c)
{
    int s = career_legend_score(c);
    return s >= 600 ? "Légende du football africain" : s >= 350 ? "Icône nationale" : s >= 180 ? "Star de la région"
         : s >= 80 ? "Héros du quartier" : "Joueur de quartier";
}
