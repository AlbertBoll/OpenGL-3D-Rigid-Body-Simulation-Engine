"""Report supported signed paths and finite obstructions with their original draw owners."""
from pathlib import Path
from collections import Counter
import numpy as np,csv,json,sys
from layout_input import W,read,put,sha,pin

def load_queries(label,ref='query02'):
    d=W/label
    for key,h in read(d/'files.json').items():pin(d/key,h)
    spec=read(W/ref/'record.json')
    pin(d/'query.bin',spec['query'])
    pin(W/ref/'pixels.bin',spec['pixels'])
    q=np.fromfile(d/'query.bin','<u4').reshape(-1,3)
    xy=np.fromfile(W/ref/'pixels.bin','<f4').reshape(-1,3)
    r=np.fromfile(d/'result.bin','<u4').reshape(-1,7)
    assert len(r)==len(q)==len(xy)==spec['rows']
    assert np.allclose(r[:,4:].view('<f4').sum(1),1.,atol=1.e-5)
    return d,spec,q,xy,r

def report(label):
    d,s,q,xy,r=load_queries(label)
    rows=read(W/'dgeo/meta.json')['rows']
    ends=np.cumsum([t['count'] for t in rows])
    iv=np.searchsorted(ends,q[:,0]>>1,side='right')
    labels=s['labels']
    def mat(i):
        return 'fixture' if i>=349 else rows[i]['material']
    cells={}
    for j,name in enumerate(labels):
        w=xy[:,0]==j
        cells[name]=dict(receivers=int(w.sum()),reverse=int((q[w,0]&1).sum()),kinds=np.bincount(r[w,0],minlength=4))
    material={mat(i) for i in range(len(rows))}
    materials={}
    for key in sorted(material):
        sel=np.array([mat(i)==key for i in range(len(rows))])[iv]
        if sel.any():materials[key]=dict(receivers=int(sel.sum()),reverse=int((q[sel,0]&1).sum()),kinds=np.bincount(r[sel,0],minlength=4))
    problems=Counter()
    pairs=Counter()
    bad=np.zeros(len(q),bool)
    with (d/'failures.csv').open() as f:
        for row in csv.DictReader(f):
            i=int(row['row'])
            a=iv[i]
            b=int(np.searchsorted(ends,int(row['blocker']),side='right'))
            bad[i]=True
            assert int(row['lane'])==q[i,0]
            problems[(labels[int(xy[i,0])],row['kind'],'self' if a==b else 'cross')]+=1
            pairs[f'{a} {mat(a)} -> {b} {mat(b)}']+=1
    out=dict(labels=cells,materials=materials,failedSegments=sum(pairs.values()),
             failedReceivers=int(bad.sum()),failures={' '.join(k):n for k,n in problems.items()},drawPairs=pairs)
    out['paths']=int((r[:,4:].view('<f4')>0).sum())
    out['records']=sha(d/'files.json')
    out['witness']={}
    for key,points in s['patches'].items():
        for x,y in points:
            use=(xy[:,0]==labels.index(key))&(np.floor(xy[:,1])==x)&(np.floor(xy[:,2])==y)
            out['witness'][f'{key} {x} {y}']=[dict(index=int(i),lane=int(q[i,0]),draw=int(iv[i]),material=mat(iv[i]),kind=int(r[i,0]),
                ids=r[i,1:4],weight=r[i,4:].view('<f4'),blocked=bool(bad[i])) for i in np.flatnonzero(use)]
    put(d/'summary.json',out)
    print('paths',out['paths'],'blocked',out['failedSegments'],'receivers',out['failedReceivers'])
    print(problems.most_common(18))
    print(pairs.most_common(15))
    print({k:len(v) for k,v in out['witness'].items()})
if __name__=='__main__':report(sys.argv[1])
