/* SPDX-License-Identifier: MIT */
#include "m_pd.h"
#include "g_canvas.h"
#include <stdio.h>
#include <stdint.h>
#include <ctype.h>
#include "eq5_dsp.h"
#include "eq5_analyzer.h"

#define PRESET 25
#define COLORS 5
#define SETTINGS 9
#define SAVED (1 + SETTINGS + 2 + PRESET)
#define CURVE 480
typedef struct eq Eq;
typedef struct {
    t_pd pd;
    Eq *owner;
    int index;
} Inlet;
typedef struct {
    int width, height, font, fps;
    t_symbol *color[COLORS];
} View;
typedef struct {
    int strip, row, minwidth, minheight, field[5];
} Layout;
enum { EQ_HANDLE, FREQ, GAIN, QUALITY };
struct eq {
    t_object obj;
    t_float scalar;
    t_glist *owner;
    t_symbol *id, *name;
    t_outlet *presets;
    Inlet proxy[EQ_BANDS];
    int channels, selected, bypass, spectrum;
    Band bands[EQ_BANDS];
    Stage stages[EQ_BANDS];
    double rate, wet, increment;
    int ramp, fade;
    View view;
    Layout layout;
    int visible, marked, dirty, redraw, zoom, epoch, capturing, trace;
    int drag, fine;
    double dragx, dragy;
    Band initial;
    t_clock *clock;
    History history;
    Analyzer *worker;
    char frame[2][2 * POINTS + 1];
    double phi[CURVE];
};
static t_class *eq_class, *inlet_class;
static const char *names[] = {"ls", "hp", "peak", "hs", "lp"};
static const char *palette[] = {"#ffffff", "#000000", "#bdaead", "#2f80ff", "#09e5e6"};
static void draw(t_gobj *, t_glist *);
static void configure(Eq *);
static void request(Eq *x)
{
    x->dirty = 1;
    if (x->visible)
        sys_queuegui(x, x->owner, draw);
}
static void mark(Eq *x)
{
    canvas_dirty(x->owner, 1);
}
static int numbers(int count, const t_atom *av)
{
    for (int i = 0; i < count; i++)
        if (av[i].a_type != A_FLOAT || !isfinite(atom_getfloat(av + i)))
            return 0;
    return 1;
}
static int valid_type(int index, t_symbol *sym, EqType *type)
{
    for (int i = 0; i <= LOW_PASS; i++) {
        int ok = index == 0 ? i <= HIGH_PASS : index == 4 ? i >= HIGH_SHELF : i == BELL;
        if (ok && sym == gensym(names[i])) {
            *type = (EqType)i;
            return 1;
        }
    }
    return 0;
}
static void bound(Band *p)
{
    p->hz = clip(p->hz, 20, 20000);
    p->db = clip(p->db, -EQ_RANGE, EQ_RANGE);
    p->q = clip(p->q, 0.25, p->type == BELL ? 30 : 5);
}
static void update(Eq *x, int i, Band p)
{
    bound(&p);
    Band old = x->bands[i];
    if (old.enabled == p.enabled && old.type == p.type && old.hz == p.hz && old.db == p.db &&
        old.q == p.q)
        return;
    x->bands[i] = p;
    set_stage(&x->stages[i], p, x->rate, x->ramp);
    request(x);
}
static void encode(Eq *x, t_atom *a)
{
    for (int i = 0; i < EQ_BANDS; i++, a += 5) {
        Band p = x->bands[i];
        SETFLOAT(a, p.enabled);
        SETSYMBOL(a + 1, gensym(names[p.type]));
        SETFLOAT(a + 2, p.hz);
        SETFLOAT(a + 3, p.db);
        SETFLOAT(a + 4, p.q);
    }
}
static int decode(Band *bands, int ac, t_atom *a)
{
    if (ac != PRESET)
        return 0;
    for (int i = 0; i < EQ_BANDS; i++, a += 5) {
        Band *p = bands + i;
        if (!numbers(1, a) || a[1].a_type != A_SYMBOL ||
            !valid_type(i, atom_getsymbol(a + 1), &p->type) || !numbers(3, a + 2))
            return 0;
        p->enabled = atom_getfloat(a) >= 0.5;
        p->hz = atom_getfloat(a + 2);
        p->db = atom_getfloat(a + 3);
        p->q = atom_getfloat(a + 4);
        bound(p);
    }
    return 1;
}
static void dump(Eq *x)
{
    t_atom a[PRESET];
    encode(x, a);
    outlet_list(x->presets, &s_list, PRESET, a);
}
static void preset(Eq *x, t_symbol *s, int ac, t_atom *av)
{
    (void)s;
    Band next[EQ_BANDS];
    if (!decode(next, ac, av)) {
        pd_error(x, "eq5~: expected five groups of enabled type Hz dB Q");
        return;
    }
    for (int i = 0; i < EQ_BANDS; i++)
        update(x, i, next[i]);
}
static void partial(Eq *x, int i, int ac, t_atom *av)
{
    if (ac < 1 || ac > 3 || !numbers(ac, av)) {
        pd_error(x, "eq5~: band %d expects Hz [dB [Q]]", i + 1);
        return;
    }
    Band p = x->bands[i];
    p.hz = atom_getfloat(av);
    if (ac >= 2)
        p.db = atom_getfloat(av + 1);
    if (ac == 3)
        p.q = atom_getfloat(av + 2);
    update(x, i, p);
}
static void in_list(Inlet *in, t_symbol *s, int ac, t_atom *av)
{
    (void)s;
    partial(in->owner, in->index, ac, av);
}
static void in_float(Inlet *in, t_floatarg f)
{
    t_atom a;
    SETFLOAT(&a, f);
    partial(in->owner, in->index, 1, &a);
}
static void band_message(Eq *x, t_symbol *s, int ac, t_atom *av)
{
    double n = ac && numbers(1, av) ? atom_getfloat(av) : 0;
    if (n < 1 || n > 5 || n != floor(n))
        goto invalid;
    int i = (int)n - 1;
    Band p = x->bands[i];
    if (s == gensym("band")) {
        partial(x, i, ac - 1, av + 1);
        return;
    }
    if (ac != 2)
        goto invalid;
    if (s == gensym("type")) {
        if (av[1].a_type != A_SYMBOL || !valid_type(i, atom_getsymbol(av + 1), &p.type))
            goto invalid;
    } else {
        if (!numbers(1, av + 1))
            goto invalid;
        double v = atom_getfloat(av + 1);
        if (s == gensym("gain"))
            p.db = v;
        else if (s == gensym("freq"))
            p.hz = v;
        else if (s == gensym("q"))
            p.q = v;
        else
            p.enabled = v >= 0.5;
    }
    update(x, i, p);
    return;
invalid:
    pd_error(x, "eq5~: invalid %s message (band number 1..5)", s->s_name);
}
static void reset(Eq *x)
{
    for (int i = 0; i < EQ_BANDS; i++)
        update(x, i, defaults[i]);
}
static void bypass(Eq *x, t_floatarg f)
{
    if (!isfinite(f) || x->bypass == (f != 0))
        return;
    x->bypass = f != 0;
    x->fade = x->ramp;
    x->increment = ((1 - x->bypass) - x->wet) / x->fade;
    request(x);
}

static void refresh_capture(Eq *x)
{
    clock_unset(x->clock);
    x->capturing = 0;
    x->trace = 0;
    x->epoch = (x->epoch + 1) & 0x3fffffff;
    /* A metrics reply confirms that the Tk editor really exists. */
    if (!x->visible || !x->layout.strip || !x->spectrum)
        return;
    if (!x->worker)
        x->worker = create_worker(x->channels);
    if (!x->worker) {
        pd_error(x, "eq5~: could not start analyzer");
        x->spectrum = 0;
        return;
    }
    memset(&x->history, 0, sizeof x->history);
    x->capturing = 1;
    clock_delay(x->clock, 1000.0 / x->view.fps);
}
static void tick(Eq *x)
{
    if (!x->capturing)
        return;
    if (exchange_frame(x->worker, &x->history, x->epoch, x->rate, x->view.fps, x->frame)) {
        x->trace = 1;
        sys_queuegui(x, x->owner, draw);
    }
    clock_delay(x->clock, 1000.0 / x->view.fps);
}
static void analyzer(Eq *x, t_floatarg f)
{
    if (!isfinite(f) || x->spectrum == (f != 0))
        return;
    x->spectrum = f != 0;
    refresh_capture(x);
    request(x);
}
static void fps(Eq *x, t_floatarg f)
{
    if (!isfinite(f) || f < 1 || f > 60) {
        pd_error(x, "eq5~: fps must be between 1 and 60");
        return;
    }
    x->view.fps = (int)f;
    if (x->capturing)
        clock_delay(x->clock, 1000.0 / x->view.fps);
}

static t_int *perform(t_int *w)
{
    Eq *x = (Eq *)w[1];
    int count = (int)w[2];
    t_sample *left = (t_sample *)w[3], *right = (t_sample *)w[4];
    t_sample *out_l = (t_sample *)w[5], *out_r = (t_sample *)w[6];
    for (int n = 0; n < count; n++) {
        /* Pd can reuse an input vector for either output. */
        double l = isfinite(left[n]) ? left[n] : 0;
        double r = right && isfinite(right[n]) ? right[n] : 0;
        double a = l, b = r;
        for (int i = 0; i < EQ_BANDS; i++) {
            Stage *s = x->stages + i;
            advance(s);
            a = process_stage(&s->current, s->mem, a);
            if (right)
                b = process_stage(&s->current, s->mem + 1, b);
        }
        if (x->fade) {
            x->wet += x->increment;
            if (!--x->fade)
                x->wet = 1 - x->bypass;
        }
        double dry = 1 - x->wet;
        double y = dry * l + x->wet * a;
        out_l[n] = isfinite(y) && fabs(y) < 1e38 ? (t_sample)y : 0;
        if (right) {
            y = dry * r + x->wet * b;
            out_r[n] = isfinite(y) && fabs(y) < 1e38 ? (t_sample)y : 0;
        }
    }
    for (int i = 0; i < EQ_BANDS; i++)
        for (int ch = 0; ch < x->channels; ch++) {
            Memory *m = x->stages[i].mem + ch;
            if (fabs(m->u) + fabs(m->v) < 1e-28)
                m->u = m->v = 0;
        }
    if (x->capturing) {
        History *h = &x->history;
        for (int n = count > FFT_SIZE ? count - FFT_SIZE : 0; n < count; n++) {
            h->ring[0][h->head] = (float)out_l[n];
            if (right)
                h->ring[1][h->head] = (float)out_r[n];
            h->head = (h->head + 1) & (FFT_SIZE - 1);
        }
        h->fresh = 1;
    }
    return w + 7;
}
static void rate_setup(Eq *x, double sr)
{
    x->rate = sr >= 1000 && isfinite(sr) ? sr : 48000;
    x->ramp = (int)clip(0.015 * x->rate, 1, 1000000);
    x->wet = 1 - x->bypass;
    x->fade = 0;
    for (int i = 0; i < EQ_BANDS; i++)
        set_stage(x->stages + i, x->bands[i], x->rate, 0);
    for (int j = 0; j < CURVE; j++) {
        double f = 20 * pow(top_hz(x->rate) / 20, j / (CURVE - 1.0));
        x->phi[j] = sq(sin(EQ_PI * f / x->rate));
    }
}
static void dsp(Eq *x, t_signal **sp)
{
    int stereo = x->channels == 2;
    if (x->rate != sp[0]->s_sr) {
        rate_setup(x, sp[0]->s_sr);
        x->redraw = 1;
        refresh_capture(x);
        request(x);
    }
    dsp_add(perform, 6, x, (t_int)sp[0]->s_n, sp[0]->s_vec, stereo ? sp[1]->s_vec : NULL,
            sp[x->channels]->s_vec, stereo ? sp[3]->s_vec : NULL);
}

#include "eq5_widget.h"

static void save(t_gobj *z, t_binbuf *b)
{
    Eq *x = (Eq *)z;
    t_atom preset_atoms[PRESET];
    encode(x, preset_atoms);
    t_symbol *name = x->name;
    if (x->obj.ob_binbuf && binbuf_getnatom(x->obj.ob_binbuf))
        name = atom_getsymbol(binbuf_getvec(x->obj.ob_binbuf));
    binbuf_addv(b, "ssiisiiiii", gensym("#X"), gensym("obj"), x->obj.te_xpix, x->obj.te_ypix, name,
                x->channels, x->view.width, x->view.height, x->view.font, x->view.fps);
    for (int i = 0; i < COLORS; i++)
        binbuf_addv(b, "s", x->view.color[i]);
    binbuf_addv(b, "ii", x->spectrum, x->bypass);
    binbuf_add(b, PRESET, preset_atoms);
    binbuf_addv(b, ";");
}
static void release_eq(Eq *x)
{
    sys_unqueuegui(x);
    clock_free(x->clock);
    pd_unbind(&x->obj.ob_pd, x->id);
    pdgui_vmess("::b4eq5::remove", "s", x->id->s_name);
    destroy_worker(x->worker);
}
static void *create(t_symbol *name, int ac, t_atom *av)
{
    static unsigned serial;
    char id[64];
    double channels = ac && numbers(1, av) ? atom_getfloat(av) : 1;
    if ((ac != 0 && ac != 1 && ac != SAVED) || (ac && !numbers(1, av)) ||
        (channels != 1 && channels != 2)) {
        pd_error(NULL, "eq5~: expected 1 (mono) or 2 (stereo)");
        return NULL;
    }
    Eq *x = (Eq *)pd_new(eq_class);
    x->owner = canvas_getcurrent();
    x->name = name;
    x->channels = (int)channels;
    x->zoom = 1;
    x->view = (View){560, 196, 12, 20, {0}};
    for (int i = 0; i < COLORS; i++)
        x->view.color[i] = gensym(palette[i]);
    x->spectrum = 1;
    memcpy(x->bands, defaults, sizeof defaults);
    if (ac == SAVED) {
        View view;
        Band bands[EQ_BANDS];
        if (parse_view(&view, SETTINGS, av + 1) && numbers(2, av + 10) &&
            decode(bands, PRESET, av + 12)) {
            x->view = view;
            x->spectrum = atom_getfloat(av + 10) != 0;
            x->bypass = atom_getfloat(av + 11) != 0;
            memcpy(x->bands, bands, sizeof bands);
        } else
            pd_error(x, "eq5~: invalid saved state, using defaults");
    }
    snprintf(id, sizeof id, "b4eq5_%u", ++serial);
    x->id = gensym(id);
    pd_bind(&x->obj.ob_pd, x->id);
    x->clock = clock_new(x, (t_method)tick);
    rate_setup(x, sys_getsr());
    if (x->channels == 2)
        signalinlet_new(&x->obj, 0);
    for (int i = 0; i < EQ_BANDS; i++) {
        Inlet *in = x->proxy + i;
        in->pd = inlet_class;
        in->owner = x;
        in->index = i;
        inlet_new(&x->obj, &in->pd, NULL, NULL);
    }
    for (int i = 0; i < x->channels; i++)
        outlet_new(&x->obj, &s_signal);
    x->presets = outlet_new(&x->obj, &s_list);
    return x;
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void eq5_tilde_setup(void)
{
    inlet_class = class_new(gensym("_b4eq5_band"), NULL, NULL, sizeof(Inlet), CLASS_PD, 0);
    class_addfloat(inlet_class, (t_method)in_float);
    class_addlist(inlet_class, (t_method)in_list);
    eq_class = class_new(gensym("eq5~"), (t_newmethod)create, (t_method)release_eq, sizeof(Eq),
                         CLASS_DEFAULT, A_GIMME, 0);
    CLASS_MAINSIGNALIN(eq_class, Eq, scalar);
    class_addmethod(eq_class, (t_method)dsp, gensym("dsp"), A_CANT, 0);
    class_addmethod(eq_class, (t_method)dump, gensym("dump"), 0);
    class_addmethod(eq_class, (t_method)reset, gensym("reset"), 0);
    class_addlist(eq_class, (t_method)preset);
    const char *commands[] = {"freq", "gain", "q", "type", "band", "enable"};
    for (int i = 0; i < 6; i++)
        class_addmethod(eq_class, (t_method)band_message, gensym(commands[i]), A_GIMME, 0);
    class_addmethod(eq_class, (t_method)bypass, gensym("bypass"), A_FLOAT, 0);
    class_addmethod(eq_class, (t_method)analyzer, gensym("analyzer"), A_FLOAT, 0);
    class_addmethod(eq_class, (t_method)fps, gensym("fps"), A_FLOAT, 0);
    class_addmethod(eq_class, (t_method)resize_eq, gensym("size"), A_FLOAT, A_FLOAT, 0);
    class_addmethod(eq_class, (t_method)metrics, gensym("_metrics"), A_GIMME, 0);
    class_addmethod(eq_class, (t_method)apply, gensym("_apply"), A_GIMME, 0);
    class_setwidget(eq_class, &behavior);
    class_setpropertiesfn(eq_class, properties);
    class_setsavefn(eq_class, save);
    char path[MAXPDSTRING];
    snprintf(path, sizeof path, "%s/eq5.tcl", class_gethelpdir(eq_class));
    pdgui_vmess("source", "s", path);
}
