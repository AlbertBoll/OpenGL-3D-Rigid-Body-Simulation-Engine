"""Single-use decision for the actual packaged layout and measured Gameplay light rig."""
from batch import *
import numpy as np
from math import ceil

def validate():
    check()
    entry=read(W/'entry.json')
    assert entry['dayBlocks']==1783 and entry['checked']['scene']=='c62ad8c91dd7903e9440c140c3f769d1554b41907bebb904edd31d4e6bf7d702'
    layout=W/'complete/structure.json'
    cfg=read(layout)
    src=read(G/'source.json')
    assert cfg['entry']==sha(W/'entry.json') and cfg['source']==sha(G/'source.json')
    assert cfg['secondary']['proof']==sha(W/'cover05/outputs.json')
    assert (W/'cover05/bad.bin').stat().st_size==0
    for k,h in cfg['files'].items():assert sha(W/('complete' if k=='tree.bin' else 'topology')/k)==h
    assert cfg['direct']==sha(W/'secondary2/direct.bin')
    assert cfg['coverage']['sideTotal']==src['sizes']['sides']==sum(cfg['coverage'][k] for k in ['panel','region','baseOnly'])
    assert all(int(v['violations'])==0 for v in read(W/'planes/plan.json')['proof'].values())
    support=read(W/'support02/summary.json')
    assert support['paths']==1152354 and support['failedSegments']==support['failedReceivers']==0
    jobs={k:sha(W/k/'plan.json') for k in ['planes','cellplan','baseflow','coverflow','microplan']}
    counts={}
    for k in jobs:
        info=read(W/k/'plan.json')
        assert info['sites']==sha(W/k/'sites.npy')
        counts[k]=info['count']
        assert np.load(W/k/'sites.npy',mmap_mode='r').shape==(counts[k],6)
        if k in ('baseflow','coverflow','microplan'):assert info['layout']==sha(layout)
        if k in ('baseflow','coverflow'):assert info['selection']==sha(W/k/'tight.npy')
    n=sum(counts.values())
    assert n==cfg['grid'][7]+cfg['tree'][5]+read(W/'baseplan/plan.json')['count']==14915891
    trials=['gltest01','sample01','gapcpu03','unitscpu02','cpucheck01','noisecheck01','proximity01']
    tests={}
    for d in trials:
        cost=read(W/d/'cost.json')
        assert cost['code']==0 and not cost['stop'] and cost['minimum']['device']>1260 and cost['minimum']['disk']>35*GIB
        tests[d]=sha(W/d/'cost.json')
    with (W/'gltest01/charges.csv').open() as f:
        rows={r['event']:{k:int(v) for k,v in r.items() if k!='event'} for r in csv.DictReader(f)}
    base,high,depth=cfg['base'],cfg['high'],cfg['depth']
    assert depth==92274688 and base+depth==rows['gelm']['lighting']<=rows['gelm']['ceiling']==256*M
    assert cfg['forecastFree']>1260*M>rows['gelm']['reserve']==1024*M
    assert rows['surface']['lighting']==rows['retired']['lighting']==base+depth+high
    assert rows['retiringOwner']['lighting']==rows['overlap']['lighting']==base+depth+2*high
    assert rows['overlap']['peak']==base+depth+2*high+M and rows['shutdown']['managed']==0
    assert rows['legacyOverlapRefused']['managed']==base+depth
    units=read(W/'unitscpu02/law.json')
    assert units['maximum']<.0001 and max(units['wall'])==0
    assert read(W/'unitscpu02/nanometres.json')['after']==[0,0,0,2048]
    a=read(W/'sample01/observation.json')
    lighting=read(W/'sample01/lighting.json')
    assert a['sky']<.0002 and a['anchor']<1.e-5 and min(a['paired'])>0 and len(a['paired'])==8
    assert len(lighting['points'])==29 and lighting['poweredPanes']==0 and lighting['nodes']==436
    assert lighting['driver']==sha(ADAPTER)
    assert read(W/'noisecheck01/lighting.json')==lighting
    x,y=[np.array([q['incident'] for q in read(W/p/'repeats.json')['repeats']]) for p in ['cpucheck01','noisecheck01']]
    diff=abs(x-y)
    closeness=read(W/'proximity01/proximity.json')['rows']
    assert closeness[0]['toPrior']<.0002 and closeness[-1]['toClose']<.0002
    assert diff.shape==(8,65,3) and diff.max()<.004
    repeats=dict(maximum=float(diff.max()),mae=float(diff.mean()),meanMax=float(abs((x-y).mean(0)).max()))
    pulse=read(W/'noisecheck01/concentration.json')
    assert max(pulse['rules']['1.0 0.9'])==0
    # No duplicate concatenation, no trial frame, unpacked panel stack or
    # duplicate final files in the installation. The large products are
    # sequential. Include allocation tails and space for variance controls.
    per=192
    blocks=sum(ceil(v/BLOCK) for v in counts.values())
    segments=sum(ceil(v/(per*BLOCK)) for v in counts.values())
    raw=120*n
    files=cfg['totalBytes']+cfg['baseFile']
    assert cfg['totalBytes']==high+88 and files==673342859
    retained=200*M   # EXRs, compact logs, telemetry, cache growth
    supplemental=144*M
    scratch=208*M    # largest segment's 192 frame tables, OSL, logs and readback
    review=216*M     # PNGs, matched controls, settings, timings, verification
    pending=raw+4095*blocks+retained+supplemental+max(scratch,files+review)
    cap=runner.capacity(W)
    dev=board()
    budget=dict(counts=counts,n=n,rays=n*2048,blocks=blocks,segments=segments,
                raw=raw,blockAllocationBound=4095*blocks,retainedOverhead=retained,supplement=supplemental,
                package=files,review=review,solveTemporary=scratch,pending=pending,entry=cap,gpu=dev,
                forecast=cap['disk']-pending,entryFloor=40*GIB,runningFloor=35*GIB,absolute=20*GIB)
    print('Disk',budget,flush=True)
    assert cap['disk']-pending>40*GIB and cap['available']>6*GIB and cap['commitFree']>18*GIB
    assert dev['freeMiB']>=7000 and idle()
    refs=['entry.json','complete/structure.json','gltest01/charges.csv','support02/summary.json','sample01/observation.json',
        'sample01/pilot.json','unitscpu02/law.json','unitscpu02/nanometres.json','cpucheck01/repeats.json',
        'noisecheck01/repeats.json','noisecheck01/concentration.json','proximity01/proximity.json','gapcpu03/nanometres.json']
    return dict(go=True,driver=sha(ADAPTER),blend=sha(BLEND),geometry=sha(G/'meta.json'),rig=sha(G1/'rig/fixtures.json'),
        solver=sha(SOLVER/'solve.py'),source=sha(G/'source.json'),jobs=jobs,lighting=lighting,
        pins={str(p):sha(p) for p in drivers},segmentBlocks=per,perSegment=scratch,storage=budget,
        probes={k:sha(W/k) for k in refs},tests=tests,repeats=repeats,checker=sha(Path(__file__)),
        coverage=support['paths'],forecastFree=cfg['forecastFree'],reserve=1024*M,guard=1260*M,combined=depth+base,
        surface=high,staging=M,measuredPeak=rows['overlap']['peak'],policy=rows['gelm']['ceiling'])
if __name__=='__main__':
    dest=G/'admitted.json'
    assert not dest.exists()
    decision=validate()
    assert sys.argv[1] in ('inspect','admit')
    if sys.argv[1]=='admit':
        write(dest,decision)
        print('Admitted',sha(dest),flush=True)
