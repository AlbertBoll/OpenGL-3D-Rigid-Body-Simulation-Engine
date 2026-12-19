"""Evaluate the LED pattern and the bookshop from the same linear readbacks."""
from score import *
def evaluate(tag,reference,*runs):
    out=scratch(tag)
    areas={'pharmacy':(451,152,508,326),'bookshop':(446,246,503,294)}
    report={}
    for pose,(l,t,r,b) in areas.items():
        rect=np.s_[t*2:b*2,l*2:r*2]
        ref=exr(lab/reference/(pose+'.exr'))
        truth=np.array(display(ref,softFilmic,8),'f')
        def row(field):
            codes=np.array(display(field,softFilmic,8),'f')
            rendered=luma(codes[rect])
            target=luma(truth[rect])
            return dict(still=float(np.mean(abs(codes-truth))),
                patch=float(np.mean(abs(codes[rect]-truth[rect]))),
                yMean=float(rendered.mean()),yStd=float(rendered.std()),
                linearMAE=float(abs(field[rect]-ref[rect]).mean()),mean=float(luma(field[rect]).mean()),
                rgbPeak=float(field[rect].max()),logMAE=float(abs(np.log2(1+4096*luma(field[rect]))-
                np.log2(1+4096*luma(ref[rect]))).mean()))
        group=report[pose]={reference:row(ref)}
        for run in runs:
            assert pose in tests(lab/run,read(lab/reference/'run.json')['cameras'])
            group[run]=row(gl(lab/run/(pose+'.fp16')))
        for key,stats in group.items():print(pose,key,*np.round(list(stats.values()),5))
    write(out/'report.json',dict(areasAt960x540=areas,reference=reference,curve='softFilmic',ev=8,
            records=report,files={r+'/'+k:sha(lab/r/(k+('.exr' if r==reference else '.fp16')))
                for r in (reference,*runs) for k in areas}))
if __name__=='__main__':evaluate(*sys.argv[1:])
