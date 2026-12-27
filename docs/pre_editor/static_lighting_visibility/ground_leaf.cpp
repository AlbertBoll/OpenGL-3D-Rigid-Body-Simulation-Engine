// Recreate each receiver piece from the packed world-space clipping
// planes. Re-test the volume from the true face to its one solved site.
#include "ground.inl"
struct Root { U lane,code,n,cuts,why; };
struct Split { glm::vec3 n;float d;U left,right; };
struct Origin { glm::vec3 point,normal; };
static_assert(sizeof(Root)==20&&sizeof(Split)==24&&sizeof(Origin)==24);
using Poly=vector<V>;
constexpr U isSite=0x80000000u,physical=0x40000000u;
Poly half(const Poly& src,const Split& plane,double side){
    Poly out;
    if(src.empty())return out;
    V old=src.back();
    auto dist=[&](V p){return (glm::dot(p,V(plane.n))-plane.d)*side;};
    double a=dist(old);
    for(V v:src){
        double b=dist(v);
        if((a>0&&b<0)||(a<0&&b>0))out.push_back(old+(v-old)*(a/(a-b)));
        if(b>=0.)out.push_back(v);
        old=v;a=b;
    }
    return out;
}
int main(int argc,char** argv){
    assert(argc==4||argc==5);
    Geometry g(argv[1]);
    string dir=argv[2];
    auto roots=load<Root>(dir+"/roots.bin");
    auto nodes=load<Split>(dir+"/nodes.bin");
    auto sites=load<Origin>(dir+"/sites.bin");
    Eligibility eligible(int(sites.size()),argv[3]);
    vector<array<B,2>> state(sites.size(),{miss,miss});
    vector<int> all;
    vector<array<B,2>> prior;
    if(argc==5){
        prior=load<array<B,2>>(argv[4]);
        assert(prior.size()==sites.size());
    }
    Counters count;
    U next=0,start=0;
    for(const Root& root:roots){
        if(!root.code){assert(!root.n);continue;}
        int owner=g.source.at(root.lane/2);
        const auto& tri=g.tri[owner];
        int side=root.lane&1;
        V normal=glm::normalize(tri.areaNormal())*(side?-1.:1.);
        V u=glm::normalize(tri[1+side]-tri[0]);
        Basis frame{tri[0],u,glm::cross(normal,u),normal};
        frame.include(tri);
        Test test{g,all,frame,owner,count,eligible,prior.empty()?nullptr:prior.data()};
        auto walk=[&](auto&& self,U code,const Poly& p,int depth)->void{
            if(!code)return;
            assert(depth<=30);
            if(!(code&isSite)){
                U id=(code&~physical)-1u;
                assert(id==next++);
                auto& cut=nodes.at(id);
                self(self,cut.left,half(p,cut,-1.),depth+1);
                self(self,cut.right,half(p,cut,1.),depth+1);
                return;
            }
            U id=code&~isSite;
            assert(id==start++);
            if(p.size()<3)return;
            Q xy[38];
            int n=0;
            for(V v:p){
                Q q=frame.flat(v).xy;
                if(n&&glm::length(xy[n-1]-q)<1.e-12)continue;
                assert(n<37);
                xy[n++]=q;
            }
            if(n>2&&glm::length(xy[n-1]-xy[0])<1.e-12)n--;
            if(n<3)return;
            double area=0.;
            for(int j=1;j<n-1;j++)area+=.5*wedge(xy[j]-xy[0],xy[j+1]-xy[0]);
            if(area<=1.e-14)return;
            V tap(sites.at(id).point);
            assert(glm::dot(normal,V(sites[id].normal))>.999);
            state[id]=test.certify(xy,n,&id,&tap,1,0,area);
        };
        U old=start;
        walk(walk,root.code,Poly{tri[0],tri[1+side],tri[2-side]},0);
        assert(start==old+root.n);
    }
    assert(next==nodes.size()&&start==sites.size());
    result(count,eligible,state);
}
