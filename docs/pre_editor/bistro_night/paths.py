"""Local, non-publishing Bistro exterior research paths."""
import sys, json, hashlib, shutil, os, time
from pathlib import Path
if not __debug__:raise RuntimeError('Verification requires Python assertions')
here = Path(__file__).resolve().parent
root = here.parents[2]
base_lab = root/'logs/pre_editor/bistro-night'
variant = os.environ.get('BISTRO_DATA','')
if variant and (not variant.isalnum() or not variant.isascii()):raise ValueError('unexpected layout')
lab = base_lab/variant
library = Path('C:/dev/GEngineAssetLibrary')
blender = library/'Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64'
archive = library/'NVIDIA/ORCA/Bistro/Bistro_v5_2.zip'
target = library/'References/Bistro/Bistro_Night.png'
assets = root/'runtime/LocalRelease/GEngine Showcase'
day = assets/'Assets/Scenes/Bistro/Integrated Appearance.gescene'
release = root/'bin/Development/Release'
editor = release/'GEngineEditor/GEngineEditor.exe'
# World-space spacing map, direct integration factor, diffuse passes and
# final hemisphere samples. The previous five passes each take 512 rays.
final_solve = ('1','48','6','2048','density','contactBands')
def room(gib=1):
    free = shutil.disk_usage(root).free
    if root.drive!='C:' or lab.resolve()!=lab or free < (20+gib)*2**30:
        raise RuntimeError(('storage',free))
    return free
def sha(f):
    h = hashlib.sha256()
    with Path(f).open('rb') as inp:
        for part in iter(lambda:inp.read(1<<20),b''):h.update(part)
    return h.hexdigest()
def read(f):
    return json.loads(Path(f).read_bytes())
def write(f,data):
    with Path(f).open('x',encoding='utf8') as out:
        json.dump(data,out,indent=2,allow_nan=False,default=lambda x:x.as_posix() if isinstance(x,Path) else x.tolist())
def saved_scene(info):
    source=assets/info['saved']
    if source.parent!=assets/'Assets/Scenes/Bistro' or source.resolve()!=source or source.suffix!='.gescene':
        raise ValueError('Expected a saved Bistro scene inside the local project')
    if info['sha256']!=sha(source):raise ValueError('The edited source changed during the bake')
    doc=read(source)
    doc['sceneId']=info['sceneId']
    for key in ('directionalLightmap','lightingSha256','lightingQuality'):
        doc['view'].pop(key,None)
    return doc
def layout():
    # Bring across only the geometric instance data and materials. Baking
    # and packaging each use the same explicit layout and independent inputs.
    doc=read(day)
    entry=base_lab/'entry/record.json'
    expected=read(entry)['day'] if entry.is_file() else read(here/'exterior.json')['source']
    assert sha(day)==expected
    if variant:
        data=read(lab/'layout.json')
        assert sha(day)==data['source']
        if 'saved' in data:doc=saved_scene(data)
        rows={e['id']:e for e in doc['entities']}
        for k,change in data.get('changes',{}).items():
            row=rows[k]
            assert row['name']==change['name'] and row['modelInstance']['model']==change['model']
            row['transform']=change['transform']
            slots={m['primitive']:m for m in row['modelInstance']['overrides']}
            for index,material in change['slots'].items():slots[int(index)]['material']=material
    doc['entities']=[e for e in doc['entities'] if not ('light' in e or 'environment' in e or 'camera' in e)]
    return doc
def scratch(name,gb=1):
    room(gb)
    p=lab/name
    assert p.parent==lab and p.resolve()==p
    p.mkdir(parents=True)
    return p
def env(tmp):
    e={k:v for k,v in os.environ.items() if not k.upper().startswith(('GENGINE','GE43_','JPH_','PYTHONPATH'))}
    return dict(e,TEMP=str(tmp),TMP=str(tmp),PYTHONDONTWRITEBYTECODE='1',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
