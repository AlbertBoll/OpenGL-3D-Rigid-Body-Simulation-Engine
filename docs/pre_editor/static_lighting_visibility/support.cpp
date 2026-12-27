// Build independent incident sites per vertex sector, and verify their use against
// the unsimplified scene BVH. No color, view or texture enters site generation.
#include "geometry.h"
#include <map>
#include <set>
#include <thread>
#include <atomic>
using Face=array<int,3>;
using Edge=pair<int,int>;
template<class T>void pull(ifstream& f,T& t){f.read((char*)&t,sizeof(t));assert(f);}
template<class T>void pullv(ifstream& f,vector<T>& v,int n){v.resize(n);if(n)f.read((char*)v.data(),size_t(n)*sizeof(T));assert(f);}
struct Frame{
    V origin,n,u,v;
    Q size;
    V lift(Q p)const{return origin+u*p.x+v*p.y+n*offset;}
};
struct Mesh{
    int id;
    Frame frame;
    vector<glm::vec2> uv;
    vector<Face> faces;
    vector<array<int,2>> cuts;
};
struct Site{
    glm::vec2 knot;
    glm::vec3 origin;
    glm::vec3 normal;
    unsigned flags;
};
struct SiteMesh{
    vector<Site> sites;
    vector<Face> faces;
    int failed=0,split=0,extra=0,bad=0;
    double lostArea=0;
};
struct Join {
    vector<int> p;
    Join(int n):p(n){iota(p.begin(),p.end(),0);}
    int find(int i){int r=i;while(p[r]!=r)r=p[r];while(i!=r){int j=p[i];p[i]=r;i=j;}return r;}
    void link(int i,int j){i=find(i);j=find(j);if(i!=j)p[j]=i;}
};
struct Fan{
    int site=-1;
    double angle=-1.;
    Q best{},weighted{};
    bool boundary=false,cut=false;
};
double cross2(Q a,Q b){return a.x*b.y-a.y*b.x;}
SiteMesh build(const Geometry& g,const Mesh& m){
    SiteMesh result;
    auto& pos=m.uv;
    auto& out=result.sites;
    auto& dst=result.faces;
    auto& frame=m.frame;
    int count=int(m.faces.size());
    Join group(3*count);
    // Disjoint fans around one XY vertex. No adjacency through a constrained edge.
    map<Edge,int> half;
    set<Edge> barriers;
    for(auto e:m.cuts)barriers.emplace(min(e[0],e[1]),max(e[0],e[1]));
    vector<int> components(pos.size());
    vector<Fan> fans(3*count);
    vector<unsigned> ends(3*count);
    for(int i=0;i<count;++i){
        auto f=m.faces[i];
        for(int j=0;j<3;++j){
            int a=f[j],b=f[(j+1)%3],k=3*i+j,h=3*i+(j+1)%3;
            Edge e={min(a,b),max(a,b)};
            if(barriers.contains(e)){ends[k]|=3;ends[h]|=3;continue;}
            auto it=half.find({b,a});
            if(it==half.end()){half[{a,b}]=k;continue;}
            int z=it->second;
            group.link(k,3*(z/3)+(z+1)%3);group.link(h,z);
            half.erase(it);
        }
    }
    for(auto [key,k]:half){ends[k]|=1;ends[3*(k/3)+(k+1)%3]|=1;}
    for(int i=0;i<count;++i){
        auto f=m.faces[i];
        for(int j=0;j<3;++j){
            int k=3*i+j;
            auto& fan=fans[group.find(k)];
            Q p=pos[f[j]],e=Q(pos[f[(j+1)%3]])-p,h=Q(pos[f[(j+2)%3]])-p;
            const double a=atan2(abs(cross2(e,h)),glm::dot(e,h));
            // Stay in the local wedge, with respect to both short adjacent edges.
            const Q u=glm::normalize(e),v=glm::normalize(h);
            const double radius=min({.004,glm::length(e)*.22,glm::length(h)*.22});
            if(a>fan.angle){fan.angle=a;fan.best=(u+v)*(.5*radius);}
            fan.weighted+=(u+v)*a;
            fan.boundary|=ends[k]!=0;
            fan.cut|=(ends[k]&2)!=0;
        }
    }
    for(int i=0;i<count;++i){
        auto f=m.faces[i];
        Face z{};
        for(int j=0;j<3;++j){
            auto& fan=fans[group.find(i*3+j)];
            int index=f[j];
            if(fan.site<0){
                Q p=pos[index];
                Q delta=fan.boundary?fan.best:Q(0.);
                // An interior flat sheet samples its vertex. At a partition, each
                // sector takes a distinct inset on its own side, never across it.
                fan.site=int(out.size());
                out.push_back({p,frame.lift(p+delta),frame.n,unsigned(fan.boundary)+2u*unsigned(fan.cut)});
                if(components[index]++)result.split++;
            }
            z[j]=fan.site;
        }
        dst.push_back(z);
    }
    // Reject a crossing before interpolation. If a shared vertex is visible
    // only from part of its fan, allocate a separate inward sample for this
    // triangle. Unresolved facets must not use a best-effort projection.
    for(int i=0;i<count;++i){
        auto& f=dst[i];
        Q p[3]={out[f[0]].knot,out[f[1]].knot,out[f[2]].knot};
        const Q center=(p[0]+p[1]+p[2])/3.;
        const double twiceArea=abs(cross2(p[1]-p[0],p[2]-p[0]));
        bool valid=twiceArea>1.e-10;
        V witnesses[4]={frame.lift(center),frame.lift(glm::mix(p[0],center,.075)),
                         frame.lift(glm::mix(p[1],center,.075)),frame.lift(glm::mix(p[2],center,.075))};
        for(int j=0;j<3&&valid;++j){
            auto clear=[&](V o){
                for(V q:witnesses)if(g.blocked(q,o,2.e-6))return false;
                return true;
            };
            if(clear(out[f[j]].origin))continue;
            result.failed++;
            const double radius=glm::length(center-p[j]);
            auto origin=glm::vec3(frame.lift(glm::mix(p[j],center,min(.5,.004/max(1.e-9,radius)))));
            if(!clear(origin)){valid=false;break;}
            f[j]=int(out.size());
            out.push_back({p[j],origin,frame.n,7u});
            result.extra++;
        }
        if(!valid){result.bad++;result.lostArea+=twiceArea/2.;f={-1,-1,-1};}
    }
    // Independent locations on every facet, including the first and last
    // two percent of each axis. Count a single blocked contributor as a miss.
    for(int i=0;i<count;++i){
        auto& f=dst[i];if(f[0]<0)continue;
        Q a=out[f[0]].knot,b=out[f[1]].knot,c=out[f[2]].knot;
        double u=fmod((i+1)*.7548776662466927,.99999999);
        double v=fmod((i+1)*.5698402909980532,.99999999);
        if(u+v>1){u=1-u;v=1-v;}
        V hold=frame.lift(a+(b-a)*u+(c-a)*v);
        for(int j=0;j<3;++j)if(g.blocked(hold,V(out[f[j]].origin),1.e-6)){
            result.bad++;result.lostArea+=abs(cross2(b-a,c-a))/2.;f={-1,-1,-1};break;
        }
    }
    return result;
}
int main(int argc,char** argv){
    static_assert(sizeof(Site)==36);
    assert(argc==4);
    Geometry g(argv[1]);
    ifstream planes(argv[2],ios::binary),mesh(argv[3],ios::binary);
    assert(planes&&mesh);
    vector<Mesh> panels;
    int index=-1;
    while(mesh.peek()!=EOF){
        Mesh& panel=panels.emplace_back();
        int nv,nf,nc;
        pull(mesh,panel.id);pull(mesh,nv);pull(mesh,nf);pull(mesh,nc);
        assert(index<panel.id&&nv>0&&nf>0);
        while(index<panel.id){
            int n,k,side,cop;double area;
            pull(planes,n);pull(planes,k);pull(planes,side);pull(planes,cop);pull(planes,area);pull(planes,panel.frame);
            planes.seekg(8LL*n+32LL*k,ios::cur);
            index++;
        }
        pullv(mesh,panel.uv,nv);pullv(mesh,panel.faces,nf);pullv(mesh,panel.cuts,nc);
    }
    atomic_size_t at{};
    vector<SiteMesh> result(panels.size());
    vector<thread> pool;
    for(int i=0;i<7;++i)pool.emplace_back([&]{
        for(size_t j=at++;j<panels.size();j=at++){
            result[j]=build(g,panels[j]);
            if(j%1000==0)cout<<j<<"/"<<panels.size()<<endl;
        }
    });
    for(auto& t:pool)t.join();
    ofstream s("sites.bin",ios::binary),f("faces.bin",ios::binary),summary("summary.csv");
    int total=0,tri=0,splits=0,retries=0,extra=0,miss=0;
    double lost=0;
    summary<<"sheet,start,sites,first,triangles,splits,obstructed,added,invalid,lost\n";
    for(size_t j=0;j<panels.size();j++){
        auto& z=result[j];
        summary<<panels[j].id<<','<<total<<','<<z.sites.size()<<','<<tri<<','<<z.faces.size()<<','<<z.split<<','
            <<z.failed<<','<<z.extra<<','<<z.bad<<','<<z.lostArea<<'\n';
        emit(s,z.sites);
        for(auto& t:z.faces)if(t[0]>=0)for(int& v:t)v+=total;
        emit(f,z.faces);
        total+=int(z.sites.size());tri+=int(z.faces.size());
        retries+=z.failed;splits+=z.split;extra+=z.extra;miss+=z.bad;lost+=z.lostArea;
    }
    cout<<total<<" sites "<<tri<<" tris "<<splits<<" splits "<<retries<<" obstructed "<<extra<<" repairs "<<miss<<" misses "<<lost<<" m2\n";
    return s&&f&&summary?0:1;
}
