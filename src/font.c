/* Mesure et decodage du texte pour les polices lissees (sans dependance PSP). */
#include "font.h"

unsigned int font_next_cp(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned int cp = p[0];
    int len = 1;
    if (cp >= 0xC0 && cp < 0xE0 && p[1]) { cp = ((cp & 0x1F) << 6) | (p[1] & 0x3F); len = 2; }
    else if (cp >= 0xE0 && cp < 0xF0 && p[1] && p[2]) { cp = ((cp & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); len = 3; }
    else if (cp >= 0xF0 && p[1] && p[2] && p[3]) { cp = '?'; len = 4; }
    *s += len;
    return cp;
}

int font_index(unsigned int cp)
{
    if (cp >= 32 && cp < 127) return (int)cp - 32;
    for (int i = 95; i < FONT_GLYPHS; i++)
        if (font_codes[i] == cp) return i;
    switch (cp) {   /* equivalents sans accent */
    case 0x2019: case 0x2018: return '\'' - 32;
    default: return '?' - 32;
    }
}

const FontFace *font_face(int scale, float *factor)
{
    if (scale <= 1) { *factor = 1.0f; return &font_small; }
    *factor = (8.0f * (float)scale) / (float)font_large.cap;
    return &font_large;
}

int font_text_width(const char *s, int scale)
{
    float f;
    const FontFace *face = font_face(scale, &f);
    int adv4 = 0;
    while (*s) adv4 += face->glyphs[font_index(font_next_cp(&s))].adv4;
    return (int)(adv4 * f / 4.0f + 0.5f);
}
