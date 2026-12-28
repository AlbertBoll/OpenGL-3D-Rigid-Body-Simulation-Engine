"""Return-pose and image motion checks on unmodified native display readbacks."""
from measure import *

def check(label):
    out=W/label
    points=read(W/'corridors.json')['proof']
    ids=('26','25')
    motion=[]
    for j in range(60,77):
        frame=array(out,j)
        twin=array(out,136-j)
        delta=abs(frame.astype(int)-twin)
        vp=np.fromfile(out/f'{j}.vp',sep=' ').reshape(4,4)
        assert sha(out/f'{j}.vp')==sha(out/f'{136-j}.vp')
        row=dict(shot=j,excursion=.04*min(j-60,76-j),returnPeak=delta.max(),changed=int(np.count_nonzero(delta)),
                 sha=sha(out/f'{j}.rgba'),project=sha(out/f'{j}.vp'),light=[])
        for k in ids:
            pos=points[k]['cameras']['Grazing paving']['specular']
            clip=vp@np.r_[pos,1.]
            center=960+960*clip[0]/clip[3]
            l=int(center)-170
            region=frame[646:817,l:l+340].astype(float)
            # Suppress the dark blue stone. Stay below the visible foot.
            weight=np.maximum(0.,region[...,0]-region[...,2]-20)
            centroid=l+weight.sum(0)@np.arange(340)/weight.sum()
            spread=np.sqrt((weight.sum(0)@(l+np.arange(340)-centroid)**2)/weight.sum())
            row['light'].append(dict(lamp=int(k)+1,centroid=centroid,spread=spread,weight=weight.sum()))
        if j in [60,64,68]:print(j,row['light'])
        motion.append(row)
    silk={}
    for a,b in [(1,9),(6,8)]:
        delta=abs(array(out,a).astype(int)-array(out,b))
        silk[str(a)]=dict(other=b,peak=delta.max(),changed=np.count_nonzero(delta))
    prints=[]
    for i in range(2):
        lane=[r['light'][i] for r in motion[:9]]
        x=np.array([r['centroid'] for r in lane])
        w=np.array([r['weight'] for r in lane])
        prints.append(dict(start=x[0],end=x[-1],movement=x[-1]-x[0],steps=np.diff(x),maxRelativeStep=abs(np.diff(w)/w[:-1]).max()))
    print('motion',prints,'worst return',max(r['returnPeak'] for r in motion),'silk',silk)
    put(out/'motion.json',dict(records=motion,driver=sha(Path(__file__)),silk=silk,drift=prints))

if __name__=='__main__':check(sys.argv[1])
