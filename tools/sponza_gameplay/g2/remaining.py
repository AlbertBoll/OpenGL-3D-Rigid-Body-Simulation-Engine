"""One bounded final allocation for sites still over either sampling threshold.
All positions, including the measured near contacts, participate in the scan."""
from pathlib import Path
import sys
SCRIPT=Path(__file__).resolve()
KEY='lastpass'
SEED=4172323
def run(label):
    from peaks_run import W,HERE,SPEC,G,G1,ADAPTER,inputs,drivers,sha,read,subprocess,prior,blend,job,authenticated,BLOCK,re
    assert re.fullmatch('settle[0-9]+',label)
    d=W/KEY
    admission=read(G/'admitted.json')
    assert sha(G/'admitted.json')==SPEC and admission['go'] and admission['driver']==sha(ADAPTER)
    assert all(sha(Path(k))==h for k,h in admission['pins'].items())
    assert all(sha(W/k)==h for k,h in admission['probes'].items())
    subprocess.run([sys.executable,'-B','-c','from refresh import verify_first;verify_first()'],cwd=HERE,check=True)
    for k,h in read(G1/'roomlight/job.json')['pins'].items():assert sha(Path(k))==h
    control=G1/'sites3/fixtures.json'
    assert sha(control)==read(G1/'transport/job.json')['pins'][str(control)]
    cfg=read(d/'plan.json')
    assert cfg['selector']==sha(SCRIPT) and cfg['supplement']==admission['source'] and cfg['sensorSeed']==SEED
    assert cfg['origins']==sha(d/'origins.npz') and cfg['count']==46080
    start,_=prior(KEY,admission)
    assert start<cfg['count']<=admission['segmentBlocks']*BLOCK
    cmd=blend(ADAPTER,W/label,'run',KEY,start,cfg['count'],SEED)
    job(label,cmd,[*drivers,G/'admitted.json',d/'sites.npy',d/'plan.json',d/'origins.npz',SCRIPT,HERE/'backing.py',
        HERE/'peaks_result.py',W/'post02/integrity.json'],'solve',pending=(cfg['count']-start)*120+admission['perSegment'])
    assert authenticated(W/label,KEY,start,admission)[0]==cfg['count']
    subprocess.run([sys.executable,'-B',HERE/'space.py','transient',label,'apply',label],check=True,cwd=HERE.parents[2])

if __name__=='__main__' and sys.argv[1]=='run':
    run(sys.argv[2])
    sys.exit(0)

from peaks_result import W,spread,np,revised,read,sha,streams,MiB,REVIEW,doc,OUT,TARGETS,load,unit,basis,Y,hashlib,json,gather,write
D=W/KEY

def select(arr):
    return np.flatnonzero((arr[:,28]>.15)|((arr[:,29]>=.05)&(2*arr[:,29]>arr[:,27])))

def schedule():
    assert not D.exists()
    assert not len(select(revised('microplan')[0]))
    groups={}
    chosen=[];xyz=[];weight=[];pos=[]
    for name in spread.GROUPS:
        a,b=revised(name)
        ix=select(a)
        old=np.ones(len(ix),'<i4')
        for key in ['spread','priority']:
            r=read(W/key/'plan.json')['evidence'][name]
            lo=r['start']
            with np.load(W/key/'origins.npz') as src:
                _,i,j=np.intersect1d(ix,src['index'][lo:lo+r['size']],return_indices=True)
                old[i]+=np.bincount(src['id'][src['train']])[lo+j].astype('<i4')
        for f in ['averages','bandmean']:
            with np.load(W/f/name/'averages.npz') as data:assert not np.intersect1d(ix,data['index']).size
        assert np.all(old>=32)
        groups[name]=dict(start=sum(len(x) for x in chosen),size=len(ix),total=float(a[:,27].sum(dtype=float)))
        chosen.append(a[ix]);xyz.append(b[ix]);weight.append(old);pos.append(ix)
        del a,b
    points=np.vstack(xyz)
    assert len(points)==72
    rng=np.random.default_rng(SEED+109)
    ids=np.repeat(np.arange(72,dtype='<i4'),640)
    order=rng.permutation(len(ids))
    used=read(W/'priority/plan.json')['disk']['previous']+sum(p.stat().st_size for k in
        ['priority','microextra','tails001','grain001','tailscores','remaining'] for p in (W/k).rglob('*') if p.is_file())
    free=streams.g.room(4.21)
    pending=149*len(ids)+5*MiB//2
    budget=doc['storage']
    forecast=free-pending-max(budget['package']+REVIEW,budget['solveTemporary'])
    assert used+pending<budget['supplement'] and forecast>budget['entryFloor']
    assert (W/'retire-embedded.json').is_file()
    D.mkdir()
    np.savez(D/'origins.npz',xyz=points,original=np.vstack(chosen),weight=np.concatenate(weight),
          index=np.concatenate(pos),id=ids[order],train=order%640<512)
    bad=W/'remaining'
    assert sha(bad/'plan.json')=='0512a6b5de9c3f4706355c240cd9aa8db58a008434e5043f3c66a893fcbc6fa7'
    archived=read(bad/'plan.json')
    assert archived['selector']==sha(SCRIPT.parent/'peaks_result.py') and archived['groups']==groups
    assert archived['origins']==sha(bad/'origins.npz')==sha(D/'origins.npz')
    assert archived['sites']==sha(bad/'sites.npy') and np.array_equal(points[ids[order]],np.load(bad/'sites.npy'))
    np.save(D/'sites.npy',points[ids[order]])
    assert sha(D/'sites.npy')==archived['sites'] and archived['sensorSeed']==SEED
    write(D/'plan.json',dict(archived,selector=sha(SCRIPT),supersedes=sha(bad/'plan.json'),
         reason='Incorrect selector identity stopped the initial plan before launch. Verified identical positions, counts and split.',
         disk=dict(used=used,free=free,pending=pending,forecast=forecast,review=REVIEW,package=budget['package'])))
    print(groups,read(D/'plan.json')['disk'],sha(D/'plan.json'))

def result():
    cfg=read(D/'plan.json')
    assert cfg['selector']==sha(SCRIPT) and cfg['sensorSeed']==SEED and cfg['supplement']==doc['source']
    assert cfg['origins']==sha(D/'origins.npz') and cfg['sites']==sha(D/'sites.npy')
    assert cfg['prior']=={k:sha(OUT/k/'assessment.json') for k in TARGETS}
    data,points=load(KEY)
    with np.load(D/'origins.npz') as z:
        ids=z['id'];fit=z['train'];old=z['original'].astype(float);n=z['weight'].astype(float);xyz=z['xyz']
    assert np.array_equal(points,xyz[ids]) and np.all(np.bincount(ids[fit])==512)
    assert np.all(np.bincount(ids[~fit])==128) and len(old)==72 and sum(fit)==cfg['extra']
    value=old*n[:,None]
    held=np.zeros_like(old[:,:28])
    noise=(old[:,28]*n)**2;peak=old[:,29]*n
    np.add.at(value,ids[fit],data[fit])
    np.add.at(held,ids[~fit],data[~fit,:28])
    np.add.at(noise,ids[fit],data[fit,28].astype(float)**2)
    np.maximum.at(peak,ids[fit],data[fit,29])
    value[:,28]=np.sqrt(noise);value[:,29]=peak
    value/=(n+512)[:,None]
    held/=128
    for a in [old,value,held]:
        assert np.allclose(np.einsum('ij,ijk->ik',basis(unit(xyz[:,3:].astype(float))),a[:,:27].reshape(-1,9,3))@Y,
               a[:,27],rtol=.00002,atol=.000002)
    error=lambda a:abs(a[:,27]-held[:,27])
    info=dict(count=len(old),initial=float(error(old).mean()),final=float(error(value).mean()),residual=len(select(value)),
        before=np.percentile(old[:,28],[0,50,100]),after=np.percentile(value[:,28],[0,50,100]),weights=n.sum(),
        signal=hashlib.sha256(value.astype('<f4')).hexdigest(),held=hashlib.sha256(held).hexdigest(),
        plan=sha(D/'plan.json'),solver=sha(D/'result.json'))
    return value.astype('<f4'),info

def source(name):
    if name=='microplan':return revised(name)
    values,info=result()
    assert read(D/'assessment.json')==json.loads(json.dumps(info,default=lambda x:x.tolist()))
    assert info['final']<info['initial']
    a,xyz=revised(name)
    r=read(D/'plan.json')['groups'][name]
    sl=slice(r['start'],r['start']+r['size'])
    with np.load(D/'origins.npz') as z:
        ix=z['index'][sl]
        assert np.array_equal(select(a),ix) and np.array_equal(xyz[ix],z['xyz'][sl]) and np.array_equal(a[ix],z['original'][sl])
    a[ix]=values[sl]
    return a,xyz

if __name__=='__main__':
    if sys.argv[1]=='schedule':schedule()
    else:
        assert sys.argv[1]=='evaluate'
        gather(KEY)
        _,info=result()
        write(D/'assessment.json',info)
        print(info)
