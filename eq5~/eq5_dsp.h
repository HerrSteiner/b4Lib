/* SPDX-License-Identifier: MIT */
#ifndef B4_EQ5_DSP_H
#define B4_EQ5_DSP_H
#include <math.h>
#include <string.h>

#define EQ_PI 3.14159265358979323846
#define EQ_BANDS 5
#define EQ_BUTTER 0.7071067811865475
#define EQ_RANGE 24.0

typedef enum { LOW_SHELF, HIGH_PASS, BELL, HIGH_SHELF, LOW_PASS } EqType;
typedef struct {
    int enabled;
    EqType type;
    double hz, db, q;
} Band;

static const Band defaults[EQ_BANDS] = {{1, LOW_SHELF, 100, 0, EQ_BUTTER},
                                        {1, BELL, 250, 0, 1},
                                        {1, BELL, 1000, 0, 1},
                                        {1, BELL, 4000, 0, 1},
                                        {1, HIGH_SHELF, 10000, 0, EQ_BUTTER}};

static inline double clip(double x, double lo, double hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}
static inline double sq(double x)
{
    return x * x;
}
static inline double top_hz(double sr)
{
    return fmin(20000, 0.49 * sr);
}
static inline int is_pass(EqType t)
{
    return t == HIGH_PASS || t == LOW_PASS;
}

typedef struct {
    double b0, b1, b2, a1, a2;
} Biquad;
static const Biquad unity = {1, 0, 0, 0, 0};

/* Spectral factor of a squared magnitude polynomial
   dc2*(1-t)^2 + mixed*t*(1-t) + ny2*t^2, t = sin(w/2)^2.
   Choose the minimum-phase solution. */
typedef struct {
    double x, y, z;
} Poly;
static Poly factor(double dc2, double mixed, double ny2)
{
    double dc = sqrt(dc2), ny = sqrt(ny2);
    double sum = (dc + ny) * 0.5;
    double diff = 0.5 * sqrt(fmax(0, mixed + 2 * dc * ny));
    return (Poly){(sum + diff) * 0.5, (dc - ny) * 0.5, (sum - diff) * 0.5};
}

static Biquad ratio(Poly n, Poly d, double gain)
{
    double s = gain / d.x;
    return (Biquad){s * n.x, s * n.y, s * n.z, d.y / d.x, d.z / d.x};
}

/* Fit normalized frequency^4 as z^2/(a+b*z+z^2), z=tan(w/2)^2.
   The two matching frequencies are from Vicanek's two-pole shelf fit.
   For adjustable Q, approximate sqrt(a+b*z+z^2) by sqrt(a)+z in
   the damping term. This is exact at the endpoints and drops out for
   Butterworth Q. Since b >= 2*sqrt(a), the powers stay positive. */
static Poly shelf_poly(double a, double b, double c2, double g, double damping)
{
    double k = damping * c2 * sqrt(g);
    return factor(a * sq(c2), b * sq(c2) + k * sqrt(a), sq(c2) + g + k);
}
static Biquad shelf(Band p, double c)
{
    double c2 = c * c;
    double f1 = c / sqrt(0.160 + 1.543 * c2);
    double f2 = c / sqrt(0.947 + 3.806 * c2);
    double z1 = sq(tan(0.5 * EQ_PI * f1)), z2 = sq(tan(0.5 * EQ_PI * f2));
    double r1 = sq(z1) * (1 / sq(sq(f1)) - 1);
    double r2 = sq(z2) * (1 / sq(sq(f2)) - 1);
    double b = (r1 - r2) / (z1 - z2);
    double a = r2 - b * z2;
    double gain = pow(10, p.db / 20);
    double g = p.type == LOW_SHELF ? 1 / gain : gain;
    double damping = 1 / sq(p.q) - 2;
    Poly n = shelf_poly(a, b, c2, g, damping);
    Poly d = shelf_poly(a, b, c2, 1 / g, damping);
    return ratio(n, d, p.type == LOW_SHELF ? gain : 1);
}

/* Matched poles. Work in squared magnitude to avoid cancellation when
   matching very low frequencies. Bell cuts are reciprocal boosts. */
static Biquad design(Band p, double sr)
{
    double c = 2 * clip(p.hz, 20, top_hz(sr)) / sr;
    Biquad h;
    if (p.type == LOW_SHELF || p.type == HIGH_SHELF)
        h = shelf(p, c);
    else {
        double w = EQ_PI * c, t = sq(sin(w * 0.5));
        double gain = p.type == BELL ? pow(10, fabs(p.db) / 20) : 1;
        double damping = 0.5 / (p.q * sqrt(gain));
        double r = exp(-w * damping);
        double angle = w * sqrt(fabs(1 - damping * damping));
        double a1 = -2 * r * (damping <= 1 ? cos(angle) : cosh(angle));
        double a2 = r * r;
        double dc = 1 + a1 + a2, ny = 1 - a1 + a2;
        Poly d = {1, a1, a2};
        if (p.type == BELL) {
            /* B(t) = G^2 A(t) - (G^2-1) A(0) (1-t/t0)^2.
               The double root enforces gain and zero slope at t0. */
            double k = (sq(gain) - 1) * sq(dc);
            double ny2 = sq(gain * ny) - k * sq(1 - 1 / t);
            double mixed = sq(gain) * (sq(dc) + sq(ny) - 16 * a2) - 2 * k * (1 - 1 / t);
            Poly n = factor(sq(dc), mixed, ny2);
            h = p.db < 0 ? ratio(d, n, 1) : ratio(n, d, 1);
        } else {
            double at_cut = sq(p.q) * (sq(dc - 2 * t * (1 + a2)) + 4 * t * (1 - t) * sq(1 - a2));
            if (p.type == HIGH_PASS) {
                double b0 = sqrt(at_cut) / (4 * t);
                h = (Biquad){b0, -2 * b0, b0, a1, a2};
            } else {
                double b0 = 0.5 * (dc + sqrt(fmax(0, (at_cut - sq(dc) * (1 - t)) / t)));
                h = (Biquad){b0, dc - b0, 0, a1, a2};
            }
        }
    }
    if (!isfinite(h.b0) || !isfinite(h.b1) || !isfinite(h.b2) ||
        !(fabs(h.a2) < 1 && fabs(h.a1) < 1 + h.a2))
        return unity;
    if (!p.enabled || (!is_pass(p.type) && p.db == 0)) {
        h.b0 = 1;
        h.b1 = h.a1;
        h.b2 = h.a2;
    }
    return h;
}

static double power_at(Biquad h, double t)
{
    double s2 = 4 * t * (1 - t);
    double n = sq(h.b0 + h.b2 + h.b1 - 2 * t * (h.b0 + h.b2)) + s2 * sq(h.b0 - h.b2);
    double d = sq(1 + h.a2 + h.a1 - 2 * t * (1 + h.a2)) + s2 * sq(1 - h.a2);
    return n / fmax(1e-36, d);
}

/* Normalized Gray-Markel lattice. Each junction is an orthogonal
   reflection. Linear interpolation stays inside the unit disk even
   during interrupted ramps. Only the output taps depend on the zeros. */
typedef struct {
    double s1, c1, s2, c2, b, w1, w2;
} Lattice;
typedef struct {
    double u, v;
} Memory;
typedef struct {
    Lattice current, target, step;
    Memory mem[2];
    Biquad response;
    int remaining;
} Stage;

static Lattice lattice(Biquad h)
{
    double s1 = h.a1 / (1 + h.a2), s2 = h.a2;
    double c1 = sqrt(1 - sq(s1)), c2 = sqrt(1 - sq(s2));
    double w1 = (h.b1 - h.b0 * h.a1) / c2;
    double w2 = ((h.b2 - h.b0 * h.a2) / c2 - w1 * s1) / c1;
    return (Lattice){s1, c1, s2, c2, h.b0, w1, w2};
}

static void set_stage(Stage *s, Band p, double rate, int samples)
{
    s->response = design(p, rate);
    Lattice end = lattice(s->response);
    s->target = end;
    s->remaining = samples;
    if (!samples) {
        s->current = end;
        memset(s->mem, 0, sizeof s->mem);
        return;
    }
    Lattice start = s->current;
    s->step = (Lattice){(end.s1 - start.s1) / samples, (end.c1 - start.c1) / samples,
                        (end.s2 - start.s2) / samples, (end.c2 - start.c2) / samples,
                        (end.b - start.b) / samples,   (end.w1 - start.w1) / samples,
                        (end.w2 - start.w2) / samples};
}

static inline void advance(Stage *s)
{
    if (!s->remaining)
        return;
    if (!--s->remaining) {
        s->current = s->target;
        return;
    }
    Lattice *h = &s->current;
    h->s1 += s->step.s1;
    h->c1 += s->step.c1;
    h->s2 += s->step.s2;
    h->c2 += s->step.c2;
    h->b += s->step.b;
    h->w1 += s->step.w1;
    h->w2 += s->step.w2;
}

static inline double process_stage(const Lattice *h, Memory *m, double x)
{
    double reflected = h->s1 * m->u + h->c1 * m->v;
    double y = h->b * x + h->w1 * m->u + h->w2 * m->v;
    m->v = h->c1 * m->u - h->s1 * m->v;
    m->u = h->c2 * x - h->s2 * reflected;
    if (!isfinite(y)) {
        m->u = m->v = 0;
        return 0;
    }
    return y;
}
#endif
