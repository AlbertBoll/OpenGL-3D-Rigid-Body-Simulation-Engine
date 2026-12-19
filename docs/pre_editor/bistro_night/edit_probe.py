"""Check one private saved edit and the actual rebake import path. No edits to the review scene."""
import re
from review import *
def stage(label,subject):
    if not re.fullmatch(r'Test[A-Za-z0-9]{1,16}',label):raise ValueError('expected a test name')
    out=scratch('draft'+label,2)
    doc=read(lab/subject/'record.json')
    assert all(sha(path)==h for path,h in doc['hashes'].items())
    work,scene=new_draft(Path(doc['project']),Path(doc['scene']),label)
    pins={**doc['hashes'],str(work):sha(work)}
    write(out/'before.json',read(scene))
    write(out/'record.json',dict(project=work,scene=scene,initial=sha(scene),hashes=pins))

def verify(label,run):
    from rebake import plan
    out=lab/('draft'+label)
    doc=read(out/'record.json')
    assert all(sha(path)==h for path,h in doc['hashes'].items())
    before=read(out/'before.json')
    after=read(doc['scene'])
    saved=(lab/run/'save.txt').read_text().splitlines()
    print(saved,flush=True)
    assert 'out of date' in saved[0] and saved[1].startswith('Saved an unlit working edit')
    assert before['sceneId']==after['sceneId']
    assert before['view']['lightingQuality']=='High Fidelity' and after['view'].get('lightingQuality','Standard')=='Standard'
    import numpy as np
    a={e['id']:e for e in before['entities']}
    b={e['id']:e for e in after['entities']}
    assert a.keys()==b.keys()
    changes={k:[a[k]['transform']['position'],b[k]['transform']['position']] for k in a
        if not np.allclose(a[k]['transform']['position'],b[k]['transform']['position'],atol=1e-5,rtol=1e-6)}
    print(len(changes),list(changes.items())[:2],flush=True)
    assert changes.keys()=={'f2558a041e6ebad2'}
    settings,dest,jobs,target=plan('Bistro Draft '+label,label)
    print('Ready to inspect saved edit for',target)
    write(out/'change.json',dict(saved=sha(doc['scene']),changes=changes,save=saved,layout=settings))
    dest.mkdir()
    write(dest/'layout.json',settings)
    write(dest/'plan.json',jobs)
if __name__=='__main__':
    (stage if sys.argv[1]=='create' else verify)(*sys.argv[2:])
