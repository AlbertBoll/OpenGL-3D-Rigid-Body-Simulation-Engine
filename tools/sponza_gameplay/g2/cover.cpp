// Sweep the GELM fallback's actual triangle-to-site volume even when
// its primary GEHF panel/decision tree has deliberately rejected a query.
#include "pieces.inl"
#include <thread>
#include <atomic>
#include <bit>
using F=glm::vec3;
struct Link {U lane,index;};
struct Outcome {U lane,code,count,split,unresolved;};
struct Cut {int hit=-1;double score=0;Split line{};V axis{},point{};};
Poly section(const Poly& src,const Cut& plane,double side){
    Poly dst;
    V a=src.back();
    auto sign=[&](V x){return side*glm::dot(x-plane.point,plane.axis);};
    double x=sign(a);
    for(V b:src){
        double y=sign(b);
        if((x>0 && y<0)||(x<0 && y>0))dst.push_back(a+(b-a)*(x/(x-y)));
        if(y>=0.)dst.push_back(b);
        a=b;x=y;
    }
    return dst;
}
struct Slice {
    const Geometry& g;
    const vector<Origin>& base;
    Basis b{};
    int owner=-1;
    vector<Origin> sites;
    vector<Split> nodes;
    vector<Outcome> rows;
    vector<U> bad;
    vector<U> tight;
    vector<U> flush;
    vector<array<double,5>> gaps;
    int level=0;
    double all=0,old=0,missed=0;
    int64_t checked=0,retained=0;
    static constexpr double endpoint=1.e-10;
    // Clip a blocker against the convex hull of the true footprint at z=0
    // and the packed site. At z the section is the footprint scaled by
    // 1-z/H about the tap. Shared edges at z=0 are outside the open ray.
    bool penetrates(const Piece& p,Vertex tap,const Vertex* q){
        Vertex x[88],y[88];auto a=x;auto z=y;
        copy_n(q,3,a);int n=3;
        auto next=[&](auto fn){n=cut(a,n,z,fn);swap(a,z);assert(n<88);return n>0;};
        if(!next([&](Vertex v){return v.z-endpoint;}) ||
           !next([&](Vertex v){return tap.z-endpoint-v.z;}))return false;
        for(int j=0;j<p.n;++j){
            auto u=p.uv[j],e=p.uv[(j+1)%p.n]-u;
            double k=wedge(e,tap.xy-u)/tap.z;
            if(!next([&](Vertex v){return wedge(e,v.xy-u)-v.z*k;}))return false;
        }
        return true;
    }
    bool clear(const Poly& poly,const Piece& p,V target,Cut& choice){
        auto t=b.flat(target);
        if(t.z<=endpoint)return false;
        auto box=p.box;
        box.add(F(target));box.lo-=F(.000004);box.hi+=F(.000004);
        bool ok=true;
        ++checked;
        g.visit(box,[&](int j){
            if(j==owner)return;
            auto& face=g.tri[j];
            Vertex q[3]{b.flat(face[0]),b.flat(face[1]),b.flat(face[2])};
            if(max({q[0].z,q[1].z,q[2].z})<=endpoint || min({q[0].z,q[1].z,q[2].z})>=t.z-endpoint)return;
            V dir=face.areaNormal();
            double den=glm::length(dir);
            if(den<1.e-17)return;
            dir/=den;
            double lo=1.e30,hi=-1.e30;
            for(auto vertex:poly){
                double d=glm::dot(dir,vertex-face[0]);lo=min(d,lo);hi=max(d,hi);
            }
            double z=glm::dot(dir,target-face[0]);
            if(min(lo,z)>=-endpoint||max(hi,z)<=endpoint)return;
            if(!penetrates(p,t,q))return;
            ok=false;
            if(choice.hit<0)choice.hit=j;
            double cutDepth=min(-lo,hi);
            if(cutDepth<=choice.score)return;
            V tangent=dir-b.n*glm::dot(dir,b.n);
            if(glm::length(tangent)<1.e-8)return;
            V v=b.p+glm::normalize(tangent)*(glm::dot(dir,face[0]-b.p)/glm::length(tangent));
            Split s{F(glm::normalize(tangent)),0,0,0};
            s.d=float(glm::dot(V(s.n),v));
            if(cutDepth>1.e-9)choice={j,cutDepth,s,dir,face[0]};
        });
        return ok;
    }
    U add(Origin site){
        const auto h=b.flat(V(site.point)).z;
        if(h<2.e-7)tight.push_back(U(sites.size()));
        if(h<1.e-10)flush.push_back(U(sites.size()));
        sites.push_back(site);
        return leaf|U(sites.size()-1);
    }
    U solve(const Poly& poly,int depth,V prior,U index){
        level=max(level,depth);
        Piece p(b,poly);
        if(!depth)all+=p.area;
        Cut choice;
        if(!depth && clear(poly,p,prior,choice)){++retained;old+=p.area;return 0;}
        if(depth && p.area>1.e-14){
            Origin tap{F(p.center+offset*b.n),F(b.n)};
            if(clear(poly,p,V(tap.point),choice))return add(tap);
        }
        if(p.area>1.e-14){
            for(double h=offset*.35;h>1.e-7;h*=.35){
                Origin tap{F(p.center+b.n*h),F(b.n)};
                V target=tap.point;
                if(b.flat(target).z<2.e-7)continue;
                Cut next;
                if(clear(poly,p,target,next))return add(tap);
                if(next.score>0)choice=next;
            }
        }
        if(depth && clear(poly,p,prior,choice))return add({F(prior),F(b.n)});
        if(choice.score>0 && depth<30 && p.area>1.e-14){
            if(depth>12 && (depth%3)==1){
                V axis=glm::normalize(poly[1]-poly[0]);
                double best=0.;
                for(auto x:poly)for(auto y:poly){
                    double len=glm::length(x-y);
                    if(len>best){best=len;axis=(x-y)/len;}
                }
                choice.axis=axis;choice.point=p.center;
                choice.line={F(axis),float(glm::dot(p.center,V(F(axis)))),0,0};
            }
            auto s=choice.line;
            auto a=section(poly,choice,-1.),c=section(poly,choice,1.);
            if(a.size()>=3 && c.size()>=3){
                U id=U(nodes.size());
                nodes.emplace_back();
                s.left=solve(a,depth+1,prior,index);
                s.right=solve(c,depth+1,prior,index);
                nodes[id]=s;
                return id+1;
            }
        }
        // Search the adjacent representable points in the *actual* frame.
        // Normal spacing and world-coordinate magnitude need not coincide.
        V center=p.center;
        if(p.area<=1.e-14){
            center=V(0);
            for(auto vertex:poly)center+=vertex;
            center/=double(poly.size());
        }
        auto test=[&](F q,bool flat)->bool{
            V x(q);
            double h=glm::dot(x-b.p,b.n);
            if(!flat && (h<=1.e-9 || h>offset))return false;
            if(flat && abs(h)>1.e-13)return false;
            const auto& tri=g.tri[owner];
            for(int k=0;k<3;k++){
                auto dir=tri[(k+1)%3]-tri[k];
                if(glm::dot(glm::cross(dir,x-tri[k]),tri.areaNormal())<0.)return false;
            }
            Cut last;
            return clear(poly,p,x+(flat?b.n*1.e-9:V(0)),last);
        };
        for(double h:{1.e-7,5.e-8,2.e-8,1.e-8,5.e-9,2.e-9}){
            F q(center+b.n*h);
            if(test(q,false))return add({q,F(b.n)});
        }
        auto shift=[](float x,int d){
            for(int i=0;i<abs(d);i++)x=nextafterf(x,d<0?-INFINITY:INFINITY);
            return x;
        };
        for(int k=-1;k<int(poly.size());k++){
            F seed(k<0?center:poly[k]*.73+center*.27);
            for(int x=-2;x<=2;x++)for(int y=-2;y<=2;y++)for(int z=-2;z<=2;z++){
                F q{shift(seed.x,x),shift(seed.y,y),shift(seed.z,z)};
                if(test(q,false))return add({q,F(b.n)});
            }
        }
        if(test(F(center),true))return add({F(center),F(b.n)});
        // The tangent coordinates have discrete values too. A neighboring
        // interior point can lie between two very close, oblique planes
        // even when the centroid cannot be lifted at this precision.
        const auto& tri=g.tri[owner];
        int major=0;
        for(int k=1;k<3;k++)if(abs(b.n[k])>abs(b.n[major]))major=k;
        auto interior=[&](V x,bool flat=false){
            F q(x);
            double h=glm::dot(V(q)-b.p,b.n);
            q[major]=float(double(q[major])-h/b.n[major]);
            if(flat && test(q,true))return add({q,F(b.n)});
            if(test(q,false))return add({q,F(b.n)});
            q[major]=nextafterf(q[major],b.n[major]>0?INFINITY:-INFINITY);
            if(test(q,false))return add({q,F(b.n)});
            return U(0);
        };
        for(int j=1;j<=4096;j++){
            double x=fmod(.75487766624669276*j,1.),y=fmod(.5698402909980532*j,1.);
            if(x+y>1.){x=1.-x;y=1.-y;}
            V q;
            if(j%3==1){
                auto k=(j/3)%poly.size();
                q=center+(poly[k]-center)*x+(poly[(k+1)%poly.size()]-center)*y;
            }else if(j%3==2)q=tri[0]+(tri[1]-tri[0])*x+(tri[2]-tri[0])*y;
            else q=center+(tri[0]+(tri[1]-tri[0])*x+(tri[2]-tri[0])*y-center)*exp2(-double(j%20));
            auto candidate=interior(q);
            if(candidate)return candidate;
        }
        for(int j=0;j<=128;j++)for(int k=0;k<3;k++){
            auto q=tri[k]+(tri[(k+1)%3]-tri[k])*(j/128.);
            auto candidate=interior(q,true);
            if(candidate)return candidate;
        }
        // Very narrow wedges at a shared edge can have a single useful
        // normal coordinate. Search the exact edge and its interior limits.
        for(int k=0;k<int(poly.size());k++){
            V a=poly[k],d=poly[(k+1)%poly.size()]-a;
            for(int j=0;j<=4096;++j){
                V point=a+d*(double(j)/4096.);
                for(double toward:{0.,.0001,.001,.01,.1,.5}){
                    auto candidate=interior(point+(center-point)*toward,true);
                    if(candidate)return candidate;
                }
            }
        }
        if(bad.size()<2){
            cerr<<setprecision(17)<<"Unresolved "<<index<<" at "<<depth<<endl;
            for(auto v:poly)cerr<<v.x<<" "<<v.y<<" "<<v.z<<endl;
        }
        bad.push_back(index);
        missed+=p.area;
        // Diagnostic only. Uncertified pieces are never used as a new site.
        if(gaps.size()<25000)gaps.push_back({double(owner),double(choice.hit),p.area,double(depth),choice.score});
        return 0;
    }
    void visit(Link row){
        auto tap=base.at(row.index&~leaf);
        owner=row.lane/2;
        const auto& t=g.tri[owner];
        int side=row.lane&1;
        V n=glm::normalize(t.areaNormal())*(side?-1.:1.);
        V x=glm::normalize(t[1+side]-t[0]);
        assert(glm::dot(V(tap.normal),n)>.99999);
        b=Basis{t[0],x,glm::cross(n,x),n};
        b.include(t);
        U a=U(sites.size()),c=U(nodes.size()),d=U(bad.size());
        U code=solve({t[0],t[1+side],t[2-side]},0,V(tap.point),row.lane);
        if(code || bad.size()!=d)rows.push_back({row.lane,code,U(sites.size())-a,U(nodes.size())-c,U(bad.size())-d});
    }
};
int main(int argc,char** argv){
    assert(argc==4);
    Geometry g(argv[1]);
    vector<Link> input=load<Link>(argv[2]);
    ifstream f(argv[3],ios::binary);
    f.seekg(8);uint16_t n=0;f.read((char*)&n,2);f.seekg(n+10);
    vector<Origin> original;
    for(auto row:input)if(row.index&leaf){
        assert(original.size()==(row.index&~leaf));
        Origin s;f.read((char*)&s,sizeof(s));original.push_back(s);
    }
    assert(f && f.peek()==EOF);
    constexpr int stride=8192;
    vector<Slice> chunks;
    for(int i=0;i<int(input.size());i+=stride)chunks.push_back(Slice{g,original});
    atomic<int> next{};
    auto scan=[&]{
        for(int i=next.fetch_add(1);i<int(chunks.size());i=next.fetch_add(1)){
            for(int j=i*stride;j<min((i+1)*stride,int(input.size()));j++)if(input[j].index&leaf)chunks[i].visit(input[j]);
        }
    };
    vector<thread> pool;
    for(int k=0;k<8;k++)pool.emplace_back(scan);
    scan();
    for(auto& th:pool)th.join();
    ofstream roots("roots.bin",ios::binary),sites("sites.bin",ios::binary),nodes("nodes.bin",ios::binary),bad("bad.bin",ios::binary),report("gaps.csv");
    report<<setprecision(16)<<"triangle,blocker,area,depth,score\n";
    ofstream tight("tight.bin",ios::binary),flat("flush.bin",ios::binary);
    U base=0,offsetNode=0,total=0,unresolved=0,kept=0,level=0;
    double area=0,missing=0,old=0;
    int64_t trials=0;
    for(auto& chunk:chunks){
        auto fix=[&](U v){return !v?0:v&leaf?v+base:v+offsetNode;};
        for(auto& r:chunk.rows)r.code=fix(r.code);
        for(auto& n:chunk.nodes){n.left=fix(n.left);n.right=fix(n.right);}
        emit(roots,chunk.rows);emit(sites,chunk.sites);emit(nodes,chunk.nodes);emit(bad,chunk.bad);
        for(auto x:chunk.tight)put(tight,x+base);
        for(auto x:chunk.flush)put(flat,x+base);
        for(auto row:chunk.gaps)report<<row[0]<<","<<row[1]<<","<<row[2]<<","<<row[3]<<","<<row[4]<<"\n";
        base+=U(chunk.sites.size());offsetNode+=U(chunk.nodes.size());total+=U(chunk.rows.size());
        unresolved+=U(chunk.bad.size());area+=chunk.all;missing+=chunk.missed;kept+=chunk.retained;
        old+=chunk.old;trials+=chunk.checked;level=max(level,U(chunk.level));
    }
    assert(total+kept==original.size());
    cout<<setprecision(12)<<"existing clear "<<kept<<" replacement "<<total<<" sites "<<base<<" nodes "<<offsetNode
        <<" unresolved "<<unresolved<<" deepest "<<level<<" trials "<<trials<<"\nArea "<<area<<" original "<<old<<" missing "<<missing<<endl;
    assert(roots && sites && nodes && bad && report);
}
