"""Metre-scale fixture geometry shared by the first-hit study, Cycles and Editor."""
import math
from collections import defaultdict
from functools import lru_cache
from gameplay import *

# Surface base colour, metalness and perceptual roughness in scene-linear units.
FINISH={
    'Patinated bronze':([.125,.061,.034],.84,.37),
    'Gilt edge':([.52,.253,.074],.92,.272),
    'Milk glass':([.32,.184,.088],0.,.405)
}
BRONZE,GOLD,GLASS=FINISH
HANGING,FLOOR=7,26

@lru_cache(None)
def extracted():
    return (read(SOURCE/'night.json'),np.memmap(SOURCE/'indices.bin','<u4','r').reshape(-1,3),
            np.memmap(SOURCE/'vertices.bin','<f4','r').reshape(-1,12))

def portion(d):
    scene,index,vertices=extracted()
    q=scene['primitives'][d['primitive']]
    i=index[q['index']:q['index']+q['faces']]+q['vertex']
    m=np.asarray(d['matrix'])
    return np.asarray(vertices[i,:3]@m[:,:3].T+m[:,3],dtype='f')

def control(i):
    p=owners()[i]
    name=p['pane']
    if i<21: names=[name[:-4],name,name[:-4]+'.002','Frame | '+name]
    elif i<23: names=[name.split(' | ')[0]+' | '+s for s in ('metal_door','lamp_glass_01','light_bulb')]+['Frame | '+name]
    else: names=[name.replace('opal','bronze'),name]
    rows=[d for d in extracted()[0]['draws'] if d['name'] in names]
    check({d['name'] for d in rows}==set(names),name)
    bodies=[portion(d) for d in rows if d['name']!=name]
    emit=[portion(d) for d in rows if d['name']==name]
    check(len(emit)==1 and len(emit[0])==p['ranges'][0][1],'Control source')
    return names,{BRONZE:np.concatenate(bodies)-p['center'],GLASS:emit[0]-p['center']}

class Shape:
    def __init__(self):
        self.faces=defaultdict(list)

    def shell(self,material,rings,closed=True):
        r=np.asarray(rings)
        a,b=r[:-1],r[1:]
        c,d=np.roll(b,-1,axis=1),np.roll(a,-1,axis=1)
        self.faces[material].extend([np.stack(tri,axis=2).reshape(-1,3,3) for tri in [(a,d,c),(a,c,b)]])
        if closed:
            for ring in (r[0,::-1],r[-1]):
                self.faces[material].append(np.array([[ring[0],ring[j],ring[j+1]] for j in range(1,len(ring)-1)]))

    def lathe(self,mat,profile,n=8):
        self.shell(mat,[[[r*math.cos(a),y,-r*math.sin(a)] for a in np.arange(n)*math.tau/n] for y,r in profile])

    def bar(self,mat,p,q,r,n=6):
        axis=unit(np.subtract(q,p))
        u=unit(np.cross(axis,[1,0,0] if abs(axis[0])<.75 else [0,0,1]))
        v=np.cross(axis,u)
        ring=[r*(u*math.cos(a)+v*math.sin(a)) for a in np.arange(n)*math.tau/n]
        self.shell(mat,[np.add(b,ring) for b in (p,q)])

    def loop(self,mat,cy,r,t):
        # Vertical carry hoop with real clearance above the finial.
        self.shell(mat,[[[(r+t*math.cos(b))*math.cos(a),cy+(r+t*math.cos(b))*math.sin(a),
                            -t*math.sin(b)] for b in np.arange(6)*math.tau/6]
                          for a in np.linspace(0,math.tau,17)],False)

    def finish(self):
        return {key:np.concatenate(faces).astype('<f4') for key,faces in self.faces.items()}

def dimensions(i):
    p=owners()[i]
    if i>=23:
        scale=setup()['votives'][i-23][2]
        return scale,0.
    scale=1.28 if i==0 else 1.
    _,parts=control(i)
    return scale,float(parts[BRONZE][...,1].max()/scale)

def adapted(i):
    rec=next(r for r in read(WORK/'inventory/bistro.json')['regions'] if r['mat']==3)
    tris=np.memmap(BISTRO/'mesh/triangles.bin','<f4','r').reshape(-1,3,8)
    masks=np.memmap(BISTRO/'inputs/objects.bin','<i4','r')[3+len(tris):3+2*len(tris)]
    v=tris[masks==rec['index'],:,:3]-rec['center']
    scale,reach=dimensions(i)
    radius=.11 if i>=23 else .125
    v*=radius/(np.ptp(v[:,:,0])*.5)
    x=Shape()
    x.faces[GLASS].append(v)
    y=v[:,:,1].max()
    x.lathe(BRONZE,[(y-.014,.046),(y+.013,.046),(y+.04,.02)])
    if reach:x.lathe(BRONZE,[(y+.036,.009),(reach,.009)])
    else:x.lathe(BRONZE,[(-.2065,.115),(-.186,.115),(-.168,.072),(-.095,.055)])
    return {k:v*scale for k,v in x.finish().items()}

def lantern(i):
    floor=i>=23
    scale,reach=dimensions(i)
    x=Shape()
    r=.098 if floor else .132
    h=.1315 if floor else .118
    # One connected convex shell behind the metalwork. No nested bulb.
    x.lathe(GLASS,[(-h,r*.88),(-h+.018,r),(h-.018,r),(h,r*.9)])
    for a in np.arange(8)*math.tau/8:
        p=(r+.001)*np.array([math.cos(a),0,-math.sin(a)])
        x.bar(BRONZE,p-[0,h,0],p+[0,h,0],.0042 if floor else .0048,4)
    # Recessed bronze roof, raised brass beads and a tapered copper finial.
    x.lathe(BRONZE,[(h-.007,r+.009),(h+.006,r+.015),(h+.015,r+.014),
                    (h+.064,r*.42),(h+.07,r*.35),(h+.074,.019),(h+.093,.016)])
    x.lathe(GOLD,[(h+.003,r+.017),(h+.01,r+.017),(h+.014,r+.015)])
    x.lathe(GOLD,[(h+.065,.037),(h+.072,.035),(h+.075,.022)])
    x.lathe(GOLD,[(-h-.006,r+.011),(-h+.002,r+.011),(-h+.008,r+.006)])
    if floor:
        x.lathe(BRONZE,[(-.2065,.125),(-.197,.13),(-.186,.126),(-.175,.094),
                         (-.154,.089),(-.144,.11),(-h,.107)])
        x.lathe(GOLD,[(-.2,.131),(-.196,.132),(-.192,.13)])
        x.loop(GOLD,h+.131,.042,.0045)
    else:
        x.lathe(BRONZE,[(-h-.053,.021),(-h-.042,.031),(-h-.021,.112),(-h-.012,r+.009),(-h,r+.009)])
        x.lathe(GOLD,[(-h-.069,.008),(-h-.055,.02),(-h-.046,.021)])
        x.loop(GOLD,h+.125,.037,.005)
        x.lathe(BRONZE,[(h+.155,.0085),(reach-.036,.0085),(reach-.02,.04),(reach,.061)])
    return {k:v*scale for k,v in x.finish().items()}

def local(i,mode):
    if mode=='A': return control(i)[1]
    if mode=='B': return adapted(i)
    check(mode=='C','Configuration')
    return lantern(i)

def rotation(i):
    if i>=23: a=setup()['votives'][i-23][3]
    elif i<21: a=math.pi/8
    else:a=0
    s,c=math.sin(a),math.cos(a)
    return np.array([[c,0,s],[0,1,0],[-s,0,c]])

def placed(i,mode):
    r=rotation(i) if mode=='C' else np.eye(3)
    return {k:np.asarray(v@r.T+owners()[i]['center'],dtype='f') for k,v in local(i,mode).items()}
