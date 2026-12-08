#ifndef ETN_NAMEDNOISE_H
#define ETN_NAMEDNOISE_H
#include "vendor/rng.h"
#include "vendor/noise.h"
#ifdef __cplusplus
extern "C" {
#endif

/* A named NormalNoise (Java DoublePerlinNoise) seeded from world seed + name. */
typedef struct {
    DoublePerlinNoise dpn;
    PerlinNoise oct[64];   /* octave buffer (2x non-zero amplitudes, generous) */
    char name[128];
    int firstOctave;
    int ampLen;
} NamedNoise;

/* Derive the positional factory (lo,hi) from the world seed, matching Java
   RandomState: Xoroshiro(seed) then forkPositional() consumes two nextLong(). */
void etn_world_fork(uint64_t seed, uint64_t *lo, uint64_t *hi);

/* Initialize a named noise. amplitudes/firstOctave come from worldgen/noise JSON. */
void etn_named_noise_init(NamedNoise *n, uint64_t forkLo, uint64_t forkHi,
                          const char *name, int firstOctave,
                          const double *amplitudes, int ampLen);

static inline double etn_named_noise_sample(const NamedNoise *n, double x, double y, double z){
    return sampleDoublePerlin(&n->dpn, x, y, z);
}

#ifdef __cplusplus
}
#endif
#endif