"""Compare normal direction responses after masking cross-material edges."""
from diagnostics import *
def study(tag):
    out=scratch(tag)
    a=at(lab/'viewD/cafe.png')
    b=at(lab/'positiveD/cafe.png')
    c=at(lab/'flatD/cafe.png')
    y=at(target)
    m=layer('cafe','rigged/depthD')
    interior=(maximum_filter(m,5)==minimum_filter(m,5))
    names_by_id=[Path(k).stem for k in read(lab/'rigged/mesh/mesh.json')['mats']]
    frames=[a,b,c,y]
    def detail(x):return x-gaussian_filter(x,1.5)
    values=[luma(v) for v in frames]
    high=[detail(v) for v in values]
    stats={}
    for k,n in Counter(m[interior].ravel()).most_common():
        if n<280 or k<0:continue
        selected=interior&(m==k)
        hp=[v[selected] for v in high]
        cov=lambda x,z:np.dot(x,z)/max(1.e-10,np.linalg.norm(x)*np.linalg.norm(z))
        row=dict(n=n,contrast=[abs(v).mean() for v in hp],corr=[cov(v,hp[3]) for v in hp],
                 mae=[abs((v-y)[selected]).mean() for v in frames],
                 delta=[abs((v-c)[selected]).mean() for v in frames],
                 bandError=[abs(v-hp[3]).mean() for v in hp],signGain=abs(hp[0]-hp[3]).mean()-abs(hp[1]-hp[3]).mean())
        stats[names_by_id[k]]=row
        if n>5800 or abs(row['signGain'])>.08:
            print(names_by_id[k][:32],n,np.round(row['contrast'],2),np.round(row['mae'][:3],2),np.round(row['bandError'][:3],2))
    write(out/'report.json',dict(order=['original normals','all positive','flat','ORCA target'],stats=stats,
             full=[dict(mean=np.mean(v,axis=(0,1)),mae=abs(v-y).mean()) for v in frames]))
if __name__=='__main__':study(sys.argv[1])
