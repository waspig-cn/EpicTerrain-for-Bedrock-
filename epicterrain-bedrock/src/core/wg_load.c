#include "df.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static cJSON *load_json_file(const char *path){
    FILE *f=fopen(path,"rb"); if(!f){fprintf(stderr,"[load] cannot open %s\n",path);return NULL;}
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    char *buf=(char*)malloc(sz+1); fread(buf,1,sz,f); buf[sz]=0; fclose(f);
    cJSON *j=cJSON_Parse(buf); free(buf);
    if(!j)fprintf(stderr,"[load] bad json %s\n",path);
    return j;
}

/* manifest lines: TYPE\tid\tpath */
int wg_load_manifest(Worldgen *w,const char *manifest,uint64_t forkLo,uint64_t forkHi){
    FILE *f=fopen(manifest,"rb"); if(!f){fprintf(stderr,"[load] no manifest %s\n",manifest);return -1;}
    char line[1024]; int nn=0,nd=0;
    while(fgets(line,sizeof(line),f)){
        char *nl=strchr(line,'\n'); if(nl)*nl=0;
        char *cr=strchr(line,'\r'); if(cr)*cr=0;
        char *tab1=strchr(line,'\t'); if(!tab1)continue; *tab1=0;
        char *type=line; char *id=tab1+1; char *tab2=strchr(id,'\t'); if(!tab2)continue; *tab2=0;
        char *path=tab2+1;
        cJSON *j=load_json_file(path); if(!j)continue;
        if(strcmp(type,"NOISE")==0){ wg_add_noise(w,id,j,forkLo,forkHi); cJSON_Delete(j); nn++; }
        else if(strcmp(type,"DF")==0){ wg_add_df(w,id,j); nd++; }
        else cJSON_Delete(j);
    }
    fclose(f);
    printf("[load] %d noises, %d density functions\n",nn,nd);
    return 0;
}

int wg_load_noise_settings(Worldgen *w,const char *path){
    cJSON *j=load_json_file(path); if(!j)return -1;
    cJSON *sl=cJSON_GetObjectItem(j,"sea_level"); if(sl)w->sea_level=sl->valuedouble;
    cJSON *noise=cJSON_GetObjectItem(j,"noise");
    if(noise){
        cJSON *it;
        if((it=cJSON_GetObjectItem(noise,"min_y")))w->min_y=it->valueint;
        if((it=cJSON_GetObjectItem(noise,"height")))w->height=it->valueint;
        if((it=cJSON_GetObjectItem(noise,"size_horizontal")))w->size_horizontal=it->valueint;
        if((it=cJSON_GetObjectItem(noise,"size_vertical")))w->size_vertical=it->valueint;
    }
    cJSON *router=cJSON_GetObjectItem(j,"noise_router");
    if(router){
        #define SETR(field,key) do{ cJSON *r=cJSON_GetObjectItem(router,key); \
            if(r&&cJSON_IsString(r)) w->field=wg_find_df(w,r->valuestring); }while(0)
        SETR(r_temperature,"temperature"); SETR(r_vegetation,"vegetation");
        SETR(r_continents,"continents"); SETR(r_erosion,"erosion");
        SETR(r_depth,"depth"); SETR(r_ridges,"ridges");
        SETR(r_final,"final_density"); SETR(r_initial,"initial_density_without_jaggedness");
        SETR(r_barrier,"barrier"); SETR(r_floodedness,"fluid_level_floodedness");
        SETR(r_spread,"fluid_level_spread"); SETR(r_lava,"lava");
        #undef SETR
    }
    cJSON_Delete(j);
    printf("[load] noise_settings: sea=%.0f min_y=%d height=%d cell=%dx%d final=%s\n",
        w->sea_level,w->min_y,w->height,w->size_horizontal*4,w->size_vertical*4,
        w->r_final?"ok":"MISSING");
    return 0;
}