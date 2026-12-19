#include "DirectionalLightmap.h"
#include "StaticLightingStorage.h"
#include "StaticLightingDevice.h"
#include <set>
#include <tuple>
#include "Project/ProjectAsset.h"
#include "Core/Log.h"
#include <chrono>

namespace GEngine
{
    bool DirectionalLightmap::InputsMatch(const std::function<bool()>& cancelled) const
    {
        return std::ranges::all_of(inputs, [&](const Input& input) {
            return (!cancelled || !cancelled()) && Project::AssetSourceDigest(input.path)==input.digest;
        });
    }
    DirectionalLightmap::~DirectionalLightmap()
    {
        if (buffer) glDeleteBuffers(1, &buffer);
        if (texture) glDeleteTextures(1, &texture);
    }

    struct PreparedDirectionalLightmap
    {
        std::filesystem::path projectFile,path;
        std::string sha256;
        std::shared_ptr<StaticLighting::Allocation<DirectionalLightmap>> storage;
        std::vector<unsigned char> bytes;
        size_t tableBytes{},textureBytes{};
        unsigned width{},height{},levels{};
        int planes{};
        std::chrono::steady_clock::duration duration{};
    };

    Project::Result<std::shared_ptr<PreparedDirectionalLightmap>> DirectionalLightmap::Prepare(
        const Project::Descriptor& project, const std::filesystem::path& path, std::string_view sha256, size_t budget,
        const std::function<bool()>& cancelled)
    {
        using Project::ErrorCode;
        const auto fail = [&](ErrorCode code, const char* reason) {
            return std::unexpected(Project::Error{code, path, reason});
        };
        using Clock=std::chrono::steady_clock;
        const auto started=Clock::now();
        const auto allowed=std::min(budget, StaticLighting::Maximum);
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        const std::streamoff length = file.tellg();
        if (!file || length < 40)
            return fail(ErrorCode::Io, "Missing or oversized directional lightmap.");
        // Keep all original descriptor envelopes. Bound the one CPU staging
        // vector before allocating even if a hostile file has a valid digest.
        if (size_t(length)>std::max(48*StaticLighting::MiB,allowed+16*StaticLighting::MiB))
            return fail(ErrorCode::Limit, "Directional lightmap file exceeds the configured device allowance.");
        std::vector<unsigned char> bytes(static_cast<size_t>(length));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), length) || file.peek()!=EOF)
            return fail(ErrorCode::Io, "Incomplete directional lightmap.");
        std::array<unsigned char,32> digest{};
        if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, bytes.data(), ULONG(bytes.size()), digest.data(), 32) < 0)
            return fail(ErrorCode::Io, "Cannot verify directional lightmap.");
        std::string hex;
        for (auto b : digest) hex += std::format("{:02x}", b);
        if (hex != sha256) return fail(ErrorCode::Conflict, "Directional lightmap content differs from scene reference.");

        std::span<const unsigned char> remaining(bytes);
        auto take = [&](size_t n) {
            if (n > remaining.size()) throw std::out_of_range("Truncated directional lightmap.");
            auto result = remaining.first(n);
            remaining = remaining.subspan(n);
            return result;
        };
        auto u32 = [&]() { unsigned v; std::memcpy(&v, take(4).data(), 4); return v; };
        auto storage = std::make_shared<StaticLighting::Allocation<DirectionalLightmap>>();
        std::shared_ptr<DirectionalLightmap> map(storage, &storage->resource);
        try {
            const auto signature=take(8);
            const bool pairs=std::memcmp(signature.data(), "GELM0002", 8)==0;
            const bool spatial=std::memcmp(signature.data(), "GELM0005", 8)==0;
            map->spatial=spatial;
            const bool sparse=spatial || std::memcmp(signature.data(), "GELM0003", 8)==0;
            if (!sparse && !pairs && std::memcmp(signature.data(), "GELM0001", 8))
                return fail(ErrorCode::UnsupportedVersion, "Unknown directional lightmap version.");
            const auto w=u32(), h=u32(), levels=u32(), draws=u32(), triangles=u32(), charts=u32();
            const auto sourceBytes=u32(), files=u32();
            if (!w || !h || w>(spatial?4096u:512u) || h>(spatial?4096u:sparse?640u:512u) || w%4 || h%4 ||
                (levels!=3 && !(spatial && levels==1)) || !draws || draws>65536 ||
                !triangles || triangles>(spatial?8u:3u)*1024u*1024u || (!spatial && !charts) || charts>w*h ||
                (!spatial && length>48*1024*1024) ||
                (pairs && charts>65535) || sourceBytes>8*1024*1024 || files>65536)
                return fail(ErrorCode::InvalidDocument, "Invalid directional lightmap dimensions.");
            const int planes=spatial ? 3 : 7;
            const size_t textureBytes=8ull*planes*(w*h+(levels==1 ? 0u : (w/2)*(h/2)+(w/4)*(h/4)));
            if(textureBytes>allowed || textureBytes>remaining.size() || 16ull*charts>allowed-textureBytes)
                return fail(ErrorCode::Limit, "Directional lightmap coefficients or transforms exceed the allowance.");
            map->sourceScene.assign(reinterpret_cast<const char*>(take(sourceBytes).data()), sourceBytes);
            if (sparse && (!sourceBytes || !files))
                return fail(ErrorCode::InvalidDocument, "Missing sparse lightmap provenance.");
            for (unsigned i=0; i<files; ++i) {
                const auto n=u32();
                if (!n || n>32768) return fail(ErrorCode::InvalidPath, "Invalid baked input path.");
                std::string_view uri(reinterpret_cast<const char*>(take(n).data()), n);
                if (!uri.starts_with("project://Assets/")) return fail(ErrorCode::InvalidPath, "Expected project asset.");
                auto source = Project::ResolveProjectUri(project.Root(), uri);
                if (!source) return std::unexpected(source.error());
                auto pin=take(32);
                Input dep{*source};
                std::ranges::copy(pin,dep.digest.begin());
                map->inputs.push_back(std::move(dep));
            }
            map->inputsCurrent=map->InputsMatch(cancelled);
            if(cancelled && cancelled())return fail(ErrorCode::Io,"Scene preview cancelled.");
            unsigned next=0;
            std::set<std::tuple<uint64_t,unsigned,unsigned,unsigned>> keys;
            for (unsigned i=0; i<draws; ++i) {
                Draw draw;
                std::memcpy(&draw.owner, take(8).data(), 8);
                draw.node=u32(); draw.mesh=u32(); draw.primitive=u32(); draw.first=u32(); draw.triangles=u32();
                std::memcpy(draw.geometry.data(), take(32).data(), 32);
                if (!draw.owner || draw.first!=next || !draw.triangles || draw.triangles>triangles-next ||
                    (sparse && !keys.emplace(draw.owner,draw.node,draw.mesh,draw.primitive).second))
                    return fail(ErrorCode::InvalidDocument, "Invalid UV2 triangle range.");
                next+=draw.triangles;
                map->draws.push_back(draw);
            }
            if (next!=triangles) return fail(ErrorCode::InvalidDocument, "Incomplete UV2 triangle ranges.");
            const auto tables=remaining.data();
            if(spatial && size_t(tables-bytes.data())>16*StaticLighting::MiB)
                return fail(ErrorCode::Limit, "Oversized spatial lightmap descriptor.");
            // The first transform is always an even word in GELM0001.
            // Make it odd in GELM0002, keeping one uniform and one lookup.
            map->chartOffset=pairs ? (triangles|1u) : 2*triangles;
            if (sparse) {
                const auto offset=StaticLighting::ReadSparseIndex(triangles,charts,u32,spatial?w:0u,spatial?h:0u);
                if (!offset) return fail(ErrorCode::InvalidDocument, "Invalid lightmap side mask, offset or chart.");
                map->sparseIndex=true;
                map->chartOffset=*offset;
                // A mesh emitter companion needs a one-to-one side directory.
                // Other spatial maps may legitimately use runs and charts.
                if(spatial && !charts){
                    auto word=[tables](unsigned i){
                        unsigned v;
                        std::memcpy(&v,tables+4ull*i,4);
                        return v;
                    };
                    const auto first=3u*((triangles+15u)/16u);
                    bool indexed=true;
                    for(unsigned i=0;i<first && indexed;i+=3){
                        const unsigned count=std::min(16u,triangles-i/3*16);
                        const auto front=0x55555555u>>(32-2*count);
                        indexed=word(i)==word(i+1) && (word(i)&front)==front;
                    }
                    for(unsigned i=first;i<*offset && indexed;i++){
                        const auto id=i-first;
                        indexed=word(i)==(0x80000000u|((id/w)<<12)|(id%w));
                    }
                    if(indexed)map->indexedSides=*offset-first;
                }
            } else if (pairs) {
                for (unsigned i=0; i<triangles; ++i) {
                    const auto sides=u32();
                    if ((sides&0xffffu)>charts || (sides>>16)>charts)
                        return fail(ErrorCode::InvalidDocument, "Invalid paired UV2 chart index.");
                }
                if (!(triangles&1u) && u32()!=0)
                    return fail(ErrorCode::InvalidDocument, "Invalid paired UV2 table padding.");
            } else {
                for (unsigned i=0; i<map->chartOffset; ++i)
                    if (u32()>charts) return fail(ErrorCode::InvalidDocument, "Invalid UV2 chart index.");
            }
            for (unsigned i=0; i<charts; ++i) {
                const auto projection=u32();
                // Bit 2 in GELM0003 denotes a discontinuous side. Its cells
                // can be absent independently and have no filtered neighbours.
                // In GELM0005 tags 16..18 enable L0 solid partitions on
                // ordinary sheets. A visibility record can carry cuts too.
                const bool clipped=spatial && projection>=16u && projection<=18u;
                if (projection>2 && !clipped && !(spatial ? (projection&8u)!=0u && (projection&3u)<3u :
                                       sparse && projection>=4 && projection<=6))
                    return fail(ErrorCode::InvalidDocument, "Invalid UV2 projection.");
                map->hasCells |= !spatial && projection>=4;
                const float scale=std::bit_cast<float>(u32());
                const float x=std::bit_cast<float>(u32()), y=std::bit_cast<float>(u32());
                // Spatial maps use the sign for L0-only interpolation. No
                // derivative may ever read a mip of an interrupted footprint.
                if (!std::isfinite(scale) || scale==0 || (!spatial && scale<0) || (clipped && scale>0) ||
                    !std::isfinite(x) || !std::isfinite(y))
                    return fail(ErrorCode::InvalidDocument, "Invalid UV2 transform.");
            }
            if(spatial) {
                if(remaining.size()<textureBytes || (remaining.size()-textureBytes)%4)
                    return fail(ErrorCode::InvalidDocument, "Incomplete spatial lightmap.");
                const auto count=remaining.size()-textureBytes;
                const auto base=tables+size_t(map->chartOffset)*4;
                auto word=[base](size_t i) {
                    unsigned value; std::memcpy(&value,base+4*i,4); return value;
                };
                if(!StaticLighting::ValidVisibility(word,4ull*charts+count/4,charts,w,h))
                    return fail(ErrorCode::InvalidDocument, "Invalid spatial visibility record or rectangle.");
                take(count);
            }
            const size_t tableBytes=remaining.data()-tables;
            if (remaining.size()!=textureBytes || tableBytes+textureBytes>allowed)
                return fail(ErrorCode::Limit, "Directional lightmap payload exceeds the static lighting budget.");
            // Check exponents directly, including signed SH bands and every mip.
            for (size_t i=1; i<remaining.size(); i+=2)
                if ((remaining[i]&0x7c)==0x7c)
                    return fail(ErrorCode::InvalidDocument, "Nonfinite lightmap coefficient.");
            if (map->inputsCurrent && map->hasCells) {
                // Read only validated words. The compacted stream is in
                // triangle order even where a block straddles two draws.
                auto word=[tables](unsigned pos) {
                    unsigned value;
                    std::memcpy(&value,tables+4u*pos,4);
                    return value;
                };
                auto draw=map->draws.begin();
                for(unsigned block=0;block<(triangles+15u)/16u;++block) {
                    unsigned mask=word(2u*block), first=word(2u*block+1u);
                    while(mask) {
                        const unsigned triangle=block*16u+std::countr_zero(mask)/2u;
                        while(triangle>=draw->first+draw->triangles)++draw;
                        const unsigned id=word(first++);
                        draw->cells |= word(map->chartOffset+4u*(id-1u))>=4;
                        mask&=mask-1;
                    }
                }
            }
            return std::make_shared<PreparedDirectionalLightmap>(PreparedDirectionalLightmap{
                project.file,path,std::string(sha256),std::move(storage),std::move(bytes),
                tableBytes,textureBytes,w,h,levels,planes,Clock::now()-started});
        } catch (const std::out_of_range&) {
            return fail(ErrorCode::InvalidDocument, "Truncated directional lightmap.");
        }
    }

    size_t DirectionalLightmap::RecoverableBytes(const PreparedDirectionalLightmap& source)
    {
        if (!source.storage || !source.storage->resource.inputsCurrent) return 0;
        const auto& map=source.storage->resource;
        size_t n=source.bytes.capacity()+map.sourceScene.capacity()+map.draws.capacity()*sizeof(Draw)+
                 map.inputs.capacity()*sizeof(Input);
        for(const auto& input:map.inputs)n+=input.path.native().capacity()*sizeof(std::filesystem::path::value_type);
        return n;
    }

    Project::Result<std::shared_ptr<const DirectionalLightmap>> DirectionalLightmap::Load(
        const Project::Descriptor& project, const std::filesystem::path& path, std::string_view sha256, size_t budget,
        std::shared_ptr<PreparedDirectionalLightmap> prepared)
    {
        using Project::ErrorCode;
        using Clock=std::chrono::steady_clock;
        const auto fail = [&](ErrorCode code, const char* reason) {
            return std::unexpected(Project::Error{code, path, reason});
        };
        const auto allowed=std::min(budget,StaticLighting::Device().Ceiling());
        if(!prepared){
            auto result=Prepare(project,path,sha256,allowed);
            if(!result)return std::unexpected(result.error());
            prepared=std::move(*result);
        }
        if(!prepared->storage || prepared->projectFile!=project.file || prepared->path!=path || prepared->sha256!=sha256)
            return fail(ErrorCode::Conflict,"Prepared lightmap does not match this scene.");
        // An ordinary open consumes its unique package. A rollback ticket
        // retains its verified metadata across failed admissions and retries.
        auto storage=prepared.use_count()==1 ? std::move(prepared->storage) :
            std::make_shared<StaticLighting::Allocation<DirectionalLightmap>>();
        std::shared_ptr<DirectionalLightmap> map(storage,&storage->resource);
        if(prepared->storage){
            const auto& original=prepared->storage->resource;
            map->chartOffset=original.chartOffset;map->sparseIndex=original.sparseIndex;
            map->indexedSides=original.indexedSides;
            map->hasCells=original.hasCells;map->spatial=original.spatial;
            map->sourceScene=original.sourceScene;map->draws=original.draws;
            map->inputs=original.inputs;map->inputsCurrent=original.inputsCurrent;
        }
        const auto& bytes=prepared->bytes;
        const auto tableBytes=prepared->tableBytes,textureBytes=prepared->textureBytes;
        if(tableBytes+textureBytes>allowed || bytes.size()>std::max(48*StaticLighting::MiB,allowed+16*StaticLighting::MiB))
            return fail(ErrorCode::Limit,"Directional lightmap payload exceeds the static lighting budget.");
        if(!map->inputsCurrent)return map;
        const auto w=prepared->width,h=prepared->height,levels=prepared->levels;
        const int planes=prepared->planes;
        if(tableBytes+textureBytes>bytes.size())return fail(ErrorCode::InvalidDocument,"Truncated directional lightmap.");
        const auto* tables=bytes.data()+(bytes.size()-textureBytes-tableBytes);
        auto texels=std::span(bytes).last(textureBytes);
        {
            GLint64 block{};
            GLint bindings{}, units{}, extent{}, layers{};
            glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&block);
            glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS,&bindings);
            glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&units);
            glGetIntegerv(GL_MAX_TEXTURE_SIZE,&extent);
            glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&layers);
            if (block<GLint64(tableBytes) || bindings<=GLint(StorageBinding) || units<=GLint(TextureUnit) ||
                extent<GLint(std::max(w,h)) || layers<planes)
                return fail(ErrorCode::Limit, "Directional lightmap exceeds device limits.");
            const auto capacity=StaticLighting::Device();
            const auto upload=Clock::now();
            if (!storage->reservation.Acquire(tableBytes+textureBytes, capacity, StaticLighting::Drain))
                return fail(ErrorCode::Limit, "Insufficient static lighting allowance or device headroom for the incoming generation.");
            if (!map->charge.Resize(GpuMemoryKind::Environment, tableBytes+textureBytes))
                return fail(ErrorCode::Limit, "Insufficient GPU memory for directional lightmap.");
            glCreateBuffers(1, &map->buffer);
            glNamedBufferStorage(map->buffer, tableBytes, tables, 0);
            GLint64 uploaded{};
            glGetNamedBufferParameteri64v(map->buffer,GL_BUFFER_SIZE,&uploaded);
            if (uploaded!=GLint64(tableBytes))
                return fail(ErrorCode::Limit, "Incomplete directional lightmap table.");
            glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &map->texture);
            glTextureStorage3D(map->texture, levels, GL_RGBA16F, w, h, planes);
            glTextureParameteri(map->texture, GL_TEXTURE_MAX_LEVEL, levels-1);
            glTextureParameteri(map->texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTextureParameteri(map->texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTextureParameteri(map->texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(map->texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            GLint pbo{};
            glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&pbo);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
            constexpr GLenum fields[]={GL_UNPACK_ALIGNMENT,GL_UNPACK_ROW_LENGTH,GL_UNPACK_IMAGE_HEIGHT,
                GL_UNPACK_SKIP_PIXELS,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_IMAGES,GL_UNPACK_SWAP_BYTES};
            GLint previous[std::size(fields)];
            for (size_t i=0; i<std::size(fields); ++i) {
                glGetIntegerv(fields[i], &previous[i]);
                glPixelStorei(fields[i], i==0 ? 1 : 0);
            }
            for (unsigned lod=0; lod<levels; ++lod) {
                const auto x=w>>lod, y=h>>lod;
                glTextureSubImage3D(map->texture,lod,0,0,0,x,y,planes,GL_RGBA,GL_HALF_FLOAT,texels.data());
                texels=texels.subspan(8ull*x*y*planes);
            }
            for (size_t i=0; i<std::size(fields); ++i) glPixelStorei(fields[i], previous[i]);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);
            if (glGetError()!=GL_NO_ERROR) return fail(ErrorCode::Limit, "Directional lightmap upload failed.");
            const auto end=Clock::now();
            if(auto& log=Log::GetCoreLogger()) {
                log->info("Static lighting bytes requested={} ceiling={} dedicated={} available={} managed={} live={} reserve={} cpuStage={} table={} textures={} prepareMs={} enqueueMs={}",
                    capacity.requested,capacity.Ceiling(),capacity.dedicated,capacity.available,capacity.managed,
                    StaticLighting::liveBytes.load(),capacity.Headroom(),bytes.size(),tableBytes,textureBytes,
                    std::chrono::duration<double,std::milli>(prepared->duration).count(),
                    std::chrono::duration<double,std::milli>(end-upload).count());
            }
        }
        return map;
    }
}
