// Batch first intersections using the existing Bistro offline ABI. CPU only.
#include "transport.h"
namespace {
    struct WorldQuery {
        std::vector<Triangle> mesh;
        Device device;
        WorldQuery(const wchar_t* lib, const vec3* p, unsigned n) : mesh(n) {
            for (unsigned i=0;i<n;++i)
                for (unsigned j=0;j<3;++j) mesh[i].v[j].p=p[3*i+j];
            device.build(lib,mesh);
        }
    };
    struct Output { int face; float distance,u,v; };
    static_assert(sizeof(Output)==16 && sizeof(vec3)==12);
}

extern "C" __declspec(dllexport) void* build(const wchar_t* lib, const vec3* p, unsigned n) {
    try { return new WorldQuery(lib,p,n); }
    catch(...) { return nullptr; }
}
extern "C" __declspec(dllexport) void release(WorldQuery* w) { delete w; }
extern "C" __declspec(dllexport) void query(WorldQuery* w, int n, const vec3* origins,
        const vec3* directions, float nearT, const float* distances, Output* out) {
    auto& d=w->device;
    #pragma omp parallel for num_threads(8) schedule(dynamic,256) if(n>=4096)
    for(int k=0;k<n;++k){
        Ray r{origins[k],nearT,directions[k],0.f,distances[k],~0u,0u,0u};
        r.face=r.geom=missing;
        d.closest(d.scene,&r,nullptr);
        out[k]={r.geom==missing?-1:int(r.face),r.farT,r.u,r.v};
    }
}
