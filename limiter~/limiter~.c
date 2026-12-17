/* b4Lib limiter~ | MIT License */
#include "m_pd.h"
#include "limiter_dsp.h"
#include <string.h>

static t_class *limiter_class;
static const struct {
    const char *name;
    double initial, minimum, maximum;
} controls[LIM_PARAMETERS] = {
    [LIM_CEILING]   = {"ceiling",    -1, -60,    0},
    [LIM_THRESHOLD] = {"threshold",  -1, -60,    0},
    [LIM_ATTACK]    = {"attack",      0,   0,  100},
    [LIM_RELEASE]   = {"release",   100,   1, 5000},
    [LIM_KNEE]      = {"softknee",    0,   0,   24},
    [LIM_LINK]      = {"link",        1,   0,    1}
};

typedef struct {
    t_object obj;
    t_float scalar;
    int channels;
    double params[LIM_PARAMETERS];
    LimiterDSP dsp;
    double rate;
    int started;
    t_outlet *meter[2], *presets;
    t_clock *meter_clock;
    double min_gain[2];
    int meter_samples, meter_interval;
} Limiter;

static int valid_control(Limiter *x, int index, const t_atom *atom)
{
    const double value = atom_getfloat(atom);
    if (atom->a_type != A_FLOAT || !isfinite(value) ||
        value < controls[index].minimum || value > controls[index].maximum ||
        (index == LIM_LINK && value != 0 && value != 1)) {
        pd_error(x, "b4Lib/limiter~: %s expects %g%s%g", controls[index].name,
                 controls[index].minimum, index == LIM_LINK ? " or " : " to ",
                 controls[index].maximum);
        return 0;
    }
    return 1;
}

static void configure(Limiter *x)
{
    if (x->rate > 0)
        limiter_configure(&x->dsp, x->params, x->rate, x->channels, !x->started);
}

static void set_control(Limiter *x, t_symbol *name, int argc, t_atom *argv)
{
    if (argc != 1) {
        pd_error(x, "b4Lib/limiter~: %s expects one number", name->s_name);
        return;
    }
    for (int i = 0; i < LIM_PARAMETERS; ++i) {
        if (!strcmp(name->s_name, controls[i].name)) {
            if (valid_control(x, i, argv)) {
                x->params[i] = atom_getfloat(argv);
                configure(x);
            }
            return;
        }
    }
}

static void recall(Limiter *x, t_symbol *selector, int argc, t_atom *argv)
{
    (void)selector;
    if (argc != LIM_PARAMETERS) {
        pd_error(x, "b4Lib/limiter~: expected ceiling threshold attack release softknee link");
        return;
    }
    for (int i = 0; i < LIM_PARAMETERS; ++i)
        if (!valid_control(x, i, argv + i))
            return;
    for (int i = 0; i < LIM_PARAMETERS; ++i)
        x->params[i] = atom_getfloat(argv + i);
    configure(x);
}

static void dump(Limiter *x)
{
    t_atom row[LIM_PARAMETERS];
    for (int i = 0; i < LIM_PARAMETERS; ++i)
        SETFLOAT(row + i, (t_float)x->params[i]);
    outlet_list(x->presets, &s_list, LIM_PARAMETERS, row);
}

static void meter_tick(Limiter *x)
{
    /* Right-to-left order also lets [pack f f] capture a whole stereo pair. */
    for (int i = x->channels - 1; i >= 0; --i) {
        const double gain = x->min_gain[i];
        x->min_gain[i] = 1;
        const double db = gain <= 1e-5 ? -100 : 20 * log10(gain);
        outlet_float(x->meter[i], (t_float)db);
    }
}

static t_int *perform(t_int *w)
{
    Limiter *x = (Limiter *)w[1];
    const int count = (int)w[2];
    const t_sample *left = (const t_sample *)w[3];
    const t_sample *right = (const t_sample *)w[4];
    t_sample *out_l = (t_sample *)w[5];
    t_sample *out_r = (t_sample *)w[6];
    x->started = 1;
    for (int n = 0; n < count; ++n) {
        /* Read both inputs first. Pd can reuse either buffer for output. */
        double frame[2] = {left[n], right ? right[n] : 0};
        double gains[2];
        limiter_frame(&x->dsp, frame, gains);
        out_l[n] = (t_sample)frame[0];
        if (out_r)
            out_r[n] = (t_sample)frame[1];
        for (int i = 0; i < x->channels; ++i)
            if (gains[i] < x->min_gain[i])
                x->min_gain[i] = gains[i];
    }
    x->meter_samples += count;
    if (x->meter_samples >= x->meter_interval) {
        x->meter_samples %= x->meter_interval;
        clock_delay(x->meter_clock, 0);
    }
    return w + 7;
}

static void dsp_setup(Limiter *x, t_signal **sp)
{
    clock_unset(x->meter_clock);
    x->meter_samples = 0;
    x->min_gain[0] = x->min_gain[1] = 1;
    x->rate = sp[0]->s_sr;
    x->meter_interval = (int)fmax(1.0, x->rate / 30.0);
    x->started = 0;
    configure(x);
    const int stereo = x->channels == 2;
    dsp_add(perform, 6, x, (t_int)sp[0]->s_n, sp[0]->s_vec,
            stereo ? sp[1]->s_vec : NULL, sp[x->channels]->s_vec,
            stereo ? sp[3]->s_vec : NULL);
}

static void limiter_free(Limiter *x)
{
    clock_free(x->meter_clock);
}

static void *limiter_new(t_symbol *name, int argc, t_atom *argv)
{
    (void)name;
    const t_float channels = argc ? atom_getfloat(argv) : 1;
    if (channels != 1 && channels != 2) {
        pd_error(NULL, "b4Lib/limiter~: expected 1 (mono) or 2 (stereo)");
        return NULL;
    }
    if (argc > 1 + LIM_PARAMETERS) {
        pd_error(NULL, "b4Lib/limiter~: expected channels ceiling threshold attack release softknee link");
        return NULL;
    }
    /* A creation-time preset can omit trailing controls. Validate before
       allocating the Pd object, its ports or the meter clock. */
    const int supplied = argc ? argc - 1 : 0;
    for (int i = 0; i < supplied; ++i)
        if (!valid_control(NULL, i, argv + 1 + i))
            return NULL;

    Limiter *x = (Limiter *)pd_new(limiter_class);
    x->channels = (int)channels;
    x->meter_clock = clock_new(x, (t_method)meter_tick);
    if (x->channels == 2)
        signalinlet_new(&x->obj, 0);
    for (int i = 0; i < LIM_PARAMETERS; ++i) {
        x->params[i] = i < supplied ? atom_getfloat(argv + 1 + i) : controls[i].initial;
        inlet_new(&x->obj, &x->obj.ob_pd, &s_float, gensym(controls[i].name));
    }
    for (int i = 0; i < x->channels; ++i)
        outlet_new(&x->obj, &s_signal);
    for (int i = 0; i < x->channels; ++i)
        x->meter[i] = outlet_new(&x->obj, &s_float);
    x->presets = outlet_new(&x->obj, &s_list);
    return x;
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void limiter_tilde_setup(void)
{
    limiter_class = class_new(gensym("limiter~"), (t_newmethod)limiter_new,
        (t_method)limiter_free, sizeof(Limiter), CLASS_DEFAULT, A_GIMME, 0);
    CLASS_MAINSIGNALIN(limiter_class, Limiter, scalar);
    class_addmethod(limiter_class, (t_method)dsp_setup, gensym("dsp"), A_CANT, 0);
    class_addmethod(limiter_class, (t_method)dump, gensym("dump"), 0);
    class_addlist(limiter_class, (t_method)recall);
    for (int i = 0; i < LIM_PARAMETERS; ++i)
        class_addmethod(limiter_class, (t_method)set_control,
                        gensym(controls[i].name), A_GIMME, 0);
}
