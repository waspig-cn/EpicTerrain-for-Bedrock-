#include "md5.h"
#include <string.h>

typedef struct { uint32_t a,b,c,d; } MD5STATE;

static const uint32_t K[64] = {
0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391 };
static const uint8_t S[64] = {
7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21 };

static uint32_t rotl(uint32_t x, uint8_t n){ return (x<<n)|(x>>(32-n)); }

static void md5_block(MD5STATE *c, const uint8_t *p){
    uint32_t M[16];
    for(int i=0;i<16;i++) M[i]=(uint32_t)p[i*4]|((uint32_t)p[i*4+1]<<8)|((uint32_t)p[i*4+2]<<16)|((uint32_t)p[i*4+3]<<24);
    uint32_t A=c->a,B=c->b,C=c->c,D=c->d;
    for(int i=0;i<64;i++){
        uint32_t F; int g;
        if(i<16){ F=(B&C)|(~B&D); g=i; }
        else if(i<32){ F=(D&B)|(~D&C); g=(5*i+1)&15; }
        else if(i<48){ F=B^C^D; g=(3*i+5)&15; }
        else { F=C^(B|~D); g=(7*i)&15; }
        F=F+A+K[i]+M[g];
        A=D; D=C; C=B; B=B+rotl(F,S[i]);
    }
    c->a+=A; c->b+=B; c->c+=C; c->d+=D;
}

void etn_md5(const void *data, size_t len, uint8_t out[16]){
    MD5STATE c={0x67452301,0xefcdab89,0x98badcfe,0x10325476};
    const uint8_t *p=(const uint8_t*)data;
    size_t full=len&~(size_t)63;
    for(size_t i=0;i<full;i+=64) md5_block(&c,p+i);
    /* tail + padding into one or two blocks */
    uint8_t tail[128]; memset(tail,0,sizeof(tail));
    size_t rem=len-full;
    memcpy(tail,p+full,rem);
    tail[rem]=0x80;
    size_t blocks = (rem<56)?1:2;
    uint64_t bits=(uint64_t)len*8;
    size_t lenoff=blocks*64-8;
    for(int j=0;j<8;j++) tail[lenoff+j]=(uint8_t)(bits>>(8*j));
    for(size_t b=0;b<blocks;b++) md5_block(&c,tail+b*64);
    uint32_t v[4]={c.a,c.b,c.c,c.d};
    for(int i=0;i<4;i++){ out[i*4]=(uint8_t)v[i]; out[i*4+1]=(uint8_t)(v[i]>>8); out[i*4+2]=(uint8_t)(v[i]>>16); out[i*4+3]=(uint8_t)(v[i]>>24); }
}

void etn_md5_name_longs(const char *name, uint64_t *lo, uint64_t *hi){
    uint8_t d[16]; etn_md5(name,strlen(name),d);
    /* Java reads the MD5 digest as two BIG-endian longs (matches cubiomes/real MC). */
    uint64_t l=0,h=0;
    for(int i=0;i<8;i++){ l=(l<<8)|d[i]; h=(h<<8)|d[8+i]; }
    *lo=l; *hi=h;
}