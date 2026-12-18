/* SPDX-License-Identifier: MIT
   b4Lib/led - a passive, single-inlet control indicator. */
#include "m_pd.h"
#include "g_canvas.h"
#include "led_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Positional creation arguments, save format and dialog order. */
enum { INITIAL, SIZE, SHAPE, VALUE_A, VALUE_B, COLOR_A, COLOR_B, RECEIVE, NARGS };
enum { NAME_LIMIT = 240, MIN_SIZE = 8, MAX_SIZE = 2048 };
static const char *const shapes[] = {"circle","square","up","down","left","right"};
static t_class *led_class, *input_class;

typedef struct Led Led;
typedef struct {
    t_pd pd;
    Led *led;
} LedInput;

struct Led {
    t_object obj;
    t_glist *owner;
    t_atom options[NARGS];
    LedRange range;
    LedInput input;
    t_symbol *bound, *id;
    t_float raw;
    double clipped;
    unsigned rgb, painted;
    int visible, selected, queued;
};

/* Use the grmeter convention for names that are ambiguous in FUDI or Pd
   files. In particular a local receive name must survive reopening in a
   different canvas before its dollar arguments are evaluated. */
static t_symbol *pack_name(const char *s)
{
    static const char digits[] = "0123456789abcdef";
    char buf[2*NAME_LIMIT + 2];
    size_t n = strlen(s);
    if (!n || n > NAME_LIMIT) return gensym("empty");
    if (strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-+.") == n
        && strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_", s[0]))
        return gensym(s);
    buf[0] = '@';
    for (size_t i = 0; i < n; ++i) {
        unsigned b = (unsigned char)s[i];
        buf[2*i+1] = digits[b >> 4];
        buf[2*i+2] = digits[b & 15];
    }
    buf[2*n+1] = 0;
    return gensym(buf);
}

static t_symbol *unpack_name(t_symbol *name)
{
    const char *s = name->s_name;
    if (*s != '@') return name;
    size_t n = strlen(++s);
    char buf[NAME_LIMIT+1];
    if (!n || n > 2*NAME_LIMIT || n % 2 || strspn(s, "0123456789abcdefABCDEF") != n)
        return NULL;
    for (size_t i = 0; i < n/2; ++i) {
        unsigned b;
        if (sscanf(s+2*i, "%2x", &b) != 1 || b < 32 || b == 127) return NULL;
        buf[i] = (char)b;
    }
    buf[n/2] = 0;
    return gensym(buf);
}

static void bind_input(Led *x)
{
    t_symbol *raw = unpack_name(atom_getsymbol(x->options+RECEIVE));
    t_symbol *s = raw && raw != gensym("empty") ?
        canvas_realizedollar(x->owner, raw) : NULL;
    if (s == &s_ || s == x->id) s = NULL;
    if (x->bound == s) return;
    if (x->bound) pd_unbind(&x->input.pd, x->bound);
    x->bound = s;
    if (s) pd_bind(&x->input.pd, s);
}

/* Pd normally writes floats with %g. Keep extra significant digits where
   needed so two adjacent endpoints do not merge on save or in the dialog.
   The resulting ordinary decimal text is read as a float by Pd. */
static void for_text(t_atom *dst, const t_atom *src)
{
    memcpy(dst, src, NARGS * sizeof(*dst));
    for (int i = 0; i < NARGS; ++i) {
        if (src[i].a_type != A_FLOAT) continue;
        t_float f = atom_getfloat(src+i);
        char buf[64];
        snprintf(buf, sizeof buf, "%g", (double)f);
        if ((t_float)strtod(buf, NULL) == f) continue;
        snprintf(buf, sizeof buf, "%.*g", sizeof(t_float) == 4 ? 9 : 17, (double)f);
        SETSYMBOL(dst+i, gensym(buf));
    }
}

static int read_options(t_atom *dst, int argc, const t_atom *argv)
{
    if (argc > NARGS) return 0;
    for (int i = 0; i < argc; ++i) {
        const t_atom *a = argv+i;
        if (i == SHAPE) {
            unsigned k = 0;
            while (k < sizeof shapes / sizeof *shapes &&
                atom_getsymbol(a) != gensym(shapes[k])) ++k;
            if (k == sizeof shapes / sizeof *shapes) return 0;
            dst[i] = *a;
        } else if (i == COLOR_A || i == COLOR_B) {
            const char *s = atom_getsymbol(a)->s_name;
            if (*s != '#' || strlen(s) != 7 ||
                strspn(s+1, "0123456789abcdefABCDEF") != 6) return 0;
            dst[i] = *a;
        } else if (i == RECEIVE) {
            t_symbol *s = unpack_name(atom_gensym(a));
            if (!s || strlen(s->s_name) > NAME_LIMIT) return 0;
            SETSYMBOL(dst+i, pack_name(s->s_name));
        } else {
            t_float f;
            if (a->a_type == A_FLOAT) f = atom_getfloat(a);
            else if (a->a_type == A_SYMBOL) {
                /* A copy/paste binbuf can still hold the decimal symbol. */
                const char *s = atom_getsymbol(a)->s_name;
                char *end;
                double d = strtod(s, &end);
                if (end == s || *end || !isfinite(d) ||
                    (sizeof(t_float) == 4 && fabs(d) > 3.40282356e38)) return 0;
                f = (t_float)d;
            } else return 0;
            if (!isfinite(f)) return 0;
            if (i == SIZE && (f < MIN_SIZE || f > MAX_SIZE || (int)f != f))
                return 0;
            SETFLOAT(dst+i, f);
        }
    }
    return 1;
}

static void configure(Led *x)
{
    const t_atom *a = x->options;
    x->range.a = atom_getfloat(a+VALUE_A);
    x->range.b = atom_getfloat(a+VALUE_B);
    x->range.rgb_a = (unsigned)strtoul(atom_getsymbol(a+COLOR_A)->s_name+1, NULL, 16);
    x->range.rgb_b = (unsigned)strtoul(atom_getsymbol(a+COLOR_B)->s_name+1, NULL, 16);
    x->clipped = led_clip(x->raw, &x->range);
    x->rgb = led_rgb(x->clipped, &x->range);
    bind_input(x);
}

static void paint(t_gobj *obj, t_glist *g)
{
    Led *x = (Led *)obj;
    x->queued = 0;
    if (!x->visible || x->rgb == x->painted) return;
    pdgui_vmess("::b4led::color", "csk", glist_getcanvas(g), x->id->s_name,
                (int)x->rgb);
    x->painted = x->rgb;
}

static void led_float(Led *x, t_floatarg v)
{
    if (isnan(v) || v == x->raw) return;
    x->raw = v;
    double clipped = led_clip(v, &x->range);
    if (clipped == x->clipped) return;
    x->clipped = clipped;
    x->rgb = led_rgb(clipped, &x->range);
    if (x->visible && !x->queued && x->rgb != x->painted) {
        x->queued = 1;
        sys_queuegui(x, x->owner, paint);
    }
}

/* A receive symbol only accepts floats. In particular a broadcast cannot
   rebind its own receiver during traversal of a shared Pd bindlist. */
static void received(LedInput *in, t_floatarg v)
{
    led_float(in->led, v);
}

static int zoom(t_glist *g)
{
    int z = glist_getzoom(g);
    return z > 0 ? z : 1;
}

static void draw(Led *x)
{
    if (!x->visible) return;
    t_glist *g = x->owner;
    pdgui_vmess("::b4led::draw", "cs iiiiii sk", glist_getcanvas(g), x->id->s_name,
        text_xpix(&x->obj, g), text_ypix(&x->obj, g), zoom(g),
        (int)atom_getint(x->options+SIZE), x->selected, glist_istoplevel(g),
        atom_getsymbol(x->options+SHAPE)->s_name, (int)x->rgb);
    x->painted = x->rgb;
}

static void getrect(t_gobj *obj, t_glist *g, int *x1, int *y1, int *x2, int *y2)
{
    Led *x = (Led *)obj;
    int side = zoom(g) * (int)atom_getint(x->options+SIZE);
    *x1 = text_xpix(&x->obj, g);
    *y1 = text_ypix(&x->obj, g);
    *x2 = *x1 + side;
    *y2 = *y1 + side;
}

static void displace(t_gobj *obj, t_glist *g, int dx, int dy)
{
    Led *x = (Led *)obj;
    x->obj.te_xpix += dx;
    x->obj.te_ypix += dy;
    if (x->visible)
        pdgui_vmess("::b4led::move", "csii", glist_getcanvas(g), x->id->s_name,
                    text_xpix(&x->obj, g), text_ypix(&x->obj, g));
    canvas_fixlinesfor(g, &x->obj);
}

static void select_widget(t_gobj *obj, t_glist *g, int state)
{
    (void)g;
    Led *x = (Led *)obj;
    if (state == x->selected) return;
    x->selected = state;
    draw(x);
}

static void delete_widget(t_gobj *obj, t_glist *g)
{
    canvas_deletelinesfor(g, (t_text *)obj);
}

static void visibility(t_gobj *obj, t_glist *g, int state)
{
    Led *x = (Led *)obj;
    sys_unqueuegui(x);
    x->queued = 0;
    x->owner = g;
    x->visible = state;
    if (state) draw(x);
    else pdgui_vmess("::b4led::erase", "s", x->id->s_name);
}

static const t_widgetbehavior behavior = {
    getrect, displace, select_widget, NULL, delete_widget, visibility, NULL
};

static void led_save(t_gobj *obj, t_binbuf *b)
{
    Led *x = (Led *)obj;
    t_binbuf *creation = x->obj.ob_binbuf;
    t_symbol *name = (creation && binbuf_getnatom(creation)) ?
        atom_getsymbol(binbuf_getvec(creation)) : gensym("led");
    t_atom a[NARGS];
    for_text(a, x->options);
    binbuf_addv(b, "ssiis", gensym("#X"), gensym("obj"),
                x->obj.te_xpix, x->obj.te_ypix, name);
    binbuf_add(b, NARGS, a);
    binbuf_addsemi(b);
}

static void properties(t_gobj *obj, t_glist *g)
{
    (void)g;
    Led *x = (Led *)obj;
    t_atom a[NARGS];
    for_text(a, x->options);
    pdgui_vmess("::b4led::properties", "sAi", x->id->s_name, NARGS, a, PD_FLOATSIZE);
}

static void apply(Led *x, t_symbol *sel, int argc, t_atom *argv)
{
    (void)sel;
    t_atom next[NARGS];
    if (argc != NARGS || !read_options(next, argc, argv)) {
        pd_error(x, "led: invalid properties");
        return;
    }
    int changed = 0;
    for (int i = 0; i < NARGS; ++i)
        if (next[i].a_type == A_FLOAT ?
            atom_getfloat(next+i) != atom_getfloat(x->options+i) :
            atom_getsymbol(next+i) != atom_getsymbol(x->options+i)) changed = 1;
    if (!changed) return;
    pd_undo_set_objectstate(x->owner, &x->obj.ob_pd, gensym("_apply"),
                            NARGS, x->options, NARGS, next);
    if (atom_getfloat(next+INITIAL) != atom_getfloat(x->options+INITIAL))
        x->raw = atom_getfloat(next+INITIAL);
    memcpy(x->options, next, sizeof next);
    configure(x);
    draw(x);
    canvas_fixlinesfor(x->owner, &x->obj);
    canvas_dirty(x->owner, 1);
    /* Synchronize an open properties window after a drag or undo/redo. */
    t_atom view[NARGS];
    for_text(view, x->options);
    pdgui_vmess("::b4led::sync", "sA", x->id->s_name, NARGS, view);
}

static void resize_led(Led *x, t_floatarg size)
{
    t_atom next[NARGS];
    memcpy(next, x->options, sizeof next);
    SETFLOAT(next+SIZE, size);
    apply(x, NULL, NARGS, next);
}

static void led_free(Led *x)
{
    sys_unqueuegui(x);
    if (x->bound) pd_unbind(&x->input.pd, x->bound);
    if (x->id) {
        pd_unbind(&x->obj.ob_pd, x->id);
        pdgui_vmess("::b4led::remove", "s", x->id->s_name);
    }
}

static void *led_new(t_symbol *sel, int argc, t_atom *argv)
{
    (void)sel;
    Led *x = (Led *)pd_new(led_class);
    x->owner = canvas_getcurrent();
    x->input.pd = input_class;
    x->input.led = x;
    t_atom *a = x->options;
    SETFLOAT(a+INITIAL, 0);
    SETFLOAT(a+SIZE, 20);
    SETSYMBOL(a+SHAPE, gensym("circle"));
    SETFLOAT(a+VALUE_A, 0);
    SETFLOAT(a+VALUE_B, 1);
    SETSYMBOL(a+COLOR_A, gensym("#000000"));
    SETSYMBOL(a+COLOR_B, gensym("#ff0000"));
    SETSYMBOL(a+RECEIVE, gensym("empty"));
    if (!read_options(a, argc, argv)) {
        pd_error(x, "led: invalid creation arguments (see led-help.pd)");
        pd_free(&x->obj.ob_pd);
        return NULL;
    }
    /* A monotonically increasing callback address avoids stale mouse or
       dialog events reaching a new object allocated at the same address. */
    static unsigned long serial;
    char tag[48];
    do {
        snprintf(tag, sizeof tag, "b4led_%p_%lu", (void *)x, ++serial);
        x->id = gensym(tag);
    } while (x->id->s_thing);
    pd_bind(&x->obj.ob_pd, x->id);
    x->raw = atom_getfloat(a+INITIAL);
    configure(x);
    return x;
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void led_setup(void)
{
    input_class = class_new(gensym("_b4led_input"), NULL, NULL,
                            sizeof(LedInput), CLASS_PD, 0);
    class_addfloat(input_class, received);
    /* Pd registers every constructor through its generic t_newmethod. */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 8
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
    led_class = class_new(gensym("led"), (t_newmethod)led_new,
        (t_method)led_free, sizeof(Led), CLASS_DEFAULT, A_GIMME, 0);
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 8
#pragma GCC diagnostic pop
#endif
    class_addfloat(led_class, led_float);
    class_addmethod(led_class, (t_method)apply, gensym("_apply"), A_GIMME, 0);
    class_addmethod(led_class, (t_method)resize_led, gensym("_resize"), A_FLOAT, 0);
    class_setwidget(led_class, &behavior);
    class_setpropertiesfn(led_class, properties);
    class_setsavefn(led_class, led_save);
    char path[MAXPDSTRING];
    snprintf(path, sizeof path, "%s/led.tcl", class_gethelpdir(led_class));
    pdgui_vmess("source", "s", path);
}
