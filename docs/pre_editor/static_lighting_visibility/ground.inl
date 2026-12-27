// Convex hull of an unshifted receiver footprint with known depth range,
// and a single tap. This includes every segment to that tap. The range
// includes the original draw geometry, not just its fitted plane.
#define main archivedPrismTest
#include "proof.cpp"
#undef main
#include <iomanip>
#include <limits>
using U=uint32_t;
using B=unsigned char;
struct Move { U index,owner,blocker;float height,gap;glm::vec3 proposal; };
static_assert(sizeof(Move)==32);
constexpr double inset[]={0.,.00001,.0001,.001,.01,.05};
constexpr int miss=6;
struct Basis {
    V p,x,y,n;
    double bottom=1.e20,top=-1.e20;
    Vertex flat(V a)const{
        auto d=a-p;
        return {{glm::dot(d,x),glm::dot(d,y)},glm::dot(d,n)};
    }
    V back(Q a,double z)const{return p+x*a.x+y*a.y+n*z;}
    void include(const Triangle& t){
        for(int k=0;k<3;k++){
            auto z=glm::dot(t[k]-p,n);
            bottom=min(bottom,z);top=max(top,z);
        }
    }
};
// n sided convex footprint, counter-clockwise order. A triangular gather
// can shrink its barycentric interior. Regions use the entire cut polygon.
struct ConeTest {
    const Basis& b;
    const Q* poly;
    int size;
    Q edge[38];
    bool valid=true;
    ConeTest(const Basis& basis,const Q* vertices,int n):b(basis),poly(vertices),size(n){
        assert(n>=3&&n<38);
        Q center(0);
        for(int i=0;i<n;i++)center+=poly[i];
        center/=n;
        for(int j=0;j<n;j++){
            auto a=poly[j];
            auto e=poly[(j+1)%n]-a;
            double den=wedge(e,center-a)*n;
            if(den<1.e-22){valid=false;break;}
            edge[j]=e/den;
        }
    }
    bool blocked(const Vertex* f,Vertex tap,int level)const{
        // Include the height used by the independent grazing ray test.
        // A segment starting 0.1 um higher can clear the common edge but
        // intersect its concave neighbor along the way to this tap.
        const double low=b.bottom, high=b.top+1.e-7;
        if(tap.z<high+1.e-7)return true;
        // A polygon clipped by each half space gains at most one vertex per cut.
        Vertex x[88],y[88];
        auto* a=x;
        auto* d=y;
        copy_n(f,3,a);
        int m=3;
        auto step=[&](auto fn){
            m=cut(a,m,d,fn);
            swap(a,d);
            assert(m<88);
            return m!=0;
        };
        // An open ray starts on the original oriented face. An adjacent
        // triangle sharing only an endpoint does not obstruct it. Keep the
        // closed volume for height ranges. At a true planar face use the
        // same 0.1 nm endpoint equality as the triangle broad check.
        double start=low+(b.top-low<1.e-12?1.e-10:0.);
        if(!step([&](Vertex p){return p.z-start;}))return false;
        if(!step([&](Vertex p){return tap.z+1.e-9-p.z;}))return false;
        // In each edge's coordinates the base threshold is constant. The
        // less restrictive slope starts at the high base when the point is
        // inside the half space and at the low base when outside.
        for(int j=0;j<size;j++){
            double limit=inset[level];
            auto side=[&](Vertex p){return wedge(edge[j],p.xy-poly[j])-limit;};
            double end=side(tap);
            if(end>=0.&&high>low+1.e-12)
                if(!step([&](Vertex p){return side(p)+1.e-9;}))return false;
            double z=end>=0.?high:low;
            double slope=end/(tap.z-z);
            if(!step([&](Vertex p){return side(p)+1.e-9-(p.z-z)*slope;}))return false;
        }
        return m>0;
    }
};
struct Counters {
    double total=0.,prior=0.,old=0.,fresh=0.,fault=0.;
    int count=0,reject=0,priorReject=0,better=0,worse=0,tests=0,violations=0;
    ofstream diagnostic{"disagreements.csv"};
    int discrepancy=0;
    void account(int before,int held,int after,double area){
        auto mass=[](int k){double v=k==miss?0.:1.-3.*inset[k];return v*v;};
        count++;
        total+=area;
        prior+=mass(before)*area;
        old+=mass(held)*area;
        fresh+=mass(after)*area;
        reject+=after==miss;
        priorReject+=held==miss;
        better+=after<held;
        worse+=after>held;
        if(after==miss)fault+=area;
    }
    void save(ostream& out){
        out<<setprecision(14)<<total<<","<<prior<<","<<old<<","<<fresh<<","<<fault<<","<<count<<","
           <<reject<<","<<priorReject<<","<<better<<","<<worse<<","<<tests<<","<<violations<<"\n";
    }
};
struct Eligibility {
    vector<B> invalid,touched,needed;
    vector<glm::vec3> proposal;
    Eligibility(int count,const char* file):invalid(count),touched(count),needed(count),proposal(count){
        const auto records=load<Move>(file);
        for(auto rec:records){
            const auto j=rec.index;
            assert(j<invalid.size()&&!touched[j]);
            touched[j]=true;
            if(rec.owner==UINT32_MAX){invalid[j]=true;continue;}
            // At least two rounding margins out from the owner. Never move
            // through a contact to get a usable point.
            auto p=rec.proposal;
            const double eps=max(1.e-6,2.*std::numeric_limits<float>::epsilon()*
                                        double(max({1.f,abs(p.x),abs(p.y),abs(p.z)})));
            if(rec.gap*.375<2.*eps){invalid[j]=true;continue;}
            proposal[j]=p;
        }
    }
    V site(U j,V solved)const{
        if(touched[j]&&!invalid[j])return V(proposal[j]);
        return solved;
    }
};
struct Test {
    const Geometry& g;
    const vector<int>& group;
    const Basis& frame;
    int owner;
    Counters& count;
    Eligibility& availability;
    const array<B,2>* archived=nullptr;
    bool contains(int id)const{return group.empty()?id==owner:group[id]==owner;}
    // mode 0 keeps all original taps. Mode 1 proposes safe origins along
    // the original normals and rejects unsupported taps independently.
    array<B,2> certify(const Q* uv,int n,const U* ids,const V* pos,int taps,int first,double area){
        assert(first<miss && (taps==1||taps==3));
        bool panel=taps==3;
        ConeTest shape(frame,uv,n);
        const auto low=frame.bottom,high=frame.top;
        Vertex sites[2][3]{};
        V points[3]{};
        int levels[2]={first,first};
        double last=high;
        Aabb box;
        Q mid(0);
        for(int j=0;j<n;j++){
            mid+=uv[j];
            box.add(glm::vec3(frame.back(uv[j],low)));
            box.add(glm::vec3(frame.back(uv[j],high)));
        }
        mid/=n;
        bool changed=false;
        for(int k=0;k<taps;k++){
            auto j=ids[k];
            changed|=bool(availability.touched[j]);
            points[k]=availability.site(j,pos[k]);
            sites[0][k]=frame.flat(pos[k]);
            sites[1][k]=frame.flat(points[k]);
            box.add(glm::vec3(pos[k]));
            box.add(glm::vec3(points[k]));
            if(availability.invalid[j])levels[1]=miss;
            for(int m=0;m<2;m++){
                if(sites[m][k].z<high+2.e-7)levels[m]=miss;
                last=max(last,sites[m][k].z);
            }
        }
        box.lo-=glm::vec3(.000015f);box.hi+=glm::vec3(.000015f);
        if(!shape.valid)levels[0]=levels[1]=miss;
        g.visit(box,[&](int id){
            if((levels[0]==miss&&(!changed||levels[1]==miss))||contains(id))return;
            auto& tri=g.tri[id];
            Vertex t[3];
            for(int k=0;k<3;k++)t[k]=frame.flat(tri[k]);
            if(min({t[0].z,t[1].z,t[2].z})>last+1.e-9 ||
               max({t[0].z,t[1].z,t[2].z})<=low+1.e-10)return;
            for(int m=0;m<(changed?2:1);m++)
                for(int k=0;k<taps&&levels[m]<miss;k++)
                    while(levels[m]<miss&&shape.blocked(t,sites[m][k],levels[m]))
                        levels[m]=panel?levels[m]+1:miss;
        });
        if(!changed)levels[1]=levels[0];
        const int after=levels[1];
        // Re-audit previously accepted pieces that now fail. Compare
        // the same two rays starting exactly on the true face with those
        // displaced for the grazing-angle diagnostic.
        if(!panel&&after==miss&&archived&&archived[ids[0]][1]<miss){
            Q q=mid+(uv[ids[0]%n]-mid)*.997;
            for(Q pos:{mid,q}){
                bool shifted=g.blocked(frame.back(pos,high+1.e-7),points[0],2.e-7);
                bool exact=g.blocked(frame.back(pos,high),points[0],2.e-7);
                if(shifted||exact){
                    count.discrepancy++;
                    count.diagnostic<<ids[0]<<","<<owner<<","<<shifted<<","<<exact<<","<<area<<"\n";
                }
            }
        }
        // Independent rays, just outside the maximum occupied sheet height.
        // Check every used link at the center and near one corner.
        if(after<miss){
            V a=frame.back(mid,high+1.e-7);
            V b=frame.back(mid+(uv[ids[0]%n]-mid)*(.997*(1.-3.*inset[after])),high+1.e-7);
            for(int k=0;k<taps;k++){
                availability.needed[ids[k]]=true;
                count.tests+=4;
                count.violations+=g.blocked(a-frame.n*1.e-7,points[k],2.e-7);
                count.violations+=g.blocked(b-frame.n*1.e-7,points[k],2.e-7);
                count.violations+=g.blocked(a,points[k],2.e-7);
                count.violations+=g.blocked(b,points[k],2.e-7);
            }
        }
        count.account(first,levels[0],levels[1],area);
        return {B(levels[0]),B(levels[1])};
    }
};
void result(Counters& count,const Eligibility& e,const vector<array<B,2>>& flags){
    ofstream a("states.bin",ios::binary),b("used.bin",ios::binary),c("totals.csv");
    emit(a,flags);emit(b,e.needed);
    c<<"area,original,guarded,relocated,lost,faces,reject,guardReject,better,worse,links,violations\n";
    cout<<"recorded disagreements "<<count.discrepancy<<" including endpoints outside the revised volume\n";
    count.save(c);
    count.save(cout);
    assert(a.good()&&b.good()&&c.good());
}
