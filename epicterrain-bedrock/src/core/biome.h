#ifndef ETN_BIOME_H
#define ETN_BIOME_H
#include "df.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    char name[96];
    double span[6][2];   /* temperature,humidity,continentalness,erosion,weirdness,depth */
    double offset;
} BiomeEntry;
typedef struct {
    BiomeEntry *e; int n; int cap;
} BiomeSource;
BiomeSource *biome_load(const char *dimension_json);
void biome_free(BiomeSource *b);
/* returns index of selected biome at world coords using router climate DFs */
int biome_at(BiomeSource *b, Worldgen *w, double x, double y, double z);
#ifdef __cplusplus
}
#endif
#endif