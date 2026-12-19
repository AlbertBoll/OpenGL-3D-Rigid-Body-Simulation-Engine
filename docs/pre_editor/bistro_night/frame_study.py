"""Align camera samples to the Release begin-frame clock and the nonblocking asynchronous GPU queries."""
from timing import *
from bisect import bisect_right

def load_camera_rows(folder,route):
    p=lab/folder
    plan=read(p/'windows.json')
    assert sha(lab/route/'windows.json')==sha(p/'windows.json')
    assert plan['poses']==sha(lab/route/'poses.json')
    controls=read(lab/route/'poses.json')
    observed=list(records(p/'observed.csv'))
    assert [r[0] for r in observed]==list(controls)
    assert int((p/'complete.txt').read_text())==len(controls)
    information=read(p/'run.json')
    meta=read(lab/information['mode']/'metadata.json')
    assert information['exe']==meta['exe'] and meta['profile']=='navigate'
    assert all(sha(k)==v for k,v in meta['inputs'].items())
    assert meta['source']==sha(root/'GEngineEditor/src/ProjectEditorHost.cpp')
    assert information['frag']==sha(lab/information['mode']/'Release/assets/Shaders/pbr_cascade_shadow.frag')
    assert sha(lab/information['mode']/'Release/assets/Shaders/display.comp')==sha(release/'assets/Shaders/display.comp')
    clock=[tuple(map(int,r)) for r in list(records(p/'passes-1.csv.clock.csv'))[1:]]
    starts=[r[1] for r in clock]
    frames={}
    worst=0
    for r in observed:
        key=r[0]
        assert r[1:6]==['1920','1080','4','16','4096']
        assert r[14:20]==['8','3','1591','1','0','1']
        v=controls[key]
        actual=np.array(r[6:14],float)
        want=np.array([*v['position'],*v['rotationXYZW'],np.deg2rad(v['fov'])])
        if actual[3:7]@want[3:7]<0:actual[3:7]*=-1
        assert np.allclose(actual,want,rtol=2.e-6,atol=2.e-6),(key,actual,want)
        worst=max(worst,float(abs(actual-want).max()))
        tick,after=map(int,r[20:])
        # The camera is set before submission opens its pass clock. The
        # post-render marker is emitted within that same pass clock.
        j=bisect_right(starts,after)-1
        assert 0<=j<len(clock)-1
        num,start,end,hz=clock[j]
        assert clock[j-1][2]<=tick<=start<=after<=end<=starts[j+1]
        assert clock[j+1][0]==num+1 and hz==clock[j+1][3]
        frames[key]=dict(frame=num,start=start,interval=(starts[j+1]-start)*1000/hz,
                         pose=actual,frequency=hz,gpu={},cpu={},draws={},status={})
    assert np.all(np.diff([x['frame'] for x in frames.values()])==1)
    by={x['frame']:x for x in frames.values()}
    for r in records(p/'passes-1.csv'):
        if r[0]=='frame':continue
        f=by.get(int(r[0]))
        if f is None:continue
        name=r[2]
        assert name not in f['cpu'] and r[10]=='1'
        f['cpu'][name]=float(r[3])*1.e-6
        f['draws'][name]=int(r[5])
        f['status'][name]=r[8]
        if r[8]=='available':f['gpu'][name]=float(r[9])*1.e-6
    for key,x in frames.items():
        assert x['draws']['opaque']>0 and 'present' in x['cpu']
    return frames,plan,worst

def window_stats(seq):
    def columns(name,keys):
        return {k:summary([r[name][k] for r in seq if k in r[name]]) for k in sorted(keys)}
    ms=[r['interval'] for r in seq]
    fps=1000/np.mean(ms)
    gpu=columns('gpu',set().union(*(v['gpu'] for v in seq)))
    submitted=[sum(r['gpu'].values()) for r in seq if 'opaque' in r['gpu'] and 'masked' in r['gpu']]
    assert submitted
    return dict(n=len(ms),fps=fps,below30ByFPS=max(0.,30-fps),elapsed=sum(ms)/1000,
        frameMS=summary(ms),renderPassMS=summary(submitted),passMS=gpu,
        submissionMS=columns('cpu',('opaque','masked','present','editor-ui')),
        queryStates=collections.Counter(status for row in seq for status in row['status'].values()))

def run(folder,route):
    time=usage(lab/folder)
    frames,plan,error=load_camera_rows(folder,route)
    groups=collections.defaultdict(list)
    windows={}
    for key,section in plan['windows'].items():
        selected=[frames[k] for k in section['active']]
        travelling=section['kind']=='moving'
        delta=np.diff([x['pose'] for x in selected],axis=0)
        assert all(np.any(abs(d)>1.e-6)==travelling for d in delta),key
        groups[section['kind']]+=selected
        windows[key]=window_stats(selected)
    result={k:window_stats(g) for k,g in groups.items()}
    result['all']=window_stats([f for g in groups.values() for f in g])
    print(folder,'minimum free MiB',time['board']['freeMiB'],'elapsed FPS',
          ' '.join(k+' %.3f'%v['fps'] for k,v in result.items()),flush=True)
    print('window ms, frame / opaque / masked',[(k,*[round(d['mean'],2)
        for d in (v['frameMS'],v['passMS']['opaque'],v['passMS']['masked'])]) for k,v in windows.items()],flush=True)
    p=lab/folder
    evidence={k.name:sha(k) for k in p.iterdir() if k.suffix in ('.csv','.json','.log','.txt')}
    return dict(timing=time,route=route,maxPoseError=error,groups=result,windows=windows,frames=frames,evidence=evidence)

def study(tag,route,*folders):
    out=scratch(tag)
    result={name:run(name,route) for name in folders}
    first=next(iter(result.values()))
    assert all(a['frames'].keys()==first['frames'].keys() for a in result.values())
    for key,f in first['frames'].items():
        for candidate in list(result.values())[1:]:
            other=candidate['frames'][key]
            assert np.array_equal(f['pose'],other['pose']),key
            for k in ('opaque','masked'):
                assert f['draws'][k]==other['draws'][k],(key,k,f['draws'],other['draws'])
    write(out/'report.json',result)
def assess(label,report,selected,control):
    """Evaluate only the actual delivery. Individual windows stay visible beside group rates."""
    results=read(lab/report/'report.json')
    selectedRun=results[selected]
    meta=read(lab/selected/'run.json')
    delivery=read(lab/'rigged/delivery/record.json')
    ordinary=read(lab/control/'run.json')
    assert selectedRun['route']=='benchRoute' and ordinary['mode']=='ordinary'
    assert all(sha(path)==h for path,h in delivery['hashes'].items())
    assert meta['config']==ordinary['config']==sha(delivery['project']) and ordinary['exe']==sha(editor)
    assert selectedRun['timing']['shader']==meta['frag']==ordinary['frag']==sha(release/'assets/Shaders/pbr_cascade_shadow.frag')
    assert all(run['timing']['board']['freeMiB']>=1024 and run['timing']['lighting']['reserve']==2**30 for run in results.values())
    assert set(selectedRun['windows'])=={'cafe','descent','street','terrace','turn','scooter'}
    assert all(w['n']==20 for w in selectedRun['windows'].values())
    def rate(group):
        measured=group['n']/group['elapsed']
        assert abs(measured-group['fps'])<1.e-9
        return dict(fps=measured,intervals=group['n'],seconds=group['elapsed'],meets30=measured>=30,
                    deficitFPS=max(0.,30-measured),excessMeanMS=max(0.,1000/measured-1000/30))
    groups={k:rate(selectedRun['groups'][k]) for k in ('stationary','moving')}
    assert groups['stationary']['intervals']==40 and groups['moving']['intervals']==80
    meets=all(x['meets30'] for x in groups.values())
    record=dict(requiredFPS=30,subject=selected,source=sha(lab/report/'report.json'),groups=groups,
                windows={k:rate(v) for k,v in selectedRun['windows'].items()},bothMeet30=meets,
                outcome='PERFORMANCE_CRITERION_MET_VISUAL_REVIEW_PENDING' if meets else 'INCOMPLETE',
                ordinary=control,application=ordinary['exe'],shader=ordinary['frag'],project=ordinary['config'])
    write(scratch(label)/'result.json',record)
    print(record['outcome'],groups)
if __name__=='__main__':
    if sys.argv[1]=='assess':assess(*sys.argv[2:])
    else:study(*sys.argv[1:])
