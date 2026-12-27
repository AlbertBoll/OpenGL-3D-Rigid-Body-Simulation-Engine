// Separate oriented planes. Keep original primitive identities only as the addressing key.
#include "geometry.h"
struct Edge{
    array<int64_t,3> a,b;
    int face,edge;
    bool positive;
    bool operator<(const Edge& e)const{
        if(a!=e.a)return a<e.a;
        if(b!=e.b)return b<e.b;
        return face<e.face;
    }
    bool same(const Edge& e)const{return a==e.a&&b==e.b;}
};
array<int64_t,3> key(V p){return {llround(p.x*100000),llround(p.y*100000),llround(p.z*100000)};}
struct Islands{
    vector<int> parent;
    Islands(int n):parent(n){iota(parent.begin(),parent.end(),0);}
    int find(int a){
        while(parent[a]!=a){parent[a]=parent[parent[a]];a=parent[a];}
        return a;
    }
    void link(int a,int b){a=find(a);b=find(b);if(a>b)swap(a,b);parent[b]=a;}
};
struct Cut{Q a,b;};
struct Frame {
    V origin,n,u,v;
    Q size;
    V lift(Q p)const{return origin+u*p.x+v*p.y;}
    Q flat(V p)const{V d=p-origin;return {glm::dot(d,u),glm::dot(d,v)};}
};
struct Writer {
    ofstream file{"patches.bin",ios::binary};
    const Geometry& g;
    double area=0,areaNonPlanar=0,small=0,estimate=0;
    int count=0,faces=0,cutCount=0;
    Writer(const Geometry& input):g(input){}
    void store(const Row& row,const vector<int>& island,const vector<unsigned>& boundary,int side){
        V n(0);
        double a=0;
        for(int j:island){
            auto cross=g.tri[row.start+j].areaNormal();
            n+=cross;
            a+=.5*glm::length(cross);
        }
        if(a<.001){small+=a;return;}
        auto& first=g.tri[row.start+island[0]];
        if(glm::length(n)<1e-12)return;
        n=glm::normalize(n)*(side?-1.:1.);
        V origin=first[0];
        int axis=0;
        if(abs(n.y)<abs(n[axis]))axis=1;
        if(abs(n.z)<abs(n[axis]))axis=2;
        V natural(0);natural[axis]=1;
        vector<pair<double,V>> edges;
        edges.emplace_back(1.e20,natural);
        vector<V> points;
        for(int j:island){
            auto& t=g.tri[row.start+j];
            for(int i=0;i<3;i++){
                V p=t[i]-origin;
                if(abs(glm::dot(p,n))>.00009){areaNonPlanar+=a;return;}
                points.push_back(p);
                if(boundary[j]&(1u<<i)){
                    auto e=t[(i+1)%3]-t[i];
                    edges.emplace_back(glm::dot(e,e),e);
                }
            }
        }
        const auto last=edges.begin()+min<size_t>(10,edges.size());
        partial_sort(edges.begin(),last,edges.end(),[](auto& p,auto& q){return p.first>q.first;});
        Frame frame{};
        double best=1e300;
        for(auto it=edges.begin();it!=last;++it){
            V u=it->second;
            u-=n*glm::dot(n,u);
            if(glm::length(u)<.0001)continue;
            u=glm::normalize(u);
            V v=glm::cross(n,u);
            Q lo(1.e20),hi(-1.e20);
            for(auto p:points){
                Q q(glm::dot(p,u),glm::dot(p,v));
                lo=glm::min(lo,q);hi=glm::max(hi,q);
            }
            auto d=hi-lo;
            double cost=d.x*d.y;
            if(cost>=best)continue;
            best=cost;
            frame={origin+lo.x*u+lo.y*v,n,u,v,d};
        }
        if(best>1e290||min(frame.size.x,frame.size.y)<.0005){small+=a;return;}
        // A ray along the support plane meets a triangle on one of these segments.
        // Segments are independent of the eventual sample coordinates and of lighting.
        vector<Cut> cuts;
        V off=frame.origin+offset*n;
        Aabb box;
        for(int k=0;k<4;++k)
            box.add(glm::vec3(off+frame.u*((k&1)?frame.size.x:0)+frame.v*((k&2)?frame.size.y:0)));
        box.lo-=glm::vec3(.0002);box.hi+=glm::vec3(.0002);
        unsigned coplanar=0;
        g.visit(box,[&](int j){
            auto& t=g.tri[j];
            double d[3];
            for(int i=0;i<3;++i)d[i]=glm::dot(n,t[i]-off);
            if(min({d[0],d[1],d[2]})>0||max({d[0],d[1],d[2]})<0)return;
            if(max({abs(d[0]),abs(d[1]),abs(d[2])})<1.e-8){coplanar++;return;}
            Q x[2];int k=0;
            for(int i=0;i<3;i++){
                int h=(i+1)%3;
                if((d[i]<0)==(d[h]<0))continue;
                x[k++]=frame.flat(t[i]+(t[h]-t[i])*(d[i]/(d[i]-d[h])));
            }
            if(k!=2||glm::length(x[0]-x[1])<1.e-8)return;
            if(glm::any(glm::lessThan(glm::max(x[0],x[1]),Q(-1.e-7)))||
               glm::any(glm::greaterThan(glm::min(x[0],x[1]),frame.size+Q(1.e-7))))return;
            cuts.push_back({x[0],x[1]});
        });
        put(file,uint32_t(island.size()));put(file,uint32_t(cuts.size()));
        put(file,uint32_t(side));put(file,coplanar);put(file,a);put(file,frame);
        for(int j:island){put(file,uint32_t(row.first+j));put(file,boundary[j]);}
        emit(file,cuts);
        area+=a;count++;faces+=int(island.size());cutCount+=int(cuts.size());
        estimate+=(ceil(frame.size.x*8)+1)*(ceil(frame.size.y*8)+1);
    }
    void process(const Row& row){
        if(row.first<0||!row.opaque)return;
        vector<Edge> edges;
        vector<V> normals(row.count);
        edges.reserve(row.count*3);
        vector<unsigned> boundary(row.count,7u);
        Islands parts(row.count);
        for(int j=0;j<row.count;++j){
            auto& tri=g.tri[row.start+j];
            auto n=tri.areaNormal();
            if(glm::length(n)<1e-12)continue;
            normals[j]=glm::normalize(n);
            for(int k=0;k<3;k++){
                auto a=key(tri[k]),b=key(tri[(k+1)%3]);
                if(a==b)continue;
                bool pos=a<b;
                if(!pos)swap(a,b);
                edges.push_back({a,b,j,k,pos});
            }
        }
        sort(edges.begin(),edges.end());
        for(size_t i=0;i<edges.size();){
            size_t k=i+1;
            while(k<edges.size()&&edges[k].same(edges[i]))k++;
            if(k==i+2){
                auto& a=edges[i];auto& b=edges[i+1];
                if(a.positive!=b.positive && glm::dot(normals[a.face],normals[b.face])>1.-1.e-7){
                    auto& t=g.tri[row.start+a.face];
                    auto& v=g.tri[row.start+b.face];
                    if(abs(glm::dot(t[(a.edge+2)%3]-v[0],normals[b.face]))<.00008 &&
                       abs(glm::dot(v[(b.edge+2)%3]-t[0],normals[a.face]))<.00008){
                        parts.link(a.face,b.face);
                        boundary[a.face]^=1u<<a.edge;boundary[b.face]^=1u<<b.edge;
                    }
                }
            }
            i=k;
        }
        vector<vector<int>> groups(row.count);
        for(int j=0;j<row.count;j++)groups[parts.find(j)].push_back(j);
        for(auto& v:groups)if(!v.empty()){
            store(row,v,boundary,0);
            if(row.two)store(row,v,boundary,1);
        }
    }
};
int main(int argc,char** argv){
    static_assert(sizeof(Frame)==112);
    assert(argc==2);
    Geometry g(argv[1]);
    Writer w(g);
    for(const auto& row:g.rows)w.process(row);
    cout<<w.count<<" sheets "<<w.faces<<" tris "<<w.cutCount<<" cuts "<<w.area<<" m2. Excluded "<<w.areaNonPlanar
        <<" m2 nonplanar "<<w.small<<" m2 tiny. Full 8/m estimate "<<w.estimate<<"\n";
    return w.file?0:1;
}
