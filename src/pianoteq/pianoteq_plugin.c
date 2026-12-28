/* Pianoteq for Schwung: hosts the user's own Pianoteq LV2 plugin as a chain
 * sound generator.
 *
 * Pianoteq is far too heavy for the SPI callback (1-4 ms per 128-frame block
 * on the CM4 against ~2.4 ms of slack shared with everything else), so it runs
 * on a worker thread pinned to cores 0-2 that renders `buffer` blocks ahead.
 * render_block only copies a finished block out of a lock-free ring, and
 * on_midi only pushes into another one.
 *
 * Pianoteq is not redistributable: the module looks for the user's copy under
 * PIANOTEQ_DIR (any *.lv2 bundle containing a Pianoteq .so). libcurl,
 * libfreetype and libfontconfig, which the plugin links for its GUI and online
 * features but the Move does not ship, are satisfied by inert stubs in lib/.
 *
 * Presets come from PIANOTEQ_DIR/presets.tsv (tools/make_presets.py, built
 * from Pianoteq's own LV2 preset export): one ready-to-restore StateString per
 * factory preset, grouped by instrument. */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "host/plugin_api_v1.h"

#define PIANOTEQ_DIR "/data/UserData/pianoteq"
#define PRESETS_FILE PIANOTEQ_DIR "/presets.tsv"
#define PLUGIN_URI_PREFIX "https://www.modartt.com/lv2/Pianoteq"
#define NAME_LEN 96

/* Knobs. Pianoteq takes parameters as LV2 patch messages in 0..1 but cannot
 * report them, so a knob shows the preset's own value (from presets.tsv)
 * until it is turned.
 *
 * Pianoteq's three effect slots are generic: which effect a slot holds comes
 * with the preset, and only its switch and eight unnamed parameters are
 * exposed. So Delay Mix and the amp knobs follow whichever slot holds the
 * current preset's delay / "Combo" amp, and the slot switches are per slot. */
enum { K_PARAM, K_DELAY_MIX, K_FX_SWITCH, K_AMP_SWITCH, K_AMP_PARAM, K_SWITCH };
typedef struct {
    const char *key, *label;
    int kind;
    const char *lv2; /* K_PARAM */
    int index;       /* K_FX_SWITCH: slot 1..3; K_AMP_PARAM: slot parameter 1..8 */
} knob_def_t;
static const knob_def_t KNOBS[] = {
    { "dynamics", "Dynamics", K_PARAM, "dynamics", 0 },
    { "condition", "Condition", K_PARAM, "condition", 0 },
    { "reverb_mix", "Rev Mix", K_PARAM, "reverb_mix", 0 },
    { "reverb_tone", "Rev Tone", K_PARAM, "reverb_tone", 0 },
    { "reverb_lowcut", "Rev LowCut", K_PARAM, "reverb_highpass_cutoff", 0 },
    { "reverb_duration", "Rev Time", K_PARAM, "reverb_duration", 0 },
    { "delay_mix", "Delay Mix", K_DELAY_MIX, NULL, 0 },
    { "fx1_on", "FX 1", K_FX_SWITCH, NULL, 1 },
    { "fx2_on", "FX 2", K_FX_SWITCH, NULL, 2 },
    { "fx3_on", "FX 3", K_FX_SWITCH, NULL, 3 },
    { "amp_on", "Amp", K_AMP_SWITCH, NULL, 0 },
    { "amp_drive", "Drive", K_AMP_PARAM, NULL, 5 },
    { "amp_bass", "Bass", K_AMP_PARAM, NULL, 2 },
    { "amp_mid", "Mid", K_AMP_PARAM, NULL, 3 },
    { "amp_treble", "Treble", K_AMP_PARAM, NULL, 4 },
    { "amp_mix", "Amp Mix", K_AMP_PARAM, NULL, 1 },
    /* Strike and Mics. The Standard licence's own parameters: Pianoteq Stage
     * locks these, except damper_noise, stereo_width, mic_1_bus_1_pan and the
     * mic 2-4 switches, which Stage allows. Which of them show is decided by
     * the standard_licence switch (Setup), not here. */
    { "hammer_hardness", "Hardness", K_PARAM, "hammer_hardness", 0 },
    { "hammer_tone", "Hammer Tone", K_PARAM, "hammer_tone", 0 },
    { "strike_point", "Strike Point", K_PARAM, "strike_point", 0 },
    { "soft_level", "Soft Level", K_PARAM, "soft_level", 0 },
    { "pickup_distance", "Pickup Dist", K_PARAM, "pickup_distance", 0 },
    { "pickup_symmetry", "Pickup Sym", K_PARAM, "pickup_symmetry", 0 },
    { "hammer_tine_noise", "Tine Noise", K_PARAM, "hammer_tine_noise", 0 },
    { "damper_noise", "Damper Noise", K_PARAM, "damper_noise", 0 },
    { "stereo_width", "Width", K_PARAM, "stereo_width", 0 },
    { "mic_1_bus_1_pan", "Mic 1 Pan", K_PARAM, "mic_1_bus_1_pan", 0 },
    { "mic_2_mic_switch", "Mic 2", K_SWITCH, "mic_2_mic_switch", 0 },
    { "mic_3_mic_switch", "Mic 3", K_SWITCH, "mic_3_mic_switch", 0 },
    { "mic_4_mic_switch", "Mic 4", K_SWITCH, "mic_4_mic_switch", 0 },
    { "mic_delay_compensation", "Delay Comp", K_SWITCH, "mic_delay_compensation", 0 },
    { "lid", "Lid", K_SWITCH, "lid", 0 },
    { "lid_position", "Lid Pos", K_PARAM, "lid_position", 0 },
};
#define N_KNOBS ((int)(sizeof KNOBS / sizeof KNOBS[0]))
_Static_assert(N_KNOBS <= 32, "user_mask and dirty_mask are 32-bit: one bit per knob");
#define N_BASE_KNOBS 7 /* dynamics..delay_mix: every preset row carries these */
#define KNOB_FX1 7
#define KNOB_AMP_ON 10
static int is_switch(int k) {
    return KNOBS[k].kind == K_FX_SWITCH || KNOBS[k].kind == K_AMP_SWITCH || KNOBS[k].kind == K_SWITCH;
}

/* Effect types as presets.tsv names them, and as the effect page shows them. */
static const char *const FX_CODES[] = { "empty", "delay", "eq", "comp", "comp2", "combo", "mg10",
                                        "fuzz", "tremolo", "chorus", "flanger", "phaser", "wah",
                                        "noise", "air", "lverb", "other" };
static const char *const FX_NAMES[] = { "--", "Delay", "EQ", "Compressor", "Compressor 2", "Amp",
                                        "Amp MG10", "Fuzz", "Tremolo", "Chorus", "Flanger", "Phaser",
                                        "Wah", "Noise", "Air", "LVerb", "Other" };
#define N_FX_TYPES ((int)(sizeof FX_CODES / sizeof FX_CODES[0]))

static float clampf(float v, float lo, float hi);

/* Velocity curves: Pianoteq's keyboard calibration saved as text and copied
 * to VELOCITY_DIR, applied to incoming MIDI before it reaches Pianoteq. */
#define VELOCITY_DIR PIANOTEQ_DIR "/velocity"
#define MAX_CURVES 64
#define MAX_CURVE_POINTS 64
#define BLOCK 128
#define RING_BLOCKS 16
#define MIDI_RING 512
#define ATOM_CAP 32768
#define N_AUDIO_OUT 16
#define WORKER_RT_PRIO 30 /* above every SCHED_OTHER thread, below Move's Link Main (35) */

/* ---- LV2 ABI (stable C structs, declared here to avoid a header dependency) ---- */
typedef void *LV2_Handle;
typedef struct { const char *URI; void *data; } LV2_Feature;
typedef struct LV2_Descriptor {
    const char *URI;
    LV2_Handle (*instantiate)(const struct LV2_Descriptor *, double, const char *,
                              const LV2_Feature *const *);
    void (*connect_port)(LV2_Handle, uint32_t, void *);
    void (*activate)(LV2_Handle);
    void (*run)(LV2_Handle, uint32_t);
    void (*deactivate)(LV2_Handle);
    void (*cleanup)(LV2_Handle);
    const void *(*extension_data)(const char *);
} LV2_Descriptor;
typedef uint32_t LV2_URID;
typedef struct { void *handle; LV2_URID (*map)(void *, const char *); } LV2_URID_Map;
typedef struct { void *handle; const char *(*unmap)(void *, LV2_URID); } LV2_URID_Unmap;
typedef struct {
    uint32_t context, subject; LV2_URID key; uint32_t size; LV2_URID type; const void *value;
} LV2_Options_Option;
typedef struct { uint32_t size, type; } LV2_Atom;
typedef struct { LV2_Atom atom; uint32_t unit, pad; } LV2_Atom_Sequence;
typedef struct { int64_t frames; LV2_Atom body; } LV2_Atom_Event;
typedef const void *(*LV2_State_Retrieve)(void *, uint32_t, size_t *, uint32_t *, uint32_t *);
typedef struct {
    int (*save)(LV2_Handle, void *, void *, uint32_t, const LV2_Feature *const *);
    int (*restore)(LV2_Handle, LV2_State_Retrieve, void *, uint32_t, const LV2_Feature *const *);
} LV2_State_Interface;
#define LV2_STATE_IS_POD 1
#define LV2_STATE_IS_PORTABLE 2

enum { ST_LOADING, ST_READY, ST_NOT_FOUND, ST_ERROR };
static const char *STATUS_NAMES[] = { "Loading", "Ready", "Not found", "Error" };

static const host_api_v1_t *g_host;

static void log_msg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void log_msg(const char *fmt, ...) {
    if (!g_host || !g_host->log) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = snprintf(buf, sizeof buf, "pianoteq: ");
    vsnprintf(buf + n, sizeof buf - n, fmt, ap);
    va_end(ap);
    g_host->log(buf);
}

/* ---- process-global: URID table, stubs and the plugin .so (never dlclosed:
 * JUCE plugins do not survive being unloaded and reloaded in one process) ---- */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char *g_uris[1024];
static int g_n_uris;
static void *g_plugin_so;
static char g_bundle[512];

static LV2_URID map_uri(void *h, const char *uri) {
    (void)h;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < g_n_uris; i++)
        if (!strcmp(g_uris[i], uri)) { pthread_mutex_unlock(&g_lock); return (LV2_URID)i + 1; }
    LV2_URID id = 0;
    if (g_n_uris < (int)(sizeof g_uris / sizeof g_uris[0])) {
        g_uris[g_n_uris] = strdup(uri);
        id = (LV2_URID)++g_n_uris;
    }
    pthread_mutex_unlock(&g_lock);
    return id;
}
static const char *unmap_uri(void *h, LV2_URID id) {
    (void)h;
    pthread_mutex_lock(&g_lock);
    const char *u = (id >= 1 && (int)id <= g_n_uris) ? g_uris[id - 1] : NULL;
    pthread_mutex_unlock(&g_lock);
    return u;
}

/* Move runs with HOME=/ and no XDG variables, so Pianoteq would try
 * /.config/Modartt, fail to create it, and silently keep nothing -- settings
 * and licence activation lost on every load. Point it at /data instead.
 * Nothing else in the process reads XDG variables, and existing values win. */
static void set_config_dirs(void) {
    static int done;
    pthread_mutex_lock(&g_lock);
    if (!done) {
        mkdir(PIANOTEQ_DIR, 0755);
        mkdir(PIANOTEQ_DIR "/config", 0755);
        mkdir(PIANOTEQ_DIR "/data", 0755);
        setenv("XDG_CONFIG_HOME", PIANOTEQ_DIR "/config", 0);
        setenv("XDG_DATA_HOME", PIANOTEQ_DIR "/data", 0);
        done = 1;
    }
    pthread_mutex_unlock(&g_lock);
}

static int find_bundle(char *out, size_t out_len) {
    DIR *d = opendir(PIANOTEQ_DIR);
    if (!d) return 0;
    struct dirent *e;
    char best[256] = "";
    while ((e = readdir(d))) {
        size_t n = strlen(e->d_name);
        if (n > 4 && !strcmp(e->d_name + n - 4, ".lv2") && (!best[0] || strcmp(e->d_name, best) < 0))
            snprintf(best, sizeof best, "%s", e->d_name);
    }
    closedir(d);
    if (!best[0]) return 0;
    snprintf(out, out_len, "%s/%s", PIANOTEQ_DIR, best);
    return 1;
}

static const char *find_so(const char *bundle, char *out, size_t out_len) {
    DIR *d = opendir(bundle);
    if (!d) return NULL;
    struct dirent *e;
    const char *found = NULL;
    while ((e = readdir(d))) {
        size_t n = strlen(e->d_name);
        if (n > 3 && !strcmp(e->d_name + n - 3, ".so")) {
            snprintf(out, out_len, "%s/%s", bundle, e->d_name);
            found = out;
            break;
        }
    }
    closedir(d);
    return found;
}

/* Returns the plugin .so handle, loading stubs and plugin on first use. */
static void *load_plugin_so(const char *module_dir, char *err, size_t err_len) {
    pthread_mutex_lock(&g_lock);
    if (g_plugin_so) { pthread_mutex_unlock(&g_lock); return g_plugin_so; }
    static const char *stubs[] = { "libcurl.so.4", "libfreetype.so.6", "libfontconfig.so.1" };
    char path[600];
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof path, "%s/lib/%s", module_dir, stubs[i]);
        if (!dlopen(path, RTLD_NOW | RTLD_GLOBAL)) {
            snprintf(err, err_len, "stub %s: %s", stubs[i], dlerror());
            pthread_mutex_unlock(&g_lock);
            return NULL;
        }
    }
    if (!find_bundle(g_bundle, sizeof g_bundle) || !find_so(g_bundle, path, sizeof path)) {
        snprintf(err, err_len, "no Pianoteq .lv2 bundle in " PIANOTEQ_DIR);
        pthread_mutex_unlock(&g_lock);
        return NULL;
    }
    g_plugin_so = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!g_plugin_so) snprintf(err, err_len, "dlopen: %s", dlerror());
    pthread_mutex_unlock(&g_lock);
    return g_plugin_so;
}

/* ---- LV2 features: the plugin may keep these pointers for as long as any
 * instance lives, so they live for the whole process (dsp.so is linked
 * -z nodelete, so Schwung unloading the module does not unmap them). ---- */
static LV2_URID_Map g_map = { NULL, map_uri };
static LV2_URID_Unmap g_unmap = { NULL, unmap_uri };
static const int32_t g_block_len = BLOCK, g_seq_size = ATOM_CAP;
static const float g_sample_rate = MOVE_SAMPLE_RATE;
static LV2_Options_Option g_opts[6];
static LV2_Feature g_f_map = { "http://lv2plug.in/ns/ext/urid#map", &g_map };
static LV2_Feature g_f_unmap = { "http://lv2plug.in/ns/ext/urid#unmap", &g_unmap };
static LV2_Feature g_f_opts = { "http://lv2plug.in/ns/ext/options#options", g_opts };
static LV2_Feature g_f_bounded = { "http://lv2plug.in/ns/ext/buf-size#boundedBlockLength", NULL };
static const LV2_Feature *g_features[] = { &g_f_map, &g_f_unmap, &g_f_opts, &g_f_bounded, NULL };
static pthread_once_t g_features_once = PTHREAD_ONCE_INIT;

static void init_features(void) {
    LV2_URID t_int = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#Int");
    LV2_URID t_float = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#Float");
    const char *keys[] = { "http://lv2plug.in/ns/ext/buf-size#minBlockLength",
                           "http://lv2plug.in/ns/ext/buf-size#maxBlockLength",
                           "http://lv2plug.in/ns/ext/buf-size#nominalBlockLength",
                           "http://lv2plug.in/ns/ext/buf-size#sequenceSize" };
    for (int i = 0; i < 4; i++)
        g_opts[i] = (LV2_Options_Option){ 0, 0, map_uri(NULL, keys[i]), 4, t_int,
                                          i == 3 ? (const void *)&g_seq_size : &g_block_len };
    g_opts[4] = (LV2_Options_Option){ 0, 0, map_uri(NULL, "http://lv2plug.in/ns/ext/parameters#sampleRate"),
                                      4, t_float, &g_sample_rate };
}

/* ---- plugin pool: Pianoteq instances are created once and never torn down.
 * Deactivating and cleaning one up inside Move corrupted the heap (Move's
 * allocator, Pianoteq's realtime worker threads -- neither reproduces off the
 * device), so a destroyed module instance hands its Pianoteq back here and the
 * next one reuses it, which also makes reloading instant. Each entry owns the
 * buffers its ports are connected to, so nothing the plugin points at is ever
 * freed. ---- */
typedef struct {
    LV2_Handle plug; /* NULL until instantiated */
    int in_use;
    float in_buf[BLOCK], out_buf[N_AUDIO_OUT][BLOCK];
    float latency, freewheel, enabled;
    uint64_t atom_in[ATOM_CAP / 8], atom_out[ATOM_CAP / 8];
} plug_slot_t;

#define MAX_PLUGS 8
static plug_slot_t *g_plugs[MAX_PLUGS];

/* Prefers an idle entry that already holds a Pianoteq instance. */
static plug_slot_t *acquire_plug(void) {
    plug_slot_t *pick = NULL;
    pthread_mutex_lock(&g_lock);
    for (int pass = 0; pass < 2 && !pick; pass++)
        for (int i = 0; i < MAX_PLUGS && !pick; i++)
            if (g_plugs[i] && !g_plugs[i]->in_use && (pass || g_plugs[i]->plug)) pick = g_plugs[i];
    for (int i = 0; i < MAX_PLUGS && !pick; i++)
        if (!g_plugs[i] && (g_plugs[i] = calloc(1, sizeof(plug_slot_t)))) pick = g_plugs[i];
    if (pick) pick->in_use = 1;
    pthread_mutex_unlock(&g_lock);
    return pick;
}

static void release_plug(plug_slot_t *p) {
    pthread_mutex_lock(&g_lock);
    p->in_use = 0;
    pthread_mutex_unlock(&g_lock);
}

/* Pianoteq's exit-time destructors abort ("corrupted ...") if an instance is
 * still alive, which Move's launcher reports as a crash on every power-off.
 * This handler is registered after the first instantiate, so it runs before
 * those destructors: it stops the workers, then tears the instances down. */
static atomic_int g_exiting;
static const LV2_Descriptor *g_desc;

static void exit_cleanup(void) {
    atomic_store(&g_exiting, 1);
    for (int waited = 0; waited < 100; waited++) {
        int busy = 0;
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < MAX_PLUGS; i++) busy |= g_plugs[i] && g_plugs[i]->in_use;
        pthread_mutex_unlock(&g_lock);
        if (!busy) break;
        struct timespec ts = { 0, 10 * 1000000 };
        nanosleep(&ts, NULL);
    }
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_PLUGS; i++) {
        plug_slot_t *p = g_plugs[i];
        if (!p || !p->plug || p->in_use) continue;
        g_desc->deactivate(p->plug);
        g_desc->cleanup(p->plug);
        p->plug = NULL;
    }
    pthread_mutex_unlock(&g_lock);
}

static void register_exit_cleanup(void) { atexit(exit_cleanup); }
static pthread_once_t g_exit_once = PTHREAD_ONCE_INIT;

/* ---- instance ---- */
typedef struct { uint8_t len, b[3]; } midi_ev_t;
typedef struct {
    char *instrument, *name, *state;
    int group;
    int has_knobs;            /* knob values known from presets.tsv */
    float knob[N_KNOBS];      /* the preset's own values, 0..1 */
    unsigned knob_known;      /* bit i: presets.tsv gave knob i a value */
    int delay_slot;           /* effect slot holding the delay, 1..3, 0 = none */
    int delay_switch;         /* whether the preset has that slot switched on */
    int fx_type[4];           /* per slot 1..3: index into FX_CODES */
    int amp_slot;             /* effect slot holding the "Combo" amp, 1..3, 0 = none */
} preset_t;
typedef struct { const char *name; int first, count; } group_t;

/* A curve as Pianoteq stores one: points (x, y) in 0..1, ascending x. */
typedef struct { int n; float x[MAX_CURVE_POINTS], y[MAX_CURVE_POINTS]; } curve_t;
typedef struct { char name[NAME_LEN]; curve_t note_on, note_off, sustain; } velocity_curve_t;

typedef struct {
    char module_dir[512];

    /* SPSC rings: on_midi -> worker, worker -> render_block */
    midi_ev_t midi[MIDI_RING];
    atomic_uint midi_w, midi_r;
    float audio[RING_BLOCKS][2][BLOCK];
    atomic_uint au_w, au_r;

    atomic_int buffer_blocks;
    _Atomic float gain_db;
    atomic_int standard_licence; /* 1 = the user's licence is Standard, not Stage */
    atomic_int status;
    atomic_uint underruns;
    char error[256];

    /* Preset table: built by the worker, immutable once presets_ready is set. */
    preset_t *presets;
    group_t *groups;
    int n_presets, n_groups;
    char *instrument_list_json;
    int instrument_list_len;
    atomic_int presets_ready;

    /* Selection: written on the callback, applied by the worker. */
    atomic_int cur_group, cur_preset; /* cur_preset is a global table index */
    int applied_preset;               /* worker only */

    /* A "state" restore that arrives before the table is loaded waits here by
     * name; get_param echoes it so a read-back matches what was written. */
    char pending_instrument[NAME_LEN], pending_preset[NAME_LEN];
    atomic_int pending;

    /* Track the currently-selected instrument and preset names (custom or factory).
     * When get_param("state") is asked, it returns these so custom presets are
     * retained across set changes (they're not in the factory presets table). */
    char cur_instrument[NAME_LEN], cur_preset_name[NAME_LEN];
    pthread_mutex_t cur_name_lock;

    /* Knobs the user has turned since the preset was chosen (user_mask), and
     * which of those the worker still has to send (dirty_mask). */
    _Atomic float user_val[N_KNOBS];
    atomic_uint user_mask, dirty_mask;

    /* Velocity curves: loaded by the worker, immutable once curves_ready is
     * set; cur_curve 0 = none, i + 1 = curves[i]. A restore that arrives
     * before they are loaded waits by name, like presets. */
    velocity_curve_t *curves;
    int n_curves;
    char *curve_list_json;
    int curve_list_len;
    atomic_int curves_ready, cur_curve, curve_pending;
    char pending_curve[NAME_LEN];

    sem_t wake;
    atomic_int quit;
    pthread_t thread;

    /* owned by the worker */
    const LV2_Descriptor *desc;
    const LV2_State_Interface *state_iface;
    plug_slot_t *ps;
    LV2_URID urid_sequence, urid_chunk, urid_midi, urid_string, urid_state_key;
    LV2_URID urid_object, urid_urid, urid_float, urid_patch_set, urid_patch_property, urid_patch_value;
    LV2_URID urid_knob[N_KNOBS], urid_fx_param[4][9], urid_fx_switch[4];
    const char *restore_value;
    double resend_at; /* worker: when to send the turned knobs again */
    int resend_left;
} inst_t;

static void seq_reset(inst_t *in) {
    LV2_Atom_Sequence *s = (void *)in->ps->atom_in;
    s->atom.type = in->urid_sequence;
    s->atom.size = 8;
    s->unit = s->pad = 0;
}

static int seq_add(inst_t *in, const uint8_t *b, uint8_t len) {
    LV2_Atom_Sequence *s = (void *)in->ps->atom_in;
    if (s->atom.size + sizeof(LV2_Atom_Event) + 8 > ATOM_CAP - sizeof(LV2_Atom)) return 0;
    LV2_Atom_Event *ev = (void *)((uint8_t *)&s->unit + s->atom.size);
    ev->frames = 0;
    ev->body.type = in->urid_midi;
    ev->body.size = len;
    memcpy(ev + 1, b, len);
    s->atom.size += (sizeof(LV2_Atom_Event) + len + 7) & ~7u;
    return 1;
}

static void seq_drain_midi(inst_t *in) {
    unsigned r = atomic_load_explicit(&in->midi_r, memory_order_relaxed);
    unsigned w = atomic_load_explicit(&in->midi_w, memory_order_acquire);
    for (; r != w; r++) {
        const midi_ev_t *m = &in->midi[r % MIDI_RING];
        if (!seq_add(in, m->b, m->len)) break;
    }
    atomic_store_explicit(&in->midi_r, r, memory_order_release);
}

/* patch:Set { patch:property <param>, patch:value <float> } on the atom input. */
static void seq_patch_set(inst_t *in, LV2_URID param, float value) {
    typedef struct { uint32_t key, context; LV2_Atom value; } prop_t;
    const uint32_t body = 8 + 2 * (sizeof(prop_t) + 8);
    LV2_Atom_Sequence *s = (void *)in->ps->atom_in;
    if (!param || s->atom.size + sizeof(LV2_Atom_Event) + body > ATOM_CAP - sizeof(LV2_Atom)) return;
    LV2_Atom_Event *ev = (void *)((uint8_t *)&s->unit + s->atom.size);
    ev->frames = 0;
    ev->body.type = in->urid_object;
    ev->body.size = body;
    uint32_t *obj = (uint32_t *)(ev + 1);
    obj[0] = 0;                 /* id */
    obj[1] = in->urid_patch_set; /* otype */
    prop_t *p = (prop_t *)(obj + 2);
    *p = (prop_t){ in->urid_patch_property, 0, { 4, in->urid_urid } };
    *(uint32_t *)(p + 1) = param;
    p = (prop_t *)((uint8_t *)(p + 1) + 8);
    *p = (prop_t){ in->urid_patch_value, 0, { 4, in->urid_float } };
    *(float *)(p + 1) = value;
    s->atom.size += (sizeof(LV2_Atom_Event) + body + 7) & ~7u;
}

static void set_thread_sched(int policy, int prio) {
    struct sched_param sp = { .sched_priority = prio };
    pthread_setschedparam(pthread_self(), policy, &sp);
}

/* ---- presets ---- */
static void json_escape(char *dst, size_t cap, const char *src) {
    size_t o = 0;
    for (; *src && o + 3 < cap; src++) {
        if (*src == '"' || *src == '\\') dst[o++] = '\\';
        dst[o++] = *src;
    }
    dst[o] = 0;
}

/* "dynamics=0.44;...;delay_slot=1;...;fx1=delay;fx1_on=1;...;amp_slot=3;amp_drive=0.6" */
static void parse_knob_values(preset_t *p, const char *s) {
    int found = 0;
    while (s && *s) {
        const char *eq = strchr(s, '='), *end = strchr(s, ';');
        if (!eq) break;
        if (!end) end = s + strlen(s);
        size_t klen = (size_t)(eq - s);
        const char *val = eq + 1;
        size_t vlen = (size_t)(end - val);
        float v = strtof(val, NULL);
        for (int i = 0; i < N_KNOBS; i++)
            if (strlen(KNOBS[i].key) == klen && !strncmp(s, KNOBS[i].key, klen)) {
                p->knob[i] = v;
                p->knob_known |= 1u << i;
                found += i < N_BASE_KNOBS;
            }
        if (klen == 10 && !strncmp(s, "delay_slot", 10)) p->delay_slot = (int)v;
        if (klen == 12 && !strncmp(s, "delay_switch", 12)) p->delay_switch = (int)v;
        if (klen == 8 && !strncmp(s, "amp_slot", 8)) p->amp_slot = (int)v;
        if (klen == 3 && s[0] == 'f' && s[1] == 'x' && s[2] >= '1' && s[2] <= '3')
            for (int t = 0; t < N_FX_TYPES; t++)
                if (strlen(FX_CODES[t]) == vlen && !strncmp(val, FX_CODES[t], vlen)) p->fx_type[s[2] - '0'] = t;
        s = *end ? end + 1 : end;
    }
    p->has_knobs = found == N_BASE_KNOBS;
    if (p->amp_slot < 0 || p->amp_slot > 3) p->amp_slot = 0;
}

/* Reads presets.tsv: "<instrument>\t<name>\t<StateString>[\t<knob values>]"
 * per line, grouped by instrument. A missing file leaves an empty table: the
 * plugin still plays its default preset. */
static void load_presets(inst_t *in) {
    FILE *f = fopen(PRESETS_FILE, "r");
    if (!f) { log_msg("no %s: preset selection disabled", PRESETS_FILE); return; }
    int cap = 1024;
    in->presets = calloc(cap, sizeof(preset_t));
    in->groups = calloc(cap, sizeof(group_t));
    char *line = NULL;
    size_t line_cap = 0;
    while (in->presets && in->groups && getline(&line, &line_cap, f) > 0) {
        line[strcspn(line, "\r\n")] = 0;
        char *inst = strtok(line, "\t"), *name = strtok(NULL, "\t"), *st = strtok(NULL, "\t");
        char *knobs = strtok(NULL, "\t");
        if (!inst || !name || !st || in->n_presets >= cap) continue;
        preset_t *p = &in->presets[in->n_presets];
        p->instrument = strdup(inst);
        p->name = strdup(name);
        p->state = strdup(st);
        parse_knob_values(p, knobs);
        if (!in->n_groups || strcmp(in->groups[in->n_groups - 1].name, inst))
            in->groups[in->n_groups++] = (group_t){ p->instrument, in->n_presets, 0 };
        p->group = in->n_groups - 1;
        in->groups[p->group].count++;
        in->n_presets++;
    }
    free(line);
    fclose(f);

    size_t json_cap = 64 + (size_t)in->n_groups * (NAME_LEN * 2 + 16);
    in->instrument_list_json = malloc(json_cap);
    if (in->instrument_list_json) {
        size_t o = (size_t)snprintf(in->instrument_list_json, json_cap, "[");
        for (int g = 0; g < in->n_groups; g++) {
            char esc[NAME_LEN * 2];
            json_escape(esc, sizeof esc, in->groups[g].name);
            o += (size_t)snprintf(in->instrument_list_json + o, json_cap - o, "%s{\"label\":\"%s\"}",
                                  g ? "," : "", esc);
        }
        snprintf(in->instrument_list_json + o, json_cap - o, "]");
        in->instrument_list_len = (int)strlen(in->instrument_list_json);
    }
    log_msg("loaded %d presets in %d instruments", in->n_presets, in->n_groups);
}

static void free_presets(inst_t *in) {
    for (int i = 0; i < in->n_presets; i++) {
        free(in->presets[i].instrument);
        free(in->presets[i].name);
        free(in->presets[i].state);
    }
    free(in->presets);
    free(in->groups);
    free(in->instrument_list_json);
    free(in->curves);
    free(in->curve_list_json);
}

/* ---- velocity curves ---- */

/* Numbers in [s, end), separated by anything that cannot start a number. */
static int parse_numbers(const char *s, const char *end, float *out, int max) {
    int n = 0;
    while (s < end && n < max) {
        if ((*s >= '0' && *s <= '9') || *s == '.' || *s == '-') {
            char *next;
            out[n++] = strtof(s, &next);
            s = next > s ? next : s + 1;
        } else {
            s++;
        }
    }
    return n;
}

/* Values above 1 are MIDI 0..127; x must rise. Invalid curves end up empty. */
static void normalise_curve(curve_t *c) {
    float top = 0;
    for (int i = 0; i < c->n; i++) top = fmaxf(top, fmaxf(c->x[i], c->y[i]));
    for (int i = 0; i < c->n; i++) {
        if (top > 1.5f) { c->x[i] /= 127.0f; c->y[i] /= 127.0f; }
        c->x[i] = clampf(c->x[i], 0, 1);
        c->y[i] = clampf(c->y[i], 0, 1);
        if (i && c->x[i] < c->x[i - 1]) c->n = 0;
    }
    if (c->n < 2) c->n = 0;
}

/* Finds `<name ... x="..." y="..."` (Pianoteq's own form, as in its prefs file). */
static void find_named_curve(const char *text, const char *name, curve_t *c) {
    const char *at = strstr(text, name);
    if (!at) return;
    const char *tag_end = strchr(at, '>');
    const char *x = strstr(at, "x=\""), *y = strstr(at, "y=\"");
    if (!x || !y || (tag_end && (x > tag_end || y > tag_end))) return;
    float xs[MAX_CURVE_POINTS], ys[MAX_CURVE_POINTS];
    int nx = parse_numbers(x + 3, strchr(x + 3, '"'), xs, MAX_CURVE_POINTS);
    int ny = parse_numbers(y + 3, strchr(y + 3, '"'), ys, MAX_CURVE_POINTS);
    c->n = nx < ny ? nx : ny;
    memcpy(c->x, xs, sizeof(float) * c->n);
    memcpy(c->y, ys, sizeof(float) * c->n);
    normalise_curve(c);
}

/* A text file holding Pianoteq's curves: `noteon x="0, 0.4, 1" y="0, 0.6, 1"`
 * (plus optional `noteoff` / `sustain`), or simply two lines of numbers, x
 * then y, taken as the note-on curve. */
static int parse_curve_file(const char *path, velocity_curve_t *vc) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    static char text[65536];
    size_t len = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[len] = 0;
    find_named_curve(text, "noteon", &vc->note_on);
    find_named_curve(text, "noteoff", &vc->note_off);
    find_named_curve(text, "sustain", &vc->sustain);
    if (!vc->note_on.n && !vc->note_off.n && !vc->sustain.n) {
        float row[2][MAX_CURVE_POINTS];
        int counts[2], rows = 0;
        for (char *line = strtok(text, "\r\n"); line && rows < 2; line = strtok(NULL, "\r\n")) {
            int n = parse_numbers(line, line + strlen(line), row[rows], MAX_CURVE_POINTS);
            if (n >= 2) counts[rows++] = n;
        }
        if (rows == 2) {
            curve_t *c = &vc->note_on;
            c->n = counts[0] < counts[1] ? counts[0] : counts[1];
            memcpy(c->x, row[0], sizeof(float) * c->n);
            memcpy(c->y, row[1], sizeof(float) * c->n);
            normalise_curve(c);
        }
    }
    return vc->note_on.n || vc->note_off.n || vc->sustain.n;
}

static int cmp_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Reads every .txt file in VELOCITY_DIR, sorted by name. */
static void load_curves(inst_t *in) {
    char *names[MAX_CURVES];
    int n = 0;
    DIR *d = opendir(VELOCITY_DIR);
    for (struct dirent *e; d && (e = readdir(d)) && n < MAX_CURVES;) {
        size_t l = strlen(e->d_name);
        if (l > 4 && !strcasecmp(e->d_name + l - 4, ".txt")) names[n++] = strdup(e->d_name);
    }
    if (d) closedir(d);
    qsort(names, n, sizeof names[0], cmp_names);

    in->curves = calloc(n ? n : 1, sizeof(velocity_curve_t));
    for (int i = 0; i < n && in->curves; i++) {
        char path[600];
        snprintf(path, sizeof path, VELOCITY_DIR "/%s", names[i]);
        velocity_curve_t *vc = &in->curves[in->n_curves];
        memset(vc, 0, sizeof *vc);
        if (parse_curve_file(path, vc)) {
            size_t l = strlen(names[i]) - 4; /* without .txt */
            for (size_t j = 0; j < l && j < NAME_LEN - 1; j++) {
                unsigned char ch = (unsigned char)names[i][j];
                vc->name[j] = (ch >= 0x20 && ch < 0x7f) ? (char)ch : '_';
            }
            in->n_curves++;
        } else {
            log_msg("velocity curve %s: no curve found, ignored", names[i]);
        }
        free(names[i]);
    }

    size_t cap = 64 + (size_t)(in->n_curves + 1) * (NAME_LEN * 2 + 16);
    in->curve_list_json = malloc(cap);
    if (in->curve_list_json) {
        size_t o = (size_t)snprintf(in->curve_list_json, cap, "[{\"label\":\"Off\"}");
        for (int i = 0; i < in->n_curves; i++) {
            char esc[NAME_LEN * 2];
            json_escape(esc, sizeof esc, in->curves[i].name);
            o += (size_t)snprintf(in->curve_list_json + o, cap - o, ",{\"label\":\"%s\"}", esc);
        }
        snprintf(in->curve_list_json + o, cap - o, "]");
        in->curve_list_len = (int)strlen(in->curve_list_json);
    }
    if (in->n_curves) log_msg("loaded %d velocity curves", in->n_curves);
}

static int find_curve(const inst_t *in, const char *name) {
    for (int i = 0; i < in->n_curves; i++)
        if (!strcmp(in->curves[i].name, name)) return i + 1;
    return 0;
}

/* Piecewise linear, like the points Pianoteq stores. */
static float curve_map(const curve_t *c, float x) {
    if (x <= c->x[0]) return c->y[0];
    for (int i = 1; i < c->n; i++)
        if (x <= c->x[i]) {
            float span = c->x[i] - c->x[i - 1];
            float t = span > 0 ? (x - c->x[i - 1]) / span : 1.0f;
            return c->y[i - 1] + t * (c->y[i] - c->y[i - 1]);
        }
    return c->y[c->n - 1];
}

static uint8_t map_7bit(const curve_t *c, uint8_t v, uint8_t lo) {
    long out = lrintf(curve_map(c, v / 127.0f) * 127.0f);
    return (uint8_t)(out < lo ? lo : out > 127 ? 127 : out);
}

/* Index of the preset with this instrument and name; the name alone if the
 * instrument no longer matches; -1 if neither does. */
static int find_preset(const inst_t *in, const char *instrument, const char *name) {
    int by_name = -1;
    for (int i = 0; i < in->n_presets; i++) {
        if (strcmp(in->presets[i].name, name)) continue;
        if (!strcmp(in->presets[i].instrument, instrument)) return i;
        if (by_name < 0) by_name = i;
    }
    return by_name;
}

static void select_preset(inst_t *in, int index) {
    atomic_store(&in->cur_group, in->presets[index].group);
    atomic_store(&in->cur_preset, index);
}

static const void *retrieve_state(void *h, uint32_t key, size_t *size, uint32_t *type, uint32_t *flags) {
    inst_t *in = h;
    if (key != in->urid_state_key || !in->restore_value) return NULL;
    *size = strlen(in->restore_value) + 1;
    *type = in->urid_string;
    *flags = LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE;
    return in->restore_value;
}

static void apply_preset(inst_t *in, int index) {
    in->applied_preset = index;
    if (!in->state_iface) return;
    in->restore_value = in->presets[index].state;
    static const LV2_Feature *none[] = { NULL };
    int rc = in->state_iface->restore(in->ps->plug, retrieve_state, in,
                                      LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, none);
    in->restore_value = NULL;
    if (rc) log_msg("restoring preset \"%s\" failed (%d)", in->presets[index].name, rc);
}

static int instantiate(inst_t *in) {
    set_config_dirs();
    void *so = load_plugin_so(in->module_dir, in->error, sizeof in->error);
    if (!so) return ST_NOT_FOUND;
    const LV2_Descriptor *(*get)(uint32_t) = (void *)dlsym(so, "lv2_descriptor");
    const LV2_Descriptor *d = NULL;
    for (uint32_t i = 0; get && (d = get(i)); i++)
        if (!strncmp(d->URI, PLUGIN_URI_PREFIX, strlen(PLUGIN_URI_PREFIX))) break;
    if (!d) { snprintf(in->error, sizeof in->error, "no Pianoteq LV2 descriptor"); return ST_ERROR; }
    in->desc = d;
    in->state_iface = d->extension_data ? d->extension_data("http://lv2plug.in/ns/ext/state#interface") : NULL;

    char key[256];
    snprintf(key, sizeof key, "%s:StateString", d->URI);
    in->urid_state_key = map_uri(NULL, key);
    in->urid_string = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#String");
    in->urid_sequence = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#Sequence");
    in->urid_chunk = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#Chunk");
    in->urid_midi = map_uri(NULL, "http://lv2plug.in/ns/ext/midi#MidiEvent");
    in->urid_object = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#Object");
    in->urid_urid = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#URID");
    in->urid_float = map_uri(NULL, "http://lv2plug.in/ns/ext/atom#Float");
    in->urid_patch_set = map_uri(NULL, "http://lv2plug.in/ns/ext/patch#Set");
    in->urid_patch_property = map_uri(NULL, "http://lv2plug.in/ns/ext/patch#property");
    in->urid_patch_value = map_uri(NULL, "http://lv2plug.in/ns/ext/patch#value");
    for (int i = 0; i < N_KNOBS; i++) {
        if (!KNOBS[i].lv2) continue;
        snprintf(key, sizeof key, "%s:%s", d->URI, KNOBS[i].lv2);
        in->urid_knob[i] = map_uri(NULL, key);
    }
    for (int slot = 1; slot <= 3; slot++) {
        for (int param = 1; param <= 8; param++) {
            snprintf(key, sizeof key, "%s:effect_%d_param_%d", d->URI, slot, param);
            in->urid_fx_param[slot][param] = map_uri(NULL, key);
        }
        snprintf(key, sizeof key, "%s:effect_%d_switch", d->URI, slot);
        in->urid_fx_switch[slot] = map_uri(NULL, key);
    }

    in->ps = acquire_plug();
    if (!in->ps) { snprintf(in->error, sizeof in->error, "too many Pianoteq instances"); return ST_ERROR; }
    plug_slot_t *ps = in->ps;
    seq_reset(in);
    if (ps->plug) {
        /* A reused instance may still hold notes from its previous slot. */
        static const uint8_t panic[][3] = { { 0xB0, 64, 0 }, { 0xB0, 123, 0 }, { 0xB0, 120, 0 } };
        for (int i = 0; i < 3; i++) seq_add(in, panic[i], 3);
        log_msg("reusing a loaded Pianoteq instance");
        return ST_READY;
    }

    pthread_once(&g_features_once, init_features);
    char bundle[600];
    snprintf(bundle, sizeof bundle, "%s/", g_bundle);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    LV2_Handle plug = d->instantiate(d, MOVE_SAMPLE_RATE, bundle, g_features);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (!plug) { snprintf(in->error, sizeof in->error, "instantiate failed"); return ST_ERROR; }
    log_msg("instantiated %s in %.1f s", d->URI,
            (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) * 1e-9);

    ps->enabled = 1;
    d->connect_port(plug, 0, ps->in_buf);
    for (int i = 0; i < N_AUDIO_OUT; i++) d->connect_port(plug, 1 + i, ps->out_buf[i]);
    d->connect_port(plug, 17, ps->atom_in);
    d->connect_port(plug, 18, ps->atom_out);
    d->connect_port(plug, 19, &ps->latency);
    d->connect_port(plug, 20, &ps->freewheel);
    d->connect_port(plug, 21, &ps->enabled);
    d->activate(plug);
    ps->plug = plug;
    g_desc = d;
    pthread_once(&g_exit_once, register_exit_cleanup);
    return ST_READY;
}

static void render_one(inst_t *in) {
    plug_slot_t *ps = in->ps;
    seq_drain_midi(in);
    LV2_Atom_Sequence *out = (void *)ps->atom_out;
    out->atom.type = in->urid_chunk;
    out->atom.size = ATOM_CAP - sizeof(LV2_Atom);
    in->desc->run(ps->plug, BLOCK);
    seq_reset(in);
    unsigned w = atomic_load_explicit(&in->au_w, memory_order_relaxed);
    float (*dst)[BLOCK] = in->audio[w % RING_BLOCKS];
    memcpy(dst[0], ps->out_buf[0], sizeof(float) * BLOCK);
    memcpy(dst[1], ps->out_buf[1], sizeof(float) * BLOCK);
    atomic_store_explicit(&in->au_w, w + 1, memory_order_release);
}

/* Marks an effect slot's switch as on, as if its knob had been turned, so the
 * effect page shows what Delay Mix switched on by itself. */
static void note_slot_on(inst_t *in, int slot) {
    int k = KNOB_FX1 + slot - 1;
    atomic_store(&in->user_val[k], 1.0f);
    atomic_fetch_or(&in->user_mask, 1u << k);
}

/* Sends the knobs in `mask` for the preset now applied. */
static void send_knobs(inst_t *in, unsigned mask) {
    const preset_t *p = in->applied_preset >= 0 ? &in->presets[in->applied_preset] : NULL;
    for (int i = 0; i < N_KNOBS; i++) {
        if (!(mask & (1u << i))) continue;
        float v = atomic_load(&in->user_val[i]);
        const knob_def_t *k = &KNOBS[i];
        switch (k->kind) {
        case K_PARAM:
            seq_patch_set(in, in->urid_knob[i], v);
            break;
        case K_SWITCH:
            seq_patch_set(in, in->urid_knob[i], v >= 0.5f ? 1.0f : 0.0f);
            break;
        case K_FX_SWITCH:
            seq_patch_set(in, in->urid_fx_switch[k->index], v >= 0.5f ? 1.0f : 0.0f);
            break;
        case K_DELAY_MIX:
            if (!p || p->delay_slot < 1) break;
            if (v > 0 && !p->delay_switch) {
                seq_patch_set(in, in->urid_fx_switch[p->delay_slot], 1.0f);
                note_slot_on(in, p->delay_slot);
            }
            seq_patch_set(in, in->urid_fx_param[p->delay_slot][1], v);
            break;
        case K_AMP_SWITCH:
            if (p && p->amp_slot) seq_patch_set(in, in->urid_fx_switch[p->amp_slot], v >= 0.5f ? 1.0f : 0.0f);
            break;
        case K_AMP_PARAM:
            if (p && p->amp_slot) seq_patch_set(in, in->urid_fx_param[p->amp_slot][k->index], v);
            break;
        }
    }
}

static void resolve_pending(inst_t *in) {
    char instrument[NAME_LEN], name[NAME_LEN];
    memcpy(instrument, in->pending_instrument, NAME_LEN);
    memcpy(name, in->pending_preset, NAME_LEN);
    atomic_store(&in->pending, 0);
    int i = find_preset(in, instrument, name);
    if (i >= 0) select_preset(in, i);
    else if (name[0]) log_msg("saved preset \"%s\" not in %s", name, PRESETS_FILE);
}

static void resolve_pending_curve(inst_t *in) {
    char name[NAME_LEN];
    memcpy(name, in->pending_curve, NAME_LEN);
    atomic_store(&in->curve_pending, 0);
    int c = find_curve(in, name);
    if (!c) log_msg("saved velocity curve \"%s\" not in " VELOCITY_DIR, name);
    atomic_store(&in->cur_curve, c);
}

static double now_seconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void *worker(void *arg) {
    inst_t *in = arg;
    /* Pianoteq spawns its own threads during instantiate; they inherit this
     * thread's affinity, which keeps all of them off the SPI core. */
    set_thread_sched(SCHED_OTHER, 0);
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(0, &set); CPU_SET(1, &set); CPU_SET(2, &set);
    pthread_setaffinity_np(pthread_self(), sizeof set, &set);

    load_presets(in);
    atomic_store(&in->presets_ready, 1);
    load_curves(in);
    atomic_store(&in->curves_ready, 1);
    if (atomic_load(&in->curve_pending)) resolve_pending_curve(in);

    int st = instantiate(in);
    if (st != ST_READY) {
        log_msg("%s", in->error);
        if (in->ps) release_plug(in->ps);
        atomic_store(&in->status, st);
        return NULL;
    }
    set_thread_sched(SCHED_FIFO, WORKER_RT_PRIO);
    atomic_store(&in->status, ST_READY);

    while (!atomic_load(&in->quit) && !atomic_load(&g_exiting)) {
        if (atomic_load(&in->pending)) resolve_pending(in);
        if (atomic_load(&in->curve_pending)) resolve_pending_curve(in);
        int want = atomic_load(&in->cur_preset);
        if (in->n_presets && want != in->applied_preset) {
            apply_preset(in, want);
            /* The preset resets every parameter, so turned knobs go out
             * again - now, and a few times more: Pianoteq finishes loading a
             * preset asynchronously and would otherwise reset a value sent
             * before it got there. Repeating a value is harmless. */
            atomic_fetch_or(&in->dirty_mask, atomic_load(&in->user_mask));
            in->resend_left = 3;
            in->resend_at = now_seconds() + 0.3;
        }
        if (in->resend_left && now_seconds() >= in->resend_at) {
            atomic_fetch_or(&in->dirty_mask, atomic_load(&in->user_mask));
            in->resend_left--;
            in->resend_at = now_seconds() + (in->resend_left == 2 ? 0.7 : 1.5);
        }
        unsigned dirty = atomic_exchange(&in->dirty_mask, 0) & atomic_load(&in->user_mask);
        if (dirty) send_knobs(in, dirty);

        unsigned fill = atomic_load_explicit(&in->au_w, memory_order_relaxed) -
                        atomic_load_explicit(&in->au_r, memory_order_acquire);
        int target = atomic_load_explicit(&in->buffer_blocks, memory_order_relaxed);
        if ((int)fill < target) { render_one(in); continue; }
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 20 * 1000000;
        if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
        sem_timedwait(&in->wake, &ts);
    }
    /* Back to the pool, still active: never deactivated or cleaned up. */
    release_plug(in->ps);
    return NULL;
}

/* ---- tiny JSON helpers for "state" ---- */
static const char *json_value(const char *json, const char *key) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p || !(p = strchr(p + strlen(pat), ':'))) return NULL;
    for (p++; *p == ' '; p++) {}
    return p;
}
static int json_num(const char *json, const char *key, float *out) {
    const char *p = json_value(json, key);
    if (!p) return 0;
    *out = strtof(p, NULL);
    return 1;
}
static int json_str(const char *json, const char *key, char *out, size_t cap) {
    const char *p = json_value(json, key);
    if (!p || *p != '"') return 0;
    size_t o = 0;
    for (p++; *p && *p != '"' && o + 1 < cap; p++) {
        if (*p == '\\' && p[1]) p++;
        out[o++] = *p;
    }
    out[o] = 0;
    return 1;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- plugin API ---- */
static void *v2_create_instance(const char *module_dir, const char *json_defaults) {
    (void)json_defaults;
    inst_t *in = calloc(1, sizeof *in);
    if (!in) return NULL;
    snprintf(in->module_dir, sizeof in->module_dir, "%s", module_dir);
    atomic_store(&in->buffer_blocks, 2);
    atomic_store(&in->gain_db, -6.0f);
    atomic_store(&in->standard_licence, 1);
    atomic_store(&in->status, ST_LOADING);
    in->applied_preset = -1;
    pthread_mutex_init(&in->cur_name_lock, NULL);
    sem_init(&in->wake, 0, 0);
    /* create_instance runs on the slot loader (SCHED_OTHER), and instantiate
     * takes ~9 s, so it happens on the worker while the slot renders silence. */
    if (pthread_create(&in->thread, NULL, worker, in) != 0) {
        sem_destroy(&in->wake);
        free(in);
        return NULL;
    }
    return in;
}

static void v2_destroy_instance(void *instance) {
    inst_t *in = instance;
    if (!in) return;
    atomic_store(&in->quit, 1);
    sem_post(&in->wake);
    pthread_join(in->thread, NULL);
    sem_destroy(&in->wake);
    pthread_mutex_destroy(&in->cur_name_lock);
    free_presets(in);
    free(in);
}

static void v2_on_midi(void *instance, const uint8_t *msg, int len, int source) {
    inst_t *in = instance;
    (void)source;
    if (!in || len < 1 || msg[0] < 0x80 || msg[0] >= 0xF0) return;
    int need = ((msg[0] & 0xF0) == 0xC0 || (msg[0] & 0xF0) == 0xD0) ? 2 : 3;
    if (len < need) return;
    unsigned w = atomic_load_explicit(&in->midi_w, memory_order_relaxed);
    if (w - atomic_load_explicit(&in->midi_r, memory_order_acquire) >= MIDI_RING) return;
    midi_ev_t *e = &in->midi[w % MIDI_RING];
    e->len = (uint8_t)need;
    e->b[0] = msg[0] & 0xF0; /* Pianoteq on channel 1 regardless of the slot's channel */
    e->b[1] = msg[1];
    e->b[2] = need > 2 ? msg[2] : 0;

    /* The chosen velocity curve, as Pianoteq's global curves would apply it. */
    int c = atomic_load_explicit(&in->cur_curve, memory_order_relaxed);
    if (c > 0 && atomic_load_explicit(&in->curves_ready, memory_order_acquire) && c <= in->n_curves) {
        const velocity_curve_t *vc = &in->curves[c - 1];
        if (e->b[0] == 0x90 && e->b[2] > 0 && vc->note_on.n) e->b[2] = map_7bit(&vc->note_on, e->b[2], 1);
        else if (e->b[0] == 0x80 && vc->note_off.n) e->b[2] = map_7bit(&vc->note_off, e->b[2], 0);
        else if (e->b[0] == 0xB0 && e->b[1] == 64 && vc->sustain.n) e->b[2] = map_7bit(&vc->sustain, e->b[2], 0);
    }
    atomic_store_explicit(&in->midi_w, w + 1, memory_order_release);
}

static int table_ready(inst_t *in) {
    return atomic_load_explicit(&in->presets_ready, memory_order_acquire) && in->n_presets > 0;
}

static int knob_index(const char *key) {
    for (int i = 0; i < N_KNOBS; i++) if (!strcmp(key, KNOBS[i].key)) return i;
    return -1;
}

/* What a knob shows, 0..1: the user's value once turned, else the preset's. */
static float knob_value(inst_t *in, int i) {
    if (atomic_load(&in->user_mask) & (1u << i)) return atomic_load(&in->user_val[i]);
    if (table_ready(in)) {
        const preset_t *p = &in->presets[atomic_load(&in->cur_preset)];
        if (KNOBS[i].kind == K_DELAY_MIX && !p->delay_slot) return 0.0f;
        if ((KNOBS[i].kind == K_AMP_SWITCH || KNOBS[i].kind == K_AMP_PARAM) && !p->amp_slot) return 0.0f;
        /* Knobs added after presets.tsv was made have no column in it: show the
         * fallback, not the 0 that a missing value leaves in the table. */
        if (p->has_knobs && (p->knob_known & (1u << i))) return p->knob[i];
    }
    return is_switch(i) ? 0.0f : 0.5f;
}

static const preset_t *current_preset(inst_t *in) {
    return table_ready(in) ? &in->presets[atomic_load(&in->cur_preset)] : NULL;
}

/* A switch knob's value from the UI: an option name or a number. */
static float switch_value(const char *val) {
    if (!strcasecmp(val, "on")) return 1.0f;
    if (!strcasecmp(val, "off")) return 0.0f;
    return strtof(val, NULL) >= 0.5f ? 1.0f : 0.0f;
}

static void turn_knob(inst_t *in, int k, float v) {
    atomic_store(&in->user_val[k], v);
    atomic_fetch_or(&in->user_mask, 1u << k);
    atomic_fetch_or(&in->dirty_mask, 1u << k);
}

/* Choosing a preset discards turned knobs: the knobs then show its values. */
static void choose_preset(inst_t *in, int index) {
    if (index == atomic_load(&in->cur_preset)) return;
    atomic_store(&in->user_mask, 0);
    select_preset(in, index);
}

static void v2_set_param(void *instance, const char *key, const char *val) {
    inst_t *in = instance;
    if (!in || !key || !val) return;
    int k = knob_index(key);
    if (k >= 0) {
        if (!is_switch(k)) { turn_knob(in, k, clampf(strtof(val, NULL), 0, 100) / 100.0f); return; }
        float v = switch_value(val);
        turn_knob(in, k, v);
        /* "Amp" and the effect switch of the slot holding the amp are one
         * Pianoteq parameter: keep both showing the same. */
        const preset_t *p = current_preset(in);
        if (p && p->amp_slot) {
            int fx = KNOB_FX1 + p->amp_slot - 1;
            if (k == KNOB_AMP_ON) turn_knob(in, fx, v);
            else if (k == fx) turn_knob(in, KNOB_AMP_ON, v);
        }
    } else if (!strcmp(key, "gain")) atomic_store(&in->gain_db, clampf(strtof(val, NULL), -24, 12));
    else if (!strcmp(key, "buffer")) atomic_store(&in->buffer_blocks, (int)clampf(atoi(val), 1, 8));
    else if (!strcmp(key, "standard_licence")) atomic_store(&in->standard_licence, switch_value(val) >= 0.5f);
    else if (!strcmp(key, "velocity_curve")) {
        if (!atomic_load_explicit(&in->curves_ready, memory_order_acquire)) return;
        atomic_store(&in->cur_curve, (int)clampf(atoi(val), 0, in->n_curves));
    }
    else if (!strcmp(key, "instrument")) {
        if (!table_ready(in)) return;
        int g = (int)clampf(atoi(val), 0, in->n_groups - 1);
        if (g != atomic_load(&in->cur_group)) choose_preset(in, in->groups[g].first);
    } else if (!strcmp(key, "preset")) {
        if (!table_ready(in)) return;
        const group_t *g = &in->groups[atomic_load(&in->cur_group)];
        choose_preset(in, g->first + (int)clampf(atoi(val), 0, g->count - 1));
    } else if (!strcmp(key, "state")) {
        float f;
        if (json_num(val, "gain", &f)) atomic_store(&in->gain_db, clampf(f, -24, 12));
        if (json_num(val, "buffer", &f)) atomic_store(&in->buffer_blocks, (int)clampf(f, 1, 8));
        /* A set saved before the switch existed keeps the licence it has. */
        if (json_num(val, "standard_licence", &f)) atomic_store(&in->standard_licence, f >= 0.5f);
        /* Turned knobs are saved; the rest follow the preset. */
        unsigned mask = 0;
        for (int i = 0; i < N_KNOBS; i++)
            if (json_num(val, KNOBS[i].key, &f)) {
                atomic_store(&in->user_val[i], is_switch(i) ? (f >= 0.5f ? 1.0f : 0.0f) : clampf(f, 0, 100) / 100.0f);
                mask |= 1u << i;
            }
        atomic_store(&in->user_mask, mask);
        atomic_fetch_or(&in->dirty_mask, mask);

        char curve[NAME_LEN] = "";
        json_str(val, "velocity", curve, sizeof curve);
        if (atomic_load_explicit(&in->curves_ready, memory_order_acquire)) {
            atomic_store(&in->cur_curve, curve[0] ? find_curve(in, curve) : 0);
        } else if (curve[0]) {
            memcpy(in->pending_curve, curve, NAME_LEN);
            atomic_store(&in->curve_pending, 1);
        } else {
            atomic_store(&in->cur_curve, 0);
        }

        char instrument[NAME_LEN] = "", name[NAME_LEN] = "";
        json_str(val, "instrument", instrument, sizeof instrument);
        if (!json_str(val, "preset", name, sizeof name)) return;
        if (table_ready(in)) {
            int i = find_preset(in, instrument, name);
            if (i >= 0) select_preset(in, i);
            /* Save the instrument and preset names for retrieval in get_param.
             * This ensures custom presets (not in the factory table) are retained. */
            pthread_mutex_lock(&in->cur_name_lock);
            snprintf(in->cur_instrument, sizeof in->cur_instrument, "%s", instrument);
            snprintf(in->cur_preset_name, sizeof in->cur_preset_name, "%s", name);
            pthread_mutex_unlock(&in->cur_name_lock);
            return;
        }
        memcpy(in->pending_instrument, instrument, NAME_LEN);
        memcpy(in->pending_preset, name, NAME_LEN);
        atomic_store(&in->pending, 1);
    }
}

#define KNOB_PARAM(key, name) \
    "{\"key\":\"" key "\",\"name\":\"" name "\",\"type\":\"int\",\"min\":0,\"max\":100,\"step\":1},"
#define SWITCH_PARAM(key, name) \
    "{\"key\":\"" key "\",\"name\":\"" name "\",\"type\":\"enum\",\"options\":[\"Off\",\"On\"]},"
#define READOUT_PARAM(key, name) \
    "{\"key\":\"" key "\",\"name\":\"" name "\",\"type\":\"enum\",\"options\":[\"Standard only\"],\"access\":\"read\"},"
#define FX_TYPE_PARAM(key, name) \
    "{\"key\":\"" key "\",\"name\":\"" name "\",\"type\":\"enum\",\"options\":[\"--\",\"Delay\",\"EQ\"," \
    "\"Compressor\",\"Compressor 2\",\"Amp\",\"Amp MG10\",\"Fuzz\",\"Tremolo\",\"Chorus\",\"Flanger\"," \
    "\"Phaser\",\"Wah\",\"Noise\",\"Air\",\"LVerb\",\"Other\"],\"access\":\"read\"},"
static const char CHAIN_PARAMS_JSON[] =
    "["
    KNOB_PARAM("dynamics", "Dynamics")
    KNOB_PARAM("condition", "Condition")
    KNOB_PARAM("reverb_mix", "Rev Mix")
    KNOB_PARAM("reverb_tone", "Rev Tone")
    KNOB_PARAM("reverb_lowcut", "Rev LowCut")
    KNOB_PARAM("reverb_duration", "Rev Time")
    KNOB_PARAM("delay_mix", "Delay Mix")
    SWITCH_PARAM("fx1_on", "FX 1")
    SWITCH_PARAM("fx2_on", "FX 2")
    SWITCH_PARAM("fx3_on", "FX 3")
    FX_TYPE_PARAM("fx1_type", "FX 1 Type")
    FX_TYPE_PARAM("fx2_type", "FX 2 Type")
    FX_TYPE_PARAM("fx3_type", "FX 3 Type")
    SWITCH_PARAM("amp_on", "Amp")
    KNOB_PARAM("amp_drive", "Drive")
    KNOB_PARAM("amp_bass", "Bass")
    KNOB_PARAM("amp_mid", "Mid")
    KNOB_PARAM("amp_treble", "Treble")
    KNOB_PARAM("amp_mix", "Amp Mix")
    KNOB_PARAM("hammer_hardness", "Hardness")
    KNOB_PARAM("hammer_tone", "Hammer Tone")
    KNOB_PARAM("strike_point", "Strike Point")
    KNOB_PARAM("soft_level", "Soft Level")
    KNOB_PARAM("pickup_distance", "Pickup Dist")
    KNOB_PARAM("pickup_symmetry", "Pickup Sym")
    KNOB_PARAM("hammer_tine_noise", "Tine Noise")
    KNOB_PARAM("damper_noise", "Damper Noise")
    KNOB_PARAM("stereo_width", "Width")
    KNOB_PARAM("mic_1_bus_1_pan", "Mic 1 Pan")
    SWITCH_PARAM("mic_2_mic_switch", "Mic 2")
    SWITCH_PARAM("mic_3_mic_switch", "Mic 3")
    SWITCH_PARAM("mic_4_mic_switch", "Mic 4")
    SWITCH_PARAM("mic_delay_compensation", "Delay Comp")
    SWITCH_PARAM("lid", "Lid")
    KNOB_PARAM("lid_position", "Lid Pos")
    /* default 1 ("On"): the Standard-only knobs show until a Stage user turns
     * the switch off, so a fresh install presents the full editor. */
    "{\"key\":\"standard_licence\",\"name\":\"Standard Licence\",\"type\":\"enum\","
    "\"options\":[\"Off\",\"On\"],\"default\":1},"
    READOUT_PARAM("strike_hint", "Licence")
    READOUT_PARAM("mics_hint", "Licence")
    "{\"key\":\"gain\",\"name\":\"Gain\",\"type\":\"float\",\"min\":-24,\"max\":12,\"step\":0.5,\"default\":-6,\"unit\":\"dB\"},"
    "{\"key\":\"buffer\",\"name\":\"Buffer\",\"short_name\":\"Buffer\",\"type\":\"int\",\"min\":1,\"max\":8,\"step\":1,\"default\":2},"
    "{\"key\":\"status\",\"name\":\"Status\",\"type\":\"enum\",\"options\":[\"Loading\",\"Ready\",\"Not found\",\"Error\"],\"access\":\"read\"},"
    "{\"key\":\"underruns\",\"name\":\"Underruns\",\"short_name\":\"Xruns\",\"type\":\"int\",\"min\":0,\"max\":999999,\"step\":1,\"access\":\"read\"},"
    "{\"key\":\"preset\",\"name\":\"Preset\",\"type\":\"int\",\"min\":0,\"max\":1023,\"step\":1},"
    "{\"key\":\"instrument\",\"name\":\"Instrument\",\"type\":\"int\",\"min\":0,\"max\":1023,\"step\":1},"
    "{\"key\":\"velocity_curve\",\"name\":\"Velocity Curve\",\"type\":\"int\",\"min\":0,\"max\":64,\"step\":1}"
    "]";

/* A synth's hierarchy is asked of the plugin (chain_host.c forwards
 * synth:ui_hierarchy); only FX get theirs from module.json, which carries the
 * same hierarchy for the chain host's own parameter table (tests/check_contract.py
 * keeps the two in step).
 *
 * Root is a menu of sections, in walk order: Instrument, Preset, Velocity
 * Curve, Character, [Amp], Strike, Mics, Setup. The preset browser is its own
 * level rather than on root, so it sits where the walk puts it instead of
 * always first, and it can be called "Preset" (a root browser is hardcoded
 * "Presets" by the host's planner).
 *
 * Character knob entries 0-7 are the sound page, 8-15 the effects page
 * (switches on top, the slot's effect type below). The Amp level only shows
 * when the current preset has a "Combo" amp (amp_present). */
#define STANDARD_ONLY "\"visible_if\":{\"param\":\"standard_licence\",\"truthy\":true}"
#define STANDARD_HINT "\"visible_if\":{\"param\":\"standard_licence\",\"falsey\":true}"
static const char UI_HIERARCHY_JSON[] =
    "{\"levels\":{"
    "\"root\":{\"name\":\"Pianoteq\","
    "\"params\":[{\"level\":\"instruments\",\"label\":\"Instrument\"},"
    "{\"level\":\"presets\",\"label\":\"Preset\"},"
    "{\"level\":\"velocity\",\"label\":\"Velocity Curve\"},"
    "{\"level\":\"character\",\"label\":\"Character\"},"
    "{\"level\":\"amp\",\"label\":\"Amp\",\"visible_if\":{\"param\":\"amp_present\",\"truthy\":true}},"
    "{\"level\":\"strike\",\"label\":\"Strike\"},{\"level\":\"mics\",\"label\":\"Mics\"},"
    "{\"level\":\"setup\",\"label\":\"Setup\"}]},"
    "\"presets\":{\"name\":\"Preset\","
    "\"list_param\":\"preset\",\"count_param\":\"preset_count\",\"name_param\":\"preset_name\"},"
    "\"instruments\":{\"name\":\"Instrument\",\"items_param\":\"instrument_list\","
    "\"select_param\":\"instrument\",\"navigate_to\":\"presets\"},"
    "\"character\":{\"name\":\"Character\","
    "\"params\":[{\"key\":\"dynamics\",\"label\":\"Dynamics\"},{\"key\":\"condition\",\"label\":\"Condition\"},"
    "{\"key\":\"reverb_mix\",\"label\":\"Rev Mix\"},"
    "{\"key\":\"reverb_tone\",\"label\":\"Rev Tone\"},{\"key\":\"reverb_lowcut\",\"label\":\"Rev LowCut\"},"
    "{\"key\":\"reverb_duration\",\"label\":\"Rev Time\"},{\"key\":\"delay_mix\",\"label\":\"Delay Mix\"},"
    "{\"key\":\"fx1_on\",\"label\":\"FX 1\"},{\"key\":\"fx2_on\",\"label\":\"FX 2\"},"
    "{\"key\":\"fx3_on\",\"label\":\"FX 3\"},{\"key\":\"fx1_type\",\"label\":\"FX 1 Type\"},"
    "{\"key\":\"fx2_type\",\"label\":\"FX 2 Type\"},{\"key\":\"fx3_type\",\"label\":\"FX 3 Type\"}],"
    "\"knobs\":[\"dynamics\",\"condition\",\"reverb_mix\",\"reverb_tone\","
    "\"reverb_lowcut\",\"reverb_duration\",\"delay_mix\",null,"
    "\"fx1_on\",\"fx2_on\",\"fx3_on\",null,\"fx1_type\",\"fx2_type\",\"fx3_type\",null]},"
    "\"amp\":{\"name\":\"Amp\",\"visible_if\":{\"param\":\"amp_present\",\"truthy\":true},"
    "\"params\":[{\"key\":\"amp_on\",\"label\":\"Amp\"},{\"key\":\"amp_drive\",\"label\":\"Drive\"},"
    "{\"key\":\"amp_bass\",\"label\":\"Bass\"},{\"key\":\"amp_mid\",\"label\":\"Mid\"},"
    "{\"key\":\"amp_treble\",\"label\":\"Treble\"},{\"key\":\"amp_mix\",\"label\":\"Amp Mix\"}],"
    "\"knobs\":[\"amp_on\",\"amp_drive\",\"amp_bass\",\"amp_mid\",\"amp_treble\",\"amp_mix\"]},"
    /* The Standard-only knobs show only under a Standard licence; under Stage the
     * page keeps the one that Stage allows and a readout that says why the rest
     * are missing. */
    "\"strike\":{\"name\":\"Strike\","
    "\"params\":[{\"key\":\"hammer_hardness\",\"label\":\"Hardness\"," STANDARD_ONLY "},"
    "{\"key\":\"hammer_tone\",\"label\":\"Hammer Tone\"," STANDARD_ONLY "},"
    "{\"key\":\"strike_point\",\"label\":\"Strike Point\"," STANDARD_ONLY "},"
    "{\"key\":\"soft_level\",\"label\":\"Soft Level\"," STANDARD_ONLY "},"
    "{\"key\":\"pickup_distance\",\"label\":\"Pickup Dist\"," STANDARD_ONLY "},"
    "{\"key\":\"pickup_symmetry\",\"label\":\"Pickup Sym\"," STANDARD_ONLY "},"
    "{\"key\":\"hammer_tine_noise\",\"label\":\"Tine Noise\"," STANDARD_ONLY "},"
    "{\"key\":\"damper_noise\",\"label\":\"Damper Noise\"},"
    "{\"key\":\"strike_hint\",\"label\":\"Licence\"," STANDARD_HINT "}],"
    "\"knobs\":[\"hammer_hardness\",\"hammer_tone\",\"strike_point\",\"soft_level\","
    "\"pickup_distance\",\"pickup_symmetry\",\"hammer_tine_noise\",\"damper_noise\"]},"
    "\"mics\":{\"name\":\"Mics\","
    "\"params\":[{\"key\":\"stereo_width\",\"label\":\"Width\"},"
    "{\"key\":\"mic_1_bus_1_pan\",\"label\":\"Mic 1 Pan\"},"
    "{\"key\":\"mic_2_mic_switch\",\"label\":\"Mic 2\"},"
    "{\"key\":\"mic_3_mic_switch\",\"label\":\"Mic 3\"},"
    "{\"key\":\"mic_4_mic_switch\",\"label\":\"Mic 4\"},"
    "{\"key\":\"mic_delay_compensation\",\"label\":\"Delay Comp\"," STANDARD_ONLY "},"
    "{\"key\":\"lid\",\"label\":\"Lid\"," STANDARD_ONLY "},"
    "{\"key\":\"lid_position\",\"label\":\"Lid Pos\"," STANDARD_ONLY "},"
    "{\"key\":\"mics_hint\",\"label\":\"Licence\"," STANDARD_HINT "}],"
    "\"knobs\":[\"stereo_width\",\"mic_1_bus_1_pan\",\"mic_2_mic_switch\",\"mic_3_mic_switch\","
    "\"mic_4_mic_switch\",\"mic_delay_compensation\",\"lid\",\"lid_position\"]},"
    "\"velocity\":{\"name\":\"Velocity Curve\",\"items_param\":\"velocity_list\","
    "\"select_param\":\"velocity_curve\"},"
    "\"setup\":{\"name\":\"Setup\","
    "\"params\":[{\"key\":\"gain\",\"label\":\"Gain\"},{\"key\":\"buffer\",\"label\":\"Buffer\"},"
    "{\"key\":\"standard_licence\",\"label\":\"Std Licence\"},"
    "{\"key\":\"status\",\"label\":\"Status\"},{\"key\":\"underruns\",\"label\":\"Xruns\"}],"
    "\"knobs\":[\"gain\",\"buffer\",\"standard_licence\",\"status\",\"underruns\"]}"
    "}}";

static int copy_out(const char *src, int len, char *buf, int buf_len) {
    if (len >= buf_len) return -1;
    memcpy(buf, src, (size_t)len + 1);
    return len;
}

static int v2_get_param(void *instance, const char *key, char *buf, int buf_len) {
    inst_t *in = instance;
    if (!in || !key || !buf || buf_len < 1) return -1;
    if (!strcmp(key, "ui_hierarchy")) return copy_out(UI_HIERARCHY_JSON, (int)sizeof UI_HIERARCHY_JSON - 1, buf, buf_len);
    int k = knob_index(key);
    if (k >= 0) {
        float v = knob_value(in, k);
        if (is_switch(k)) return snprintf(buf, buf_len, "%s", v >= 0.5f ? "On" : "Off");
        return snprintf(buf, buf_len, "%ld", lrintf(v * 100.0f));
    }
    if (!strncmp(key, "fx", 2) && key[2] >= '1' && key[2] <= '3' && !strcmp(key + 3, "_type")) {
        const preset_t *p = current_preset(in);
        return snprintf(buf, buf_len, "%s", FX_NAMES[p ? p->fx_type[key[2] - '0'] : 0]);
    }
    if (!strcmp(key, "amp_present")) {
        const preset_t *p = current_preset(in);
        return snprintf(buf, buf_len, "%d", p && p->amp_slot ? 1 : 0);
    }
    if (!strcmp(key, "velocity_curve")) return snprintf(buf, buf_len, "%d", atomic_load(&in->cur_curve));
    if (!strcmp(key, "velocity_list")) {
        if (!atomic_load_explicit(&in->curves_ready, memory_order_acquire) || !in->curve_list_json)
            return snprintf(buf, buf_len, "[{\"label\":\"Off\"}]");
        return copy_out(in->curve_list_json, in->curve_list_len, buf, buf_len);
    }
    if (!strcmp(key, "gain")) return snprintf(buf, buf_len, "%.1f", atomic_load(&in->gain_db));
    if (!strcmp(key, "buffer")) return snprintf(buf, buf_len, "%d", atomic_load(&in->buffer_blocks));
    if (!strcmp(key, "standard_licence")) return snprintf(buf, buf_len, "%s", atomic_load(&in->standard_licence) ? "On" : "Off");
    /* The Standard pages' readout when the licence is Stage: nothing to turn. */
    if (!strcmp(key, "strike_hint") || !strcmp(key, "mics_hint")) return snprintf(buf, buf_len, "Standard only");
    if (!strcmp(key, "status")) return snprintf(buf, buf_len, "%s", STATUS_NAMES[atomic_load(&in->status)]);
    if (!strcmp(key, "underruns")) return snprintf(buf, buf_len, "%u", atomic_load(&in->underruns));

    int ready = table_ready(in);
    int cur = atomic_load(&in->cur_preset), grp = atomic_load(&in->cur_group);
    if (!strcmp(key, "instrument")) return snprintf(buf, buf_len, "%d", ready ? grp : 0);
    if (!strcmp(key, "preset")) {
        int i = ready ? cur - in->groups[grp].first : 0;
        return snprintf(buf, buf_len, "%d", (ready && i >= 0 && i < in->groups[grp].count) ? i : 0);
    }
    if (!strcmp(key, "preset_count"))
        return snprintf(buf, buf_len, "%d", ready ? in->groups[grp].count : 0);
    if (!strcmp(key, "preset_name"))
        return snprintf(buf, buf_len, "%s", ready ? in->presets[cur].name : "");
    if (!strcmp(key, "instrument_list")) {
        if (!ready || !in->instrument_list_json) return snprintf(buf, buf_len, "[]");
        return copy_out(in->instrument_list_json, in->instrument_list_len, buf, buf_len);
    }
    if (!strcmp(key, "state")) {
        int n = snprintf(buf, buf_len, "{\"gain\":%.1f,\"buffer\":%d,\"standard_licence\":%d", atomic_load(&in->gain_db),
                         atomic_load(&in->buffer_blocks), atomic_load(&in->standard_licence));
        const char *instrument = NULL, *name = NULL;

        /* Check for a saved custom preset name first (set via set_param("state")).
         * This ensures custom presets are retained across set changes. */
        pthread_mutex_lock(&in->cur_name_lock);
        if (in->cur_preset_name[0]) {
            instrument = in->cur_instrument;
            name = in->cur_preset_name;
        }
        pthread_mutex_unlock(&in->cur_name_lock);

        /* Fall back to pending or factory presets if no custom name is saved. */
        if (!name) {
            if (atomic_load(&in->pending)) {
                instrument = in->pending_instrument;
                name = in->pending_preset;
            }
            else if (ready) {
                instrument = in->presets[cur].instrument;
                name = in->presets[cur].name;
            }
        }

        if (name && n < buf_len) {
            char ei[NAME_LEN * 2], en[NAME_LEN * 2];
            json_escape(ei, sizeof ei, instrument);
            json_escape(en, sizeof en, name);
            n += snprintf(buf + n, buf_len - n, ",\"instrument\":\"%s\",\"preset\":\"%s\"", ei, en);
        }
        unsigned mask = atomic_load(&in->user_mask);
        for (int i = 0; i < N_KNOBS && n < buf_len; i++) {
            if (!(mask & (1u << i))) continue;
            float v = atomic_load(&in->user_val[i]);
            n += snprintf(buf + n, buf_len - n, ",\"%s\":%ld", KNOBS[i].key,
                          is_switch(i) ? (long)(v >= 0.5f) : lrintf(v * 100.0f));
        }
        const char *curve = NULL;
        int c = atomic_load(&in->cur_curve);
        if (atomic_load(&in->curve_pending)) curve = in->pending_curve;
        else if (c > 0 && c <= in->n_curves) curve = in->curves[c - 1].name;
        if (curve && n < buf_len) {
            char ec[NAME_LEN * 2];
            json_escape(ec, sizeof ec, curve);
            n += snprintf(buf + n, buf_len - n, ",\"velocity\":\"%s\"", ec);
        }
        if (n < buf_len) n += snprintf(buf + n, buf_len - n, "}");
        return n < buf_len ? n : -1;
    }
    if (!strcmp(key, "chain_params")) return copy_out(CHAIN_PARAMS_JSON, (int)sizeof CHAIN_PARAMS_JSON - 1, buf, buf_len);
    return -1;
}

static int v2_get_error(void *instance, char *buf, int buf_len) {
    inst_t *in = instance;
    int st = in ? atomic_load(&in->status) : ST_ERROR;
    if (!in || (st != ST_NOT_FOUND && st != ST_ERROR)) return 0;
    return snprintf(buf, buf_len, "%s", in->error);
}

static void v2_render_block(void *instance, int16_t *out, int frames) {
    inst_t *in = instance;
    memset(out, 0, sizeof(int16_t) * 2 * frames);
    if (!in || atomic_load_explicit(&in->status, memory_order_acquire) != ST_READY || frames != BLOCK)
        return;
    unsigned r = atomic_load_explicit(&in->au_r, memory_order_relaxed);
    if (atomic_load_explicit(&in->au_w, memory_order_acquire) == r) {
        atomic_fetch_add_explicit(&in->underruns, 1, memory_order_relaxed);
        sem_post(&in->wake);
        return;
    }
    float g = powf(10.0f, atomic_load_explicit(&in->gain_db, memory_order_relaxed) / 20.0f) * 32767.0f;
    float (*src)[BLOCK] = in->audio[r % RING_BLOCKS];
    for (int i = 0; i < BLOCK; i++) {
        out[2 * i] = (int16_t)lrintf(clampf(src[0][i] * g, -32767, 32767));
        out[2 * i + 1] = (int16_t)lrintf(clampf(src[1][i] * g, -32767, 32767));
    }
    atomic_store_explicit(&in->au_r, r + 1, memory_order_release);
    sem_post(&in->wake);
}

static plugin_api_v2_t g_api = {
    .api_version = MOVE_PLUGIN_API_VERSION_2,
    .create_instance = v2_create_instance,
    .destroy_instance = v2_destroy_instance,
    .on_midi = v2_on_midi,
    .set_param = v2_set_param,
    .get_param = v2_get_param,
    .get_error = v2_get_error,
    .render_block = v2_render_block,
};

plugin_api_v2_t *move_plugin_init_v2(const host_api_v1_t *host) {
    g_host = host;
    return &g_api;
}
