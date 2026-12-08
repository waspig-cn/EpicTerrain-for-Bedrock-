#ifndef ETN_SURFACE_H
#define ETN_SURFACE_H
#include "df.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct SRNode SRNode;
typedef struct {
    double y;
    const char* biome;       /* biome name at column */
    int surface_depth;       /* topSolid - y (depth below surface) */
    int topSolid;
    Worldgen* w;
    double x,z;
} SRCtx;
SRNode* sr_load_w(const char* noise_settings_path, Worldgen* w);
void sr_free(SRNode* n);
/* returns block name (e.g. "minecraft:grass_block") or NULL; first match wins */
const char* sr_eval(SRNode* n, SRCtx* ctx);
#ifdef __cplusplus
}
#endif
#endif