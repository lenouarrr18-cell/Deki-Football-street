/*
 * Editeurs (§8.1, §8.2) : clubs (nom, abreviation, logo, maillots, style, effectif)
 * et joueurs (nom, numero, poste, pied, personnalite, apparence, attributs),
 * avec un clavier virtuel. Sert aussi a creer l'avatar de la carriere joueur.
 */
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "modes.h"

static ClubData work;
static int edit_index = -1;          /* -1 = nouveau club */
static PlayerData pwork;
static int player_slot = 0;
static int avatar_mode = 0;
static int attr_mode = 0;
static int club_cursor_back = 0;
static float preview_angle = 0.0f;
static void (*avatar_done_cb)(const PlayerData *) = NULL;
static void (*avatar_cancel_cb)(void) = NULL;

/* ---------- clavier virtuel ---------- */

static const char *const kb_keys[7][10] = {
    { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J" },
    { "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T" },
    { "U", "V", "W", "X", "Y", "Z", "É", "È", "Ç", "-" },
    { "a", "b", "c", "d", "e", "f", "g", "h", "i", "j" },
    { "k", "l", "m", "n", "o", "p", "q", "r", "s", "t" },
    { "u", "v", "w", "x", "y", "z", "é", "è", "'", "." },
    { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" },
};
#define KB_ROWS 8   /* 7 lignes de caracteres + ligne espace / effacer / OK */
static char kb_text[CLUB_NAME_LEN];
static char *kb_target;
static int kb_max;
static int kb_row, kb_col;
static Screen kb_return;
static const char *kb_title;

static void open_keyboard(const char *title, char *target, int max_bytes, Screen ret)
{
    kb_title = title;
    kb_target = target;
    kb_max = max_bytes;
    snprintf(kb_text, sizeof kb_text, "%s", target);
    kb_row = kb_col = 0;
    kb_return = ret;
    screen = SCREEN_KEYBOARD;
}

static void kb_backspace(void)
{
    int n = (int)strlen(kb_text);
    if (n == 0) return;
    n--;
    while (n > 0 && ((unsigned char)kb_text[n] & 0xC0) == 0x80) n--;   /* debut du caractere UTF-8 */
    kb_text[n] = 0;
}

static void kb_append(const char *s)
{
    int n = (int)strlen(kb_text), k = (int)strlen(s);
    if (n + k > kb_max - 1) return;
    memcpy(kb_text + n, s, (size_t)k + 1);
}

static void kb_finish(int ok)
{
    if (ok && kb_text[0]) snprintf(kb_target, (size_t)kb_max, "%s", kb_text);
    int ret_cursor = kb_return == SCREEN_EDIT_CLUB ? club_cursor_back : 0;
    screen = kb_return;
    cursor = ret_cursor;
}

static void update_keyboard(const InputState *in)
{
    if (in->up) kb_row = wrap(kb_row - 1, KB_ROWS);
    if (in->down) kb_row = wrap(kb_row + 1, KB_ROWS);
    int cols = kb_row == 7 ? 3 : 10;
    if (kb_col >= cols) kb_col = cols - 1;
    if (in->left) kb_col = wrap(kb_col - 1, cols);
    if (in->right) kb_col = wrap(kb_col + 1, cols);
    if (in->up || in->down || in->left || in->right) sfx(SFX_MENU_MOVE);
    if (in->square) kb_backspace();
    if (in->triangle) kb_append(" ");
    if (in->start) { sfx(SFX_MENU_OK); kb_finish(1); return; }
    if (in->back) { kb_finish(0); return; }
    if (in->confirm) {
        sfx(SFX_MENU_OK);
        if (kb_row < 7) kb_append(kb_keys[kb_row][kb_col]);
        else if (kb_col == 0) kb_append(" ");
        else if (kb_col == 1) kb_backspace();
        else kb_finish(1);
    }
}

static void draw_keyboard(void)
{
    char buf[48];
    draw_panel(40, 14, 400, 244);
    draw_heading(22, kb_title);
    render_rect(80, 44, 320, 20, RGBA(0, 0, 0, 200));
    snprintf(buf, sizeof buf, "%s_", kb_text);
    render_text_centered(50, 1, WHITE, buf);
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 10; c++) {
            int x = 92 + c * 30, y = 74 + r * 20;
            int sel = r == kb_row && c == kb_col;
            render_rect(x - 4, y - 4, 24, 17, sel ? ACCENT : RGBA(255, 255, 255, 30));
            render_text(x + 4, y, 1, sel ? RGBA(0, 0, 0, 255) : WHITE, kb_keys[r][c]);
        }
    static const char *special[3] = { "Espace", "Effacer", "OK" };
    for (int c = 0; c < 3; c++) {
        int x = 92 + c * 100, y = 218;
        int sel = kb_row == 7 && kb_col == c;
        render_rect(x - 4, y - 4, 88, 17, sel ? ACCENT : RGBA(255, 255, 255, 30));
        render_text(x + 44 - render_text_width(special[c], 1) / 2, y, 1, sel ? RGBA(0, 0, 0, 255) : WHITE, special[c]);
    }
    draw_help("Carré effacer  Tri. espace  START OK  Rond annuler");
}

/* ---------- editeur de joueur ---------- */

enum { PR_NAME, PR_NUMBER, PR_POSITION, PR_FOOT, PR_PERSONALITY, PR_SKIN, PR_HAIR, PR_ACCESSORY, PR_ATTRS,
       PR_VALIDATE, PR_CANCEL, PR_COUNT };
static const char *const foot_names[2] = { "Droit", "Gauche" };
static const char *const hair_names[HAIR_STYLES] = { "Courts", "Rasés", "Afro", "Tresses", "Crête", "Courts et barbe",
                                                     "Dreadlocks", "Coupe haute", "Chignon", "Rasés et barbe",
                                                     "Pics méchés", "Crête teinte", "Tresses plaquées", "Queue de cheval",
                                                     "Boucles", "Dessus platine" };
static const char *const accessory_names[3] = { "Aucun", "Bandeau", "Brassard" };

static int player_row_visible(int row) { return !(avatar_mode && row == PR_ATTRS); }

static int player_next_row(int row, int d)
{
    do row = wrap(row + d, PR_COUNT); while (!player_row_visible(row));
    return row;
}

static void change_player(int row, int d)
{
    PlayerData *p = &pwork;
    switch (row) {
    case PR_NUMBER: p->number = (uint8_t)(1 + wrap(p->number - 1 + d, 99)); break;
    case PR_POSITION:
        if (avatar_mode) p->position = (uint8_t)(1 + wrap(p->position - 1 + d, 3));   /* pas gardien */
        else p->position = (uint8_t)wrap(p->position + d, POS_COUNT);
        break;
    case PR_FOOT:        p->foot = !p->foot; break;
    case PR_PERSONALITY: p->personality = (uint8_t)wrap(p->personality + d, PERS_COUNT); break;
    case PR_SKIN:        p->skin = (uint8_t)wrap(p->skin + d, SKIN_TONES); break;
    case PR_HAIR:        p->hair = (uint8_t)wrap(p->hair + d, HAIR_STYLES); break;
    case PR_ACCESSORY:   p->accessory = (uint8_t)wrap(p->accessory + d, 3); break;
    default: return;
    }
    sfx(SFX_MENU_MOVE);
}

static const char *player_value(int row, char *buf, int n)
{
    const PlayerData *p = &pwork;
    switch (row) {
    case PR_NAME:        return p->name;
    case PR_NUMBER:      snprintf(buf, n, "%d", p->number); return buf;
    case PR_POSITION:    return position_names[p->position];
    case PR_FOOT:        return foot_names[p->foot & 1];
    case PR_PERSONALITY: return personality_names[p->personality];
    case PR_SKIN:        snprintf(buf, n, "Teinte %d", p->skin + 1); return buf;
    case PR_HAIR:        return hair_names[p->hair % HAIR_STYLES];
    case PR_ACCESSORY:   return accessory_names[p->accessory % 3];
    case PR_ATTRS:       snprintf(buf, n, "Note %d", player_overall(p)); return buf;
    default:             return NULL;
    }
}

static void open_player(const PlayerData *p, int slot)
{
    pwork = *p;
    player_slot = slot;
    attr_mode = 0;
    screen = SCREEN_EDIT_PLAYER;
    cursor = PR_NAME;
}

void editor_open_avatar(void (*done)(const PlayerData *p), void (*cancel)(void))
{
    PlayerData p;
    memset(&p, 0, sizeof p);
    snprintf(p.name, NAME_LEN, "Deki");
    p.number = 10;
    p.position = POS_ATT;
    p.personality = PERS_ALLROUND;
    p.skin = 2;
    p.age = 17;
    for (int a = 0; a < ATTR_COUNT; a++) p.attr[a] = 50;
    avatar_mode = 1;
    avatar_done_cb = done;
    avatar_cancel_cb = cancel;
    open_player(&p, 0);
}

static void player_leave(int ok)
{
    if (avatar_mode) {
        avatar_mode = 0;
        if (ok && avatar_done_cb) avatar_done_cb(&pwork);
        else if (!ok && avatar_cancel_cb) avatar_cancel_cb();
        return;
    }
    if (ok) work.squad[player_slot] = pwork;
    screen = SCREEN_EDIT_SQUAD;
    cursor = player_slot;
}

static void update_player(const InputState *in)
{
    preview_angle += 0.02f;
    if (attr_mode) {
        menu_move(in, ATTR_COUNT);
        int d = in->right ? 1 : in->left ? -1 : 0;
        if (d) pwork.attr[cursor] = (uint8_t)clampi(pwork.attr[cursor] + d * (in->sprint ? 5 : 1), 10, 99);
        if (in->back || in->confirm) { attr_mode = 0; cursor = PR_ATTRS; }
        return;
    }
    if (in->up) { cursor = player_next_row(cursor, -1); sfx(SFX_MENU_MOVE); }
    if (in->down) { cursor = player_next_row(cursor, 1); sfx(SFX_MENU_MOVE); }
    if (in->left) change_player(cursor, -1);
    if (in->right) change_player(cursor, 1);
    if (in->confirm) {
        sfx(SFX_MENU_OK);
        switch (cursor) {
        case PR_NAME:     open_keyboard("NOM DU JOUEUR", pwork.name, NAME_LEN, SCREEN_EDIT_PLAYER); break;
        case PR_ATTRS:    attr_mode = 1; cursor = 0; break;
        case PR_VALIDATE: player_leave(1); break;
        case PR_CANCEL:   player_leave(0); break;
        default:          change_player(cursor, 1); break;
        }
    }
    if (in->back) player_leave(0);
}

static void draw_player_editor(float dt)
{
    static const char *labels[PR_COUNT] = { "Nom", "Numéro", "Poste", "Pied fort", "Personnalité", "Peau",
                                            "Cheveux", "Accessoire", "Attributs", "", "" };
    char buf[48];
    (void)dt;
    draw_panel(8, 8, 290, 252);
    uint32_t shirt = avatar_mode ? 0xD02828 : kit_rgb(work.shirt_home);
    uint32_t shorts = avatar_mode ? 0x202020 : kit_rgb(work.shorts_home);
    render_player_preview(&pwork, shirt, shorts, preview_angle);
    render_text(20, 16, 2, ACCENT, avatar_mode ? TR(S_CREATE_AVATAR) : "JOUEUR");
    if (attr_mode) {
        for (int a = 0; a < ATTR_COUNT; a++) {
            int y = 44 + a * 17, sel = a == cursor;
            snprintf(buf, sizeof buf, "%d", pwork.attr[a]);
            draw_row(y, sel, attr_names[a], buf, 24, 280);
        }
        render_text(20, 236, 1, GREY, "Gauche/Droite : -1/+1 (R : x5)");
        draw_help("X ou Rond : terminer");
        return;
    }
    int y = 44;
    for (int r = 0; r < PR_COUNT; r++) {
        if (!player_row_visible(r)) continue;
        int sel = r == cursor;
        if (r == PR_VALIDATE || r == PR_CANCEL) {
            if (sel) draw_select(16, y - 4, 274, 15);
            render_text(150 - render_text_width(TR(r == PR_VALIDATE ? S_VALIDATE : S_CANCEL), 1) / 2, y, 1,
                        sel ? ACCENT : WHITE, TR(r == PR_VALIDATE ? S_VALIDATE : S_CANCEL));
        } else {
            draw_row(y, sel, labels[r], player_value(r, buf, sizeof buf), 24, 280);
        }
        y += 18;
    }
    if (avatar_mode) {
        render_text(20, 236, 1, DIM, "Les attributs se gagnent en jouant.");
    }
    draw_help("X : modifier   Gauche/Droite : changer   Rond : annuler");
}

/* ---------- editeur de club ---------- */

enum { CR_NAME, CR_ABBR, CR_LOGO, CR_LOGO1, CR_LOGO2, CR_SHIRT_H, CR_SHORTS_H, CR_PATTERN, CR_SHIRT_A, CR_SHORTS_A, CR_STYLE,
       CR_SQUAD, CR_SAVE, CR_DELETE, CR_CANCEL, CR_COUNT };

static void change_club(int row, int d)
{
    ClubData *c = &work;
    switch (row) {
    case CR_LOGO:     c->logo_shape = (uint8_t)wrap(c->logo_shape + d, LOGO_SHAPES); break;
    case CR_LOGO1:    c->logo_c1 = (uint8_t)wrap(c->logo_c1 + d, KIT_COLORS); break;
    case CR_LOGO2:    c->logo_c2 = (uint8_t)wrap(c->logo_c2 + d, KIT_COLORS); break;
    case CR_SHIRT_H:  c->shirt_home = (uint8_t)wrap(c->shirt_home + d, KIT_COLORS); break;
    case CR_SHORTS_H: c->shorts_home = (uint8_t)wrap(c->shorts_home + d, KIT_COLORS); break;
    case CR_PATTERN:  /* chevron, damier, epaules : motifs a debloquer (succes) */
        do c->kit_pattern = (uint8_t)wrap(c->kit_pattern + d, KIT_PATTERNS);
        while (!kit_pattern_unlocked(options.achievements, c->kit_pattern));
        break;
    case CR_SHIRT_A:  c->shirt_away = (uint8_t)wrap(c->shirt_away + d, KIT_COLORS); break;
    case CR_SHORTS_A: c->shorts_away = (uint8_t)wrap(c->shorts_away + d, KIT_COLORS); break;
    case CR_STYLE:    c->style = (uint8_t)wrap(c->style + d, STYLE_COUNT); break;
    default: return;
    }
    sfx(SFX_MENU_MOVE);
}

static const char *club_value(int row)
{
    const ClubData *c = &work;
    switch (row) {
    case CR_NAME:     return c->name;
    case CR_ABBR:     return c->abbr;
    case CR_LOGO:     return logo_shape_names[c->logo_shape];
    case CR_LOGO1:    return kit_color_names[c->logo_c1];
    case CR_LOGO2:    return kit_color_names[c->logo_c2];
    case CR_SHIRT_H:  return kit_color_names[c->shirt_home];
    case CR_SHORTS_H: return kit_color_names[c->shorts_home];
    case CR_PATTERN:  return kit_pattern_names[c->kit_pattern % KIT_PATTERNS];
    case CR_SHIRT_A:  return kit_color_names[c->shirt_away];
    case CR_SHORTS_A: return kit_color_names[c->shorts_away];
    case CR_STYLE:    return style_names[c->style];
    default:          return NULL;
    }
}

static void persist_clubs(void)
{
    if (save_write_clubs(&custom) != SAVE_OK) toast(TR(S_SAVE_ERROR));
    else toast(TR(S_SAVED));
    int n = club_index_count() - 1;
    if (options.home_club >= n) options.home_club = -1;
    if (options.away_club >= n) options.away_club = -1;
}

static void club_save(void)
{
    if (edit_index < 0) {
        if (custom.count >= CUSTOM_CLUBS) { toast("Maximum 8 clubs créés"); return; }
        edit_index = custom.count++;
    }
    work.custom = 1;
    custom.clubs[edit_index] = work;
    persist_clubs();
    go(SCREEN_EDITOR_MENU);
}

static void club_delete(void)
{
    if (edit_index < 0) { go(SCREEN_EDITOR_MENU); return; }
    for (int i = edit_index; i + 1 < custom.count; i++) custom.clubs[i] = custom.clubs[i + 1];
    custom.count--;
    options.home_club = options.away_club = -1;
    persist_clubs();
    go(SCREEN_EDITOR_MENU);
}

static void open_club(int index)
{
    edit_index = index;
    if (index >= 0) {
        work = custom.clubs[index];
    } else {
        Rng r = { ++seed_counter * 2246822519u };
        club_generate(&work, &r, TIER_NEIGHBOURHOOD, custom.count);
        snprintf(work.name, CLUB_NAME_LEN, "Mon club %d", custom.count + 1);
        club_make_abbr(&work);
        work.custom = 1;
    }
    go(SCREEN_EDIT_CLUB);
}

static void update_club(const InputState *in)
{
    preview_angle += 0.02f;
    menu_move(in, CR_COUNT);
    if (in->left) change_club(cursor, -1);
    if (in->right) change_club(cursor, 1);
    if (in->confirm) {
        sfx(SFX_MENU_OK);
        club_cursor_back = cursor;
        switch (cursor) {
        case CR_NAME:   open_keyboard("NOM DU CLUB", work.name, CLUB_NAME_LEN, SCREEN_EDIT_CLUB); break;
        case CR_ABBR:   open_keyboard("ABRÉVIATION (3)", work.abbr, 4, SCREEN_EDIT_CLUB); break;
        case CR_SQUAD:  go(SCREEN_EDIT_SQUAD); break;
        case CR_SAVE:   club_save(); break;
        case CR_DELETE: club_delete(); break;
        case CR_CANCEL: go(SCREEN_EDITOR_MENU); break;
        default:        change_club(cursor, 1); break;
        }
    }
    if (in->back) go(SCREEN_EDITOR_MENU);
}

static void draw_club_editor(void)
{
    static const char *labels[CR_COUNT] = { "Nom", "Abréviation", "Logo", "Logo couleur 1", "Logo couleur 2",
                                            "Maillot domicile", "Short domicile", "Motif du maillot", "Maillot extérieur",
                                            "Short extérieur", "Style de jeu", "Effectif", "", "", "" };
    draw_panel(8, 8, 300, 252);
    const PlayerData *model = &work.squad[1];
    int away = cursor == CR_SHIRT_A || cursor == CR_SHORTS_A;
    render_set_preview_kit(away ? 0 : work.kit_pattern, kit_rgb(away ? work.shorts_away : work.shorts_home));
    render_player_preview(model, kit_rgb(away ? work.shirt_away : work.shirt_home),
                          kit_rgb(away ? work.shorts_away : work.shorts_home), preview_angle);
    render_text(20, 14, 2, ACCENT, edit_index < 0 ? "NOUVEAU CLUB" : "CLUB");
    render_logo(400, 16, 48, work.logo_shape, kit_rgb(work.logo_c1), kit_rgb(work.logo_c2));
    for (int r = 0; r < CR_COUNT; r++) {
        int y = 34 + r * 15, sel = r == cursor;
        if (r >= CR_SQUAD) {
            static const StrId act[4] = { S_SQUAD, S_SAVE, S_DELETE, S_CANCEL };
            const char *t = TR(act[r - CR_SQUAD]);
            if (sel) draw_select(16, y - 4, 284, 14);
            render_text(158 - render_text_width(t, 1) / 2, y, 1,
                        r == CR_DELETE && edit_index < 0 ? DIM : sel ? ACCENT : WHITE, t);
        } else {
            draw_row(y, sel, labels[r], club_value(r), 22, 292);
        }
    }
    draw_help("X : modifier   Gauche/Droite : changer   Rond : retour");
}

/* ---------- effectif du club edite ---------- */

static void draw_edit_squad(void)
{
    char buf[48];
    draw_panel(60, 20, 360, 232);
    draw_heading(28, TR(S_SQUAD));
    for (int i = 0; i < SQUAD_SIZE; i++) {
        const PlayerData *p = &work.squad[i];
        int y = 56 + i * 20 + (i >= STARTERS ? 8 : 0), sel = i == cursor;
        if (sel) draw_select(70, y - 4, 340, 16);
        snprintf(buf, sizeof buf, "%2d  %-15s %-10s %2d", p->number, p->name, position_names[p->position], player_overall(p));
        render_text(80, y, 1, sel ? ACCENT : WHITE, buf);
    }
    render_text(80, 56 + STARTERS * 20 - 6, 1, DIM, "remplaçants");
    draw_help("X : modifier le joueur   Rond : retour");
}

/* ---------- menu de l'editeur ---------- */

static int menu_count(void) { return custom.count + (custom.count < CUSTOM_CLUBS ? 1 : 0) + 1; }

void editor_open(void)
{
    go(SCREEN_EDITOR_MENU);
}

void editor_update(const InputState *in, float dt)
{
    (void)dt;
    switch (screen) {
    case SCREEN_EDITOR_MENU: {
        int n = menu_count();
        menu_move(in, n);
        if (in->back) { go(SCREEN_MAIN); cursor = 4; break; }
        if (in->confirm) {
            sfx(SFX_MENU_OK);
            if (cursor < custom.count) open_club(cursor);
            else if (cursor == n - 1) { go(SCREEN_MAIN); cursor = 4; }
            else open_club(-1);
        }
        break;
    }
    case SCREEN_EDIT_CLUB:   update_club(in); break;
    case SCREEN_EDIT_SQUAD:
        menu_move(in, SQUAD_SIZE);
        if (in->confirm) { sfx(SFX_MENU_OK); open_player(&work.squad[cursor], cursor); }
        if (in->back) { go(SCREEN_EDIT_CLUB); cursor = CR_SQUAD; }
        break;
    case SCREEN_EDIT_PLAYER: update_player(in); break;
    case SCREEN_KEYBOARD:    update_keyboard(in); break;
    default: break;
    }
}

void editor_draw(float dt)
{
    draw_backdrop(dt);
    switch (screen) {
    case SCREEN_EDITOR_MENU: {
        char names[CUSTOM_CLUBS][CLUB_NAME_LEN];
        const char *items[CUSTOM_CLUBS + 2];
        int n = 0;
        for (int i = 0; i < custom.count; i++) {
            snprintf(names[i], CLUB_NAME_LEN, "%s", custom.clubs[i].name);
            items[n++] = names[i];
        }
        if (custom.count < CUSTOM_CLUBS) items[n++] = TR(S_CREATE_CLUB);
        items[n++] = TR(S_BACK);
        draw_panel(90, 30, 300, 60 + n * 20);
        draw_heading(40, TR(S_EDITOR));
        render_text_centered(60, 1, GREY, "Clubs utilisables en exhibition et en carrière");
        draw_menu_list(items, n, 84, 280, 20);
        draw_help(TR(S_HELP_MENU));
        break;
    }
    case SCREEN_EDIT_CLUB:   draw_club_editor(); break;
    case SCREEN_EDIT_SQUAD:  draw_edit_squad(); break;
    case SCREEN_EDIT_PLAYER: draw_player_editor(dt); break;
    case SCREEN_KEYBOARD:    draw_keyboard(); break;
    default: break;
    }
}
