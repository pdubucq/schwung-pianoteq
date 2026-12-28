/* Contract test for the Pianoteq module: loads dsp.so the way Schwung's chain
 * host does (move_plugin_init_v2, dlopen/dlclose per load) and drives it
 * against a real x86-64 Pianoteq LV2, so presets, knobs, effect switches,
 * velocity curves and saved state can be checked without a Move.
 *
 * Expectations come from the presets.tsv under test, so the test follows
 * whichever presets (and packs) the table holds. Run via scripts/test.sh.
 *
 * Usage: host_test <dsp.so> <module_dir> <presets.tsv> */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "host/plugin_api_v1.h"

static plugin_api_v2_t *api;
static int failures;

static void host_log(const char *msg) { printf("  [log] %s\n", msg); }
static void host_log_stderr(const char *msg) { fprintf(stderr, "  [log] %s\n", msg); }

static const char *get(void *inst, const char *key) {
    static char buf[8][65536];
    static int slot;
    char *b = buf[slot++ % 8];
    int n = api->get_param(inst, key, b, sizeof buf[0]);
    if (n < 0) strcpy(b, "<none>");
    return b;
}

static void check(int ok, const char *what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}

/* Audio-level checks measure sound. An unactivated licensed Pianoteq (Docker
 * has no licence; only the Move is activated) renders silence, so they could
 * only fail on that. Once the canary note in main() has set audio_silent they
 * report SKIP instead; every other check still gates. */
static int audio_silent;
static void check_audio(int ok, const char *what) {
    if (audio_silent) { printf("SKIP %s (no audio output)\n", what); return; }
    check(ok, what);
}

static void wait_ready(void *inst) {
    for (int i = 0; i < 600 && strcmp(get(inst, "status"), "Ready"); i++) usleep(50000);
}

/* ---- the chain host dlcloses a synth's dsp.so when the slot switches to
 * another module, and dlopens it again when it comes back ---- */
static void *g_so;
static const char *g_so_path;
static host_api_v1_t g_host = { .api_version = 1, .sample_rate = 44100, .frames_per_block = 128,
                                .log = host_log };
static void load_module(void) {
    g_so = dlopen(g_so_path, RTLD_NOW);
    if (!g_so) { fprintf(stderr, "%s\n", dlerror()); exit(1); }
    api = ((move_plugin_init_v2_fn)dlsym(g_so, MOVE_PLUGIN_INIT_V2_SYMBOL))(&g_host);
}
static void reload_module(void) {
    dlclose(g_so);
    load_module();
}

/* ---- presets.tsv, as the module reads it ---- */
#define MAX_ROWS 1024
static struct { char instrument[96], name[96], knobs[1024]; int group, index; } rows[MAX_ROWS];
static int n_rows, n_groups;

static void load_table(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    static char line[16384];
    while (n_rows < MAX_ROWS && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *inst = strtok(line, "\t"), *name = strtok(NULL, "\t");
        strtok(NULL, "\t");
        char *knobs = strtok(NULL, "\t");
        if (!inst || !name) continue;
        snprintf(rows[n_rows].instrument, sizeof rows[0].instrument, "%s", inst);
        snprintf(rows[n_rows].name, sizeof rows[0].name, "%s", name);
        snprintf(rows[n_rows].knobs, sizeof rows[0].knobs, "%s", knobs ? knobs : "");
        if (!n_rows || strcmp(rows[n_rows - 1].instrument, inst)) { n_groups++; rows[n_rows].index = 0; }
        else rows[n_rows].index = rows[n_rows - 1].index + 1;
        rows[n_rows].group = n_groups - 1;
        n_rows++;
    }
    fclose(f);
}

/* A row's "key=value" from the knob column, as text ("" if absent). */
static const char *row_value(int r, const char *key) {
    static char out[4][64];
    static int slot;
    char *o = out[slot++ % 4];
    o[0] = 0;
    char pat[64];
    snprintf(pat, sizeof pat, "%s=", key);
    for (const char *s = rows[r].knobs; (s = strstr(s, pat)); s++)
        if (s == rows[r].knobs || s[-1] == ';') {
            sscanf(s + strlen(pat), "%63[^;]", o);
            break;
        }
    return o;
}
static int row_percent(int r, const char *key) { return (int)lrint(atof(row_value(r, key)) * 100.0); }
static int find_row(int want_amp) {
    for (int r = 0; r < n_rows; r++)
        if ((atoi(row_value(r, "amp_slot")) > 0) == want_amp) return r;
    return -1;
}
static void select_row(void *inst, int r) {
    char v[16];
    snprintf(v, sizeof v, "%d", rows[r].group);
    api->set_param(inst, "instrument", v);
    snprintf(v, sizeof v, "%d", rows[r].index);
    api->set_param(inst, "preset", v);
}

/* Index of `label` in an items list like [{"label":"Off"},{"label":"soft"}]. */
static int list_index(const char *json, const char *label) {
    char pat[128];
    snprintf(pat, sizeof pat, "\"label\":\"%s\"", label);
    const char *at = strstr(json, pat);
    if (!at) return -1;
    int i = 0;
    for (const char *s = json; (s = strstr(s, "\"label\":\"")) && s < at; s++) i++;
    return i;
}

/* ---- listening ---- */
static void render_for(void *inst, int blocks) {
    int16_t out[256];
    for (int b = 0; b < blocks; b++) { api->render_block(inst, out, 128); usleep(2900); }
}

/* Plays middle C at `vel` for ~1 s of callback-paced blocks; RMS in dB. */
static double play_vel(void *inst, int vel) {
    int16_t out[256];
    double acc = 0;
    int n = 0;
    uint8_t on[3] = { 0x90, 60, (uint8_t)vel }, off[3] = { 0x80, 60, 0 };
    api->on_midi(inst, on, 3, 0);
    for (int b = 0; b < 344; b++) {
        api->render_block(inst, out, 128);
        for (int i = 0; i < 256; i++) acc += (double)out[i] * out[i];
        n += 256;
        usleep(2900);
    }
    api->on_midi(inst, off, 3, 0);
    render_for(inst, 200);
    return 10 * log10(acc / n / (32768.0 * 32768.0) + 1e-12);
}
static double play(void *inst) { return play_vel(inst, 100); }

/* First-difference energy over signal energy for a held note: Condition's
 * "worn" end makes it far duller, which is easy to see here. */
static double brightness(void *inst) {
    int16_t out[256];
    double e = 0, d = 0, prev = 0;
    uint8_t on[3] = { 0x90, 60, 110 }, off[3] = { 0x80, 60, 0 };
    api->on_midi(inst, on, 3, 0);
    for (int b = 0; b < 344; b++) {
        api->render_block(inst, out, 128);
        for (int i = 0; i < 256; i += 2) {
            double x = out[i];
            e += x * x;
            d += (x - prev) * (x - prev);
            prev = x;
        }
        usleep(2900);
    }
    api->on_midi(inst, off, 3, 0);
    render_for(inst, 200);
    return d / (e + 1e-9);
}

/* Pianoteq applies parameter changes on its own thread, within about a second
 * of the block that carried them -- so keep rendering, as the Move does. */
static void settle(void *inst) { render_for(inst, 520); }

int main(int argc, char **argv) {
    /* --contract <dsp.so> <module_dir>: print what the plugin serves as its
     * UI contract, for tests/check_contract.py. Needs no Pianoteq. */
    if (argc >= 4 && !strcmp(argv[1], "--contract")) {
        g_host.log = host_log_stderr; /* stdout carries only the JSON */
        g_so_path = argv[2];
        load_module();
        void *inst = api->create_instance(argv[3], NULL);
        printf("{\"ui_hierarchy\":%s,\n\"chain_params\":%s}\n", get(inst, "ui_hierarchy"), get(inst, "chain_params"));
        api->destroy_instance(inst);
        return 0;
    }
    if (argc < 4) { fprintf(stderr, "usage: %s <dsp.so> <module_dir> <presets.tsv>\n", argv[0]); return 2; }
    g_so_path = argv[1];
    load_table(argv[3]);
    printf("  table: %d presets in %d instruments\n", n_rows, n_groups);
    load_module();
    char what[256];

    /* -- loading and the contract -- */
    void *a = api->create_instance(argv[2], NULL);
    check(a != NULL, "create_instance");
    const char *hier = get(a, "ui_hierarchy");
    check(strstr(hier, "\"items_param\":\"instrument_list\"") && strstr(hier, "\"items_param\":\"velocity_list\"") &&
          strstr(hier, "\"amp_present\""), "plugin serves ui_hierarchy (a synth's is asked of the plugin)");
    wait_ready(a);
    check(!strcmp(get(a, "status"), "Ready"), "plugin reaches Ready");
    check(!strcmp(get(a, "preset_name"), rows[0].name), "default preset is the first in the table");
    /* The Standard-only knobs are always declared - the Schwung host hides
     * them via visible_if when the licence switch is off - and the switch
     * defaults to On so a fresh install shows the full editor. */
    check(strstr(get(a, "ui_hierarchy"), "\"hammer_hardness\"") != NULL &&
          strstr(get(a, "ui_hierarchy"), "\"standard_licence\"") != NULL,
          "Strike knobs declared, gated by the Standard Licence switch");
    check(!strcmp(get(a, "standard_licence"), "On"), "Standard Licence defaults to On");

    /* -- sound knobs -- */
    snprintf(what, sizeof what, "knobs show the preset's own values (dynamics %s, rev mix %s, delay %s)",
             get(a, "dynamics"), get(a, "reverb_mix"), get(a, "delay_mix"));
    check(atoi(get(a, "dynamics")) == row_percent(0, "dynamics") &&
          atoi(get(a, "reverb_mix")) == row_percent(0, "reverb_mix") &&
          atoi(get(a, "delay_mix")) == row_percent(0, "delay_mix"), what);
    /* Canary note: an unactivated licensed Pianoteq (Docker has no licence;
     * only the Move is activated) renders silence, and every audio-level
     * check below would fail on that alone. Detect it once here; those checks
     * then report SKIP. Everything else still gates. */
    audio_silent = play(a) < -100.0;
    if (audio_silent)
        printf("  NOTE: Pianoteq renders silence (unactivated copy in Docker?);\n"
               "        audio-level checks are reported as SKIP\n");
    double fresh = brightness(a);
    api->set_param(a, "condition", "100");
    settle(a);
    double worn = brightness(a);
    printf("  brightness: condition 0 %.4f, condition 100 %.4f\n", fresh, worn);
    check(!strcmp(get(a, "condition"), "100"), "a turned knob reads back its value");
    check_audio(worn < fresh * 0.6, "turning Condition changes the sound");

    /* -- effect switches -- */
    snprintf(what, sizeof what, "effect page shows the preset's slots (%s %s, %s %s, %s %s)",
             get(a, "fx1_type"), get(a, "fx1_on"), get(a, "fx2_type"), get(a, "fx2_on"),
             get(a, "fx3_type"), get(a, "fx3_on"));
    check(!strcmp(get(a, "fx1_on"), atoi(row_value(0, "fx1_on")) ? "On" : "Off") &&
          strcmp(get(a, "fx1_type"), "<none>") != 0, what);
    const char *flip = !strcmp(get(a, "fx1_on"), "On") ? "Off" : "On";
    api->set_param(a, "fx1_on", flip);
    check(!strcmp(get(a, "fx1_on"), flip), "an effect switch toggles");

    /* -- amp -- */
    int no_amp = find_row(0), with_amp = find_row(1);
    if (no_amp >= 0) {
        select_row(a, no_amp);
        usleep(200000);
        check(!strcmp(get(a, "amp_present"), "0"), "no Amp page for a preset without a Combo amp");
    }
    if (with_amp >= 0) {
        select_row(a, with_amp);
        usleep(300000);
        int slot = atoi(row_value(with_amp, "amp_slot"));
        snprintf(what, sizeof what, "Amp page for \"%s\" (Combo in slot %d, drive %s)", rows[with_amp].name, slot,
                 get(a, "amp_drive"));
        check(!strcmp(get(a, "amp_present"), "1") && atoi(get(a, "amp_drive")) == row_percent(with_amp, "amp_drive"),
              what);
        check(!strcmp(get(a, "fx1_on"), atoi(row_value(with_amp, "fx1_on")) ? "On" : "Off"),
              "choosing a preset resets turned switches to its values");
        api->set_param(a, "amp_on", "On");
        api->set_param(a, "amp_drive", "100");
        settle(a);
        double amp_on = play(a);
        api->set_param(a, "amp_on", "Off");
        char fx_key[8];
        snprintf(fx_key, sizeof fx_key, "fx%d_on", slot);
        check(!strcmp(get(a, fx_key), "Off"), "Amp and its slot's effect switch stay in step");
        settle(a);
        double amp_off = play(a);
        printf("  level: amp on (drive 100) %.1f dB, amp off %.1f dB\n", amp_on, amp_off);
        check_audio(fabs(amp_on - amp_off) > 0.5, "switching the amp changes the sound");
    }

    /* -- velocity curves -- */
    const char *list = get(a, "velocity_list");
    printf("  velocity curves: %s\n", list);
    int soft = list_index(list, "soft");
    check(list_index(list, "Off") == 0 && soft > 0 && list_index(list, "linear") > 0 && list_index(list, "junk") < 0,
          "velocity curves listed by file name, unreadable files left out");
    select_row(a, 0);
    usleep(300000);
    settle(a);
    double plain = play_vel(a, 100);
    char idx[8];
    snprintf(idx, sizeof idx, "%d", soft);
    api->set_param(a, "velocity_curve", idx);
    double curved = play_vel(a, 100);
    printf("  level at velocity 100: no curve %.1f dB, \"soft\" curve %.1f dB\n", plain, curved);
    check_audio(curved < plain - 6, "a velocity curve changes how hard notes play");

    /* -- saved state -- */
    select_row(a, n_rows > 3 && rows[3].group == 0 ? 3 : 0);
    usleep(300000);
    char want_name[256], saved[1024];
    snprintf(want_name, sizeof want_name, "%s", get(a, "preset_name"));
    /* How Condition sounds on this preset, live, as the reference for the
     * restored instance below (its effect differs from preset to preset). */
    api->set_param(a, "velocity_curve", "0");
    api->set_param(a, "condition", "0");
    settle(a);
    double live_fresh = brightness(a);
    api->set_param(a, "condition", "100");
    settle(a);
    double live_worn = brightness(a);
    api->set_param(a, "velocity_curve", idx);
    api->set_param(a, "gain", "-9");
    api->set_param(a, "fx2_on", "Off");
    snprintf(saved, sizeof saved, "%s", get(a, "state"));
    printf("  state: %s\n", saved);
    check(strstr(saved, want_name) && strstr(saved, "\"gain\":-9.0") && strstr(saved, "\"condition\":100") &&
          strstr(saved, "\"fx2_on\":0") && strstr(saved, "\"velocity\":\"soft\"") && !strstr(saved, "dynamics"),
          "state carries preset, gain, velocity curve and only the turned knobs");
    api->destroy_instance(a);
    reload_module();

    /* A fresh instance restored before it has loaded, as a slot restore does. */
    void *b = api->create_instance(argv[2], NULL);
    api->set_param(b, "state", saved);
    check(!strcmp(get(b, "state"), saved), "state read back immediately matches what was written");
    wait_ready(b);
    usleep(300000);
    check(!strcmp(get(b, "preset_name"), want_name), "restored instance is on the saved preset");
    check(!strcmp(get(b, "state"), saved), "restored state round-trips exactly");
    check(!strcmp(get(b, "fx2_on"), "Off") && atoi(get(b, "velocity_curve")) == soft,
          "restored instance shows the saved switch and velocity curve");
    api->set_param(b, "velocity_curve", "0"); /* a soft curve masks the Condition comparison */
    settle(b);
    double restored_bright = brightness(b);
    printf("  brightness on \"%s\": live condition 0 %.4f, live condition 100 %.4f, restored (saved 100) %.4f\n",
           want_name, live_fresh, live_worn, restored_bright);
    check_audio(fabs(restored_bright - live_worn) < fabs(restored_bright - live_fresh),
                "the saved knob is applied to the sound after restore");
    api->destroy_instance(b);

    /* -- switching away and back, as a set change does -- */
    for (int round = 0; round < 3; round++) {
        reload_module();
        void *c = api->create_instance(argv[2], NULL);
        wait_ready(c);
        char g[8];
        snprintf(g, sizeof g, "%d", (round + 1) % n_groups);
        api->set_param(c, "instrument", g);
        usleep(200000);
        double lvl = play(c);
        int ready = !strcmp(get(c, "status"), "Ready");
        snprintf(what, sizeof what, "reload round %d plays (%.1f dB, \"%s\")", round, lvl, get(c, "preset_name"));
        check_audio(lvl > -80 && ready, what);
        /* A SKIP above must not swallow a slot that never reached Ready. */
        if (audio_silent) check(ready, "reload round reaches Ready");
        api->destroy_instance(c);
    }

    /* Exit with one instance still loaded, as Move does at power-off; the
     * module's exit handler must leave Pianoteq's destructors a clean slate. */
    void *live = api->create_instance(argv[2], NULL);
    wait_ready(live);
    check_audio(play(live) > -80, "instance left running at exit plays");

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
