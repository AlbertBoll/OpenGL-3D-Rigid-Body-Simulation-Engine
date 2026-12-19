"""Private Release readback. Link only a copied host TU with the solution's own libraries."""
from paths import *
import re, subprocess
host=root/'GEngineEditor'
tlog=root/'bin-int/Development/Release/GEngineEditor/GEngineEditor.tlog'
frag=Path('pbr_cascade_shadow.frag')
begin=r'''
        struct NightSample {std::string name; glm::dvec3 eye; glm::dquat rotation; double angle;};
        static auto poses=[]{
            std::vector<NightSample> samples;
            std::ifstream in("route.txt");
            NightSample a;
            while(in>>a.name>>a.eye.x>>a.eye.y>>a.eye.z>>a.rotation.x>>a.rotation.y>>a.rotation.z>>a.rotation.w>>a.angle){
                if(a.name.empty()||a.name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz_")!=std::string::npos||
                   std::abs(glm::length(a.rotation)-1.)>.00001||!(a.angle>0.&&a.angle<170.))throw std::runtime_error("bad probe");
                samples.push_back(a);
            }
            return samples;
        }();
        static size_t step=0;
        const bool reading=slot==s.activeView && !s.awaitingOpeningView && !progress && !opening;
        const auto* test=reading && step>=3 && (step-3)/2<poses.size()? &poses[(step-3)/2]:nullptr;
        if(test && test->name!="original"){
            desc.position=test->eye;desc.orientation=test->rotation;desc.verticalFovRadians=glm::radians(test->angle);
        }
'''
end=r'''
            if(reading){
                if(test && step%2==0){
                    int pbo=0,rowLength=0;
                    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pbo);
                    glGetIntegerv(GL_PACK_ROW_LENGTH,&rowLength);
                    const auto w=color->GetWidth(), h=color->GetHeight();
                    if(pbo || rowLength || w!=1920 || h!=1080)throw std::runtime_error("unexpected observer state");
                    std::vector<char> pixels(w*h*8);
                    glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
                    auto dump=[&](auto surface,auto format,size_t size,const char* extension){
                        const auto name=::GEngine::FramebufferDetail::Backend::Color(color->Buffer(surface));
                        glGetTextureImage(name,0,GL_RGBA,format,GLsizei(size),pixels.data());
                        std::ofstream file(test->name+extension,std::ios::binary);
                        file.write(pixels.data(),size);file.flush();
                        if(!file)throw std::runtime_error("observation failed");
                    };
                    dump(RenderTargetSurface::Resolved,GL_HALF_FLOAT,w*h*8,".fp16");
                    dump(RenderTargetSurface::Display,GL_UNSIGNED_BYTE,w*h*4,".rgba");
                    std::ofstream f("observed.csv",std::ios::app);f.precision(17);
                    f<<test->name<<','<<w<<','<<h<<','<<color->GetSamples()<<','<<settings.anisotropy<<','<<targets.projectShadowResolution<<','
                     <<desc.position.x<<','<<desc.position.y<<','<<desc.position.z<<','<<desc.orientation.x<<','<<desc.orientation.y<<','
                     <<desc.orientation.z<<','<<desc.orientation.w<<','<<desc.verticalFovRadians<<','<<desc.exposureEV<<','<<int(desc.toneMapping)<<','
                     <<targets.lightmapDraws.size()<<','<<bool(targets.highFidelity)<<','<<s.inspection<<','<<s.showGrid<<','<<glGetError()<<'\n';
                }
                if(++step==5+poses.size()*2){std::ofstream("complete.txt")<<poses.size();}
            }
'''
edit=r'''
            if(nightStep && nightStep!=nightUsed){
                nightUsed=nightStep;
                auto& doc=*s.document;
                if(nightStep==5 || nightStep==9){
                    const auto subject=nightStep==5 ? 0xb157e12026000000ull : 0x4fb441ff178d4ac4ull;
                    auto transform=doc.Find(subject)->transform;
                    transform.translation.x+=nightStep==5 ? .25f : 10.f;
                    if(!Accepted(doc.SetTransform(subject,transform),s.message))
                        std::ofstream("error.txt")<<s.message;
                }else if(nightStep==7 || nightStep==11 || nightStep==13 || nightStep==15){
                    s.replay=nightStep==13;
                }
            }
'''
def build(name,action='capture',label=''):
    if action=='draft' and not re.fullmatch('Test[A-Za-z0-9]{1,16}',label):raise ValueError('private draft required')
    out=scratch(name,3)
    src=host/'src/ProjectEditorHost.cpp'
    s=src.read_text(encoding='utf-8-sig')
    if action=='navigate':
        from navigation import instrument
        return link(out,src,instrument(s,begin,end),action)
    for marker,insert in [('#include <future>', '#include "../../GEngine/src/Core/FramebufferBackend.h"\n'),
                          ('        auto snapshot = CameraSnapshot::Create(desc);',begin),
                          ('            // Only a resolved image belonging',end)]:
        assert s.count(marker)==1,marker
        s=s.replace(marker,insert+marker)
    if action in ('edit','draft','review'):
        probe=edit.replace('0x4fb441ff178d4ac4ull','0xf2558a041e6ebad2ull').replace('.25f : 10.f','.25f : 32.f') if action=='draft' else edit
        if action=='review':
            # Resolve two actual authored cameras via Editor pilot mode. The
            # route contains reference poses, but cannot drive a piloted view.
            s=s.replace('if(test && test->name!="original"){','if(test && test->name!="original" && !piloting){')
            present='                if(nightStep==5 || nightStep==9){'
            probe=probe.replace(present,r'''
                if(nightStep==19 || nightStep==21 || nightStep==23){
                    if(s.pilot)FinishPilot(false);
                    s.selection.Clear();
                    s.SyncSelection();
                    if(nightStep!=23){
                        const auto camera=nightStep==19 ? 0xb157e12026000006ull : 0xb157e12026000014ull;
                        const auto identity=doc.Resolve(camera);
                        if(!identity || !s.selection.Select(doc.Scene().RenderData(),*identity,false))
                            throw std::runtime_error("camera selection failed");
                        s.SyncSelection(camera);
                        BeginPilot();
                        if(!s.pilot || s.pilot->target!=camera)throw std::runtime_error("camera pilot failed");
                    }
                    std::ofstream("pilot.csv",std::ios::app)<<nightStep<<','<<std::hex<<s.selected
                        <<','<<doc.Revision()<<','<<bool(s.pilot)<<'\n';
                }
'''+present)
        if action=='draft':
            start='                }else if(nightStep==7 ||'
            assert probe.count(start)==1
            probe=probe.replace(start,r'''
                }else if(nightStep==11){
                    if(doc.Project().startupScene!="project://Assets/Scenes/Bistro/Bistro Draft $LABEL.gescene" ||
                       doc.Project().file.filename()!="Bistro Draft $LABEL.geproject")
                        throw std::runtime_error("private draft required");
                    std::ofstream note("save.txt");
                    auto stale=doc.Save();
                    if(stale)throw std::runtime_error("saved stale High Fidelity");
                    note<<stale.error().detail<<'\n'<<std::flush;
                    auto mode=doc.SetLightingQuality(LightingQuality::Standard);
                    if(!mode)note<<mode.error().detail<<'\n';
                    else if(auto saved=doc.Save();!saved)note<<saved.error().detail<<'\n';
                    else note<<"Saved an unlit working edit. No new bake assigned.\n";
                }else if(nightStep==7 ||'''.replace('$LABEL',label)).replace('nightStep==7 || nightStep==11 || nightStep==13 || nightStep==15','nightStep==7')
        mark='            if(auto replay=std::exchange(s.replay,{})) {'
        count='                if(++step==5+poses.size()*2)'
        assert s.count(mark)==s.count(count)==1
        s=s.replace('#include <future>','#include <future>\nstatic size_t nightStep{},nightUsed{};')
        s=s.replace(mark,probe+mark).replace(count,'                nightStep=step+1;\n'+count)
    elif action=='compare':
        # Compare against an earlier full readback in this evidence tree.
        # Keep the header, pose and lighting checks identical. This avoids
        # another copy of every input image on a constrained system drive.
        old=r'''                        std::ofstream file(test->name+extension,std::ios::binary);
                        file.write(pixels.data(),size);file.flush();
                        if(!file)throw std::runtime_error("observation failed");'''
        new=r'''                        std::ifstream file("../$PREVIOUS/"+test->name+extension,std::ios::binary);
                        std::vector<char> reference(size);
                        if(!file.read(reference.data(),size) || file.peek()!=std::char_traits<char>::eof())
                            throw std::runtime_error("reference size mismatch");
                        size_t changed=0;
                        const size_t stride=format==GL_HALF_FLOAT?8:4;
                        for(size_t j=0;j<size;j+=stride)
                            changed+=std::memcmp(reference.data()+j,pixels.data()+j,stride)!=0;
                        std::ofstream row("comparison.csv",std::ios::app);
                        row<<test->name<<','<<extension<<','<<size<<','<<changed<<'\n';
                        if(!row)throw std::runtime_error("comparison write failed");'''
        assert re.fullmatch('[A-Za-z0-9]+',label) and s.count(old)==1
        s=s.replace(old,new.replace('$PREVIOUS',label))
    else:assert action=='capture'
    return link(out,src,s,action,label)

def link(out,src,s,action,label=''):
    stage=out/src.name
    stage.write_bytes(s.encode('utf-8-sig' if src.read_bytes().startswith(b'\xef\xbb\xbf') else 'utf-8'))
    def log(tool):return (tlog/(tool+'.command.1.tlog')).read_text(encoding='utf-16').splitlines()
    compiler=next(x for x in log('CL') if x.startswith('/c ') and x.upper().endswith('PROJECTEDITORHOST.CPP'))
    compiler=re.sub(r'/F[od]"[^"]+"','',compiler.rsplit(' ',1)[0])
    compiler+=f' /I"{src.parent}" /Fo"{out}/probe.obj" /Fd"{out}/host.pdb" "{stage}"'
    linker='\n'.join(log('link')[1:])
    linker=re.sub(r'/(OUT|PDB|IMPLIB):"[^"]+"','',linker,flags=re.I)
    obj=r'"..\BIN-INT\DEVELOPMENT\RELEASE\GENGINEEDITOR\PROJECTEDITORHOST.OBJ"'
    assert linker.count(obj)==1
    exe=out/'Release/GEngineEditor/GEngineEditor.exe'
    exe.parent.mkdir(parents=True)
    linker=linker.replace(obj,f'"{out}/probe.obj"')+f'\n/OUT:"{exe}" /PDB:"{out}/probe.pdb" /IMPLIB:"{out}/probe.lib"'
    (out/'compile.rsp').write_text(compiler+'\n')
    (out/'link.rsp').write_text(linker+'\n')
    includes=re.findall('<IncludePath>(.*?)\\$\\(IncludePath\\)',(host/'GEngineEditor.vcxproj').read_text())[0]
    vc=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvars64.bat')
    job=out/'probe.cmd'
    job.write_text(f'@call "{vc}"\n@if errorlevel 1 exit /b 1\n@set "INCLUDE={includes}%INCLUDE%"\ncl.exe @"{out}/compile.rsp"\n@if errorlevel 1 exit /b 1\nlink.exe @"{out}/link.rsp"\n')
    result=subprocess.run([str(job)],cwd=host,env=env(out),capture_output=True)
    log=result.stdout+result.stderr
    (out/'build.log').write_bytes(log)
    print(log.decode(errors='replace')[-1400:])
    if result.returncode:raise SystemExit(result.returncode)
    inputs={p:sha(p) for p in [(host/k).resolve() for k in re.findall(r'"([^"]+\.(?:obj|lib))"',linker,re.I)] if p.exists()}
    for p in [*editor.parent.glob('*.dll'),*(release/'assets').rglob('*')]:
        if p.is_file():
            dst=out/'Release'/p.relative_to(release)
            dst.parent.mkdir(parents=True,exist_ok=True)
            if p.name==frag.name:shutil.copyfile(p,dst)
            else:os.link(p,dst)
    write(out/'metadata.json',dict(exe=sha(exe),source=sha(src),observer=sha(stage),inputs={str(k):v for k,v in inputs.items()},
        script=sha(__file__),profile=action,reference=label if action=='compare' else None))
if __name__=='__main__':build(*sys.argv[1:])
