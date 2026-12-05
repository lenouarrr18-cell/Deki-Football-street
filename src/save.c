/*
 * Ecriture sur la carte memoire (ms0:/PSP/SAVEDATA/DEKIFS00000).
 * Procedure sure pour chaque fichier : on ecrit NOM.TMP, on le relit et on le valide,
 * puis on remplace NOM.BIN en gardant l'ancienne version dans NOM.BAK.
 * Au chargement, NOM.BAK sert de secours si NOM.BIN est absent ou corrompu.
 */
#include <pspiofilemgr.h>
#include <stdio.h>
#include "save.h"

#define SAVE_DIR "ms0:/PSP/SAVEDATA/DEKIFS00000"

typedef int (*Validator)(void *obj, const unsigned char *buf, int len);

static unsigned char io_buf[CAREER_MAX_BYTES > CLUBS_MAX_BYTES ? CAREER_MAX_BYTES : CLUBS_MAX_BYTES];
static unsigned char check_buf[sizeof io_buf];

static void path_of(char *out, int n, const char *name, const char *ext)
{
    snprintf(out, n, SAVE_DIR "/%s.%s", name, ext);
}

static int read_file(const char *path, unsigned char *buf, int cap)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return -1;
    int n = sceIoRead(fd, buf, cap);
    sceIoClose(fd);
    return n;
}

static SaveResult load_named(const char *name, Validator v, void *obj)
{
    char path[96];
    path_of(path, sizeof path, name, "BIN");
    int n = read_file(path, io_buf, sizeof io_buf);
    SaveResult r = n < 0 ? SAVE_NONE : (v(obj, io_buf, n) ? SAVE_OK : SAVE_INVALID);
    if (r == SAVE_OK) return r;
    path_of(path, sizeof path, name, "BAK");
    n = read_file(path, io_buf, sizeof io_buf);
    if (n >= 0 && v(obj, io_buf, n)) return SAVE_OK;
    return r;
}

static SaveResult write_named(const char *name, const unsigned char *data, int n, Validator v, void *scratch)
{
    char tmp[96], bin[96], bak[96];
    if (n <= 0) return SAVE_WRITE_ERROR;
    path_of(tmp, sizeof tmp, name, "TMP");
    path_of(bin, sizeof bin, name, "BIN");
    path_of(bak, sizeof bak, name, "BAK");

    sceIoMkdir("ms0:/PSP", 0777);
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceIoMkdir(SAVE_DIR, 0777);

    SceUID fd = sceIoOpen(tmp, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return SAVE_WRITE_ERROR;
    int w = sceIoWrite(fd, data, n);
    sceIoClose(fd);
    if (w != n) { sceIoRemove(tmp); return SAVE_WRITE_ERROR; }   /* carte pleine ? */

    /* verification par relecture avant de toucher a l'ancienne sauvegarde */
    int r = read_file(tmp, check_buf, sizeof check_buf);
    if (r != n || !v(scratch, check_buf, r)) { sceIoRemove(tmp); return SAVE_WRITE_ERROR; }

    sceIoRemove(bak);
    sceIoRename(bin, bak);
    if (sceIoRename(tmp, bin) < 0) return SAVE_WRITE_ERROR;
    return SAVE_OK;
}

/* ---------- options ---------- */

static int v_options(void *o, const unsigned char *b, int n) { return options_deserialize((Options *)o, b, n); }

SaveResult save_load_options(Options *o)
{
    SaveResult r = load_named("OPTIONS", v_options, o);
    if (r != SAVE_OK) options_default(o);
    return r;
}

SaveResult save_write_options(const Options *o)
{
    unsigned char buf[OPTIONS_MAX_BYTES];
    Options scratch;
    return write_named("OPTIONS", buf, options_serialize(o, buf, sizeof buf), v_options, &scratch);
}

/* ---------- clubs ---------- */

static CustomClubs clubs_scratch;
static int v_clubs(void *o, const unsigned char *b, int n) { return clubs_deserialize((CustomClubs *)o, b, n); }

SaveResult save_load_clubs(CustomClubs *c)
{
    SaveResult r = load_named("CLUBS", v_clubs, c);
    if (r != SAVE_OK) c->count = 0;
    return r;
}

SaveResult save_write_clubs(const CustomClubs *c)
{
    static unsigned char buf[CLUBS_MAX_BYTES];
    return write_named("CLUBS", buf, clubs_serialize(c, buf, sizeof buf), v_clubs, &clubs_scratch);
}

/* ---------- carrieres ---------- */

static Career career_scratch;
static int v_career(void *o, const unsigned char *b, int n) { return career_deserialize((Career *)o, b, n); }
static int v_career_legacy(void *o, const unsigned char *b, int n) { return career_deserialize_legacy((Career *)o, b, n); }

static const char *career_name(int slot)
{
    static char name[12];
    snprintf(name, sizeof name, "CAREER%c%d", slot >= CAREER_SLOTS ? 'P' : 'T', slot % CAREER_SLOTS);
    return name;
}

SaveResult save_load_career(int slot, Career *c)
{
    SaveResult r = load_named(career_name(slot), v_career, c);
    /* premier emplacement de chaque mode : reprise d'une carriere de l'ancienne version */
    if (r == SAVE_NONE && slot % CAREER_SLOTS == 0) {
        SaveResult l = load_named(slot >= CAREER_SLOTS ? "CAREERP" : "CAREERT", v_career_legacy, c);
        if (l == SAVE_OK) return SAVE_OK;
    }
    return r;
}

SaveResult save_write_career(int slot, const Career *c)
{
    static unsigned char buf[CAREER_MAX_BYTES];
    SaveResult r = write_named(career_name(slot), buf, career_serialize(c, buf, sizeof buf), v_career, &career_scratch);
    if (r == SAVE_OK && slot % CAREER_SLOTS == 0) {
        /* l'ancienne carriere a ete reprise : son fichier n'est plus utile */
        char path[96];
        const char *exts[3] = { "BIN", "BAK", "TMP" };
        for (int i = 0; i < 3; i++) {
            path_of(path, sizeof path, slot >= CAREER_SLOTS ? "CAREERP" : "CAREERT", exts[i]);
            sceIoRemove(path);
        }
    }
    return r;
}

void save_delete_career(int slot)
{
    char path[96];
    const char *exts[3] = { "BIN", "BAK", "TMP" };
    for (int i = 0; i < 3; i++) {
        path_of(path, sizeof path, career_name(slot), exts[i]);
        sceIoRemove(path);
    }
}
