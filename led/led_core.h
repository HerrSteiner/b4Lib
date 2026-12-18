/* SPDX-License-Identifier: MIT
   Numeric part of b4Lib/led. No Pd or GUI dependencies. */
#ifndef B4_LED_CORE_H
#define B4_LED_CORE_H

#include <float.h>
#include <math.h>

typedef struct {
    double a, b;
    unsigned rgb_a, rgb_b;
} LedRange;

static inline double led_clip(double v, const LedRange *r)
{
    double lo = r->a < r->b ? r->a : r->b;
    double hi = r->a < r->b ? r->b : r->a;
    return v < lo ? lo : v > hi ? hi : v;
}

/* Return the fraction from A to B, regardless of which endpoint is lower.
   Check the denominator itself as well, including on flush-to-zero hosts. */
static inline double led_fraction(double v, double a, double b)
{
    if (!isfinite(a) || !isfinite(b) || isnan(v) || a == b) return 0;
    if (a < b) {
        if (v <= a) return 0;
        if (v >= b) return 1;
    } else {
        if (v >= a) return 0;
        if (v <= b) return 1;
    }
    /* Even b-a must stay finite with opposite ends of the double range. */
    if (fabs(a) > DBL_MAX * 0.5 || fabs(b) > DBL_MAX * 0.5) {
        a *= 0.5;
        b *= 0.5;
        v *= 0.5;
    }
    double span = b - a;
    if (span == 0 || !isfinite(span)) return 0;
    double t = (v - a) / span;
    return !(t > 0) ? 0 : t >= 1 ? 1 : t;
}

static inline unsigned led_rgb(double v, const LedRange *r)
{
    double t = led_fraction(v, r->a, r->b);
    if (t <= 0) return r->rgb_a;
    if (t >= 1) return r->rgb_b;
    unsigned rgb = 0;
    for (unsigned shift = 0; shift <= 16; shift += 8) {
        int a = (r->rgb_a >> shift) & 255;
        int b = (r->rgb_b >> shift) & 255;
        rgb |= (unsigned)(a + t * (b - a) + 0.5) << shift;
    }
    return rgb;
}
#endif
