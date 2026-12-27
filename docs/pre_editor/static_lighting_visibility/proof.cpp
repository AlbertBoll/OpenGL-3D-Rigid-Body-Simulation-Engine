// Verify a continuum of interpolation links against the original opaque
// triangles. Test the convex hull of the receiver and each separate site
// extruded over their plane height difference. A conservative rejection is OK.
#include "geometry.h"
#include <thread>
#include <atomic>
#include <sstream>
#include <random>
struct Plane {V o,n,u,v; Q size;};
struct Site {glm::vec2 uv;glm::vec3 p,n;unsigned flags;};
using Face=array<int,3>;
using TapFlags=array<unsigned char,3>;
struct Panel {
    int id,start,count,first,num;
    Plane frame;
    int valid=0,fail=0,samples=0,prior=0,after=0,survivors=0,links=0,disagree=0;
    double area=0,dropped=0,worst=0,priorMass=0,afterMass=0;
};
double wedge(Q a,Q b){return a.x*b.y-a.y*b.x;}
struct Vertex{Q xy;double z;};
// Clip to a half-space, retaining the intersection endpoints even when
// the interval is just a segment (the common in-plane case).
template<class Fn> int cut(Vertex* a,int n,Vertex* b,Fn dist){
    int k=0;
    if(!n)return 0;
    int p=n-1;
    double s=dist(a[p]);
    for(int j=0;j<n;++j){
        double t=dist(a[j]);
        if((s<0)!=(t<0)){
            double f=s/(s-t);
            b[k++]={a[p].xy+f*(a[j].xy-a[p].xy),a[p].z+f*(a[j].z-a[p].z)};
        }
        if(t>=0)b[k++]=a[j];
        s=t;p=j;
    }
    return k;
}
struct Hull {
    Q a[5],b[5];
    int n=0;
    double z0,z1;
    Hull(const Q* tri,Vertex tap){
        // The base is CCW. Construct the hull with an extra point. Avoid
        // hull edges shorter than roundoff at coincident inserted points.
        array<Q,4> pts{tri[0],tri[1],tri[2],tap.xy};
        sort(pts.begin(),pts.end(),[](Q u,Q v){return u.x==v.x?u.y<v.y:u.x<v.x;});
        Q w[10];
        for(int i=0;i<4;++i){
            while(n>1&&wedge(w[n-1]-w[n-2],pts[i]-w[n-2])<=0)--n;
            w[n++]=pts[i];
        }
        int k=n;
        for(int i=2;i>=0;--i){
            while(n>k&&wedge(w[n-1]-w[n-2],pts[i]-w[n-2])<=0)--n;
            w[n++]=pts[i];
        }
        --n;
        assert(n>=3&&n<=4);
        for(int i=0;i<n;i++){
            a[i]=w[i];
            b[i]=glm::normalize(w[i+1]-w[i]);
        }
        z0=min(0.,tap.z)-1.e-10;
        z1=max(0.,tap.z)+1.e-10;
    }
    bool blocked(const Vertex* abc)const{
        Vertex x[16],y[16];copy_n(abc,3,x);
        int count=cut(x,3,y,[&](Vertex v){return v.z-z0;});
        if(!count)return false;
        count=cut(y,count,x,[&](Vertex v){return z1-v.z;});
        for(int i=0;i<n&&count;i++){
            count=cut((i%2?y:x),count,(i%2?x:y),[&](Vertex v){
                return wedge(b[i],v.xy-a[i])-1.e-6;
            });
        }
        return count!=0;
    }
};
template<class T>vector<T> load(string name){
    ifstream f(name,ios::binary|ios::ate);
    assert(f&&size_t(f.tellg())%sizeof(T)==0);
    vector<T> v(size_t(f.tellg())/sizeof(T));
    f.seekg(0);f.read((char*)v.data(),v.size()*sizeof(T));
    assert(f);return v;
}
int main(int argc,char** argv){
    assert(argc==4);
    Geometry g(argv[1]);
    const string dir=argv[3];
    const auto sites=load<Site>(dir+"/sites.bin");
    const auto tris=load<Face>(dir+"/faces.bin");
    vector<TapFlags> flags(tris.size());
    vector<Panel> panels;
    ifstream csv(dir+"/summary.csv");
    ifstream planes(argv[2],ios::binary);
    string line;
    getline(csv,line);
    int cur=-1;
    while(getline(csv,line)){
        replace(line.begin(),line.end(),',',' ');
        istringstream in(line);
        auto& r=panels.emplace_back();
        in>>r.id>>r.start>>r.count>>r.first>>r.num;
        assert(in&&r.id>cur);
        while(cur<r.id){
            int hdr[4];
            planes.read((char*)hdr,16);
            planes.seekg(8,ios::cur);
            planes.read((char*)&r.frame,sizeof(Plane));
            planes.seekg(hdr[0]*8LL+hdr[1]*32LL,ios::cur);
            ++cur;
            assert(planes);
        }
    }
    assert(!panels.empty()&&panels.back().first+panels.back().num==tris.size());
    atomic_size_t current=0;
    vector<thread> workers;
    for(int w=0;w<3;++w)workers.emplace_back([&](){
        for(size_t h=current++;h<panels.size();h=current++){
            auto& desc=panels[h];
            auto& frame=desc.frame;
            V o=frame.o+frame.n*offset;
            auto local=[&](V p)->Vertex{
                V d=p-o;
                return {{glm::dot(d,frame.u),glm::dot(d,frame.v)},glm::dot(d,frame.n)};
            };
            auto lift=[&](Q v){return o+frame.u*v.x+frame.v*v.y;};
            mt19937 gen(5781619+desc.id);
            uniform_real_distribution<double> rand(0.,1.);
            for(int i=desc.first;i<desc.first+desc.num;++i){
                Face f=tris[i];
                if(f[0]<0)continue;
                Q abc[3];V pos[3];
                Aabb box;
                for(int j=0;j<3;++j){
                    abc[j]=sites[f[j]].uv;
                    pos[j]=sites[f[j]].p;
                    box.add(glm::vec3(pos[j]));box.add(glm::vec3(lift(abc[j])));
                }
                box.lo-=glm::vec3(.0001f);box.hi+=glm::vec3(.0001f);
                double area=wedge(abc[1]-abc[0],abc[2]-abc[0])*.5;
                assert(area>0);
                Hull hull[3]={{abc,local(pos[0])},{abc,local(pos[1])},{abc,local(pos[2])}};
                auto& bad=flags[i];
                g.visit(box,[&](int id){
                    auto& m=g.tri[id];
                    Vertex t[3]={local(m[0]),local(m[1]),local(m[2])};
                    auto lo=min({t[0].z,t[1].z,t[2].z}),hi=max({t[0].z,t[1].z,t[2].z});
                    for(int j=0;j<3;++j){
                        if(bad[j]||lo>hull[j].z1||hi<hull[j].z0)continue;
                        if(hull[j].blocked(t))bad[j]=1;
                    }
                });
                desc.valid++;desc.area+=area;
                bool deny=bad[0]||bad[1]||bad[2];
                if(deny){desc.fail++;desc.dropped+=area;}
                // Independent of the centroid, sector probes and quasi-random
                // generation check. Include a point close to an arbitrary edge.
                for(int k=0;k<2;k++){
                    double a=rand(gen),b=rand(gen);
                    if(a+b>1){a=1-a;b=1-b;}
                    V bary(1.-a-b,a,b);
                    if(k==1){
                        int e=int(gen()%3);
                        bary[e]=.0001+.0099*rand(gen);
                        bary[(e+1)%3]=rand(gen)*(1-bary[e]);
                        bary[(e+2)%3]=1-bary[e]-bary[(e+1)%3];
                    }
                    V p=lift(abc[0]*bary.x+abc[1]*bary.y+abc[2]*bary.z);
                    double mass=0,remaining=0;
                    for(int j=0;j<3;++j){
                        if(!g.blocked(p,pos[j]))continue;
                        mass+=bary[j];desc.links++;
                        if(!bad[j]){remaining+=bary[j];desc.disagree++;}
                    }
                    desc.samples++;desc.priorMass+=mass;desc.prior+=mass>.01;
                    if(!deny){
                        desc.afterMass+=remaining;desc.after+=remaining>.01;desc.survivors++;
                        desc.worst=max(desc.worst,remaining);
                    }
                }
            }
        }
    });
    for(auto& t:workers)t.join();
    ofstream stats("proof.csv"),data("flags.bin",ios::binary);
    stats.precision(15);
    stats<<"sheet,valid,area,rejected,lost,samples,links,priorMass,priorOver1pct,disagreed,kept,afterMass,afterOver1pct,worst\n";
    for(const auto& z:panels)
        stats<<z.id<<','<<z.valid<<','<<z.area<<','<<z.fail<<','<<z.dropped<<','<<z.samples<<','<<z.links<<','<<z.priorMass<<','
             <<z.prior<<','<<z.disagree<<','<<z.survivors<<','<<z.afterMass<<','<<z.after<<','<<z.worst<<'\n';
    emit(data,flags);
    return stats&&data?0:1;
}
