"""Attribute image residuals to the frozen, registered G2 first hits."""
from measure import *
Q=G2/'query02'
G=G2/'dgeo'
raw=read(G/'meta.json')
rows=raw['rows']
registration=read(Q/'record.json')
assert registration['geometry']==raw['world'] and sha(Q/'query.bin')==registration['query']
assert sha(Q/'pixels.bin')==registration['pixels']
hits=np.memmap(Q/'query.bin','<u4','r').reshape(-1,3)
screen=np.memmap(Q/'pixels.bin','<f4','r').reshape(-1,3)
world=np.memmap(G/'world.f32','<f4','r').reshape(-1,3,3)
names=['Moon Court','Silk Arcade','Lion relief','Floor lanterns','Hanging lanterns','Grazing paving']

def locate(name):
    ids=np.flatnonzero(screen[:,0]==registration['labels'].index(name))
    row=np.searchsorted(np.cumsum([r['count'] for r in rows]),hits[ids,0]//2,side='right')
    n=len(ids)-int(np.array([r['two'] for r in rows])[row].sum())//2
    ids,row=ids[:n],row[:n]
    s=screen[ids,1:]
    samples=hits[ids]
    t=world[samples[:,0]//2].astype(float)
    uv=samples[:,1:].view('<f4')
    xyz=t[:,0]+(t[:,1]-t[:,0])*uv[:,0,None]+(t[:,2]-t[:,0])*uv[:,1,None]
    materials=np.array([r['material'] for r in rows])[row]
    return s,xyz,materials,row,samples[:,0]&1

def analyze(label,show=False):
    out=W/label
    for i,n in enumerate(names):
        uv,xyz,m,index,side=locate(n)
        src,baseline,final=[bins(v)@Y for v in [normal(G2/'compare01'/(LABELS[i]+'-control.png')),
                            inside(G2/'editor03'/(LABELS[i]+'.png')),array(out,i)]]
        x,y=(uv//8).astype(int).T
        materials,counts=np.unique(m,return_counts=True)
        print(n)
        for k in materials[np.argsort(counts)[::-1][:12]]:
            use=(m==k)&(y>=28)&(y<134)&(x>0)&(x<239)
            keys=(y[use],x[use])
            if use.sum()<10:continue
            p=xyz[use]
            a,b,c=[v[keys] for v in [src,baseline,final]]
            msg=np.array([a.mean(),b.mean(),c.mean(),abs(a-b).mean(),abs(a-c).mean()]).round(2)
            if show or abs(msg[-1]-msg[-2])>.75 or k in ['floor_01','ornament_lion','Patinated bronze','Gilt edge']:
                print(' ',k,len(p),msg, np.percentile(p[:,0],[5,95]).round(1))
if __name__=='__main__':
    analyze(*sys.argv[1:])
