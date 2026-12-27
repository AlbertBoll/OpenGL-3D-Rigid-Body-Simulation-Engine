// Append to the exact interval clipper in certify.cpp via extend.py.
// A signal at J is allowed to influence I only if J can see ALL accepted
// footprints that use I. No camera, light, color, or fitted depth is used.
struct Stencil:Panel{
    vector<unsigned> sizes;
    vector<int> links;
    long long tested=0,refused=0;
};
struct Foot {
    int f;
    Q a[3];
    Q lo,hi;
};
struct Obstruction {
    Vertex t[3];
    Q lo,hi;
    double nearZ,farZ;
};
void gather(Stencil& plane,const Geometry& g,const vector<Face>& tris,const vector<Site>& sites,const vector<unsigned char>& level){
    int base=plane.start;
    auto& frame=plane.frame;
    V o=frame.o+frame.n*offset;
    auto local=[&](V p)->Vertex{
        V d=p-o;
        return {{glm::dot(d,frame.u),glm::dot(d,frame.v)},glm::dot(d,frame.n)};
    };
    auto lift=[&](Q v){return o+frame.u*v.x+frame.v*v.y;};
    vector<vector<int>> fan(plane.count),one(plane.count);
    for(int i=plane.first;i<plane.first+plane.num;++i){
        if(level[i]==reject)continue;
        const auto f=tris[i];
        for(int j=0;j<3;++j){
            int k=f[j]-base;
            assert(k>=0&&k<plane.count);
            fan[k].push_back(i);
            one[k].push_back(f[(j+1)%3]);
            one[k].push_back(f[(j+2)%3]);
        }
    }
    for(auto& v:one){
        sort(v.begin(),v.end());
        v.erase(unique(v.begin(),v.end()),v.end());
    }
    vector<int> candidate;
    vector<Foot> region;
    vector<Obstruction> block;
    for(int k=0;k<plane.count;++k){
        auto& near=one[k];
        const auto here=Q(sites[k+base].uv);
        candidate=near;
        for(auto j:near)for(int l:one[j-base]){
            if(l!=base+k&&glm::length(here-Q(sites[l].uv))<=.52)candidate.push_back(l);
        }
        sort(candidate.begin(),candidate.end());
        candidate.erase(unique(candidate.begin(),candidate.end()),candidate.end());
        Aabb box;
        region.clear();
        for(auto fi:fan[k]){
            const auto& f=tris[fi];
            auto& shape=region.emplace_back();
            shape.f=fi;
            for(int j=0;j<3;++j){
                shape.a[j]=Q(sites[f[j]].uv);
                box.add(glm::vec3(lift(shape.a[j])));
            }
            shape.lo=glm::min(glm::min(shape.a[0],shape.a[1]),shape.a[2]);
            shape.hi=glm::max(glm::max(shape.a[0],shape.a[1]),shape.a[2]);
        }
        for(auto j:candidate)box.add(sites[j].p);
        box.lo-=glm::vec3(.0001f);box.hi+=glm::vec3(.0001f);
        block.clear();
        if(!candidate.empty())g.visit(box,[&](int id){
            auto& m=g.tri[id];
            Vertex t[3]={local(m[0]),local(m[1]),local(m[2])};
            auto lo=min({t[0].z,t[1].z,t[2].z}),hi=max({t[0].z,t[1].z,t[2].z});
            if(lo>.0001||hi<-.0001)return;
            auto& b=block.emplace_back();
            copy_n(t,3,b.t);
            b.lo=glm::min(glm::min(t[0].xy,t[1].xy),t[2].xy);
            b.hi=glm::max(glm::max(t[0].xy,t[1].xy),t[2].xy);
            b.nearZ=lo;b.farZ=hi;
        });
        auto ok=[&](int j){
            Vertex tap=local(V(sites[j].p));
            assert(abs(tap.z)<.0001);
            if(block.empty())return true;
            for(const auto& shape:region){
                const auto& f=tris[shape.f];
                if(j==f[0]||j==f[1]||j==f[2])continue;
                auto lo=glm::min(tap.xy,shape.lo);
                auto hi=glm::max(tap.xy,shape.hi);
                const Cone c(shape.a,tap);
                for(auto& z:block){
                    if(z.nearZ>max(0.,tap.z)+1.e-10||z.farZ<min(0.,tap.z)-1.e-10)continue;
                    if(glm::any(glm::greaterThan(z.lo,hi))||glm::any(glm::lessThan(z.hi,lo)))continue;
                    if(c.obstructs(z.t,level[shape.f]))return false;
                }
            }
            return true;
        };
        unsigned count=0;
        for(int j:candidate){
            ++plane.tested;
            if(ok(j)){plane.links.push_back(j);++count;}
            else ++plane.refused;
        }
        plane.sizes.push_back(count);
    }
}
int main(int argc,char** argv){
    assert(argc==5);
    Geometry g(argv[1]);
    const string dir=argv[3];
    const auto sites=load<Site>(dir+"/sites.bin");
    const auto tris=load<Face>(dir+"/faces.bin");
    const auto level=load<unsigned char>(string(argv[4])+"/levels.bin");
    assert(level.size()==tris.size());
    vector<Stencil> panels;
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
        for(size_t h=current++;h<panels.size();h=current++)gather(panels[h],g,tris,sites,level);
    });
    for(auto& t:workers)t.join();
    ofstream counts("sizes.bin",ios::binary),data("links.bin",ios::binary);
    long long at=0,total=0,refused=0;
    for(const auto& z:panels){
        assert(z.start==at&&z.sizes.size()==z.count);
        emit(counts,z.sizes);
        emit(data,z.links);
        at+=z.count;total+=z.tested;refused+=z.refused;
    }
    cout<<at<<" sites "<<total<<" links tested "<<refused<<" refused "<<(total-refused)<<" accepted\n";
    return data&&counts?0:1;
}
