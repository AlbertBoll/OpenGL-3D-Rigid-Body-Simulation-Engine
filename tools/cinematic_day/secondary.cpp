// GELM fallback for every non-degenerate oriented triangle. Reuse only a
// complete single-leaf answer on that very same triangle and side. No
// averaging between different walls, primitives, or front and rear faces.
#include "geometry.h"
using U=uint32_t;
struct Origin {glm::vec3 point,normal;};
struct Root {U lane,code,n,cuts,why;};
struct Pick {U lane,source;};
constexpr U resample=0x80000000u;
int main(int argc,char** argv){
    assert(argc==3);
    Geometry g(argv[1]);
    ifstream roots(string(argv[2])+"/roots.bin",ios::binary);
    assert(roots);
    vector<U> single(2*g.tri.size(),~0u);
    Root row{};
    U next=0;
    while(roots.read((char*)&row,sizeof(row))){
        if(row.code&resample){
            assert(row.n==1 && (row.code&~resample)==next);
            single.at(row.lane)=next;
        }
        next+=row.n;
    }
    assert(roots.eof());
    ofstream picks("direct.bin",ios::binary),positions("samples.bin",ios::binary);
    ofstream exceptions("exceptions.csv");
    exceptions<<"lane,reason\n";
    U reused=0,n=0,clipped=0,tiny=0,shortened=0;
    for(const auto& r:g.rows)for(int i=0;i<r.count;++i){
        const auto& t=g.tri[r.start+i];
        V a=t.areaNormal();
        double len=glm::length(a);
        for(int s=0;s<=r.two;++s){
            const U lane=2*(r.first+i)+s;
            if(len<=2.e-11){
                assert(len==0.);
                exceptions<<lane<<",degenerate\n";
                tiny++;continue;
            }
            if(single[lane]!=~0u){
                ++reused;
                put(picks,Pick{lane,single[lane]});continue;
            }
            V normal=a*((s?-1.:1.)/len);
            V p=(t[0]+t[1]+t[2])/3.;
            double minimum=std::max(.000001,4.*1.1920928955078125e-7*std::max({abs(p.x),abs(p.y),abs(p.z)}));
            double lift=offset;
            auto clear=[&]{
                V q=V(glm::vec3(p+normal*lift));
                return glm::dot(q-p,normal)>1.e-7 && !g.blocked(p,q,1.e-7);
            };
            while(!clear() && lift>minimum)lift=std::max(minimum,lift*.5);
            if(lift<offset)++shortened;
            if(!clear()){
                // Resolve an ambiguous centroid by another point inside
                // the same triangle. Do not send it through the blocker.
                ++clipped;
                V c=p;
                for(int k=0;k<3 && !clear();++k)p=c*.95+t[k]*.05;
                if(!clear())for(int k=0;k<3 && !clear();++k)p=c*.4+t[k]*.6;
                if(!clear())for(int k=0;k<3 && !clear();++k)p=c*.1+t[k]*.9;
                // Slivers can be narrower than the starting lift. Search
                // strictly inside the original face down to a representable
                // positive distance. Test the *rounded* segment, including
                // the last fraction of a micrometre, before accepting it.
                bool found=clear();
                for(int grid:{4,11,23,47}){
                    if(found)break;
                    for(int y=1;y<grid-1 && !found;++y)for(int x=1;x<grid-y && !found;++x){
                        p=(t[0]*double(grid-x-y)+t[1]*double(x)+t[2]*double(y))/double(grid);
                        for(double step=minimum;step>=1.e-7;step*=.72){
                            V q=V(glm::vec3(p+normal*step));
                            if(glm::dot(q-p,normal)>2.e-7 && !g.blocked(p,q,1.e-8)){
                                lift=step;
                                found=true;
                                break;
                            }
                        }
                    }
                }
                if(!found){std::cerr<<"no clear point on "<<lane<<endl;return 1;}
                exceptions<<lane<<",offset centroid\n";
            }
            put(positions,Origin{glm::vec3(p+normal*lift),glm::vec3(normal)});
            put(picks,Pick{lane,resample|n++});
        }
    }
    cout<<"direct "<<reused+n<<" reused "<<reused<<" new "<<n<<" lowered "<<shortened
        <<" shifted "<<clipped<<" degenerate "<<tiny<<endl;
    return positions&&picks&&exceptions?0:1;
}
