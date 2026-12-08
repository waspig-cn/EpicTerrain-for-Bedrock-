#include "namednoise.h"
#include "md5.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

void etn_world_fork(uint64_t seed, uint64_t *lo, uint64_t *hi){
    Xoroshiro xr; xSetSeed(&xr, seed);
    *lo = xNextLong(&xr);
    *hi = xNextLong(&xr);
}

/* Robust octave init: computes md5("octave_"+k) at runtime so any firstOctave
   range works (cubiomes' static table only covers -12..0). Mirrors Java
   PerlinNoise / cubiomes xOctaveInit. Returns number of octaves built. */
static int etn_octave_init(OctaveNoise *noise, Xoroshiro *xr, PerlinNoise *octaves,
                           const double *amplitudes, int omin, int len, int nmax){
    char buf[32];
    uint64_t xlo = xNextLong(xr);
    uint64_t xhi = xNextLong(xr);
    double lacuna = pow(2.0, omin);       /* cubiomes lacuna_ini[-omin] = 2^omin */
    /* persist_ini[len] = (2^(len-1)-1 ... ) actually cubiomes: persist_ini[len]
       = (2^len - 2)/(2^len -1)? Use cubiomes formula: persist = 1/(2^len -1)*2^(len-1)?
       cubiomes persist_ini[len] for len>=1 = (2^(len-1))/(2^len -1)*... ; replicate table. */
    static const double persist_ini[] = {0,1,2./3,4./7,8./15,16./31,32./63,64./127,128./255,256./511,512./1023,1024./2047};
    double persist = (len>=0 && len<(int)(sizeof(persist_ini)/sizeof(double))) ? persist_ini[len] : (pow(2.0,len-1)/(pow(2.0,len)-1));
    int i=0,n=0;
    for(; i<len && (nmax<=0 || n<nmax); i++, lacuna*=2.0, persist*=0.5){
        if(amplitudes[i]==0.0) continue;
        snprintf(buf,sizeof(buf),"octave_%d", omin+i);
        uint64_t ml,mh; etn_md5_name_longs(buf,&ml,&mh);
        Xoroshiro pxr; pxr.lo = xlo ^ ml; pxr.hi = xhi ^ mh;
        xPerlinInit(&octaves[n], &pxr);
        octaves[n].amplitude = amplitudes[i]*persist;
        octaves[n].lacunarity = lacuna;
        n++;
    }
    noise->octaves = octaves;
    noise->octcnt = n;
    return n;
}

void etn_named_noise_init(NamedNoise *n, uint64_t forkLo, uint64_t forkHi,
                          const char *name, int firstOctave,
                          const double *amplitudes, int ampLen){
    strncpy(n->name,name,sizeof(n->name)-1); n->name[sizeof(n->name)-1]=0;
    n->firstOctave=firstOctave; n->ampLen=ampLen;
    uint64_t ml,mh; etn_md5_name_longs(name,&ml,&mh);
    Xoroshiro pxr; pxr.lo = forkLo ^ ml; pxr.hi = forkHi ^ mh;
    /* DoublePerlin = two octave sets sharing advancing xr (Java NormalNoise). */
    int na=0;
    na += etn_octave_init(&n->dpn.octA, &pxr, n->oct,      amplitudes, firstOctave, ampLen, -1);
    na += etn_octave_init(&n->dpn.octB, &pxr, n->oct+na,   amplitudes, firstOctave, ampLen, -1);
    /* amplitude = (5/3)*L/(L+1), L = trimmed amplitude length (cubiomes amp_ini). */
    int L=ampLen;
    while(L>0 && amplitudes[L-1]==0.0) L--;
    int start=0; while(start<L && amplitudes[start]==0.0) start++;
    L = L-start;
    static const double amp_ini[]={0,5./6,10./9,15./12,20./15,25./18,30./21,35./24,40./27,45./30,50./33,55./36};
    n->dpn.amplitude = (L>=0 && L<(int)(sizeof(amp_ini)/sizeof(double))) ? amp_ini[L] : (5.0/3.0)*L/(L+1);
}