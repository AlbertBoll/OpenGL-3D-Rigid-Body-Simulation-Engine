#include "gepch.h"
#include "Assets/Textures/AsyncTexture.h"
#ifdef GENGINE_ASYNC_RESOURCE_VALIDATION
#define GENGINE_ASYNC_RESOURCE_BACKEND
#include "../../../RigidBodySimulation/tests/AsyncResourceChecks.h"
#undef GENGINE_ASYNC_RESOURCE_BACKEND
#endif
#include "Core/GLContextThread.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <sstream>
#include <bcrypt.h>
#include <io.h>
#include <new>
#include <tuple>

// A private instance of the bundled decoder gives this path bounded allocation
// without changing its dependency/version or global legacy decoder settings.
namespace
{
    struct DecodeBudget { std::size_t limit{}, used{}, peak{}; bool exhausted{}; };
    struct alignas(std::max_align_t) DecodeAllocation { DecodeBudget* budget; std::size_t size; };
    thread_local DecodeBudget* activeDecodeBudget{};
    void* DecodeAllocate(std::size_t bytes)
    {
        auto& budget = *activeDecodeBudget;
        if (bytes > SIZE_MAX - sizeof(DecodeAllocation) || bytes + sizeof(DecodeAllocation) > budget.limit - budget.used)
        { budget.exhausted = true; return nullptr; }
        const auto total = bytes + sizeof(DecodeAllocation);
        auto* block = static_cast<DecodeAllocation*>(std::malloc(total));
        if (!block) { budget.exhausted = true; return nullptr; }
        *block = {&budget, total}; budget.used += total; budget.peak = (std::max)(budget.peak, budget.used);
        return block + 1;
    }
    void DecodeFree(void* pointer)
    {
        if (!pointer) return;
        auto* block = static_cast<DecodeAllocation*>(pointer) - 1;
        block->budget->used -= block->size; std::free(block);
    }
    void* DecodeReallocate(void* pointer, std::size_t bytes)
    {
        if (!pointer) return DecodeAllocate(bytes);
        auto* block = static_cast<DecodeAllocation*>(pointer) - 1;
        auto& budget = *block->budget;
        if (bytes > SIZE_MAX - sizeof(DecodeAllocation) || bytes + sizeof(DecodeAllocation) > budget.limit - budget.used + block->size)
        { budget.exhausted = true; return nullptr; }
        const auto total = bytes + sizeof(DecodeAllocation), old = block->size;
        auto* resized = static_cast<DecodeAllocation*>(std::realloc(block, total));
        if (!resized) { budget.exhausted = true; return nullptr; }
        resized->size = total; budget.used = budget.used - old + total; budget.peak = (std::max)(budget.peak, budget.used);
        return resized + 1;
    }
}
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_MALLOC(bytes) DecodeAllocate(bytes)
#define STBI_REALLOC_SIZED(pointer, oldBytes, bytes) DecodeReallocate(pointer, bytes)
#define STBI_FREE(pointer) DecodeFree(pointer)
#include "stb_image/stb_image.h"

namespace GEngine::Asset
{
    std::expected<RadiancePanorama,TextureError> DecodeRadiancePanorama(const std::filesystem::path& path,const std::atomic_bool* cancel,bool identityOnly)
    {
        auto reject=[&](TextureErrorCode code,std::string message){
            return std::unexpected(TextureError{code,path.string(),std::move(message)});
        };
        auto stopped=[&]{return cancel && cancel->load(std::memory_order_relaxed);};
        try {
            // Existing generic image jobs keep their 64 MiB limit. HDR pixels can
            // outlive a worker (import review); admission follows those pixels.
            static std::atomic_uint activePanoramas{};
            struct Slot {
                bool acquired{};
                ~Slot(){if(acquired)activePanoramas.fetch_sub(1,std::memory_order_relaxed);}
            };
            auto slot=std::make_shared<Slot>();
            auto used=activePanoramas.load(std::memory_order_relaxed);
            do {
                if(used>=2)return reject(TextureErrorCode::Allocation,"Two HDR preparations are active. Finish or close one and retry.");
            }while(!activePanoramas.compare_exchange_weak(used,used+1,std::memory_order_relaxed));
            slot->acquired=true;
            std::ifstream file(path,std::ios::binary|std::ios::ate);
            if(!file)return reject(TextureErrorCode::FileSystem,"Could not open the Radiance source.");
            const std::streamoff length=file.tellg();
            if(length<=0 || length>40*1024*1024)return reject(TextureErrorCode::Allocation,"Radiance source must fit the 40 MiB encoded limit.");
            file.seekg(0);
            std::vector<unsigned char> input(static_cast<std::size_t>(length));
            for(std::size_t at=0;at<input.size();){
                if(stopped())return reject(TextureErrorCode::Decode,"Environment preparation cancelled.");
                const auto count=(std::min)(input.size()-at,std::size_t(1024*1024));
                if(!file.read(reinterpret_cast<char*>(input.data()+at),count))return reject(TextureErrorCode::FileSystem,"Truncated Radiance source.");
                at+=count;
            }
            std::size_t at=0;
            auto line=[&]()->std::optional<std::string_view>{
                const auto start=at;
                while(at<input.size() && at<8192 && input[at]!='\n')++at;
                if(at>=input.size() || at>=8192)return {};
                const auto end=at++;
                return std::string_view(reinterpret_cast<const char*>(input.data()+start),end-start-(end>start && input[end-1]=='\r'));
            };
            const auto magic=line();
            if(!magic || (*magic!="#?RADIANCE" && *magic!="#?RGBE"))return reject(TextureErrorCode::Decode,"Expected a Radiance RGBE header.");
            bool rgbe=false,calibrated=false;
            RadiancePanorama image;
            for(;;){
                const auto field=line();if(!field)return reject(TextureErrorCode::Decode,"Invalid Radiance header.");
                if(field->empty())break;
                // Radiance allows application-specific header fields. A linear
                // multiplier retains exact RGB ratios across the shared exponent.
                constexpr std::string_view key="GENGINE_LINEAR_GAIN=";
                if(field->starts_with(key)){
                    std::istringstream values{std::string(field->substr(key.size()))};
                    std::string tail;
                    auto& rgb=image.linearGain;
                    if(calibrated || !(values>>rgb[0]>>rgb[1]>>rgb[2]) || (values>>tail) ||
                       !std::ranges::all_of(rgb,[](float x){return std::isfinite(x) && x>=0.f && x<=64.f;}))
                        return reject(TextureErrorCode::Decode,"Invalid RGBE linear gain.");
                    calibrated=true;
                }
                if(field->starts_with("FORMAT=")){
                    if(*field!="FORMAT=32-bit_rle_rgbe")return reject(TextureErrorCode::Decode,"Use RGBE Radiance encoding.");
                    rgbe=true;
                }
            }
            auto extent=line();
            image.preparationLease=std::move(slot);
            std::string yAxis,xAxis,extra;
            std::istringstream parse{std::string(extent.value_or(""))};
            if(!rgbe || !(parse>>yAxis>>image.height>>xAxis>>image.width) || (parse>>extra) ||
               (yAxis!="-Y" && yAxis!="+Y") || (xAxis!="+X" && xAxis!="-X"))
                return reject(TextureErrorCode::Decode,"Expected a Y/X Radiance panorama with a declared RGBE format.");
            if(image.height<1 || image.height>2048 || image.width!=2*image.height)
                return reject(TextureErrorCode::InvalidDescription,"Use a 2:1 panorama up to 4096 × 2048 pixels.");
            const auto rowBytes=std::size_t(image.width)*4, pixelBytes=rowBytes*image.height;
            image.encodedBytes=input.size();image.peakPreparationBytes=image.encodedBytes+rowBytes+pixelBytes+8192;
            if(image.peakPreparationBytes>RadianceRequestBytes)return reject(TextureErrorCode::Allocation,"Radiance decode exceeds the 144 MiB HDR preparation budget.");
            std::array<unsigned char,32> digest{};
            if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,input.data(),static_cast<ULONG>(input.size()),digest.data(),static_cast<ULONG>(digest.size()))<0)
                return reject(TextureErrorCode::Decode,"Could not verify the HDR source revision.");
            constexpr char hex[]="0123456789abcdef";
            for(const auto b:digest){image.sha256.push_back(hex[b>>4]);image.sha256.push_back(hex[b&15]);}
            if(identityOnly){
                image.preparationLease.reset();image.peakPreparationBytes=input.size()+8192;
                return image;
            }
            image.rgbe.resize(pixelBytes);
            std::vector<unsigned char> scan(rowBytes);
            for(int row=0;row<image.height;++row){
                if(stopped())return reject(TextureErrorCode::Decode,"Environment preparation cancelled.");
                if(input.size()-at<4)return reject(TextureErrorCode::Decode,"Missing Radiance scanline.");
                if(image.width>=8 && input[at]==2 && input[at+1]==2 && !(input[at+2]&128)){
                    if(int(input[at+2])*256+input[at+3]!=image.width)return reject(TextureErrorCode::Decode,"Incorrect Radiance scanline width.");
                    at+=4;
                    for(int channel=0;channel<4;++channel){
                        auto dst=scan.data()+std::size_t(channel)*image.width;
                        for(int x=0;x<image.width;){
                            if(at>=input.size())return reject(TextureErrorCode::Decode,"Incomplete RGBE channel.");
                            const auto token=input[at++];const int count=token>128?token-128:token;
                            if(!count || count>image.width-x || input.size()-at<std::size_t(token>128?1:count))
                                return reject(TextureErrorCode::Decode,"Invalid Radiance run length.");
                            if(token>128)std::fill_n(dst+x,count,input[at++]);
                            else {std::copy_n(input.data()+at,count,dst+x);at+=count;}
                            x+=count;
                        }
                    }
                } else {
                    // Original interleaved RGBE, including its repeated-previous-pixel encoding.
                    unsigned shift=0;
                    for(int x=0;x<image.width;){
                        if(input.size()-at<4)return reject(TextureErrorCode::Decode,"Incomplete RGBE scanline.");
                        const auto* px=input.data()+at;at+=4;
                        if(px[0]==1 && px[1]==1 && px[2]==1){
                            if(x==0 || shift>16)return reject(TextureErrorCode::Decode,"Invalid legacy RGBE run.");
                            const auto count=unsigned(px[3])<<shift;
                            if(count>unsigned(image.width-x))return reject(TextureErrorCode::Decode,"RGBE run exceeds its scanline.");
                            for(int c=0;c<4;++c)std::fill_n(scan.data()+c*image.width+x,count,scan[c*image.width+x-1]);
                            x+=static_cast<int>(count);shift+=8;
                        } else {
                            for(int c=0;c<4;++c)scan[c*image.width+x]=px[c];
                            ++x;shift=0;
                        }
                    }
                }
                const int y=yAxis=="-Y"?row:image.height-1-row;
                for(int x=0;x<image.width;++x){
                    const int exponent=scan[3*image.width+x];
                    const float scale=exponent?std::ldexp(1.f,exponent-136):0.f;
                    auto target=image.rgbe.data()+4*(std::size_t(y)*image.width+(xAxis=="+X"?x:image.width-1-x));
                    target[3]=static_cast<unsigned char>(exponent);
                    for(int c=0;c<3;++c){
                        target[c]=scan[c*image.width+x];
                        const float value=target[c]*scale*image.linearGain[c];
                        if(!std::isfinite(value))return reject(TextureErrorCode::Decode,"Radiance out of range.");
                        image.maximum=(std::max)(image.maximum,value);
                    }
                }
            }
            return image;
        }catch(const std::bad_alloc&){return reject(TextureErrorCode::Allocation,"Insufficient memory for the HDR panorama.");}
    }
    namespace
    {
        UploadError QueueError(UploadCode code) { return {code}; }
        std::chrono::steady_clock::time_point ObserveStart(bool enabled)
        { return enabled ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}; }
        std::chrono::nanoseconds ObserveEnd(std::chrono::steady_clock::time_point start)
        { return start == std::chrono::steady_clock::time_point{} ? std::chrono::nanoseconds{} :
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start); }
        TextureError ImageError(TextureErrorCode code, const std::filesystem::path& path, std::string message,
            std::error_code system = {}) { return {code, path.string(), std::move(message), system}; }
        using DecodedBytes = std::unique_ptr<void, decltype(&DecodeFree)>;
        struct CpuImage
        {
            // The allocator header refers to this budget through worker/owner transfer.
            // Reverse destruction frees the pixels before their accounting owner.
            std::unique_ptr<DecodeBudget> budget;
            DecodedBytes pixels{nullptr, DecodeFree};
            TextureDesc desc;
            std::size_t bytes{}, stride{};
        };
        bool ValidDescription(const TextureDesc& d)
        {
            return d.kind == TextureKind::Image2D && d.usage == TextureUsage::Sampled && !d.width && !d.height &&
                (d.format == TextureFormat::RGB8 || d.format == TextureFormat::RGBA8 ||
                    (d.format == TextureFormat::R8 && d.colorSpace == TextureColorSpace::Linear)) &&
                (d.colorSpace == TextureColorSpace::Linear || d.colorSpace == TextureColorSpace::SRGB) &&
                (d.mips == TextureMipIntent::None || d.mips == TextureMipIntent::Generate) &&
                (d.orientation == ImageOrientation::TopLeft || d.orientation == ImageOrientation::BottomLeft);
        }
    }
    struct AsyncTextureLoader::Impl
    {
        struct Record
        {
            UploadTicket leader;
            std::filesystem::path canonical;
            TextureDesc description;
            TextureHandle image{};
            std::optional<TextureError> error;
            bool cancelled{};
            AsyncTextureObservation observation;
        };
        struct Entry
        {
            UploadTicket ticket;
            std::filesystem::path path;
            TextureDesc requested;
            std::shared_ptr<Record> record;
            std::optional<TextureError> error;
            bool cancelled{};
        };
        // Native open-file identity is confined to this implementation. It coalesces
        // hard links without blocking owner Status on filesystem equivalence calls.
        using FileKey = std::tuple<DWORD, DWORD, DWORD, TextureDesc>;
        using RequestKey = std::pair<std::filesystem::path, TextureDesc>;
        const std::thread::id owner = std::this_thread::get_id();
        TextureRegistry& images;
        std::filesystem::path root;
        AsyncTextureLimits limits;
        std::unique_ptr<AsyncUploadQueue> queue;
        mutable std::mutex mutex;
        std::map<RequestKey, std::shared_ptr<Entry>> requests;
        std::map<UploadTicket, std::shared_ptr<Entry>> tickets;
        std::map<FileKey, std::shared_ptr<Record>> canonical;
        AsyncTextureStats stats;
        bool closed{};
        Impl(TextureRegistry& registry, std::filesystem::path path, AsyncTextureLimits l)
            : images(registry), root(std::move(path)), limits(l) {}
        void Owner() const { AssetDetail::RequireInvariant(owner == std::this_thread::get_id()); }

        struct Upload final : UploadRequest
        {
            Impl& owner;
            std::shared_ptr<Record> record;
            CpuImage image;
            Upload(Impl& o, std::shared_ptr<Record> r, CpuImage payload)
                : owner(o), record(std::move(r)), image(std::move(payload)) {}
            std::size_t Bytes() const noexcept override { return image.budget ? image.budget->used : 0; }
            UploadResult Apply(const AssetPublication::Publication& publication) const noexcept override
            {
                if (!image.pixels) return {}; // Canonical alias: leader owns publication.
                const std::lock_guard lock(owner.mutex);
                if (record->cancelled) return std::unexpected(QueueError(UploadCode::Cancelled));
                const auto uploadStart = ObserveStart(owner.limits.queue.observeStages);
                auto gpu = TextureResource::Create(image.desc, {{static_cast<const std::byte*>(image.pixels.get()), image.bytes}, image.stride});
                record->observation.upload = ObserveEnd(uploadStart);
                if (!gpu) { record->error = gpu.error(); record->error->source = record->canonical.string(); return std::unexpected(QueueError(UploadCode::UploadFailed)); }
                const auto publicationStart = ObserveStart(owner.limits.queue.observeStages);
                auto published = owner.images.Create(publication, std::move(*gpu));
                record->observation.publication = ObserveEnd(publicationStart);
                if (!published) {
                    record->error = TextureError{TextureErrorCode::Registry, record->canonical.string(), "Async texture publication failed", {}, published.error()};
                    return std::unexpected(UploadError{UploadCode::UploadFailed, {}, published.error()});
                }
                record->image = *published; record->description = image.desc; ++owner.stats.uploads;
                return {};
            }
        };
        struct Job final : AssetDecodeJob
        {
            Impl& owner; std::shared_ptr<Entry> entry;
            Job(Impl& o, std::shared_ptr<Entry> e) : owner(o), entry(std::move(e)) {}
            bool Stopped(UploadCancellation cancel) const
            {
                const std::lock_guard lock(owner.mutex);
                return cancel.StopRequested() || entry->cancelled || (entry->record && entry->record->cancelled);
            }
            auto Fail(TextureError error) const
            {
                const std::lock_guard lock(owner.mutex);
                if (entry->record) entry->record->error = std::move(error);
                else entry->error = std::move(error);
                return std::unexpected(QueueError(UploadCode::DecodeFailed));
            }
            std::expected<std::unique_ptr<const UploadRequest>, UploadError> Decode(
                UploadCancellation cancel, std::size_t reservation) const noexcept override
            {
                AssetDetail::RequireInvariant(std::this_thread::get_id() != owner.owner);
                if (Stopped(cancel)) return std::unexpected(QueueError(UploadCode::Cancelled));
                std::error_code ec;
                const auto readStart = ObserveStart(owner.limits.queue.observeStages);
                auto path = std::filesystem::canonical(entry->path, ec);
                if (ec) return Fail(ImageError(TextureErrorCode::FileSystem, entry->path, ec.message(), ec));
                FILE* raw{};
                const auto opened = _wfopen_s(&raw, path.c_str(), L"rb");
                if (opened || !raw) return Fail(ImageError(TextureErrorCode::FileSystem, path, "Opening image failed", {opened, std::generic_category()}));
                std::unique_ptr<FILE, decltype(&std::fclose)> file(raw, std::fclose);
                BY_HANDLE_FILE_INFORMATION info{};
                if (!GetFileInformationByHandle(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(raw))), &info))
                    return Fail(ImageError(TextureErrorCode::FileSystem, path, "Reading file identity failed", {int(GetLastError()), std::system_category()}));
                const FileKey key{info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow, entry->requested};
                {
                    const std::lock_guard lock(owner.mutex);
                    if (entry->cancelled || cancel.StopRequested()) return std::unexpected(QueueError(UploadCode::Cancelled));
                    if (auto found = owner.canonical.find(key); found != owner.canonical.end()) {
                        entry->record = found->second;
                        auto alias = std::unique_ptr<const UploadRequest>(new(std::nothrow) Upload(owner, entry->record, {}));
                        if (!alias) return std::unexpected(QueueError(UploadCode::Allocation));
                        return alias;
                    }
                    entry->record = std::make_shared<Record>();
                    entry->record->leader = entry->ticket; entry->record->canonical = path;
                    entry->record->description = entry->requested;
                    entry->record->observation.enabled = owner.limits.queue.observeStages;
                    owner.canonical.emplace(key, entry->record);
                }
                if (_fseeki64(raw, 0, SEEK_END) != 0) return Fail(ImageError(TextureErrorCode::FileSystem, path, "Seeking image failed", {errno, std::generic_category()}));
                const auto length = _ftelli64(raw);
                if (length < 0 || _fseeki64(raw, 0, SEEK_SET) != 0)
                    return Fail(ImageError(TextureErrorCode::FileSystem, path, "Measuring image failed", {errno, std::generic_category()}));
                if (!length) return Fail(ImageError(TextureErrorCode::Decode, path, "Empty image file"));
                if (std::uint64_t(length) > INT_MAX || std::uint64_t(length) > reservation)
                    return Fail(ImageError(TextureErrorCode::Allocation, path, "Encoded image exceeds reserved request bytes"));
                CpuImage image;
                image.budget.reset(new(std::nothrow) DecodeBudget{reservation});
                if (!image.budget) return Fail(ImageError(TextureErrorCode::Allocation, path, "Decode budget allocation failed"));
                struct BudgetScope
                {
                    DecodeBudget* previous;
                    explicit BudgetScope(DecodeBudget& budget) : previous(std::exchange(activeDecodeBudget, &budget)) {}
                    ~BudgetScope() { activeDecodeBudget = previous; }
                } budget(*image.budget);
                DecodedBytes encoded(DecodeAllocate(std::size_t(length)), DecodeFree);
                if (!encoded) return Fail(ImageError(TextureErrorCode::Allocation, path, "Encoded image exceeds decoder budget"));
                std::size_t offset = 0;
                while (offset < std::size_t(length)) {
                    if (Stopped(cancel)) return std::unexpected(QueueError(UploadCode::Cancelled));
                    const auto chunk = (std::min)(std::size_t(length) - offset, std::size_t{64 * 1024});
                    if (std::fread(static_cast<std::byte*>(encoded.get()) + offset, 1, chunk, raw) != chunk)
                        return Fail(ImageError(TextureErrorCode::FileSystem, path, "Short or failed image read", {errno ? errno : EIO, std::generic_category()}));
                    offset += chunk;
                }
                if (Stopped(cancel)) return std::unexpected(QueueError(UploadCode::Cancelled));
                {
                    const std::lock_guard lock(owner.mutex); ++owner.stats.fileReads; ++owner.stats.decodes;
                    if (owner.limits.queue.observeStages) {
                        entry->record->observation.read = ObserveEnd(readStart);
                        entry->record->observation.encodedBytes = std::size_t(length);
                    }
                }
                image.desc = entry->requested;
                const int channels = image.desc.format == TextureFormat::R8 ? 1 : image.desc.format == TextureFormat::RGB8 ? 3 : 4;
                int sourceChannels{};
                stbi_set_flip_vertically_on_load_thread(image.desc.orientation == ImageOrientation::BottomLeft);
                const auto decodeStart = ObserveStart(owner.limits.queue.observeStages);
                image.pixels.reset(stbi_load_from_memory(static_cast<const stbi_uc*>(encoded.get()), int(length),
                    &image.desc.width, &image.desc.height, &sourceChannels, channels));
                const auto decodeTime = ObserveEnd(decodeStart);
                encoded.reset(); // Only the immutable decoded buffer crosses the boundary.
                {
                    const std::lock_guard lock(owner.mutex);
                    owner.stats.peakRequestBytes = (std::max)(owner.stats.peakRequestBytes, image.budget->peak);
                    if (owner.limits.queue.observeStages) {
                        entry->record->observation.decode = decodeTime;
                        entry->record->observation.peakRequestBytes = image.budget->peak;
                    }
                }
                if (Stopped(cancel)) return std::unexpected(QueueError(UploadCode::Cancelled));
                if (!image.pixels) return Fail(ImageError(image.budget->exhausted ? TextureErrorCode::Allocation : TextureErrorCode::Decode,
                    path, image.budget->exhausted ? "Image decode exceeded reserved memory" : stbi_failure_reason() ? stbi_failure_reason() : "Image decode failed"));
                if (image.desc.width <= 0 || image.desc.height <= 0 || std::size_t(image.desc.width) > SIZE_MAX / std::size_t(channels) / std::size_t(image.desc.height))
                    return Fail(ImageError(TextureErrorCode::Decode, path, "Invalid decoded image extent"));
                image.stride = std::size_t(image.desc.width) * std::size_t(channels);
                image.bytes = image.stride * std::size_t(image.desc.height);
                if (owner.limits.queue.observeStages) {
                    const std::lock_guard lock(owner.mutex);
                    entry->record->observation.pixelBytes = image.bytes;
                }
                auto upload = std::unique_ptr<const UploadRequest>(new(std::nothrow) Upload(owner, entry->record, std::move(image)));
                if (!upload) return Fail(ImageError(TextureErrorCode::Allocation, path, "Upload request allocation failed"));
                return upload;
            }
        };
    };
    std::string DescribeAsyncTextureError(const AsyncTextureError& error)
    {
        return std::visit([](const auto& cause) {
            if constexpr (std::same_as<std::decay_t<decltype(cause)>, TextureError>)
                return std::format("texture code={} source={} message={} system={} registry={}", int(cause.code), cause.source, cause.message, cause.system.message(), int(cause.registry));
            else return std::format("texture queue code={} detail={} system={} registry={}", int(cause.code), cause.detail, cause.system.message(), cause.registry ? int(*cause.registry) : -1);
        }, error);
    }
    AsyncTextureLoader::AsyncTextureLoader(std::unique_ptr<Impl> impl) : m_Impl(std::move(impl)) {}
    AsyncTextureLoader::~AsyncTextureLoader() { Shutdown(); }
    std::expected<std::unique_ptr<AsyncTextureLoader>, AsyncTextureError> AsyncTextureLoader::Create(
        AssetPublication& publication, TextureRegistry& images, std::filesystem::path root, AsyncTextureLimits limits)
    {
        if (!root.is_absolute() || !limits.requestBytes || limits.requestBytes > limits.queue.decodedBytes ||
            limits.requestBytes > limits.queue.queuedBytes || limits.requestBytes > limits.queue.frameBytes)
            return std::unexpected(AsyncTextureError{QueueError(UploadCode::InvalidLimits)});
        auto impl = std::unique_ptr<Impl>(new(std::nothrow) Impl(images, std::move(root), limits));
        if (!impl) return std::unexpected(AsyncTextureError{QueueError(UploadCode::Allocation)});
        auto queue = AsyncUploadQueue::Create(publication, limits.queue);
        if (!queue) return std::unexpected(AsyncTextureError{queue.error()});
        impl->queue = std::move(*queue);
        auto result = std::unique_ptr<AsyncTextureLoader>(new(std::nothrow) AsyncTextureLoader(std::move(impl)));
        if (!result) return std::unexpected(AsyncTextureError{QueueError(UploadCode::Allocation)});
        return result;
    }
    std::expected<UploadTicket, AsyncTextureError> AsyncTextureLoader::Request(
        const std::filesystem::path& source, const TextureDesc& desc, const std::string& extension)
    {
        auto& s = *m_Impl; s.Owner();
        if (source.empty() || !ValidDescription(desc))
            return std::unexpected(AsyncTextureError{ImageError(TextureErrorCode::InvalidDescription, source, "Async file requests require 2D sampled R8/RGB8/RGBA8 semantics and decoded extents")});
        auto path = source.is_absolute() ? source : s.root / source;
        if (!path.has_extension()) path += extension;
        path = path.lexically_normal();
        const Impl::RequestKey key{path, desc};
        const std::lock_guard lock(s.mutex);
        if (s.closed) return std::unexpected(AsyncTextureError{QueueError(UploadCode::Closed)});
        if (auto found = s.requests.find(key); found != s.requests.end()) return found->second->ticket;
        if (s.requests.size() >= s.limits.queue.requests) return std::unexpected(AsyncTextureError{QueueError(UploadCode::Capacity)});
        auto entry = std::make_shared<Impl::Entry>(); entry->path = std::move(path); entry->requested = desc;
        std::unique_ptr<const AssetDecodeJob> job(new(std::nothrow) Impl::Job(s, entry));
        if (!job) return std::unexpected(AsyncTextureError{QueueError(UploadCode::Allocation)});
        auto ticket = s.queue->Submit(job, s.limits.requestBytes);
        if (!ticket) return std::unexpected(AsyncTextureError{ticket.error()});
        entry->ticket = *ticket; // Worker resolves its record only after this lock ends.
        s.requests.emplace(key, entry); s.tickets.emplace(*ticket, std::move(entry));
        return *ticket;
    }
    std::expected<AsyncTextureStatus, UploadError> AsyncTextureLoader::Status(UploadTicket ticket) const
    {
        auto& s = *m_Impl; s.Owner(); const std::lock_guard lock(s.mutex);
        const auto found = s.tickets.find(ticket);
        if (found == s.tickets.end()) return std::unexpected(QueueError(UploadCode::InvalidTicket));
        const auto& entry = *found->second;
        const auto* record = entry.record.get();
        const auto queue = s.queue->Status(record ? record->leader : ticket);
        if (!queue) return std::unexpected(queue.error());
        AsyncTextureStatus result{queue->state, {}, record ? record->description : entry.requested};
        if (entry.cancelled || (record && record->cancelled)) result.state = AsyncAssetState::Cancelled;
        if (record && result.state == AsyncAssetState::Ready) result.image = record->image;
        if (result.state == AsyncAssetState::Cancelled) result.error = QueueError(UploadCode::Cancelled);
        else if (record && record->error) result.error = *record->error;
        else if (entry.error) result.error = *entry.error;
        else if (queue->error) result.error = *queue->error;
        return result;
    }
    UploadResult AsyncTextureLoader::Cancel(UploadTicket ticket)
    {
        auto& s = *m_Impl; s.Owner(); const std::lock_guard lock(s.mutex);
        const auto found = s.tickets.find(ticket);
        if (found == s.tickets.end()) return std::unexpected(QueueError(UploadCode::InvalidTicket));
        auto& entry = *found->second;
        auto* record = entry.record.get();
        auto state = s.queue->Status(record ? record->leader : ticket);
        if (!state) return std::unexpected(state.error());
        if (state->state == AsyncAssetState::Failed || state->state == AsyncAssetState::Cancelled) return {};
        auto cancelled = s.queue->Cancel(record ? record->leader : ticket);
        if (!cancelled) return cancelled;
        entry.cancelled = true;
        if (record) record->cancelled = true;
        return {};
    }
    void AsyncTextureLoader::Shutdown()
    {
        auto& s = *m_Impl; s.Owner();
        { const std::lock_guard lock(s.mutex); s.closed = true; }
        s.queue->Shutdown(); // Never hold the facade mutex while joining decoder jobs.
    }
    AsyncUploadQueue& AsyncTextureLoader::Queue() noexcept { return *m_Impl->queue; }
    AsyncTextureStats AsyncTextureLoader::Stats() const
    { m_Impl->Owner(); const std::lock_guard lock(m_Impl->mutex); return m_Impl->stats; }
    std::expected<AsyncTextureObservation, UploadError> AsyncTextureLoader::Observation(UploadTicket ticket) const
    {
        auto& s = *m_Impl; s.Owner(); const std::lock_guard lock(s.mutex);
        const auto found = s.tickets.find(ticket);
        if (found == s.tickets.end()) return std::unexpected(QueueError(UploadCode::InvalidTicket));
        return found->second->record ? found->second->record->observation :
            AsyncTextureObservation{s.limits.queue.observeStages};
    }
}
