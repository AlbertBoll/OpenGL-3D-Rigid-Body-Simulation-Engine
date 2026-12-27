"""Audit emitted world-space cut trees by independent float traversal and segment rays."""
from rescue import *
def audit(name):
    root=L/name
    built=read(root/'result.json')
    assert all(sha(root/k)==v for k,v in built['pins'].items())
    assert sha(L/built['volume']/'result.json')==built['volumeHash']
    plan,rec,m=volume_inputs(built['volume'])
    assert plan==built['plan'] and rec['geometry']==built['geometry']
    cfg=read(L/plan/'plan.json')
    log=read(root/'run.json')
    assert not log['exit'] and log['hashes']==pin(log['tool'],'rescue')[1]
    assert log['code']==sha(D/'rescue.py') and log['out']==sha(root/'build.log')
    assert sha(L/cfg['hold']/'check.json')==cfg['check']
    return cfg
def check(tool,name,tag):
    p=L/name
    cfg=audit(name)
    world=L/cfg['geo']/'world.f32'
    prev=L/cfg['hold']
    hold=read(prev/'check.json')
    assert hold['geometry']==cfg['geometry']==sha(world)
    assert all(sha(prev/k)==v for k,v in hold['data'].items())
    assert sha(p/'input.txt')==hold['data']['input.txt']
    source=output(tag+'Exact')
    exact=np.load(prev/'layout.npz')['xyz']
    assert exact.dtype==np.float64 and np.array_equal(exact.astype('<f4'),np.fromfile(prev/'points.bin','<f4').reshape(-1,3))
    with (source/'points64.bin').open('xb') as f:exact.tofile(f)
    write(source/'record.json',dict(layout=sha(prev/'layout.npz'),xyz=sha(source/'points64.bin')))
    dst=execute(tool,'reach_check',[world,p,prev,source],tag,p/'input.txt')
    ids=np.fromfile(dst/'selected.bin','<i4')
    orig=np.fromfile(prev/'selected.bin','<i4')
    assert len(ids)==len(orig)==6144
    results=dict(total=len(ids),retained=np.sum((orig>=0)&(ids>=0)),before=np.sum(orig>=0),after=np.sum(ids>=0),
                 beforeOnly=np.sum((orig>=0)&(ids<0)),afterOnly=np.sum((orig<0)&(ids>=0)))
    print(results,flush=True)
    write(dst/'result.json',dict(source=sha(p/'result.json'),parts=name,exe=sha(dst/'run.json'),held=cfg['check'],
         selected=sha(dst/'selected.bin'),cases=results,sourceCode=sha(D/'reach_detail.py')))
if __name__=='__main__':check(*sys.argv[1:])
