/* b4Lib limiter~ | MIT License */
#ifndef B4_LIMITER_DSP_H
#define B4_LIMITER_DSP_H

#include <float.h>
#include <math.h>

enum LimiterParameter {
    LIM_CEILING, LIM_THRESHOLD, LIM_ATTACK, LIM_RELEASE, LIM_KNEE, LIM_LINK,
    LIM_PARAMETERS
};

typedef struct {
    double ceiling;
    double drive;
    double knee;  /* whole width in natural-log amplitude units */
} LimiterCurve;

typedef struct {
    double fast;
    double body;
} LimiterEnvelope;

typedef struct {
    LimiterCurve curve, target;
    double knee_low, knee_high;
    int ramp_left;
    double attack_step, fast_decay, release_decay;
    LimiterEnvelope env[2];
    int channels;
    int linked;
} LimiterDSP;

static inline void limiter_knee_bounds(LimiterDSP *dsp)
{
    dsp->knee_high = exp(0.5 * dsp->curve.knee);
    dsp->knee_low = 1.0 / dsp->knee_high;
}

/* Call on parameter or sample-rate changes. Snap before the first block. */
static void limiter_configure(LimiterDSP *dsp, const double *params,
                              double rate, int channels, int snap)
{
    const double db_to_log = 0.1151292546497022842; /* ln(10) / 20 */
    const double sample_ms = 1000.0 / rate;
    const double attack = params[LIM_ATTACK];
    dsp->attack_step = attack == 0 ? 1 : -expm1(-sample_ms / attack);
    dsp->fast_decay = exp(-sample_ms);  /* 1 ms peak recovery */
    dsp->release_decay = exp(-sample_ms / params[LIM_RELEASE]);
    dsp->channels = channels;
    const int linked = channels == 2 && params[LIM_LINK] != 0;
    if (linked && !dsp->linked) {
        /* Retain the deeper reduction when linking in mid-release. */
        dsp->env[0].fast = fmax(dsp->env[0].fast, dsp->env[1].fast);
        dsp->env[0].body = fmax(dsp->env[0].body, dsp->env[1].body);
    } else if (!linked && dsp->linked) {
        dsp->env[1] = dsp->env[0];
    }
    dsp->linked = linked;

    LimiterCurve target = {
        exp(params[LIM_CEILING] * db_to_log),
        exp(-params[LIM_THRESHOLD] * db_to_log),
        params[LIM_KNEE] * db_to_log
    };
#if defined(PD_FLOATSIZE) && PD_FLOATSIZE == 32
    /* A nearest float one ulp above the ceiling would violate the bound. */
    const float rounded = (float)target.ceiling;
    if (rounded > target.ceiling)
        target.ceiling = nextafterf(rounded, 0);
#endif
    if (snap) {
        dsp->curve = target;
        dsp->ramp_left = 0;
        limiter_knee_bounds(dsp);
    } else if (target.drive != dsp->target.drive ||
               target.ceiling != dsp->target.ceiling ||
               target.knee != dsp->target.knee) {
        /* A lower ceiling takes effect even on the first sample of a ramp. */
        dsp->curve.ceiling = fmin(dsp->curve.ceiling, target.ceiling);
        dsp->ramp_left = (int)fmax(1.0, 0.005 * rate);
    }
    dsp->target = target;
}

static inline void limiter_advance_curve(LimiterDSP *dsp)
{
    if (!dsp->ramp_left)
        return;
    const double previous_knee = dsp->curve.knee;
    if (dsp->ramp_left == 1) {
        dsp->curve = dsp->target;
    } else {
        const double step = 1.0 / dsp->ramp_left;
        dsp->curve.drive += (dsp->target.drive - dsp->curve.drive) * step;
        dsp->curve.ceiling += (dsp->target.ceiling - dsp->curve.ceiling) * step;
        dsp->curve.knee += (dsp->target.knee - dsp->curve.knee) * step;
    }
    dsp->ramp_left--;
    if (previous_knee != dsp->curve.knee)
        limiter_knee_bounds(dsp);
}

/* Level relative to threshold. Return the excess linear ratio R - 1,
   where 1/R is the largest gain allowed by the static curve. */
static inline double limiter_excess(const LimiterDSP *dsp, double level)
{
    if (level <= dsp->knee_low)
        return 0;
    if (level >= dsp->knee_high)
        return level - 1.0;
    /* Quadratic knee in dB. The slope joins unity and zero continuously. */
    const double width = dsp->curve.knee;
    const double distance = log(level) + 0.5 * width;
    return expm1(distance * distance / (2.0 * width));
}

static inline double limiter_gain(const LimiterDSP *dsp, LimiterEnvelope *env,
                                  double level)
{
    const double required = limiter_excess(dsp, level);
    /* The fast path catches the current sample. Only the sustained
       reduction is allowed to build up over the attack time. */
    env->fast = fmax(required, env->fast * dsp->fast_decay);
    if (env->fast > env->body)
        env->body += dsp->attack_step * (env->fast - env->body);
    else
        env->body = fmax(env->fast, env->body * dsp->release_decay);
    if (env->fast < 1e-15)
        env->fast = 0;
    if (env->body < 1e-15)
        env->body = 0;
    return 1.0 / (1.0 + fmax(env->fast, env->body));
}

static inline double limiter_drive(double sample, double drive)
{
    if (!isfinite(sample))
        return 0;
    const double scaled = sample * drive;
    return isfinite(scaled) ? scaled : copysign(DBL_MAX, sample);
}

/* Process one mono or stereo frame in place. Gains exclude input drive
   and output trim, so a quiet signal always meters 0 dB reduction. */
static inline void limiter_frame(LimiterDSP *dsp, double *samples, double *gains)
{
    const int channels = dsp->channels;
    limiter_advance_curve(dsp);
    for (int i = 0; i < channels; ++i)
        samples[i] = limiter_drive(samples[i], dsp->curve.drive);

    if (dsp->linked) {
        const double peak = fmax(fabs(samples[0]), fabs(samples[1]));
        gains[0] = gains[1] = limiter_gain(dsp, &dsp->env[0], peak);
    } else {
        for (int i = 0; i < channels; ++i)
            gains[i] = limiter_gain(dsp, &dsp->env[i], fabs(samples[i]));
    }
    for (int i = 0; i < channels; ++i) {
        /* Guard the last ulp of roundoff at full modulation. */
        const double limited = samples[i] * gains[i];
        samples[i] = fmax(-1.0, fmin(1.0, limited)) * dsp->curve.ceiling;
    }
}

#endif
