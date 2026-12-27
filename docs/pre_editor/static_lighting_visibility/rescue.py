"""Additional surface partitions. Reuse only identical positions and normals."""
from ground import *
from region_plan import load_parts
from lab import compile_tool
def pin(tool,what):
    file=L/tool/'recipe.json'
    meta=read(file)
    assert meta['code']==what and meta['sha']==sha(D/(what+'.cpp'))
    assert meta['headers']['geometry.h']==sha(D/'geometry.h')
    exe=L/tool/(what+'.exe')
    assert meta['exe']==sha(exe)
    hashes={p.name:sha(p) for p in [file,D/'geometry.h',D/(what+'.cpp')]}
    if what in ('rescue','contact_stencil'):
        for k in ('ground.inl','proof.cpp'):hashes[k]=sha(D/k)
        assert sha(D/'ground.inl')==read(L/'groundLeaf3/includes.json')['hull']
    return exe,hashes
def volume_inputs(name):
    p=L/name
    pin=read(p/'result.json')
    assert all(sha(p/k)==v for k,v in pin['pins'].items())
    rec=read(p/'report.json')
    assert rec['exit']==0 and not int(pin['totals']['violations'])
    assert rec['code']==sha(D/'ground.py') and rec['includes']==sha(L/rec['tag']/'includes.json')
    tool,kind=bind(rec['tag'])
    plan,cfg,fail=load_lift(rec['lift'])
    assert rec['plan']==plan
    return plan,rec,pin
def execute(tool,kind,inputs,tag,inventory):
    exe,hashes=pin(tool,kind)
    dest=output(tag,240<<20)
    shutil.copyfile(inventory,dest/'input.txt')
    t=time.monotonic()
    with (dest/'build.log').open('xb') as f:
        proc=subprocess.run([str(exe),*map(str,inputs)],cwd=dest,stdout=f,stderr=subprocess.STDOUT,
            env=env(dest),creationflags=subprocess.CREATE_NO_WINDOW)
    took=time.monotonic()-t
    print(tag,proc.returncode,took,(dest/'build.log').read_text()[-690:],flush=True)
    write(dest/'run.json',dict(tool=tool,hashes=hashes,inputs=list(map(str,inputs)),inventory=sha(inventory),seconds=took,
            out=sha(dest/'build.log'),code=sha(D/'rescue.py'),exit=proc.returncode))
    proc.check_returncode()
    return dest
def build(tool,volume,tag,depth='3'):
    assert depth.isdigit() and 0<=int(depth)<=30
    plan,record,result=volume_inputs(volume)
    cfg=read(L/plan/'plan.json')
    parts=L/cfg['parts']
    assert all(sha(parts/k)==v for k,v in cfg['files'].items())
    world=L/cfg['geo']/'world.f32'
    assert sha(world)==record['geometry']==cfg['geometry']
    dst=execute(tool,'rescue',[world,parts,L/volume,depth],tag,L/volume/'input.txt')
    faces,pts,tree=load_parts(tag)
    ids=np.fromfile(dst/'prior.bin','<u4')
    old=np.load(L/plan/'sites.npy',mmap_mode='r')
    assert len(ids)==len(pts)
    known=ids<0xffffffff
    assert np.all(ids[known]<len(old))
    frozen=np.zeros(len(ids),bool)
    frozen[known]=(pts[known]==old[ids[known]]).all(1)
    alive=np.flatnonzero(~frozen)
    assert np.isfinite(pts).all() and np.allclose(np.sum(pts[:,3:]**2,axis=1),1.)
    # Exact same bytes including signed zeros for any reused solve.
    assert np.array_equal(pts[frozen].view('<u4'),old[ids[frozen]].view('<u4'))
    assert faces[:,2].sum()==len(pts)
    directory=16+2*((read(world.parent/'meta.json')['mapped']+15)//16)
    amount=4*(directory+np.sum(faces[:,1]>0)+tree.size+6*len(pts)+2)
    write(dst/'result.json',dict(plan=plan,geometry=cfg['geometry'],volume=volume,volumeHash=sha(L/volume/'result.json'),
      depth=depth,reused=frozen.sum(),moved=known.sum()-frozen.sum(),added=(~known).sum(),sites=len(ids),roots=len(faces),
      active=(faces[:,1]!=0).sum(),nodes=len(tree),detailBytes=amount,
      pins={k:sha(dst/k) for k in ['run.json','areas.csv','roots.bin','sites.bin','nodes.bin','prior.bin','input.txt']}))
    print('kept',len(ids),'new solve',len(alive),'detail',amount,flush=True)
if __name__=='__main__':build(*sys.argv[1:])
