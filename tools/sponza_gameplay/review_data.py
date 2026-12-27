"""Read-only checks and small tables for the G1 handoff. No renderer runs."""
import csv,re
from PIL import Image
from install import *
from timing import stats
from preserve import BACKUP,PRODUCTION

S=WORK/'finalEditor'
PAIR=WORK/'paired'
REFERENCE=WORK/'reference'
VIEWS={'Moon Court':'court','Silk Arcade':'silk','Lion relief':'lion','Floor lanterns':'floor',
       'Hanging lanterns':'hanging','Grazing paving':'grazing'}

def checksums():
    base=read(WORK/'baseline.json')
    manifest=read(WORK/'package3/manifest.json')
    install('package3','installed')
    current={x.relative_to(SHOW).as_posix() for x in SHOW.rglob('*') if x.is_file()}
    check(current==set(base['existing'])|set(manifest['files']),'Project path drift')
    for path,h in base['paths'].items():
        p=Path(path)
        if p.is_relative_to(RELEASE):p=BACKUP/p.relative_to(ROOT)
        pin(p,h)
    for p,h in read(BACKUP/'entry.json').items():pin(BACKUP/p,h)
    for name in ('input','products'):
        doc=read(WORK/('build3/'+name+'.json'))
        for k,h in doc.get('sources',doc).items():pin(ROOT/k,h)
    for key,h in read(WORK/'inventory/bistro.json')['files'].items():pin(SHOW/key[10:],h)
    pin(WORK/'package3/manifest.json',read(WORK/'package3/installed.json')['identity'])
    pin(EDITOR,read(S/'plan.json')['exe'])
    for p in [S/'after/GEngine.log',S/'gpu-memory.csv',S/'passes-1.csv.clock.csv',S/'passes-1.csv']:
        check(p.stat().st_size>0,p)
    inputs()
    return dict(preExisting=len(base['existing']),new=len(manifest['files']),protected=len(base['paths']),
      shared=len(manifest['shared']),release=len(read(WORK/'build3/products.json')),entry=len(read(BACKUP/'entry.json')),
      scene=sha(SHOW/SCENE),editor=sha(EDITOR),shader=sha(RELEASE/'assets/Shaders/pbr_cascade_shadow.frag'),
      gerv=sha(SHOW/DEPTH),preview=sha(SHOW/PROBES),free=shutil.disk_usage(ROOT).free)

def contacts(rig):
    geo=Geometry(rig)
    p=np.array([r['position'] for r in rig])
    d=np.sign(22.5-np.arange(len(rig)))[:,None]*[0,1,0]
    results=[]
    with World(geo.xyz[:geo.static]) as w:
        face,t,_=w.cast(p,d,100.)
        for i,r in enumerate(rig):
            check(r['position']==owners()[i]['center'] and face[i]>=0,'Contact position')
            def reach(xyz):
                return ((np.concatenate(list(xyz.values()))-p[i])*d[i]).sum(-1).max()
            source=reach(placed(i,'A'))
            frame=reach(r['geometry'])
            check(abs(frame-source)<.000002 and abs(frame-t[i])<.020,'Mounting')
            results.append(dict(number=i+1,was=r['original'],mount=geo.rows[geo.draws(face[i])]['mat'],
              role=r['role'],anchor=r['position'],controlReach=source,newReach=frame,firstHit=t[i],
              overlapMM=(frame-t[i])*1000,light=r['light'],radiance=r['emission'],
              oldTriangles=sum(len(t) for t in control(i)[1].values()),
              newTriangles=sum(len(t) for t in r['geometry'].values())))
    return results

def frame_observations():
    log=(S/'after/GEngine.log').read_text(errors='replace')
    check(not re.search(r'\[(?:warning|error|critical)\]',log,re.I),'Review the scene log')
    matches=re.findall(r'Point depth geometry=(\d+) uniform=(\d+) view=(\d+) matched=(\d+) stored=(\d+)',log)
    check(matches and all(a==b=='1' and x==y and z=='29' for a,b,x,y,z in matches),'Depth owners')
    check('415 static draws (195234416 GPU bytes)' in log and 'High Fidelity verified 445268900 GPU bytes' in log,'Day')
    check(log.count('Project viewport 1920x1080 4x MSAA, 16x AF, swap interval 0, FPS limit 0')==4,'Native')
    events={p.stem:v['events'] for p in S.glob('*.json') if isinstance(v:=read(p),dict) and 'events' in v}
    def start(n):return events[n][0]['start']
    data=[]
    for row in csv.reader((S/'gpu.csv').open()):
        data.append([int(row[0]),int(row[2]),int(row[3]),float(row[5])])
    g=np.array(data)
    h=np.loadtxt(S/'host.csv',delimiter=',',skiprows=1)
    def limits(first,last):
        def clip(rows):return rows[(rows[:,0]>=first)&(rows[:,0]<last)]
        host=clip(h)
        dev=clip(g)
        return dict(samples=len(dev),freeMiB=int(dev[:,2].min()),maxUsedMiB=int(dev[:,1].max()),
             peakRSS=int(host[:,1].max()),physical=int(host[:,2].min()),commitFree=int(host[:,3].min()),
             disk=int(host[:,4].min()),peakC=float(dev[:,3].max()))
    records=list(csv.reader((S/'opening.csv').open()))
    bound=[r for r in records if r[:2]==['memory','scene-presented']]
    check(len(bound)==4 and all(v[-1]=='0' for v in bound),'Refusal')
    summary=read(S/'timings.json')
    check(not any(v for k,v in summary.items() if 'modules' in k),'GPU backend')
    check(summary['memory']['liveAtExit']==summary['memory']['refusals']==0 and summary['cost']['clean'],'Session exit')
    check(all(k['gpuFrames']==k['count'] and not k['gpuMissing'] for k in summary['windows'].values()),'Timing holes')
    f=np.loadtxt(S/'passes-1.csv.clock.csv',delimiter=',',skiprows=1,usecols=(0,1,3))
    check((np.diff(f[:,0])==1).all() and (f[:,2]==1e7).all(),'Frame sequence')
    # Supplementary observations only. All adjacent starts between the
    # end of one UI script and the next script, including the boundaries.
    rates={}
    seq=sorted(events,key=start)
    for n in ['edit','lion','floor','hanging','grazing','authoring','point27']:
        end=start(seq[seq.index(n)+1])
        begin=events[n][-1]['end']
        samples=np.diff(f[(f[:,1]>begin)&(f[:,1]<end),1])*.0001
        rates[n]=dict(count=len(samples),fps=1e3/samples.mean(),ms=stats(samples),over30=int((samples>1000/30).sum()))
    return dict(depthRebinds=len(matches),viewPointCounts=sorted(set(int(m[2]) for m in matches)),
      gameplay=limits(start('open'),start('empty')),day=limits(start('day'),start('close')),
      presented=[dict(live=int(r[2]),peak=int(r[3]),textures=int(r[4])) for r in bound],
      responses=[float(r[-1]) for r in records if r[0]=='response'],
      rates=rates,liveAtExit=summary['memory']['liveAtExit'],refusals=summary['memory']['refusals'])

def display():
    doc=read(SHOW/SCENE)
    rig=read(WORK/'rig/fixtures.json')['configs']['C']
    cameras={e['name']:e for e in doc['entities'] if 'camera' in e}
    q=read(WORK/'comparison/comparison.json')
    src=read(WORK/'pair/fixtures.json')
    check(src['configs']['C']==[rig[7],rig[26]],'Different pair')
    result={}
    def lum(im):
        return im[...,:3]@np.array([.2126,.7152,.0722])
    for title in ('Hanging lanterns','Floor lanterns'):
        reference=read(PAIR/('A '+title+'.json'))
        for cfg in 'ABC':
            k=cfg+' '+title
            rec=read(PAIR/(k+'.json'))
            for f in 'matrix lens shiftY sensor shiftX fit transform look ev dims device texture spp seed depth denoise'.split():
                check(rec[f]==reference[f],(k,f))
            pin(PAIR/(k+'.png'),rec['display'])
            im=np.asarray(Image.open(PAIR/(k+'.png')))
            # Common display-code regions, with no auto-exposure or clipping change.
            if title=='Floor lanterns':
                roi=im[327:378,197:461]
            else:
                roi=im[45:180,407:558]
            result[k]=dict(seconds=rec['seconds'],regionMean=lum(roi).mean(),regionP95=np.percentile(lum(roi),95))
    for name,s in VIEWS.items():
        img=np.asarray(Image.open(S/(s+'.png')))
        check(img.shape[:2]==(1360,2560),'Client size')
        if s not in ['court','silk']:continue
        camera=cameras[name]
        cfg=camera['camera']
        info=read(REFERENCE/(name+'.json'))
        pin(REFERENCE/(name+'.png'),info['display'])
        pin(REFERENCE/(name+'.exr'),info['linear'])
        check(max(abs(np.array(info['matrix'])[:3,3]-camera['transform']['position']))<.00001,'Pose')
        check(np.max(np.abs(Rotation.from_quat(camera['transform']['rotationXYZW']).as_matrix()-
                    np.array(info['matrix'])[:3,:3]))<.00001,'Rotation')
        check(abs(info['shiftY']*16/9.-cfg['shiftY'])<.00001 and abs(info['ev']-cfg['exposureEV'])<.0001,'Shift')
        fov=math.degrees(2*math.atan(.5*info['sensor']*9/16/info['lens']))
        check(abs(cfg['verticalFovDegrees']-fov)<.0001,'Lens')
        check(info['transform']==cfg['toneMapping']=='AgX' and info['spp']==96 and info['texture']=='OFF','Reference')
        ref=np.asarray(Image.open(REFERENCE/(name+'.png')))
        # Match 240 x 135 mean display bins. Integer bins are 8x8 in the
        # 1920x1080 source and proportional samples in the presented viewport.
        def blocks(a):
            h,w=a.shape[:2]
            y=np.arange(h)*135//h
            x=np.arange(w)*240//w
            ids=(240*y[:,None]+x).ravel()
            return (np.bincount(ids,lum(a).ravel())/np.bincount(ids)).reshape(135,240)
        a=blocks(img[91:1315,192:2368])[28:-1,1:-1]
        b=blocks(ref)[28:-1,1:-1]
        result[name]=dict(client=[2560,1360],viewport=[192,91,2176,1224],bins=[240,135],omit=[28,1,1,1],
             editorMean=a.mean(),referenceMean=b.mean(),absoluteMean=abs(a-b).mean(),
             absoluteP95=np.percentile(abs(a-b),95),editorP10=np.percentile(a,10),referenceP10=np.percentile(b,10))
    law=read(WORK/'units/units.json')
    check(len(law)==10 and max(v['error'] for v in law)<.0001,'Point response')
    return result

def budget():
    records={}
    for label,obs in [('depth','finalPCF'),('budgetDepth','budgetCheck')]:
        d=read(WORK/label/'depth.json')
        pin(WORK/label/'Night.gerv',d['sha256'])
        check(d['key']==read(WORK/'package3/manifest.json')['geometry'],'Stale budget input')
        size=d['depthBytes']
        base=195234416
        high=445268900
        v=read(WORK/obs/'visibility.json')
        records[str(d['images'])]=dict(depth=size,legacyTotal=base+size,legacySpare=256*(1<<20)-base-size,
            totalWithSurface=base+size+high,additional=base+high+size-88*(1<<20)-((SHOW/PROBES).stat().st_size-16),
            leakage=max(z['residual'] for z in v.values()),loss=max(z['lost'] for z in v.values()))
    return records

if __name__=='__main__':
    dest=fresh(sys.argv[1])
    put(dest/'contact.json',contacts(read(WORK/'rig/fixtures.json')['configs']['C']))
    for fn in (display,frame_observations,budget,checksums):
        print(fn.__name__,flush=True)
        put(dest/(fn.__name__+'.json'),fn())
