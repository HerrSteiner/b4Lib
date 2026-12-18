/* SPDX-License-Identifier: MIT */
#include "../grmeter_scale.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>

int main(void)
{
    assert(gr_segments(3) == 0);
    assert(gr_segments(-0.001) == 1);
    assert(gr_segments(-1) == 2);
    assert(gr_segments(-9) == 15);
    assert(gr_segments(-150) == GR_SEGMENTS);
    for (int i = 0; i < GR_TICKS; ++i)
        assert(gr_segments(-gr_db[i]) == gr_row[i]);
    int prev = 0;
    for (int i = 0; i <= 105000; ++i) {
        int now = gr_segments(-i * 0.001);
        assert(now >= prev && now <= prev+1 && now <= GR_SEGMENTS);
        prev = now;
    }
    puts("grmeter calibration, clamping and monotonicity passed");
    return 0;
}
