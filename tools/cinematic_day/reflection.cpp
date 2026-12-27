// Keyed GERV v2. Cast the original six orthographic axes and eight corners
// against the complete static opaque triangle set, including off-screen geometry.
#include "transport.h"
#include <iostream>
#include <thread>
#include <atomic>

int main(int argc,char** argv) {
    check(argc==5,"reflection world.f32 embree.dll key size");
    const std::string key=argv[3];
    const int size=std::stoi(argv[4]);
    check(key.size()==64 && size>=512 && size<=1024,"header");
    auto xyz=read<vec3>(argv[1]);
    std::ifstream src("input.txt");
    unsigned total,mapped,rows;
    src>>total>>mapped>>rows;
    check(3*total==xyz.size()&&total==mapped,"source");
    std::vector<Triangle> triangles;
    triangles.reserve(total);
    vec3 lo(1.e8f),hi(-1.e8f);
    unsigned opaque=0;
    for(unsigned i=0;i<rows;++i) {
        unsigned first,n,base,solid,two;
        src>>first>>n>>base>>solid>>two;
        check(src && first==base && first+n<=total,"draw");
        if(!solid)continue;
        ++opaque;
        for(unsigned f=first;f<first+n;++f) {
            auto& t=triangles.emplace_back();
            for(unsigned k=0;k<3;++k) {
                auto p=xyz[3*f+k];
                lo=glm::min(lo,p);hi=glm::max(hi,p);
                t.v[k].p=p;
            }
        }
    }
    std::vector<vec3>().swap(xyz);
    Device device;
    device.build(argv[2],triangles);
    std::cout<<"draws "<<opaque<<" faces "<<triangles.size()<<" seconds "<<elapsed()<<std::endl;
    const dvec3 c=(dvec3(lo)+dvec3(hi))*.5, half=(dvec3(hi)-dvec3(lo))*.5+.01;
    struct Header {
        char magic[8]; unsigned pitch,planes; vec3 center,extent,origin;float reach;
        unsigned char digest[32];
    } h{{},unsigned(size),14,vec3(c),vec3(half),vec3(0.f),float(length(2.*half)+length(c)+.1)};
    static_assert(sizeof(Header)==88);
    std::memcpy(h.magic,"GERV0002",8);
    for(int i=0;i<32;++i)h.digest[i]=static_cast<unsigned char>(std::stoul(key.substr(2*i,2),nullptr,16));
    std::vector<unsigned short> depths(size_t(size)*size*14);
    std::atomic_int task{};
    auto cast=[&]() {
        for(int row=task++;row<14*size;row=task++) {
            int r=row%size,i=row/size;
            dvec3 d(0.);
            if(i<6)d[i%3]=(i<3?1.:-1.);
            else {
                for(int j=0;j<3;++j)d[j]=((i-6)&(1<<j))?1.:-1.;
                d=normalize(d);
            }
            dvec3 u=normalize(cross(std::abs(d.y)>.9?dvec3(0,0,1):dvec3(0,1,0),d));
            dvec3 v=cross(d,u);
            double z=dot(abs(d),half);
            dvec3 center=c+d*z+v*dot(abs(v),half)*(2.*(r+.5)/size-1.);
            for(int j=0;j<size;++j) {
                auto p=center+u*dot(abs(u),half)*(2.*(j+.5)/size-1.);
                Ray ray{vec3(p),0.f,vec3(-d),0.f,float(2*z),~0u,0u,0u};
                ray.face=ray.geom=missing;
                device.closest(device.scene,&ray,nullptr);
                double t=ray.geom==missing?1.:std::clamp(ray.farT/(2*z),0.,1.);
                depths[size_t(row)*size+j]=static_cast<unsigned short>(std::nearbyint(t*65535.));
            }
        }
    };
    std::vector<std::thread> workers;
    for(int j=0;j<8;++j)workers.emplace_back(cast);
    for(auto& t:workers)t.join();
    for(int i=0;i<14;++i) {
        const auto begin=depths.begin()+size*i*size;
        auto hit=std::count_if(begin,begin+size*size,[](auto d){return d<65535;});
        check(hit>0,"missing plane");
        std::cout<<"layer "<<i<<" hits "<<hit<<'\n';
    }
    check(!fs::exists("depth.gerv"),"replacement");
    std::ofstream f("depth.gerv",std::ios::binary);
    save(f,&h);save(f,depths.data(),depths.size());f.close();
    check(bool(f),"depth write");
    std::cout<<"rays "<<depths.size()<<" seconds "<<elapsed()<<std::endl;
}
