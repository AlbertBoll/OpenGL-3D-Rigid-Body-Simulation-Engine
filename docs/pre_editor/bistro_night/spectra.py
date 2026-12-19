"""Compare a texture-wide chromaticity with the distribution on the actual luminous faces."""
from geometry import *
from PIL import Image
def study(label,job):
    out=scratch(label)
    inputs=read(lab/'inputs/emitters.json')
    active=np.memmap(lab/'inputs/objects.bin','<u4','r',offset=12+4*mesh['count'],shape=mesh['count'])
    table=np.fromfile(lab/job/'lights.bin','<f4').reshape(-1,8)
    rows={}
    colors={}
    scale=lambda c:c/max(1.e-10,c.max())
    for i,lamp in enumerate(inputs):
        mat=lamp['mat']
        if mat not in colors:
            m=materials[mat]
            path=assets/read(assets/m['bindings']['Emissive']['uri'][10:])['source'][10:]
            tex=np.array(Image.open(path).convert('RGB'))
            colors[mat]=None if np.all(tex==tex[0,0]) else tex
        t=colors[mat]
        if t is None:continue
        q=tri[active==i].astype('d')
        rng=np.random.default_rng(i+463)
        a=q[:,:,:3]
        area=np.linalg.norm(np.cross(a[:,1]-a[:,0],a[:,2]-a[:,0]),axis=-1)
        j=rng.choice(len(q),2**19,p=area/area.sum())
        uv=q[j,:,6:]
        u,v=rng.random((2,len(j),1))
        u=np.sqrt(u)
        xy=(1-u)*uv[:,0]+u*v*uv[:,1]+u*(1-v)*uv[:,2]
        h,w=t.shape[:2]
        c=t[((1-xy[:,1])%1*h).astype(int),(xy[:,0]%1*w).astype(int)]/255
        c=np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
        spectrum=scale(c.mean(0))
        old=table[i,4:7]
        partial=[scale(c[xy[:,0]<xy[:,0].mean()].mean(0)),scale(c[xy[:,0]>=xy[:,0].mean()].mean(0)),
                 scale(c[xy[:,1]<xy[:,1].mean()].mean(0)),scale(c[xy[:,1]>=xy[:,1].mean()].mean(0))]
        rows[i]=dict(mat=names[mat],uvMin=xy.min(0),uvMax=xy.max(0),area=spectrum,texture=old,halves=partial)
        print(i,names[mat],old.round(3),spectrum.round(3),'halves',np.round(partial,3).tolist())
    write(out/'report.json',dict(emitters=len(table),varying=rows,triangles=mesh['sha'],pilot=sha(lab/job/'lights.bin')))
if __name__=='__main__':study(*sys.argv[1:])
