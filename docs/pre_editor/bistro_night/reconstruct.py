"""Recreate the authoring changes from source. Requires the matching local Showcase import."""
from rebake import offline_jobs
from paths import *
import subprocess

def describe():
    recipe=read(here/'exterior.json')
    if not day.is_file() or sha(day)!=recipe['source']:
        raise RuntimeError(f'Expected the existing Integrated Appearance import, SHA-256 {recipe["source"]}')
    entities=read(day)['entities']
    palette={slot['material']['id']:slot['material'] for e in entities if 'modelInstance' in e
             for slot in e['modelInstance']['overrides']}
    update={}
    for name,entry in recipe['instances'].items():
        item,=[e for e in entities if e['name']==name]
        transform=dict(item['transform'],position=entry['position'],rotationXYZW=entry['rotationXYZW'])
        slots={k:palette[v] for k,v in entry['slots'].items()}
        update[item['id']]=dict(name=name,model=item['modelInstance']['model'],transform=transform,slots=slots)
    doc=dict(source=recipe['source'],reference=recipe['reference'],changes=update)
    payload=json.dumps(doc,indent=2,allow_nan=False).replace('\n','\r\n').encode()
    assert hashlib.sha256(payload).hexdigest()==recipe['geometryLayout']
    cameras=recipe['cameras']
    assert len(cameras)==21 and next(iter(cameras))=='cafe'
    for v in cameras.values():
        assert v['ev']==8
        v['ev']=float(v['ev'])
    jobs=offline_jobs()+[['package.py','delivery','full','radiance','bookmarks','Filmic','owner','packed','tree']]
    assert all((here/job[0]).is_file() for job in jobs)
    return doc,cameras,jobs

def compare(inputs):
    shared={k:v for k,v in inputs.items() if k!='layout'}
    assert len(shared)==3027
    digest=hashlib.sha256(json.dumps(shared,sort_keys=True,separators=(',',':')).encode()).hexdigest()
    if digest!=read(here/'exterior.json')['inputDigest']:
        raise RuntimeError('The 3,027 project, scene and external input identities do not match the import.')
    print('Matched input digest',digest,flush=True)

def main(mode):
    layout,cameras,jobs=describe()
    print('Source layout,',len(layout['changes']),'instances,',len(cameras),'cameras,',len(jobs),'offline stages',flush=True)
    if mode=='check':
        if (lab/'rigged/mesh/mesh.json').is_file():
            assert read(lab/'rigged/layout.json')==layout
            assert read(lab/'rigged/bookmarks/poses.json')==cameras
            compare(read(lab/'rigged/mesh/mesh.json')['inputs'])
        return
    if mode!='bake':raise ValueError('Choose check or bake')
    import psutil
    if os.name!='nt' or root.drive!='C:' or assets.resolve()!=assets:
        raise ValueError('Use the local Windows worktree on C')
    if any((p.info['name'] or '').lower() in ('solve.exe','blender.exe','gengineeditor.exe') for p in psutil.process_iter(['name'])):
        raise RuntimeError('Close the Editor and other bake jobs before starting')
    for f in ('Bistro Night.geproject','Assets/Scenes/Bistro/Bistro Night.gescene',
              'Assets/Directional Lightmaps/Bistro Night.gelm','Assets/Directional Lightmaps/Bistro Night.gehf'):
        path=assets/f
        if path.resolve()!=path or path.exists():
            raise RuntimeError(f'Keep the existing delivery intact. Output unavailable at {path}')
    if not (blender/'blender.exe').exists() or not (blender/'blender.shared/embree4.dll').exists():
        raise RuntimeError(f'Expected Blender 4.5.17 with Embree at {blender}')
    data=scratch('Reconstruction',12)
    write(data/'layout.json',layout)
    (data/'bookmarks').mkdir()
    write(data/'bookmarks/poses.json',cameras)
    write(data/'plan.json',jobs)
    for i,job in enumerate(jobs):
        room(2)
        assert sha(day)==layout['source'] and read(data/'layout.json')==layout and read(data/'bookmarks/poses.json')==cameras
        print(f'[{i+1}/{len(jobs)}]',*job,flush=True)
        subprocess.run([sys.executable,'-B',str(here/job[0]),*job[1:]],cwd=root,
                       env=dict(env(data),BISTRO_DATA=data.name),check=True)
        if job[0]=='launch.py':compare(read(data/'mesh/mesh.json')['inputs'])
    print('Open',assets/'Bistro Night.geproject','in the Release Editor.')
if __name__=='__main__':
    if len(sys.argv)!=2:raise SystemExit('Usage: reconstruct.py check | bake')
    main(sys.argv[1])
