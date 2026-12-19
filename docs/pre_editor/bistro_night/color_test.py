"""Check two pilot launches that differ only in the visible-source color record."""
from score import *

def assess(tag,study=None):
    out=scratch(tag)
    a,b=lab/'signsF',lab/'colorsG'
    variant=lab/'rigged'
    for key in ('samples.bin','lights.bin','primary.rgb','total.rgb','visibility.u32',
                'directions.u32','addresses.bin','patches.bin','columns.bin'):
        assert sha(variant/'pilotMoments'/key)==sha(variant/'pilotColors'/key)
    assert sha(variant/'reflectMoments/outgoing.bin')==sha(variant/'reflectColors/outgoing.bin')
    keys={'cafe':'cafe','bookshop':'bookshop0','pharmacy':'pharmacy1'}
    poses=read(lab/'bookmarks/poses.json')
    old=read(lab/'signStudy/poses.json')
    if study:matched=read(lab/study/'run.json')['cameras']
    left=tests(a,old)
    right=tests(b,poses)
    result={}
    for k,j in keys.items():
        assert poses[k]==old[j] and left[j]==right[k]
        x,y=gl(a/(j+'.fp16')),gl(b/(k+'.fp16'))
        p,t=[np.asarray(Image.open(f),'f') for f in [a/(j+'.png'),b/(k+'.png')]]
        delta=abs(t-p)
        diff=(delta.max(-1)>=2)
        r=dict(prior=j,pixels=int(np.any(x!=y,-1).sum()),display=int(diff.sum()),
               peak=float(delta.max()),mae=float(delta.mean()),linearChange=float(abs(x-y).mean()),
               sha256=[sha(a/(j+'.fp16')),sha(b/(k+'.fp16'))])
        if study:
            assert poses[k]==matched[k]
            raw=lab/study/(k+'.exr')
            hdr=exr(raw)
            truth=np.asarray(display(hdr,filmic,poses[k]['ev']),'f')
            assert np.isfinite(hdr).all()
            r.update(exr=sha(raw),wholeMAE=[float(abs(v-truth).mean()) for v in (p,t)])
            if diff.any():
                r.update(changedMAE=[float(abs(v-truth)[diff].mean()) for v in (p,t)],
                         linearMAE=[float(abs(v-hdr)[diff].mean()) for v in (x,y)])
        result[k]=r
        print(k,{name:v for name,v in r.items() if name not in ('sha256','exr')})
    write(out/'report.json',dict(reference=study,changes=result))
if __name__=='__main__':assess(*sys.argv[1:])
