#pragma once
#include "ThumbnailDiskCache.h"
#include <shlobj.h>
#include <sstream>

namespace GEngine::Editor::BrowserMetadata
{
    namespace fs=std::filesystem;
    using Digest=std::array<unsigned char,32>;
    struct Row {
        Digest digest{};
        std::uint64_t id{};
        std::string label,textureSource;
        int textureRole=-1;
    };
    // Keep the exact file stable across its content fingerprint and the normal asset reader.
    class StableDescriptor final {
    public:
        explicit StableDescriptor(const fs::path& path)
            :file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr)) {}
        StableDescriptor(const StableDescriptor&)=delete;
        StableDescriptor& operator=(const StableDescriptor&)=delete;
        ~StableDescriptor(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
        std::optional<Digest> Fingerprint() const {
            BY_HANDLE_FILE_INFORMATION info{};
            if(file==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file,&info) ||
               (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
               info.nFileSizeHigh || info.nFileSizeLow>CacheableDescriptorBytes)return {};
            std::string bytes(info.nFileSizeLow,'\0');
            DWORD read{};
            Digest digest{};
            if(!ReadFile(file,bytes.data(),info.nFileSizeLow,&read,nullptr) || read!=info.nFileSizeLow ||
               BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(bytes.data()),read,
                          digest.data(),static_cast<ULONG>(digest.size()))<0)return {};
            return digest;
        }
    private:
        static constexpr DWORD CacheableDescriptorBytes=256*1024;
        HANDLE file;
    };

    // A bounded, derived index of labels and identities. Every row is tied to observed file bytes.
    class Index final {
    public:
        explicit Index(const Project::Descriptor& project) {
            PWSTR local{};
            if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local)))return;
            const fs::path directory=fs::path(local)/"GEngine"/"Editor"/"AssetIndex-v1";
            CoTaskMemFree(local);
            const auto path=project.file.generic_u8string();
            key=Project::FormatId(project.id)+"/"+std::string(reinterpret_cast<const char*>(path.data()),path.size());
            file=directory/std::format("{:02x}.index",ThumbnailDisk::Hash(key)%16);
            Load();
        }
        const Row* Find(const std::string& uri,const std::optional<Digest>& digest) const {
            const auto it=previous.find(uri);
            return digest && it!=previous.end() && it->second.digest==*digest?&it->second:nullptr;
        }
        void Keep(const std::string& uri,const Row& item,bool hit) {
            if(hit)++hits;else ++parsed;
            if(next.size()>=MaxRows || uri.size()>8192 || item.label.size()>8192 || item.textureSource.size()>8192)return;
            const size_t bytes=uri.size()+item.label.size()+item.textureSource.size()+96;
            if(bytes>MaxBytes-charged)return;
            charged+=bytes;
            next.emplace(uri,item);
            changed|=!hit;
        }
        void Complete() const {
            if(file.empty() || (!changed && previous.size()==next.size()))return;
            std::error_code ec;fs::create_directories(file.parent_path(),ec);if(ec)return;
            std::ostringstream payload(std::ios::binary|std::ios::out);
            ThumbnailDisk::String(payload,key);ThumbnailDisk::Write(payload,static_cast<std::uint32_t>(next.size()));
            for(const auto& [uri,row]:next){
                ThumbnailDisk::String(payload,uri);ThumbnailDisk::Write(payload,row.digest);
                ThumbnailDisk::Write(payload,row.id);ThumbnailDisk::String(payload,row.label);
                ThumbnailDisk::Write(payload,row.textureRole);
                if(row.textureRole>=0)ThumbnailDisk::String(payload,row.textureSource);
            }
            const auto bytes=payload.view();
            if(bytes.size()>MaxBytes)return;
            auto tmp=file;tmp+=std::format(".{}.{}.tmp",GetCurrentProcessId(),GetCurrentThreadId());
            std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
            if(!out)return;
            ThumbnailDisk::Write(out,Magic);ThumbnailDisk::Write(out,ThumbnailDisk::Hash(bytes));
            out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();
            if(!out || !MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING))fs::remove(tmp,ec);
        }
        size_t hits{},parsed{};
    private:
        static constexpr std::uint32_t Magic=0x31494547;
        static constexpr size_t MaxRows=32768,MaxBytes=8*1024*1024;
        fs::path file;std::string key;
        std::map<std::string,Row,std::less<>> previous,next;
        size_t charged{};bool changed{};
        void Load() {
            std::ifstream in(file,std::ios::binary|std::ios::ate);if(!in)return;
            const auto length=in.tellg();constexpr size_t header=sizeof(Magic)+sizeof(uint64_t);
            if(length<=std::streamoff(header) || length>std::streamoff(MaxBytes+header))return;
            in.seekg(0);std::uint32_t magic{},count{};std::uint64_t hash{};
            std::string bytes(static_cast<size_t>(length)-header,'\0');
            if(!ThumbnailDisk::Read(in,magic) || magic!=Magic || !ThumbnailDisk::Read(in,hash) ||
               !in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())) || ThumbnailDisk::Hash(bytes)!=hash)return;
            std::istringstream data(std::move(bytes),std::ios::binary|std::ios::in);
            std::string stored;
            if(!ThumbnailDisk::String(data,stored) || stored!=key || !ThumbnailDisk::Read(data,count) || count>MaxRows)return;
            decltype(previous) valid;
            for(std::uint32_t i=0;i<count;++i){
                std::string uri;Row row;
                if(!ThumbnailDisk::String(data,uri) || !ThumbnailDisk::Read(data,row.digest) ||
                   !ThumbnailDisk::Read(data,row.id) || !row.id || !ThumbnailDisk::String(data,row.label) ||
                   !ThumbnailDisk::Read(data,row.textureRole) || row.textureRole< -1 || row.textureRole>4 ||
                   (row.textureRole>=0 && !ThumbnailDisk::String(data,row.textureSource)))return;
                if(!valid.emplace(std::move(uri),std::move(row)).second)return;
            }
            if(data.peek()==EOF)previous.swap(valid);
        }
    };
}
