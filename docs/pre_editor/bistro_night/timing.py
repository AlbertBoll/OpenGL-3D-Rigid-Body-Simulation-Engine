"""Report observed intervals. frame_study.assess checks both mandatory 30 FPS workloads."""
from paths import *
import csv,re,collections,numpy as np
def summary(x):
    q=np.percentile(x,[0,50,95,99,100])
    return dict(zip(('min','median','p95','p99','max'),q))|dict(n=len(x),mean=float(np.mean(x)))
def records(p):
    with p.open(newline='') as f:yield from csv.reader(f)
def usage(p):
    marks=list(records(p/'opening.csv'))
    enabled=next(float(r[2]) for r in marks if r[:2]==['mark','input-enabled'])
    descriptor=next(r for r in reversed(marks) if r[0]=='preview')
    assert descriptor[-3:]==['1920','1080','4']
    r=read(p/'run.json')
    done=read(p/'exit.json')
    assert done['rc']==0 and done['end'] is not None
    log=(p/'console.log').read_text(errors='replace')
    stats=next(csv.DictReader((p/'gpu-memory.csv').open()))
    ledger={k:int(v) for k,v in stats.items()}
    assert ledger['liveAtExit']==ledger['refusals']==0
    assert 'Directional lightmap bound 1591 static draws' in log
    m=re.search(r'High Fidelity verified (\d+) GPU bytes in 3 stores\. Transfer peak (\d+)\. Available (\d+) before and (\d+) after\. Reserve (\d+)\. Total live lighting (\d+)',log)
    assert m and int(m[5])==2**30
    lighting={k:int(v) for k,v in zip(('companion','transferPeak','before','after','reserve','total'),m.groups())}
    assert lighting['total']==ledger['environment']
    raw=list(records(p/'board.csv'))[1:]
    board=np.array([list(map(int,row[1:4])) for row in raw if len(row)==7],np.int64)
    assert len(board)>0 and np.min(board[:,1])>=1024
    process=list(records(p/'wddm.csv'))
    ps=np.array([row[1:] for row in process[1:]],np.int64)
    wddm=dict(zip(process[0][1:],ps.max(0)))
    cpu=list(records(p/'cpu.csv'))[1:]
    return dict(mode=r['mode'],exe=r['exe'],shader=r['frag'],enabledMs=enabled,
        wallInteractive=done['ready'],wallDuration=done['end'],earliestPreviewMs=next(float(a[2]) for a in marks if a[:2]==['mark','first-visible-preview']),
        board=dict(samples=len(board),usedMiB=int(board[:,0].max()),freeMiB=int(board[:,1].min()),initialMiB=r['initialMB'],
                   highestTempC=int(board[:,2].max())),process=wddm,ledger=ledger,lighting=lighting,
        freeGiB=min(float(a[5]) for a in cpu),privatePeak=max(int(a[4]) for a in cpu),rssPeak=max(int(a[3]) for a in cpu),
        freeRAM=min(int(a[6]) for a in cpu),exit=done['rc'])
def timings(p,cut=0):
    marks=list(records(p/'opening.csv'))
    epoch=next(r for r in marks if r[0]=='scene-cache')
    qpc=int(epoch[4]);freq=int(epoch[5])
    frames={}
    for i,begin,end,hz in list(records(p/'passes-1.csv.clock.csv'))[1:]:
        if int(begin)<qpc+cut*freq:continue
        assert int(hz)==freq
        frames[int(i)]=(int(begin),int(end))
    intervals=np.asarray([float(z-a)*1000/freq for a,z in frames.values()])
    assert len(intervals)>2
    overall=(max(v[1] for v in frames.values())-min(v[0] for v in frames.values()))/freq
    calls=collections.defaultdict(list)
    gpu=collections.defaultdict(dict)
    status=collections.Counter()
    for row in records(p/'passes-1.csv'):
        if row[0]=='frame' or int(row[0]) not in frames:continue
        i,name=int(row[0]),row[2]
        calls[name].append(float(row[3])/1.e6)
        status[row[8]]+=1
        if row[8]=='available':gpu[i][name]=float(row[9])/1.e6
    groups=collections.Counter(tuple(sorted(a)) for a in gpu.values())
    passes=groups.most_common(1)[0][0]
    valid=[f for f in gpu.values() if tuple(sorted(f))==passes and 'opaque' in f]
    assert valid
    return dict(startFromSceneCacheSeconds=cut,frames=len(frames),elapsedSeconds=overall,wallFPS=len(frames)/overall,
                frameMS=summary(intervals),passCPUMS={k:summary(v) for k,v in calls.items()},
                gpuFrameGroups={','.join(k):n for k,n in groups.items()},queryRows=status,
                gpuSumMS=summary([sum(f.values()) for f in valid]),gpuMS={k:summary([f[k] for f in valid]) for k in passes})
def analyze(label,*names):
    out=scratch(label)
    result={}
    for name in names:
        p=lab/name
        data=usage(p)
        data['times']=timings(p,2 if data['mode']=='ordinary' else 0)
        data['evidence']={k.name:sha(k) for k in p.iterdir() if k.suffix in ('.csv','.json','.log')}
        result[name]=data
        t=data['times']
        print(name,t['frames'],round(t['wallFPS'],2),t['frameMS'],data['board'],flush=True)
        print('GPU ms', {k:round(v['mean'],2) for k,v in t['gpuMS'].items()},'WDDM',data['process'],flush=True)
    write(out/'report.json',result)
if __name__=='__main__':analyze(*sys.argv[1:])
