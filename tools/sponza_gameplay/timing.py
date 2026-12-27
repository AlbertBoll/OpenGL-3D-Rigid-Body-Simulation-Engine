"""Ordinary Editor rates, including presents. No removal of slow frames within a window."""
import csv
from collections import defaultdict
from gameplay import *

def stats(a):
    check(len(a),'Empty samples')
    a=np.asarray(a)
    return dict(mean=float(a.mean()),p50=float(np.median(a)),p95=float(np.quantile(a,.95)),
                p99=float(np.quantile(a,.99)),max=float(a.max()))

def summarize(out):
    clock=next(out.glob('passes-*.csv.clock.csv'))
    with clock.open() as f:
        times=list(csv.DictReader(f))
    frame=np.array([int(r['frame']) for r in times])
    begin=np.array([int(r['begin_qpc']) for r in times])
    frequency=int(times[0]['frequency'])
    check(np.all(np.diff(frame)==1) and np.all(np.diff(begin)>0) and all(int(r['frequency'])==frequency for r in times),'Frame continuity')
    device=[]
    with (out/'gpu.csv').open() as f:
        for row in csv.reader(f):
            if len(row)==8:device.append([int(row[0]),int(row[2]),int(row[3]),int(row[4]),int(row[5]),int(row[6]),float(row[7])])
    device=np.array(device)
    with Path(str(clock).removesuffix('.clock.csv')).open() as f:
        perframe=defaultdict(list)
        for row in csv.DictReader(f):perframe[int(row['frame'])].append(row)
    results={}
    for p in sorted(out.glob('*.json')):
        doc=read(p)
        if not isinstance(doc,dict):continue
        for event in doc.get('events',[]):
            if 'window' not in event:continue
            name=p.stem+'-'+event['window']
            start,end=event['start'],event['end']
            sel=(begin[:-1]>=start)&(begin[1:]<=end)
            ids=frame[:-1][sel]
            dt=np.diff(begin)[sel]*1000./frequency
            samples=device[(device[:,0]>=start)&(device[:,0]<=end)]
            check(len(ids)>0 and len(samples)>0,'No QPC overlap')
            passes=defaultdict(list)
            missing=Counter()
            gpu=[]
            for i in ids:
                parts=Counter()
                check(any(r['pass']=='present' for r in perframe[i]),'Missing present')
                good=True
                for r in perframe[i]:
                    if r['gpu_status']=='available':parts[r['pass']]+=int(r['gpu_ns'])*1e-6
                    elif r['gpu_status']!='not-measured':
                        missing[r['gpu_status']]+=1
                        good=False
                if good and 'opaque' in parts:
                    gpu.append(sum(parts.values()))
                    for k,v in parts.items():passes[k].append(v)
            results[name]=dict(count=len(dt),frames=[int(ids[0]),int(ids[-1])],seconds=dt.sum()/1000,
                   fps=1000/dt.mean(),ms=stats(dt),over30=int((dt>1000/30.).sum()),over60=int((dt>1000/60.).sum()),
                   gpuFrames=len(gpu),gpuMissing=missing,measuredGpuMs=stats(gpu) if len(gpu) else None,
                   byPass={k:dict(count=len(v),ms=stats(v)) for k,v in passes.items()},
                   samples=len(samples),minFreeMiB=samples[:,2].min(),maxUsedMiB=samples[:,1].max(),
                   meanMHz=samples[:,3].mean(),maxC=samples[:,4].max(),meanUtil=samples[:,5].mean(),
                   meanW=samples[:,6].mean())
            print(name,json.dumps({k:results[name][k] for k in ('count','fps','ms','over30','over60','minFreeMiB','measuredGpuMs')}))
    summary=dict(windows=results,cost=read(out/'cost.json'),deviceSamples=len(device))
    with (out/'gpu-memory.csv').open() as f:summary['memory']={k:int(v) for k,v in next(csv.DictReader(f)).items()}
    print('Peak',summary['memory']['peak'],'live',summary['memory']['liveAtExit'],'refusals',summary['memory']['refusals'])
    for p in out.glob('*-modules.json'):
        summary[p.stem]=[v for v in read(p) if 'optix' in v.lower() or Path(v).name.lower().startswith(('cudart','nvcuda'))]
    put(out/'timings.json',summary)

if __name__=='__main__':summarize(WORK/sys.argv[1])
