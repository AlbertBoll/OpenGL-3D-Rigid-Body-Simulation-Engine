"""Standalone CPU geometry tools. Compile only on source changes."""
from common import *
# The old compiler helper prepends its diagnostic directory. Do not let
# a later, unrelated solve resolve its similarly named writer there.
_prior=list(sys.path)
try:
    from build import compiler,compile_one
finally:
    sys.path[:]=_prior
import subprocess
def compile_tool(name,tag):
    where=output(tag,128<<20)
    code=D/(name+'.cpp')
    options=f'/nologo /std:c++20 /EHsc /W3 /fp:precise /O2 /MT /I"{root}/GEngine/include/external" /Fo"{where}/{name}.obj" /Fe"{where}/{name}.exe" "{code}" /link /INCREMENTAL:NO'
    compile_one(where,'cl.exe',options,name,where,compiler(where))
    write(where/'recipe.json',dict(code=name,sha=sha(code),headers={p.name:sha(p) for p in D.glob('*.h')},exe=sha(where/(name+'.exe'))))
def run(tool,geo,tag,*args):
    d=L/tool
    rec=read(d/'recipe.json')
    exe=d/(rec['code']+'.exe')
    assert sha(exe)==rec['exe']
    where=output(tag,850<<20)
    p=L/geo
    m=read(p/'meta.json')
    assert sha(p/'world.f32')==m['world']
    with (where/'input.txt').open('x') as f:
        print(m['total'],m['mapped'],len(m['rows']),file=f)
        for row in m['rows']:
            print(row['start'],row['count'],row['gelm'],int(row['opaque']),int(row['two']),file=f)
    t=time.time()
    with (where/'build.log').open('xb') as f:
        rc=subprocess.call([str(exe),str(p/'world.f32'),*args],cwd=where,stdout=f,stderr=f)
    print(tag,rc,time.time()-t,(where/'build.log').read_text()[-900:],flush=True)
    write(where/'report.json',dict(tool=rec,geo=geo,parameters=args,geometry=m['world'],seconds=time.time()-t,exit=rc))
    assert not rc
if __name__=='__main__':
    if sys.argv[1]=='compile':compile_tool(*sys.argv[2:])
    else:run(*sys.argv[1:])
