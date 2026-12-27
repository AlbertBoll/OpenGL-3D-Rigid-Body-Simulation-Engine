// Recheck the prior one-pass estimator against every footprint in the
// retained fan. A rejected tap or another surface cannot enter a filter.
#include "ground.inl"
struct Footprint {
    int id;
    Q p[3],lo,hi;
};
struct Obstacle {
    Vertex q[3];
    Q lo,hi;
    double first;
};
struct Fan {
    const Geometry& g;
    const vector<Site>& sites;
    const vector<Face>& faces;
    const vector<array<B,2>>& state;
    const vector<B>& used;
    const vector<int>& group;
    const Eligibility& moves;
    const vector<U>& sizes;
    const vector<int>& links;
    vector<B> bits;
    size_t index=0,keep=0,checked=0,failed=0,unused=0;
    void run(const Basis& frame,int panel,int start,int count,int begin,int n){
        vector<vector<int>> star(count);
        for(int i=begin;i<begin+n;i++)if(state[i][1]<miss)
            for(auto j:faces[i]){
                assert(j>=start&&j<start+count);
                star[j-start].push_back(i);
            }
        vector<Footprint> region;
        vector<Obstacle> obstacles;
        vector<int> valid;
        auto tap=[&](unsigned j){return moves.site(j,V(sites[j].p));};
        for(int k=start;k<start+count;k++){
            assert(bool(used[k])==!star[k-start].empty());
            if(!used[k]){
                unused+=sizes[k];index+=sizes[k];continue;
            }
            const auto first=index;
            Aabb box;
            region.clear();
            for(int i:star[k-start]){
                auto& f=region.emplace_back();
                f.id=i;
                for(int j=0;j<3;j++){
                    Q p=sites[faces[i][j]].uv;
                    f.p[j]=p;
                    box.add(glm::vec3(frame.back(p,frame.bottom)));
                    box.add(glm::vec3(frame.back(p,frame.top)));
                }
                f.lo=glm::min(f.p[0],glm::min(f.p[1],f.p[2]));
                f.hi=glm::max(f.p[0],glm::max(f.p[1],f.p[2]));
            }
            double high=frame.top;
            valid.clear();
            for(U j=0;j<sizes[k];j++,index++){
                int l=links.at(index);
                assert(l>=start&&l<start+count&&l!=k);
                if(!used[l]){unused++;continue;}
                V dest=tap(l);
                valid.push_back(int(index));
                box.add(glm::vec3(dest));
                high=max(high,frame.flat(dest).z);
            }
            if(valid.empty())continue;
            box.lo-=.000015f;box.hi+=.000015f;
            obstacles.clear();
            g.visit(box,[&](int id){
                if(group[id]==panel)return;
                auto& t=g.tri[id];
                Vertex a[3]={frame.flat(t[0]),frame.flat(t[1]),frame.flat(t[2])};
                double z=min({a[0].z,a[1].z,a[2].z});
                if(z>high+1.e-9||max({a[0].z,a[1].z,a[2].z})<=frame.bottom+1.e-10)return;
                auto& h=obstacles.emplace_back();
                copy_n(a,3,h.q);
                h.first=z;
                h.lo=glm::min(a[0].xy,glm::min(a[1].xy,a[2].xy))-Q(1.e-8);
                h.hi=glm::max(a[0].xy,glm::max(a[1].xy,a[2].xy))+Q(1.e-8);
            });
            auto accepts=[&](int j,V pt){
                Vertex x=frame.flat(pt);
                if(obstacles.empty())return true;
                for(const auto& f:region){
                    const auto& ids=faces[f.id];
                    if(j==ids[0]||j==ids[1]||j==ids[2])continue;
                    ConeTest cone(frame,f.p,3);
                    if(!cone.valid)return false;
                    Q lo=glm::min(x.xy,f.lo),hi=glm::max(x.xy,f.hi);
                    for(const auto& h:obstacles){
                        if(h.first>x.z+1.e-9||glm::any(glm::greaterThan(h.lo,hi))||glm::any(glm::lessThan(h.hi,lo)))continue;
                        if(cone.blocked(h.q,x,state[f.id][1]))return false;
                    }
                }
                return true;
            };
            for(int r:valid){
                assert(size_t(r)>=first&&size_t(r)<index);
                int j=links[r];
                V target=tap(j);
                if(!accepts(j,target))continue;
                bits[r/8]|=B(1u<<(r&7));keep++;
                if(U(r)*2654435761u<=UINT32_MAX/41u){
                    auto& f=region[(U(j)*2246822519u)%region.size()];
                    Q q=(f.p[0]+f.p[1]+f.p[2])/3.;
                    q+=(f.p[U(r)%3]-q)*(.98*(1.-3.*inset[state[f.id][1]]));
                    checked++;
                    failed+=g.blocked(frame.back(q,frame.top),target,2.e-7);
                }
            }
        }
    }
};
int main(int argc,char** argv){
    assert(argc==6);
    Geometry g(argv[1]);
    string dir=argv[3],volume=argv[4],stencil=argv[5];
    auto sites=load<Site>(dir+"/sites.bin");
    auto faces=load<Face>(dir+"/faces.bin");
    auto state=load<array<B,2>>(volume+"/states.bin");
    auto used=load<B>(volume+"/used.bin");
    auto size=load<U>(stencil+"/sizes.bin");
    auto link=load<int>(stencil+"/links.bin");
    assert(size.size()==sites.size()&&faces.size()==state.size()&&used.size()==size.size()&&link.size()<INT_MAX);
    vector<int> group(g.tri.size(),-1);
    Eligibility proposed(int(sites.size()),(volume+"/risk.bin").c_str());
    Fan field{g,sites,faces,state,used,group,proposed,size,link};
    field.bits.resize((link.size()+7)/8);
    ifstream csv(dir+"/summary.csv"),planes(argv[2],ios::binary);
    string line;
    getline(csv,line);
    int current=-1,at=0;
    while(getline(csv,line)){
        replace(line.begin(),line.end(),',',' ');
        istringstream in(line);
        int panel,start,num,first,n;
        in>>panel>>start>>num>>first>>n;
        assert(in&&panel>current&&start==at);
        Basis frame{};
        while(current<panel){
            current++;
            U hdr[4];
            planes.read((char*)hdr,16);
            planes.seekg(8,ios::cur);
            Plane b;
            planes.read((char*)&b,sizeof(b));
            if(current==panel){
                frame.p=b.o;frame.x=b.u;frame.y=b.v;frame.n=b.n;
                for(U j=0;j<hdr[0];j++){
                    U t[2];planes.read((char*)t,8);
                    int owner=g.source.at(t[0]);
                    group[owner]=panel;
                    frame.include(g.tri[owner]);
                }
            }else planes.seekg(hdr[0]*8LL,ios::cur);
            planes.seekg(hdr[1]*32LL,ios::cur);
            assert(planes);
        }
        field.run(frame,panel,start,num,first,n);
        at+=num;
    }
    assert(at==sites.size()&&field.index==link.size()&&field.checked);
    ofstream data("allow.bin",ios::binary),counts("counts.csv");
    emit(data,field.bits);
    counts<<"original,unavailable,kept,checked,failed\n";
    for(auto* stream:{static_cast<ostream*>(&counts),static_cast<ostream*>(&cout)})
        *stream<<link.size()<<","<<field.unused<<","<<field.keep<<","<<field.checked<<","<<field.failed<<"\n";
    return !data||!counts||field.failed?1:0;
}
