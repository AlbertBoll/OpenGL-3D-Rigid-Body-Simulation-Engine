"""Compare a one-draw color path to separate ownership and scissored material draws."""
from frame_study import *
import re

def counts(p):
    data={}
    for r in records(p/'passes-1.csv'):
        if r[2] not in ('opaque','masked'):continue
        key=int(r[0]),r[2]
        assert key not in data and r[6:8]==['1','1']
        data[key]=int(r[4]),int(r[5])
    return data

def compare(tag,route,reference,candidate):
    # The forward and replay cases deliberately submit different numbers of
    # draws. Keep the original frame_study.study check for equal-draw trials.
    out=scratch(tag)
    names=[reference,candidate]
    results={name:run(name,route) for name in names}
    before,after=(results[k]['frames'] for k in names)
    assert list(before)==list(after)
    docs=[read(lab/k/'run.json') for k in names]
    assert docs[0]['config']==docs[1]['config']
    assert docs[0]['frag']==sha(lab/'unoptBench/Release/assets/Shaders/pbr_cascade_shadow.frag')
    assert docs[1]['frag']==sha(release/'assets/Shaders/pbr_cascade_shadow.frag')
    assert docs[0]['frag']!=docs[1]['frag']
    logs=[(lab/k/'console.log').read_text(errors='replace') for k in names]
    assert 'Emissive sample replay' not in logs[0]
    growth=re.findall('Emissive sample replay 1920x1080 4x span ([0-9]+) bytes ([0-9]+)',logs[1])
    assert len(growth)==1
    width,charge=map(int,growth[0])
    assert width%8==0 and charge==(4*1920+112*width)*4*1080
    bands=(1920+width-1)//width
    a,b=(counts(lab/k) for k in names)
    samples={}
    for key,f in before.items():
        g=after[key]
        assert np.array_equal(f['pose'],g['pose']),key
        assert f['draws'].keys()==g['draws'].keys()
        for k,v in f['draws'].items():
            if k not in ('opaque','masked'):assert g['draws'][k]==v
        for k in ('opaque','masked'):
            base=a[f['frame'],k]
            new=b[g['frame'],k]
            assert base[1]==f['draws'][k] and new[1]==g['draws'][k]
            # Each geometry batch is submitted once for coverage and once
            # per region for materials. The existing depth pass runs once.
            # Infer counts independently for both items and draw calls.
            gain=[y-x for x,y in zip(base,new)]
            assert all(v>=0 and v%bands==0 for v in gain),(key,k,base,new)
            color=[v//bands for v in gain]
            depth=[v-c for v,c in zip(base,color)]
            assert depth[0]>=depth[1]>=0 and color[0]>=color[1]>=0
            if k=='masked':assert depth==[0,0]
            if k=='opaque':assert color[1]>0
            samples.setdefault(key,{})[k]=dict(original=base,submitted=new,inferredDepth=depth,inferredSurface=color)
    for group in ('stationary','moving','all'):
        prior,now=(results[k]['groups'][group] for k in names)
        assert prior['n']==now['n']
        print(group,'ratio %.3f'%(now['fps']/prior['fps']),'mean frame ms %.3f -> %.3f'%(
            prior['frameMS']['mean'],now['frameMS']['mean']))
    write(out/'submissions.json',dict(route=route,original=reference,submitted=candidate,width=width,
        scratchBytes=charge,scissors=bands,counts=samples))
    write(out/'report.json',results)
if __name__=='__main__':compare(*sys.argv[1:])
