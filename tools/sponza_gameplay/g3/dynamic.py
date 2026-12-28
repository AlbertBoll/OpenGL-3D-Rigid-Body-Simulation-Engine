"""Readbacks of immediate, unsaved Editor edits. Separate the two shadow contributions."""
from measure import linear,W,read,sha,put,Y,csv,np,sys,Path
from placement import world_data,World
from apertures import records

C=np.array([1.93,1.81,.06])
A=np.array([.58,.22,1.57])
B=np.array([.97,.22,1.79])
SPOT=np.array([.03,2.,1.47])
EXTENT=np.array([.135,.22,.135])

def segment(p,origin,center):
    d=p-origin
    inv=1/np.where(d!=0,d,1.e-20)
    a=(center-origin-EXTENT)*inv
    b=(center-origin+EXTENT)*inv
    return np.maximum(0,np.minimum(a,b).max(1))<np.minimum(1,np.maximum(a,b).min(1))

def plane(out):
    # Every other pixel center. Require an actual first hit in the frozen
    # opaque floor, then reject camera occlusion by either live box.
    v=np.fromfile(out/'10.vp',sep=' ').reshape(4,4)
    y,x=np.mgrid[0:1080:2,0:1920:2].reshape(2,-1)
    ij=np.stack([(x+.5)/960-1,1-(y+.5)/540,np.ones(len(x))],1)
    a=ij@np.linalg.inv(v[[0,1,3]][:,[0,2,3]]).T
    p=a[:,[0,2,1]]/a[:,2:]
    p[:,1]=0.
    tris,rows=world_data()
    with World(tris) as world:
        face,d,_=world.cast(C,p-C,mx=1.05)
    mat=np.array([r['material'] for r in rows])[np.searchsorted(np.cumsum([r['count'] for r in rows]),face,side='right')]
    good=(face>=0)&(mat=='floor_01')&(abs(d-1)<.0001)
    good&=~segment(p,C,A)&~segment(p,C,B)
    return p[good],(y[good],x[good])

def check(name):
    out=W/name
    assert read(out/'exit.json')['code']==0
    assert read(out/'exit.json')['freeMiB']>1260
    rows={int(r['shot']):r for r in csv.DictReader((out/'received.csv').open()) if 10<=int(r['shot'])<36}
    assert len(rows)==26
    for i,r in rows.items():
        assert r['width']=='1920' and r['height']=='1080' and r['msaa']=='4' and r['af']=='16'
        assert r['resolution']=='4096' and r['error']==r['refused']=='0'
        stale=i in (30,32,34)
        assert all(int(r[k])==int(not stale) for k in ('local','map','surface','grid'))
        assert int(r['draws'])==(0 if stale else 436)
        assert int(r['stationary'])=={32:16,34:0}.get(i,17)
        assert int(r['depth'])==(i!=34)
        activeBox=i in (12,14,15,17,18,19,20,21,22,23,24,25,27,28)
        assert int(r['pairs'])==3*int(activeBox) and int(r['boxes'])==int(activeBox)
        assert int(r['lights'])==17+int(19<=i<=22 or 24<=i<=28)
        assert int(r['suns'])==1 and int(r['points'])==0
        if 24<=i<=28:
            assert int(r['spots'])==int(r['spotDirty'])==int(r['spotLayers'])==1
            assert int(r['spotSize'])==1024 and int(r['spotCasters'])>0
            assert int(r['pool'])-int(rows[10]['pool'])==8388608
    pairs=[[10,29,31,33,35],[11,13],[12,14,18,23],[15,17],[25,27]]
    hashes={i:sha(out/f'{i}.half') for i in rows}
    assert len({sha(out/f'{i}.vp') for i in rows})==1
    for group in pairs:assert len({hashes[i] for i in group})==1,group
    assert len(set(hashes.values()))==len(rows)-sum(len(g)-1 for g in pairs)
    def difference(i,j):
        d=linear(out,i)-linear(out,j)
        assert np.isfinite(d).all()
        return d
    color={i:difference(i,18).mean((0,1),dtype=float) for i in (19,20,21,22)}
    factor=color[21][2]/color[20][2]
    assert color[19][0]>20*color[19][2] and color[20][2]>20*color[20][0] and abs(factor-2.)<.001
    positions={}
    for i,j,c in [(21,18,2),(22,18,2),(24,18,1),(25,17,1),(27,17,1),(28,17,1)]:
        img=np.maximum(difference(i,j)[...,c],0)
        positions[i]=[img.sum(axis=0)@np.arange(1920)/img.sum(),img.sum(axis=1)@np.arange(1080)/img.sum()]
    assert abs(positions[21][0]-positions[22][0])>5 and abs(positions[27][0]-positions[28][0])>5
    p,coords=plane(out)
    fixed=records()[0][26]
    origin=np.array(fixed['position'])
    result={}
    for label,light,box,delta,c,maximum in [
        ('stationaryA',origin,A,difference(11,12),0,fixed['light']['range']),
        ('stationaryB',origin,B,difference(16,17),0,fixed['light']['range']),
        ('spotB',SPOT,B,difference(26,27)-difference(16,17),1,4)]:
        # Ignore subpixel edges and unoccluded samples in the other pose.
        a=segment(p,light,box)
        b=segment(p,light,B if box is A else A)
        limit=np.linalg.norm(p-light,axis=-1)<.95*maximum
        if label=='spotB':limit&=(light-p)[:,1]>np.cos(.74)*np.linalg.norm(p-light,axis=1)
        inside=a&~b&limit
        outside=~a&limit
        loss=delta[coords][:,c]
        result[label]=dict(blocked=int(inside.sum()),other=int(outside.sum()),
                     mean=loss[inside].mean(),outsideAbs=abs(loss[outside]).mean(),
                     positive=int((loss[inside]>.001).sum()),negative=int((loss[inside]<-.001).sum()))
        print(label,result[label])
        assert inside.sum()>400 and result[label]['positive']>200
        assert loss[inside].mean()>2*abs(loss[outside]).mean()
    data=dict(source=sha(Path(__file__)),series=sha(out/'received.csv'),start=sha(out/'start.json'),
              hashes=hashes,identical=pairs,means=color,ratio=factor,positiveCentroid=positions,
              surveyed=len(p),shadows=result,events=rows)
    put(out/'live.json',data)
    print('lights',color,'double',factor,'centroids',positions)
if __name__=='__main__':check(sys.argv[1])
