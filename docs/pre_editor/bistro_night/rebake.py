"""Rebuild lighting after a saved placement edit into a brand new sibling project.
Use the same geometry importer, visibility survey, solver and packaging as the review."""
import os,sys,re,uuid,subprocess
from pathlib import Path
os.environ.pop('BISTRO_DATA',None)
sys.path.insert(0,str(Path(__file__).resolve().parent))
from paths import *

def offline_jobs():
    return [
        ['build_solver.py','solver'],
        ['launch.py','mesh','geometry'],
        ['geometry.py','survey'],['prepare.py','inputs'],
        ['run_solver.py','solver','tree','bvh','0','0'],
        ['run_solver.py','solver','first','solve','.135','1.75','3','64'],
        ['run_solver.py','solver','guide','guide','.135','0','first'],
        ['run_solver.py','solver','contact','contacts','.065','.2'],
        ['density.py','density'],
        ['run_solver.py','solver','surveyNear','proximity','.064','.11','density','guide'],
        ['refine.py','contactBands'],
        ['run_solver.py','solver','full','solve',*final_solve],
        ['run_solver.py','solver','radiance','radiance','1','0','full','density','contactBands'],
        ['visibility.py','packed','full']]

def validate(document):
    v=document['view']
    if (v.get('iblEnabled') or v.get('skyVisible') or v.get('backgroundType')!='Solid' or
        any(v.get('backgroundColor',[0,0,0])) or any(v.get(k) for k in ('localLightingProbe','reflectionVisibility','irradianceField'))):
        raise ValueError('This offline recipe supports the emissive-only Night exterior')
    if (v.get('textureDetail','Full')!='Full' or v.get('textureAnisotropy')!=16 or v.get('msaaSamples')!=4
        or v.get('shadowQuality')!='High'):
        raise ValueError('Keep Full detail, 16x filtering, 4x MSAA and High shadows in the saved edit')
    template=read(day)
    nodes={e['id']:e for e in template['entities'] if not any(k in e for k in ('light','camera','environment'))}
    ids=set()
    original=lab/'rigged/mesh/mesh.json'
    if not original.is_file():original=lab/'Reconstruction/mesh/mesh.json'
    allowed=read(original)['inputs']
    for entity in document['entities']:
        # The Editor writes explicit visibility on Save even when the
        # imported scene relied on defaults. Only that exact default is safe.
        if 'visibility' in entity and entity['visibility']!={'enabled':True,'layers':4294967295}:
            raise ValueError('Keep all exterior geometry enabled on the original layers')
        fields=set(entity)-{'visibility'}
        if 'camera' in entity and fields<=set(['id','camera','parent','name','transform']):continue
        original=nodes.get(entity['id'])
        if not original or fields!=set(original)-{'visibility'} or entity['parent']!=original['parent'] or entity['id'] in ids:
            raise ValueError('Keep the existing model hierarchy and edit instance transforms or cameras')
        ids.add(entity['id'])
        if 'modelInstance' in entity:
            instance=entity['modelInstance']
            if instance['model']!=original['modelInstance']['model'] or instance.get('nodeEdits'):
                raise ValueError('Edit entire instance transforms. The mesh source and individual nodes must remain intact.')
            if any(not slot['material']['uri'].startswith('project://Assets/') or
                   not slot['material']['uri'].endswith('.gematerial') or
                   slot['material']['uri'][10:] not in allowed for slot in instance['overrides']):
                raise ValueError('Only existing Bistro material slots are supported')
    if ids!=set(nodes):raise ValueError('The Bistro instance inventory changed')
    if len([e for e in document['entities'] if e.get('camera',{}).get('primary')])!=1:
        raise ValueError('Set one primary camera in the saved edit')
    for key,digest in allowed.items():
        if key=='layout':continue
        path=assets/key
        if path.resolve()!=path or not path.is_file() or sha(path)!=digest:
            raise ValueError('A shared input changed. Left all edits intact. '+key)

def plan(stem,label):
    if not re.fullmatch('[A-Za-z][A-Za-z0-9]{0,23}',label):
        raise ValueError('Use a new short alphanumeric label beginning with a letter')
    if not stem or Path(stem).name!=stem or ':' in stem:
        raise ValueError('Use the scene file name without folders')
    filename=stem if stem.endswith('.gescene') else stem+'.gescene'
    source=assets/'Assets/Scenes/Bistro'/filename
    if source.resolve()!=source or source==day or not source.is_file():
        raise ValueError('Choose a saved Night scene under Assets/Scenes/Bistro')
    base='Bistro Night - '+label
    dest=lab/('Edit'+label)
    outputs=[dest,assets/(base+'.geproject'),source.parent/(base+'.gescene'),
             *[assets/'Assets/Directional Lightmaps'/(base+extension) for extension in ('.gelm','.gehf')]]
    if any(p.exists() or p.resolve()!=p for p in outputs):
        raise ValueError('Choose a new label. The requested output already exists or is redirected.')
    settings=dict(name=label,saved=source.relative_to(assets).as_posix(),sha256=sha(source),source=sha(day),
                  sceneId=uuid.uuid4().hex[:16],projectId=uuid.uuid4().hex[:16])
    validate(saved_scene(settings))
    jobs=offline_jobs()+[
        ['package.py','delivery','full','radiance','saved','saved','edited','packed','tree']]
    if any(not (here/j[0]).is_file() for j in jobs):raise ValueError('Incomplete offline tools')
    return settings,dest,jobs,outputs[1]

def build(args):
    if len(args) not in (2,3) or (len(args)==3 and args[2]!='check'):
        raise ValueError('Use Rebake-Edit.cmd "Bistro Night" NewLabel [check]')
    settings,dest,jobs,project=plan(*args[:2])
    print('Validated the saved exterior and shared sources. Proposed output',project,flush=True)
    if len(args)==3:
        free=shutil.disk_usage(root).free
        print(f'Free space on C is {free/2**30:.2f} GiB. Starting a bake requires 32 GiB including the 20 GiB reserve.')
        if free<32*2**30:print('The saved layout is valid. More local storage is needed for a new bake.')
        return
    import psutil
    if any((q.info['name'] or '').lower() in ('gengineeditor.exe','blender.exe','solve.exe') for q in psutil.process_iter(['name'])):
        raise RuntimeError('Close the Editor and other bake jobs before a full offline bake')
    room(12)
    dest.mkdir()
    write(dest/'layout.json',settings)
    write(dest/'plan.json',jobs)
    for i,job in enumerate(jobs):
        room(2)
        saved_scene(settings)
        print(f'[{i+1}/{len(jobs)}]',*job,flush=True)
        subprocess.run([sys.executable,'-B',str(here/job[0]),*job[1:]],cwd=root,
                       env=dict(env(dest),BISTRO_DATA=dest.name),check=True)
    print('New project',project)

if __name__=='__main__':
    try:build(sys.argv[1:])
    except (OSError,ValueError,KeyError,RuntimeError,subprocess.CalledProcessError) as e:raise SystemExit(str(e))
