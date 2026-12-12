#include "../rhythm_core.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    unsigned long mappings = 0;
    for (int l = 1; l <= 200; ++l)
        for (int n = 1; n <= l; ++n)
            for (int p = 0; p < l; ++p) {
                assert(rh_step(p, l, n) == (int)((uint64_t)p*n/l));
                ++mappings;
            }
    for (int p = 0; p < RH_MAX_TICKS; p += 137)
        assert(rh_step(p, RH_MAX_TICKS, RH_MAX_PATTERN) == (int)((uint64_t)p*RH_MAX_PATTERN/RH_MAX_TICKS));
    rh_clock c = {.length=16};
    int expected[] = {0, 4, 7, 10, 13, 16, 20, 23, 26, 29};
    int j = 0;
    for (int i = 0; i < 32; ++i) {
        rh_result r = rh_tick(&c, i, 5, 0, 0);
        assert(r.cycle_bang == (i % 16 == 0));
        if (r.emit_step) assert(i == expected[j++]);
        assert(rh_tick(&c, i, 5, 0, 0).duplicate);
    }
    assert(j == 10);
    rh_reset(&c);
    assert(rh_tick(&c, -1, 5, 0, 0).step == 4);
    assert(rh_tick(&c, 0, 5, 0, 0).cycle_bang);
    assert(rh_tick(&c, 15, 5, 0, 0).step == 4);
    rh_result r = rh_tick(&c, 16, 5, 12, 3);
    assert(r.activate && r.cycle_bang && r.step == 0 && c.anchor == 16 && c.length == 12);
    assert(rh_tick(&c, 19, 3, 0, 0).emit_step == 0);
    assert(rh_tick(&c, 20, 3, 0, 0).step == 1);
    r = rh_tick(&c, 28, 3, 12, 4);
    assert(r.activate && r.step == 0 && c.anchor == 16);
    r = rh_tick(&c, 15, 4, 10, 2);
    assert(!r.activate && r.cycle_bang && r.step == 3);
    r = rh_tick(&c, 40, 4, 10, 2);
    assert(r.activate && c.anchor == 40 && c.length == 10 && r.step == 0);
    rh_reset(&c); c.length=1; c.anchor=0;
    assert(rh_tick(&c, 0, 1, 0, 0).emit_step);
    assert(rh_tick(&c, 1, 1, 0, 0).emit_step);
    rh_reset(&c); c.length=16; c.anchor=0;
    assert(rh_tick(&c, 3, 5, 8, 2).activate == 0);
    assert(rh_tick(&c, 16, 5, 8, 2).activate == 1);
    rh_reset(&c); c.length=16; c.anchor=0;
    assert(rh_tick(&c, 0, 5, 8, 2).activate == 1);
    rh_reset(&c); c.length=16; c.anchor=0;
    assert(rh_tick(&c, RH_MAX_TICKS, 5, 0, 0).step == 0);
    assert(rh_tick(&c, -RH_MAX_TICKS, 5, 0, 0).step == 0);
    printf("PASS: %lu exhaustive small mappings, large products, wrap, duplicate, queue, seek, reset.\n", mappings);
    return 0;
}
