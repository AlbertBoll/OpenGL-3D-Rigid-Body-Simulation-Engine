"""Build a small file-reader test against the actual production validator."""
from paths import *
import subprocess
def check(tag):
    out=scratch(tag)
    vc=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvars64.bat')
    src=here/'check_surface.cpp'
    dep=root/'GEngine/src/Renderer/EmissiveSurface.inl'
    args=['cl.exe','/nologo','/W4','/WX','/O2','/EHsc','/std:c++20',str(src),'/Fe:check.exe']
    job=out/'build.cmd'
    job.write_text('@call "'+str(vc)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(args)+'\n')
    for cmd,file in (([str(job)],'compile.log'),([str(out/'check.exe')],'trial.log')):
        run=subprocess.run(cmd,cwd=out,capture_output=True,env=env(out))
        data=run.stdout+run.stderr
        (out/file).write_bytes(data)
        print(data.decode(errors='replace')[-1400:])
        if run.returncode:raise SystemExit(run.returncode)
    write(out/'record.json',{p.name:sha(p) for p in (src,dep,out/'check.exe',out/'trial.log')})
if __name__=='__main__':check(sys.argv[1])
