/* Emulation PC minimale des en-tetes PSPSDK utilises par render.c (captures d'ecran, voir gushim.c). */
#ifndef GUSHIM_PSPKERNEL_H
#define GUSHIM_PSPKERNEL_H
void sceKernelDcacheWritebackAll(void);
void sceKernelDcacheWritebackRange(const void *p, unsigned int size);
#endif
