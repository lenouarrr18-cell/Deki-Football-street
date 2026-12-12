#ifndef DEKI_AUDIO_H
#define DEKI_AUDIO_H

/* Demarre la sortie audio PSP ; le son est produit par synth.c dans le thread audio. */
void audio_init(unsigned int seed);
void audio_shutdown(void);

#endif
