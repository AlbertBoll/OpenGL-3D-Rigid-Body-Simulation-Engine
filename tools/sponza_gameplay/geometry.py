"""Register opaque gameplay geometry against the Day draw table. No radiance reuse."""
from rig import *
from trace import World

def flat(a):
    a=np.array(a,dtype='<f4')
    a[a==0]=0
    return a.tobytes()

def key_part(shape,t):
    v=t['position']+t['rotationXYZW']+t['scale']
    tag=b'' if flat(v)==flat([0,0,0,0,0,0,1,1,1,1]) else b'T'+flat(v)
    return hashlib.sha256(bytes.fromhex(shape)+tag).digest()

def TR(position=(0,0,0)):
    return dict(position=list(position),rotationXYZW=[0,0,0,1],scale=[1,1,1])

def source_rows():
    geo=LOG/'cinematic-day/dgeo'
    tbl=read(geo/'meta.json')
    pin(geo/'world.f32',tbl['world'])
    check(tbl['key']=='4010a431a9b02bee46a40151a26a48fb61fb56d81e44207deb8ca5d95cf79333','Day geometry key')
    src=read(DAY)
    ents={e['id']:e for e in src['entities']}
    day=read(SOURCE/'day.json')
    night=extracted()[0]
    lookup={d['name']:d for d in night['draws'] if d['part'] in ('base','curtain','backing')}
    old=[]
    rows=[]
    for x,r in zip(day['draws'],tbl['rows'],strict=True):
        owner=ents[r['owner']]
        tag=key_part(r['shape'],owner['transform'])
        if r['opaque']:old.append(tag)
        if owner['name'].startswith(('lamp_','lamps_')):continue
        y=lookup[x['name']]
        check(y['material']==r['material']==x['material'] and y['count']==r['count']==x['count'] and
              y['matrix']==x['matrix'] and
              night['primitives'][y['primitive']]['sha256']==day['primitives'][x['primitive']]['sha256'],x['name'])
        rows.append(dict(r,source=y,ownerName=owner['name'],key=tag.hex()))
    check(len(rows)==349 and digest(b''.join(sorted(old)))==tbl['key'],'Day placement closure')
    return rows

class Geometry:
    def __init__(self,rig):
        room(4.)
        inputs()
        src=source_rows()
        self.rows=[]
        self.keys=[]
        self.parts=[]
        self.rig=rig
        self.n=0
        world=np.memmap(LOG/'cinematic-day/dgeo/world.f32','<f4','r').reshape(-1,3,3)
        def add(tris,key,owner,material,source=None):
            self.rows.append(dict(begin=self.n,count=len(tris),owner=owner,mat=material,source=source))
            self.n+=len(tris)
            self.keys.append(key)
            self.parts.append(tris)
        for r in src:
            if not r['opaque']:continue
            f=r['first']
            add(world[f:f+r['count']],bytes.fromhex(r['key']),r['ownerName'],r['material'],r['source'])
        self.static=self.n
        for row in rig:
            pos=row['position']
            for material,vertices in row['geometry'].items():
                local=np.subtract(vertices,pos).astype('f')
                add(local+np.array(pos,dtype='f'),key_part(digest(flat(local)),TR(pos)),row['index'],material)
        self.key=digest(b''.join(sorted(self.keys)))
        self.xyz=np.concatenate(self.parts)
        self.parts.clear()
        self.first=np.array([r['begin'] for r in self.rows])
        self.lo=self.xyz.min((0,1)).astype(float)
        self.hi=self.xyz.max((0,1)).astype(float)
        print('Geometry',self.static,self.n,len(self.rows),self.key,self.lo,self.hi,flush=True)

    def draws(self,face):
        return np.searchsorted(self.first,face,side='right')-1

    def audit(self,out,depth=None):
        """Sample the direct signal visible through architecture at six review poses."""
        if depth:
            from support import visibility
            info=read(depth/'depth.json')
            pin(depth/'Night.gerv',info['sha256'])
            check(info['key']==self.key,'Visibility key')
            n=info['images']
            buf=np.memmap(depth/'Night.gerv','<u2','r',offset=88,shape=(15+len(self.rig),n,n))
            points=np.fromfile(depth/'Night.gerv','<f4',offset=88+buf.nbytes).reshape(-1,4)
            check(np.array_equal(points,np.array([[*r['position'],r['light']['range']] for r in self.rig],dtype='f'))
                  and len(np.unique(points,axis=0))==len(points),'Stationary owner keys')
        with World(self.xyz[:self.static]) as w:
            records={}
            for name,cam in cameras().items():
                if name in ('Gate','PhysCamera003'):continue
                m=np.array(cam['matrix'])
                origin=m[:3,3]
                y,x=np.mgrid[0:108,0:192].astype(float)
                f=math.tan(math.radians(cam['vfov'])*.5)
                shift=cam['projection'][1][2]
                direction=unit(np.stack(((x+.5-96)*(f/54),((54-y-.5)/54+shift)*f,-np.ones_like(x)),axis=2)@m[:3,:3].T)
                face,hit_t,_=w.cast(origin,direction)
                ok=face>=0
                pos=origin+direction[ok]*hit_t[ok,None]
                tri=self.xyz[face[ok]]
                normals=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))
                normals*=np.where((normals*direction[ok]).sum(-1,keepdims=True)>0,-1.,1.)
                ids=self.draws(face[ok])
                owners=np.array([r['owner'] for r in self.rows if r['source']])[ids]
                direct=np.zeros(len(pos))
                obscured=direct.copy()
                leakage=direct.copy()
                losses=direct.copy()
                peaks=[]
                for r in self.rig:
                    q=r['light']
                    delta=r['position']-pos
                    d=np.linalg.norm(delta,axis=1)
                    cosine=np.sum(unit(delta)*normals,axis=1)
                    mask=(d<q['range'])&(cosine>0)
                    if not mask.any():continue
                    t=d[mask]
                    curve=np.clip((1-t/q['range'])/(1-q['attenuation']['fadeStartFraction']),0,1)**2
                    energy=q['intensity']*80*curve/t*cosine[mask]
                    # Test at the receiver end in world metres, independent of visibility buffers.
                    f,_,_=w.cast(r['position'],unit(-delta[mask]),t-.0003)
                    direct[mask]+=energy
                    blocked=(f>=0)*energy
                    obscured[mask]+=blocked
                    if depth:
                        ratio=visibility(buf[15+r['index']],unit(delta[mask]),t,q['range'],cosine[mask])
                        leakage[mask]+=blocked*ratio
                        losses[mask]+=(energy-blocked)*(1-ratio)
                    index=int(blocked.argmax())
                    peaks.append(dict(light=r['index'],peak=float(blocked[index]),owner=owners[mask][index],
                                      surface=pos[mask][index],pixel=np.argwhere(ok)[mask][index][::-1]*10+5))
                record=dict(total=float(direct.sum()),blocked=float(obscured.sum()),fraction=obscured.sum()/direct.sum(),
                            over01=int((obscured>.1).sum()),hits=len(pos),peaks=sorted(peaks,key=lambda p:-p['peak'])[:4])
                records[name]=record
                if depth:
                    record.update(residual=float(leakage.sum()/direct.sum()),lost=float(losses.sum()/direct.sum()),
                        over01After=int((leakage>.1).sum()),peakLeak=float(leakage.max()),peakLoss=float(losses.max()))
                    print('PCF',round(record['residual'],5),round(record['lost'],5),record['over01After'])
                print(name,round(record['fraction'],4),record['over01'],[(r['light'],r['owner'],round(r['peak'],2)) for r in record['peaks']])
            put(out/'visibility.json',records)

if __name__=='__main__':
    rig=read(WORK/sys.argv[2]/'fixtures.json')['configs']['C']
    Geometry(rig).audit(fresh(sys.argv[1]),WORK/sys.argv[3] if len(sys.argv)>3 else None)
