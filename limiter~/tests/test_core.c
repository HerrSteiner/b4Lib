/* Standalone DSP regressions. Run with make test. */
#include "../limiter_dsp.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>

static double amplitude(double db)
{
    return pow(10, db / 20);
}

static void close_to(double actual, double expected)
{
    assert(isfinite(actual) && fabs(actual - expected) < 1e-10);
}

static double mono(LimiterDSP *dsp, double input)
{
    double gain;
    limiter_frame(dsp, &input, &gain);
    return input;
}

static void test_static_curve(void)
{
    LimiterDSP dsp = {0};
    double p[] = {-1, -7, 0, 100, 0, 1};
    limiter_configure(&dsp, p, 48000, 1, 1);
    close_to(mono(&dsp, 0.1), 0.1 * amplitude(6));
    close_to(mono(&dsp, -2), -amplitude(-1));
    close_to(mono(&dsp, 0), 0);

    p[LIM_KNEE] = 8;
    dsp = (LimiterDSP){0};
    limiter_configure(&dsp, p, 48000, 1, 1);
    /* With an 8 dB knee the threshold is attenuated by exactly 1 dB. */
    close_to(mono(&dsp, amplitude(-11)), amplitude(-5));
    close_to(mono(&dsp, amplitude(-7)), amplitude(-2));
    close_to(mono(&dsp, amplitude(-3)), amplitude(-1));
}

static void test_timing(double rate)
{
    LimiterDSP immediate = {0}, slow = {0};
    double p[] = {0, 0, 0, 100, 0, 1};
    limiter_configure(&immediate, p, rate, 1, 1);
    p[LIM_ATTACK] = 20;
    limiter_configure(&slow, p, rate, 1, 1);
    for (int i = 0; i < 127; ++i)
        close_to(mono(&immediate, 0), 0);
    /* Both attacks catch the impulse on its own sample. */
    close_to(mono(&immediate, 2), 1);
    close_to(mono(&slow, -2), -1);
    for (int i = 0; i < (int)(rate * 0.1); ++i) {
        close_to(mono(&immediate, 0), 0);
        close_to(mono(&slow, 0), 0);
    }
    close_to(immediate.env[0].body, exp(-1));
    assert(slow.env[0].body < 0.1 * immediate.env[0].body);
    for (int i = 0; i < (int)rate; ++i)
        close_to(mono(&slow, 2), 1);
    close_to(slow.env[0].body, 1);
}

static void test_link(void)
{
    LimiterDSP dsp = {0};
    double p[] = {0, 0, 0, 100, 0, 0};
    double frame[] = {0.5, -2}, gains[2];
    limiter_configure(&dsp, p, 48000, 2, 1);
    limiter_frame(&dsp, frame, gains);
    close_to(frame[0], 0.5);
    close_to(frame[1], -1);
    p[LIM_LINK] = 1;
    limiter_configure(&dsp, p, 48000, 2, 0);
    limiter_frame(&dsp, frame, gains);
    assert(gains[0] < 0.501);
    close_to(gains[0], gains[1]);
    frame[0] = 4;
    frame[1] = -0.5;
    limiter_frame(&dsp, frame, gains);
    close_to(frame[0], 1);
    close_to(frame[1], -0.125);
    p[LIM_LINK] = 0;
    limiter_configure(&dsp, p, 48000, 2, 0);
    limiter_frame(&dsp, frame, gains);
    close_to(gains[0], gains[1]);
    assert(gains[1] < 0.251);
}

static uint32_t seed = 12;
static double random_unit(void)
{
    seed = seed * 1664525u + 1013904223u;
    return (double)seed / UINT32_MAX;
}

static void test_automation(double rate)
{
    LimiterDSP dsp = {0};
    double p[] = {0, 0, 0, 100, 0, 1};
    limiter_configure(&dsp, p, rate, 2, 1);
    for (int block = 0; block < 2000; ++block) {
        p[LIM_CEILING] = -60 * random_unit();
        p[LIM_THRESHOLD] = -60 * random_unit();
        p[LIM_ATTACK] = 100 * random_unit();
        p[LIM_RELEASE] = 1 + 4999 * random_unit();
        p[LIM_KNEE] = 24 * random_unit();
        p[LIM_LINK] = block % 2;
        limiter_configure(&dsp, p, rate, 2, 0);
        const double bound = amplitude(p[LIM_CEILING]) + 1e-14;
        for (int i = 0; i < 137; ++i) {
            double samples[] = {80 * random_unit() - 40, 2 * random_unit() - 1};
            double gains[2];
            limiter_frame(&dsp, samples, gains);
            for (int channel = 0; channel < 2; ++channel) {
                assert(fabs(samples[channel]) <= bound);
                assert(gains[channel] > 0 && gains[channel] <= 1);
            }
            if (dsp.linked)
                close_to(gains[0], gains[1]);
        }
    }
}

int main(void)
{
    test_static_curve();
    test_link();
    const double rates[] = {44100, 48000, 96000, 192000};
    for (int i = 0; i < 4; ++i) {
        test_timing(rates[i]);
        test_automation(rates[i]);
    }
    LimiterDSP dsp = {0};
    const double p[] = {-1, -1, 0, 100, 0, 1};
    limiter_configure(&dsp, p, 48000, 1, 1);
    close_to(mono(&dsp, NAN), 0);
    close_to(mono(&dsp, INFINITY), 0);
    close_to(mono(&dsp, 0.25), 0.25);
    puts("limiter~ DSP tests passed");
    return 0;
}
