/* Minimal Pd32 public ABI declarations for sysroot-free builds only.
 * Checked against Pd 0.55-2 src/m_pd.h (Miller Puckette et al.).
 * Normal builds must use the official Pd SDK instead of this header.
 * https://github.com/pure-data/pure-data/blob/0.55-2/src/m_pd.h
 */
#ifndef B4_PD32_ABI_H
#define B4_PD32_ABI_H
#include <stddef.h>
#include <stdint.h>
typedef float t_float;
typedef float t_floatarg;
typedef struct _class t_class;
typedef struct _inlet t_inlet;
typedef struct _outlet t_outlet;
typedef struct _binbuf t_binbuf;
typedef t_class *t_pd;
typedef struct _symbol t_symbol;
typedef union word { t_float w_float; t_symbol *w_symbol; void *w_pointer; int w_index; } t_word;
typedef enum { A_NULL, A_FLOAT, A_SYMBOL, A_POINTER, A_SEMI, A_COMMA,
    A_DEFFLOAT, A_DEFSYM, A_DOLLAR, A_DOLLSYM, A_GIMME, A_CANT } t_atomtype;
typedef struct _atom { t_atomtype a_type; t_word a_w; } t_atom;
typedef struct _gobj { t_pd g_pd; struct _gobj *g_next; } t_gobj;
typedef struct _text {
    t_gobj te_g; t_binbuf *te_binbuf; t_outlet *te_outlet; t_inlet *te_inlet;
    short te_xpix, te_ypix, te_width; unsigned int te_type:2;
} t_object;
#define ob_pd te_g.g_pd
#define CLASS_DEFAULT 0
typedef void (*t_method)(void);
typedef void *(*t_newmethod)(void);
extern t_symbol *gensym(const char *s);
extern t_pd *pd_new(t_class *cls);
extern t_inlet *inlet_new(t_object *, t_pd *, t_symbol *, t_symbol *);
extern t_outlet *outlet_new(t_object *, t_symbol *);
extern void outlet_bang(t_outlet *);
extern void outlet_float(t_outlet *, t_float);
extern t_class *class_new(t_symbol *, t_newmethod, t_method, size_t, int, t_atomtype, ...);
extern void class_addmethod(t_class *, t_method, t_symbol *, t_atomtype, ...);
extern void class_doaddfloat(t_class *, t_method);
extern void class_addlist(t_class *, t_method);
extern void class_sethelpsymbol(t_class *, t_symbol *);
#define class_addfloat(c, m) class_doaddfloat((c), (t_method)(m))
#define class_addlist(c, m) class_addlist((c), (t_method)(m))
extern void pd_error(const void *, const char *, ...);
_Static_assert(sizeof(t_atom) == (sizeof(void *) == 8 ? 16 : 8), "Pd atom layout");
_Static_assert(sizeof(t_object) == (sizeof(void *) == 8 ? 48 : 28), "Pd object layout");
#endif
