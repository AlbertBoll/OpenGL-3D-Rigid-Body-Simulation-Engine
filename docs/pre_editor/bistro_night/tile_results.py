"""Check independent GPU timestamps, draw signatures and linear and display samples."""
from paths import *
from timing import records
from bisect import bisect_right
import numpy as np

def taps(p):
    passes={}
    for row in records(p/'passes-1.csv'):
        if row[2] not in ('opaque','masked'):continue
        assert row[10]=='1'
        passes.setdefault(int(row[0]),{})[row[2]]=int(row[5])
    return {key:(r['opaque'],r['masked']) for key,r in passes.items() if len(r)==2}

def delta(a,b,ext,dtype):
    def image(p):
        assert p.stat().st_size==1920*1080*4*np.dtype(dtype).itemsize
        t=np.fromfile(p,dtype).reshape(-1,4).astype('f')
        assert np.isfinite(t).all() and t.min()>=0
        return t
    src,dst=a.with_suffix(ext),b.with_suffix(ext)
    diff=np.abs(image(src)-image(dst))
    each=diff.max(axis=1)
    visible=int(np.count_nonzero(each>=2)) if ext=='.rgba' else None
    return dict(original=sha(src),candidate=sha(dst),max=float(each.max()),mean=float(diff.mean(dtype='d')),
                channels=int(np.count_nonzero(diff)),pixels=int(np.count_nonzero(each)),displayAtLeast2=visible)

def quality(p,ref):
    assert (ref/'observed.csv').read_bytes()==(p/'observed.csv').read_bytes()
    keys=[r[0] for r in records(p/'observed.csv')]
    assert keys[0]=='cafe' and keys[-1]=='return' and len(keys)==int((p/'complete.txt').read_text())
    assert read(ref/'run.json')['config']==read(p/'run.json')['config']
    assert all(read(k/'exit.json')['rc']==0 for k in (ref,p))
    differences={}
    for k in keys:
        differences[k]={e:delta(ref/k,p/k,'.'+e,fmt) for e,fmt in [('fp16','<f2'),('rgba','u1')]}
    for ext in ('.fp16','.rgba'):
        assert sha(p/('cafe'+ext))==sha(p/('return'+ext))
    return differences

def summary(tag,baseline,diagnostic,*extra):
    out=scratch(tag)
    ref=lab/baseline
    p=lab/diagnostic
    profile=read(p/'run.json')['mode']
    info=read(lab/profile/'metadata.json')
    assert all(sha(k)==v for k,v in info['inputs'].items())
    assert sha(lab/profile/'Release/assets/Shaders/pbr_cascade_shadow.frag')==info['fragment']==read(p/'run.json')['frag']
    images={k:quality(lab/k,ref) for k in (diagnostic,*extra)}
    keys=list(images[diagnostic])
    for name,views in images.items():
        for field in ('fp16','rgba'):
            print(name,field,'max',max(v[field]['max'] for v in views.values()),
                  'pixels',sum(v[field]['pixels'] for v in views.values()),flush=True)
    raw=list(records(p/'probe-gpu.csv'))
    clock=[tuple(map(int,r)) for r in list(records(p/'passes-1.csv.clock.csv'))[1:]]
    starts=[row[1] for row in clock]
    def containing(tick):
        i=bisect_right(starts,tick)-1
        assert 0<=i<len(starts) and starts[i]<=tick<=clock[i][2]
        return clock[i][0]
    seq=[containing(int(r[0])) for r in raw]
    assert np.all(np.diff(seq)==1)
    draws=taps(p)
    # The load can submit redundant first and last frames. Identify the
    # unique 2-frames-per-pose run by all successive changes in draw counts.
    def blocks(rows):
        for i in range(1,len(rows)-2*len(keys)+1):
            segment=rows[i:i+2*len(keys)]
            if all(left==right for left,right in zip(segment[::2],segment[1::2])) and len(set(segment[::2]))==len(keys)-1 and segment[0]==segment[-1]:
                yield i
    lineup=[draws[k] for k in seq]
    start,=blocks(lineup)
    signature=lineup[start:start+2*len(keys)]
    reference=taps(ref)
    matches=[k for k in reference if all(reference.get(k+i)==v for i,v in enumerate(signature))]
    assert len(matches)==1
    labels='reflectionIO mirror quadratureConstant traversal noOmissionsReflection emitterIO indirect noBoundary noOmissionsLighting'.split()
    results={}
    for i,key in enumerate(keys):
        row=start+2*i+1
        durations=[int(x)/1.e6 for x in raw[row][1:]]
        assert len(durations)==len(labels) and min(durations)>0
        results[key]=dict(frame=seq[row],qpc=int(raw[row][0]),originalFrame=matches[0]+2*i+1,draws=lineup[row],
                          ms=dict(zip(labels,durations)))
        print(key,*(round(x,2) for x in durations))
    write(out/'report.json',dict(quality=images,passes=results,baseline=baseline,diagnostic=diagnostic,
        hashes={k.name:sha(k) for k in p.iterdir() if k.suffix in ('.csv','.json','.txt')}))
if __name__=='__main__':summary(*sys.argv[1:])
