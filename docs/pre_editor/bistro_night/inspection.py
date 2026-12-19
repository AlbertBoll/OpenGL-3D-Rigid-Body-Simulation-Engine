"""Read back viewport and stale-edit evidence. Keep private observers separate from the ordinary launch."""
from score import *
def plan(tag):
    views=read(lab/'bookmarks/poses.json')
    assert views==read(lab/'rigged/bookmarks/poses.json')
    out=scratch(tag)
    for folder in ('traverse','priorViews'):
        for k,v in read(lab/folder/'poses.json').items():
            if k in views:assert views[k]==v
            views[k]=v
    write(out/'poses.json',views)
    print(len(views),'named poses, plus default and return')
def verified_observer(observation):
    mode=read(observation/'run.json')
    meta=read(lab/mode['mode']/'metadata.json')
    assert meta['source']==sha(root/'GEngineEditor/src/ProjectEditorHost.cpp')
    assert meta['exe']==mode['exe']
    assert meta['inputs'] and all(sha(f)==h for f,h in meta['inputs'].items())
    assert mode['frag']==sha(release/'assets/Shaders/pbr_cascade_shadow.frag')
    assert sha(lab/mode['mode']/'Release/assets/Shaders/display.comp')==sha(release/'assets/Shaders/display.comp')
    return dict(observer=mode['mode'],host=meta['source'],exe=mode['exe'],fragment=mode['frag'])
def same(p,left,right):
    return all(sha(p/(left+s))==sha(p/(right+s)) for s in ('.fp16','.rgba','.png'))
def readback(p,key):
    a=gl(p/(key+'.fp16'))
    b=np.fromfile(p/(key+'.rgba'),'u1').reshape(1080,1920,4)[::-1,:,:3]
    img=Image.open(p/(key+'.png'))
    assert img.size==(1920,1080) and np.array_equal(b,np.array(img))
    assert np.isfinite(a).all() and a.min()>=0
    return a,b
def validate(tag,route,scene,run,edit):
    out=scratch(tag)
    p=lab/run
    e=lab/edit
    subject=read(lab/scene/'record.json')
    assert all(sha(f)==h for f,h in subject['hashes'].items())
    document=read(subject['scene'])
    data=read(lab/route/'poses.json')
    known=list(csv.reader((p/'observed.csv').open()))
    assert [r[0] for r in known]==['original',*data.keys(),'return']
    rows=tests(p,data)
    assert len(rows)==len(data)
    assert read(p/'run.json')['config']==read(e/'run.json')['config']==sha(subject['project'])
    assert all('High Fidelity verified' in (t/'console.log').read_text(errors='replace') for t in (p,e))
    assert known[0][1:6]==known[1][1:6] and known[0][14:]==known[1][14:]
    assert np.allclose(np.array(known[0][6:14],float),np.array(known[1][6:14],float),rtol=1e-5,atol=1e-6)
    assert known[-1][1:]==known[1][1:]
    pairs=[('cafe','return'),('legacyshow','legacyreturn'),('glazing','pan08')]
    assert all(same(p,*pair) for pair in pairs)
    for name in data:
        if name.startswith('legacy') or name.startswith('pan'):continue
        entity=next(v for v in document['entities'] if v['name']=='Night | '+name.capitalize())
        assert entity['camera']['exposureEV']==8 and entity['camera']['toneMapping']=='Filmic'
        assert all(entity['transform'][key]==data[name][key] for key in ('position','rotationXYZW'))
        assert entity['camera']['verticalFovDegrees']==data[name]['fov']
    result={}
    last=None
    for knownrow in known:
        key=knownrow[0]
        a,b=readback(p,key)
        expected=np.array(display(a,softFilmic,8))
        di=np.abs(expected.astype('i2')-b)
        y=luma(b.astype('f'))
        row=dict(peak=float(a.max()),mean=float(y.mean()),allBlack=float((b.max(-1)==0).mean()),
                 allWhite=float((b.min(-1)==255).mean()),curveMean=float(di.mean()),curveMax=int(di.max()),
                 pins={s:sha(p/(key+s)) for s in ('.fp16','.rgba','.png')})
        if key.startswith('pan'):
            if last is not None:row.update(change=float(np.mean(abs(b.astype('i2')-last))))
            last=b
        result[key]=row
    altered=list(csv.reader((e/'observed.csv').open()))
    assert [v[0] for v in altered]==['cafe','cammove','camback','move','back','redo','restored','return',
                                     'glazing','pharmacy','original']
    pilot=list(csv.reader((e/'pilot.csv').open()))
    assert [r[0] for r in pilot]==['19','21','23'] and [r[3] for r in pilot]==['1','1','0']
    assert [r[1] for r in pilot]==['b157e12026000006','b157e12026000014','0']
    assert len({r[2] for r in pilot})==1
    piloted={}
    assert not (e/'error.txt').exists() and read(e/'exit.json')['rc']==0
    for r in altered:
        key=r[0]; live=key not in ('move','redo')
        assert r[-1]=='0' and r[1:6]==['1920','1080','4','16','4096']
        assert r[14:18]==(['8','3','1591','1'] if live else ['0','1','0','0'])
        if key not in ('glazing','pharmacy','original'):
            assert same(e,key,'cafe' if live else 'move')
            continue
        comparison=next(v for v in known if v[0]==key)
        actual=np.asarray(r[6:14],float)
        expected=np.asarray(comparison[6:14],float)
        if np.dot(actual[3:7],expected[3:7])<0:actual[3:7]*=-1
        assert np.allclose(actual,expected,rtol=1.e-5,atol=1.e-6)
        _,shot=readback(e,key)
        _,frame=readback(p,key)
        delta=abs(shot.astype('i2')-frame)
        piloted[key]=dict(maxPoseDifference=float(abs(actual-expected).max()),
            meanDisplayDifference=float(delta.mean()),peak=int(delta.max()),changed=int((delta.max(-1)>0).sum()),
            pins={s:sha(e/(key+s)) for s in ('.fp16','.rgba','.png')})
        print(key,'pilot or restored camera, display mean',float(delta.mean()))
    print('Linear capture count',len(known),'matched returns',pairs,'peak curve difference',max(y['curveMax'] for y in result.values()))
    print('Stale and undo states',[(v[0],v[14:18]) for v in altered])
    write(out/'result.json',dict(observers=[verified_observer(t) for t in (p,e)],route=sha(lab/route/'poses.json'),
        pairs=pairs,edit={r[0]:r[14:] for r in altered},pilot=pilot,piloted=piloted,frames=result))
if __name__=='__main__':
    if len(sys.argv)==2:plan(sys.argv[1])
    else:validate(*sys.argv[1:])
