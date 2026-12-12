#include <string.h>
#include <stddef.h>
#include "savefmt.h"

#define OPTIONS_V1_BYTES 9
#define OPTIONS_V2_BYTES 18
#define OPTIONS_V3_BYTES 19
#define OPTIONS_V4_BYTES 21
#define OPTIONS_V5_BYTES 22
#define OPTIONS_V6_BYTES 37
#define OPTIONS_V7_BYTES 55
#define OPTIONS_V8_BYTES 107

unsigned int crc32_bytes(const unsigned char *data, int len)
{
    unsigned int crc = 0xFFFFFFFFu;
    for (int i = 0; i < len; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static void put16(unsigned char *p, unsigned int v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void put32(unsigned char *p, unsigned int v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }
static unsigned int get16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned int get32(const unsigned char *p) { return get16(p) | (get16(p + 2) << 16); }

int blob_pack(unsigned char *buf, int cap, unsigned int version, const void *payload, int size)
{
    if (size < 0 || size > 0xFFFF || cap < SAVE_HEADER_BYTES + size) return 0;
    memcpy(buf + SAVE_HEADER_BYTES, payload, (size_t)size);
    buf[0] = 'D'; buf[1] = 'K'; buf[2] = 'F'; buf[3] = 'S';
    put16(buf + 4, version);
    put16(buf + 6, (unsigned int)size);
    put32(buf + 8, crc32_bytes(buf + SAVE_HEADER_BYTES, size));
    return SAVE_HEADER_BYTES + size;
}

int blob_unpack(const unsigned char *buf, int len, unsigned int max_version, unsigned int *version,
                const unsigned char **payload)
{
    if (len < SAVE_HEADER_BYTES) return -1;
    if (buf[0] != 'D' || buf[1] != 'K' || buf[2] != 'F' || buf[3] != 'S') return -1;
    unsigned int v = get16(buf + 4);
    int size = (int)get16(buf + 6);
    if (v < 1 || v > max_version) return -1;   /* version future inconnue */
    if (size > len - SAVE_HEADER_BYTES) return -1;   /* fichier tronque */
    if (crc32_bytes(buf + SAVE_HEADER_BYTES, size) != get32(buf + 8)) return -1;
    if (version) *version = v;
    *payload = buf + SAVE_HEADER_BYTES;
    return size;
}

static int in_range(int v, int lo, int hi, int fallback) { return (v < lo || v > hi) ? fallback : v; }

/* ---------- options ---------- */

#define ACH_COUNT_SAVE 17       /* nombre de succes (modes.h : ACH_COUNT) */

/* entier 16 bits borne (compteurs) */
static void put16c(unsigned char *p, int v) { put16(p, (unsigned int)(v < 0 ? 0 : v > 65535 ? 65535 : v)); }
static int get16i(const unsigned char *p) { return (int)get16(p); }

void options_default(Options *o)
{
    memset(o, 0, sizeof *o);
    settings_default(&o->exhibition);
    o->vol_master = 8;
    o->vol_music = 6;
    o->vol_sfx = 8;
    o->show_fps = 1;
    o->cam_distance = 2;
    o->cam_height = 2;
    o->cam_speed = 2;
    o->control_preset = 0;
    o->home_club = -1;
    o->away_club = -1;
    o->switch_mode = 1;
    o->show_radar = 1;
    o->replays = 1;
    o->tv = 1;
    o->crowd = 1;
    o->banner = 3;
    o->match_music = 1;
    o->div_level = 10;
    o->div_best = 10;
    o->div_club = -1;
}

int options_serialize(const Options *o, unsigned char *buf, int cap)
{
    unsigned char pl[OPTIONS_V8_BYTES];
    pl[0] = (unsigned char)o->exhibition.team_size;
    pl[1] = (unsigned char)o->exhibition.goal_type;
    pl[2] = (unsigned char)o->exhibition.duration_min;
    pl[3] = (unsigned char)o->exhibition.difficulty;
    pl[4] = (unsigned char)o->exhibition.surface;
    pl[5] = (unsigned char)o->vol_master;
    pl[6] = (unsigned char)o->vol_music;
    pl[7] = (unsigned char)o->vol_sfx;
    pl[8] = (unsigned char)(o->show_fps ? 1 : 0);
    /* ajouts de la version 2 */
    pl[9] = (unsigned char)o->exhibition.bounds;
    pl[10] = (unsigned char)(o->exhibition.fouls ? 1 : 0);
    pl[11] = (unsigned char)o->cam_distance;
    pl[12] = (unsigned char)o->cam_height;
    pl[13] = (unsigned char)o->cam_speed;
    pl[14] = (unsigned char)o->control_preset;
    pl[15] = (unsigned char)(o->tutorial_done ? 1 : 0);
    pl[16] = (unsigned char)(o->home_club + 1);
    pl[17] = (unsigned char)(o->away_club + 1);
    /* ajout de la version 3 */
    pl[18] = (unsigned char)o->switch_mode;
    /* ajouts de la version 4 */
    pl[19] = (unsigned char)(o->show_radar ? 1 : 0);
    pl[20] = (unsigned char)(o->replays ? 1 : 0);
    /* ajout de la version 5 */
    pl[21] = (unsigned char)(o->tv ? 1 : 0);
    /* ajouts de la version 6 */
    pl[22] = (unsigned char)(o->koth_best > 255 ? 255 : o->koth_best);
    pl[23] = (unsigned char)(o->tourney_wins > 255 ? 255 : o->tourney_wins);
    for (int k = 0; k < 4; k++) pl[24 + k] = (unsigned char)((unsigned int)o->challenge_day >> (8 * k));
    pl[28] = (unsigned char)o->challenge_done;
    pl[29] = (unsigned char)(o->challenge_total & 0xFF);
    pl[30] = (unsigned char)((o->challenge_total >> 8) & 0xFF);
    pl[31] = (unsigned char)o->stadium;
    pl[32] = (unsigned char)o->crowd;
    pl[33] = (unsigned char)o->banner;
    pl[34] = (unsigned char)(o->match_music ? 1 : 0);
    pl[35] = (unsigned char)o->exhibition.weather;
    pl[36] = (unsigned char)o->exhibition.modifiers;
    /* ajouts de la version 7 */
    pl[37] = (unsigned char)o->div_level;
    pl[38] = (unsigned char)o->div_played;
    pl[39] = (unsigned char)o->div_pts;
    pl[40] = (unsigned char)o->div_w;
    pl[41] = (unsigned char)o->div_d;
    pl[42] = (unsigned char)o->div_l;
    pl[43] = (unsigned char)(o->div_gf > 255 ? 255 : o->div_gf);
    pl[44] = (unsigned char)(o->div_ga > 255 ? 255 : o->div_ga);
    pl[45] = (unsigned char)o->div_best;
    pl[46] = (unsigned char)(o->div_titles > 255 ? 255 : o->div_titles);
    pl[47] = (unsigned char)(o->div_seasons & 0xFF);
    pl[48] = (unsigned char)((o->div_seasons >> 8) & 0xFF);
    pl[49] = (unsigned char)(o->div_club + 1);
    pl[50] = (unsigned char)o->pass_assist;
    pl[51] = (unsigned char)o->shot_assist;
    for (int k = 0; k < 3; k++) pl[52 + k] = (unsigned char)((unsigned int)o->div_results >> (8 * k));
    /* ajouts de la version 8 */
    pl[55] = (unsigned char)(o->exhibition.offside ? 1 : 0);
    const int st[6] = { o->stat_matches, o->stat_w, o->stat_d, o->stat_l, o->stat_gf, o->stat_ga };
    for (int k = 0; k < 6; k++) put16c(pl + 56 + 2 * k, st[k]);
    pl[68] = (unsigned char)(o->stat_best_win > 255 ? 255 : o->stat_best_win);
    for (int k = 0; k < 4; k++) pl[69 + k] = (unsigned char)(o->achievements >> (8 * k));
    pl[73] = (unsigned char)o->ball_style;
    pl[74] = (unsigned char)(o->cup_wins > 255 ? 255 : o->cup_wins);
    for (int k = 0; k < SQUAD_SIZE; k++) {
        put16c(pl + 75 + 2 * k, o->div_goals[k]);
        put16c(pl + 91 + 2 * k, o->div_assists[k]);
    }
    return blob_pack(buf, cap, OPTIONS_VERSION, pl, OPTIONS_V8_BYTES);
}

int options_deserialize(Options *o, const unsigned char *buf, int len)
{
    unsigned int version;
    const unsigned char *pl;
    int size = blob_unpack(buf, len, OPTIONS_VERSION, &version, &pl);
    if (size < OPTIONS_V1_BYTES) return 0;
    if (version >= 2 && size < OPTIONS_V2_BYTES) return 0;
    if (version >= 3 && size < OPTIONS_V3_BYTES) return 0;
    if (version >= 4 && size < OPTIONS_V4_BYTES) return 0;
    if (version >= 5 && size < OPTIONS_V5_BYTES) return 0;
    if (version >= 6 && size < OPTIONS_V6_BYTES) return 0;
    if (version >= 7 && size < OPTIONS_V7_BYTES) return 0;
    if (version >= 8 && size < OPTIONS_V8_BYTES) return 0;

    Options d;
    options_default(&d);
    *o = d;
    o->exhibition.team_size = in_range(pl[0], MIN_TEAM_SIZE, MAX_TEAM_SIZE, d.exhibition.team_size);
    o->exhibition.goal_type = (GoalType)in_range(pl[1], 0, 1, d.exhibition.goal_type);
    o->exhibition.duration_min = in_range(pl[2], 1, 15, d.exhibition.duration_min);
    o->exhibition.difficulty = (Difficulty)in_range(pl[3], 0, DIFF_COUNT - 1, d.exhibition.difficulty);
    o->exhibition.surface = (Surface)in_range(pl[4], 0, SURFACE_COUNT - 1, d.exhibition.surface);
    o->vol_master = in_range(pl[5], 0, 10, d.vol_master);
    o->vol_music = in_range(pl[6], 0, 10, d.vol_music);
    o->vol_sfx = in_range(pl[7], 0, 10, d.vol_sfx);
    o->show_fps = pl[8] ? 1 : 0;
    if (version >= 2) {
        o->exhibition.bounds = (Bounds)in_range(pl[9], 0, 1, d.exhibition.bounds);
        o->exhibition.fouls = pl[10] ? 1 : 0;
        o->cam_distance = in_range(pl[11], 0, 4, d.cam_distance);
        o->cam_height = in_range(pl[12], 0, 4, d.cam_height);
        o->cam_speed = in_range(pl[13], 0, 4, d.cam_speed);
        o->control_preset = in_range(pl[14], 0, 1, d.control_preset);
        o->tutorial_done = pl[15] ? 1 : 0;
        o->home_club = in_range(pl[16], 0, DB_CLUBS + CUSTOM_CLUBS, 0) - 1;
        o->away_club = in_range(pl[17], 0, DB_CLUBS + CUSTOM_CLUBS, 0) - 1;
    }
    if (version >= 3) o->switch_mode = in_range(pl[18], 0, 2, d.switch_mode);
    if (version >= 4) {
        o->show_radar = pl[19] ? 1 : 0;
        o->replays = pl[20] ? 1 : 0;
    }
    if (version >= 5) o->tv = pl[21] ? 1 : 0;
    if (version >= 6) {
        o->koth_best = pl[22];
        o->tourney_wins = pl[23];
        o->challenge_day = (int)((unsigned int)pl[24] | (unsigned int)pl[25] << 8 | (unsigned int)pl[26] << 16 |
                                 (unsigned int)(pl[27] & 0x7F) << 24);
        o->challenge_done = pl[28] & 7;
        o->challenge_total = pl[29] | pl[30] << 8;
        o->stadium = in_range(pl[31], 0, STADIUM_THEMES - 1, d.stadium);
        o->crowd = in_range(pl[32], 0, 2, d.crowd);
        o->banner = in_range(pl[33], 0, KIT_COLORS - 1, d.banner);
        o->match_music = pl[34] ? 1 : 0;
        o->exhibition.weather = in_range(pl[35], 0, WEATHER_COUNT - 1, 0);
        o->exhibition.modifiers = pl[36] & ((1 << MOD_COUNT_BITS) - 1);
    }
    if (version >= 7) {
        o->div_level = in_range(pl[37], 1, 10, d.div_level);
        o->div_played = in_range(pl[38], 0, 10, 0);
        o->div_w = in_range(pl[40], 0, o->div_played, 0);
        o->div_d = in_range(pl[41], 0, o->div_played - o->div_w, 0);
        o->div_l = o->div_played - o->div_w - o->div_d;
        o->div_pts = o->div_w * 3 + o->div_d;
        o->div_gf = pl[43];
        o->div_ga = pl[44];
        o->div_best = in_range(pl[45], 1, 10, d.div_best);
        if (o->div_best > o->div_level) o->div_best = o->div_level;
        o->div_titles = pl[46];
        o->div_seasons = pl[47] | pl[48] << 8;
        o->div_club = in_range(pl[49], 0, DB_CLUBS + CUSTOM_CLUBS, 0) - 1;
        o->pass_assist = in_range(pl[50], 0, 2, d.pass_assist);
        o->shot_assist = in_range(pl[51], 0, 1, d.shot_assist);
        o->div_results = (int)(((unsigned int)pl[52] | (unsigned int)pl[53] << 8 | (unsigned int)pl[54] << 16) &
                               ((1u << (2 * o->div_played)) - 1u));
    }
    if (version >= 8) {
        o->exhibition.offside = pl[55] ? 1 : 0;
        o->stat_matches = get16i(pl + 56);
        o->stat_w = in_range(get16i(pl + 58), 0, o->stat_matches, 0);
        o->stat_d = in_range(get16i(pl + 60), 0, o->stat_matches - o->stat_w, 0);
        o->stat_l = o->stat_matches - o->stat_w - o->stat_d;
        o->stat_gf = get16i(pl + 64);
        o->stat_ga = get16i(pl + 66);
        o->stat_best_win = pl[68];
        o->achievements = ((unsigned int)pl[69] | (unsigned int)pl[70] << 8 | (unsigned int)pl[71] << 16 |
                           (unsigned int)pl[72] << 24) & ((1u << ACH_COUNT_SAVE) - 1u);
        o->ball_style = in_range(pl[73], 0, 3, 0);
        o->cup_wins = pl[74];
        for (int k = 0; k < SQUAD_SIZE; k++) {
            o->div_goals[k] = get16i(pl + 75 + 2 * k);
            o->div_assists[k] = get16i(pl + 91 + 2 * k);
        }
    }
    return 1;
}

/* ---------- clubs ---------- */

static void fix_string(char *s, int n)
{
    s[n - 1] = 0;
    for (int i = 0; i < n && s[i]; i++)
        if ((unsigned char)s[i] < 0x20) s[i] = ' ';
}

void club_sanitize(ClubData *c)
{
    fix_string(c->name, CLUB_NAME_LEN);
    c->abbr[3] = 0;
    c->shirt_home %= KIT_COLORS; c->shorts_home %= KIT_COLORS;
    c->shirt_away %= KIT_COLORS; c->shorts_away %= KIT_COLORS;
    c->logo_shape %= LOGO_SHAPES; c->logo_c1 %= KIT_COLORS; c->logo_c2 %= KIT_COLORS;
    c->style %= STYLE_COUNT;
    c->kit_pattern %= KIT_PATTERNS;
    c->tier %= TIER_COUNT;
    for (int i = 0; i < SQUAD_SIZE; i++) {
        PlayerData *p = &c->squad[i];
        fix_string(p->name, NAME_LEN);
        p->position %= POS_COUNT;
        p->personality %= PERS_COUNT;
        p->skin %= SKIN_TONES;
        p->hair %= HAIR_STYLES;
        p->foot &= 1;
        p->accessory %= 3;
        for (int a = 0; a < ATTR_COUNT; a++)
            p->attr[a] = (uint8_t)in_range(p->attr[a], 1, 99, 50);
    }
}

int clubs_serialize(const CustomClubs *c, unsigned char *buf, int cap)
{
    return blob_pack(buf, cap, CLUBS_VERSION, c, (int)sizeof *c);
}

int clubs_deserialize(CustomClubs *c, const unsigned char *buf, int len)
{
    const unsigned char *pl;
    if (blob_unpack(buf, len, CLUBS_VERSION, NULL, &pl) != (int)sizeof *c) return 0;
    memcpy(c, pl, sizeof *c);
    if (c->count > CUSTOM_CLUBS) c->count = CUSTOM_CLUBS;
    for (int i = 0; i < c->count; i++) club_sanitize(&c->clubs[i]);
    return 1;
}

/* ---------- carrieres ---------- */

int career_serialize(const Career *c, unsigned char *buf, int cap)
{
    return blob_pack(buf, cap, CAREER_VERSION, c, (int)sizeof *c);
}

static void pc_sanitize(PlayerCareer *pc)
{
    if (pc->form < 1 || pc->form > 5) pc->form = 3;
    if (pc->fitness > 100) pc->fitness = 100;
    if (pc->morale > 100) pc->morale = 60;
    if (pc->injury > 20) pc->injury = 0;
    if (pc->suspension > 5) pc->suspension = 0;
    if (pc->focus > ATTR_COUNT) pc->focus = 0;
    if (pc->contract > 6) pc->contract = 2;
}

static void player_sanitize(PlayerData *p)
{
    fix_string(p->name, NAME_LEN);
    if (!p->name[0]) { memset(p, 0, sizeof *p); return; }   /* place libre */
    p->position %= POS_COUNT;
    p->personality %= PERS_COUNT;
    p->skin %= SKIN_TONES;
    p->hair %= HAIR_STYLES;
    p->foot &= 1;
    p->accessory %= 3;
    for (int a = 0; a < ATTR_COUNT; a++) p->attr[a] = (uint8_t)in_range(p->attr[a], 1, 99, 50);
}

int career_deserialize(Career *c, const unsigned char *buf, int len)
{
    const unsigned char *pl;
    unsigned int v = 0;
    int size = blob_unpack(buf, len, CAREER_VERSION, &v, &pl);
    if (v == CAREER_VERSION && size == (int)sizeof *c) memcpy(c, pl, sizeof *c);
    else if (v == 2 && size == (int)offsetof(Career, ext)) {
        /* version 2 (8.x) : meme structure sans le bloc ext de la 9.0 */
        memcpy(c, pl, offsetof(Career, ext));
        memset(&c->ext, 0, sizeof c->ext);
    } else return 0;
    if (c->ext.ambition >= AMB_COUNT) c->ext.ambition = AMB_NONE;
    if (c->ext.request_cd > 9) c->ext.request_cd = 0;
    if ((c->ext.pad[0] & 3) > PRESS_TONES) c->ext.pad[0] = 0;   /* conference de presse (9.1) */
    c->ext.pad[1] = c->ext.pad[1] ? 1 : 0;
    if (c->ext.pad[2] > 19) c->ext.pad[2] = 10;   /* concurrent au poste (11.0) */
    /* garde-fous : une valeur incoherente ne doit jamais faire planter le jeu */
    if (c->mode > CAREER_PLAYER || c->phase > PHASE_RETIRED || c->club >= WORLD_CLUBS) return 0;
    if (c->week > SEASON_WEEKS || c->avatar >= SQUAD_SIZE || c->captain >= SQUAD_SIZE) return 0;
    int per_div[DIVISIONS] = { 0 };
    for (int i = 0; i < WORLD_CLUBS; i++) {
        if (c->cs[i].division >= DIVISIONS || c->cs[i].rival >= WORLD_CLUBS) return 0;
        per_div[c->cs[i].division]++;
    }
    for (int d = 0; d < DIVISIONS; d++) if (per_div[d] != DIV_CLUBS) return 0;
    for (int i = 0; i < DIV_CLUBS; i++) if (c->cup_teams[i] >= WORLD_CLUBS) return 0;
    if (c->training >= TRAIN_COUNT) c->training = TRAIN_BALANCED;
    if (c->difficulty >= DIFF_COUNT) c->difficulty = 1;
    if (c->formation >= FORMATION_COUNT) c->formation = 0;
    if (c->mentality > 2) c->mentality = 1;
    if (c->intensity > 2) c->intensity = 1;
    if (c->status >= STATUS_COUNT) c->status = STATUS_ROTATION;
    for (int t = 0; t < TAKER_COUNT; t++) if (c->takers[t] > SQUAD_SIZE) c->takers[t] = 0;
    for (int f = 0; f < FAC_COUNT; f++) if (c->facilities[f] > 3) c->facilities[f] = 3;
    for (int s = 0; s < STAFF_COUNT; s++) if (c->staff[s] > 3) c->staff[s] = 3;
    if (c->inbox_count > INBOX_SIZE) c->inbox_count = INBOX_SIZE;
    if (c->history_count > HISTORY_MAX) c->history_count = HISTORY_MAX;
    if (c->result_count > SEASON_WEEKS) c->result_count = SEASON_WEEKS;
    if (c->offer_count > MAX_OFFERS) c->offer_count = MAX_OFFERS;
    if (c->prospect_count > PROSPECTS) c->prospect_count = PROSPECTS;
    if (c->youth_count > YOUTH_INTAKE) c->youth_count = YOUTH_INTAKE;
    if (c->intl_round > 3) c->intl_round = 3;
    if (c->scout_region > 4) c->scout_region = 0;
    for (int i = 0; i < c->offer_count; i++) {
        c->offers[i].club %= WORLD_CLUBS;
        if (c->offers[i].kind > OFFER_JOB) c->offers[i].kind = OFFER_EXTENSION;
        if (c->offers[i].arg >= SQUAD_SIZE && c->offers[i].kind == OFFER_BID) c->offers[i].arg = 0;
    }
    for (int i = 0; i < c->result_count; i++) c->results[i].opp %= WORLD_CLUBS;
    for (int i = 0; i < c->history_count; i++) c->history[i].club %= WORLD_CLUBS;
    for (int i = 0; i < INBOX_SIZE; i++) fix_string(c->inbox[i].text, MSG_LEN);
    if (c->event_id > 64) c->event_id = 0;
    for (int i = 0; i < WORLD_CLUBS; i++) {
        club_sanitize(&c->clubs[i]);
        for (int k = 0; k < SQUAD_SIZE; k++) pc_sanitize(&c->pc[i][k]);
    }
    for (int k = 0; k < RESERVE_SIZE; k++) { player_sanitize(&c->reserve[k]); pc_sanitize(&c->reserve_pc[k]); }
    for (int k = 0; k < FREE_AGENTS; k++) { player_sanitize(&c->free_agents[k]); pc_sanitize(&c->free_pc[k]); }
    for (int k = 0; k < PROSPECTS; k++) player_sanitize(&c->prospects[k]);
    for (int k = 0; k < YOUTH_INTAKE; k++) player_sanitize(&c->youth[k]);
    return 1;
}

/* Carriere de la version 1 (jeu 1.x et 2.x), convertie a la lecture. */
typedef struct { uint8_t played, won, drawn, lost, gf, ga, pts, alive; } StandingV1;
typedef struct { uint8_t opp, gf, ga, pens; } MatchRecordV1;
typedef struct {
    uint8_t mode, tier, format, num_teams, round, num_rounds, result, season;
    uint8_t training, difficulty, avatar, trophies, best_tier, history_count, pad[2];
    int32_t money;
    uint32_t seed;
    uint16_t xp, attr_points, matches, goals, assists, rating_sum, season_goals, objective_goals;
    ClubData clubs[8];
    StandingV1 table[8];
    PlayerData market[6];
    uint8_t market_taken[6], pad2[2];
    MatchRecordV1 history[8];
} CareerV1;
typedef char check_v1_size[(sizeof(CareerV1) == 2984) ? 1 : -1];

int career_deserialize_legacy(Career *c, const unsigned char *buf, int len)
{
    const unsigned char *pl;
    unsigned int v = 0;
    static CareerV1 o;
    if (blob_unpack(buf, len, 1, &v, &pl) != (int)sizeof o || v != 1) return 0;
    memcpy(&o, pl, sizeof o);
    if (o.mode > 1 || o.tier >= TIER_COUNT || o.avatar >= SQUAD_SIZE) return 0;
    club_sanitize(&o.clubs[0]);
    CareerLegacy l;
    memset(&l, 0, sizeof l);
    l.mode = o.mode; l.tier = o.tier; l.season = o.season; l.money = o.money; l.trophies = o.trophies;
    l.difficulty = o.difficulty > 2 ? 1 : o.difficulty; l.avatar = o.avatar; l.seed = o.seed ? o.seed : 1;
    l.xp = o.xp; l.attr_points = o.attr_points; l.matches = o.matches; l.goals = o.goals; l.assists = o.assists;
    l.rating_sum = o.rating_sum;
    l.club = o.clubs[0];
    career_from_legacy(c, &l);
    return 1;
}
