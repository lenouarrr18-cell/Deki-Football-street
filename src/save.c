/*
 * Ecriture des options sur la carte memoire.
 * Procedure sure : on ecrit OPTIONS.TMP, on le relit pour verifier, puis on remplace OPTIONS.BIN
 * en gardant l'ancienne version dans OPTIONS.BAK. Au chargement, OPTIONS.BAK sert de secours.
 *
 * Provisoire : la sauvegarde complete des carrieres (Phase 5) passera par l'utilitaire
 * de sauvegarde officiel de la PSP (icone, nom dans le menu de la console).
 */
#include <pspiofilemgr.h>
#include "save.h"

#define SAVE_DIR  "ms0:/PSP/SAVEDATA/DEKIFS00000"
#define SAVE_FILE SAVE_DIR "/OPTIONS.BIN"
#define SAVE_TMP  SAVE_DIR "/OPTIONS.TMP"
#define SAVE_BAK  SAVE_DIR "/OPTIONS.BAK"

static int read_file(const char *path, unsigned char *buf, int cap)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return -1;
    int n = sceIoRead(fd, buf, cap);
    sceIoClose(fd);
    return n;
}

static SaveResult load_from(const char *path, Options *o)
{
    unsigned char buf[OPTIONS_MAX_BYTES];
    int n = read_file(path, buf, sizeof buf);
    if (n < 0) return SAVE_NONE;
    return options_deserialize(o, buf, n) ? SAVE_OK : SAVE_INVALID;
}

SaveResult save_load_options(Options *o)
{
    options_default(o);
    SaveResult r = load_from(SAVE_FILE, o);
    if (r == SAVE_OK) return SAVE_OK;
    if (load_from(SAVE_BAK, o) == SAVE_OK) return SAVE_OK;
    options_default(o);
    return r;
}

SaveResult save_write_options(const Options *o)
{
    unsigned char buf[OPTIONS_MAX_BYTES], check[OPTIONS_MAX_BYTES];
    int n = options_serialize(o, buf, sizeof buf);
    if (n <= 0) return SAVE_WRITE_ERROR;

    sceIoMkdir("ms0:/PSP", 0777);
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceIoMkdir(SAVE_DIR, 0777);

    SceUID fd = sceIoOpen(SAVE_TMP, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return SAVE_WRITE_ERROR;
    int w = sceIoWrite(fd, buf, n);
    sceIoClose(fd);
    if (w != n) { sceIoRemove(SAVE_TMP); return SAVE_WRITE_ERROR; }   /* carte pleine ? */

    /* verification par relecture avant de toucher a l'ancienne sauvegarde */
    Options verify;
    int r = read_file(SAVE_TMP, check, sizeof check);
    if (r != n || !options_deserialize(&verify, check, r)) { sceIoRemove(SAVE_TMP); return SAVE_WRITE_ERROR; }

    sceIoRemove(SAVE_BAK);
    sceIoRename(SAVE_FILE, SAVE_BAK);
    if (sceIoRename(SAVE_TMP, SAVE_FILE) < 0) return SAVE_WRITE_ERROR;
    return SAVE_OK;
}
