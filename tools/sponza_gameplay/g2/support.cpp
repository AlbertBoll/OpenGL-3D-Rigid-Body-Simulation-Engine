// Independent finite-segment checks against the actual compact GEHF addresses.
// The receiver is reconstructed in double from the hit's original primitive.
#include "geometry.h"
#include <bit>
#include <iomanip>
using U=uint32_t;
using F=glm::vec3;
struct A { U lane; float u,v; };
struct Site { F p,n; };
struct Address { U kind=0; U id[3]{}; F w{1,0,0}; };
struct Link { U lane,code; };
struct Result {U kind,id[3]; F weights;};
static_assert(sizeof(A)==12 && sizeof(Site)==24 && sizeof(Link)==8 && sizeof(Result)==28);
template<class T>vector<T> get(string path,bool numpy=false){
    ifstream f(path,ios::binary|ios::ate);
    size_t start=0,n=size_t(f.tellg());
    assert(f && n>0);
    if(numpy){
        f.seekg(8);uint16_t count=0;
        f.read((char*)&count,2);start=count+10;
    }
    assert((n-start)%sizeof(T)==0);
    vector<T> q((n-start)/sizeof(T));
    f.seekg(start);f.read((char*)q.data(),n-start);assert(f);
    return q;
}
float cross(glm::vec2 a,glm::vec2 b){return a.x*b.y-a.y*b.x;}
struct Field {
    vector<U> hdr,after,tree;
    vector<Site> panels,cells,base,contact;
    vector<Link> table;
    explicit Field(const string& p):
        hdr(get<U>(p+"/topology/prefix.bin")),after(get<U>(p+"/topology/suffix.bin")),tree(get<U>(p+"/complete/tree.bin")),
        panels(get<Site>(p+"/planes/sites.npy",true)),cells(get<Site>(p+"/cellplan/sites.npy",true)),base(get<Site>(p+"/baseplan/sites.npy",true)),
        contact(get<Site>(p+"/cover05/sites.bin")),table(get<Link>(p+"/secondary2/direct.bin")){
        assert(hdr.size()==hdr[10] && hdr[11]+after.size()==hdr[2] && tree.size()==tree[10]);
        assert(hdr[7]==panels.size() && tree[5]==cells.size()+contact.size() && tree[11]==4 && tree[15]==cells.size());
    }
    U word(U i) const {return i<hdr.size()?hdr.at(i):after.at(i-hdr[11]);}
    float real(U i) const {return bit_cast<float>(word(i));}
    F axis(U i) const {return F(real(i),real(i+1),real(i+2));}
    glm::vec2 vertex(U i) const {U a=hdr[9]+2*i;return {real(a),real(a+1)};}
    Address pick(U lane,F p)const{
        auto entry=lower_bound(table.begin(),table.end(),lane,[](Link a,U b){return a.lane<b;});
        assert(entry!=table.end() && entry->lane==lane);
        Address d;
        d.id[0]=entry->code&0x7fffffffu;
        d.kind=entry->code>>31 ? 0u:1u; // separate base, or a shared single leaf
        U b=16+(lane>>5)*2,x=1u<<(lane&31),mask=hdr.at(b);
        U second=tree[13]+2*(lane>>5),support=tree.at(second);
        if(support&x){
            U s=tree.at(tree.at(second+1)+popcount(support&(x-1)));
            U kind=(s&0x40000000u)?1:2,id=s&0x3fffffffu;
            for(int j=0;kind==2;j++){
                assert(j<30 && id>=tree[14]);
                U at=tree[9]+3*id,f=tree.at(at),dest=tree.at(at+2),k=16+3*(f>>5),left=f&3;
                F dir{bit_cast<float>(tree.at(k)),bit_cast<float>(tree.at(k+1)),bit_cast<float>(tree.at(k+2))};
                float v=glm::dot(p,dir)-bit_cast<float>(tree.at(at+1));
                assert(!(f&16));
                if(v<0){kind=left;id=left==1?dest:id+1;}
                else {kind=(f>>2)&3;id=kind==1?dest+(left==1):left==2?dest:id+1;}
            }
            assert(kind==1 && id>=tree[15] && id<tree[5]);
            d={4,{id-tree[15]}};
        }
        if(!(mask&x))return d;
        U s=hdr.at(hdr.at(b+1)+popcount(mask&(x-1)));
        if(s&0x80000000u){
            U kind=(s&0x40000000u)?1:2,id=s&0x3fffffffu;
            for(int j=0;j<=30;j++){
                if(!kind)return d;
                if(kind==1)return Address{2,{id}};
                U at=tree[9]+3*id,f=tree.at(at),dest=tree.at(at+2),k=16+3*(f>>5),left=f&3;
                F axis{bit_cast<float>(tree[k]),bit_cast<float>(tree[k+1]),bit_cast<float>(tree[k+2])};
                float v=glm::dot(p,axis)-bit_cast<float>(tree[at+1]);
                if((f&16) && abs(v)<.000002f*(1.f+max({abs(p.x),abs(p.y),abs(p.z)})))return d;
                if(v<0){kind=left;id=left==1?dest:id+1;}
                else {kind=(f>>2)&3;id=kind==1?dest+(left==1):left==2?dest:id+1;}
            }
            assert(false);
        }
        F r=p-axis(s);
        glm::vec2 xy(glm::dot(r,axis(s+3)),glm::dot(r,axis(s+6)));
        glm::ivec2 dim(hdr[s+9],hdr[s+10]);
        glm::vec2 pos=xy*real(s+11);
        auto cell=glm::clamp(glm::ivec2(glm::floor(pos)),glm::ivec2(0),dim-1);
        auto fine=glm::clamp(glm::ivec2(glm::floor((pos-glm::vec2(cell))*4.f)),glm::ivec2(0),glm::ivec2(3));
        U bin=hdr[s+12]+cell.x+cell.y*dim.x,sub=1u<<(fine.x+4*fine.y),baseId=hdr[s+13];
        for(U i=word(bin);i<word(bin+1);i++){
            U ref=word(i);
            if(!((ref>>16)&sub))continue;
            U code=word(hdr[s+14]+(ref&65535)),g=code>>29,ids[3]{};
            if(g<6){
                U delta=word(hdr[11]+1+((code>>16)&8191));
                ids[0]=baseId+(code&65535);ids[1]=ids[0]+int16_t(delta);ids[2]=ids[0]+int16_t(delta>>16);
            }else{
                U a=hdr[11]+1+word(hdr[11])+hdr[8]+2*(code&0x1fffffffu);
                ids[0]=baseId+(word(a)&65535);ids[1]=baseId+(word(a)>>16);
                ids[2]=baseId+(word(a+1)&65535);g=word(a+1)>>16;
            }
            auto a=vertex(ids[0]),ab=vertex(ids[1])-a,ac=vertex(ids[2])-a,ap=xy-a;
            float det=cross(ab,ac),v=cross(ap,ac),w=cross(ab,ap);
            const float guard[]={0.,.00001f,.0001f,.001f,.01f,.05f};
            assert(g<6);
            F weights(det-v-w,v,w);
            if(det>0 && min({weights.x,weights.y,weights.z})>=guard[g]*det)
                return Address{3,{ids[0],ids[1],ids[2]},weights/(weights.x+weights.y+weights.z)};
        }
        return d;
    }
};
// Verify the *finite* receiver-to-site segment with the same endpoint
// tolerance as the certified geometry. Report the nearest face if blocked.
int blocker(const Geometry& g,V a,V b,int owner,double& metres){
    if(!g.blocked(a,b,2.e-7))return -1;
    V d=b-a;
    metres=glm::length(d)-2.e-7;
    d=glm::normalize(d);
    Aabb bounds;bounds.add(F(a));bounds.add(F(b));
    bounds.lo-=F(4.e-6);bounds.hi+=F(4.e-6);
    int face=-1;
    g.visit(bounds,[&](int i){
        if(i==owner)return;
        const Triangle& t=g.tri[i];
        V x=t[1]-t[0],y=t[2]-t[0],p=a-t[0],h=glm::cross(d,y),k=glm::cross(p,x);
        double den=glm::dot(x,h);
        if(abs(den)<1.e-17)return;
        double u=glm::dot(p,h)/den,v=glm::dot(d,k)/den,z=glm::dot(y,k)/den;
        if(u>=0 && v>=0 && u+v<=1 && z>2.e-7 && z<metres){metres=z;face=i;}
    });
    return face;
}
int main(int argc,char** argv){
    assert(argc==3);
    Geometry g(argv[1]);
    Field field(argv[2]);
    auto hits=get<A>("query.bin");
    ofstream log("failures.csv"),records("result.bin",ios::binary);
    log<<setprecision(13)<<"row,lane,kind,site,blocker,distance,length,npos,ntap,tilt,plane\n";
    size_t checked=0,failed=0;
    for(size_t i=0;i<hits.size();i++){
        auto& h=hits[i];
        auto& t=g.tri.at(h.lane/2);
        V p=t[0]+(t[1]-t[0])*double(h.u)+(t[2]-t[0])*double(h.v);
        V n=glm::normalize(t.areaNormal())*(h.lane&1?-1.:1.);
        auto d=field.pick(h.lane,F(p));
        put(records,Result{d.kind,{d.id[0],d.id[1],d.id[2]},d.w});
        for(int k=0;k<(d.kind==3?3:1);k++){
            if(d.w[k]<=0)continue;
            auto& q=(d.kind==4?field.contact:d.kind==3?field.panels:d.kind==0?field.base:field.cells).at(d.id[k]);
            double tilt=glm::dot(n,V(q.n));
            assert(tilt>.98);
            ++checked;
            double z=0;
            int wall=blocker(g,p,V(q.p),h.lane/2,z);
            if(wall>=0){
                auto& o=g.tri[wall];
                V w=glm::normalize(o.areaNormal());
                log<<i<<','<<h.lane<<','<<d.kind<<','<<d.id[k]<<','<<wall<<','<<z<<','<<glm::length(V(q.p)-p)
                   <<','<<glm::dot(p-o[0],w)<<','<<glm::dot(V(q.p)-o[0],w)<<','<<tilt<<','<<glm::dot(V(q.p)-p,n)<<'\n';
                ++failed;
            }
        }
    }
    assert(records && log);
    cout<<hits.size()<<" receivers "<<checked<<" paths "<<failed<<" intersections\n";
}
