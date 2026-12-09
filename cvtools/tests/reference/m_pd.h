// Minimal stand-in for Pure Data's m_pd.h, just enough to compile Expert
// Sleepers' original es5encoder~ / esx8cvencoder~ sources for the reference
// test (tests/test_encoders.cpp calls their *_perform functions directly).
#pragma once
#include <cstdint>
typedef float t_sample;
typedef float t_float;
typedef intptr_t t_int;
typedef void (*t_method)(void);
typedef void *(*t_newmethod)(void);
struct t_pd { int dummy; };
struct t_object { t_pd ob_pd; };
struct t_symbol { const char *s_name; };
struct t_atom { int a_type; };
struct t_inlet {};
struct t_outlet {};
struct t_class {};
struct t_signal { int s_n; t_sample *s_vec; };
typedef t_int *(*t_perfroutine)(t_int *w);
enum { A_NULL, A_GIMME, A_CANT };
#define CLASS_DEFAULT 0
#define CLASS_MAINSIGNALIN(c, type, field) ((void)0)
inline t_symbol s_signal{"signal"};
inline t_symbol *gensym(const char *) { static t_symbol s{"x"}; return &s; }
inline t_class *class_new(t_symbol *, t_newmethod, t_method, long, int, ...) { static t_class c; return &c; }
inline void class_addmethod(t_class *, t_method, t_symbol *, ...) {}
inline t_pd *pd_new(t_class *) { return nullptr; }
inline t_inlet *inlet_new(t_object *, t_pd *, t_symbol *, t_symbol *) { return nullptr; }
inline t_outlet *outlet_new(t_object *, t_symbol *) { return nullptr; }
inline void inlet_free(t_inlet *) {}
inline void outlet_free(t_outlet *) {}
inline void dsp_add(t_perfroutine, int, ...) {}
