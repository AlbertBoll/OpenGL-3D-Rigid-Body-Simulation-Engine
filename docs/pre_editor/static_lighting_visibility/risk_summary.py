"""Classify the old support using the geometric observations from defects.cpp."""
from common import *
dtype=np.dtype([('lane','<u4')]+[(k,'u1') for k in 'blocked back behind missing center corner both risk'.split()]+[('area','<f4'),('span','<f4')])
def load(study):
    p=L/study
    m=read(p/'report.json')
    assert m['exit']==0 and m['tool']['code']=='defects'
    rows=np.memmap(p/'risk.bin',dtype,'r')
    assert np.all(rows['lane'][1:]>rows['lane'][:-1])
    return rows
def inspect(study):
    r=load(study)
    print('rows',len(r), 'missing',np.sum(r['missing']>0))
    def stat(k,q):
        print(k,'count',q.sum(),'area',round(r['area'][q].sum(),2),'span',np.round(np.quantile(r['span'][q],[.5,.9,.99,1]),4))
    for key in ['blocked','both','back','risk','center','behind']:
        for v in [1,128,255]:
            mask=r[key]>=v
            if mask.any():stat(key+str(v),mask)
    print('totals',np.percentile(r['span'],[50,95,99,99.9,100]))
if __name__=='__main__':inspect(sys.argv[1])
