"""Private deferred alternative for the compact Bistro field. No installation.

Rasterize the material and sample owner into full-precision MSAA stores.
Evaluate the same finite sources and secondary integrals after visibility.
Time additional diagnostic modes only while capturing reference images.
"""
from paths import *
from algorithm_trials import between
import re, subprocess

fragment=Path('Release/assets/Shaders/pbr_cascade_shadow.frag')
names='tileP tileN tileV tileF tileD tileE'.split()

def sub(s,key,new):
    if s.count(key)!=1:raise ValueError(key)
    return s.replace(key,new)

def deferred(s):
    # Leave the original evaluator in the program to preserve binding
    # reflection and validation. Only authenticated layout 4 is tested.
    head=between(s,'const float PI','// A sample-frequency invocation')
    full=between(s,'// Mesh emitters use','\n#endif\n\nvoid main()')
    address=between(full,'    uint tri=geLightmapFirst','    uint book=meDictionary();')
    indices=sub(address,'    if((mask&bit)==0u)return vec3(0.);\n','')
    outputs=''.join(f'layout(location={i}) out vec4 {name};\n' for i,name in enumerate(names,1))
    s=sub(s,full,outputs+full)
    call='    color=gl_HelperInvocation ? vec3(0.) :\n        meEvaluate(surface,interpolateAtSample(fs_in.FragPos,gl_SampleID),roughness);'
    s=sub(s,call,'    if(meGeometry[1]==4u){\n'+indices+'''
        vec3 p=interpolateAtSample(fs_in.FragPos,gl_SampleID);
        tileP=vec4(p,(mask&bit)==0u ? 0. : float(side+1u));
        tileN=vec4(surface.N,surface.alphaSquared);
        tileV=vec4(surface.V,roughness);
        tileF=vec4(surface.F0,geSunPlane.x);
        tileD=vec4(surface.diffuse,geSunPlane.y);
        color=vec3(0.);
    }else{
'''+call+'''
    }''')
    marker='    FragColor = vec4(color, 1.0);'
    s=sub(s,marker,'''#ifdef GENGINE_MESH_LIGHTS
    tileE=vec4(color,geSunPlane.z);
#endif
'''+marker)
    full=sub(full,address,'').replace('gl_NumSamples','4').replace('gl_SampleID','sampleIndex')
    full=sub(full,'vec3 meEvaluate(DirectSurface s,vec3 p,float roughness)',
                  'vec3 meEvaluate(DirectSurface s,vec3 p,float roughness,uint side)')
    prelude='''#version 460 core
#define GENGINE_MESH_REFLECTIONS 1
layout(local_size_x=8,local_size_y=8) in;
layout(location=0) uniform int mode;
layout(binding=0,rgba16f) writeonly uniform image2DMS resultImage;
layout(binding=7,rgba32f) uniform image2DMS transport;
struct DirectSurface {vec3 N,V,F0,diffuse;float alphaSquared,ndotV,smithViewRoot;};
vec3 geSunPlane;
int sampleIndex;
ivec2 pixel;
'''
    prelude+=''.join(f'layout(binding={i},rgba32f) readonly uniform image2DMS {name};\n' for i,name in enumerate(names,1))
    prelude+=head
    main='''
void main(){
    pixel=ivec2(gl_GlobalInvocationID.xy);
    sampleIndex=int(gl_GlobalInvocationID.z);
    vec4 point=imageLoad(tileP,pixel,sampleIndex);
    if(point.w==0.)return;
    uint side=uint(point.w)-1u;
    vec4 n=imageLoad(tileN,pixel,sampleIndex);
    vec4 v=imageLoad(tileV,pixel,sampleIndex);
    vec4 f=imageLoad(tileF,pixel,sampleIndex);
    vec4 d=imageLoad(tileD,pixel,sampleIndex);
    vec4 e=imageLoad(tileE,pixel,sampleIndex);
    DirectSurface s=DirectSurface(n.xyz,v.xyz,f.xyz,d.xyz,n.w,0.,0.);
    geSunPlane=vec3(f.w,d.w,e.w);
    float roughness=v.w;
    vec3 p=point.xyz;
    vec3 g=geSunPlane;
    // Prevent the compiler from discarding the material reads in the
    // load/store controls. No control result reaches the display.
    vec3 q=p+s.N+s.V+s.F0+s.diffuse+vec3(n.w+v.w)+g+e.xyz;
'''
    trace=sub(full,'    emitter=false;','''    emitter=false;
    if(mode==3)return meRadiance(meScene[4u+8u*meScene[1]+12u*meScene[2]]);''')
    trace=sub(trace,'    MeshStencil s=meSurface(nearest,','''    if(mode==4)return meRadiance(meScene[triangles+12u*meScene[2]+(nearest&1u)]);
    MeshStencil s=meSurface(nearest,''')
    reflections=prelude+trace+main+'''
    if(mode==1){imageStore(transport,pixel,sampleIndex,vec4(q,point.w));return;}
    vec3 R=reflect(-s.V,s.N);
    float mirror=0.;
    if(dot(g,R)>0.)mirror=1.-smoothstep(0.,.045*.045,roughness*roughness);
    float blend=0.;
    vec3 spec=vec3(0.);
    if(mode!=2 && roughness<.48 && mirror<1.){
        spec=meGlossyRay(s,side,p,g);
        blend=1.-smoothstep(.12,.48,roughness);
    }
    if(mirror>0.){
        bool emitter;
        uint hint=0u;
        vec3 reflected=meReflection(side,p,R,emitter,hint);
        spec=mix(spec,reflected*meFresnel(s,s.N),mirror);
        blend=1.;
    }
    imageStore(transport,pixel,sampleIndex,vec4(spec,blend));
}
'''
    lighting=sub(full,between(full,'#ifdef GENGINE_MESH_REFLECTIONS\n    if(roughness<.48','    return direct+'),'''
    vec4 secondary=imageLoad(transport,pixel,sampleIndex);
    spec=mix(spec,secondary.xyz,secondary.w);
''')
    lighting=sub(lighting,'        for(int layer=0;','        if(mode!=2)for(int layer=0;')
    lighting=sub(lighting,'float mass=meBoundary(s,L,nl,rad);','float mass=mode==3 ? 0. : meBoundary(s,L,nl,rad);')
    emitters=prelude+lighting+main+'''
    if(mode==1){imageStore(resultImage,pixel,sampleIndex,vec4(q,point.w));return;}
    vec3 color=meEvaluate(s,p,roughness,side)+e.xyz;
    imageStore(resultImage,pixel,sampleIndex,vec4(clamp(color,0.,65504.),1.));
}
'''
    return s,reflections,emitters

def build(tag='replay'):
    assert re.fullmatch('replay[A-Za-z0-9]*',tag)
    out=scratch(tag+'Build',3)
    source=lab/'benchEditorSpecialize'/fragment
    assert sha(source)==read(source.parents[3]/'metadata.json')['fragment']
    frag,reflect,direct=deferred(source.read_text(encoding='utf8'))
    (out/'reflections.comp').write_text(reflect,encoding='utf8')
    (out/'emitters.comp').write_text(direct,encoding='utf8')
    engine=root/'GEngine'
    src=engine/'src/Renderer/FrameSubmission.cpp'
    stage=out/src.name
    text=sub(src.read_text(encoding='utf-8-sig'),'#include <format>','#include <format>\n#include <fstream>\n#include <filesystem>')
    probe=(here/'tile_probe.inl').read_text().replace('$DIR',out.as_posix())
    at='        struct SampleOwners {'
    text=sub(text,at,probe+'\n'+at)
    at='                auto& owners=storage.sampleOwners;'
    text=sub(text,at,'''                const bool replaySurface=desc.highFidelity &&
                    desc.highFidelity->layout==LightmapLayout::EmissiveSurfaceReflections &&
                    target.Width==1920 && target.Height==1080 && target.Samples==4;
                const auto targetFBO=FramebufferDetail::Backend::Name(desc.color.Buffer());
                if(replaySurface && !storage.replay.begin(targetFBO,pass==RenderPass::Opaque))
                    return Error("deferred experiment attachment",Code::Driver);
'''+at)
    at='                if(pass==RenderPass::Opaque)storage.sceneResident.EndFragmentCount();'
    text=sub(text,at,'''                if(replaySurface && !storage.replay.end(targetFBO,
                    FramebufferDetail::Backend::Color(desc.color.Buffer()),pass==RenderPass::Masked))
                    return Error("deferred experiment dispatch",Code::Driver);
'''+at)
    stage.write_bytes(text.encode('utf-8-sig'))
    path=root/'bin-int/Development/Release/GEngine/GEngine.tlog/CL.command.1.tlog'
    compiler=next(x for x in path.read_text(encoding='utf-16').splitlines() if x.startswith('/c ') and x.upper().endswith('FRAMESUBMISSION.CPP'))
    compiler=re.sub(r'/F[od]"[^"]+"','',compiler.rsplit(' ',1)[0])
    compiler+=f' /I"{src.parent}" /Fo"{out}/frame.obj" /Fd"{out}/frame.pdb" "{stage}"'
    (out/'compile.rsp').write_text(compiler+'\n')
    includes=re.findall('<IncludePath>(.*?)\\$\\(IncludePath\\)',(engine/'GEngine.vcxproj').read_text())[0]
    assert '$(' not in includes
    vc=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvars64.bat')
    job=out/'build.cmd'
    lines=[f'@call "{vc}"',f'@set "INCLUDE={includes}%INCLUDE%"',f'cl.exe @"{out}/compile.rsp"',f'cd /d "{root}/GEngineEditor"']
    jobs=[]
    for name,key in [('reviewObserver','Images'),('benchEditor','Bench')]:
        origin=lab/name
        destination=scratch(tag+key,3)
        info=read(origin/'metadata.json')
        assert all(sha(k)==v for k,v in info['inputs'].items())
        exe=destination/'Release/GEngineEditor/GEngineEditor.exe'
        exe.parent.mkdir(parents=True)
        linker=re.sub(r'/(OUT|PDB|IMPLIB):"[^"]+"','',(origin/'link.rsp').read_text(),flags=re.I)
        linker=f'"{out}/frame.obj"\n'+linker+f'\n/OUT:"{exe}" /PDB:"{destination}/replay.pdb" /IMPLIB:"{destination}/replay.lib"'
        (destination/'link.rsp').write_text(linker+'\n')
        lines.append(f'link.exe @"{destination}/link.rsp"')
        jobs.append((origin,destination,info,exe))
    job.write_text('\n@if errorlevel 1 exit /b 1\n'.join(lines)+'\n')
    r=subprocess.run([str(job)],cwd=engine,env=env(out),capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW)
    log=r.stdout+r.stderr
    (out/'build.log').write_bytes(log)
    print(log.decode(errors='replace')[-1800:])
    if r.returncode:raise SystemExit(r.returncode)
    for origin,destination,info,exe in jobs:
        for f in (origin/'Release').rglob('*'):
            if f.is_file() and f.suffix!='.exe':
                dst=destination/f.relative_to(origin)
                dst.parent.mkdir(parents=True,exist_ok=True)
                if dst==destination/fragment:dst.write_bytes(frag.replace('\n','\r\n').encode('utf8'))
                else:os.link(f,dst)
        info['inputs'].update({str(k):sha(k) for k in [src,stage,out/'frame.obj',out/'reflections.comp',out/'emitters.comp',here/'tile_probe.inl',Path(__file__)]})
        info.update(exe=sha(exe),deferred=sha(__file__),base=sha(source),fragment=sha(destination/fragment))
        write(destination/'metadata.json',info)
        print(destination,info['exe'])
if __name__=='__main__':build(*sys.argv[1:])
