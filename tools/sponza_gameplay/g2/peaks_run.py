"""Use the original G2 offline adapter after verifying both the G1 input and the installed G2 pair."""
from batch import *
PLANS={'priority':'a4770241623ff30983d3bb3a2afb4c42d61b00ed8a31465fa33f0b73220a2144',
       'microextra':'6798d8bff25d3a75e77dd37ea763ca6c22e5dc3625696d7a5671df19c7191ea7'}
SPEC='6d089c73f0928af360c4975850be4a685938b7cce94192761a0fd8cbc82076e3'
CPU=HERE/'microextra.py'

def inputs():
    admission=read(G/'admitted.json')
    assert sha(G/'admitted.json')==SPEC and admission['go'] and admission['driver']==sha(ADAPTER)
    assert all(sha(Path(k))==h for k,h in admission['pins'].items())
    assert all(sha(W/k)==h for k,h in admission['probes'].items())
    subprocess.run([sys.executable,'-B','-c',
        "from postflight import verified_install;verified_install('package01','gltest02','build03','install01')"],
        cwd=HERE,check=True)
    for k,h in read(G1/'roomlight/job.json')['pins'].items():assert sha(Path(k))==h,k
    control=G1/'sites3/fixtures.json'
    assert sha(control)==read(G1/'transport/job.json')['pins'][str(control)]
    proof=read(G/'source.json')
    assert proof['geometry']==sha(G/'meta.json') and proof['sourceScene']==sha(G/'input.gescene')
    assert proof['scene']==sha(W/'install01/G1.gescene')
    assert proof['rig']==sha(G1/'rig/fixtures.json') and proof['blend']==sha(BLEND)
    for key,h in PLANS.items():
        p=W/key
        assert sha(p/'plan.json')==h
        cfg=read(p/'plan.json')
        assert cfg['control']==sha(W/'post02/integrity.json') and cfg['supplement']==admission['source']
        assert cfg['sites']==sha(p/'sites.npy') and cfg['origins']==sha(p/'origins.npz')
        assert cfg['selector']==sha(HERE/'peaks.py') and cfg['cpu']==(key=='microextra')
    return admission

def cpu_done(dest,admission):
    key='microextra'
    plan=read(W/key/'plan.json')
    c=read(dest/'start.json')
    assert c['plan']==key and c['device']=='cpu' and c['sites']==plan['sites']==sha(W/key/'sites.npy')
    assert c['first']==0 and c['until']==c['total']==plan['count']==254 and c['seed']==plan['sensorSeed']
    assert c['batch']==256 and c['block']==8192 and c['rays']==2048
    assert c['scene']==admission['blend'] and c['geometry']==admission['geometry'] and c['inputs']==SPEC
    assert all(sha(p)==c['driver'][p.name] for p in drivers[4:7])
    lighting=read(dest/'lighting.json')
    assert lighting==dict(admission['lighting'],device='CPU') and lighting['settings']==c['settings']
    jobinfo=read(dest/'job.json')
    assert jobinfo['kind']=='solve' and all(jobinfo['files'][k]==h for k,h in admission['pins'].items())
    assert jobinfo['files'][str(CPU)]==sha(CPU) and jobinfo['files'][str(G/'admitted.json')]==SPEC
    assert jobinfo['files'][str(W/key/'plan.json')]==sha(W/key/'plan.json')==PLANS[key]
    cost=read(dest/'cost.json')
    assert cost['code']==0 and not cost['stop'] and cost['minimum']['device']>1260
    assert cost['minimum']['disk']>35*GIB and cost['boardSamples']>10
    complete=read(dest/'complete.json')
    assert complete['driver']==admission['driver'] and complete['wrapper']==sha(CPU)
    for k,v in [('info','start.json'),('end','done.json'),('lighting','lighting.json'),('blocks','timing.csv')]:
        assert complete[k]==sha(dest/v)
    with (dest/'timing.csv').open() as f:row,=list(csv.DictReader(f))
    assert int(row['first'])==0 and int(row['count'])==254 and (dest/'0.f32').stat().st_size==254*120
    assert sha(dest/'0.f32')==row['sha256'] and read(dest/'done.json')['paths']==254*2048

def run(key,label):
    assert key in PLANS and re.fullmatch(('tails' if key=='priority' else 'grain')+'[0-9]+',label)
    admission=inputs()
    plan=read(W/key/'plan.json')
    n=plan['count'];seed=plan['sensorSeed']
    if key=='priority':
        start,_=prior(key,admission)
        assert start<n<=admission['segmentBlocks']*BLOCK
        cmd=blend(ADAPTER,W/label,'run',key,start,n,seed)
    else:
        assert not any((d/'done.json').is_file() for d in W.glob('grain[0-9]*'))
        start=0
        cmd=blend(CPU,W/label,start,n,seed)
    pending=(n-start)*120+admission['perSegment']
    job(label,cmd,[*drivers,G/'admitted.json',W/key/'sites.npy',W/key/'plan.json',W/key/'origins.npz',
            W/'post02/integrity.json',HERE/'peaks.py',HERE/'postflight.py',CPU,Path(__file__)],'solve',pending=pending)
    if key=='priority':assert authenticated(W/label,key,start,admission)[0]==n
    else:cpu_done(W/label,admission)
    subprocess.run([sys.executable,'-B',HERE/'space.py','transient',label,'apply',label],check=True,cwd=ROOT)
    print('Verified',label,start,n,flush=True)
if __name__=='__main__':run(*sys.argv[1:])
