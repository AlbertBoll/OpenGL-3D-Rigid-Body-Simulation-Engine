// Locate primary rays whose first obstruction the 100 um near clip could omit.
// No colour, view or screen-space input. Include both sides and all offscreen
// geometry. Keep a small margin for FP32 positions in Cycles and in the mesh.
#include "geometry.h"
#include <thread>
#include <atomic>

struct Site {glm::vec3 p,n;};
static_assert(sizeof(Site)==24);
constexpr double radius=.000104;

bool possible(const Triangle& t,V p,V axis){
    V a=t[0]-p,b=t[1]-p,c=t[2]-p;
    if(max({glm::dot(a,axis),glm::dot(b,axis),glm::dot(c,axis)}) < -4.e-6)return false;
    V n=glm::cross(b-a,c-a);
    double d=glm::dot(a,n),n2=glm::dot(n,n);
    if(n2==0. || d*d>radius*radius*n2)return false;
    if(glm::dot(glm::cross(a,b),n)>=0. &&
       glm::dot(glm::cross(b,c),n)>=0. &&
       glm::dot(glm::cross(c,a),n)>=0.)return true;
    auto edge=[](V a,V b){
        V v=b-a;
        V x=a-v*clamp(glm::dot(a,v)/glm::dot(v,v),0.,1.);
        return glm::dot(x,x)<=radius*radius;
    };
    return edge(a,b)||edge(b,c)||edge(c,a);
}

int main(int argc,char** argv){
    assert(argc==8);
    Geometry g(argv[1]);
    for(int k=2;k<argc;k+=2){
        ifstream f(argv[k],ios::binary);
        uint32_t count=stoul(argv[k+1]);
        f.seekg(-streamoff(count)*sizeof(Site),ios::end);
        assert(f&&f.tellg()>=64&&f.tellg()<4096);
        vector<Site> sites(count);
        f.read((char*)sites.data(),streamsize(sites.size()*sizeof(Site)));
        assert(f&&f.peek()==EOF);
        vector<uint32_t> hit(count,~0u);
        atomic<uint32_t> next{};
        auto test=[&]{
            for(uint32_t i=next.fetch_add(1024);i<count;i=next.fetch_add(1024)){
                for(auto j=i;j<min(i+1024,count);j++){
                    const auto& s=sites[j];
                    Aabb box;
                    box.lo=s.p-glm::vec3(.000107f);
                    box.hi=s.p+glm::vec3(.000107f);
                    g.visit(box,[&](int id){
                        if(hit[j]==~0u&&possible(g.tri[id],s.p,s.n))hit[j]=id;
                    });
                }
            }
        };
        vector<thread> workers;
        for(int i=0;i<6;i++)workers.emplace_back(test);
        for(auto& worker:workers)worker.join();
        ofstream out("contact"+to_string(k/2-1)+".bin",ios::binary);
        uint32_t selected=0;
        for(uint32_t i=0;i<count;++i)if(hit[i]!=~0u){
            put(out,i);put(out,hit[i]);selected++;
        }
        out.close();assert(out);
        cout<<argv[k]<<" "<<count<<" selected "<<selected<<endl;
    }
}
