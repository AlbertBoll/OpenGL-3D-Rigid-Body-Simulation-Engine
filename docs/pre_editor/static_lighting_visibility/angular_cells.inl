// Compiled with the original clipping, lift and accessibility tests from
// rescue.cpp. Subdivide only accepted cells. Openness is a sampling
// criterion: never multiply the solved transport by a visibility estimate.
struct Nearby {
    V a,ab,ac;
    bool hit(V p,V d)const{
        V q=p-a,h=glm::cross(d,ac);
        double det=glm::dot(ab,h);
        if(abs(det)<1.e-17)return false;
        double u=glm::dot(q,h)/det;
        if(u<0.||u>1.)return false;
        V v=glm::cross(q,ab);
        double w=glm::dot(d,v)/det;
        if(w<0.||w+u>1.)return false;
        double z=glm::dot(ac,v)/det;
        return z>2.e-7&&z<.005;
    }
};
struct Probe {V p;int loss;};
struct Source {Origin origin; U prior;};
struct Refine {
    Restore& guard;
    int threshold,steps;
    const Geometry& g;
    const Basis& b;
    vector<Nearby> nearFaces;
    static constexpr int directions=16;
    V rays[directions];
    vector<Split> nodes;
    vector<Origin> sites;
    vector<U> prior;
    int scanned=0,active=0,split=0,rejected=0,checked=0,deep=0;
    int hist[17]{},extra[8]{};
    double oldArea=0.,changedArea=0.;
    void prepare(const Triangle& f){
        nearFaces.clear();
        Aabb box;box.add(f);
        box.lo-=.00505f;box.hi+=.00505f;
        g.visit(box,[&](int j){
            if(j==guard.owner)return;
            auto& v=g.tri[j];
            auto z0=b.flat(v[0]).z,z1=b.flat(v[1]).z,z2=b.flat(v[2]).z;
            if(max({z0,z1,z2})<2.e-6||min({z0,z1,z2})>.006)return;
            Aabb other;other.add(v);
            if(!box.outside(other))nearFaces.push_back({v[0],v[1]-v[0],v[2]-v[0]});
        });
        for(int i=0;i<directions;i++){
            double z=sqrt((i+.5)/directions),angle=i*2.399963229728653;
            rays[i]=b.n*z+sqrt(1.-z*z)*(b.x*cos(angle)+b.y*sin(angle));
        }
    }
    int loss(V tap)const{
        int result=0;
        for(V d:rays){
            for(auto& tri:nearFaces)if(tri.hit(tap,d)){result++;break;}
        }
        return result;
    }
    V lifted(V point)const{
        double h=max(8.e-6,6.*numeric_limits<float>::epsilon()*sizeOf(point));
        return V(glm::vec3(point+h*b.n));
    }
    U store(Source s){
        U index=U(sites.size());
        sites.push_back(s.origin);
        prior.push_back(s.prior);
        return leaf|index;
    }
    U refine(const Poly& shape,const Poly& cover,Source s,int depth,int added){
        deep=max(deep,depth);assert(depth<=30);
        if(depth==30||added>=steps||nearFaces.empty())return store(s);
        Piece p(b,shape);
        const double gap=3.e-6*(1.+sizeOf(p.center));
        if(p.area<gap*gap*4.||p.n<3)return store(s);
        if(!added){scanned++;oldArea+=p.area;}
        V tap(s.origin.point);
        int base=loss(tap);
        V start=tap-b.flat(tap).z*b.n;
        V goal=start;
        int worst=0;
        vector<Probe> tests;
        auto sample=[&](V v){
            V q=p.center+(v-p.center)*.996;
            int a=loss(lifted(q));
            tests.push_back({q,a});
            if(abs(a-base)>abs(worst)){worst=a-base;goal=q;}
        };
        for(int i=0;i<p.n;i++){
            Q x=p.uv[i],y=p.uv[(i+1)%p.n];
            sample(b.back(x,0.));
            if(glm::length(x-y)>.002)sample(b.back((x+y)*.5,0.));
        }
        sample(p.center);
        if(!added)hist[abs(worst)]++;
        if(abs(worst)<threshold)return store(s);
        ++active;
        // Partition along the measured local change in angular obstruction.
        // Find a separating direction among cell edges and the witness line.
        // Prefer consistent separation across the piece over a single corner.
        double size=glm::length(goal-start);
        if(size<gap*10.)return store(s);
        V axis=(goal-start)/size;
        tests.push_back({start,base});
        double mid=base+.5*worst;
        double best=1.e40;
        double low=0.,high=1.;
        for(int i=0;i<8;i++){
            double at=.5*(low+high);
            int value=loss(lifted(start+at*(goal-start)));
            if((value-mid)*worst>0.)high=at;else low=at;
        }
        const V boundary=start+(goal-start)*(.5*(low+high));
        auto consider=[&](V dir){
            if(glm::dot(dir,goal-start)<0.)dir=-dir;
            if(glm::dot(dir,goal-start)<size*.12)return;
            double cut=glm::dot(dir,boundary);
            double merit=0.;
            for(auto v:tests){
                double d=glm::dot(dir,v.p)-cut;
                if((d>0.)!=((v.loss-mid)*worst>0.))merit+=abs(v.loss-mid)*(1.+abs(d)/size);
            }
            if(merit<best){best=merit;axis=dir;}
        };
        consider(axis);
        for(int i=0;i<p.n;i++){
            V x=b.back(p.uv[i],0.),y=b.back(p.uv[(i+1)%p.n],0.);
            if(glm::length(y-x)>gap)consider(glm::normalize(glm::cross(y-x,b.n)));
        }
        Split line{glm::vec3(axis),float(glm::dot(axis,boundary)),0,0};
        if(eval(line,goal)<gap*2.||eval(line,start)>-gap*2.)return store(s);
        auto left=half(shape,line,-1.,0.),right=half(shape,line,1.,0.);
        Piece retain(b,left),incoming(b,right);
        if(min(retain.area,incoming.area)<4.*gap*gap)return store(s);
        // A shading split is not an occluding plane. Both answers have to
        // remain legal through the rounding overlap on the opposite side.
        double margin=3.e-6*(1.+max(sizeOf(V(p.box.lo)),sizeOf(V(p.box.hi))));
        auto hold=half(cover,line,-1.,-margin),accept=half(cover,line,1.,-margin);
        Piece footprint(b,accept);
        if(footprint.area<incoming.area*.999999)return store(s);
        V candidate=lifted(incoming.center);
        if((loss(candidate)-mid)*worst<0.){
            // Prefer a sheltered site inside the same certified cell to
            // a centroid nearer the bright side of a curved boundary.
            candidate=lifted(.5*(incoming.center+goal));
            if((loss(candidate)-mid)*worst<0.)return store(s);
        }
        if(!guard.accessible(footprint,candidate)||!guard.accessible(footprint,candidate+1.e-6*b.n)){
            rejected++;return store(s);
        }
        for(int i=-1;i<footprint.n;i++){
            V u=footprint.center;
            if(i>=0)u+=(b.back(footprint.uv[i],0.)-u)*.998;
            checked++;
            if(g.blocked(u,candidate,2.e-7)){rejected++;return store(s);}
        }
        if(!added)changedArea+=p.area;
        extra[added]++;
        ++split;
        size_t index=nodes.size();
        nodes.emplace_back();
        line.left=refine(left,hold,s,depth+1,added+1);
        line.right=refine(right,accept,{{glm::vec3(candidate),glm::vec3(b.n)},UINT32_MAX},depth+1,added+1);
        nodes[index]=line;
        return U(index+1);
    }
    U walk(const Poly& p,U code,int depth){
        if(!code)return 0;
        if(code&leaf){
            U old=code&~leaf;
            return refine(p,p,{guard.old.at(old),old},depth,0);
        }
        Split line=guard.before.at((code&~edge)-1);
        size_t i=nodes.size();
        nodes.emplace_back();
        double band=code&edge?guard.guard(Piece(b,p).minimum):0.;
        line.left=walk(half(p,line,-1.,band),line.left,depth+1);
        line.right=walk(half(p,line,1.,band),line.right,depth+1);
        nodes[i]=line;
        return (code&edge)|U(i+1);
    }
};
int main(int argc,char** argv){
    assert(argc==6);
    Geometry g(argv[1]);
    const string dir=argv[2];
    const int threshold=stoi(argv[3]),depth=stoi(argv[4]),step=stoi(argv[5]);
    assert(threshold>0&&threshold<=16&&depth>0&&depth<=5&&step>=1);
    auto roots=load<Root>(dir+"/roots.bin");
    auto oldNodes=load<Split>(dir+"/nodes.bin");
    auto oldSites=load<Origin>(dir+"/sites.bin");
    vector<B> ignored;
    // Only Restore's accessibility and frame are used. It receives
    // no moved sites or eligibility exceptions from the earlier solve.
    ofstream("empty.bin",ios::binary).close();
    Eligibility empty(0,"empty.bin");
    Restore check{g,oldNodes,oldSites,ignored,empty,0};
    Refine tool{check,threshold,depth,g,check.b};
    ofstream trace("scan.csv");
    trace<<"root,visited,proposals,added,seconds\n";
    auto t=chrono::steady_clock::now();
    for(int i=0;i<int(roots.size());i+=step){
        auto& r=roots[i];
        if(i%(step*8192)==0){
            double elapsed=chrono::duration<double>(chrono::steady_clock::now()-t).count();
            trace<<i<<','<<tool.scanned<<','<<tool.active<<','<<tool.split<<','<<elapsed<<endl;
        }
        if(!r.code)continue;
        check.owner=g.source.at(r.lane/2);
        auto& f=g.tri[check.owner];
        int side=r.lane&1;
        V normal=glm::normalize(f.areaNormal())*(side?-1.:1.);
        V x=glm::normalize(f[1+side]-f[0]);
        check.b=Basis{f[0],x,glm::cross(normal,x),normal};
        check.b.include(f);
        tool.prepare(f);
        auto start=tool.sites.size();
        r.code=tool.walk({f[0],f[1+side],f[2-side]},r.code,0);
        assert(tool.sites.size()-start>=r.n);
        r.n=U(tool.sites.size()-start);
    }
    cout<<tool.scanned<<" scanned "<<tool.active<<" proposals "<<tool.split<<" added "
        <<tool.rejected<<" rejected "<<tool.checked<<" checks, maximum depth "<<tool.deep<<"\n";
    cout<<"Angular count difference";
    for(int n:tool.hist)cout<<" "<<n;
    cout<<"\nBy depth";
    for(int n:tool.extra)cout<<" "<<n;
    cout<<"\nAreas "<<tool.oldArea<<" "<<tool.changedArea<<endl;
    if(step==1){
        assert(tool.sites.size()==oldSites.size()+tool.split&&tool.nodes.size()==oldNodes.size()+tool.split);
        ofstream sides("roots.bin",ios::binary),nodes("nodes.bin",ios::binary),
                 points("sites.bin",ios::binary),ids("prior.bin",ios::binary);
        emit(sides,roots);emit(nodes,tool.nodes);
        emit(points,tool.sites);emit(ids,tool.prior);
        assert(sides&&nodes&&points&&ids);
    }
}
