"""Explain build effort and the distribution of measured work. No acceptance thresholds."""
from timing import *

def processed(job):
    raw=(job/'console.log').read_text()
    cmd=read(job/'command.json')['cmd'][3:]
    assert cmd[0]=='solve' and 'finished' in raw
    config=cmd[1:]
    n=int(config[3])
    passes=int(config[2])
    log=raw.splitlines()
    count=int(log[-1].split()[2])
    key=f'{count}/{count}'
    direct=next(row.split() for row in log if ('direct '+key) in row)
    end=float(direct[0])
    rows=[]
    for i in range(1,passes+1):
        row=next(r.split() for r in log if f'pass {i} {key}' in r)
        samples=n if i==passes else max(16,n//4)
        rows.append(dict(passNumber=i,elapsedWithIO=float(row[0])-end,
                         samples=samples,hemisphereRays=count*samples,
                         rateM=float(row[4]),meanIndirectQ=float(row[6])))
        end=float(row[0])
    stats=list(csv.DictReader((job/'stats.csv').open()))
    return dict(config=config,sites=count,launchToDirect=float(direct[0]),directRateM=float(direct[3]),
                meanLights=float(direct[5]),meanDirectQ=float(direct[7]),passes=rows,
                hemisphereRays=sum(r['hemisphereRays'] for r in rows),elapsed=float(log[-1].split()[0]),
                peakPrivate=max(int(r['private']) for r in stats),
                minimumFreeRAM=min(int(r['freeRAM']) for r in stats),
                minimumFreeDisk=min(int(r['freeDisk']) for r in stats))

def analyze(tag,record,times,*runs):
    out=scratch(tag)
    product=read(lab/record/'record.json')
    perf=read(lab/times/'report.json')
    rootDir=(lab/record).parent
    main=processed(rootDir/'full')
    assert tuple(main['config'])==final_solve and main['sites']==product['sites']
    codec=read(rootDir/product['packed']/'codec.json')
    assert codec['verifiedAll'] and codec['lamps']==product['sources'] and codec['sites']==main['sites']
    links=sum((rootDir/'full'/k).stat().st_size for k in ('directions.u32','colors.u32','visibility.u32'))
    store=sum((rootDir/product['packed']/k).stat().st_size for k in ('dictionary.bin','visibility.u32'))
    total=sum(product[k] for k in ('baseBytes','geometry','transport','reflection'))
    assert all(d['lighting']['total']==total for d in perf.values())
    pilots={}
    for name in runs:
        p=lab/name
        phases=timings(p)
        x=usage(p)
        pilots[name]=dict(duration=x['wallDuration']-x['wallInteractive'],frames=phases['frames'],
            completeQueries=phases['gpuSumMS']['n'],gpuMS=phases['gpuMS'],board=x['board'],
            memory=x['ledger'],program=x['shader'],images=sha(p/'observed.csv'))
    print(main['elapsed'],'solve seconds',main['hemisphereRays'],'hemisphere samples',main['peakPrivate'],'peak private bytes')
    print('link bytes',links,'packed',store,'total GPU',total)
    write(out/'report.json',dict(solution=main,measuredLinks=codec['links'],encodedBytes=store,
        unpackedBytes=links,decodedComparison=codec['verifiedAll'],gpuBytes=total,controlRuns=pilots))
if __name__=='__main__':analyze(*sys.argv[1:])
