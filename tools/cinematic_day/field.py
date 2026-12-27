"""Prepare full material transport, verify individual solver blocks and assemble linear SH."""
from surface import *
import hashlib

def closure():
    proof=read(geo/'admitted.json')
    root=ROOT/'runtime/DayCinematic'
    current=root/'Assets/Scenes/Sponza Day Cinematic.gescene'
    assert sha(geo/'input.gescene')==proof['sourceScene']
    if sha(current)!=proof['sourceScene']:
        # Retain the last verified live package during contact refinement.
        # Inspect the descriptor, not modification times. A changed scene
        # cannot reuse a solve or trigger a replacement.
        bindings=[read(p) for p in W.glob('bind*/installed.json') if p.parent.name[4:].isdigit()]
        pin=sha(current)
        matches=[b for b in bindings if b['scene']==pin]
        assert len(matches)==1
        bound=matches[0]
        assert sha(current)==bound['scene'] and sha(W/bound['package']/'package.json')==bound['record']
        old=read(W/bound['package']/'package.json')
        assert old['source']==proof['sourceScene'] and old['scene']==bound['scene']
        assert old['files']==bound['files']
        for name,pin in bound['files'].items():
            dest=root/'Assets'/('Reflection Visibility' if name.endswith('.gerv') else 'Directional Lightmaps')/name
            assert dest.samefile(W/'reflection/depth.gerv' if name.endswith('.gerv') else W/bound['package']/name)
            assert sha(dest)==pin
    for uri,pin in proof['inputs'].items():
        assert uri.startswith('project://Assets/') and sha(root/uri[10:])==pin,uri
    assert sha(W.parent/'sponza-cinematic/jobs/scene-day-final/Sponza Day Cinematic.blend')==proof['blend']
    assert sha(geo/'world.f32')==meta['world']
    assert sha(W.parent/'cinematic-2a/jobs/source02/day.json')==proof['source']
    return proof

def prepare(out,job,layout):
    profile=read(W/layout/'structure.json')
    proof=closure()
    assert profile['source']==sha(geo/'admitted.json')
    assert profile['forecastFree']>max(1260<<20,proof['reserve'])
    assert read(W/'probe01/cost.json')['minimum']['device']>=1260
    assert profile['planes']==sha(W/'planes/plan.json')
    assert sha(W/profile['secondary']/'direct.bin')==profile['direct']
    assert all(sha(W/layout/f)==digest for f,digest in profile['files'].items())
    assert job in ('regions','base')
    sites=W/profile['cells']/'sites.bin' if job=='regions' else W/profile['secondary']/'samples.bin'
    data=np.memmap(sites,'<f4','r').reshape(-1,6)
    if job=='regions':
        roots=np.memmap(W/profile['cells']/'roots.bin','<u4','r').reshape(-1,5)
        assert len(data)==roots[:,2].sum() and not np.any(np.diff(roots[:,0].astype('i8'))<=0)
        archive=np.memmap(W/'rescue/sites.bin','<f4','r').reshape(-1,6)
        order=np.memmap(W/profile['cells']/'prior.bin','<i4','r')
        assert len(order)==len(data)
        nextid=0
        for j in range(0,len(data),131072):
            k=order[j:j+131072]
            take=k>=0
            old=archive[nextid:nextid+int(take.sum())]
            assert np.array_equal(k[take],np.arange(nextid,nextid+len(old)))
            assert np.array_equal(data[j:j+131072][take],old)
            nextid+=len(old)
        assert nextid==len(archive)
    else:
        picks=np.memmap(W/profile['secondary']/'direct.bin','<u4','r').reshape(-1,2)
        at=picks[:,1]
        assert np.array_equal(at[at>=2**31]-np.uint32(1<<31),np.arange(len(data)))
    plan(out,data,original=sha(sites),layout=sha(W/layout/'structure.json'),job=job)

def verify(job,segments,imperfect=False):
    folder=W/job
    p=read(folder/'plan.json')
    assert sha(folder/'sites.npy')==p['sites'] and p['geometry']==meta['world']
    origin=0
    latest=None
    identity=None
    for key in segments.split('+'):
        log=W/key
        cfg=read(log/'start.json')
        assert cfg['plan']==job and cfg['sites']==p['sites'] and cfg['inputs']==sha(geo/'admitted.json')
        assert cfg['geometry']==sha(geo/'meta.json') and cfg['scene']==read(geo/'admitted.json')['blend']
        assert cfg['block']==8192 and cfg['rays']==2048 and cfg['seed']==p.get('sensorSeed',31397) and cfg['first']==origin
        profile={k:cfg[k] for k in ['settings','device','driver','seed','rays','batch']}
        assert identity is None or profile==identity
        identity=profile
        begin=origin
        with (log/'timing.csv').open() as fp:
            for entry in csv.DictReader(fp):
                first=int(entry['first'])
                n=int(entry['count'])
                path=log/(str(first)+'.f32')
                assert first==origin and n==min(8192,cfg['until']-first) and sha(path)==entry['sha256']
                a=np.fromfile(path,'<f4').reshape(-1,30)
                assert len(a)==n and np.isfinite(a).all() and (a[:,:3]>=0).all() and (a[:,27:]>=0).all()
                origin+=n
                yield first,a
        if (log/'done.json').is_file():
            assert origin==cfg['until'] and read(log/'done.json')['paths']==(origin-begin)*cfg['rays']
            assert read(log/'cost.json')['code']==0
        else:
            # A pressure stop may leave complete, individually hashed blocks.
            # Preserve them. Restart only from the first missing block.
            assert imperfect and origin%8192==0
        latest=key
    assert latest is not None and origin==p['count']

def gather(out,job,segments):
    p=read(W/job/'plan.json')
    n=p['count']
    q=np.empty(n,'<f4')
    tails=np.empty(n,'<f4')
    rel=np.empty(n,'<f4')
    high=0.
    bright=[]
    with (out/'solved.bin').open('xb') as f:
        for j,z in verify(job,segments,True):
            s=slice(j,j+len(z))
            q[s]=z[:,27]
            tails[s]=z[:,29]
            rel[s]=z[:,28]/np.maximum(.0001,z[:,27])
            high=max(high,float(abs(z[:,:27]).max()))
            bad=np.flatnonzero((z[:,29]>1.)&(z[:,29]>.9*z[:,27]))
            bright.extend([int(j+i),float(z[i,27]),float(z[i,29])] for i in bad)
            z.tofile(f)
    ranks=[0,1,10,25,50,75,90,95,99,99.9,99.99,100]
    stats=dict(sites=p['sites'],job=job,segments=segments,paths=2048*n,count=n,maximumSH=high,
               ranks=ranks,Y=np.percentile(q,ranks),peak=np.percentile(tails,ranks),dispersion=np.percentile(rel,ranks),
               rare=bright,solved=sha(out/'solved.bin'),
               timing={k:sha(W/k/'timing.csv') for k in segments.split('+')})
    write(out/'result.json',stats)
    print(job,n,high,'ranks',stats['Y'],'dominant',len(bright),'max path',tails.max(),flush=True)

def solved(label):
    p=W/label
    doc=read(p/'result.json')
    prefix=p
    supplement=doc.get('supplement')
    if supplement:
        prefix=W/supplement['original']
        assert sha(prefix/'result.json')==supplement['record']
        anchor=read(prefix/'result.json')
        assert all(anchor[k]==doc[k] for k in ('job','sites','count','solved'))
    raw=prefix/'solved.bin'
    assert sha(raw)==doc['solved']
    data=np.memmap(raw,'<f4','c' if supplement else 'r').reshape(-1,30)
    if supplement:
        assert sha(p/'averages.npz')==supplement['averages']
        with np.load(p/'averages.npz') as joined:
            ids=joined['index']
            assert np.array_equal(data[ids],joined['original'])
            assert len(np.unique(ids))==len(ids)==supplement['count']
            data[ids]=joined['combined']
    sites=W/doc['job']/'sites.npy'
    assert sha(sites)==doc['sites']
    moved=supplement and supplement.get('relocated')
    xyz=np.load(sites,mmap_mode='c' if moved else 'r')
    if moved:
        placement=W/supplement['contact']/'sites.npy'
        assert sha(placement)==supplement['placement']
        with np.load(p/'averages.npz') as joined:
            ix=joined['moved']
            changed=joined['placement']
            assert len(ix)==len(np.unique(ix))==moved and np.isin(ix,ids).all()
            assert np.array_equal(changed,np.load(placement,mmap_mode='r'))
            assert np.array_equal(xyz[ix,3:],changed[:,3:])
            xyz[ix]=changed
    assert len(data)==len(xyz)==doc['count']
    return data,xyz

if __name__=='__main__':
    dict(prepare=prepare,gather=gather)[sys.argv[2]](Path(sys.argv[1]),*sys.argv[3:])
