"""Check actual mesh-light shader addressing and directional decoding.
Synthetic charts include a concave corner, gaps and a separated island."""
from glcap import *
import struct
def word(x):return int(np.asarray(x,'<f4').view('<u4'))
tiles=[(0,0),(1,0),(2,0),(4,0),(0,1),(2,1),(3,1),(0,2),(1,2),(2,2),(1,3)]
tileAt={p:i for i,p in enumerate(tiles)}
width=.125
def chart(n,level):
    count=2+81*len(tiles)
    grid=[0x32564c53,4,0,1,4,1,1,count,n,1,0,0,17,29,33,3*(count+1),
          0x80000000,0,0,0,word(1),0,0,0,word(1),0,word(.5),0,1,0,1,1,1]
    def color(k):return np.asarray([1.,.125+.0625*(k%9),.5-.0625*(k%7)])
    for k in range(n):grid.extend([0,0,word(10000),word(1000),*map(word,color(k)),0])
    compact=level==1 or (level>=2 and n<255)
    codes=256-(level>=2)-n if compact else 0
    if level:grid.extend([[0,0x31434456,0x32434456,0x33434456][level]]+[0xfe00]*codes)
    grid.extend([0x314c5443,2,word(width),8,0,len(tiles)])
    dirs=[(-1,0),(1,0),(0,-1),(0,1),(-1,-1),(1,-1),(-1,1),(1,1)]
    for x,y in tiles:
        flags=sum(1<<i for i,(dx,dy) in enumerate(dirs) if (x+dx,y+dy) in tileAt)
        grid.extend([x+(y<<16),flags])
    data=[];links=bytearray();energy=[]
    for index in range(count):
        data.extend([len(links) if compact else len(links)//4,0,0])
        # Three ordered lights including the final permitted ordinal.
        # All are centered far along +Z to isolate reconstruction.
        q=0
        first=0;pair=[]
        for j,k in enumerate((0,1+(index%(n-2)),n-1)):
            m=level>=2 and (index+j)%3==1
            tinted=level==3 and (index+j)%5<3
            rgb=[index%255,255,(index+7*j)%256]
            w=254 if not j else 1+(index*3+j*13)%255
            fraction=(w/255.)**2
            if compact:
                if tinted:links.extend([255,128,*rgb])
                if m:links.extend([255,7,243,252])
                if not j:links.append(0)
                else:links.extend([codes+k-first,w])
            elif n<=256 and not level:pair.append(k+(w<<8))
            else:
                links.extend(struct.pack('<If',k,fraction))
                if level:links.extend(struct.pack('<I',0x1fcf307 if m else 0))
                if level==3:links.extend([*rgb,0] if tinted else [0]*4)
            first=k+1
            full=1.-np.sqrt(.99)
            cap=full*fraction
            cosine=1-4/127*np.sqrt(2*full) if m else 1-.5*cap
            q=q+2*cap*cosine*(np.asarray(rgb)/255 if tinted else color(k))
        if pair:links.extend(struct.pack('<4H',*pair,0))
        energy.append(q)
    data.extend([len(links) if compact else len(links)//4,0,0])
    links.extend(bytes((-len(links))%4))
    data.extend(np.frombuffer(links,'<u4'))
    grid[10]=len(grid);grid[2]=grid[11]=len(grid)+len(data)
    return np.array(grid,'<u4'),np.array(data,'<u4'),np.array(energy)
def weights(positions):
    result=np.zeros((len(positions),6),'f')
    ids=np.zeros(result.shape,'i')
    for j,(px,py,_,_) in enumerate(positions):
        base=np.array([1.-px,px])
        ids[j,1]=1;result[j,:2]=base
        x,y=np.array([px,py])/width
        key=int(x),int(y)
        if key not in tileAt:continue
        f=(x-key[0])*8;g=(y-key[1])*8
        def fade(t):
            b=min(1,min(t,8-t)*.5)
            return b*b*(3-2*b)
        dx=1 if f>4 else -1;dy=1 if g>4 else -1
        after=lambda a,b:(key[0]+a,key[1]+b) in tileAt
        t=(1 if after(dx,0) else fade(f))*(1 if after(0,dy) else fade(g))
        if not after(dx,dy):t*=1-(1-fade(f))*(1-fade(g))
        first=2+81*tileAt[key]+int(f)+9*int(g)
        ids[j,2:]=[first,first+1,first+9,first+10]
        u=f%1;v=g%1
        result[j,:2]*=1-t
        result[j,2:]=np.array([(1-u)*(1-v),u*(1-v),(1-u)*v,u*v])*t
    return ids,result
def run(tag,file):
    out=scratch(tag)
    path=(root/file).resolve()
    assert path.is_relative_to(root)
    src=path.read_text()
    unit=src[src.index('const float PI'):src.index('vec3 getNormalFromMap')].split('#ifndef GENGINE_MESH_COMPUTE')[0]
    body=src[src.index('// Mesh emitters use'):src.index('\n#endif\n\nvoid main()',src.index('// Mesh emitters use'))]
    body=body.replace('gl_PrimitiveID','0').replace('gl_FrontFacing','true')
    shader="""#version 460 core
layout(local_size_x=32) in;
layout(std430,binding=1) readonly buffer Points{vec4 points[];};
layout(std430,binding=2) writeonly buffer Result{vec4 energy[];};
struct DirectSurface {vec3 N,V,F0,diffuse;float alphaSquared,ndotV,smithViewRoot;};
const vec3 geSunPlane=vec3(0,0,1);
const uint geLightmapFirst=0u;
const uint geLightmapWords[3]=uint[3](1u,1u,3u);
"""+unit+body+"""
void main(){
    uint i=gl_GlobalInvocationID.x;
    if(i>=points.length())return;
    vec3 N=vec3(0,0,1);
    DirectSurface surface=DirectSurface(N,N,vec3(0),vec3(1./PI),.2,1.,1.);
    energy[i]=vec4(meEvaluate(surface,points[i].xyz,.6),1.);
}"""
    (out/'used.comp').write_text(shader)
    v=np.mgrid[:165,:135].reshape(2,-1).T
    positions=np.zeros((len(v),4),'<f')
    positions[:,:2]=v/(32/width)
    ids,w=weights(positions)
    free,sdl,ctx,window,fn,driver,gpu=context()
    scores=[]
    try:
        for version,n in [(0,132),(0,256),(0,257),(1,132)]+[(v,n) for v in (2,3) for n in (132,254,255,256,257,1024)]:
            a,b,energy=chart(n,version)
            ref=(energy[ids]*w[:,:,None]).sum(1)
            output=np.zeros_like(positions)
            execute(fn,shader,{9:a,10:b,1:positions,2:output},len(output))
            error=np.abs(output[:,:3]-ref)
            assert np.all(output[:,3]==1)
            row=dict(format=version,lights=n,MAE=error.mean(),peak=error.max(),tests=len(w))
            scores.append(row)
            print(row,flush=True)
    finally:
        sdl.SDL_GL_DeleteContext(ctx);sdl.SDL_DestroyWindow(window);sdl.SDL_Quit()
    write(out/'result.json',dict(gpu=gpu,driver=driver,sha=sha(path),free=free,checks=scores))
    assert all(r['peak']<1.e-6 for r in scores)
if __name__=='__main__':run(*sys.argv[1:])
