/**
 * SolidStatePowerAmp - LV2 Plugin
 * True Stereo Solid State Power Amplifier Simulator
 *
 * Simulates BJT (Bipolar Junction Transistor), JFET, and MOSFET
 * power amplifier characteristics with adjustable parameters.
 *
 * Default output level: -3 dBFS
 *
 * Author: SolidStatePowerAmp Project
 * License: ISC
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "lv2/lv2/core/lv2.h"

/*---------------------------------------------------------------------------
  Plugin URI
---------------------------------------------------------------------------*/
#define PLUGIN_URI "https://github.com/solidstate/SolidStatePowerAmp"

/*---------------------------------------------------------------------------
  Port indices
---------------------------------------------------------------------------*/
typedef enum {
    /* Audio */
    PORT_IN_L    = 0,
    PORT_IN_R    = 1,
    PORT_OUT_L   = 2,
    PORT_OUT_R   = 3,
    /* Controls */
    PORT_DEVICE     = 4,   /* 0=BJT  1=JFET  2=MOSFET */
    PORT_DRIVE      = 5,   /* 0.0 – 1.0  input drive (clip/saturation)    */
    PORT_BIAS       = 6,   /* 0.0 – 1.0  operating-point / asymmetry      */
    PORT_GAIN       = 7,   /* dB: -24 … +24, default 0                   */
    PORT_OUTPUT_LVL = 8,   /* dB: -60 … 0,  default -3                   */
    PORT_PRESENCE   = 9,   /* 0.0 – 1.0  upper-mid boost                 */
    PORT_WARMTH     = 10,  /* 0.0 – 1.0  low-order harmonic richness      */
    PORT_STIFFEN    = 11,  /* 0.0 – 1.0  supply-rail stiffness / dynamics */
    PORT_STEREO_WIDTH = 12,/* 0.0 – 2.0, 1.0 = normal                    */
    PORT_COUNT      = 13
} PortIndex;

/*---------------------------------------------------------------------------
  Helper: soft-clip functions per device type
---------------------------------------------------------------------------*/

/* BJT – smooth asymmetric tanh-based saturation with 2nd/3rd harmonics   */
static inline float bjt_clip(float x, float drive, float bias, float warmth)
{
    /* Bias shifts the operating point (asymmetry like class-AB) */
    float d   = 1.0f + drive * 15.0f;
    float b   = (bias - 0.5f) * 0.4f;

    float y = x * d + b;

    /* Forward Gummel-Poon-like model: I_c ≈ tanh */
    float clipped = tanhf(y) / tanhf(d);

    /* Add 2nd harmonic for warmth */
    float h2 = warmth * 0.06f * clipped * clipped;
    return clipped + h2 - b * 0.5f;
}

/* JFET – square-law saturation (depletion mode), asymmetric pinch-off    */
static inline float jfet_clip(float x, float drive, float bias, float warmth)
{
    float d   = 1.0f + drive * 10.0f;
    float vp  = 1.0f - bias * 0.8f;   /* pinch-off voltage bias */

    float y = x * d;

    /* JFET square law: Id ∝ (1 – Vgs/Vp)^2  mapped to −1…+1 */
    float absY = fabsf(y);
    float sign  = (y >= 0.0f) ? 1.0f : -1.0f;

    float norm  = absY / (vp + 1e-6f);
    float clipped;
    if (norm >= 1.0f) {
        clipped = sign * 1.0f;
    } else {
        /* smooth square-law region */
        clipped = sign * (1.0f - (1.0f - norm) * (1.0f - norm));
    }

    /* Asymmetry: positive half slightly harder */
    if (y > 0.0f)
        clipped *= (1.0f + bias * 0.1f);

    /* Odd 3rd harmonic character */
    float h3 = warmth * 0.04f * clipped * clipped * clipped;
    return (clipped + h3) / (1.0f + fabsf(h3));
}

/* MOSFET – harder knee, gate threshold, cross-over artefact suppression   */
static inline float mosfet_clip(float x, float drive, float bias, float warmth)
{
    float vt  = 0.3f + (1.0f - bias) * 0.4f;   /* threshold voltage */
    float d   = 1.0f + drive * 12.0f;
    float mu  = 1.5f + drive * 2.0f;            /* carrier mobility factor */

    float y = x * d;
    float absY = fabsf(y);
    float sign  = (y >= 0.0f) ? 1.0f : -1.0f;

    float clipped;
    if (absY < vt) {
        /* Sub-threshold region (near-linear) */
        clipped = sign * (absY / (vt + 1e-6f)) * vt;
    } else {
        /* Above threshold: MOSFET square-law into sat */
        float eff = absY - vt;
        float sat = vt + mu * eff / (1.0f + mu * eff);
        clipped = sign * sat;
    }

    /* Limit to ±1 with a hard-but-smooth final stage */
    float limit = clipped / (1.0f + fabsf(clipped) * 0.08f);

    /* MOSFET has strong 2nd + low 3rd harmonics */
    float h2 = warmth * 0.05f * limit * limit * sign;
    float h3 = warmth * 0.02f * limit * limit * limit;
    return (limit + h2 + h3) / (1.0f + fabsf(h2 + h3));
}

/*---------------------------------------------------------------------------
  Simple one-pole presence filter  (peaking shelve ~3 kHz)
---------------------------------------------------------------------------*/
typedef struct {
    float z1_L, z1_R;
} OnePoleHP;

static void presence_init(OnePoleHP *f)
{
    f->z1_L = f->z1_R = 0.0f;
}

/* High-shelf: y = x + presence * (x – z1) */
static inline float presence_process(OnePoleHP *f, float x, float *z1,
                                     float coeff, float amount)
{
    float hp = x - *z1;
    *z1 = *z1 + coeff * hp;
    return x + amount * hp;
}

/*---------------------------------------------------------------------------
  Plugin instance
---------------------------------------------------------------------------*/
typedef struct {
    /* Port pointers */
    const float *in_l;
    const float *in_r;
    float       *out_l;
    float       *out_r;
    const float *p_device;
    const float *p_drive;
    const float *p_bias;
    const float *p_gain;
    const float *p_output_lvl;
    const float *p_presence;
    const float *p_warmth;
    const float *p_stiffen;
    const float *p_stereo_width;

    /* State */
    double       sample_rate;
    OnePoleHP    presence_hp;

    /* Envelope follower for supply-stiffness simulation */
    float        env_L, env_R;
    float        env_attack, env_release;
} SolidStatePowerAmp;

/*---------------------------------------------------------------------------
  LV2 instantiate
---------------------------------------------------------------------------*/
static LV2_Handle instantiate(const LV2_Descriptor *descriptor,
                               double                sample_rate,
                               const char           *bundle_path,
                               const LV2_Feature * const *features)
{
    (void)descriptor; (void)bundle_path; (void)features;

    SolidStatePowerAmp *self =
        (SolidStatePowerAmp *)calloc(1, sizeof(SolidStatePowerAmp));
    if (!self) return NULL;

    self->sample_rate = sample_rate;
    presence_init(&self->presence_hp);

    /* Envelope follower time constants */
    self->env_attack  = expf(-1.0f / (float)(sample_rate * 0.001));  /* 1 ms  */
    self->env_release = expf(-1.0f / (float)(sample_rate * 0.300));  /* 300 ms*/
    self->env_L = self->env_R = 0.0f;

    return (LV2_Handle)self;
}

/*---------------------------------------------------------------------------
  LV2 connect_port
---------------------------------------------------------------------------*/
static void connect_port(LV2_Handle instance, uint32_t port, void *data)
{
    SolidStatePowerAmp *self = (SolidStatePowerAmp *)instance;
    switch ((PortIndex)port) {
    case PORT_IN_L:       self->in_l        = (const float *)data; break;
    case PORT_IN_R:       self->in_r        = (const float *)data; break;
    case PORT_OUT_L:      self->out_l       = (float *)data;       break;
    case PORT_OUT_R:      self->out_r       = (float *)data;       break;
    case PORT_DEVICE:     self->p_device    = (const float *)data; break;
    case PORT_DRIVE:      self->p_drive     = (const float *)data; break;
    case PORT_BIAS:       self->p_bias      = (const float *)data; break;
    case PORT_GAIN:       self->p_gain      = (const float *)data; break;
    case PORT_OUTPUT_LVL: self->p_output_lvl= (const float *)data; break;
    case PORT_PRESENCE:   self->p_presence  = (const float *)data; break;
    case PORT_WARMTH:     self->p_warmth    = (const float *)data; break;
    case PORT_STIFFEN:    self->p_stiffen   = (const float *)data; break;
    case PORT_STEREO_WIDTH: self->p_stereo_width = (const float*)data; break;
    default: break;
    }
}

/*---------------------------------------------------------------------------
  LV2 activate
---------------------------------------------------------------------------*/
static void activate(LV2_Handle instance)
{
    SolidStatePowerAmp *self = (SolidStatePowerAmp *)instance;
    presence_init(&self->presence_hp);
    self->env_L = self->env_R = 0.0f;
}

/*---------------------------------------------------------------------------
  LV2 run
---------------------------------------------------------------------------*/
static void run(LV2_Handle instance, uint32_t n_samples)
{
    SolidStatePowerAmp *self = (SolidStatePowerAmp *)instance;

    /* Read controls (block-rate) */
    int   device   = (int)(*self->p_device + 0.5f);  /* 0,1,2  */
    float drive    = *self->p_drive;
    float bias     = *self->p_bias;
    float gain_db  = *self->p_gain;
    float out_db   = *self->p_output_lvl;
    float presence = *self->p_presence;
    float warmth   = *self->p_warmth;
    float stiffen  = *self->p_stiffen;
    float width    = *self->p_stereo_width;

    /* Clamp */
    if (device < 0) device = 0;
    if (device > 2) device = 2;
    drive    = drive    < 0.0f ? 0.0f : (drive    > 1.0f ? 1.0f : drive);
    bias     = bias     < 0.0f ? 0.0f : (bias     > 1.0f ? 1.0f : bias);
    presence = presence < 0.0f ? 0.0f : (presence > 1.0f ? 1.0f : presence);
    warmth   = warmth   < 0.0f ? 0.0f : (warmth   > 1.0f ? 1.0f : warmth);
    stiffen  = stiffen  < 0.0f ? 0.0f : (stiffen  > 1.0f ? 1.0f : stiffen);
    width    = width    < 0.0f ? 0.0f : (width    > 2.0f ? 2.0f : width);

    /* dB → linear */
    float in_gain  = powf(10.0f, gain_db / 20.0f);
    float out_gain = powf(10.0f, out_db  / 20.0f);

    /* Presence shelf coefficient (higher = lower cutoff) */
    float pres_coeff = expf(-2.0f * (float)M_PI *
                            3000.0f / (float)self->sample_rate);

    float ea = self->env_attack;
    float er = self->env_release;
    float envL = self->env_L;
    float envR = self->env_R;

    for (uint32_t i = 0; i < n_samples; ++i) {
        float xL = self->in_l[i] * in_gain;
        float xR = self->in_r[i] * in_gain;

        /* Supply-stiffness: amplitude-dependent gain compression          *
         * Real power amps sag when peaks exceed PSU headroom               */
        float absL = fabsf(xL);
        float absR = fabsf(xR);
        envL = absL > envL ? ea * envL + (1.0f - ea) * absL
                           : er * envL + (1.0f - er) * absL;
        envR = absR > envR ? ea * envR + (1.0f - ea) * absR
                           : er * envR + (1.0f - er) * absR;

        float sagL = 1.0f - stiffen * envL * 0.25f;
        float sagR = 1.0f - stiffen * envR * 0.25f;
        if (sagL < 0.5f) sagL = 0.5f;
        if (sagR < 0.5f) sagR = 0.5f;
        xL *= sagL;
        xR *= sagR;

        /* Device saturation */
        float yL, yR;
        switch (device) {
        case 0: /* BJT */
            yL = bjt_clip(xL, drive, bias, warmth);
            yR = bjt_clip(xR, drive, bias, warmth);
            break;
        case 1: /* JFET */
            yL = jfet_clip(xL, drive, bias, warmth);
            yR = jfet_clip(xR, drive, bias, warmth);
            break;
        default: /* MOSFET */
            yL = mosfet_clip(xL, drive, bias, warmth);
            yR = mosfet_clip(xR, drive, bias, warmth);
            break;
        }

        /* Presence (high-shelf boost) */
        yL = presence_process(&self->presence_hp, yL,
                               &self->presence_hp.z1_L, pres_coeff, presence * 0.5f);
        yR = presence_process(&self->presence_hp, yR,
                               &self->presence_hp.z1_R, pres_coeff, presence * 0.5f);

        /* Stereo width: M/S matrix */
        float mid  = (yL + yR) * 0.5f;
        float side = (yL - yR) * 0.5f;
        yL = mid + side * width;
        yR = mid - side * width;

        /* Output level (-3 dBFS default) */
        self->out_l[i] = yL * out_gain;
        self->out_r[i] = yR * out_gain;
    }

    self->env_L = envL;
    self->env_R = envR;
}

/*---------------------------------------------------------------------------
  LV2 cleanup
---------------------------------------------------------------------------*/
static void cleanup(LV2_Handle instance)
{
    free(instance);
}

/*---------------------------------------------------------------------------
  LV2 extension_data
---------------------------------------------------------------------------*/
static const void *extension_data(const char *uri)
{
    (void)uri;
    return NULL;
}

/*---------------------------------------------------------------------------
  LV2 descriptor
---------------------------------------------------------------------------*/
static const LV2_Descriptor descriptor = {
    PLUGIN_URI,
    instantiate,
    connect_port,
    activate,
    run,
    NULL,          /* deactivate */
    cleanup,
    extension_data
};

LV2_SYMBOL_EXPORT
const LV2_Descriptor *lv2_descriptor(uint32_t index)
{
    if (index == 0) return &descriptor;
    return NULL;
}
