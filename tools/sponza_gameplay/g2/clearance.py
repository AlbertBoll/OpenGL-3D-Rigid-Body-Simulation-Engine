"""Recover a representable submicron gap on an axis-aligned planar support."""
from guard import *
import shutil
from place import VIS,TOOLS,G,run
cpp=TOOLS/'secondary.cpp'
frozen=DAY/'native06/native.json'

def preserve(suffix='',reason='10412040'):
    from space import safe,identity,untracked
    a=W/'secondary2'
    b=W/('secondary2-clearance'+suffix)
    assert safe(a)==a and a.parent==b.parent==W and b.resolve()==b and not b.exists()
    assert read(a/'cost.json')['code']==1 and 'no clear point on '+reason in (a/'console.log').read_text()
    untracked([a,b])
    ids={p.relative_to(a).as_posix():[identity(p),sha(p)] for p in a.rglob('*') if p.is_file()}
    assert len(ids)==(8 if suffix else 7) and all(safe(p)==p for p in a.rglob('*'))
    a.rename(b)
    assert all(identity(b/p)==v[0] and sha(b/p)==v[1] for p,v in ids.items())
    write(b/'preserved.json',ids)

def build_tool(key):
    pins=read(frozen)['pins']
    assert all(sha(ROOT/k)==h for k,h in pins.items())
    src=cpp.read_text()
    a='    ofstream exceptions("exceptions.csv");'
    b='            double lift=offset;'
    assert src.count(a)==src.count(b)==1
    src=src.replace(a,a+r'''
    ofstream micro("contact.csv");
    micro.precision(17);
    micro<<"lane,index,gap,height,limit\n";''')
    src=src.replace(b,r'''            // Tangential float spacing can exceed the entire gap. For a
            // flat axis-aligned face the normal coordinate can be much more
            // precise. Work in that coordinate, testing the packed point and
            // the complete segment with a 0.1 nm endpoint tolerance.
            int axis=0;
            if(abs(normal.y)>abs(normal[axis]))axis=1;
            if(abs(normal.z)>abs(normal[axis]))axis=2;
            if(normal[(axis+1)%3]==0 && normal[(axis+2)%3]==0 && abs(p[axis])<.01 &&
                    g.blocked(p,p+normal*1.e-6,1.e-10)){
                V origin=V(glm::vec3(p));
                origin[axis]=p[axis];
                if(g.blocked(origin,origin+normal*1.e-6,1.e-10)){
                    double low=0.,high=1.e-6;
                    for(int j=0;j<30;++j){
                        double mid=.5*(low+high);
                        if(g.blocked(origin,origin+normal*mid,1.e-10))high=mid;
                        else low=mid;
                    }
                    double gap=low-1.e-10;
                    V q=V(glm::vec3(origin+normal*(gap*.38)));
                    double h=glm::dot(q-origin,normal);
                    assert(h>1.e-9 && h<gap*.45 && !g.blocked(origin,q,1.e-10));
                    assert(!g.blocked(p,q,1.e-10));
                    assert(g.blocked(origin,origin+normal*(gap+1.e-9),1.e-10));
                    micro<<lane<<","<<n<<","<<gap<<","<<h<<","<<axis<<"\n";
                    put(positions,Origin{glm::vec3(q),glm::vec3(normal)});
                    put(picks,Pick{lane,resample|n++});
                    continue;
                }
            }
'''+b)
    def prep(p):
        (p/'secondary.cpp').write_text(src)
        cmd=['cl.exe','/nologo','/W3','/O2','/EHsc','/MT','/std:c++20','/fp:precise','/I'+str(build.EXTERNAL),
             '/I'+str(VIS),'secondary.cpp','/Fe:secondary.exe']
        (p/'compile.cmd').write_text('@call "'+str(build.VC)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(cmd)+'\n')
    job(key,[os.environ['ComSpec'],'/d','/c','compile.cmd'],[Path(__file__),cpp,VIS/'geometry.h',frozen,build.VC],before=prep)
    write(W/key/'tool.json',{k:sha(W/key/k) for k in ('secondary.cpp','secondary.exe','compile.cmd')})

def place(key):
    folder=W/key
    assert all(sha(folder/k)==h for k,h in read(folder/'tool.json').items())
    def prep(p):shutil.copyfile(W/'cells/input.txt',p/'input.txt')
    label='secondary2'
    job(label,[folder/'secondary.exe',G/'world.f32',W/'cells'],
        [folder/'tool.json',G/'world.f32',W/'cells/roots.bin',Path(__file__)],before=prep)
    write(W/label/'outputs.json',{p.relative_to(W).as_posix():sha(p) for p in (W/label).iterdir() if p.is_file()})
    print((W/label/'contact.csv').read_text()[:700],flush=True)
    run('outerscan')

if __name__=='__main__':
    if sys.argv[1]=='first':preserve();build_tool('contactbuild01');place('contactbuild01')
    elif sys.argv[1]=='second':preserve('2','10412050');build_tool('contactbuild02');place('contactbuild02')
    elif sys.argv[1]=='build':build_tool(sys.argv[2])
    else:place(sys.argv[2])
