#pragma once

// Private ABI for the existing immutable-frame submitter and its shader adapters.
#include "Renderer/SceneRenderResources.h"
#include "Renderer/FrameSubmission.h"
#include <algorithm>
#include <cstddef>
#include <regex>
#include <string>
#include <string_view>
#include <utility>

namespace GEngine::RenderBackend
{
    using MatrixWords = std::array<float,16>;
    using FloatLane = std::array<float,4>;
    struct alignas(16) PackedLight
    {
        FloatLane positionRange{}, directionOuterCos{}, radianceInnerCos{};
        // type + shadow intent + falloff modes, visibility layers, fade-start bits,
        // reserved shadow-table index (no independently owned maps in this ABI yet).
        std::array<std::uint32_t,4> meta{};
    };
    static_assert(std::is_standard_layout_v<PackedLight> && alignof(PackedLight)==16 && sizeof(PackedLight)==64);
    static_assert(offsetof(PackedLight,directionOuterCos)==16 && offsetof(PackedLight,radianceInnerCos)==32 && offsetof(PackedLight,meta)==48);
    inline constexpr unsigned LightRecordBinding=2, LightTileBinding=3;
    // Only live during shadow reduction and scene color. Keep Standard
    // inside OpenGL's minimum of eight storage binding points.
    inline constexpr unsigned SunBoundsBinding=5;
    inline constexpr const char* ViewLightBlock=R"(
#define GENGINE_VIEW_LIGHTS 1
layout(std430,binding=2) readonly buffer GEngineViewLights { GEngineLight geLightRecords[]; };
layout(std430,binding=3) readonly buffer GEngineLightAssignment {
    uvec4 geLightViewport; // physical origin and extent, bottom-left
    uvec4 geLightCounts;   // directional prefix, local count, tile columns, words per tile (zero = short list)
    uint geTileMasks[];
};
bool geLocalAssigned(uvec2 pixel,uint localIndex) {
    if(localIndex>=geLightCounts.y || any(lessThan(pixel,geLightViewport.xy)))return false;
    uvec2 relative=pixel-geLightViewport.xy;
    if(any(greaterThanEqual(relative,geLightViewport.zw)))return false;
    if(geLightCounts.w==0u)return true;
    uvec2 tile=relative/16u;
    uint address=(tile.y*geLightCounts.z+tile.x)*geLightCounts.w+localIndex/32u;
    return (geTileMasks[address] & (1u<<(localIndex%32u)))!=0u;
}
)";
    struct alignas(16) PackedInstance
    {
        MatrixWords model{};
        // Full shared identity: slot, generation low/high, domain low/high.
        // The separately encoded signed picking pixel is not an entity identity.
        // Independent color and shadow instance lists share the stride. Color uses
        // identity1.z for receiver layers and w for the selected authoring root.
        // Shadow lists use zw for caster masks.
        std::array<std::uint32_t,4> identity0{}, identity1{};
    };
    static_assert(sizeof(PackedInstance)==96 && offsetof(PackedInstance,identity0)==64
        && offsetof(PackedInstance,identity1)==80 && std::is_standard_layout_v<PackedInstance>);
    inline constexpr const char* InstanceBlock=R"(
struct GEngineInstance { mat4 model; uvec4 identity0; uvec4 identity1; };
layout(std430,binding=1) readonly buffer GEngineInstances { GEngineInstance geInstances[]; };
uniform bool geInstanced;
uniform uint geInstanceBase;
)";
    struct alignas(16) PackedFrame
    {
        MatrixWords view{}, projection{}, skyView{};
        std::array<MatrixWords,16> cascades{};
        std::array<MatrixWords,6> pointMatrices{};
        FloatLane viewPosition{}, lightDirection{}, lightPosition{}, pointColor{}, directionalColor{}, planes{};
        std::array<std::uint32_t,4> lights{};
        std::array<FloatLane,16> splits{};
        // Appended lanes preserve directional/point offsets. Position.w is range
        // (zero disables); direction.w/color.w are inner/outer cone cosines.
        FloatLane spotPosition{}, spotDirection{}, spotColor{};
        MatrixWords spotMatrix{};
        FloatLane spotShadow{};
        std::array<std::uint32_t,4> shadowOwners{UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX};
        std::array<MatrixWords,10> ownerCascades{};
        std::array<FloatLane,4> ownerVectors{},ownerFilters{};
        // A nibble maps an immutable light ordinal to a one-based per-view Spot
        // record. Zero means no admitted depth. Six records share three page bindings.
        std::array<std::array<std::uint32_t,4>,8> spotLookup{};
        struct alignas(16) SpotOwner {
            MatrixWords matrix{};
            FloatLane projection{},filter{};
            std::array<std::uint32_t,4> page{};
        };
        std::array<SpotOwner,MaxViewSpotShadows> spotOwners{};
        // UV/metre in XY, metres/depth in Z and normalised bias per diagonal texel in W.
        std::array<FloatLane,10> cascadeScales{};
        // A warp visits the same small light list repeatedly. Its std140 lanes
        // have the same representation as the immutable std430 light records.
        std::array<std::uint32_t,4> receiverCounts{};
        std::array<PackedLight,16> receiverLights{};
        std::array<std::uint32_t,4> ownerLayers{};
    };
    static_assert(std::is_standard_layout_v<PackedFrame> && alignof(PackedFrame)==16);
    static_assert(sizeof(MatrixWords)==64 && sizeof(FloatLane)==16);
    static_assert(offsetof(PackedFrame,cascades)==192 && offsetof(PackedFrame,pointMatrices)==1216);
    static_assert(offsetof(PackedFrame,viewPosition)==1600 && offsetof(PackedFrame,lights)==1696);
    static_assert(offsetof(PackedFrame,splits)==1712 && offsetof(PackedFrame,spotPosition)==1968
        && offsetof(PackedFrame,spotDirection)==1984 && offsetof(PackedFrame,spotColor)==2000 && offsetof(PackedFrame,spotMatrix)==2016 && offsetof(PackedFrame,spotShadow)==2080);
    static_assert(offsetof(PackedFrame,shadowOwners)==2096 && offsetof(PackedFrame,ownerCascades)==2112
        && offsetof(PackedFrame,ownerVectors)==2752 && offsetof(PackedFrame,ownerFilters)==2816
        && offsetof(PackedFrame,spotLookup)==2880 && offsetof(PackedFrame,spotOwners)==3008);
    static_assert(MaxViewSpotShadows==6 && MaxFrameLights<=256 && sizeof(PackedFrame::SpotOwner)==112
        && offsetof(PackedFrame::SpotOwner,filter)==80 && offsetof(PackedFrame::SpotOwner,page)==96
        && offsetof(PackedFrame,cascadeScales)==3680 && offsetof(PackedFrame,receiverCounts)==3840
        && offsetof(PackedFrame,receiverLights)==3856 && offsetof(PackedFrame,ownerLayers)==4880
        && sizeof(PackedFrame)==4896);

    inline constexpr const char* FrameBlock=R"(
struct GEngineSpotOwner { mat4 matrix; vec4 projection; vec4 filterSettings; uvec4 page; };
struct GEngineLight { vec4 positionRange; vec4 directionOuterCos; vec4 radianceInnerCos; uvec4 meta; };
layout(std140,binding=1) uniform GEngineFrame {
    mat4 geView, geProjection, geSkyView;
    mat4 geCascades[16], gePointMatrices[6];
    vec4 geViewPosition, geLightDirection, geLightPosition, gePointColor, geDirectionalColor, gePlanes;
    uvec4 geLights;
    vec4 geSplits[16];
    vec4 geSpotPosition, geSpotDirection, geSpotColor;
    mat4 geSpotMatrix;
    vec4 geSpotShadow;
    uvec4 geShadowOwners;
    mat4 geOwnerCascades[10];
    vec4 geOwnerVectors[4],geOwnerFilters[4];
    uvec4 geSpotLookup[8];
    GEngineSpotOwner geSpotOwners[6];
    vec4 geCascadeScales[10];
    uvec4 geReceiverCounts;
    GEngineLight geReceiverLights[16];
    uvec4 geOwnerLayers;
};
uniform bool geReceiveShadows;
)";
    inline constexpr const char* MaterialBlock=R"(
layout(std430,binding=0) readonly buffer GEngineMaterials { uvec4 geMaterialWords[]; };
uniform uint geMaterialOffset;
#define frameAlphaMode int(geMaterialWords[geMaterialOffset].x)
#define frameAlphaCutoff uintBitsToFloat(geMaterialWords[geMaterialOffset].y)
#define frameOpacity uintBitsToFloat(geMaterialWords[geMaterialOffset].z)
#define framePremultiplied (geMaterialWords[geMaterialOffset].w != 0u)
#define frameMasked (frameAlphaMode == 1)
#define frameTiling uintBitsToFloat(geMaterialWords[geMaterialOffset+1u].xy)
#define frameTyped ((geMaterialWords[geMaterialOffset+1u].z & 1u) != 0u)
#define frameTwoSided ((geMaterialWords[geMaterialOffset+1u].z & 2u) != 0u)
#define frameTextureMask geMaterialWords[geMaterialOffset+1u].w
#define frameHasBaseColor ((frameTextureMask & 1u) != 0u)
#define frameMapping int(geMaterialWords[geMaterialOffset+2u].x)
#define frameProjectionScale uintBitsToFloat(geMaterialWords[geMaterialOffset+2u].y)
#define frameProjectionSharpness uintBitsToFloat(geMaterialWords[geMaterialOffset+2u].z)
#define frameBaseAlpha uintBitsToFloat(geMaterialWords[geMaterialOffset+2u].w)
)";
    inline constexpr std::uint32_t MaterialHeaderWords = 12;
    // One bounded sampler shared by the built-in surface and auxiliary coverage
    // shaders. Projection axes are mesh-local; weights never use the normal map.
    inline constexpr const char* MappingFunctions = R"(
vec3 geProjectionWeights(vec3 normal) {
    vec3 w = pow(abs(normalize(normal)), vec3(frameProjectionSharpness));
    return w / (w.x + w.y + w.z);
}
vec3 geProjectionSigns(vec3 n) { return mix(vec3(-1), vec3(1), greaterThanEqual(n, vec3(0))); }
vec4 geSampleSurface(sampler2D image, vec2 uv, vec3 localPosition, vec3 localNormal) {
    if (!frameTyped || frameMapping == 0) return texture(image, uv * frameTiling);
    vec3 p = localPosition * frameProjectionScale;
    vec3 s = geProjectionSigns(localNormal), w = geProjectionWeights(localNormal);
    return texture(image, vec2(-s.x*p.z, p.y))*w.x
         + texture(image, vec2(p.x, -s.y*p.z))*w.y
         + texture(image, vec2(s.z*p.x, p.y))*w.z;
}
vec3 geRotateNormal(vec3 v, vec3 axis, vec3 n) {
    vec3 c = cross(axis, n);
    return v + cross(c, v) + cross(c, cross(c, v)) / (1.0 + dot(axis, n));
}
vec3 geDecodeNormal(vec3 encoded, float strength, float greenSign) {
    vec3 n = encoded*2.0-1.0;
    n.xy *= vec2(strength, strength*greenSign);
    return normalize(vec3(n.xy, max(n.z, 0.00001)));
}
vec3 geTriplanarNormal(sampler2D image, vec3 localPosition, vec3 localNormal,
                      float strength, float greenSign) {
    vec3 n = normalize(localNormal), s = geProjectionSigns(n), w = geProjectionWeights(n);
    vec3 p = localPosition * frameProjectionScale;
    vec3 a = geDecodeNormal(texture(image, vec2(-s.x*p.z, p.y)).xyz, strength, greenSign);
    vec3 b = geDecodeNormal(texture(image, vec2(p.x, -s.y*p.z)).xyz, strength, greenSign);
    vec3 c = geDecodeNormal(texture(image, vec2(s.z*p.x, p.y)).xyz, strength, greenSign);
    a = geRotateNormal(vec3(s.x*a.z, a.y, -s.x*a.x), vec3(s.x,0,0), n);
    b = geRotateNormal(vec3(b.x, s.y*b.z, -s.y*b.y), vec3(0,s.y,0), n);
    c = geRotateNormal(vec3(s.z*c.x, c.y, s.z*c.z), vec3(0,0,s.z), n);
    return normalize(a*w.x + b*w.y + c*w.z);
}
)";
    inline void ReplaceAll(std::string& text,std::string_view from,std::string_view to)
    {
        std::size_t at=0;
        while((at=text.find(from,at))!=std::string::npos) { text.replace(at,from.size(),to);at+=to.size(); }
    }

    // These expressions all start with a required literal. Skip shader bodies
    // with find(), then apply the unchanged grammar at each candidate. Read
    // from the unmodified input throughout each pass.
    template<class Emit>
    void RewriteMatches(std::string& source, std::string_view prefix, const std::regex& pattern, Emit emit)
    {
        std::string mapped;
        std::smatch match;
        size_t copied=0, at=0;
        while ((at=source.find(prefix,at))!=std::string::npos) {
            if (!std::regex_search(source.cbegin()+at,source.cend(),match,pattern,
                                   std::regex_constants::match_continuous)) {
                ++at;
                continue;
            }
            if (!copied) mapped.reserve(source.size());
            mapped.append(source,copied,at-copied);
            emit(mapped,match);
            at+=match.length();
            copied=at;
        }
        if (copied) {
            mapped.append(source,copied,std::string::npos);
            source.swap(mapped);
        }
    }
    // Only the bounded scene/coverage adapter uses this ABI. Legacy shader files
    // and all other shader consumers retain their original default uniforms.
    inline std::expected<std::string,SceneResourceError> PackedStage(std::string source,bool sky,
        std::span<const MaterialParameterDecl> parameters={}, Asset::ShaderStage stage=Asset::ShaderStage::Fragment)
    {
        source.replace(0,source.find('\n'),"#version 450 core");
        // Split the adapter's known combined declarations before replacing names.
        ReplaceAll(source,"uniform mat4 u_projection, u_view, u_model;","uniform mat4 u_projection;\nuniform mat4 u_view;\nuniform mat4 u_model;");
        ReplaceAll(source,"uniform mat4 u_model, u_view, u_projection;","uniform mat4 u_model;\nuniform mat4 u_view;\nuniform mat4 u_projection;");
        ReplaceAll(source,"uniform float frameAlphaCutoff, frameOpacity;","uniform float frameAlphaCutoff;\nuniform float frameOpacity;");
        static const std::regex lightBlock(R"(layout\s*\(std140(?:,binding=0)?\)\s*uniform LightSpaceMatrices\s*\{\s*mat4 lightSpaceMatrices\[16\];\s*\};)");
        RewriteMatches(source,"layout",lightBlock,[](std::string&,const std::smatch&){});
        const std::pair<const char*,const char*> frameNames[]{
            {"u_view",sky?"geSkyView":"geView"},{"u_projection","geProjection"},{"viewPos","geViewPosition.xyz"},
            {"lightDir","geLightDirection.xyz"},{"lightPos","geLightPosition.xyz"},
            {"pointlightColor","gePointColor.xyz"},{"directionallightColor","geDirectionalColor.xyz"},
            {"farPlane","gePlanes.x"},{"pointShadowfarPlane","gePlanes.y"},{"far_plane","gePlanes.y"},
            {"frameLights","true"},{"frameDirectional","(geLights.x != 0u)"},{"framePoint","(geLights.y != 0u)"},
            {"frameDirectionalShadows","(geLights.z != 0u && geReceiveShadows)"},
            {"framePointShadows","(geLights.w != 0u && geReceiveShadows)"},
            {"frameSpotShadows","(geSpotShadow.x != 0.0 && geReceiveShadows)"},
            {"spotLightSpaceMatrix","geSpotMatrix"},{"spotShadowBias","geSpotShadow.y"},{"spotPcfRadius","int(geSpotShadow.z)"},
            {"frameSpot","(geSpotPosition.w > 0.0)"},{"spotPosition","geSpotPosition.xyz"},
            {"spotRange","geSpotPosition.w"},{"spotDirection","geSpotDirection.xyz"},
            {"spotInnerCos","geSpotDirection.w"},{"spotColor","geSpotColor.xyz"},{"spotOuterCos","geSpotColor.w"},
            // Four interior boundaries select five rendered layers. The last layer
            // also covers a fragment whose depth rounds to the camera's far plane.
            {"reverse_normals","false"},{"cascadeCount","4"},{"shadowMatrices","gePointMatrices"},
            {"frameAlphaMode",nullptr},{"frameAlphaCutoff",nullptr},{"frameOpacity",nullptr},
            {"framePremultiplied",nullptr},{"frameMasked",nullptr},{"frameTiling",nullptr}};
        // Recognize the same frame declarations in one scan. Only the u_view
        // replacement varies between sky and surface programs.
        static const std::regex frameDeclaration = [&] {
            std::string pattern = R"(uniform\s+\w+\s+()";
            for (const auto& entry : frameNames) {
                if (pattern.back() != '(') pattern += '|';
                pattern += entry.first;
            }
            pattern += R"()(?:\[\d+\])?\s*;)";
            return std::regex(pattern);
        }();
        RewriteMatches(source,"uniform",frameDeclaration,[&](std::string& mapped,const std::smatch& match) {
            const std::string_view name(match[1].first,match[1].second);
            const auto entry = std::find_if(std::begin(frameNames),std::end(frameNames),
                [name](const auto& field){return name==field.first;});
            if (entry->second)
                mapped.append("\n#define ").append(name).append(" (").append(entry->second).append(")\n");
        });
        ReplaceAll(source,"uniform float cascadePlaneDistances[16];","");
        static const std::regex split(R"(cascadePlaneDistances\[([^\]]+)\])");
        RewriteMatches(source,"cascadePlaneDistances[",split,[](std::string& out,const std::smatch& match) {
            out.append("geSplits[").append(match[1].first,match[1].second).append("].x");
        });
        ReplaceAll(source,"lightSpaceMatrices","geCascades");
        // u_tiling has a frame-path default of (1,1) and is shared by coverage.
        ReplaceAll(source,"uniform vec2 u_tiling;","\n#define u_tiling frameTiling\n");
        std::vector<MaterialParameterDecl> sorted(parameters.begin(),parameters.end());
        std::sort(sorted.begin(),sorted.end(),[](const auto& a,const auto& b){return a.name<b.name;});
        std::uint32_t lane=MaterialHeaderWords/4;
        constexpr const char* types[]{"bool","int","uint","float","vec2","vec3","vec4","mat4"};
        static const std::regex identifier("[A-Za-z_][A-Za-z_0-9]*");
        for(const auto& parameter:sorted) {
            const auto type=static_cast<unsigned>(parameter.type);
            if(type>=std::size(types) || !std::regex_match(parameter.name,identifier))
                return std::unexpected(SceneResourceError{"packed material declaration",SceneResourceCode::InvalidMaterial});
            if(parameter.name=="u_tiling") {
                if(parameter.type!=MaterialParameterType::Float2)
                    return std::unexpected(SceneResourceError{"packed material tiling type",SceneResourceCode::InvalidMaterial});
            } else {
                // Frame/draw values are renderer-owned, not material storage.
                if(parameter.name=="u_model" || parameter.name=="u_EntityID" || parameter.name.starts_with("ge")
                    || std::any_of(std::begin(frameNames),std::end(frameNames),[&](const auto& n){return parameter.name==n.first;}))
                    return std::unexpected(SceneResourceError{"reserved frame material parameter",SceneResourceCode::InvalidMaterial});
                // An authored parameter overrides its GLSL initializer; unbound parameters keep that default.
                if(source.find(parameter.name)!=std::string::npos) {
                    const std::regex declaration(std::string(R"(uniform\s+(\w+)\s+)")+parameter.name+R"(\s*(?:=\s*[^;]+)?;)");
                    const auto word="geMaterialWords[geMaterialOffset+"+std::to_string(lane)+"u]";
                    std::string value;
                    switch(parameter.type) {
                    case MaterialParameterType::Boolean:value="("+word+".x != 0u)";break;
                    case MaterialParameterType::Integer:value="int("+word+".x)";break;
                    case MaterialParameterType::UnsignedInteger:value=word+".x";break;
                    case MaterialParameterType::Float:value="uintBitsToFloat("+word+".x)";break;
                    case MaterialParameterType::Float2:value="uintBitsToFloat("+word+".xy)";break;
                    case MaterialParameterType::Float3:value="uintBitsToFloat("+word+".xyz)";break;
                    case MaterialParameterType::Float4:value="uintBitsToFloat("+word+")";break;
                    case MaterialParameterType::Matrix4:
                        value="mat4(";
                        for(unsigned i=0;i<4;++i) { if(i) value+=",";value+="uintBitsToFloat(geMaterialWords[geMaterialOffset+"+std::to_string(lane+i)+"u])"; }
                        value+=")";break;
                    }
                    bool first=true, valid=true;
                    RewriteMatches(source,"uniform",declaration,[&](std::string& out,const std::smatch& match) {
                        if (std::exchange(first,false)) valid=match[1].str()==types[type];
                        out.append("\n#define ").append(parameter.name).append(" (").append(value).append(")\n");
                    });
                    if(!valid)
                        return std::unexpected(SceneResourceError{"packed material shader type",SceneResourceCode::InvalidMaterial});
                }
            }
            lane+=parameter.type==MaterialParameterType::Matrix4?4:1;
        }
        if(stage==Asset::ShaderStage::Vertex) {
            // The built-in surface interface is also used by authored PBR stages.
            // Retain a single instance group for surfaces with different light layers.
            if(source.find("VS_OUT")!=std::string::npos) {
                source.insert(source.find('\n')+1,"#define main geSurfaceVertex\n");
                source+=R"(
#undef main
uniform uint geDrawLayers;
flat out uint geSurfaceLayers;
void main() {
    geSurfaceVertex();
    geSurfaceLayers=geInstanced ? geInstances[geInstanceBase+uint(gl_InstanceID)].identity1.z : geDrawLayers;
}
)";
            }
            ReplaceAll(source,"u_model","geModelTransform()");
            ReplaceAll(source,"uniform mat4 geModelTransform();",R"(uniform mat4 u_model;
mat4 geModelTransform() { return geInstanced ? geInstances[geInstanceBase+uint(gl_InstanceID)].model : u_model; }
)");
            source.insert(source.find('\n')+1,InstanceBlock);
        }
        source.insert(source.find('\n')+1,std::string(FrameBlock)+MaterialBlock+
            (stage==Asset::ShaderStage::Fragment ? ViewLightBlock : "")+
            (stage==Asset::ShaderStage::Fragment ? MappingFunctions : ""));
        return source;
    }
}
