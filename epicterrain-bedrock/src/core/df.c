#include "df.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static double dmin(double a,double b){return a<b?a:b;}
static double dmax(double a,double b){return a>b?a:b;}
static double dclamp(double v,double lo,double hi){return v<lo?lo:(v>hi?hi:v);}
static double etn_clampedLerp(double p,double a,double b){ if(p<=0)return a; if(p>=1)return b; return a+p*(b-a); }

Worldgen *wg_new(void){
    Worldgen *w=(Worldgen*)calloc(1,sizeof(Worldgen));
    w->cap_noise=64; w->noises=(NamedNoise*)calloc(w->cap_noise,sizeof(NamedNoise));
    w->cap_df=256; w->dfs=(DFNode**)calloc(w->cap_df,sizeof(DFNode*));
    w->df_ids=(char**)calloc(w->cap_df,sizeof(char*));
    w->df_json=(cJSON**)calloc(w->cap_df,sizeof(cJSON*));
    w->sea_level=63; w->min_y=-64; w->height=384; w->size_horizontal=1; w->size_vertical=2;
    return w;
}
static void free_node(DFNode *n);
static void free_spline(Spline *s){
    if(!s)return;
    for(int i=0;i<s->npts;i++) if(!s->pts[i].is_const) free_spline(s->pts[i].sub);
    /* coordinate is a DFNode owned elsewhere or child; freed via node tree */
    free(s);
}
static void free_node(DFNode *n){
    if(!n)return;
    /* children a,b,sx,sy,sz,in_range,out_range may be shared refs; only free owned children.
       To avoid double-free of shared ref nodes, we free all nodes via the dfs array instead. */
    free(n);
}
void wg_free(Worldgen *w){
    if(!w)return;
    for(int i=0;i<w->ndf;i++){ free(w->df_ids[i]); if(w->df_json[i])cJSON_Delete(w->df_json[i]); }
    /* free child nodes: walk each root and free non-ref children. Simplify: leak children (process-lifetime). */
    for(int i=0;i<w->ndf;i++) free(w->dfs[i]);
    free(w->dfs); free(w->df_ids); free(w->df_json); free(w->noises); free(w);
}

int wg_find_noise(Worldgen *w,const char*name){
    for(int i=0;i<w->nnoise;i++) if(strcmp(w->noises[i].name,name)==0) return i;
    return -1;
}
int wg_add_noise(Worldgen *w,const char*name,cJSON*json,uint64_t forkLo,uint64_t forkHi){
    int idx=wg_find_noise(w,name);
    if(idx>=0) return idx;
    if(w->nnoise>=w->cap_noise){
        w->cap_noise*=2; w->noises=(NamedNoise*)realloc(w->noises,w->cap_noise*sizeof(NamedNoise));
        /* realloc moves structs; re-point internal octave pointers into each own oct[] */
        for(int i=0;i<w->nnoise;i++){
            w->noises[i].dpn.octA.octaves=w->noises[i].oct;
            w->noises[i].dpn.octB.octaves=w->noises[i].oct + w->noises[i].dpn.octA.octcnt;
        }
    }
    idx=w->nnoise++;
    cJSON *fo=cJSON_GetObjectItem(json,"firstOctave");
    cJSON *amp=cJSON_GetObjectItem(json,"amplitudes");
    int firstOctave=fo?fo->valueint:0;
    int len=cJSON_GetArraySize(amp);
    double amps[64]; if(len>64)len=64;
    for(int i=0;i<len;i++){ cJSON *it=cJSON_GetArrayItem(amp,i); amps[i]=it->valuedouble; }
    etn_named_noise_init(&w->noises[idx],forkLo,forkHi,name,firstOctave,amps,len);
    return idx;
}

DFNode *wg_find_df(Worldgen *w,const char*id){
    for(int i=0;i<w->ndf;i++) if(strcmp(w->df_ids[i],id)==0) return w->dfs[i];
    return NULL;
}
int wg_add_df(Worldgen *w,const char*id,cJSON*json){
    DFNode *ex=wg_find_df(w,id);
    if(ex){ /* replace pending json */ for(int i=0;i<w->ndf;i++) if(strcmp(w->df_ids[i],id)==0){ if(w->df_json[i])cJSON_Delete(w->df_json[i]); w->df_json[i]=json; return i; } }
    if(w->ndf>=w->cap_df){ int nc=w->cap_df*2; w->dfs=(DFNode**)realloc(w->dfs,nc*sizeof(DFNode*)); w->df_ids=(char**)realloc(w->df_ids,nc*sizeof(char*)); w->df_json=(cJSON**)realloc(w->df_json,nc*sizeof(cJSON*)); w->cap_df=nc; }
    int i=w->ndf++;
    w->dfs[i]=(DFNode*)calloc(1,sizeof(DFNode));
    w->dfs[i]->id=i;
    w->df_ids[i]=strdup(id);
    w->df_json[i]=json;
    return i;
}

static DFNode *new_node(void){ DFNode*n=(DFNode*)calloc(1,sizeof(DFNode)); return n; }
static DFNode *parse_child(Worldgen *w,cJSON *j);
static Spline *parse_spline(Worldgen *w,cJSON *sp);

static int type_is(const char*t,const char*suffix){
    /* t like "minecraft:add"; compare suffix after ':' */
    const char *colon=strchr(t,':');
    const char *base=colon?colon+1:t;
    return strcmp(base,suffix)==0;
}

static void parse_into(Worldgen *w,DFNode *n,cJSON *j){
    if(cJSON_IsNumber(j)){ n->type=DF_CONST; n->cval=j->valuedouble; return; }
    if(cJSON_IsString(j)){
        DFNode *r=wg_find_df(w,j->valuestring);
        if(r){ n->type=DF_WRAPPER; n->a=r; return; }
        fprintf(stderr,"[df] unresolved ref %s\n",j->valuestring);
        n->type=DF_CONST; n->cval=0; return;
    }
    cJSON *ty=cJSON_GetObjectItem(j,"type");
    const char *t=ty&&cJSON_IsString(ty)?ty->valuestring:"";
    cJSON *a1=cJSON_GetObjectItem(j,"argument1");
    cJSON *a2=cJSON_GetObjectItem(j,"argument2");
    cJSON *arg=cJSON_GetObjectItem(j,"argument");
    cJSON *inp=cJSON_GetObjectItem(j,"input");
    if(type_is(t,"add")){ n->type=DF_ADD; n->a=parse_child(w,a1); n->b=parse_child(w,a2); }
    else if(type_is(t,"mul")){ n->type=DF_MUL; n->a=parse_child(w,a1); n->b=parse_child(w,a2); }
    else if(type_is(t,"min")){ n->type=DF_MIN; n->a=parse_child(w,a1); n->b=parse_child(w,a2); }
    else if(type_is(t,"max")){ n->type=DF_MAX; n->a=parse_child(w,a1); n->b=parse_child(w,a2); }
    else if(type_is(t,"abs")){ n->type=DF_ABS; n->a=parse_child(w,arg); }
    else if(type_is(t,"square")){ n->type=DF_SQUARE; n->a=parse_child(w,arg); }
    else if(type_is(t,"cube")){ n->type=DF_CUBE; n->a=parse_child(w,arg); }
    else if(type_is(t,"half_negative")){ n->type=DF_HALFNEG; n->a=parse_child(w,arg); }
    else if(type_is(t,"quarter_negative")){ n->type=DF_QUARTERNEG; n->a=parse_child(w,arg); }
    else if(type_is(t,"squeeze")){ n->type=DF_SQUEEZE; n->a=parse_child(w,arg); }
    else if(type_is(t,"clamp")){ n->type=DF_CLAMP; n->a=parse_child(w,inp);
        n->cmin=cJSON_GetObjectItem(j,"min")->valuedouble; n->cmax=cJSON_GetObjectItem(j,"max")->valuedouble; }
    else if(type_is(t,"range_choice")){ n->type=DF_RANGE_CHOICE; n->a=parse_child(w,inp);
        n->min_inc=cJSON_GetObjectItem(j,"min_inclusive")->valuedouble;
        n->max_exc=cJSON_GetObjectItem(j,"max_exclusive")->valuedouble;
        n->in_range=parse_child(w,cJSON_GetObjectItem(j,"when_in_range"));
        n->out_range=parse_child(w,cJSON_GetObjectItem(j,"when_out_of_range")); }
    else if(type_is(t,"y_clamped_gradient")){ n->type=DF_YCLAMPED;
        n->from_y=cJSON_GetObjectItem(j,"from_y")->valuedouble; n->to_y=cJSON_GetObjectItem(j,"to_y")->valuedouble;
        n->from_val=cJSON_GetObjectItem(j,"from_value")->valuedouble; n->to_val=cJSON_GetObjectItem(j,"to_value")->valuedouble; }
    else if(type_is(t,"noise")){ n->type=DF_NOISE;
        n->noiseIdx=wg_find_noise(w,cJSON_GetObjectItem(j,"noise")->valuestring);
        n->xz_scale=cJSON_GetObjectItem(j,"xz_scale")->valuedouble; n->y_scale=cJSON_GetObjectItem(j,"y_scale")->valuedouble;
        if(n->noiseIdx<0)fprintf(stderr,"[df] missing noise %s\n",cJSON_GetObjectItem(j,"noise")->valuestring); }
    else if(type_is(t,"shifted_noise")){ n->type=DF_SHIFTED_NOISE;
        n->noiseIdx=wg_find_noise(w,cJSON_GetObjectItem(j,"noise")->valuestring);
        n->xz_scale=cJSON_GetObjectItem(j,"xz_scale")->valuedouble; n->y_scale=cJSON_GetObjectItem(j,"y_scale")->valuedouble;
        n->sx=parse_child(w,cJSON_GetObjectItem(j,"shift_x"));
        n->sy=parse_child(w,cJSON_GetObjectItem(j,"shift_y"));
        n->sz=parse_child(w,cJSON_GetObjectItem(j,"shift_z"));
        if(n->noiseIdx<0)fprintf(stderr,"[df] missing noise %s\n",cJSON_GetObjectItem(j,"noise")->valuestring); }
    else if(type_is(t,"spline")){ n->type=DF_SPLINE; n->spline=parse_spline(w,cJSON_GetObjectItem(j,"spline")); }
    else if(type_is(t,"interpolated")||type_is(t,"flat_cache")||type_is(t,"cache_once")||type_is(t,"cache_2d")||type_is(t,"cache")){
        n->type=DF_WRAPPER; n->a=parse_child(w,arg?arg:inp); }
    else if(type_is(t,"blend_density")){ n->type=DF_BLEND; n->a=parse_child(w,arg); }
    else if(type_is(t,"shift_a")){ n->type=DF_SHIFT_A; n->noiseIdx=(arg&&cJSON_IsString(arg))?wg_find_noise(w,arg->valuestring):-1;
        if(n->noiseIdx<0)fprintf(stderr,"[df] shift_a missing noise\n"); }
    else if(type_is(t,"shift_b")){ n->type=DF_SHIFT_B; n->noiseIdx=(arg&&cJSON_IsString(arg))?wg_find_noise(w,arg->valuestring):-1;
        if(n->noiseIdx<0)fprintf(stderr,"[df] shift_b missing noise\n"); }
    else if(type_is(t,"y")){ n->type=DF_Y; }
    else { fprintf(stderr,"[df] unknown type '%s'\n",t); n->type=DF_CONST; n->cval=0; }
}

static DFNode *parse_child(Worldgen *w,cJSON *j){
    if(!j){ DFNode*n=new_node(); n->type=DF_CONST; n->cval=0; return n; }
    if(cJSON_IsString(j)){
        DFNode *r=wg_find_df(w,j->valuestring);
        if(r) return r;
        fprintf(stderr,"[df] unresolved child ref %s\n",j->valuestring);
        DFNode*n=new_node(); n->type=DF_CONST; n->cval=0; return n;
    }
    DFNode *n=new_node(); parse_into(w,n,j); return n;
}

static Spline *parse_spline(Worldgen *w,cJSON *sp){
    Spline *s=(Spline*)calloc(1,sizeof(Spline));
    s->coordinate=parse_child(w,cJSON_GetObjectItem(sp,"coordinate"));
    cJSON *pts=cJSON_GetObjectItem(sp,"points");
    int n=cJSON_GetArraySize(pts); if(n>40)n=40;
    s->npts=n;
    for(int i=0;i<n;i++){
        cJSON *p=cJSON_GetArrayItem(pts,i);
        s->pts[i].location=cJSON_GetObjectItem(p,"location")->valuedouble;
        s->pts[i].derivative=cJSON_GetObjectItem(p,"derivative")->valuedouble;
        cJSON *val=cJSON_GetObjectItem(p,"value");
        if(cJSON_IsNumber(val)){ s->pts[i].is_const=1; s->pts[i].const_val=val->valuedouble; }
        else { s->pts[i].is_const=0; s->pts[i].sub=parse_spline(w,val); }
    }
    return s;
}

int wg_resolve(Worldgen *w){
    for(int i=0;i<w->ndf;i++){
        if(w->df_json[i]) parse_into(w,w->dfs[i],w->df_json[i]);
    }
    return 0;
}

static double eval_spline(Worldgen *w,Spline *s,double x,double y,double z);
static double point_val(Worldgen *w,SplinePoint *p,double x,double y,double z){
    if(p->is_const) return p->const_val;
    if(!p->sub) return 0;
    return eval_spline(w,p->sub,x,y,z);
}
static double eval_spline(Worldgen *w,Spline *s,double x,double y,double z){
    if(!s||s->npts<=0) return 0;
    double f=df_eval(w,s->coordinate,x,y,z);
    int n=s->npts, i;
    for(i=0;i<n;i++) if(s->pts[i].location>=f) break;
    if(i==0||i==n){
        if(i) i--;
        double v=point_val(w,&s->pts[i],x,y,z);
        return v + s->pts[i].derivative*(f-s->pts[i].location);
    }
    double g=s->pts[i-1].location, h=s->pts[i].location;
    double k=(f-g)/(h-g);
    double l=s->pts[i-1].derivative, m=s->pts[i].derivative;
    double nv=point_val(w,&s->pts[i-1],x,y,z);
    double ov=point_val(w,&s->pts[i],x,y,z);
    double p=l*(h-g)-(ov-nv);
    double q=-m*(h-g)+(ov-nv);
    double base=nv+k*(ov-nv);
    return base + k*(1.0-k)*(p+k*(q-p));
}

static double df_eval_inner(Worldgen *w,DFNode *n,double x,double y,double z);
double df_eval(Worldgen *w,DFNode *n,double x,double y,double z){
    if(!n) return 0;
    static _Thread_local int depth=0;
    if(++depth>4096){ --depth; return 0; }
    double r=df_eval_inner(w,n,x,y,z);
    --depth;
    return r;
}
static double df_eval_inner(Worldgen *w,DFNode *n,double x,double y,double z){
    switch(n->type){
    case DF_CONST: return n->cval;
    case DF_Y: return y;
    case DF_ADD: return df_eval(w,n->a,x,y,z)+df_eval(w,n->b,x,y,z);
    case DF_MUL: return df_eval(w,n->a,x,y,z)*df_eval(w,n->b,x,y,z);
    case DF_MIN: return dmin(df_eval(w,n->a,x,y,z),df_eval(w,n->b,x,y,z));
    case DF_MAX: return dmax(df_eval(w,n->a,x,y,z),df_eval(w,n->b,x,y,z));
    case DF_ABS: return fabs(df_eval(w,n->a,x,y,z));
    case DF_SQUARE:{double v=df_eval(w,n->a,x,y,z);return v*v;}
    case DF_CUBE:{double v=df_eval(w,n->a,x,y,z);return v*v*v;}
    case DF_HALFNEG:{double v=df_eval(w,n->a,x,y,z);return v<0?v*0.5:v;}
    case DF_QUARTERNEG:{double v=df_eval(w,n->a,x,y,z);return v<0?v*0.25:v;}
    case DF_SQUEEZE:{double v=dclamp(df_eval(w,n->a,x,y,z),-1,1);return v/2.0 - v*v*v/24.0;}
    case DF_CLAMP: return dclamp(df_eval(w,n->a,x,y,z),n->cmin,n->cmax);
    case DF_RANGE_CHOICE:{double iv=df_eval(w,n->a,x,y,z);
        return (iv>=n->min_inc&&iv<n->max_exc)?df_eval(w,n->in_range,x,y,z):df_eval(w,n->out_range,x,y,z);}
    case DF_YCLAMPED:{double p=(y-n->from_y)/(n->to_y-n->from_y);return etn_clampedLerp(p,n->from_val,n->to_val);}
    case DF_NOISE: if(n->noiseIdx<0)return 0; return sampleDoublePerlin(&w->noises[n->noiseIdx].dpn,x*n->xz_scale,y*n->y_scale,z*n->xz_scale);
    case DF_SHIFTED_NOISE:{
        if(n->noiseIdx<0)return 0;
        double dx=df_eval(w,n->sx,x,y,z),dy=df_eval(w,n->sy,x,y,z),dz=df_eval(w,n->sz,x,y,z);
        return sampleDoublePerlin(&w->noises[n->noiseIdx].dpn,(x+dx)*n->xz_scale,(y+dy)*n->y_scale,(z+dz)*n->xz_scale);}
    case DF_SHIFT_A: if(n->noiseIdx<0)return 0; return sampleDoublePerlin(&w->noises[n->noiseIdx].dpn,x*0.25,0.0,z*0.25);
    case DF_SHIFT_B: if(n->noiseIdx<0)return 0; return sampleDoublePerlin(&w->noises[n->noiseIdx].dpn,z*0.25,0.0,x*0.25);
    case DF_SPLINE: return n->spline?eval_spline(w,n->spline,x,y,z):0;
    case DF_WRAPPER: return df_eval(w,n->a,x,y,z);
    case DF_BLEND: return df_eval(w,n->a,x,y,z);
    }
    return 0;
}
double wg_eval_id(Worldgen *w,const char*id,double x,double y,double z){
    DFNode*n=wg_find_df(w,id); if(!n){fprintf(stderr,"[df] no such id %s\n",id);return 0;}
    return df_eval(w,n,x,y,z);
}