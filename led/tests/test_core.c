/* SPDX-License-Identifier: MIT */
#include "../led_core.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>

int main(void)
{
    feclearexcept(FE_ALL_EXCEPT);
    LedRange r = {0, 1, 0x000000, 0xff0000};
    assert(led_rgb(-10, &r) == 0);
    assert(led_rgb(0.5, &r) == 0x800000);
    assert(led_rgb(1.5, &r) == 0xff0000);
    assert(led_rgb(NAN, &r) == 0);
    assert(led_clip(INFINITY, &r) == 1);
    assert(led_clip(-INFINITY, &r) == 0);
    r = (LedRange){100, 1999, 0xff00ff, 0x00ff00};
    assert(led_rgb(0, &r) == r.rgb_a);
    assert(led_rgb(1049.5, &r) == 0x808080);
    assert(led_rgb(2000, &r) == r.rgb_b);
    r.a = 2;
    r.b = -2;
    assert(led_clip(100, &r) == 2 && led_clip(-100, &r) == -2);
    assert(led_rgb(100, &r) == r.rgb_a);
    assert(led_rgb(-100, &r) == r.rgb_b);
    assert(led_rgb(1, &r) == 0xbf40bf);
    assert(led_rgb(0, &r) == 0x808080);
    assert(led_rgb(-1, &r) == 0x40bf40);
    r.b = r.a;
    assert(led_clip(0, &r) == r.a);
    assert(led_rgb(-INFINITY, &r) == r.rgb_a);
    assert(led_rgb(INFINITY, &r) == r.rgb_a);
    assert(led_rgb(2, &r) == r.rgb_a);
    assert(led_fraction(0, -DBL_MAX, DBL_MAX) == 0.5);
    assert(led_fraction(0, DBL_MAX, -DBL_MAX) == 0.5);
    assert(led_fraction(0, -DBL_MIN, DBL_MIN) == 0.5);
    assert(led_fraction(0, -0.0, 0.0) == 0);
    assert(led_fraction(0, 1, INFINITY) == 0);
    assert(led_fraction(0, NAN, 0) == 0);
    for (int i = 0; i < 1000000; ++i) {
        double a = (i % 501) - 250, b = (i % 197) - 98;
        double v = i % 603 - 301;
        double t = led_fraction(v, a, b);
        assert(t >= 0 && t <= 1);
        if (a != b) assert(fabs(t + led_fraction(v, b, a) - 1) < 1e-14);
        else assert(t == 0);
    }
    assert(!fetestexcept(FE_DIVBYZERO | FE_INVALID | FE_OVERFLOW));
    puts("led: colors, clipping and 1000000 range checks passed");
    return 0;
}
