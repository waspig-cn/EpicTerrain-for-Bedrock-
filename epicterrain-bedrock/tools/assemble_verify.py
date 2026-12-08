import struct, os, glob, subprocess, sys
from PIL import Image
TB=sys.argv[1] if len(sys.argv)>1 else '.'
# read world seed from level.dat
def world_seed():
    props=os.path.join(TB,'server.properties'); level='Bedrock level'
    for ln in open(props,encoding='utf8',errors='replace'):
        if ln.startswith('level-name='): level=ln.strip().split('=',1)[1]; break
    p=os.path.join(TB,'worlds',level,'level.dat'); d=open(p,'rb').read()
    i=d.find(b'RandomSeed')
    if i>=0: return struct.unpack('<q',d[i+10:i+18])[0]
    return 123456789
SEED=world_seed()
print('world seed:',SEED)
CX0,CX1,CZ0,CZ1=744,756,244,256
W=(CX1-CX0+1)*16; H=(CZ1-CZ0+1)*16
world=[[ -64]*W for _ in range(H)]
have=0
for cx in range(CX0,CX1+1):
    for cz in range(CZ0,CZ1+1):
        p=os.path.join(TB,f'wm_{cx}_{cz}.raw')
        if not os.path.exists(p):continue
        d=open(p,'rb').read(); vals=struct.unpack('<256h',d); have+=1
        for z in range(16):
            for x in range(16):
                gx=(cx-CX0)*16+x; gz=(cz-CZ0)*16+z
                world[gz][gx]=vals[z*16+x]
print('chunks assembled:',have,'grid',W,'x',H)
# offline reference: same block region via test_heightmap (cell offsets)
core=sys.argv[2] if len(sys.argv)>2 else '.'
x0=CX0*16//4; z0=CZ0*16//4; N=W//4
subprocess.run([os.path.join(core,'test_heightmap.exe'),str(SEED),str(N),str(x0),str(z0)],cwd=core,capture_output=True)
raw=os.path.join(core,f'heightmap_{SEED}_{N}.raw')
off=struct.unpack('<%dh'%(N*N),open(raw,'rb').read())
# compare world (block surf) vs offline (cell zero-cross) at cell centers
diffs=[]; pairs=[]
for j in range(N):
    for i in range(N):
        wx=i*4+2; wz=j*4+2  # sample block near cell center
        wv=world[wz][wx]; ov=off[j*N+i]
        diffs.append(abs(wv-ov)); pairs.append((wv,ov))
import statistics
print('mean abs diff (world vs offline): %.2f blocks'%statistics.mean(diffs))
print('median abs diff: %.2f'%statistics.median(diffs))
print('world height range: %d..%d'%(min(min(r) for r in world),max(max(r) for r in world)))
print('offline height range: %d..%d'%(min(off),max(off)))
# render world heightmap
def color(y):
    if y<23:return (10,30,80)
    if y<51:return (20,60,140)
    if y<63:return (40,100,190)
    if y<65:return (210,200,150)
    if y<90:return (70,140,60)
    if y<130:return (50,110,45)
    if y<180:return (110,100,80)
    if y<240:return (140,130,120)
    if y<300:return (180,180,185)
    return (245,245,250)
img=Image.new('RGB',(W,H))
for j in range(H):
    for i in range(W):img.putpixel((i,j),color(world[j][i]))
img.resize((W*2,H*2),Image.NEAREST).save(os.path.join(TB,'world_terrain.png'))
print('saved world_terrain.png')