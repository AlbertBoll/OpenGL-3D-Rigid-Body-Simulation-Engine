"""Use the existing High Fidelity daytime review as a read-only regression control."""
from paths import *
def register(tag):
    out=scratch(tag)
    history=read(lab.parent/'gpu-residency/obsBaseFinalB.json')
    project=lab.parent/'renderer-perf/Showcase/Frontage Study.geproject'
    scene=project.parent/read(project)['startupScene'][10:]
    assert project.resolve()==project and scene.resolve()==scene
    assert sha(project)==history['project'] and sha(scene)==history['scene']
    assert read(scene)['view']['lightingQuality']=='High Fidelity'
    write(out/'record.json',dict(project=project,scene=scene,hashes={str(project):sha(project),str(scene):sha(scene)}))
    print('Matched the historical High Fidelity project and scene')
def compare(tag,run):
    out=scratch(tag)
    history=lab.parent/'gpu-residency'
    earlier=read(history/'obsBaseFinalB.json')
    prior=read(history/'runs/obsBaseFinalB/views.json')
    p=lab/run
    rows={}
    for name,digest in zip(prior,earlier['route'],strict=True):
        path=p/('legacy'+name.lower()+'.fp16')
        rows[name]=dict(expected=digest,current=sha(path))
    n=sum(v['expected']==v['current'] for v in rows.values())
    print(n,'of',len(rows),'full linear frames byte exact')
    write(out/'report.json',dict(run=run,earlier=sha(history/'obsBaseFinalB.json'),matched=n,rows=rows))
    if n!=len(rows):raise SystemExit(2)
if __name__=='__main__':
    if len(sys.argv)==2:register(sys.argv[1])
    else:compare(*sys.argv[1:])
