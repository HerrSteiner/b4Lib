/* DSP regression tests, independent of the Pd SDK. Run with make test. */
#include "../compressor_dsp.h"
#include <assert.h>
#include <stdio.h>

static void check(double value, double expected, double tolerance)
{
    if (!isfinite(value) || fabs(value - expected) > tolerance) {
        fprintf(stderr, "expected %.12g, got %.12g\n", expected, value);
        assert(0);
    }
}

static void test_curve(void)
{
    CompDSP dsp = {0};
    double p[] = {-18, 4, 0, 10, 100, 0, 0, 0, 0, 1, 100};
    comp_configure(&dsp, p, 48000, 1, 0, 1);
    check(comp_curve(dsp.control, 0), 0, 0);
    check(comp_curve(dsp.control, pow(10, -1.8)), 0, 1e-12);
    check(comp_curve(dsp.control, 1), 13.5, 1e-12);
    p[COMP_KNEE] = 12;
    comp_configure(&dsp, p, 48000, 1, 0, 1);
    check(comp_curve(dsp.control, pow(10, -2.4)), 0, 1e-12);
    check(comp_curve(dsp.control, pow(10, -1.8)), 1.125, 1e-12);
    check(comp_curve(dsp.control, pow(10, -1.2)), 4.5, 1e-12);
}

static void test_time_constants(int rate)
{
    CompDSP dsp = {0};
    double p[] = {-20, 2, 0, 10, 100, 0, 0, 0, 0, 1, 100};
    comp_configure(&dsp, p, rate, 1, 0, 1);
    double frame[2], gr[2];
    for (int i = 0; i < rate / 100; ++i) {
        frame[0] = 1;
        comp_frame(&dsp, frame, 0, gr);
    }
    check(gr[0], -10 * (1 - exp(-1)), 1e-9);
    check(dsp.detector[0].power, 1 - exp(-1), 1e-9);
    const double start = gr[0];
    for (int i = 0; i < rate / 10; ++i) {
        frame[0] = 0;
        comp_frame(&dsp, frame, 0, gr);
    }
    check(gr[0], start * exp(-1), 1e-9);
}

static void test_detection_and_link(int rate)
{
    CompDSP dsp = {0};
    double p[] = {-20, 2, 0, 0.1, 200, 0, 0, 0, 0, 0, 100};
    comp_configure(&dsp, p, rate, 2, 0, 1);
    double frame[2], gr[2];
    /* A bipolar pulse every fourth sample has peak 1 and RMS 0.5. */
    for (int n = 0; n < rate / 2; ++n) {
        frame[0] = n % 4 == 0 ? (n % 8 == 0 ? 1 : -1) : 0;
        frame[1] = -0.02;
        comp_frame(&dsp, frame, 0, gr);
    }
    check(gr[0], -10, 0.04);
    check(gr[1], 0, 0);
    p[COMP_DETECTION] = 1;
    p[COMP_LINK] = 1;
    comp_configure(&dsp, p, rate, 2, 0, 0);
    for (int i = 0; i < rate / 100; ++i) {
        const double previous = gr[0];
        frame[0] = i % 4 ? 0 : 1;
        frame[1] = -0.02;
        comp_frame(&dsp, frame, 0, gr);
        assert(fabs(gr[0] - previous) < 0.04);
    }
    check(gr[0], -0.5 * (20 + 20 * log10(0.5)), 0.03);
    check(gr[1], gr[0], 0);
    /* A phase-inverted channel must never cancel out of the detector. */
    for (int i = 0; i < rate / 2; ++i) {
        frame[0] = 1;
        frame[1] = -1;
        comp_frame(&dsp, frame, 0, gr);
    }
    check(gr[0], -10, 1e-8);
    check(frame[0], -frame[1], 0);
}

static void test_filter(int rate, int external)
{
    CompDSP dsp = {0};
    double p[] = {-30, 2, 0, 1, 50, 0, 1, 120, external, 1, 0};
    comp_configure(&dsp, p, rate, 1, external, 1);
    /* At cutoff, a Butterworth high-pass drops the input power by half.
       Verify that the program path stays sample-identical at 0% wet. */
    const double pi = acos(-1);
    double mean = 0;
    for (int i = 0; i < rate; ++i) {
        const double tone = sin(2 * pi * 120 * i / rate);
        const double dry = external ? 0.03 : tone;
        double frame[2] = {dry, 0}, gr[2];
        comp_frame(&dsp, frame, external ? tone : 0, gr);
        check(frame[0], dry, 0);
        if (i >= rate / 2)
            mean += dsp.detector[external ? COMP_KEY : COMP_LEFT].power;
    }
    check(2 * mean / rate, 0.25, 1e-8);
}

static void test_switching(void)
{
    CompDSP dsp = {0};
    double p[] = {-20, 2, 0, 1, 100, 0, 0, 0, 0, 0, 100};
    comp_configure(&dsp, p, 48000, 2, 1, 1);
    double frame[2], gr[2];
    for (int i = 0; i < 4800; ++i) {
        frame[0] = frame[1] = 0.02;
        comp_frame(&dsp, frame, 1, gr);
    }
    check(gr[0], 0, 0);
    p[COMP_SIDECHAIN] = 1;
    comp_configure(&dsp, p, 48000, 2, 1, 0);
    for (int i = 0; i < 480; ++i) {
        frame[0] = frame[1] = 0.02;
        comp_frame(&dsp, frame, 1, gr);
        check(gr[0], -10.0 * (i + 1) / 480.0, 1e-8);
        check(gr[0], gr[1], 0);
    }
    /* Interrupt a blend ramp, then send changing filter and time values. */
    p[COMP_MIX] = 0;
    comp_configure(&dsp, p, 48000, 2, 1, 0);
    for (int i = 0; i < 120; ++i)
        comp_advance(&dsp);
    check(dsp.control[COMP_MIX].value, 0.5, 1e-12);
    p[COMP_MIX] = 100;
    for (int i = 0; i < 20000; ++i) {
        if (i % 71 == 0) {
            p[COMP_SCHPF] = (i / 71) % 3 == 0 ? 0 : 500;
            p[COMP_ATTACK] = i % 2 ? 0.1 : 200;
            p[COMP_RELEASE] = i % 2 ? 5000 : 1;
            comp_configure(&dsp, p, 48000, 2, 1, 0);
        }
        frame[0] = 0.5;
        frame[1] = -1;
        comp_frame(&dsp, frame, sin(0.03 * i), gr);
        assert(isfinite(gr[0]) && gr[0] <= 0);
        assert(fabs(frame[0]) <= 0.5 && fabs(frame[1]) <= 1);
    }
    check(dsp.control[COMP_MIX].value, 1, 0);
}

int main(void)
{
    test_curve();
    test_switching();
    const int rates[] = {44100, 48000, 96000, 192000};
    for (int i = 0; i < 4; ++i) {
        test_time_constants(rates[i]);
        test_detection_and_link(rates[i]);
        test_filter(rates[i], 0);
        test_filter(rates[i], 1);
    }
    puts("compressor~ DSP tests passed");
    return 0;
}
