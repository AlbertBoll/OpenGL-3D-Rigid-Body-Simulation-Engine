"""Start the ordinary solution Editor with the separate Night project and private workspace."""
import os,sys,subprocess,re,uuid
from pathlib import Path
os.environ.pop('BISTRO_DATA',None)
sys.path.insert(0,str(Path(__file__).resolve().parent))
from workspace import *

def new_draft(descriptor,scene,label):
    """Give an edit its own identity before the first save. Share the current, verified lighting."""
    if not re.fullmatch(r'[A-Za-z][A-Za-z0-9]{0,23}',label):
        raise ValueError('Use a new short alphanumeric name beginning with a letter')
    room(1)
    project=read(descriptor)
    document=read(scene)
    name='Bistro Draft '+label
    folder=assets/'Assets/Scenes/Bistro'
    working=assets/(name+'.geproject')
    draft=folder/(name+'.gescene')
    if (scene.parent!=folder or descriptor.parent!=assets or scene.resolve()!=scene or descriptor.resolve()!=descriptor
        or any(p.exists() or p.resolve()!=p for p in [working,draft])):
        raise ValueError('Choose an unused draft name inside the local Night project')
    if (document['view'].get('lightingQuality')!='High Fidelity' or
        project.get('startupScene')!='project://'+scene.relative_to(assets).as_posix()):
        raise ValueError('Expected the reviewed High Fidelity scene')
    document['sceneId']=uuid.uuid4().hex[:16]
    project.update(projectId=uuid.uuid4().hex[:16],name=name,startupScene='project://'+draft.relative_to(assets).as_posix())
    with draft.open('x',encoding='utf8') as f:json.dump(document,f,ensure_ascii=False,separators=(',',':'),allow_nan=False)
    write(working,project)
    print('Created',working,'and',draft,flush=True)
    return working,draft

def review(args):
    editing=len(args)==2 and args[0]=='edit'
    if not editing and args not in ([],['check']):
        raise ValueError('Use Open-Review.cmd, Open-Review.cmd edit Name or Open-Review.cmd check')
    descriptor=assets/'Bistro Night.geproject'
    scene=assets/'Assets/Scenes/Bistro/Bistro Night.gescene'
    if root!=Path('C:/dev/GEngine-pre-editor') or assets.resolve()!=assets:
        raise RuntimeError('This review is local to the pre-editor worktree on C.')
    for path in (editor,descriptor,scene):
        if path.resolve()!=path or not path.is_file():raise RuntimeError(f'Missing or redirected file {path}')
    if read(descriptor)['startupScene']!='project://Assets/Scenes/Bistro/Bistro Night.gescene':
        raise RuntimeError('The project now opens a different scene. Open it explicitly in the Editor.')
    manifest=read(lab/'candidate.json')
    if args==['check']:
        groups=['installed','product','shared','evidence','source']
        changes=[]
        if target.resolve()!=target or not target.is_file() or sha(target)!=manifest['owner']:
            changes.append(str(target))
        for group in groups:
            items=manifest[group]
            for key,pin in items.items():
                path=root/key
                if not path.is_relative_to(root) or path.resolve()!=path or not path.is_file() or sha(path)!=pin:
                    changes.append(key)
            print('Checked',len(items),group,'files')
        if changes:raise ValueError('Review inputs changed. All edits were left in place.\n'+'\n'.join(changes[:12]))
        print('The ordinary Release Editor, scene, bake, shared assets and review evidence match.')
        return 0
    if any(sha(file)!=manifest[k][file.relative_to(root).as_posix()]
           for k,file in [('installed',editor),('installed',release/'assets/Shaders/pbr_cascade_shadow.frag'),
                          ('installed',release/'assets/Shaders/display.comp'),('product',scene),('product',descriptor)]):
        print('Opening the current working files. The recorded review used different bytes.',flush=True)
    e,_=profile(owner=True)
    if editing:
        if any(sha(root/key)!=digest for key,digest in manifest['product'].items()):
            raise ValueError('Choose the current working project explicitly. The original review project or bake changed.')
        descriptor,scene=new_draft(descriptor,scene,args[1])
    cwd=lab/'ReviewHome'/('visit-'+str(time.time_ns()))
    if cwd.resolve()!=cwd:raise RuntimeError('Unexpected review working directory')
    cwd.mkdir()
    print('Opening Bistro Night in the Release x64 Editor.',flush=True)
    return subprocess.call([str(editor),'--project',str(descriptor)],env=e,cwd=cwd)

if __name__=='__main__':
    try:sys.exit(review(sys.argv[1:]))
    except (OSError,ValueError,KeyError,RuntimeError) as e:sys.exit(str(e))
