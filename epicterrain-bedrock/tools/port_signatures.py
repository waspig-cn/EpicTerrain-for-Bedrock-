import struct, sys, re

def load_pe(path):
    d=open(path,'rb').read()
    e=struct.unpack_from('<I',d,0x3C)[0]
    ns=struct.unpack_from('<H',d,e+6)[0]; osz=struct.unpack_from('<H',d,e+20)[0]; opt=e+24
    secs=[]
    for i in range(ns):
        o=opt+osz+i*40
        nm=d[o:o+8].rstrip(b'\0').decode(); vs,va,rs,rp=struct.unpack_from('<IIII',d,o+8)
        secs.append((nm,va,vs,rp,rs))
    return d,secs
def r2o(secs,r):
    for nm,va,vs,rp,rs in secs:
        if va<=r<va+max(vs,rs): return rp+(r-va)
    return None
def text_range(secs):
    for nm,va,vs,rp,rs in secs:
        if nm=='.text': return va,vs,rp,rs

def make_sig(code):
    # wildcard rel32 operands of E8/E9, 0F8x, and RIP-relative modrm disp32
    sig=bytearray(code); mask=bytearray([1]*len(code))  # 1=must match,0=wild
    i=0
    while i<len(code):
        b=code[i]
        if b in (0xE8,0xE9) and i+5<=len(code):
            for k in range(i+1,i+5): mask[k]=0
            i+=5; continue
        if b==0x0F and i+1<len(code) and 0x80<=code[i+1]<=0x8F and i+6<=len(code):
            for k in range(i+2,i+6): mask[k]=0
            i+=6; continue
        # modrm with mod=00 rm=101 (RIP-relative): the disp32 follows modrm (and maybe SIB)
        if (b&0xC7)==0x05 and i+1<len(code):
            # this byte is modrm; disp32 is next 4 bytes (no SIB for rm=101)
            for k in range(i+1,min(i+5,len(code))): mask[k]=0
            i+=5; continue
        i+=1
    return bytes(sig),bytes(mask)

def scan(text, sig, mask):
    pat=b''.join(re.escape(bytes([sig[k]])) if mask[k] else b'.' for k in range(len(sig)))
    rx=re.compile(pat, re.DOTALL)
    return [m.start() for m in rx.finditer(text)]

E606=sys.argv[1] if len(sys.argv)>1 else 'bedrock-server-matched.exe'
E666=sys.argv[2] if len(sys.argv)>2 else 'bedrock_server.exe'
d6,s6=load_pe(E606); d7,s7=load_pe(E666)
tva,tvs,trp,trs=text_range(s7)
text7=d7[trp:trp+trs]

syms=[
 (0x085C7E70,'loadChunk'),
 (0x0311E6B0,'setBlockSimple'),
 (0x03132800,'_setBiome'),
 (0x03135020,'recomputeHeightMap'),
 (0x0311D750,'getBlock'),
 (0x031323B0,'getBiome'),
 (0x0311EEC0,'setPreWorldGenHeightMap'),
 (0x085CA4A0,'structurePostProcessChunk'),
 (0x085CAE30,'decorationPostProcessChunk'),
 (0x085A2840,'decorateWorldGenLoadChunk'),
 (0x03AF0830,'lookupByName_BiomeRegistry'),
]
out=[]
for rva,name in syms:
    off=r2o(s6,rva)
    found=None
    for length in (48,64,96,32):
        code=d6[off:off+length]
        sig,mask=make_sig(code)
        hits=scan(text7,sig,mask)
        if len(hits)==1:
            found=tva+hits[0]; break
        if len(hits)>1 and length>=96:
            # try to disambiguate by extending
            pass
    if found is not None:
        out.append((found,name)); print('OK   0x%08X  %s'%(found,name))
    else:
        # report best effort: hits at len64
        code=d6[off:off+64]; sig,mask=make_sig(code); hits=scan(text7,sig,mask)
        print('FAIL %s  hits=%d'%(name,len(hits)))
        out.append((0,name))
open('symbols666.txt','w').write('\n'.join('0x%08X %s'%(r,n) for r,n in out))
print('wrote symbols666.txt')