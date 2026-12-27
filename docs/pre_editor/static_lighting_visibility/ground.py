"""True-face volume check on a frozen camera-independent placement."""
from lift import dtype
from pack import certificate,certified_plan
from common import *
import csv,subprocess
def compile_code(kind,tag):
    from lab import compile_tool
    assert kind in ('ground','ground_leaf')
    compile_tool(kind,tag)
    bind(tag)
def bind(tag):
    meta=read(L/tag/'recipe.json')
    kind=meta['code']
    assert meta['sha']==sha(D/(kind+'.cpp')) and meta['headers']['geometry.h']==sha(D/'geometry.h')
    exe=L/tag/(kind+'.exe')
    assert sha(exe)==meta['exe']
    record=dict(recipe=sha(L/tag/'recipe.json'),proof=sha(D/'proof.cpp'),hull=sha(D/'ground.inl'))
    loc=L/tag/'includes.json'
    if not loc.exists():write(loc,record)
    assert read(loc)==record
    return exe,kind
def load_lift(lift):
    pre=read(L/lift/'summary.json')
    plan=pre['plan']
    p=L/plan
    assert sha(p/'plan.json')==pre['inputs'][0] and sha(p/'sites.npy')==pre['inputs'][2]
    assert pre['tool']['sha']==sha(D/'lift.cpp') and pre['data']==sha(L/lift/'risk.bin')
    return plan,pre,np.fromfile(L/lift/'risk.bin',dtype=dtype)
def test(tag,lift,name,earlier=None):
    exe,kind=bind(tag)
    plan,pre,risks=load_lift(lift)
    cfg=certified_plan(plan)
    key=cfg['geo'][0]
    geo=L/cfg['geo']
    world=geo/'world.f32'
    body=read(geo/'meta.json')
    assert body['world']==sha(world)
    where=output(name,220<<20)
    danger=where/'risk.bin'
    if kind=='ground':
        cert=certificate(cfg)
        original=read(cert.parent/'report.json')
        assert original['maskEnvelope'] and original['geometry']==body['world']
        inventory=cert.parent/'input.txt'
        assert sha(inventory)==original['inventory']
        count=pre['counts']['sites']
        data=L/cfg['support']
        assert all(sha(data/f)==h for f,h in cfg['source'].items())
        mapping=L/plan/'indices.npy'
        assert sha(mapping)==cfg['indices']
        seq=np.load(mapping)
        assert len(seq)==count
        risks['id']=seq[risks['id']]
        patches=L/(key+'Domains')/'patches.bin'
        assert sha(patches)==read(L/cfg['mesh']/'rec.json')['domainHash']
        inputs=[world,patches,data,cert,danger]
    else:
        p=L/cfg['parts']
        inventory=p/'input.txt'
        assert all(sha(p/f)==h for f,h in cfg['files'].items())
        assert sha(inventory)==sha(L/(key+'OuterCert')/'input.txt')
        inputs=[world,p,danger]
        if earlier:
            x=L/earlier/'states.bin'
            assert read(L/earlier/'report.json')['lift']==lift and sha(x)==read(L/earlier/'result.json')['pins'][x.name]
            inputs.append(x)
    with danger.open('xb') as f:risks.tofile(f)
    shutil.copyfile(inventory,where/'input.txt')
    assert sha(inventory)==sha(where/'input.txt')
    base=read(L/tag/'recipe.json')
    start=time.monotonic()
    with (where/'build.log').open('xb') as log:
        proc=subprocess.run([str(exe),*map(str,inputs)],stdout=log,stderr=log,cwd=where,env=env(where),creationflags=subprocess.CREATE_NO_WINDOW)
    t=time.monotonic()-start
    write(where/'report.json',dict(plan=plan,lift=lift,geo=cfg['geo'],geometry=body['world'],inputHash=sha(inventory),
        risk=sha(danger),recipe=base,tag=tag,includes=sha(L/tag/'includes.json'),exit=proc.returncode,elapsed=t,earlier=earlier,code=sha(D/'ground.py')))
    print(name,t,proc.returncode,(where/'build.log').read_text()[-580:],flush=True)
    proc.check_returncode()
    totals=next(csv.DictReader((where/'totals.csv').open()))
    use=np.fromfile(where/'used.bin','u1')
    assert len(use)==pre['counts']['sites'] and use.max()==1
    pending=use[risks['id']].astype(bool)
    assert (risks['owner'][pending]!=0xffffffff).all()
    counts=dict(total=len(use),used=int(use.sum()),moved=int(pending.sum()))
    write(where/'result.json',dict(**counts,totals=totals,pins={f:sha(where/f) for f in
          ['report.json','used.bin','states.bin','totals.csv','input.txt','risk.bin','disagreements.csv']}))
    print(counts,flush=True)
    assert int(totals['violations'])==0
if __name__=='__main__':
    if sys.argv[1]=='build':compile_code(*sys.argv[2:])
    else:test(*sys.argv[1:])
