"""Build the existing visibility tools unchanged and the Day-specific assembly steps."""
import sys, subprocess
from pathlib import Path
from run import ROOT, OUT, HERE, build, read, write, sha, require

V=ROOT/'docs/pre_editor/static_lighting_visibility'
B=ROOT/'docs/pre_editor/bistro_night'

def compile_all(out,targets):
    flags=['/nologo','/W3','/O2','/EHsc','/MT','/std:c++20','/fp:precise','/I'+str(build.EXTERNAL),
           '/I'+str(V),'/I'+str(B)]
    lines=['@call "'+str(build.VC)+'"','@if errorlevel 1 exit /b 1']
    files=[V/p for p in ['geometry.h','proof.cpp','ground.inl','rescue.cpp','angular_cells.inl']]+[B/'transport.h']
    for t in targets:
        if t in ('domains','support','certify','grid','lift','ground','regions','ground_leaf','rescue','contact_stencil'):
            source=V/(t+'.cpp')
        elif t=='stencil':
            source=out/'stencil.cpp'
            text=(V/'certify.cpp').read_text().split('struct Region : Panel')[0]
            source.write_text(text+'\n'+(V/'stencil.cpp').read_text())
            files.extend([V/'stencil.cpp',V/'certify.cpp'])
        elif t=='cells':
            source=out/'cells.cpp'
            source.write_text((V/'rescue.cpp').read_text().split('int main(')[0]+'\n#include "angular_cells.inl"\n')
        else:
            require(t in ('secondary','reflection','refine','inspect','outer'),'Unsupported target')
            source=HERE/(t+'.cpp')
        files.append(source)
        args=['cl.exe',*flags,str(source),'/Fe:'+t+'.exe']
        lines.extend([subprocess.list2cmdline(args),'@if errorlevel 1 exit /b 1'])
    pins={p.relative_to(ROOT).as_posix():sha(p) for p in files}
    job=out/'compile.cmd'
    job.write_text('\n'.join(lines)+'\n')
    subprocess.run([str(job)],cwd=out,check=True)
    assert pins=={p.relative_to(ROOT).as_posix():sha(p) for p in files}
    write(out/'native.json',dict(pins=pins,command=sha(job),embree=sha(build.engine()),exe={t:sha(out/(t+'.exe')) for t in targets}))

def command(out,args):
    builddir,target,*rest=args
    folder=OUT/builddir
    exe=folder/(target+'.exe')
    record=read(folder/'native.json')
    assert sha(exe)==record['exe'][target] and all(sha(ROOT/p)==digest for p,digest in record['pins'].items())
    assert sha(build.engine())==record['embree']
    geo=OUT/'dgeo'
    meta=read(geo/'meta.json')
    world=geo/'world.f32'
    assert meta['total']==meta['mapped'] and sha(world)==meta['world'] and (geo/'admitted.json').exists()
    with (out/'input.txt').open('x') as f:
        print(meta['total'],meta['mapped'],len(meta['rows']),file=f)
        for row in meta['rows']:
            print(row['start'],row['count'],row['gelm'],int(row['opaque']) if target=='reflection' else 1,int(row['two']),file=f)
    inputs=[world]
    if target in ('support','certify'):
        inputs.extend([OUT/'ddomains/patches.bin', OUT/rest[0]/'mesh.bin' if target=='support' else OUT/rest[0]])
    elif target=='outer':
        with (out/'solid.bin').open('xb') as f:
            for row in meta['rows']:
                assert f.tell()==row['start']
                f.write(bytes([int(row['opaque'] and not row['two'])])*row['count'])
        inputs.extend([OUT/rest[0],read(OUT/'baseplan/plan.json')['count']])
    elif target=='reflection':inputs.extend([build.engine(),meta['key'],*rest])
    elif target=='grid':
        import shutil
        shutil.copyfile(OUT/rest[0]/'sizes.bin',out/'sizes.bin')
        inputs=[OUT/rest[0]/'mesh.bin',out/'grid.bin',*rest[1:]]
    elif target=='lift':
        plan=OUT/rest[0]
        inputs.extend([plan/'owners.bin',plan/'sites.npy',read(plan/'plan.json')['count']])
    elif target=='ground':
        inputs.extend([OUT/'ddomains/patches.bin',OUT/rest[0],OUT/rest[1]/'levels.bin',OUT/rest[2]/'risk.bin'])
    elif target=='stencil':inputs.extend([OUT/'ddomains/patches.bin',OUT/rest[0],OUT/rest[1]])
    elif target=='contact_stencil':inputs.extend([OUT/'ddomains/patches.bin',OUT/rest[0],OUT/rest[1],OUT/rest[2]])
    elif target=='regions':inputs.extend([OUT/rest[0]/'risk.bin',rest[1]])
    elif target=='ground_leaf':
        import shutil
        shutil.copyfile(OUT/rest[1]/'risk.bin',out/'risk.bin')
        inputs.extend([OUT/rest[0],out/'risk.bin'])
    elif target=='rescue':inputs.extend([OUT/rest[0],OUT/rest[1],rest[2]])
    elif target=='cells':inputs.extend([OUT/rest[0],*rest[1:]])
    else:inputs.extend(rest)
    return exe,[str(exe),*map(str,inputs)]

if __name__=='__main__':compile_all(Path(sys.argv[1]),sys.argv[2:])
