"""Verify readback equality before and after a representation change."""
from paths import *
import numpy as np
def compare(tag,a,b):
    out=scratch(tag);left,right=lab/a,lab/b
    assert (left/'observed.csv').read_bytes()==(right/'observed.csv').read_bytes()
    poses=(left/'observed.csv').read_text().splitlines()
    report={}
    for line in poses:
        key=line.split(',')[0]
        assert line.endswith(',1591,1,0,1,0')
        for fmt,dtype in [('rgba','u1'),('fp16','<f2')]:
            name=key+'.'+fmt
            first,second=left/name,right/name
            assert first.stat().st_size==second.stat().st_size==1920*1080*4*np.dtype(dtype).itemsize
            x,y=sha(first),sha(second)
            result=report[name]=dict(before=x,after=y)
            if x!=y:
                delta=np.abs(np.fromfile(first,dtype).astype('f')-np.fromfile(second,dtype))
                result.update(changed=int((delta!=0).sum()),max=float(delta.max()),mean=float(delta.mean()))
                print(name,result)
    write(out/'report.json',report)
    print(len(report),'compared',sum(k['before']==k['after'] for k in report.values()),'byte exact')
    assert all(k['before']==k['after'] for k in report.values())
if __name__=='__main__':compare(*sys.argv[1:])
