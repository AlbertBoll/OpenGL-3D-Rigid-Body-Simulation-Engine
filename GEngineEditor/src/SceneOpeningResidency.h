#pragma once

#include "SceneTransitionPlan.h"
#include "../../GEngine/src/Renderer/StaticLightingStorage.h"
#include "Core/Utf8Path.h"
#include <future>
#include <fstream>
#include <Windows.h>

namespace GEngine::Editor
{
    // Put the barrier after the last submission, before releasing any of its
    // physical stores. Poll only at the next owner-thread publication boundary.
    class SceneTransferBoundary
    {
        GLsync fence{};
    public:
        SceneTransferBoundary() = default;
        SceneTransferBoundary(const SceneTransferBoundary&) = delete;
        ~SceneTransferBoundary() { if (fence) glDeleteSync(fence); }

        Project::Result<bool> Poll()
        {
            if (!fence) {
                fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
                glFlush();
                if (fence) return false;
            } else {
                const auto state = glClientWaitSync(fence, 0, 0);
                if (state == GL_TIMEOUT_EXPIRED) return false;
                glDeleteSync(fence);
                fence = nullptr;
                if (state != GL_WAIT_FAILED) return true;
            }
            return std::unexpected(Project::Error{Project::ErrorCode::Conflict, {},
                "Could not establish GPU completion for the scene transition."});
        }
    };

    // One transaction borrows the suspended document until presentation or exact recovery.
    class SceneOpeningResidency
    {
        using Backend = Asset::AssetDetail::TextureBackend;
        using Mesh = SceneRenderResources::MeshResidency;
        using Decoded = Project::Result<std::vector<std::byte>>;
        static constexpr size_t Slice = 2u << 20;
        static constexpr size_t BackingLimit = size_t{3} << 30;
        struct CloseFile { void operator()(void* p) const noexcept { CloseHandle(p); } };
        struct Image {
            Asset::TextureHandle handle;
            uint64_t revision;
            Backend::StoredImage layout;
            std::shared_ptr<const Project::DerivedTexture::Backing> pin;
            size_t prefix{};
            std::optional<Project::SceneAssetRef> sky;
            std::unique_ptr<void, CloseFile> file;
            std::vector<bool> opaque;
            size_t filters{};
            size_t Scratch() const { return layout.Bytes() - prefix; }
        };
        struct Cursor {
            int level{}, row{};
            size_t offset{}, slice{}, decoded{};
            std::pair<int, size_t> SliceRows(const Backend::StoredImage& layout) const {
                const int height = std::max(1, layout.desc.height >> level);
                const int remaining = height - row % height;
                const int unit = layout.blocks ? 4 : 1;
                const size_t stride = layout.RowBytes(level);
                const auto groups = std::min(size_t((remaining + unit - 1) / unit), Slice / stride);
                return {std::min(remaining, int(groups) * unit), groups * stride};
            }
            void Advance(const Backend::StoredImage& layout, int rows, size_t bytes, bool pinned = false) {
                if (pinned) decoded += bytes;
                else { offset += bytes; ++slice; }
                row += rows;
                const int faces = layout.desc.kind == Asset::TextureKind::Cube ? 6 : 1;
                if (row == faces * std::max(1, layout.desc.height >> level)) { ++level; row = 0; }
            }
        };

        Project::SceneDocument& owner;
        SceneRenderResources& resources;
        std::filesystem::path directory;
        std::vector<Image> candidates, parked;
        std::vector<Mesh> meshes, suspended;
        std::optional<Image> copying;
        std::optional<Asset::TextureResource> restoring;
        Backend::PlanePacker packer;
        std::set<Asset::TextureHandle> retained;
        std::future<Decoded> decoding;
        Cursor cursor;
        std::vector<std::byte> transfer, verification, decoded;
        size_t backingBytes{}, parkedBytes{}, readBytes{}, reusedBytes{}, meshBytes{}, heldBytes{}, recovered{};
        unsigned serial{};
        Project::SceneDocument::ParkedLighting lighting;
        bool checkingLighting{}, checkedLighting{};
        size_t filterBytes{};
        size_t RemainingBacking() const {
            return BackingLimit - backingBytes - filterBytes - lighting.backing;
        }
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
        bool Exclusive(const Image& image) const
        {
            if(!resources.CanSuspendImage(image.handle,image.revision) ||
               (image.sky && !owner.OwnsPrivateSky(*image.sky)))return false;
            if(!image.layout.planes[0] && !image.layout.opaque)return true;
            auto view=resources.ProjectImageView(image.handle);
            if(!view || Backend::HoldsPlane(*view))return false;
            if(!image.layout.planes[0])return true;
            // Never restore into a retained, reloaded or independently held
            // carrier. Both physical allocations must still be this pair.
            const auto& p=image.layout.planes;
            for(auto h:p){
                if(retained.contains(h))return false;
                uint64_t revision{};
                {
                    auto carrier=resources.ProjectImageView(h);
                    if(!carrier)return false;
                    revision=carrier->Revision();
                }
                if(!resources.CanSuspendImage(h,revision))return false;
            }
            auto b=resources.ProjectImageView(p[0]),g=resources.ProjectImageView(p[1]);
            return b && g && Backend::MatchesPlanes(*view,*b,*g);
        }
    public:
        SceneOpeningResidency(Project::SceneDocument& old, const std::filesystem::path& path,
                              const SceneTransitionPlan& plan, std::string_view driver)
            : owner(old), resources(old.Resources()), directory(path)
        {
            retained=plan.shared;
            std::set<Asset::TextureHandle> seen = retained;
            auto add = [&](Asset::TextureHandle handle, const Project::MaterialCache::Image* source,
                           const Project::SceneAssetRef* sky) {
                if (!seen.emplace(handle).second) return;
                auto view = resources.ProjectImageView(handle);
                if (!view) return;
                auto layout = Backend::DescribeStoredImage(*view);
                if (!layout || layout->RowBytes(0) > Slice) return;
                Image image{handle, view->Revision(), *layout};
                if (sky) image.sky = *sky;
                if (source && !layout->blocks) {
                    const auto prefix = Project::DerivedTexture::VerifiedBytes(*source, image.revision, layout->desc, driver);
                    if (prefix && prefix <= layout->Bytes() && prefix + (4u << 20) <= EnvironmentCacheJobBytes) {
                        image.prefix = prefix;
                        image.pin = source->backing;
                    }
                }
                candidates.push_back(std::move(image));
            };
            for (const auto& [uri, entry] : old.MaterialAssets().textures) add(entry.handle, &entry, nullptr);
            auto sky = [&](const Project::SceneAssetRef& ref) {
                if (!old.OwnsPrivateSky(ref)) return;
                if (auto generation = old.EnvironmentProducts(ref)) add(generation->Sky(), nullptr, &ref);
            };
            for (const auto& e : old.Entities()) if (e.environment) sky(*e.environment);
            if (const auto& local = old.ViewSettings().localProbe) sky(local->environment);

            std::set<Asset::MeshHandle> unique;
            for (const auto& [uri, model] : old.ModelAssets().models)
                for (auto* list : {&model.meshes, &model.mirrored}) for (auto handle : *list)
                    if (handle && unique.emplace(handle).second)
                        if (auto mesh = resources.ReconstructableMesh(handle)) meshes.push_back(*mesh);

            // Avoid transfers first, then prefer the largest verified prefix.
            // A partially covered image needs only the missing mip tail.
            std::ranges::stable_sort(candidates, {}, [](const Image& e) {
                // Suspend views before their stores. Reverse restoration
                // reconstructs RGB first and only then writes hidden alpha.
                return std::pair{e.layout.planes[0] ? 3 : e.Scratch() == 0 ? 2 : e.prefix ? 1 : 0, e.layout.Bytes()};
            });
            std::ranges::sort(meshes, {}, &Mesh::bytes);
            parked.reserve(candidates.size());
            suspended.reserve(meshes.size());
        }
        bool Unavailable(Asset::TextureHandle handle) const {
            return (copying && copying->handle == handle) ||
                std::ranges::any_of(parked, [&](const auto& e) { return e.handle == handle; });
        }
        size_t ParkedBytes() const { return parkedBytes; }
        bool InFlight() const { return copying.has_value() || checkingLighting; }
        bool HasRetirementWork() const {
            return InFlight() || !meshes.empty() || !candidates.empty() || (!checkedLighting && owner.LightingStorageBytes());
        }
        void Trace(std::string_view stage) const
        {
            if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")) {
                std::ofstream out(PathFromUtf8(path), std::ios::app);
                out << "residency," << stage << ',' << parked.size() << ',' << suspended.size() << ','
                    << parkedBytes << ',' << reusedBytes << ',' << meshBytes << ',' << readBytes << ','
                    << backingBytes << ',' << heldBytes << ',' << recovered << ','
                    << lighting.gpu << ',' << lighting.backing << ',' << filterBytes << '\n';
            }
        }

        // File lengths can request voluntary parking, never authorize or
        // refuse an allocation. The live reservations decide exact admission.
        bool PrepareLighting(size_t incoming)
        {
            if (checkedLighting || !incoming) return true;
            const auto live = StaticLighting::liveBytes.load();
            const auto combined = live - std::min(live, StaticLighting::surfaceBytes.load());
            const auto limit = StaticLighting::Device().Ceiling();
            if (!checkingLighting && (!combined || incoming <= limit - std::min(limit, combined))) return true;
            if (!ParkLighting()) return false;
            Trace("lighting-checked");
            return true;
        }

        Project::Result<bool> MakeRoom(Project::SceneDocument& incoming)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
            const auto before = parkedBytes;
            for (unsigned slice = 0; slice < 16; ++slice) {
                if (!copying && !meshes.empty() && (candidates.empty() || candidates.back().Scratch())) {
                    const auto next = meshes.back();
                    meshes.pop_back();
                    auto done = resources.SuspendMesh(next);
                    if (!done) return Failure(DescribeSceneResourceError(done.error()));
                    if (*done) {
                        meshBytes += next.bytes;
                        parkedBytes += next.bytes;
                        suspended.push_back(next);
                    } else heldBytes += next.bytes;
                } else {
                    auto freed = ParkSlice(incoming);
                    if (!freed || *freed) return freed;
                    if (copying && slice >= 3) break;
                }
                if ((meshes.empty() && candidates.empty() && !copying) ||
                    std::chrono::steady_clock::now() >= deadline) break;
            }
            return parkedBytes != before;
        }
    private:
        bool ParkLighting()
        {
            auto ready = owner.ParkOpeningLighting(RemainingBacking());
            checkingLighting = !ready;
            if (!ready) return false;
            checkedLighting = true;
            lighting = *ready;
            parkedBytes += lighting.gpu;
            return true;
        }
        Project::Result<bool> ParkSlice(Project::SceneDocument& incoming)
        {
            if (!copying) {
                if (candidates.empty()) {
                    // Last resort after reconstructable meshes and images.
                    // Never depend on a mutable file after releasing a store.
                    if (!checkedLighting) {
                        if (!ParkLighting()) return false;
                        if (lighting.gpu) return true;
                    }
                    return Failure("No further exclusive stores fit the exact rollback budget.", Project::ErrorCode::Limit);
                }
                auto entry = std::move(candidates.back());
                candidates.pop_back();
                const auto& used = incoming.MaterialAssets().textures;
                if (!Exclusive(entry) || std::ranges::any_of(used, [&](const auto& e) { return e.second.handle == entry.handle; })) {
                    heldBytes += entry.layout.ResidentBytes();
                    return false;
                }
                cursor = {};
                if (entry.Scratch()) {
                    if (entry.Scratch() > RemainingBacking()) return false;
                    std::error_code ec;
                    const auto disk = std::filesystem::space(directory, ec);
                    const auto reserve = owner.Project().editor.preferCompact
                        ? (size_t{20} << 30) + (256u << 20) : (32u << 20);
                    if (!ec && disk.available >= entry.Scratch() + reserve) entry.file = NewFile();
                    if (!entry.file) return false;
                    transfer.resize(Slice);
                    verification.resize(Slice);
                    if (entry.prefix) cursor.level = 1;
                }
                copying.emplace(std::move(entry));
                if (!copying->Scratch()) return Suspend();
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
                readBytes += size;
            }
            DWORD done{};
            auto check=std::span(verification).first(size);
            const bool rgb=!e.layout.blocks && e.layout.desc.format==Asset::TextureFormat::RGBA8 && PackOpaque(block,check);
            e.opaque.push_back(rgb);
            const auto stored=rgb?check.first(size/4*3):block;
            if(!Position(e.file.get(),cursor.offset) || !WriteFile(e.file.get(),stored.data(),DWORD(stored.size()),&done,nullptr) || done!=stored.size()){
                copying.reset();cursor={};
                return false; // The resident version has not been exchanged.
            }
            if(!ReadSlice(e,cursor,check) || std::memcmp(block.data(),check.data(),size)!=0)
                return Failure("Could not verify the exact outgoing texture bytes.");
            cursor.Advance(e.layout,rows,stored.size());
            if(cursor.level<e.layout.Levels())return false;
            return Suspend();
        }

        Project::Result<bool> Suspend()
        {
            auto& e = *copying;
            if (!Exclusive(e)) {
                heldBytes += e.layout.ResidentBytes();
                copying.reset();
                return false;
            }
            Asset::TextureResource released;
            auto exchanged = resources.ExchangePrivateImage(e.handle, e.revision, released);
            if (!exchanged) return Failure(DescribeSceneResourceError(exchanged.error()));
            if (*exchanged) {
                ++e.revision;
                backingBytes += cursor.offset;
                reusedBytes += e.prefix;
                parkedBytes += e.layout.ResidentBytes();
                parked.push_back(std::move(e));
                auto& saved = parked.back();
                if (saved.sky && owner.OwnsPrivateSky(*saved.sky)) {
                    if (auto generation = owner.EnvironmentProducts(*saved.sky)) {
                        saved.filters = generation->ParkFilters(RemainingBacking());
                        filterBytes += saved.filters;
                        parkedBytes += saved.filters;
                    }
                }
            }
            copying.reset();
            cursor = {};
            return *exchanged;
        }
    public:
        void BeginRestore()
        {
            copying.reset();
            cursor = {};
            Trace("recover");
        }
        template<class Worker> Project::Result<bool> Restore(Worker& worker)
        {
            if (lighting.gpu || checkingLighting) {
                auto result = owner.RestoreOpeningLighting();
                if (!result || !*result) return result;
                parkedBytes -= lighting.gpu;
                recovered += lighting.gpu;
                lighting = {};
                checkingLighting = false;
                Trace("lighting-restored");
                return false;
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
            for (unsigned slice = 0; slice < 4; ++slice) {
                auto done = RestoreSlice(worker);
                if (!done || *done || decoding.valid() || std::chrono::steady_clock::now() >= deadline) return done;
            }
            return false;
        }
    private:
        template<class Worker> Project::Result<bool> RestoreSlice(Worker& worker)
        {
            if (parked.empty()) {
                if (suspended.empty()) return true;
                const auto& mesh = suspended.back();
                auto result = resources.RestoreMesh(mesh);
                if (!result) return Failure(DescribeSceneResourceError(result.error()));
                parkedBytes -= mesh.bytes;
                recovered += mesh.bytes;
                suspended.pop_back();
                return suspended.empty();
            }
            auto& e = parked.back();
            if (e.filters) {
                auto generation = owner.EnvironmentProducts(*e.sky);
                if (!generation) return Failure("The suspended environment generation changed.");
                if (auto ok = generation->RestoreFilters(); !ok) return std::unexpected(ok.error());
                filterBytes -= e.filters;
                parkedBytes -= e.filters;
                recovered += e.filters;
                e.filters = 0;
                return false;
            }
            if (e.prefix && decoded.empty()) {
                if (!decoding.valid()) {
                    auto job = std::make_shared<std::packaged_task<Decoded()>>([pin = e.pin, size = e.prefix] {
                        return Project::DerivedTexture::Reconstruct(*pin, size);
                    });
                    if (!worker.ScheduleAuthoring([job] { (*job)(); }, e.prefix + (4u << 20))) {
                        if (auto* queue = worker.PendingUploads(); queue && queue->Stats().reservedPayloads) return false;
                        return Failure("The restore worker is unavailable. Retry when the pending job has finished.");
                    }
                    decoding = job->get_future();
                }
                if (decoding.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
                try {
                    auto bytes = decoding.get();
                    if (!bytes) return std::unexpected(bytes.error());
                    decoded = std::move(*bytes);
                } catch (const std::exception& ex) { return Failure(ex.what()); }
            }
            if (!restoring) {
                auto begin = [&]() -> std::expected<Asset::TextureResource,Asset::TextureError> {
                    const auto& planes=e.layout.planes;
                    if (!planes[0]) return Backend::BeginStoredLevels(e.layout.desc, e.layout.blocks, e.layout.greenOnly);
                    auto b=resources.ProjectImageView(planes[0]),g=resources.ProjectImageView(planes[1]);
                    if(!b || !g)return std::unexpected(Asset::TextureError{
                        Asset::TextureErrorCode::InvalidView,{},"Missing material image during rollback."});
                    // No restoration reservation. Prefer one charged upload
                    // when it fits now, otherwise overlay bounded CPU stripes
                    // directly on the two reinstated stores.
                    const auto bytes=e.layout.Bytes();
                    if(bytes<=(64u<<20) && GpuMemoryCharge::AvailableForNewStore()>=bytes+(4u<<20)){
                        auto temporary=Backend::BeginStoredLevels(e.layout.desc);
                        if(temporary)return temporary;
                    }
                    return Backend::JoinPlanes(e.layout,*b,*g);
                };
                auto made = begin();
                if (!made) return Failure(made.error().message);
                restoring.emplace(std::move(*made));
            }
            if (cursor.level < e.layout.Levels()) {
                const auto [rows, size] = cursor.SliceRows(e.layout);
                if (!rows) return Failure("Invalid restore row count.");
                const bool pinned = cursor.decoded < e.prefix;
                std::span<const std::byte> bytes;
                if (pinned) {
                    if (size > e.prefix - cursor.decoded) return Failure("Invalid pinned level extent.");
                    bytes = std::span(decoded).subspan(cursor.decoded, size);
                } else {
                    auto block = std::span(transfer).first(size);
                    if (!ReadSlice(e, cursor, block)) return Failure("Could not restore the previous scene's texture bytes.");
                    bytes = block;
                }
                auto appended = Backend::AppendStoredRows(*restoring, cursor.level, cursor.row, rows, bytes);
                if (!appended) return Failure(appended.error().message);
                cursor.Advance(e.layout, rows, !pinned && e.opaque[cursor.slice] ? size / 4 * 3 : size, pinned);
                if (cursor.level < e.layout.Levels()) return false;
            }
            if(e.layout.planes[0] && !Backend::Split(*restoring)){
                auto b=resources.ProjectImageView(e.layout.planes[0]),g=resources.ProjectImageView(e.layout.planes[1]);
                if(!b || !g)return Failure("Missing material plane storage during rollback.");
                auto shared=packer.Share(*restoring,*b,*g,true);
                if(!shared || !*shared){
                    auto joined=Backend::JoinPlanes(e.layout,*b,*g);
                    if(!joined)return Failure(joined.error().message);
                    restoring.emplace(std::move(*joined));
                    cursor={};
                    return false;
                }
            }
            auto replaced = resources.ExchangePrivateImage(e.handle, e.revision, *restoring);
            if (!replaced || !*replaced) return Failure("Could not restore the exclusively owned image version.");
            for (auto& [uri, entry] : owner.MaterialAssets().textures)
                if (entry.handle == e.handle && entry.residentRevision == e.revision - 1) entry.residentRevision = e.revision + 1;
            backingBytes -= cursor.offset;
            parkedBytes -= e.layout.ResidentBytes();
            recovered += e.layout.ResidentBytes();
            cursor = {};
            restoring.reset();
            std::vector<std::byte>().swap(decoded);
            parked.pop_back();
            return parked.empty() && suspended.empty();
        }
    };
}
