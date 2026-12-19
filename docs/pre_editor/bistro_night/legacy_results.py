"""Compare the timed stationary window of matched ordinary Release runs and the display capture."""
from legacy_probe import *
from timing import summary,records
from PIL import Image
import numpy as np, collections, csv
def record(p,n=600):
    pair=read(p/'pair.json')
    key=pair['key']
    source=lab/('legacy'+key)/'record.json'
    assert pair['project']==sha(source) and pair['control']==sha(old/'baseline.json')
    doc=read(source)
    start=read(p/'run.json')
    assert doc['hashes']=={k:sha(k) for k in doc['hashes']}
    assert pair['settings']==doc['settings']
    assert start['exe']==(read(old/'baseline.json')['exe'] if pair['which']=='intake' else sha(editor))
    assert 'Emissive sample replay' not in (p/'console.log').read_text(errors='replace')
    assert start['mode']=='ordinary' and start['config']==sha(doc['project'])
    assert read(p/'exit.json')['rc']==0
    marks=list(records(p/'opening.csv'))
    enabled=next(float(r[2]) for r in marks if r[:2]==['mark','input-enabled'])
    assert pair['runner']==sha(here/'measure.py') and pair['script']==sha(here/'legacy_probe.py')
    screen=read(p/'maximized.json')
    assert screen['pid']==start['pid'] and (screen['width'],screen['height'])==(2560,1360)
    assert screen['seconds']<enabled/1000.
    resizes=[r for r in marks if r[0]=='resize']
    assert resizes and resizes[-1][2:4]==['1514','707']
    size=next(r[-3:] for r in reversed(marks) if r[0]=='preview')
    assert size==['1920','1080','4']
    epoch=next(r for r in marks if r[0]=='scene-cache')
    hz=int(epoch[5])
    first=int(epoch[4])+2*hz
    clock=[tuple(map(int,r)) for r in list(records(p/'passes-1.csv.clock.csv'))[1:] if int(r[1])>=first][:n+1]
    assert len(clock)==n+1 and all(f[-1]==hz for f in clock)
    assert np.all(np.diff([f[0] for f in clock])==1)
    intervals=np.diff([f[1] for f in clock])*1000./hz
    assert min(intervals)>0
    expected={r[0] for r in clock[:-1]}
    draws=collections.defaultdict(list)
    timers=collections.defaultdict(list)
    query=collections.Counter()
    for entry in records(p/'passes-1.csv'):
        if entry[0]=='frame' or int(entry[0]) not in expected:continue
        assert entry[10]=='1'
        label=entry[2]
        draws[label].append(int(entry[5]))
        query[entry[8]]+=1
        if entry[8]=='available':timers[label].append(int(entry[9])*1.e-6)
    assert len(draws['opaque'])==n and min(draws['opaque'])>0
    ledger={k:int(v) for k,v in next(csv.DictReader((p/'gpu-memory.csv').open())).items()}
    assert ledger['liveAtExit']==ledger['refusals']==0
    board=np.array([list(map(int,row[1:4])) for row in list(records(p/'board.csv'))[1:] if len(row)==7],np.int64)
    assert len(board)>0 and min(board[:,1])>=1024
    ram=list(records(p/'wddm.csv'))
    wddm=dict(zip(ram[0][1:],np.array([r[1:] for r in ram[1:]],dtype=np.int64).max(0)))
    return dict(binary=start['exe'],profile=pair,project=start['config'],entryMs=enabled,n=n,hz=hz,
        first=clock[0][0],last=clock[-1][0],fps=1000./intervals.mean(),frameMS=summary(intervals),
        over16ms=int((intervals>1000/60).sum()),over33ms=int((intervals>1000/30).sum()),
        gpuMS={k:summary(v) for k,v in timers.items()},states=query,draws={k:summary(v) for k,v in draws.items()},
        ledger=ledger,wddm=wddm,peakMiB=int(max(board[:,0])),minFreeMiB=int(min(board[:,1])),
        maxC=int(max(board[:,2])),pins={k.name:sha(k) for k in p.iterdir() if k.is_file()})


def delta(a,b,which):
    with Image.open(a/which) as before, Image.open(b/which) as after:
        assert before.size==after.size==(2560,1360)
        # Compare the whole 16:9 image between the black letterbox bars,
        # including the toolbar, plus the full window as a separate control.
        def measure(area):
            x=np.array(before.crop(area).convert('RGB'),dtype=np.int16)
            y=np.array(after.crop(area).convert('RGB'),dtype=np.int16)
            assert x.std()>15 and y.std()>15
            d=abs(x-y)
            worst=d.max(2)
            return dict(count=worst.size,changed=int((worst>0).sum()),over1=int((worst>1).sum()),
                max=int(worst.max()),mae=float(d.mean()),reference=hashlib.sha256(x.tobytes()).hexdigest(),
                candidate=hashlib.sha256(y.tobytes()).hexdigest())
        return dict(view=measure((601,90,1857,797)),window=measure((0,0,2560,1360)))

def compare(tag,*pairs):
    out=scratch(tag)
    log={}
    results=[]
    old_runs={}
    for spec in pairs:
        a,b=spec.split(',')
        for name in [a,b]:
            assert name.isalnum()
            if name not in log:log[name]=record(lab/name)
        left,right=log[a],log[b]
        x,y=left['profile'],right['profile']
        assert x['which']=='intake' and y['which']=='installed'
        for field in ['control','project','key','settings','script','runner']:assert x[field]==y[field]
        for field in ['project','n','hz']:assert left[field]==right[field]
        key=x['key']
        assert left['binary']!=right['binary']
        data=dict(scene=key,intake=a,installed=b,
            fps=[left['fps'],right['fps']],fpsDeltaPct=100*(right['fps']/left['fps']-1),
            cost=[left['gpuMS']['opaque']['mean'],right['gpuMS']['opaque']['mean']],
            peak=[left['peakMiB'],right['peakMiB']],room=[left['minFreeMiB'],right['minFreeMiB']],
            pools={k:int(right['ledger'][k]-v) for k,v in left['ledger'].items() if right['ledger'][k]!=v},
            images={f:delta(lab/a,lab/b,f+'.png') for f in ['workspace','maximized']})
        data['drawMismatch']=[k for k in sorted(set(left['draws'])|set(right['draws']))
            if left['draws'].get(k)!=right['draws'].get(k)]
        results.append(data)
        print(a,b,'FPS, opaque GPU ms, peak board MiB',data['fps'],data['cost'],data['peak'],
            'memory delta',data['pools'],'draws changed',data['drawMismatch'],
            'full view differences',[(f,*(d['view'][v] for v in ['changed','max','mae'])) for f,d in data['images'].items()],flush=True)
        if key in old_runs:
            data['repeat']={f:delta(lab/old_runs[key],lab/a,f+'.png') for f in data['images']}
        else:old_runs[key]=a
    write(out/'report.json',dict(pairs=results,runs=log,analysis=sha(__file__)))
if __name__=='__main__':compare(*sys.argv[1:])
