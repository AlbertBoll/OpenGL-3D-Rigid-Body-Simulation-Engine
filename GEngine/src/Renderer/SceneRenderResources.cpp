#include "gepch.h"
#include "Renderer/SceneRenderResources.h"
#include "Renderer/SceneShaderReload.h"
#include "SceneShaderSources.h"
#include "SceneShaderInterface.h"
#include "SceneShaderProgram.h"
#include "ShaderCompilerProcess.h"
#include "ShaderImportThread.h"
#include "ShaderGeneration.h"
#include "EnvironmentProcessing.h"
#include <future>
#include "Scene/_Entity.h"
#include "Core/GEngine.h"
#include "Core/GpuMemoryBudget.h"
#include "Core/RuntimeAssets.h"
#include "Core/Utf8Path.h"
#include "Managers/ShapeManager.h"
#include "Managers/AssetsManager.h"
#include "Managers/ShaderManager.h"
#include <fstream>
#include <format>
#include <new>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include "IrradianceField.inl"
#include "ReflectionVisibility.inl"
#include "DirectionalLightmap.inl"
#include "HighFidelityLighting.h"
#include "SubmissionGpuLayout.h"
#include "../Mesh/GeometryArena.h"
#include "../Assets/ShaderBackend.h"
#include "../Assets/TextureBackend.h"
// Focused checks execute only under the RBS validation opt-in. Their native
// observation/shader probes compile here so normal application includes stay semantic.
#define GENGINE_MATERIAL_AUTHORING_BACKEND
#include "../../../RigidBodySimulation/tests/MaterialAuthoringChecks.h"
#undef GENGINE_MATERIAL_AUTHORING_BACKEND
#define GENGINE_SHADER_DESCRIPTION_BACKEND
#include "../../../RigidBodySimulation/tests/ShaderDescriptionChecks.h"
#undef GENGINE_SHADER_DESCRIPTION_BACKEND
#define GENGINE_SHADER_RELOAD_BACKEND
#include "../../../RigidBodySimulation/tests/ShaderReloadChecks.h"
#undef GENGINE_SHADER_RELOAD_BACKEND

namespace GEngine
{
    struct SceneShaderRecipe
    {
        SceneMaterialKind kind;
        std::vector<MaterialParameterDecl> parameters;
        std::optional<MaterialKind> authored;
        bool localProbe;
        IndirectReceiver receiver;
        bool objectDraws, radiance;
        bool replayMask{};
        SceneShaders::PlanarPass planar{};

        SceneShaderRecipe(SceneMaterialKind k, std::span<const MaterialParameterDecl> p,
                          std::optional<MaterialKind> material = {}, bool local = false,
                          IndirectReceiver r = IndirectReceiver::LocalProbe)
            : kind(k), parameters(p.begin(), p.end()), authored(material), localProbe(local), receiver(r),
              objectDraws(k == SceneMaterialKind::Lit && material && GeometryArena::SupportsObjectDraws()),
              radiance((ReflectionFor(r)==ReflectionReceiver::Radiance ||
                  (UsesCorrelatedDirect(r) && IndexedSurfaceProfile(r))) && ReflectionVisibility::SupportsRadiance()) {}

        static bool IndexedSurfaceProfile(IndirectReceiver kind) {
            return LayoutOf(kind)==LightmapLayout::SurfaceOpponent &&
                DiffuseReceiver(kind)==IndirectReceiver::LocalProbe &&
                ReflectionFor(kind)==ReflectionReceiver::Depth;
        }

        // Geometry and coefficients, optional region tree, or a separate
        // cutout receiver. Spatial GELM alone can use just the depth bound.
        unsigned SurfaceBlocks() const {
            if(LayoutOf(receiver)==LightmapLayout::EmissiveSurface)return 3u;
            if(LayoutOf(receiver)==LightmapLayout::EmissiveSurfaceReflections ||
               LayoutOf(receiver)==LightmapLayout::MixedSurface)return 7u;
            if(!UsesSurfaceLighting(receiver))return LayoutOf(receiver)==LightmapLayout::Spatial ? 16u : 0u;
            if(authored==MaterialKind::Masked)
                return LayoutOf(receiver)==LightmapLayout::SurfaceSparse ? 8u : 0u;
            if(LayoutOf(receiver)==LightmapLayout::SurfaceSparse)return 11u;
            const auto layout=LayoutOf(receiver);
            return layout==LightmapLayout::SurfaceRegions || layout==LightmapLayout::SurfaceOpponent ? 7u : 3u;
        }

        const char* Vertex() const
        {
            return kind == SceneMaterialKind::Sky ? SceneShaders::SkyVertex :
                   kind == SceneMaterialKind::Helper ? "helper.vert" : "surface.vert";
        }

        const char* Fragment() const
        {
            if (authored && kind == SceneMaterialKind::Unlit) return "unlit.frag";
            if (authored && kind == SceneMaterialKind::Helper) return "debug_color.frag";
            return kind == SceneMaterialKind::Lit ? SceneShaders::Surface :
                   kind == SceneMaterialKind::Helper ? SceneShaders::Helper :
                   kind == SceneMaterialKind::PointLight ? SceneShaders::Point : SceneShaders::SkyFragment;
        }
    };

    namespace
    {
        thread_local SceneShaderReloadState* editorShaders{};
        const SceneShaders::Sources* PublishedShaders();

        void ApplyLitCoverage(std::string& source)
        {
            // Preserve the lighting implementation and wrap only fragment coverage.
            source.insert(source.find('\n') + 1, "#define main frameLightingMain\n");
            source += R"(
#undef main
uniform int frameAlphaMode;
uniform float frameAlphaCutoff, frameOpacity;
uniform bool framePremultiplied;
#ifdef GENGINE_PLANAR_CAPTURE
uniform uint geMaskFirst;
#endif
#if defined(GENGINE_SURFACE_MASK) || defined(GENGINE_PLANAR_CAPTURE)
#ifdef PROFILE_SHADOW_RECEIVER
// This program runs only after ordered depth/coverage ownership has
// been established. Early depth has no write side effects on replay.
layout(early_fragment_tests) in;
layout(binding=0, r32ui) readonly uniform uimage2DMS geSampleOwners;
#else
layout(location=1) out uint geVisibleOwner;
uniform bool geRecordCoverage;
#endif
#endif
void main() {
#ifdef GE_LOCAL_RETURN
    float coverage = geReadCoverage();
#else
    float coverage = geBaseSample().a * frameOpacity * frameBaseAlpha;
    if (frameAlphaMode == 1 && coverage < frameAlphaCutoff) discard;
#endif
#if (defined(GENGINE_SURFACE_MASK) || defined(GENGINE_PLANAR_CAPTURE)) && !defined(PROFILE_SHADOW_RECEIVER)
    if(geRecordCoverage){
#ifdef GE_LOCAL_RETURN
        if(!geCovered)discard;
#endif
        geVisibleOwner=geMaskFirst+uint(gl_PrimitiveID);
        return;
    }
#endif
    frameLightingMain();
#ifdef GE_LOCAL_RETURN
    if(!geCovered)discard;
#endif
#if defined(GENGINE_SURFACE_MASK) && defined(PROFILE_SHADOW_RECEIVER)
    // Check ties after the material and lighting derivatives.
    uint owner=geMaskFirst+uint(gl_PrimitiveID);
    if(imageLoad(geSampleOwners,ivec2(gl_FragCoord.xy),gl_SampleID).r!=owner)discard;
#endif
    FragColor.a = frameAlphaMode == 2 ? coverage : 1.0;
#ifdef GENGINE_PROJECTED_VIEW
    if(geMirrorPass<0.)FragColor.a*=geMirrorCoverage;
#endif
    if (frameAlphaMode == 2 && framePremultiplied) FragColor.rgb *= coverage;
}
)";
        }

        std::expected<Asset::ShaderDescription, SceneResourceError>
        DescribePackedProgram(const char* vertex, const char* vertexFile, const std::string& source, const char* fragment,
                            SceneMaterialKind kind,
                            std::span<const MaterialParameterDecl> parameters, bool typed,
                            bool pairedReceiver, bool objectDraws, bool diskProfile, SceneShaders::PlanarPass planar,
                            bool meshLighting)
        {
            std::string vertexSource(vertex), fragmentSource(source);
            if(planar==SceneShaders::PlanarPass::Receiver){
                fragmentSource.insert(fragmentSource.find('\n')+1,"#define GENGINE_PLANAR_RECEIVER 1\n");
            }else if(planar!=SceneShaders::PlanarPass::None){
                vertexSource.insert(vertexSource.find('\n')+1,"#define GENGINE_PLANAR_CAPTURE 1\n");
                fragmentSource.insert(fragmentSource.find('\n')+1,"#define GENGINE_PLANAR_CAPTURE 1\n");
            }else if(typed && kind==SceneMaterialKind::Lit && !meshLighting){
                vertexSource.insert(vertexSource.find('\n')+1,"#define GENGINE_PROJECTED_VIEW 1\n");
                fragmentSource.insert(fragmentSource.find('\n')+1,"#define GENGINE_PROJECTED_VIEW 1\n");
            }
            if (kind == SceneMaterialKind::Lit)
                fragmentSource.insert(fragmentSource.find('\n') + 1,
                    "#define GENGINE_PUNCTUAL_INV_RANGES vec2(gePointColor.w, geSpotShadow.w)\n"
                    "#define GENGINE_POINT_FALLOFF vec2(geLightPosition.w, geViewPosition.w)\n"
                    "#define GENGINE_SPOT_FALLOFF vec2(geDirectionalColor.w, geLightDirection.w)\n"
                    "#define GENGINE_ANGULAR_FALLOFF gePlanes.w\n");
            if (typed)
            {
                vertexSource.insert(vertexSource.find('\n') + 1, "#define GENGINE_TYPED_MATERIAL 1\n");
                fragmentSource.insert(fragmentSource.find('\n') + 1, "#define GENGINE_TYPED_MATERIAL 1\n#define GENGINE_POINT_TEXEL_SCALE gePlanes.z\n");
                if (std::any_of(parameters.begin(), parameters.end(), [](const auto& p){ return p.name == "materialChannels"; })) {
                    fragmentSource.insert(fragmentSource.find('\n') + 1, "#define GENGINE_EXTENDED_PBR 1\n");
                    vertexSource.insert(vertexSource.find('\n') + 1, "#define GENGINE_EXTENDED_PBR 1\n");
                }
            }
            auto packedVertex = RenderBackend::PackedStage(vertexSource, kind == SceneMaterialKind::Sky,
                                                           parameters, Asset::ShaderStage::Vertex);
            if (!packedVertex)
                return std::unexpected(packedVertex.error());
            auto packedFragment = RenderBackend::PackedStage(fragmentSource, false, parameters);
            if (!packedFragment)
                return std::unexpected(packedFragment.error());
            if(objectDraws) {
                auto& vs=*packedVertex;auto& fs=*packedFragment;
                const std::string vsInputs=R"BLOCK(#extension GL_ARB_shader_draw_parameters : require
struct StudyObject {
    mat4 model;
    uvec4 range;
    uvec4 surface;
    uvec4 entityId;
    uvec4 meshId;
    uvec4 materialId;
    uvec4 domains;
};
layout(std430,binding=4) readonly buffer StudyObjects { StudyObject geObjects[]; };

uniform bool geSceneDraw;
flat out uvec2 geSceneSurfaceData;
)BLOCK";
                vs.insert(vs.find('\n')+1,vsInputs);
                RenderBackend::ReplaceAll(vs,"uniform uint geMaterialOffset;","uniform uint geMaterialOffset;\n#define geMaterialOffset (geSceneDraw?geObjects[uint(gl_BaseInstanceARB)>>6u].surface.x:geMaterialOffset)\n");
                RenderBackend::ReplaceAll(vs,"return geInstanced ? geInstances[geInstanceBase+uint(gl_InstanceID)].model : u_model;",
                    "return geSceneDraw ? geObjects[uint(gl_BaseInstanceARB)>>6u].model : (geInstanced ? geInstances[geInstanceBase+uint(gl_InstanceID)].model : u_model);");
                RenderBackend::ReplaceAll(vs,"    geSurfaceVertex();",R"GLSL(    geSurfaceVertex();
    if(geSceneDraw) {
        uvec4 surface=geObjects[uint(gl_BaseInstanceARB)>>6u].surface;
        geSurfaceLayers=surface.y;geSceneSurfaceData=surface.xz;return;
    }
    geSceneSurfaceData=uvec2(0u);)GLSL");
                fs.insert(fs.find('\n')+1,"uniform bool geSceneDraw;\nflat in uvec2 geSceneSurfaceData;\n");
                RenderBackend::ReplaceAll(fs,"uniform uint geMaterialOffset;","uniform uint geMaterialOffset;\n#define geMaterialOffset (geSceneDraw?geSceneSurfaceData.x:geMaterialOffset)\n");
                RenderBackend::ReplaceAll(fs,"uniform bool geReceiveShadows;","uniform bool geReceiveShadows;\n#define geReceiveShadows (geSceneDraw?((geSceneSurfaceData.y&1u)!=0u):geReceiveShadows)\n");
                // An indirect draw supplies the same primitive base as its
                // ordinary uniform path. Addressing remains draw-relative.
                RenderBackend::ReplaceAll(fs,"uniform uint geLightmapFirst, geLightmapCharts;",
                    "uniform uint geLightmapFirst, geLightmapCharts;\n#define geLightmapFirst (geSceneDraw?(geSceneSurfaceData.y>>1u):geLightmapFirst)\n");
                RenderBackend::ReplaceAll(fs,"uniform uint geMaskFirst;",
                    "uniform uint geMaskFirst;\n#define geMaskFirst (geSceneDraw?(geSceneSurfaceData.y>>1u):geMaskFirst)\n");
            }
            const Asset::ShaderSource stages[]{
                {Asset::ShaderStage::Vertex, *packedVertex,
                 vertexFile},
                {Asset::ShaderStage::Fragment, *packedFragment, fragment}};
            // Keep the existing lightweight profile for point-source views.
            // The sparse finite-sun variant retains the complete disk search,
            // receiver-plane bias, cascade blend and MSAA sample positions.
            const Asset::ShaderVariant variants[]{
                {{0}, {}}, {{1}, {{"PROFILE_SHADOW_RECEIVER", 1}, {"PROFILE_NO_FINITE_SUN", 1}}},
                {{2}, {{"PROFILE_SHADOW_RECEIVER", 1}}}};
            const auto count = !pairedReceiver ? 0u : diskProfile ? 3u : 2u;
            auto shader = Asset::ShaderDescription::Create({stages, {}, std::span(variants).first(count)});
            if (!shader)
                return std::unexpected(SceneResourceError{"program creation", shader.error()});
            return std::move(*shader);
        }

        std::expected<Asset::ShaderDescription, SceneResourceError>
        DescribeSceneProgram(const SceneShaderRecipe& recipe, const SceneShaders::Sources* inputs = PublishedShaders())
        {
            const auto& [kind,parameters,authoredKind,localProbe,receiver,objectDraws,radiance,replayMask,planar] = recipe;
            const bool typed = authoredKind.has_value();
            const char* fragment = recipe.Fragment();
            SceneShaders::Sources disk;
            if (!inputs)
            {
                auto path = RuntimeAssets::TryFile("Shaders");
                if (!path) return std::unexpected(SceneResourceError{"shader path", path.error()});
                disk.directory = PathFromUtf8(*path);
                disk.Load(fragment);
                disk.Load(recipe.Vertex());
                inputs = &disk;
            }
            const auto& stage = inputs->stages.at(fragment);
            if (!stage.error.empty())
                return std::unexpected(SceneResourceError{"shader read", Asset::ShaderError{
                    Asset::ShaderErrorCode::FileRead, Asset::FRAGMENT, fragment, stage.error}});
            auto source = stage.text;
            // Standard materials write opaque alpha and never discard. Let depth
            // reject occluded samples before evaluating their textures and lights.
            if (authoredKind == MaterialKind::Standard)
                source.insert(source.find('\n') + 1,
                    "#define GENGINE_SHARED_OPAQUE_MATERIAL 1\nlayout(early_fragment_tests) in;\n");
            else if (replayMask)
            {
                if(!localProbe && planar==SceneShaders::PlanarPass::None)
                    source.insert(source.find('\n')+1,"#define GENGINE_PROJECTED_INDICES 1\n");
                // Depth, stencil and alpha were resolved in order. Keep the same
                // pixel-frequency material, derivatives and full lighting program.
                // EQUAL alone cannot distinguish coplanar samples or alpha holes.
                source.insert(source.find('\n')+1,"#define main frameLightingMain\n");
                source += R"(
#undef main
layout(early_fragment_tests) in;
layout(binding=0, r32ui) readonly uniform uimage2DMS geSampleOwners;
uniform uint geMaskFirst;
#ifdef GENGINE_PROJECTED_INDICES
layout(std430,binding=5) readonly buffer ReplayAddresses { uint geReplayOwners[]; };
uniform bool geReplayIndexed;
#endif
void main() {
#ifdef GE_LOCAL_RETURN
    geReadCoverage();
#else
    float coverage=geBaseSample().a * frameOpacity * frameBaseAlpha;
    if (frameAlphaMode==1 && coverage < frameAlphaCutoff) discard;
    frameLightingMain();
#endif
    uint owner=geMaskFirst+uint(gl_PrimitiveID);
#ifdef GENGINE_PROJECTED_INDICES
    if(geReplayIndexed)owner=geReplayOwners[owner-0x40000000u];
#endif
    int mask=0;
    for(int s=0;s<4;++s)
        if(imageLoad(geSampleOwners,ivec2(gl_FragCoord.xy),s).r==owner)mask|=1<<s;
#ifdef GE_LOCAL_RETURN
    // Every covered MSAA sample must still belong to this primitive.
    // Keep the quad intact for derivatives, then skip light evaluation
    // on lanes with no surviving sample.
    geCovered=geCovered && (mask & gl_SampleMaskIn[0])!=0;
    frameLightingMain();
    if(!geCovered)discard;
#endif
    gl_SampleMask[0]=mask;
    FragColor.a=1.;
#ifdef GENGINE_PROJECTED_VIEW
    if(geMirrorPass<0.)FragColor.a=geMirrorCoverage;
#endif
}
)";
            }
            else if (kind == SceneMaterialKind::Lit)
                ApplyLitCoverage(source);
            if(localProbe)
                source.insert(source.find('\n')+1,"#define GENGINE_LOCAL_PROBE 1\n");
            if(UsesCorrelatedDirect(receiver))
                source.insert(source.find('\n')+1,"#define GENGINE_CORRELATED_DIRECT 1\n");
            if(UsesReflectionDepth(receiver)){
                source.insert(source.find('\n')+1,"#define GENGINE_REFLECTION_VISIBILITY 1\n");
                if(radiance && ReflectionFor(receiver)==ReflectionReceiver::Radiance)
                    source.insert(source.find('\n')+1,"#define GENGINE_REFLECTION_RADIANCE 1\n");
                else if(radiance && authoredKind==MaterialKind::Standard)
                    source.insert(source.find('\n')+1,"#define GENGINE_SCENE_RETURN 1\n");
            }
            const unsigned blocks=recipe.SurfaceBlocks();
            if(blocks==16)
                source.insert(source.find('\n')+1,"#define GENGINE_SPATIAL_BOUNDS 1\n");
            if(blocks==11)
                source.insert(source.find('\n')+1,"#define GENGINE_SURFACE_SOLID 1\n");
            if(blocks==8)
                source.insert(source.find('\n')+1,"#define GENGINE_SURFACE_MASK 1\n");
            else if(LayoutOf(receiver)==LightmapLayout::PagedAnalytic)
                source.insert(source.find('\n')+1,"#define GENGINE_ANALYTIC_INDIRECT 1\n#define GENGINE_PAGED_ANALYTIC 1\n");
            else if(LayoutOf(receiver)==LightmapLayout::AnalyticIndirect)
                source.insert(source.find('\n')+1,"#define GENGINE_ANALYTIC_INDIRECT 1\n");
            else if(UsesDirectionalLightmap(receiver))
                source.insert(source.find('\n')+1,"#define GENGINE_DIRECTIONAL_LIGHTMAP 1\n");
            const bool meshLighting=LayoutOf(receiver)==LightmapLayout::EmissiveSurface ||
                                    LayoutOf(receiver)==LightmapLayout::EmissiveSurfaceReflections;
            if(LayoutOf(receiver)==LightmapLayout::MixedSurface){
                source.insert(source.find('\n')+1,"#define GENGINE_MIXED_SURFACE 1\n");
            }else if(meshLighting){
                source.insert(source.find('\n')+1,"#define GENGINE_MESH_LIGHTS 1\n#define GENGINE_SPATIAL_LIGHTMAP 1\n#define GENGINE_SPATIAL_BOUNDS 1\n");
                if(blocks&4)source.insert(source.find('\n')+1,"#define GENGINE_MESH_REFLECTIONS 1\n");
            }else{
                if(blocks&1)source.insert(source.find('\n')+1,"#define GENGINE_SURFACE_LIGHTING 1\n");
                if(blocks&4)source.insert(source.find('\n')+1,"#define GENGINE_SURFACE_REGIONS 1\n");
            }
            if(UsesSparseLightmap(receiver))
                source.insert(source.find('\n')+1,"#define GENGINE_SPARSE_LIGHTMAP 1\n");
            if(UsesLightmapCells(receiver))
                source.insert(source.find('\n')+1,"#define GENGINE_LIGHTMAP_CELLS 1\n");
            if(LayoutOf(receiver)==LightmapLayout::Spatial || LayoutOf(receiver)==LightmapLayout::SurfaceSpatial ||
               LayoutOf(receiver)==LightmapLayout::SurfaceRegions ||
               LayoutOf(receiver)==LightmapLayout::SurfaceOpponent ||
               LayoutOf(receiver)==LightmapLayout::SurfaceOpponentPanels)
                source.insert(source.find('\n')+1,"#define GENGINE_SPATIAL_LIGHTMAP 1\n");
            if(LayoutOf(receiver)==LightmapLayout::SurfaceOpponent ||
               LayoutOf(receiver)==LightmapLayout::SurfaceOpponentPanels)
                source.insert(source.find('\n')+1,"#define GENGINE_SURFACE_OPPONENT 1\n");
            if(DiffuseReceiver(receiver)!=IndirectReceiver::LocalProbe)
                source.insert(source.find('\n')+1,"#define GENGINE_IRRADIANCE_FIELD 1\n");
            if(DiffuseReceiver(receiver)==IndirectReceiver::ClassifiedCells)
                source.insert(source.find('\n')+1,"#define GENGINE_CELL_IRRADIANCE 1\n");
            const auto& vertex = inputs->stages.at(recipe.Vertex());
            if (!vertex.error.empty())
                return std::unexpected(SceneResourceError{"vertex shader read", Asset::ShaderError{
                    Asset::ShaderErrorCode::FileRead, Asset::VERTEX, recipe.Vertex(), vertex.error}});
            return DescribePackedProgram(vertex.text.c_str(), recipe.Vertex(), source, fragment, kind, parameters, typed,
                                         authoredKind == MaterialKind::Standard || blocks==8, objectDraws,
                                         LayoutOf(receiver)==LightmapLayout::SurfaceSparse ||
                                             (authoredKind==MaterialKind::Standard && SceneShaderRecipe::IndexedSurfaceProfile(receiver)),
                                         planar,meshLighting);
        }

        PipelineDesc DescribePipeline(const SceneMaterialDesc& desc,
                                      Asset::ShaderProgramHandle program)
        {
            PipelineDesc pipeline;
            pipeline.program = program;
            pipeline.programRevision = 1;
            pipeline.cull = desc.doubleSided ? CullMode::None : CullMode::Back;
            pipeline.alpha = desc.alpha;
            pipeline.alphaCutoff = desc.alphaCutoff;
            pipeline.transparentBlend = desc.transparentBlend;
            if (desc.kind == SceneMaterialKind::Sky)
                pipeline.depthCompare = DepthCompare::LessEqual;
            return pipeline;
        }
    }

    // Validate on the context that created the program. A ready material
    // carries this immutable CPU reflection into the render context. The
    // synchronous API uses the same checks outside a resumable Editor load.
    static SceneShaders::PackedInterface InspectPacked(const Asset::Shader& shader, bool custom = false,
                                                       std::span<const std::string> textures = {}, unsigned surfaceBlocks=0,bool profile=false,bool mixed=false,
                                                       bool projectedIndices=false)
    {
        using namespace Asset;
        const auto failure = [](ShaderErrorCode code, std::string source, std::string log) {
            return std::unexpected(ShaderError{code, {}, std::move(source), std::move(log)});
        };
        unsigned seen=0;
        auto reflected = shader.Reflect();
        if (!reflected) return std::unexpected(reflected.error());
        for (const auto& item : *reflected)
        {
            if (item.kind == ShaderResourceKind::UniformBlock &&
                (item.name != "GEngineFrame" || item.blockBytes > sizeof(RenderBackend::PackedFrame)))
                return failure(ShaderErrorCode::BindingType, item.name, "Packed frame block does not match the renderer ABI");
            if (item.kind == ShaderResourceKind::StorageBlock)
            {
                if (item.name == "GEngineViewLights" || item.name == "GEngineLightAssignment" ||
                    (!custom && (item.name == "GEngineIrradianceField" || item.name == "GEngineLightmapUV")))
                {
                    const auto program = ShaderBackendAccess::Program(shader);
                    const auto index = glGetProgramResourceIndex(program, GL_SHADER_STORAGE_BLOCK, item.name.c_str());
                    constexpr GLenum property = GL_BUFFER_BINDING;
                    GLint binding = -1;
                    glGetProgramResourceiv(program, GL_SHADER_STORAGE_BLOCK, index, 1, &property, 1, nullptr, &binding);
                    const unsigned expected = item.name == "GEngineViewLights" ? RenderBackend::LightRecordBinding :
                        item.name == "GEngineLightAssignment" ? RenderBackend::LightTileBinding :
                        item.name == "GEngineLightmapUV" ? DirectionalLightmap::StorageBinding : IrradianceField::StorageBinding;
                    if (binding != static_cast<GLint>(expected))
                        return failure(ShaderErrorCode::BindingType, item.name, "Packed storage binding differs from renderer");
                }
                else if(!custom && ((projectedIndices && item.name=="ReplayAddresses") ||
                        (surfaceBlocks && (item.name=="SurfaceGeometry" || item.name=="SurfaceLight" ||
                        item.name=="SurfaceRegions" || item.name=="SurfaceMasks" || item.name=="SurfaceBounds" ||
                        (mixed && item.name=="MixedGloss"))))) {
                    const unsigned bit=item.name=="SurfaceGeometry"?1u:item.name=="SurfaceLight"?2u:
                                       item.name=="SurfaceRegions"?4u:item.name=="SurfaceMasks"?8u:item.name=="MixedGloss"?32u:
                                       item.name=="ReplayAddresses"?64u:16u;
                    const GLint expected=bit==64 ? 5 : bit==32 ? 8 : bit==16 ? RenderBackend::SunBoundsBinding : bit==1 ? HighFidelityLighting::Geometry :
                                         bit==2 ? HighFidelityLighting::Coefficients : HighFidelityLighting::Detail;
                    const auto program=ShaderBackendAccess::Program(shader);
                    const auto index=glGetProgramResourceIndex(program,GL_SHADER_STORAGE_BLOCK,item.name.c_str());
                    constexpr GLenum properties[]={GL_BUFFER_BINDING,GL_NUM_ACTIVE_VARIABLES};
                    GLint layout[2]={-1,-1};
                    glGetProgramResourceiv(program,GL_SHADER_STORAGE_BLOCK,index,2,properties,2,nullptr,layout);
                    if(layout[0]!=expected || layout[1]!=1 || (seen&bit))
                        return failure(ShaderErrorCode::BindingType,item.name,"Invalid High Fidelity storage block");
                    constexpr GLenum query=GL_ACTIVE_VARIABLES;
                    GLint member=-1;
                    glGetProgramResourceiv(program,GL_SHADER_STORAGE_BLOCK,index,1,&query,1,nullptr,&member);
                    if(member<0)return failure(ShaderErrorCode::Validation,item.name,"Missing High Fidelity array");
                    constexpr GLenum fields[]={GL_TYPE,GL_ARRAY_STRIDE,GL_OFFSET,GL_BLOCK_INDEX};
                    GLint shape[4]={};
                    glGetProgramResourceiv(program,GL_BUFFER_VARIABLE,member,4,fields,4,nullptr,shape);
                    if(shape[0]!=GL_UNSIGNED_INT || shape[1]!=4 || shape[2]!=0 || shape[3]!=GLint(index))
                        return failure(ShaderErrorCode::BindingType,item.name,"Expected one packed uint array");
                    seen|=bit;
                }
                else if(item.name=="StudyObjects" && !custom) {
                    const auto program=ShaderBackendAccess::Program(shader);
                    auto idx=glGetProgramResourceIndex(program,GL_SHADER_STORAGE_BLOCK,item.name.c_str());
                    constexpr GLenum key=GL_BUFFER_BINDING;GLint binding=-1;
                    glGetProgramResourceiv(program,GL_SHADER_STORAGE_BLOCK,idx,1,&key,1,nullptr,&binding);
                    if(binding!=4)return failure(ShaderErrorCode::BindingType,item.name,"Scene object binding differs from renderer ABI");
                }
                else if (item.name != "GEngineMaterials" && item.name != "GEngineInstances")
                    return failure(ShaderErrorCode::Validation, item.name, "Unsupported packed storage block");
            }
            if (item.kind == ShaderResourceKind::BlockMember)
            {
                if (item.block == "GEngineViewLights" || item.block == "GEngineLightAssignment" || item.block == "GEngineIrradianceField")
                {
                    using Record = RenderBackend::PackedLight;
                    struct Field { std::string_view name; ShaderValueType type; unsigned offset, stride; };
                    constexpr Field records[]{
                        {"geLightRecords[0].positionRange", ShaderValueType::Float4, offsetof(Record,positionRange), sizeof(Record)},
                        {"geLightRecords[0].directionOuterCos", ShaderValueType::Float4, offsetof(Record,directionOuterCos), sizeof(Record)},
                        {"geLightRecords[0].radianceInnerCos", ShaderValueType::Float4, offsetof(Record,radianceInnerCos), sizeof(Record)},
                        {"geLightRecords[0].meta", ShaderValueType::UInt4, offsetof(Record,meta), sizeof(Record)}};
                    constexpr Field assignment[]{
                        {"geLightViewport", ShaderValueType::UInt4, 0, 0}, {"geLightCounts", ShaderValueType::UInt4, 16, 0},
                        {"geTileMasks", ShaderValueType::UnsignedInteger, 32, 4}};
                    constexpr Field irradiance[]{
                        {"geFieldGrid", ShaderValueType::UInt4, 0, 0}, {"geFieldWorld", ShaderValueType::Float4, 16, 0},
                        {"geFieldLimits", ShaderValueType::Float4, 32, 0}, {"geFieldWords", ShaderValueType::UnsignedInteger, 48, 4}};
                    auto members = item.block == "GEngineViewLights" ? std::span<const Field>(records) :
                        item.block == "GEngineLightAssignment" ? std::span<const Field>(assignment) : std::span<const Field>(irradiance);
                    std::string_view name = item.name;
                    if (name.ends_with("[0]")) name.remove_suffix(3);
                    const auto field = std::ranges::find_if(members,[&](const Field& f){return name.ends_with(f.name);});
                    if (field == members.end() || field->type != item.type || field->offset != item.byteOffset || field->stride != item.arrayStride)
                        return failure(ShaderErrorCode::BindingType, item.name, "Packed storage member differs from renderer ABI");
                }
                if(item.block=="GEngineLightmapUV" && (item.type!=ShaderValueType::UnsignedInteger ||
                   item.byteOffset!=0 || item.arrayStride!=4))
                    return failure(ShaderErrorCode::BindingType,item.name,"Directional lightmap UV2 storage mismatch");
                if(item.block=="StudyObjects" && (item.arrayStride!=160 ||
                    (item.name.ends_with(".model") && (item.type!=ShaderValueType::Matrix4 || item.matrixStride!=16 || item.byteOffset!=0)) ||
                    (item.name.ends_with(".surface") && (item.type!=ShaderValueType::UInt4 || item.byteOffset!=80))))
                    return failure(ShaderErrorCode::BindingType,item.name,"Scene object layout differs from renderer ABI");
                if (item.block == "GEngineMaterials" && (item.type != ShaderValueType::UInt4 || item.byteOffset != 0 || item.arrayStride != 16))
                    return failure(ShaderErrorCode::BindingType, item.name, "Packed material word layout differs from shared material storage");
                if (item.block == "GEngineInstances" && item.arrayStride != sizeof(RenderBackend::PackedInstance))
                    return failure(ShaderErrorCode::BindingType, item.name, "Packed instance stride differs from renderer storage");
                const std::pair<std::string_view, std::size_t> matrices[]{
                    {"geView", offsetof(RenderBackend::PackedFrame, view)},
                    {"geProjection", offsetof(RenderBackend::PackedFrame, projection)},
                    {"geSkyView", offsetof(RenderBackend::PackedFrame, skyView)}};
                for (const auto& [name, offset] : matrices)
                    if (item.block == "GEngineFrame" && (item.name == name || item.name.ends_with(std::string(".") + std::string(name))) &&
                        (item.type != ShaderValueType::Matrix4 || item.byteOffset != offset || item.matrixStride != 16))
                        return failure(ShaderErrorCode::BindingType, item.name, "Packed frame matrix layout differs from renderer storage");
            }
            if (custom && item.kind == ShaderResourceKind::Uniform)
            {
                const auto texture = std::ranges::find(textures, item.name);
                const bool control = item.name == "u_model" || item.name == "geInstanced" || item.name == "geInstanceBase" || item.name == "geMaterialOffset";
                if (!control && texture == textures.end())
                    return failure(ShaderErrorCode::Validation, item.name, "Material uniform was not converted to packed storage; use separate scalar/vector/matrix declarations");
                if (texture != textures.end() && (item.type != ShaderValueType::Sampler2D || item.elements != 1))
                    return failure(ShaderErrorCode::BindingType, item.name, "Packed texture semantic differs from schema");
            }
        }
        if (projectedIndices) {
            if (!(seen & 64u)) return failure(ShaderErrorCode::Validation,"ReplayAddresses","Missing projected mask indices");
            seen &= ~64u;
        }
        // A profiled sparse panel program cannot receive supplemental
        // opaque addresses, which are routed to the complete program.
        if(profile && surfaceBlocks==11u)surfaceBlocks=3u;
        // In the no-finite-sun variant the driver may omit the unused
        // bounds block. If active, it must still match the declared ABI.
        // Mixed retains all three immutable surface stores and ordinary live
        // shadows. The writable query scratch has a separate binding and ABI.
        if(mixed ? seen!=(7u|32u) : (seen!=(surfaceBlocks ? (surfaceBlocks|16u) : 0u) && !(profile && seen==surfaceBlocks)))
            return failure(ShaderErrorCode::Validation,"surface lighting","High Fidelity program has incompatible inputs");
        return reflected;
    }

#include "SceneShaderReload.inl"
#include "CustomShaderProgram.inl"

    std::string DescribeSceneResourceError(const SceneResourceError& error)
    {
        return error.operation + ": " +
               std::visit(
                   [](const auto& cause) -> std::string
                   {
                       using T = std::decay_t<decltype(cause)>;
                       if constexpr (std::is_enum_v<T>)
                           return std::format("domain={} code={}",
                                              std::same_as<T, SceneResourceCode> ? "scene-resource"
                                              : std::same_as<T, SceneAssignmentError>
                                                  ? "scene-assignment"
                                              : std::same_as<T, GeometryAuthoringCode>
                                                  ? "geometry-authoring"
                                                  : "registry",
                                              static_cast<int>(cause));
                       else if constexpr (std::same_as<T, Asset::ShaderError>)
                           return std::format("shader code={} stage={} source={} log={}",
                                              static_cast<int>(cause.code),
                                              cause.shaderType ? static_cast<int>(*cause.shaderType)
                                                               : 0,
                                              cause.source, cause.log);
                       else if constexpr (std::same_as<T, Asset::TextureError>)
                           return std::format(
                               "texture code={} source={} message={} system={} registry={}",
                               static_cast<int>(cause.code), cause.source, cause.message,
                               cause.system.message(), static_cast<int>(cause.registry));
                       else if constexpr (std::same_as<T, MeshError>)
                           return std::format("mesh code={} element={}",
                                              static_cast<int>(cause.code), cause.element);
                       else if constexpr (std::same_as<T, GeometryTemplates::Error>)
                           return std::format(
                               "geometry code={} element={} mesh-code={} mesh-element={}",
                               static_cast<int>(cause.code), cause.element,
                               cause.mesh ? static_cast<int>(cause.mesh->code) : -1,
                               cause.mesh ? cause.mesh->element : 0);
                       else if constexpr (std::same_as<T, GpuMeshError>)
                           return std::format("gpu-mesh code={} element={} registry={} message={}",
                                              static_cast<int>(cause.code), cause.element,
                                              static_cast<int>(cause.registry), cause.message);
                       else if constexpr (std::same_as<T, Asset::SamplerError>)
                           return std::format("sampler code={} registry={} message={}",
                                              static_cast<int>(cause.code),
                                              static_cast<int>(cause.registry), cause.message);
                       else if constexpr (std::same_as<T, PlatformError>)
                           return std::format("platform code={} operation={} message={}",
                                              static_cast<int>(cause.code), cause.operation,
                                              cause.message);
                       else
                           return std::format(
                               "material domain={} code={} binding={} message={}",
                               std::same_as<T, MaterialDeclarationError> ? "declaration"
                                                                         : "instance",
                               static_cast<int>(cause.code), cause.binding, cause.message);
                   },
                   error.cause);
    }

    SceneRenderResources::SceneRenderResources(Asset::AssetPublication& publication,
                                               Manager::ShapeManager& shapes,
                                               Asset::TextureRegistry& images,
                                               GeometryAuthoringLimits limits,
                                               Asset::AssetRegistryLimits meshLimits,
                                               MaterialRegistryLimits materialLimits)
        : m_GeometryLimits(limits), m_Publication(publication), m_Shapes(shapes), m_ProjectImageRegistry(images),
          m_Programs(publication, materialLimits.programs), m_Pipelines(publication),
          m_Templates(publication), m_Materials(publication, materialLimits.materials),
          m_Meshes(publication, meshLimits)
    {
    }

    std::expected<std::unique_ptr<SceneRenderResources>, SceneResourceError>
    SceneRenderResources::Create(EngineContext& root, GeometryAuthoringLimits limits,
                                 Asset::AssetRegistryLimits meshLimits, MaterialRegistryLimits materialLimits, bool preferCompact)
    {
        if (limits.independentSources > 64 || limits.independentPayloadBytes > 64 * 1024 * 1024)
            return std::unexpected(SceneResourceError{"geometry limits", GeometryAuthoringCode::SourceCapacity});
        auto services = root.SceneServices();
        if (!services)
            return std::unexpected(SceneResourceError{"scene services", services.error()});
        std::unique_ptr<SceneRenderResources> result(
            new (std::nothrow) SceneRenderResources(services->publication, services->shapes, root.ProjectImageRegistry(),
                                                     limits, meshLimits, materialLimits));
        if (!result)
            return std::unexpected(
                SceneResourceError{"scene resource owner", SceneResourceCode::Allocation});
        result->m_PreferCompact = preferCompact;
        auto bindings = Manager::AssetsManager::FrameBindings(result->m_Programs);
        if (!bindings)
            return std::unexpected(SceneResourceError{"frame bindings", bindings.error()});
        result->m_Bindings.emplace(*bindings);
        return result;
    }

    bool SceneRenderResources::PrepareRetirement() try
    {
        if (!m_Publication.CanPublish() || m_Reload) return false;
        // An image lease may have outlived an earlier document. Only Collect
        // decides whether its last reader and all recorded fences are done.
        {
            auto publication = m_Publication.BeginPublication();
            m_ProjectImageRegistry.Collect(publication);
        }
        auto frame = m_Publication.BeginFrame();
        const auto independent = [](const auto&) { return 0L; };
        if (!m_Meshes.ReadersComplete(frame, independent) || !m_Programs.ReadersComplete(frame, independent))
            return false;

        // An instance owns one exact template, which in turn owns one exact
        // pipeline. Count current AND retired nodes by object, not by handle:
        // a reload may retain more than one version of the same logical asset.
        std::map<const MaterialTemplate*, long> declarations;
        std::map<const PipelineState*, long> pipelines;
        return m_Materials.ReadersComplete(frame, [&](const MaterialInstance& instance) {
            ++declarations[instance.Declaration().Get()];
            return 0L;
        }) && m_Templates.ReadersComplete(frame, [&](const MaterialTemplate& declaration) {
            ++pipelines[&declaration.State()];
            return declarations[&declaration];
        }) && m_Pipelines.ReadersComplete(frame, [&](const PipelineState& pipeline) {
            return pipelines[&pipeline];
        });
    }
    catch (const std::bad_alloc&) { return false; }

    SceneRenderResources::~SceneRenderResources()
    {
        (void)m_Publication.CanPublish(); // Existing owner-thread lifetime requirement.
        m_Reload.reset();
        CollectReloadVersions();
        for (const auto& source : m_Sources)
            Asset::AssetDetail::RequireInvariant(source.owners == 0);
        if (m_GeometryDomain)
        {
            auto** link = &s_GeometryObservers[m_GeometryDomain % s_GeometryObservers.size()];
            while (*link && *link != this) link = &(*link)->m_NextGeometryObserver;
            Asset::AssetDetail::RequireInvariant(*link == this);
            *link = m_NextGeometryObserver;
        }
        // No per-Entity reclamation: successful CPU source remains until teardown.
        if (!m_ProjectImages.empty()) {
            auto access = m_Publication.BeginPublication();
            for (const auto& image : m_ProjectImages)
                if (image.use_count()==1) Asset::AssetDetail::RequireInvariant(bool(m_ProjectImageRegistry.Destroy(access, *image)));
            m_ProjectImageRegistry.Collect(access);
        }
    }

    std::expected<Asset::TextureHandle, SceneResourceError> SceneRenderResources::PublishProjectImage(
        const Asset::TextureDesc& desc, std::span<const std::byte> pixels)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"project image upload", SceneResourceCode::PublicationBusy});
        auto gpu = Asset::TextureResource::Create(desc, {pixels, 0});
        if (!gpu) return std::unexpected(SceneResourceError{"project image upload", gpu.error()});
        return PublishProjectImage(std::move(*gpu));
    }
    std::expected<Asset::TextureHandle, SceneResourceError> SceneRenderResources::PublishProjectImage(Asset::TextureResource&& gpu)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"project image publication",SceneResourceCode::PublicationBusy});
        if(!gpu)return std::unexpected(SceneResourceError{"project image publication",Asset::TextureError{Asset::TextureErrorCode::InvalidDescription,{},"Missing completed image."}});
        try { m_ProjectImages.push_back(std::make_shared<Asset::TextureHandle>()); }
        catch (const std::bad_alloc&) {
            return std::unexpected(SceneResourceError{"project image ownership", SceneResourceCode::Allocation});
        }
        auto access = m_Publication.BeginPublication();
        auto handle = m_ProjectImageRegistry.Create(access, std::move(gpu));
        if (!handle) {
            m_ProjectImages.pop_back();
            return std::unexpected(SceneResourceError{"project image publication", handle.error()});
        }
        *m_ProjectImages.back() = *handle;
        return *handle;
    }

    std::expected<Asset::TextureView,SceneResourceError> SceneRenderResources::ProjectImageView(Asset::TextureHandle handle)
    {
        auto read=m_Publication.BeginFrame();
        auto image=m_ProjectImageRegistry.Acquire(read,handle);
        if(!image)return std::unexpected(SceneResourceError{"inspect project image",image.error()});
        return Asset::TextureView(std::move(*image));
    }
    bool SceneRenderResources::CanSuspendImage(Asset::TextureHandle handle, std::uint64_t revision) const
    {
        const auto token = std::ranges::find_if(m_ProjectImages, [&](const auto& image) { return *image == handle; });
        return token != m_ProjectImages.end() && token->use_count() == 1 &&
               m_ProjectImageRegistry.CanUpdate(handle, revision, 2);
    }

    std::expected<bool,SceneResourceError> SceneRenderResources::ExchangePrivateImage(Asset::TextureHandle handle,
        std::uint64_t revision,Asset::TextureResource& replacement)
    {
        if(!m_Publication.CanPublish())return false;
        const auto token=std::ranges::find_if(m_ProjectImages,[&](const auto& entry){return *entry==handle;});
        if(token==m_ProjectImages.end() || token->use_count()!=1)return false;
        {
            auto frame=m_Publication.BeginFrame();
            auto current=m_ProjectImageRegistry.Acquire(frame,handle);
            if(!current || current->Revision()!=revision)return false;
        }
        auto publication=m_Publication.BeginPublication();
        auto changed=m_ProjectImageRegistry.Update<Asset::RegistryError>(publication,handle,
            [&](Asset::TextureResource& current)->std::expected<void,Asset::RegistryError>{
                std::swap(current,replacement);
                return {};
            });
        if(!changed && changed.error()==Asset::RegistryError::Busy)return false;
        if(!changed)return std::unexpected(SceneResourceError{"scene switch image exchange",changed.error()});
        return true;
    }
    std::expected<void, SceneResourceError> SceneRenderResources::RetainProjectImage(const SceneRenderResources& source,Asset::TextureHandle handle)
    {
        if(!m_Publication.CanPublish() || &m_ProjectImageRegistry!=&source.m_ProjectImageRegistry || &m_Publication!=&source.m_Publication)
            return std::unexpected(SceneResourceError{"share project image",SceneResourceCode::PublicationBusy});
        const auto matches=[handle](const auto& image){return *image==handle;};
        const auto found=std::ranges::find_if(source.m_ProjectImages,matches);
        if(found==source.m_ProjectImages.end())return std::unexpected(SceneResourceError{"share project image",Asset::RegistryError::InvalidHandle});
        {
            auto frame = m_Publication.BeginFrame();
            auto current = m_ProjectImageRegistry.Acquire(frame, handle);
            if (!current || !current->Get() || !*current->Get())
                return std::unexpected(SceneResourceError{"share suspended project image", Asset::RegistryError::Busy});
        }
        if(!std::ranges::any_of(m_ProjectImages,matches)){
            try {m_ProjectImages.push_back(*found);}
            catch(const std::bad_alloc&){return std::unexpected(SceneResourceError{"share project image",SceneResourceCode::Allocation});}
        }
        return {};
    }

    std::expected<void, SceneResourceError> SceneRenderResources::PrepareProjectImageBorder(Asset::TextureHandle handle)
    {
        if(!m_Publication.CanPublish())return std::unexpected(SceneResourceError{"material border",SceneResourceCode::PublicationBusy});
        std::expected<Asset::TextureResource,Asset::TextureError> expanded;
        {
            auto read=m_Publication.BeginFrame();
            auto lease=m_ProjectImageRegistry.Acquire(read,handle);
            if(!lease)return std::unexpected(SceneResourceError{"material border",lease.error()});
            const auto layout=Asset::AssetDetail::TextureBackend::DescribeStoredImage(**lease);
            if((*lease)->Description().format!=Asset::TextureFormat::PackedMaterialBG8 && !(layout && layout->opaque))return {};
            // A changed sampler must not replace storage still shared with a
            // different document. Opening plans group all such aliases first.
            const auto shared = std::ranges::find_if(m_ProjectImages, [&](const auto& token) { return *token == handle; });
            if (shared != m_ProjectImages.end() && shared->use_count() != 1)
                return std::unexpected(SceneResourceError{"expand shared material border", Asset::RegistryError::Busy});
            expanded=(*lease)->ExpandPackedMaterial();
        }
        if(!expanded)return std::unexpected(SceneResourceError{"material border",expanded.error()});
        auto write=m_Publication.BeginPublication();
        auto result=m_ProjectImageRegistry.Replace(write,handle,std::move(*expanded));
        if(!result)return std::unexpected(SceneResourceError{"material border",result.error()});
        m_ProjectImageRegistry.Collect(write);
        return {};
    }

    std::expected<void, SceneResourceError> SceneRenderResources::RetireProjectImage(Asset::TextureHandle handle)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"retire project image", SceneResourceCode::PublicationBusy});
        const auto it = std::ranges::find_if(m_ProjectImages,[handle](const auto& image){return *image==handle;});
        if (it == m_ProjectImages.end())
            return std::unexpected(SceneResourceError{"project image ownership", Asset::RegistryError::InvalidHandle});
        auto access = m_Publication.BeginPublication();
        if(it->use_count()==1){
            auto retired = m_ProjectImageRegistry.Destroy(access, handle);
            if (!retired) return std::unexpected(SceneResourceError{"retire project image", retired.error()});
        }
        *it = m_ProjectImages.back();
        m_ProjectImages.pop_back();
        m_ProjectImageRegistry.Collect(access);
        return {};
    }

    void SceneRenderResources::RegisterGeometryObserver(std::uint64_t domain)
    {
        if (m_GeometryDomain)
        {
            Asset::AssetDetail::RequireInvariant(m_GeometryDomain == domain);
            return;
        }
        auto& bucket = s_GeometryObservers[domain % s_GeometryObservers.size()];
        m_GeometryDomain = domain;
        m_NextGeometryObserver = bucket;
        bucket = this;
    }

    SceneRenderResources* SceneRenderResources::GeometryPublisher(Asset::MeshHandle handle)
    {
        if (!handle) return nullptr;
        for (auto* owner = s_GeometryObservers[handle.registry % s_GeometryObservers.size()];
             owner; owner = owner->m_NextGeometryObserver)
            if (owner->m_GeometryDomain == handle.registry) return owner;
        return nullptr;
    }

    SceneRenderResources::SourceRecord*
    SceneRenderResources::FindSource(Asset::MeshHandle handle, bool ownershipQuery) const
    {
        std::size_t first = 0, last = m_Sources.size();
        while (first < last)
        {
            const auto middle = first + (last - first) / 2;
            if (ownershipQuery) ++m_GeometryWork.ownershipKeyComparisons;
            if (m_Sources[middle].handle < handle) first = middle + 1;
            else last = middle;
        }
        if (first == m_Sources.size()) return nullptr;
        if (ownershipQuery) ++m_GeometryWork.ownershipKeyComparisons;
        return m_Sources[first].handle == handle ? &m_Sources[first] : nullptr;
    }

    bool SceneRenderResources::CanAddGeometryOwner(Asset::MeshHandle handle)
    {
        auto* owner = GeometryPublisher(handle);
        if (!owner) return true; // Unsupported source cannot later qualify as unique.
        (void)owner->m_Publication.CanPublish();
        const auto* record = owner->FindSource(handle);
        return !record || record->owners != UINT64_MAX;
    }

    bool SceneRenderResources::AddGeometryOwner(Asset::MeshHandle handle)
    {
        auto* owner = GeometryPublisher(handle);
        if (!owner) return true;
        (void)owner->m_Publication.CanPublish();
        if (auto* record = owner->FindSource(handle))
        {
            if (record->owners == UINT64_MAX) return false;
            ++record->owners;
            ++owner->m_GeometryWork.ownerAdditions;
        }
        return true;
    }

    void SceneRenderResources::RemoveGeometryOwner(Asset::MeshHandle handle)
    {
        if (auto* owner = GeometryPublisher(handle))
        {
            (void)owner->m_Publication.CanPublish();
            if (auto* record = owner->FindSource(handle))
            {
                Asset::AssetDetail::RequireInvariant(record->owners != 0);
                --record->owners;
                ++owner->m_GeometryWork.ownerRemovals;
            }
        }
    }

    void SceneRenderResources::IncompleteGeometryScene(bool entering)
    {
        if (entering)
        {
            Asset::AssetDetail::RequireInvariant(s_IncompleteGeometryScenes != SIZE_MAX);
            ++s_IncompleteGeometryScenes;
        }
        else
        {
            Asset::AssetDetail::RequireInvariant(s_IncompleteGeometryScenes != 0);
            --s_IncompleteGeometryScenes;
        }
    }

    GeometryAuthoringWork SceneRenderResources::GeometryWork() const
    {
        (void)m_Publication.CanPublish();
        return m_GeometryWork;
    }

    std::expected<GeometrySourceView, SceneResourceError>
    SceneRenderResources::GeometrySource(Asset::MeshHandle handle) const
    {
        auto snapshot = m_Meshes.ReadAuthoringSnapshot(handle);
        if (!snapshot) return std::unexpected(SceneResourceError{"geometry identity", snapshot.error()});
        const auto* record = FindSource(handle);
        if (!record) return std::unexpected(SceneResourceError{"geometry source", GeometryAuthoringCode::SourceUnavailable});
        if (record->revision != snapshot->revision)
            return std::unexpected(SceneResourceError{"geometry source", GeometryAuthoringCode::SourceVersionMismatch});
        return GeometrySourceView{{handle, record->revision, record->source->Bounds()}, record->source.get()};
    }

    std::expected<GeometryOwnership, SceneResourceError>
    SceneRenderResources::GeometryOwners(Asset::MeshHandle handle) const
    {
        auto snapshot = m_Meshes.ReadAuthoringSnapshot(handle);
        if (!snapshot) return std::unexpected(SceneResourceError{"geometry identity", snapshot.error()});
        ++m_GeometryWork.ownershipQueries;
        if (s_IncompleteGeometryScenes)
            return std::unexpected(SceneResourceError{"geometry ownership", GeometryAuthoringCode::OwnershipUnavailable});
        const auto* record = FindSource(handle, true);
        if (!record) return std::unexpected(SceneResourceError{"geometry source", GeometryAuthoringCode::SourceUnavailable});
        if (record->revision != snapshot->revision)
            return std::unexpected(SceneResourceError{"geometry source", GeometryAuthoringCode::SourceVersionMismatch});
        return GeometryOwnership{record->owners, record->kind != SourceKind::Independent};
    }

    std::expected<void, SceneResourceError>
    SceneRenderResources::CheckSourceBudget(const MeshAsset& mesh, SourceKind kind)
    {
        const auto vertices = mesh.Vertices().size(), indices = mesh.Indices().size();
        if (kind == SourceKind::Imported) {
            // Charge retained geometry, ranges and table growth. reserve() can hold
            // up to twice the peak record count. Registries retain their own guards.
            const auto metadata = sizeof(MeshAsset) + 2 * sizeof(SourceRecord) + mesh.Submeshes().size_bytes();
            const auto fits = [&] {
                const auto available = m_ImportedBudget - std::min(m_ImportedBudget, m_ImportedBytes);
                return metadata <= available && vertices <= available - metadata && indices <= available - metadata - vertices;
            };
            if (fits()) return {};
            // Import workspaces and outgoing scene stores can retire after the first mesh.
            // At prospective refusal, resample the same host and driver limits before allocating.
            const auto previous = m_ImportedBudget;
            MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
            if (GlobalMemoryStatusEx(&memory))
                m_ImportedBudget = std::size_t(std::min(memory.ullTotalPhys / 32, memory.ullAvailPhys / 8));
            else if (!m_ImportedBudget && !m_ImportedBytes)
                m_ImportedBudget = m_GeometryLimits.independentPayloadBytes;
            if (GLAD_GL_NVX_gpu_memory_info) {
                GLint kib = 0;
                glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &kib);
                if (kib > 0) m_ImportedBudget = std::min(m_ImportedBudget, std::size_t(kib) * 1024 / 8);
            }
            if (const auto* path = SDL_getenv("GENGINE_REVIEW_LOADING_TRACE")) {
                std::ofstream trace(PathFromUtf8(path),std::ios::app);
                trace<<"imported-budget,"<<previous<<','<<m_ImportedBytes<<','<<metadata+vertices+indices<<','<<m_ImportedBudget<<'\n';
            }
            if (!fits())
                return std::unexpected(SceneResourceError{std::format("project geometry memory budget ({} retained + {} requested, {} limit)",
                    m_ImportedBytes,metadata+vertices+indices,m_ImportedBudget),GeometryAuthoringCode::SourceCapacity});
            return {};
        }
        if (vertices > MaximumPayloadBytes || indices > MaximumPayloadBytes - vertices ||
            mesh.Submeshes().size() > 64 ||
            sizeof(MeshAsset) + mesh.Submeshes().size() * sizeof(SubmeshRange) > 4096)
            return std::unexpected(SceneResourceError{"geometry source limit", GeometryAuthoringCode::SourceCapacity});
        const auto bytes = vertices + indices;
        if ((kind == SourceKind::Legacy && m_LegacySourceCount == 32) ||
            (kind == SourceKind::Template && m_SharedTemplateCount == 128) ||
            (kind == SourceKind::Independent &&
             (m_GeometryWork.independentSources >= m_GeometryLimits.independentSources ||
              bytes > m_GeometryLimits.independentPayloadBytes - m_GeometryWork.independentPayloadBytes)))
            return std::unexpected(SceneResourceError{"geometry source limit", GeometryAuthoringCode::SourceCapacity});
        return {};
    }

    std::expected<GeometryIdentity, SceneResourceError>
    SceneRenderResources::PublishAuthored(MeshAsset mesh, SourceKind kind)
    {
        if (auto budget = CheckSourceBudget(mesh, kind); !budget) return std::unexpected(budget.error());
        if (m_Sources.size() == m_Sources.capacity()) {
            try { m_Sources.reserve(m_Sources.empty() ? 1 : 2 * m_Sources.size()); }
            catch (const std::bad_alloc&) {
                return std::unexpected(SceneResourceError{"geometry record storage", GeometryAuthoringCode::Allocation});
            }
        }
        std::unique_ptr<MeshAsset> retained(new (std::nothrow) MeshAsset(std::move(mesh)));
        if (!retained) return std::unexpected(SceneResourceError{"geometry source", GeometryAuthoringCode::Allocation});
        auto publication = m_Publication.BeginPublication();
        auto handle = PublishMesh(m_Meshes, publication, *retained);
        if (!handle) return std::unexpected(SceneResourceError{"geometry publication", handle.error()});
        ++m_AuthoredMeshUploads;
        // Capacity was reserved before GPU publication. MeshAsset addresses stay stable.
        auto position = std::ranges::lower_bound(m_Sources, *handle, {}, &SourceRecord::handle);
        const auto bytes = retained->Vertices().size() + retained->Indices().size();
        const GeometryIdentity result{*handle, 1, retained->Bounds()};
        if (kind == SourceKind::Imported)
            m_ImportedBytes += bytes + sizeof(MeshAsset) + 2 * sizeof(SourceRecord) + retained->Submeshes().size_bytes();
        m_Sources.insert(position, SourceRecord{*handle, 1, 0, kind, std::move(retained)});
        m_GeometryWork.sourceRecords = m_Sources.size();
        m_GeometryWork.sourcePayloadBytes += bytes;
        if (kind == SourceKind::Legacy) ++m_LegacySourceCount;
        if (kind == SourceKind::Independent)
        {
            ++m_GeometryWork.independentSources;
            m_GeometryWork.independentPayloadBytes += bytes;
        }
        RegisterGeometryObserver(handle->registry);
        return result;
    }

    void SceneRenderResources::DiscardCandidate(Asset::MeshHandle handle)
    {
        auto* record = FindSource(handle);
        Asset::AssetDetail::RequireInvariant(record && record->owners == 0);
        const auto position = std::size_t(record - m_Sources.data());
        const auto bytes = record->source->Vertices().size() + record->source->Indices().size();
        if (record->kind == SourceKind::Imported)
            m_ImportedBytes -= bytes + sizeof(MeshAsset) + 2 * sizeof(SourceRecord) + record->source->Submeshes().size_bytes();
        if (record->kind == SourceKind::Independent)
        {
            --m_GeometryWork.independentSources;
            m_GeometryWork.independentPayloadBytes -= bytes;
        }
        if (record->kind == SourceKind::Legacy) --m_LegacySourceCount;
        m_GeometryWork.sourcePayloadBytes -= bytes;
        m_Sources.erase(m_Sources.begin() + position);
        m_GeometryWork.sourceRecords = m_Sources.size();
        auto publication = m_Publication.BeginPublication();
        auto destroyed = m_Meshes.Destroy(publication, handle);
        Asset::AssetDetail::RequireInvariant(bool(destroyed));
        m_Meshes.Collect(publication);
    }

    std::expected<GeometryIdentity, SceneResourceError> SceneRenderResources::PublishProjectMesh(MeshAsset mesh)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"project mesh upload", SceneResourceCode::PublicationBusy});
        return PublishAuthored(std::move(mesh), SourceKind::Imported);
    }

    std::optional<SceneRenderResources::MeshResidency>
    SceneRenderResources::ReconstructableMesh(Asset::MeshHandle handle)
    {
        const auto* source = FindSource(handle);
        if (!source || source->kind != SourceKind::Imported ||
            source->source->UpdateIntent() != MeshUpdateIntent::Static ||
            !m_Meshes.CanUpdate(handle, source->revision, 2)) return {};

        auto frame = m_Publication.BeginFrame();
        auto mesh = m_Meshes.Acquire(frame, handle);
        if (!mesh || !(*mesh)->DedicatedBytes()) return {};
        return MeshResidency{handle, source->revision, (*mesh)->DedicatedBytes()};
    }

    std::expected<bool, SceneResourceError> SceneRenderResources::SuspendMesh(const MeshResidency& version)
    {
        auto exact = ReconstructableMesh(version.handle);
        if (!exact || exact->revision != version.revision || exact->bytes != version.bytes) return false;
        auto access = m_Publication.BeginPublication();
        auto result = m_Meshes.Update<Asset::RegistryError>(access, version.handle,
            [](GpuMesh& current) -> std::expected<void, Asset::RegistryError>
            {
                current = {};
                return {};
            });
        if (!result) return std::unexpected(SceneResourceError{"suspend project mesh", result.error()});
        return true;
    }

    std::expected<void, SceneResourceError> SceneRenderResources::RestoreMesh(const MeshResidency& version)
    {
        auto* source = FindSource(version.handle);
        if (!source || source->kind != SourceKind::Imported || source->revision != version.revision ||
            !m_Meshes.CanUpdate(version.handle, version.revision + 1))
            return std::unexpected(SceneResourceError{"restore project mesh", GeometryAuthoringCode::SourceVersionMismatch});

        // A new arena page could cost more than the original dedicated allocation.
        auto restored = GpuMesh::CreateStorage(*source->source, false);
        if (!restored) return std::unexpected(SceneResourceError{"restore project mesh", restored.error()});
        auto access = m_Publication.BeginPublication();
        auto result = m_Meshes.Update<Asset::RegistryError>(access, version.handle,
            [&](GpuMesh& current) -> std::expected<void, Asset::RegistryError>
            {
                if (current) return std::unexpected(Asset::RegistryError::Busy);
                current = std::move(*restored);
                return {};
            });
        if (!result || !*result)
            return std::unexpected(SceneResourceError{"restore project mesh", result ? result->error() : result.error()});
        source->revision += 2;
        ++m_AuthoredMeshUploads;
        return {};
    }

    std::expected<void, SceneResourceError> SceneRenderResources::RetireProjectMesh(Asset::MeshHandle mesh)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"retire project mesh", SceneResourceCode::PublicationBusy});
        auto* source = FindSource(mesh);
        if (!source || source->kind != SourceKind::Imported || source->owners || s_IncompleteGeometryScenes)
            return std::unexpected(SceneResourceError{"project mesh ownership", GeometryAuthoringCode::OwnershipUnavailable});
        DiscardCandidate(mesh);
        return {};
    }

    std::expected<MeshAuthoringMetadata, Asset::RegistryError>
    SceneRenderResources::MeshMetadata(Asset::MeshHandle handle) const
    {
        return m_Meshes.ReadMetadata(handle);
    }

    namespace
    {
        MeshSourceData AuthoredSource(const MeshAsset& mesh, std::span<const std::byte> vertices)
        {
            return {mesh.Layout(), vertices, mesh.VertexCount(), mesh.IndexFormat(),
                    mesh.Indices(), mesh.IndexCount(), mesh.Submeshes(),
                    mesh.MaterialSlotCount(), mesh.UpdateIntent()};
        }

        glm::dvec3 ReadVector(const std::byte* record, const VertexAttribute& attribute)
        {
            std::array<float, 3> values;
            std::memcpy(values.data(), record + attribute.offsetBytes, sizeof(values));
            return {values[0], values[1], values[2]};
        }

        void WriteVector(std::byte* record, const VertexAttribute& attribute, const glm::dvec3& vector)
        {
            const std::array<float, 3> values{float(vector.x), float(vector.y), float(vector.z)};
            std::memcpy(record + attribute.offsetBytes, values.data(), sizeof(values));
        }

        bool UnitVector(glm::dvec3& vector)
        {
            const auto length = glm::length(vector);
            if (!std::isfinite(length) || length == 0) return false;
            vector /= length;
            return true;
        }

        std::expected<MeshAsset, SceneResourceError> ScaledAuthoredSource(const MeshAsset& mesh,
                                                                        const Math::Vec3f& localScale)
        {
            const VertexAttribute *position = nullptr, *normal = nullptr, *tangent = nullptr, *bitangent = nullptr;
            const auto layout = mesh.Layout();
            for (const auto& attribute : layout.attributes)
            {
                if (attribute.semantic == VertexSemantic::JointIndices || attribute.semantic == VertexSemantic::JointWeights)
                    return std::unexpected(SceneResourceError{"geometry Bake layout", GeometryAuthoringCode::UnsupportedLayout});
                const bool basis = attribute.semantic == VertexSemantic::Position || attribute.semantic == VertexSemantic::Normal ||
                    attribute.semantic == VertexSemantic::Tangent || attribute.semantic == VertexSemantic::Bitangent;
                if (basis && (attribute.scalar != VertexScalarFormat::Float32 ||
                    attribute.interpretation != VertexInterpretation::Floating ||
                    (attribute.components != 3 && !(attribute.semantic == VertexSemantic::Tangent && attribute.components == 4))))
                    return std::unexpected(SceneResourceError{"geometry Bake layout", GeometryAuthoringCode::UnsupportedLayout});
                switch (attribute.semantic)
                {
                case VertexSemantic::Position: position = &attribute; break;
                case VertexSemantic::Normal: normal = &attribute; break;
                case VertexSemantic::Tangent: tangent = &attribute; break;
                case VertexSemantic::Bitangent: bitangent = &attribute; break;
                default: break;
                }
            }
            if (!position || ((tangent || bitangent) && !normal))
                return std::unexpected(SceneResourceError{"geometry Bake layout", GeometryAuthoringCode::UnsupportedLayout});
            const auto bytes = mesh.Vertices().size();
            std::unique_ptr<std::byte[]> transformed;
            if (bytes)
            {
                transformed.reset(new (std::nothrow) std::byte[bytes]);
                if (!transformed) return std::unexpected(SceneResourceError{"geometry Bake preparation", GeometryAuthoringCode::Allocation});
                std::memcpy(transformed.get(), mesh.Vertices().data(), bytes);
            }
            const glm::dvec3 scale(localScale);
            for (std::size_t i = 0; i < mesh.VertexCount(); ++i)
            {
                auto* record = transformed.get() + i * layout.strideBytes;
                const auto p = ReadVector(record, *position) * scale;
                for (int axis = 0; axis < 3; ++axis)
                    if (!std::isfinite(p[axis]) || std::abs(p[axis]) > (std::numeric_limits<float>::max)() ||
                        (p[axis] != 0 && float(p[axis]) == 0))
                        return std::unexpected(SceneResourceError{"geometry Bake position", GeometryAuthoringCode::InvalidScale});
                WriteVector(record, *position, p);
                glm::dvec3 n{}, t{};
                if (normal)
                {
                    n = ReadVector(record, *normal) / scale;
                    if (!UnitVector(n)) return std::unexpected(SceneResourceError{"geometry Bake normal", GeometryAuthoringCode::InvalidBasis});
                    WriteVector(record, *normal, n);
                }
                if (tangent)
                {
                    t = ReadVector(record, *tangent) * scale;
                    t -= n * glm::dot(n, t);
                    if (!UnitVector(t)) return std::unexpected(SceneResourceError{"geometry Bake tangent", GeometryAuthoringCode::InvalidBasis});
                    if (tangent->components == 4)
                    {
                        float handedness;
                        std::memcpy(&handedness, record + tangent->offsetBytes + 3 * sizeof(float), sizeof(float));
                        if (!std::isfinite(handedness) || std::abs(handedness) != 1.f)
                            return std::unexpected(SceneResourceError{"geometry Bake handedness", GeometryAuthoringCode::InvalidBasis});
                    }
                    WriteVector(record, *tangent, t); // Optional handedness component stays unchanged.
                }
                if (bitangent)
                {
                    auto b = ReadVector(record, *bitangent) * scale;
                    b -= n * glm::dot(n, b);
                    if (tangent) b -= t * glm::dot(t, b);
                    if (!UnitVector(b)) return std::unexpected(SceneResourceError{"geometry Bake bitangent", GeometryAuthoringCode::InvalidBasis});
                    WriteVector(record, *bitangent, b);
                }
            }
            auto result = MeshAsset::Create(AuthoredSource(mesh, {transformed.get(), bytes}));
            if (!result) return std::unexpected(SceneResourceError{"geometry Bake validation", result.error()});
            return std::move(*result);
        }
    }

    std::expected<MeshAsset, SceneResourceError>
    BakeAuthoredGeometry(const MeshAsset& mesh, const Math::Vec3f& scale)
    {
        if (!Math::IsFinite(scale) || scale.x <= 0 || scale.y <= 0 || scale.z <= 0)
            return std::unexpected(SceneResourceError{"geometry Bake scale", GeometryAuthoringCode::InvalidScale});
        const auto vertices = mesh.Vertices().size(), indices = mesh.Indices().size();
        if (vertices > 8 * 1024 * 1024 || indices > 8 * 1024 * 1024 - vertices ||
            mesh.Submeshes().size() > 64 ||
            sizeof(MeshAsset) + mesh.Submeshes().size() * sizeof(SubmeshRange) > 4096)
            return std::unexpected(SceneResourceError{"geometry Bake workspace", GeometryAuthoringCode::SourceCapacity});
        return ScaledAuthoredSource(mesh, scale);
    }

    std::expected<GeometrySourceView, SceneResourceError>
    SceneRenderResources::EntityGeometry(_Entity entity) const
    {
        if (!entity || !entity.HasAllComponents<Component::MeshRendererComponent>())
            return std::unexpected(SceneResourceError{"geometry Entity", GeometryAuthoringCode::InvalidEntity});
        if (entity.GetSceneContext()->RenderData().IsExtracting())
            return std::unexpected(SceneResourceError{"geometry Entity", SceneAssignmentError::ExtractionActive});
        if (!entity.HasAllComponents<Component::Transform3DComponent>())
            return std::unexpected(SceneResourceError{"geometry Transform", GeometryAuthoringCode::MissingTransform});
        return GeometrySource(std::as_const(entity).GetComponent<Component::MeshRendererComponent>().mesh);
    }

    std::expected<void, SceneResourceError>
    SceneRenderResources::PrepareGeometryAssignment(_Entity entity, std::size_t submeshCount)
    {
        auto* scene = entity.GetSceneContext();
        if (!entity || !scene || !entity.HasAllComponents<Component::IDComponent>())
            return std::unexpected(SceneResourceError{"geometry Entity", GeometryAuthoringCode::InvalidEntity});
        if (scene->RenderData().IsExtracting())
            return std::unexpected(SceneResourceError{"geometry assignment", SceneAssignmentError::ExtractionActive});
        const auto intent = std::as_const(entity).GetComponent<Component::MeshRendererComponent>();
        if (intent.submesh >= submeshCount)
            return std::unexpected(SceneResourceError{"geometry assignment", SceneAssignmentError::InvalidSubmesh});
        if (scene->m_RenderAssignmentRevision == UINT64_MAX)
            return std::unexpected(SceneResourceError{"geometry assignment", SceneAssignmentError::RevisionExhausted});
        {
            auto access = m_Publication.BeginFrame();
            if (auto material = m_Materials.Acquire(access, intent.material); !material)
                return std::unexpected(SceneResourceError{"geometry assignment", SceneAssignmentError::InvalidMaterial});
        }
        if (!scene->PrepareGeometryReceipt(entity))
            return std::unexpected(SceneResourceError{"geometry assignment", SceneAssignmentError::AuthoringAllocation});
        if (auto identity = scene->RenderData().Identify(entity); !identity)
            return std::unexpected(SceneResourceError{"geometry assignment", SceneAssignmentError::IdentityExhausted});
        return {};
    }

    std::expected<GeometryIdentity, SceneResourceError>
    SceneRenderResources::CloneGeometry(Asset::MeshHandle handle)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"geometry Clone", SceneResourceCode::PublicationBusy});
        auto source = GeometrySource(handle);
        if (!source) return std::unexpected(source.error());
        if (auto budget = CheckSourceBudget(*source->source, SourceKind::Independent); !budget)
            return std::unexpected(budget.error());
        const auto temporary = source->source->Vertices().size() + source->source->Indices().size() +
            source->source->Submeshes().size() * sizeof(SubmeshRange) + sizeof(MeshAsset);
        if (temporary > MaximumTemporaryBytes)
            return std::unexpected(SceneResourceError{"geometry Clone workspace", GeometryAuthoringCode::SourceCapacity});
        m_GeometryWork.peakTemporaryBytes = (std::max)(m_GeometryWork.peakTemporaryBytes, temporary);
        auto mesh = MeshAsset::Create(AuthoredSource(*source->source, source->source->Vertices()));
        if (!mesh) return std::unexpected(SceneResourceError{"geometry Clone validation", mesh.error()});
        return PublishAuthored(std::move(*mesh), SourceKind::Independent);
    }

    std::expected<GeometryChange, SceneResourceError>
    SceneRenderResources::MakeGeometryUnique(_Entity entity)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"geometry MakeUnique", SceneResourceCode::PublicationBusy});
        auto source = EntityGeometry(entity);
        if (!source) return std::unexpected(source.error());
        auto ownership = GeometryOwners(source->geometry.handle);
        if (!ownership) return std::unexpected(ownership.error());
        const auto scale = std::as_const(entity).GetComponent<Component::Transform3DComponent>().Scale;
        if (ownership->IsUnique())
            return GeometryChange{GeometryOperation::MakeUnique, false, source->geometry, source->geometry,
                                  entity.GetSceneContext()->GetRenderAssignmentRevision(), scale};
        if (auto prepared = PrepareGeometryAssignment(entity, source->source->Submeshes().size()); !prepared)
            return std::unexpected(prepared.error());
        auto geometry = CloneGeometry(source->geometry.handle);
        if (!geometry) return std::unexpected(geometry.error());
        auto intent = std::as_const(entity).GetComponent<Component::MeshRendererComponent>();
        intent.mesh = geometry->handle;
        auto assigned = AssignRenderable(entity, intent);
        if (!assigned)
        {
            DiscardCandidate(geometry->handle);
            return std::unexpected(assigned.error());
        }
        return GeometryChange{GeometryOperation::MakeUnique, true, source->geometry, *geometry, assigned->revision, scale};
    }

    std::expected<ObjectDimensions, GeometryAuthoringCode>
    MeasureObjectDimensions(const GeometryIdentity& geometry, const Math::Vec3f& scale)
    {
        if (!Math::IsFinite(scale))
            return std::unexpected(GeometryAuthoringCode::InvalidScale);
        ObjectDimensions result{geometry, BoundsStatus::Empty, {}, scale};
        if (geometry.bounds.empty) return result;
        if (!std::isfinite(geometry.bounds.sphereRadius) || geometry.bounds.sphereRadius < 0)
            return std::unexpected(GeometryAuthoringCode::InvalidBounds);
        result.status = BoundsStatus::Valid;
        for (int axis = 0; axis < 3; ++axis)
        {
            const auto lo = geometry.bounds.minimum[axis], hi = geometry.bounds.maximum[axis];
            const auto extent = hi - lo;
            if (!std::isfinite(lo) || !std::isfinite(hi) || !std::isfinite(extent) || extent < 0 ||
                !std::isfinite(geometry.bounds.sphereCenter[axis]))
                return std::unexpected(GeometryAuthoringCode::InvalidBounds);
            result.dimensions[axis] = extent * std::abs(double(scale[axis]));
            if (!std::isfinite(result.dimensions[axis]))
                return std::unexpected(GeometryAuthoringCode::InvalidDimensions);
        }
        return result;
    }

    std::expected<Math::Vec3f, GeometryAuthoringCode>
    ResolveDimensionScale(const ObjectDimensions& previous, const std::array<double, 3>& requested)
    {
        auto valid = MeasureObjectDimensions(previous.geometry, previous.localScale);
        if (!valid) return std::unexpected(valid.error());
        if (valid->status == BoundsStatus::Empty) return std::unexpected(GeometryAuthoringCode::EmptyBounds);
        auto scale = previous.localScale;
        for (int axis = 0; axis < 3; ++axis)
        {
            const auto target = requested[axis];
            const auto extent = previous.geometry.bounds.maximum[axis] - previous.geometry.bounds.minimum[axis];
            if (!std::isfinite(target) || target < 0)
                return std::unexpected(GeometryAuthoringCode::InvalidDimensions);
            if (extent == 0)
            {
                if (target != 0)
                    return std::unexpected(GeometryAuthoringCode::DegenerateExtent);
                continue; // Preserve local scale on a degenerate axis; never divide by epsilon.
            }
            const auto magnitude = target / extent;
            if (target == 0 || !std::isfinite(magnitude) || magnitude > (std::numeric_limits<float>::max)() || float(magnitude) == 0)
                return std::unexpected(GeometryAuthoringCode::InvalidDimensions);
            scale[axis] = std::copysign(float(magnitude), scale[axis] == 0 ? 1.f : scale[axis]);
        }
        return scale;
    }

    std::expected<ObjectDimensions, SceneResourceError>
    SceneRenderResources::Dimensions(_Entity entity) const
    {
        auto source = EntityGeometry(entity);
        if (!source) return std::unexpected(source.error());
        auto result = MeasureObjectDimensions(source->geometry,
            std::as_const(entity).GetComponent<Component::Transform3DComponent>().Scale);
        if (!result) return std::unexpected(SceneResourceError{"object dimensions", result.error()});
        return *result;
    }

    std::expected<ObjectDimensionsChange, SceneResourceError>
    SceneRenderResources::SetDimensions(_Entity entity, const std::array<double, 3>& requested)
    {
        auto previous = Dimensions(entity);
        if (!previous) return std::unexpected(previous.error());
        auto scale = ResolveDimensionScale(*previous, requested);
        if (!scale) return std::unexpected(SceneResourceError{"object dimensions", scale.error()});
        const bool changed = *scale != previous->localScale;
        entity.Transform().SetScale(*scale); // Preserve the existing S22 callback/no-op path.
        auto result = MeasureObjectDimensions(previous->geometry, *scale);
        Asset::AssetDetail::RequireInvariant(bool(result));
        return ObjectDimensionsChange{changed, *result};
    }

    std::expected<GeometryChange, SceneResourceError>
    SceneRenderResources::RegenerateGeometry(_Entity entity, const GeometryTemplates::Request& request)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"geometry regeneration", SceneResourceCode::PublicationBusy});
        auto previous = EntityGeometry(entity);
        if (!previous) return std::unexpected(previous.error());
        auto key = GeometryTemplates::KeyFor(request);
        if (!key) return std::unexpected(SceneResourceError{"geometry parameters", key.error()});
        if (auto prepared = PrepareGeometryAssignment(entity, 1); !prepared) return std::unexpected(prepared.error());
        const auto cacheBefore = m_SharedTemplateCount;
        auto mesh = PublishGeometry(request);
        if (!mesh) return std::unexpected(mesh.error());
        const auto source = GeometrySource(*mesh);
        Asset::AssetDetail::RequireInvariant(bool(source));
        auto intent = std::as_const(entity).GetComponent<Component::MeshRendererComponent>();
        intent.mesh = *mesh;
        auto assigned = AssignRenderable(entity, intent);
        if (!assigned)
        {
            if (m_SharedTemplateCount != cacheBefore)
            {
                m_SharedTemplates[--m_SharedTemplateCount] = {};
                DiscardCandidate(*mesh);
            }
            return std::unexpected(assigned.error());
        }
        return GeometryChange{GeometryOperation::Regenerate, assigned->changed, previous->geometry, source->geometry,
            assigned->revision, std::as_const(entity).GetComponent<Component::Transform3DComponent>().Scale};
    }

    std::expected<GeometryChange, SceneResourceError>
    SceneRenderResources::BakeGeometry(_Entity entity)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"geometry Bake", SceneResourceCode::PublicationBusy});
        auto previous = EntityGeometry(entity);
        if (!previous) return std::unexpected(previous.error());
        auto ownership = GeometryOwners(previous->geometry.handle);
        if (!ownership) return std::unexpected(ownership.error());
        if (!ownership->IsUnique())
            return std::unexpected(SceneResourceError{"geometry Bake", GeometryAuthoringCode::GeometryNotUnique});
        const auto& transform = std::as_const(entity).GetComponent<Component::Transform3DComponent>();
        const auto scale = transform.Scale;
        if (!Math::IsFinite(scale) || scale.x <= 0 || scale.y <= 0 || scale.z <= 0)
            return std::unexpected(SceneResourceError{"geometry Bake scale", GeometryAuthoringCode::InvalidScale});
        if (entity.GetSceneContext()->HasLiveGeometryScaleBinding(entity))
            return std::unexpected(SceneResourceError{"geometry Bake reset", GeometryAuthoringCode::LiveScaleBinding});
        if (scale == Math::Vec3f(1.f))
            return GeometryChange{GeometryOperation::Bake, false, previous->geometry, previous->geometry,
                entity.GetSceneContext()->GetRenderAssignmentRevision(), scale};
        // Arbitrary callbacks can re-enter assignment or modify the target. They have
        // no reviewed transactional reset contract; preserve them with a typed rejection.
        if (transform.OnScaleChanged)
            return std::unexpected(SceneResourceError{"geometry Bake reset", GeometryAuthoringCode::ScaleCallbackUnsupported});
        if (auto budget = CheckSourceBudget(*previous->source, SourceKind::Independent); !budget)
            return std::unexpected(budget.error());
        if (auto prepared = PrepareGeometryAssignment(entity, previous->source->Submeshes().size()); !prepared)
            return std::unexpected(prepared.error());
        const auto temporary = previous->source->Vertices().size() * 2 + previous->source->Indices().size() +
            previous->source->Submeshes().size() * sizeof(SubmeshRange) + sizeof(MeshAsset);
        if (temporary > MaximumTemporaryBytes)
            return std::unexpected(SceneResourceError{"geometry Bake workspace", GeometryAuthoringCode::SourceCapacity});
        m_GeometryWork.peakTemporaryBytes = (std::max)(m_GeometryWork.peakTemporaryBytes, temporary);
        auto mesh = BakeAuthoredGeometry(*previous->source, scale);
        if (!mesh) return std::unexpected(mesh.error());
        auto currentOwnership = GeometryOwners(previous->geometry.handle);
        if (!currentOwnership || !currentOwnership->IsUnique())
            return std::unexpected(currentOwnership ? SceneResourceError{"geometry Bake commit", GeometryAuthoringCode::GeometryNotUnique}
                                                     : currentOwnership.error());
        auto geometry = PublishAuthored(std::move(*mesh), SourceKind::Independent);
        if (!geometry) return std::unexpected(geometry.error());
        auto intent = std::as_const(entity).GetComponent<Component::MeshRendererComponent>();
        intent.mesh = geometry->handle;
        auto assigned = AssignRenderable(entity, intent);
        if (!assigned)
        {
            DiscardCandidate(geometry->handle);
            return std::unexpected(assigned.error());
        }
        entity.Transform().SetScale(Math::Vec3f(1.f));
        return GeometryChange{GeometryOperation::Bake, true, previous->geometry, *geometry,
                              assigned->revision, Math::Vec3f(1.f)};
    }

    std::expected<SceneAssignmentChange, SceneResourceError>
    SceneRenderResources::AssignRenderable(_Entity entity,
                                           const Component::MeshRendererComponent& value)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(
                SceneResourceError{"renderable assignment", SceneResourceCode::PublicationBusy});
        if (auto typed = DescribeMaterial(value.material); typed && typed->mapping == TextureMappingMode::Triplanar)
        {
            auto source = GeometrySource(value.mesh);
            if (!source || !SupportsLocalProjection(value.mesh, source->geometry.revision))
                return std::unexpected(SceneResourceError{"Triplanar requires retained finite nonzero local normals",
                    SceneResourceCode::InvalidMaterial});
        }
        auto access = m_Publication.BeginFrame();
        auto assigned = entity.AssignRenderable(value, ForFrame(access));
        if (!assigned)
            return std::unexpected(SceneResourceError{"renderable assignment", assigned.error()});
        return *assigned;
    }

    // A broad object or shadow-part box can contain the camera even when
    // the indexed triangles are clear. Refine only that interval, with no
    // readback or retained span. Missing or changed geometry proves nothing.
    double SceneRenderResources::TriangleBoxDistanceSquared(Asset::MeshHandle handle,
        std::uint64_t revision, std::size_t first, std::size_t count,
        const glm::mat4& world, const glm::vec3& eye)
    {
        auto* owner=GeometryPublisher(handle);
        auto* record=owner?owner->FindSource(handle):nullptr;
        if(!record || record->revision!=revision || !record->source)return 0.;
        const auto& mesh=*record->source;
        if(mesh.UpdateIntent()!=MeshUpdateIntent::Static || !count || count%3 ||
           first>mesh.IndexCount() || count>mesh.IndexCount()-first)return 0.;
        const auto layout=mesh.Layout();
        const auto pos=std::ranges::find(layout.attributes,VertexSemantic::Position,&VertexAttribute::semantic);
        if(pos==layout.attributes.end() || pos->scalar!=VertexScalarFormat::Float32 || pos->components!=3)
            return 0.;
        const auto elements=mesh.Indices(),vertices=mesh.Vertices();
        const auto offset=pos->offsetBytes;
        const bool small=mesh.IndexFormat()==MeshIndexFormat::UInt16;
        if(!small && mesh.IndexFormat()!=MeshIndexFormat::UInt32)return 0.;
        glm::dmat4 relative(world);
        relative[3]-=glm::dvec4(eye,0.);
        const auto point=[&](std::size_t i){
            std::uint32_t index{};
            if(small){std::uint16_t value;std::memcpy(&value,elements.data()+i*2,2);index=value;}
            else std::memcpy(&index,elements.data()+i*4,4);
            glm::vec3 p;
            std::memcpy(&p,vertices.data()+index*layout.strideBytes+offset,12);
            return glm::dvec3(relative*glm::dvec4(p,1.));
        };
        double distance=std::numeric_limits<double>::max();
        for(auto i=first;i<first+count;i+=3){
            const auto a=point(i),b=point(i+1),c=point(i+2);
            const auto lo=glm::min(a,glm::min(b,c)),hi=glm::max(a,glm::max(b,c));
            const auto delta=glm::clamp(glm::dvec3(0.),lo,hi);
            distance=std::min(distance,glm::dot(delta,delta));
            if(distance==0.)break;
        }
        return distance;
    }

    bool SceneRenderResources::SupportsLocalProjection(Asset::MeshHandle handle, std::uint64_t revision)
    {
        auto* owner = GeometryPublisher(handle);
        auto* record = owner ? owner->FindSource(handle) : nullptr;
        if (!record || record->revision != revision || !record->source) return false;
        if (record->localProjection) return *record->localProjection;
        const auto& source = *record->source;
        const VertexAttribute* normal = nullptr;
        for (const auto& attribute : source.Layout().attributes)
            if (attribute.semantic == VertexSemantic::Normal) normal = &attribute;
        bool supported = normal && normal->scalar == VertexScalarFormat::Float32 && normal->components == 3;
        if (supported)
            for (std::size_t i = 0; i < source.VertexCount(); ++i)
            {
                std::array<float, 3> n;
                std::memcpy(n.data(), source.Vertices().data() + i * source.Layout().strideBytes + normal->offsetBytes, sizeof(n));
                const double length2 = double(n[0])*n[0] + double(n[1])*n[1] + double(n[2])*n[2];
                if (!std::isfinite(length2) || length2 < 1e-12) { supported = false; break; }
            }
        record->localProjection = supported;
        return supported;
    }

    std::expected<std::unique_ptr<Asset::AsyncMeshLoader>, Asset::AsyncMeshError>
    SceneRenderResources::CreateMeshLoader(std::filesystem::path root,
                                           Asset::AsyncMeshLimits limits)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(
                Asset::AsyncMeshError{Asset::UploadError{Asset::UploadCode::PublicationBusy}});
        return Asset::AsyncMeshLoader::Create(m_Publication, m_Meshes, std::move(root), limits);
    }

    std::expected<bool, SceneResourceError>
    SceneRenderResources::SetMaterialTexture(Asset::MaterialInstanceHandle handle,
                                             std::string_view name, MaterialTextureValue value)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(
                SceneResourceError{"material texture", SceneResourceCode::PublicationBusy});
        // Compatibility callers editing a typed instance retain its semantic checks.
        if (auto typed = DescribeMaterial(handle); typed)
        {
            constexpr std::string_view names[]{"albedoMap", "normalMap", "metallicMap", "roughnessMap", "aoMap", "emissiveMap"};
            for (std::size_t i = 0; i < std::size(names); ++i)
                if (names[i] == name) return SetMaterialTexture(handle, static_cast<MaterialTextureSemantic>(i), value);
            return std::unexpected(SceneResourceError{"unknown material texture role", SceneResourceCode::InvalidMaterial});
        }
        std::optional<MaterialInstance> candidate;
        {
            auto access = m_Publication.BeginFrame();
            auto previous = m_Materials.Acquire(access, handle);
            if (!previous)
                return std::unexpected(SceneResourceError{"material lookup", previous.error()});
            candidate = **previous;
            const auto revision = candidate->Revision();
            if (auto changed = candidate->SetTexture(name, value); !changed)
                return std::unexpected(SceneResourceError{"material texture", changed.error()});
            auto texture = m_Bindings->textures.Acquire(access, value.texture);
            if (!texture)
                return std::unexpected(
                    SceneResourceError{"material texture identity", texture.error()});
            auto sampler = m_Bindings->samplers.Acquire(access, value.sampler);
            if (!sampler)
                return std::unexpected(
                    SceneResourceError{"material sampler identity", sampler.error()});
            if (candidate->Revision() == revision)
                return false;
        }
        auto publication = m_Publication.BeginPublication();
        auto replaced = m_Materials.Replace(publication, handle, std::move(*candidate));
        if (!replaced)
            return std::unexpected(SceneResourceError{"material replacement", replaced.error()});
        m_Materials.Collect(publication);
        return true;
    }

    RenderStateResources
    SceneRenderResources::ForFrame(const Asset::AssetPublication::FrameAccess& access) const
    {
        return {access, m_Meshes, m_Materials, *m_Bindings, {}};
    }

    std::expected<void, SceneResourceError>
    SceneRenderResources::AttachPhysicsShape(_Entity& entity, std::string_view name)
    {
        return m_Shapes.AttachPhysicsShape(entity, name);
    }

    std::expected<Asset::MeshHandle, SceneResourceError>
    SceneRenderResources::PublishShape(std::string_view name)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(
                SceneResourceError{"shape publication", SceneResourceCode::PublicationBusy});
        for (const auto& [key, handle] : m_SharedShapes)
            if (key == name)
            {
                if (auto source = GeometrySource(handle); !source) return std::unexpected(source.error());
                return handle;
            }
        auto mesh = m_Shapes.ExportMesh(name);
        if (!mesh)
            return std::unexpected(mesh.error());
        // Prepare legacy cache allocations before GPU publication/source commit.
        std::string key(name);
        m_SharedShapes.reserve(m_SharedShapes.size() + 1);
        auto geometry = PublishAuthored(std::move(*mesh), SourceKind::Legacy);
        if (!geometry) return std::unexpected(geometry.error());
        m_SharedShapes.emplace_back(std::move(key), geometry->handle);
        return geometry->handle;
    }

    std::expected<Asset::MeshHandle, SceneResourceError>
    SceneRenderResources::PublishGeometry(const GeometryTemplates::Request& request)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(
                SceneResourceError{"geometry publication", SceneResourceCode::PublicationBusy});
        auto key = GeometryTemplates::KeyFor(request);
        if (!key)
            return std::unexpected(SceneResourceError{"geometry parameters", key.error()});
        for (std::size_t i = 0; i < m_SharedTemplateCount; ++i)
            if (m_SharedTemplates[i].first == *key)
            {
                const auto handle = m_SharedTemplates[i].second;
                if (auto source = GeometrySource(handle); !source)
                    return std::unexpected(source.error());
                return handle;
            }
        if (m_SharedTemplateCount == m_SharedTemplates.size())
            return std::unexpected(
                SceneResourceError{"geometry cache", SceneResourceCode::TemplateCapacity});
        auto mesh = GeometryTemplates::Generate(request);
        if (!mesh)
            return std::unexpected(SceneResourceError{"geometry generation", mesh.error()});
        auto geometry = PublishAuthored(std::move(*mesh), SourceKind::Template);
        if (!geometry) return std::unexpected(geometry.error());
        // Fixed storage: the sole cache mutation follows successful publication
        // and cannot allocate or fail. All preceding failures preserve old entries.
        m_SharedTemplates[m_SharedTemplateCount++] = {*key, geometry->handle};
        return geometry->handle;
    }

    namespace
    {
        constexpr const char* MaterialTextureNames[]{"albedoMap", "normalMap", "metallicMap", "roughnessMap", "aoMap", "emissiveMap"};
        bool UsesExtendedPbr(const MaterialAuthoringDesc& d)
        {
            // All opaque materials use the same packed interface and linked program.
            // Coverage programs retain their existing material declarations.
            return d.kind == MaterialKind::Standard || d.response ||
                   (d.textures[static_cast<std::size_t>(MaterialTextureSemantic::Normal)] &&
                    (d.useMeshTangents || d.normalConvention == NormalMapConvention::PositiveY)) ||
                   d.textures[static_cast<std::size_t>(MaterialTextureSemantic::Emissive)].has_value() ||
                   d.scalarChannels != std::array<std::uint8_t, 3>{};
        }
        auto MaterialFailure(const char* operation)
        { return std::unexpected(SceneResourceError{operation, SceneResourceCode::InvalidMaterial}); }
        auto AuthoredParameters(const MaterialAuthoringDesc& d)
        {
            using P = MaterialParameterDecl;
            using T = MaterialParameterType;
            const auto& c = d.scalarChannels;
            const std::uint32_t channels = c[0] | (c[1] << 2) | (c[2] << 4) | (d.useMeshTangents ? 1u<<6 : 0u);
            const auto r = d.response.value_or(SurfaceResponse{});
            return std::array<P, 18>{{
                {"baseColor", T::Float4, d.baseColor}, {"metallicFactor", T::Float, d.metallic},
                {"roughnessScale", T::Float, d.roughness}, {"normalStrength", T::Float, d.normalStrength},
                {"aoStrength", T::Float, d.aoStrength}, {"emissive", T::Float3, d.emissive},
                {"metalness", T::Float3, d.dielectricReflectance}, {"materialOpacity", T::Float, d.opacity},
                {"materialCutoff", T::Float, d.alphaCutoff}, {"u_tiling", T::Float2, d.uvTiling},
                {"mappingMode", T::Integer, static_cast<std::int32_t>(d.mapping)},
                {"projectionScale", T::Float, d.projectionScale.value},
                {"projectionSharpness", T::Float, d.blendSharpness.value},
                {"normalConvention", T::Integer, static_cast<std::int32_t>(d.normalConvention)},
                {"materialChannels", T::UnsignedInteger, channels},
                {"workingColor", T::Float4, std::array{r.colorGain[0],r.colorGain[1],r.colorGain[2],r.colorCeiling}},
                {"workingFinish", T::Float4, std::array{r.roughnessBias,r.roughnessFloor,r.sheen,r.sheenRoughness}},
                {"workingSheet", T::Float2, std::array{d.response ? 1.f : 0.f,r.diffuseTransmission}}}};
        }
        std::span<const MaterialParameterDecl> Schema(const std::array<MaterialParameterDecl,18>& values, bool extended)
        {
            return std::span(values).first(extended ? values.size() : 14);
        }
        template<class T> bool ReadParameter(const MaterialInstance& instance, std::string_view name, T& value)
        {
            const auto parameters = instance.Declaration()->Parameters();
            for (std::size_t i = 0; i < parameters.size(); ++i)
                if (parameters[i].declaration.name == name)
                    if (auto* found = std::get_if<T>(&instance.Values()[i])) { value = *found; return true; }
            return false;
        }
    }

    SceneShaders::Recipe SceneShaders::MaskReplay(bool extended,bool reflected)
    {
        // The ordinary material program has no local lighting interface.
        // Apply the same ownership wrapper to its exact packed PBR layout.
        const auto defaults = AuthoredParameters(MaterialAuthoringDesc{});
        SceneShaderRecipe recipe(SceneMaterialKind::Lit, Schema(defaults, extended), MaterialKind::Masked);
        recipe.replayMask = true;
        if(reflected)recipe.planar=PlanarPass::Capture;
        auto result = SurfaceRecipe(recipe, {});
        if (!reflected) result.inspectPacked = [](const Asset::Shader& shader) {
            return InspectPacked(shader, false, {}, 0, false, false, true);
        };
        result.label = reflected ? "Reflected UV mask replay" : extended ? "Extended UV mask replay" : "UV mask replay";
        return result;
    }

    SceneShaders::Recipe SceneShaders::Planar(PlanarPass pass)
    {
        // A secondary hit uses the original opaque or cutout material with
        // its own normal convention. Mirrors cannot sample the capture here.
        const auto defaults=AuthoredParameters(MaterialAuthoringDesc{});
        const bool mask=pass==PlanarPass::Masked || pass==PlanarPass::MaskedExtended;
        SceneShaderRecipe recipe(SceneMaterialKind::Lit,Schema(defaults,pass!=PlanarPass::Masked),
                                 mask?MaterialKind::Masked:MaterialKind::Standard);
        recipe.planar=pass;
        auto result=SurfaceRecipe(recipe,{});
        result.label=pass==PlanarPass::Receiver?"Forward planar receiver":
                     mask?"Forward planar cutout":"Forward planar view";
        return result;
    }

    std::expected<void, SceneResourceError>
    SceneRenderResources::ValidateMaterialFactors(const MaterialAuthoringDesc& d)
    {
        const auto finiteRange = [](float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; };
        if (d.kind < MaterialKind::Standard || d.kind > MaterialKind::Debug ||
            d.mapping < TextureMappingMode::UV || d.mapping > TextureMappingMode::Triplanar ||
            d.normalConvention < NormalMapConvention::NegativeY || d.normalConvention > NormalMapConvention::PositiveY ||
            d.blend < TransparentBlend::StraightAlpha || d.blend > TransparentBlend::PremultipliedAlpha)
            return MaterialFailure("material enum value");
        if (!finiteRange(d.metallic, 0, 1) || !finiteRange(d.roughness, 0, 1) ||
            !finiteRange(d.normalStrength, 0, 2) || !finiteRange(d.aoStrength, 0, 1) ||
            !finiteRange(d.opacity, 0, 1) || !finiteRange(d.alphaCutoff, 0, 1) ||
            !finiteRange(d.projectionScale.value, .001f, 1024) || !finiteRange(d.blendSharpness.value, 1, 8))
            return MaterialFailure("material scalar range");
        if (d.response) {
            const auto& r=*d.response;
            if ((d.kind != MaterialKind::Standard && d.kind != MaterialKind::Transparent) ||
                d.mapping != TextureMappingMode::UV ||
                !finiteRange(r.colorCeiling,0,1) || !finiteRange(r.roughnessBias,-1,1) ||
                !finiteRange(r.roughnessFloor,0,1) || !finiteRange(r.sheen,0,1) ||
                !finiteRange(r.sheenRoughness,0,1) || !finiteRange(r.diffuseTransmission,0,1) ||
                (r.diffuseTransmission>0 && (!d.doubleSided || d.kind!=MaterialKind::Standard)))
                return MaterialFailure("UV surface response or thin sheet sidedness");
            for (float gain:r.colorGain) if (!finiteRange(gain,0,64)) return MaterialFailure("linear color gain");
        }
        for (auto channel : d.scalarChannels) if (channel > 3) return MaterialFailure("scalar texture channel");
        for (float value : d.baseColor) if (!finiteRange(value, 0, 1)) return MaterialFailure("base color range");
        for (float value : d.emissive) if (!finiteRange(value, 0, 64)) return MaterialFailure("emissive range");
        for (float value : d.dielectricReflectance) if (!finiteRange(value, 0, 1)) return MaterialFailure("reflectance range");
        for (float value : d.uvTiling) if (!finiteRange(value, .001f, 1024)) return MaterialFailure("UV tiling range");
        if (d.kind != MaterialKind::Transparent && d.blend != TransparentBlend::StraightAlpha)
            return MaterialFailure("blend policy applies only to Transparent");
        if (d.kind == MaterialKind::Unlit || d.kind == MaterialKind::Debug)
        {
            const MaterialAuthoringDesc defaults;
            if (d.metallic != defaults.metallic || d.roughness != defaults.roughness ||
                d.normalStrength != defaults.normalStrength || d.aoStrength != defaults.aoStrength ||
                d.emissive != defaults.emissive || d.dielectricReflectance != defaults.dielectricReflectance ||
                d.normalConvention != defaults.normalConvention || d.scalarChannels != defaults.scalarChannels)
                return MaterialFailure("lit parameters on Unlit or Debug");
            for (std::size_t i = d.kind == MaterialKind::Debug ? 0 : 1; i < d.textures.size(); ++i)
                if (d.textures[i]) return MaterialFailure("texture role on Unlit or Debug");
        }
        if (d.kind == MaterialKind::Debug && (d.mapping != TextureMappingMode::UV || d.uvTiling != std::array<float, 2>{1, 1}))
            return MaterialFailure("Debug has no texture mapping");
        return {};
    }

    std::expected<void, SceneResourceError>
    SceneRenderResources::PrepareMaterialTextures(const MaterialAuthoringDesc& d)
    {
        if (auto valid=ValidateMaterialFactors(d); !valid) return valid;
        std::array<Asset::TextureHandle,6> borders{};
        size_t count{};
        {
            auto access = m_Publication.BeginFrame();
            for (std::size_t i = 0; i < d.textures.size(); ++i)
            {
                if (!d.textures[i]) continue;
                const auto value = *d.textures[i];
                auto texture = m_Bindings->textures.Acquire(access, value.texture);
                if (!texture) return std::unexpected(SceneResourceError{"material texture identity", texture.error()});
                auto sampler = m_Bindings->samplers.Acquire(access, value.sampler);
                if (!sampler) return std::unexpected(SceneResourceError{"material sampler identity", sampler.error()});
                const auto& description = (*texture)->Description();
                if((*sampler)->Description().UsesBorder2D()){
                    const auto layout=Asset::AssetDetail::TextureBackend::DescribeStoredImage(**texture);
                    if(description.format==Asset::TextureFormat::PackedMaterialBG8 || (layout && layout->opaque))
                        borders[count++]=value.texture;
                }
                if (description.kind != Asset::TextureKind::Image2D || description.usage != Asset::TextureUsage::Sampled ||
                    description.format == Asset::TextureFormat::Depth32Float)
                    return MaterialFailure("surface texture requires a sampled color/data Image2D");
                if (i && i < static_cast<std::size_t>(MaterialTextureSemantic::Emissive) &&
                    description.colorSpace != Asset::TextureColorSpace::Linear)
                    return MaterialFailure("normal and scalar textures require linear data");
            }
        }
        for(size_t i=0;i<count;++i)if(auto ready=PrepareProjectImageBorder(borders[i]);!ready)return ready;
        return {};
    }

    std::expected<bool, SceneResourceError>
    SceneRenderResources::PrepareMaterialPrograms(const MaterialAuthoringDesc& desc, bool primary)
    {
        if (!PublishedShaders()) return true;
        const bool extended = UsesExtendedPbr(desc);
        const auto family = desc.kind == MaterialKind::Unlit ? 1u : desc.kind == MaterialKind::Debug ? 2u : 0u;
        if (desc.kind == MaterialKind::Standard ? m_OpaqueLitProgram : m_BuiltinPrograms[extended ? 3 : family]) return true;
        const auto kind = family == 1 ? SceneMaterialKind::Unlit : family == 2 ? SceneMaterialKind::Helper : SceneMaterialKind::Lit;
        const auto defaults = AuthoredParameters(MaterialAuthoringDesc{});
        SceneShaderRecipe recipe(kind, Schema(defaults, extended), desc.kind);
        std::vector requests{SceneShaders::SurfaceRecipe(recipe, {})};
        if (desc.kind == MaterialKind::Standard) requests.push_back(SceneShaders::SurfaceRecipe(recipe, {1}));
        // The progressive direct-light view already consumes the cutout
        // and its projected replay, even when the final view uses a field.
        if (m_PreferCompact && desc.kind == MaterialKind::Masked)
            requests.push_back(SceneShaders::MaskReplay(extended));
        else
            for (auto& request : requests) request.primary &= primary;
        auto ready = SceneShaders::Prepare(requests);
        if (!ready) return std::unexpected(SceneResourceError{"material program", ready.error()});
        return *ready;
    }

    std::expected<MaterialInstance, SceneResourceError>
    SceneRenderResources::PrepareMaterial(const MaterialAuthoringDesc& desc)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"material preparation", SceneResourceCode::PublicationBusy});
        if (auto valid = PrepareMaterialTextures(desc); !valid) return std::unexpected(valid.error());
        Asset::MaterialTemplateHandle declaration;
        const bool extended = UsesExtendedPbr(desc);
        if(!m_HasResponseMaterials && desc.kind==MaterialKind::Standard && desc.response){
            m_HasResponseMaterials=true;
            for(unsigned i=0;i<m_LocalProbeReady.size();++i)
                if(SceneShaderRecipe::IndexedSurfaceProfile(static_cast<IndirectReceiver>(i)))m_LocalProbeReady[i]=false;
        }
        for (std::size_t i = 0; i < m_MaterialWork.templates; ++i)
        {
            const auto& item = m_BuiltinMaterials[i];
            if (item.kind == desc.kind && item.doubleSided == desc.doubleSided && item.blend == desc.blend && item.extendedPbr == extended)
                declaration = item.declaration;
        }
        if (!declaration)
        {
            if (m_MaterialWork.templates == m_BuiltinMaterials.size())
                return std::unexpected(SceneResourceError{"built-in material templates", SceneResourceCode::TemplateCapacity});
            const auto family = desc.kind == MaterialKind::Unlit ? 1u : desc.kind == MaterialKind::Debug ? 2u : 0u;
            const auto kind = family == 1 ? SceneMaterialKind::Unlit : family == 2 ? SceneMaterialKind::Helper : SceneMaterialKind::Lit;
            const auto defaults = AuthoredParameters(MaterialAuthoringDesc{});
            const auto parameters = Schema(defaults, extended);
            auto& program = desc.kind == MaterialKind::Standard ? m_OpaqueLitProgram
                                                                : m_BuiltinPrograms[extended ? 3 : family];
            if (!program)
            {
                ++m_MaterialWork.programCreations;
                SceneShaderRecipe recipe(kind, parameters, desc.kind);
                auto description = DescribeSceneProgram(recipe);
                if (!description) return std::unexpected(description.error());
                std::optional<unsigned> surfaceSlot;
                if (kind == SceneMaterialKind::Lit)
                    surfaceSlot = desc.kind == MaterialKind::Standard ? 0u : 1u + 2u * unsigned(extended);
                auto published = CacheProgram(*description, {}, nullptr, surfaceSlot, &recipe);
                if (!published) return std::unexpected(published.error());
                program = *published;
                if(desc.kind==MaterialKind::Standard)m_OpaqueLitExtended=extended;
                if(kind==SceneMaterialKind::Lit)m_LocalProbeReady.fill(false);
            }
            SceneMaterialDesc pipelineDesc;
            pipelineDesc.kind = kind;
            pipelineDesc.doubleSided = desc.doubleSided;
            pipelineDesc.alpha = desc.kind == MaterialKind::Masked ? AlphaMode::Masked :
                desc.kind == MaterialKind::Transparent ? AlphaMode::Transparent : AlphaMode::Opaque;
            pipelineDesc.transparentBlend = desc.blend;
            auto state = PipelineState::Create(DescribePipeline(pipelineDesc, program));
            if (!state) return std::unexpected(SceneResourceError{"built-in pipeline", state.error()});
            Asset::PipelineHandle pipelineHandle;
            {
                auto publication = m_Publication.BeginPublication();
                auto published = m_Pipelines.Create(publication, std::move(*state));
                if (!published) return std::unexpected(SceneResourceError{"built-in pipeline", published.error()});
                pipelineHandle = *published;
            }
            struct PipelineRollback
            {
                SceneRenderResources& owner; Asset::PipelineHandle handle; bool committed = false;
                ~PipelineRollback() { if (!committed) { auto p = owner.m_Publication.BeginPublication();
                    (void)owner.m_Pipelines.Destroy(p, handle); owner.m_Pipelines.Collect(p); } }
            } rollback{*this, pipelineHandle};
            PipelineView pipeline;
            {
                auto access = m_Publication.BeginFrame();
                auto found = m_Pipelines.Acquire(access, pipelineHandle);
                if (!found) return std::unexpected(SceneResourceError{"built-in pipeline lease", found.error()});
                pipeline = *found;
            }
            std::array<MaterialTextureSlotDecl, std::size(MaterialTextureNames)> storage;
            auto slots = std::span(storage).first(extended ? storage.size() : storage.size() - 1);
            for (std::size_t i = 0; i < slots.size(); ++i) slots[i] = {MaterialTextureNames[i], false, {}};
            const bool depth = desc.kind == MaterialKind::Standard || desc.kind == MaterialKind::Masked;
            auto materialTemplate = MaterialTemplate::Create({pipeline, parameters, slots, depth, depth});
            if (!materialTemplate) return std::unexpected(SceneResourceError{"built-in template", materialTemplate.error()});
            // Reserve role metadata before publishing a template that refers to it.
            m_Roles.reserve(m_Roles.size() + 1);
            {
                auto publication = m_Publication.BeginPublication();
                auto published = m_Templates.Create(publication, std::move(*materialTemplate));
                if (!published) return std::unexpected(SceneResourceError{"built-in template", published.error()});
                declaration = *published;
            }
            m_Roles.push_back({pipelineHandle, kind, 1.f, 1.f, true});
            m_BuiltinMaterials[m_MaterialWork.templates++] = {desc.kind, desc.doubleSided, desc.blend, declaration, extended};
            rollback.committed = true;
        }
        MaterialTemplateView view;
        {
            auto access = m_Publication.BeginFrame();
            auto found = m_Templates.Acquire(access, declaration);
            if (!found) return std::unexpected(SceneResourceError{"built-in template lease", found.error()});
            view = *found;
        }
        auto instance = MaterialInstance::Create(view);
        if (!instance) return std::unexpected(SceneResourceError{"built-in instance", instance.error()});
        const auto values = AuthoredParameters(desc);
        for (const auto& parameter : Schema(values, extended))
            if (auto set = instance->SetParameter(parameter.name, parameter.defaultValue); !set)
                return std::unexpected(SceneResourceError{"material parameter", set.error()});
        for (std::size_t i = 0; i < desc.textures.size(); ++i)
            if (desc.textures[i])
                if (auto set = instance->SetTexture(MaterialTextureNames[i], *desc.textures[i]); !set)
                    return std::unexpected(SceneResourceError{"material binding", set.error()});
        return std::move(*instance);
    }

    std::expected<MaterialHandle, SceneResourceError> SceneRenderResources::NeutralPreviewMaterial()
    {
        if (!m_NeutralPreview) {
            MaterialAuthoringDesc paint;
            paint.baseColor = {.38f, .38f, .38f, 1.f};
            paint.roughness = .78f;
            paint.normalStrength = 0.f; // Flat tangent-space normal. Keep the original mesh normals.
            paint.doubleSided = true;
            auto ready = PrepareMaterialPrograms(paint);
            if (!ready) return std::unexpected(ready.error());
            if (!*ready) return MaterialHandle{};
            auto handle = CreateMaterial(paint);
            if (!handle) return std::unexpected(handle.error());
            m_NeutralPreview = *handle;
        }
        return m_NeutralPreview;
    }

    std::expected<MaterialHandle, SceneResourceError>
    SceneRenderResources::CreateMaterial(const MaterialAuthoringDesc& desc)
    {
        auto candidate = PrepareMaterial(desc);
        if (!candidate) return std::unexpected(candidate.error());
        auto publication = m_Publication.BeginPublication();
        auto result = m_Materials.Create(publication, std::move(*candidate));
        if (!result) return std::unexpected(SceneResourceError{"material creation", result.error()});
        ++m_MaterialWork.publications;
        return *result;
    }

    std::expected<MaterialAuthoringDesc, SceneResourceError>
    SceneRenderResources::DescribeMaterial(MaterialHandle handle) const
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"material description", SceneResourceCode::PublicationBusy});
        auto access = m_Publication.BeginFrame();
        auto found = m_Materials.Acquire(access, handle);
        if (!found) return std::unexpected(SceneResourceError{"material lookup", found.error()});
        const auto& source = **found;
        const BuiltinMaterial* builtin = nullptr;
        for (std::size_t i = 0; i < m_MaterialWork.templates; ++i)
            if (m_BuiltinMaterials[i].declaration == source.Template()) builtin = &m_BuiltinMaterials[i];
        if (!builtin) return MaterialFailure("typed description requires a built-in material");
        MaterialAuthoringDesc d;
        d.kind = builtin->kind; d.doubleSided = builtin->doubleSided; d.blend = builtin->blend;
        std::int32_t mapping = 0, convention = 0;
        if (!ReadParameter(source, "baseColor", d.baseColor) || !ReadParameter(source, "metallicFactor", d.metallic) ||
            !ReadParameter(source, "roughnessScale", d.roughness) || !ReadParameter(source, "normalStrength", d.normalStrength) ||
            !ReadParameter(source, "aoStrength", d.aoStrength) || !ReadParameter(source, "emissive", d.emissive) ||
            !ReadParameter(source, "metalness", d.dielectricReflectance) || !ReadParameter(source, "materialOpacity", d.opacity) ||
            !ReadParameter(source, "materialCutoff", d.alphaCutoff) || !ReadParameter(source, "u_tiling", d.uvTiling) ||
            !ReadParameter(source, "mappingMode", mapping) || !ReadParameter(source, "normalConvention", convention) ||
            !ReadParameter(source, "projectionScale", d.projectionScale.value) || !ReadParameter(source, "projectionSharpness", d.blendSharpness.value))
            return MaterialFailure("built-in instance schema mismatch");
        d.mapping = static_cast<TextureMappingMode>(mapping);
        d.normalConvention = static_cast<NormalMapConvention>(convention);
        if (builtin->extendedPbr) {
            std::uint32_t channels{};
            if (!ReadParameter(source, "materialChannels", channels)) return MaterialFailure("scalar channel schema");
            std::array<float,4> color{},finish{};
            std::array<float,2> sheet{};
            if (!ReadParameter(source,"workingColor",color) || !ReadParameter(source,"workingFinish",finish) ||
                !ReadParameter(source,"workingSheet",sheet)) return MaterialFailure("surface response schema");
            if (sheet[0]!=0) d.response=SurfaceResponse{{color[0],color[1],color[2]},color[3],
                                                        finish[0],finish[1],finish[2],finish[3],sheet[1]};
            d.useMeshTangents=(channels & (1u<<6))!=0;
            for (std::size_t i = 0; i < d.scalarChannels.size(); ++i)
                d.scalarChannels[i] = static_cast<std::uint8_t>((channels >> (2*i)) & 3);
        }
        const auto slots = source.Declaration()->Textures();
        for (std::size_t i = 0; i < slots.size(); ++i)
            for (std::size_t j = 0; j < d.textures.size(); ++j)
                if (slots[i].declaration.name == MaterialTextureNames[j]) d.textures[j] = source.Textures()[i];
        return d;
    }

    std::expected<bool, SceneResourceError>
    SceneRenderResources::EditMaterial(MaterialHandle handle, const MaterialAuthoringDesc& desc)
    {
        auto previous = DescribeMaterial(handle);
        if (!previous) return std::unexpected(previous.error());
        if (auto valid = PrepareMaterialTextures(desc); !valid) return std::unexpected(valid.error());
        if (*previous == desc) return false;
        auto candidate = PrepareMaterialEdit(handle, desc);
        if (!candidate) return std::unexpected(candidate.error());
        auto publication = m_Publication.BeginPublication();
        auto result = m_Materials.Replace(publication, handle, std::move(*candidate));
        if (!result) return std::unexpected(SceneResourceError{"material edit publication", result.error()});
        m_Materials.Collect(publication);
        ++m_MaterialWork.publications;
        return true;
    }

    std::expected<MaterialInstance, SceneResourceError>
    SceneRenderResources::PrepareMaterialEdit(MaterialHandle handle, const MaterialAuthoringDesc& desc)
    {
        auto candidate = PrepareMaterial(desc);
        if (!candidate) return std::unexpected(candidate.error());
        // Keep the existing authored revision counter for same-template edits.
        {
            auto access = m_Publication.BeginFrame();
            auto old = m_Materials.Acquire(access, handle);
            if (!old) return std::unexpected(SceneResourceError{"material edit lookup", old.error()});
            if ((*old)->Template() == candidate->Template())
            {
                auto revised = **old;
                const bool extended = UsesExtendedPbr(desc);
                const auto values = AuthoredParameters(desc);
                for (const auto& p : Schema(values, extended))
                    if (auto set = revised.SetParameter(p.name, p.defaultValue); !set)
                        return std::unexpected(SceneResourceError{"material edit parameter", set.error()});
                const auto slotCount = extended ? desc.textures.size() : desc.textures.size() - 1;
                for (std::size_t i = 0; i < slotCount; ++i)
                {
                    auto set = desc.textures[i] ? revised.SetTexture(MaterialTextureNames[i], *desc.textures[i]) :
                        revised.ResetTexture(MaterialTextureNames[i]);
                    if (!set) return std::unexpected(SceneResourceError{"material edit binding", set.error()});
                }
                *candidate = std::move(revised);
            }
        }
        return candidate;
    }

    std::expected<void, SceneResourceError> SceneRenderResources::ReplaceProjectMaterials(
        std::span<const std::pair<MaterialHandle, MaterialAuthoringDesc>> changes)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"asset reload", SceneResourceCode::PublicationBusy});
        std::vector<MaterialInstanceRegistry::PreparedVersion> pending;
        pending.reserve(changes.size());
        for (const auto& [handle, desc] : changes)
        {
            if (std::ranges::any_of(pending, [&](const auto& p) { return p.View().Identity() == handle; }))
                return std::unexpected(SceneResourceError{"duplicate material replacement", Asset::RegistryError::InvalidHandle});
            auto previous = DescribeMaterial(handle);
            if (!previous) return std::unexpected(previous.error());
            if (auto valid = PrepareMaterialTextures(desc); !valid) return std::unexpected(valid.error());
            if (*previous == desc) continue;
            auto candidate = PrepareMaterialEdit(handle, desc);
            if (!candidate) return std::unexpected(candidate.error());
            auto publication = m_Publication.BeginPublication();
            auto prepared = m_Materials.PrepareReplace(publication, handle, std::move(*candidate));
            if (!prepared) return std::unexpected(SceneResourceError{"prepare asset reload", prepared.error()});
            pending.push_back(std::move(*prepared));
        }
        // The same version and retirement contract as shader replacement.
        // All allocation and validation precede the first visible change.
        auto publication = m_Publication.BeginPublication();
        for (const auto& item : pending)
            if (!m_Materials.CanCommit(publication, item))
                return std::unexpected(SceneResourceError{"stale material replacement", Asset::RegistryError::Busy});
        for (auto& item : pending) m_Materials.CommitPrepared(publication, std::move(item));
        m_Materials.Collect(publication);
        m_MaterialWork.publications += pending.size();
        return {};
    }

    std::expected<bool, SceneResourceError> SceneRenderResources::SetMaterialTexture(
        MaterialHandle handle, MaterialTextureSemantic semantic, std::optional<MaterialTextureValue> value)
    {
        if (semantic < MaterialTextureSemantic::BaseColor || semantic > MaterialTextureSemantic::Emissive)
            return MaterialFailure("material texture semantic");
        auto desc = DescribeMaterial(handle);
        if (!desc) return std::unexpected(desc.error());
        desc->textures[static_cast<std::size_t>(semantic)] = value;
        return EditMaterial(handle, *desc);
    }

    std::expected<MaterialHandle, SceneResourceError> SceneRenderResources::CloneMaterial(MaterialHandle handle)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"material Clone", SceneResourceCode::PublicationBusy});
        std::optional<MaterialInstance> candidate;
        {
            auto access = m_Publication.BeginFrame();
            auto source = m_Materials.Acquire(access, handle);
            if (!source) return std::unexpected(SceneResourceError{"material Clone source", source.error()});
            // Validate source bindings without shader creation, texture upload or publication.
            auto resolved = PreparedMaterialBinding::Prepare(*source, access, *m_Bindings);
            if (!resolved) return MaterialFailure("material Clone source bindings");
            candidate = **source;
        }
        auto publication = m_Publication.BeginPublication();
        auto result = m_Materials.Create(publication, std::move(*candidate));
        if (!result) return std::unexpected(SceneResourceError{"material Clone publication", result.error()});
        ++m_MaterialWork.clones; ++m_MaterialWork.publications;
        return *result;
    }

    std::expected<bool,SceneResourceError> SceneRenderResources::PrepareLocalProbeReceivers(IndirectReceiver kind, bool incremental)
    {
        return PrepareReceivers(kind, incremental, true);
    }

    std::expected<bool,SceneResourceError> SceneRenderResources::PrepareReceivers(IndirectReceiver kind, bool incremental, bool primary)
    {
        const auto field=static_cast<size_t>(kind);
        if(m_LocalProbeReady[field])return true;
        if(UsesDirectionalLightmap(kind)){
            // A mixed map needs plain sparse programs for its ordinary draws.
            const auto fallback=WithDirectionalLightmap(kind,UsesLightmapCells(kind),true);
            if(!m_LocalProbeReady[static_cast<size_t>(fallback)]){
                auto ready=PrepareReceivers(fallback,incremental,false);
                if(!ready)return std::unexpected(ready.error());
                return false;
            }
        }
        auto& receivers=m_LocalProbeReceivers[field];
        if(!receivers){
            GLint fragments{},combined{};
            glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&fragments);
            glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&combined);
            const bool depthAtlas=UsesReflectionDepth(kind);
            const bool lightmap=UsesDirectionalLightmap(kind);
            if(fragments<(depthAtlas?22:21)+int(lightmap) || combined<(lightmap?26:depthAtlas?25:24))
                return std::unexpected(SceneResourceError{"local lighting texture units",SceneResourceCode::UnsupportedShape});
            receivers=std::make_unique<std::array<LocalProbeReceiver,3>>();
        }
        const std::array programs{m_OpaqueLitProgram,m_BuiltinPrograms[0],m_BuiltinPrograms[3]};
        for(size_t i=0;i<programs.size();++i){
            if(!programs[i])continue;
            auto& receiver=(*receivers)[i];
            const bool opaque=i==0;
            // Unmapped cutouts have no baked address. Their optional second
            // program is only for read-only replay, never for direct drawing.
            const auto* compact=SDL_getenv("GENGINE_COMPACT_VISIBILITY");
            const bool replay=!opaque && !UsesDirectionalLightmap(kind) &&
                (m_PreferCompact || (compact && std::string_view(compact)=="1"));
            const bool sparse=LayoutOf(kind)==LightmapLayout::SurfaceSparse;
            const bool disk=sparse || (opaque && m_HasResponseMaterials && m_OpaqueLitExtended &&
                                       SceneShaderRecipe::IndexedSurfaceProfile(kind));
            const bool paired=opaque || sparse || replay;
            const bool linked=receiver.materialProgram==programs[i] && receiver.shader.IsLinked();
            const bool needsProfile=linked && paired && !Asset::ShaderBackendAccess::ProfileReceiver(receiver.shader);
            const bool needsSun=linked && disk && !needsProfile &&
                !Asset::ShaderBackendAccess::ProfileReceiver(receiver.shader,true);
            if(linked && !needsProfile && !needsSun)continue;
            const auto defaults=AuthoredParameters(MaterialAuthoringDesc{});
            const auto parameters=Schema(defaults,opaque?m_OpaqueLitExtended:i==2);
            SceneShaderRecipe recipe(SceneMaterialKind::Lit,parameters,opaque?MaterialKind::Standard:MaterialKind::Masked,true,kind);
            recipe.replayMask=needsProfile && replay;
            const Asset::ShaderVariantKey variant{needsSun?2u:needsProfile && !replay?1u:0u};
            if (incremental && PublishedShaders())
            {
                std::vector<SceneShaders::Recipe> requests;
                requests.push_back(SceneShaders::SurfaceRecipe(recipe, variant));
                if (paired && !linked && !replay) requests.push_back(SceneShaders::SurfaceRecipe(recipe, {1}));
                if (replay && !linked) {
                    auto mask = recipe;
                    mask.replayMask = true;
                    requests.push_back(SceneShaders::SurfaceRecipe(mask, {}));
                }
                if (disk && !linked) requests.push_back(SceneShaders::SurfaceRecipe(recipe, {2}));
                for (auto& request : requests) request.primary &= primary;
                auto ready = SceneShaders::Prepare(requests);
                if (!ready) return std::unexpected(SceneResourceError{"probe receiver", ready.error()});
                if (!*ready) return false;
            }
            auto desc=DescribeSceneProgram(recipe);
            if(!desc)return std::unexpected(desc.error());
            auto compiled=CompileProgram(*desc,variant,nullptr,{},&recipe);
            if(!compiled)return std::unexpected(compiled.error());
            if(needsProfile || needsSun)
                Asset::ShaderBackendAccess::SetProfileReceiver(receiver.shader,std::move(compiled->shader),needsSun);
            else receiver={programs[i],std::move(compiled->shader)};
            return false;
        }
        m_LocalProbeReady[field]=true;
        return true;
    }

    std::expected<SceneRenderResources::CompiledProgram, SceneResourceError>
    SceneRenderResources::CompileProgram(const Asset::ShaderDescription& description,
                                        Asset::ShaderVariantKey variant, const MaterialShaderDescription* material,
                                        std::optional<unsigned> surfaceSlot, const SceneShaderRecipe* recipe)
    {
        using namespace Asset;
        const auto failure = [](ShaderErrorCode code, std::string source, std::string log) {
            return std::unexpected(SceneResourceError{"shader interface", ShaderError{code, {}, std::move(source), std::move(log)}});
        };
        auto selected = description.Select(variant);
        if (!selected) return std::unexpected(SceneResourceError{"shader variant", selected.error()});
        ++m_ShaderWork.cacheMisses;
        CachedProgram entry;
        entry.custom = material != nullptr;
        entry.identity = std::make_shared<std::string>((*selected)->identity);
        entry.bindings.assign(description.Bindings().begin(), description.Bindings().end());
        Manager::ShaderManager::SurfaceProgram* resident = nullptr;
        if (surfaceSlot)
        {
            auto manager = Manager::ShaderManager::Current();
            if (!manager) return std::unexpected(SceneResourceError{"surface program owner", manager.error()});
            resident = &(*manager)->m_SurfacePrograms.at(*surfaceSlot);
        }
        const bool reuse = resident && resident->identity && *resident->identity == *entry.identity;
        if (reuse) entry.identity = resident->identity;
        const bool tracked = PublishedShaders() && (recipe || material);
        SceneShaders::Recipe request;
        if (material) request = SceneShaders::CustomRecipe(*material, **selected);
        else if (tracked) request = SceneShaders::SurfaceRecipe(*recipe, variant);
        if (material && material->FileBacked())
        {
            try
            {
                if (!SceneShaders::CurrentDescription(request, **selected))
                    return failure(ShaderErrorCode::InvalidState, request.label, "Refresh the custom shader description");
            }
            catch (const std::exception& e) { return failure(ShaderErrorCode::FileRead, request.label, e.what()); }
        }
        auto available = tracked ? editorShaders->Take(request, **selected, &entry.identity, &entry.authored, &entry.packed)
                                 : std::optional<Shader>{};
        const auto compile = [&](const ShaderVariantSource& source, std::string_view family) -> ShaderCreationResult {
            if (const auto* inputs = PublishedShaders())
            {
                auto dependencies = std::string(family) + SceneShaders::Dependencies(request, *inputs);
                Log::GetCoreLogger()->info("Shader on demand {} {}", request.label, family);
                return SceneShaders::Link(source, dependencies, editorShaders->cache, editorShaders->initial);
            }
            std::vector<ShaderSource> stages;
            for (const auto& stage : source.stages) stages.push_back({stage.type, stage.source, stage.label});
            return CreateShaderProgram(stages);
        };
        std::optional<ShaderVariantSource> packed;
        SceneShaders::AuthoredInterface authored;
        if (material && !available)
        {
            // Check the authored types before the adapter removes uniforms.
            auto source = compile(**selected, "authored");
            if (!source) return std::unexpected(SceneResourceError{"authored shader", source.error()});
            auto inspected = SceneShaders::InspectAuthored(*source, **selected, description.Bindings());
            if (!inspected) return std::unexpected(SceneResourceError{"authored reflection", inspected.error()});
            authored = std::move(*inspected);
            entry.authored = authored.resources;
            packed.emplace(**selected);
            try { request.materialPack(*packed); }
            catch (const std::exception& e) { return failure(ShaderErrorCode::Validation, request.label, e.what()); }
            m_ShaderWork.packingPasses += packed->stages.size();
        }
        ShaderCreationResult shader = reuse ? ShaderCreationResult{ShaderBackendAccess::ShareLinked(resident->shader)}
            : available ? ShaderCreationResult{std::move(*available)} : packed ? compile(*packed, "material") : compile(**selected, "");
        if (!shader) return std::unexpected(SceneResourceError{"packed shader", shader.error()});
        if (!available)
        {
            auto reflection = request.inspectPacked ? request.inspectPacked(*shader) :
                InspectPacked(*shader,false,{},recipe?recipe->SurfaceBlocks():0,variant.value==1 || variant.value==2,
                              recipe && LayoutOf(recipe->receiver)==LightmapLayout::MixedSurface);
            if (!reflection) return std::unexpected(SceneResourceError{"packed reflection", reflection.error()});
            entry.packed = std::move(*reflection);
        }
        if (!reuse && surfaceSlot == 0u && description.VariantCount() == 2 && !ShaderBackendAccess::ProfileReceiver(*shader))
        {
            auto profile = CompileProgram(description, {1}, nullptr, 2u, recipe);
            if (!profile) return std::unexpected(profile.error());
            ShaderBackendAccess::SetProfileReceiver(*shader, std::move(profile->shader));
        }
        if (tracked && !available && !reuse)
            editorShaders->Track(std::move(request), packed ? *packed : **selected, *shader, entry.identity,
                                 std::move(authored), entry.packed);
        if (resident && !reuse)
            *resident = {entry.identity, ShaderBackendAccess::ShareLinked(*shader)};
        return CompiledProgram{std::move(*shader), std::move(entry)};
    }

    std::expected<Asset::ShaderProgramHandle, SceneResourceError>
    SceneRenderResources::CacheProgram(const Asset::ShaderDescription& description,
                                      Asset::ShaderVariantKey variant, const MaterialShaderDescription* material,
                                      std::optional<unsigned> surfaceSlot, const SceneShaderRecipe* recipe)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"shader cache", SceneResourceCode::PublicationBusy});
        auto selected = description.Select(variant);
        if (!selected) return std::unexpected(SceneResourceError{"shader variant", selected.error()});
        for (std::size_t i = 0; i < m_ShaderWork.programs; ++i)
            if (m_ProgramCache[i].custom == (material != nullptr) && *m_ProgramCache[i].identity == (*selected)->identity)
            {
                ++m_ShaderWork.cacheHits;
                return m_ProgramCache[i].handle;
            }
        if (m_ShaderWork.programs == m_ProgramCache.size())
            return std::unexpected(SceneResourceError{"shader cache", Asset::ShaderError{Asset::ShaderErrorCode::Capacity, {}, {}, "Scene shader cache has 64 entries"}});
        auto compiled = CompileProgram(description, variant, material, surfaceSlot, recipe);
        if (!compiled) return std::unexpected(compiled.error());
        auto publication = m_Publication.BeginPublication();
        auto handle = m_Programs.Create(publication, std::move(compiled->shader));
        if (!handle) return std::unexpected(SceneResourceError{"cached program publication", handle.error()});
        compiled->cache.handle = *handle;
        m_ProgramCache[m_ShaderWork.programs++] = std::move(compiled->cache);
        return *handle;
    }

    void SceneRenderResources::CollectReloadVersions()
    {
        auto access = m_Publication.BeginPublication();
        m_Materials.Collect(access);
        m_Templates.Collect(access);
        m_Pipelines.Collect(access);
        m_Programs.Collect(access);
    }

    std::expected<bool, SceneResourceError> SceneRenderResources::SetMaterialParameter(
        MaterialHandle handle, std::string_view name, MaterialParameterValue value)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"material parameter", SceneResourceCode::PublicationBusy});
        std::optional<MaterialInstance> candidate;
        {
            auto access = m_Publication.BeginFrame();
            auto source = m_Materials.Acquire(access, handle);
            if (!source) return std::unexpected(SceneResourceError{"material parameter source", source.error()});
            candidate = **source;
            auto edited = candidate->SetParameter(name, std::move(value));
            if (!edited) return std::unexpected(SceneResourceError{"material parameter value", edited.error()});
            if (candidate->Revision() == (*source)->Revision()) return false;
        }
        auto publication = m_Publication.BeginPublication();
        auto result = m_Materials.Replace(publication, handle, std::move(*candidate));
        if (!result) return std::unexpected(SceneResourceError{"material parameter publication", result.error()});
        m_Materials.Collect(publication);
        ++m_MaterialWork.publications;
        return true;
    }

    std::expected<ShaderReloadTicket, SceneResourceError>
    SceneRenderResources::PrepareShaderReload(MaterialHandle target,
        const MaterialShaderDescription& description, Asset::ShaderVariantKey variant)
    {
        const auto failure = [](SceneResourceCode code, const char* detail) {
            return std::unexpected(SceneResourceError{detail, code});
        };
        if (!m_Publication.CanPublish()) return failure(SceneResourceCode::PublicationBusy, "prepare shader reload");
        if (m_Reload) return failure(SceneResourceCode::ReloadBusy, "one prepared shader reload per owner");
        struct Cleanup
        {
            SceneRenderResources& owner;
            bool prepared = false;
            ~Cleanup()
            {
                if (!prepared) owner.m_ReloadStatus.state = ShaderReloadState::Failed;
                owner.CollectReloadVersions();
            }
        } cleanup{*this};
        auto candidate = std::unique_ptr<PreparedReload>(new (std::nothrow) PreparedReload);
        if (!candidate) return failure(SceneResourceCode::Allocation, "shader reload candidate allocation");
        if (m_ReloadSerial == (std::numeric_limits<std::uint64_t>::max)())
            return failure(SceneResourceCode::ReloadStale, "shader reload ticket exhausted");
        candidate->ticket = {target, ++m_ReloadSerial};
        if (PublishedShaders()) candidate->sourceGeneration = editorShaders->status.generation;
        m_ReloadStatus = {ShaderReloadState::Failed, candidate->ticket};
        auto selected = description.Program().Select(variant);
        if (!selected) return std::unexpected(SceneResourceError{"reload variant", selected.error()});
        const CachedProgram* previousCache = nullptr;
        bool defaultsMatch = true;
        {
            auto access = m_Publication.BeginFrame();
            auto source = m_Materials.Acquire(access, target);
            if (!source) return std::unexpected(SceneResourceError{"reload target", source.error()});
            candidate->previousProgram = (*source)->Declaration()->State().Description().program;
            for (std::size_t i = 0; i < m_ShaderWork.programs; ++i)
                if (m_ProgramCache[i].handle == candidate->previousProgram && m_ProgramCache[i].custom)
                    previousCache = &m_ProgramCache[i];
            if (!previousCache) return failure(SceneResourceCode::InvalidMaterial, "reload requires a custom material");
            if (!std::ranges::equal(previousCache->bindings, description.Program().Bindings()))
                return failure(SceneResourceCode::ReloadSchema, "reload binding names/types/required semantics differ");
            m_Materials.Visit(access, [&](const MaterialInstanceView& member) {
                if (member->Declaration()->State().Description().program == candidate->previousProgram)
                    candidate->previous.push_back(member);
            });
            for (const auto& member : candidate->previous)
            {
                const auto& declaration = *member->Declaration();
                if (declaration.Parameters().size() != description.Parameters().size() ||
                    declaration.Textures().size() != description.Textures().size())
                    return failure(SceneResourceCode::ReloadSchema, "reload material schema size differs");
                for (std::size_t i = 0; i < description.Parameters().size(); ++i)
                {
                    const auto& a = declaration.Parameters()[i].declaration;
                    const auto& b = description.Parameters()[i];
                    if (a.name != b.name || a.type != b.type)
                        return failure(SceneResourceCode::ReloadSchema, "reload parameter schema differs");
                    defaultsMatch &= a == b;
                }
                for (std::size_t i = 0; i < description.Textures().size(); ++i)
                {
                    const auto& a = declaration.Textures()[i].declaration;
                    const auto& b = description.Textures()[i];
                    if (a.name != b.name || a.required != b.required)
                        return failure(SceneResourceCode::ReloadSchema, "reload texture schema differs");
                    defaultsMatch &= a == b;
                }
                if (!PreparedMaterialBinding::Prepare(member, access, *m_Bindings))
                    return failure(SceneResourceCode::InvalidMaterial, "reload source bindings are invalid");
            }
        }
        candidate->changed = *previousCache->identity != (*selected)->identity || !defaultsMatch;
        candidate->cacheCount = m_ShaderWork.programs;
        if (candidate->changed)
        {
            Asset::ShaderProgramHandle program;
            for (std::size_t i = 0; i < m_ShaderWork.programs; ++i)
                if (m_ProgramCache[i].custom && *m_ProgramCache[i].identity == (*selected)->identity)
                {
                    program = m_ProgramCache[i].handle;
                    ++m_ShaderWork.cacheHits;
                    break;
                }
            std::optional<CompiledProgram> compiled;
            if (!program)
            {
                if (m_ShaderWork.programs == m_ProgramCache.size())
                    return std::unexpected(SceneResourceError{"reload shader cache", Asset::ShaderError{
                        Asset::ShaderErrorCode::Capacity, {}, {}, "Scene shader cache has 64 entries"}});
                auto result = CompileProgram(description.Program(), variant, &description);
                if (!result) return std::unexpected(result.error());
                compiled.emplace(std::move(*result));
            }
            auto publication = m_Publication.BeginPublication();
            if (compiled)
            {
                auto prepared = m_Programs.PrepareCreate(publication, std::move(compiled->shader));
                if (!prepared) return std::unexpected(SceneResourceError{"reload program preparation", prepared.error()});
                program = prepared->View().Identity();
                candidate->program = std::move(*prepared);
                candidate->cache = std::move(compiled->cache);
                candidate->cache.handle = program;
                candidate->newProgram = true;
            }
            for (const auto& member : candidate->previous)
            {
                const auto& old = member->Declaration();
                auto pipeline = std::find_if(candidate->pipelines.begin(), candidate->pipelines.end(),
                    [&](const auto& item) { return item.View().Identity() == old->Pipeline(); });
                if (pipeline == candidate->pipelines.end())
                {
                    auto desc = old->State().Description();
                    desc.program = program;
                    desc.programRevision = 1; // Immutable cached programs are created once, never relabelled/replaced.
                    auto state = PipelineState::Create(desc);
                    if (!state) return std::unexpected(SceneResourceError{"reload pipeline", state.error()});
                    auto prepared = m_Pipelines.PrepareReplace(publication, old->Pipeline(), std::move(*state));
                    if (!prepared) return std::unexpected(SceneResourceError{"reload pipeline preparation", prepared.error()});
                    if (prepared->View().Revision() - 1 != old->PipelineRevision())
                        return failure(SceneResourceCode::ReloadStale, "reload pipeline changed outside material graph");
                    candidate->pipelines.push_back(std::move(*prepared));
                    pipeline = std::prev(candidate->pipelines.end());
                }
                if (pipeline->View().Revision() - 1 != old->PipelineRevision())
                    return failure(SceneResourceCode::ReloadStale, "reload group has mixed pipeline versions");
                auto declaration = std::find_if(candidate->templates.begin(), candidate->templates.end(),
                    [&](const auto& item) { return item.View().Identity() == member->Template(); });
                if (declaration == candidate->templates.end())
                {
                    auto value = MaterialTemplate::Create({pipeline->View(), description.Parameters(), description.Textures(),
                        old->Key().castsShadow, old->Key().depthPass});
                    if (!value) return std::unexpected(SceneResourceError{"reload template", value.error()});
                    auto prepared = m_Templates.PrepareReplace(publication, member->Template(), std::move(*value));
                    if (!prepared) return std::unexpected(SceneResourceError{"reload template preparation", prepared.error()});
                    if (prepared->View().Revision() - 1 != member->TemplateRevision())
                        return failure(SceneResourceCode::ReloadStale, "reload declaration changed outside material graph");
                    candidate->templates.push_back(std::move(*prepared));
                    declaration = std::prev(candidate->templates.end());
                }
                if (declaration->View().Revision() - 1 != member->TemplateRevision())
                    return failure(SceneResourceCode::ReloadStale, "reload group has mixed declaration versions");
                auto instance = member->WithDeclaration(declaration->View());
                if (!instance) return std::unexpected(SceneResourceError{"reload instance rebind", instance.error()});
                auto prepared = m_Materials.PrepareReplace(publication, member.Identity(), std::move(*instance));
                if (!prepared) return std::unexpected(SceneResourceError{"reload instance preparation", prepared.error()});
                candidate->materials.push_back(std::move(*prepared));
            }
        }
        m_ReloadStatus = {ShaderReloadState::Prepared, candidate->ticket, candidate->previous.size(), candidate->changed};
        m_Reload = std::move(candidate);
        cleanup.prepared = true;
        return m_ReloadStatus.ticket;
    }

    std::expected<ShaderReloadStatus, SceneResourceError>
    SceneRenderResources::CommitShaderReload(ShaderReloadTicket ticket)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"commit shader reload", SceneResourceCode::PublicationBusy});
        if (!m_Reload || m_Reload->ticket != ticket)
            return std::unexpected(SceneResourceError{"reload ticket is not pending",
                m_ReloadStatus.ticket == ticket && m_ReloadStatus.state == ShaderReloadState::Cancelled ?
                SceneResourceCode::ReloadCancelled : SceneResourceCode::ReloadStale});
        // Consume exactly once; this guard retires discarded candidates after all
        // local leases and the publication/read token have ended, including unwind.
        struct Cleanup
        {
            SceneRenderResources& owner;
            ~Cleanup() { owner.m_Reload.reset(); owner.CollectReloadVersions(); }
        } cleanup{*this};
        auto& candidate = *m_Reload;
        m_ReloadStatus.state = ShaderReloadState::Stale;
        if (PublishedShaders() && editorShaders->status.generation != candidate.sourceGeneration)
            return std::unexpected(SceneResourceError{"shader sources changed during material preparation", SceneResourceCode::ReloadStale});
        bool matches = true;
        std::size_t count = 0;
        {
            auto access = m_Publication.BeginFrame();
            m_Materials.Visit(access, [&](const MaterialInstanceView& member) {
                if (member->Declaration()->State().Description().program != candidate.previousProgram) return;
                const auto found = std::find_if(candidate.previous.begin(), candidate.previous.end(),
                    [&](const auto& old) { return old.Identity() == member.Identity() && old.Revision() == member.Revision(); });
                matches &= found != candidate.previous.end();
                ++count;
                matches &= bool(PreparedMaterialBinding::Prepare(member, access, *m_Bindings));
            });
        }
        if (!matches || count != candidate.previous.size())
            return std::unexpected(SceneResourceError{"reload dependent group changed", SceneResourceCode::ReloadStale});
        auto publication = m_Publication.BeginPublication();
        if (candidate.newProgram && (candidate.cacheCount != m_ShaderWork.programs || !m_Programs.CanCommit(publication, candidate.program)))
            return std::unexpected(SceneResourceError{"reload program preparation is stale", SceneResourceCode::ReloadStale});
        for (const auto& item : candidate.pipelines) matches &= m_Pipelines.CanCommit(publication, item);
        for (const auto& item : candidate.templates) matches &= m_Templates.CanCommit(publication, item);
        for (const auto& item : candidate.materials) matches &= m_Materials.CanCommit(publication, item);
        if (!matches) return std::unexpected(SceneResourceError{"reload dependent version changed", SceneResourceCode::ReloadStale});
        // All fallible work is complete. No callbacks or allocations below.
        if (candidate.newProgram) m_Programs.CommitPrepared(publication, std::move(candidate.program));
        for (auto& item : candidate.pipelines) m_Pipelines.CommitPrepared(publication, std::move(item));
        for (auto& item : candidate.templates) m_Templates.CommitPrepared(publication, std::move(item));
        for (auto& item : candidate.materials) m_Materials.CommitPrepared(publication, std::move(item));
        if (candidate.newProgram) m_ProgramCache[m_ShaderWork.programs++] = std::move(candidate.cache);
        if (candidate.changed) m_MaterialWork.publications += candidate.previous.size();
        m_ReloadStatus.state = ShaderReloadState::Applied;
        return m_ReloadStatus;
    }

    std::expected<void, SceneResourceError> SceneRenderResources::CancelShaderReload(ShaderReloadTicket ticket)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(SceneResourceError{"cancel shader reload", SceneResourceCode::PublicationBusy});
        if (!m_Reload || m_Reload->ticket != ticket)
            return std::unexpected(SceneResourceError{"cancel ticket is not pending", SceneResourceCode::ReloadStale});
        m_Reload.reset();
        CollectReloadVersions();
        m_ReloadStatus.state = ShaderReloadState::Cancelled;
        return {};
    }

    std::expected<ShaderReloadStatus, SceneResourceError> SceneRenderResources::ReloadShader(
        MaterialHandle target, const MaterialShaderDescription& description, Asset::ShaderVariantKey variant)
    {
        auto ticket = PrepareShaderReload(target, description, variant);
        if (!ticket) return std::unexpected(ticket.error());
        return CommitShaderReload(*ticket);
    }

    std::expected<std::span<const Asset::ShaderReflection>, SceneResourceError>
    SceneRenderResources::ShaderInterface(const MaterialShaderDescription& description, Asset::ShaderVariantKey variant) const
    {
        auto selected = description.Program().Select(variant);
        if (!selected) return std::unexpected(SceneResourceError{"shader variant", selected.error()});
        for (std::size_t i = 0; i < m_ShaderWork.programs; ++i)
            if (m_ProgramCache[i].custom && *m_ProgramCache[i].identity == (*selected)->identity)
                return std::span<const Asset::ShaderReflection>(m_ProgramCache[i].authored);
        return std::unexpected(SceneResourceError{"shader interface not created", SceneResourceCode::InvalidMaterial});
    }

    std::expected<MaterialHandle, SceneResourceError>
    SceneRenderResources::CreateMaterial(const MaterialShaderDescription& shader, Asset::ShaderVariantKey variant)
    {
        SceneMaterialDesc desc;
        desc.kind = SceneMaterialKind::Unlit; desc.parameters = shader.Parameters();
        return PublishMaterial(desc, &shader, variant);
    }

    std::expected<Asset::MaterialInstanceHandle, SceneResourceError>
    SceneRenderResources::PublishMaterial(const SceneMaterialDesc& desc)
    { return PublishMaterial(desc, nullptr, {}); }

    std::expected<MaterialHandle, SceneResourceError>
    SceneRenderResources::PublishMaterial(const SceneMaterialDesc& desc, const MaterialShaderDescription* custom,
                                        Asset::ShaderVariantKey variant)
    {
        if (!m_Publication.CanPublish())
            return std::unexpected(
                SceneResourceError{"material publication", SceneResourceCode::PublicationBusy});
        if (desc.kind < SceneMaterialKind::Lit || desc.kind > (custom ? SceneMaterialKind::Unlit : SceneMaterialKind::Sky) ||
            !std::isfinite(desc.lineWidth) || desc.lineWidth <= 0 || !std::isfinite(desc.opacity) ||
            desc.opacity < 0 || desc.opacity > 1 ||
            (desc.kind != SceneMaterialKind::Lit && desc.alpha != AlphaMode::Opaque))
            return std::unexpected(
                SceneResourceError{"material description", SceneResourceCode::InvalidMaterial});
        std::optional<Asset::ShaderDescription> standard;
        std::optional<SceneShaderRecipe> recipe;
        if (!custom)
        {
            recipe.emplace(desc.kind, desc.parameters);
            auto description = DescribeSceneProgram(*recipe);
            if (!description) return std::unexpected(description.error());
            standard = std::move(*description);
        }
        auto program = CacheProgram(custom ? custom->Program() : *standard, variant, custom, {}, recipe ? &*recipe : nullptr);
        if (!program) return std::unexpected(program.error());
        // Every failure (including standard container unwinding) retires only this
        // transaction's versions. Dependent local leases end before rollback runs.
        struct Rollback
        {
            SceneRenderResources& owner;
            Asset::PipelineHandle pipeline;
            Asset::MaterialTemplateHandle declaration;
            Asset::MaterialInstanceHandle material;
            bool committed = false;
            ~Rollback()
            {
                if (committed)
                    return;
                auto access = owner.m_Publication.BeginPublication();
                if (material)
                    (void)owner.m_Materials.Destroy(access, material);
                owner.m_Materials.Collect(access);
                if (declaration)
                    (void)owner.m_Templates.Destroy(access, declaration);
                owner.m_Templates.Collect(access);
                if (pipeline)
                    (void)owner.m_Pipelines.Destroy(access, pipeline);
                owner.m_Pipelines.Collect(access);
            }
        } rollback{*this};
        {
            auto access = m_Publication.BeginPublication();
            const auto pipeline = DescribePipeline(desc, *program);
            auto state = PipelineState::Create(pipeline);
            if (!state)
                return std::unexpected(SceneResourceError{"pipeline", state.error()});
            auto handle = m_Pipelines.Create(access, std::move(*state));
            if (!handle)
                return std::unexpected(SceneResourceError{"pipeline publication", handle.error()});
            rollback.pipeline = *handle;
        }
        PipelineView pipeline;
        {
            auto access = m_Publication.BeginFrame();
            auto view = m_Pipelines.Acquire(access, rollback.pipeline);
            if (!view)
                return std::unexpected(SceneResourceError{"pipeline resolution", view.error()});
            pipeline = std::move(*view);
        }
        std::vector<MaterialTextureSlotDecl> textures;
        if (custom) textures.assign(custom->Textures().begin(), custom->Textures().end());
        else for (const auto& texture : desc.textures)
                textures.push_back({std::string(texture.name), true, texture.value});
        const bool shadow =
            desc.kind == SceneMaterialKind::Lit && desc.alpha != AlphaMode::Transparent;
        auto declaration =
            MaterialTemplate::Create({pipeline, desc.parameters, textures, shadow, shadow});
        if (!declaration)
            return std::unexpected(SceneResourceError{"material template", declaration.error()});
        if (auto valid = declaration->ValidateBindings({}); !valid)
            return std::unexpected(SceneResourceError{"material texture schema", valid.error()});
        {
            auto access = m_Publication.BeginPublication();
            auto handle = m_Templates.Create(access, std::move(*declaration));
            if (!handle)
                return std::unexpected(SceneResourceError{"template publication", handle.error()});
            rollback.declaration = *handle;
        }
        MaterialTemplateView view;
        {
            auto access = m_Publication.BeginFrame();
            auto acquired = m_Templates.Acquire(access, rollback.declaration);
            if (!acquired)
                return std::unexpected(SceneResourceError{"template resolution", acquired.error()});
            view = std::move(*acquired);
        }
        auto instance = MaterialInstance::Create(view);
        if (!instance)
            return std::unexpected(SceneResourceError{"material instance", instance.error()});
        // No allocation after instance publication can leave it without role metadata.
        m_Roles.reserve(m_Roles.size() + 1);
        {
            auto access = m_Publication.BeginPublication();
            auto handle = m_Materials.Create(access, std::move(*instance));
            if (!handle)
                return std::unexpected(SceneResourceError{"material publication", handle.error()});
            rollback.material = *handle;
        }
        m_Roles.push_back({rollback.pipeline, desc.kind, desc.lineWidth, desc.opacity});
        rollback.committed = true;
        return rollback.material;
    }
}
