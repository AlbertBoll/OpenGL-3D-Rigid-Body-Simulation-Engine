#pragma once
#include "Project/ProjectEnvironment.h"
#include "Core/FrameBuffer.h"
#include "Renderer/SceneShaderReload.h"
#include <functional>

namespace GEngine
{
    enum class EnvironmentPreview { Panorama, Cubemap, Irradiance, Prefiltered, Brdf, FaceStrip };
    struct EnvironmentFraming {
        float zoom=1,x=.5f,y=.5f;
        bool operator==(const EnvironmentFraming&) const=default;
    };
    struct EnvironmentMemoryEstimate {std::size_t products{},sharedLut{},source{},transfer{},cachePayload{};};
    // One maximum derived payload plus a verified 40 MiB encoded 4K source.
    inline constexpr std::size_t EnvironmentCacheJobBytes=256u*1024*1024;
    EnvironmentMemoryEstimate EstimateEnvironmentMemory(const Project::EnvironmentRecord&);
    // One editor inspection lease, allocated only for an explicit full-source view.
    class EnvironmentOriginalPanorama {
    public:
        EnvironmentOriginalPanorama();
        ~EnvironmentOriginalPanorama();
        Project::Result<bool> Advance(const Asset::RadiancePanorama&);
    private:
        friend struct EnvironmentGeneration;
        struct Storage;
        std::unique_ptr<Storage> storage_;
    };

    struct EnvironmentGeneration {
        EnvironmentGeneration();
        ~EnvironmentGeneration();
        EnvironmentGeneration(const EnvironmentGeneration&)=delete;
        struct Storage;
        std::shared_ptr<Storage> storage;
        Project::Result<std::shared_ptr<EnvironmentGeneration>> RetainFor(SceneRenderResources&) const;
        Asset::TextureHandle Sky() const;
        float RadianceScale() const;
        std::string_view SourceRevision() const;
        std::size_t Bytes() const;
        // Only the exclusive owner of a fenced, suspended sky may
        // exchange its auxiliary products for verified CPU backing.
        std::size_t ParkFilters(std::size_t limit) const;
        Project::Result<void> RestoreFilters() const;
        unsigned MipCount() const;
        Project::EnvironmentSizes Sizes() const;
        bool Restored() const;
        std::uint64_t LightingRevision() const;
        // The caller retains this immutable generation through submission. Linear cube
        // samples use RadianceScale(); the shared integration LUT uses its native scale.
        Project::Result<void> BindLighting(unsigned irradianceUnit,unsigned specularUnit,unsigned brdfUnit) const;
        Project::Result<void> BindProbe(unsigned irradianceUnit,unsigned specularUnit) const;
        // An inspector owns its own optional panorama upload. Neither
        // direct lighting nor IBL uses this two-dimensional product.
        struct Panorama;
        Project::Result<void> Preview(const FrameBuffer&,EnvironmentPreview,unsigned mip,float exposure,
            std::shared_ptr<Panorama>&,EnvironmentFraming framing={},const EnvironmentOriginalPanorama* original=nullptr) const;
    private:
        friend class EnvironmentProcessing;
        friend class EnvironmentShaderRefresh;
        SceneRenderResources* skyOwner_{};
    };

    class EnvironmentProcessing {
    public:
        static Project::Result<std::unique_ptr<EnvironmentProcessing>> Begin(SceneRenderResources&,
            std::shared_ptr<Project::PreparedEnvironment>,const Project::Descriptor* project=nullptr);
        ~EnvironmentProcessing();
        Project::Result<bool> Advance();
        Project::Result<bool> AdvanceBudgeted(bool stopAtRenderable=false,const std::function<void(const char*)>& observe={});
        bool Renderable() const;
        float Progress() const;
        const char* Stage() const;
        std::shared_ptr<EnvironmentGeneration> Completed() const;
        std::shared_ptr<std::vector<std::byte>> CachePayload() const;
    private:
        friend class EnvironmentShaderRefresh;
        struct Work;
        explicit EnvironmentProcessing(std::unique_ptr<Work>);
        std::unique_ptr<Work> work_;
    };
    // The importer parks while these private, frame-budgeted bakes use its
    // linked programs. No live texture or program changes until Commit.
    class EnvironmentShaderRefresh {
    public:
        EnvironmentShaderRefresh();
        ~EnvironmentShaderRefresh();
        bool Advance(const SceneShaderReload::Schedule&,const std::function<unsigned(unsigned)>& replacement);
        std::size_t Commit();
    private:
        struct State;
        std::unique_ptr<State> state;
    };
    std::filesystem::path EnvironmentCachePath(const std::filesystem::path&,const Project::EnvironmentRecord&,
        std::string_view kernelRecipe={});
    std::shared_ptr<std::vector<std::byte>> ReadEnvironmentCache(const std::filesystem::path&,const Project::EnvironmentRecord&,float& peakRadiance,const std::atomic_bool* cancel=nullptr);
    bool WriteEnvironmentCache(const std::filesystem::path&,const Project::EnvironmentRecord&,float peakRadiance,std::span<const std::byte>,const Asset::UploadCancellation* cancel=nullptr);
}
