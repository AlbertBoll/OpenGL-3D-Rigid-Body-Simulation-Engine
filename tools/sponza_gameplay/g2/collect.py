"""Verify the Day blocks in order, with a virtual concatenation. Keep every original batch."""
import os,sys,csv,hashlib,json,math,shutil,re
os.environ['OPENBLAS_NUM_THREADS']='1'
from pathlib import Path
import streams
from topology import sha,read,write,plan,np,W,G,ROOT,HERE,words
import field,concentrated
from common import unit,Y
from pack import basis
assert field.W==concentrated.W==streams.W==W and field.geo==G
doc=read(G/'admitted.json')
jobs=tuple(doc['jobs'])
MiB=1<<20

def starts(name):
    candidates=[]
    for folder in W.iterdir():
        if not folder.is_dir() or not re.fullmatch('[a-z]+[0-9]+',folder.name) or not (folder/'start.json').is_file():continue
        c=read(folder/'start.json')
        if c.get('plan')!=name:continue
        if not (folder/'done.json').exists() and not list(folder.glob('*.f32')):continue
        assert (folder/'cost.json').is_file(),folder
        cost=read(folder/'cost.json')
        assert cost['minimum']['device']>1260 and cost['minimum']['disk']>35<<30 and cost['boardSamples']>10
        assert read(folder/'job.json')['kind']=='solve'
        pins=read(folder/'job.json')['files']
        assert all(pins[p]==h for p,h in doc['pins'].items())
        assert pins[str(G/'admitted.json')]==sha(G/'admitted.json')
        assert pins[str(W/name/'plan.json')]==sha(W/name/'plan.json')
        rig=doc['lighting'].copy()
        if name=='microplan':rig['device']='CPU'
        assert read(folder/'lighting.json')==rig
        assert c['batch']==256 and c['device']==('cpu' if name=='microplan' else 'optix')
        assert c['settings']==rig['settings']
        for path,h in doc['pins'].items():
            key=Path(path).name
            if key in c['driver']:assert c['driver'][key]==h
        if (folder/'done.json').exists():
            complete=read(folder/'complete.json')
            assert cost['code']==0 and not cost['stop'] and complete['driver']==doc['driver']
            for k,v in [('info','start.json'),('end','done.json'),('lighting','lighting.json'),('blocks','timing.csv')]:
                assert complete[k]==sha(folder/v)
        else:assert cost['code']
        candidates.append((c['first'],folder.name))
    assert candidates
    return '+'.join(k for _,k in sorted(candidates))

def gather(name):
    out=W/name
    assert out.resolve()==out and out.parent==W and name.isalnum()
    p=read(out/'plan.json')
    if name in doc['jobs']:assert sha(out/'plan.json')==doc['jobs'][name]
    else:assert p['supplement']==doc['source']
    segments=starts(name)
    h=hashlib.sha256()
    n=p['count']
    q=np.empty(n,'<f4')
    tails=np.empty(n,'<f4')
    rel=np.empty(n,'<f4')
    xyz=np.load(out/'sites.npy',mmap_mode='r')
    peak=err=0.
    anomalies=[]
    blocks=0
    for j,z in field.verify(name,segments,True):
        blocks+=1
        s=slice(j,j+len(z))
        q[s]=z[:,27]
        tails[s]=z[:,29]
        rel[s]=z[:,28]/np.maximum(.0001,z[:,27])
        peak=max(peak,float(abs(z[:,:27]).max()))
        h.update(z)
        axes=unit(xyz[s,3:].astype(float))
        proj=np.einsum('ij,ijk->ik',basis(axes),z[:,:27].reshape(-1,9,3))@Y
        assert np.allclose(proj,z[:,27],rtol=.00002,atol=.000002)
        err=max(err,float(np.max(abs(proj-z[:,27]))))
        bad=np.flatnonzero((z[:,29]>1.)&(z[:,29]>.9*z[:,27]))
        anomalies.extend([int(j+i),float(z[i,27]),float(z[i,29])] for i in bad)
    assert blocks==math.ceil(n/8192) and peak<=65504.
    ranks=[0,1,10,25,50,75,90,95,99,99.9,99.99,100]
    records={}
    seconds=0
    for k in segments.split('+'):
        base=W/k
        records[k]={v:sha(base/v) for v in ['job.json','cost.json','start.json','lighting.json','timing.csv','complete.json','done.json'] if (base/v).exists()}
        with (base/'timing.csv').open() as f:seconds+=sum(float(row['seconds']) for row in csv.DictReader(f))
    stats=dict(sites=p['sites'],job=name,segments=segments,paths=2048*n,count=n,maximumSH=peak,
           ranks=ranks,Y=np.percentile(q,ranks),peak=np.percentile(tails,ranks),dispersion=np.percentile(rel,ranks),
           rare=anomalies,solved=h.hexdigest(),blocks=blocks,seconds=seconds,anchorError=err,records=records,
           timing={k:v['timing.csv'] for k,v in records.items()},plan=sha(out/'plan.json'),
           admitted=sha(G/'admitted.json'),audit=sha(Path(__file__)),verifier=sha(Path(field.__file__)))
    dest=out/'result.json'
    if dest.exists():
        assert read(dest)==json.loads(json.dumps(stats,default=lambda x:x.tolist())),name
    else:write(dest,stats)
    print(name,n,blocks,round(seconds,2),stats['solved'],err,'peaks',tails.max(),'extreme',len(anomalies),flush=True)

def load(name):
    folder=W/name
    record=read(folder/'result.json')
    assert record['admitted']==sha(G/'admitted.json') and record['plan']==sha(folder/'plan.json')
    assert record['job']==name and record['segments']==starts(name)
    assert record['verifier']==sha(Path(field.__file__))
    n=record['count']
    data=np.empty((n,30),'<f4')
    for j,z in field.verify(name,record['segments'],True):data[j:j+len(z)]=z
    assert hashlib.sha256(data).hexdigest()==record['solved']
    xyz=np.load(folder/'sites.npy',mmap_mode='r')
    return data,xyz

def groups(name):
    n=read(W/name/'result.json')['count']
    if name=='planes':
        k=np.count_nonzero(np.fromfile(W/'pvolume/used.bin','u1'))
        return [(0,k,'panels'),(k,n,'facets')]
    return [(0,n,name)]

def schedule(key='additional'):
    assert key.isalpha()
    targets=[]
    for name in jobs:
        digest=read(W/name/'result.json')
        assert digest['count']==doc['storage']['counts'][name]
        if name!='microplan':targets.append(name)
    # Contact-only CPU batch has a separate near clip. Never silently send
    # selected CPU addresses to the regular GPU camera.
    micro,_=load('microplan')
    y,noise,peak=micro[:,27:].T
    threshold=float(np.percentile(y[y>0],95))
    rest=float(np.max(y.astype(float)-peak))
    rare=np.flatnonzero((peak>threshold)&(peak*2>y)&(peak>rest))
    assert len(rare)==0,rare
    info=dict(q95=threshold,remainder=rest,maxPeak=float(peak.max()),selected=0,result=sha(W/'microplan/result.json'))
    out=W/key
    assert streams.g.room(4.21)>(40<<30)+doc['storage']['supplement']+doc['storage']['package']+doc['storage']['review']
    out.mkdir()
    def control(dest,sites,**kw):
        assert dest==out and len(sites)*148<doc['storage']['supplement']
        plan(dest,sites,**kw,supplement=doc['source'],micro=info,selector=sha(Path(__file__)))
    concentrated.groups=groups
    concentrated.solved=load
    concentrated.plan=control
    concentrated.schedule(out,*targets)

def evaluate(key='additional',outkey='averages'):
    assert key.isalpha() and outkey.isalpha()
    out=W/outkey
    cfg=read(W/key/'plan.json')
    assert cfg['selector']==sha(Path(__file__)) and cfg['supplement']==doc['source']
    assert cfg['extra'] and cfg['held']
    out.mkdir()
    def supplement(label):
        if isinstance(label,str):return load(label)
        assert label.parent==out
        return merged(label.name,outkey)
    concentrated.solved=supplement
    concentrated.evaluate(out,key,key)

def merged(name,outkey='averages'):
    values,xyz=load(name)
    if name=='microplan':return values,xyz
    target=W/outkey/name
    rec=read(target/'result.json')['supplement']
    assert rec['original']==name and rec['record']==sha(W/name/'result.json')
    assert rec['averages']==sha(target/'averages.npz') and rec['proof']==sha(W/outkey/'assessment.json')
    with np.load(target/'averages.npz') as z:
        idx=z['index']
        assert np.array_equal(values[idx],z['original']) and len(np.unique(idx))==rec['count']==len(idx)
        values[idx]=z['combined']
    return values,xyz

if __name__=='__main__':
    cmd,*args=sys.argv[1:]
    if cmd=='gather':
        for k in args or jobs:gather(k)
    elif cmd=='schedule':schedule(*args)
    elif cmd=='evaluate':evaluate(*args)
    else:raise ValueError(cmd)
