"""Bind an in-memory equality check to actual programs, quality, images, poses and field."""
from paths import *
import csv
def check(label,newrun):
    p=lab/newrun
    run=read(p/'run.json')
    probe=lab/run['mode']
    meta=read(probe/'metadata.json')
    assert meta['profile']=='compare'
    assert meta['exe']==run['exe']==sha(probe/'Release'/editor.relative_to(release))
    assert meta['source']==sha(root/'GEngineEditor/src/ProjectEditorHost.cpp')
    assert meta['inputs'] and all(sha(k)==h for k,h in meta['inputs'].items())
    assert run['frag']==sha(probe/'Release/assets/Shaders/pbr_cascade_shadow.frag')
    q=lab/meta['reference']
    assert q.parent==lab and run['config']==read(q/'run.json')['config']
    for r in (p,q):
        assert read(r/'exit.json')['rc']==0
        assert 'Directional lightmap bound 1591 static draws' in (r/'console.log').read_text(errors='replace')
    original={r[0]:r for r in csv.reader((q/'observed.csv').open())}
    result=list(csv.reader((p/'observed.csv').open()))
    assert result and all(r==original[r[0]] and r[1:6]==['1920','1080','4','16','4096']
                       and r[14:]==['8','3','1591','1','0','1','0'] for r in result)
    rows=list(csv.reader((p/'comparison.csv').open()))
    assert len(rows)==2*len(result)
    pairs={}
    for i,r in enumerate(result):
        for j,ext in enumerate(('.fp16','.rgba')):
            key,kind,num,changed=rows[2*i+j]
            assert (key,kind)==(r[0],ext)
            name=key+ext
            assert int(num)==(q/name).stat().st_size==1920*1080*(8 if j==0 else 4)
            pairs[name]=dict(source=sha(q/name),changedPixels=int(changed))
    assert len(pairs)==len(rows)
    total=sum(s['changedPixels'] for s in pairs.values())
    print(len(result),'images, differing pixels (resolved and displayed)',total)
    out=scratch(label)
    write(out/'result.json',dict(first=meta['reference'],second=newrun,referenceShader=read(q/'run.json')['frag'],
        shader=run['frag'],firstProgram=read(q/'run.json')['exe'],program=run['exe'],profile=sha(probe/'metadata.json'),
        observed=sha(p/'observed.csv'),comparison=sha(p/'comparison.csv'),images=pairs,changed=total,allFrames=len(result)==len(original)))
    if total:raise ValueError('Images differ. Inspect before considering adoption.')
if __name__=='__main__':check(*sys.argv[1:])
