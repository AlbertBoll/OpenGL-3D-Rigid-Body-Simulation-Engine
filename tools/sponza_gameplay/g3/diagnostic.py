"""Private instrumentation, sharing the Release engine, EditorCore and remaining host objects."""
from pathlib import Path
import os, sys, subprocess
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'g2'))
import guard
from guard import ROOT,read,write,sha
W=guard.W=guard.W.parent/'gameplay-g3'
BIN=ROOT/'bin/Development/Release'
SRC=ROOT/'GEngineEditor/src'
PROFILE=W.parent/'gameplay-g1/finalEditor/before'
OBJ=ROOT/'bin-int/Development/Release/GEngineEditor'
assert __debug__ and W.resolve()==W and W.is_relative_to(ROOT)

def instrument():
    def inject(key,code):
        nonlocal host
        assert host.count(key)==1
        host=host.replace(key,key+code)
    host=(SRC/'ProjectEditorHost.cpp').read_text(encoding='utf-8-sig')
    main=(SRC/'main.cpp').read_text(encoding='utf-8-sig')
    key='fs::path(local) / L"GEngine" / L"Editor"'
    assert main.count(key)==1
    main=main.replace(key,'fs::current_path() / L"prefs"')
    inject('    namespace E = EditorCore;', '\n#include "study.inl"')
    inject('        if (std::exchange(closeRequested,false)) CloseProject();',r'''
        if(session && !opening && !progress && !confirmClose && !showingBrowser &&
           !session->awaitingOpeningView && session->document->Resources().Publication().CanPublish()){
            if(!study.requested){
                study.requested=true;
                Request({session->document->Project().file,{},"project://Assets/Scenes/Showcase/Sponza Night Gameplay.gescene"});
            }else if(!study.done){
                auto& doc=*session->document;
                try{
                    study.update(doc);
                    if(study.prepared){
                        session->showGrid=false;session->inspection=false;session->Pane(0).imageValid=false;
                        SetManualFrameRateLimit(0);SDL_GL_SetSwapInterval(0);
                    }
                }catch(const std::exception& e){
                    std::ofstream("failure.txt")<<study.action<<" "<<e.what();
                    for(unsigned n=0;doc.Dirty() && n<36;++n)if(!doc.Undo())break;
                    study.done=true;study.prepared=false;
                }
            }
        }''')
    inject('        desc.viewport.framingPixelSize = {pane.framingPixels.Width,pane.framingPixels.Height};',
           '\n        if(!slot)study.pose(*s.document,desc);')
    inject('            s.viewLighting=result->submission.lighting;s.lightCapacityMessage.clear();',r'''
            if(!slot && study.prepared){
                auto passes=m_Window->Timings().Current();
                study.record(*s.document,*snapshot,targets,result->submission,*color,passes.empty()?0:passes.front().frame,
                             GetShadowQuality().resolution,GetManualFrameRateLimit());
            }''')
    return host,main


def build(label,source):
    assert label.isalnum() and label.startswith('observer') and source.isalnum() and source.startswith('build')
    assert not (W/label).exists()
    host,main=instrument()
    libs=[BIN/n/(n+'.lib') for n in ['Jolt','GEngine','GEngineEditorCore','glad']]
    objs=[OBJ/(n+'.obj') for n in ['ProjectBrowser','ProjectAssetBrowser','ThumbnailService']]
    for p in libs:
        baseline=read(W/source/'products.json')
        if p.relative_to(ROOT).as_posix() in baseline:assert baseline[p.relative_to(ROOT).as_posix()]==sha(p)
    includes=[HERE,SRC,ROOT/'GEngineEditorCore/include',ROOT/'GEngine/include',ROOT/'GEngine/include/external',
              ROOT/'GEngine/include/GEngine']
    includes.extend(ROOT/'external'/n/'include' for n in 'sdl2 glad rttr tbb reflection spdlog entt assimp fmod'.split())
    cmd=['cl.exe','/nologo','/std:c++23preview','/MT','/EHsc','/bigobj','/Ox','/Oi','/Gy','/GF','/fp:precise',
         '/DGENGINE_PLATFORM_WINDOWS','/DGENGINE_CONFIG_RELEASE','/D_UNICODE','/DUNICODE',
         '/D_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING',*['/I'+str(p) for p in includes],
         'Start.cpp','Host.cpp','/Fe:G3Study.exe','/link','/OPT:REF','/OPT:ICF','/SUBSYSTEM:CONSOLE',
         *[str(p) for p in objs+libs],*['/LIBPATH:'+str(ROOT/'external'/k/'lib') for k in ('sdl2','tbb','rttr','assimp','fmod')],
         *[s+'.lib' for s in ('SDL2main SDL2 SDL2test tbb12 tbb12_debug tbb tbb_debug SDL2_ttf assimp fmod64_vc '
             'fmodL64_vc fmodstudio64_vc fmodstudioL64_vc kernel32 user32 gdi32 winspool comdlg32 advapi32 '
             'shell32 ole32 oleaut32 uuid odbc32 odbccp32').split()]]
    def stage(p):
        (p/'Host.cpp').write_bytes(host.encode('utf-8-sig'))
        (p/'Start.cpp').write_bytes(main.encode('utf-8-sig'))
        (p/'compile.cmd').write_text('@call "'+str(guard.build.VC)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(cmd)+'\n')
    guard.job(label,[Path(os.environ['ComSpec']),'/d','/c','compile.cmd'],[Path(__file__),guard.build.VC,
             HERE/'study.inl',SRC/'ProjectEditorHost.cpp',SRC/'main.cpp',*libs,*objs],before=stage)
    out=W/label
    write(out/'built.json',{s:sha(out/s) for s in ['Start.cpp','Host.cpp','G3Study.exe','compile.cmd']})

if __name__=='__main__':
    build(*sys.argv[1:])
