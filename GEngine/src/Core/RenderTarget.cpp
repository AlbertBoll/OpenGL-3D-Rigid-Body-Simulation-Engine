#include "gepch.h"
#include "Core/RenderTarget.h"
#include "Core/GpuMemoryBudget.h"
#include "Core/RuntimeAssets.h"
#include "Core/Utf8Path.h"
#include "FramebufferBackend.h"
#include "../Assets/ShaderBackend.h"
#include "Renderer/FrameSubmission.h"
#include "Renderer/PassTiming.h"
#include <cmath>
#include <fstream>
#include <limits>
#include <utility>

namespace GEngine
{
    namespace
    {
        FrameBufferSpecification ColorDescription(unsigned w, unsigned h)
        { FrameBufferSpecification d; d.Width = w; d.Height = h; d.Colors[0] = FramebufferFormat::RGBA8;
          d.ColorCount = 1; d.Depth = FramebufferFormat::Depth24; return d; }
        FramebufferError InvalidSize()
        { return {FramebufferErrorCode::InvalidDescription, "Target dimensions or sample count are invalid"}; }

        // A display image is ordinary encoded RGBA8. ImGui and the native blit
        // consume those same bytes. Scene color and its resolve stay linear.
        // Coordinates are in source texels, so the footprint stays dyadic even on odd view sizes.
        // At radius one, pair adjacent linear taps: the four bilinear fetches are exactly
        // the separable [1,2,1]/4 convolution, including at fractional pixel centers.
        constexpr std::string_view TentFilter=R"(
vec3 tent(sampler2D src, vec2 center, float radius) {
    vec2 texel=1.0/vec2(textureSize(src,0));
    if(radius==1.0) {
        vec2 base=floor(center-0.5);
        vec2 f=center-0.5-base;
        vec2 a=(3.0-2.0*f)*0.25, b=1.0-a;
        vec2 left=(base-0.5+(2.0-f)/(4.0*a))*texel;
        vec2 right=(base+1.5+f/(4.0*b))*texel;
        return textureLod(src,left,0).rgb*(a.x*a.y) + textureLod(src,vec2(right.x,left.y),0).rgb*(b.x*a.y)
             + textureLod(src,vec2(left.x,right.y),0).rgb*(a.x*b.y) + textureLod(src,right,0).rgb*(b.x*b.y);
    }
    vec3 sum=vec3(0);
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
        sum+=textureLod(src,(center+vec2(x,y)*radius)*texel,0).rgb*
             (float((2-abs(x))*(2-abs(y)))*(1.0/16.0));
    return sum;
}
)";
        std::expected<std::shared_ptr<const Asset::Shader>,FramebufferError> DisplayProgram(bool inspection = false,bool bloom = false)
        {
            struct Entry { SDL_GLContext owner{}; std::weak_ptr<const Asset::Shader> program; };
            static thread_local std::array<Entry,3> cache;
            auto& entry=cache[bloom?2:unsigned(inspection)];
            const auto context=SDL_GL_GetCurrentContext();
            if (context==entry.owner) if (auto shader=entry.program.lock()) return shader;
            constexpr std::string_view body=R"(
layout(local_size_x=16,local_size_y=8) in;
layout(binding=0,rgba16f) readonly uniform image2D scene;
layout(binding=1,rgba8) writeonly uniform image2D displayImage;
layout(binding=2,rgba8) readonly uniform image2D overlay;
layout(binding=3,rgba8) readonly uniform image2DMS overlayMS;
layout(location=0) uniform vec3 displaySettings; // Overlay samples, linear gain and ToneMapping.
layout(std430,binding=0) readonly buffer AgxFormation { float agxSamples[]; };
#ifdef GE_BLOOM
layout(binding=0) uniform sampler2D reconstruction;
layout(location=3) uniform float bloomStrength;
layout(location=4) uniform float bloomRadius;
#endif
#ifdef GE_INSPECTION
layout(location=2) uniform bool simulateSdrClip;
#endif
// Khronos PBR Neutral, linear Rec.709 in and out (ToneMapping 180b1a7b).
vec3 pbrNeutral(vec3 rgb) {
    float black = min(rgb.r, min(rgb.g, rgb.b));
    rgb -= black < 0.08 ? black - 6.25 * black * black : 0.04;
    float peak = max(rgb.r, max(rgb.g, rgb.b));
    if (peak < 0.76) return rgb;
    float shoulder = 1.0 - 0.0576 / (peak - 0.52);
    float saturation = 1.0 / (1.0 + 0.15 * (peak - shoulder));
    return fma(rgb, vec3((shoulder * saturation) / peak), vec3(shoulder * (1.0 - saturation)));
}
vec3 agxCorner(ivec3 p) {
    int i = 3 * (p.r + 57 * (p.g + 57 * p.b));
    return vec3(agxSamples[i], agxSamples[i+1], agxSamples[i+2]);
}
// Blender 4.5 AgX Base sRGB. The 57-cube expects log2 FilmLight E-Gamut.
vec3 agxDisplay(vec3 rgb) {
    const mat3 toEGamut = mat3(.559463047,.076233261,.065537510,
                               .304775811,.787952395,.164542730,
                               .135812941,.135774849,.769741528);
    vec3 logRGB = log2(max(toEGamut * rgb, vec3(1.17549435e-38)));
    vec3 p = 56.0 * clamp(logRGB * .0400000028 + .498957247, 0.0, 1.0);
    ivec3 cell = min(ivec3(p), ivec3(55));
    vec3 f = p - vec3(cell);
    // Walk the tetrahedron in descending fractional order. Opposite tie
    // priorities also make the grey axis and exact lattice boundaries stable.
    const ivec3 R=ivec3(1,0,0), G=ivec3(0,1,0), B=ivec3(0,0,1);
    ivec3 first = f.r >= max(f.g,f.b) ? R : (f.g >= f.b ? G : B);
    ivec3 last = f.b <= min(f.r,f.g) ? B : (f.g <= f.r ? G : R);
    float hi = dot(vec3(first),f), lo = dot(vec3(last),f);
    float mid = dot(vec3(ivec3(1)-first-last),f);
    vec3 formed = (1.0-hi)*agxCorner(cell) + (hi-mid)*agxCorner(cell+first)
                + (mid-lo)*agxCorner(cell+ivec3(1)-last) + lo*agxCorner(cell+ivec3(1));
    // Blender's OCIO exponent and monCurveRev sRGB display encoding.
    vec3 c = pow(max(formed,vec3(0.0)),vec3(2.4));
    return mix(1.055*pow(c,vec3(1.0/2.4))-.055,12.9232101*c,lessThanEqual(c,vec3(.00303993467)));
}
void main() {
    ivec2 p=ivec2(gl_GlobalInvocationID.xy);
    if(any(greaterThanEqual(p,imageSize(displayImage)))) return;
    vec4 value=imageLoad(scene,p);
#ifdef GE_BLOOM
    vec3 scatter=tent(reconstruction,(vec2(p)+0.5)*0.5,bloomRadius);
    value.rgb=mix(value.rgb,scatter,bloomStrength);
#endif
#ifdef GE_INSPECTION
    if(simulateSdrClip) value.rgb=clamp(value.rgb,0.0,1.0);
#endif
    vec3 exposed=max(value.rgb,vec3(0.0))*displaySettings.y;
    vec3 encoded;
    if(displaySettings.z==2.0) encoded=agxDisplay(exposed);
    else {
        vec3 c=displaySettings.z==0.0 ? pbrNeutral(exposed) : min(exposed,vec3(1.0));
        encoded=mix(1.055*pow(c,vec3(1.0/2.4))-0.055,12.92*c,lessThanEqual(c,vec3(0.0031308)));
    }
    vec4 ink=vec4(0);
    int overlaySamples=int(displaySettings.x);
    if(overlaySamples==1) ink=imageLoad(overlay,p);
    else if(overlaySamples>1) {
        for(int i=0;i<overlaySamples;++i) ink+=imageLoad(overlayMS,p,i);
        ink/=float(overlaySamples);
    }
    imageStore(displayImage,p,ink+(1.0-ink.a)*vec4(encoded,value.a));
})";
            try {
                std::string source="#version 450 core\n";
                if(inspection) source+="#define GE_INSPECTION\n";
                if(bloom) {source+="#define GE_BLOOM\n";source+=TentFilter;}
                source+=body;
                const Asset::ShaderSource stages[]{{Asset::ShaderStage::Compute,source,"HDR display"}};
                auto program=Asset::CreateShaderProgram(stages);
                if (!program) {
                    Asset::ReportShaderError(program.error());
                    return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,"HDR display program creation failed"});
                }
                auto shader=std::make_shared<Asset::Shader>(std::move(*program));
                entry={context,shader};
                return shader;
            } catch (const std::bad_alloc&) {
                return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"HDR display program owner allocation failed"});
            }
        }

        std::expected<FrameBuffer,FramebufferError> OverlayFor(const FrameBuffer& scene)
        {
            auto storage=scene.Description();
            const auto depthFormat=storage.Depth;
            storage.ColorCount=1; storage.Colors={FramebufferFormat::RGBA8};
            storage.Depth=FramebufferFormat::None; storage.DepthRenderbuffer=false;
            auto layer=FrameBuffer::Create(storage);
            if (!layer || !*layer) return layer;
            using Native=FramebufferDetail::Backend;
            const GLenum attachment=depthFormat==FramebufferFormat::Depth24Stencil8 ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
            if (auto depth=Native::Renderbuffer(scene)) glNamedFramebufferRenderbuffer(Native::Name(*layer),attachment,GL_RENDERBUFFER,depth);
            else if (auto depth=Native::Depth(scene)) glNamedFramebufferTexture(Native::Name(*layer),attachment,depth,0);
            if (glCheckNamedFramebufferStatus(Native::Name(*layer),GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                return std::unexpected(FramebufferError{FramebufferErrorCode::Incomplete,"Overlay cannot share scene depth",storage.Width,storage.Height,storage.Samples});
            return layer;
        }

        // The post chain temporarily owns texture unit 0. Leave all other targets/units alone.
        struct BloomTextureUnit {
            GLint active{},texture{},sampler{};
            BloomTextureUnit() {
                glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
                glActiveTexture(GL_TEXTURE0);
                glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
                glGetIntegeri_v(GL_SAMPLER_BINDING,0,&sampler);
                if(sampler)glBindSampler(0,0);
            }
            ~BloomTextureUnit() {
                glBindTexture(GL_TEXTURE_2D,texture);
                if(sampler)glBindSampler(0,sampler);
                glActiveTexture(active);
            }
        };
        struct BloomDrawState {
            BloomTextureUnit unit;
            GLint fbo{},program{},vao{},polygon[2]{},src{},dst{},srcAlpha{},dstAlpha{},eq{},eqAlpha{};
            GLfloat viewport[4]{};
            GLboolean mask[4]{},blend{},scissor{};
            static constexpr GLenum features[]{GL_DEPTH_TEST,GL_STENCIL_TEST,GL_CULL_FACE,GL_RASTERIZER_DISCARD,
                GL_COLOR_LOGIC_OP,GL_SAMPLE_COVERAGE,GL_SAMPLE_MASK,GL_SAMPLE_ALPHA_TO_COVERAGE};
            std::array<GLboolean,std::size(features)> enabled{};
            BloomDrawState() {
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);glGetIntegerv(GL_CURRENT_PROGRAM,&program);
                glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetFloati_v(GL_VIEWPORT,0,viewport);
                glGetIntegerv(GL_POLYGON_MODE,polygon);glGetBooleani_v(GL_COLOR_WRITEMASK,0,mask);
                glGetIntegeri_v(GL_BLEND_SRC_RGB,0,&src);glGetIntegeri_v(GL_BLEND_DST_RGB,0,&dst);
                glGetIntegeri_v(GL_BLEND_SRC_ALPHA,0,&srcAlpha);glGetIntegeri_v(GL_BLEND_DST_ALPHA,0,&dstAlpha);
                glGetIntegeri_v(GL_BLEND_EQUATION_RGB,0,&eq);glGetIntegeri_v(GL_BLEND_EQUATION_ALPHA,0,&eqAlpha);
                for(unsigned i=0;i<enabled.size();++i)if((enabled[i]=glIsEnabled(features[i])))glDisable(features[i]);
                scissor=glIsEnabledi(GL_SCISSOR_TEST,0);if(scissor)glDisablei(GL_SCISSOR_TEST,0);
                blend=glIsEnabledi(GL_BLEND,0);if(blend)glDisablei(GL_BLEND,0);
                glColorMaski(0,GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                if(polygon[0]!=GL_FILL)glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            }
            ~BloomDrawState() {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);glUseProgram(program);glBindVertexArray(vao);
                glViewportIndexedfv(0,viewport);glColorMaski(0,mask[0],mask[1],mask[2],mask[3]);
                glBlendFuncSeparatei(0,src,dst,srcAlpha,dstAlpha);glBlendEquationSeparatei(0,eq,eqAlpha);
                if(blend)glEnablei(GL_BLEND,0);else glDisablei(GL_BLEND,0);
                if(scissor)glEnablei(GL_SCISSOR_TEST,0);
                if(polygon[0]!=GL_FILL)glPolygonMode(GL_FRONT_AND_BACK,polygon[0]);
                for(unsigned i=0;i<enabled.size();++i)if(enabled[i])glEnable(features[i]);
            }
        };
    }
    struct RenderTarget::BloomPrograms {
        GLuint vao{};
        Asset::Shader down,up;
        std::shared_ptr<const Asset::Shader> compose;
        ~BloomPrograms(){if(vao)glDeleteVertexArrays(1,&vao);}
        static std::expected<std::shared_ptr<const BloomPrograms>,FramebufferError> Acquire() {
            static thread_local SDL_GLContext context{};
            static thread_local std::weak_ptr<const BloomPrograms> cache;
            const auto current=SDL_GL_GetCurrentContext();
            if(current==context)if(auto retained=cache.lock())return retained;
            constexpr std::string_view vertex=R"(#version 450 core
void main(){
    vec2 corner=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(2.0*corner-1.0,0,1);
})";
            constexpr std::string_view downsample=R"(#version 450 core
layout(binding=0) uniform sampler2D src;
layout(location=0) out vec4 color;
void main(){
    vec2 center=2.0*gl_FragCoord.xy, texel=1.0/vec2(textureSize(src,0));
    #define TAP(x,y) textureLod(src,(center+vec2(x,y))*texel,0).rgb
    vec3 wide=TAP(-2,-2)+TAP(2,-2)+TAP(-2,2)+TAP(2,2);
    vec3 crossTaps=TAP(0,-2)+TAP(-2,0)+TAP(2,0)+TAP(0,2);
    vec3 inner=TAP(-1,-1)+TAP(1,-1)+TAP(-1,1)+TAP(1,1);
    color=vec4(wide*(1.0/32.0)+crossTaps*(1.0/16.0)+(TAP(0,0)+inner)*(1.0/8.0),1);
})";
            try {
                auto result=std::make_shared<BloomPrograms>();
                std::string upsample="#version 450 core\n";
                upsample+=TentFilter;
                upsample+=R"(
layout(binding=0) uniform sampler2D src;
layout(location=0) uniform float radius;
layout(location=1) uniform float weight;
layout(location=0) out vec4 color;
void main(){color=vec4(tent(src,gl_FragCoord.xy*0.5,radius),weight);})";
                auto compile=[&](std::string_view body,const char* label,Asset::Shader& shader)->FramebufferResult{
                    const Asset::ShaderSource stages[]{{Asset::ShaderStage::Vertex,vertex,label},{Asset::ShaderStage::Fragment,body,label}};
                    auto made=Asset::CreateShaderProgram(stages);
                    if(!made){Asset::ReportShaderError(made.error());return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,label});}
                    shader=std::move(*made);return {};
                };
                if(auto r=compile(downsample,"Bloom downsample",result->down);!r)return std::unexpected(r.error());
                if(auto r=compile(upsample,"Bloom reconstruction",result->up);!r)return std::unexpected(r.error());
                auto display=DisplayProgram(true,true);if(!display)return std::unexpected(display.error());
                result->compose=std::move(*display);
                glCreateVertexArrays(1,&result->vao);
                if(!result->vao)return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Bloom vertex array allocation failed"});
                context=current;cache=result;return result;
            } catch(const std::bad_alloc&) {
                return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Bloom program owner allocation failed"});
            }
        }
    };
    std::expected<FinalFrameBuffer, FramebufferError> FinalFrameBuffer::Create(unsigned w, unsigned h)
    {
        auto d = ColorDescription(w, h); d.Colors[1] = FramebufferFormat::RedInteger; d.ColorCount = 2;
        auto buffer = FrameBuffer::Create(d); if (!buffer) return std::unexpected(buffer.error());
        FinalFrameBuffer result; result.m_Buffer = std::move(*buffer); return result;
    }
    std::expected<MousePickFrameBuffer, FramebufferError> MousePickFrameBuffer::Create(unsigned w, unsigned h)
    {
        auto d = ColorDescription(w, h); d.Colors[0] = FramebufferFormat::RedInteger;
        auto buffer = FrameBuffer::Create(d); if (!buffer) return std::unexpected(buffer.error());
        MousePickFrameBuffer result; result.m_Buffer = std::move(*buffer); return result;
    }
    std::expected<PointShadowFrameBuffer, FramebufferError> PointShadowFrameBuffer::Create(unsigned w, unsigned h)
    {
        FrameBufferSpecification d; d.Width = w; d.Height = h; d.Layers = 6;
        d.Kind = FramebufferKind::Cube; d.Depth = FramebufferFormat::Depth32Float;
        auto buffer = FrameBuffer::Create(d); if (!buffer) return std::unexpected(buffer.error());
        PointShadowFrameBuffer result; result.m_Buffer = std::move(*buffer); return result;
    }
    std::expected<CascadeShadowFrameBuffer, FramebufferError> CascadeShadowFrameBuffer::Create(unsigned w, unsigned h, unsigned splits)
    {
        if (splits == UINT32_MAX) return std::unexpected(InvalidSize());
        FrameBufferSpecification d; d.Width = w; d.Height = h; d.Layers = splits + 1;
        d.Kind = FramebufferKind::Array; d.Depth = FramebufferFormat::Depth32Float;
        auto buffer = FrameBuffer::Create(d); if (!buffer) return std::unexpected(buffer.error());
        CascadeShadowFrameBuffer result; result.m_Buffer = std::move(*buffer); return result;
    }
    bool RenderTarget::Allows(RenderTargetUsage usage) const noexcept
    { return (static_cast<unsigned>(m_Description.Usage) & static_cast<unsigned>(usage)) != 0; }
    RenderTarget::RenderTarget(RenderTarget&& other) noexcept { *this = std::move(other); }
    RenderTarget& RenderTarget::operator=(RenderTarget&& other) noexcept
    {
        if (this != &other)
        {
            m_Render = std::move(other.m_Render); m_Resolved = std::move(other.m_Resolved);
            m_Display = std::move(other.m_Display); m_Overlay = std::move(other.m_Overlay);
            m_BloomPrograms=std::move(other.m_BloomPrograms);
            m_BloomLevels=std::move(other.m_BloomLevels);
            m_LevelCount=std::exchange(other.m_LevelCount,0);
            m_Reconstructions=std::exchange(other.m_Reconstructions,0);
            m_ResolvedValid=std::exchange(other.m_ResolvedValid,false);
            m_BloomDirty=std::exchange(other.m_BloomDirty,true);
            m_DisplayProgram=std::move(other.m_DisplayProgram);
            m_InspectionProgram=std::move(other.m_InspectionProgram);
            m_AgxLut=std::move(other.m_AgxLut);
            m_Inspection=std::exchange(other.m_Inspection,HdrInspection::Off);
            m_InspectionEV=std::exchange(other.m_InspectionEV,0.f);
            m_ToneMapping=std::exchange(other.m_ToneMapping,ToneMapping::PbrNeutral);
            m_ExposureEV=std::exchange(other.m_ExposureEV,0.f);
            m_DisplayGain=std::exchange(other.m_DisplayGain,1.f);
            m_Description = std::exchange(other.m_Description, RenderTargetDesc{});
            m_Reallocations = std::exchange(other.m_Reallocations, 0);
            m_HasAllocated = std::exchange(other.m_HasAllocated, false);
        }
        return *this;
    }
    std::expected<RenderTarget, FramebufferError> RenderTarget::Create(const RenderTargetDesc& desc)
    {
        RenderTarget result;
        if (auto configured = result.Reconfigure(desc); !configured) return std::unexpected(configured.error());
        return result;
    }
    struct RenderTarget::Replacement
    {
        RenderTargetDesc desc;
        FrameBuffer scene, output, display, overlay;
        std::shared_ptr<const Asset::Shader> program;
        std::shared_ptr<const BloomPrograms> bloomPrograms;
        std::array<FrameBuffer,MaxBloomLevels> levels;
        unsigned levelCount{};
        bool replaceLevels{};
        bool changed{},sceneChanged{},resolveChanged{},displayChanged{};
    };
    FramebufferResult RenderTarget::Reconfigure(const RenderTargetDesc& desc)
    {
        Replacement next;
        if(auto prepared=PrepareReplacement(desc,next);!prepared)return prepared;
        CommitReplacement(std::move(next));
        return {};
    }
    FramebufferResult RenderTarget::PrepareReplacement(const RenderTargetDesc& desc,Replacement& next) const
    {
        if (desc.SizeSource != TargetSizeSource::Fixed && desc.SizeSource != TargetSizeSource::NativeFramebuffer
            && desc.SizeSource != TargetSizeSource::EditorViewport)
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription, "Unknown target size source"});
        const auto usage = static_cast<unsigned>(desc.Usage);
        if ((usage & 1u) == 0 || (usage & ~15u) != 0)
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription, "Target usage requires attachment intent and known output usages",
                desc.Storage.Width, desc.Storage.Height, desc.Storage.Samples});
        if (auto valid = FrameBuffer::ValidateDescription(desc.Storage); !valid) return valid;
        if (m_Description==desc && m_Render.Description()==desc.Storage) return {};
        m_Render.RequireOwner(); m_Resolved.RequireOwner();
        auto resolved = FrameBufferSpecification{0, 0, 0, 0};
        if (desc.Storage.Samples > 1 && desc.Storage.ColorCount && (usage & ~1u))
        {
            resolved = desc.Storage; resolved.Samples = 1;
            resolved.Depth = FramebufferFormat::None; resolved.DepthRenderbuffer = false;
        }
        const bool sceneChanged = desc.Storage != m_Render.Description();
        const bool resolveChanged = resolved != m_Resolved.Description();
        auto& scene=next.scene; auto& output=next.output; auto& display=next.display; auto& overlay=next.overlay;
        const bool hdr=desc.Storage.Colors[0]==FramebufferFormat::RGBA16F;
        if(!desc.bloom.Valid() || (desc.bloom.Active() && (!hdr || desc.Storage.Kind!=FramebufferKind::Image2D || !(usage & ~1u))))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription,"Bloom requires a sampled linear HDR target and valid strength/radius"});
        auto displaySpec=FrameBufferSpecification{0,0,0,0};
        if (hdr && (usage & static_cast<unsigned>(RenderTargetUsage::Presentation))) {
            displaySpec=desc.Storage; displaySpec.Samples=1;
            displaySpec.ColorCount=1; displaySpec.Colors={FramebufferFormat::RGBA8};
            displaySpec.Depth=FramebufferFormat::None; displaySpec.DepthRenderbuffer=false;
        }
        const bool displayChanged=displaySpec!=m_Display.Description();
        auto program=m_DisplayProgram;
        if (hdr && (usage & ~1u) && desc.Storage.Width && desc.Storage.Height && !program) {
            auto made=DisplayProgram(); if (!made) return std::unexpected(made.error());
            program=std::move(*made);
        }
        if (sceneChanged)
        {
            auto candidate = m_Render.Prepare(desc.Storage); if (!candidate) return std::unexpected(candidate.error());
            scene = std::move(*candidate);
        }
        if (resolveChanged && resolved.Samples)
        {
            auto candidate = m_Resolved.Prepare(resolved); if (!candidate) return std::unexpected(candidate.error());
            output = std::move(*candidate);
        }
        if (displayChanged && displaySpec.Samples) {
            auto made=m_Display.Prepare(displaySpec); if (!made) return std::unexpected(made.error());
            display=std::move(*made);
        }
        if (hdr && sceneChanged && scene && m_Overlay) {
            auto made=OverlayFor(scene); if (!made) return std::unexpected(made.error());
            overlay=std::move(*made);
        }
        const bool active=desc.bloom.Active() && desc.Storage.Width && desc.Storage.Height;
        next.replaceLevels=active!=bool(m_LevelCount) || (active &&
            (desc.Storage.Width!=m_Description.Storage.Width || desc.Storage.Height!=m_Description.Storage.Height ||
             desc.Storage.memoryKind!=m_Description.Storage.memoryKind));
        if(next.replaceLevels && active) {
            if(!m_BloomPrograms){
                auto made=BloomPrograms::Acquire();if(!made)return std::unexpected(made.error());
                next.bloomPrograms=std::move(*made);
            }
            FrameBufferSpecification level;
            level.Colors[0]=FramebufferFormat::RGBA16F;level.ColorCount=1;level.memoryKind=desc.Storage.memoryKind;
            FramebufferResult admitted{};
            ForEachBloomLevel(desc.Storage.Width,desc.Storage.Height,[&](unsigned i,unsigned w,unsigned h){
                if(!admitted)return;
                level.Width=w;level.Height=h;
                auto made=FrameBuffer::Create(level);
                if(!made){admitted=std::unexpected(made.error());return;}
                next.levels[i]=std::move(*made);++next.levelCount;
            });
            if(!admitted)return admitted;
        }
        next.desc=desc; next.program=hdr ? std::move(program) : nullptr;
        next.changed=true;next.sceneChanged=sceneChanged;next.resolveChanged=resolveChanged;next.displayChanged=displayChanged;
        return {};
    }
    void RenderTarget::CommitReplacement(Replacement&& next) noexcept
    {
        if(!next.changed)return;
        const bool replacing=(bool(next.scene) || bool(next.output)) && m_HasAllocated;
        if(next.sceneChanged)m_Render.Commit(std::move(next.scene));
        if(next.resolveChanged)m_Resolved.Commit(std::move(next.output));
        if(next.displayChanged)m_Display.Commit(std::move(next.display));
        if(next.sceneChanged)m_Overlay=std::move(next.overlay);
        if(next.sceneChanged || next.resolveChanged)m_ResolvedValid=false;
        if(next.bloomPrograms)m_BloomPrograms=std::move(next.bloomPrograms);
        if(next.replaceLevels){m_BloomLevels=std::move(next.levels);m_LevelCount=next.levelCount;}
        if(!m_ResolvedValid || next.replaceLevels || m_Description.bloom.radius!=next.desc.bloom.radius)m_BloomDirty=true;
        m_DisplayProgram=std::move(next.program);
        m_Description=next.desc; m_HasAllocated=m_HasAllocated || bool(m_Render);
        m_Reallocations+=replacing; RenderCounters::RecordTargetReallocation(replacing);
    }
    FramebufferResult RenderTarget::SetViewSamples(std::span<RenderTarget* const> views,unsigned samples,std::span<const BloomSettings> bloom)
    {
        if(!bloom.empty() && bloom.size()!=views.size())return std::unexpected(InvalidSize());
        std::vector<Replacement> pending;
        try { pending.resize(views.size()); }
        catch(const std::bad_alloc&) {return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Cannot prepare view replacements"});}
        for(std::size_t i=0;i<views.size();++i) {
            if(!views[i] || std::find(views.begin(),views.begin()+i,views[i])!=views.begin()+i)return std::unexpected(InvalidSize());
            auto desc=views[i]->Description();desc.Storage.Samples=samples;
            if(!bloom.empty())desc.bloom=bloom[i];
            if(auto prepared=views[i]->PrepareReplacement(desc,pending[i]);!prepared)return prepared;
        }
        for(std::size_t i=0;i<views.size();++i)views[i]->CommitReplacement(std::move(pending[i]));
        return {};
    }
    FramebufferResult RenderTarget::SetBloom(BloomSettings settings)
    {
        if(settings==m_Description.bloom)return {};
        auto next=m_Description;next.bloom=settings;
        return Reconfigure(next);
    }
    std::uint64_t RenderTarget::BloomStorageBytes() const
    {
        std::uint64_t bytes=0;
        for(const auto& level:BloomLevels()){
            const auto& d=level.Description();bytes+=std::uint64_t(d.Width)*d.Height*FramebufferTexelBytes(d.Colors[0]);
        }
        return bytes;
    }
    std::expected<RenderTarget, FramebufferError> RenderTarget::Create(const RenderTargetSpecification& spec)
    {
        if (spec.SwapChainTarget) return std::unexpected(FramebufferError{FramebufferErrorCode::Unsupported, "Swap-chain ownership is not a framebuffer descriptor"});
        FrameBufferSpecification d; d.Width = spec.Width; d.Height = spec.Height; d.Samples = spec.Samples;
        for (const auto& a : spec.Attachments.Attachments)
        {
            if (a.TextureFormat == RenderTargetTextureFormat::Depth)
            {
                if (d.Depth != FramebufferFormat::None) return std::unexpected(InvalidSize());
                d.Depth = FramebufferFormat::Depth24Stencil8; d.DepthRenderbuffer = true;
            }
            else if (d.ColorCount < d.Colors.size() && (a.TextureFormat == RenderTargetTextureFormat::RGBA8 || a.TextureFormat == RenderTargetTextureFormat::RGBA16F || a.TextureFormat == RenderTargetTextureFormat::RED_INTEGER))
                d.Colors[d.ColorCount++] = a.TextureFormat == RenderTargetTextureFormat::RED_INTEGER ? FramebufferFormat::RedInteger :
                    a.TextureFormat == RenderTargetTextureFormat::RGBA16F ? FramebufferFormat::RGBA16F : FramebufferFormat::RGBA8;
            else return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription, "Invalid or excessive target attachment"});
        }
        return Create(RenderTargetDesc{d});
    }
    std::expected<RenderTarget, FramebufferError> RenderTarget::Create(int w, int h, unsigned samples)
    {
        if (w < 0 || h < 0) return std::unexpected(InvalidSize());
        auto d = ColorDescription(static_cast<unsigned>(w), static_cast<unsigned>(h));
        d.Colors[0]=FramebufferFormat::RGBA16F;
        d.Samples = samples; d.Depth = FramebufferFormat::Depth24Stencil8; d.DepthRenderbuffer = true; return Create(RenderTargetDesc{d});
    }
    std::expected<RenderTarget, FramebufferError> RenderTarget::Create(const Math::Vec2f& size)
    {
        if (!std::isfinite(size.x) || !std::isfinite(size.y) || size.x < 0 || size.y < 0 || size.x > 8192 || size.y > 8192)
            return std::unexpected(InvalidSize());
        return Create(static_cast<int>(size.x), static_cast<int>(size.y));
    }
    FramebufferResult RenderTarget::BindAndBlitToScreen() const
    {
        if (!m_Render) return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation, "Resolve requires a live render target"});
        if (m_Display) return ResolveForDisplay(m_Display);
        if (m_Resolved) for (unsigned i = 0; i < m_Render.Description().ColorCount; ++i)
            if (auto result = m_Render.ResolveTo(m_Resolved, i, i); !result) return result;
        return {};
    }
    FramebufferResult RenderTarget::ResolveForDisplay(const FrameBuffer& destination) const
    {
        const auto& d=destination.Description();
        if (!IsLinearHdr()) return m_Render.ResolveTo(destination);
        if (!destination || !m_DisplayProgram || !m_Render || d.Samples!=1 || d.ColorCount!=1 ||
            d.Colors[0]!=FramebufferFormat::RGBA8 || d.Width!=m_Description.Storage.Width || d.Height!=m_Description.Storage.Height)
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation,"HDR display requires matching single-sample RGBA8 output"});
        m_Render.RequireOwner(); m_Resolved.RequireOwner(); destination.RequireOwner();
        if (m_Resolved) {
            if(m_Render.Description().ColorCount==1) {
                // These owned single-color FBOs route color zero. A named blit
                // preserves the caller's read/draw, texture and renderbuffer bindings.
                using Native=FramebufferDetail::Backend;
                const auto scene=Native::Name(m_Render), resolved=Native::Name(m_Resolved);
                glNamedFramebufferReadBuffer(scene,GL_COLOR_ATTACHMENT0);
                glNamedFramebufferDrawBuffer(resolved,GL_COLOR_ATTACHMENT0);
                const bool scissored=glIsEnabled(GL_SCISSOR_TEST)==GL_TRUE;
                if(scissored) glDisable(GL_SCISSOR_TEST);
                glBlitNamedFramebuffer(scene,resolved,0,0,d.Width,d.Height,0,0,d.Width,d.Height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
                if(scissored) glEnable(GL_SCISSOR_TEST);
            } else for (unsigned i=0;i<m_Render.Description().ColorCount;++i)
                if (auto r=m_Render.ResolveTo(m_Resolved,i,i); !r) return r;
        } else if (m_Render.Description().Samples!=1)
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation,"No single-sample HDR resolve was requested"});
        m_ResolvedValid=true;
        m_BloomDirty=true;
        return RefreshDisplay(destination);
    }
    FramebufferResult RenderTarget::RefreshDisplay(const FrameBuffer& destination) const
    {
        const auto& d=destination.Description();
        if(!m_ResolvedValid || !destination || !m_DisplayProgram || d.Samples!=1 || d.ColorCount!=1 ||
           d.Colors[0]!=FramebufferFormat::RGBA8 || d.Width!=m_Description.Storage.Width || d.Height!=m_Description.Storage.Height)
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation,"Post processing requires a matching display and a resolved HDR frame"});
        if(m_LevelCount && m_BloomDirty)ReconstructBloom();
        ComposeDisplay(destination);
        return {};
    }
    void RenderTarget::ReconstructBloom() const
    {
        using Native=FramebufferDetail::Backend;
        BloomDrawState restore;
        glBindVertexArray(m_BloomPrograms->vao);
        auto draw=[](const FrameBuffer& source,const FrameBuffer& dest) {
            // Independent texture storage per level. Raster writes are ordered before subsequent sampling.
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,Native::Name(dest));
            glBindTexture(GL_TEXTURE_2D,Native::Color(source));
            glViewportIndexedf(0,0,0,float(dest.Description().Width),float(dest.Description().Height));
            glDrawArrays(GL_TRIANGLES,0,3);
        };
        {
            PassTiming::Scope timing(RenderPass::BloomDownsample);
            glUseProgram(Asset::ShaderBackendAccess::Program(m_BloomPrograms->down));
            auto* input=&Buffer(RenderTargetSurface::Resolved);
            for(const auto& level:BloomLevels()){draw(*input,level);input=&level;}
            PassTiming::Submitted(m_LevelCount,m_LevelCount);timing.Complete();
        }
        if(m_LevelCount>1) {
            PassTiming::Scope timing(RenderPass::BloomReconstruct);
            glEnablei(GL_BLEND,0);glBlendEquationi(0,GL_FUNC_ADD);
            glBlendFuncSeparatei(0,GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ZERO);
            glUseProgram(Asset::ShaderBackendAccess::Program(m_BloomPrograms->up));
            glUniform1f(0,m_Description.bloom.radius);
            // The coarse result is already the mean of its remaining levels.
            for(unsigned i=m_LevelCount-1;i>0;--i){
                const float coarseLevels=float(m_LevelCount-i);
                glUniform1f(1,coarseLevels/(coarseLevels+1.f));
                draw(m_BloomLevels[i],m_BloomLevels[i-1]);
            }
            PassTiming::Submitted(m_LevelCount-1,m_LevelCount-1);timing.Complete();
        }
        m_BloomDirty=false;++m_Reconstructions;
    }
    FramebufferResult RenderTarget::SetExposureEV(float ev)
    {
        return SetAuthoredDisplay(ev,m_ToneMapping);
    }
    struct RenderTarget::AgxLut
    {
        GLuint buffer{};
        GpuMemoryCharge charge;
        ~AgxLut() { if(buffer) glDeleteBuffers(1,&buffer); }

        static std::expected<std::shared_ptr<const AgxLut>,FramebufferError> Acquire()
        {
            static thread_local SDL_GLContext owner{};
            static thread_local std::weak_ptr<const AgxLut> cached;
            const auto context=SDL_GL_GetCurrentContext();
            if(!context)return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,"AgX requires a current GL context"});
            if(owner==context)if(auto lut=cached.lock())return lut;
            constexpr size_t count=57*57*57*3, bytes=count*sizeof(float);
            auto path=RuntimeAssets::TryFile("Textures/AgX_Base_sRGB.rgb32f");
            if(!path)return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,"Missing AgX formation LUT"});
            std::ifstream stream(PathFromUtf8(*path),std::ios::binary|std::ios::ate);
            if(!stream || stream.tellg()!=std::streamoff(bytes))
                return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,"Invalid AgX formation LUT extent"});
            try {
                std::vector<float> data(count);
                stream.seekg(0);
                if(!stream.read(reinterpret_cast<char*>(data.data()),bytes))
                    return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,"Cannot read AgX formation LUT"});
                auto lut=std::make_shared<AgxLut>();
                if(!lut->charge.Resize(GpuMemoryKind::Viewport,bytes))
                    return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"AgX LUT exceeds GPU memory budget"});
                glCreateBuffers(1,&lut->buffer);
                if(lut->buffer)glNamedBufferStorage(lut->buffer,bytes,data.data(),0);
                GLint64 allocated{};
                if(lut->buffer)glGetNamedBufferParameteri64v(lut->buffer,GL_BUFFER_SIZE,&allocated);
                if(allocated!=bytes)return std::unexpected(FramebufferError{FramebufferErrorCode::Storage,"Cannot upload AgX LUT"});
                owner=context;cached=lut;
                return lut;
            } catch(const std::bad_alloc&) {
                return std::unexpected(FramebufferError{FramebufferErrorCode::Allocation,"Cannot allocate AgX formation LUT"});
            }
        }
    };
    FramebufferResult RenderTarget::SetAuthoredDisplay(float ev,ToneMapping mode)
    {
        if(!ValidToneMapping(mode))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription,"Unsupported tone mapping"});
        if(!Component::ValidExposureEV(ev))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidDescription,"Exposure must be between -8 and +8 EV"});
        if(mode==ToneMapping::AgX && !m_AgxLut){
            auto lut=AgxLut::Acquire();
            if(!lut)return std::unexpected(lut.error());
            m_AgxLut=std::move(*lut);
        }else if(mode!=ToneMapping::AgX)m_AgxLut.reset();
        m_ToneMapping=mode;
        if(m_ExposureEV!=ev){
            m_ExposureEV=ev;
            m_DisplayGain=std::exp2(m_ExposureEV+m_InspectionEV);
        }
        return {};
    }
    FramebufferResult RenderTarget::SetHdrInspection(HdrInspection mode,float exposureEV)
    {
        if(!m_Display || !IsLinearHdr() || !std::isfinite(exposureEV) || std::abs(exposureEV)>12.f ||
           (mode!=HdrInspection::Off && mode!=HdrInspection::Radiance && mode!=HdrInspection::SimulatedSdr))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation,"Invalid HDR inspection setting or view"});
        if(mode==HdrInspection::Off) exposureEV=0.f;
        if(mode==m_Inspection && exposureEV==m_InspectionEV) return {};
        m_Display.RequireOwner();
        if(mode!=HdrInspection::Off && !m_InspectionProgram) {
            auto program=DisplayProgram(true);
            if(!program) return std::unexpected(program.error());
            m_InspectionProgram=std::move(*program);
        }
        m_Inspection=mode;
        m_InspectionEV=exposureEV;
        m_DisplayGain=std::exp2(m_ExposureEV+m_InspectionEV);
        return m_ResolvedValid ? RefreshDisplay(m_Display) : FramebufferResult{};
    }
    void RenderTarget::ComposeDisplay(const FrameBuffer& destination) const
    {
        const auto& d=destination.Description();
        using Native=FramebufferDetail::Backend;
        const bool inspection=m_Inspection!=HdrInspection::Off;
        // Resolve already encloses this dispatch. Isolate the no-Bloom draw only in
        // a dedicated cost capture, keeping the ordinary observer matched to the predecessor.
        static const bool measureDisplay=SDL_getenv("GENGINE_STUDY_TONE_DISPLAY")!=nullptr;
        std::optional<PassTiming::Scope> timing;
        if(m_LevelCount || measureDisplay)timing.emplace(m_LevelCount?RenderPass::BloomCompose:RenderPass::ToneDisplay);
        std::optional<BloomTextureUnit> texture;
        if(m_LevelCount)texture.emplace();
        const auto& selected=m_LevelCount?m_BloomPrograms->compose:(inspection?m_InspectionProgram:m_DisplayProgram);
        const GLuint shader=Asset::ShaderBackendAccess::Program(*selected);
        GLint previous{}; glGetIntegerv(GL_CURRENT_PROGRAM,&previous);
        const unsigned samples=m_Overlay ? m_Overlay.Description().Samples : 0;
        glUseProgram(shader); glUniform3f(0,static_cast<float>(samples),m_DisplayGain,static_cast<float>(m_ToneMapping));
        GLint previousStorage{};
        GLint64 previousOffset{},previousSize{};
        if(m_AgxLut){
            glGetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING,0,&previousStorage);
            if(previousStorage){
                glGetInteger64i_v(GL_SHADER_STORAGE_BUFFER_START,0,&previousOffset);
                glGetInteger64i_v(GL_SHADER_STORAGE_BUFFER_SIZE,0,&previousSize);
            }
            glBindBuffersBase(GL_SHADER_STORAGE_BUFFER,0,1,&m_AgxLut->buffer);
        }
        if(m_LevelCount){
            glBindTexture(GL_TEXTURE_2D,Native::Color(m_BloomLevels[0]));
            glUniform1f(3,m_Description.bloom.strength);glUniform1f(4,m_Description.bloom.radius);
        }
        if(inspection || m_LevelCount)glUniform1i(2,m_Inspection==HdrInspection::SimulatedSdr);
        glBindImageTexture(0,Native::Color(Buffer(RenderTargetSurface::Resolved)),0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F);
        glBindImageTexture(1,Native::Color(destination),0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA8);
        if(samples) glBindImageTexture(samples==1?2:3,Native::Color(m_Overlay),0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA8);
        glDispatchCompute((d.Width+15)/16,(d.Height+7)/8,1);
        if(m_AgxLut){
            const GLuint name=static_cast<GLuint>(previousStorage);
            if(name && previousSize){
                const GLintptr offset=static_cast<GLintptr>(previousOffset);
                const GLsizeiptr size=static_cast<GLsizeiptr>(previousSize);
                glBindBuffersRange(GL_SHADER_STORAGE_BUFFER,0,1,&name,&offset,&size);
            }else glBindBuffersBase(GL_SHADER_STORAGE_BUFFER,0,1,&name);
        }
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT|GL_TEXTURE_UPDATE_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        glBindImageTexture(0,0,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA16F);
        glBindImageTexture(1,0,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA8);
        if(samples) glBindImageTexture(samples==1?2:3,0,0,GL_FALSE,0,GL_READ_ONLY,GL_RGBA8);
        glUseProgram(previous);
        if(timing){PassTiming::Submitted(1,0);timing->Complete();}
    }
    FramebufferResult RenderTarget::PrepareOverlay(bool needed)
    {
        if (!needed || !IsLinearHdr()) { if(m_Overlay) m_Overlay={}; return {}; }
        if (!m_Overlay) {
            auto layer=OverlayFor(m_Render);
            if (!layer) return std::unexpected(layer.error());
            m_Overlay=std::move(*layer);
        }
        return {};
    }
    std::uint64_t RenderTarget::OverlayBytes() const noexcept
    {
        const auto& d=m_Overlay.Description();
        return std::uint64_t(d.Width)*d.Height*d.Samples*FramebufferTexelBytes(d.Colors[0]);
    }
    std::expected<Asset::AttachmentView,FramebufferError> RenderTarget::DisplayColorView() const
    {
        if (!IsLinearHdr()) return ColorView();
        if (!m_Display) return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidView,"No HDR presentation image requested"});
        return m_Display.ColorView();
    }
    std::expected<int, FramebufferError> RenderTarget::ReadPixel(std::uint32_t index, int x, int y) const
    {
        if (!Allows(RenderTargetUsage::Readback))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation, "Target was not described for readback"});
        if (auto result = BindAndBlitToScreen(); !result) return std::unexpected(result.error());
        return Buffer(RenderTargetSurface::Resolved).ReadInteger(index, x, y);
    }
    FramebufferResult RenderTarget::ReadColor(std::span<std::byte> rgba) const
    {
        if (!Allows(RenderTargetUsage::Readback))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidOperation, "Target was not described for readback"});
        if (auto result = BindAndBlitToScreen(); !result) return result;
        return Buffer(RenderTargetSurface::Display).ReadColor(0, rgba);
    }
    std::expected<Asset::AttachmentView, FramebufferError> RenderTarget::ColorView() const
    {
        if (!Allows(RenderTargetUsage::Sampled))
            return std::unexpected(FramebufferError{FramebufferErrorCode::InvalidView, "Target was not described for sampling"});
        return Buffer(RenderTargetSurface::Resolved).ColorView();
    }
    FramebufferResult RenderTarget::OnResize(unsigned w, unsigned h)
    {
        auto desc = m_Description; desc.Storage.Width = w; desc.Storage.Height = h;
        return Reconfigure(desc);
    }
    FramebufferResult RenderTarget::RenderSize(const Math::Vec2f& size)
    {
        if (!std::isfinite(size.x) || !std::isfinite(size.y) || size.x < 0 || size.y < 0 || size.x > 8192 || size.y > 8192)
            return std::unexpected(InvalidSize());
        return OnResize(static_cast<unsigned>(size.x), static_cast<unsigned>(size.y));
    }
    FramebufferResult RenderTarget::SetSamples(int samples)
    {
        if (samples < 1) return std::unexpected(InvalidSize());
        auto desc = m_Description; desc.Storage.Samples = static_cast<unsigned>(samples);
        return Reconfigure(desc);
    }

    // Standalone renderbuffer and uniform-buffer owners use typed failure transport.
    std::expected<RenderBufferObject, FramebufferError> RenderBufferObject::Create(
        unsigned int width, unsigned int height, unsigned int samples)
    {
        RenderBufferObject candidate;
        if (auto resized = candidate.Resize(width, height, samples); !resized)
            return std::unexpected(resized.error());
        return candidate;
    }

	RenderBufferObject::~RenderBufferObject()
	{
		if (m_ID) glDeleteRenderbuffers(1, &m_ID);
	}

	void RenderBufferObject::Swap(RenderBufferObject& other) noexcept
	{
		std::swap(m_ID, other.m_ID);
        std::swap(m_Charge, other.m_Charge);
		std::swap(m_Width, other.m_Width);
		std::swap(m_Height, other.m_Height);
		std::swap(m_Samples, other.m_Samples);
	}

	RenderBufferObject::RenderBufferObject(RenderBufferObject&& other) noexcept
	{
		Swap(other);
	}

	RenderBufferObject& RenderBufferObject::operator=(RenderBufferObject&& other) noexcept
	{
		if (this != &other)
		{
			RenderBufferObject retired(std::move(other));
			Swap(retired);
		}
		return *this;
	}

    FramebufferResult RenderBufferObject::Resize(unsigned int width, unsigned int height, unsigned int samples)
    {
        const auto reject = [&](FramebufferErrorCode code, const char* message) {
            return std::unexpected(FramebufferError{code, message, width, height, samples});
        };
        if (!width || !height || !samples)
            return reject(FramebufferErrorCode::InvalidDescription, "Renderbuffer dimensions and sample count must be positive");
        GLint maxSize = 0, maxSamples = 0, previous = 0;
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxSize);
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        if (maxSize <= 0 || maxSamples <= 0 || width > static_cast<unsigned int>(maxSize)
            || height > static_cast<unsigned int>(maxSize) || samples > static_cast<unsigned int>(maxSamples))
            return reject(FramebufferErrorCode::Unsupported, "Renderbuffer dimensions or samples exceed context limits");
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &previous);
        RenderBufferObject candidate;
        if (!candidate.m_Charge.Resize(GpuMemoryKind::Viewport, std::uint64_t(width)*height*samples*4))
            return reject(FramebufferErrorCode::Allocation, "GPU memory budget exceeded allocating renderbuffer");
        struct RestoreBinding
        {
            GLint previous;
            bool committed = false;
            ~RestoreBinding() { if (!committed) glBindRenderbuffer(GL_RENDERBUFFER, previous); }
        } restore{previous};
        glGenRenderbuffers(1, &candidate.m_ID);
        if (!candidate.m_ID)
            return reject(FramebufferErrorCode::Allocation, "Renderbuffer name allocation failed");
        glBindRenderbuffer(GL_RENDERBUFFER, candidate.m_ID);
        GLint bound = 0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &bound);
        if (static_cast<unsigned int>(bound) != candidate.m_ID)
            return reject(FramebufferErrorCode::InvalidOperation, "Renderbuffer binding failed");
        if (samples > 1)
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height);
        else
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
        GLint actualWidth = 0, actualHeight = 0, actualSamples = 0, format = 0;
        glGetNamedRenderbufferParameteriv(candidate.m_ID, GL_RENDERBUFFER_WIDTH, &actualWidth);
        glGetNamedRenderbufferParameteriv(candidate.m_ID, GL_RENDERBUFFER_HEIGHT, &actualHeight);
        glGetNamedRenderbufferParameteriv(candidate.m_ID, GL_RENDERBUFFER_SAMPLES, &actualSamples);
        glGetNamedRenderbufferParameteriv(candidate.m_ID, GL_RENDERBUFFER_INTERNAL_FORMAT, &format);
        // Preserve pending driver errors for the existing diagnostics. Query the
        // fresh allocation, allowing implementations to round sample counts up.
        if (actualWidth != static_cast<GLint>(width) || actualHeight != static_cast<GLint>(height)
            || format != GL_DEPTH24_STENCIL8 || (samples > 1 ? actualSamples < static_cast<GLint>(samples) : actualSamples != 0))
            return reject(FramebufferErrorCode::Storage, "Renderbuffer storage allocation failed");
        candidate.m_Width = width;
        candidate.m_Height = height;
        candidate.m_Samples = samples;
        Swap(candidate);
        restore.committed = true;
        return {};
    }

    template<UniformType Type>
    std::expected<UniformBufferObject<Type>, UniformBufferError> UniformBufferObject<Type>::Create(
        unsigned int max_size, unsigned int bind_point)
    {
        using namespace Math;
        UniformBufferObject candidate;
        candidate.m_MaxSize = max_size;
        candidate.m_BindingPoint = bind_point;
        if constexpr (Type == UniformType::VEC2F) candidate.m_UniformTypeSize = sizeof(Vec2f);
        else if constexpr (Type == UniformType::VEC3F) candidate.m_UniformTypeSize = sizeof(Vec3f);
        else if constexpr (Type == UniformType::VEC4F) candidate.m_UniformTypeSize = sizeof(Vec4f);
        else if constexpr (Type == UniformType::MATRIX_2_2) candidate.m_UniformTypeSize = sizeof(Mat2);
        else if constexpr (Type == UniformType::MATRIX_3_3) candidate.m_UniformTypeSize = sizeof(Mat3);
        else if constexpr (Type == UniformType::MATRIX_4_4) candidate.m_UniformTypeSize = sizeof(Mat4);
        const auto reject = [&](UniformBufferErrorCode code, const char* message) {
            return std::unexpected(UniformBufferError{code, "UniformBufferObject::Create", message,
                max_size, bind_point, candidate.m_UniformTypeSize});
        };
        if (!max_size || !candidate.m_UniformTypeSize)
            return reject(UniformBufferErrorCode::InvalidDescription, "Uniform buffer element count and type must be valid");
        if (max_size > static_cast<std::size_t>((std::numeric_limits<GLsizeiptr>::max)()) / candidate.m_UniformTypeSize)
            return reject(UniformBufferErrorCode::SizeOverflow, "Uniform buffer size exceeds the GL byte-size limit");
        const auto bytes = static_cast<GLsizeiptr>(max_size) * candidate.m_UniformTypeSize;
        if (!candidate.m_Charge.Resize(GpuMemoryKind::Submission, static_cast<std::uint64_t>(bytes)))
            return reject(UniformBufferErrorCode::Allocation, "GPU memory budget exceeded allocating uniform buffer");
        GLint maxBindings = 0, previous = 0, previousIndexed = 0;
        GLint64 previousStart = 0, previousSize = 0;
        glGetIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
        if (maxBindings <= 0 || bind_point >= static_cast<unsigned int>(maxBindings))
            return reject(UniformBufferErrorCode::InvalidBinding, "Uniform buffer binding point exceeds context limits");
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &previous);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, bind_point, &previousIndexed);
        glGetInteger64i_v(GL_UNIFORM_BUFFER_START, bind_point, &previousStart);
        glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE, bind_point, &previousSize);
        struct RestoreBindings
        {
            unsigned int point;
            GLint generic, indexed;
            GLint64 start, size;
            bool publishing = false, committed = false;
            ~RestoreBindings()
            {
                if (committed) return;
                if (publishing)
                {
                    if (indexed && size) glBindBufferRange(GL_UNIFORM_BUFFER, point, indexed, start, size);
                    else glBindBufferBase(GL_UNIFORM_BUFFER, point, indexed);
                }
                glBindBuffer(GL_UNIFORM_BUFFER, generic);
            }
        } restore{bind_point, previous, previousIndexed, previousStart, previousSize};
        glGenBuffers(1, &candidate.m_UBO);
        if (!candidate.m_UBO)
            return reject(UniformBufferErrorCode::Allocation, "Uniform buffer name allocation failed");
        glBindBuffer(GL_UNIFORM_BUFFER, candidate.m_UBO);
        GLint bound = 0;
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &bound);
        if (static_cast<unsigned>(bound) != candidate.m_UBO)
            return reject(UniformBufferErrorCode::Binding, "Uniform buffer binding failed");
        glBufferData(GL_UNIFORM_BUFFER, bytes, nullptr, GL_STATIC_DRAW);
        GLint64 allocatedBytes = 0;
        glGetBufferParameteri64v(GL_UNIFORM_BUFFER, GL_BUFFER_SIZE, &allocatedBytes);
        if (allocatedBytes != bytes)
            return reject(UniformBufferErrorCode::Storage, "Uniform buffer storage allocation failed");
        restore.publishing = true;
        glBindBufferBase(GL_UNIFORM_BUFFER, bind_point, candidate.m_UBO);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, bind_point, &bound);
        if (static_cast<unsigned>(bound) != candidate.m_UBO)
            return reject(UniformBufferErrorCode::Binding, "Uniform buffer indexed binding failed");
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &bound);
        if (bound != 0)
            return reject(UniformBufferErrorCode::Binding, "Uniform buffer unbind failed");
        restore.committed = true;
        return candidate;
    }

	template<UniformType Type>
	UniformBufferObject<Type>::~UniformBufferObject()
	{
		if (m_UBO) glDeleteBuffers(1, &m_UBO);
	}

	template<UniformType Type>
	void UniformBufferObject<Type>::Swap(UniformBufferObject& other) noexcept
	{
		std::swap(m_UBO, other.m_UBO);
        std::swap(m_Charge, other.m_Charge);
		std::swap(m_MaxSize, other.m_MaxSize);
		std::swap(m_BindingPoint, other.m_BindingPoint);
		std::swap(m_UniformTypeSize, other.m_UniformTypeSize);
	}

	template<UniformType Type>
	UniformBufferObject<Type>::UniformBufferObject(UniformBufferObject&& other) noexcept
	{
		Swap(other);
	}

	template<UniformType Type>
	UniformBufferObject<Type>& UniformBufferObject<Type>::operator=(UniformBufferObject&& other) noexcept
	{
		if (this != &other)
		{
			UniformBufferObject retired(std::move(other));
			Swap(retired); // The replaced resource retires here on the calling context thread.
		}
		return *this;
	}

	template class UniformBufferObject<UniformType::VEC2F>;
	template class UniformBufferObject<UniformType::VEC3F>;
	template class UniformBufferObject<UniformType::VEC4F>;
	template class UniformBufferObject<UniformType::MATRIX_2_2>;
	template class UniformBufferObject<UniformType::MATRIX_3_3>;
	template class UniformBufferObject<UniformType::MATRIX_4_4>;



}
