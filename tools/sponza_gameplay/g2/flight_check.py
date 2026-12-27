"""Cross-check Free View inputs against changes in submitted surfaces and the actual Editor images."""
from ordinary import *
import re
def check_move():
    d=W/'editor04'
    cost=read(d/'cost.json')
    assert cost['clean'] and cost['code']==0 and cost['preferencesRestored']
    assert cost['minFreeMiB']>1260 and cost['minimum']['disk']>35*GiB
    cfg=read(d/'plan.json')
    assert cfg['args']==[str(EDITOR),'--project',str(PROJECT)]
    assert cfg['exe']==sha(EDITOR)==read(W/'build03/result.json')['editor']
    assert sha(SHOW/SCENE)==read(W/'install02/installed.json')['current']
    assert read(PROJECT.with_suffix('.geproject.editor.json'))['startupSandbox']
    assert read(W/'editor04-profile/restored.json')==read(W/'editor04-profile/launch.json')['prefs']
    for name,h in read(W/'editor04-profile/restored.json').items():pin(PROFILE/name,h)
    log=(d/'after/GEngine.log').read_bytes().removeprefix((d/'before/GEngine.log').read_bytes()).decode(errors='replace')
    assert not re.search(r'\[(?:error|critical|warning)\]',log,re.I)
    assert 'High Fidelity verified 508346372 GPU bytes' in log and '436 static draws (164731812 GPU bytes)' in log
    assert 'Indexed UV surface response, finite disk, local specular' in log
    assert 'High Fidelity verified 445268900 GPU bytes' in log and '415 static draws (195234416 GPU bytes)' in log
    assert 'Indexed UV surface response, finite sun and depth visibility' in log
    assert 'High Fidelity verified 419045136 GPU bytes' in log and '322 static draws (18456944 GPU bytes)' in log
    assert 'Project viewport 1920x1080 4x MSAA, 16x AF, swap interval 0, FPS limit 0' in log
    presented=re.findall(r'Scene presented (.+?) \(managed GPU bytes (\d+), textures (\d+), shadows (\d+), allocation refusals (\d+)\)',log)
    assert presented[0][0]=='Untitled Sandbox' and all(t[-1]=='0' for t in presented)
    assert [Path(t[0]).stem for t in presented]==['Untitled Sandbox','Sponza Night Gameplay','Untitled Sandbox',
                                     'Sponza Day Cinematic','Untitled Sandbox','Bistro Day','Untitled Sandbox']
    assert all(t[1]=='174193028' for t in presented[::2])
    assert [int(t[1]) for t in presented[1::2]]==[6195303585,6090180581,5281860774]
    with (d/'gpu.csv').open() as fp:
        board=np.array([[int(r[0]),int(r[3])] for r in csv.reader(fp) if len(r)==8])
    levels={}
    for k,end in [('open','empty'),('day','backday'),('bday','backbistro')]:
        start=next(e['start'] for e in read(d/(k+'.json'))['events'] if e.get('action')=='double')
        stop=next(e['start'] for e in read(d/(end+'.json'))['events'] if e.get('action')=='new')
        levels[k]=int(board[(board[:,0]>=start)&(board[:,0]<stop),1].min())
        assert levels[k]>1260
    matches=re.findall(r'Point depth geometry=(\d+) uniform=(\d+) view=(\d+) matched=(\d+) stored=(\d+)',log)
    assert len(matches)>1 and all(a==b=='1' and x==y and s=='29' for a,b,x,y,s in matches)
    snapshots=[read(d/'startup.json')['modules']]+[read(p) for p in d.glob('*-modules.json')]
    assert not [f for v in snapshots for f in v if 'optix' in f.lower() or Path(f).name.lower().startswith(('cudart','nvcuda'))]
    # The scene-local trace restarts on each scene load. The Editor's
    # per-pass counters and frame clocks span this whole session instead.
    trace={}
    updates=set()
    with (d/'passes-1.csv').open() as fp:
        for r in csv.DictReader(fp):
            i=int(r['frame'])
            if r['pass']=='opaque':
                assert r['items_known']==r['draws_known']=='1' and i not in trace
                trace[i]=(int(r['items']),int(r['draws']))
            if r['pass']=='directional-shadow':updates.add(i)
    with (d/'passes-1.csv.clock.csv').open() as fp:
        stamps=[(int(r['frame']),int(r['begin_qpc'])) for r in csv.DictReader(fp)]
    info=read(d/'timings.json')
    assert info['memory']['liveAtExit']==info['memory']['refusals']==0
    changes={}
    for key,t in info['windows'].items():
        name,kind=key.rsplit('-',1)
        e,=[z for z in read(d/(name+'.json'))['events'] if z.get('window')==kind]
        use=[i for (i,a),(_,b) in zip(stamps,stamps[1:]) if e['start']<=a and b<=e['end']]
        assert use==list(range(t['frames'][0],t['frames'][1]+1)) and len(use)==t['count']
        counts=sorted(set(trace[i] for i in use))
        assert t['gpuFrames']==t['count'] and not t['gpuMissing']
        changes[key]=dict(submissions=len(use),opaqueItemsDraws=counts,directionalUpdates=len(updates.intersection(use)))
        print(key,t['fps'],t['ms'],t['over30'],len(counts),counts[0],counts[-1],flush=True)
        assert (kind=='moving' and len(counts)>1) or (kind=='stationary' and len(counts)==1)
    assert trace[info['windows']['free-start-stationary']['frames'][1]]!=trace[info['windows']['arc-stationary']['frames'][0]]
    assert read(d/'forward.json')['driver']==sha(HERE/'flight.py')
    def view(name):
        with Image.open(d/(name+'.png')) as im:return np.array(im.convert('RGB'),dtype='i2')[230:1240,400:2150]
    delta=float(abs(view('forward-end')-view('free-start')).mean())
    assert delta>1
    compare={}
    for name in ('compat','bistroday'):
        prior=W/'editor01'/(name+'.png')
        with Image.open(prior) as im:ref=np.array(im.convert('RGB'),dtype='i2')[275:995,510:1930]
        with Image.open(d/prior.name) as im:current=np.array(im.convert('RGB'),dtype='i2')[275:995,510:1930]
        different=(ref!=current).any(2)
        yy,xx=np.nonzero(different)
        bounds=[int(xx.min())+510,int(yy.min())+275,int(xx.max())+511,int(yy.max())+276] if len(xx) else []
        compare[name]=dict(prior=sha(prior),region=[510,275,1930,995],pixels=int(different.size),
                           changed=len(xx),bounds=bounds)
        # Editor04 displays a Hierarchy "Hide geometry" tooltip overlapping the left edge.
        if name=='bistroday':assert bounds==[510,470,620,515] and len(xx)==110*45
        else:assert not len(xx)
    windows=read(W/'editor03/timings.json')['windows']
    assert sha(W/'editor03/fly-start.png')==sha(W/'editor03/fly-end.png')
    assert windows['travel-moving']['count']==156
    pins={p.relative_to(d).as_posix():sha(p) for p in d.rglob('*') if p.is_file() and not p.is_relative_to(d/'before')}
    result=dict(driver=sha(Path(__file__)),evidence=pins,original=sha(W/'editor03/timings.json'),
        excluded=['editor03/travel-moving'],conditions=cost,updates=len(matches),screens=delta,
        mapped=sorted(set(int(t[2]) for t in matches)),modules=len(snapshots),presented=presented,free=levels,
        changes=changes,comparison=compare)
    put(W/'audit04/flight.json',result)
    print('Matched',result['mapped'],'screen delta',delta,'presentations',presented,flush=True)
if __name__=='__main__':check_move()
