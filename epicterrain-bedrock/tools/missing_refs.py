import json, os, re, sys
ROOT = r'E:\mc GC\data\epicterrain\data'
# collect defined density_function ids and noise ids
defined_df = set(); defined_noise = set()
df_files = {}
for ns in os.listdir(ROOT):
    dfdir = os.path.join(ROOT, ns, 'worldgen', 'density_function')
    for dp,_,fns in os.walk(dfdir):
        for fn in fns:
            if fn.endswith('.json'):
                rel = os.path.relpath(os.path.join(dp,fn), dfdir)[:-5].replace('\\','/')
                rid = ns+':'+rel
                defined_df.add(rid)
                df_files[rid] = os.path.join(dp,fn)
    ndir = os.path.join(ROOT, ns, 'worldgen', 'noise')
    for dp,_,fns in os.walk(ndir):
        for fn in fns:
            if fn.endswith('.json'):
                rel = os.path.relpath(os.path.join(dp,fn), ndir)[:-5].replace('\\','/')
                defined_noise.add(ns+':'+rel)

refs = set()
def walk(o):
    if isinstance(o, dict):
        for v in o.values(): walk(v)
    elif isinstance(o, list):
        for v in o: walk(v)
    elif isinstance(o, str):
        if re.match(r'^[a-z0-9_]+:[a-z0-9_/.\-]+$', o):
            refs.add(o)

for rid,p in df_files.items():
    walk(json.load(open(p,encoding='utf8')))
# noise_settings references
ns_path = os.path.join(ROOT,'minecraft','worldgen','noise_settings','overworld.json')
nsj = json.load(open(ns_path,encoding='utf8'))
walk(nsj.get('noise_router',{}))
# noise references inside DF 'noise' fields
noise_refs=set()
def walk_noise(o):
    if isinstance(o,dict):
        if o.get('type') in ('minecraft:noise','minecraft:shifted_noise') and 'noise' in o:
            noise_refs.add(o['noise'])
        for v in o.values(): walk_noise(v)
    elif isinstance(o,list):
        for v in o: walk_noise(v)
for rid,p in df_files.items(): walk_noise(json.load(open(p,encoding='utf8')))
walk_noise(nsj.get('noise_router',{}))

# DF refs that look like density functions (not noise). A ref is a DF if it's referenced as a value.
missing_df = sorted(r for r in refs if r not in defined_df and r not in defined_noise and r not in noise_refs)
missing_noise = sorted(r for r in noise_refs if r not in defined_noise)
print('=== defined DF:',len(defined_df),' defined noise:',len(defined_noise))
print('=== MISSING density_function refs (need vanilla):',len(missing_df))
for r in missing_df: print('  ',r)
print('=== MISSING noise refs (need vanilla):',len(missing_noise))
for r in missing_noise: print('  ',r)