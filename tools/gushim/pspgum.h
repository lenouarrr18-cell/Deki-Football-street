#ifndef GUSHIM_PSPGUM_H
#define GUSHIM_PSPGUM_H
#include "pspgu.h"
#define GU_PROJECTION 0
#define GU_VIEW 1
#define GU_MODEL 2
#define GU_TEXTURE 3
void sceGumMatrixMode(int mode);
void sceGumLoadIdentity(void);
void sceGumLoadMatrix(const ScePspFMatrix4 *m);
void sceGumLookAt(ScePspFVector3 *eye, ScePspFVector3 *center, ScePspFVector3 *up);
void sceGumPerspective(float fovy, float aspect, float near, float far);
void sceGumRotateY(float angle);
void sceGumScale(const ScePspFVector3 *v);
void sceGumTranslate(const ScePspFVector3 *v);
void sceGumDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices);
#endif
