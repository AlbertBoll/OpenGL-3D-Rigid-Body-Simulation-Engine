"""Select 64 signed incident observations from actual Day placement, checking the G1 blockers."""
from geometry import *

def select(dest,job):
    doc=read(WORK/job/'fixtures.json')
    g=Geometry(doc['configs']['C'])
    samples=[]
    report={}
    with World(g.xyz) as w:
        for mode,wanted in [('baseplan',{'floor_01':8,'ornament_lion':8}),
                            ('cellplan',{'Velvet | red':4,'Velvet | green':4,'door_stoneframe':8,'stone_trims':8}),
                            ('tightplan',{'*':8}),('outerplan',{'*':8})]:
            root=LOG/'cinematic-day'/mode
            fn=root/'sites.npy'
            start=read(root/'plan.json')
            pin(fn,start['sites'])
            # surface.py writes the world.f32 digest, checked by Geometry.
            check(start['geometry']==read(LOG/'cinematic-day/dgeo/meta.json')['world'],'Placement geometry')
            a=np.load(fn,mmap_mode='r')
            sel=np.random.default_rng(31397).choice(len(a),min(131072,len(a)),replace=False)
            row=a[sel]
            p=row[:,:3].astype(float)
            n=unit(row[:,3:].astype(float))
            # A real receiver must be visible from the lifted side. Round-trip
            # to the same finite surface and test the outward one-mm segment.
            face,t,uv=w.cast(p+.001*n,-n,.002)
            # The ordinary site is already offset from its receiver. Select
            # only the measured 0.75 mm population and verify actual normals.
            tri=g.xyz[face]
            axis=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))
            good=(face>=0)&(face<g.static)&(np.abs(t-.00175)<.00001)&(abs((axis*n).sum(1))>.9999)
            hit=p+n*(.001-t[:,None])
            close=w.cast(hit+.000001*n,n,.000999)[0]>=0
            indexes=g.draws(face)
            mats=np.array([r['mat'] for r in g.rows])[indexes]
            report[mode]=dict(pin=start['sites'],tested=len(sel),surface=int(good.sum()),
                               blocked=int((good&close).sum()))
            for family,count in wanted.items():
                cloth=family.startswith('Velvet')
                valid=good&~close
                if family!='*':valid&=np.char.startswith(mats,family)
                chosen=0
                for i in np.where(valid)[0]:
                    if any(np.linalg.norm(hit[i]-s['hit'])<.06 for s in samples):continue
                    if cloth and w.cast(hit[i]-.000001*n[i],-n[i],.000999)[0]>=0:continue
                    for sign in ([1,-1] if cloth else [1]):
                        samples.append(dict(plan=mode,index=int(sel[i]),material=mats[i],group=family,
                            owner=g.rows[indexes[i]]['owner'],face=int(face[i]),uv=uv[i],hit=hit[i],
                            normal=n[i]*sign,side=sign,point=hit[i]+n[i]*sign*.00075))
                    chosen+=1
                    if chosen==count:break
                check(chosen==count,(mode,family,chosen))
            print(mode,report[mode],flush=True)
    check(len(samples)==64,'Bounded subset')
    doc.update(sites=samples,siteChecks=report,skyValue=np.array(setup()['sky'])*setup()['dome'],geometryKey=g.key)
    put(dest/'fixtures.json',doc)
    put(dest/'sites.json',dict(checks=report,sites=samples))

if __name__=='__main__':select(fresh(sys.argv[1]),sys.argv[2])
