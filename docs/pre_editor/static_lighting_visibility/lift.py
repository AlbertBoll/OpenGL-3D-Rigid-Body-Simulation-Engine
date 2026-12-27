"""Camera-independent site census. Tie every primary site to the original owner faces."""
from lab import run
from sheets import data,unpack
from common import *
import csv
dtype=np.dtype([('id','<u4'),('owner','<u4'),('blocker','<u4'),('height','<f4'),('gap','<f4'),('proposal','<f4',(3,))])
def groups(plan,dest):
    p=L/plan
    cfg=read(p/'plan.json')
    pts=p/'sites.npy'
    a=np.load(pts,mmap_mode='r')
    assert a.dtype==np.float32 and a.shape[1]==6 and a.flags.c_contiguous
    assert sha(pts)==cfg.get('siteFile',cfg.get('sites'))
    count=0
    if 'parts' in cfg:
        file=L/cfg['parts']/'roots.bin'
        assert sha(file)==cfg['files']['roots.bin']
        rows=np.memmap(file,'<u4','r').reshape(-1,5)
        records=rows[:,:3].copy()
        records[:,0]=rows[:,2]
        records[:,1]=1
        records[:,2]=rows[:,0]//2
        assert np.all((rows[:,1]!=0)==(records[:,0]>0))
        records=records[records[:,0]>0]
        count=int(records[:,0].sum())
        with dest.open('xb') as out:records.tofile(out)
    else:
        geo=cfg['geo'][0]
        order=np.load(p/'order.npy')
        assert sha(p/'order.npy')==cfg['order']
        name=L/cfg['support']/'summary.csv'
        assert sha(name)==cfg['source']['summary.csv']
        table=np.loadtxt(name,skiprows=1,delimiter=',',usecols=range(3),dtype=int)[order]
        assert sha(L/(geo+'Domains')/'patches.bin')==read(L/cfg['mesh']/'rec.json')['domainHash']
        blob,info=data(geo)
        with dest.open('xb') as out:
            for j,_,n,*_ in table:
                if not n:continue
                faces,_=unpack(blob,info[j])
                out.write(struct.pack('<II',n,len(faces)))
                out.write(faces[:,0].tobytes())
                count+=n
    assert count==len(a)
    return cfg['geo'],pts,count
def audit(tool,plan,tag):
    d=output(tag+'Input',128<<20)
    path=d/'owners.bin'
    geo,pts,count=groups(plan,path)
    record=read(L/tool/'recipe.json')
    assert record['sha']==sha(D/'lift.cpp') and record['headers']['geometry.h']==sha(D/'geometry.h')
    run(tool,geo,tag,str(path),str(pts),str(count))
    out=L/tag
    byKind={k:int(v) for k,v in next(csv.DictReader((out/'counts.csv').open())).items()}
    r=np.fromfile(out/'risk.bin',dtype=dtype)
    assert byKind['sites']==count and len(r)==sum(byKind[x] for x in ['unknown','passed','touch','clip'])
    assert (np.diff(r['id'].astype(int))>0).all() and r['id'].max()<count
    ok=r['owner']!=0xffffffff
    assert np.count_nonzero(~ok)==byKind['unknown']
    write(out/'summary.json',dict(plan=plan,inputs=[sha(L/plan/'plan.json'),sha(path),sha(pts)],
           tool=record,script=sha(D/'lift.py'),data=sha(out/'risk.bin'),counts=byKind,
           microns=np.percentile(r['gap'][ok]*1.e6,[0,1,5,10,25,50,75,95,100])))
if __name__=='__main__':audit(*sys.argv[1:])
