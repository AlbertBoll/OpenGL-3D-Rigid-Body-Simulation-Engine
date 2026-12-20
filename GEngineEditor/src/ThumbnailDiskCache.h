#pragma once

#include "Project/ProjectAsset.h"
#include "Core/RuntimeAssets.h"
#include "Core/Utf8Path.h"
#include "Assets/AsyncUploadQueue.h"
#include <windows.h>
#include <bcrypt.h>
#include <winioctl.h>
#pragma comment(lib,"bcrypt.lib")
#include <fstream>
#include <set>
#include <map>
#include <mutex>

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
    inline std::optional<Signature> Fingerprint(const std::filesystem::path& path,const Asset::UploadCancellation* stop=nullptr,
                                                 bool modelRevision=true)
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
            if(modelRevision)result.revision=Hash(std::as_bytes(std::span(block.data(),n)),result.revision);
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
        struct Input {
            std::optional<Project::MaterialCache::Digest> digest;
            std::filesystem::file_time_type admitted;
        };
        std::map<std::string,Input> pendingFiles;
        std::string recipe;
        // Explicit camera bookmark, or all zeroes for the ordinary opening view.
        std::array<double,12> camera{};
        bool stale{};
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
        bool Include(const std::string& uri,uint64_t id=0,std::optional<Project::MaterialCache::Digest> expected={})
        {
            if(id)ids.insert(id);
            auto [p,added]=pendingFiles.try_emplace(uri,Input{expected,{}});
            if(!added && expected){
                if(p->second.digest && p->second.digest!=expected)return false;
                p->second.digest=expected;
            }
            return !uri.empty() && (!added || ChargeFile(uri.size())) && Fits(pendingFiles.size(),ids.size());
        }
        uint64_t Checksum() const
        {
            auto h=Hash(pixels);
            if(recipe.empty())return h; // Existing studio and v4 records.
            h=Hash(std::as_bytes(std::span(camera)),h);
            auto text=[&](const std::string& s){h=Hash(std::as_bytes(std::span(s.c_str(),s.size()+1)),h);};
            text(key);text(recipe);
            for(const auto& d:files){text(d.uri);h=Hash(std::as_bytes(std::span(d.hash.sha256)),h);}
            for(auto id:ids)h=Hash(std::as_bytes(std::span(&id,1)),h);
            return h;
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
    // A scene may reference the same gigabytes as several other cards. Reuse a
    // verified content signature only for the same native file and change record.
    // A filesystem without this proof takes the original full-content path.
    class SceneSignatures
    {
        struct Version {
            uint64_t volume{};
            std::array<unsigned char,16> id{};
            int64_t change{},usn{};
            uint64_t bytes{};
            auto operator<=>(const Version&) const=default;
        };
        struct Row {Version version;Signature signature;};
        static constexpr size_t Limit=12288;
        std::map<Version,Signature> known;
        std::mutex access;
        std::filesystem::path file;
        bool dirty{};
        static std::optional<Version> Identify(HANDLE handle)
        {
            FILE_ID_INFO id{};FILE_BASIC_INFO basic{};FILE_STANDARD_INFO standard{};
            if(!GetFileInformationByHandleEx(handle,FileIdInfo,&id,sizeof(id)) ||
               !GetFileInformationByHandleEx(handle,FileBasicInfo,&basic,sizeof(basic)) ||
               !GetFileInformationByHandleEx(handle,FileStandardInfo,&standard,sizeof(standard)) ||
               (basic.FileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return {};
            READ_FILE_USN_DATA request{2,3};
            alignas(8) std::array<std::byte,4096> buffer{};DWORD length{};
            if(!DeviceIoControl(handle,FSCTL_READ_FILE_USN_DATA,&request,sizeof(request),buffer.data(),
                static_cast<DWORD>(buffer.size()),&length,nullptr) || length<sizeof(USN_RECORD_COMMON_HEADER))return {};
            USN_RECORD_COMMON_HEADER header{};std::memcpy(&header,buffer.data(),sizeof(header));
            const size_t offset=header.MajorVersion==2?offsetof(USN_RECORD_V2,Usn):offsetof(USN_RECORD_V3,Usn);
            if((header.MajorVersion!=2 && header.MajorVersion!=3) || length<offset+sizeof(USN))return {};
            Version v{id.VolumeSerialNumber,{},basic.ChangeTime.QuadPart,0,static_cast<uint64_t>(standard.EndOfFile.QuadPart)};
            std::memcpy(v.id.data(),id.FileId.Identifier,v.id.size());std::memcpy(&v.usn,buffer.data()+offset,sizeof(v.usn));
            if(v.usn<=0 || !v.change)return {};
            return v;
        }
        void Open(const std::filesystem::path& directory)
        {
            if(!file.empty())return;
            file=directory/"scene-content-v1.bin";
            std::ifstream in(file,std::ios::binary|std::ios::ate);
            const auto bytes=in.tellg();
            if(bytes<=std::streamoff(sizeof(uint64_t)) || bytes>std::streamoff(sizeof(uint64_t)+Limit*sizeof(Row)))return;
            const size_t payload=size_t(bytes)-sizeof(uint64_t);
            if(payload%sizeof(Row))return;
            in.seekg(0);uint64_t sum{};std::vector<Row> rows(payload/sizeof(Row));
            if(!Read(in,sum) || !in.read(reinterpret_cast<char*>(rows.data()),payload) || Hash(std::as_bytes(std::span(rows)))!=sum)return;
            for(const auto& r:rows)known.emplace(r.version,r.signature);
        }
    public:
        size_t reused{},hashed{};uint64_t readBytes{};
        // Both the disk publisher and the reader run on the preparation queue.
        // Hold this lease for the batch, never on the graphics owner.
        auto Begin(const std::filesystem::path& directory)
        {
            std::unique_lock lock(access);
            Open(directory);
            reused=hashed=0;readBytes=0;
            return lock;
        }
        std::optional<Signature> Get(const std::filesystem::path& path,const Asset::UploadCancellation& stop,
                                     std::optional<std::filesystem::file_time_type> admitted={})
        {
            if(stop.StopRequested())return {};
            struct Reader {HANDLE file;~Reader(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}};
            Reader stable{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
            if(stable.file==INVALID_HANDLE_VALUE)return {};
            std::error_code ec;
            if(admitted && (std::filesystem::last_write_time(path,ec)>*admitted || ec))return {};
            const auto version=Identify(stable.file);
            if(version)if(auto it=known.find(*version);it!=known.end()){++reused;return it->second;}
            auto signature=Fingerprint(path,&stop,false);
            if(!signature)return {};
            ++hashed;if(version)readBytes+=version->bytes;
            if(version){
                if(known.size()>=Limit)known.erase(known.begin());
                known.emplace(*version,*signature);dirty=true;
            }
            return signature;
        }
        void Flush()
        {
            if(!dirty || file.empty())return;
            std::error_code ec;
            std::filesystem::create_directories(file.parent_path(),ec);
            if(ec)return;
            std::vector<Row> rows;rows.reserve(known.size());
            for(const auto& [version,signature]:known)rows.push_back({version,signature});
            auto tmp=file;tmp+=std::format(".{}.{}.tmp",GetCurrentProcessId(),GetCurrentThreadId());
            std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return;
            Write(out,Hash(std::as_bytes(std::span(rows))));
            out.write(reinterpret_cast<const char*>(rows.data()),rows.size()*sizeof(Row));out.close();
            if(out && MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING))dirty=false;
            else std::filesystem::remove(tmp,ec);
        }
    };
    // Read and verify the stored image only. This makes no claim about the
    // freshness of the scene and never follows a dependency into the project.
    inline bool ReadCachedImage(const std::filesystem::path& directory,Entry& dst,bool scene)
    {
        for(int way=0;way<2;++way){
            std::ifstream in(Slot(directory,dst.key,way),std::ios::binary);
            Entry e;uint32_t files{},ids{},origin{};uint64_t sum{};
            if(!String(in,e.key)||e.key!=dst.key||!Read(in,e.w)||!Read(in,e.h)||!Read(in,origin)
                ||!ValidExtent(e.w,e.h)||origin>1||!Read(in,files)||!files||!e.Fits(files,0))continue;
            if(scene && (e.w!=SceneWidth || e.h!=SceneHeight || origin))return false;
            e.topLeft=origin!=0;
            if(!dst.recipe.empty() && (!String(in,e.recipe) || !Read(in,e.camera)))return false;
            e.stale=scene;
            for(uint32_t i=0;i<files;++i){
                Dependency d;if(!String(in,d.uri)||!e.ChargeFile(d.uri.size())||!Read(in,d.hash))return false;
                e.files.push_back(std::move(d));
            }
            if(!Read(in,ids)||!e.Fits(files,ids))return false;
            for(uint32_t i=0;i<ids;++i){uint64_t id;if(!Read(in,id))return false;e.ids.insert(id);}
            e.pixels.resize(size_t(e.w)*e.h*4);
            if(!Read(in,sum)||!in.read(reinterpret_cast<char*>(e.pixels.data()),e.pixels.size())||
                in.peek()!=std::char_traits<char>::eof() || e.Checksum()!=sum)return false;
            dst=std::move(e);return true;
        }
        return false;
    }
    inline bool Load(const std::filesystem::path& directory,const Project::Descriptor& project,Entry& dst,
                     const Asset::UploadCancellation& stop,SceneSignatures* signatures=nullptr)
    {
            Entry e;e.key=dst.key;e.recipe=dst.recipe;
            if(!ReadCachedImage(directory,e,signatures!=nullptr))return false;
            e.stale=signatures && (e.recipe.empty() || e.recipe!=dst.recipe);
            // A changed or missing dependency invalidates freshness, never the
            // integrity of a previous scene image. Studio cards still require an exact hit.
            if(!e.stale)for(const auto& d:e.files){
                if(stop.StopRequested())return false;
                auto path=DependencyPath(project,d.uri);
                if(!signatures){
                    if(!path || Fingerprint(*path,&stop)!=d.hash)return false;
                }else{
                    auto current=path?signatures->Get(*path,stop):std::nullopt;
                    if(!current || current->sha256!=d.hash.sha256){e.stale=true;break;}
                }
            }
            if(stop.StopRequested())return false;
            dst=std::move(e);return true;
    }
    inline bool Save(const std::filesystem::path& directory,const Entry& e,const Asset::UploadCancellation* stop=nullptr)
    {
        if(!ValidExtent(e.w,e.h)||e.key.empty()||e.key.size()>8192||e.recipe.size()>8192||e.files.empty()||
           !e.Fits(e.files.size(),e.ids.size())||e.pixels.size()!=size_t(e.w)*e.h*4)return false;
        std::error_code ec;std::filesystem::create_directories(directory,ec);if(ec)return false;
        auto path=Slot(directory,e.key,0);
        auto oldest=std::filesystem::file_time_type::max();
        for(int i=0;i<2;++i){
            auto slot=Slot(directory,e.key,i);std::ifstream in(slot,std::ios::binary);std::string key;
            if(!String(in,key)){
                if(oldest!=std::filesystem::file_time_type::min()){path=slot;oldest=std::filesystem::file_time_type::min();}
                continue;
            }
            if(key==e.key){path=slot;break;}
            auto age=std::filesystem::last_write_time(slot,ec);if(!ec&&age<oldest){oldest=age;path=slot;}
        }
        auto tmp=path;tmp+=std::format(".{}.{}.tmp",GetCurrentProcessId(),GetCurrentThreadId());
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return false;
        String(out,e.key);Write(out,e.w);Write(out,e.h);Write(out,uint32_t(e.topLeft));Write(out,uint32_t(e.files.size()));
        if(!e.recipe.empty()){String(out,e.recipe);Write(out,e.camera);}
        for(const auto& d:e.files){String(out,d.uri);Write(out,d.hash);}
        Write(out,uint32_t(e.ids.size()));for(auto id:e.ids)Write(out,id);
        Write(out,e.Checksum());out.write(reinterpret_cast<const char*>(e.pixels.data()),e.pixels.size());out.close();
        if(out && (!stop || !stop->StopRequested()) && MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
        std::filesystem::remove(tmp,ec);
        return false;
    }
}
