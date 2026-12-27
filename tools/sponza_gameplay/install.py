"""Install only first-party G1 outputs. Default operation is read-only verification."""
from package import *

def allowed(rel):
    return rel in [SCENE,DEPTH,PROBES] or any(rel.is_relative_to(base) for base in [MAT,MODEL,ENV])

def target(rel):
    p=SHOW/rel
    check('..' not in rel.parts and allowed(rel) and p.resolve()==p and p.is_relative_to(SHOW),
          ('Unsafe destination',p))
    return p

def review(folder,manifest):
    files=manifest['files']
    check(set(files).isdisjoint(read(WORK/'baseline.json')['existing']),'Colliding project files')
    for rel,h in files.items():
        path=Path(rel)
        target(path)
        p=folder/path
        check(p.resolve()==p and p.stat().st_nlink==1,path)
        pin(p,h)
    for rel,h in manifest['shared'].items():
        p=SHOW/rel
        check(p.resolve().is_relative_to(SHOW),'Shared asset path')
        pin(p,h)
    sc=read(folder/SCENE)
    check(sc['sceneId']==uid('scene') and sc['sceneId']!=read(DAY)['sceneId'],'Scene key')
    entities={e['id']:e for e in sc['entities']}
    check(len(entities)==176 and all(not e['parent'] or e['parent'] in entities for e in entities.values()),'Parents')
    lights=[e for e in entities.values() if 'light' in e]
    check(Counter(x['light']['kind'] for x in lights)=={'Point':29,'Directional':1},'Light count')
    check([e['name'] for e in entities.values() if e.get('camera',{}).get('primary')]==['Moon Court'],'Primary')
    view=sc['view']
    check(not any(k in view for k in ['directionalLightmap','lightingSha256','lightingQuality'])
          and view['msaaSamples']==4 and view['textureAnisotropy']==16 and view['textureDetail']=='Full'
          and view['shadowQuality']=='High','View settings')
    for name in ['irradianceField','reflectionVisibility']:
        pin(folder/view[name]['uri'][10:],view[name]['sha256'])
    data=(folder/DEPTH).read_bytes()
    check(struct.unpack('<8sII',data[:16])==(b'GERV0004',1024,44),'GERV layout')
    check(data[56:88].hex()==manifest['geometry'],'Geometry key')
    origins=np.frombuffer(data,'<f4',offset=88+44*1024*1024*2).reshape(-1,4)
    used=[]
    for e in lights:
        if e['light']['kind']!='Point':continue
        owner=entities[e['parent']]
        check(e['transform']==TR() and not e['light']['castShadows'],'Static pairing')
        used.append(owner['id'])
        f=[*owner['transform']['position'],e['light']['range']]
        check(flat(f)==origins[len(used)-1].tobytes(),'Stale depth')
    check(len(set(used))==29,'Ownership')
    # Reconstruct the key from the candidate's indexed XYZ, actual transforms,
    # source-verified shared shapes and resolved opaque material overrides.
    src=source_rows()
    arch={(uid('entity/base/'+s['owner']),s['node'],s['mesh'],s['primitive']):s for s in src}
    check(len(arch)==349,'Base parts')
    keys=[]
    for id_,e in entities.items():
        if 'modelInstance' not in e:continue
        m=e['modelInstance']
        if id_ in used:
            p=folder/m['model']['uri'][10:]
            model=read(p)
            check(model['id']==m['model']['id'] and not m['overrides'],p)
            base=p.parent/'Source'
            for a in model['sources']:
                check(revision((base/a['path']).read_bytes())==a['revision'],'Source byte revision')
            gltf=read(base/model['primary'])
            buf=(base/'fixture.bin').read_bytes()
            def acc(i,kind,cols):
                a=gltf['accessors'][i]
                offset=gltf['bufferViews'][a['bufferView']]['byteOffset']
                return np.frombuffer(buf,dtype=kind,offset=offset,count=cols*a['count']).reshape(-1,cols)
            for part,slot in zip(gltf['meshes'][0]['primitives'],model['defaultBindings'],strict=True):
                mat=read(folder/slot['uri'][10:])
                check(mat['kind']=='Standard' and mat['id']==slot['id'],'Frame material')
                pts=acc(part['attributes']['POSITION'],'<f4',3)
                xyz=pts[acc(part['indices'],'<u4',1).ravel()]
                keys.append(key_part(digest(flat(xyz)),e['transform']))
        else:
            for o in m['overrides']:
                r=arch.pop((id_,o['node'],o['mesh'],o['primitive']))
                surface=read(folder/o['material']['uri'][10:])
                check(surface['id']==o['material']['id'] and surface['name']==r['material'].replace(' | ',' - ')
                    and (surface['kind']=='Standard')==r['opaque'],'Override '+r['material'])
                if r['opaque']:keys.append(key_part(r['shape'],e['transform']))
    check(not arch and len(keys)==433 and digest(b''.join(sorted(keys)))==manifest['geometry'],'Key mismatch')
    print('Verified',folder,len(files),'G1 assets/files,',len(keys),'opaque draws and',len(used),'point matches')

def install(job,action='check'):
    folder=WORK/job
    check(job.isalnum() and action in ('check','add','installed'),'Mode')
    manifest=read(folder/'manifest.json')
    for p,h in read(WORK/'baseline.json')['paths'].items():
        path=Path(p)
        if path.is_relative_to(SHOW):pin(path,h)
    if action=='installed':return review(SHOW,manifest)
    review(folder,manifest)
    if action!='add':return
    check(not any((p.info['name'] or '').lower().startswith('gengineeditor') for p in psutil.process_iter(['name'])),
          'Close Editor before installation')
    files=manifest['files']
    room(3)
    for p in [MAT,MODEL,ENV,DEPTH,PROBES,SCENE]:
        check(not target(p).exists(),('Occupied destination',p))
    for rel in files:check(not target(Path(rel)).exists(),rel)
    order=sorted(files,key=lambda s:s==SCENE.as_posix())
    check(order[-1]==SCENE.as_posix(),'Install scene last')
    for rel in order:
        path=target(Path(rel))
        path.parent.mkdir(exist_ok=True,parents=True)
        with (folder/rel).open('rb') as src,path.open('xb') as dst:
            shutil.copyfileobj(src,dst,1<<20)
        pin(path,files[rel])
    review(SHOW,manifest)
    put(folder/'installed.json',dict(root=SHOW,files=len(files),bytes=sum((SHOW/p).stat().st_size for p in files),
        identity=sha(folder/'manifest.json'),diskFree=shutil.disk_usage(ROOT).free))

if __name__=='__main__':install(*sys.argv[1:])
