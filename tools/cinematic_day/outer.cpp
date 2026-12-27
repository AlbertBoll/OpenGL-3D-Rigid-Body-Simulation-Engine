// Improve a single GELM fallback when its interior point is buried behind
// a crossing, one-sided solid. GEHF still owns all certified fine hits.
// No view, pixel, material name or radiometric threshold enters this test.
#include "geometry.h"
#include <thread>
#include <atomic>

using U=uint32_t;
struct Site {glm::vec3 p,n;};
struct Pick {U lane,index;};
struct Entry {U lane,barrier; Site tap;};
static_assert(sizeof(Entry)==32 && sizeof(Pick)==8);
constexpr U extra=U(1)<<31;
double maxCoordinate(V p){return max({abs(p.x),abs(p.y),abs(p.z)});}

// Clip the original receiver on its own plane. Never displace the face.
bool outside(const Triangle& t,V point,V axis,double tolerance,V& p){
    V poly[4];
    int count=0;
    V a=t[2];
    double x=glm::dot(axis,a-point);
    for(int i=0;i<3;i++){
        V b=t[i];
        double y=glm::dot(axis,b-point);
        if((x<0 && y>0) || (x>0 && y<0))poly[count++]=a+(b-a)*(x/(x-y));
        if(y>=0.)poly[count++]=b;
        x=y;a=b;
    }
    if(count<3)return false;
    double area=0.;
    p=V(0.);
    for(int k=2;k<count;k++){
        double w=glm::length(glm::cross(poly[k-1]-poly[0],poly[k]-poly[0]));
        area+=w;
        p+=w*(poly[0]+poly[k-1]+poly[k]);
    }
    if(area<1.e-12)return false;
    p/=3.*area;
    return glm::dot(axis,p-point)>tolerance;
}

bool crosses(const Triangle& t,V n,V a,V b,double margin){
    double x=glm::dot(n,a-t[0]),y=glm::dot(n,b-t[0]);
    if(x>=-margin || y<=margin)return false;
    V hit=a+(b-a)*(x/(x-y));
    for(int j=0;j<3;++j){
        V u=t[j],v=t[(j+1)%3];
        if(glm::dot(n,glm::cross(v-u,hit-u))<0.)return false;
    }
    return true;
}

int main(int argc,char** argv){
    assert(argc==4);
    Geometry g(argv[1]);
    vector<unsigned char> solid(g.tri.size());
    ifstream faces("solid.bin",ios::binary);
    faces.read((char*)solid.data(),solid.size());
    assert(faces && faces.peek()==EOF);
    vector<Entry> entries;
    ifstream src(string(argv[2])+"/samples.bin",ios::binary);
    ifstream picks(string(argv[2])+"/direct.bin",ios::binary);
    Pick k{};
    while(picks.read((char*)&k,sizeof(k)))if(k.index&extra){
        assert((k.index&~extra)==entries.size());
        Entry r{k.lane,~0u,{}};
        src.read((char*)&r.tap,sizeof(Site));
        assert(src);entries.push_back(r);
    }
    assert(picks.eof() && src.peek()==EOF && entries.size()==stoul(argv[3]));
    atomic<size_t> next{};
    auto scan=[&]{
        for(size_t i=next.fetch_add(256);i<entries.size();i=next.fetch_add(256)){
            for(auto j=i;j<min(i+256,entries.size());++j){
                Entry& row=entries[j];
                int id=g.source[row.lane/2];
                const auto& t=g.tri[id];
                V n=glm::normalize(t.areaNormal())*(row.lane&1?-1.:1.);
                assert(glm::dot(n,V(row.tap.n))>.99999);
                V old=row.tap.p;
                V origin=old-n*glm::dot(n,old-t[0]);
                double eps=max(4.e-6,4.*numeric_limits<float>::epsilon()*maxCoordinate(old));
                double best=0.;
                Aabb range;range.add(t);
                g.visit(range,[&](int q){
                    if(q==id || !solid[q])return;
                    const auto& wall=g.tri[q];
                    V axis=wall.areaNormal();
                    double area=glm::length(axis);
                    if(!(area>1.e-11))return;
                    axis/=area;
                    if(glm::dot(axis,origin-wall[0])>=-eps || glm::dot(axis,old-wall[0])>=-eps)return;
                    V p;
                    if(!outside(t,wall[0],axis,eps,p) || !crosses(wall,axis,origin,p,eps))return;
                    double d=glm::dot(axis,p-wall[0]);
                    // Prefer a wider front piece. Check the actual rounded
                    // path as well as the intersection on the receiver.
                    if(d<=best)return;
                    for(double h=min(offset,.4*d);h>=eps*.5;h*=.5){
                        V tap=V(glm::vec3(p+n*h));
                        if(glm::dot(tap-p,n)<=2.e-7 || g.blocked(p,tap,1.e-7))continue;
                        if(!crosses(wall,axis,old,tap,0.) || !g.blocked(old,tap,1.e-7))continue;
                        best=d;row.tap.p=glm::vec3(tap);row.barrier=q;
                        break;
                    }
                });
            }
        }
    };
    vector<thread> workers;
    for(int i=0;i<6;++i)workers.emplace_back(scan);
    for(auto& w:workers)w.join();
    ofstream out("outside.bin",ios::binary);
    U count=0;
    for(U i=0;i<entries.size();++i)if(entries[i].barrier!=~0u){
        put(out,i);put(out,entries[i]);++count;
    }
    assert(out);
    cout<<"Fallbacks "<<entries.size()<<" behind an intersecting solid "<<count<<endl;
}
