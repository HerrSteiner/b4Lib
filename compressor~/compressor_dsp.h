/* b4Lib compressor~ | MIT License
   The signal path uses doubles and has no block-size or Pd dependencies. */
#ifndef B4_COMPRESSOR_DSP_H
#define B4_COMPRESSOR_DSP_H

#include <math.h>

/* The order is shared by the Pd inlets, creation arguments and preset list. */
enum CompParameter {
    COMP_THRESHOLD, COMP_RATIO, COMP_KNEE, COMP_ATTACK, COMP_RELEASE,
    COMP_MAKEUP, COMP_DETECTION, COMP_SCHPF, COMP_SIDECHAIN, COMP_LINK,
    COMP_MIX, COMP_PARAMS
};

/* The bypass fade is derived from schpf, never stored in the preset. */
enum { COMP_HP_BLEND = COMP_PARAMS, COMP_RAMPS };
enum { COMP_LEFT, COMP_RIGHT, COMP_KEY, COMP_SOURCES };

typedef struct {
    double value, target, step;
    int remaining;
} CompRamp;

typedef struct {
    double band_state, low_state; /* TPT filter integrator memories */
    double power;                 /* exponentially averaged squared amplitude */
} CompDetector;

typedef struct {
    double peak_db, rms_db;       /* attenuation, positive internally */
} CompReduction;

typedef struct {
    CompRamp control[COMP_RAMPS];
    int ramp_frames;
    double rms_step;
    int channels, key_connected;
    CompDetector detector[COMP_SOURCES];
    CompReduction envelope[COMP_SOURCES], linked_envelope;
} CompDSP;

static void comp_set_ramp(CompRamp *ramp, double target, int length)
{
    if (!length) {
        *ramp = (CompRamp){target, target, 0, 0};
    } else if (target != ramp->target) {
        /* Restart interrupted ramps at the current value. Repeated messages
           with the same target must not prolong an existing transition. */
        ramp->target = target;
        ramp->step = (target - ramp->value) / length;
        ramp->remaining = length;
    }
}

/* Time constants in ms. expm1 retains accuracy for slow changes at high rates. */
static double comp_step(double ms, double rate)
{
    return -expm1(-1000.0 / (ms * rate));
}

/* Configure before the first block and on Pd control messages. Keep the
   user-facing values separate from the coefficients used in the sample loop. */
static void comp_configure(CompDSP *dsp, const double *params, double rate,
                           int channels, int key_connected, int snap)
{
    const double pi = 3.14159265358979323846;
    const double cutoff = fmin(params[COMP_SCHPF], 0.45 * rate);
    double target[COMP_RAMPS];
    for (int i = 0; i < COMP_PARAMS; ++i)
        target[i] = params[i];

    dsp->channels = channels;
    /* A new cable must not inherit the previous key's suspended release.
       Preserve an interrupted fade if the cable is immediately restored. */
    if (key_connected && !dsp->key_connected && dsp->control[COMP_SIDECHAIN].value == 0) {
        dsp->detector[COMP_KEY] = (CompDetector){0};
        dsp->envelope[COMP_KEY] = (CompReduction){0};
    }
    dsp->key_connected = key_connected;
    dsp->rms_step = comp_step(10, rate);
    /* Ramp the slope of the gain-reduction curve, so equal steps correspond
       to equal changes of attenuation for a constant input level. */
    target[COMP_RATIO] = 1.0 - 1.0 / params[COMP_RATIO];
    target[COMP_ATTACK] = comp_step(params[COMP_ATTACK], rate);
    target[COMP_RELEASE] = comp_step(params[COMP_RELEASE], rate);
    target[COMP_MIX] *= 0.01;
    target[COMP_SIDECHAIN] = key_connected ? params[COMP_SIDECHAIN] : 0;
    target[COMP_HP_BLEND] = cutoff > 0;
    /* Hold the last cutoff during a bypass fade, then clear the filter. */
    target[COMP_SCHPF] = cutoff > 0 ? tan(pi * cutoff / rate)
                                    : dsp->control[COMP_SCHPF].value;
    dsp->ramp_frames = 0;
    for (int i = 0; i < COMP_RAMPS; ++i) {
        const int slow = i == COMP_DETECTION || i == COMP_SCHPF ||
                         i == COMP_HP_BLEND || i == COMP_SIDECHAIN || i == COMP_LINK;
        const int length = snap ? 0 : (int)fmax(1, rate * (slow ? 0.010 : 0.005));
        CompRamp *ramp = &dsp->control[i];
        comp_set_ramp(ramp, target[i], length);
        if (ramp->remaining > dsp->ramp_frames)
            dsp->ramp_frames = ramp->remaining;
    }
}

static inline void comp_advance(CompDSP *dsp)
{
    if (!dsp->ramp_frames)
        return;
    --dsp->ramp_frames;
    for (int i = 0; i < COMP_RAMPS; ++i) {
        CompRamp *ramp = &dsp->control[i];
        if (ramp->remaining > 0) {
            --ramp->remaining;
            ramp->value = ramp->remaining ? ramp->value + ramp->step : ramp->target;
        }
    }
}

/* A second-order Butterworth high-pass in the detector path only. This
   state-variable form allows the frequency to change without replacing
   a biquad's delay history. Each source has its own two integrators. */
static inline double comp_highpass(CompDetector *state, double sample,
                                   double g, double blend)
{
    if (blend == 0) {
        state->band_state = state->low_state = 0;
        return sample;
    }
    const double damping = 1.4142135623730950488;
    const double high = (sample - (damping + g) * state->band_state -
                         state->low_state) / (1.0 + g * (damping + g));
    const double band = state->band_state + g * high;
    state->band_state += 2.0 * g * high;
    state->low_state += 2.0 * g * band;
    if (fabs(state->band_state) < 1e-30)
        state->band_state = 0;
    if (fabs(state->low_state) < 1e-30)
        state->low_state = 0;
    return sample + blend * (high - sample);
}

/* Power in, desired attenuation in dB out. The quadratic region has zero
   slope at the lower end and joins the full ratio at the upper end. */
static inline double comp_curve(const CompRamp *c, double power)
{
    if (power < 1e-20 || c[COMP_RATIO].value == 0)
        return 0;
    const double over = 10.0 * log10(power) - c[COMP_THRESHOLD].value;
    const double knee = c[COMP_KNEE].value;
    const double slope = c[COMP_RATIO].value;
    if (over <= -0.5 * knee)
        return 0;
    if (over >= 0.5 * knee)
        return slope * over;
    const double into_knee = over + 0.5 * knee;
    return slope * into_knee * into_knee / (2.0 * knee);
}

static CompReduction comp_detect(CompDSP *dsp, int source, double sample)
{
    CompDetector *state = &dsp->detector[source];
    const CompRamp *c = dsp->control;
    const double key = comp_highpass(state, sample, c[COMP_SCHPF].value,
                                     c[COMP_HP_BLEND].value);
    const double square = key * key;
    /* A 10 ms exponential mean square needs no audio delay or ring buffer.
       10 log10(mean square) equals 20 log10(RMS). No sine compensation. */
    state->power += dsp->rms_step * (square - state->power);
    if (state->power < 1e-30)
        state->power = 0;
    return (CompReduction){comp_curve(c, square), comp_curve(c, state->power)};
}

static inline double comp_follow(const CompRamp *c, double current, double target)
{
    const double step = c[target > current ? COMP_ATTACK : COMP_RELEASE].value;
    const double next = current + step * (target - current);
    return next < 1e-12 ? 0 : next;
}

static inline double comp_blend(double a, double b, double mix)
{
    return (1.0 - mix) * a + mix * b;
}

static inline double comp_track(const CompRamp *c, CompReduction *envelope,
                                CompReduction demand)
{
    /* Continuously update both envelopes so switching detectors also works
       in the middle of a release. Crossfade attenuation in dB. */
    envelope->peak_db = comp_follow(c, envelope->peak_db, demand.peak_db);
    envelope->rms_db = comp_follow(c, envelope->rms_db, demand.rms_db);
    return comp_blend(envelope->peak_db, envelope->rms_db, c[COMP_DETECTION].value);
}

/* Process a single frame in place. The sidechain never enters the output
   signal, and the meter sees attenuation before makeup or parallel mixing. */
static void comp_frame(CompDSP *dsp, double *audio, double key, double *gr_db)
{
    const double db_to_log = 0.1151292546497022842; /* ln(10) / 20 */
    comp_advance(dsp);
    const CompRamp *c = dsp->control;
    CompReduction demand[2];
    double internal[2];
    for (int i = 0; i < dsp->channels; ++i) {
        demand[i] = comp_detect(dsp, i, audio[i]);
        internal[i] = comp_track(c, &dsp->envelope[i], demand[i]);
    }
    if (dsp->channels == 2) {
        /* Take the larger demand before temporal smoothing. Summing L/R
           here could make out-of-phase material disappear from the detector. */
        const CompReduction both = {
            fmax(demand[0].peak_db, demand[1].peak_db),
            fmax(demand[0].rms_db, demand[1].rms_db)
        };
        const double linked = comp_track(c, &dsp->linked_envelope, both);
        for (int i = 0; i < 2; ++i)
            internal[i] = comp_blend(internal[i], linked, c[COMP_LINK].value);
    }

    double external = 0;
    if (dsp->key_connected || c[COMP_SIDECHAIN].value > 0) {
        const CompReduction side = comp_detect(dsp, COMP_KEY, key);
        external = comp_track(c, &dsp->envelope[COMP_KEY], side);
    }
    for (int i = 0; i < dsp->channels; ++i) {
        gr_db[i] = -comp_blend(internal[i], external, c[COMP_SIDECHAIN].value);
        const double wet_gain = exp((c[COMP_MAKEUP].value + gr_db[i]) * db_to_log);
        /* A common sample and linear gain interpolation give phase-aligned
           dry/wet mixing, including exact unity for a neutral compressor. */
        audio[i] *= comp_blend(1.0, wet_gain, c[COMP_MIX].value);
    }
}

#endif
