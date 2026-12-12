/* Native test of actual compiled external against a small Pd API test double.
   Not a substitute for testing inside Pd. */
#include "m_pd.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct _symbol { const char *name; };
struct _class { size_t size; t_newmethod newfn; t_method floatfn, listfn; };
struct _inlet { int unused; };
struct _outlet { int id; };
static struct _class klass;
static struct _symbol syms[64]; static int nsym;
static struct _inlet inlets[2]; static int nin;
static struct _outlet outlets[3]; static int nout;
static struct { t_symbol *sym; t_method fn; } methods[32]; static int nm;
static struct { int outlet; float value; } logbuf[128]; static int nlog, errors;

t_symbol *gensym(const char *s) {
    for (int i=0;i<nsym;i++) if (!strcmp(syms[i].name,s)) return &syms[i];
    assert(nsym<64); syms[nsym].name=s; return &syms[nsym++];
}
t_pd *pd_new(t_class *c) { return calloc(1,c->size); }
t_inlet *inlet_new(t_object *o,t_pd *d,t_symbol *s,t_symbol *r)
{ (void)o;(void)d;(void)s;(void)r; assert(nin<2); return &inlets[nin++]; }
t_outlet *outlet_new(t_object *o,t_symbol *s)
{ (void)o;(void)s; assert(nout<3); outlets[nout].id=nout; return &outlets[nout++]; }
void outlet_float(t_outlet *o,t_float f) { assert(nlog<128); logbuf[nlog].outlet=o->id;logbuf[nlog++].value=f; }
void outlet_bang(t_outlet *o) { outlet_float(o,0); }
t_class *class_new(t_symbol *s,t_newmethod n,t_method f,size_t z,int flags,t_atomtype a,...)
{ (void)s;(void)f;(void)flags;assert(a==A_GIMME);klass.size=z;klass.newfn=n;return &klass; }
void class_addmethod(t_class *c,t_method f,t_symbol *s,t_atomtype a,...)
{ (void)c;(void)a;methods[nm].sym=s;methods[nm++].fn=f; }
void class_doaddfloat(t_class *c,t_method f) { c->floatfn=f; }
#undef class_addlist
void class_addlist(t_class *c,t_method f) { c->listfn=f; }
void class_sethelpsymbol(t_class *c,t_symbol *s) { (void)c;(void)s; }
void pd_error(const void *x,const char *s,...) { (void)x;(void)s;++errors; }
static t_method method(const char *s) { for(int i=0;i<nm;i++)if(!strcmp(methods[i].sym->name,s))return methods[i].fn;abort(); }
static t_atom a(float v) { t_atom x={.a_type=A_FLOAT}; x.a_w.w_float=v;return x; }
static void tick(void *x,float v) { ((void(*)(void*,float))klass.floatfn)(x,v); }
static void ctl(void *x,const char *s) { ((void(*)(void*))method(s))(x); }
static void num(void *x,const char *s,float v) { ((void(*)(void*,float))method(s))(x,v); }
static void list(void *x,const char *s,int n,t_atom *v) { ((void(*)(void*,t_symbol*,int,t_atom*))method(s))(x,gensym(s),n,v); }
static void expect(int id,float v) { assert(nlog>0 && logbuf[0].outlet==id && logbuf[0].value==v);memmove(logbuf,logbuf+1,(--nlog)*sizeof(logbuf[0])); }
int main(int argc,char **argv) {
    assert(argc==2);void *h=dlopen(argv[1],RTLD_NOW);if(!h){fprintf(stderr,"%s\n",dlerror());return 1;}
    void (*setup)(void)= (void(*)(void))dlsym(h,"rhythm_setup");assert(setup);setup();
    t_atom args[]={a(16),a(1),a(0),a(0.5),a(-2),a(0)};
    void *x=((void*(*)(t_symbol*,int,t_atom*))klass.newfn)(gensym("rhythm"),6,args);assert(x&&nin==2&&nout==3);
    tick(x,0);expect(2,0);expect(1,0);expect(0,1);assert(!nlog);
    tick(x,0);tick(x,1);assert(!nlog);
    tick(x,4);expect(1,1);assert(!nlog);
    tick(x,7);expect(1,2);expect(0,0.5);assert(!nlog);
    tick(x,10);expect(1,3);expect(0,-2);assert(!nlog);
    t_atom next[]={a(12),a(2),a(0),a(3)};list(x,"next",4,next);
    tick(x,13);expect(1,4);assert(!nlog);
    tick(x,16);expect(2,0);expect(1,0);expect(0,2);assert(!nlog);
    tick(x,20);expect(1,1);assert(!nlog);
    tick(x,24);expect(1,2);expect(0,3);assert(!nlog);
    num(x,"length",2);assert(errors==1);tick(x,25);assert(!nlog);
    t_atom bad[]={a(1),a(0)};bad[1].a_type=A_SYMBOL;list(x,"pattern",2,bad);assert(errors==2);
    num(x,"rotate",1);tick(x,28);expect(2,0);expect(1,0);expect(0,3);assert(!nlog);
    ctl(x,"reverse");tick(x,28);expect(2,0);expect(1,0);assert(!nlog);
    num(x,"offset",0);tick(x,-1);expect(1,2);expect(0,3);assert(!nlog);
    tick(x,0.5);assert(errors==3 && !nlog);
    ctl(x,"reset");tick(x,0);expect(2,0);expect(1,0);assert(!nlog);
    free(x);dlclose(h);puts("PASS: native shared-library load and Pd adapter test (mock host)." );return 0;
}
