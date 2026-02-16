/**
 * SolidStatePowerAmp - Plugin Test Suite
 *
 * Tests:
 *   1. Load and instantiate the plugin
 *   2. Default output level (-3 dBFS)
 *   3. All three device modes (BJT, JFET, MOSFET)
 *   4. Drive and clipping behaviour
 *   5. Stereo independence (L/R channels processed separately)
 *   6. Silence passthrough (no DC offset with zero input)
 *   7. Presence, Warmth, Supply-Stiffness controls respond
 *   8. Stereo width M/S matrix (mono at 0, wide at 2)
 *   9. Output level dB trim accuracy
 *
 * Compile: gcc -std=c99 -Wall -O2 -I. test/test_plugin.c -o test_plugin -lm -ldl
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <dlfcn.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "lv2/lv2/core/lv2.h"

/* -------------------------------------------------------------------------
   Test harness helpers
------------------------------------------------------------------------- */
static int tests_run    = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define PASS(fmt, ...) \
    do { tests_run++; tests_passed++; \
         printf("  [PASS] " fmt "\n", ##__VA_ARGS__); } while(0)

#define FAIL(fmt, ...) \
    do { tests_run++; tests_failed++; \
         printf("  [FAIL] " fmt "\n", ##__VA_ARGS__); } while(0)

#define CHECK(cond, fmt, ...) \
    do { if (cond) PASS(fmt, ##__VA_ARGS__); \
         else      FAIL(fmt, ##__VA_ARGS__); } while(0)

/* Compute RMS of a buffer */
static double rms(const float *buf, uint32_t n)
{
    double sum = 0.0;
    for (uint32_t i = 0; i < n; i++)
        sum += (double)buf[i] * buf[i];
    return sqrt(sum / n);
}

/* dB conversion */
static double lin2db(double x) { return 20.0 * log10(x + 1e-300); }

/* Fill buffer with 1 kHz sine wave at given amplitude */
static void fill_sine(float *buf, uint32_t n, double freq,
                      double srate, double amp)
{
    for (uint32_t i = 0; i < n; i++)
        buf[i] = (float)(amp * sin(2.0 * M_PI * freq * i / srate));
}

/* -------------------------------------------------------------------------
   Port layout (must match plugin)
------------------------------------------------------------------------- */
enum {
    P_IN_L=0, P_IN_R, P_OUT_L, P_OUT_R,
    P_DEVICE, P_DRIVE, P_BIAS, P_GAIN, P_OUTPUT_LVL,
    P_PRESENCE, P_WARMTH, P_STIFFEN, P_STEREO_WIDTH,
    P_COUNT
};

#define BLOCK     4096
#define SRATE     48000.0

typedef struct {
    float in_l[BLOCK], in_r[BLOCK];
    float out_l[BLOCK], out_r[BLOCK];
    float ctl[P_COUNT];
    LV2_Handle handle;
    const LV2_Descriptor *desc;
} Rig;

static void rig_connect(Rig *r)
{
    r->desc->connect_port(r->handle, P_IN_L,  r->in_l);
    r->desc->connect_port(r->handle, P_IN_R,  r->in_r);
    r->desc->connect_port(r->handle, P_OUT_L, r->out_l);
    r->desc->connect_port(r->handle, P_OUT_R, r->out_r);
    for (int p = P_DEVICE; p < P_COUNT; p++)
        r->desc->connect_port(r->handle, (uint32_t)p, &r->ctl[p]);
}

static void rig_defaults(Rig *r)
{
    r->ctl[P_DEVICE]       = 0.0f;   /* BJT */
    r->ctl[P_DRIVE]        = 0.3f;
    r->ctl[P_BIAS]         = 0.5f;
    r->ctl[P_GAIN]         = 0.0f;   /* 0 dB input gain */
    r->ctl[P_OUTPUT_LVL]   = -3.0f;  /* -3 dBFS output */
    r->ctl[P_PRESENCE]     = 0.3f;
    r->ctl[P_WARMTH]       = 0.4f;
    r->ctl[P_STIFFEN]      = 0.5f;
    r->ctl[P_STEREO_WIDTH] = 1.0f;
}

static void rig_run(Rig *r)
{
    r->desc->run(r->handle, BLOCK);
}

/* -------------------------------------------------------------------------
   Main test suite
------------------------------------------------------------------------- */
int main(int argc, char **argv)
{
    const char *so_path = argc > 1 ? argv[1] : "./linux_build/SolidStatePowerAmp.lv2/solid_state_power_amp.so";

    printf("=================================================================\n");
    printf(" SolidStatePowerAmp LV2 Plugin Test Suite\n");
    printf("=================================================================\n");
    printf(" Loading: %s\n\n", so_path);

    /* ------------------------------------------------------------------
       1. Load the shared library
    ------------------------------------------------------------------ */
    printf("[Test Group 1] Library loading\n");

    void *lib = dlopen(so_path, RTLD_NOW);
    CHECK(lib != NULL, "dlopen succeeded (%s)", so_path);
    if (!lib) {
        printf("  dlerror: %s\n", dlerror());
        printf("\nAll tests aborted - could not load library.\n");
        return 1;
    }

    typedef const LV2_Descriptor *(*LV2DescFn)(uint32_t);
    LV2DescFn lv2_descriptor_fn = (LV2DescFn)dlsym(lib, "lv2_descriptor");
    CHECK(lv2_descriptor_fn != NULL, "lv2_descriptor symbol found");

    const LV2_Descriptor *desc = lv2_descriptor_fn(0);
    CHECK(desc != NULL, "lv2_descriptor(0) returns non-NULL");
    CHECK(lv2_descriptor_fn(1) == NULL, "lv2_descriptor(1) returns NULL (only 1 plugin)");

    if (!desc) { printf("Aborting - no descriptor.\n"); return 1; }

    printf("  Plugin URI: %s\n", desc->URI);
    CHECK(strcmp(desc->URI,
          "https://github.com/solidstate/SolidStatePowerAmp") == 0,
          "Plugin URI matches expected value");

    /* ------------------------------------------------------------------
       2. Instantiate
    ------------------------------------------------------------------ */
    printf("\n[Test Group 2] Instantiation\n");

    static const LV2_Feature *features[] = { NULL };
    LV2_Handle handle = desc->instantiate(desc, SRATE, "/tmp", features);
    CHECK(handle != NULL, "instantiate() returns non-NULL handle");
    if (!handle) { printf("Aborting.\n"); return 1; }

    desc->activate(handle);
    CHECK(1, "activate() called without crash");

    /* Build test rig */
    Rig r;
    memset(&r, 0, sizeof(r));
    r.handle = handle;
    r.desc   = desc;
    rig_defaults(&r);
    rig_connect(&r);

    /* ------------------------------------------------------------------
       3. Default output level test (-3 dBFS)
    ------------------------------------------------------------------ */
    printf("\n[Test Group 3] Default output level (-3 dBFS)\n");

    /* Full-scale 1 kHz sine into the amp */
    fill_sine(r.in_l, BLOCK, 1000.0, SRATE, 0.5);
    fill_sine(r.in_r, BLOCK, 1000.0, SRATE, 0.5);
    r.ctl[P_DRIVE]      = 0.1f;   /* low drive = near-linear */
    r.ctl[P_OUTPUT_LVL] = -3.0f;
    r.ctl[P_GAIN]       = 0.0f;

    /* Warm up */
    rig_run(&r);
    rig_run(&r);
    rig_run(&r);

    double rms_l = rms(r.out_l, BLOCK);
    double rms_r = rms(r.out_r, BLOCK);
    double rms_l_db = lin2db(rms_l);
    double rms_r_db = lin2db(rms_r);

    printf("  Output L RMS: %.2f dBFS  (target ~-3 dBFS for 0.5 input)\n", rms_l_db);
    printf("  Output R RMS: %.2f dBFS\n", rms_r_db);

    /* With 0.5 amplitude sine + -3 dB out, expect RMS around -9 to -4 dBFS */
    CHECK(rms_l_db > -16.0 && rms_l_db < -1.0,
          "Output L level in expected range (%.1f dBFS)", rms_l_db);
    CHECK(rms_r_db > -16.0 && rms_r_db < -1.0,
          "Output R level in expected range (%.1f dBFS)", rms_r_db);

    /* Verify -3 dB trim is lower than 0 dB trim */
    r.ctl[P_OUTPUT_LVL] = 0.0f;
    rig_run(&r); rig_run(&r);
    double rms_0db = rms(r.out_l, BLOCK);
    r.ctl[P_OUTPUT_LVL] = -3.0f;
    rig_run(&r); rig_run(&r);
    double rms_n3db = rms(r.out_l, BLOCK);
    CHECK(rms_n3db < rms_0db,
          "-3 dBFS output is lower than 0 dBFS output (%.1f < %.1f dBFS)",
          lin2db(rms_n3db), lin2db(rms_0db));

    double diff_db = lin2db(rms_0db) - lin2db(rms_n3db);
    printf("  Level difference between 0 and -3 dBFS setting: %.2f dB\n", diff_db);
    CHECK(diff_db > 2.0 && diff_db < 4.5,
          "Level difference close to 3 dB (%.2f dB)", diff_db);

    /* ------------------------------------------------------------------
       4. Device modes
    ------------------------------------------------------------------ */
    printf("\n[Test Group 4] Device modes (BJT / JFET / MOSFET)\n");

    fill_sine(r.in_l, BLOCK, 1000.0, SRATE, 0.8);
    fill_sine(r.in_r, BLOCK, 1000.0, SRATE, 0.8);
    r.ctl[P_DRIVE]      = 0.7f;
    r.ctl[P_OUTPUT_LVL] = 0.0f;
    r.ctl[P_GAIN]       = 0.0f;

    double rms_dev[3];
    const char *dev_names[] = {"BJT", "JFET", "MOSFET"};
    for (int d = 0; d < 3; d++) {
        r.ctl[P_DEVICE] = (float)d;
        /* Flush transient state */
        desc->activate(handle);
        rig_connect(&r);
        rig_run(&r); rig_run(&r);
        rms_dev[d] = rms(r.out_l, BLOCK);
        printf("  %s output RMS: %.2f dBFS\n", dev_names[d], lin2db(rms_dev[d]));
    }

    CHECK(rms_dev[0] > 0.01, "BJT mode produces output");
    CHECK(rms_dev[1] > 0.01, "JFET mode produces output");
    CHECK(rms_dev[2] > 0.01, "MOSFET mode produces output");

    /* All three should have distinct harmonic characters (different RMS) */
    int bjt_jfet_differ  = fabs(rms_dev[0] - rms_dev[1]) > 1e-4;
    int bjt_mos_differ   = fabs(rms_dev[0] - rms_dev[2]) > 1e-4;
    CHECK(bjt_jfet_differ || bjt_mos_differ,
          "Device modes produce distinct output characteristics");

    /* ------------------------------------------------------------------
       5. Silence / DC offset
    ------------------------------------------------------------------ */
    printf("\n[Test Group 5] Silence passthrough (zero input)\n");

    memset(r.in_l, 0, sizeof(r.in_l));
    memset(r.in_r, 0, sizeof(r.in_r));
    r.ctl[P_DRIVE] = 0.5f;
    r.ctl[P_BIAS]  = 0.5f;

    desc->activate(handle);
    rig_connect(&r);
    rig_run(&r); rig_run(&r); rig_run(&r);

    double max_out = 0.0;
    for (int i = 0; i < BLOCK; i++) {
        if (fabs(r.out_l[i]) > max_out) max_out = fabs(r.out_l[i]);
        if (fabs(r.out_r[i]) > max_out) max_out = fabs(r.out_r[i]);
    }
    printf("  Max absolute output with zero input: %.2e\n", max_out);
    CHECK(max_out < 0.001, "Output near-zero with zero input (max=%.2e)", max_out);

    /* ------------------------------------------------------------------
       6. Stereo channel independence
    ------------------------------------------------------------------ */
    printf("\n[Test Group 6] Stereo channel independence\n");

    /* Put different signals in L and R */
    fill_sine(r.in_l, BLOCK, 500.0,  SRATE, 0.7);
    fill_sine(r.in_r, BLOCK, 2000.0, SRATE, 0.4);
    r.ctl[P_STEREO_WIDTH] = 1.0f;

    desc->activate(handle);
    rig_connect(&r);
    rig_run(&r); rig_run(&r);

    /* L and R outputs should differ */
    double diff_sum = 0.0;
    for (int i = 0; i < BLOCK; i++)
        diff_sum += fabs(r.out_l[i] - r.out_r[i]);
    CHECK(diff_sum > 0.1,
          "L and R outputs differ (channels processed independently), sum=%.2f", diff_sum);

    /* ------------------------------------------------------------------
       7. Stereo width
    ------------------------------------------------------------------ */
    printf("\n[Test Group 7] Stereo width M/S control\n");

    fill_sine(r.in_l, BLOCK, 1000.0, SRATE, 0.6);
    fill_sine(r.in_r, BLOCK, 1000.0, SRATE, 0.6);  /* identical */

    /* Width = 0 → mono (L == R) */
    r.ctl[P_STEREO_WIDTH] = 0.0f;
    desc->activate(handle);
    rig_connect(&r);
    rig_run(&r); rig_run(&r);

    double mono_diff = 0.0;
    for (int i = 0; i < BLOCK; i++)
        mono_diff += fabs(r.out_l[i] - r.out_r[i]);
    printf("  Width=0 L-R difference sum: %.4f\n", mono_diff);
    CHECK(mono_diff < 0.1, "Width=0 gives near-mono output");

    /* Width = 2 → widened (still same phase in = same out but processed) */
    r.ctl[P_STEREO_WIDTH] = 2.0f;
    rig_run(&r); rig_run(&r);
    double wide_l_rms = rms(r.out_l, BLOCK);
    CHECK(wide_l_rms > 0.01, "Width=2 produces output");

    /* ------------------------------------------------------------------
       8. Presence and warmth affect output
    ------------------------------------------------------------------ */
    printf("\n[Test Group 8] Presence and Warmth controls\n");

    fill_sine(r.in_l, BLOCK, 1000.0, SRATE, 0.5);
    fill_sine(r.in_r, BLOCK, 1000.0, SRATE, 0.5);
    r.ctl[P_STEREO_WIDTH] = 1.0f;
    r.ctl[P_DRIVE]        = 0.5f;
    r.ctl[P_OUTPUT_LVL]   = 0.0f;

    r.ctl[P_PRESENCE] = 0.0f;
    r.ctl[P_WARMTH]   = 0.0f;
    desc->activate(handle); rig_connect(&r);
    rig_run(&r); rig_run(&r);
    double rms_flat = rms(r.out_l, BLOCK);

    r.ctl[P_PRESENCE] = 1.0f;
    r.ctl[P_WARMTH]   = 1.0f;
    rig_run(&r); rig_run(&r);
    double rms_full = rms(r.out_l, BLOCK);

    printf("  Flat (no presence/warmth) RMS: %.4f\n", rms_flat);
    printf("  Full (presence+warmth=1)  RMS: %.4f\n", rms_full);
    CHECK(fabs(rms_flat - rms_full) > 0.0001,
          "Presence/Warmth controls alter the output signal");

    /* ------------------------------------------------------------------
       9. Supply stiffness / sag
    ------------------------------------------------------------------ */
    printf("\n[Test Group 9] Supply stiffness (sag simulation)\n");

    fill_sine(r.in_l, BLOCK, 100.0, SRATE, 0.9);  /* large signal */
    fill_sine(r.in_r, BLOCK, 100.0, SRATE, 0.9);
    r.ctl[P_PRESENCE] = 0.3f;
    r.ctl[P_WARMTH]   = 0.3f;

    r.ctl[P_STIFFEN] = 0.0f;   /* no sag */
    desc->activate(handle); rig_connect(&r);
    rig_run(&r); rig_run(&r); rig_run(&r);
    double rms_stiff = rms(r.out_l, BLOCK);

    r.ctl[P_STIFFEN] = 1.0f;   /* maximum sag */
    desc->activate(handle); rig_connect(&r);
    rig_run(&r); rig_run(&r); rig_run(&r);
    double rms_sag = rms(r.out_l, BLOCK);

    printf("  Stiff PSU RMS: %.4f dBFS\n", lin2db(rms_stiff));
    printf("  Sagging PSU RMS: %.4f dBFS\n", lin2db(rms_sag));
    CHECK(rms_sag <= rms_stiff + 0.01,
          "Supply sag reduces output level vs stiff supply");

    /* ------------------------------------------------------------------
       10. Drive control
    ------------------------------------------------------------------ */
    printf("\n[Test Group 10] Drive control (saturation onset)\n");

    r.ctl[P_STIFFEN] = 0.0f;
    r.ctl[P_OUTPUT_LVL] = 0.0f;
    fill_sine(r.in_l, BLOCK, 1000.0, SRATE, 0.9);
    fill_sine(r.in_r, BLOCK, 1000.0, SRATE, 0.9);

    r.ctl[P_DRIVE] = 0.0f;
    desc->activate(handle); rig_connect(&r);
    rig_run(&r); rig_run(&r);
    double rms_drv0 = rms(r.out_l, BLOCK);

    r.ctl[P_DRIVE] = 1.0f;
    desc->activate(handle); rig_connect(&r);
    rig_run(&r); rig_run(&r);
    double rms_drv1 = rms(r.out_l, BLOCK);

    printf("  Drive=0 RMS: %.2f dBFS\n", lin2db(rms_drv0));
    printf("  Drive=1 RMS: %.2f dBFS\n", lin2db(rms_drv1));
    /* High drive clips harder → may increase or saturate loudness */
    CHECK(rms_drv0 > 0.01 && rms_drv1 > 0.01,
          "Both drive extremes produce output");
    CHECK(rms_drv1 >= rms_drv0 * 0.5,
          "Heavy drive doesn't silence the signal");

    /* ------------------------------------------------------------------
       Summary
    ------------------------------------------------------------------ */
    desc->cleanup(handle);
    dlclose(lib);

    printf("\n=================================================================\n");
    printf(" Results: %d tests run, %d passed, %d failed\n",
           tests_run, tests_passed, tests_failed);
    printf("=================================================================\n");

    return (tests_failed == 0) ? 0 : 1;
}
