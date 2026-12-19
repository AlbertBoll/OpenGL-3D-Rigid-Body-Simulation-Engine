"""Measure vertical support at several original fixtures. There is no geometry editing here."""
from anchors import *
def assess(tag):
    out=scratch(tag)
    results={}
    wanted={'Vespa','Paris_StreetPivot','Paris_Chair_01','MenuSign_01','Paris_Table_Terrace'}
    origin=np.array([-7.5,1,0])
    firsts=np.array([r['first'] for r in mesh['rows']])
    group=np.array([names[r['mat']] for r in mesh['rows']])
    for j,r in enumerate(mesh['rows']):
        if group[j] not in wanted:continue
        xyz=tri[r['first']:r['first']+r['count'],:,:3].reshape(-1,3)
        if np.linalg.norm(xyz.mean(0)-origin)>6:continue
        low=xyz[:,1].min()
        q=xyz[xyz[:,1]<low+(.2 if group[j]=='Vespa' else .005)]
        samples=[]
        for x in q[np.argsort(q[:,1])]:
            if all(np.linalg.norm(x-v)>.24 for v in samples):samples.append(x)
        results[r['owner']]=dict(name=group[j],foot=samples)
    feet=np.concatenate([v['foot'] for v in results.values()])
    idx,t=near_candidates(feet)
    for e,r in results.items():
        group=np.array([m['owner']!=e for m in mesh['rows']])
        ids=group[np.searchsorted(firsts,idx,side='right')-1]
        hits=[]
        for v in r['foot']:
            keep=ids & (t[:,:,(0,2)].min(1)<=v[[0,2]]).all(1) & (t[:,:,(0,2)].max(1)>=v[[0,2]]).all(1)
            rows=intersections((idx[keep],t[keep]),v,np.array([0,-1,0]))
            if rows:
                h=rows[0];hits.append(h)
            else:hits.append(None)
        r['supports']=hits
        print(r['name'],e,[(q['m'][:12],round(1000*q['t'],2)) if q else 'none' for q in hits],flush=True)
    write(out/'supports.json',results)
if __name__=='__main__':assess(sys.argv[1])
