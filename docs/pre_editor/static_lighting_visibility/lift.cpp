// Test the short journey from the original face to its solved site.
// Distances are measured against the real surface, not the best fit plane.
#include "geometry.h"
#include <iomanip>
#include <limits>
using U=uint32_t;
struct Sample { glm::vec3 p,n; };
struct Result {
    U index,triangle,other;
    float height,clearance;
    glm::vec3 origin;
};
static_assert(sizeof(Sample)==24&&sizeof(Result)==32);
double intersect(const Triangle& t,V p,V d){
    V u=t[1]-t[0],v=t[2]-t[0],s=p-t[0],b=glm::cross(d,v);
    double a=glm::dot(u,b);
    if(abs(a)<1.e-20)return -1.e10;
    double x=glm::dot(s,b)/a;
    V h=glm::cross(s,u);
    double y=glm::dot(d,h)/a;
    if(x< -1.e-9 || y< -1.e-9 || x+y>1.+1.e-9)return -1.e10;
    return glm::dot(v,h)/a;
}
int main(int argc,char** argv){
    assert(argc==5);
    Geometry g(argv[1]);
    ifstream owners(argv[2],ios::binary),data(argv[3],ios::binary);
    const U count=stoul(argv[4]);
    data.seekg(-streamoff(count)*sizeof(Sample),ios::end);
    assert(data&&data.tellg()>=64&&data.tellg()<4096);
    vector<int> groups(g.tri.size(),-1);
    vector<Sample> samples;
    vector<pair<double,U>> hits;
    vector<Result> records;
    ofstream out("risk.bin",ios::binary);
    int group=0;
    U index=0,unknown=0,passed=0,clip=0,touch=0,possible=0;
    constexpr double margin=.0001;
    while(index<count){
        U header[2];
        owners.read((char*)header,8);
        assert(owners&&header[0]&&header[1]&&header[0]<=count-index&&header[1]<=g.source.size());
        for(U k=0;k<header[1];k++){
            U tri;owners.read((char*)&tri,4);
            assert(tri<g.source.size());
            groups[g.source[tri]]=group;
        }
        samples.resize(header[0]);
        data.read((char*)samples.data(),sizeof(Sample)*samples.size());
        assert(data);
        for(const auto& site:samples){
            const V p(site.p),n=glm::normalize(V(site.n));
            Aabb box;
            box.add(glm::vec3(p+n*(2*margin)));
            box.add(glm::vec3(p-n*(offset+2*margin)));
            box.lo-=.00001f;box.hi+=.00001f;
            double h=10.;
            U anchor=UINT32_MAX;
            hits.clear();
            g.visit(box,[&](int j){
                double z=intersect(g.tri[j],p,-n);
                if(z< -2*margin||z>offset+2*margin)return;
                if(groups[j]==group){
                    if(abs(z-offset)<abs(h-offset)){
                        h=z;
                        anchor=j;
                    }
                }else hits.emplace_back(z,U(j));
            });
            if(anchor==UINT32_MAX||abs(h-offset)>.00012){
                unknown++;
                records.push_back({index,UINT32_MAX,UINT32_MAX,0,0,{}});
            }else{
                double gap=1.e6;
                U blocker=UINT32_MAX;
                V r=p-h*n;
                double eps=max(1.e-6,2.*std::numeric_limits<float>::epsilon()*
                                     max({1.,abs(p.x),abs(p.y),abs(p.z)}));
                for(auto [d,j]:hits){
                    if(h-d>eps&&h-d<gap){
                        gap=h-d;
                        blocker=j;
                    }
                }
                if(gap<=h+margin){
                    // A certificate is still needed over the support face before
                    // using this proposal. Never relocate a near-coincident site
                    // past a blocker merely to keep the original footprint.
                    if(gap<=h-eps)passed++;
                    else if(gap<=h+eps)touch++;
                    else clip++;
                    if(gap*.375>=eps*2)possible++;
                    records.push_back({index,anchor,blocker,float(h),float(gap),glm::vec3(r+n*(gap*.375))});
                }
            }
            index++;
        }
        group++;
        if(records.size()>=8000){emit(out,records);records.clear();}
    }
    emit(out,records);
    assert(owners&&owners.peek()==EOF&&data&&data.peek()==EOF&&out.good());
    ofstream summary("counts.csv");
    summary<<"sites,groups,unknown,passed,touch,clip,possible\n";
    for(auto* f:{static_cast<ostream*>(&cout),static_cast<ostream*>(&summary)})
        *f<<count<<","<<group<<","<<unknown<<","<<passed<<","<<touch<<","<<clip<<","<<possible<<"\n";
    return 0;
}
