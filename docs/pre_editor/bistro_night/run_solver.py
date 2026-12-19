from paths import *
import subprocess,psutil,csv
def inputs(args):
    files=['mesh/mesh.json','mesh/triangles.bin','inputs/objects.bin','inputs/textures.bin']
    if variant:files.append('layout.json')
    if args[0]=='convergence':
        files.extend([args[3]+'/total.rgb',args[3]+'/addresses.bin',args[4]+'/spacing.bin',args[5]+'/extra.bin'])
    if args[0] in ('solve','radiance'):
        offset=5 if args[0]=='solve' else 4
        if len(args)>offset:files.append(args[offset]+'/spacing.bin')
        if len(args)>offset+1:files.append(args[offset+1]+'/extra.bin')
        if args[0]=='radiance':
            files.extend([args[3]+'/'+key for key in ('total.rgb','addresses.bin')])
            if (lab/args[3]/'binding.json').is_file():files.append(args[3]+'/binding.json')
    return {k:sha(lab/k) for k in files}
def solve(build,tag,*args):
    out=scratch(tag,6)
    exe=(lab if build=='solver' else base_lab)/build/'solve.exe'
    assert build.isalnum() and exe.resolve()==exe
    assert sha(exe)==read(exe.parent/'build.json')['solve.exe']
    dll=blender/'blender.shared/embree4.dll'
    cmd=[str(exe),str(lab),str(dll),*args]
    manifest=dict(cmd=cmd,exe=sha(exe),lib=sha(dll),free=room(),inputs=inputs(args))
    write(out/'command.json',manifest)
    t=time.time()
    with (out/'console.log').open('xb') as log,(out/'stats.csv').open('x',newline='') as stats:
        w=csv.writer(stats)
        w.writerow(['seconds','private','freeRAM','freeDisk'])
        proc=subprocess.Popen(cmd,env=dict(env(out),OMP_NUM_THREADS='14'),cwd=out,stdout=log,stderr=log,
                              creationflags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        pp=psutil.Process(proc.pid)
        try:
            while proc.poll() is None:
                try:
                    w.writerow([time.time()-t,pp.memory_info().private,psutil.virtual_memory().available,room()])
                    stats.flush()
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:pass
                except psutil.NoSuchProcess:break
        except BaseException:
            if proc.poll() is None:proc.terminate()
            raise
        rc=proc.wait()
    print(tag,rc,time.time()-t,(out/'console.log').read_text(errors='replace')[-1400:],flush=True)
    if rc==0 and args[0] in ('solve','radiance','bvh'):
        assert manifest['inputs']==inputs(args) and sha(exe)==manifest['exe'] and sha(dll)==manifest['lib']
        outputs={p.name:sha(p) for p in sorted(out.iterdir()) if p.suffix in ('.bin','.u32','.rgb')}
        write(out/'binding.json',dict(command=sha(out/'command.json'),outputs=outputs))
    raise SystemExit(rc)
if __name__=='__main__':solve(*sys.argv[1:])
