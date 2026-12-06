#include <string.h>
#include <stdio.h>
#include "data.h"

/* Verification des tailles des structures sauvegardees. */
typedef char check_player_size[(sizeof(PlayerData) == 36) ? 1 : -1];
typedef char check_club_size[(sizeof(ClubData) == 328) ? 1 : -1];

const char *const attr_names[ATTR_COUNT] = {
    "Vitesse", "Accélération", "Endurance", "Contrôle", "Passe", "Tir",
    "Précision", "Puissance", "Défense", "Équilibre", "Technique"
};
const char *const attr_short[ATTR_COUNT] = {
    "VIT", "ACC", "END", "CON", "PAS", "TIR", "PRE", "PUI", "DEF", "EQU", "TEC"
};
const char *const position_names[POS_COUNT] = { "Gardien", "Défenseur", "Milieu", "Attaquant" };
const char *const personality_names[PERS_COUNT] = {
    "Polyvalent", "Dribbleur", "Passeur", "Finisseur", "Défenseur agressif", "Joueur rapide", "Organisateur"
};
const char *const style_names[STYLE_COUNT] = {
    "Équilibré", "Possession", "Pressing", "Contre-attaque", "Jeu direct", "Défense compacte"
};
const char *const tier_names[TIER_COUNT] = {
    "Ligue de quartier", "Ligue communale", "Ligue régionale", "Championnat national", "Ligue africaine"
};
const char *const kit_color_names[KIT_COLORS] = {
    "Blanc", "Noir", "Rouge", "Vert", "Jaune", "Bleu", "Orange", "Violet",
    "Bordeaux", "Ciel", "Vert clair", "Marron", "Gris", "Rose", "Turquoise", "Or"
};
const char *const logo_shape_names[LOGO_SHAPES] = { "Rond", "Écusson", "Étoile", "Losange" };
const char *const kit_pattern_names[KIT_PATTERNS] = { "Uni", "Rayures", "Cerceaux", "Écharpe", "Moitiés",
                                                      "Fines rayures", "Chevron", "Damier", "Épaules" };

static const uint32_t kit_colors[KIT_COLORS] = {
    0xF2F2F2, 0x202020, 0xD02828, 0x1E9C2E, 0xF2C81F, 0x1F4FC8, 0xF07818, 0x7A2FB0,
    0x7A1E32, 0x6EB8F0, 0x7CD650, 0x7A4A22, 0x8A8A8A, 0xF07AB0, 0x1EB8A8, 0xC8A032
};
static const uint32_t skin_colors[SKIN_TONES] = { 0x3B2416, 0x5A3820, 0x7A4E2E, 0x9C6A42, 0xC08A5E };
static const uint32_t hair_colors[HAIR_STYLES] = { 0x101010, 0x101010, 0x2A1A0E, 0x101010, 0x5A3A1A,
                                                   0x141010, 0x1C140C, 0x101010, 0x241810, 0x181210,
                                                   0x141010, 0x101010, 0x0E0C0A, 0x3A2414, 0x1A120C, 0x141010 };
/* seconde couleur (8.0) : meches decolorees, crete teinte, dessus platine ; sinon la couleur de base */
static const uint32_t hair2_colors[HAIR_STYLES] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                                    0xE8C870, 0xD83A2A, 0, 0, 0, 0xF0EADC };

uint32_t kit_rgb(int i) { return kit_colors[(unsigned)i % KIT_COLORS]; }
uint32_t skin_rgb(int i) { return skin_colors[(unsigned)i % SKIN_TONES]; }
uint32_t hair_rgb(int i) { return hair_colors[(unsigned)i % HAIR_STYLES]; }
uint32_t hair2_rgb(int i)
{
    uint32_t c = hair2_colors[(unsigned)i % HAIR_STYLES];
    return c ? c : hair_rgb(i);
}

uint32_t rng_next(Rng *r)
{
    /* xorshift32 */
    uint32_t x = r->s ? r->s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    r->s = x;
    return x;
}

int rng_range(Rng *r, int lo, int hi)
{
    if (hi <= lo) return lo;
    return lo + (int)(rng_next(r) % (uint32_t)(hi - lo + 1));
}

/* ---------- noms fictifs ---------- */

static const char *const first_names[] = {
    "Kofi", "Amadou", "Moussa", "Ibrahima", "Chinedu", "Tendai", "Sipho", "Youssef", "Kwame", "Abdou",
    "Mamadou", "Yaw", "Femi", "Thabo", "Jabari", "Ousmane", "Lamine", "Seydou", "Babacar", "Koffi",
    "Emeka", "Tunde", "Kagiso", "Bongani", "Malik", "Idrissa", "Cheikh", "Nnamdi", "Kelechi", "Tariq",
    "Ayo", "Kojo", "Mandla", "Lwazi", "Issa", "Salif", "Aliou", "Boubacar", "Nana", "Kenji",
    "Hakim", "Sami", "Bilal", "Omar", "Junior", "Prince", "Fiston", "Arsène", "Landry", "Hervé"
};
static const char *const last_names[] = {
    "Diallo", "Traoré", "Koné", "Mensah", "Okafor", "Ndlovu", "Banda", "Mwangi", "Kamara", "Sow",
    "Diop", "Ba", "Cissé", "Keita", "Fofana", "Bah", "Owusu", "Asante", "Adeyemi", "Nwosu",
    "Mokoena", "Dlamini", "Phiri", "Otieno", "Kariuki", "Haidara", "Sangaré", "Coulibaly", "Ouédraogo", "Sawadogo",
    "Zongo", "Kaboré", "Tchamba", "Mbarga", "Nkoulou", "Essomba", "Ilunga", "Kabongo", "Mutombo", "Tshibangu",
    "Nkosi", "Zulu", "Moyo", "Chikwanha", "Agbo", "Hounkpatin", "Dossou", "Amoussou", "Bamba", "Yao"
};
#define N_FIRST (int)(sizeof first_names / sizeof first_names[0])
#define N_LAST (int)(sizeof last_names / sizeof last_names[0])

/* Noms de lieux inventes : quartiers pour les petits niveaux, villes fictives pour les grands. */
static const char *const places_local[] = {
    "Baobab", "Manguiers", "Sable Rouge", "Lagune", "Château d'Eau", "Petit Marché", "Gare Routière",
    "Palmeraie", "Cocotiers", "Kapokiers", "Grand Carrefour", "Cité Verte", "Rails", "Colline",
    "Rizières", "Fleuve", "Zone Franche", "Vieux Port", "Bel Air", "Pont Neuf"
};
static const char *const places_city[] = {
    "Zinkara", "Tembaro", "Moussadi", "Kalendo", "Ayoréa", "Bassonga", "Nyelé", "Doumbara",
    "Kéréma", "Sanaba", "Fadélia", "Makonvi", "Sorobéa", "Tanoula", "Ouyaba", "Kilendé",
    "Mbassi", "Donkora", "Lembaro", "Yakouro", "Sankoré", "Bérouna", "Kossimba", "Tiémara"
};
static const char *const prefixes_local[] = {
    "AS", "US", "FC", "Étoile", "Jeunesse", "Lions", "Union", "Espoir", "Avenir", "Racing"
};
static const char *const prefixes_city[] = {
    "Olympique", "Sporting", "AS", "Racing", "Union", "FC", "Athletic", "Dynamique"
};

static void copy_str(char *dst, const char *src, int n)
{
    int i = 0;
    for (; i < n - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

static void make_player_name(PlayerData *p, Rng *r)
{
    const char *f = first_names[rng_range(r, 0, N_FIRST - 1)];
    const char *l = last_names[rng_range(r, 0, N_LAST - 1)];
    char buf[40];
    /* initiale + nom : lisible sur l'ecran PSP et sans reproduire de joueur reel */
    snprintf(buf, sizeof buf, "%c. %s", f[0], l);
    copy_str(p->name, buf, NAME_LEN);
}

/* ---------- joueurs ---------- */

static int clamp99(int v) { return v < 10 ? 10 : (v > 99 ? 99 : v); }

void player_generate(PlayerData *p, Rng *r, int tier, Position pos, int number)
{
    memset(p, 0, sizeof *p);
    make_player_name(p, r);
    p->number = (uint8_t)number;
    p->position = (uint8_t)pos;
    p->foot = rng_range(r, 0, 9) < 3 ? 1 : 0;
    p->skin = (uint8_t)rng_range(r, 0, SKIN_TONES - 1);
    p->hair = (uint8_t)rng_range(r, 0, HAIR_STYLES - 1);
    p->age = (uint8_t)rng_range(r, 17, 33);
    p->personality = (uint8_t)(pos == POS_GK ? PERS_ALLROUND : rng_range(r, 0, PERS_COUNT - 1));

    int base = 38 + tier * 9;
    for (int a = 0; a < ATTR_COUNT; a++) p->attr[a] = (uint8_t)clamp99(base + rng_range(r, -8, 8));

    /* points forts selon le poste */
    static const int bonus[POS_COUNT][ATTR_COUNT] = {
        /* VIT ACC END CON PAS TIR PRE PUI DEF EQU TEC */
        {  -6, 0, 0, 6, 0,-12,-6, 0, 12, 10, -6 },   /* gardien */
        {   0, 0, 4, 0, 0, -8,-6, 4, 12, 8, -4 },    /* defenseur */
        {   0, 2, 6, 6, 10, 0, 2, 0, 0, 0, 6 },      /* milieu */
        {   6, 6, 0, 4, 0, 10, 8, 4, -10, 0, 6 },    /* attaquant */
    };
    for (int a = 0; a < ATTR_COUNT; a++) p->attr[a] = (uint8_t)clamp99(p->attr[a] + bonus[pos][a]);

    switch (p->personality) {
    case PERS_DRIBBLER:   p->attr[ATTR_TECHNIQUE] = clamp99(p->attr[ATTR_TECHNIQUE] + 8); p->attr[ATTR_CONTROL] = clamp99(p->attr[ATTR_CONTROL] + 4); break;
    case PERS_PASSER:     p->attr[ATTR_PASS] = clamp99(p->attr[ATTR_PASS] + 8); break;
    case PERS_FINISHER:   p->attr[ATTR_SHOT] = clamp99(p->attr[ATTR_SHOT] + 6); p->attr[ATTR_ACCURACY] = clamp99(p->attr[ATTR_ACCURACY] + 6); break;
    case PERS_AGGRESSIVE: p->attr[ATTR_DEFENSE] = clamp99(p->attr[ATTR_DEFENSE] + 6); p->attr[ATTR_POWER] = clamp99(p->attr[ATTR_POWER] + 4); break;
    case PERS_FAST:       p->attr[ATTR_SPEED] = clamp99(p->attr[ATTR_SPEED] + 8); p->attr[ATTR_ACCEL] = clamp99(p->attr[ATTR_ACCEL] + 6); break;
    case PERS_PLAYMAKER:  p->attr[ATTR_PASS] = clamp99(p->attr[ATTR_PASS] + 5); p->attr[ATTR_TECHNIQUE] = clamp99(p->attr[ATTR_TECHNIQUE] + 4); break;
    default: break;
    }
}

int player_overall(const PlayerData *p)
{
    static const int w[POS_COUNT][ATTR_COUNT] = {
        { 1, 1, 1, 3, 1, 0, 0, 1, 4, 3, 0 },
        { 2, 1, 2, 1, 1, 0, 0, 2, 4, 3, 1 },
        { 2, 2, 3, 3, 4, 1, 2, 1, 1, 1, 3 },
        { 3, 3, 1, 2, 1, 4, 4, 2, 0, 1, 3 },
    };
    int pos = p->position < POS_COUNT ? p->position : POS_MID;
    int sum = 0, wsum = 0;
    for (int a = 0; a < ATTR_COUNT; a++) { sum += p->attr[a] * w[pos][a]; wsum += w[pos][a]; }
    return sum / wsum;
}

/* ---------- clubs ---------- */

void club_make_abbr(ClubData *c)
{
    /* trois premieres lettres du dernier mot significatif, en majuscules ASCII */
    const char *name = c->name;
    const char *last = name;
    for (const char *p = name; *p; p++)
        if (*p == ' ' && p[1]) last = p + 1;
    int n = 0;
    for (const char *p = last; *p && n < 3; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
        if (ch >= 'A' && ch <= 'Z') c->abbr[n++] = (char)ch;
    }
    while (n < 3) c->abbr[n++] = 'X';
    c->abbr[3] = 0;
}

void club_generate(ClubData *c, Rng *r, int tier, int index)
{
    char buf[48];
    memset(c, 0, sizeof *c);
    if (tier <= TIER_COMMUNAL) {
        const char *pre = prefixes_local[rng_range(r, 0, 9)];
        const char *place = places_local[index % 20];
        snprintf(buf, sizeof buf, "%s %s", pre, place);
    } else {
        const char *pre = prefixes_city[rng_range(r, 0, 7)];
        const char *place = places_city[index % 24];
        snprintf(buf, sizeof buf, "%s %s", pre, place);
    }
    copy_str(c->name, buf, CLUB_NAME_LEN);
    club_make_abbr(c);
    c->shirt_home = (uint8_t)rng_range(r, 2, KIT_COLORS - 1);
    do { c->shorts_home = (uint8_t)rng_range(r, 0, KIT_COLORS - 1); } while (c->shorts_home == c->shirt_home);
    do { c->shirt_away = (uint8_t)rng_range(r, 0, KIT_COLORS - 1); } while (c->shirt_away == c->shirt_home);
    c->shorts_away = c->shirt_home;
    c->logo_shape = (uint8_t)rng_range(r, 0, LOGO_SHAPES - 1);
    c->logo_c1 = c->shirt_home;
    c->logo_c2 = c->shorts_home;
    c->style = (uint8_t)rng_range(r, 0, STYLE_COUNT - 1);
    c->tier = (uint8_t)tier;

    static const Position layout[SQUAD_SIZE] = { POS_GK, POS_DEF, POS_DEF, POS_MID, POS_ATT, POS_DEF, POS_MID, POS_ATT };
    static const int numbers[SQUAD_SIZE] = { 1, 4, 5, 8, 9, 3, 6, 11 };
    for (int i = 0; i < SQUAD_SIZE; i++)
        player_generate(&c->squad[i], r, tier, layout[i], numbers[i]);
}

int club_overall(const ClubData *c)
{
    int sum = 0;
    for (int i = 0; i < STARTERS; i++) sum += player_overall(&c->squad[i]);
    return sum / STARTERS;
}

void database_generate(ClubData clubs[DB_CLUBS])
{
    Rng r = { 0xDEC1F007u };
    int local_i = 0, city_i = 0;
    for (int i = 0; i < DB_CLUBS; i++) {
        int tier = i / 8;
        int idx = tier <= TIER_COMMUNAL ? local_i++ : city_i++;
        club_generate(&clubs[i], &r, tier, idx);
        /* motif sans tirage aleatoire : la base reste identique aux versions precedentes */
        static const uint8_t patterns[8] = { 0, 1, 0, 2, 3, 0, 4, 5 };
        clubs[i].kit_pattern = patterns[(i * 5 + 3) % 8];
    }
}
