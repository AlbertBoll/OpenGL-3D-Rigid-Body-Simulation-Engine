"""Freeze the installed Gameplay source. Only positions, draw keys and source pins may come from Day."""
import csv, sys, zipfile, struct, json, hashlib, os, shutil
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent))
import gameplay as g
from gameplay import read, pin, digest, check, sha, LOG, ROOT, SHOW, SCENE, NAME, WORK as G1, np
from package import DEPTH, PROBES, uri, uid, key_part, flat, TR, Rotation
from geometry import source_rows
W=LOG/'gameplay-g2'
DAY=LOG/'cinematic-day'
V=ROOT/'docs/pre_editor/static_lighting_visibility'
SCENE_PIN='c62ad8c91dd7903e9440c140c3f769d1554b41907bebb904edd31d4e6bf7d702'
MANIFEST='7033a4ac594f885fdb5ab3a7ae0bea7bcc4aefb2e1d275c5a9801aa5132e6ffc'
POLICY=ROOT/'GEngine/src/Renderer/StaticLightingPolicy.h'
BLEND=g.CINE/'scene-night-final/Sponza Night Cinematic.blend'
RIG=G1/'rig/fixtures.json'
MiB=1<<20
if not __debug__:raise RuntimeError('Use normal Python assertions')
assert ROOT.resolve()==Path('C:/dev/GEngine-pre-editor') and W.resolve()==W

def put(p,obj):
    assert p.resolve()==p and p.is_relative_to(W)
    p.parent.mkdir(exist_ok=True,parents=True)
    with p.open('xb') as f:
        if not isinstance(obj,bytes):
            obj=(json.dumps(obj,indent=1,ensure_ascii=True,allow_nan=False,default=lambda x:x.as_posix()
                 if isinstance(x,Path) else x.tolist())+'\n').encode()
        f.write(obj)

def source_pins():
    # Read the dependency directory alone. No table or lighting sample is borrowed.
    ref=read(g.DAY)['view']['directionalLightmap']
    p=SHOW/ref['uri'][10:]
    pin(p,'605a305e75ce33d89240db3b4f5c36596046203179a08ef373645592bd923513')
    deps={}
    with p.open('rb') as f:
        magic,*_,n,count=struct.unpack('<8s8I',f.read(40))
        assert magic==b'GELM0005' and count==785
        f.seek(n,1)
        for _ in range(count):
            k=f.read(int.from_bytes(f.read(4),'little')).decode()
            deps[k]=f.read(32).hex()
    assert len(deps)==count
    return deps

def blocks():
    n=0
    for name in read(DAY/'cleanup.json')['duplicates']:
        folder=(ROOT/name).parent
        assert folder.parent==DAY
        rec=read(folder/'result.json')
        pos=0
        h=hashlib.sha256()
        for part in rec['segments'].split('+'):
            directory=DAY/part
            pin(directory/'timing.csv',rec['timing'][part])
            with (directory/'timing.csv').open() as f:
                for row in csv.DictReader(f):
                    assert int(row['first'])==pos
                    b=(directory/f'{pos}.f32').read_bytes()
                    assert digest(b)==row['sha256'] and len(b)==int(row['count'])*120
                    h.update(b)
                    pos+=int(row['count'])
                    n+=1
        assert h.hexdigest()==rec['solved'] and pos==rec['count']
    assert n==1783
    return n

def entry():
    import review_data
    archive=read(G1/'recovery.json')
    pin(G1/'package3/manifest.json',MANIFEST)
    pin(G1/archive['path'],archive['sha256'])
    with zipfile.ZipFile(G1/archive['path']) as z:
        assert len(z.namelist())==186 and z.testzip() is None
        assert {k:digest(z.read(k)) for k in z.namelist()}==read(G1/'package3/manifest.json')['files']
    info=review_data.checksums()
    prior=read(G1/'post/checksums.json')
    assert all(v==prior[k] for k,v in info.items() if k!='free') and info['scene']==SCENE_PIN
    measurements=review_data.frame_observations()
    assert measurements==read(G1/'post/frame_observations.json')
    pins={}
    for p in [G1/'post/checksums.json',G1/'finalEditor/timings.json',G1/'matched.json',
              G1/'finalEditor/opening.csv',G1/'finalEditor/gpu.csv',G1/'finalEditor/gpu-memory.csv',
              G1/'units/units.json',G1/'transport/observation.json',G1/'recovery.json',G1/'package3/manifest.json',
              RIG,BLEND,POLICY,DAY/'dgeo/meta.json',DAY/'cleanup.json',
              *[G1/'finalEditor'/(k+'.png') for k in review_data.VIEWS.values()]]:
        pins[p.relative_to(ROOT).as_posix()]=sha(p)
    for name in ('Moon Court','Silk Arcade'):
        cfg=read(G1/'reference'/(name+'.json'))
        for ext,key in (('.exr','linear'),('.png','display')):
            p=G1/'reference'/(name+ext)
            pin(p,cfg[key])
            pins[p.relative_to(ROOT).as_posix()]=cfg[key]
    assert read(SHOW/'GEngine Showcase.geproject.editor.json')['startupSandbox']
    release=read(G1/'build3/products.json')
    assert len(release)==337
    # Preserve the exact G1 program and the mutable part of the runtime before any build.
    # Already archived identical dependencies stay referenced by digest.
    recover={}
    for k,h in release.items():
        former=G1/'entry'/k
        if former.is_file() and sha(former)==h:
            recover[k]=former.relative_to(ROOT).as_posix()
        else:
            copy=W/'g1-release'/k
            put(copy,(ROOT/k).read_bytes())
            pin(copy,h)
            recover[k]=copy.relative_to(ROOT).as_posix()
    for k in ('GEngine/src/Renderer/DirectionalLightmap.inl','GEngine/src/Renderer/StaticLightingStorage.h',
              'GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag','GEngine/src/Renderer/FrameSubmission.cpp',
              'GEngine/src/Renderer/HighFidelityLighting.inl','GEngine/src/Project/SceneDocumentResources.cpp'):
        p=ROOT/k
        assert p.stat().st_nlink==1
        put(W/'before'/k,p.read_bytes())
        pins[(W/'before'/k).relative_to(ROOT).as_posix()]=sha(p)
    post=dict(startFree=47167504384,checked=info,observations=measurements,original=pins,
              dayBlocks=blocks(),release=recover,releaseHashes=release,archive=archive,free=g.room())
    put(W/'entry.json',post)
    print('Verified G1 + Day, entry free',post['free'],flush=True)

def collect():
    pin(SHOW/SCENE,SCENE_PIN)
    pin(G1/'package3/manifest.json',MANIFEST)
    frozen=read(G1/'package3/manifest.json')
    entry=read(W/'entry.json')
    for k,h in entry['original'].items():pin(ROOT/k,h)
    sc=read(SHOW/SCENE)
    assert sc['sceneId']=='96dcf5ea39ca73fb'
    proof=source_pins()
    for k,h in {**frozen['shared'],**frozen['files']}.items():
        if 'project://'+k in proof:assert proof['project://'+k]==h
        proof['project://'+k]=h
    inputs={}
    def lock(p):
        key=uri(p)
        if key not in inputs:
            path=SHOW/p
            assert path==path.resolve() and p.parts[0]=='Assets' and '..' not in p.parts
            pin(path,proof[key])
            inputs[key]=proof[key]
        return SHOW/p
    def linked(ref):
        p=Path(ref['uri'][10:])
        d=read(lock(p))
        assert ref['uri']==uri(p) and ref['id']==d['id']
        return d
    def material(ref):
        mat=linked(ref)
        for v in mat.get('bindings',{}).values():
            texture=linked(v)
            lock(Path(texture['source'][10:]))
        return mat
    def environment(ref):
        d=linked(ref)
        lock(Path(d['source'][10:]))
    env=sc['view']['localLightingProbe']
    assert env['enabled'] and env['localSpecular'] and not env['localDiffuse']
    environment(env['environment'])
    lock(DEPTH)
    lamps={e['parent']:e for e in sc['entities'] if 'light' in e and e['light']['kind']=='Point'}
    rig=read(RIG)['configs']['C']
    assert len(lamps)==len(rig)==29
    src=source_rows()
    by_id={e['id']:e for e in sc['entities']}
    dayowners={e['id']:e for e in read(g.DAY)['entities']}
    rows=[]
    keys=[]
    nn=0
    front=reverse=zero=0
    out=W/'dgeo'
    out.mkdir()
    w=out/'world.f32'
    old=np.memmap(DAY/'dgeo/world.f32','<f4','r').reshape(-1,3,3)
    for e in sc['entities']:
        if 'environment' in e:environment(e['environment'])
        if 'modelInstance' not in e:continue
        m=e['modelInstance']
        assert not m['nodeEdits'] and not e['parent']
        model=linked(m['model'])
        base=Path(m['model']['uri'][10:]).parent/'Source'
        for source in model['sources']:
            assert lock(base/source['path']).stat().st_size==source['bytes']
        for ref in model['materials']:material(ref)
        for ref in model['defaultBindings']:material(ref)
        for ref in m['overrides']:material(ref['material'])
    with w.open('xb') as world:
        def add(x,owner,slot,mat,shape):
            nonlocal nn,front,reverse,zero
            assert x.dtype==np.float32 and x.shape[1:]==(3,3) and np.isfinite(x).all()
            a=x.astype(float)
            length=np.linalg.norm(np.cross(a[:,1]-a[:,0],a[:,2]-a[:,0]),axis=1)
            valid=int(np.count_nonzero(length))
            assert not np.any((length>0)&(length<=2e-11))
            front+=valid
            if mat['doubleSided']:reverse+=valid
            zero+=(len(x)-valid)*(1+int(mat['doubleSided']))
            row=dict(owner=owner['id'],node=slot['node'],mesh=slot['mesh'],primitive=slot['primitive'],
                start=nn,first=nn,gelm=nn,count=len(x),shape=shape,material=mat['name'],materialId=mat['id'],
                two=mat['doubleSided'],opaque=mat['kind']=='Standard',entity=owner['name'])
            rows.append(row)
            if row['opaque']:keys.append(key_part(shape,owner['transform']))
            x.tofile(world)
            nn+=len(x)
        for r in src:
            e=by_id[uid('entity/base/'+r['owner'])]
            assert e['transform']==dayowners[r['owner']]['transform']
            slot=e['modelInstance']['overrides'][r['primitive']]
            assert all(slot[k]==r[k] for k in ('node','mesh','primitive'))
            mat=material(slot['material'])
            assert mat['doubleSided']==r['two'] and mat['name']==r['material'].replace(' | ',' - ')
            assert (mat['kind']=='Standard')==r['opaque']
            add(old[r['first']:r['first']+r['count']],e,slot,mat,r['shape'])
        for e_id,rec in zip(lamps,rig,strict=True):
            e=by_id[e_id]
            assert lamps[e_id]['light']==rec['light'] and e['transform']==TR(rec['position'])
            m=e['modelInstance']['model']
            source=Path(m['uri'][10:]).parent/'Source'
            model=linked(m)
            gltf=read(lock(source/model['primary']))
            buf=lock(source/'fixture.bin').read_bytes()
            def acc(idx,dt,cols):
                a=gltf['accessors'][idx]
                b=gltf['bufferViews'][a['bufferView']]
                return np.frombuffer(buf,dt,a['count']*cols,b['byteOffset']).reshape(-1,cols)
            for slot,part,(finish,xyz) in zip(model['defaultBindings'],gltf['meshes'][0]['primitives'],rec['geometry'].items(),strict=True):
                x=acc(part['attributes']['POSITION'],'<f4',3)[acc(part['indices'],'<u4',1).ravel()].reshape(-1,3,3)
                assert np.array_equal(x,np.subtract(xyz,rec['position']).astype('f'))
                mat=material(slot)
                assert not mat['doubleSided'] and mat['name'].startswith(finish)
                add(x+np.array(rec['position'],dtype='f'),e,slot,mat,digest(flat(x)))
    key=digest(b''.join(sorted(keys)))
    assert key==frozen['geometry'] and len(keys)==433 and nn==5200482+8138 and len(rows)==436
    assert len({(r['owner'],r['node'],r['mesh'],r['primitive']) for r in rows})==len(rows)
    meta=dict(total=nn,mapped=nn,rows=rows,world=sha(w),key=key,scene=NAME,opaqueDraws=len(keys))
    del sc['view']['irradianceField']
    put(out/'input.gescene',(json.dumps(sc,separators=(',',':'),allow_nan=False)+'\n').encode())
    sides=front+reverse
    height=4*((sides+16383)//16384)
    words=3*((nn+15)//16)
    compact=4*words+24*4096*height
    depth=44*2*1024**2
    assert (SHOW/DEPTH).stat().st_size==depth+88+29*16
    assert compact+depth<256*MiB and compact+depth+4*sides>256*MiB
    size=dict(front=front,reverse=reverse,omittedZeroArea=zero,sides=sides,level=[4096,height],
              directoryWords=words,explicit=compact+4*sides,implicit=compact,depth=depth,spare=256*MiB-compact-depth,
              explicitSpare=256*MiB-compact-depth-4*sides)
    put(out/'meta.json',meta)
    put(out/'source.json',dict(inputs=inputs,rig=sha(RIG),blend=sha(BLEND),scene=SCENE_PIN,
            sourceScene=sha(out/'input.gescene'),entry=sha(W/'entry.json'),geometry=sha(out/'meta.json'),sizes=size))
    print(len(inputs),'inputs',key,nn,'triangles',size,flush=True)

if __name__=='__main__':
    g.room(4.21)
    if sys.argv[1]=='entry':
        assert not W.exists()
        entry()
    elif sys.argv[1]=='collect':collect()
    else:raise ValueError(sys.argv)
