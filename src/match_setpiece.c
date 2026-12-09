/*
 * Remises en jeu, balles arretees et seance de tirs au but.
 * Apres une sortie ou une faute (start_restart), les joueurs se replacent (restart_target) ; puis le
 * ballon reste immobile jusqu'a la premiere touche du tireur (Match.setpiece), qui vise et joue sans
 * pouvoir conduire. La seance de tirs au but enchaine des penalties en alternance.
 */
#include "match_internal.h"

/* ---------- remises en jeu ---------- */

/* Mur : 2 ou 3 defenseurs a 3,5 m du ballon, sur la ligne ballon-but, si le coup franc est a portee de tir. */
static void setup_wall(Match *m, int team, float x, float z)
{
    int def = 1 - team;
    float gx = attack_dir(m, team) * m->hl;
    float dx = gx - x, dz = -z, d = sqrtf(dx * dx + dz * dz);
    float range = (m->has_keeper ? 17.0f : 12.0f) * fmaxf(0.6f, field_scale(m));
    m->wall_n = 0;
    if (d > range || d < 4.5f) return;
    dx /= d; dz /= d;
    int field = 0;
    for (int i = 0; i < m->num_players; i++)
        if (m->players[i].team == def && m->players[i].role == ROLE_FIELD && active(&m->players[i])) field++;
    int n = d < range * 0.6f ? 3 : 2;
    if (n > field - 1) n = field - 1;   /* au moins un defenseur reste libre */
    if (n <= 0) return;
    float wd = fminf(3.5f, d * 0.45f);
    float cx = x + dx * wd, cz = z + dz * wd;
    for (int k = 0; k < n; k++) {
        float off = ((float)k - (float)(n - 1) * 0.5f) * 0.55f;
        float wx = cx - dz * off, wz = cz + dx * off;
        int best = -1;
        float bd = 1e9f;
        for (int i = 0; i < m->num_players; i++) {
            Player *p = &m->players[i];
            if (p->team != def || p->role != ROLE_FIELD || !active(p)) continue;
            int used = 0;
            for (int j = 0; j < m->wall_n; j++) used |= m->wall[j] == i;
            if (used) continue;
            float dd = dist2d(p->x, p->z, wx, wz);
            if (dd < bd) { bd = dd; best = i; }
        }
        if (best < 0) break;
        m->wall[m->wall_n] = best;
        m->wall_x[m->wall_n] = wx;
        m->wall_z[m->wall_n] = clampf(wz, -m->hw + 0.4f, m->hw - 0.4f);
        m->wall_n++;
    }
}

/* Tireur designe par l'entraineur (carriere) : -1 s'il n'est pas sur le terrain. */
static int designated_taker(const Match *m, int team, int kind)
{
    int want = m->teams[team].takers[kind] - 1;
    if (want < 0) return -1;
    for (int i = team * m->team_size; i < (team + 1) * m->team_size; i++) {
        const Player *p = &m->players[i];
        if (p->squad_index == want && p->role == ROLE_FIELD && active(p)) return i;
    }
    return -1;
}

void start_restart(Match *m, RestartType type, int team, float x, float z, int taker)
{
    /* seance de tirs au but : un ballon sorti apres le tir compte comme un tir manque */
    if (m->so_live && type != RESTART_PENALTY) { so_result(m, 0); return; }
    m->setpiece = 0;
    m->offside_player = -1;
    m->state = STATE_RESTART;
    m->state_timer = RESTART_TIME;
    m->restart_type = type;
    m->restart_team = team;
    m->restart_x = x;
    m->restart_z = z;
    if (taker < 0) {
        if (type == RESTART_GOALKICK && m->has_keeper) taker = keeper_of(m, team);
        else if (type == RESTART_PENALTY) taker = best_shooter(m, team);
        else taker = nearest_of_team(m, team, x, z, 0);
        int want = -1;
        if (type == RESTART_PENALTY) want = designated_taker(m, team, 0);
        else if (type == RESTART_FREEKICK && x * attack_dir(m, team) > 0.0f) want = designated_taker(m, team, 1);
        else if (type == RESTART_CORNER) want = designated_taker(m, team, 2);
        if (want >= 0) taker = want;
    }
    m->restart_taker = taker;
    m->throw_live = 0;
    m->wall_n = 0;
    if (type == RESTART_FREEKICK || type == RESTART_PENALTY) m->stop_events++;
    if (type == RESTART_FREEKICK) setup_wall(m, team, x, z);
    Ball *b = &m->ball;
    b->vx = b->vy = b->vz = 0.0f;
    b->held_by = -1;
    b->controller = -1;
    b->receiver = -1;
    m->events |= EV_WHISTLE;
    /* le controle humain passe au tireur de son equipe */
    if (m->human >= 0 && !m->lock_human && m->players[m->human].team == team && taker >= 0 &&
        m->players[taker].role == ROLE_FIELD)
        set_human(m, taker);
    /* six metres : le joueur humain relance lui-meme avec son gardien (8.0) */
    if (type == RESTART_GOALKICK && taker >= 0 && m->players[taker].role == ROLE_GOALKEEPER && !m->lock_human &&
        !m->training) {
        if (m->human >= 0 && m->players[m->human].team == team) { m->human = taker; m->shot_charge = -1.0f; }
        else if (m->human2 >= 0 && m->players[m->human2].team == team) { m->human2 = taker; m->shot_charge2 = -1.0f; }
    }
    /* second joueur humain : meme chose pour son equipe */
    if (m->human2 >= 0 && taker >= 0 && m->players[taker].role == ROLE_FIELD && m->players[m->human2].team == team &&
        taker != m->human) {
        m->human2 = taker;
        m->shot_charge2 = -1.0f;
    }
}


/* Position cible de chaque joueur pendant la preparation d'une remise en jeu. */
void restart_target(Match *m, int i, float *tx, float *tz)
{
    Player *p = &m->players[i];
    float bx = m->restart_x, bz = m->restart_z;
    int rt = m->restart_team;
    float s_rt = attack_dir(m, rt);
    if (i == m->restart_taker) {
        /* derriere le ballon, face au but adverse (ou vers le terrain pour une touche) */
        float dx = s_rt, dz = 0.0f;
        if (m->restart_type == RESTART_THROWIN) { dx = 0.3f * s_rt; dz = -signf(bz); }
        if (m->restart_type == RESTART_CORNER) { dx = -signf(bx) * 0.7f; dz = -signf(bz) * 0.7f; }
        float l = sqrtf(dx * dx + dz * dz);
        *tx = bx - dx / l * 0.55f;
        *tz = bz - dz / l * 0.55f;
        if (m->restart_type == RESTART_THROWIN) { *tx = bx; *tz = bz; }   /* touche : sur la ligne */
        return;
    }
    for (int k = 0; k < m->wall_n; k++)
        if (m->wall[k] == i) { *tx = m->wall_x[k]; *tz = m->wall_z[k]; return; }
    if (p->role == ROLE_GOALKEEPER) { *tx = p->home_x; *tz = 0.0f; return; }
    if (m->so_live) {
        /* tirs au but : les autres joueurs attendent dans le rond central */
        float a = (float)i * 0.785f + (p->team ? 0.39f : 0.0f);
        *tx = cosf(a) * 2.4f;
        *tz = sinf(a) * 2.4f;
        return;
    }
    if (m->restart_type == RESTART_PENALTY) {
        /* tout le monde derriere le point de penalty, hors de la zone */
        float gx = s_rt * m->hl;   /* but attaque par l'equipe qui tire */
        float line = gx - s_rt * (penalty_distance(m) + 3.0f);
        *tx = line - s_rt * (float)(i % 3);
        *tz = ((i % 5) - 2) * 1.6f;
        return;
    }
    if (m->restart_type == RESTART_GOALKICK && p->team == rt) { buildup_target(m, i, tx, tz); return; }
    if (m->restart_type == RESTART_CORNER || m->restart_type == RESTART_THROWIN) {
        /* rang du joueur dans son equipe (hors gardien et tireur), du plus offensif au plus defensif */
        float sp = attack_dir(m, p->team);
        int rank = 0, n = 0;
        for (int j = 0; j < m->num_players; j++) {
            const Player *q = &m->players[j];
            if (q->team != p->team || q->role != ROLE_FIELD || j == m->restart_taker || !active(q)) continue;
            n++;
            if (j != i && (q->home_x * sp > p->home_x * sp || (q->home_x == p->home_x && j < i))) rank++;
        }
        float gx = s_rt * m->hl;   /* but attaque par l'equipe qui joue la remise */
        if (m->restart_type == RESTART_CORNER) {
            /* attaquants dans la surface, etages entre les poteaux ; un a l'entree, un ou deux restent
             * derriere ; les defenseurs prennent chacun un attaquant, cote but */
            int box = n >= 4 ? n - 2 : n - 1;
            if (box < 1) box = 1;
            float lane = rank < box ? ((float)rank - (float)(box - 1) * 0.5f) : 0.0f;
            float ax = gx - s_rt * (2.4f + 1.2f * (float)(rank % 2));
            float az = lane * m->goal_hw * 0.9f;
            if (rank == box) { ax = gx - s_rt * 8.0f; az = -signf(bz) * 1.5f; }
            else if (rank > box) { ax = s_rt * m->hl * 0.05f; az = 0.0f; }
            if (p->team == rt) { *tx = ax; *tz = az; }
            else {
                /* marquage : position equivalente cote but */
                *tx = ax + s_rt * 0.8f;
                *tz = az * 0.9f;
                if (rank > box) { *tx = gx - s_rt * 5.0f; *tz = signf(bz) * 1.2f; }   /* premier poteau */
            }
        } else if (p->team == rt) {
            /* touche : deux solutions courtes pour le lanceur, les autres a leur poste decale */
            float fx = -signf(bz);
            if (rank == n - 1 || rank == n - 2) {
                float k = rank == n - 1 ? 1.0f : -1.0f;
                *tx = bx + k * s_rt * 4.5f;
                *tz = bz + fx * (rank == n - 1 ? 3.5f : 6.0f);
            } else {
                *tx = p->home_x + bx * 0.5f + s_rt * 2.0f;
                *tz = p->home_z + bz * 0.35f;
            }
        } else {
            *tx = p->home_x + bx * 0.5f - s_rt * 1.0f;
            *tz = p->home_z + bz * 0.35f;
        }
        *tx = clampf(*tx, -m->hl + 1.0f, m->hl - 1.0f);
        *tz = clampf(*tz, -m->hw + 0.8f, m->hw - 0.8f);
        if (p->team != rt) {
            float d = dist2d(*tx, *tz, bx, bz);
            if (d < 3.6f) {
                float dx = *tx - bx, dz = *tz - bz;
                if (d < 0.01f) { dx = -s_rt; dz = 0.0f; d = 1.0f; }
                *tx = bx + dx / d * 3.6f;
                *tz = bz + dz / d * 3.6f;
            }
        }
        return;
    }
    float s = attack_dir(m, p->team);
    *tx = clampf(p->home_x + bx * 0.5f + (p->team == rt ? s * 2.0f : -s * 1.0f), -m->hl + 1.0f, m->hl - 1.0f);
    *tz = clampf(p->home_z + bz * 0.3f, -m->hw + 0.8f, m->hw - 0.8f);
    if (p->team != rt) {
        float d = dist2d(*tx, *tz, bx, bz);
        if (d < 3.5f) {
            float dx = *tx - bx, dz = *tz - bz;
            if (d < 0.01f) { dx = -s_rt; dz = 0.0f; d = 1.0f; }
            *tx = bx + dx / d * 3.6f;
            *tz = bz + dz / d * 3.6f;
        }
    }
}

void end_restart(Match *m)
{
    Ball *b = &m->ball;
    b->x = m->restart_x;
    b->z = m->restart_z;
    b->y = BALL_RADIUS;
    b->vx = b->vy = b->vz = 0.0f;
    b->last_team = m->restart_team;
    for (int i = 0; i < m->num_players; i++) {
        float tx, tz;
        Player *p = &m->players[i];
        if (!active(p)) { sinbin_spot(m, p); continue; }
        restart_target(m, i, &tx, &tz);
        p->x = tx; p->z = tz;
        clamp_player(m, p);
        p->vx = p->vz = 0.0f;
        p->stumble_timer = 0.0f;
        p->tackle_timer = 0.0f;
        p->kick_cooldown = 0.0f;
        p->kick_anim = p->dive_timer = 0.0f;
    }
    m->state = STATE_PLAYING;
    m->protect_timer = 0.0f;
    int t = m->restart_taker;
    if (t < 0) return;
    Player *p = &m->players[t];
    p->face = atan2f(b->x - p->x, b->z - p->z);
    if (m->restart_type == RESTART_THROWIN) p->face = atan2f(0.3f * attack_dir(m, p->team), -signf(b->z));
    begin_setpiece(m);
}


/* ---------- balles arretees ---------- */

/* Orientation permise au tireur : vers le terrain pour une touche ou un corner, vers le but pour un penalty. */
static void setpiece_face_limit(const Match *m, float *face)
{
    float s = attack_dir(m, m->restart_team);
    float ia, lim;
    switch (m->restart_type) {
    case RESTART_THROWIN:  ia = atan2f(0.0f, -signf(m->restart_z)); lim = 1.35f; break;
    case RESTART_CORNER:   ia = atan2f(-signf(m->restart_x), -signf(m->restart_z)); lim = 0.8f; break;
    case RESTART_PENALTY:  ia = atan2f(s, 0.0f); lim = 0.6f; break;
    case RESTART_GOALKICK: ia = atan2f(s, 0.0f); lim = 1.3f; break;
    default: return;
    }
    float d = wrap_angle(*face - ia);
    *face = wrap_angle(ia + clampf(d, -lim, lim));
}


/* Le tireur reste colle au ballon immobile : il tourne autour pour viser (touche : ballon tenu a deux mains
 * au-dessus de la tete). */
void setpiece_hold(Match *m, int i)
{
    if (i < 0) return;
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    setpiece_face_limit(m, &p->face);
    float fx = sinf(p->face), fz = cosf(p->face);
    float bx = m->restart_x, bz = m->restart_z;
    if (m->restart_type == RESTART_THROWIN) {
        p->x = bx; p->z = bz;
        b->x = bx - fx * 0.12f; b->z = bz - fz * 0.12f;
        b->y = 2.05f;
    } else {
        b->x = bx; b->z = bz;
        b->y = BALL_RADIUS;
        p->x = bx - fx * 0.55f; p->z = bz - fz * 0.55f;
    }
    p->vx = p->vz = 0.0f;
    p->turn_rate = 0.0f;
    p->shielding = 0;
    p->jockey = 0;
    b->vx = b->vy = b->vz = 0.0f;
    b->curl = 0.0f;
    b->held_by = -1;
    b->receiver = -1;
    b->controller = i;
    b->last_team = p->team;
}

void begin_setpiece(Match *m)
{
    m->setpiece = 1;
    m->setpiece_timer = 0.0f;
    m->setpiece_delay = (m->restart_type == RESTART_PENALTY ? 1.1f : 0.6f) + 0.6f * rnd(m);
    m->shot_charge = -1.0f;
    setpiece_hold(m, m->restart_taker);
}


/* Touche : le ballon part des deux mains, en cloche, moins fort qu'au pied. */
static void throw_release(Match *m, int i)
{
    Player *p = &m->players[i];
    Ball *b = &m->ball;
    float h = sqrtf(b->vx * b->vx + b->vz * b->vz);
    float cap = 9.0f + 4.0f * A(p, ATTR_POWER);
    if (h > cap) { b->vx *= cap / h; b->vz *= cap / h; }
    if (b->vy < 1.5f) b->vy = 1.5f;
    b->curl = 0.0f;
    p->kick_anim = 0.0f;
    p->throw_anim = 0.4f;
    m->throw_live = 1;     /* pas de but direct sur touche (8.1) */
    m->throw_taker = i;
}


/* Penalty : le gardien doit choisir son cote au moment de la frappe (le joueur humain avec le stick). */
static void penalty_keeper(Match *m)
{
    int def = 1 - m->restart_team;
    int gk = keeper_of(m, def);
    Ball *b = &m->ball;
    if (gk < 0 || !m->shot_live) return;
    Player *k = &m->players[gk];
    float s = attack_dir(m, m->restart_team);
    float to_goal = b->vx * s;
    if (to_goal < 1.0f) return;
    float t = (s * m->hl - b->x) * s / to_goal;
    float zc = b->z + b->vz * t + 0.5f * b->curl * b->vx * t * t;
    float yc = fmaxf(0.3f, b->y + b->vy * t - 0.5f * GRAVITY * t * t);
    float side;
    if (m->human >= 0 && m->players[m->human].team == def && cur_in) {
        if (fabsf(cur_in->move_z) < 0.35f) return;      /* reste au centre */
        side = cur_in->move_z > 0.0f ? 1.0f : -1.0f;
        if (side * zc > 0.0f) {
            keeper_start_dive(m, gk, zc, yc, t);
        } else {
            keeper_start_dive(m, gk, side * m->goal_hw * 0.7f, yc, t);
        }
        return;
    }
    /* le gardien IA devine : bon cote un peu plus d'une fois sur trois, sans connaitre la hauteur exacte */
    float r = rnd(m);
    float good = 0.28f + 0.12f * A(k, ATTR_DEFENSE);
    float ry = 0.3f + 1.2f * rnd(m);
    if (r < 0.1f) { k->action_timer = 0.2f; return; }   /* reste debout, attend de lire la frappe */
    if (r < 0.1f + good) {
        /* bon cote ; encore faut-il partir a temps, sinon il reste sur ses appuis */
        if (rnd(m) < 0.4f + 0.2f * A(k, ATTR_BALANCE)) keeper_start_dive(m, gk, zc, ry, t);
        else k->action_timer = 0.35f;
    } else {
        keeper_start_dive(m, gk, (zc > 0.0f ? -1.0f : 1.0f) * m->goal_hw * 0.7f, ry, t);
    }
}


/* Tireur IA : un temps pour viser, puis frappe directe, centre ou passe selon le type et la distance. */
static void setpiece_ai(Match *m, int i)
{
    Player *p = &m->players[i];
    float s = attack_dir(m, p->team);
    RestartType rt = m->restart_type;
    if (rt == RESTART_PENALTY) {
        if (m->has_keeper) ai_shoot(m, i);
        else {
            /* petit but vide : on vise pres d'un poteau, la precision decide */
            float side = rnd(m) < 0.5f ? -1.0f : 1.0f;
            shoot_aimed(m, i, side * (0.75f + 0.25f * rnd(m)), 0.5f + 0.4f * rnd(m), 0);
        }
        return;
    }
    if (rt == RESTART_FREEKICK && p->role == ROLE_FIELD) {
        float dg = dist2d(m->restart_x, m->restart_z, s * m->hl, 0.0f);
        float range = (m->has_keeper ? 15.0f : 10.0f) * fmaxf(0.6f, field_scale(m));
        if (dg < range && fabsf(m->restart_z) < m->hw * 0.6f) {
            /* frappe enroulee par-dessus ou autour du mur, du cote oppose au gardien */
            int k = keeper_of(m, 1 - p->team);
            float kz = k >= 0 ? m->players[k].z : 0.0f;
            float side = kz > 0.1f ? -1.0f : kz < -0.1f ? 1.0f : (rnd(m) < 0.5f ? -1.0f : 1.0f);
            float aim = side * (0.6f + 0.35f * rnd(m)) * clampf(0.6f + 0.4f * skill(m, p->team), 0.4f, 1.0f);
            int mode = (m->wall_n > 0 || rnd(m) < 0.5f + 0.4f * A(p, ATTR_TECHNIQUE)) ? 1 : 0;
            shoot_aimed(m, i, aim, 0.6f + 0.3f * rnd(m), mode);
            return;
        }
    }
    if (rt == RESTART_CORNER) {
        /* combinaisons : corner court, remise en retrait a l'entree de la surface, ou centre */
        float pick = rnd(m);
        int best = -1;
        float bs = 1e9f;
        for (int j = 0; j < m->num_players; j++) {
            Player *q = &m->players[j];
            if (q->team != p->team || j == i || q->role != ROLE_FIELD || !active(q)) continue;
            float d = dist2d(p->x, p->z, q->x, q->z);
            float sc = pick < 0.25f ? d : fabsf(q->x - s * m->hl * 0.65f) + fabsf(q->z) * 0.5f;
            if (sc < bs) { bs = sc; best = j; }
        }
        if (pick < 0.45f && best >= 0) {
            Player *q = &m->players[best];
            pass_to_point(m, i, best, q->x, q->z, 0.3f);
            return;
        }
        if (try_cross(m, i)) return;
    }
    if (rt == RESTART_GOALKICK) { keeper_distribute(m, i, 0); return; }
    int r = choose_receiver(m, i, 0, 0, 0);
    if (r >= 0) {
        Player *q = &m->players[r];
        float d = dist2d(p->x, p->z, q->x, q->z);
        float loft = (rt == RESTART_CORNER || d > 15.0f) ? 3.0f : 0.5f;
        pass_to_point(m, i, r, q->x, q->z, loft);
    } else {
        kick(m, i, s, 0.0f, 11.0f, 2.0f);
    }
}


/* Image du tireur pendant une balle arretee. */
void setpiece_taker(Match *m, int i, const InputState *in, int is_human, float dt)
{
    Player *p = &m->players[i];
    RestartType rt = m->restart_type;
    m->setpiece_timer += dt;
    if (is_human && m->setpiece_timer < SETPIECE_AUTO) {
        /* le stick fait pivoter le tireur autour du ballon : il vise mais ne peut pas conduire */
        if (in->move_x * in->move_x + in->move_z * in->move_z > 0.09f) {
            float want = atan2f(in->move_x, in->move_z);
            float da = wrap_angle(want - p->face);
            float st = 4.5f * dt;
            p->face = wrap_angle(p->face + clampf(da, -st, st));
        }
        setpiece_hold(m, i);
        InputState si = *in;
        si.skill = 0;
        si.cancel = 0;
        if (rt == RESTART_THROWIN || rt == RESTART_KICKOFF) { si.shoot = si.shoot_held = 0; m->shot_charge = -1.0f; }
        if (rt == RESTART_KICKOFF) si.cross = 0;
        if (rt == RESTART_PENALTY) { si.pass = si.lob = si.cross = 0; }
        if (rt == RESTART_GOALKICK && (si.shoot || si.cross)) {
            /* six metres : Carre = degagement long, dans l'axe vise (pas un tir au but) */
            float fx = sinf(p->face), fz = cosf(p->face);
            kick(m, i, fx, fz, 20.0f * (0.92f + 0.12f * A(p, ATTR_POWER)), 7.5f);
            m->shot_charge = -1.0f;
            si.shoot = si.shoot_held = si.cross = 0;
        }
        float dx, dz, sp;
        int sk = 0;
        human_actions(m, i, &si, &dx, &dz, &sp, &sk);
    } else if (m->setpiece_timer >= (is_human ? SETPIECE_AUTO : m->setpiece_delay)) {
        setpiece_hold(m, i);
        setpiece_ai(m, i);
    }
    if (m->setpiece) {
        setpiece_hold(m, i);
    } else {
        if (rt == RESTART_THROWIN) throw_release(m, i);
        if (rt == RESTART_PENALTY) penalty_keeper(m);
        p->vx = p->vz = 0.0f;
    }
    p->shielding = 0;
}


/* Joueurs sans ballon pendant une balle arretee : le mur et, sur penalty ou tirs au but, tout le monde reste
 * en place. */
int setpiece_spot(Match *m, int i, float *tx, float *tz)
{
    Player *p = &m->players[i];
    if (p->role != ROLE_FIELD || (!m->setpiece && !m->so_live)) return 0;
    if (m->setpiece)
        for (int k = 0; k < m->wall_n; k++)
            if (m->wall[k] == i) { *tx = m->wall_x[k]; *tz = m->wall_z[k]; return 1; }
    if (m->so_live || m->restart_type == RESTART_PENALTY) { restart_target(m, i, tx, tz); return 1; }
    /* corner, touche, six metres : chacun garde son placement tant que le ballon n'est pas joue (8.0) */
    if (m->setpiece && i != m->restart_taker &&
        (m->restart_type == RESTART_CORNER || m->restart_type == RESTART_THROWIN || m->restart_type == RESTART_GOALKICK)) {
        restart_target(m, i, tx, tz);
        return 1;
    }
    return 0;
}


/* Distance reglementaire : les adversaires (et tout le monde sur penalty) restent loin du ballon arrete ;
 * au coup d'envoi, chacun dans son camp. */
void setpiece_distances(Match *m)
{
    if (!m->setpiece) return;
    float bx = m->restart_x, bz = m->restart_z;
    int pen = m->restart_type == RESTART_PENALTY, ko = m->restart_type == RESTART_KICKOFF;
    float r = pen ? 4.0f : 3.4f;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        if (i == m->restart_taker || !active(p) || p->role == ROLE_GOALKEEPER) continue;
        int is_wall = 0;
        for (int k = 0; k < m->wall_n; k++) is_wall |= m->wall[k] == i;
        if (ko) {
            float s = attack_dir(m, p->team);
            if (p->x * s > -0.3f) p->x = -s * 0.3f;
        }
        if ((p->team != m->restart_team || pen) && !is_wall) {
            float dx = p->x - bx, dz = p->z - bz, d = sqrtf(dx * dx + dz * dz);
            if (d < r) {
                if (d < 0.01f) { dx = -attack_dir(m, m->restart_team); dz = 0.0f; d = 1.0f; }
                p->x = bx + dx / d * r;
                p->z = bz + dz / d * r;
                clamp_player(m, p);
            }
        }
    }
}


/* ---------- tirs au but ---------- */

/* Tireur suivant : les meilleurs frappeurs d'abord, puis on recommence. */
static int so_taker(Match *m, int team, int n)
{
    int idx[MAX_TEAM_SIZE], c = 0;
    for (int i = team * m->team_size; i < (team + 1) * m->team_size; i++)
        if (m->players[i].role == ROLE_FIELD && active(&m->players[i])) idx[c++] = i;
    if (c == 0) return -1;
    for (int a = 1; a < c; a++)
        for (int b = a; b > 0; b--) {
            const PlayerData *x = &m->players[idx[b]].data, *y = &m->players[idx[b - 1]].data;
            if (x->attr[ATTR_SHOT] + x->attr[ATTR_ACCURACY] <= y->attr[ATTR_SHOT] + y->attr[ATTR_ACCURACY]) break;
            int t = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = t;
        }
    return idx[n % c];
}

static void so_next(Match *m)
{
    int t = m->so_team;
    float gx = attack_dir(m, t) * m->hl;
    m->so_kicked = 0;
    m->so_timer = 0.0f;
    m->shot_live = 0;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        p->dive_timer = 0.0f;
        p->keeper_action = GK_NONE;
        p->action_timer = 0.0f;
    }
    start_restart(m, RESTART_PENALTY, t, gx - attack_dir(m, t) * penalty_distance(m), 0.0f, so_taker(m, t, m->so_taken[t]));
}

static void so_finish(Match *m)
{
    m->so_live = 0;
    m->setpiece = 0;
    m->state = STATE_ENDED;
    m->events |= EV_END;
}


/* Resultat d'un tir au but : 5 tirs chacun (arret des qu'une equipe ne peut plus revenir), puis mort subite. */
void so_result(Match *m, int scored)
{
    int t = m->so_team;
    if (m->so_taken[t] < SO_MAX) m->so_marks[t][m->so_taken[t]] = scored ? 1 : 2;
    m->so_taken[t]++;
    if (scored) m->pens[t]++;
    int n0 = m->so_taken[0], n1 = m->so_taken[1];
    int done = 0;
    if (n0 <= 5 && n1 <= 5) {
        int r0 = 5 - n0, r1 = 5 - n1;
        if (m->pens[0] + r0 < m->pens[1] || m->pens[1] + r1 < m->pens[0]) done = 1;
    }
    if (n0 >= 5 && n0 == n1 && m->pens[0] != m->pens[1]) done = 1;
    if (!done && n0 >= SO_MAX && n1 >= SO_MAX) { m->pens[rnd(m) < 0.5f ? 0 : 1]++; done = 1; }
    if (done) { so_finish(m); return; }
    m->so_team = 1 - t;
    so_next(m);
}


/* Fin d'un tir au but sans but : arret capte, ballon qui repart ou s'immobilise, ou delai ecoule. */
void so_watch(Match *m, float dt)
{
    if (!m->so_live || !m->so_kicked || m->state != STATE_PLAYING) return;
    Ball *b = &m->ball;
    m->so_timer += dt;
    float s = attack_dir(m, m->so_team);
    float v = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (b->held_by >= 0 || m->so_timer > 3.0f || (m->so_timer > 0.5f && (b->vx * s < 0.5f || v < 1.0f)))
        so_result(m, 0);
}

void start_shootout(Match *m)
{
    m->shootout = 1;
    m->so_live = 1;
    m->pens[0] = m->pens[1] = 0;
    m->so_taken[0] = m->so_taken[1] = 0;
    memset(m->so_marks, 0, sizeof m->so_marks);
    m->so_team = 0;
    m->events |= EV_WHISTLE;
    so_next(m);
}
