/* SPDX-License-Identifier: MIT */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <time.h>
#include "../eq5_dsp.h"
#include "../eq5_analyzer.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void check(int ok, Band p, double rate, double measured)
{
    if (!ok) {
        fprintf(stderr, "type %d, %.0f Hz SR, %.2f Hz, %g dB, Q %g: measured %g\n", p.type, rate,
                p.hz, p.db, p.q, measured);
        exit(1);
    }
}

static void sweep(void)
{
    double rates[] = {8000, 32000, 44100, 48000, 96000, 192000, 384000};
    double qs[] = {0.25, 0.5, EQ_BUTTER, 1, 2, 5, 12, 30};
    for (int i = 0; i < 7; i++)
        for (int type = 0; type <= LOW_PASS; type++)
            for (int j = 0; j < 8; j++)
                for (int f = 0; f <= 40; f++)
                    for (int db = -24; db <= 24; db += 4) {
                        double rate = rates[i];
                        double hz = 20 * pow(top_hz(rate) / 20, f / 40.);
                        Band p = {1, (EqType)type, hz, db, qs[j]};
                        if (type != BELL && p.q > 5)
                            continue;
                        Biquad h = design(p, rate);
                        Lattice k = lattice(h);
                        check(isfinite(k.w1) && isfinite(k.w2) && fabs(h.a2) < 1 &&
                                  fabs(h.a1) < 1 + h.a2,
                              p, rate, k.w2);
                        double center = sqrt(power_at(h, sq(sin(EQ_PI * hz / rate))));
                        if (type == BELL || is_pass(p.type)) {
                            double expected = type == BELL ? pow(10, db / 20.) : p.q;
                            check(fabs(center / expected - 1) < 0.0001, p, rate, center);
                        } else {
                            double dc = sqrt(power_at(h, 0));
                            check(fabs(dc / (type == LOW_SHELF ? pow(10, db / 20.) : 1) - 1) <
                                      0.0001,
                                  p, rate, dc);
                        }
                    }
}

static void check_analyzer(void)
{
    Analyzer *a = create_worker(2);
    assert(a);
    History history = {0};
    char frames[2][2 * POINTS + 1];
    /* A bin-centred 1500 Hz full-scale sinusoid and a silent right channel. */
    for (int n = 0; n < FFT_SIZE; n++)
        history.ring[0][n] = (float)sin(2 * EQ_PI * n / 32);
    history.fresh = 1;
    assert(!exchange_frame(a, &history, 1, 48000, 20, frames));
    int ready = 0;
    for (int i = 0; i < 2000 && !ready; i++) {
#ifdef _WIN32
        Sleep(1);
#else
        struct timespec delay = {0, 1000000};
        nanosleep(&delay, NULL);
#endif
        ready = exchange_frame(a, &history, 1, 48000, 20, frames);
    }
    assert(ready);
    int bin = (int)round(log(1500.0 / 20) / log(1000) * (POINTS - 1));
    assert(frames[0][2 * bin] == 'f' && frames[0][2 * bin + 1] == 'f');
    assert(strspn(frames[1], "0") == 2 * POINTS);
    destroy_worker(a);
}

int main(void)
{
    check_analyzer();
    sweep();
    Band p = {1, BELL, 15000, 12, 1};
    Biquad h = design(p, 48000);
    assert(fabs(10 * log10(power_at(h, sq(sin(EQ_PI * 20000 / 48000)))) - 9.05) < 0.01);
    /* Compare the impulse through the lattice to the original recurrence. */
    for (int i = 0; i <= LOW_PASS; i++) {
        p.type = (EqType)i;
        p.hz = 250;
        h = design(p, 48000);
        Lattice k = lattice(h);
        Memory m = {0};
        double last = 0, older = 0;
        for (int n = 0; n < 8192; n++) {
            double b = n == 0 ? h.b0 : n == 1 ? h.b1 : n == 2 ? h.b2 : 0;
            double y = b - h.a1 * last - h.a2 * older;
            assert(fabs(process_stage(&k, &m, n == 0) - y) < 1e-9);
            older = last;
            last = y;
        }
    }
    Stage stages[5] = {0};
    for (int i = 0; i < 5; i++)
        set_stage(stages + i, defaults[i], 48000, 0);
    for (int n = 0; n < 500000; n++) {
        double y = sin(0.013 * n);
        for (int i = 0; i < 5; i++) {
            Stage *s = stages + i;
            if (!(n % 113)) {
                p = defaults[i];
                if (i == 0 && rand() % 2)
                    p.type = HIGH_PASS;
                if (i == 4 && rand() % 2)
                    p.type = LOW_PASS;
                p.hz = rand() % 2 ? 20 : 20000;
                p.q = rand() % 2 ? 0.25 : 5;
                p.db = rand() % 2 ? 24 : -24;
                set_stage(s, p, 48000, 720);
            }
            advance(s);
            assert(sq(s->current.s1) + sq(s->current.c1) <= 1.000000001);
            assert(sq(s->current.s2) + sq(s->current.c2) <= 1.000000001);
            y = process_stage(&s->current, s->mem, y);
            assert(isfinite(y) && fabs(y) < 1e8);
        }
    }
    puts("eq5~: coefficient sweep, impulse and interrupted automation passed");
    return 0;
}
