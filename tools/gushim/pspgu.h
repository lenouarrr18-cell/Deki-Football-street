/* Sous-ensemble de pspgu.h (memes valeurs que le PSPSDK) pour gushim.c. */
#ifndef GUSHIM_PSPGU_H
#define GUSHIM_PSPGU_H

typedef struct { float x, y, z; } ScePspFVector3;
typedef struct { float x, y, z, w; } ScePspFVector4;
typedef struct { ScePspFVector4 x, y, z, w; } ScePspFMatrix4;

#define GU_PI 3.141593f
#define GU_FALSE 0
#define GU_TRUE 1

#define GU_POINTS 0
#define GU_LINES 1
#define GU_LINE_STRIP 2
#define GU_TRIANGLES 3
#define GU_TRIANGLE_STRIP 4
#define GU_TRIANGLE_FAN 5
#define GU_SPRITES 6

#define GU_ALPHA_TEST 0
#define GU_DEPTH_TEST 1
#define GU_SCISSOR_TEST 2
#define GU_STENCIL_TEST 3
#define GU_BLEND 4
#define GU_CULL_FACE 5
#define GU_DITHER 6
#define GU_FOG 7
#define GU_CLIP_PLANES 8
#define GU_TEXTURE_2D 9
#define GU_LIGHTING 10
#define GU_LIGHT0 11
#define GU_LIGHT1 12
#define GU_LIGHT2 13
#define GU_LIGHT3 14

#define GU_TEXTURE_SHIFT(n) ((n) << 0)
#define GU_TEXTURE_8BIT GU_TEXTURE_SHIFT(1)
#define GU_TEXTURE_16BIT GU_TEXTURE_SHIFT(2)
#define GU_TEXTURE_32BITF GU_TEXTURE_SHIFT(3)
#define GU_COLOR_SHIFT(n) ((n) << 2)
#define GU_COLOR_8888 GU_COLOR_SHIFT(7)
#define GU_NORMAL_SHIFT(n) ((n) << 5)
#define GU_NORMAL_8BIT GU_NORMAL_SHIFT(1)
#define GU_NORMAL_16BIT GU_NORMAL_SHIFT(2)
#define GU_WEIGHT_SHIFT(n) ((n) << 9)
#define GU_WEIGHT_8BIT GU_WEIGHT_SHIFT(1)
#define GU_WEIGHT_16BIT GU_WEIGHT_SHIFT(2)
#define GU_WEIGHT_32BITF GU_WEIGHT_SHIFT(3)
#define GU_INDEX_SHIFT(n) ((n) << 11)
#define GU_INDEX_8BIT GU_INDEX_SHIFT(1)
#define GU_INDEX_16BIT GU_INDEX_SHIFT(2)
#define GU_WEIGHTS(n) ((((n) - 1) & 7) << 14)
#define GU_NORMAL_32BITF GU_NORMAL_SHIFT(3)
#define GU_VERTEX_SHIFT(n) ((n) << 7)
#define GU_VERTEX_16BIT GU_VERTEX_SHIFT(2)
#define GU_VERTEX_32BITF GU_VERTEX_SHIFT(3)
#define GU_TRANSFORM_3D (0 << 23)
#define GU_TRANSFORM_2D (1 << 23)

#define GU_PSM_5650 0
#define GU_PSM_5551 1
#define GU_PSM_4444 2
#define GU_PSM_8888 3
#define GU_PSM_T4 4
#define GU_PSM_T8 5

#define GU_FLAT 0
#define GU_SMOOTH 1

#define GU_NEAREST 0
#define GU_LINEAR 1
#define GU_REPEAT 0
#define GU_CLAMP 1

#define GU_TFX_MODULATE 0
#define GU_TFX_DECAL 1
#define GU_TFX_BLEND 2
#define GU_TFX_REPLACE 3
#define GU_TFX_ADD 4
#define GU_TCC_RGB 0
#define GU_TCC_RGBA 1

#define GU_ADD 0
#define GU_SRC_COLOR 0
#define GU_ONE_MINUS_SRC_COLOR 1
#define GU_SRC_ALPHA 2
#define GU_ONE_MINUS_SRC_ALPHA 3
#define GU_FIX 10

#define GU_NEVER 0
#define GU_ALWAYS 1
#define GU_EQUAL 2
#define GU_NOTEQUAL 3
#define GU_LESS 4
#define GU_LEQUAL 5
#define GU_GREATER 6
#define GU_GEQUAL 7

#define GU_COLOR_BUFFER_BIT 1
#define GU_STENCIL_BUFFER_BIT 2
#define GU_DEPTH_BUFFER_BIT 4

#define GU_DIRECTIONAL 0
#define GU_POINTLIGHT 1
#define GU_AMBIENT 1
#define GU_DIFFUSE 2
#define GU_SPECULAR 4
#define GU_AMBIENT_AND_DIFFUSE (GU_AMBIENT | GU_DIFFUSE)

#define GU_DIRECT 0

void sceGuInit(void);
void sceGuTerm(void);
void sceGuStart(int cid, void *list);
int sceGuFinish(void);
int sceGuSync(int mode, int what);
void *sceGuSwapBuffers(void);
void *sceGuGetMemory(int size);
int sceGuDisplay(int state);
void sceGuDrawBuffer(int psm, void *fbp, int fbw);
void sceGuDispBuffer(int width, int height, void *dispbp, int dispbw);
void sceGuDepthBuffer(void *zbp, int zbw);
void sceGuOffset(unsigned int x, unsigned int y);
void sceGuViewport(int cx, int cy, int width, int height);
void sceGuDepthRange(int near, int far);
void sceGuScissor(int x, int y, int w, int h);
void sceGuDepthFunc(int function);
void sceGuDepthMask(int mask);
void sceGuFog(float near, float far, unsigned int color);
void sceGuShadeModel(int mode);
void sceGuBlendFunc(int op, int src, int dest, unsigned int srcfix, unsigned int destfix);
void sceGuEnable(int state);
void sceGuDisable(int state);
void sceGuColor(unsigned int color);
void sceGuColorMaterial(int components);
void sceGuAmbient(unsigned int color);
void sceGuLight(int light, int type, int components, const ScePspFVector3 *position);
void sceGuLightColor(int light, int component, unsigned int color);
void sceGuClearColor(unsigned int color);
void sceGuClearDepth(unsigned int depth);
void sceGuClear(int flags);
void sceGuTexMode(int tpsm, int maxmips, int a2, int swizzle);
void sceGuTexFunc(int tfx, int tcc);
void sceGuTexFilter(int min, int mag);
void sceGuTexWrap(int u, int v);
void sceGuTexScale(float u, float v);
void sceGuTexOffset(float u, float v);
void sceGuTexImage(int mipmap, int width, int height, int tbw, const void *tbp);
void sceGuClutMode(unsigned int cpsm, unsigned int shift, unsigned int mask, unsigned int a3);
void sceGuClutLoad(int num_blocks, const void *cbp);
void sceGuBoneMatrix(unsigned int index, const ScePspFMatrix4 *matrix);
void sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices);

/* propre a l'emulation : image courante (0xAABBGGRR, 480 x 272) */
const unsigned int *gushim_framebuffer(void);
int gushim_save_ppm(const char *path);
#endif
