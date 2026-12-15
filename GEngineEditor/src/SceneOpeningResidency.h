#pragma once
#include "../../GEngine/src/Assets/TextureBackend.h"
#include "Project/SceneDocument.h"
#include "Project/ProjectAsset.h"
#include "Renderer/SceneRenderResources.h"
#include <Windows.h>

namespace GEngine::Editor
{
    // Lives across preparation and publication. The previous document stays intact while the loading UI owns the window.
    class SceneOpeningResidency
    {
        using Backend=Asset::AssetDetail::TextureBackend;
        static constexpr size_t Slice=2u<<20;
        static constexpr size_t BackingLimit=size_t{3}<<30;
        struct CloseFile {void operator()(void* p) const noexcept {CloseHandle(p);}};
        struct Image {
            Asset::TextureHandle handle;
            uint64_t revision;
            Backend::StoredImage layout;
            std::unique_ptr<void,CloseFile> file;
            std::vector<bool> opaque;
        };
        struct Cursor {
            int level{},row{};
            size_t offset{},slice{};
            std::pair<int,size_t> SliceRows(const Backend::StoredImage& layout) const {
                const int remaining=std::max(1,layout.desc.height>>level)-row;
                const int unit=layout.blocks?4:1;
                const size_t stride=layout.RowBytes(level);
                const auto groups=std::min(size_t((remaining+unit-1)/unit),Slice/stride);
                return {std::min(remaining,int(groups)*unit),groups*stride};
            }
            void Advance(const Backend::StoredImage& layout,int rows,size_t bytes){
                offset+=bytes;row+=rows;++slice;
                if(row==std::max(1,layout.desc.height>>level)){++level;row=0;}
            }
        };
        SceneRenderResources& resources;
        std::filesystem::path directory;
        std::vector<Image> candidates,parked;
        std::optional<Image> copying;
        std::optional<Asset::TextureResource> restoring;
        Cursor cursor;
        std::vector<std::byte> transfer,verification;
        size_t backingBytes{};
        unsigned serial{};
        static auto Failure(std::string detail,Project::ErrorCode code=Project::ErrorCode::Io){
            return std::unexpected(Project::Error{code,{},std::move(detail)});
        }
        static bool Position(HANDLE f,size_t at){
            LARGE_INTEGER pos;pos.QuadPart=static_cast<LONGLONG>(at);
            return SetFilePointerEx(f,pos,nullptr,FILE_BEGIN)!=0;
        }
        static bool Read(HANDLE f,size_t at,std::span<std::byte> bytes){
            DWORD done{};
            return Position(f,at) && ReadFile(f,bytes.data(),DWORD(bytes.size()),&done,nullptr) && done==bytes.size();
        }
        // Only the private rollback file is packed. Keep the GL format and every
        // mip byte exact, including any non-opaque alpha and native block data.
        static bool PackOpaque(std::span<const std::byte> rgba,std::span<std::byte> rgb){
            for(size_t i=3;i<rgba.size();i+=4)if(rgba[i]!=std::byte{255})return false;
            for(size_t i=0,j=0;i<rgba.size();i+=4,j+=3)std::memcpy(rgb.data()+j,rgba.data()+i,3);
            return true;
        }
        static bool ReadSlice(const Image& image,const Cursor& cursor,std::span<std::byte> bytes){
            const bool rgb=image.opaque.at(cursor.slice);
            if(!Read(image.file.get(),cursor.offset,rgb?bytes.first(bytes.size()/4*3):bytes))return false;
            // Expand backwards in the existing transfer buffer. The first few
            // triples overlap their destinations, so copy high components first.
            if(rgb)for(size_t i=bytes.size()/4;i>0;){
                --i;
                bytes[4*i+3]=std::byte{255};
                bytes[4*i+2]=bytes[3*i+2];
                bytes[4*i+1]=bytes[3*i+1];
                bytes[4*i]=bytes[3*i];
            }
            return true;
        }
        std::unique_ptr<void,CloseFile> NewFile(){
            const auto path=directory/std::format(L".scene-switch-{}-{}-{}.tmp",GetCurrentProcessId(),GetTickCount64(),++serial);
            auto fd=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
            return std::unique_ptr<void,CloseFile>(fd==INVALID_HANDLE_VALUE?nullptr:fd);
        }
    public:
        SceneOpeningResidency(Project::SceneDocument& old,const std::filesystem::path& path)
            :resources(old.Resources()),directory(path),transfer(Slice),verification(Slice)
        {
            for(const auto& [uri,entry]:old.MaterialAssets().textures){
                if(std::ranges::any_of(candidates,[&](const auto& candidate){return candidate.handle==entry.handle;}))continue;
                auto view=resources.ProjectImageView(entry.handle);
                if(!view)continue;
                if(auto layout=Backend::DescribeStoredImage(*view);layout && layout->RowBytes(0)<=Slice)
                    candidates.push_back({entry.handle,view->Revision(),*layout,{},{}});
            }
            // Pop largest first. Equal sizes retain the deterministic ordering from the URI map.
            std::ranges::stable_sort(candidates,{},[](const Image& entry){return entry.layout.Bytes();});
            parked.reserve(candidates.size());
        }
        bool Unavailable(Asset::TextureHandle handle) const {
            return (copying && copying->handle==handle) || std::ranges::any_of(parked,[&](const auto& e){return e.handle==handle;});
        }
        size_t ParkedBytes() const {return backingBytes;}
        Project::Result<bool> MakeRoom(Project::SceneDocument& incoming){
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(2);
            for(unsigned slice=0;slice<4;++slice){
                auto freed=ParkSlice(incoming);
                if(!freed || *freed || !copying || std::chrono::steady_clock::now()>=deadline)return freed;
            }
            return false;
        }
    private:
        Project::Result<bool> ParkSlice(Project::SceneDocument& incoming){
            if(!copying){
                while(!candidates.empty()){
                    auto entry=std::move(candidates.back());candidates.pop_back();
                    if(entry.layout.Bytes()>BackingLimit-backingBytes)continue;
                    const auto& used=incoming.MaterialAssets().textures;
                    if(std::ranges::any_of(used,[&](const auto& e){return e.second.handle==entry.handle;}))continue;
                    std::error_code ec;
                    auto disk=std::filesystem::space(directory,ec);
                    if(!ec && disk.available>=entry.layout.Bytes()+(32u<<20))entry.file=NewFile();
                    if(!entry.file){
                        candidates.push_back(std::move(entry));
                        return Failure("Private backing storage is unavailable for the previous scene.",Project::ErrorCode::Limit);
                    }
                    entry.opaque.clear();
                    copying.emplace(std::move(entry));cursor={};break;
                }
                if(!copying)return Failure("The incoming image exceeds the GPU budget and no exclusively owned outgoing image fits the switch reserve.",Project::ErrorCode::Limit);
            }
            auto& e=*copying;
            const auto [rows,size]=cursor.SliceRows(e.layout);
            if(!rows)return Failure("Scene switch row exceeds the transfer buffer.");
            auto block=std::span(transfer).first(size);
            {
                auto view=resources.ProjectImageView(e.handle);
                if(!view || view->Revision()!=e.revision){copying.reset();cursor={};return false;}
                auto read=Backend::ReadStoredRows(*view,e.layout,cursor.level,cursor.row,rows,block);
                if(!read)return Failure(read.error().message);
            }
            DWORD done{};
            auto check=std::span(verification).first(size);
            const bool rgb=!e.layout.blocks && e.layout.desc.format==Asset::TextureFormat::RGBA8 && PackOpaque(block,check);
            e.opaque.push_back(rgb);
            const auto stored=rgb?check.first(size/4*3):block;
            if(!Position(e.file.get(),cursor.offset) || !WriteFile(e.file.get(),stored.data(),DWORD(stored.size()),&done,nullptr) || done!=stored.size()){
                // No exchange has taken place. Discard the partial file and keep
                // this resident version eligible for a later mandatory admission.
                e.file.reset();
                candidates.push_back(std::move(e));
                copying.reset();cursor={};
                return Failure("Could not write the private scene-switch backing file.",Project::ErrorCode::Limit);
            }
            if(!ReadSlice(e,cursor,check) || std::memcmp(block.data(),check.data(),size)!=0)
                return Failure("Could not verify the exact outgoing texture bytes.");
            cursor.Advance(e.layout,rows,stored.size());
            if(cursor.level<e.layout.Levels())return false;
            Asset::TextureResource released;
            auto exchanged=resources.ExchangePrivateImage(e.handle,e.revision,released);
            if(!exchanged)return Failure(DescribeSceneResourceError(exchanged.error()));
            if(*exchanged){
                ++e.revision;
                backingBytes+=cursor.offset;
                parked.push_back(std::move(e));
            }
            copying.reset();cursor={};
            return *exchanged;
        }
    public:
        void BeginRestore(){copying.reset();cursor={};}
        Project::Result<bool> Restore(){
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(2);
            for(unsigned slice=0;slice<4;++slice){
                auto done=RestoreSlice();
                if(!done || *done || std::chrono::steady_clock::now()>=deadline)return done;
            }
            return false;
        }
    private:
        Project::Result<bool> RestoreSlice(){
            if(parked.empty())return true;
            auto& e=parked.back();
            if(!restoring){
                auto made=Backend::BeginStoredLevels(e.layout.desc,e.layout.blocks);
                if(!made)return Failure(made.error().message);
                restoring.emplace(std::move(*made));
            }
            if(cursor.level<e.layout.Levels()){
                const auto [rows,size]=cursor.SliceRows(e.layout);
                auto block=std::span(transfer).first(size);
                if(!rows || !ReadSlice(e,cursor,block))return Failure("Could not restore the previous scene's texture bytes.");
                auto appended=Backend::AppendStoredRows(*restoring,cursor.level,cursor.row,rows,block);
                if(!appended)return Failure(appended.error().message);
                cursor.Advance(e.layout,rows,e.opaque[cursor.slice]?size/4*3:size);
                if(cursor.level<e.layout.Levels())return false;
            }
            auto replaced=resources.ExchangePrivateImage(e.handle,e.revision,*restoring);
            if(!replaced || !*replaced)return Failure("Could not restore the exclusively owned image version.");
            backingBytes-=cursor.offset;cursor={};restoring.reset();parked.pop_back();
            return parked.empty();
        }
    };
}
