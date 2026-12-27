"""Measure dropped interpolation support against actual gameplay first hits."""
from capture import *

def parse(path):
    raw=path.read_bytes()
    fmt,_,__,nx,ny,nz,n,*extra=struct.unpack_from('<8sII4I5f3I',raw)
    check(fmt==b'GEIRF003',fmt)
    grid=np.frombuffer(raw,'<u2',offset=64,count=nx*ny*nz*12).reshape(nz,ny,nx,12)
    block=np.frombuffer(raw,'<f4',offset=64+grid.nbytes).reshape(n,1554)
    return dict(grid=grid,lo=extra[:3],step=extra[3],eps=extra[4],p=block[:,:3],r=block[:,3],
        coeff=block[:,4:18].copy().view('<f2')[:,:27].reshape(n,9,3).astype('f'),hull=block[:,18:].reshape(n,384,4))

def gather(field,pos,normal,details=False):
    grid=field['grid']
    eps=field['eps']
    cell=np.floor((pos-field['lo'])/field['step']).astype(int)
    inside=((cell>=0)&(cell<grid.shape[:3][::-1])).all(1)
    cell[~inside]=0
    x,y,z=cell.T
    ids=grid[z,y,x].astype(int)
    valid=(ids!=65535)&inside[:,None]
    ids[~valid]=0
    v=pos[:,None]-field['p'][ids]
    facing=-(v*normal[:,None]).sum(-1)
    v+=normal[:,None]*(8.*eps)
    d2=(v*v).sum(-1)
    r2=field['r'][ids]**2
    axis=abs(v).argmax(-1)
    def component(i):
        return np.take_along_axis(v,((axis+i)%3)[:,:,None],axis=2)[:,:,0]
    sign=component(0)
    depth=abs(sign)
    def tile(i):
        return np.clip(((component(i)/np.maximum(depth,1.e-10)+1)*4).astype(int),0,7)
    sector=(2*axis+(sign<0))*64+tile(2)*8+tile(1)
    plane=field['hull'][ids,sector]
    ok=valid&(facing>=0)&(d2<r2)&(depth<=plane[:,:,3])&((plane[:,:,:3]*v).sum(-1)<=1.)
    ok[:,8:]&=~ok[:,:8].any(1)[:,None]
    ok&=ok.cumsum(1)<=4
    d2=np.maximum(d2,eps*eps)
    weight=np.where(ok,(.1+.9*np.minimum(1.,4.*facing/np.sqrt(d2)))*np.minimum(1.,4.*(1-d2/r2))/d2,0.)
    weight/=np.maximum(1.e-10,weight.sum(1,keepdims=True))
    rgb=np.einsum('ni,niac,na->nc',weight,field['coeff'][ids],sh9(normal))
    if details:return ids,weight,np.maximum(rgb,0.)
    return np.maximum(rgb,0.),ok.sum(1)

def assess(out,job,rig):
    field=parse(WORK/job/'Preview.geirr')
    g=Geometry(rig)
    values={}
    with World(g.xyz) as w:
        for name,cam in cameras().items():
            if name in ('Gate','PhysCamera003'):continue
            m=np.asarray(cam['matrix'])
            y,x=np.mgrid[:180,:320]
            f=np.tan(np.radians(cam['vfov']*.5))
            rays=unit(np.stack(((x+.5-160)*f/90,((90-y-.5)/90+cam['projection'][1][2])*f,-np.ones_like(x)),axis=2)@m[:3,:3].T)
            face,t,_=w.cast(m[:3,3],rays)
            hit=(face>=0)&(face<g.static)
            p=m[:3,3]+rays[hit]*t[hit,None]
            tri=g.xyz[face[hit]]
            n=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))
            n*=np.where((n*rays[hit]).sum(-1,keepdims=True)>0,-1.,1.)
            mats=np.array([r['mat'] for r in g.rows])[g.draws(face[hit])]
            floor=mats=='floor_01'
            ids,weight,rgb=gather(field,p,n,True)
            num=(weight>0).sum(1)
            i,j=np.where(weight>0)
            delta=field['p'][ids[i,j]]-(p[i]+n[i]*.001)
            blocked=w.cast(p[i]+n[i]*.001,unit(delta),np.linalg.norm(delta,axis=1))[0]>=0
            hidden=np.bincount(i,weights=blocked*weight[i,j],minlength=len(num))
            floor_hits=np.zeros_like(hit)
            floor_hits[hit]=floor
            image=np.zeros((*hit.shape,3))
            image[hit]=rgb
            rec=dict(hits=len(num),noSupport=int((num==0).sum()),emptyPaving=int((floor&(num==0)).sum()),
                 paving=int(floor.sum()),pavingMean=rgb[floor].mean(0) if floor.any() else None,
                 brightness=rgb.mean(0),topMissing=Counter(mats[num==0]).most_common(5),
                 hiddenWeight=hidden.sum()/max(1,(num>0).sum()),hiddenPaving=hidden[floor].sum()/max(1,floor.sum()),
                 missingPavingPoints=p[floor&(num==0)][:10])
            if floor.any():
                jump=np.linalg.norm(np.diff(image,axis=1),axis=2)
                valid=floor_hits[:,1:]&floor_hits[:,:-1]
                rec.update(pavingDelta=np.percentile(jump[valid],[50,95,99,100]))
            if name=='Moon Court':
                for u in (176,179,181,184):
                    pixel=(164,u)
                    loc=m[:3,3]+rays[pixel]*t[pixel]
                    ids,weight,r=gather(field,loc[None],np.array([[0.,1.,0.]]),True)
                    active=weight[0]>0
                    print(u,np.round(loc,3),ids[0,active],np.round(weight[0,active],3),np.round(r,4))
            values[name]=rec
            print(name,rec['noSupport'],len(num),'floor',rec['emptyPaving'],rec['paving'],np.round(rec.get('pavingDelta',[0]),4))
    if (WORK/'transport/observation.json').is_file():
        sites=read(WORK/'sites3/sites.json')['sites']
        p=np.array([r['hit'] for r in sites])
        n=np.array([r['normal'] for r in sites])
        rgb,num=gather(field,p,n)
        target=np.array(read(WORK/'transport/observation.json')['E_over_pi'])
        values['surfaceCheck']=dict(missing=int((num==0).sum()),mean=np.abs(target-rgb).mean(0),
          measured=rgb,truth=target,median=np.median(abs(rgb-target),axis=0),mae=float(abs(rgb-target).mean()))
        print('Signed checks',values['surfaceCheck']['missing'],values['surfaceCheck']['mae'])
    put(out/'sampling.json',values)

if __name__=='__main__':
    assess(fresh(sys.argv[1]),sys.argv[2],read(WORK/sys.argv[3]/'fixtures.json')['configs']['C'])
