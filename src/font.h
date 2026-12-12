/*
 * Polices lissees (Inter, SIL Open Font License 1.1), generees par scripts/make_font.py.
 * Sans dependance PSP : les tests utilisent exactement les memes largeurs que le jeu.
 * Echelle d'affichage (comme l'ancienne police 8x8) : la hauteur des majuscules vaut 8 * scale pixels ;
 * scale 1 utilise la petite police, scale >= 2 la grande police (gras italique) mise a l'echelle.
 */
#ifndef DEKI_FONT_H
#define DEKI_FONT_H

#define FONT_GLYPHS 148

typedef struct {
    unsigned short x, y;        /* position dans la planche */
    unsigned char w, h;
    signed char ox, oy;         /* decalage du coin haut-gauche par rapport au point de base */
    unsigned char adv4;         /* avance horizontale x 4 */
} FontGlyph;

typedef struct {
    const unsigned char *tex;   /* 4 bits d'alpha par pixel, pixel de gauche dans les bits bas */
    const FontGlyph *glyphs;
    int tex_w, tex_h, em, cap;  /* taille de la planche, taille em et hauteur des majuscules (px) */
} FontFace;

extern const unsigned short font_codes[FONT_GLYPHS];
extern const FontFace font_small, font_large;

/* Decode le caractere UTF-8 suivant et avance *s. */
unsigned int font_next_cp(const char **s);
/* Indice du glyphe d'un caractere (point d'interrogation si absent). */
int font_index(unsigned int cp);
/* Police et facteur d'agrandissement pour une echelle d'affichage. */
const FontFace *font_face(int scale, float *factor);
/* Largeur en pixels d'un texte a une echelle donnee. */
int font_text_width(const char *s, int scale);

#endif
