/* SPDX-License-Identifier: MIT
   b4Lib/grmeter - one control inlet, no DSP, no timer and no peak hold. */
#include "m_pd.h"
#include "g_canvas.h"
#include "grmeter_scale.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* This is also the argument order in the saved patch and the Tk dialog. */
enum { WIDTH, HEIGHT, SCALE, RECEIVE, LABEL, DX, DY, FONT, SIZE,
       BG, INK, BARS, NARGS };
enum { MAX_NAME = 240 };
static t_class *gr_class;

typedef struct {
    t_object obj;
    t_glist *owner;
    t_atom options[NARGS];
    t_symbol *bound, *dialog;
    char tag[48];
    t_float db;
    int rows, painted, visible, selected;
} Meter;

/* Keep simple names readable in a .pd file. Encode anything that could be
   split, auto-converted to a float, or interpreted as Pd or Tcl syntax.
   In particular, keep $0 unexpanded until a new patch instance opens. */
static t_symbol *pack_name(const char *s)
{
    static const char digits[] = "0123456789abcdef";
    char buf[2*MAX_NAME + 2];
    size_t n = strlen(s);
    if (!n || n > MAX_NAME) return gensym("empty");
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
    char buf[MAX_NAME+1];
    if (!n || n > 2*MAX_NAME || n % 2 || strspn(s, "0123456789abcdefABCDEF") != n)
        return NULL;
    for (size_t i = 0; i < n/2; ++i) {
        unsigned b;
        if (sscanf(s+2*i, "%2x", &b) != 1 || b < 32 || b == 127) return NULL;
        buf[i] = (char)b;
    }
    buf[n/2] = 0;
    return gensym(buf);
}

static t_symbol *expanded(Meter *x, int field)
{
    t_symbol *s = unpack_name(atom_getsymbol(x->options + field));
    if (!s || s == gensym("empty")) return &s_;
    return canvas_realizedollar(x->owner, s);
}

static void bind_input(Meter *x)
{
    t_symbol *next = expanded(x, RECEIVE);
    if (next == &s_ || next == x->dialog) next = NULL;
    if (x->bound == next) return;
    if (x->bound) pd_unbind(&x->obj.ob_pd, x->bound);
    x->bound = next;
    if (next) pd_bind(&x->obj.ob_pd, next);
}

static int read_options(t_atom *dst, int argc, const t_atom *argv)
{
    static const int lo[NARGS] = {8, 84, 0, 0, 0, -4096, -4096, 0, 6};
    static const int hi[NARGS] = {512, 2048, 1, 0, 0, 4096, 4096, 0, 72};
    if (argc > NARGS) return 0;
    for (int i = 0; i < argc; ++i) {
        if (i >= BG) {
            const char *s = atom_getsymbol(argv+i)->s_name;
            if (*s != '#' || strlen(s) != 7 ||
                strspn(s+1, "0123456789abcdefABCDEF") != 6) return 0;
            dst[i] = argv[i];
        } else if (i == RECEIVE || i == LABEL || i == FONT) {
            t_symbol *s = unpack_name(atom_gensym(argv+i));
            if (!s || strlen(s->s_name) > MAX_NAME) return 0;
            SETSYMBOL(dst+i, pack_name(s->s_name));
        } else {
            if (argv[i].a_type != A_FLOAT) return 0;
            double f = atom_getfloat(argv+i);
            if (!isfinite(f) || f < lo[i] || f > hi[i] || f != floor(f)) return 0;
            SETFLOAT(dst+i, (t_float)f);
        }
    }
    return 1;
}

/* Level messages only change the coordinates of a single mask. Pd coalesces
   queued updates, so a burst of values costs at most one pending callback. */
static void paint_level(t_gobj *obj, t_glist *g)
{
    Meter *x = (Meter *)obj;
    if (!x->visible || x->painted == x->rows) return;
    pdgui_vmess("::b4gr::level", "csi", glist_getcanvas(g), x->tag, x->rows);
    x->painted = x->rows;
}

static void gr_float(Meter *x, t_floatarg db)
{
    if (!isfinite(db) || db == x->db) return;
    x->db = db;
    int rows = gr_segments(db);
    if (rows == x->rows) return;
    x->rows = rows;
    if (x->visible && rows != x->painted)
        sys_queuegui(x, x->owner, paint_level);
}

/* Full drawing is reserved for exposure and changes to appearance. */
static void draw(Meter *x)
{
    if (!x->visible) return;
    t_glist *g = x->owner;
    t_atom view[NARGS];
    memcpy(view, x->options, sizeof view);
    SETSYMBOL(view+LABEL, pack_name(expanded(x, LABEL)->s_name));
    pdgui_vmess("::b4gr::draw", "cs iiiii A", glist_getcanvas(g), x->tag,
                text_xpix(&x->obj,g), text_ypix(&x->obj,g), glist_getzoom(g),
                x->selected, x->rows, NARGS, view);
    x->painted = x->rows;
}

static void getrect(t_gobj *obj, t_glist *g, int *x1, int *y1, int *x2, int *y2)
{
    Meter *x = (Meter *)obj;
    *x1 = text_xpix(&x->obj, g);
    *y1 = text_ypix(&x->obj, g);
    *x2 = *x1 + glist_getzoom(g) * atom_getint(x->options+WIDTH);
    *y2 = *y1 + glist_getzoom(g) * atom_getint(x->options+HEIGHT);
}

static void displace(t_gobj *obj, t_glist *g, int dx, int dy)
{
    Meter *x = (Meter *)obj;
    x->obj.te_xpix += dx;
    x->obj.te_ypix += dy;
    if (x->visible)
        pdgui_vmess("::b4gr::move", "csii", glist_getcanvas(g), x->tag,
                    text_xpix(&x->obj,g), text_ypix(&x->obj,g));
    canvas_fixlinesfor(g, &x->obj);
}

static void select_widget(t_gobj *obj, t_glist *g, int state)
{
    (void)g;
    Meter *x = (Meter *)obj;
    x->selected = state;
    draw(x);
}

static void delete_widget(t_gobj *obj, t_glist *g)
{
    canvas_deletelinesfor(g, (t_text *)obj);
}

static void visibility(t_gobj *obj, t_glist *g, int state)
{
    Meter *x = (Meter *)obj;
    sys_unqueuegui(x);
    x->owner = g;
    x->visible = state;
    if (state) draw(x);
    else pdgui_vmess("::b4gr::erase", "cs", glist_getcanvas(g), x->tag);
}

static const t_widgetbehavior behavior = {
    getrect, displace, select_widget, NULL, delete_widget, visibility, NULL
};

static void gr_save(t_gobj *obj, t_binbuf *b)
{
    Meter *x = (Meter *)obj;
    /* Preserve the class prefix if the patch used b4Lib/grmeter. */
    t_binbuf *creation = x->obj.ob_binbuf;
    t_symbol *name = (creation && binbuf_getnatom(creation)) ?
        atom_getsymbol(binbuf_getvec(creation)) : gensym("grmeter");
    binbuf_addv(b, "ssiis", gensym("#X"), gensym("obj"),
                x->obj.te_xpix, x->obj.te_ypix, name);
    binbuf_add(b, NARGS, x->options);
    binbuf_addsemi(b);
}

static void properties(t_gobj *obj, t_glist *g)
{
    (void)g;
    Meter *x = (Meter *)obj;
    /* A private, lifetime-scoped receiver avoids a second gfxstub signoff
       if the meter disappears while its dialog is open in Pd 0.56-2.
       A serial also keeps late events separate from a recycled address. */
    static unsigned long serial;
    if (!x->dialog) {
        char name[80];
        do {
            snprintf(name, sizeof name, ".%s_%lu", x->tag, ++serial);
            x->dialog = gensym(name);
        } while (x->dialog->s_thing);
        pd_bind(&x->obj.ob_pd, x->dialog);
    }
    pdgui_vmess("::b4gr::properties", "sA", x->dialog->s_name, NARGS, x->options);
}

static void apply(Meter *x, t_symbol *selector, int argc, t_atom *argv)
{
    t_atom next[NARGS];
    if (argc != NARGS || !read_options(next, argc, argv)) {
        pd_error(x, "grmeter: invalid properties");
        return;
    }
    int changed = 0;
    for (int i = 0; i < NARGS; ++i)
        if (next[i].a_type == A_FLOAT ?
            atom_getfloat(next+i) != atom_getfloat(x->options+i) :
            atom_getsymbol(next+i) != atom_getsymbol(x->options+i)) changed = 1;
    if (!changed) return;
    pd_undo_set_objectstate(x->owner, &x->obj.ob_pd, selector,
                            NARGS, x->options, NARGS, next);
    memcpy(x->options, next, sizeof next);
    bind_input(x);
    draw(x);
    canvas_fixlinesfor(x->owner, &x->obj);
    canvas_dirty(x->owner, 1);
}

static void gr_free(Meter *x)
{
    sys_unqueuegui(x);
    if (x->dialog) {
        pd_unbind(&x->obj.ob_pd, x->dialog);
        pdgui_vmess("destroy", "s", x->dialog->s_name);
    }
    if (x->bound) pd_unbind(&x->obj.ob_pd, x->bound);
}

static void *gr_new(t_symbol *selector, int argc, t_atom *argv)
{
    (void)selector;
    Meter *x = (Meter *)pd_new(gr_class);
    x->owner = canvas_getcurrent();
    snprintf(x->tag, sizeof x->tag, "b4gr%p", (void *)x);
    t_atom *a = x->options;
    SETFLOAT(a+WIDTH, 18);
    SETFLOAT(a+HEIGHT, 120);
    SETFLOAT(a+SCALE, 1);
    SETSYMBOL(a+RECEIVE, gensym("empty"));
    SETSYMBOL(a+LABEL, gensym("empty"));
    SETFLOAT(a+DX, 0);
    SETFLOAT(a+DY, -10);
    SETSYMBOL(a+FONT, gensym("Pd"));
    SETFLOAT(a+SIZE, 12);
    SETSYMBOL(a+BG, gensym("#404040"));
    SETSYMBOL(a+INK, gensym("#181818"));
    SETSYMBOL(a+BARS, gensym("#c53434"));
    if (!read_options(a, argc, argv)) {
        pd_error(x, "grmeter: invalid creation arguments (see grmeter-help.pd)");
        pd_free(&x->obj.ob_pd);
        return NULL;
    }
    bind_input(x);
    return x;
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void grmeter_setup(void)
{
    gr_class = class_new(gensym("grmeter"), (t_newmethod)gr_new,
                         (t_method)gr_free, sizeof(Meter), CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(gr_class, gr_float);
    class_addmethod(gr_class, (t_method)apply, gensym("_apply"), A_GIMME, 0);
    class_setwidget(gr_class, &behavior);
    class_setpropertiesfn(gr_class, properties);
    class_setsavefn(gr_class, gr_save);
    char path[MAXPDSTRING];
    snprintf(path, sizeof path, "%s/grmeter.tcl", class_gethelpdir(gr_class));
    pdgui_vmess("source", "s", path);
    t_atom ticks[2*GR_TICKS];
    for (int i = 0; i < GR_TICKS; ++i) {
        SETFLOAT(ticks+2*i, -gr_db[i]);
        SETFLOAT(ticks+2*i+1, gr_row[i]);
    }
    pdgui_vmess("::b4gr::calibrate", "iA", GR_SEGMENTS, 2*GR_TICKS, ticks);
}
