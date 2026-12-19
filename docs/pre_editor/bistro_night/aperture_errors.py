from geometry import *
def report(tag):
    folder=lab/tag
    a=np.fromfile(folder/'errors.bin','<f').reshape(-1,38)
    ids=a[:,-1].view('<u4')
    mat=np.zeros(mesh['count'],'i')
    for r in mesh['rows']:mat[r['first']:r['first']+r['count']]=r['mat']
    emissive=np.array([any(x['emissive']) for x in materials])[mat[ids]]
    def measure(mask):
        q=a[mask].astype('d')
        ref=q[:,16:17]
        return dict(n=len(q),Y=ref.sum(),relative=abs(q[:,17:35]-ref).sum(0)/ref.sum(),
                    bias=(q[:,17:35]-ref).sum(0)/ref.sum(),quantization=q[:,35].sum()/ref.sum())
    result=dict(threshold=[0,.0005,.001,.002,.004,.008,.016,.032],tested=len(a),peak=a[:,36].max(),
                projectedBytes=a[:,:8].sum(0,dtype='d')*256*4,energy=a[:,8:16].sum(0,dtype='d'))
    print('sample',len(a),'max offset',result['peak'],'extra MiB',np.round(result['projectedBytes']/2**20,1))
    groups={'all':~emissive,'normal':(~emissive)&(a[:,16]<.01),'bright':(~emissive)&(a[:,16]>=.01)}
    for id,name in enumerate(names):
        m=(mat[ids]==id)&~emissive
        if m.sum()>100 and a[m,16].sum()>0:groups[name]=m
    rows=result['rows']={name:measure(m) for name,m in groups.items()}
    for key in ['all','normal','bright','Streetlight_Metal','Wet Cobblestone','MASTER_Wood_Painted_Green']:
        if key in rows:
            r=rows[key]
            print(key,r['n'],round(r['quantization'],5),np.round(r['relative'],5))
    write(folder/'observations.json',result)
if __name__=='__main__':report(sys.argv[1])
