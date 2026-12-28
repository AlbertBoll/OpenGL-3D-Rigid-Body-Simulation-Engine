"""Check the stock Release observations against their own pass clocks and G2 images."""
from review import W,G2,o
from pathlib import Path
from PIL import Image
import csv,re,sys
import numpy as np
from ordinary import pin,sha,read

def audit(label,target):
    assert label.isalnum() and label.startswith('editor') and target.isalnum() and target.startswith('audit')
    d=W/label
    info=read(d/'timings.json')
    plan=read(d/'plan.json')
    cost=read(d/'cost.json')
    assert cost==info['cost'] and cost['clean'] and cost['preferencesRestored'] and not cost['code']
    assert cost['minFreeMiB']>=1260 and cost['minimum']['disk']>35*o.GiB
    assert info['memory']['liveAtExit']==info['memory']['refusals']==0
    assert plan['args']==[str(o.EDITOR),'--project',str(o.PROJECT)]
    assert plan['exe']==sha(o.EDITOR)==read(W/plan['build']/'result.json')['editor']
    assert sha(o.SHOW/o.SCENE)==read(W/plan['manifest']/'installed.json')['current']
    assert read(o.PROJECT.with_suffix('.geproject.editor.json'))['startupSandbox']
    view=read(o.SHOW/o.SCENE)['view']
    assert (view['lightingQuality'],view['textureDetail'],view['textureAnisotropy'],
            view['msaaSamples'],view['shadowQuality'])==('High Fidelity','Full',16,4,'High')
    profile=W/(label+'-profile')
    restored=read(profile/'restored.json')
    assert restored==read(profile/'launch.json')['prefs']
    for name,h in restored.items():pin(o.PROFILE/name,h)
    snapshots=[read(d/'startup.json')['modules']]+[read(p) for p in d.glob('*-modules.json')]
    assert not [f for v in snapshots for f in v if 'optix' in f.lower() or Path(f).name.lower().startswith(('nvcuda','cudart'))]
    log=(d/'after/GEngine.log').read_bytes().removeprefix((d/'before/GEngine.log').read_bytes()).decode(errors='replace')
    assert not re.search(r'\[(?:error|critical|warning)\]',log,re.I)
    logparts=log.split('Scene presented ')[1:]
    assert len(logparts)==7 and all('Project viewport 1920x1080 4x MSAA, 16x AF, swap interval 0, FPS limit 0' in p for p in logparts)
    assert 'Indexed UV surface response, finite disk, local specular' in log and 'Total live lighting 776098560' in log
    assert 'Indexed UV surface response, finite sun and depth visibility' in log
    for n,base,high in [(436,164731812,508346372),(415,195234416,445268900),(322,18456944,419045136)]:
        assert f'High Fidelity verified {high} GPU bytes' in log and f'{n} static draws ({base} GPU bytes)' in log
    matches=re.findall(r'Point depth geometry=(\d+) uniform=(\d+) view=(\d+) matched=(\d+) stored=(\d+)',log)
    assert len(matches)>1 and all(a==b=='1' and x==y and s=='29' for a,b,x,y,s in matches)
    presented=re.findall(r'Scene presented (.+?) \(managed GPU bytes (\d+), textures (\d+), shadows (\d+), allocation refusals (\d+)\)',log)
    assert all(t[-1]=='0' for t in presented)
    assert [Path(t[0]).stem for t in presented]==['Untitled Sandbox','Sponza Night Gameplay','Untitled Sandbox',
                                      'Sponza Day Cinematic','Untitled Sandbox','Bistro Day','Untitled Sandbox']
    assert [int(t[1]) for t in presented]==[174193028,6206049273,174193028,6090180581,174193028,5281860774,174193028]
    with (d/'gpu.csv').open() as f:
        board=np.array([[int(r[i]) for i in (0,2,3,4,5)] for r in csv.reader(f) if len(r)==8])
    with (d/'opening.csv').open() as f:responses=[float(r[-1]) for r in csv.reader(f) if r[0]=='response']
    assert len(responses)==len(presented) and board[:,2].min()==cost['minFreeMiB']
    bounds=[read(d/'start.json')['qpc']]
    names=['start','open','empty','day','backday','bday','backbistro']
    for i,k in enumerate(names[1:]):
        action='double' if i%2==0 else 'new'
        bounds.append(next(e['start'] for e in read(d/(k+'.json'))['events'] if e.get('action')==action))
    bounds.append(int(board[-1,0])+1)
    levels={}
    for k,start,end,record,ms in zip(names,bounds,bounds[1:],presented,responses):
        samples=board[(board[:,0]>=start)&(board[:,0]<end)]
        levels[k]=dict(scene=record[0],managed=int(record[1]),textures=int(record[2]),shadow=int(record[3]),
          loadMs=ms,minFreeMiB=int(samples[:,2].min()),maxUsedMiB=int(samples[:,1].max()),maxC=int(samples[:,4].max()))
    refusal=read(d/'bnight-entry.json')
    assert not refusal['admitted'] and refusal['forecastFree']==refusal['sandbox']-refusal['observed']<=1324
    assert not (d/'bnight.json').exists()
    assert read(d/'forward.json')['driver']==sha(o.HERE/'flight.py')
    with (d/'passes-1.csv.clock.csv').open() as f:
        stamps=[(int(r['frame']),int(r['begin_qpc'])) for r in csv.DictReader(f)]
    trace={}
    updates=set()
    with (d/'passes-1.csv').open() as f:
        for row in csv.DictReader(f):
            i=int(row['frame'])
            if row['pass']=='opaque':
                assert row['items_known']==row['draws_known']=='1' and i not in trace
                trace[i]=(int(row['items']),int(row['draws']))
            if row['pass']=='directional-shadow':updates.add(i)
    rates={}
    prior={k:read(G2/k/'timings.json')['windows'] for k in ['editor03','editor04']}
    def sample(t):
        return dict(fps=t['fps'],meanMs=t['ms']['mean'],opaqueMs=t['byPass']['opaque']['ms']['mean'],
                    meanMHz=t['meanMHz'],maxC=t['maxC'],maxMs=t['ms']['max'],p99=t['ms']['p99'])
    for key,t in info['windows'].items():
        name,kind=key.rsplit('-',1)
        event,=[a for a in read(d/(name+'.json'))['events'] if a.get('window')==kind]
        ids=[i for (i,a),(_,b) in zip(stamps,stamps[1:]) if event['start']<=a and b<=event['end']]
        assert ids==list(range(t['frames'][0],t['frames'][1]+1)) and len(ids)==t['count']==t['gpuFrames']
        assert not t['gpuMissing'] and not t['over30'] and t['minFreeMiB']>=1260
        combos=sorted(set(trace[i] for i in ids))
        assert (kind=='moving' and len(combos)>1) or (kind=='stationary' and len(combos)==1)
        previous='editor04' if name in ('arc','free-start','forward') else 'editor03'
        record=dict(count=len(ids),opaqueItemsDraws=combos,directionalUpdates=len(updates.intersection(ids)),
                    g3=sample(t),previous=previous)
        if key in prior[previous]:
            old=prior[previous][key]
            record.update(g2=sample(old),gainPercent=100*(t['fps']/old['fps']-1))
        rates[key]=record
        print(key,len(ids),len(combos),record['directionalUpdates'],round(t['fps'],3),round(record.get('gainPercent',0),2))
    assert rates['forward-moving']['directionalUpdates']>0
    assert rates['free-start-stationary']['opaqueItemsDraws']!=rates['arc-stationary']['opaqueItemsDraws']
    def region(path,box):
        with Image.open(path) as im:
            assert im.size==(2560,1360)
            return np.array(im.convert('RGB').crop(box),dtype='i2')
    comparisons={}
    for name,priorfile,box in [('forward-end',d/'free-start.png',[400,230,2150,1240]),('recall',d/'floor.png',[193,191,2367,1315]),
                          *[(n,G2/'editor04'/(n+'.png'),[510,275,1930,995]) for n in ('compat','bistroday')]]:
        delta=abs(region(d/(name+'.png'),box)-region(priorfile,box))
        comparisons[name]=dict(prior=sha(priorfile),region=box,changed=int(delta.any(2).sum()),
            pixels=int(delta.any(2).size),mae=float(delta.mean()),maximum=int(delta.max()))
        assert (delta.mean()>1 if name=='forward-end' else delta.max()==0)
    glint=read(d/'glint.json')
    assert all(k['maximum']==0 for k in glint['stationary'].values())
    pins={p.relative_to(d).as_posix():sha(p) for p in d.rglob('*') if p.is_file() and not p.is_relative_to(d/'before')}
    result=dict(driver=sha(Path(__file__)),evidence=pins,settings=restored,conditions=cost,updates=len(matches),
        mapped=sorted(set(int(t[2]) for t in matches)),modules=len(snapshots),measures=levels,exception=refusal,
        changes=rates,comparison=comparisons,frames=sum(t['count'] for t in rates.values()),
        worstMs=max(t['g3']['maxMs'] for t in rates.values()))
    print(result['frames'],result['worstMs'],result['mapped'],result['updates'],len(snapshots))
    print(levels)
    o.put(W/target/'stock.json',result)
if __name__=='__main__':audit(*sys.argv[1:])
