import zipfile, os, json, sys, argparse
ap = argparse.ArgumentParser(description="Build EpicTerrain+vanilla worldgen manifest")
ap.add_argument('--jar', default='client-1.21.1.jar', help='vanilla 1.21.1 client jar')
ap.add_argument('--van', default='vanilla_data', help='output dir for extracted vanilla worldgen')
ap.add_argument('--etn', default='epicterrain_data', help='extracted EpicTerrain data/ dir')
ap.add_argument('--out', default='manifest.txt', help='output manifest path')
a = ap.parse_args()
JAR, VAN, ETN, OUT = a.jar, a.van, a.etn, a.out

# extract 1.21.1 vanilla worldgen
z=zipfile.ZipFile(JAR); cnt=0
for n in z.namelist():
    if n.startswith('data/minecraft/worldgen/') and n.endswith('.json') and ('/density_function/' in n or '/noise/' in n or '/noise_settings/' in n):
        dst=os.path.join(VAN,n[len('data/'):]); os.makedirs(os.path.dirname(dst),exist_ok=True)
        open(dst,'wb').write(z.read(n)); cnt+=1
print('vanilla files:',cnt)

def collect(root):
    noises={}; dfs={}
    for ns in os.listdir(root):
        nd=os.path.join(root,ns,'worldgen','noise')
        for dp,_,fns in os.walk(nd):
            for fn in fns:
                if fn.endswith('.json'):
                    rel=os.path.relpath(os.path.join(dp,fn),nd)[:-5].replace('\\','/')
                    noises[ns+':'+rel]=os.path.join(dp,fn)
        dd=os.path.join(root,ns,'worldgen','density_function')
        for dp,_,fns in os.walk(dd):
            for fn in fns:
                if fn.endswith('.json'):
                    rel=os.path.relpath(os.path.join(dp,fn),dd)[:-5].replace('\\','/')
                    dfs[ns+':'+rel]=os.path.join(dp,fn)
    return noises,dfs

en,ed=collect(ETN)
vn,vd=collect(VAN)
lines=[]
# epicterrain first (overrides), then vanilla fills gaps
for i,p in sorted(en.items()): lines.append('NOISE\t%s\t%s'%(i,p))
for i,p in sorted(ed.items()): lines.append('DF\t%s\t%s'%(i,p))
for i,p in sorted(vn.items()):
    if i not in en: lines.append('NOISE\t%s\t%s'%(i,p))
for i,p in sorted(vd.items()):
    if i not in ed: lines.append('DF\t%s\t%s'%(i,p))
open(OUT,'w',encoding='utf8').write('\n'.join(lines))
print('manifest entries:',len(lines),' (etn noise %d, etn df %d, vanilla noise %d, vanilla df %d)'%(len(en),len(ed),len(vn),len(vd)))