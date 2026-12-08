#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "MinHook.h"
#include "df.h"
#include "biome.h"
#include "surface.h"
int wg_load_manifest(Worldgen*,const char*,uint64_t,uint64_t);
int wg_load_noise_settings(Worldgen*,const char*);

#define RVA_LOADCHUNK   0x085C8660
#define RVA_GETBLOCK    0x0311E960
#define RVA_SETBLOCK    0x0311F8C0
#define RVA_RECOMPUTE_HM 0x03136230
#define RVA_GETBIOME    0x031335C0
#define RVA_SETBIOME    0x03133A10
#define RVA_LOOKUPBIOME 0x03AF1A40

typedef void (*LoadChunk_t)(void*,void*,unsigned char);
static LoadChunk_t orig_lc=NULL;
typedef void* (*GetBlock_t)(void*,void*);
static GetBlock_t fn_getblock=NULL;
typedef void (*SetBlock_t)(void*,void*,void*);
static SetBlock_t fn_setblock=NULL;
typedef void (*RecomputeHM_t)(void*,unsigned char);
static RecomputeHM_t fn_recompute=NULL;
typedef void* (*GetBiome_t)(void*,void*);
static GetBiome_t fn_getbiome=NULL;
typedef void (*SetBiome_t)(void*,void*,void*,unsigned char);
static SetBiome_t fn_setbiome=NULL;

/* biome pointer cache: name -> Biome* */
#define MAXBIOME 256
static char g_biome_names[MAXBIOME][64];
static void* g_biome_ptrs[MAXBIOME];
static int g_nbiome=0;
static void* biome_lookup(const char* name){
    for(int i=0;i<g_nbiome;i++)if(strcmp(g_biome_names[i],name)==0)return g_biome_ptrs[i];
    return NULL;
}
/* registry-based biome lookup (complete coverage) */
typedef void* (*LookupBiome_t)(void*,void*);
static LookupBiome_t fn_lookup=NULL;
static void* g_registry=NULL;
typedef struct { char* ptr; char pad[8]; uint64_t size; uint64_t cap; } FakeStr;
static void* biome_lookup_reg(const char* name){
    void* cached=biome_lookup(name);
    if(cached)return cached;
    if(!g_registry||!fn_lookup)return NULL;
    FakeStr fs; fs.ptr=(char*)name; fs.size=strlen(name); fs.cap=31; memset(fs.pad,0,8);
    void* b=fn_lookup(g_registry,&fs);
    if(b && g_nbiome<MAXBIOME){strcpy(g_biome_names[g_nbiome],name);g_biome_ptrs[g_nbiome]=b;g_nbiome++;}
    return b;
}
/* scan Biome object for a std::string starting with "minecraft:" */
static int biome_name(void* biome,char* out,int max){
    if(!biome)return 0;
    for(int off=0;off<440;off+=8){
        void* p=(void*)((uintptr_t)biome+off);
        uint64_t cap=*(uint64_t*)((uintptr_t)p+24);
        uint64_t size=*(uint64_t*)((uintptr_t)p+16);
        if(size<10||size>60||cap>1000)continue;
        char* buf=(cap>15)?*(char**)p:(char*)p;
        if((uintptr_t)buf<0x10000||(uintptr_t)buf>0x7FFFFFFFFFFFULL)continue;
        MEMORY_BASIC_INFORMATION mbi;
        if(!VirtualQuery(buf,&mbi,sizeof(mbi))||mbi.State!=MEM_COMMIT)continue;
        if(memcmp(buf,"minecraft:",10)==0){
            if(size>(uint64_t)(max-1))size=max-1;
            memcpy(out,buf,size);out[size]=0;return (int)size;
        }
    }
    return 0;
}
static void biome_cache_add(void* b){
    char nm[64]; if(biome_name(b,nm,64)<=0)return;
    if(biome_lookup(nm))return;
    if(g_nbiome<MAXBIOME){strcpy(g_biome_names[g_nbiome],nm);g_biome_ptrs[g_nbiome]=b;g_nbiome++;}
}
static void harvest_biomes(void* lc){
    if(!fn_getbiome)return;
    int xs[]={0,8,15},ys[]={-40,0,64,100,200,319};
    for(int xi=0;xi<3;xi++)for(int zi=0;zi<3;zi++)for(int yi=0;yi<6;yi++){
        unsigned char cbp[4]={(unsigned char)xs[xi],(unsigned char)xs[zi],0,0};
        short yl=(short)(ys[yi]+64);cbp[2]=yl&0xFF;cbp[3]=(yl>>8)&0xFF;
        void* b=fn_getbiome(lc,cbp); biome_cache_add(b);
    }
}

static FILE* g_log=NULL;
static Worldgen* g_wg=NULL;
static BiomeSource* g_biome=NULL;
static SRNode* g_sr=NULL;
static volatile long g_n=0;
static uint64_t g_seed=123456789ULL;

/* block pointer cache */
static void* B_air=NULL,*B_water=NULL,*B_stone=NULL,*B_deepslate=NULL,*B_grass=NULL,*B_dirt=NULL,*B_sand=NULL,*B_bedrock=NULL;
static void* B_gravel=NULL,*B_snow=NULL,*B_terracotta=NULL,*B_redsand=NULL,*B_podzol=NULL,*B_mycelium=NULL,*B_ice=NULL,*B_sandstone=NULL,*B_lava=NULL;
static int g_cache_ready=0;

static int read_str(void* p,char* out,int max){
    uint64_t cap=*(uint64_t*)((uintptr_t)p+24);
    uint64_t size=*(uint64_t*)((uintptr_t)p+16);
    char* buf=(cap>15)?*(char**)p:(char*)p;
    if(size>(uint64_t)(max-1))size=max-1;
    memcpy(out,buf,size);out[size]=0;return (int)size;
}
static void* block_by_name(void* block,const char* want){
    uintptr_t bt=*(uintptr_t*)((uintptr_t)block+104);
    char name[64]; read_str((void*)(bt+8),name,64);
    if(strstr(name,want))return block;
    return NULL;
}
static void harvest(void* lc){
    int xs[]={0,8,15},ys[]={-64,-40,0,30,60,62,64,100,319};
    for(int xi=0;xi<3;xi++)for(int zi=0;zi<3;zi++)for(int yi=0;yi<9;yi++){
        unsigned char cbp[4]={(unsigned char)xs[xi],(unsigned char)xs[zi],0,0};
        short yl=(short)(ys[yi]+64);cbp[2]=yl&0xFF;cbp[3]=(yl>>8)&0xFF;
        void* b=fn_getblock(lc,cbp); if(!b)continue;
        void* m;
        if(!B_air&&(m=block_by_name(b,"tile.air")))B_air=m;
        if(!B_water&&(m=block_by_name(b,"tile.water")))B_water=m;
        if(!B_stone&&(m=block_by_name(b,"tile.stone")))B_stone=m;
        if(!B_deepslate&&(m=block_by_name(b,"tile.deepslate")))B_deepslate=m;
        if(!B_grass&&(m=block_by_name(b,"tile.grass")))B_grass=m;
        if(!B_dirt&&(m=block_by_name(b,"tile.dirt")))B_dirt=m;
        if(!B_sand&&(m=block_by_name(b,"tile.sand")))B_sand=m;
        if(!B_bedrock&&(m=block_by_name(b,"tile.bedrock")))B_bedrock=m;
        if(!B_gravel&&(m=block_by_name(b,"tile.gravel")))B_gravel=m;
        if(!B_snow&&(m=block_by_name(b,"tile.snow")))B_snow=m;
        if(!B_terracotta&&(m=block_by_name(b,"tile.terracotta")))B_terracotta=m;
        if(!B_redsand&&(m=block_by_name(b,"tile.red_sand")))B_redsand=m;
        if(!B_podzol&&(m=block_by_name(b,"tile.podzol")))B_podzol=m;
        if(!B_mycelium&&(m=block_by_name(b,"tile.mycelium")))B_mycelium=m;
        if(!B_ice&&(m=block_by_name(b,"tile.ice")))B_ice=m;
        if(!B_sandstone&&(m=block_by_name(b,"tile.sandstone")))B_sandstone=m;
        if(!B_lava&&(m=block_by_name(b,"tile.lava")))B_lava=m;
    }
    if(B_air&&B_stone&&B_deepslate){g_cache_ready=1;
        fprintf(g_log,"cache: air=%p water=%p stone=%p deepslate=%p grass=%p dirt=%p sand=%p\n",B_air,B_water,B_stone,B_deepslate,B_grass,B_dirt,B_sand);fflush(g_log);}
}

static void setblk(void* lc,int x,int y,int z,void* block){
    unsigned char cbp[4]={(unsigned char)x,(unsigned char)z,0,0};
    short yl=(short)(y+64);cbp[2]=yl&0xFF;cbp[3]=(yl>>8)&0xFF;
    fn_setblock(lc,cbp,block);
}

/* generate one chunk with EpicTerrain density, coarse grid + trilinear interp */
/* choose surface block by EpicTerrain biome name (never returns NULL) */
static void* surface_block(const char* biome,int y,int sea){
    void* fallback=B_grass?B_grass:B_stone;
    if(!biome)return fallback;
    if(strstr(biome,"ocean")||strstr(biome,"beach")){
        if(strstr(biome,"stony"))return B_gravel?B_gravel:(B_stone?B_stone:fallback);
        return B_sand?B_sand:(B_gravel?B_gravel:fallback);
    }
    if(strstr(biome,"river"))return B_sand?B_sand:(B_gravel?B_gravel:fallback);
    if(strstr(biome,"desert"))return B_sand?B_sand:fallback;
    if(strstr(biome,"badlands")||strstr(biome,"mesa"))return B_terracotta?B_terracotta:(B_redsand?B_redsand:fallback);
    if(strstr(biome,"mushroom"))return B_mycelium?B_mycelium:fallback;
    if(strstr(biome,"peaks")||strstr(biome,"windswept")||strstr(biome,"stony")||strstr(biome,"mountain")){
        if(y>110)return B_stone?B_stone:fallback;
        return fallback;
    }
    if(strstr(biome,"frozen")||strstr(biome,"snowy")||strstr(biome,"ice"))return B_snow?B_snow:fallback;
    if(strstr(biome,"taiga"))return B_podzol?B_podzol:fallback;
    return fallback;
}

/* map minecraft: block name (from surface_rule) to harvested Block pointer */
static void* map_block(const char* name){
    if(!name)return NULL;
    const char* s=strchr(name,':'); s=s?s+1:name;
    if(!strcmp(s,"grass_block"))return B_grass;
    if(!strcmp(s,"dirt")||!strcmp(s,"coarse_dirt"))return B_dirt;
    if(!strcmp(s,"sand"))return B_sand;
    if(!strcmp(s,"red_sand"))return B_redsand;
    if(!strcmp(s,"stone"))return B_stone;
    if(!strcmp(s,"deepslate"))return B_deepslate;
    if(!strcmp(s,"gravel"))return B_gravel;
    if(!strcmp(s,"snow_block"))return B_snow;
    if(!strcmp(s,"podzol"))return B_podzol;
    if(!strcmp(s,"mycelium"))return B_mycelium;
    if(!strcmp(s,"ice")||!strcmp(s,"packed_ice")||!strcmp(s,"blue_ice"))return B_ice;
    if(!strcmp(s,"sandstone"))return B_sandstone;
    if(!strcmp(s,"bedrock"))return B_bedrock;
    if(!strcmp(s,"water"))return B_water;
    if(!strcmp(s,"air")||!strcmp(s,"cave_air"))return B_air;
    if(!strcmp(s,"lava"))return B_lava;
    if(strstr(s,"terracotta"))return B_terracotta;
    if(strstr(s,"sandstone"))return B_sandstone;
    return B_stone;
}

static void gen_chunk(void* lc,int cx,int cz){
    const int CW=4, CH=8;
    const int NX=5, NZ=5, NY=49;
    float grid[5][5][49];
    double bx=cx*16.0, bz=cz*16.0;
    for(int i=0;i<NX;i++)for(int k=0;k<NZ;k++)for(int j=0;j<NY;j++){
        grid[i][k][j]=(float)df_eval(g_wg,g_wg->r_final,bx+i*CW,-64.0+j*CH,bz+k*CW);
    }
    int sea=63;
    int pred[16][16];
    int river[16][16];
    for(int a=0;a<16;a++)for(int b=0;b<16;b++)river[a][b]=0;
    for(int x=0;x<16;x++){
        int i=x/CW; double fx=(x-i*CW)/(double)CW; if(i>=NX-1){i=NX-2;fx=1.0;}
        double X=bx+x;
        for(int z=0;z<16;z++){
            int k=z/CW; double fz=(z-k*CW)/(double)CW; if(k>=NZ-1){k=NZ-2;fz=1.0;}
            double Z=bz+z;
            const char* bname=NULL;
            int topSolid=-65;
            for(int y=-64;y<320;y++){
                int j=(y+64)/CH; double fy=((y+64)-j*CH)/(double)CH; if(j>=NY-1){j=NY-2;fy=1.0;}
                float c000=grid[i][k][j],c100=grid[i+1][k][j],c010=grid[i][k+1][j],c110=grid[i+1][k+1][j];
                float c001=grid[i][k][j+1],c101=grid[i+1][k][j+1],c011=grid[i][k+1][j+1],c111=grid[i+1][k+1][j+1];
                float a=c000+(c100-c000)*fx, b=c010+(c110-c010)*fx;
                float c=c001+(c101-c001)*fx, d=c011+(c111-c011)*fx;
                float e=a+(b-a)*fz, f=c+(d-c)*fz;
                float dens=e+(f-e)*fy;
                void* blk;
                if(y<=-60){ blk=B_bedrock?B_bedrock:B_deepslate; }
                else if(dens>0){ blk=(y<0)?B_deepslate:B_stone; topSolid=y; }
                else {
                    /* aquifer: deep lava, water below sea, air above */
                    if(y<=-54)blk=B_lava?B_lava:(B_water?B_water:B_air);
                    else if(y<=sea)blk=B_water?B_water:B_air;
                    else blk=B_air;
                }
                setblk(lc,x,y,z,blk);
            }
            pred[x][z]=topSolid;
            /* detect clipped mountain top: at build cap 319 and density still solid above (y=320) */
            int clipped=0;
            if(topSolid>=319){
                float t000=grid[i][k][48],t100=grid[i+1][k][48],t010=grid[i][k+1][48],t110=grid[i+1][k+1][48];
                float ta=t000+(t100-t000)*fx, tb=t010+(t110-t010)*fx;
                float densAbove=ta+(tb-ta)*fz;
                clipped=(densAbove>0);
            }
            if(topSolid>sea && !clipped){
                const char* bn=NULL;
                if(g_biome){int bi=biome_at(g_biome,g_wg,X,(double)topSolid,Z);if(bi>=0)bn=g_biome->e[bi].name;}
                if(g_sr){
                    /* apply full surface_rule tree to surface layers */
                    for(int d=0;d<=6 && topSolid-d>sea;d++){
                        int y=topSolid-d;
                        SRCtx ctx; ctx.y=y; ctx.biome=bn; ctx.surface_depth=d; ctx.topSolid=topSolid;
                        ctx.w=g_wg; ctx.x=X; ctx.z=Z;
                        const char* rn=sr_eval(g_sr,&ctx);
                        void* bp=rn?map_block(rn):NULL;
                        if(!bp)bp=(d==0)?surface_block(bn,y,sea):(B_dirt?B_dirt:B_stone);
                        if(bp)setblk(lc,x,y,z,bp);
                    }
                } else {
                    void* top=surface_block(bn,topSolid,sea);
                    if(top)setblk(lc,x,topSolid,z,top);
                    void* sub=B_dirt?B_dirt:B_stone;
                    for(int d=1;d<=3 && topSolid-d>sea;d++)setblk(lc,x,topSolid-d,z,sub);
                }
            }
            /* assign EpicTerrain biome ID for the column */
            if(fn_setbiome && g_biome){
                int sy=topSolid>sea?topSolid:64;
                int bi=biome_at(g_biome,g_wg,X,(double)sy,Z);
                if(bi>=0){
                    const char* bnm=g_biome->e[bi].name;
                    if(strstr(bnm,"river"))river[x][z]=1;
                    void* bp=biome_lookup_reg(bnm);
                    if(bp){
                        unsigned char cbp[4]={(unsigned char)x,(unsigned char)z,0,0};
                        fn_setbiome(lc,bp,cbp,1);
                        {static volatile long ba=0; long k=InterlockedIncrement(&ba); if(k<=8){fprintf(g_log,"biome assigned #%ld chunk(%d,%d) (%d,%d)=%s\n",k,cx,cz,x,z,g_biome->e[bi].name);fflush(g_log);}}
                    }
                }
            }
        }
    }
    /* second pass: fill river channels with a FLAT water level (bank = highest nearby river bed) */
    if(g_biome && B_water){
        for(int x=0;x<16;x++)for(int z=0;z<16;z++){
            if(!river[x][z])continue;
            int top=pred[x][z]; if(top<=-64)continue;
            int bank=top;
            for(int dx=-8;dx<=8;dx++)for(int dz=-8;dz<=8;dz++){
                int nx=x+dx,nz=z+dz;
                if(nx<0||nx>15||nz<0||nz>15)continue;
                if(river[nx][nz] && pred[nx][nz]>bank)bank=pred[nx][nz];
            }
            int wl=bank-1; if(wl<sea)wl=sea; if(wl>318)wl=318;
            if(wl<=top)continue;
            double X=bx+x,Z=bz+z;
            int bi=biome_at(g_biome,g_wg,X,(double)(top>sea?top:64),Z);
            int frozen=(bi>=0 && strstr(g_biome->e[bi].name,"frozen"));
            for(int y=top+1;y<=wl;y++)setblk(lc,x,y,z,B_water);
            if(frozen && B_ice)setblk(lc,x,wl,z,B_ice);
        }
    }
    if(fn_recompute)fn_recompute(lc,0);
    /* readback actual surface heights for target region -> verify world content */
    if(cx>=744&&cx<=756&&cz>=244&&cz<=256){
        char fn[128]; snprintf(fn,sizeof(fn),"wm_%d_%d.raw",cx,cz);
        FILE* hf=fopen(fn,"wb");
        if(hf){
            for(int z=0;z<16;z++)for(int x=0;x<16;x++){
                short surf=-64;
                for(int y=319;y>=-64;y--){
                    unsigned char cbp[4]={(unsigned char)x,(unsigned char)z,0,0};
                    short yl=(short)(y+64);cbp[2]=yl&0xFF;cbp[3]=(yl>>8)&0xFF;
                    void* b=fn_getblock(lc,cbp);
                    if(!b)continue;
                    uintptr_t bt=*(uintptr_t*)((uintptr_t)b+104);
                    char nm[64]; read_str((void*)(bt+8),nm,64);
                    if(strstr(nm,"air")||strstr(nm,"water"))continue;
                    surf=(short)y;break;
                }
                fwrite(&surf,sizeof(short),1,hf);
                if(cx==750&&cz==250&&x==8&&z==8){
                    unsigned char sb[4]={8,8,0,0}; short sl=(short)(surf+64);sb[2]=sl&0xFF;sb[3]=(sl>>8)&0xFF;
                    void* sbk=fn_getblock(lc,sb); char snm[64]="?";
                    if(sbk){uintptr_t bt=*(uintptr_t*)((uintptr_t)sbk+104);read_str((void*)(bt+8),snm,64);}
                    fprintf(g_log,"surface y=%d block=%s\n",surf,snm);
                    int probe[]={100,60,30,0,-30,-55,-60};
                    for(int pi=0;pi<7;pi++){
                        int y=probe[pi]; unsigned char cb[4]={8,8,0,0}; short yl=(short)(y+64);cb[2]=yl&0xFF;cb[3]=(yl>>8)&0xFF;
                        void* b=fn_getblock(lc,cb); char nm[64]="?";
                        if(b){uintptr_t bt=*(uintptr_t*)((uintptr_t)b+104);read_str((void*)(bt+8),nm,64);}
                        fprintf(g_log,"cave y=%d %s\n",y,nm);
                    }
                    fflush(g_log);
                }
            }
            fclose(hf);
        }
    }
}

static void hkLoadChunk(void* self,void* lc,unsigned char force){
    orig_lc(self,lc,force);
    long n=InterlockedIncrement(&g_n);
    if(!g_registry){
        void* lvl=*(void**)((uintptr_t)lc+80);
        if(lvl){void** vt=*(void***)lvl; if(vt){typedef void* (*GR_t)(void*); GR_t gr=(GR_t)vt[85]; g_registry=gr(lvl);}}
    }
    if(!g_cache_ready || !B_grass || !B_sand || !B_water || !B_dirt){ harvest(lc); }
    if(g_nbiome<150){ harvest_biomes(lc); }
    if(g_cache_ready && g_wg && g_wg->r_final){
        int cx=*(int*)((uintptr_t)lc+120), cz=*(int*)((uintptr_t)lc+124);
        gen_chunk(lc,cx,cz);
        if(n<=20||(n%200)==0){fprintf(g_log,"gen #%ld chunk(%d,%d) biomes=%d\n",n,cx,cz,g_nbiome);fflush(g_log);}
    }
}

static uint64_t read_world_seed(void){
    char level[128]="Bedrock level";
    FILE* f=fopen("server.properties","r");
    if(f){char line[512];while(fgets(line,sizeof(line),f)){if(strncmp(line,"level-name=",11)==0){strncpy(level,line+11,127);level[strcspn(level,"\r\n")]=0;break;}}fclose(f);}
    char path[512];snprintf(path,sizeof(path),"worlds/%s/level.dat",level);
    f=fopen(path,"rb");
    if(!f){fprintf(g_log,"seed: no %s, fallback\n",path);return 123456789ULL;}
    fseek(f,0,SEEK_END);long sz=ftell(f);fseek(f,0,SEEK_SET);
    unsigned char* buf=(unsigned char*)malloc(sz);fread(buf,1,sz,f);fclose(f);
    uint64_t seed=123456789ULL;const char* name="RandomSeed";
    for(long i=0;i+21<sz;i++){
        if(buf[i]==4&&buf[i+1]==10&&buf[i+2]==0&&memcmp(buf+i+3,name,10)==0){
            memcpy(&seed,buf+i+13,8);break;
        }
    }
    free(buf);
    fprintf(g_log,"seed: level=%s seed=%llu\n",level,(unsigned long long)seed);
    return seed;
}

static DWORD WINAPI init(LPVOID p){
    g_log=fopen("etn_gen.log","w");
    uintptr_t base=(uintptr_t)GetModuleHandle(NULL);
    fn_getblock=(GetBlock_t)(base+RVA_GETBLOCK);
    fn_setblock=(SetBlock_t)(base+RVA_SETBLOCK);
    fn_recompute=(RecomputeHM_t)(base+RVA_RECOMPUTE_HM);
    fn_getbiome=(GetBiome_t)(base+RVA_GETBIOME);
    fn_setbiome=(SetBiome_t)(base+RVA_SETBIOME);
    fn_lookup=(LookupBiome_t)(base+RVA_LOOKUPBIOME);
    fprintf(g_log,"init base=0x%llX\n",(unsigned long long)base);
    g_seed=read_world_seed();
    /* data paths: read from etn_config.txt (key=path) in server CWD, else defaults */
    char manifest[512]="etn_data/manifest.txt";
    char noise_settings[512]="etn_data/noise_settings.json";
    char dimension[512]="etn_data/dimension.json";
    {FILE* cf=fopen("etn_config.txt","r");
     if(cf){char line[1024];
        while(fgets(line,sizeof(line),cf)){
            line[strcspn(line,"\r\n")]=0;
            char* eq=strchr(line,'='); if(!eq)continue; *eq=0;
            char* key=line; char* val=eq+1;
            if(!strcmp(key,"manifest"))strncpy(manifest,val,511);
            else if(!strcmp(key,"noise_settings"))strncpy(noise_settings,val,511);
            else if(!strcmp(key,"dimension"))strncpy(dimension,val,511);
        }
        fclose(cf);
     }}
    /* load core engine */
    g_wg=wg_new();
    uint64_t lo,hi; etn_world_fork(g_seed,&lo,&hi);
    wg_load_manifest(g_wg,manifest,lo,hi);
    wg_load_noise_settings(g_wg,noise_settings);
    wg_resolve(g_wg);
    g_biome=biome_load(dimension);
    g_sr=sr_load_w(noise_settings,g_wg);
    fprintf(g_log,"core loaded final=%p biome=%p sr=%p\n",g_wg->r_final,g_biome,g_sr);fflush(g_log);
    MH_Initialize();
    MH_CreateHook((void*)(base+RVA_LOADCHUNK),(void*)hkLoadChunk,(void**)&orig_lc);
    MH_EnableHook((void*)(base+RVA_LOADCHUNK));
    fprintf(g_log,"hook installed\n");fflush(g_log);
    return 0;
}
BOOL WINAPI DllMain(HMODULE h,DWORD r,LPVOID x){
    if(r==DLL_PROCESS_ATTACH){DisableThreadLibraryCalls(h);CreateThread(NULL,0,init,NULL,0,NULL);}
    return TRUE;
}