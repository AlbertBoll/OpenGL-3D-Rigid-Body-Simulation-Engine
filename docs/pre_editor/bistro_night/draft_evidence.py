"""Report movement in world units and confirm that the stale save only changed the private scene."""
from paths import *
import csv,numpy as np
def check(label,run,other,other_run,tag):
    out=scratch(tag)
    report={}
    for key,trial in [(label,run),(other,other_run)]:
        p=lab/trial
        draft=lab/('draft'+key)
        r=read(draft/'record.json')
        assert all(sha(k)==h for k,h in r['hashes'].items())
        c=read(draft/'change.json')
        assert sha(r['scene'])==c['saved']
        rows=list(csv.reader((p/'observed.csv').open()))
        assert [x[0] for x in rows]==['cafe','cammove','camback','move','back']
        assert all(row[1:5]==['1920','1080','4','16'] and row[20]=='0' for row in rows)
        assert all(row[14:18]==['8','3','1591','1'] for row in rows[:3])
        assert all(row[16:18]==['0','0'] for row in rows[3:])
        assert rows[3][14:16]==['0','1']
        if key==other:assert rows[4][14:16]==['0','1']
        data=np.fromfile(p/'back.rgba',np.uint8).reshape(-1,4)[:,:3]
        report[key]=dict(pins={f:sha(p/f) for f in ('run.json','observed.csv','save.txt','back.rgba')},
            moved=c['changes'],saved=sha(r['scene']),camera=rows[0][14:19],movedExposure=rows[3][14:19],
            savedExposure=rows[4][14:19],anyMax=float((data.max(-1)==255).mean()),allMax=float((data.min(-1)==255).mean()),
            samePreview=sha(p/'move.rgba')==sha(p/'back.rgba'))
    paths=[lab/'rigged',lab/('Edit'+label)]
    a,b=[read(d/'inputs/emitters.json') for d in paths]
    x,y=[read(d/'mesh/mesh.json') for d in paths]
    assert x['counts']==y['counts'] and x['rows']==y['rows'] and x['mats']==y['mats']
    assert len(a)==len(b)==132 and x['sha']!=y['sha']
    # A connected-component survey can permute two bulbs of the same
    # material when they move. Bind them to the actual triangle sets.
    n=x['count']
    first,second=[np.memmap(p/'inputs/objects.bin','<u4','r',offset=12+4*n,shape=n) for p in paths]
    source=np.flatnonzero(first!=0xffffffff)
    ids=np.unique((first[source].astype('u8')<<32)|second[source])
    order=ids&0xffffffff
    assert np.array_equal(ids>>32,np.arange(len(a))) and np.array_equal(np.sort(order),np.arange(len(b)))
    assert np.array_equal(first==0xffffffff,second==0xffffffff)
    changes=np.array([b[i]['center'] for i in order])-np.array([t['center'] for t in a])
    changed=np.linalg.norm(changes,axis=1)>1.e-4
    owned=np.unique(np.concatenate([first[r['first']:r['first']+r['count']] for r in x['rows']
                                   if r['owner']=='f2558a041e6ebad2']))
    assert np.array_equal(owned[owned!=0xffffffff],np.flatnonzero(changed))
    assert changed.any() and np.allclose(changes[changed],[.512,0,0],atol=1.e-5)
    report['geometry']=dict(counts=x['counts'],draws=len(x['rows']),
        moved=changes[changed],stable=int((~changed).sum()),changed=np.flatnonzero(changed),
        pins={key:[sha(p/key) for p in paths] for key in ('mesh/mesh.json','inputs/objects.bin','inputs/textures.bin')})
    print([report[v]['anyMax'] for v in (label,other)],report[other]['samePreview'],report['geometry']['changed'])
    write(out/'results.json',report)
if __name__=='__main__':check(*sys.argv[1:])
