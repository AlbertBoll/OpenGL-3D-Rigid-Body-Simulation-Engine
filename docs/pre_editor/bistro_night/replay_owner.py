"""Scissored material replay control. The raster viewport remains fixed."""
from banded import kernels,between,sub,fragment
from paths import *
import subprocess,re

def ownerShaders(source):
    fs,r,e=kernels(source)
    outputs=between(fs,'layout(location=1) out vec4 tileP;','// Mesh emitters use')
    fs=sub(fs,outputs,'''layout(location=1) out uint meVisible;
layout(binding=0,r32ui) readonly uniform uimage2DMS meWinners;
uniform int meTile;
vec4 tileP,tileN,tileV,tileF,tileD,tileE;
'''+''.join(f'layout(binding={i},rgba32f) writeonly uniform image2DMS meOut{k};\n' for i,k in enumerate('PNVFDE',1)))
    head=between(fs,'void main()\n{','\n#ifdef GENGINE_SURFACE_LIGHTING\n    // Geometry depends')
    fs=sub(fs,head,head+'''
#ifdef GENGINE_MESH_LIGHTS
    if(meTile<0){
        meVisible=geLightmapFirst+uint(gl_PrimitiveID)+1u;
        FragColor=vec4(0.);
        return;
    }
#endif
''')
    fs=sub(fs,'    if(meGeometry[1]==4u){','    if(meTile>0){')
    fs=sub(fs,'    tileE=vec4(color,geSunPlane.z);','''    tileE=vec4(color,geSunPlane.z);
    if(meTile>0 && !gl_HelperInvocation){
        ivec2 here=ivec2(gl_FragCoord.xy);
        ivec2 at=here-ivec2(meTile-1,0);
        if(at.x>=0 && at.x<imageSize(meOutP).x &&
           imageLoad(meWinners,here,gl_SampleID).x==geLightmapFirst+uint(gl_PrimitiveID)+1u){
            imageStore(meOutP,at,gl_SampleID,tileP);
            imageStore(meOutN,at,gl_SampleID,tileN);
            imageStore(meOutV,at,gl_SampleID,tileV);
            imageStore(meOutF,at,gl_SampleID,tileF);
            imageStore(meOutD,at,gl_SampleID,tileD);
            imageStore(meOutE,at,gl_SampleID,tileE);
        }
    }''')
    return fs,r,e

def raster(stage,width):
    source=(here/'tile_probe.inl').read_text()
    probe=(here/'owner_probe.inl').read_text()
    for k,v in {'$PROGRAM':between(source,'    bool makeProgram','    bool initialize'),
                '$WIDTH':str(width),'$DIR':stage.as_posix()}.items():
        assert k in probe
        probe=probe.replace(k,v)
    return probe

def dispatch(s,probe):
    t=sub(s,'#include <format>','#include <format>\n#include <fstream>\n#include <filesystem>')
    after='        struct SampleOwners {'
    t=sub(t,after,probe+'\n'+after)
    after='        Coverage coverageMode=Coverage::Direct;'
    t=sub(t,after,after+'\n        int materialTile=0;')
    t=sub(t,'            const bool replay=coverageMode==Coverage::Shade;',
        '''            if(materialTile)glUniform1i(Location(shader,"meTile"),materialTile);
            const bool replay=coverageMode==Coverage::Shade || materialTile>0;''')
    after='                auto& owners=storage.sampleOwners;'
    t=sub(t,after,'''                if(desc.highFidelity && desc.highFidelity->layout==LightmapLayout::EmissiveSurfaceReflections){
                    if(target.Width!=1920 || target.Height!=1080 || target.Samples!=4 || !hdr)
                        return Error("unexpected experiment target",Code::Driver);
                    const auto fbo=FramebufferDetail::Backend::Name(desc.color.Buffer());
                    const auto color=FramebufferDetail::Backend::Color(desc.color.Buffer());
                    if(!storage.replay.begin(fbo))return Error("sample storage",Code::Driver);
                    materialTile=-1;
                    std::size_t cursor=0;
                    auto recorded=submit(0,groups.size(),cursor,Coverage::Direct);
                    glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,0,0);
                    glNamedFramebufferDrawBuffer(fbo,GL_NONE);
                    if(!recorded)return std::unexpected(recorded.error());
                    for(int x=0;x<1920;x+=storage.replay.width){
                        storage.replay.startTile();
                        materialTile=x+1;
                        cursor=0;
                        previousSurface=nullptr;
                        state.Scissor(x,0,storage.replay.width,target.Height);
                        Toggle(GL_SCISSOR_TEST,true);
                        auto submitted=submit(0,groups.size(),cursor,Coverage::Direct);
                        Toggle(GL_SCISSOR_TEST,false);
                        if(!submitted)return std::unexpected(submitted.error());
                        if(!storage.replay.shade(color,x))
                            return Error("experiment evaluation",Code::Driver);
                    }
                    materialTile=0;
                    glNamedFramebufferDrawBuffer(fbo,GL_COLOR_ATTACHMENT0);
                }else{
'''+after)
    done='                if(pass==RenderPass::Opaque)storage.sceneResident.EndFragmentCount();'
    return sub(t,done,'                }\n'+done)

def link(tag,width='480',create=ownerShaders):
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
        info['inputs'].update({str(k):sha(k) for k in [src,stage,out/'frame.obj',out/'reflections.comp',out/'emitters.comp',here/'tile_probe.inl',here/'owner_probe.inl',here/'banded.py',here/'decoupled.py',Path(__file__)]})
        info.update(exe=sha(exe),bandWidth=width,base=sha(base),fragment=sha(destination/fragment))
        write(destination/'metadata.json',info)
        print(destination,info['exe'])
if __name__=='__main__':link(*sys.argv[1:])
