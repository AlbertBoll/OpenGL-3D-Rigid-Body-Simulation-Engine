"""One Editor process per pose. Install a private, verified stream in two phases."""
from capture import *
def confirm(key,tag):
    assert tag.isalnum()
    rec=read(L/tag/'record.json')
    if rec.get('extension')=='regions':
        if rec.get('scaled'):
            from scaled_pack import check
        else:
            from region_pack import check
        proof=read(L/tag/'checked.json')
        assert proof['sha']==rec['sha'] and proof['record']==sha(L/tag/'record.json')
        return check(key,tag)
    if rec.get('extension'):
        from cutout_pack import check
        return check(key,tag)
    if rec.get('layout',1)==2:
        from grid import compare_grid
        proof=read(L/tag/'verified.json')
        assert proof['record']==sha(L/tag/'record.json') and proof['stream']==rec['sha']
        return compare_grid(key,tag)
    p=L/tag/'stream.bin'
    assert p.resolve()==p and p.stat().st_size==rec['bytes'] and sha(p)==rec['sha']
    assert rec['scene']==key and rec['production']==sha(gelm(key)[0]) and rec['tag']==tag
    a=np.memmap(p,'<u4','r')
    assert np.array_equal(a[:16],rec['header']) and len(a)==a[2] and a[6] in [6,14]
    nt,n,nf=map(int,a[[3,7,8]])
    nb=(nt+15)//16
    m=a[16:16+nb*2].reshape(nb,2)
    start=16+2*nb
    assert np.array_equal(m[:,1],np.r_[start,start+np.cumsum([int(x).bit_count() for x in m[:-1,0]])])
    idx=start+int(a[13])
    assert int(m[-1,1])+int(m[-1,0]).bit_count()==idx
    off=a[start:idx]
    assert off.min()>=idx and off.max()<a[9] and ((off-idx)%16==0).all()
    assert a[9]==idx+16*a[14] and a[10]==a[9]+2*n and a[11]==a[10]+a[6]*n and a[12]==a[11]+3*nf
    f=a[a[11]:a[12]].reshape(-1,3)
    assert (f[:,0]>>29).max()<=5 and (f[:,0]&0x1fffffff).max()<n and f[:,1:].max()<n
    assert np.isfinite(a[a[9]:a[10]].view('f')).all()
    for j in range(int(a[10]),int(a[11]),262144):
        assert np.isfinite(a[j:min(j+262144,int(a[11]))].view('e')).all()
    end=int(a[12]);pos=int(a[11])
    for r in a[idx:a[9]].reshape(-1,16):
        assert r[12]==end and pos==r[14] and min(r[9:11])>0 and np.isfinite(r[:9].view('f')).all()
        begin=end+int(r[9])*int(r[10])+1
        seq=a[end:begin]
        assert seq[0]==begin and (seq[1:]>=seq[:-1]).all() and seq[-1]<=len(a)
        end=int(seq[-1])
        refs=a[begin:end]
        assert not len(refs) or (refs.min()>=pos and refs.max()<pos+int(r[15])*3 and ((refs-pos)%3==0).all())
        pos+=int(r[15])*3
    assert end==len(a) and pos==a[12]
    return rec
def command(out,process,line,ok=True):
    path=out/'trial.request'
    txt=out/'trials.txt'
    n=len(txt.read_text().splitlines()) if txt.exists() else 0
    tmp=out/'trial.new'
    with tmp.open('x') as f:f.write(line+'\n')
    assert not path.exists()
    tmp.rename(path)
    waitFor(lambda:not path.exists(),90,process)
    items=txt.read_text().splitlines()
    assert len(items)==n+1
    result=items[-1].split()
    print('trial',items[-1],flush=True)
    assert result[1]==line.split()[0] and result[-7]==('ok' if ok else 'refused')
    return list(map(int,result[-6:-1]))
def compare(shader,view,label,actions,build='engine2',timing=False,pose=None,series=''):
    key=proj(view)[1]
    streams={}
    for item in actions.split(','):
        a=item.split('/')
        if a[0] in ['add','bad','stage','interrupt'] and a[1] not in streams:
            streams[a[1]]=confirm(key,a[1])
    program=L/shader/'trial.frag'
    assert sha(program)==read(L/shader/'provenance.json')['result']
    layout=read(L/shader/'provenance.json').get('layout',1)
    binary=read(L/build/'build.json')
    assert layout in binary.get('layouts',[binary.get('layout',1)])
    assert bool(binary.get('split'))==bool(read(L/shader/'provenance.json').get('split'))
    assert all(x.get('layout',1)==layout for x in streams.values())
    meta=read(L/shader/'provenance.json')
    assert bool(binary.get('cutouts'))==bool(meta.get('cutouts'))
    assert bool(binary.get('regions'))==bool(meta.get('regions'))
    assert bool(binary.get('scaled'))==bool(meta.get('scaled'))
    for x in streams.values():
        assert bool(binary.get('regions'))==(x.get('extension')=='regions')
        assert bool(binary.get('scaled'))==bool(x.get('scaled'))
        if x.get('extension') and x.get('extension')!='regions':
            assert binary.get('cutouts') and x['binding']==meta['binding'] and x['record']==meta['inputs']
    with session(build,program,view,label,timing=timing,pose=pose,series=series) as (out,process):
        write(out/'sequence.json',dict(actions=actions,streams={k:v['sha'] for k,v in streams.items()}))
        mode=0
        def snap(name):
            assert name.isalnum()
            pull(out,process,name)
            capture=read(out/name/'capture.json')
            assert capture['mapped']>0 and capture['modes']==[str(mode)],capture
            if mode:assert len(capture['buffers'])==1 and int(capture['buffers'][0])
        for item in actions.split(','):
            task,*arg=item.split('/')
            if task in ('add','bad','stage','interrupt'):
                name=arg[0]
                rec=streams[name]
                h=rec['sha']
                if task=='bad':h='0'*64
                choice=int(arg[2]) if len(arg)>2 else 1
                if task=='interrupt':assert binary.get('split')
                op='interrupt' if task=='interrupt' else 'load'
                good=task not in ('bad','interrupt')
                state=command(out,process,f"{op} {choice} {name} {rec['bytes']} {h}",good)
                if good:
                    mode=state[0]
                    assert mode==choice and state[1]==1
                    snap(arg[1])
                    if task=='add':assert command(out,process,'accept 0')[1]==0
            elif task in ('recover','release','accept'):
                state=command(out,process,task+' 0')
                assert not state[1]
                mode=state[0]
                if arg:snap(arg[0])
            elif task=='pressure':
                command(out,process,'test 0 none 8589934592 refused')
            elif task=='settle':
                # Observe current pressure after opening. No residency changes
                # and no relaxation of the actual upload or overlap checks.
                assert mode==0 and arg[0] in streams
                amount=streams[arg[0]]['peak']
                good=0
                start=time.monotonic()
                while True:
                    free=command(out,process,'use 0')[-1]
                    good=good+1 if free>=(1<<30)+amount else 0
                    if good>=2 or time.monotonic()-start>20:break
                    time.sleep(.7 if good else 1.5)
            elif task=='period':
                t=time.time()
                time.sleep(float(arg[0]))
                with (out/'intervals.csv').open('a') as f:print(mode,t,time.time(),sep=',',file=f)
            elif task=='take':snap(arg[0])
            elif task=='use':
                mode=int(arg[0])
                assert command(out,process,'use '+str(mode))[0]==mode
                if len(arg)>1:snap(arg[1])
            else:raise ValueError(task)
if __name__=='__main__':
    compare(*sys.argv[1:5],**dict(a.split('=',1) for a in sys.argv[5:]))
