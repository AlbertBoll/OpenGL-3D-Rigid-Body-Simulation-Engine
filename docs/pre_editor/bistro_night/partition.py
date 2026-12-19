"""Inspect three independent luminance terms in the same frame without lighting changes."""
from variant import *
def partition(probe):
    original='    return direct+(1.-F)*s.diffuse*PI*bounce+spec;'
    code="""    const vec3 y=vec3(.2126,.7152,.0722);
    return vec3(dot(y,direct),dot(y,(1.-F)*s.diffuse*PI*bounce),dot(y,spec));"""
    variants(probe,{'split':[(original,code)]})

def images(tag,record,full,*poses):
    from compare import gl,luma,filmic,np,Image
    out=scratch(tag)
    groups=['direct','diffuse','gloss']
    report={}
    for k in poses:
        original=gl(lab/full/(k+'.fp16'))
        terms=gl(lab/record/(k+'.fp16'))
        assert np.isfinite(terms).all() and terms.min()>=0
        # Emission is added separately in RGB. Check the sum away from it.
        test=luma(original)
        diff=abs(terms.sum(-1)-test)
        active=(test>1.e-6)
        delta=diff[active]/test[active]
        stats=dict(relativeResidual=np.percentile(delta,[50,90,95,99,99.9]),
                  channels=groups,view=sha(lab/record/(k+'.fp16')))
        for i,group in enumerate(groups):
            a=terms[:,:,i]
            p=Image.fromarray(np.rint(filmic(a,8)).astype('u1'))
            p.save(out/(k+'-'+group+'.png'))
            p.resize((960,540),Image.Resampling.LANCZOS).save(out/(k+'-'+group+'-small.png'))
        if k=='metal':
            stats['rearFender']=np.mean(terms[820:1050,1110:1680],axis=(0,1),dtype=np.float64)
            strip=[]
            for a in (*np.moveaxis(terms,2,0),test):
                strip.append(filmic(a[750:1080,1040:1810],8))
            grid=np.vstack([np.hstack(strip[:2]),np.hstack(strip[2:])])
            Image.fromarray(np.rint(grid).astype('u1')).save(out/'rear.png')
        print(k,stats)
        report[k]=stats
    write(out/'result.json',report)
if __name__=='__main__':
    if len(sys.argv)==2:partition(sys.argv[1])
    else:images(*sys.argv[1:])
