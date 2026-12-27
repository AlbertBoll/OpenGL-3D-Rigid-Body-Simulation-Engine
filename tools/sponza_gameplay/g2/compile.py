"""Link the private storage/pressure probe against the ordinary Release library."""
from guard import *

def compile_probe(label):
    assert label.startswith('probebuild')
    out=W/label
    cpp=HERE/'admission.cpp'
    ve=build.VC
    rel=ROOT/'bin/Development/Release'
    includes=[ROOT/k for k in ('GEngine/src','GEngine/include','GEngine/include/GEngine','GEngine/include/external')]
    includes.extend(ROOT/'external'/k/'include' for k in 'glad sdl2 rttr tbb reflection spdlog entt assimp fmod'.split())
    includes.append(ROOT/'external/jolt')
    libs=[rel/k/(k+'.lib') for k in ['GEngine','glad','Jolt']]
    cmd=['cl.exe','/nologo','/MT','/EHsc','/std:c++23preview','/O2','/Gy','/bigobj','/DNOMINMAX',
         '/DGENGINE_CONFIG_RELEASE','/DGENGINE_PLATFORM_WINDOWS','/D_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING',
         '/D_UNICODE','/DUNICODE',*['/I'+str(p) for p in includes],str(cpp),'/Fe:admission.exe','/link','/OPT:REF',
         *map(str,libs),*['/LIBPATH:'+str(ROOT/'external'/k/'lib') for k in ('sdl2','tbb','assimp','fmod','rttr')],
         'SDL2.lib','SDL2_ttf.lib','tbb12.lib','assimp.lib','fmod64_vc.lib','fmodstudio64_vc.lib',
         'opengl32.lib','bcrypt.lib','user32.lib','shell32.lib','ole32.lib','gdi32.lib']
    def prepare(p):
        (p/'compile.cmd').write_text('@call "'+str(ve)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(cmd)+'\n')
    env=rel/'GEngineEditor'
    os.environ['PATH']=str(env)+os.pathsep+os.environ['PATH']
    job(label,[Path(os.environ['ComSpec']),'/d','/c','compile.cmd'],[ve,Path(__file__),cpp,*libs],before=prepare)
    exe=out/'admission.exe'
    print('Test',sha(exe),flush=True)
    subprocess.run([exe],cwd=out,check=True,creationflags=subprocess.CREATE_NO_WINDOW)
    write(out/'unit.json',dict(sha=sha(exe),driver=sha(cpp),result='PASS'))

if __name__=='__main__':compile_probe(sys.argv[1])
