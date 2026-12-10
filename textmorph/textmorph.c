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


/* A fractional message index for named Pd texts. Only public Pd APIs are used. */
#include "m_pd.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    t_object obj;
    t_symbol *name;
    t_float first, count;
    t_outlet *out;
} t_textmorph;

static t_class *textmorph_class;

/* End is exclusive. Pd treats both comma and semicolon as row boundaries.
   A final unterminated message is also a row. */
static int row_end(const t_atom *atoms, int total, int start)
{
    while (start < total && atoms[start].a_type != A_SEMI &&
           atoms[start].a_type != A_COMMA)
        ++start;
    return start;
}

static double interpolate(double a, double b, double fraction)
{
    /* Opposite signs can overflow b-a in double-precision Pd. */
    if ((a < 0 && b > 0) || (a > 0 && b < 0))
        return (1 - fraction) * a + fraction * b;
    return a == b ? a : a + fraction * (b - a);
}

static void textmorph_float(t_textmorph *x, t_floatarg index)
{
    t_binbuf *buf = text_getbufbyname(x->name);
    if (!buf) {
        pd_error(x, "textmorph: no text named '%s'", x->name->s_name);
        return;
    }
    if (index != index) {
        pd_error(x, "textmorph: NaN row index");
        return;
    }

    int total = binbuf_getnatom(buf);
    if (!total) {
        outlet_list(x->out, &s_list, 0, NULL);
        return;
    }
    const t_atom *atoms = binbuf_getvec(buf);
    int row = 0, start = 0, end = row_end(atoms, total, 0);
    /* No row-offset cache: edits can move boundaries without changing either
       the buffer address or its size. Stop as soon as the lower row is found. */
    while (end < total - 1 && (double)index >= (double)row + 1) {
        start = end + 1;
        end = row_end(atoms, total, start);
        ++row;
    }

    int width = end - start, first = 0, count = width;
    if (!(x->first < 0)) {
        /* Validate before casts, including on 32-bit and double Pd builds. */
        if (!(x->first >= 0 && (double)x->first < (double)width + 1 &&
              x->count >= 0)) {
            pd_error(x, "textmorph: invalid field range for %d fields", width);
            return;
        }
        first = (int)x->first;
        if (!((double)x->count < (double)(width - first) + 1)) {
            pd_error(x, "textmorph: field count exceeds row width %d", width);
            return;
        }
        count = (int)x->count;
    }

    /* Copy before calling the outlet. Downstream messages can edit or clear
       the text, retarget this instance or recursively trigger another lookup. */
    t_atom local[32], *result = local;
    if (count > 32) {
        if ((size_t)count > SIZE_MAX / sizeof(*result) ||
            !(result = getbytes((size_t)count * sizeof(*result)))) {
            pd_error(x, "textmorph: cannot allocate output row");
            return;
        }
    }

    double fraction = (double)index - row;
    int upper = 0, shared = 0;
    if (fraction > 0 && fraction < 1 && end < total - 1) {
        upper = end + 1;
        /* Only inspect upper fields through the last requested column. */
        int available = total - upper;
        int limit = first + count;
        if (available > limit)
            available = limit;
        shared = row_end(atoms, upper + available, upper) - upper;
    }

    for (int i = 0; i < count; ++i) {
        int col = first + i;
        result[i] = atoms[start + col];
        if (col < shared && result[i].a_type == A_FLOAT &&
            atoms[upper + col].a_type == A_FLOAT) {
            double value = interpolate(result[i].a_w.w_float,
                                       atoms[upper + col].a_w.w_float, fraction);
            SETFLOAT(result + i, (t_float)value);
        }
    }
    outlet_list(x->out, &s_list, count, result);
    if (result != local)
        freebytes(result, (size_t)count * sizeof(*result));
}

static void *textmorph_new(t_symbol *selector, int argc, t_atom *argv)
{
    (void)selector;
    if (argc > 3 || (argc > 0 && argv[0].a_type != A_SYMBOL) ||
        (argc > 1 && argv[1].a_type != A_FLOAT) ||
        (argc > 2 && argv[2].a_type != A_FLOAT)) {
        pd_error(NULL, "textmorph: expected [textmorph name first-field field-count]");
        return NULL;
    }
    t_textmorph *x = (t_textmorph *)pd_new(textmorph_class);
    x->name = argc ? atom_getsymbol(argv) : &s_;
    x->first = argc > 1 ? atom_getfloat(argv + 1) : -1;
    x->count = argc > 2 ? atom_getfloat(argv + 2) : 1;
    floatinlet_new(&x->obj, &x->first);
    floatinlet_new(&x->obj, &x->count);
    symbolinlet_new(&x->obj, &x->name);
    x->out = outlet_new(&x->obj, &s_list);
    return x;
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void textmorph_setup(void)
{
    textmorph_class = class_new(gensym("textmorph"), (t_newmethod)textmorph_new,
        NULL, sizeof(t_textmorph), CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(textmorph_class, textmorph_float);
}
