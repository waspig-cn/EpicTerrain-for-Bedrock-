#include "df.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

int wg_load_manifest(Worldgen*,const char*,uint64_t,uint64_t);
int wg_load_noise_settings(Worldgen*,const char*);

int main(int argc,char**argv){
    setvbuf(stdout,NULL,_IONBF,0);
    uint64_t seed = argc>1?strtoull(argv[1],NULL,10):123456789ULL;
    int N = argc>2?atoi(argv[2]):64;          /* cells per side (cell=4 blocks) */
    int x0 = argc>3?atoi(argv[3]):0;          /* cell offset */
    int z0 = argc>4?atoi(argv[4]):0;
    const char *manifest = argc>5?argv[5]:"manifest.txt";
    const char *ns = argc>6?argv[6]:"../../data/epicterrain/data/minecraft/worldgen/noise_settings/overworld.json";

    Worldgen *w=wg_new();
    uint64_t lo,hi; etn_world_fork(seed,&lo,&hi);
    if(wg_load_manifest(w,manifest,lo,hi))return 1;
    if(wg_load_noise_settings(w,ns))return 1;
    wg_resolve(w);
    if(!w->r_final){fprintf(stderr,"no final_density\n");return 1;}

    int cellW=w->size_horizontal*4, cellH=w->size_vertical*4;
    int topCell=w->height/cellH;             /* number of vertical cells */
    printf("seed=%llu region=%dx%d cells (cellW=%d cellH=%d) minY=%d topY=%d\n",
        (unsigned long long)seed,N,N,cellW,cellH,w->min_y,w->min_y+w->height);

    short *hm=(short*)malloc(N*N*sizeof(short));
    clock_t t0=clock();
    double hmin=1e9,hmax=-1e9,hsum=0;
    for(int cz=0;cz<N;cz++){
        for(int cx=0;cx<N;cx++){
            double x=(x0+cx)*cellW, z=(z0+cz)*cellW;
            double prevD=0; int havePrev=0; double surf=w->min_y;
            /* scan top-down for first solid cell */
            for(int cy=topCell;cy>=0;cy--){
                double y=w->min_y+cy*cellH;
                double d=df_eval(w,w->r_final,x,y,z);
                if(d>0){
                    if(havePrev && prevD<0){
                        double frac=prevD/(prevD-d);   /* prevD at y+cellH (air), d at y (solid) */
                        surf=y+cellH*frac;
                    } else surf=y;
                    break;
                }
                prevD=d; havePrev=1;
                if(cy==0)surf=w->min_y;
            }
            hm[cz*N+cx]=(short)lround(surf);
            if(surf<hmin)hmin=surf; if(surf>hmax)hmax=surf; hsum+=surf;
        }
    }
    double dt=(double)(clock()-t0)/CLOCKS_PER_SEC;
    printf("height min=%.1f max=%.1f mean=%.1f  (%.2fs, %d columns)\n",hmin,hmax,hsum/(N*N),dt,N*N);

    /* write raw heights */
    char outp[256]; snprintf(outp,sizeof(outp),"heightmap_%llu_%d.raw",seed,N);
    FILE*f=fopen(outp,"wb"); fwrite(hm,sizeof(short),N*N,f); fclose(f);
    printf("wrote %s\n",outp);
    /* sample a few columns for sanity */
    for(int k=0;k<5;k++){int cx=k*N/5,cz=N/2;printf("  col(%d,%d) y=%d\n",(x0+cx)*cellW,(z0+cz)*cellW,hm[cz*N+cx]);}
    free(hm); wg_free(w);
    return 0;
}