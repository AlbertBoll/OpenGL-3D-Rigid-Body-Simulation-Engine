"""Run the pinned Day placement stages against G2 geometry in a fresh, private tree."""
from pathlib import Path
import sys, json, shutil
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
VIS=ROOT/'docs/pre_editor/static_lighting_visibility'
TOOLS=ROOT/'tools/cinematic_day'
D=ROOT/'logs/pre_editor/cinematic-day'
W=D.parent/'gameplay-g2'
G=W/'dgeo'
assert __debug__ and W==W.resolve()
sys.dont_write_bytecode=True

def setup():
    sys.path[:0]=[str(VIS),str(TOOLS)]
    import common
    common.L=W
    import surface, sheets
    # sheets imports L by value. Bind both the reader and the assembler
    # before either can read patch indices from the old domain.
    sheets.L=surface.W=common.L=W
    assert surface.data.__globals__['L']==W
    surface.geo=G
    surface.meta=common.read(G/'meta.json')
    surface.N=surface.meta['total']
    assert surface.N==5208620 and common.sha(G/'world.f32')==surface.meta['world']
    return surface

def prepare(label):
    out=W/label
    m=setup()
    import spatial
    if label.endswith('owners'):m.owners(out,'regions' if label=='rowners' else label[0])
    elif label.endswith('checked'):spatial.volume(out,label[0])
    elif label=='planes':m.panels(out)
    elif label=='residual':m.residual(out,'planes')
    elif label=='geoidx':spatial.layout(out,'planes',4)
    else:raise ValueError(label)

def triangulate():
    sys.path.insert(0,str(VIS))
    import common
    common.L=W
    import mesh,facets
    scene=common.read(G/'meta.json')['scene']
    assert common.sha(G/'world.f32')==common.read(G/'meta.json')['world']
    mesh.process(scene,'panels','d','perimeter',6.,.08)
    facets.build(scene,'facets','d',6.,.08)

NATIVE={
 'ddomains':('native01','domains'),
 'regions':('native03','regions','residual/risk.bin','0.08'),
 'rlift':('native03','lift','rowners/owners.bin','rowners/sites.npy'),
 'rvolume':('native03','ground_leaf','regions','rvolume/risk.bin'),
 'rescue':('native03','rescue','regions','rvolume','3'),
 'cells':('native03','cells','rescue','7','4','1'),
 'grid':('native01','grid','geoidx/mesh.bin','grid/grid.bin','4','1'),
 'secondary2':('native06','secondary','cells'),
 'outerscan':('outerbuild2','outer','secondary2')}
stages=['ddomains','triangulate']
for k,mesh in [('p','panels'),('f','facets')]:
    NATIVE.update({k+'support':('native01','support','ddomains/patches.bin',mesh+'/mesh.bin'),
        k+'cert':('native01','certify','ddomains/patches.bin',k+'support'),
        k+'lift1':('native03','lift',k+'owners/owners.bin',k+'owners/sites.npy'),
        k+'volume':('native03','ground','ddomains/patches.bin',k+'support',k+'cert/levels.bin',k+'lift1/risk.bin'),
        k+'stencil':('native04','stencil','ddomains/patches.bin',k+'support',k+'cert'),
        k+'filter':('native03','contact_stencil','ddomains/patches.bin',k+'support',k+'checked',k+'stencil')})
    stages.extend(k+t for t in ('support','cert','owners','lift1','volume','stencil','checked','filter'))
stages+=['planes','geoidx','grid','residual','regions','rowners','rlift','rvolume','rescue','cells','secondary2','outerscan']

def run(label):
    sys.path.insert(0,str(HERE))
    from guard import job, blend, read, sha, write
    import numpy as np
    meta=read(G/'meta.json')
    src=read(G/'source.json')
    assert meta['world']==sha(G/'world.f32') and src['geometry']==sha(G/'meta.json')
    pins=[Path(__file__),G/'meta.json',G/'source.json']
    def config(out):
        with (out/'input.txt').open('x') as f:
            print(meta['total'],meta['mapped'],len(meta['rows']),file=f)
            for r in meta['rows']:print(r['start'],r['count'],r['gelm'],1,int(r['two']),file=f)
        if label=='rvolume':shutil.copyfile(W/'rlift/risk.bin',out/'risk.bin')
        if label=='grid':shutil.copyfile(W/'geoidx/sizes.bin',out/'sizes.bin')
        if label=='outerscan':
            with (out/'solid.bin').open('xb') as f:
                for r in meta['rows']:f.write(bytes([int(r['opaque'] and not r['two'])])*r['count'])
    if label in NATIVE:
        folder,target,*args=NATIVE[label]
        native=D/folder
        m=read(native/'native.json')
        exe=native/(target+'.exe')
        assert sha(exe)==m['exe'][target] and m['exe'][target]==read(D/label/'job.json')['exe']
        assert all(sha(ROOT/k)==h for k,h in m['pins'].items())
        cmd=[exe] if label=='grid' else [exe,G/'world.f32']
        cmd.extend(x if x.replace('.','').isnumeric() else W/x for x in args)
        if target=='lift':cmd.append(read(cmd[-1].parent/'plan.json')['count'])
        if target=='outer':cmd.append((W/'secondary2/samples.bin').stat().st_size//24)
        job(label,cmd,[*pins,native/'native.json'],before=config)
    elif label=='triangulate':
        job(label,blend(Path(__file__),'triangulate'),pins+[VIS/f for f in ('mesh.py','facets.py','charts.py','sheets.py')],'triangulate')
    else:
        job(label,[sys.executable,'-B',Path(__file__),'prepare',label],pins+[TOOLS/'surface.py',TOOLS/'spatial.py'])
    folders=[W/label]+([W/'panels',W/'facets'] if label=='triangulate' else [])
    write(W/label/'outputs.json',{p.relative_to(W).as_posix():sha(p) for d in folders for p in d.iterdir() if p.is_file()})

if __name__=='__main__':
    if '--' in sys.argv:triangulate()
    elif sys.argv[1]=='prepare':prepare(sys.argv[2])
    else:
        first,last=map(stages.index,sys.argv[1:])
        assert last>=first
        for item in stages[first:last+1]:run(item)
