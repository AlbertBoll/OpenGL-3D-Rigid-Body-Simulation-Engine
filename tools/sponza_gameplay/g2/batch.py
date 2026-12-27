"""Serial, resumable full-scene transport. An independent subprocess owns each segment."""
from guard import *
import csv,hashlib
G=W/'dgeo'
G1=W.parent/'gameplay-g1'
SOLVER=ROOT/'tools/cinematic_day'
BLEND=W.parent/'sponza-cinematic/jobs/scene-night-final/Sponza Night Cinematic.blend'
ADAPTER=HERE/'night.py'
BLOCK=8192
drivers=[Path(__file__),ADAPTER,HERE.parent/'cycles.py',SOLVER/'near.py',SOLVER/'solve.py',
    ROOT/'tools/directional_lightmap/angular.py',ROOT/'tools/irradiance_bake/transport.py',
    ROOT/'tools/sponza_cinematic/compose.py',ROOT/'tools/sponza_cinematic/render.py',
    BLEND,BLEND.parent/'recipe.json',G1/'rig/fixtures.json',G/'source.json',G/'meta.json',HERE/'guard.py',
    ROOT/'docs/pre_editor/static_lighting_visibility/common.py']
show=Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')

def check():
    proof=read(G/'source.json')
    assert proof['geometry']==sha(G/'meta.json') and proof['sourceScene']==sha(G/'input.gescene')
    assert proof['scene']==sha(show/'Assets/Scenes/Showcase/Sponza Night Gameplay.gescene')
    assert proof['rig']==sha(G1/'rig/fixtures.json') and proof['blend']==sha(BLEND)
    for uri,h in proof['inputs'].items():
        assert uri.startswith('project://Assets/') and sha(show/uri[10:])==h,uri
    # The accepted G1 room pass extended the earlier CPU pilot's adapter.
    # Retain the pilot's own measured controls and the final source pins.
    for k,h in read(G1/'roomlight/job.json')['pins'].items():assert sha(Path(k))==h,k
    controls=G1/'sites3/fixtures.json'
    assert sha(controls)==read(G1/'transport/job.json')['pins'][str(controls)]
    assert all(p.is_file() for p in drivers)

def trial(label,kind):
    assert label.startswith(kind) and kind in ('units','sample','gap')
    check()
    cmd=blend(ADAPTER,W/label,kind)
    cost=job(label,cmd,drivers+[G1/'sites3/fixtures.json',G1/'units/units.json',G1/'transport/observation.json',
              W/'planes/sites.npy'],'trial',pending=232*M)
    print('Trial cost',cost,flush=True)
    if kind=='units':print(read(W/label/'law.json'),flush=True)
    elif kind=='gap':print(read(W/label/'nanometres.json'),flush=True)
    else:print(read(W/label/'pilot.json'),flush=True)

def authenticated(log,plan,offset,admission):
    launch=read(log/'job.json')
    status=read(log/'cost.json')
    assert launch['kind']=='solve' and all(launch['files'][k]==h for k,h in admission['pins'].items())
    start=read(log/'start.json')
    profile=read(W/plan/'plan.json')
    setup=read(log/'lighting.json')
    assert start['plan']==plan and start['sites']==profile['sites'] and start['inputs']==sha(G/'admitted.json')
    assert start['geometry']==admission['geometry'] and start['scene']==admission['blend']
    assert start['seed']==profile.get('sensorSeed',31397) and start['first']==offset
    cpu=plan=='microplan'
    assert start['block']==8192 and start['batch']==256 and start['rays']==2048 and start['device']==('cpu' if cpu else 'optix')
    expected=admission['lighting'].copy()
    if cpu:expected['device']='CPU'
    assert start['settings']==setup['settings'] and setup==expected
    assert start['until']<=start['total']==profile['count']
    assert all(sha(p)==start['driver'][p.name] for p in drivers[4:7])
    blocks=0
    max_luma=0.
    initial=offset
    with (log/'timing.csv').open() as f:
        for row in csv.DictReader(f):
            assert int(row['first'])==offset
            count=int(row['count'])
            path=log/(str(offset)+'.f32')
            assert count==min(8192,profile['count']-offset) and path.stat().st_size==count*120
            assert sha(path)==row['sha256']
            max_luma=max(max_luma,float(row['maxQ']))
            blocks+=1
            offset+=count
    if (log/'done.json').is_file():
        assert status['code']==0 and status['stop'] is None and status['minimum']['device']>1260
        assert status['boardSamples']>10 and status['minimum']['disk']>35*GIB
        assert offset==start['until'] and read(log/'done.json')['paths']==(offset-initial)*2048
        rec=read(log/'complete.json')
        assert rec['driver']==sha(ADAPTER) and rec['lighting']==sha(log/'lighting.json')
        assert rec['blocks']==sha(log/'timing.csv') and rec['end']==sha(log/'done.json') and rec['info']==sha(log/'start.json')
    else:
        assert status['code'] and offset%BLOCK==0 and offset<profile['count'] and offset>initial
    return offset,blocks,max_luma

def prior(plan,admission):
    profile=read(W/plan/'plan.json')
    assert sha(W/plan/'sites.npy')==profile['sites']
    # Recover from the retained contiguous, independently pinned prefix only.
    runs=[]
    for d in W.iterdir():
        if not d.is_dir() or not re.fullmatch('[a-z]+[0-9]+',d.name):continue
        if not (d/'start.json').exists():continue
        cfg=read(d/'start.json')
        if cfg.get('plan')!=plan:continue
        assert (d/'cost.json').exists(),d
        runs.append((cfg['first'],d))
    pos=0
    keys=[]
    for first,d in sorted(runs):
        if first==pos and not (d/'done.json').exists() and not list(d.glob('*.f32')):continue
        assert first==pos,d
        pos,_,_=authenticated(d,plan,pos,admission)
        keys.append(d.name)
    return pos,keys

def production(plan,prefix,offset,count):
    assert re.fullmatch('[a-z]+',prefix)
    admission=read(G/'admitted.json')
    assert all(sha(Path(k))==h for k,h in admission['pins'].items())
    assert admission['go'] and admission['driver']==sha(ADAPTER)
    n=read(W/plan/'plan.json')['count']
    if plan in admission['jobs']:
        assert sha(W/plan/'plan.json')==admission['jobs'][plan]
    else:
        assert read(W/plan/'plan.json')['supplement']==admission['source']
    start,segments=prior(plan,admission)
    for index in range(int(offset),int(offset)+int(count)):
        if start==n:break
        check()
        key=prefix+f'{index:03d}'
        dest=W/key
        end=min(start+admission['segmentBlocks']*BLOCK,n)
        assert end==n or end%BLOCK==0
        seed=read(W/plan/'plan.json').get('sensorSeed',31397)
        reserve=(end-start)*120+admission['perSegment']
        assert not (W/'halt').exists()
        launch=blend(ADAPTER,dest,'run',plan,start,end,seed)
        cost=job(key,launch,[*drivers,G/'admitted.json',W/plan/'sites.npy',W/plan/'plan.json'],'solve',pending=reserve)
        pos,blocks,peak=authenticated(dest,plan,start,admission)
        assert end==pos
        segments.append(key)
        print('Verified',key,plan,pos,'of',n,'blocks',blocks,'max',peak,'board minimum',cost['minimum']['device'],flush=True)
        subprocess.run([sys.executable,'-B',HERE/'space.py','transient',key,'apply',key],check=True,cwd=ROOT)
        start=pos
    print(plan,'through',start,'/',n,'+'.join(segments),flush=True)

if __name__=='__main__':
    if sys.argv[1]=='test':trial(*sys.argv[2:])
    elif sys.argv[1]=='run':production(*sys.argv[2:])
    else:raise ValueError(sys.argv)
