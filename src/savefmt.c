#include "savefmt.h"

#define HEADER_BYTES 12
#define PAYLOAD_BYTES 9

void options_default(Options *o)
{
    settings_default(&o->exhibition);
    o->vol_master = 8;
    o->vol_music = 6;
    o->vol_sfx = 8;
    o->show_fps = 1;
}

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

int options_serialize(const Options *o, unsigned char *buf, int cap)
{
    if (cap < HEADER_BYTES + PAYLOAD_BYTES) return 0;
    unsigned char *pl = buf + HEADER_BYTES;
    pl[0] = (unsigned char)o->exhibition.team_size;
    pl[1] = (unsigned char)o->exhibition.goal_type;
    pl[2] = (unsigned char)o->exhibition.duration_min;
    pl[3] = (unsigned char)o->exhibition.difficulty;
    pl[4] = (unsigned char)o->exhibition.surface;
    pl[5] = (unsigned char)o->vol_master;
    pl[6] = (unsigned char)o->vol_music;
    pl[7] = (unsigned char)o->vol_sfx;
    pl[8] = (unsigned char)(o->show_fps ? 1 : 0);
    buf[0] = 'D'; buf[1] = 'K'; buf[2] = 'F'; buf[3] = 'S';
    put16(buf + 4, OPTIONS_VERSION);
    put16(buf + 6, PAYLOAD_BYTES);
    put32(buf + 8, crc32_bytes(pl, PAYLOAD_BYTES));
    return HEADER_BYTES + PAYLOAD_BYTES;
}

static int in_range(int v, int lo, int hi, int fallback)
{
    return (v < lo || v > hi) ? fallback : v;
}

int options_deserialize(Options *o, const unsigned char *buf, int len)
{
    if (len < HEADER_BYTES) return 0;
    if (buf[0] != 'D' || buf[1] != 'K' || buf[2] != 'F' || buf[3] != 'S') return 0;
    unsigned int version = get16(buf + 4);
    unsigned int size = get16(buf + 6);
    if (version < 1 || version > OPTIONS_VERSION) return 0;   /* version future inconnue */
    if (size < PAYLOAD_BYTES || (int)size > len - HEADER_BYTES) return 0;
    const unsigned char *pl = buf + HEADER_BYTES;
    if (crc32_bytes(pl, size) != get32(buf + 8)) return 0;

    Options d;
    options_default(&d);
    o->exhibition.team_size = in_range(pl[0], MIN_TEAM_SIZE, MAX_TEAM_SIZE, d.exhibition.team_size);
    o->exhibition.goal_type = (GoalType)in_range(pl[1], 0, 1, d.exhibition.goal_type);
    o->exhibition.duration_min = in_range(pl[2], 1, 15, d.exhibition.duration_min);
    o->exhibition.difficulty = (Difficulty)in_range(pl[3], 0, 2, d.exhibition.difficulty);
    o->exhibition.surface = (Surface)in_range(pl[4], 0, SURFACE_COUNT - 1, d.exhibition.surface);
    o->vol_master = in_range(pl[5], 0, 10, d.vol_master);
    o->vol_music = in_range(pl[6], 0, 10, d.vol_music);
    o->vol_sfx = in_range(pl[7], 0, 10, d.vol_sfx);
    o->show_fps = pl[8] ? 1 : 0;
    return 1;
}
