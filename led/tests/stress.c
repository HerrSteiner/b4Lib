/* SPDX-License-Identifier: MIT
   Optional Pd test driver for tests/stress.py. Never installed. */
#include "m_pd.h"
#include <math.h>
#include <float.h>

static t_class *stress_class;
static void *stress_new(void) {return pd_new(stress_class);}

static void stress_bang(t_object *x)
{
    t_symbol *rx = gensym("b4-stress");
    if (!rx->s_thing) {
        pd_error(x, "led stress test: no receivers");
        return;
    }
    t_float edge[] = {NAN, INFINITY, -INFINITY, FLT_MAX, -FLT_MAX, -0.0, FLT_MIN, -FLT_MIN};
    for (int i = 0; i < 10000; ++i) {
        pd_float(rx->s_thing, edge[i%8]);
        pd_float(rx->s_thing, (t_float)(i%501-250)*0.01f);
    }
    post("LED-STRESS-PASS");
}

void stress_setup(void)
{
    stress_class = class_new(gensym("stress"), (t_newmethod)stress_new,
                             NULL, sizeof(t_object), CLASS_DEFAULT, 0);
    class_addbang(stress_class, stress_bang);
}
