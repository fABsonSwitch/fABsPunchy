"""python -B tests/test_animation_mix.py config/first fresh-output"""
from pathlib import Path
from zipfile import ZipFile
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from import_animation_mix import build, decode, encode

def fixture(base, out):
    out.mkdir(parents=True,exist_ok=False)
    names = decode((base/'index.json').read_bytes())['clips']
    tracks = decode((base/'animations/player.animation.json').read_bytes())['animations']
    # The fixture uses the exact joint conventions of existing linear clips.
    clip = {'animation_length':1.0,'bones':{'right_arm':{'rotation':[1,0,0]}}}
    assert any(r['name']=='attack_1' for r in names.values()) and tracks
    inputs=[]
    for name, angle in (('light',10),('heavy',40)):
        archive=out/(name+'.zip')
        family = [{'type':'attack','var_1':'first_cut'},
                  {'type':'inspect','name':'show_edge'}]
        specific = [{'type':'attack','var_1':'custom_cut'}]
        t = {'item':{'SWORD':{'customAnimation':family}},
             'itemSpecific':{'minecraft:iron_sword':{'customAnimation':specific}}}
        clips = {}
        for n, extra in [('first_cut',1),('custom_cut',2),('show_edge_right',3),('show_edge_left',4)]:
            hand='left_arm' if n.endswith('_left') else 'right_arm'
            clips[n] = {'animation_length':1.0,'bones':{hand:{'rotation':[angle+extra,0,0]}}}
            if n.startswith('show_edge'):
                clips[n]['timeline']={'0.0':'use_keyframes_v2;'}
        if name=='heavy':
            clips['attack_2']=clip
            clips['new_mining_forward_loop']=clip
        with ZipFile(archive,'w') as z:
            z.writestr('assets/minecraft/punchy/compat/item_tuning.json',encode(t))
            z.writestr('assets/minecraft/punchy/animations/player.animation.json',encode({'animations':clips}))
        inputs.append((name,archive))
    c=build(base,out/'mix',inputs)
    assert [p['id'] for p in c['packs']]==['pack:light','pack:heavy']
    assert 'kind:sword' in c['stock'] and 'specific:minecraft:iron_sword' not in c['stock']
    assert c['packs'][0]['slots']['kind:sword']['attack']['attack_1']=='first_cut'
    assert c['packs'][0]['slots']['specific:minecraft:iron_sword']['attack']['attack_1']=='custom_cut'
    for packs in (inputs+inputs, [('punchy',inputs[0][1])]):
        try: build(base,out/'bad',packs)
        except ValueError: pass
        else: raise AssertionError('Rejected input was accepted')
    try: build(base,out/'mix',inputs)
    except FileExistsError: pass
    else: raise AssertionError('Overwrote an existing cache')
    print('PASS two alternate packs, stock names, slot aliases and invalid input rejection')

if __name__=='__main__':
    fixture(Path(sys.argv[1]),Path(sys.argv[2]))
