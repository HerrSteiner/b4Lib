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

/* b4Lib/rhythm — external-index rhythmic pattern mapping, no internal clock. 
 * inspired (not based on) by monorhythm object of the Motex library, this is a new implementation */

#include "m_pd.h"
#include "rhythm_core.h"

#if defined(_WIN32)
#define RH_EXPORT __declspec(dllexport)
#elif defined(__GNUC__)
#define RH_EXPORT __attribute__((visibility("default")))
#else
#define RH_EXPORT
#endif

typedef struct {
    t_object obj;
    rh_clock clock;
    t_float banks[2][RH_MAX_PATTERN];
    int active, count, pending, pending_count, emitting;
    int32_t pending_length;
    t_outlet *event_out, *step_out, *cycle_out;
} t_rhythm;

static t_class *rhythm_class;

static int rh_integer(t_floatarg f, int32_t min, int32_t max, int32_t *out)
{
    if (!(f >= (t_float)min && f <= (t_float)max)) return 0;
    int32_t v = (int32_t)f;
    if ((t_float)v != f) return 0;
    *out = v;
    return 1;
}

static int rh_length_arg(t_rhythm *x, t_float f, int32_t *v)
{
    if (rh_integer(f, 1, RH_MAX_TICKS, v)) return 1;
    pd_error(x, "rhythm: length must be an integer from 1 to %d", RH_MAX_TICKS);
    return 0;
}

static int rh_pattern_valid(t_rhythm *x, int argc, const t_atom *argv, int32_t length)
{
    if (argc < 1 || argc > RH_MAX_PATTERN || argc > length) {
        pd_error(x, "rhythm: pattern must have 1..%d values and no more steps than ticks", RH_MAX_PATTERN);
        return 0;
    }
    for (int i = 0; i < argc; ++i) {
        if (argv[i].a_type != A_FLOAT) {
            pd_error(x, "rhythm: pattern values must be finite numbers"); return 0;
        }
        t_float f = argv[i].a_w.w_float;
        if (!(f - f == 0)) {
            pd_error(x, "rhythm: pattern values must be finite numbers"); return 0;
        }
    }
    return 1;
}

static void rh_copy(t_float *dst, int argc, const t_atom *argv)
{
    for (int i = 0; i < argc; ++i) dst[i] = argv[i].a_w.w_float;
}

static void rhythm_cancel(t_rhythm *x) { x->pending = 0; x->pending_count = 0; }
static void rhythm_reset(t_rhythm *x) { rh_reset(&x->clock); }
static void rh_immediate(t_rhythm *x) { rhythm_cancel(x); rhythm_reset(x); }

static void rhythm_float(t_rhythm *x, t_floatarg f)
{
    int32_t index;
    if (!rh_integer(f, -RH_MAX_TICKS, RH_MAX_TICKS, &index)) {
        pd_error(x, "rhythm: index must be an integer within +/- %d", RH_MAX_TICKS); return;
    }
    if (x->emitting) { pd_error(x, "rhythm: recursive index input ignored"); return; }
    int count = x->pending_count ? x->pending_count : x->count;
    rh_result r = rh_tick(&x->clock, index, x->count, x->pending_length,
                          x->pending ? count : 0);
    if (r.duplicate) return;
    if (r.activate) {
        if (x->pending_count) { x->active ^= 1; x->count = x->pending_count; }
        rhythm_cancel(x);
    }
    /* Snapshot the value before calling any outlet: downstream messages may
       reconfigure the object. State is already committed before outputs. */
    t_float event = x->banks[x->active][r.step];
    x->emitting = 1;
    if (r.cycle_bang) outlet_bang(x->cycle_out);
    if (r.emit_step) {
        outlet_float(x->step_out, (t_float)r.step);
        if (event != 0) outlet_float(x->event_out, event);
    }
    x->emitting = 0;
}

static void rhythm_length(t_rhythm *x, t_floatarg f)
{
    int32_t n;
    if (!rh_length_arg(x, f, &n)) return;
    if (n < x->count) { pd_error(x, "rhythm: length shorter than pattern"); return; }
    x->clock.length = n;
    rh_immediate(x);
}

static void rhythm_pattern(t_rhythm *x, t_symbol *s, int argc, t_atom *argv)
{
    (void)s;
    if (!rh_pattern_valid(x, argc, argv, x->clock.length)) return;
    rh_copy(x->banks[x->active], argc, argv);
    x->count = argc;
    rh_immediate(x);
}

/* Atomic immediate or queued length + pattern replacement. */
static void rh_config(t_rhythm *x, int argc, t_atom *argv, int queue)
{
    int32_t n;
    if (argc < 2 || argv[0].a_type != A_FLOAT) {
        pd_error(x, "rhythm: expected length followed by pattern values"); return;
    }
    if (!rh_length_arg(x, argv[0].a_w.w_float, &n) ||
        !rh_pattern_valid(x, argc - 1, argv + 1, n)) return;
    if (queue) {
        rh_copy(x->banks[x->active ^ 1], argc - 1, argv + 1);
        x->pending_length = n;
        x->pending_count = argc - 1;
        x->pending = 1;
    } else {
        rh_copy(x->banks[x->active], argc - 1, argv + 1);
        x->clock.length = n;
        x->count = argc - 1;
        rh_immediate(x);
    }
}
static void rhythm_set(t_rhythm *x, t_symbol *s, int argc, t_atom *argv)
{ (void)s; rh_config(x, argc, argv, 0); }
static void rhythm_next(t_rhythm *x, t_symbol *s, int argc, t_atom *argv)
{ (void)s; rh_config(x, argc, argv, 1); }

static void rhythm_nextpattern(t_rhythm *x, t_symbol *s, int argc, t_atom *argv)
{
    (void)s;
    int32_t n = x->pending ? x->pending_length : x->clock.length;
    if (!rh_pattern_valid(x, argc, argv, n)) return;
    rh_copy(x->banks[x->active ^ 1], argc, argv);
    x->pending_length = n;
    x->pending_count = argc;
    x->pending = 1;
}

static void rhythm_nextlength(t_rhythm *x, t_floatarg f)
{
    int32_t n;
    if (!rh_length_arg(x, f, &n)) return;
    int count = x->pending_count ? x->pending_count : x->count;
    if (n < count) { pd_error(x, "rhythm: queued length shorter than pattern"); return; }
    x->pending_length = n;
    x->pending = 1;
}

static void rhythm_offset(t_rhythm *x, t_floatarg f)
{
    int32_t n;
    if (!rh_integer(f, -RH_MAX_TICKS, RH_MAX_TICKS, &n)) {
        pd_error(x, "rhythm: offset must be an integer within +/- %d", RH_MAX_TICKS); return;
    }
    x->clock.anchor = n;
    rh_immediate(x);
}

static void rh_reverse_range(t_float *p, int lo, int hi)
{
    while (lo < hi) { t_float v = p[lo]; p[lo++] = p[hi]; p[hi--] = v; }
}
static void rhythm_reverse(t_rhythm *x)
{
    rh_reverse_range(x->banks[x->active], 0, x->count - 1);
    rh_immediate(x);
}
static void rhythm_rotate(t_rhythm *x, t_floatarg f)
{
    int32_t n;
    if (!rh_integer(f, -RH_MAX_TICKS, RH_MAX_TICKS, &n)) {
        pd_error(x, "rhythm: rotate requires an integer"); return;
    }
    n %= x->count;
    if (n < 0) n += x->count;
    t_float *p = x->banks[x->active];
    if (n) {
        rh_reverse_range(p, 0, x->count - 1);
        rh_reverse_range(p, 0, n - 1);
        rh_reverse_range(p, n, x->count - 1);
    }
    rh_immediate(x);
}

static void *rhythm_new(t_symbol *s, int argc, t_atom *argv)
{
    (void)s;
    int32_t length = 16;
    /* Validate before pd_new so invalid arguments create no partial object. */
    if (argc && (argv[0].a_type != A_FLOAT ||
            !rh_length_arg(0, argv[0].a_w.w_float, &length))) {
        if (argv[0].a_type != A_FLOAT) pd_error(0, "rhythm: first argument must be a length");
        return 0;
    }
    if (argc > 1 && !rh_pattern_valid(0, argc - 1, argv + 1, length)) return 0;
    t_rhythm *x = (t_rhythm *)pd_new(rhythm_class);
    if (!x) return 0;
    x->clock.length = length;
    x->clock.anchor = 0;
    x->clock.valid = 0;
    x->clock.last_index = x->clock.last_cycle = x->clock.last_step = 0;
    x->active = x->pending = x->pending_count = x->emitting = 0;
    x->pending_length = length;
    x->count = argc > 1 ? argc - 1 : 1;
    if (argc > 1) rh_copy(x->banks[0], x->count, argv + 1);
    else x->banks[0][0] = 1;
    inlet_new(&x->obj, &x->obj.ob_pd, gensym("float"), gensym("length"));
    inlet_new(&x->obj, &x->obj.ob_pd, gensym("list"), gensym("pattern"));
    x->event_out = outlet_new(&x->obj, gensym("float"));
    x->step_out = outlet_new(&x->obj, gensym("float"));
    x->cycle_out = outlet_new(&x->obj, gensym("bang"));
    return x;
}

RH_EXPORT void rhythm_setup(void)
{
    if (rhythm_class) return;
    rhythm_class = class_new(gensym("rhythm"), (t_newmethod)rhythm_new,
        0, sizeof(t_rhythm), CLASS_DEFAULT, A_GIMME, A_NULL);
    class_addfloat(rhythm_class, rhythm_float);
    class_addlist(rhythm_class, rhythm_pattern);
    class_addmethod(rhythm_class, (t_method)rhythm_length, gensym("length"), A_FLOAT, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_pattern, gensym("pattern"), A_GIMME, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_set, gensym("set"), A_GIMME, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_next, gensym("next"), A_GIMME, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_nextpattern, gensym("nextpattern"), A_GIMME, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_nextlength, gensym("nextlength"), A_FLOAT, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_offset, gensym("offset"), A_FLOAT, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_rotate, gensym("rotate"), A_FLOAT, A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_reverse, gensym("reverse"), A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_reset, gensym("reset"), A_NULL);
    class_addmethod(rhythm_class, (t_method)rhythm_cancel, gensym("cancel"), A_NULL);
    class_sethelpsymbol(rhythm_class, gensym("rhythm"));
}
