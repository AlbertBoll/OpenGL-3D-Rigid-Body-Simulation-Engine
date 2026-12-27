#include "gepch.h"
#include "Mesh/GpuMesh.h"
#include "../Renderer/GLStateCache.h"
#include "Mesh/VertexBuffer.h"
#include "Mesh/IndexBuffer.h"
#include "Mesh/Mesh.h"
#include "Core/GLContextThread.h"
#include "Core/GpuMemoryBudget.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

#include "GeometryArena.h"

namespace GEngine
{
    namespace
    {
        using Code = GpuMeshErrorCode;
        std::unexpected<GpuMeshError> Error(Code code, const char* message, std::size_t element = 0)
        { return std::unexpected(GpuMeshError{code, message, element}); }
        std::unexpected<GpuMeshError> RegistryFailure(Asset::RegistryError code)
        { return std::unexpected(GpuMeshError{Code::Registry, "Mesh registry operation failed", 0, code}); }
        GLenum Scalar(VertexScalarFormat format)
        {
            switch (format)
            {
            case VertexScalarFormat::Float32: return GL_FLOAT;
            case VertexScalarFormat::Int8: return GL_BYTE;
            case VertexScalarFormat::UInt8: return GL_UNSIGNED_BYTE;
            case VertexScalarFormat::Int16: return GL_SHORT;
            case VertexScalarFormat::UInt16: return GL_UNSIGNED_SHORT;
            case VertexScalarFormat::Int32: return GL_INT;
            case VertexScalarFormat::UInt32: return GL_UNSIGNED_INT;
            }
            return 0;
        }
        bool SameLayout(VertexLayout a, VertexLayout b)
        {
            if (a.strideBytes != b.strideBytes || a.attributes.size() != b.attributes.size()) return false;
            for (std::size_t i = 0; i < a.attributes.size(); ++i)
            {
                const auto& x = a.attributes[i]; const auto& y = b.attributes[i];
                if (x.semantic != y.semantic || x.slot != y.slot || x.scalar != y.scalar
                    || x.components != y.components || x.interpretation != y.interpretation || x.offsetBytes != y.offsetBytes)
                    return false;
            }
            return true;
        }
        bool DriverFailed(const char* operation)
        {
            const auto error = glGetError();
            if (error == GL_NO_ERROR) return false;
            if (Log::GetCoreLogger()) Log::GetCoreLogger()->error("GpuMesh {}: driver error {}", operation, error);
            return true;
        }
        struct Bindings
        {
            GLint vao = 0, array = 0;
            Bindings() { glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array); }
            ~Bindings() { glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, array); }
        };
    }

    namespace {
        struct StaticPage {
            GpuMemoryCharge charge;
            static constexpr std::size_t vertexLimit=4u<<20,indexLimit=2u<<20;
            SDL_GLContext context=SDL_GL_GetCurrentContext();
            GLuint vao{},vertices{},indices{};
            std::array<VertexAttribute,MeshAttributeSlots> attributes{};
            std::size_t attributeCount{},stride{},vertexUsed{},indexUsed{};
            MeshIndexFormat format{};
            ~StaticPage() {
                GLContextThread::RequireCurrent("static geometry page retirement");
                Asset::AssetDetail::RequireInvariant(context==SDL_GL_GetCurrentContext());
                if(vao)glDeleteVertexArrays(1,&vao);
                if(vertices)glDeleteBuffers(1,&vertices);
                if(indices)glDeleteBuffers(1,&indices);
            }
        };
        // Eight weak page slots bound slab capacity to 48 MiB per graphics thread.
        // Ranges are append-only; published meshes and outstanding leases determine lifetime.
        thread_local std::array<std::weak_ptr<StaticPage>,8> geometryPages;
        thread_local std::unordered_map<const VertexAttribute*,GeometryArena::Range> geometryRanges;
        std::expected<std::shared_ptr<StaticPage>,GpuMeshError> StaticRangePage(const MeshAsset& source) {
            const auto layout=source.Layout();
            const auto v=source.Vertices().size(),i=source.Indices().size();
            if(source.UpdateIntent()!=MeshUpdateIntent::Static || source.IndexFormat()==MeshIndexFormat::None ||
               !v || !i || v>StaticPage::vertexLimit/4 || i>StaticPage::indexLimit/4)
                return std::shared_ptr<StaticPage>{};
            std::weak_ptr<StaticPage>* free=nullptr;
            for(auto& slot:geometryPages) {
                if(auto page=slot.lock()) {
                    if(page->context==SDL_GL_GetCurrentContext() && page->format==source.IndexFormat() &&
                       v<=StaticPage::vertexLimit-page->vertexUsed && i<=StaticPage::indexLimit-page->indexUsed &&
                       SameLayout(layout,{page->stride,{page->attributes.data(),page->attributeCount}}))return page;
                } else if(!free)free=&slot;
            }
            if(!free)return std::shared_ptr<StaticPage>{};
            auto page=std::make_shared<StaticPage>();
            page->format=source.IndexFormat();page->stride=layout.strideBytes;page->attributeCount=layout.attributes.size();
            std::copy(layout.attributes.begin(),layout.attributes.end(),page->attributes.begin());
            if(!page->charge.Resize(GpuMemoryKind::Mesh,StaticPage::vertexLimit+StaticPage::indexLimit))
                return Error(Code::Allocation,"Static geometry page exceeds the available GPU memory budget");
            glCreateVertexArrays(1,&page->vao);glCreateBuffers(1,&page->vertices);glCreateBuffers(1,&page->indices);
            if(!page->vao || !page->vertices || !page->indices)return Error(Code::Allocation,"static geometry page allocation");
            glNamedBufferStorage(page->vertices,StaticPage::vertexLimit,nullptr,GL_DYNAMIC_STORAGE_BIT);
            glNamedBufferStorage(page->indices,StaticPage::indexLimit,nullptr,GL_DYNAMIC_STORAGE_BIT);
            glVertexArrayElementBuffer(page->vao,page->indices);
            glVertexArrayVertexBuffer(page->vao,0,page->vertices,0,static_cast<GLsizei>(page->stride));
            for(const auto& a:layout.attributes) {
                glEnableVertexArrayAttrib(page->vao,a.slot);
                glVertexArrayAttribBinding(page->vao,a.slot,0);
                if(a.interpretation==VertexInterpretation::Integer)
                    glVertexArrayAttribIFormat(page->vao,a.slot,a.components,Scalar(a.scalar),static_cast<GLuint>(a.offsetBytes));
                else glVertexArrayAttribFormat(page->vao,a.slot,a.components,Scalar(a.scalar),
                    a.interpretation==VertexInterpretation::Normalized,static_cast<GLuint>(a.offsetBytes));
            }
            GLint64 vb{},ib{};
            glGetNamedBufferParameteri64v(page->vertices,GL_BUFFER_SIZE,&vb);
            glGetNamedBufferParameteri64v(page->indices,GL_BUFFER_SIZE,&ib);
            if(DriverFailed("static geometry page") || vb!=StaticPage::vertexLimit || ib!=StaticPage::indexLimit)
                return Error(Code::Driver,"static geometry page storage");
            *free=page;return page;
        }
    }
    bool GeometryArena::SupportsObjectDraws()
    {
        if (SDL_GL_ExtensionSupported("GL_ARB_shader_draw_parameters") != SDL_TRUE ||
            SDL_GL_ExtensionSupported("GL_ARB_shader_viewport_layer_array") != SDL_TRUE)
            return false;
        GLint bindings{}, vertexBlocks{};
        glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &bindings);
        glGetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, &vertexBlocks);
        // Object records occupy binding 4. The vertex receiver also reads material data.
        return bindings >= 5 && vertexBlocks >= 2;
    }

    GeometryArena::Range GeometryArena::Resolve(const GpuMesh& mesh) {
        const auto it=geometryRanges.find(mesh.Layout().attributes.data());
        return it==geometryRanges.end()?Range{}:it->second;
    }

    namespace {
        // Same lifetime as the arena range and shadow partition metadata.
        // Bound the work even for assets with many overlapping submeshes.
        using Patches=std::vector<GeometryArena::SurfaceRange>;
        thread_local std::unordered_map<const VertexAttribute*,Patches> patches;
        bool RegisterPatches(const MeshAsset& source,const VertexAttribute* owner) {
            if(source.UpdateIntent()!=MeshUpdateIntent::Static || source.Submeshes().size()>256)return false;
            const auto layout=source.Layout();
            const auto p=std::ranges::find(layout.attributes,VertexSemantic::Position,&VertexAttribute::semantic);
            if(p==layout.attributes.end() || p->scalar!=VertexScalarFormat::Float32 || p->components!=3)return false;
            const auto point=[&](std::size_t i){
                std::uint32_t index{};
                if(source.IndexFormat()==MeshIndexFormat::UInt16)std::memcpy(&index,source.Indices().data()+i*2,2);
                else if(source.IndexFormat()==MeshIndexFormat::UInt32)std::memcpy(&index,source.Indices().data()+i*4,4);
                else index=static_cast<std::uint32_t>(i);
                glm::vec3 v;
                std::memcpy(&v,source.Vertices().data()+index*layout.strideBytes+p->offsetBytes,3*sizeof(float));
                return v;
            };
            const auto elements=source.IndexFormat()==MeshIndexFormat::None?source.VertexCount():source.IndexCount();
            auto remaining=2*elements;
            Patches fits;
            fits.reserve(source.Submeshes().size());
            // Several storefronts can share one indexed range. Retain
            // separate plane fits, never another copy of their vertex data.
            struct Face { glm::vec3 a,b,c,n;float area; };
            std::vector<Face> faces;
            for(const auto& part:source.Submeshes()){
                if(!part.elementCount || part.elementCount%3 || part.elementCount>remaining)return false;
                remaining-=part.elementCount;
                auto& range=fits.emplace_back();
                range.lo=range.hi=point(part.firstElement);
                const auto end=part.firstElement+part.elementCount;
                faces.clear();
                const bool fit=part.elementCount<=3*16384;
                for(auto k=part.firstElement;k<end;k+=3){
                    const auto a=point(k),b=point(k+1),c=point(k+2);
                    range.lo=glm::min(range.lo,glm::min(a,glm::min(b,c)));
                    range.hi=glm::max(range.hi,glm::max(a,glm::max(b,c)));
                    if(!fit)continue;
                    const auto n=glm::cross(b-a,c-a);
                    const auto twice=glm::length(n);
                    if(twice>0.f && std::isfinite(twice))faces.push_back({a,b,c,n/twice,.5f*twice});
                }
                if(faces.empty())continue;
                // A thin single sheet may have a little warp. Use its
                // midplane only if the entire range is a good fit.
                const auto& axis=*std::ranges::max_element(faces,{},&Face::area);
                float low=0,high=0,area=0;
                for(const auto& face:faces){
                    area+=face.area;
                    for(const auto& v:{face.a,face.b,face.c}){
                        const auto h=glm::dot(v-axis.a,axis.n);
                        low=std::min(low,h);high=std::max(high,h);
                    }
                }
                range.area=area;
                if(high-low<=.02f*std::sqrt(area) &&
                   std::ranges::all_of(faces,[&](const auto& f){return glm::dot(f.n,axis.n)>.99f;})){
                    range.planes.push_back({axis.a+.5f*(high+low)*axis.n,axis.n,range.lo,range.hi,area,.5f*(high-low)});
                    continue;
                }
                // Bound discovery on curved meshes. Start from large faces,
                // not the first triangle (often trim). Use a scale-relative
                // fit here and check the transformed error in world units.
                for(unsigned k=0;k<12 && !faces.empty();++k){
                    const auto& seed=*std::ranges::max_element(faces,{},&Face::area);
                    GeometryArena::PlanePatch plane{seed.a,seed.n,seed.a,seed.a};
                    const float tolerance=.0005f*std::sqrt(seed.area);
                    std::erase_if(faces,[&](const Face& face){
                        if(glm::dot(face.n,plane.normal)<.99999f)return false;
                        const auto distance=[&](glm::vec3 v){return std::abs(glm::dot(v-plane.origin,plane.normal));};
                        const auto error=std::max(distance(face.a),std::max(distance(face.b),distance(face.c)));
                        if(error>tolerance)return false;
                        plane.deviation=std::max(plane.deviation,error);
                        plane.area+=face.area;
                        plane.lo=glm::min(plane.lo,glm::min(face.a,glm::min(face.b,face.c)));
                        plane.hi=glm::max(plane.hi,glm::max(face.a,glm::max(face.b,face.c)));
                        return true;
                    });
                    if(!plane.area)break;
                    if(plane.area>=.01f*area)range.planes.push_back(plane);
                }
            }
            if(fits.empty())return false;
            patches.emplace(owner,std::move(fits));
            return true;
        }
    }

    const GeometryArena::SurfaceRange* GeometryArena::Surface(const GpuMesh& mesh,std::size_t submesh) {
        const auto it=patches.find(mesh.Layout().attributes.data());
        if(it==patches.end() || submesh>=it->second.size())return nullptr;
        return &it->second[submesh];
    }

    namespace {
        thread_local std::unordered_map<const VertexAttribute*,std::vector<ShadowGeometry::Geometry>> shadowGeometry;
        bool RegisterShadowRanges(const MeshAsset& source,const VertexAttribute* identity,GLuint vao,GLint base,unsigned first) {
            if(source.UpdateIntent()!=MeshUpdateIntent::Static || source.IndexFormat()==MeshIndexFormat::None ||
                source.IndexCount()<3*2048 || source.Submeshes().size()>64)return false;
            const auto layout=source.Layout();
            auto pos=std::ranges::find_if(layout.attributes,[](const auto& a){return a.semantic==VertexSemantic::Position;});
            if(pos==layout.attributes.end() || pos->scalar!=VertexScalarFormat::Float32 || pos->components!=3)return false;
            auto indexed=source.Indices();
            const bool shortIndex=source.IndexFormat()==MeshIndexFormat::UInt16;
            constexpr unsigned maxParts=512;
            unsigned available=maxParts;
            std::vector<ShadowGeometry::Geometry> groups;
            for(const auto& sub:source.Submeshes()){
                auto& group=groups.emplace_back();
                if(sub.elementCount<3*2048 || sub.elementCount%3 || available<2)continue;
                group.vao=vao;group.type=shortIndex?GL_UNSIGNED_SHORT:GL_UNSIGNED_INT;group.base=base;group.first=first;
                const auto parts=(std::min)({(sub.elementCount/3+383)/384,std::size_t{192},std::size_t(available)});
                const auto step=((sub.elementCount/3+parts-1)/parts)*3;
                for(auto start=sub.firstElement;start<sub.firstElement+sub.elementCount;start+=step) {
                    auto& part=group.parts.emplace_back();--available;
                    part.first=static_cast<unsigned>(start);
                    part.count=static_cast<unsigned>((std::min)(step,sub.firstElement+sub.elementCount-start));
                    for(std::size_t j=start;j<start+part.count;++j) {
                        std::uint32_t index{};
                        if(shortIndex){std::uint16_t v;std::memcpy(&v,indexed.data()+2*j,2);index=v;}
                        else std::memcpy(&index,indexed.data()+4*j,4);
                        float p[3];std::memcpy(p,source.Vertices().data()+index*layout.strideBytes+pos->offsetBytes,sizeof(p));
                        for(unsigned a=0;a<3;++a){
                            const auto value=double(p[a]);
                            if(part.local.empty)part.local.minimum[a]=part.local.maximum[a]=value;
                            else {part.local.minimum[a]=(std::min)(part.local.minimum[a],value);
                                  part.local.maximum[a]=(std::max)(part.local.maximum[a],value);}
                        }
                        part.local.empty=false;
                    }
                }
            }
            if(available==maxParts)return false;
            shadowGeometry.emplace(identity,std::move(groups));return true;
        }
    }
    ShadowGeometry::Geometry* ShadowGeometry::Find(const GpuMesh& mesh,std::size_t submesh,const Math::Mat4& world) {
        const auto it=shadowGeometry.find(mesh.Layout().attributes.data());
        if(it==shadowGeometry.end()||submesh>=it->second.size())return nullptr;
        auto& g=it->second[submesh];if(g.parts.empty())return nullptr;
        if(!g.transformed || g.matrix!=world) {
            for(auto& p:g.parts)p.world=TransformBounds(p.local,world);
            g.matrix=world;g.transformed=true;
        }
        return &g;
    }

    struct GpuMesh::Storage
    {
        GpuMemoryCharge dedicatedStorage;
        // These are the Phase 22 owners. The new path bypasses legacy allocating /
        // exception-based upload APIs; their existing destructors retire each name.
        Buffer::VertexBuffer vertex;
        Buffer::IndexBuffer index;
        Mesh vao{nullptr}; // Retires before its buffers (reverse member order).
        SDL_GLContext context = SDL_GL_GetCurrentContext();
        std::array<VertexAttribute, MeshAttributeSlots> attributes{};
        std::size_t attributeCount = 0, stride = 0, vertices = 0, indices = 0;
        std::unique_ptr<SubmeshRange[]> submeshes;
        std::size_t submeshCount = 0;
        std::uint32_t materialSlots = 0;
        MeshIndexFormat indexFormat = MeshIndexFormat::None;
        MeshUpdateIntent intent = MeshUpdateIntent::Static;
        std::shared_ptr<StaticPage> page;
        GeometryArena::Range range;
        bool hasShadowRanges{},hasPatches{};
        LocalBounds bounds;
        void RequireContext() const
        {
            GLContextThread::RequireCurrent("GpuMesh operation/retirement");
            Asset::AssetDetail::RequireInvariant(context == SDL_GL_GetCurrentContext());
        }
        ~Storage() {
            RequireContext();
            if(hasPatches)patches.erase(attributes.data());
            if(hasShadowRanges)shadowGeometry.erase(attributes.data());
            if(range.vao)geometryRanges.erase(attributes.data());
        }
    };

    GpuMesh::GpuMesh() noexcept = default;
    GpuMesh::~GpuMesh() = default;
    GpuMesh::GpuMesh(GpuMesh&& other) noexcept
        : m_Storage(std::move(other.m_Storage)),
          m_AuthoringMetadata(std::exchange(other.m_AuthoringMetadata, {}))
    {
    }
    GpuMesh& GpuMesh::operator=(GpuMesh&& other) noexcept
    {
        if (this != &other)
        {
            m_Storage = std::move(other.m_Storage);
            m_AuthoringMetadata = std::exchange(other.m_AuthoringMetadata, {});
        }
        return *this;
    }
    GpuMesh::operator bool() const noexcept { return bool(m_Storage); }
    VertexLayout GpuMesh::Layout() const noexcept
    { return m_Storage ? VertexLayout{m_Storage->stride, {m_Storage->attributes.data(), m_Storage->attributeCount}} : VertexLayout{}; }
    std::span<const SubmeshRange> GpuMesh::Submeshes() const noexcept
    { return m_Storage ? std::span<const SubmeshRange>{m_Storage->submeshes.get(), m_Storage->submeshCount} : std::span<const SubmeshRange>{}; }
    std::size_t GpuMesh::VertexCount() const noexcept { return m_Storage ? m_Storage->vertices : 0; }
    std::size_t GpuMesh::IndexCount() const noexcept { return m_Storage ? m_Storage->indices : 0; }
    MeshIndexFormat GpuMesh::IndexFormat() const noexcept { return m_Storage ? m_Storage->indexFormat : MeshIndexFormat::None; }
    MeshUpdateIntent GpuMesh::UpdateIntent() const noexcept { return m_Storage ? m_Storage->intent : MeshUpdateIntent::Static; }
    std::uint32_t GpuMesh::MaterialSlotCount() const noexcept { return m_Storage ? m_Storage->materialSlots : 0; }
    LocalBounds GpuMesh::Bounds() const noexcept { return m_Storage ? m_Storage->bounds : LocalBounds{}; }

    std::uint64_t GpuMesh::DedicatedBytes() const noexcept
    {
        return m_Storage ? m_Storage->dedicatedStorage.Bytes() : 0;
    }

    std::expected<GpuMesh, GpuMeshError> GpuMesh::Create(const MeshAsset& source)
    {
        return CreateStorage(source, true);
    }

    std::expected<GpuMesh, GpuMeshError> GpuMesh::CreateStorage(const MeshAsset& source, bool allowPage)
    {
        GLContextThread::RequireCurrent("GpuMesh creation");
        const auto layout = source.Layout();
        if (!layout.strideBytes || layout.attributes.empty()) return Error(Code::InvalidAsset, "Moved-from mesh source");
        if (DriverFailed("before creation")) return Error(Code::Driver, "Pre-existing driver error; no mesh created");
        GLint maxAttributes = 0, maxStride = 0;
        glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxAttributes);
        glGetIntegerv(GL_MAX_VERTEX_ATTRIB_STRIDE, &maxStride);
        const auto maxCount = static_cast<std::size_t>((std::numeric_limits<GLsizei>::max)());
        const auto maxBytes = static_cast<std::size_t>((std::numeric_limits<GLsizeiptr>::max)());
        if (maxStride <= 0 || layout.strideBytes > static_cast<std::size_t>(maxStride)
            || layout.strideBytes > maxCount || source.VertexCount() > maxCount || source.IndexCount() > maxCount
            || source.VertexCount() > maxBytes / layout.strideBytes
            || source.Vertices().size() != source.VertexCount() * layout.strideBytes || source.Indices().size() > maxBytes)
            return Error(Code::DeviceLimit, "Mesh record/count/storage exceeds device or API limits");
        for (const auto& a : layout.attributes)
            if (a.slot >= maxAttributes || !Scalar(a.scalar))
                return Error(Code::DeviceLimit, "Unsupported attribute format or slot", a.slot);

        GpuMesh result;
        result.m_AuthoringMetadata = source.AuthoringMetadata();
        result.m_Storage.reset(new (std::nothrow) Storage);
        if (!result.m_Storage) return Error(Code::Allocation, "Mesh owner allocation failed");
        auto& s = *result.m_Storage;
        if (!source.Submeshes().empty())
        {
            s.submeshes.reset(new (std::nothrow) SubmeshRange[source.Submeshes().size()]);
            if (!s.submeshes) return Error(Code::Allocation, "Submesh metadata allocation failed");
            std::copy(source.Submeshes().begin(), source.Submeshes().end(), s.submeshes.get());
        }
        s.submeshCount = source.Submeshes().size(); s.materialSlots = source.MaterialSlotCount();
        std::copy(layout.attributes.begin(), layout.attributes.end(), s.attributes.begin());
        s.attributeCount = layout.attributes.size(); s.stride = layout.strideBytes;
        s.vertices = source.VertexCount(); s.indices = source.IndexCount();
        s.indexFormat = source.IndexFormat(); s.intent = source.UpdateIntent();
        s.bounds = source.Bounds();
        try {
            s.hasPatches=RegisterPatches(source,s.attributes.data());
        } catch(const std::bad_alloc&) {
            // Planar metadata is optional. Retain the regular material path.
        }
        std::expected<std::shared_ptr<StaticPage>, GpuMeshError> allocation;
        if (allowPage) allocation = StaticRangePage(source);
        if(!allocation)return std::unexpected(allocation.error());
        if(auto page=std::move(*allocation)) {
            const bool small=s.indexFormat==MeshIndexFormat::UInt16;
            const auto first=static_cast<unsigned>(page->indexUsed/(small?2:4));
            const auto base=static_cast<GLint>(page->vertexUsed/s.stride);
            glNamedBufferSubData(page->vertices,page->vertexUsed,source.Vertices().size(),source.Vertices().data());
            glNamedBufferSubData(page->indices,page->indexUsed,source.Indices().size(),source.Indices().data());
            if(DriverFailed("static geometry upload"))return Error(Code::Driver,"static geometry upload");
            page->vertexUsed+=source.Vertices().size();page->indexUsed+=source.Indices().size();
            s.page=std::move(page);s.range={s.page->vao,GLenum(small?GL_UNSIGNED_SHORT:GL_UNSIGNED_INT),first,base,
                s.page->indices,GLuint(StaticPage::indexLimit/(small?2:4))};
            geometryRanges.emplace(s.attributes.data(),s.range);
            s.hasShadowRanges=RegisterShadowRanges(source,s.attributes.data(),s.range.vao,s.range.baseVertex,s.range.firstIndex);
            return result;
        }

        if(!s.dedicatedStorage.Resize(GpuMemoryKind::Mesh,std::uint64_t(source.Vertices().size()) + source.Indices().size()))
            return Error(Code::Allocation,"Mesh exceeds the available GPU memory budget");
        Bindings previous;
        glGenVertexArrays(1, &s.vao.m_VertexArrayRef);
        if (!s.vao.m_VertexArrayRef) return Error(Code::Allocation, "Driver did not allocate a vertex array");
        glBindVertexArray(s.vao.m_VertexArrayRef);
        glGenBuffers(1, &s.vertex.m_VertexBufferRef);
        if (!s.vertex.m_VertexBufferRef) return Error(Code::Allocation, "Driver did not allocate a vertex buffer");
        s.vertex.m_CapacityBytes = source.Vertices().size();
        glBindBuffer(GL_ARRAY_BUFFER, s.vertex.m_VertexBufferRef);
        const auto usage = s.intent == MeshUpdateIntent::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(source.Vertices().size()), source.Vertices().data(), usage);
        GLint64 bytes = -1;
        glGetBufferParameteri64v(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
        if (DriverFailed("vertex upload") || bytes != static_cast<GLint64>(source.Vertices().size()))
            return Error(Code::Driver, "Vertex upload/storage verification failed");
        for (const auto& a : layout.attributes)
        {
            glEnableVertexAttribArray(a.slot);
            if (a.interpretation == VertexInterpretation::Integer)
                glVertexAttribIPointer(a.slot, a.components, Scalar(a.scalar), static_cast<GLsizei>(s.stride), reinterpret_cast<const void*>(a.offsetBytes));
            else glVertexAttribPointer(a.slot, a.components, Scalar(a.scalar), a.interpretation == VertexInterpretation::Normalized,
                static_cast<GLsizei>(s.stride), reinterpret_cast<const void*>(a.offsetBytes));
            const std::pair<GLenum, GLint> expected[]{
                {GL_VERTEX_ATTRIB_ARRAY_ENABLED, GL_TRUE}, {GL_VERTEX_ATTRIB_ARRAY_SIZE, a.components},
                {GL_VERTEX_ATTRIB_ARRAY_TYPE, static_cast<GLint>(Scalar(a.scalar))},
                {GL_VERTEX_ATTRIB_ARRAY_STRIDE, static_cast<GLint>(s.stride)},
                {GL_VERTEX_ATTRIB_ARRAY_INTEGER, a.interpretation == VertexInterpretation::Integer},
                {GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, a.interpretation == VertexInterpretation::Normalized},
                {GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, static_cast<GLint>(s.vertex.m_VertexBufferRef)}};
            for (const auto& [key, value] : expected)
            {
                GLint actual = -1; glGetVertexAttribiv(a.slot, key, &actual);
                if (actual != value) return Error(Code::Driver, "Vertex attribute binding verification failed", a.slot);
            }
            void* pointer = nullptr; glGetVertexAttribPointerv(a.slot, GL_VERTEX_ATTRIB_ARRAY_POINTER, &pointer);
            if (reinterpret_cast<std::uintptr_t>(pointer) != a.offsetBytes)
                return Error(Code::Driver, "Vertex attribute offset verification failed", a.slot);
        }
        if (s.indexFormat != MeshIndexFormat::None)
        {
            glGenBuffers(1, &s.index.m_IndexBufferRef);
            if (!s.index.m_IndexBufferRef) return Error(Code::Allocation, "Driver did not allocate an index buffer");
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.index.m_IndexBufferRef);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(source.Indices().size()), source.Indices().data(), GL_STATIC_DRAW);
            bytes = -1; glGetBufferParameteri64v(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
            if (DriverFailed("index upload") || bytes != static_cast<GLint64>(source.Indices().size()))
                return Error(Code::Driver, "Index upload/storage verification failed");
        }
        if (DriverFailed("mesh creation")) return Error(Code::Driver, "Driver rejected mesh creation");
        if(s.intent==MeshUpdateIntent::Static && s.indexFormat!=MeshIndexFormat::None) {
            s.range={s.vao.m_VertexArrayRef,s.indexFormat==MeshIndexFormat::UInt16?GLenum(GL_UNSIGNED_SHORT):GLenum(GL_UNSIGNED_INT),0,0,
                s.index.m_IndexBufferRef,GLuint(s.indices)};
            geometryRanges.emplace(s.attributes.data(),s.range);
        }
        s.hasShadowRanges=RegisterShadowRanges(source,s.attributes.data(),s.vao.m_VertexArrayRef,0,0);
        return result;
    }

    std::expected<void, GpuMeshError> GpuMesh::UpdateVertices(const VertexRecordUpdate& update)
    {
        if (!m_Storage) return Error(Code::InvalidMesh, "Empty mesh owner");
        auto& s = *m_Storage; s.RequireContext();
        if (s.intent != MeshUpdateIntent::Dynamic) return Error(Code::Immutable, "Static vertex content cannot be updated");
        if (!SameLayout(update.layout, Layout())) return Error(Code::IncompatibleLayout, "Update must preserve the exact vertex layout");
        if (update.firstVertex > s.vertices || update.vertexCount > s.vertices - update.firstVertex)
            return Error(Code::InvalidRange, "Update exceeds vertex capacity");
        // Creation proved capacity*stride representable; bounded ranges inherit it.
        const auto bytes = update.vertexCount * s.stride, offset = update.firstVertex * s.stride;
        if (update.records.size() != bytes) return Error(Code::PayloadMismatch, "Update must contain complete vertex records");
        std::size_t positionOffset = 0;
        auto bounds = s.bounds;
        for (const auto& a : Layout().attributes) if (a.semantic == VertexSemantic::Position) positionOffset = a.offsetBytes;
        for (std::size_t i = 0; i < update.vertexCount; ++i)
        {
            float position[3]; std::memcpy(position, update.records.data() + i * s.stride + positionOffset, sizeof(position));
            for (float value : position) if (!std::isfinite(value)) return Error(Code::NonFinitePosition, "Nonfinite updated position", i);
            // Retain a conservative union across partial updates without retaining
            // the heavy CPU vertex payload. Recreation restores tight mesh bounds.
            for (int axis = 0; axis != 3; ++axis)
            {
                bounds.minimum[axis] = (std::min)(bounds.minimum[axis], double(position[axis]));
                bounds.maximum[axis] = (std::max)(bounds.maximum[axis], double(position[axis]));
            }
        }
        if (!bytes) return {};
        if (DriverFailed("before vertex update")) return Error(Code::Driver, "Pre-existing driver error; no mesh update issued");
        Bindings previous;
        glBindBuffer(GL_ARRAY_BUFFER, s.vertex.m_VertexBufferRef);
        glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(bytes), update.records.data());
        std::array<double, 3> extent;
        const double infinity = std::numeric_limits<double>::infinity();
        for (int axis = 0; axis != 3; ++axis)
        {
            bounds.sphereCenter[axis] = (bounds.minimum[axis] + bounds.maximum[axis]) * .5;
            extent[axis] = std::nextafter((std::max)(bounds.maximum[axis] - bounds.sphereCenter[axis],
                bounds.sphereCenter[axis] - bounds.minimum[axis]), infinity);
        }
        bounds.sphereRadius = std::nextafter(std::hypot(extent[0], extent[1], extent[2]), infinity);
        // An issued update may have modified storage even if the driver reports
        // failure. The union is safe for both old and attempted content.
        s.bounds = bounds;
        if (DriverFailed("vertex update")) return Error(Code::Driver, "Driver rejected vertex update");
        return {};
    }

    std::expected<void, GpuMeshError> GpuMesh::DrawSubmesh(std::size_t submesh, MeshPrimitive primitive) const
    { return DrawSubmeshInstanced(submesh, 1, primitive); }

    std::expected<void, GpuMeshError> GpuMesh::DrawSubmeshInstanced(
        std::size_t submesh, std::size_t instances, MeshPrimitive primitive) const
    {
        if (!m_Storage) return Error(Code::InvalidMesh, "Empty mesh owner");
        const auto& s = *m_Storage; s.RequireContext();
        if (submesh >= s.submeshCount) return Error(Code::InvalidRange, "Submesh index out of range", submesh);
        GLenum mode = 0;
        switch (primitive)
        {
        case MeshPrimitive::Points: mode = GL_POINTS; break;
        case MeshPrimitive::Lines: mode = GL_LINES; break;
        case MeshPrimitive::Triangles: mode = GL_TRIANGLES; break;
        default: return Error(Code::InvalidPrimitive, "Unsupported primitive topology");
        }
        const auto& range = s.submeshes[submesh];
        if (instances > static_cast<std::size_t>((std::numeric_limits<GLsizei>::max)()))
            return Error(Code::DeviceLimit, "Instance count exceeds the draw API limit", instances);
        if (!range.elementCount || !instances) return {};
        if (DriverFailed("before draw")) return Error(Code::Driver, "Pre-existing driver error; no draw issued");
        // A retained submission restores the incoming VAO once at its boundary.
        // Standalone draws keep the existing preserve-binding contract.
        std::optional<Bindings> previous;
        const auto vao=s.page?s.range.vao:s.vao.m_VertexArrayRef;
        if(auto* state=RenderBackend::GLStateCache::Current()) state->VertexArray(vao);
        else { previous.emplace(); glBindVertexArray(vao); }
        if (s.page) {
            const auto offset=std::uintptr_t(s.range.firstIndex+range.firstElement)*(s.indexFormat==MeshIndexFormat::UInt16?2:4);
            glDrawElementsInstancedBaseVertex(mode,static_cast<GLsizei>(range.elementCount),s.range.type,
                reinterpret_cast<const void*>(offset),static_cast<GLsizei>(instances),s.range.baseVertex);
        } else if (s.indexFormat == MeshIndexFormat::None)
        {
            if (instances == 1) glDrawArrays(mode, static_cast<GLint>(range.firstElement), static_cast<GLsizei>(range.elementCount));
            else glDrawArraysInstanced(mode, static_cast<GLint>(range.firstElement),
                static_cast<GLsizei>(range.elementCount), static_cast<GLsizei>(instances));
        }
        else
        {
            const bool shortIndex = s.indexFormat == MeshIndexFormat::UInt16;
            const auto* offset = reinterpret_cast<const void*>(range.firstElement * (shortIndex ? 2 : 4));
            if (instances == 1) glDrawElements(mode, static_cast<GLsizei>(range.elementCount),
                shortIndex ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, offset);
            else glDrawElementsInstanced(mode, static_cast<GLsizei>(range.elementCount),
                shortIndex ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, offset, static_cast<GLsizei>(instances));
        }
        if (DriverFailed("draw")) return Error(Code::Driver, "Driver rejected submesh draw", submesh);
        return {};
    }

    std::expected<Asset::MeshHandle, GpuMeshError> PublishMesh(MeshRegistry& registry,
        const Asset::AssetPublication::Publication& access, const MeshAsset& source)
    {
        auto mesh = GpuMesh::Create(source);
        if (!mesh) return std::unexpected(mesh.error());
        auto handle = registry.Create(access, std::move(*mesh));
        if (!handle) return RegistryFailure(handle.error());
        return *handle;
    }
    std::expected<void, GpuMeshError> UpdateMesh(MeshRegistry& registry,
        const Asset::AssetPublication::Publication& access, Asset::MeshHandle handle, const VertexRecordUpdate& update)
    {
        auto result = registry.Update<GpuMeshError>(access, handle, [&](GpuMesh& mesh) { return mesh.UpdateVertices(update); });
        if (!result) return RegistryFailure(result.error());
        return *result;
    }
}
