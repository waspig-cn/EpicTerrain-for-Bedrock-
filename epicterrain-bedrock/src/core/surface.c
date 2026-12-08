#include "surface.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

enum { SR_SEQ, SR_COND, SR_BLOCK, SR_BIOME, SR_NOISE, SR_STONEDEPTH, SR_WATER, SR_YABOVE,
       SR_NOT, SR_STEEP, SR_HOLE, SR_BANDLANDS, SR_VGRAD, SR_ABOVEPRELIM, SR_TEMP, SR_UNKNOWN };

struct SRNode {
    int type;
    SRNode** ch; int nch;
    SRNode *a,*b;
    char block[64];
    char biomes[8][64]; int nbiome;
    int noiseIdx; double nmin,nmax;
    int offset, surface_type, add_surface_depth, secondary_depth_range, add_stone_depth;
    double surface_depth_multiplier;
    int anchor;
    int vg_true_below, vg_false_above;
};

static int type_of(const char* t){
    const char* c=strchr(t,':'); const char* s=c?c+1:t;
    if(!strcmp(s,"sequence"))return SR_SEQ;
    if(!strcmp(s,"condition"))return SR_COND;
    if(!strcmp(s,"block"))return SR_BLOCK;
    if(!strcmp(s,"biome"))return SR_BIOME;
    if(!strcmp(s,"noise_threshold"))return SR_NOISE;
    if(!strcmp(s,"stone_depth"))return SR_STONEDEPTH;
    if(!strcmp(s,"water"))return SR_WATER;
    if(!strcmp(s,"y_above"))return SR_YABOVE;
    if(!strcmp(s,"not"))return SR_NOT;
    if(!strcmp(s,"steep"))return SR_STEEP;
    if(!strcmp(s,"hole"))return SR_HOLE;
    if(!strcmp(s,"bandlands"))return SR_BANDLANDS;
    if(!strcmp(s,"vertical_gradient"))return SR_VGRAD;
    if(!strcmp(s,"above_preliminary_surface"))return SR_ABOVEPRELIM;
    if(!strcmp(s,"temperature"))return SR_TEMP;
    return SR_UNKNOWN;
}
static SRNode* newnode(void){return (SRNode*)calloc(1,sizeof(SRNode));}
static SRNode* parse(cJSON* j, Worldgen* w);

static int anchor_y(cJSON* a){
    if(!a)return 0;
    cJSON* abs=cJSON_GetObjectItem(a,"absolute"); if(abs)return abs->valueint;
    cJSON* ab=cJSON_GetObjectItem(a,"above_bottom"); if(ab)return -64+ab->valueint;
    cJSON* bt=cJSON_GetObjectItem(a,"below_top"); if(bt)return 320-bt->valueint;
    return 0;
}
static SRNode* parse(cJSON* j, Worldgen* w){
    if(!j||!cJSON_IsObject(j))return NULL;
    cJSON* ty=cJSON_GetObjectItem(j,"type");
    if(!ty)return NULL;
    SRNode* n=newnode();
    n->type=type_of(ty->valuestring);
    switch(n->type){
    case SR_SEQ:{
        cJSON* seq=cJSON_GetObjectItem(j,"sequence");
        int cnt=cJSON_GetArraySize(seq);
        n->ch=calloc(cnt,sizeof(SRNode*)); n->nch=cnt;
        for(int i=0;i<cnt;i++)n->ch[i]=parse(cJSON_GetArrayItem(seq,i),w);
        break;}
    case SR_COND:
        n->a=parse(cJSON_GetObjectItem(j,"if_true"),w);
        n->b=parse(cJSON_GetObjectItem(j,"then_run"),w);
        break;
    case SR_BLOCK:{
        cJSON* rs=cJSON_GetObjectItem(j,"result_state");
        cJSON* nm=rs?cJSON_GetObjectItem(rs,"Name"):NULL;
        if(nm)strncpy(n->block,nm->valuestring,63);
        break;}
    case SR_BIOME:{
        cJSON* bl=cJSON_GetObjectItem(j,"biome_is");
        int cnt=cJSON_GetArraySize(bl); if(cnt>8)cnt=8;
        n->nbiome=cnt;
        for(int i=0;i<cnt;i++)strncpy(n->biomes[i],cJSON_GetArrayItem(bl,i)->valuestring,63);
        break;}
    case SR_NOISE:{
        cJSON* ns=cJSON_GetObjectItem(j,"noise");
        n->noiseIdx=ns?wg_find_noise(w,ns->valuestring):-1;
        n->nmin=cJSON_GetObjectItem(j,"min_threshold")->valuedouble;
        n->nmax=cJSON_GetObjectItem(j,"max_threshold")->valuedouble;
        break;}
    case SR_STONEDEPTH:
        n->offset=cJSON_GetObjectItem(j,"offset")->valueint;
        {cJSON* st=cJSON_GetObjectItem(j,"surface_type"); n->surface_type=(st&&!strcmp(st->valuestring,"ceiling"))?1:0;}
        {cJSON* a=cJSON_GetObjectItem(j,"add_surface_depth"); n->add_surface_depth=a?a->valueint:0;}
        {cJSON* s=cJSON_GetObjectItem(j,"secondary_depth_range"); n->secondary_depth_range=s?s->valueint:0;}
        break;
    case SR_WATER:
        {cJSON* o=cJSON_GetObjectItem(j,"offset"); n->offset=o?o->valueint:0;}
        {cJSON* m=cJSON_GetObjectItem(j,"surface_depth_multiplier"); n->surface_depth_multiplier=m?m->valuedouble:0;}
        {cJSON* a=cJSON_GetObjectItem(j,"add_stone_depth"); n->add_stone_depth=a?a->valueint:0;}
        break;
    case SR_YABOVE:
        n->anchor=anchor_y(cJSON_GetObjectItem(j,"anchor"));
        {cJSON* m=cJSON_GetObjectItem(j,"surface_depth_multiplier"); n->surface_depth_multiplier=m?m->valuedouble:0;}
        {cJSON* a=cJSON_GetObjectItem(j,"add_stone_depth"); n->add_stone_depth=a?a->valueint:0;}
        break;
    case SR_NOT:
        n->a=parse(cJSON_GetObjectItem(j,"invert"),w);
        break;
    case SR_VGRAD:{
        cJSON* tb=cJSON_GetObjectItem(j,"true_at_and_below");
        cJSON* fa=cJSON_GetObjectItem(j,"false_at_and_above");
        n->vg_true_below=anchor_y(tb); n->vg_false_above=anchor_y(fa);
        break;}
    default: break;
    }
    return n;
}

SRNode* sr_load_w(const char* path, Worldgen* w){
    FILE* f=fopen(path,"rb"); if(!f)return NULL;
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    char* buf=malloc(sz+1); fread(buf,1,sz,f); buf[sz]=0; fclose(f);
    cJSON* j=cJSON_Parse(buf); free(buf);
    if(!j)return NULL;
    cJSON* sr=cJSON_GetObjectItem(j,"surface_rule");
    SRNode* n=parse(sr,w);
    cJSON_Delete(j);
    return n;
}
void sr_free(SRNode* n){
    if(!n)return;
    for(int i=0;i<n->nch;i++)sr_free(n->ch[i]);
    free(n->ch); sr_free(n->a); sr_free(n->b); free(n);
}
static int cond_true(SRNode* n, SRCtx* c);
static const char* eval(SRNode* n, SRCtx* c){
    if(!n)return NULL;
    switch(n->type){
    case SR_SEQ:
        for(int i=0;i<n->nch;i++){const char* r=eval(n->ch[i],c); if(r)return r;}
        return NULL;
    case SR_COND:
        if(cond_true(n->a,c))return eval(n->b,c);
        return NULL;
    case SR_BLOCK:
        return n->block[0]?n->block:NULL;
    default:
        return NULL;
    }
}
static int cond_true(SRNode* n, SRCtx* c){
    if(!n)return 0;
    switch(n->type){
    case SR_BIOME:
        if(!c->biome)return 0;
        for(int i=0;i<n->nbiome;i++)if(!strcmp(n->biomes[i],c->biome))return 1;
        return 0;
    case SR_NOISE:{
        if(n->noiseIdx<0)return 0;
        double v=sampleDoublePerlin(&c->w->noises[n->noiseIdx].dpn,c->x,c->y,c->z);
        return v>=n->nmin&&v<=n->nmax;}
    case SR_STONEDEPTH:{
        int d=c->surface_depth;
        if(n->surface_type==1)return d<=n->offset; /* ceiling approx */
        if(n->add_surface_depth)return d>=n->offset&&d<=n->offset+n->secondary_depth_range;
        return d>=n->offset;}
    case SR_WATER:{
        /* water(offset) true when surface is ABOVE water level (dry land).
           water level ~ sea(63); dry land Y+offset > 63 -> grass rules pass. */
        double h=c->y + n->offset + (n->add_stone_depth?c->surface_depth:0) + n->surface_depth_multiplier*c->surface_depth;
        return 63.0 < h;}
    case SR_YABOVE:{
        double anchor=n->anchor + (n->add_stone_depth? n->surface_depth_multiplier*c->surface_depth:0);
        return c->y>anchor;}
    case SR_NOT:
        return !cond_true(n->a,c);
    case SR_STEEP: return 0;
    case SR_HOLE: return 0;
    case SR_BANDLANDS: return 0;
    case SR_ABOVEPRELIM: return 1;
    case SR_TEMP: return 1;
    case SR_VGRAD: return c->y<=n->vg_true_below;
    case SR_SEQ:
        for(int i=0;i<n->nch;i++)if(cond_true(n->ch[i],c))return 1;
        return 0;
    case SR_COND:
        return cond_true(n->a,c)&&cond_true(n->b,c);
    default: return 0;
    }
}
const char* sr_eval(SRNode* n, SRCtx* c){ return eval(n,c); }