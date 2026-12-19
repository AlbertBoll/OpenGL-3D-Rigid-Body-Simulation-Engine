"""Measure a smaller working set using the same full-precision four-sample integrals."""
from decoupled import *

def raster(stage,width):
    source=(here/'tile_probe.inl').read_text()
    probe=(here/'stripe_probe.inl').read_text()
    for k,v in {'$PROGRAM':between(source,'    bool makeProgram','    bool initialize'),
                '$BIND':between(source,'        GLint previous{},format{};','        const auto tick='),
                '$RESTORE':between(source,'        glUseProgram(previous);','        if(diagnostics){'),
                '$WIDTH':str(width),'$DIR':stage.as_posix()}.items():
        assert k in probe
        probe=probe.replace(k,v)
    return probe

def dispatch(s,probe):
    t=sub(s,'#include <format>','#include <format>\n#include <fstream>\n#include <filesystem>')
    after='        struct SampleOwners {'
    t=sub(t,after,probe+'\n'+after)
    after='                auto& owners=storage.sampleOwners;'
    t=sub(t,after,'''                if(desc.highFidelity && desc.highFidelity->layout==LightmapLayout::EmissiveSurfaceReflections){
                    if(target.Width!=1920 || target.Height!=1080 || target.Samples!=4 ||
                       target.Depth!=FramebufferFormat::Depth24Stencil8)
                        return Error("unexpected experiment target",Code::Driver);
                    const auto surfaceName=FramebufferDetail::Backend::Name(desc.color.Buffer());
                    const auto colorName=FramebufferDetail::Backend::Color(desc.color.Buffer());
                    for(int x=0;x<1920;x+=storage.replay.width){
                        if(!storage.replay.begin(surfaceName,x))
                            return Error("experiment target allocation",Code::Driver);
                        state.Framebuffer(GL_FRAMEBUFFER,storage.replay.surface);
                        state.Viewport(-x,0,target.Width,target.Height);
                        previousSurface=nullptr;
                        std::size_t cursor=0;
                        auto submitted=submit(0,groups.size(),cursor,Coverage::Direct);
                        state.Framebuffer(GL_FRAMEBUFFER,surfaceName);
                        state.Viewport(0,0,target.Width,target.Height);
                        if(!submitted)return std::unexpected(submitted.error());
                        if(!storage.replay.end(surfaceName,colorName,x))
                            return Error("experiment evaluation",Code::Driver);
                    }
                }else{
'''+after)
    done='                if(pass==RenderPass::Opaque)storage.sceneResident.EndFragmentCount();'
    return sub(t,done,'                }\n'+done)

def kernels(source):
    fs,r,e=deferred(source)
    r=sub(r,'layout(location=0) uniform int mode;','const int mode=0;')
    e=sub(e,'layout(location=0) uniform int mode;','layout(location=0) uniform int startX;\nconst int mode=0;')
    e=e.replace('imageStore(resultImage,pixel,','imageStore(resultImage,pixel+ivec2(startX,0),')
    return fs,r,e

def link(tag,width='480',create=kernels):
    width=int(width)
    assert width>0 and 1920%width==0 and width%8==0 and tag.isalnum()
    previous=lab/'replayBuild'
    out=scratch(tag+'Build',3)
    src=root/'GEngine/src/Renderer/FrameSubmission.cpp'
    stage=out/src.name
    stage.write_bytes(dispatch(src.read_text(encoding='utf-8-sig'),raster(out,width)).encode('utf-8-sig'))
    base=lab/'benchEditorSpecialize'/fragment
    fs,r,e=create(base.read_text(encoding='utf8'))
    (out/'reflections.comp').write_text(r,encoding='utf8')
    (out/'emitters.comp').write_text(e,encoding='utf8')
    replacements={str(previous):str(out)}
    jobs=[]
    for probe,key in [('reviewObserver','Images'),('benchEditor','Bench')]:
        original=lab/probe
        info=read(original/'metadata.json')
        assert all(sha(k)==v for k,v in info['inputs'].items())
        dest=scratch(tag+key,3)
        exe=dest/'Release/GEngineEditor/GEngineEditor.exe'
        exe.parent.mkdir(parents=True)
        replacements[str(lab/('replay'+key))]=str(dest)
        jobs.append((original,dest,exe,info))
    def copy(f,dst):
        source=f.read_text()
        for a,b in replacements.items():source=source.replace(a,b)
        assert str(previous) not in source and str(out) in source
        dst.write_text(source)
    for name in ('compile.rsp','build.cmd'):copy(previous/name,out/name)
    for key,(_,dest,exe,_) in zip(('Images','Bench'),jobs):
        copy(lab/('replay'+key)/'link.rsp',dest/'link.rsp')
        assert str(exe) in (dest/'link.rsp').read_text()
    result=subprocess.run([str(out/'build.cmd')],cwd=root/'GEngine',env=env(out),capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW)
    log=result.stdout+result.stderr
    (out/'build.log').write_bytes(log)
    print(log.decode(errors='replace')[-1250:])
    if result.returncode:raise SystemExit(result.returncode)
    for original,destination,exe,info in jobs:
        for f in (original/'Release').rglob('*'):
            if f.is_file() and f.suffix!='.exe':
                dst=destination/f.relative_to(original)
                dst.parent.mkdir(parents=True,exist_ok=True)
                if dst==destination/fragment:dst.write_bytes(fs.replace('\n','\r\n').encode('utf8'))
                else:os.link(f,dst)
        info['inputs'].update({str(k):sha(k) for k in [src,stage,out/'frame.obj',out/'reflections.comp',out/'emitters.comp',here/'tile_probe.inl',here/'stripe_probe.inl',here/'decoupled.py',Path(__file__)]})
        info.update(exe=sha(exe),bandWidth=width,base=sha(base),fragment=sha(destination/fragment))
        write(destination/'metadata.json',info)
        print(destination,info['exe'])
if __name__=='__main__':link(*sys.argv[1:])
