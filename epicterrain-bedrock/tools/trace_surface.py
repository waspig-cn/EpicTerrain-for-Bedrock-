import json, sys
sys.setrecursionlimit(100000)
d=json.load(open(r'E:\mc GC\data\epicterrain\data\minecraft\worldgen\noise_settings\overworld.json',encoding='utf8'))
sr=d['surface_rule']
BIOME='minecraft:old_growth_pine_taiga'; Y=266; SD=0; TOP=266
def anchor_y(a):
    if not a:return 0
    if 'absolute' in a:return a['absolute']
    if 'above_bottom' in a:return -64+a['above_bottom']
    if 'below_top' in a:return 320-a['below_top']
    return 0
def cond(n,path):
    t=n.get('type','')
    if t=='minecraft:biome':
        ok=BIOME in n.get('biome_is',[])
        return ok
    if t=='minecraft:not':
        return not cond(n['invert'],path)
    if t=='minecraft:steep':return False
    if t=='minecraft:hole':return False
    if t=='minecraft:bandlands':return False
    if t=='minecraft:above_preliminary_surface':return True
    if t=='minecraft:temperature':return True
    if t=='minecraft:y_above':
        a=anchor_y(n.get('anchor'))+(n.get('surface_depth_multiplier',0)*SD if n.get('add_stone_depth') else 0)
        return Y>a
    if t=='minecraft:stone_depth':
        off=n.get('offset',0)
        if n.get('surface_type')=='ceiling':return SD<=off
        if n.get('add_surface_depth'):return SD>=off and SD<=off+n.get('secondary_depth_range',0)
        return SD>=off
    if t=='minecraft:water':
        return (Y+n.get('offset',0))<=63
    if t=='minecraft:noise_threshold':
        return False  # approximate: noise unknown, treat false
    if t=='minecraft:vertical_gradient':
        return Y<=anchor_y(n.get('true_at_and_below'))
    if t=='minecraft:sequence':
        return any(cond(c,path) for c in n.get('sequence',[]))
    if t=='minecraft:condition':
        return cond(n['if_true'],path) and cond(n['then_run'],path)
    return False
def ev(n,path):
    t=n.get('type','')
    if t=='minecraft:sequence':
        for c in n.get('sequence',[]):
            r=ev(c,path)
            if r:return r
        return None
    if t=='minecraft:condition':
        if cond(n['if_true'],path):
            return ev(n['then_run'],path+[n['if_true'].get('type','?')])
        return None
    if t=='minecraft:block':
        return (n['result_state']['Name'],path)
    return None
r=ev(sr,[])
print('RESULT:',r[0] if r else None)
print('PATH:',r[1] if r else None)