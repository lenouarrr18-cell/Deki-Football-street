#include <string.h>
#include "savefmt.h"

#define OPTIONS_V1_BYTES 9
#define OPTIONS_V2_BYTES 18
#define OPTIONS_V3_BYTES 19
#define OPTIONS_V4_BYTES 21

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
}

int options_serialize(const Options *o, unsigned char *buf, int cap)
{
    unsigned char pl[OPTIONS_V4_BYTES];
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
    return blob_pack(buf, cap, OPTIONS_VERSION, pl, OPTIONS_V4_BYTES);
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

    Options d;
    options_default(&d);
    *o = d;
    o->exhibition.team_size = in_range(pl[0], MIN_TEAM_SIZE, MAX_TEAM_SIZE, d.exhibition.team_size);
    o->exhibition.goal_type = (GoalType)in_range(pl[1], 0, 1, d.exhibition.goal_type);
    o->exhibition.duration_min = in_range(pl[2], 1, 15, d.exhibition.duration_min);
    o->exhibition.difficulty = (Difficulty)in_range(pl[3], 0, 2, d.exhibition.difficulty);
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

int career_deserialize(Career *c, const unsigned char *buf, int len)
{
    const unsigned char *pl;
    if (blob_unpack(buf, len, CAREER_VERSION, NULL, &pl) != (int)sizeof *c) return 0;
    memcpy(c, pl, sizeof *c);
    /* garde-fous : une valeur incoherente ne doit jamais faire planter le jeu */
    if (c->mode > CAREER_PLAYER || c->tier >= TIER_COUNT || c->format > FORMAT_LEAGUE) return 0;
    if (c->num_teams < 2 || c->num_teams > CAREER_TEAMS || c->num_rounds > CAREER_TEAMS) return 0;
    if (c->round > c->num_rounds || c->avatar >= SQUAD_SIZE || c->result > STAGE_FINISHED) return 0;
    if (c->training >= TRAIN_COUNT) c->training = TRAIN_BALANCED;
    if (c->difficulty > 2) c->difficulty = 1;
    if (c->history_count > 8) c->history_count = 8;
    for (int i = 0; i < CAREER_TEAMS; i++) club_sanitize(&c->clubs[i]);
    for (int i = 0; i < MARKET_SIZE; i++) {
        c->market[i].name[NAME_LEN - 1] = 0;
        c->market[i].position %= POS_COUNT;
    }
    for (int i = 0; i < c->history_count; i++)
        if (c->history[i].opp >= c->num_teams) c->history[i].opp = 1;
    return 1;
}
