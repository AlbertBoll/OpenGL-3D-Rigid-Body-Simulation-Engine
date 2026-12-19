"""Run the actual GLSL lobe in a hidden 4.6 core context against offline quadrature.
No engine or project resources are changed. Use a clean board.
"""
from paths import *
import numpy as np
import ctypes as c
import subprocess
P,U,I,L,F,S=c.c_void_p,c.c_uint,c.c_int,c.c_ssize_t,c.c_float,c.c_char_p
def context():
    free=int(subprocess.check_output(['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits'],creationflags=subprocess.CREATE_NO_WINDOW).splitlines()[0])
    assert free>=3072
    dll=editor.parent/'SDL2.dll'
    sdl=c.CDLL(str(dll))
    sdl.SDL_CreateWindow.restype=P
    sdl.SDL_GL_CreateContext.restype=P
    sdl.SDL_GL_GetProcAddress.restype=P
    assert sdl.SDL_Init(32)==0
    for k,v in [(17,4),(18,6),(21,1)]:assert sdl.SDL_GL_SetAttribute(k,v)==0
    window=P(sdl.SDL_CreateWindow(b'Aperture measurement',0,0,16,16,10))
    assert window
    ctx=P(sdl.SDL_GL_CreateContext(window));assert ctx
    def fn(name,res,*args):
        address=sdl.SDL_GL_GetProcAddress(name.encode('ascii'))
        assert address,name
        return c.WINFUNCTYPE(res,*args)(address)
    get=fn('glGetString',S,U)
    driver=get(0x1f02).decode()
    gpu=get(0x1f01).decode()
    assert 'NVIDIA' in driver and 'RTX 3070' in gpu
    return free,sdl,ctx,window,fn,driver,gpu
def execute(fn,shader,buffers,n):
    result=buffers[2]
    source=S(shader.encode())
    program=fn('glCreateShaderProgramv',U,U,I,P)(0x91b9,1,c.byref(source))
    status=I()
    fn('glGetProgramiv',None,U,U,P)(program,0x8b82,c.byref(status))
    buf=c.create_string_buffer(8192)
    fn('glGetProgramInfoLog',None,U,I,P,P)(program,len(buf),None,buf)
    if buf.value:print(buf.value)
    assert status.value
    names=(U*len(buffers))()
    fn('glCreateBuffers',None,I,P)(len(buffers),names)
    for slot,(j,x) in enumerate(buffers.items()):
        fn('glNamedBufferStorage',None,U,L,P,U)(names[slot],x.nbytes,x.ctypes.data,0)
        fn('glBindBufferBase',None,U,U,U)(0x90d2,j,names[slot])
    fn('glUseProgram',None,U)(program)
    fn('glDispatchCompute',None,U,U,U)((n+31)//32,1,1)
    fn('glMemoryBarrier',None,U)(0x200)
    fn('glGetNamedBufferSubData',None,U,L,L,P)(names[list(buffers).index(2)],0,result.nbytes,result.ctypes.data)
    fn('glUseProgram',None,U)(0)
    fn('glDeleteBuffers',None,I,P)(len(buffers),names)
    fn('glDeleteProgram',None,U)(program)
    assert not fn('glGetError',U)() and np.isfinite(result).all()
def bench(label,file):
    out=scratch(label)
    free,sdl,ctx,window,fn,driver,gpu=context()
    obs=read(lab/'aperture/study.json')['data']
    n=len(obs)
    geo=np.zeros(16+8*n,'<f4')
    geo.view('u4')[14]=16
    v=np.zeros((n,4),'<f4')
    for i,q in enumerate(obs):
        a,b=q['view'],q['azimuth']
        V=np.array([np.sin(a),0,np.cos(a)])
        R=np.array([-V[0],0,V[2]])
        t=np.array([V[2]*np.cos(b),np.sin(b),V[0]*np.cos(b)])
        Ldir=R*np.cos(q['delta'])+t*np.sin(q['delta'])
        geo[16+8*i:24+8*i]=[*Ldir,np.sin(q['theta']),1.,1.,1.,0.]
        v[i]=[*V,q['r']**4]
    result=np.zeros((n,4),'<f4')
    path=(root/file).resolve()
    assert path.is_relative_to(root)
    frag=path.read_text()
    unit=frag[frag.index('const float PI'):frag.index('vec3 getNormalFromMap')].split('#ifndef GENGINE_MESH_COMPUTE')[0]
    start=frag.index('vec3 meVector(uint')
    vector=frag[start:frag.index('vec3 meRadiance',start)]
    first=next(k for k in ('float meEdge(', 'vec3 meSource(') if k in frag)
    # Extract the actual finite source integrand without visibility decoding or ray queries.
    stop=frag.index('\n}',frag.index('vec3 meSource('))+2
    code=frag[frag.index(first):stop]+'\n'
    shader="""#version 460 core
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Geometry{uint meGeometry[];};
layout(std430,binding=1) readonly buffer Parameters{vec4 views[];};
layout(std430,binding=2) writeonly buffer Result{vec4 integral[];};
struct DirectSurface {vec3 N,V,F0,diffuse;float alphaSquared,ndotV,smithViewRoot;};
"""+unit+vector+code+"""
void main(){
    uint i=gl_GlobalInvocationID.x;
    if(i>=views.length())return;
    vec4 v=views[i];
    DirectSurface s=DirectSurface(vec3(0,0,1),v.xyz,vec3(.04),vec3(0),v.w,v.z,sqrt(v.w+(1.-v.w)*v.z*v.z));
    vec3 r=meSource(s,vec3(0),i,1.,1.);
    integral[i]=vec4(r,1);
}"""
    if 'float specularWeight,uint correction,uint tint)' in code:
        shader=shader.replace('meSource(s,vec3(0),i,1.,1.)','meSource(s,vec3(0),i,1.,1.,0u,0u)')
    elif 'float specularWeight,uint correction)' in code:
        shader=shader.replace('meSource(s,vec3(0),i,1.,1.)','meSource(s,vec3(0),i,1.,1.,0u)')
    (out/'used.comp').write_text(shader)
    execute(fn,shader,{0:geo,1:v,2:result},n)
    assert (result[:,3]==1).all()
    sdl.SDL_GL_DeleteContext(ctx);sdl.SDL_DestroyWindow(window);sdl.SDL_Quit()
    ref=np.array([r['quadrature'] for r in obs])
    delta=np.abs(result[:,0]-ref)
    scores={}
    for key,test in [('all',lambda p:True),('shiny',lambda p:p['r']<.5),('broad',lambda p:p['r']>=.5),
                     ('front',lambda p:p['view']<.55),('grazing',lambda p:p['view']>1),('partial',lambda p:p['cosine']<np.sin(p['theta']))]:
        ids=np.array([test(p) for p in obs])
        scores[key]=dict(n=int(ids.sum()),relativeL1=delta[ids].sum()/ref[ids].sum(),maxError=delta[ids].max(),mae=delta[ids].mean(),
                         bias=(result[ids,0]-ref[ids]).sum()/ref[ids].sum(),rmse=np.sqrt((delta[ids]**2).mean()))
        print(key,scores[key])
    write(out/'result.json',dict(free=free,gpu=gpu,driver=driver,shader=path,sha=sha(path),samples=n,scores=scores,result=result[:,0]))
if __name__=='__main__':bench(*sys.argv[1:])
