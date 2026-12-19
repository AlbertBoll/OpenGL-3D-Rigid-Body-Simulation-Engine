"""Additional HDR controls using the camera traces and hashes of the prior residency campaign."""
from legacy_probe import *
import csv, math

def prepare(key):
    assert key in ('S','B')
    site=lab/('legacy'+key)
    doc=read(site/'record.json')
    directory=lab.parent/'gpu-residency'
    name='obsCandidateFinal'+key
    run=directory/'runs'/name
    ref=directory/(name+'.json')
    reference=read(ref)
    assert reference['scene']==sha(doc['scene']) and reference['project']==sha(doc['project'])
    frames=read(run/'views.json')
    saved=list(csv.reader((run/'motion.csv').open()))[1:]
    poses={}
    hashes={}
    for j,(name,row,digest) in enumerate(zip(frames,saved,reference['route'],strict=True)):
        assert row[:2]==['route',str(j)] and row[12:]==['1920','1080','16','2','4096']
        label='legacy'+name.lower()
        poses[label]=dict(position=list(map(float,row[3:6])),rotationXYZW=list(map(float,row[6:10])),
             fov=math.degrees(float(row[10])),ev=float(row[11]))
        hashes[label]=digest
    assert len(poses)==(9 if key=='S' else 14)
    poses['cafe']=poses['legacyshow']
    assert poses['legacyshow']==poses['legacyreturn']
    out=scratch('historical'+key)
    write(out/'poses.json',poses)
    write(out/'expected.json',dict(hashes=hashes,record=sha(ref),views=sha(run/'views.json'),
         trace=sha(run/'motion.csv'),inputs=sha(site/'record.json'),poses=sha(out/'poses.json')))
    print(key,len(hashes),'registered')

def inspect(tag,key,mode):
    import workspace, measure, numpy as np
    from inspection import verified_observer
    site=lab/('legacy'+key)
    cams=lab/('historical'+key)
    data=read(cams/'expected.json')
    assert sha(cams/'poses.json')==data['poses'] and sha(site/'record.json')==data['inputs']
    doc=read(site/'record.json')
    poses=read(cams/'poses.json')
    def profile(reset):
        before=workspace.lab
        try:
            workspace.lab=site
            prefs=site/'Home/AppData/Local/GEngine/Editor'
            assert prefs.resolve()==prefs
            for k,h in doc['settings'].items():
                assert sha(prior/k)==h
                shutil.copyfile(prior/k,prefs/k)
            return workspace.profile(False)
        finally:workspace.lab=before
    measure.profile=profile
    measure.measure(tag,mode,site.name,cams.name,','.join(data['hashes']))
    out=lab/tag
    probe=verified_observer(out)
    rows=list(csv.reader((out/'observed.csv').open()))
    assert [r[0] for r in rows]==list(data['hashes'])
    hashes={}
    for row in rows:
        k=row[0]
        v=poses[k]
        expected=[*v['position'],*v['rotationXYZW'],math.radians(v['fov']),v['ev']]
        assert row[1:6]==['1920','1080','4','16','4096'] and row[15]=='2' and row[-1]=='0'
        assert np.allclose(np.array(row[6:15],float),expected,rtol=1.e-7,atol=1.e-7)
        image=out/(k+'.fp16')
        assert image.stat().st_size==1920*1080*8
        hashes[k]=sha(image)
    assert 'Emissive sample replay' not in (out/'console.log').read_text(errors='replace')
    assert 'High Fidelity verified' in (out/'console.log').read_text(errors='replace')
    count=sum(h==data['hashes'][k] for k,h in hashes.items())
    print(key,count,'of',len(hashes),'resolved HDR frames bit exact')
    write(out/'reference.json',dict(probe=probe,expected=data,observed=hashes,exact=count,total=len(hashes)))
    assert hashes==data['hashes']

if __name__=='__main__':
    if sys.argv[1]=='prepare':
        for key in sys.argv[2:]:prepare(key)
    elif sys.argv[1]=='inspect':inspect(*sys.argv[2:])
    else:raise ValueError('expected prepare or inspect')
