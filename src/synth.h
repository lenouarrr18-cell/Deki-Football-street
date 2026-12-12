/*
 * Synthetiseur sonore : tous les sons du jeu sont generes par calcul (aucun fichier audio,
 * donc aucune question de licence, §9.1). Module sans dependance PSP, teste sur PC.
 *
 * Les fonctions synth_play/synth_set_* sont appelees par le thread de jeu ;
 * synth_render est appelee par le thread audio. La communication passe par une file sans verrou.
 */
#ifndef DEKI_SYNTH_H
#define DEKI_SYNTH_H

#define SYNTH_RATE 44100

typedef enum {
    SFX_KICK,          /* frappe : tir ou passe appuyee */
    SFX_TOUCH,         /* controle, petite touche de balle */
    SFX_BOUNCE,        /* rebond sur un muret ou un poteau */
    SFX_WHISTLE,       /* coup de sifflet bref */
    SFX_WHISTLE_END,   /* triple coup de sifflet de fin */
    SFX_CHEER,         /* clameur du public */
    SFX_SKILL,         /* geste technique (souffle) */
    SFX_MENU_MOVE,
    SFX_MENU_OK,
    SFX_CHANT_CLAP,    /* tribune : clap-clap, clap-clap-clap (4.0) */
    SFX_CHANT_SING,    /* tribune : chant "o-le, o-le" a plusieurs voix (4.0) */
    SFX_CHANT_DRUMS,   /* tribune : tambours de tension et "al-lez !" (7.0, fin de match serree) */
    SFX_CHANT_WHISTLES,/* tribune : sifflets du public (7.0, equipe menee) */
    SFX_CHANT_VICTORY, /* tribune : chant de victoire sur tambour (7.0, large avance) */
    SFX_COUNT
} SfxId;

void synth_init(unsigned int seed);
/* strength 0..1, pan -1 (gauche) .. +1 (droite) */
void synth_play(SfxId id, float strength, float pan);
void synth_set_music(int on);                         /* 0 coupee, 1 menus, 2 match (plus discrete) */
void synth_set_crowd(float level);                    /* ambiance du public 0..1 (0 = coupee) */
void synth_set_volumes(int master, int music, int sfx); /* 0..10 chacun */
/* Remplit frames echantillons stereo 16 bits entrelaces (gauche, droite). */
void synth_render(short *stereo, int frames);

#endif
