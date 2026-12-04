#pragma once

#include "Project/ProjectAsset.h"
#include "Core/RuntimeAssets.h"
#include "Core/Utf8Path.h"
#include "Assets/AsyncUploadQueue.h"
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#include <fstream>
#include <set>

// Private, rebuildable cache of the studio's final RGBA pixels. All filesystem
// and fingerprint work runs on the decode worker. Cache failure is just a miss.
namespace GEngine::Editor::ThumbnailDisk
{
    constexpr int Side=192;
    constexpr int SceneWidth=512,SceneHeight=288;
    constexpr size_t MaxBytes=SceneWidth*SceneHeight*4, MaxFiles=1024;
    // Large scene cards have thousands of independently editable source files.
    // Bound their dependency inventory in bytes, including vector growth and set nodes.
    constexpr size_t SceneMetadataBytes=4*MaxBytes;
    inline bool ValidExtent(int w,int h)
    {
        return (w>0 && w<=Side && h>0 && h<=Side) || (w==SceneWidth && h==SceneHeight);
    }
    inline std::optional<std::filesystem::path> DependencyPath(const Project::Descriptor& project,const std::string& uri)
    {
        if(uri.starts_with("runtime://Images/SkyBox/")){
            auto path=RuntimeAssets::TryFile(uri.substr(10));
            return path?std::optional(PathFromUtf8(*path)):std::nullopt;
        }
        auto file=Project::ResolveAssetUri(project,uri);
        return file?std::optional(*file):std::nullopt;
    }
    constexpr uint64_t Seed=14695981039346656037ull;
    inline uint64_t Hash(std::span<const std::byte> bytes,uint64_t h=Seed)
    {
        for(auto b:bytes){h^=std::to_integer<unsigned>(b);h*=1099511628211ull;}
        return h;
    }
    inline uint64_t Hash(std::string_view text){return Hash(std::as_bytes(std::span(text)));}
    struct Signature
    {
        uint64_t revision=Seed;
        std::array<unsigned char,32> sha256{};
        bool operator==(const Signature&) const=default;
    };
    inline std::optional<Signature> Fingerprint(const std::filesystem::path& path,const Asset::UploadCancellation* stop=nullptr)
    {
        std::ifstream in(path,std::ios::binary);
        if(!in)return {};
        BCRYPT_HASH_HANDLE hash{};
        if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)<0)return {};
        struct Release {BCRYPT_HASH_HANDLE h;~Release(){BCryptDestroyHash(h);}} release{hash};
        Signature result;std::array<char,32768> block;
        while(in){
            if(stop && stop->StopRequested())return {};
            in.read(block.data(),block.size());const auto n=static_cast<unsigned long>(in.gcount());
            result.revision=Hash(std::as_bytes(std::span(block.data(),n)),result.revision);
            if(n&&BCryptHashData(hash,reinterpret_cast<unsigned char*>(block.data()),n,0)<0)return {};
        }
        if(!in.eof()||in.bad()||BCryptFinishHash(hash,result.sha256.data(),32,0)<0)return {};
        return result;
    }
    struct Dependency {std::string uri;Signature hash;};
    constexpr size_t FileCost=2*sizeof(Dependency),IdCost=sizeof(uint64_t)+4*sizeof(void*);
    struct Entry
    {
        std::string key;
        std::vector<Dependency> files;
        std::set<uint64_t> ids;
        // Scene dependencies identified by production admission, fingerprinted by the disk worker.
        std::set<std::string> pendingFiles;
        std::filesystem::file_time_type started{};
        int w=Side,h=Side;
        bool topLeft{};
        size_t fileBytes{};
        std::vector<std::byte> pixels;
        bool Fits(size_t fileCount,size_t idCount) const
        {
            if(w!=SceneWidth)return fileCount<=MaxFiles && idCount<=MaxFiles;
            return fileCount<=SceneMetadataBytes/FileCost && idCount<=(SceneMetadataBytes-fileBytes)/IdCost;
        }
        bool ChargeFile(size_t length)
        {
            if(w!=SceneWidth)return Fits(files.size()+1,ids.size());
            if(length>8192 || FileCost+length+1>SceneMetadataBytes-fileBytes)return false;
            fileBytes+=FileCost+length+1;
            return Fits(files.size()+1,ids.size());
        }
        bool Append(const Project::Descriptor& project,const std::string& uri,const Asset::UploadCancellation* stop)
        {
            if(!ChargeFile(uri.size()))return false;
            auto path=DependencyPath(project,uri);
            auto hash=path?Fingerprint(*path,stop):std::nullopt;
            if(hash)files.push_back({uri,*hash});
            return hash.has_value();
        }
        bool Track(const Project::Descriptor& project,const std::string& uri,const Asset::UploadCancellation* stop=nullptr)
        {
            return std::ranges::any_of(files,[&](const auto& d){return d.uri==uri;}) || Append(project,uri,stop);
        }
    };
    inline std::filesystem::path Slot(const std::filesystem::path& directory,std::string_view key,int way)
    {return directory/std::format("{:02x}-{}.rgba",Hash(key)%256,way);}
    template<typename T> bool Read(std::istream& in,T& n)
    {return bool(in.read(reinterpret_cast<char*>(&n),sizeof(n)));}
    template<typename T> void Write(std::ostream& out,const T& n)
    {out.write(reinterpret_cast<const char*>(&n),sizeof(n));}
    inline bool String(std::istream& in,std::string& s)
    {
        uint32_t n{};if(!Read(in,n)||!n||n>8192)return false;
        s.resize(n);return bool(in.read(s.data(),n));
    }
    inline void String(std::ostream& out,const std::string& s){Write(out,uint32_t(s.size()));out.write(s.data(),s.size());}
    inline bool Load(const std::filesystem::path& directory,const Project::Descriptor& project,Entry& dst,
                     const Asset::UploadCancellation& stop)
    {
        for(int way=0;way<2;++way){
            std::ifstream in(Slot(directory,dst.key,way),std::ios::binary);
            Entry e;uint32_t files{},ids{},origin{};uint64_t sum{};
            if(!String(in,e.key)||e.key!=dst.key||!Read(in,e.w)||!Read(in,e.h)||!Read(in,origin)
                ||!ValidExtent(e.w,e.h)||origin>1||!Read(in,files)||!files||!e.Fits(files,0))continue;
            e.topLeft=origin!=0;
            for(uint32_t i=0;i<files;++i){
                Dependency d;if(!String(in,d.uri)||!e.ChargeFile(d.uri.size())||!Read(in,d.hash))return false;
                auto path=DependencyPath(project,d.uri);
                if(!path||Fingerprint(*path,&stop)!=d.hash)return false;
                e.files.push_back(std::move(d));
            }
            if(!Read(in,ids)||!e.Fits(files,ids))return false;
            for(uint32_t i=0;i<ids;++i){uint64_t id;if(!Read(in,id))return false;e.ids.insert(id);}
            e.pixels.resize(size_t(e.w)*e.h*4);
            if(!Read(in,sum)||!in.read(reinterpret_cast<char*>(e.pixels.data()),e.pixels.size())||Hash(e.pixels)!=sum)return false;
            dst=std::move(e);return true;
        }
        return false;
    }
    inline void Save(const std::filesystem::path& directory,const Entry& e)
    {
        if(!ValidExtent(e.w,e.h)||e.files.empty()||!e.Fits(e.files.size(),e.ids.size())||e.pixels.size()!=size_t(e.w)*e.h*4)return;
        std::error_code ec;std::filesystem::create_directories(directory,ec);if(ec)return;
        auto path=Slot(directory,e.key,0);
        auto oldest=std::filesystem::file_time_type::max();
        for(int i=0;i<2;++i){
            auto slot=Slot(directory,e.key,i);std::ifstream in(slot,std::ios::binary);std::string key;
            if(!String(in,key)||key==e.key){path=slot;break;}
            auto age=std::filesystem::last_write_time(slot,ec);if(!ec&&age<oldest){oldest=age;path=slot;}
        }
        auto tmp=path;tmp+=std::format(".{}.{}.tmp",GetCurrentProcessId(),GetCurrentThreadId());
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return;
        String(out,e.key);Write(out,e.w);Write(out,e.h);Write(out,uint32_t(e.topLeft));Write(out,uint32_t(e.files.size()));
        for(const auto& d:e.files){String(out,d.uri);Write(out,d.hash);}
        Write(out,uint32_t(e.ids.size()));for(auto id:e.ids)Write(out,id);
        Write(out,Hash(e.pixels));out.write(reinterpret_cast<const char*>(e.pixels.data()),e.pixels.size());out.close();
        if(!out||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))std::filesystem::remove(tmp,ec);
    }
}
