"""Read only the completed ordinary Editor session and original presentation clocks."""
from ordinary import *
import re
EXPECTED={'Sponza Night Gameplay':(436,164731812,508346372),'Sponza Day Cinematic':(415,195234416,445268900),
          'Bistro Day':(322,18456944,419045136),'Bistro Night':(1591,89509000,2073651532)}
def session(label):
    d=W/label
    assert label.isalnum() and label.startswith('editor') and d.resolve()==d
    conf=read(d/'plan.json')
    cost=read(d/'cost.json')
    assert cost['clean'] and cost['code']==0 and cost['preferencesRestored']
    assert cost['minFreeMiB']>=1260 and cost['minimum']['disk']>35*GiB
    pin(EDITOR,conf['exe'])
    assert conf['args']==[str(EDITOR),'--project',str(PROJECT)]
    profile=W/(label+'-profile')
    assert read(profile/'restored.json')==read(profile/'launch.json')['prefs']
    for name,h in read(profile/'restored.json').items():pin(PROFILE/name,h)
    assert read(PROJECT.with_suffix('.geproject.editor.json'))['startupSandbox']
    snapshots=[read(d/'startup.json')['modules']]+[read(p) for p in d.glob('*-modules.json')]
    providers=[f for v in snapshots for f in v if 'optix' in f.lower() or Path(f).name.lower().startswith(('cudart','nvcuda'))]
    assert not providers,providers
    info=read(d/'timings.json')
    assert info['cost']==cost and info['memory']['liveAtExit']==info['memory']['refusals']==0
    log=(d/'after/GEngine.log').read_bytes().removeprefix((d/'before/GEngine.log').read_bytes()).decode(errors='replace')
    assert not re.search(r'\[(?:error|critical)\]',log,re.I)
    warnings=[r for r in log.splitlines() if '[warning]' in r]
    presets=['Project viewport 1920x1080 4x MSAA, 16x AF, swap interval 0, FPS limit 0']
    presented=re.findall(r'Scene presented (.+?) \(managed GPU bytes (\d+), textures (\d+), shadows (\d+), allocation refusals (\d+)\)',log)
    assert presented[0][0]=='Untitled Sandbox' and all(t[-1]=='0' for t in presented)
    with (d/'opening.csv').open() as f:trace=list(csv.reader(f))
    arrivals=[r for r in trace if r[:2]==['memory','scene-presented']]
    responses=[float(r[-1]) for r in trace if r[0]=='response']
    assert len(presented)==len(arrivals)==len(responses)
    clips={}
    inputs={}
    for p in d.glob('*.json'):
        r=read(p)
        if isinstance(r,dict) and 'events' in r:inputs[p.stem]=r['events']
    boundaries=[(read(d/'start.json')['qpc'],'start')]
    for k,events in inputs.items():
        for a in events:
            if a.get('action')=='new' or (a.get('action')=='double' and k in ('open','day','bday','bnight')):
                boundaries.append((a['start'],k))
    boundaries.sort()
    assert len(boundaries)==len(presented),(boundaries,presented)
    with (d/'gpu.csv').open() as f:
        board=np.array([[int(r[0]),int(r[2]),int(r[3]),float(r[5]),float(r[7])] for r in csv.reader(f) if len(r)==8])
    host=np.loadtxt(d/'host.csv',delimiter=',',skiprows=1)
    assert board[:,2].min()>=1260 and host[:,4].min()>35*GiB
    for j,((stamp,key),line,mem) in enumerate(zip(boundaries,presented,arrivals)):
        stop=boundaries[j+1][0] if j+1<len(boundaries) else max(board[-1,0],host[-1,0])+1
        def take(a):return a[(a[:,0]>=stamp)&(a[:,0]<stop)]
        b=take(board)
        h=take(host)
        assert line[1]==mem[2] and line[2]==mem[4] and mem[-1]=='0'
        name=Path(line[0]).stem
        clips[key]=dict(name=name,click=stamp,until=int(stop),live=int(mem[2]),runningPeak=int(mem[3]),
           textures=int(mem[4]),shadow=int(line[3]),peakRSS=int(h[:,1].max()),samples=len(b),used=int(b[:,1].max()),
           free=int(b[:,2].min()),temperature=int(b[:,3].max()),loadMs=responses[j])
        if name=='Untitled Sandbox':continue
        n,base,surface=EXPECTED[name]
        assert f'High Fidelity verified {surface} GPU bytes' in log and f'{n} static draws ({base} GPU bytes)' in log
        clips[key].update(draws=n,base=base,high=surface)
    if 'open' in clips:
        installed=read(SHOW/SCENE)
        view=installed['view']
        assert (installed['sceneId'],view['lightingQuality'],view['textureDetail'],view['textureAnisotropy'],
           view['msaaSamples'],view['shadowQuality'])==('96dcf5ea39ca73fb','High Fidelity','Full',16,4,'High')
        assert 'irradianceField' not in view and not view['localLightingProbe']['localDiffuse']
        assert 'Active scene project://Assets/Scenes/Showcase/Sponza Night Gameplay.gescene id 96dcf5ea39ca73fb' in log
        assert 'requested surface field project://Assets/Directional Lightmaps/Sponza Night Gameplay.gehf' in log
        assert presets[0] in log.split('Active scene project://Assets/Scenes/Showcase/Sponza Night Gameplay.gescene')[-1].split('Opening scene')[0]
        matches=re.findall(r'Point depth geometry=(\d+) uniform=(\d+) view=(\d+) matched=(\d+) stored=(\d+)',log)
        assert matches and all(a==b=='1' and x==y and s=='29' for a,b,x,y,s in matches)
        clips['open'].update(depthUpdates=len(matches),pointCounts=sorted({int(m[2]) for m in matches}))
        for name in VIEWS.values():
            with Image.open(d/(name+'.png')) as shot:assert shot.size==(2560,1360)
        assert {'court-stationary','court-moving','silk-stationary','silk-moving','travel-moving'}<=set(info['windows'])
        for test in info['windows'].values():
            assert test['count']>0 and test['minFreeMiB']>=1260
    evidence={p.relative_to(d).as_posix():sha(p) for p in d.rglob('*') if p.is_file()
              and not p.is_relative_to(d/'before') and (p.suffix in ('.json','.csv','.png') or p.name=='GEngine.log')}
    report=dict(launch=sha(d/'plan.json'),source=sha(Path(__file__)),snapshots=len(snapshots),providers=providers,
          stages=clips,nativeLines=log.count(presets[0]),warnings=warnings,
          boardMinimum=int(board[:,2].min()),hostFree=int(host[:,2].min()),diskFree=int(host[:,4].min()),
          through=sha(d/'timings.json'),evidence=evidence)
    print('Scenes',clips)
    print('Warnings',warnings,'snapshots',len(snapshots),'providers',providers)
    return report
if __name__=='__main__':
    label,key=sys.argv[1:]
    assert key.isalnum() and key.startswith('audit')
    data=session(label)
    put(W/key/(label+'.json'),data)
