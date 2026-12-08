import sys, struct
from PIL import Image
raw, N, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
data = open(raw,'rb').read()
h = struct.unpack('<%dh'%(N*N), data)
SEA = 63
img = Image.new('RGB',(N,N))
px = img.load()
def color(y):
    if y < SEA-40: return (10,30,80)        # deep ocean
    if y < SEA-12: return (20,60,140)       # ocean
    if y < SEA:    return (40,100,190)      # shallow
    if y < SEA+2:  return (210,200,150)     # beach
    if y < 90:     return (70,140,60)       # lowland green
    if y < 130:    return (50,110,45)       # forest
    if y < 180:    return (110,100,80)      # highland
    if y < 240:    return (140,130,120)     # mountain rock
    if y < 300:    return (180,180,185)     # high rock
    return (245,245,250)                    # snow peak
for j in range(N):
    for i in range(N):
        px[i,j] = color(h[j*N+i])
img = img.resize((N*2,N*2), Image.NEAREST)
img.save(out)
print('saved',out,'min',min(h),'max',max(h))