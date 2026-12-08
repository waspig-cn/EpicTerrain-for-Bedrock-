#ifndef ETN_DF_H
#define ETN_DF_H
#include "namednoise.h"
#include "vendor/cJSON.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct DFNode DFNode;
typedef struct Spline Spline;

typedef struct {
    double location;
    double derivative;
    int is_const;
    double const_val;
    Spline *sub;          /* nested spline when !is_const */
} SplinePoint;

struct Spline {
    DFNode *coordinate;
    int npts;
    SplinePoint pts[40];
};

typedef enum {
    DF_CONST, DF_ADD, DF_MUL, DF_MIN, DF_MAX,
    DF_ABS, DF_SQUARE, DF_CUBE, DF_HALFNEG, DF_QUARTERNEG, DF_SQUEEZE,
    DF_CLAMP, DF_RANGE_CHOICE, DF_YCLAMPED, DF_NOISE, DF_SHIFTED_NOISE,
    DF_SPLINE, DF_WRAPPER, DF_Y, DF_BLEND, DF_SHIFT_A, DF_SHIFT_B
} DFType;

struct DFNode {
    DFType type;
    double cval;                 /* DF_CONST */
    DFNode *a, *b;               /* binary args / single argument / input */
    /* noise */
    int noiseIdx;
    double xz_scale, y_scale;
    DFNode *sx, *sy, *sz;        /* shifted_noise shifts */
    /* range_choice */
    double min_inc, max_exc;
    DFNode *in_range, *out_range;
    /* y_clamped_gradient */
    double from_y, to_y, from_val, to_val;
    /* clamp */
    double cmin, cmax;
    /* spline */
    Spline *spline;
    int id;                      /* index in worldgen dfs array */
};

typedef struct {
    NamedNoise *noises; int nnoise; int cap_noise;
    DFNode **dfs; int ndf; int cap_df;
    char **df_ids;               /* parallel to dfs */
    cJSON **df_json;             /* pending JSON, parsed in wg_resolve */
    /* noise_router semantic DFs (for biome source / surface) */
    DFNode *r_temperature,*r_vegetation,*r_continents,*r_erosion,*r_depth,*r_ridges;
    DFNode *r_final;             /* final_density */
    DFNode *r_initial;           /* initial_density_without_jaggedness */
    DFNode *r_barrier,*r_floodedness,*r_spread,*r_lava;  /* aquifer noises */
    double sea_level; int min_y; int height; int size_horizontal; int size_vertical;
} Worldgen;

Worldgen *wg_new(void);
void wg_free(Worldgen *w);
/* register a named noise from JSON {firstOctave,amplitudes}. name is full id. */
int wg_add_noise(Worldgen *w, const char *name, cJSON *json, uint64_t forkLo, uint64_t forkHi);
int wg_find_noise(Worldgen *w, const char *name);
/* load a density function JSON under id; returns node index. Resolves refs lazily. */
int wg_add_df(Worldgen *w, const char *id, cJSON *json);
DFNode *wg_find_df(Worldgen *w, const char *id);
/* resolve all string references to node pointers; call after loading everything. */
int wg_resolve(Worldgen *w);
/* evaluate */
double df_eval(Worldgen *w, DFNode *n, double x, double y, double z);
double wg_eval_id(Worldgen *w, const char *id, double x, double y, double z);

#ifdef __cplusplus
}
#endif
#endif