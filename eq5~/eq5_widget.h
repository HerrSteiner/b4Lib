/* SPDX-License-Identifier: MIT — Pd canvas adapter */
static int parse_view(View *v, int ac, t_atom *av)
{
    if (ac != SETTINGS || !numbers(4, av))
        return 0;
    for (int i = 0; i < COLORS; i++) {
        if (av[i + 4].a_type != A_SYMBOL)
            return 0;
        v->color[i] = atom_getsymbol(av + i + 4);
        const char *s = v->color[i]->s_name;
        if (strlen(s) != 7 || *s != '#')
            return 0;
        for (int j = 1; j <= 6; j++)
            if (!isxdigit((unsigned char)s[j]))
                return 0;
    }
    v->width = (int)clip(atom_getfloat(av), 1, 4096);
    v->height = (int)clip(atom_getfloat(av + 1), 1, 2160);
    v->font = (int)clip(atom_getfloat(av + 2), 8, 32);
    v->fps = (int)clip(atom_getfloat(av + 3), 1, 60);
    return 1;
}
static void colors(Eq *x, const char **out)
{
    for (int i = 0; i < COLORS; i++)
        out[i] = x->view.color[i]->s_name;
}
static void properties(t_gobj *z, t_glist *g)
{
    (void)g;
    Eq *x = (Eq *)z;
    const char *palette_values[COLORS];
    colors(x, palette_values);
    pdgui_vmess("::b4eq5::properties", "s iiii S", x->id->s_name, x->view.width, x->view.height,
                x->view.font, x->view.fps, COLORS, palette_values);
}
static void measure(Eq *x)
{
    pdgui_vmess("::b4eq5::measure", "sii", x->id->s_name, x->view.font, x->zoom);
}
static void apply(Eq *x, t_symbol *s, int ac, t_atom *av)
{
    (void)s;
    View next;
    if (!parse_view(&next, ac, av)) {
        pd_error(x, "eq5~: invalid appearance settings");
        return;
    }
    int changed = next.font != x->view.font;
    fps(x, next.fps);
    x->view = next;
    if (changed)
        measure(x);
    else
        configure(x);
    mark(x);
}
static void resize_eq(Eq *x, t_floatarg w, t_floatarg h)
{
    if (!isfinite(w) || !isfinite(h))
        return;
    x->view.width = (int)clip(w, 1, 4096);
    x->view.height = (int)clip(h, 1, 2160);
    configure(x);
    mark(x);
}
static void metrics(Eq *x, t_symbol *s, int ac, t_atom *av)
{
    (void)s;
    if (ac != 10 || !numbers(ac, av) || atom_getfloat(av) != x->view.font ||
        atom_getfloat(av + 1) != x->zoom)
        return;
    for (int i = 2; i < 10; i++)
        if (atom_getfloat(av + i) < 1 || atom_getfloat(av + i) > 640)
            return;
    Layout *l = &x->layout;
    int newly_visible = !l->strip;
    l->strip = (int)atom_getfloat(av + 2);
    l->row = (int)atom_getfloat(av + 3);
    l->minheight = (int)atom_getfloat(av + 4) + l->row;
    l->minwidth = l->strip + 22;
    for (int i = 0; i < 5; i++) {
        l->field[i] = (int)atom_getfloat(av + i + 5);
        l->minwidth += l->field[i];
    }
    configure(x);
    if (newly_visible)
        refresh_capture(x);
}
static void configure(Eq *x)
{
    if (x->view.width < x->layout.minwidth)
        x->view.width = x->layout.minwidth;
    if (x->view.height < x->layout.minheight)
        x->view.height = x->layout.minheight;
    x->redraw = 1;
    request(x);
    if (x->visible)
        canvas_fixlinesfor(x->owner, &x->obj);
}
static void getrect(t_gobj *z, t_glist *g, int *x1, int *y1, int *x2, int *y2)
{
    Eq *x = (Eq *)z;
    int zoom = glist_getzoom(g);
    *x1 = text_xpix(&x->obj, g);
    *y1 = text_ypix(&x->obj, g);
    *x2 = *x1 + zoom * x->view.width;
    *y2 = *y1 + zoom * x->view.height;
}
static void displace(t_gobj *z, t_glist *g, int dx, int dy)
{
    Eq *x = (Eq *)z;
    x->obj.te_xpix += dx;
    x->obj.te_ypix += dy;
    if (x->visible)
        pdgui_vmess("::b4eq5::move", "sii", x->id->s_name, text_xpix(&x->obj, g),
                    text_ypix(&x->obj, g));
    canvas_fixlinesfor(g, &x->obj);
}
static void select_widget(t_gobj *z, t_glist *g, int state)
{
    (void)g;
    Eq *x = (Eq *)z;
    x->marked = state;
    request(x);
}
static void remove_widget(t_gobj *z, t_glist *g)
{
    canvas_deletelinesfor(g, (t_text *)z);
}
static void visibility(t_gobj *z, t_glist *g, int flag)
{
    Eq *x = (Eq *)z;
    x->owner = g;
    x->visible = flag;
    sys_unqueuegui(x);
    if (flag) {
        x->zoom = glist_getzoom(g);
        x->layout.strip = 0;
        measure(x);
    } else
        pdgui_vmess("::b4eq5::hide", "s", x->id->s_name);
    refresh_capture(x);
}
static double hx(Eq *x, Band p)
{
    double left = x->layout.strip + 7, span = x->view.width - 7 - left;
    return left + span * log(fmin(p.hz, top_hz(x->rate)) / 20) / log(top_hz(x->rate) / 20);
}
static double hy(Eq *x, Band p)
{
    double db = is_pass(p.type) ? 0 : p.db;
    return 7 + (x->view.height - x->layout.row - 14) * (EQ_RANGE - db) / (2 * EQ_RANGE);
}
static void background(Eq *x)
{
    const char *c[COLORS];
    colors(x, c);
    t_float sizes[9] = {x->view.width, x->view.height, x->layout.strip, x->layout.row};
    for (int i = 0; i < 5; i++)
        sizes[i + 4] = x->layout.field[i];
    pdgui_vmess("::b4eq5::background", "cs iiiii f F S", glist_getcanvas(x->owner), x->id->s_name,
                text_xpix(&x->obj, x->owner), text_ypix(&x->obj, x->owner), x->zoom, x->view.font,
                x->channels, top_hz(x->rate), 9, sizes, COLORS, c);
}
static void draw(t_gobj *z, t_glist *g)
{
    Eq *x = (Eq *)z;
    if (!x->visible || !x->layout.strip || !glist_isvisible(g))
        return;
    if (x->redraw) {
        background(x);
        x->redraw = 0;
        x->dirty = 1;
    }
    if (x->dirty) {
        Band p = x->bands[x->selected];
        t_float handles[15];
        for (int i = 0; i < EQ_BANDS; i++) {
            handles[3 * i] = hx(x, x->bands[i]);
            handles[3 * i + 1] = hy(x, x->bands[i]);
            handles[3 * i + 2] = x->bands[i].enabled;
        }
        /* 12-bit ordinates, fixed grid, one Tcl message per edit. */
        const char hex[] = "0123456789abcdef";
        char curve[CURVE * 3 + 1];
        for (int j = 0; j < CURVE; j++) {
            double pow2 = 1;
            for (int i = 0; i < EQ_BANDS; i++)
                pow2 *= power_at(x->stages[i].response, x->phi[j]);
            double db = 10 * log10(fmax(1e-12, pow2));
            int u = (int)(4095 * clip(0.5 + db / (2 * EQ_RANGE), 0, 1) + 0.5);
            curve[3 * j] = hex[u >> 8];
            curve[3 * j + 1] = hex[(u >> 4) & 15];
            curve[3 * j + 2] = hex[u & 15];
        }
        curve[3 * CURVE] = 0;
        pdgui_vmess("::b4eq5::controls", "s iiii s fff F s", x->id->s_name, x->selected,
                    x->spectrum, x->bypass, x->marked, names[p.type], fmin(p.hz, top_hz(x->rate)),
                    p.db, p.q, 15, handles, curve);
        x->dirty = 0;
    }
    if (x->trace && x->capturing) {
        pdgui_vmess("::b4eq5::trace", "sss", x->id->s_name, x->frame[0],
                    x->channels == 2 ? x->frame[1] : "");
        x->trace = 0;
    }
}
static void motion(void *z, t_floatarg dx, t_floatarg dy, t_floatarg up)
{
    Eq *x = z;
    if (up || !x->visible)
        return;
    double scale = (x->fine ? 0.1 : 1) / x->zoom;
    x->dragx += dx * scale;
    x->dragy -= dy * scale;
    /* Preserve concurrent automation of parameters outside the drag. */
    Band p = x->bands[x->selected];
    double high = top_hz(x->rate);
    if (x->drag == EQ_HANDLE) {
        p.hz = fmin(x->initial.hz, high) *
               pow(high / 20, x->dragx / (x->view.width - x->layout.strip - 14));
        if (!is_pass(p.type))
            p.db = x->initial.db + 2 * EQ_RANGE * x->dragy / (x->view.height - x->layout.row - 14);
    } else if (x->drag == FREQ)
        p.hz = fmin(x->initial.hz, high) * exp2(x->dragy / 45);
    else if (x->drag == GAIN)
        p.db = x->initial.db + x->dragy * 0.2;
    else
        p.q = x->initial.q * exp2(x->dragy / 50);
    if (x->drag == FREQ || x->drag == EQ_HANDLE)
        p.hz = fmin(high, p.hz);
    update(x, x->selected, p);
    mark(x);
}
static int click(t_gobj *z, t_glist *g, int xp, int yp, int shift, int alt, int dbl, int doit)
{
    Eq *x = (Eq *)z;
    (void)alt;
    (void)dbl;
    if (!doit || !x->layout.strip)
        return 1;
    int u = (xp - text_xpix(&x->obj, g)) / x->zoom;
    int v = (yp - text_ypix(&x->obj, g)) / x->zoom;
    int bottom = x->view.height - x->layout.row;
    if (v >= bottom) {
        int edge = x->view.width - 18;
        int field = 4;
        for (; field >= 0; field--) {
            edge -= x->layout.field[field];
            if (u >= edge)
                break;
        }
        if (field < 0 || u >= x->view.width - 18)
            return 1;
        Band p = x->bands[x->selected];
        if (field == 0) {
            x->selected = (x->selected + 1) % 5;
            request(x);
            return 1;
        }
        if (field == 4) {
            if (x->selected == 0)
                p.type = p.type == LOW_SHELF ? HIGH_PASS : LOW_SHELF;
            else if (x->selected == 4)
                p.type = p.type == HIGH_SHELF ? LOW_PASS : HIGH_SHELF;
            else
                return 1;
            update(x, x->selected, p);
            mark(x);
            return 1;
        }
        if (field == GAIN && is_pass(p.type))
            return 1;
        x->drag = field;
    } else if (u < x->layout.strip) {
        if (v < bottom / 2)
            analyzer(x, !x->spectrum);
        else
            bypass(x, !x->bypass);
        mark(x);
        return 1;
    } else {
        /* Prefer the next band at a coincident handle. */
        int found = -1;
        double best = sq(fmax(10, x->view.font * 0.6));
        for (int n = 1; n <= 5; n++) {
            int i = (x->selected + n) % 5;
            double distance = sq(hx(x, x->bands[i]) - u) + sq(hy(x, x->bands[i]) - v);
            if (distance < best) {
                best = distance;
                found = i;
            }
        }
        if (found < 0)
            return 1;
        x->selected = found;
        x->drag = EQ_HANDLE;
        request(x);
    }
    x->fine = shift;
    x->dragx = x->dragy = 0;
    x->initial = x->bands[x->selected];
    glist_grab(g, z, motion, NULL, xp, yp);
    return 1;
}
static const t_widgetbehavior behavior = {getrect,       displace,   select_widget, NULL,
                                          remove_widget, visibility, click};
