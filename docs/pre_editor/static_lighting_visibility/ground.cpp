#include "ground.inl"
int main(int argc,char** argv){
    assert(argc==6);
    Geometry g(argv[1]);
    string dir=argv[3];
    const auto sites=load<Site>(dir+"/sites.bin");
    const auto tris=load<Face>(dir+"/faces.bin");
    const auto level=load<B>(argv[4]);
    assert(level.size()==tris.size());
    Eligibility eligible(int(sites.size()),argv[5]);
    vector<array<B,2>> state(tris.size(),{miss,miss});
    ifstream csv(dir+"/summary.csv"),planes(argv[2],ios::binary);
    string line;
    getline(csv,line);
    vector<int> group(g.tri.size(),-1);
    int current=-1;
    Counters count;
    while(getline(csv,line)){
        replace(line.begin(),line.end(),',',' ');
        istringstream in(line);
        int panel,start,num,first,faces;
        in>>panel>>start>>num>>first>>faces;
        assert(in&&panel>current);
        Basis frame{};
        while(current<panel){
            current++;
            U hdr[4];
            planes.read((char*)hdr,16);
            planes.seekg(8,ios::cur);
            Plane b;
            planes.read((char*)&b,sizeof(Plane));
            if(current==panel){
                frame.p=b.o;frame.x=b.u;frame.y=b.v;frame.n=b.n;
                for(U j=0;j<hdr[0];j++){
                    U id[2];planes.read((char*)id,8);
                    int index=g.source.at(id[0]);
                    group[index]=panel;
                    frame.include(g.tri[index]);
                }
            }else planes.seekg(hdr[0]*8LL,ios::cur);
            planes.seekg(hdr[1]*32LL,ios::cur);
            assert(planes);
        }
        assert(frame.bottom>=-.000091&&frame.top<=.000091);
        Test test{g,group,frame,panel,count,eligible};
        for(int i=first;i<first+faces;i++){
            auto f=tris.at(i);
            if(f[0]<0||level[i]>=miss)continue;
            Q abc[3];
            V points[3];
            U id[3];
            for(int j=0;j<3;j++){
                int k=f[j];
                assert(k>=start&&k<start+num);
                id[j]=k;abc[j]=sites[k].uv;points[j]=V(sites[k].p);
            }
            double area=.5*wedge(abc[1]-abc[0],abc[2]-abc[0]);
            assert(area>0.);
            state[i]=test.certify(abc,3,id,points,3,level[i],area);
        }
    }
    result(count,eligible,state);
    return 0;
}
