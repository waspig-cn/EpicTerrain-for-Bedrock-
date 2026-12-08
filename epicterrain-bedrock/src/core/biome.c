#include "biome.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static double span_dist(double v,double lo,double hi){
    if(v<lo)return lo-v;
    if(v>hi)return v-hi;
    return 0.0;
}
BiomeSource *biome_load(const char *path){
    FILE*f=fopen(path,"rb"); if(!f){fprintf(stderr,"[biome] no %s\n",path);return NULL;}
    fseek(f,0,SEEK_END);long sz=ftell(f);fseek(f,0,SEEK_SET);
    char*buf=malloc(sz+1);fread(buf,1,sz,f);buf[sz]=0;fclose(f);
    cJSON*j=cJSON_Parse(buf);free(buf);
    if(!j){fprintf(stderr,"[biome] bad json\n");return NULL;}
    cJSON*gen=cJSON_GetObjectItem(j,"generator");
    cJSON*bs=gen?cJSON_GetObjectItem(gen,"biome_source"):NULL;
    cJSON*arr=bs?cJSON_GetObjectItem(bs,"biomes"):NULL;
    if(!arr){fprintf(stderr,"[biome] no biomes array\n");cJSON_Delete(j);return NULL;}
    BiomeSource*b=calloc(1,sizeof(BiomeSource));
    b->cap=256;b->e=calloc(b->cap,sizeof(BiomeEntry));
    int n=cJSON_GetArraySize(arr);
    const char*keys[6]={"temperature","humidity","continentalness","erosion","weirdness","depth"};
    for(int i=0;i<n;i++){
        cJSON*it=cJSON_GetArrayItem(arr,i);
        cJSON*name=cJSON_GetObjectItem(it,"biome");
        cJSON*par=cJSON_GetObjectItem(it,"parameters");
        if(!name||!par)continue;
        if(b->n>=b->cap){b->cap*=2;b->e=realloc(b->e,b->cap*sizeof(BiomeEntry));}
        BiomeEntry*e=&b->e[b->n++];
        strncpy(e->name,name->valuestring,sizeof(e->name)-1);
        for(int k=0;k<6;k++){
            cJSON*p=cJSON_GetObjectItem(par,keys[k]);
            if(cJSON_IsArray(p)){e->span[k][0]=cJSON_GetArrayItem(p,0)->valuedouble;e->span[k][1]=cJSON_GetArrayItem(p,1)->valuedouble;}
            else if(cJSON_IsNumber(p)){e->span[k][0]=e->span[k][1]=p->valuedouble;}
            else {e->span[k][0]=e->span[k][1]=0;}
        }
        cJSON*off=cJSON_GetObjectItem(par,"offset");
        e->offset=off?off->valuedouble:0;
    }
    cJSON_Delete(j);
    printf("[biome] loaded %d entries\n",b->n);
    return b;
}
void biome_free(BiomeSource*b){if(b){free(b->e);free(b);}}
int biome_at(BiomeSource*b,Worldgen*w,double x,double y,double z){
    double q[6];
    q[0]=w->r_temperature?df_eval(w,w->r_temperature,x,y,z):0;
    q[1]=w->r_vegetation?df_eval(w,w->r_vegetation,x,y,z):0;
    q[2]=w->r_continents?df_eval(w,w->r_continents,x,y,z):0;
    q[3]=w->r_erosion?df_eval(w,w->r_erosion,x,y,z):0;
    q[4]=w->r_ridges?df_eval(w,w->r_ridges,x,y,z):0;
    q[5]=w->r_depth?df_eval(w,w->r_depth,x,y,z):0;
    int best=-1;double bestf=1e30;
    for(int i=0;i<b->n;i++){
        BiomeEntry*e=&b->e[i];
        double fit=e->offset*e->offset;
        for(int k=0;k<6;k++){double d=span_dist(q[k],e->span[k][0],e->span[k][1]);fit+=d*d;}
        if(fit<bestf){bestf=fit;best=i;}
    }
    return best;
}