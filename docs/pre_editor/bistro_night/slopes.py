"""Check normal-map slope compatibility for the imported tangent convention."""
from geometry import *
from PIL import Image
from scipy.ndimage import gaussian_filter
def audit(tag):
    out=scratch(tag)
    def load(m,b):
        ref=m['bindings'][b]['uri']
        tex=read(assets/ref[10:])
        return Image.open(assets/tex['source'][10:])
    rows={}
    for i,m in enumerate(materials):
        if 'Normal' not in m['bindings']:continue
        a=load(m,'Normal')
        b=load(m,'BaseColor')
        specs={}
        for width in [128,256,512]:
            if min(a.size)<width:continue
            size=(width,width)
            u=np.asarray(a.convert('RGB').resize(size,Image.Resampling.BOX),'f')/127.5-1
            gx,gy=(-u[:,:,:2]/np.maximum(u[:,:,2:3],.1)).transpose(2,0,1)
            albedo=np.asarray(b.convert('L').resize(size,Image.Resampling.BOX),'f')
            def grad(t,d):return (np.roll(t,-1,axis=d)-np.roll(t,1,axis=d))*.5
            dx,dy=grad(albedo,1),grad(albedo,0)
            yx,xy=grad(gx,0),grad(gy,1)
            rms=lambda x:float(np.sqrt(np.mean(x*x)))
            corr=lambda x,y:float(np.mean(x*y)/max(rms(x)*rms(y),1.e-20))
            specs[width]=dict(raw=rms(yx-xy),flipped=rms(yx+xy),curvature=corr(yx,xy),
                              reflectance=[corr(gx,dx),corr(gy,dy)],rms=[rms(gx),rms(gy)])
        rows[names[i]]=dict(id=i,orientation=m['normalConvention'],texture=m['bindings']['Normal']['uri'],checks=specs)
        if specs and i in (7,8,10,19,30,31,32,63,65,69,76,83,85,94,110):
            print(i,names[i],[(round(p['curvature'],2),*[round(v,2) for v in p['reflectance']]) for p in specs.values()],flush=True)
        a.close();b.close()
    write(out/'audit.json',rows)
if __name__=='__main__':audit(sys.argv[1])
