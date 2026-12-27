"""Identical Sponza Night registration for both Editor providers and Cycles."""
from common import GATES, PROJECT, NIGHT, OUT, RUNTIME, SRC, read, require, sha, write

STILLS = {
    0:'Entry', 101:'Courtyard', 102:'Upper gallery', 105:'Low arcade', 106:'Roof and floor',
    6:'West window', 8:'Second window', 26:'Angled grille', 24:'Standing lantern', 12:'Floor and foot',
}
REFERENCES = [0,101,105]
LABELS = {0:'entry',6:'west',8:'second',26:'oblique',24:'lantern',12:'floor',101:'courtyard',
          102:'gallery',105:'arcade',106:'atrium'}


def cameras():
    doc=read(PROJECT/NIGHT)
    require(sha(PROJECT/NIGHT)==read(SRC/'domain/inventory.json')['inputs'][NIGHT],'Night changed')
    source=RUNTIME/'gate.json'
    require(sha(RUNTIME/'delivery.json')==GATES['p3'] and
            sha(source)==read(RUNTIME/'delivery.json')['proof']['gate.json'],'Motion control')
    route=read(source)['schedule']
    controls={i:p for _,_,mode,i,p in route if mode==0 and i>=0}
    out={}
    for i,name in STILLS.items():
        if i not in (0,101,102,105,106):
            pose=controls[i]
            camera=None
        else:
            camera=f'PhysCamera{(i-100 if i else 3):03d}'
            obj=next(e for e in doc['entities'] if e['name']==camera)
            c=obj['camera']
            require(not obj['parent'] and c['nearPlane']==.1 and c['farPlane']==1000 and
                    c.get('exposureEV',0)==0 and c.get('toneMapping','PbrNeutral')=='PbrNeutral','Camera')
            pose=obj['transform']['position']+obj['transform']['rotationXYZW']+[c['verticalFovDegrees']]
            if not i:
                require(pose==controls[0],'Entry pose drift')
        out[str(i)]=dict(label=name,key=LABELS[i],pose=pose,camera=camera,ev=0,near=.1,far=1000)
    return out


def schedule(key):
    poses=cameras()
    rows=[]
    def timed(name,i,n,warm=8,mode=0):
        pose=poses[str(i)]['pose']
        rows.extend([['warm',1,mode,-1,pose]]*warm+[[name,1,mode,-1,pose]]*n)
    def shot(i,offset=0,mode=0):
        rows.append(['grab',1,mode,i+offset,poses[str(i)]['pose']])
    if key=='retire':
        timed('retired',0,12,12)
        shot(0)
        timed('drain',0,6,0)
        return rows
    timed('entry',0,80,16)
    route=read(RUNTIME/'gate.json')['schedule']
    first=next(i for i,v in enumerate(route) if v[0]=='motion')
    path=route[first-5:first+45]
    require([row[0] for row in path]==['warm']*5+['motion']*28+['extension']*17,'Route size')
    rows.extend(path)
    for i in STILLS:
        if i in (0,101,102,105,106):
            if i!=0:
                timed(LABELS[i],i,24)
            else:
                timed('warm',i,4,0)
        else:
            timed(LABELS[i],i,48)
        shot(i)
    # Reuse the actual P3 glides, with three lead-in frames for each.
    for i in (6,8,26,24,12):
        name='drift'+str(i)
        first=next(j for j,v in enumerate(route) if v[0]==name)
        glide=route[first-3:first+24]
        require([v[0] for v in glide]==['warm']*3+[name]*24,'Glide')
        rows.extend(glide)
        if i in (6,24):
            for n in (12,13,14):
                rows.append(['grab',1,0,500+10*i+n,glide[n][4]])
    timed('return',0,24,9)
    shot(0,20)
    if key=='q6':
        # 90 and 92 are the retained observer's explicit forward and hybrid
        # switches. No attribution, fill, edit, profile or capacity overrides.
        timed('exact',0,8,4,90)
        for i in STILLS:
            if i:
                timed('warm',i,2,0,90)
            shot(i,1000,90)
        for i in (6,24):
            sel=next(j for j,v in enumerate(route) if v[0]=='drift'+str(i))
            for n in (12,13,14):
                rows.append(['grab',1,90,1500+10*i+n,route[sel-3+n][4]])
        timed('readmit',0,24,14,92)
        shot(0,2000,92)
    timed('drain',0,6,0)
    ids=[v[3] for v in rows if v[3]>=0]
    require(len(ids)==len(set(ids)) and all(i<2 or i>=6 for i in ids),'Capture identity')
    return rows


if __name__=='__main__':
    data=dict(cameras=cameras(),cycles=REFERENCES,scene=sha(PROJECT/NIGHT),
              route=sha(RUNTIME/'gate.json'),schedule={k:schedule(k) for k in ('original','q6','retire')})
    out=OUT/'views.json'
    if not out.exists():
        write(out,data)
    require(read(out)==data,'Registration drift')
    print(sha(out),[(k,len(v)) for k,v in data['schedule'].items()])
