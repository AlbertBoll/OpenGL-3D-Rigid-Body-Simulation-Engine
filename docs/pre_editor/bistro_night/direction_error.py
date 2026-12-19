from geometry import *
def estimate(label):
    q=np.fromfile(lab/label/'comparison.bin','<f4').reshape(-1,16)
    ids=q[:,15].view('u4')
    mat=np.zeros(mesh['count'],'i')
    for r in mesh['rows']:mat[r['first']:r['first']+r['count']]=r['mat']
    m=mat[ids]
    y=q[:,0]
    count=q[:,14].view('u4')
    def metrics(mask):
        a=q[mask]
        t=a[:,0].astype('d')
        ls=count[mask].sum(dtype='d')
        d=a[:,1:4]-t[:,None]
        v=t.sum()
        return dict(n=len(t),sum=v,links=ls,apertures=a[:,8:14].sum(0,dtype='d'),
                    relative=np.abs(d).sum(0)/v,bias=d.sum(0)/v,max=np.abs(d).max(0),
                    amount=a[:,4].sum()/v)
    def report(name,mask):
        s=metrics(mask)
        print(name,len(q[mask]),round(s['links']/s['n'],2),s['relative'].round(5),s['bias'].round(5))
        return s
    results={'all':report('all',y>0),'dim':report('dim',(y>0)&(y<.002)),'typical':report('typical',(y>=.002)&(y<=.01)),'bright':report('bright',y>.01)}
    for i,name in enumerate(names):
        keep=(m==i)&(y>0)
        if int(keep.sum())<50:continue
        w=metrics(keep)
        results[name]=w
        if w['relative'][0]>.03 or 'Pavement' in name or 'Wet' in name:report(name,keep)
    print('classes',results['all']['apertures'])
    write(lab/label/'angular.json',results)
if __name__=='__main__':estimate(sys.argv[1])
