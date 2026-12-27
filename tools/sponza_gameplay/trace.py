"""Python batch adapter for the Day/Bistro Embree geometry query."""
import ctypes as ct
import subprocess
from gameplay import *

def compile_dll():
    out=fresh('native')
    vc=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvars64.bat')
    args=['cl.exe','/nologo','/O2','/EHsc','/openmp','/std:c++20','/LD','/MT','/fp:precise',
          '/I'+str(ROOT/'GEngine/include/external'),'/I'+str(ROOT/'docs/pre_editor/bistro_night'),
          str(HERE/'visibility.cpp'),'/Fe:visibility.dll']
    cmd=out/'compile.cmd'
    put(cmd,('@call "'+str(vc)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(args)+'\n').encode())
    result=subprocess.run([str(cmd)],cwd=out,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    put(out/'compile.log',result.stdout)
    print(result.stdout.decode(errors='replace')[-1200:])
    result.check_returncode()
    put(out/'build.json',{str(p):sha(p) for p in (out/'visibility.dll',EMBREE,HERE/'visibility.cpp',
          ROOT/'docs/pre_editor/bistro_night/transport.h')})

def library():
    for p,h in read(WORK/'native/build.json').items(): pin(Path(p),h)
    lib=ct.CDLL(str(WORK/'native/visibility.dll'))
    ptr=ct.c_void_p
    lib.build.argtypes=[ct.c_wchar_p,ptr,ct.c_uint]
    lib.build.restype=ptr
    lib.release.argtypes=[ptr]
    lib.release.restype=None
    lib.query.argtypes=[ptr,ct.c_int,ptr,ptr,ct.c_float,ptr,ptr]
    lib.query.restype=None
    return lib

class World:
    def __init__(self,tri):
        room(2.)
        self.lib=library()
        p=np.ascontiguousarray(tri,dtype='f')
        check(p.shape[1:]==(3,3) and 0<len(p)<10_000_000 and np.isfinite(p).all(),'Invalid geometry')
        self.handle=self.lib.build(str(EMBREE),p.ctypes.data,len(p))
        check(self.handle,'CPU query unavailable')

    def __enter__(self): return self

    def __exit__(self,*arg):
        self.lib.release(self.handle)
        self.handle=None

    def cast(self,o,d,mx=1000,near=1.e-6):
        o,d=np.broadcast_arrays(o,d)
        shape=o.shape[:-1]
        a,b=[np.ascontiguousarray(x.reshape(-1,3),dtype='f') for x in (o,d)]
        c=np.ascontiguousarray(np.broadcast_to(mx,shape),dtype='f')
        check(self.handle and len(a)<2**31 and np.isfinite(b).all(),'Ray batch')
        result=np.empty((len(a),4),dtype='f')
        self.lib.query(self.handle,len(a),a.ctypes.data,b.ctypes.data,near,c.ctypes.data,result.ctypes.data)
        r=result.reshape(*shape,4)
        return r[...,0].view('i'),r[...,1],r[...,2:]

if __name__=='__main__':compile_dll()
