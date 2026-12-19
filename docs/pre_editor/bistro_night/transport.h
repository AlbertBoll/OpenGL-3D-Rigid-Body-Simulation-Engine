// Independent offline reference solver. The Editor never loads Embree.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>
#include <omp.h>
#include <immintrin.h>
#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#define STBI_ONLY_PNG
#define STBI_NO_FAILURE_STRINGS
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image/stb_image.h>
using namespace glm;
using uint = unsigned;
namespace fs = std::filesystem;
constexpr float Pi = std::numbers::pi_v<float>;
void check(bool valid, const char* why) {
    if (!valid) throw std::runtime_error(why);
}
auto start = std::chrono::steady_clock::now();
double elapsed() {return std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();}
void room(size_t gib=1) {
    check(fs::space(fs::current_path()).available>(20ull+gib)<<30,"C: floor");
}
template<class T> void load(std::istream& f, T* p, size_t n=1) {
    check(bool(f.read(reinterpret_cast<char*>(p),sizeof(T)*n)),"incomplete input");
}
template<class T> void save(std::ostream& f, const T* p, size_t n=1) {
    check(bool(f.write(reinterpret_cast<const char*>(p),sizeof(T)*n)),"output failure");
}
template<class T> void write(const fs::path& p,const std::vector<T>& v) {
    room(1+(v.size()*sizeof(T)>>30));
    check(!fs::exists(p),"would replace output");
    std::ofstream f(p,std::ios::binary);
    save(f,v.data(),v.size());
    f.close();check(bool(f),"close failed");
}
template<class T> std::vector<T> read(const fs::path& p) {
    std::ifstream f(p,std::ios::binary);
    size_t bytes=fs::file_size(p);
    check(bytes%sizeof(T)==0,"unexpected size");
    std::vector<T> v(bytes/sizeof(T));load(f,v.data(),v.size());return v;
}
constexpr unsigned missing=~0u;
vec3 unit(vec3 n) {return n*(1.f/std::sqrt(std::max(dot(n,n),1.e-30f)));}
float high(vec3 v){return std::max({v.x,v.y,v.z});}
float Y(vec3 v) {return dot(v,vec3(.2126f,.7152f,.0722f));}
struct Basis {
    vec3 t,b;
    explicit Basis(vec3 n) {
        t=unit(cross(std::abs(n.z)<.95f ? vec3(0,0,1) : vec3(1,0,0),n));
        b=cross(n,t);
    }
};
uint mix32(uint x) {
    x^=x>>16; x*=0x7feb352d; x^=x>>15; x*=0x846ca68b;return x^(x>>16);
}
float random01(uint x){return float(mix32(x)>>8)*(1.f/16777216.f);}
struct Vertex {vec3 p,n;vec2 uv;};
struct Triangle {Vertex v[3];};
static_assert(sizeof(Triangle)==96);
struct Source {vec3 center;float radius;vec3 normal;uint mat;};
struct Texture {
    int w{},h{};
    std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> data{nullptr,stbi_image_free};
    explicit Texture(const std::string& path){
        int n=0;
        data.reset(stbi_load(path.c_str(),&w,&h,&n,4));
        check(data!=nullptr,"decode");
    }
    const stbi_uc* get(vec2 uv) const {
        vec2 q=fract(vec2(uv.x,1-uv.y));
        return data.get()+4*(std::min(int(q.x*w),w-1)+w*std::min(int(q.y*h),h-1));
    }
};
std::array<float,256> srgb;
struct Material {
    uint two;
    vec3 emit;
    Texture *color,*orm,*em;
    static vec3 rgb(const stbi_uc* p){return {srgb[p[0]],srgb[p[1]],srgb[p[2]]};}
    vec3 emission(vec2 uv) const {return em?emit*rgb(em->get(uv)):emit;}
    vec3 diffuse(vec2 uv) const {
        auto p=color->get(uv);
        float metal=orm?orm->get(uv)[2]*(1.f/255):1;
        return rgb(p)*(.96f*(1-metal));
    }
};
// Public Embree 4.4.0 C ABI, single-level triangle scene, no filters or instances.
// Keep tail space for build-dependent instance IDs. The module and its TBB are
// loaded only from the specified Blender installation in this offline process.
struct alignas(16) Ray {
    vec3 o;float nearT;
    vec3 d;float time;
    float farT;uint mask,id,flags;
    vec3 normal;float u,v;
    uint face,geom;
    uint instance[32];
};
static_assert(offsetof(Ray,normal)==48 && offsetof(Ray,geom)==72);
struct Device {
    HMODULE lib{};
    void *device{},*scene{};
    using Intersect=void(*)(void*,Ray*,const void*);
    Intersect closest{};
    template<class T> T fn(const char* name) {
        auto p=GetProcAddress(lib,name); check(p!=nullptr,name);return std::bit_cast<T>(p);
    }
    void build(const fs::path& dll,std::vector<Triangle>& tris) {
        lib=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        check(lib!=nullptr,"Embree unavailable");
        device=fn<void*(*)(const char*)>("rtcNewDevice")(nullptr);
        check(device && fn<intptr_t(*)(void*,int)>("rtcGetDeviceProperty")(device,0)==40400,"Embree version");
        scene=fn<void*(*)(void*)>("rtcNewScene")(device);
        fn<void(*)(void*,uint)>("rtcSetSceneFlags")(scene,4);
        void* g=fn<void*(*)(void*,uint)>("rtcNewGeometry")(device,0);
        fn<void(*)(void*,uint,uint,uint,const void*,size_t,size_t,size_t)>("rtcSetSharedGeometryBuffer")(
            g,1,0,0x9003,tris.data(),0,sizeof(Vertex),tris.size()*3);
        auto* ix=static_cast<uint*>(fn<void*(*)(void*,uint,uint,uint,size_t,size_t)>("rtcSetNewGeometryBuffer")(
            g,0,0,0x5003,12,tris.size()));
        check(ix!=nullptr,"index storage");
        std::iota(ix,ix+tris.size()*3,0u);
        fn<void(*)(void*)>("rtcCommitGeometry")(g);
        fn<uint(*)(void*,void*)>("rtcAttachGeometry")(scene,g);
        fn<void(*)(void*)>("rtcReleaseGeometry")(g);
        fn<void(*)(void*)>("rtcCommitScene")(scene);
        check(fn<int(*)(void*)>("rtcGetDeviceError")(device)==0,"build");
        closest=fn<Intersect>("rtcIntersect1");
    }
    ~Device() {
        if(scene)fn<void(*)(void*)>("rtcReleaseScene")(scene);
        if(device)fn<void(*)(void*)>("rtcReleaseDevice")(device);
        if(lib)FreeLibrary(lib);
    }
};
struct World {
    std::vector<Triangle> tris;
    std::vector<Material> mats;
    std::vector<uint> material,emitter,side;
    std::vector<Source> lights;
    std::map<std::string,Texture> textures;
    Device device;
    uint sides=0;
    explicit World(const fs::path& lab,const fs::path& dll,bool geometryOnly=false) {
        for(int i=0;i<256;i++) {
            float s=i/255.f;srgb[i]=s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);
        }
        tris=read<Triangle>(lab/"mesh/triangles.bin");
        std::ifstream input(lab/"inputs/objects.bin",std::ios::binary),images(lab/"inputs/textures.bin",std::ios::binary);
        uint n,m,k; load(input,&n);load(input,&m);load(input,&k);
        check(n==tris.size() && m && k,"objects");
        material.resize(n);emitter.resize(n);lights.resize(k);mats.resize(m);side.resize(n);
        load(input,material.data(),n);load(input,emitter.data(),n);load(input,lights.data(),k);
        for(auto& mat:mats) {
            load(images,&mat.two); load(images,&mat.emit);
            for(auto p:{&mat.color,&mat.orm,&mat.em}) {
                uint size;load(images,&size);
                if(!size){*p=nullptr;continue;}
                std::string name(size,' ');load(images,name.data(),size);
                if(geometryOnly && (!mat.two || p!=&mat.color)){*p=nullptr;continue;}
                *p=&textures.try_emplace(name,name).first->second;
            }
            check((mat.color || (geometryOnly && !mat.two)) && mat.two<=1,"material");
        }
        for(uint i=0;i<n;i++){
            check(material[i]<m && (emitter[i]==missing || emitter[i]<k),"triangle");
            side[i]=sides; sides+=1+mats[material[i]].two;
        }
        device.build(dll,tris);
        printf("%.2f scene %u faces %u oriented sides %u lights\n",elapsed(),n,sides,k);
    }
    const Material& mat(uint i) const {return mats[material[i]];}
    struct Hit {uint tri,side;vec2 uv;vec3 point;};
    bool trace(vec3 p,vec3 d,float farT,Hit& hit,uint skip=missing) const {
        Ray r;
        r.o=p;r.d=d;r.nearT=0;r.time=0;r.farT=farT;r.mask=missing;r.flags=r.id=0;
        while(r.nearT<farT) {
            r.geom=missing;r.instance[0]=missing;
            device.closest(device.scene,&r,nullptr);
            if(r.geom==missing)return false;
            const uint f=r.face;
            const bool back=dot(r.normal,d)>0;
            const auto& m=mat(f);
            if(f!=skip && (!back || m.two)) {
                const auto& v=tris[f].v;
                const vec2 uv=v[0].uv*(1-r.u-r.v)+v[1].uv*r.u+v[2].uv*r.v;
                if(!m.two || m.color->get(uv)[3]>=128){
                    hit={f,side[f]+uint(back),uv,p+d*r.farT};
                    return true;
                }
            }
            r.nearT=std::bit_cast<float>(std::bit_cast<uint>(std::max(0.f,r.farT))+1);
            r.farT=farT;
        }
        return false;
    }
};
