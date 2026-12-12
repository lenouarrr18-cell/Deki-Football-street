#include <math.h>
#include "synth.h"

#define MAX_VOICES  16
#define QUEUE_SIZE  32
#define SINE_SIZE   1024
#define TWO_PI      6.2831853f

typedef enum {
    V_OFF = 0,
    V_KICK, V_TOUCH, V_BOUNCE, V_WHISTLE, V_SKILL, V_BLIP,
    /* instruments de la boucle musicale */
    V_DRUM, V_SHAKER, V_BELL, V_CONGA, V_BASS,
    /* tribunes (4.0) */
    V_CLAP, V_SING
} VoiceType;

typedef struct {
    VoiceType type;
    int music;              /* 1 = soumis au volume musique */
    float t, dur;           /* temps ecoule, duree (s) */
    float amp, env, decay;  /* amplitude, enveloppe, facteur de decroissance par echantillon */
    float freq, freq_end;   /* frequence (avec glissando eventuel) */
    float phase, phase2;
    float lp;               /* etat de filtre */
    float pan_l, pan_r;
    int variant;
} Voice;

typedef struct { unsigned char id; float strength, pan; } Event;

static Voice voices[MAX_VOICES];
static float sine_table[SINE_SIZE];
static unsigned int noise_state = 1;

static Event queue[QUEUE_SIZE];
static volatile int q_head = 0, q_tail = 0;

static volatile int music_on = 0;
static volatile float crowd_target = 0.0f;
static volatile float vol_master = 0.8f, vol_music = 0.6f, vol_sfx = 0.8f;

/* etat du thread audio */
static float crowd_level = 0.0f, crowd_boost = 0.0f;
static float crowd_lp1 = 0.0f, crowd_lp2 = 0.0f, crowd_mod = 0.0f;
static int music_sample = 0, music_step = 0;
/* chants de tribune : sequence de pas (doubles croches a 120 bpm) */
static int chant_kind = 0, chant_step = -1, chant_sample = 0;
static float chant_amp = 1.0f;
static float master_smooth = 0.0f;

/* ---------- utilitaires ---------- */

static float sine(float phase)   /* phase en tours (0..1) */
{
    int i = (int)(phase * SINE_SIZE) & (SINE_SIZE - 1);
    return sine_table[i];
}

static float noise(void)
{
    noise_state = noise_state * 1664525u + 1013904223u;
    return (float)(int)(noise_state >> 9) / 4194304.0f - 1.0f;
}

static float decay_for(float rate)  /* enveloppe exp(-rate * t) */
{
    return expf(-rate / SYNTH_RATE);
}

static Voice *alloc_voice(void)
{
    /* une voix libre, sinon la plus ancienne */
    Voice *oldest = &voices[0];
    for (int i = 0; i < MAX_VOICES; i++) {
        if (voices[i].type == V_OFF) return &voices[i];
        if (voices[i].t > oldest->t) oldest = &voices[i];
    }
    return oldest;
}

static void start_voice(VoiceType type, int music, float dur, float amp, float rate,
                        float f0, float f1, float pan, int variant)
{
    Voice *v = alloc_voice();
    v->type = type;
    v->music = music;
    v->t = 0.0f;
    v->dur = dur;
    v->amp = amp;
    v->env = 1.0f;
    v->decay = decay_for(rate);
    v->freq = f0;
    v->freq_end = f1;
    v->phase = v->phase2 = 0.0f;
    v->lp = 0.0f;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    v->pan_l = sqrtf(0.5f * (1.0f - pan));
    v->pan_r = sqrtf(0.5f * (1.0f + pan));
    v->variant = variant;
}

/* ---------- API thread de jeu ---------- */

void synth_init(unsigned int seed)
{
    for (int i = 0; i < SINE_SIZE; i++) sine_table[i] = sinf(TWO_PI * i / SINE_SIZE);
    for (int i = 0; i < MAX_VOICES; i++) voices[i].type = V_OFF;
    noise_state = seed ? seed : 1u;
    q_head = q_tail = 0;
}

void synth_play(SfxId id, float strength, float pan)
{
    int next = (q_head + 1) % QUEUE_SIZE;
    if (next == q_tail) return;   /* file pleine : on ignore le son */
    queue[q_head].id = (unsigned char)id;
    queue[q_head].strength = strength;
    queue[q_head].pan = pan;
    q_head = next;
}

void synth_set_music(int on) { music_on = on; }
void synth_set_crowd(float level) { crowd_target = level; }

void synth_set_volumes(int master, int music, int sfx)
{
    vol_master = master / 10.0f;
    vol_music = music / 10.0f;
    vol_sfx = sfx / 10.0f;
}

/* ---------- thread audio ---------- */

static void handle_event(const Event *e)
{
    float s = e->strength < 0.0f ? 0.0f : (e->strength > 1.0f ? 1.0f : e->strength);
    switch ((SfxId)e->id) {
    case SFX_KICK:    start_voice(V_KICK, 0, 0.16f, 0.45f + 0.55f * s, 28.0f, 170.0f + 60.0f * s, 55.0f, e->pan, 0); break;
    case SFX_TOUCH:   start_voice(V_TOUCH, 0, 0.06f, 0.22f + 0.2f * s, 70.0f, 240.0f, 160.0f, e->pan, 0); break;
    case SFX_BOUNCE:  start_voice(V_BOUNCE, 0, 0.18f, 0.25f + 0.5f * s, 24.0f, 95.0f, 70.0f, e->pan, 0); break;
    case SFX_WHISTLE: start_voice(V_WHISTLE, 0, 0.4f, 0.32f, 0.0f, 2850.0f, 2850.0f, 0.0f, 0); break;
    case SFX_WHISTLE_END: start_voice(V_WHISTLE, 0, 1.25f, 0.32f, 0.0f, 2850.0f, 2850.0f, 0.0f, 1); break;
    case SFX_CHEER:   crowd_boost = 1.0f; break;
    case SFX_SKILL:   start_voice(V_SKILL, 0, 0.22f, 0.35f, 0.0f, 0.0f, 0.0f, e->pan, 0); break;
    case SFX_MENU_MOVE: start_voice(V_BLIP, 0, 0.05f, 0.18f, 50.0f, 880.0f, 880.0f, 0.0f, 0); break;
    case SFX_MENU_OK: start_voice(V_BLIP, 0, 0.14f, 0.22f, 18.0f, 660.0f, 1320.0f, 0.0f, 0); break;
    case SFX_CHANT_CLAP: chant_kind = 1; chant_step = 0; chant_sample = 0; chant_amp = 0.5f + 0.5f * s; break;
    case SFX_CHANT_SING: chant_kind = 2; chant_step = 0; chant_sample = 0; chant_amp = 0.5f + 0.5f * s; break;
    case SFX_CHANT_DRUMS: chant_kind = 3; chant_step = 0; chant_sample = 0; chant_amp = 0.5f + 0.5f * s; break;
    case SFX_CHANT_WHISTLES: chant_kind = 4; chant_step = 0; chant_sample = 0; chant_amp = 0.5f + 0.5f * s; break;
    case SFX_CHANT_VICTORY: chant_kind = 5; chant_step = 0; chant_sample = 0; chant_amp = 0.5f + 0.5f * s; break;
    default: break;
    }
}

/*
 * Boucle de percussions originale facon afrobeat, 104 BPM, 16 doubles-croches.
 * Grosse caisse, shaker, cloche, conga et basse pentatonique.
 */
#define BPM 104
static void music_tick(void)
{
    static const unsigned char kick[16]  = { 1,0,0,0, 0,0,1,0, 1,0,0,1, 0,0,0,0 };
    static const unsigned char bell[16]  = { 1,0,0,1, 0,0,1,0, 0,0,1,0, 1,0,0,0 };
    static const unsigned char conga[16] = { 0,0,0,0, 0,0,0,1, 0,0,0,0, 0,1,0,1 };
    static const float bass_notes[2][16] = {
        { 55.0f,0,0,55.0f, 0,0,65.41f,0, 73.42f,0,82.41f,0, 0,73.42f,0,0 },
        { 55.0f,0,0,55.0f, 0,0,65.41f,0, 98.0f,0,82.41f,0, 0,65.41f,0,0 },
    };
    int st = music_step % 16;
    int bar = (music_step / 16) % 2;
    if (kick[st]) start_voice(V_DRUM, 1, 0.3f, 0.7f, 12.0f, 120.0f, 45.0f, 0.0f, 0);
    start_voice(V_SHAKER, 1, 0.07f, (st % 4 == 2) ? 0.16f : 0.07f, 60.0f, 0, 0, 0.35f, 0);
    if (bell[st]) start_voice(V_BELL, 1, 0.25f, 0.16f, 18.0f, 800.0f, 800.0f, -0.3f, 0);
    if (conga[st]) start_voice(V_CONGA, 1, 0.2f, 0.3f, 22.0f, 210.0f, 190.0f, -0.5f, 0);
    if (bass_notes[bar][st] > 0.0f)
        start_voice(V_BASS, 1, 0.3f, 0.32f, 7.0f, bass_notes[bar][st], bass_notes[bar][st], 0.0f, 0);
    music_step++;
}

/* Musique de match : percussions seules, plus calmes que le menu (djembe, claves, shaker). */
static void match_music_tick(void)
{
    static const unsigned char djembe[16] = { 1,0,0,1, 0,0,1,0, 1,0,1,0, 0,0,1,0 };
    static const unsigned char clave[16]  = { 1,0,0,1, 0,0,1,0, 0,0,1,0, 1,0,0,0 };
    int st = music_step % 16;
    if (djembe[st]) start_voice(V_CONGA, 1, 0.18f, (st % 8 == 0) ? 0.26f : 0.16f, 20.0f, st % 8 == 0 ? 150.0f : 240.0f, 130.0f, -0.4f, 0);
    if (clave[st]) start_voice(V_BELL, 1, 0.08f, 0.07f, 40.0f, 1900.0f, 1900.0f, 0.4f, 0);
    if (st % 2 == 0) start_voice(V_SHAKER, 1, 0.05f, 0.04f, 70.0f, 0, 0, 0.2f, 0);
    if (st == 0) start_voice(V_DRUM, 1, 0.3f, 0.35f, 12.0f, 90.0f, 40.0f, 0.0f, 0);
    music_step++;
}

/* Chants de tribune, un pas par double croche (2 mesures). */
static void chant_tick(void)
{
    /* 1 : clap-clap . clap-clap . clap-clap-clap, deux fois */
    static const unsigned char claps[32] = { 1,0,1,0, 0,0,1,0, 1,0,0,0, 1,0,1,0, 1,0,0,0, 0,0,0,0,
                                             1,0,1,0, 1,0,0,0 };
    /* 2 : o-le, o-le-le, o-le : notes de la melodie (0 = silence) */
    static const float sing[32] = { 330.0f,0,0,0, 392.0f,0,0,0, 330.0f,0,0,0, 392.0f,0,440.0f,0,
                                    392.0f,0,0,0, 330.0f,0,0,0, 294.0f,0,0,0, 330.0f,0,0,0 };
    if (chant_step < 0) return;
    int st = chant_step;
    if (chant_kind == 1 && claps[st]) {
        for (int k = 0; k < 3; k++)    /* plusieurs mains, legerement decalees */
            start_voice(V_CLAP, 0, 0.09f, 0.20f * chant_amp, 45.0f, 1200.0f + 300.0f * k, 900.0f, -0.6f + 0.6f * k, k);
    } else if (chant_kind == 3) {
        /* tambours : boum . boum . boum-boum-boum, deux fois, puis "al-lez !" a pleine voix */
        static const unsigned char drums[32] = { 2,0,0,0, 1,0,0,0, 2,0,1,0, 1,0,0,0, 2,0,0,0, 1,0,0,0,
                                                 2,0,1,0, 1,0,1,0 };
        if (drums[st]) start_voice(V_DRUM, 0, 0.28f, (drums[st] == 2 ? 0.30f : 0.20f) * chant_amp, 14.0f,
                                   drums[st] == 2 ? 95.0f : 130.0f, 50.0f, -0.2f, 0);
        if (st == 24 || st == 28) {
            float f = st == 24 ? 392.0f : 494.0f;
            start_voice(V_SING, 0, 0.45f, 0.10f * chant_amp, 2.5f, f, f, -0.4f, 0);
            start_voice(V_SING, 0, 0.45f, 0.08f * chant_amp, 2.5f, f * 1.005f, f, 0.4f, 1);
            start_voice(V_SING, 0, 0.45f, 0.06f * chant_amp, 2.5f, f * 0.5f, f * 0.5f, 0.0f, 2);
        }
    } else if (chant_kind == 4) {
        /* sifflets : coups de sifflet a la bouche, epars, qui retombent */
        static const unsigned char when[32] = { 1,0,1,0, 0,1,0,0, 1,0,0,1, 0,1,0,0, 1,0,1,0, 0,0,1,0,
                                                0,1,0,0, 1,0,0,0 };
        if (when[st]) {
            float f = 2300.0f + 140.0f * (float)((st * 7) % 9);
            float pan = -0.7f + 0.15f * (float)((st * 5) % 10);
            start_voice(V_WHISTLE, 0, 0.32f, 0.06f * chant_amp, 2.0f, f, f * 0.82f, pan, 2);
        }
    } else if (chant_kind == 5) {
        /* victoire : melodie montante sur la grosse caisse */
        static const float vict[32] = { 392.0f,0,440.0f,0, 494.0f,0,0,0, 494.0f,0,523.0f,0, 494.0f,0,440.0f,0,
                                        392.0f,0,440.0f,0, 494.0f,0,587.0f,0, 523.0f,0,0,0, 494.0f,0,0,0 };
        if (st % 4 == 0) start_voice(V_DRUM, 0, 0.25f, 0.24f * chant_amp, 14.0f, 100.0f, 50.0f, 0.0f, 0);
        if (vict[st] > 0.0f) {
            float f = vict[st];
            start_voice(V_SING, 0, 0.42f, 0.10f * chant_amp, 2.5f, f, f * 0.995f, -0.4f, 0);
            start_voice(V_SING, 0, 0.42f, 0.08f * chant_amp, 2.5f, f * 1.006f, f, 0.4f, 1);
            start_voice(V_SING, 0, 0.42f, 0.06f * chant_amp, 2.5f, f * 0.5f, f * 0.5f, 0.0f, 2);
        }
    } else if (chant_kind == 2 && sing[st] > 0.0f) {
        float f = sing[st];
        start_voice(V_SING, 0, 0.5f, 0.11f * chant_amp, 2.5f, f, f * 0.99f, -0.4f, 0);
        start_voice(V_SING, 0, 0.5f, 0.09f * chant_amp, 2.5f, f * 1.006f, f * 0.995f, 0.4f, 1);
        start_voice(V_SING, 0, 0.5f, 0.07f * chant_amp, 2.5f, f * 0.5f, f * 0.497f, 0.0f, 2);
    }
    chant_step++;
    if (chant_step >= 32) chant_step = -1;
}

static float voice_sample(Voice *v)
{
    const float dt = 1.0f / SYNTH_RATE;
    float out = 0.0f;
    float f = v->freq + (v->freq_end - v->freq) * (v->t / v->dur);

    switch (v->type) {
    case V_KICK:
    case V_DRUM:
        v->phase += f * dt;
        out = sine(v->phase) * 0.8f;
        if (v->t < 0.012f) out += noise() * 0.5f;   /* attaque du pied sur le ballon */
        break;
    case V_TOUCH:
    case V_CONGA:
        v->phase += f * dt;
        out = sine(v->phase);
        break;
    case V_BOUNCE:
        v->phase += f * dt;
        v->lp += (noise() - v->lp) * 0.15f;
        out = sine(v->phase) * 0.6f + v->lp * 0.8f;
        break;
    case V_WHISTLE: {
        /* sifflet a bille : porteuse modulee par un trille rapide */
        float gate = 1.0f;
        if (v->variant == 1)   /* trois coups : courts, courts, long */
            gate = (v->t < 0.22f) || (v->t > 0.32f && v->t < 0.54f) || (v->t > 0.64f) ? 1.0f : 0.0f;
        v->phase2 += 34.0f * dt;
        v->phase += (f + 160.0f * sine(v->phase2)) * dt;
        float edge = fminf(1.0f, fminf(v->t, v->dur - v->t) * 60.0f);
        out = (sine(v->phase) + noise() * 0.08f) * gate * edge;
        break;
    }
    case V_SKILL: {
        /* souffle : bruit filtre dont la brillance monte puis retombe */
        float x = v->t / v->dur;
        float k = 0.05f + 0.4f * x;
        v->lp += (noise() - v->lp) * k;
        out = v->lp * sinf(3.14159f * x);
        break;
    }
    case V_BLIP:
        v->phase += f * dt;
        out = sine(v->phase) > 0.0f ? 0.5f : -0.5f;
        break;
    case V_SHAKER:
        v->lp += (noise() - v->lp) * 0.5f;
        out = noise() - v->lp;    /* passe-haut */
        break;
    case V_BELL:
        v->phase += f * dt;
        v->phase2 += f * 1.48f * dt;
        out = sine(v->phase) * 0.6f + sine(v->phase2) * 0.4f;
        break;
    case V_CLAP: {
        /* claquement : bruit filtre passe-bande tres court, avec petits rebonds */
        float n = noise();
        v->lp += (n - v->lp) * 0.35f;
        float bp = n - v->lp;
        float tail = v->t < 0.01f ? 1.0f : (v->t < 0.02f ? 0.4f : 0.7f);
        out = bp * tail;
        break;
    }
    case V_SING: {
        /* voix de foule : dent de scie douce, filtree comme une voyelle "o" puis "e" */
        v->phase += f * dt;
        float ph = v->phase - floorf(v->phase);
        float saw = ph * 2.0f - 1.0f;
        float k = v->t < v->dur * 0.45f ? 0.06f : 0.16f;   /* o -> e : plus brillant */
        v->lp += (saw - v->lp) * k;
        v->phase2 += 5.5f * dt;                              /* vibrato */
        float edge = fminf(1.0f, v->t * 20.0f);
        out = v->lp * edge * (0.9f + 0.1f * sine(v->phase2)) * 1.6f;
        break;
    }
    case V_BASS: {
        v->phase += f * dt;
        float s1 = sine(v->phase);
        out = s1 * 0.8f + sine(v->phase * 2.0f) * 0.25f + sine(v->phase * 3.0f) * 0.1f;
        break;
    }
    default:
        break;
    }

    out *= v->amp * v->env;
    v->env *= v->decay;
    v->t += dt;
    if (v->t >= v->dur) v->type = V_OFF;
    return out;
}

static short to_pcm(float x)
{
    /* saturation douce pour eviter l'ecretage dur */
    x = x / (1.0f + fabsf(x) * 0.6f);
    int s = (int)(x * 30000.0f);
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    return (short)s;
}

void synth_render(short *stereo, int frames)
{
    while (q_tail != q_head) {
        handle_event(&queue[q_tail]);
        q_tail = (q_tail + 1) % QUEUE_SIZE;
    }
    const int step_samples = SYNTH_RATE * 60 / BPM / 4;
    float mv = vol_music, sv = vol_sfx;
    float ct = crowd_target;

    for (int n = 0; n < frames; n++) {
        if (music_on) {
            if (music_sample <= 0) {
                if (music_on == 2) { match_music_tick(); music_sample = SYNTH_RATE * 60 / 118 / 4; }
                else { music_tick(); music_sample = step_samples; }
            }
            music_sample--;
        } else {
            music_sample = 0;
        }
        if (chant_step >= 0) {
            if (chant_sample <= 0) { chant_tick(); chant_sample = SYNTH_RATE * 60 / 120 / 4; }
            chant_sample--;
        }

        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < MAX_VOICES; i++) {
            Voice *v = &voices[i];
            if (v->type == V_OFF) continue;
            float s = voice_sample(v) * (v->music ? mv : sv);
            l += s * v->pan_l;
            r += s * v->pan_r;
        }

        /* public : rumeur filtree, modulee lentement, renforcee par les clameurs */
        crowd_level += (ct - crowd_level) * 0.00005f;
        crowd_boost *= 0.99997f;
        crowd_mod += 0.35f / SYNTH_RATE;
        if (crowd_mod > 1.0f) crowd_mod -= 1.0f;
        float nz = noise();
        crowd_lp1 += (nz - crowd_lp1) * (0.06f + 0.10f * crowd_boost);
        crowd_lp2 += (crowd_lp1 - crowd_lp2) * 0.08f;
        float murmur = 0.8f + 0.2f * sine(crowd_mod) * sine(crowd_mod * 3.0f + 0.25f);
        float level = crowd_level * murmur + crowd_boost * 0.9f;
        float c = (crowd_lp2 * 1.6f + (crowd_lp1 - crowd_lp2) * 0.9f * crowd_boost) * level * sv;
        l += c;
        r += c * 0.94f;

        master_smooth += (vol_master - master_smooth) * 0.001f;
        stereo[n * 2] = to_pcm(l * master_smooth);
        stereo[n * 2 + 1] = to_pcm(r * master_smooth);
    }
}
