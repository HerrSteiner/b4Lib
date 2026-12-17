/* b4Lib compressor~ | MIT License */
#include "m_pd.h"
#include "compressor_dsp.h"
#include <string.h>

static t_class *compressor_class;
#define COMP_ORDER "threshold ratio knee attack release makeup detection schpf sidechain link mix"

static const struct {
    const char *name;
    double initial, minimum, maximum;
} controls[COMP_PARAMS] = {
    [COMP_THRESHOLD] = {"threshold", -18, -80,    0},
    [COMP_RATIO]     = {"ratio",       4,   1,   20},
    [COMP_KNEE]      = {"knee",        6,   0,   36},
    [COMP_ATTACK]    = {"attack",     10, 0.1,  200},
    [COMP_RELEASE]   = {"release",   100,   1, 5000},
    [COMP_MAKEUP]    = {"makeup",      0, -24,   24},
    [COMP_DETECTION] = {"detection",   0,   0,    1},
    [COMP_SCHPF]     = {"schpf",       0,   0,  500},
    [COMP_SIDECHAIN] = {"sidechain",   0,   0,    1},
    [COMP_LINK]      = {"link",        1,   0,    1},
    [COMP_MIX]       = {"mix",       100,   0,  100}
};

typedef struct {
    t_object obj;
    t_float scalar;
    int channels;
    double params[COMP_PARAMS];
    CompDSP dsp;
    double rate;
    int started, key_connected, right_scalar;
    t_outlet *meter[2], *presets;
    t_clock *meter_clock;
    double min_db[2];
    int meter_samples, meter_interval;
} Compressor;

static int valid_control(Compressor *x, int index, const t_atom *atom)
{
    const double value = atom_getfloat(atom);
    const int toggle = index == COMP_DETECTION || index == COMP_SIDECHAIN ||
                       index == COMP_LINK;
    if (atom->a_type != A_FLOAT || !isfinite(value) ||
        value < controls[index].minimum || value > controls[index].maximum ||
        (toggle && value != 0 && value != 1)) {
        pd_error(x, "b4Lib/compressor~: %s expects %g%s%g", controls[index].name,
                 controls[index].minimum, toggle ? " or " : " to ",
                 controls[index].maximum);
        return 0;
    }
    return 1;
}

static void configure(Compressor *x)
{
    if (x->rate > 0)
        comp_configure(&x->dsp, x->params, x->rate, x->channels,
                       x->key_connected, !x->started);
}

static void set_control(Compressor *x, t_symbol *name, int argc, t_atom *argv)
{
    if (argc != 1) {
        pd_error(x, "b4Lib/compressor~: %s expects one number", name->s_name);
        return;
    }
    for (int i = 0; i < COMP_PARAMS; ++i) {
        if (!strcmp(name->s_name, controls[i].name)) {
            if (valid_control(x, i, argv)) {
                x->params[i] = atom_getfloat(argv);
                configure(x);
            }
            return;
        }
    }
}

static void recall(Compressor *x, t_symbol *selector, int argc, t_atom *argv)
{
    (void)selector;
    if (argc != COMP_PARAMS) {
        pd_error(x, "b4Lib/compressor~: expected " COMP_ORDER);
        return;
    }
    /* A bad atom anywhere must leave the entire current preset intact. */
    for (int i = 0; i < COMP_PARAMS; ++i)
        if (!valid_control(x, i, argv + i))
            return;
    for (int i = 0; i < COMP_PARAMS; ++i)
        x->params[i] = atom_getfloat(argv + i);
    configure(x);
}

static void dump(Compressor *x)
{
    t_atom row[COMP_PARAMS];
    for (int i = 0; i < COMP_PARAMS; ++i)
        SETFLOAT(row + i, (t_float)x->params[i]);
    outlet_list(x->presets, &s_list, COMP_PARAMS, row);
}

static void meter_tick(Compressor *x)
{
    /* Right-to-left order also lets [pack f f] capture a whole stereo pair. */
    for (int i = x->channels - 1; i >= 0; --i) {
        const double db = fmax(-100, x->min_db[i]);
        x->min_db[i] = 0;
        outlet_float(x->meter[i], (t_float)db);
    }
}

/* Keep nonfinite samples out of the recursive detector. The bound also
   leaves ample space for makeup gain and squaring in a double-precision Pd. */
static inline double clean_sample(t_sample sample)
{
    return isfinite(sample) && fabs(sample) <= 1e30 ? sample : 0;
}

static t_int *perform(t_int *w)
{
    Compressor *x = (Compressor *)w[1];
    const int count = (int)w[2];
    const t_sample *left = (const t_sample *)w[3];
    const t_sample *right = (const t_sample *)w[4];
    const t_sample *key = (const t_sample *)w[5];
    t_sample *out_l = (t_sample *)w[6];
    t_sample *out_r = (t_sample *)w[7];
    x->started = 1;
    for (int n = 0; n < count; ++n) {
        /* Read all inlets before writing. Pd can reuse any signal buffer.
           An unconnected right inlet has only one scalar sample. */
        double frame[2] = {clean_sample(left[n]), 0};
        if (right)
            frame[1] = clean_sample(right[x->right_scalar ? 0 : n]);
        const double side = key ? clean_sample(key[n]) : 0;
        double gr_db[2];
        comp_frame(&x->dsp, frame, side, gr_db);
        out_l[n] = (t_sample)frame[0];
        if (out_r)
            out_r[n] = (t_sample)frame[1];
        for (int i = 0; i < x->channels; ++i)
            if (gr_db[i] < x->min_db[i])
                x->min_db[i] = gr_db[i];
    }
    /* Send meter floats from a Pd clock, outside the perform routine. */
    x->meter_samples += count;
    if (x->meter_samples >= x->meter_interval) {
        x->meter_samples %= x->meter_interval;
        clock_delay(x->meter_clock, 0);
    }
    return w + 8;
}

static void dsp_setup(Compressor *x, t_signal **sp)
{
    clock_unset(x->meter_clock);
    x->meter_samples = 0;
    x->min_db[0] = x->min_db[1] = 0;
    const int stereo = x->channels == 2;
    const int key_index = x->channels;
    /* CLASS_NOPROMOTESIG marks unused secondary signal ports as scalars.
       A connected but silent key must still control the compressor. */
    x->key_connected = !sp[key_index]->s_isscalar;
    x->right_scalar = stereo && sp[1]->s_isscalar;
    if (x->rate != sp[0]->s_sr)
        x->started = 0;
    x->rate = sp[0]->s_sr;
    x->meter_interval = (int)fmax(1.0, x->rate / 30.0);
    configure(x);
    dsp_add(perform, 7, x, (t_int)sp[0]->s_n, sp[0]->s_vec,
            stereo ? sp[1]->s_vec : NULL,
            x->key_connected ? sp[key_index]->s_vec : NULL,
            sp[key_index + 1]->s_vec, stereo ? sp[key_index + 2]->s_vec : NULL);
}

static void compressor_free(Compressor *x)
{
    clock_free(x->meter_clock);
}

static void *compressor_new(t_symbol *name, int argc, t_atom *argv)
{
    (void)name;
    const t_float channels = argc ? atom_getfloat(argv) : 1;
    if (channels != 1 && channels != 2) {
        pd_error(NULL, "b4Lib/compressor~: expected 1 (mono) or 2 (stereo)");
        return NULL;
    }
    if (argc > 1 + COMP_PARAMS) {
        pd_error(NULL, "b4Lib/compressor~: expected channels " COMP_ORDER);
        return NULL;
    }
    /* A creation-time preset can omit trailing controls. Validate before
       allocating the Pd object, its ports or the meter clock. */
    const int supplied = argc ? argc - 1 : 0;
    for (int i = 0; i < supplied; ++i)
        if (!valid_control(NULL, i, argv + 1 + i))
            return NULL;

    Compressor *x = (Compressor *)pd_new(compressor_class);
    x->channels = (int)channels;
    x->meter_clock = clock_new(x, (t_method)meter_tick);
    if (x->channels == 2)
        signalinlet_new(&x->obj, 0);
    /* One mono key inlet in both configurations, then eleven float ports. */
    signalinlet_new(&x->obj, 0);
    for (int i = 0; i < COMP_PARAMS; ++i) {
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
void compressor_tilde_setup(void)
{
    compressor_class = class_new(gensym("compressor~"), (t_newmethod)compressor_new,
        (t_method)compressor_free, sizeof(Compressor), CLASS_NOPROMOTESIG, A_GIMME, 0);
    CLASS_MAINSIGNALIN(compressor_class, Compressor, scalar);
    class_addmethod(compressor_class, (t_method)dsp_setup, gensym("dsp"), A_CANT, 0);
    class_addmethod(compressor_class, (t_method)dump, gensym("dump"), 0);
    class_addlist(compressor_class, (t_method)recall);
    for (int i = 0; i < COMP_PARAMS; ++i)
        class_addmethod(compressor_class, (t_method)set_control,
                        gensym(controls[i].name), A_GIMME, 0);
}
