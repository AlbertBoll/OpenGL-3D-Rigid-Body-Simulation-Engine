"""Freeze Gameplay's complete receiver topology before any production sampling."""
import place, sys, shutil
from pathlib import Path
from place import ROOT,W,G,HERE
m=place.setup()
import structure as st
from surface import sha,read,write,np,N,meta,plan
assert st.N==N==5208620 and W==st.W and G==st.geo
MiB=1<<20
TAG=np.uint32(1<<31)

def words(p,n,k='<u4'):
    return np.memmap(p,k,'r').reshape(-1,n)

def table(lanes,sizes):
    idx=st.directory(N,lanes)
    tab=np.empty((len(idx),3),'<u4')
    tab[:,:2]=idx[:,0,None]
    tab[:,2]=TAG|(idx[:,1]-np.uint32(idx.size+16))
    assert tab.size==sizes['directoryWords'] and len(lanes)==sizes['sides']
    w,h=sizes['level']
    assert w==4096 and (h-4)*w<len(lanes)<=h*w
    assert np.array_equal(np.flatnonzero(np.unpackbits(tab[:,0].copy().view('u1'),bitorder='little')),lanes)
    counts=np.array([i.bit_count() for i in range(256)],'u1')
    for k in range(0,len(lanes),131072):
        seg=lanes[k:k+131072]
        d=tab[seg>>5]
        low=d[:,0]&((np.uint32(1)<<(seg&31))-np.uint32(1))
        offset=counts[low.view('u1').reshape(-1,4)].sum(1,dtype='<u4')
        addr=np.arange(k,k+len(seg),dtype='<u4')
        expected=TAG|((addr//w)<<12)|(addr%w)
        # Compare the actual word the GLSL reader constructs to the explicit Day encoding.
        assert np.array_equal(d[:,2]+offset,expected)
    return tab

def coverage(out,pairs,roots):
    world=words(G/'world.f32',9,'<f4').reshape(-1,3,3)
    signed=np.zeros(2*N,bool)
    for r in meta['rows']:
        x=world[r['first']:r['first']+r['count']].astype(float)
        valid=np.any(np.cross(x[:,1]-x[:,0],x[:,2]-x[:,0])!=0.,axis=1)
        addr=2*(r['first']+np.flatnonzero(valid))
        signed[addr]=True
        if r['two']:signed[addr+1]=True
    assert np.array_equal(np.flatnonzero(signed),pairs[:,0])
    lanes=np.load(W/'planes/lanes.npy')
    assert np.all(signed[lanes>=0]) and np.all(lanes[roots[:,0]]<0)
    assert np.array_equal(roots[:,0],np.flatnonzero(signed&(lanes<0)))
    src=pairs[:,1]
    single=roots[:,1]>=TAG
    assert np.array_equal(pairs[src<TAG,0],roots[single,0])
    assert np.array_equal(src[src<TAG],roots[single,1]-TAG)
    assert np.all(roots[single,2]==1)
    # Verify the failed planar sheets explicitly entered the alternate true-triangle pass.
    blob,domain=m.data('d')
    fallback={}
    for sheet in (86415,101378):
        ids,_=m.unpack(blob,domain[sheet])
        addr=2*ids[:,0]+int(domain[sheet,4])
        assert signed[addr].all()
        fallback[str(sheet)]=dict(lanes=len(addr),panel=int((lanes[addr]>=0).sum()),alternate=int((lanes[addr]<0).sum()))
    cuts=roots[:,3]
    group=np.zeros(N*2,'u1')
    group[lanes>=0]=1
    group[roots[:,0]]=np.where(roots[:,1]>0,2,3)
    assert np.array_equal(group>0,signed)
    rows=[]
    for r in meta['rows']:
        q=slice(2*r['first'],2*(r['first']+r['count']))
        rows.append(dict(owner=r['owner'],material=r['material'],shape=r['shape'],id=r['materialId'],
                         front=np.bincount(group[q][::2],minlength=4),reverse=np.bincount(group[q][1::2],minlength=4)))
    write(out/'draws.json',dict(order=['not drawn','panel','region','base only'],rows=rows))
    return dict(panel=int((lanes>=0).sum()),region=int((roots[:,1]>0).sum()),baseOnly=int((roots[:,1]==0).sum()),
                draws=sha(out/'draws.json'),failedCDT=fallback,completeSingle=int(single.sum()),
                cutLanes=int((cuts>0).sum()),cuts=int(cuts.sum()),sideTotal=int(signed.sum()))

def build(out):
    proof=read(G/'source.json')
    size=proof['sizes']
    assert proof['sourceScene']==sha(G/'input.gescene') and proof['geometry']==sha(G/'meta.json')
    sources={}
    for name in place.stages:
        folder=W/name
        c=read(folder/'cost.json')
        assert c['code']==0 and not c['stop'] and c['minimum']['disk']>35<<30 and c['minimum']['device']>1260
        for p,h in read(folder/'outputs.json').items():assert sha(W/p)==h,p
        sources[name]=sha(folder/'outputs.json')
    write(out/'stages.json',sources)
    ref=W/'secondary2'
    pairs=words(ref/'direct.bin',2)
    roots=words(W/'cells/roots.bin',5)
    stats=coverage(out,pairs,roots)
    tab=table(pairs[:,0],size)
    tab.tofile(out/'linear.bin')
    print('Addresses',stats,flush=True)
    # No site omission (even single leaves) and no signal-dependent topology.
    rec=st.grid(out,W/'grid',W/'cells',int(tab.size),None)
    metaBytes=40+(G/'input.gescene').stat().st_size+sum(36+len(uri.encode('utf8')) for uri in proof['inputs'])+60*len(meta['rows'])
    assert metaBytes<16*MiB
    base=size['implicit']
    depth=size['depth']
    high=rec['totalBytes']-88
    assert base+depth<=256*MiB and high>0
    # Conservative device envelope: no credit for removing preview or GERV, use
    # the lower of both measured G1 Gameplay limits. The original smaller cap
    # also prevents two complete legacy sets from being live simultaneously.
    old=W.parent/'gameplay-g1/finalEditor'
    memory=(old/'opening.csv').read_text()
    assert 'memory,request,5552927301,5552927301,4675250789,0' in memory
    baseline=min(2440*MiB,8192*MiB-5552927301)
    peak={'legacyConservative':2*(base+depth)+high+2*MiB,'dualSurface':base+depth+2*high+2*MiB}
    room=baseline-max(peak.values())
    rec.update(base=base,depth=depth,high=high,descriptor=metaBytes,baseFile=base+metaBytes,
               baseline=baseline,forecastFree=room,peak=peak,source=sha(G/'source.json'),
               offset=tab.size,lanes=len(pairs),direct=sha(ref/'direct.bin'),
               coverage=stats,linear=sha(out/'linear.bin'),stages=sha(out/'stages.json'),driver=sha(Path(__file__)),
               topology=sha(Path(st.__file__)),planes=sha(W/'planes/plan.json'))
    write(out/'structure.json',rec)
    print('Actual bytes',base,high,depth,'forecast',room/MiB,'MiB',flush=True)
    assert room>1260*MiB

def positions(cfg):
    ref=W/'secondary2'
    layout=read(cfg)
    pairs=words(ref/'direct.bin',2)
    cell=W/'cells'
    roots=words(cell/'roots.bin',5)
    data=words(cell/'sites.bin',6,'<f4')
    assert len(data)==roots[:,2].sum()==layout['tree'][5]
    archive=words(W/'rescue/sites.bin',6,'<f4')
    order=np.memmap(cell/'prior.bin','<i4','r')
    assert len(order)==len(data)
    head=0
    for j in range(0,len(data),131072):
        k=order[j:j+131072]
        take=k>=0
        end=head+int(take.sum())
        assert np.array_equal(k[take],np.arange(head,end)) and np.array_equal(data[j:j+len(k)][take],archive[head:end])
        head=end
    assert head==len(archive)
    base=words(ref/'samples.bin',6,'<f4').copy()
    rows=np.fromfile(W/'outerscan/outside.bin','<u4').reshape(-1,9)
    flag=np.fromfile(W/'outerscan/solid.bin','u1')
    for r in meta['rows']:assert np.all(flag[r['start']:r['start']+r['count']]==int(r['opaque'] and not r['two']))
    extra=pairs[pairs[:,1]>=TAG]
    assert np.array_equal(extra[:,1]-TAG,np.arange(len(base)))
    ids=rows[:,0]
    assert np.all(np.diff(ids.astype('i8'))>0) and np.all(flag[rows[:,2]])
    taps=rows[:,3:].view('<f4')
    assert np.array_equal(extra[ids,0],rows[:,1]) and np.array_equal(base[ids,3:],taps[:,3:])
    assert np.any(taps!=base[ids],axis=1).all()
    base[ids]=taps
    for label,value,src,tags in [('cellplan',data,cell/'sites.bin',dict(inherited=head,added=len(data)-head)),
        ('baseplan',base,ref/'samples.bin',dict(moved=len(ids),index=sha(W/'outerscan/outside.bin')))]:
        (W/label).mkdir()
        plan(W/label,value,original=sha(src),layout=sha(cfg),**tags)

if __name__=='__main__':
    assert shutil.disk_usage(W).free>(40<<30)+490*MiB
    if sys.argv[1]=='topology':
        out=W/'topology'
        out.mkdir()
        build(out)
    elif sys.argv[1]=='positions':positions(W/'topology/structure.json')
    else:raise ValueError(sys.argv)
