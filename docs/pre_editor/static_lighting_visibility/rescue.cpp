// Recover the missing parts of a receiver by clipping at its actual
// surface, then searching for a point visible over the whole piece.
#include "ground.inl"
struct Root { U lane,code,n,cuts,why; };
struct Split { glm::vec3 n;float d;U left,right; };
struct Origin { glm::vec3 point,normal; };
static_assert(sizeof(Root)==20&&sizeof(Split)==24&&sizeof(Origin)==24);
constexpr U leaf=0x80000000u,edge=0x40000000u;
using Poly=vector<V>;
double eval(const Split& s,V p){return glm::dot(p,V(s.n))-s.d;}
Poly half(const Poly& src,const Split& plane,double side,double band){
    Poly out;
    if(src.empty())return out;
    V old=src.back();
    double a=eval(plane,old)*side-band;
    for(V v:src){
        double b=eval(plane,v)*side-band;
        if((a>0&&b<0)||(a<0&&b>0))out.push_back(old+(v-old)*(a/(a-b)));
        if(b>=0.)out.push_back(v);
        old=v;a=b;
    }
    return out;
}
double sizeOf(V a){return max({abs(a.x),abs(a.y),abs(a.z)});}
struct Piece {
    const Basis& b;
    Q uv[38];
    int n=0;
    Aabb box;
    double area=0;
    V center{0.};
    double minimum=0;
    Piece(const Basis& frame,const Poly& p):b(frame){
        if(p.size()<3)return;
        V lo(1.e30),hi(-1.e30);
        for(V v:p){
            Q x=b.flat(v).xy;
            if(n&&glm::length(uv[n-1]-x)<1.e-12)continue;
            assert(n<37);
            uv[n++]=x;
            box.add(glm::vec3(v));
            lo=glm::min(v,lo);hi=glm::max(v,hi);
        }
        if(n>2&&glm::length(uv[n-1]-uv[0])<1.e-12)n--;
        if(n<3)return;
        minimum=sizeOf(glm::clamp(V(0),lo,hi));
        Q mean(0);
        for(int j=1;j<n-1;j++){
            double w=.5*wedge(uv[j]-uv[0],uv[j+1]-uv[0]);
            area+=w;
            mean+=(uv[0]+uv[j]+uv[j+1])*w;
        }
        if(area>1.e-14)center=b.back(mean/(3.*area),0.);
    }
};
struct Info {
    int count{};
    double area{};
    void add(double a){count++;area+=a;}
};
struct Restore {
    const Geometry& g;
    const vector<Split>& before;
    const vector<Origin>& old;
    const vector<B>& used;
    const Eligibility& valid;
    const int levels;
    int owner=0;
    Basis b{};
    vector<Split> nodes;
    vector<Origin> sites;
    vector<U> original;
    Info stats[8]{};
    int nCuts=0,checks=0,failed=0,retries=0,deep=0;
    double overall=0,omitted=0,window=0;
    // Actual GLSL declines a band of 2 um * (1 + max abs coordinate).
    // Clip only half this minimum to allow for FP32 dot products. This
    // cannot give us permission to use a tap outside the tested cell.
    static double guard(double minimum){return 1.e-6*(1.+minimum);}
    bool accessible(const Piece& p,V target)const{
        const Vertex tap=b.flat(target);
        if(tap.z<=b.top+2.e-7)return false;
        ConeTest shape(b,p.uv,p.n);
        if(!shape.valid)return false;
        auto box=p.box;
        box.add(glm::vec3(target));
        box.lo-=.000015f;box.hi+=.000015f;
        bool ok=true;
        g.visit(box,[&](int j){
            if(!ok||j==owner)return;
            auto& f=g.tri[j];
            Vertex q[3]={b.flat(f[0]),b.flat(f[1]),b.flat(f[2])};
            if(min({q[0].z,q[1].z,q[2].z})>tap.z+1.e-9 ||
               max({q[0].z,q[1].z,q[2].z})<=b.bottom+1.e-10)return;
            if(shape.blocked(q,tap,0))ok=false;
        });
        return ok;
    }
    // A triangle which actually meets the original surface supplies a
    // candidate boundary. Extend its line only over this piece. Prioritize
    // the split leaving the largest minimum width. No ray color is read.
    bool divide(const Piece& p,const Poly& poly,Split& line)const{
        double best=0.;
        auto box=p.box;
        box.lo-=.000015f;box.hi+=.000015f;
        g.visit(box,[&](int id){
            if(id==owner)return;
            auto& t=g.tri[id];
            double z[3];
            for(int j=0;j<3;j++)z[j]=b.flat(t[j]).z;
            if(max({z[0],z[1],z[2]})<1.e-10 || min({z[0],z[1],z[2]})>1.e-10)return;
            Q hits[4];int n=0;
            for(int i=0;i<3;i++){
                int j=(i+1)%3;
                if(abs(z[i])<1.e-10)hits[n++]=b.flat(t[i]).xy;
                else if((z[i]>0)!=(z[j]>0))hits[n++]=b.flat(t[i]+(t[j]-t[i])*(z[i]/(z[i]-z[j]))).xy;
            }
            if(n<2)return;
            Q a=hits[0],e=hits[1]-a;
            if(n==3&&glm::length(hits[2]-a)>glm::length(e))e=hits[2]-a;
            if(glm::length(e)<1.e-9)return;
            double lo=0,hi=1;
            for(int i=0;i<p.n;i++){
                Q axis=p.uv[(i+1)%p.n]-p.uv[i];
                double u=wedge(axis,a-p.uv[i]),v=wedge(axis,e);
                if(abs(v)<1.e-22){if(u<0)return;}
                else if(v>0)lo=max(lo,-u/v);
                else hi=min(hi,-u/v);
                if(lo>=hi)return;
            }
            V nrm=glm::normalize(b.x*(-e.y)+b.y*e.x);
            Split s{glm::vec3(nrm),0,0,0};
            s.d=float(glm::dot(V(s.n),b.back(a,0.)));
            double left=0,right=0;
            for(V x:poly){
                left=max(left,-eval(s,x));
                right=max(right,eval(s,x));
            }
            const double score=min(left,right);
            if(score>best && score>guard(p.minimum)){
                line=s;
                best=score;
            }
        });
        return best>0;
    }
    U keep(const Piece& p,Origin tap,U prior,int method){
        const U slot=U(sites.size());
        assert(slot<edge);
        stats[method].add(p.area);
        sites.push_back(tap);
        original.push_back(prior);
        if(method>=2){
            // Independent links from the center and toward every corner.
            for(double h:{0.,1.e-7})for(int i=-1;i<p.n;i++){
                V q=p.center;
                if(i>=0)q+=(b.back(p.uv[i],0.)-q)*.997;
                checks++;
                failed+=g.blocked(q+b.n*h,V(tap.point),2.e-7);
            }
        }
        return leaf|slot;
    }
    U repair(const Poly& poly,U id,int depth,int added){
        deep=max(deep,depth);
        assert(depth<=30);
        Piece p(b,poly);
        if(p.area<=1.e-14)return 0;
        Origin tap=old[id];
        tap.point=glm::vec3(valid.site(id,V(tap.point)));
        if(!added)overall+=p.area;
        // The original successful test used the whole polygon, including
        // every guarded point. A clipped subset is strictly inside it.
        if(!added&&used[id])
            return keep(p,tap,id,valid.touched[id]?1:0);
        if(!valid.invalid[id]&&accessible(p,V(tap.point)))return keep(p,tap,id,2);
        const double minHeight=max(2.e-6,4.*numeric_limits<float>::epsilon()*sizeOf(p.center));
        // Search a geometric sequence down to the local FP32 limit.
        double h=offset;
        while(h>=minHeight){
            retries++;
            Origin middle{glm::vec3(p.center+b.n*h),glm::vec3(b.n)};
            if(accessible(p,V(middle.point)))return keep(p,middle,UINT32_MAX,added?4:3);
            h*=.5;
        }
        Split line;
        if(depth<30&&added<levels&&divide(p,poly,line)){
            const double band=guard(p.minimum);
            auto a=half(poly,line,-1.,band),c=half(poly,line,1.,band);
            window+=p.area-Piece(b,a).area-Piece(b,c).area;
            ++nCuts;
            auto at=nodes.size();
            assert(at<edge-1);
            nodes.emplace_back();
            line.left=repair(a,id,depth+1,added+1);
            line.right=repair(c,id,depth+1,added+1);
            if(!line.left&&!line.right){assert(at+1==nodes.size());nodes.pop_back();return 0;}
            nodes[at]=line;
            return edge|U(at+1);
        }
        omitted+=p.area;
        return 0;
    }
    U walk(const Poly& poly,U code,int depth){
        if(!code||poly.size()<3)return 0;
        if(code&leaf)return repair(poly,code&~leaf,depth,0);
        Split line=before.at((code&~edge)-1);
        size_t at=nodes.size();
        nodes.emplace_back();
        double band=code&edge?guard(Piece(b,poly).minimum):0.;
        line.left=walk(half(poly,line,-1.,band),line.left,depth+1);
        line.right=walk(half(poly,line,1.,band),line.right,depth+1);
        if(!line.left&&!line.right){assert(at+1==nodes.size());nodes.pop_back();return 0;}
        nodes[at]=line;
        return (code&edge)|U(at+1);
    }
};
int main(int argc,char** argv){
    assert(argc==5);
    Geometry g(argv[1]);
    string dir=argv[2],volume=argv[3];
    auto roots=load<Root>(dir+"/roots.bin");
    auto oldNodes=load<Split>(dir+"/nodes.bin");
    auto oldSites=load<Origin>(dir+"/sites.bin");
    auto used=load<B>(volume+"/used.bin");
    Eligibility e(int(used.size()),(volume+"/risk.bin").c_str());
    assert(used.size()==oldSites.size());
    Restore recover{g,oldNodes,oldSites,used,e,stoi(argv[4])};
    for(auto& r:roots){
        if(!r.code)continue;
        recover.owner=g.source.at(r.lane/2);
        auto& f=g.tri[recover.owner];
        int side=r.lane&1;
        V normal=glm::normalize(f.areaNormal())*(side?-1.:1.);
        V x=glm::normalize(f[1+side]-f[0]);
        recover.b=Basis{f[0],x,glm::cross(normal,x),normal};
        recover.b.include(f);
        const U start=U(recover.sites.size());
        r.code=recover.walk({f[0],f[1+side],f[2-side]},r.code,0);
        r.n=U(recover.sites.size())-start;
        assert(bool(r.code)==bool(r.n));
        if(!r.code)r.why=5;
    }
    ofstream sides("roots.bin",ios::binary),nodes("nodes.bin",ios::binary),
             points("sites.bin",ios::binary),ids("prior.bin",ios::binary),log("areas.csv");
    emit(sides,roots);emit(nodes,recover.nodes);
    emit(points,recover.sites);emit(ids,recover.original);
    cout<<setprecision(10);
    log<<setprecision(14)<<"method,count,area\n";
    double a=0.;
    int k=0;
    for(auto q:recover.stats){
        if(q.count)cout<<k<<" "<<q.count<<" "<<q.area<<"\n";
        log<<k++<<","<<q.count<<","<<q.area<<"\n";
        a+=q.area;
    }
    const double gap=recover.overall-a-recover.window-recover.omitted;
    cout<<"retained "<<a<<" tested "<<recover.overall<<" lost "<<recover.omitted<<" cut bands "<<recover.window
        <<" cuts "<<recover.nCuts<<" nodes "<<recover.nodes.size()<<" leaves "<<recover.sites.size()
        <<" depth "<<recover.deep<<" queries "<<recover.retries<<" rays "<<recover.checks
        <<" blocked "<<recover.failed<<" gap "<<gap<<"\n";
    assert(abs(gap)<1.e-5);
    return sides&&nodes&&points&&ids&&log&&!recover.failed?0:1;
}
