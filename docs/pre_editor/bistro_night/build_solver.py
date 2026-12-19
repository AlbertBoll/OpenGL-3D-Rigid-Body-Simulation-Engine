"""Compile the offline tool with the local Visual Studio x64 toolchain."""
from paths import *
import subprocess
if __name__=='__main__':
    out=scratch(sys.argv[1],2)
    vc=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvars64.bat')
    src=here/'solve.cpp'
    args=['cl.exe','/nologo','/W3','/O2','/arch:AVX2','/fp:precise','/openmp','/EHsc','/std:c++20','/DNDEBUG',
          '/I'+str(root/'GEngine/include/external'),str(src),'/Fe:solve.exe']
    job=out/'compile.cmd'
    job.write_text('@call "'+str(vc)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(args)+'\n')
    r=subprocess.run([str(job)],cwd=out,capture_output=True)
    log=r.stdout+r.stderr
    (out/'compile.log').write_bytes(log)
    print(log.decode(errors='replace')[-1800:])
    if r.returncode:raise SystemExit(r.returncode)
    for path in [*here.glob('*.h'),src]:shutil.copyfile(path,out/path.name)
    write(out/'build.json',{p.name:sha(p) for p in out.iterdir() if p.is_file()})
