// Intersect each caster with the actual tapered receiver-to-sample region.
// For residual numerical contact on an edge, test successively smaller
// interiors. No rejected region borrows a sample on the opposite side.
#define main initialPrismExperiment
#include "proof.cpp"
#undef main
#include <iomanip>
constexpr double shrink[]={0.,1.e-5,.0001,.001,.01,.05,.34};
constexpr int reject=size(shrink)-1;
struct Cone {
    Q a[3],e[3];
    double cross[3],center[3];
    Vertex tap;
    Cone(const Q* tri,Vertex t):tap(t){
        for(int j=0;j<3;++j){
            a[j]=tri[j];e[j]=tri[(j+1)%3]-a[j];
            double area=wedge(e[j],tri[(j+2)%3]-a[j]);
            assert(area>0.);
            e[j]/=area;
            cross[j]=wedge(e[j],tap.xy-a[j]);
        }
    }
    bool planar(const Vertex* abc,int level)const{
        // Degenerate cone: incident tap in the support plane. Conservatively
        // test the full convex polygon against the plane intersection.
        Q mid=(a[0]+a[1]+a[2])/3.;
        Q tri[3];for(int j=0;j<3;++j)tri[j]=a[j]+(mid-a[j])*(shrink[level]*3.);
        Hull hull(tri,tap);
        Vertex x[16],y[16];copy_n(abc,3,x);
        int count=cut(x,3,y,[&](Vertex v){return v.z-hull.z0;});
        count=cut(y,count,x,[&](Vertex v){return hull.z1-v.z;});
        for(int i=0;i<hull.n&&count;i++){
            count=cut((i%2?y:x),count,(i%2?x:y),[&](Vertex v){
                return wedge(hull.b[i],v.xy-hull.a[i])+1.e-11;
            });
        }
        return count!=0;
    }
    bool obstructs(const Vertex* t,int level)const{
        if(abs(tap.z)<1.e-10)return planar(t,level);
        Vertex x[16],y[16];
        double sign=tap.z>0.?1.:-1.;
        copy_n(t,3,x);
        // Guard against uncertain endpoint contact. Each cross section is
        // (1-fraction)*base + fraction*tap, with fraction=z/tap.z.
        int n=cut(x,3,y,[&](Vertex v){return sign*v.z;});
        n=cut(y,n,x,[&](Vertex v){return sign*(tap.z-v.z);});
        for(int i=0;i<3&&n;i++){
            n=cut((i%2?y:x),n,(i%2?x:y),[&](Vertex v){
                double f=clamp(v.z/tap.z,0.,1.);
                return wedge(e[i],v.xy-a[i])-cross[i]*f-shrink[level]*(1.-f)+1.e-9;
            });
        }
        return n!=0;
    }
};
struct Region : Panel {
    double cost[reject+1]={};
    int uncertain=0;
    double lost=0,newMass=0,maxResidual=0;
    int complete=0,fresh=0,freshHit=0,freshAny=0;
};
int main(int argc,char** argv){
    assert(argc==4);
    Geometry g(argv[1]);
    const string dir=argv[3];
    const auto sites=load<Site>(dir+"/sites.bin");
    const auto tris=load<Face>(dir+"/faces.bin");
    vector<unsigned char> level(tris.size(),reject);
    vector<Region> panels;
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
            mt19937 gen(5781619+desc.id),check(28765541+desc.id);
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
                Cone cone[3]={{abc,local(pos[0])},{abc,local(pos[1])},{abc,local(pos[2])}};
                int at=0;
                g.visit(box,[&](int id){
                    if(at==reject)return;
                    auto& m=g.tri[id];
                    Vertex t[3]={local(m[0]),local(m[1]),local(m[2])};
                    auto lo=min({t[0].z,t[1].z,t[2].z}),hi=max({t[0].z,t[1].z,t[2].z});
                    for(int j=0;j<3&&at<reject;++j){
                        if(lo>max(0.,cone[j].tap.z)+1.e-10||hi<min(0.,cone[j].tap.z)-1.e-10)continue;
                        while(at<reject&&cone[j].obstructs(t,at))++at;
                    }
                });
                level[i]=(unsigned char)at;
                desc.valid++;desc.area+=area;
                desc.fail+=at==reject;desc.uncertain+=at>0;
                desc.cost[at]+=area;
                double inset=max(0.,1.-3.*shrink[at]);
                desc.lost+=area*(1.-inset*inset);
                for(int k=0;k<3;k++){
                    auto& randEngine=k==2?check:gen;
                    double a=rand(randEngine),b=rand(randEngine);
                    if(a+b>1){a=1-a;b=1-b;}
                    V bary(1.-a-b,a,b);
                    if(k==1){
                        int e=int(gen()%3);
                        bary[e]=.0001+.0099*rand(gen);
                        bary[(e+1)%3]=rand(gen)*(1-bary[e]);
                        bary[(e+2)%3]=1-bary[e]-bary[(e+1)%3];
                    }
                    bool allow=min({bary.x,bary.y,bary.z})>=shrink[at];
                    if(k==2&&!allow)continue;
                    V p=lift(abc[0]*bary.x+abc[1]*bary.y+abc[2]*bary.z);
                    double mass=0;
                    for(int j=0;j<3;++j)if(g.blocked(p,pos[j]))mass+=bary[j];
                    if(k==2){
                        desc.fresh++;desc.freshHit+=mass>.01;desc.freshAny+=mass>0;desc.newMass+=mass;
                    }else{
                        desc.samples++;desc.priorMass+=mass;desc.prior+=mass>.01;
                        if(allow){
                            desc.survivors++;desc.afterMass+=mass;desc.after+=mass>.01;desc.links+=mass>0;
                        }
                    }
                    if(allow)desc.maxResidual=max(desc.maxResidual,mass);
                }
            }
        }
    });
    for(auto& t:workers)t.join();
    ofstream stats("cert.csv"),data("levels.bin",ios::binary);
    stats<<setprecision(15)<<"sheet,valid,area,limited,removed,lost,samples,original,kept,afterAny,afterOver1pct,worst,fresh,freshAny,freshOver1pct";
    for(double d:shrink)stats<<",guard"<<d;
    stats<<'\n';
    for(const auto& z:panels){
        stats<<z.id<<','<<z.valid<<','<<z.area<<','<<z.uncertain<<','<<z.fail<<','<<z.lost<<','<<z.samples<<','<<z.prior<<','
             <<z.survivors<<','<<z.links<<','<<z.after<<','<<z.maxResidual<<','<<z.fresh<<','<<z.freshAny<<','<<z.freshHit;
        for(double v:z.cost)stats<<','<<v;
        stats<<'\n';
    }
    emit(data,level);
    return stats&&data?0:1;
}
