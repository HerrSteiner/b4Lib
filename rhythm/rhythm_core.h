// Copyright 2026 Malte Steiner.
//
// Author: Malte Steiner
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See https://github.com/HerrSteiner/b4Lib?tab=MIT-1-ov-file for more information

#ifndef B4_RHYTHM_CORE_H
#define B4_RHYTHM_CORE_H
#include <stdint.h>

#define RH_MAX_TICKS 16777216
#define RH_MAX_PATTERN 4096

typedef struct {
    int32_t length, anchor;
    int32_t last_index, last_cycle, last_step;
    int valid;
} rh_clock;

typedef struct {
    int step, cycle_bang, emit_step, activate, duplicate;
} rh_result;

static inline void rh_reset(rh_clock *c) { c->valid = 0; }

/* Floor division, with a nonnegative remainder even for negative indices. */
static inline int32_t rh_position(const rh_clock *c, int32_t index, int32_t *cycle)
{
    int32_t delta = index - c->anchor;
    int32_t q = delta / c->length;
    int32_t p = delta % c->length;
    if (p < 0) { p += c->length; --q; }
    *cycle = q;
    return p;
}

/* Fast 32-bit divide in the usual case. The large-product path avoids
   a compiler-runtime 64-bit divide dependency on 32-bit ARM. */
static inline int rh_step(int32_t p, int32_t length, int count)
{
    uint64_t product = (uint64_t)(uint32_t)p * (uint32_t)count;
    if (product <= UINT32_MAX)
        return (int)((uint32_t)product / (uint32_t)length);
    unsigned lo = 0, hi = (unsigned)count;
    while (lo + 1 < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if ((uint64_t)mid * (uint32_t)length <= product) lo = mid;
        else hi = mid;
    }
    return (int)lo;
}

/* pending_count==0 means no queued configuration. On a forward crossing
   apply at the most recent old-cycle boundary; reanchor only if length changes. */
static inline rh_result rh_tick(rh_clock *c, int32_t index, int count,
                                 int32_t pending_length, int pending_count)
{
    rh_result r = {0, 0, 0, 0, 0};
    if (c->valid && index == c->last_index) { r.duplicate = 1; return r; }
    int32_t cycle, p = rh_position(c, index, &cycle);
    int changed_cycle = c->valid && cycle != c->last_cycle;
    r.cycle_bang = c->valid ? changed_cycle : p == 0;
    if (pending_count && ((!c->valid && p == 0) ||
            (changed_cycle && index > c->last_index))) {
        r.activate = 1;
        if (pending_length != c->length) {
            c->anchor = index - p;
            c->length = pending_length;
            p = rh_position(c, index, &cycle);
        }
        count = pending_count;
    }
    r.step = rh_step(p, c->length, count);
    r.emit_step = !c->valid || changed_cycle || r.activate || r.step != c->last_step;
    c->last_index = index;
    c->last_cycle = cycle;
    c->last_step = r.step;
    c->valid = 1;
    return r;
}
#endif
