"""Read plane/triangle/segment output and report selection costs."""
from common import *
def data(geo):
    blob=(L/(geo+'Domains')/'patches.bin').read_bytes()
    records=[];i=0
    unpack=struct.Struct('<4I15d').unpack_from
    idx=struct.Struct('<I').unpack_from
    while i<len(blob):
        rec=unpack(blob,i)
        records.append((i,idx(blob,i+136)[0],*rec))
        i+=136+8*rec[0]+32*rec[1]
    assert i==len(blob)
    return blob,np.asarray(records)
def unpack(blob,r):
    off,_,n,k=map(int,r[:4])
    faces=np.frombuffer(blob,'<u4',2*n,off+136).reshape(n,2)
    cuts=np.frombuffer(blob,'<f8',4*k,off+136+8*n).reshape(k,2,2)
    return faces,cuts
def geometry(q):
    n=q[:,2];cuts=q[:,3];a=q[:,6];size=q[:,-2:];normal=q[:,10:13]
    fill=a/np.prod(size,1)
    return n,cuts,a,size,normal,fill
def survey(k):
    blob,q=data(k)
    n,cuts,a,size,normal,fill=geometry(q)
    p=np.prod(np.ceil(size*6)+1,1)
    simple=(n>=2)&(fill>=.32)&(a>=.012)
    print(k,'n',len(q))
    for name,t in [('all',a>0),('linked',n>=2),('panels',simple),('simple cut',simple&(cuts>0)),('big',simple&(a>40)),('small',simple&(a<.1)),('long',simple&(size.min(1)<.1)),('tight',simple&(fill>.94)),('major',simple&(np.abs(normal).max(1)>.9999)),('clusters',simple&(n>=5))]:
        print(name,t.sum(),'area',round(a[t].sum()),'taps',int(p[t].sum()),'cut',int(cuts[t].sum()),'tri',int(n[t].sum()))
if __name__=='__main__':
    for k in sys.argv[1:]:survey(k)
