#include "gepch.h"
#include "Renderer/FrameSubmission.h"
#include "Renderer/SceneShaderReload.h"
#include "Renderer/PassTiming.h"
#include "Core/RenderTarget.h"
#include "Core/RuntimeAssets.h"
#include "Core/GEngine.h"
#include "Core/LaunchConfig.h"
#include "Core/GLContextThread.h"
#include "Core/RenderCounters.h"
#include "../Assets/ShaderBackend.h"
#include "../Assets/TextureBackend.h"
#include "../Core/FramebufferBackend.h"
#include "../Core/OpeningTrace.h"
#include "GLPassState.h"
#include "SceneShaderProgram.h"
#include "SceneShaderSources.h"
#include "EnvironmentProcessing.h"
#include "DrawOrdering.h"
#include "ShadowCulling.h"
#include "ShadowPool.h"
#include "RenderCpuBacking.h"
#include "SubmissionUploads.h"
#include "LightAssignment.h"
#include "IrradianceField.h"
#include "ReflectionVisibility.h"
#include "DirectionalLightmap.h"
#include "HighFidelityLighting.h"
#include <cstring>
#include <format>
#include <new>
#include <bit>
#include <map>
#include <cstdlib>
#include <renderdoc/renderdoc_app.h>

#include "../Mesh/GeometryArena.h"

namespace GEngine
{
    namespace
    {
        using Asset::Shader;
        using State = RenderBackend::GLStateCache;
        using Code = SubmissionCode;
        std::unexpected<SubmissionError> Error(const char* op, Code code)
        { return std::unexpected(SubmissionError{op, code}); }
        void BindProgram(const Shader& shader)
        {
            Asset::ShaderBackendAccess::RequireBindable(shader);
            State::Get().Program(Asset::ShaderBackendAccess::Program(shader));
        }
        GLint Location(const Shader& shader, const char* name)
        {
            const auto& locations = Asset::ShaderBackendAccess::Uniforms(shader);
            const auto found = locations.find(std::string_view(name));
            return found == locations.end() ? -1 : found->second;
        }
        void SetUniform(const Shader& s, const char* n, int v) { glUniform1i(Location(s, n), v); }
        void SetUniform(const Shader& s, const char* n, unsigned v) { glUniform1ui(Location(s, n), v); }
        void SetUniform(const Shader& s, const char* n, bool v) { SetUniform(s, n, int(v)); }
        void SetUniform(const Shader& s, const char* n, const glm::mat4& v) { glUniformMatrix4fv(Location(s, n), 1, GL_FALSE, glm::value_ptr(v)); }
        void SetShadowSamplers(const Shader& shader, unsigned first) {
            SetUniform(shader, "shadowMap", int(first));
            SetUniform(shader, "pointShadowDepthMap", int(first+1));
            SetUniform(shader, "spotShadowMap", int(first+2));
        }

        // Owner-authorized, single-run Phase 09 diagnostics. Queries/readback only;
        // no attachment, clear, shader, matrix or coverage substitution.
        bool PointDiagnosticEnabled()
        {
            const auto* root = EngineContext::TryGet();
            if (const auto* launch = root ? root->LaunchConfiguration() : nullptr)
                return launch->pointShadowDiagnostic;
            const auto* value=SDL_getenv("GENGINE_PRE_EDITOR_POINT_SHADOW_DIAGNOSTIC");
            return value && std::string_view(value)=="1";
        }
        unsigned pointDiagnosticRun{}, pointDiagnosticActive{};
        GLuint pointDiagnosticTexture{}, pointDiagnosticFramebuffer{}, pointDiagnosticProgram{};
        RENDERDOC_API_1_6_0* pointGpuCapture{};
        void PointGpuCaptureBegin()
        {
            const auto* root = EngineContext::TryGet();
            const auto* launch = root ? root->LaunchConfiguration() : nullptr;
            const auto* enabled =
                launch ? nullptr : SDL_getenv("GENGINE_PRE_EDITOR_POINT_GPU_CAPTURE");
            const bool requested =
                launch ? launch->pointGpuCapture : enabled && std::string_view(enabled) == "1";
            if (!requested || pointDiagnosticActive != 1)
                return;
            const auto module=GetModuleHandleA("renderdoc.dll");
            const auto get=module?reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(module,"RENDERDOC_GetAPI")):nullptr;
            if(get && get(eRENDERDOC_API_Version_1_6_0,reinterpret_cast<void**>(&pointGpuCapture))) {
                pointGpuCapture->StartFrameCapture(SDL_GL_GetCurrentContext(),nullptr);
                pointGpuCapture->SetCaptureTitle("Phase09 point-shadow solid and discarded boundaries");
                Log::GetCoreLogger()->info("PH09_GPU_CAPTURE_BEGIN active={} pid={}",pointGpuCapture->IsFrameCapturing(),GetCurrentProcessId());
            } else Log::GetCoreLogger()->info("PH09_GPU_CAPTURE_UNAVAILABLE");
        }
        void PointGpuCaptureEnd()
        {
            if(pointGpuCapture && pointDiagnosticActive==2) {
                const auto success=pointGpuCapture->EndFrameCapture(SDL_GL_GetCurrentContext(),nullptr);
                Log::GetCoreLogger()->info("PH09_GPU_CAPTURE_END success={} captures={}",success,pointGpuCapture->GetNumCaptures());
            }
        }
        void PointDiagnosticErrors(const char* stage)
        {
            for(unsigned i=0;i<32;++i) {
                const auto error=glGetError();
                Log::GetCoreLogger()->info("PH09_POINT_DIAG_ERROR run={} stage={} code={}",pointDiagnosticActive,stage,error);
                if(error==GL_NO_ERROR) break;
            }
        }
        void PointDiagnosticState(const char* stage)
        {
            PointDiagnosticErrors(stage);
            GLint draw{},read{},program{},type{},object{},level{},layered{},layer{},face{},box[4]{},viewport[4]{};
            GLboolean write{}; GLdouble clear{};
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
            glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetDoublev(GL_DEPTH_CLEAR_VALUE,&clear);
            glGetBooleanv(GL_DEPTH_WRITEMASK,&write);glGetIntegerv(GL_SCISSOR_BOX,box);glGetIntegerv(GL_VIEWPORT,viewport);
            const auto attachment=[&](GLenum key,GLint& value) { glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,key,&value); };
            attachment(GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,type);attachment(GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,object);
            if(type==GL_TEXTURE) {
                attachment(GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,level);attachment(GL_FRAMEBUFFER_ATTACHMENT_LAYERED,layered);
                attachment(GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LAYER,layer);attachment(GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE,face);
            }
            Log::GetCoreLogger()->info("PH09_POINT_DIAG_STATE run={} stage={} draw={} read={} expected_fbo={} type={} object={} expected_texture={} level={} layered={} layer={} cube_face={} complete={} clear={} write={} scissor={} discard={} program={} expected_program={} viewport={},{},{},{} box={},{},{},{}",
                pointDiagnosticActive,stage,draw,read,pointDiagnosticFramebuffer,type,object,pointDiagnosticTexture,level,layered,layer,face,
                glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER),clear,unsigned(write),unsigned(glIsEnabled(GL_SCISSOR_TEST)),unsigned(glIsEnabled(GL_RASTERIZER_DISCARD)),
                program,pointDiagnosticProgram,viewport[0],viewport[1],viewport[2],viewport[3],box[0],box[1],box[2],box[3]);
            PointDiagnosticErrors("state_queries");
        }
        void PointDiagnosticDepth(const char* stage)
        {
            // Match the calibrated observer's transfer layout and restore all
            // changed GL state exactly, including state-cache-visible bindings.
            constexpr GLenum keys[]{GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_PIXELS,GL_PACK_SKIP_ROWS,
                GL_PACK_IMAGE_HEIGHT,GL_PACK_SKIP_IMAGES,GL_PACK_SWAP_BYTES,GL_PACK_LSB_FIRST};
            GLint pack{},active{},cube{};std::array<GLint,8> saved{};
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
            for(unsigned i=0;i<saved.size();++i) { glGetIntegerv(keys[i],&saved[i]);glPixelStorei(keys[i],i==0?1:0); }
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP,&cube);
            glBindTexture(GL_TEXTURE_CUBE_MAP,pointDiagnosticTexture);
            std::vector<float> values(128*128);
            for(unsigned face=0;face<6;++face) {
                glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,0,GL_DEPTH_COMPONENT,GL_FLOAT,values.data());
                std::size_t occupied{},sentinel{};float minimum=1,maximum=0;
                for(float v:values) { occupied+=v<1;sentinel+=v==.75f;minimum=(std::min)(minimum,v);maximum=(std::max)(maximum,v); }
                Log::GetCoreLogger()->info("PH09_POINT_DIAG_FACE run={} stage={} face={} count={} covered={} sentinel={} min={} max={}",
                    pointDiagnosticActive,stage,face,values.size(),occupied,sentinel,minimum,maximum);
                // Lossless run-length encoding of every IEEE-754 float bit pattern.
                for(std::size_t i=0;i<values.size();) {
                    const auto bits=std::bit_cast<unsigned>(values[i]);std::size_t end=i+1;
                    while(end<values.size() && std::bit_cast<unsigned>(values[end])==bits) ++end;
                    Log::GetCoreLogger()->info("PH09_POINT_DIAG_DEPTH run={} stage={} face={} first={} count={} bits={}",pointDiagnosticActive,stage,face,i,end-i,bits);
                    i=end;
                }
            }
            glBindTexture(GL_TEXTURE_CUBE_MAP,cube);glActiveTexture(active);glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
            for(unsigned i=0;i<saved.size();++i) glPixelStorei(keys[i],saved[i]);
            PointDiagnosticErrors("depth_readback_restore");
        }
        void PointDiagnosticDraw(std::size_t count,unsigned base)
        {
            GLint program{},linked{},vertices{},input{},output{},attached{};
            glGetIntegerv(GL_CURRENT_PROGRAM,&program);
            glGetProgramiv(program,GL_LINK_STATUS,&linked);glGetProgramiv(program,GL_ATTACHED_SHADERS,&attached);
            glGetProgramiv(program,GL_GEOMETRY_VERTICES_OUT,&vertices);glGetProgramiv(program,GL_GEOMETRY_INPUT_TYPE,&input);
            glGetProgramiv(program,GL_GEOMETRY_OUTPUT_TYPE,&output);
            const auto uniform=[&](const char* name) { GLuint value{};const auto loc=glGetUniformLocation(program,name);if(loc>=0) glGetUniformuiv(program,loc,&value);return value; };
            const auto mask=uniform("geShadowLayers"),kind=uniform("geShadowKind"),instanced=uniform("geInstanced"),actualBase=uniform("geInstanceBase");
            Log::GetCoreLogger()->info("PH09_POINT_DIAG_DRAW run={} program={} expected_program={} linked={} attached={} geometry_vertices={} geometry_input={} geometry_output={} mask={} kind={} instanced={} base={} requested_base={} count={}",
                pointDiagnosticActive,program,pointDiagnosticProgram,linked,attached,vertices,input,output,mask,kind,instanced,actualBase,base,count);
            const auto block=glGetUniformBlockIndex(program,"GEngineFrame");GLint binding{};GLuint buffer{};GLint64 start{};
            if(block!=GL_INVALID_INDEX) {
                glGetActiveUniformBlockiv(program,block,GL_UNIFORM_BLOCK_BINDING,&binding);
                glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING,binding,reinterpret_cast<GLint*>(&buffer));
                glGetInteger64i_v(GL_UNIFORM_BUFFER_START,binding,&start);
                const char* name="gePointMatrices[0]";GLuint index{};GLint offset{},stride{},matrixStride{},rowMajor{};
                glGetUniformIndices(program,1,&name,&index);
                if(index!=GL_INVALID_INDEX) {
                    glGetActiveUniformsiv(program,1,&index,GL_UNIFORM_OFFSET,&offset);glGetActiveUniformsiv(program,1,&index,GL_UNIFORM_ARRAY_STRIDE,&stride);
                    glGetActiveUniformsiv(program,1,&index,GL_UNIFORM_MATRIX_STRIDE,&matrixStride);glGetActiveUniformsiv(program,1,&index,GL_UNIFORM_IS_ROW_MAJOR,&rowMajor);
                    Log::GetCoreLogger()->info("PH09_POINT_DIAG_UBO run={} block={} binding={} buffer={} start={} index={} offset={} stride={} matrix_stride={} row_major={}",
                        pointDiagnosticActive,block,binding,buffer,start,index,offset,stride,matrixStride,rowMajor);
                    for(unsigned face=0;face<6;++face) {
                        std::array<float,16> values{};glGetNamedBufferSubData(buffer,start+offset+face*stride,sizeof(values),values.data());
                        for(unsigned i=0;i<values.size();++i) Log::GetCoreLogger()->info("PH09_POINT_DIAG_MATRIX run={} face={} element={} bits={} value={}",pointDiagnosticActive,face,i,std::bit_cast<unsigned>(values[i]),values[i]);
                    }
                }
            }
            if(instanced) {
                GLint instances{};GLint64 offset{};glGetIntegeri_v(GL_SHADER_STORAGE_BUFFER_BINDING,1,&instances);glGetInteger64i_v(GL_SHADER_STORAGE_BUFFER_START,1,&offset);
                for(std::size_t i=0;i<count;++i) {
                    RenderBackend::PackedInstance value{};glGetNamedBufferSubData(instances,offset+(actualBase+i)*sizeof(value),sizeof(value),&value);
                    Log::GetCoreLogger()->info("PH09_POINT_DIAG_INSTANCE run={} instance={} mask={}",pointDiagnosticActive,i,kind<4?value.identity1[kind]:0);
                }
            }
            PointDiagnosticErrors("draw_queries");
        }

        struct TargetRestore
        {
            GLint draw{}, read{}, viewport[4]{}, program{}, vao{};
            TargetRestore()
            {
                glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
                glGetIntegerv(GL_VIEWPORT, viewport);
                glGetIntegerv(GL_CURRENT_PROGRAM, &program);
                glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
            }
            ~TargetRestore()
            {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
                glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
                glUseProgram(program);
                glBindVertexArray(vao);
            }
        };
        SceneShaders::Recipe CoverageRecipe(RenderPass pass, bool multiSelection = false, bool sampleSelection = false, bool vertexLayers = false)
        {
            const bool selection=pass==RenderPass::SelectionMask, spot=pass==RenderPass::SpotShadow;
            const bool picking=pass==RenderPass::Picking || selection, point=pass==RenderPass::PointShadow;
            const bool ownerIds=pass==RenderPass::Picking && multiSelection;
            std::string defines;
            if (selection) defines += "#define SELECTION\n";
            if (picking) defines += "#define PICKING\n";
            if (point) defines += "#define POINT\n";
            if (spot) defines += "#define SPOT\n";
            if (vertexLayers) defines += "#define VERTEX_LAYERS\n";
            if (ownerIds) defines += "#define OWNER_IDS\n";
            if (sampleSelection) defines += "#define MULTISAMPLE\n";
            if (multiSelection) defines += "#define MULTIPLE_CLASSES\n";
            const bool packets=vertexLayers && !point && GeometryArena::SupportsObjectDraws();
            const auto key = (unsigned(packets)<<16) | (unsigned(pass)<<3) | (unsigned(multiSelection)<<2) | (unsigned(sampleSelection)<<1) | unsigned(vertexLayers);
            const bool geometry = !picking && !spot && !vertexLayers;
            const SceneShaders::Input vertex{Asset::VERTEX, "coverage.vert"}, fragment{Asset::FRAGMENT, "coverage.frag"};
            const SceneShaders::Input layers{Asset::GEOMETRY, point ? "shadow_point.geom" : "shadow_directional.geom"};
            const char* label = selection ? "Selection mask" : picking ? "Picking" : point ? "Point shadow" :
                spot ? "Spot shadow" : "Directional shadow";
            auto recipe = SceneShaders::Files(label,
                geometry ? std::initializer_list{vertex, fragment, layers} : std::initializer_list{vertex, fragment},
                key, std::move(defines), [vertexLayers,packets](Asset::ShaderStage stage, std::string& source) {
                    auto packed = RenderBackend::PackedStage(std::move(source), false, {}, stage);
                    if (!packed) throw std::runtime_error(DescribeSceneResourceError(packed.error()));
                    source = std::move(*packed);
                    if (vertexLayers && stage == Asset::VERTEX)
                        source.insert(source.find('\n')+1, "#extension GL_ARB_shader_viewport_layer_array : require\n");
                    if(packets && stage==Asset::VERTEX)
                        source.insert(source.find('\n')+1,"#extension GL_ARB_shader_draw_parameters : require\n#define GE_LAYER_PACKETS 1\n");
                });
            recipe.coverage = true;
            return recipe;
        }
        std::expected<Shader, SubmissionError> CoverageProgram(RenderPass pass, bool multiSelection = false, bool sampleSelection = false, bool vertexLayers = false)
        {
            const auto recipe = CoverageRecipe(pass, multiSelection, sampleSelection, vertexLayers);
            std::string diagnostic;
            auto result = SceneShaders::Create(recipe, pass == RenderPass::PointShadow && PointDiagnosticEnabled() ? &diagnostic : nullptr);
            if (!result) return std::unexpected(SubmissionError{"coverage shader",result.error()});
            if (!diagnostic.empty()) Log::GetCoreLogger()->info("PH09_POINT_DIAG_GEOMETRY program={} source_begin\n{}\nPH09_POINT_DIAG_GEOMETRY source_end",Asset::ShaderBackendAccess::Program(*result),diagnostic);
            return std::move(*result);
        }
        GLenum Factor(BlendFactor value)
        {
            switch(value) { case BlendFactor::Zero:return GL_ZERO; case BlendFactor::One:return GL_ONE;
            case BlendFactor::SourceAlpha:return GL_SRC_ALPHA; case BlendFactor::OneMinusSourceAlpha:return GL_ONE_MINUS_SRC_ALPHA; }
            Asset::AssetDetail::RequireInvariant(false); return GL_ONE;
        }
        void Toggle(GLenum capability,bool enabled) { State::Get().Toggle(capability,enabled); }
        void Apply(const RenderPassDesc& pass,const glm::vec4* background=nullptr)
        {
            RenderBackend::ApplyPassState(State::Get(),pass);
            if(background)State::Get().ClearColor(background->r,background->g,background->b,background->a);
            GLbitfield clear{};
            if(pass.colorLoad==PassLoad::Clear) clear|=GL_COLOR_BUFFER_BIT;
            if(pass.depthLoad==PassLoad::Clear) clear|=GL_DEPTH_BUFFER_BIT;
            if(pointDiagnosticActive && pass.pass==RenderPass::PointShadow) PointDiagnosticState("before_clear");
            if(clear) glClear(clear);
            if(pointDiagnosticActive && pass.pass==RenderPass::PointShadow) { PointDiagnosticState("after_clear");PointDiagnosticDepth("after_clear"); }
        }
        std::expected<glm::mat4, SubmissionError> LightMatrix(const FrameCamera& camera,
                                                              const FrameSubmissionDesc& desc,
                                                              glm::vec3 direction, double nearPlane,
                                                              double farPlane,unsigned resolution=0,
                                                              std::span<const RenderDetail::ShadowCasterInput> casters={},
                    std::span<const RenderDetail::ShadowPool::ProjectedBounds> projected={},
                    RenderDetail::ShadowPool::CascadeFit* lastFit=nullptr,bool mirrored=false,
                    RenderDetail::ShadowPool::Envelope scene={})
        {
            std::array<glm::vec4, 8> corners;
            if (const auto* snapshot = camera.Snapshot())
            {
                auto slice = snapshot->SliceCorners(nearPlane, farPlane);
                if (!slice)
                    return Error("camera snapshot cascade slice", Code::InvalidCamera);
                for (std::size_t i = 0; i < corners.size(); ++i)
                    corners[i] = glm::vec4(glm::vec3((*slice)[i]), 1);
            }
            else
            {
                // Retained legacy adapter. Modern slices use the authoritative snapshot.
                const auto inverse = glm::inverse(
                    glm::perspective(desc.cameraFov, desc.cameraAspect,
                                     static_cast<float>(nearPlane), static_cast<float>(farPlane)) *
                    camera.view);
                std::size_t i = 0;
                for (int x = 0; x != 2; ++x)
                    for (int y = 0; y != 2; ++y)
                        for (int z = 0; z != 2; ++z)
                        {
                            const auto p =
                                inverse * glm::vec4(2.f * x - 1, 2.f * y - 1, 2.f * z - 1, 1);
                            corners[i++] = p / p.w;
                        }
            }
            // Preserve the existing light fit and depth expansion for both projections.
            glm::vec3 center(0.f);
            for (const auto& corner : corners)
                center += glm::vec3(corner);
            center /= 8.f;
            if(resolution){
                const auto up=std::abs(direction.y)>.99f?glm::vec3(0,0,1):glm::vec3(0,1,0);
                const auto basis=glm::lookAt(glm::vec3(0),-direction,up);
                float radius=0.f;
                for(const auto& p:corners)radius=std::max(radius,glm::distance(glm::vec3(p),center));
                // A rotation-invariant bounding sphere, padded for the largest
                // admitted kernel, leaves room for snapping and cascade overlap.
                radius=std::ceil(radius*16.f)/16.f;
                const float extent=radius/(1.f-std::min(.5f,28.f/float(resolution)));
                const float texel=2.f*extent/float(resolution);
                if(!(texel>0.f) || !std::isfinite(texel))return Error("cascade texel scale",Code::InvalidShadowSettings);
                const auto c=glm::vec3(basis*glm::vec4(center,1));
                auto xy=resolution>2?glm::round(glm::vec2(c)/texel)*texel:glm::vec2(c);
                float lo=c.z-radius,hi=c.z+radius;
                const float depthStep=std::max(texel,.125f);
                // A fitted cascade can stay on its exact texel grid while the camera moves
                // inside it. Prove coverage of the current slice, including the overlap and
                // largest filter, before testing the upstream casters in that footprint.
                constexpr float roundoff=32.f*std::numeric_limits<float>::epsilon();
                if(mirrored && resolution>=32){
                    // Use a deterministic cell on the same light-space texel
                    // lattice. Prove each axis independently, including the
                    // primary filter guard. Keep the depth interval inside
                    // the ordinary sphere until real casters extend it.
                    const float pitch=float(resolution/32u)*texel;
                    auto cell=glm::round(glm::vec2(c)/pitch)*pitch;
                    const float zPitch=std::max(depthStep,std::floor(.0625f*radius/depthStep)*depthStep);
                    float nearZ=std::ceil(lo/zPitch)*zPitch,farZ=std::floor(hi/zPitch)*zPitch;
                    for(const auto& corner:corners){
                        const auto q=glm::vec3(basis*corner);
                        const float error=roundoff*(1.f+glm::dot(glm::abs(glm::vec3(corner)),glm::vec3(1.f)));
                        for(int j=0;j<2;++j)
                            if(std::abs(q[j]-cell[j])+14.f*texel+error>=extent)cell[j]=xy[j];
                        nearZ=std::min(nearZ,q.z-error);
                        farZ=std::max(farZ,q.z+error);
                    }
                    xy=cell;lo=nearZ;hi=farZ;
                }
                bool canHold=!mirrored && lastFit && lastFit->extent==extent && !projected.empty();
                if(canHold){
                    for(const auto& corner:corners){
                        const auto q=glm::vec3(basis*corner);
                        const float error=roundoff*(1.f+glm::dot(glm::abs(glm::vec3(corner)),glm::vec3(1.f)));
                        const auto footprint=glm::abs(glm::vec2(q)-lastFit->center)+14.f*texel+error;
                        if(!glm::all(glm::lessThan(footprint,glm::vec2(extent))) ||
                           !(lastFit->low+depthStep+error<q.z && q.z<lastFit->high-depthStep-error)){
                            canHold=false;
                            break;
                        }
                    }
                }
                if(!projected.empty()){
                    for(const auto& bounds:projected){
                        if(!bounds.valid){canHold=false;lo=std::min(lo,c.z-10.f*radius);hi=std::max(hi,c.z+10.f*radius);continue;}
                        if(canHold){
                            const float pad=roundoff*(1.f+glm::dot(glm::abs(bounds.center)+bounds.radius,glm::vec3(1.f)));
                            const bool overlaps=glm::all(glm::lessThanEqual(glm::abs(glm::vec2(bounds.center)-lastFit->center),
                                glm::vec2(extent+pad)+glm::vec2(bounds.radius)));
                            const bool insideDepth=bounds.center.z-bounds.radius.z>=lastFit->low+pad &&
                                bounds.center.z+bounds.radius.z<=lastFit->high-pad;
                            if(!std::isfinite(pad) || (overlaps && !insideDepth))canHold=false;
                        }
                        if(glm::any(glm::greaterThan(glm::abs(glm::vec2(bounds.center)-xy),glm::vec2(extent)+glm::vec2(bounds.radius))))continue;
                        lo=std::min(lo,bounds.center.z-bounds.radius.z);hi=std::max(hi,bounds.center.z+bounds.radius.z);
                    }
                }else for(const auto& caster:casters){
                    if(!RenderDetail::CullableShadowBounds(caster.bounds)){
                        lo=std::min(lo,c.z-10.f*radius);hi=std::max(hi,c.z+10.f*radius);continue;
                    }
                    const glm::vec3 a(glm::make_vec3(caster.bounds.minimum.data()));
                    const glm::vec3 b(glm::make_vec3(caster.bounds.maximum.data()));
                    const auto midpoint=glm::vec3(basis*glm::vec4((a+b)*.5f,1));
                    const auto half=(b-a)*.5f;
                    const glm::mat3 axes(glm::abs(glm::vec3(basis[0])),glm::abs(glm::vec3(basis[1])),glm::abs(glm::vec3(basis[2])));
                    const auto spread=axes*half;
                    if(glm::any(glm::greaterThan(glm::abs(glm::vec2(midpoint)-xy),glm::vec2(extent)+glm::vec2(spread))))continue;
                    lo=std::min(lo,midpoint.z-spread.z);hi=std::max(hi,midpoint.z+spread.z);
                }
                lo=std::floor(lo/depthStep)*depthStep-depthStep;hi=std::ceil(hi/depthStep)*depthStep+depthStep;
                // An older, wider Z interval would lose depth precision.
                RenderDetail::ShadowPool::CascadeFit fit{xy,extent,lo,hi};
                if(canHold && lastFit->high-lastFit->low<=hi-lo)fit=*lastFit;
                if(lastFit){
                    *lastFit=fit;
                    if(scene.valid && glm::all(glm::lessThan(glm::abs(glm::vec2(scene.center))+
                       glm::vec2(scene.half),glm::vec2(texel*1048576.f))))
                        return lastFit->Window(basis,glm::vec2(c),radius,resolution,scene,casters,projected);
                    lastFit->windowed=false;
                    lastFit->depthRemap={};
                    if(mirrored)lastFit->opticalShift=(fit.center-glm::vec2(c))/extent;
                }
                return glm::ortho(fit.center.x-extent,fit.center.x+extent,
                    fit.center.y-extent,fit.center.y+extent,-fit.high,-fit.low)*basis;
            }
            const auto view = glm::lookAt(center + direction, center, glm::vec3(0,1,0));
            glm::vec3 lo((std::numeric_limits<float>::max)()), hi((std::numeric_limits<float>::lowest)());
            for (const auto& p : corners) { const glm::vec3 v(view*p); lo = glm::min(lo,v); hi = glm::max(hi,v); }
            lo.z = lo.z < 0 ? lo.z * 10.f : lo.z / 10.f;
            hi.z = hi.z < 0 ? hi.z / 10.f : hi.z * 10.f;
            return glm::ortho(lo.x, hi.x, lo.y, hi.y, lo.z, hi.z) * view;
        }
        std::array<glm::mat4,6> PointMatrices(glm::vec3 p, float nearPlane, float farPlane, float aspect)
        {
            const auto projection = glm::perspective(glm::radians(90.f), aspect, nearPlane, farPlane);
            const glm::vec3 directions[]{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
            const glm::vec3 up[]{{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
            std::array<glm::mat4,6> result;
            for (std::size_t i=0; i<6; ++i) result[i] = projection * glm::lookAt(p,p+directions[i],up[i]);
            return result;
        }
        std::expected<void, Asset::TextureError> BindTexture(const Asset::TextureView& texture, unsigned unit,
                                                            unsigned channel=4)
        {
            using Backend=Asset::AssetDetail::TextureBackend;
            auto name=channel<4?Backend::ScalarName(texture,channel):Backend::Name(texture);
            if(!name) return std::unexpected(name.error());
            auto& state=State::Get();
            if(unit>=static_cast<unsigned>(state.textureUnits))
                return std::unexpected(Asset::TextureError{Asset::TextureErrorCode::InvalidUnit,{},"Texture unit exceeds the context limit"});
            state.Texture(unit,Asset::AssetDetail::TextureBackend::Target(texture),*name);
            return {};
        }
        std::expected<void, SubmissionError> MaterialTextures(const PreparedMaterialBinding& material, const Shader& shader,
            const PreparedMaterialBinding* previous, bool assignUnits, bool paired)
        {
            if (previous == &material && !assignUnits) return {};
            const auto slots = material.Source()->Declaration()->Textures();
            const auto prior = previous ? previous->Textures() : std::span<const ResolvedMaterialTexture>{};
            for (std::size_t i=0; i<slots.size(); ++i)
            {
                const auto& texture = material.Textures()[i];
                const auto unit = slots[i].bindingIndex;
                if (assignUnits) SetUniform(shader, slots[i].declaration.name.c_str(), int(unit));
                // Slots use consecutive units. Leases distinguish different published versions.
                const bool split=texture.texture && Asset::AssetDetail::TextureBackend::Split(*texture.texture);
                if (!split && i < prior.size() && texture.texture.Get() == prior[i].texture.Get() &&
                    texture.sampler.Get() == prior[i].sampler.Get()) continue;
                if (!texture.texture) {
                    // Optional unbound slots are represented by shader constants.
                    State::Get().Texture(unit, GL_TEXTURE_2D, 0);
                    State::Get().Sampler(unit, 0);
                    continue;
                }
                // The same logical image can serve different scalar channels
                // in successive materials. Select the view from this packet.
                unsigned channel=4;
                const auto& slot=slots[i].declaration.name;
                if(paired && (slot=="albedoMap" || slot=="normalMap" || slot=="metallicMap" || slot=="roughnessMap")){
                    State::Get().Texture(unit,GL_TEXTURE_2D,Asset::AssetDetail::TextureBackend::PlaneName(
                        *texture.texture,slot=="roughnessMap"?1:0));
                    if(auto bound=texture.sampler->Bind(unit);!bound)
                        return std::unexpected(SubmissionError{"paired material sampler",bound.error()});
                    continue;
                }
                if(split){
                    const auto& name=slots[i].declaration.name;
                    const unsigned shift=name=="metallicMap"?0:name=="roughnessMap"?2:name=="aoMap"?4:6;
                    if(shift<6){
                        channel=0;
                        const auto parameters=material.Source()->Declaration()->Parameters();
                        for(size_t j=0;j<parameters.size();++j)
                            if(parameters[j].declaration.name=="materialChannels")
                                channel=(material.PackedWords()[material.Parameters()[j].wordOffset]>>shift)&3u;
                    }
                }
                if (auto bound = BindTexture(Asset::TextureView(texture.texture),unit,channel); !bound)
                    return std::unexpected(SubmissionError{"material texture", bound.error()});
                if (auto bound = texture.sampler->Bind(unit); !bound)
                    return std::unexpected(SubmissionError{"material sampler", bound.error()});
            }
            return {};
        }
        struct PreparedDraw
        {
            // Layer membership is per instance, independent of shared material identity.

            const DrawItem* draw{};
            const FrameResources* resources{};
            const ScenePipeline* role{};
            std::size_t submesh{};
            int pixel = -1;
            std::array<unsigned,2> shadowMasks{};
            unsigned selectionClass{};
            unsigned outlineOwner{},sceneSlot{},packetOwners{};
            GeometryArena::Range sceneRange{};
            int lightmapFirst=-1;
            bool lightmapCells=false, responseUV=false;
            unsigned pixelOwner{},projectedOwner{};
            bool projectedReplay{},primaryOpaque{},shadowReceiver{};
            unsigned layers{},glossyLayers{};
            bool denseMask{},extendedMask{},planarReceiver{};
        };
        // A second conservative bound for a single word of finite Points.
        // Each entry contains three independent axial slices. The camera
        // assignment still owns the list and the order of accumulation.
        struct PointSlabs {
            static constexpr unsigned Cells=64;
            std::array<std::array<unsigned,3>,Cells> masks{};
            std::array<float,3> origin{},scale{};

            bool Build(std::span<const RenderBackend::PackedLight> points) {
                if(points.size()<=RenderBackend::SparseLocalLights || points.size()>32)return false;
                for(unsigned axis=0;axis<3;++axis){
                    double lo=std::numeric_limits<double>::max(),hi=-lo;
                    for(const auto& light:points){
                        const auto& p=light.positionRange;
                        lo=std::min(lo,double(p[axis])-p[3]);
                        hi=std::max(hi,double(p[axis])+p[3]);
                    }
                    if(!(hi-lo>1.e-6 && hi-lo<1.e18 && std::abs(lo)<1.e18))return false;
                    origin[axis]=float(lo);
                    scale[axis]=float(Cells/(hi-lo));
                    for(unsigned i=0;i<points.size();++i){
                        const auto& p=points[i].positionRange;
                        double center=p[axis],radius=p[3],base=origin[axis];
                        // Bound float subtraction, distance and cell rounding.
                        radius+=64*std::numeric_limits<float>::epsilon()*
                            (1.+std::abs(center)+radius+std::abs(base));
                        const auto cell=[&](double x){
                            return unsigned(std::clamp((x-base)*scale[axis],0.,double(Cells-1)));
                        };
                        const unsigned last=cell(center+radius);
                        for(unsigned j=cell(center-radius);j<=last;++j)masks[j][axis]|=1u<<i;
                    }
                }
                return true;
            }
        };
        // Fixed Point depths see static architecture. A small set of live
        // procedural boxes can be intersected exactly without allocating cube
        // pages, redrawing that architecture or shadowing the paired panes.
        struct MovingBoxes {
            static constexpr unsigned Limit=8;
            std::array<std::array<float,12>,Limit> transforms{};
            std::array<WorldBounds,Limit> bounds{};
            std::array<unsigned,Limit> layers{};
            unsigned count{};

            void Collect(std::span<const EntityRenderId> ids,std::span<const size_t> casters,const PreparedDraw* draws) {
                if(ids.empty() || ids.size()>Limit)return;
                for(auto index:casters){
                    const auto& d=draws[index];
                    const auto& draw=*d.draw;
                    if(std::ranges::find(ids,draw.entity)==ids.end() ||
                       d.resources->Material().Pipeline().Alpha()!=AlphaMode::Opaque ||
                       d.resources->Mesh()->Submeshes().size()!=1 || draw.submesh.elementCount!=36)continue;
                    const auto local=d.resources->Mesh()->Bounds();
                    if(local.empty || count>=Limit)continue;
                    auto world=TransformBounds(local,draw.worldTransform);
                    if(!RenderDetail::CullableShadowBounds(world))continue;
                    glm::dmat4 frame(draw.worldTransform);
                    for(unsigned i=0;i<3;++i){
                        frame[3]+=frame[i]*local.sphereCenter[i];
                        frame[i]*=.5*(local.maximum[i]-local.minimum[i]);
                    }
                    if(!(std::abs(glm::determinant(frame))>1.e-12))continue;
                    auto inverse=glm::inverse(frame);
                    auto& rows=transforms[count];
                    for(int c=0;c<4;++c)for(int r=0;r<3;++r)rows[3*c+r]=float(inverse[c][r]);
                    if(!std::ranges::all_of(rows,[](float v){return std::isfinite(v);}))continue;
                    bounds[count]=world;layers[count]=draw.layers;
                    ++count;
                }
            }

            unsigned Mask(const std::array<float,4>& light,unsigned visible) const {
                unsigned mask=0;
                for(unsigned i=0;i<count;++i)if(layers[i]&visible){
                    double distance2=0;
                    for(int axis=0;axis<3;++axis){
                        const auto& box=bounds[i];
                        const double gap=std::max({0.,double(box.minimum[axis])-light[axis],
                                                    double(light[axis])-box.maximum[axis]});
                        distance2+=gap*gap;
                    }
                    if(distance2<double(light[3])*light[3])mask|=1u<<i;
                }
                return mask;
            }
        };
        // For a perspective camera at grazing incidence a D24 tie can
        // select an occluded sample on the wrong side of a sharp cut in
        // the surface field. Expand occupied depth only, keeping X,Y,W,
        // the far endpoint, the camera, visibility and cascade fits fixed.
        // We require a clear sphere containing the entire skipped frustum.
        // Lack of proof leaves the original depth transform in place.
        glm::mat4 RasterProjection(const RenderFrame& frame, const FrameSubmissionDesc& desc,
                                    std::span<const PreparedDraw> draws,bool enabled)
        {
            const auto& eye=frame.Cameras()[0];
            const auto& p=eye.projection;
            if(!enabled || !eye.Snapshot() || !desc.directionalLightmap || !desc.directionalLightmap->directSides ||
               !desc.highFidelity || desc.highFidelity->layout!=LightmapLayout::SurfaceOpponent ||
               !desc.reflectionGeometryCurrent || !desc.reflectionVisibility || desc.reflectionVisibility->planes ||
               desc.localProbe || desc.irradianceField || (desc.depthLines && !desc.depthLines->vertices.empty()) ||
               p[2][3]!=-1.f || p[3][3]!=0.f || p[2][2]<=-1.01f || p[2][2]>=-1.f || p[3][2]>=0.f ||
               p[0][0]<=0.f || p[1][1]<=0.f || p[0][1]!=0.f || p[1][0]!=0.f ||
               p[0][2]!=0.f || p[1][2]!=0.f || p[3][0]!=0.f || p[3][1]!=0.f ||
               p[0][3]!=0.f || p[1][3]!=0.f)return p;
            const glm::dvec3 center(eye.worldPosition);
            const double x=(1.+std::abs(p[2][0]))/p[0][0], y=(1.+std::abs(p[2][1]))/p[1][1];
            const double corner=std::sqrt(1.+x*x+y*y);
            // A cap on the search radius and narrow tests bounds the CPU
            // work. Neither cap can promote an unverified interval.
            constexpr double limit=1.125;
            double clear2=limit*limit;
            std::size_t remaining=65536;
            const auto distance=[&](glm::dvec3 lo,glm::dvec3 hi){
                const auto v=glm::clamp(center,lo,hi)-center;
                return glm::dot(v,v);
            };
            if(glm::any(glm::greaterThan(glm::abs(center),glm::dvec3(512.))))return p;
            for(const auto& d:draws){
                if(d.role->kind==SceneMaterialKind::Sky)continue;
                if(d.role->kind!=SceneMaterialKind::Lit || d.lightmapFirst<0)return p;
                const auto& mesh=*d.resources->Mesh().Get();
                const auto& model=d.draw->worldTransform;
                if(mesh.UpdateIntent()!=MeshUpdateIntent::Static || mesh.IndexFormat()==MeshIndexFormat::None)return p;
                auto bounds=mesh.Bounds();
                if(bounds.empty)return p;
                // Avoid cancellation in a large-coordinate local basis.
                for(int row=0;row!=3;++row){
                    double radius=std::abs(model[3][row]);
                    for(int axis=0;axis!=3;++axis)
                        radius+=std::abs(model[axis][row])*std::max(std::abs(bounds.minimum[axis]),std::abs(bounds.maximum[axis]));
                    if(!(radius<512.))return p;
                }
                if(const auto* range=GeometryArena::Surface(mesh,d.submesh)){
                    for(int a=0;a!=3;++a){bounds.minimum[a]=range->lo[a];bounds.maximum[a]=range->hi[a];}
                }
                const auto lower=[&](const WorldBounds& b){
                    return b.CanCull()?distance(glm::make_vec3(b.minimum.data()),glm::make_vec3(b.maximum.data())):0.;
                };
                const auto coarse=TransformBounds(bounds,model);
                if(!coarse.CanCull())return p;
                if(lower(coarse)>=clear2)continue;
                const auto examine=[&](const WorldBounds& b,std::size_t first,std::size_t count){
                    const double bound=lower(b);
                    if(bound>=clear2)return;
                    if(count>remaining){clear2=bound;return;}
                    remaining-=count;
                    clear2=std::min(clear2,SceneRenderResources::TriangleBoxDistanceSquared(
                        d.draw->mesh,d.resources->Mesh().Revision(),first,count,model,eye.worldPosition));
                };
                const auto& sub=d.draw->submesh;
                if(const auto* group=ShadowGeometry::Find(mesh,d.submesh,model)){
                    std::size_t next=sub.firstElement;
                    for(const auto& part:group->parts){
                        if(part.first!=next)return p;
                        examine(part.world,part.first,part.count);
                        next+=part.count;
                    }
                    if(next-sub.firstElement!=sub.elementCount)return p;
                }else examine(coarse,sub.firstElement,sub.elementCount);
                if(!(clear2>0.))return p;
            }
            for(const auto& line:frame.DebugLines())
                clear2=std::min(clear2,distance(glm::dvec3(glm::min(line.start,line.end)),glm::dvec3(glm::max(line.start,line.end))));
            // k is a power of two. NDC z' = 1 + k(z-1) is monotonic and
            // represents the same far plane exactly. Bound the new near
            // distance with the actual coefficients and the off-axis corner.
            // Leave 1 cm for the float transforms of these bounded inputs.
            for(float k=64.f;k>=2.f;k*=.5f){
                const float a=(p[2][2]+1.f)*k-1.f, b=p[3][2]*k;
                if(double(-b)/(1.-a)*corner+.01<std::sqrt(clear2)){
                    glm::mat4 result=p;
                    result[2][2]=a;result[3][2]=b;
                    return result;
                }
            }
            return p;
        }

        struct alignas(16) SceneObjectRow {
            RenderBackend::MatrixWords model{};
            std::array<GLuint,4> range{},surface{},entityId{},meshId{},materialId{},domains{};
            bool operator==(const SceneObjectRow&) const = default;
        };
        static_assert(offsetof(SceneObjectRow,range)==64 && offsetof(SceneObjectRow,surface)==80 &&
                      offsetof(SceneObjectRow,entityId)==96 && offsetof(SceneObjectRow,meshId)==112 &&
                      offsetof(SceneObjectRow,materialId)==128 && offsetof(SceneObjectRow,domains)==144 &&
                      sizeof(SceneObjectRow)==160);
        template<class Tag> std::array<GLuint,4> SceneHandle(const Asset::AssetHandle<Tag>& h) {
            return {h.index,GLuint(h.generation),GLuint(h.generation>>32),GLuint(h.registry)};
        }
        struct SceneSlotKey {
            EntityRenderId entity;
            Asset::MeshHandle mesh;
            Asset::MaterialInstanceHandle material;
            std::size_t submesh{};
            auto operator<=>(const SceneSlotKey&) const = default;
        };
        struct SceneSeed { GLuint slot, delta, count, mask; bool operator==(const SceneSeed&) const=default; };
        static_assert(sizeof(SceneSeed)==16);
        struct ScenePacket { GLuint vao{}; GLenum indexType{}; bool cull{}; SceneSeed seed{}; GLuint coverage{}; bool operator==(const ScenePacket&) const=default; };
        struct SceneResident {
            static constexpr unsigned maxRows=8192,maxCommands=16384;
            static constexpr GLuint noSlot=0;
            struct Slot { SceneSlotKey key{}; std::uint64_t seen{}; };
            std::map<SceneSlotKey,GLuint> byKey;
            std::vector<Slot> slots{1};
            std::vector<SceneObjectRow> rows{1};
            std::vector<GLuint> ordinals,unused,changed;
            std::vector<ScenePacket> packets;
            std::vector<GeometryArena::Command> commands;
            std::uint64_t epoch{},rowWrites{},rowBytes{};
            std::size_t capacity{};
            GLuint objects{};
            GpuMemoryCharge objectStorage, depthCommandStorage;
            struct Stream {
                GLuint command{};
                GpuMemoryCharge storage;
                std::size_t slots{};
                struct Batch { GLuint vao;GLenum type;bool cull;std::size_t first,count;GLuint coverage; };
                std::vector<ScenePacket> lastInput;
                std::vector<Batch> batches;
                std::uint64_t rangeVersion{};
            };
            std::array<Stream,RenderDetail::ShadowPool::MaxOwners> streams{};
            std::vector<GLuint> coverageRows;
            std::size_t totalSlots{};
            static constexpr std::size_t maxTotal=32768;
            bool Admit(unsigned owner,std::size_t needed) {
                auto& stream=streams[owner];
                if(needed<=stream.slots)return true;
                const auto slots=std::bit_ceil(needed);
                if(slots>maxCommands || slots>maxTotal-(totalSlots-stream.slots))return false;
                if(!stream.storage.Resize(GpuMemoryKind::Submission,slots*sizeof(GeometryArena::Command)))return false;
                if(!stream.command)glCreateBuffers(1,&stream.command);
                glNamedBufferData(stream.command,GLsizeiptr(slots*sizeof(GeometryArena::Command)),nullptr,GL_STREAM_DRAW);
                totalSlots+=slots-stream.slots;stream.slots=slots;stream.lastInput.clear();return true;
            }

            Shader projective,radial,occluder;
            GLuint depthCommands{},fragmentQuery{};
            std::uint64_t rangeVersion{1},pickTableHits{},stageEntry{},setupTicks{},poolTicks{};
            bool queryPending{},queryActive{};
            bool probe=SDL_getenv("GENGINE_STUDY_WORK_PROBE") && SDL_GL_ExtensionSupported("GL_ARB_pipeline_statistics_query");
            std::vector<ScenePacket> occluders,previousDepthInputs;
            std::vector<Stream::Batch> depthBatches;
            std::uint64_t depthVersion{},depthTriangles{};
            std::size_t depthSlots{};
            std::vector<GeometryArena::Command> depthDraws;
            std::uint64_t partialOwners{},fullLayerPixels{},updatedLayerPixels{},reusedCommands{},prepassDraws{},prepassTriangles{},fragmentInvocations{},fragmentEpoch{};
            void BeginFragmentCount(){
                if(!probe)return;
                if(queryPending){
                    GLint ready{};glGetQueryObjectiv(fragmentQuery,GL_QUERY_RESULT_AVAILABLE,&ready);
                    if(ready){
                        GLuint64 result{};glGetQueryObjectui64v(fragmentQuery,GL_QUERY_RESULT,&result);
                        fragmentInvocations=result;queryPending=false;
                    }
                }
                if(!queryPending && epoch%101==0){
                    if(!fragmentQuery)glGenQueries(1,&fragmentQuery);
                    glBeginQuery(GL_FRAGMENT_SHADER_INVOCATIONS_ARB,fragmentQuery);queryActive=true;fragmentEpoch=epoch;
                }
            }
            void EndFragmentCount(){
                if(queryActive){glEndQuery(GL_FRAGMENT_SHADER_INVOCATIONS_ARB);queryPending=true;queryActive=false;}
            }
            bool log=SDL_getenv("GENGINE_STUDY_FRAME_CLOCK")!=nullptr;
            std::array<int,4> pointDepthStatus{-1,-1,-1,-1};
            FILE* counts{};
            std::uint64_t shadowInput{},shadowIssued{},shadowCalls{},shadowCommands{},surfaceItems{},surfaceCalls{},dispatches{},verified{};
            bool capable=GeometryArena::SupportsObjectDraws();
            ~SceneResident() {
                if(counts)std::fclose(counts);
                if(depthCommands)glDeleteBuffers(1,&depthCommands);
                if(fragmentQuery)glDeleteQueries(1,&fragmentQuery);
                if(objects)glDeleteBuffers(1,&objects);
                for(const auto& stream:streams){if(stream.command)glDeleteBuffers(1,&stream.command);}
            }
            void ResetClockCounters() {
                partialOwners=fullLayerPixels=updatedLayerPixels=0;reusedCommands=prepassDraws=prepassTriangles=fragmentInvocations=0;
                shadowInput=shadowIssued=shadowCalls=shadowCommands=surfaceItems=surfaceCalls=dispatches=verified=rowWrites=rowBytes=0;
            }
            void WriteCounters() {
                if(!log)return;
                if(!counts) {
                    fopen_s(&counts,"gpu-scene.csv","w");
                    if(!counts)return;
                    std::fputs("qpc,epoch,residentSlots,objectCapacityBytes,uploadedRows,uploadedBytes,shadowInputTriangleLayers,shadowIssuedTriangleLayers,shadowApiCalls,shadowCommandRecords,surfaceItems,surfaceApiCalls,computeDispatches,verifiedCommands,reusedCommands,prepassDraws,prepassTriangles,fragmentInvocations,fragmentEpoch,gridDispatches,gridBytes,pickingTableHits,staticSetupUs,shadowPoolUs,partialOwners,fullLayerPixels,updatedLayerPixels\n",counts);
                }
                std::fprintf(counts,"%.9f,%llu,%zu,%zu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%zu,%llu,%.3f,%.3f,%llu,%llu,%llu\n",
                    double(SDL_GetPerformanceCounter())/double(SDL_GetPerformanceFrequency()),epoch,byKey.size(),capacity*sizeof(SceneObjectRow),rowWrites,rowBytes,
                    shadowInput,shadowIssued,shadowCalls,shadowCommands,surfaceItems,surfaceCalls,dispatches,verified,reusedCommands,prepassDraws,prepassTriangles,fragmentInvocations,fragmentEpoch,0ull,std::size_t{},pickTableHits,
                    setupTicks*(1e6/double(SDL_GetPerformanceFrequency())),poolTicks*(1e6/double(SDL_GetPerformanceFrequency())),partialOwners,fullLayerPixels,updatedLayerPixels);
            }
            void DropTable() {
                if(!objects && byKey.empty())return;
                if(objects)glDeleteBuffers(1,&objects);
                objects=0;capacity=0;++rangeVersion;byKey.clear();unused.clear();ordinals.clear();slots.resize(1);rows.resize(1);
            }
            bool Prepare(PreparedDraw* draws,std::size_t count,const RenderBackend::MaterialBatch& materials) {
                ++epoch;ResetClockCounters();changed.clear();
                if(!capable || count<96 || count>maxRows){DropTable();return false;}
                ordinals.resize(count);
                bool membership=false;
                for(std::size_t i=0;i<count;++i) {
                    auto& p=draws[i];const auto& draw=*p.draw;
                    const auto range=GeometryArena::Resolve(*p.resources->Mesh().Get());
                    if(!range.vao || !p.role->typedMaterial || !draw.entity || !draw.material ||
                       draw.submesh.firstElement>UINT_MAX-range.firstIndex || draw.submesh.elementCount>UINT_MAX) {
                        if(ordinals[i])membership=true;
                        ordinals[i]=0;continue;
                    }
                    SceneSlotKey key{draw.entity,draw.mesh,draw.material,p.submesh};
                    GLuint id=ordinals[i];
                    if(!id || slots[id].key!=key) {
                        membership=true;
                        if(const auto it=byKey.find(key);it!=byKey.end())id=it->second;
                        else {
                            if(!unused.empty()){id=unused.back();unused.pop_back();}
                            else if(slots.size()<=maxRows){id=GLuint(slots.size());slots.emplace_back();rows.emplace_back();}
                            else {ordinals[i]=0;continue;}
                            slots[id]={key,0};byKey.emplace(key,id);
                        }
                        ordinals[i]=id;
                    }
                    SceneObjectRow row;
                    std::copy_n(glm::value_ptr(draw.worldTransform),16,row.model.begin());
                    row.range={range.firstIndex+GLuint(draw.submesh.firstElement),GLuint(draw.submesh.elementCount),std::bit_cast<GLuint>(range.baseVertex),GLuint(p.submesh)};
                    // A checked surface address occupies at most 31 bits. The
                    // other bit carries the original receive-shadows flag.
                    const auto address=p.pixelOwner?p.pixelOwner:
                        p.lightmapFirst<0 ? unsigned(-1-p.lightmapFirst) : unsigned(p.lightmapFirst);
                    row.surface={materials.offsets[draw.resources],draw.layers,
                        (address<<1u)|unsigned(draw.receiveShadows),draw.submesh.materialSlot};
                    row.entityId=SceneHandle(draw.entity);row.meshId=SceneHandle(draw.mesh);row.materialId=SceneHandle(draw.material);
                    row.domains={GLuint(draw.entity.registry>>32),GLuint(draw.mesh.registry>>32),GLuint(draw.material.registry>>32),0};
                    // One authored entity may contain multiple independently transformed parts with matching handles.
                    // An ambiguous duplicate takes the existing per-draw path without replacing the first row.
                    if(slots[id].seen==epoch && rows[id]!=row)continue;
                    slots[id].seen=epoch;
                    if(rows[id]!=row){if(rows[id].range!=row.range)++rangeVersion;rows[id]=row;changed.push_back(id);}
                    p.sceneSlot=id;p.sceneRange=range;
                }
                if(membership || lastCount!=count || byKey.size()>count) {
                    for(auto it=byKey.begin();it!=byKey.end();) {
                        if(slots[it->second].seen==epoch){++it;continue;}
                        unused.push_back(it->second);slots[it->second].key={};it=byKey.erase(it);
                    }
                }
                lastCount=count;
                if(byKey.empty())return false;
                if(!objects)glCreateBuffers(1,&objects);
                if(rows.size()>capacity) {
                    const auto needed=(std::min)(std::bit_ceil(rows.size()),std::size_t(maxRows+1));
                    if(!objectStorage.Resize(GpuMemoryKind::Submission,needed*sizeof(SceneObjectRow)))return false;
                    capacity=needed;
                    glNamedBufferData(objects,GLsizeiptr(capacity*sizeof(SceneObjectRow)),nullptr,GL_DYNAMIC_DRAW);
                    glNamedBufferSubData(objects,0,GLsizeiptr(rows.size()*sizeof(SceneObjectRow)),rows.data());
                    rowWrites=rows.size();
                } else if(!changed.empty()) {
                    std::sort(changed.begin(),changed.end());
                    for(std::size_t i=0;i<changed.size();) {
                        std::size_t end=i+1;while(end<changed.size() && changed[end]==changed[end-1]+1)++end;
                        glNamedBufferSubData(objects,GLintptr(changed[i])*sizeof(SceneObjectRow),GLsizeiptr(end-i)*sizeof(SceneObjectRow),rows.data()+changed[i]);
                        rowWrites+=end-i;i=end;
                    }
                }
                rowBytes=rowWrites*sizeof(SceneObjectRow);
                return true;
            }
            std::size_t lastCount{};
        };
        struct SceneBindings {
            using Binding=RenderBackend::UploadBindings::Binding;
            std::array<Binding,3> old{};
            GLint indirect{};
            SceneBindings() {
                for(unsigned i=0;i<old.size();++i)old[i]=RenderBackend::UploadBindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,4+i);
                glGetIntegerv(GL_DRAW_INDIRECT_BUFFER_BINDING,&indirect);
            }
            ~SceneBindings(){
                for(unsigned i=0;i<old.size();++i)RenderBackend::UploadBindings::Restore(GL_SHADER_STORAGE_BUFFER,4+i,old[i]);
                glBindBuffer(GL_DRAW_INDIRECT_BUFFER,GLuint(indirect));
            }
        };

        unsigned ShadowResolution(Component::LightShadowQuality quality,unsigned inherited) noexcept
        {
            using Q=Component::LightShadowQuality;
            switch(quality){
            case Q::Low:return 1024;
            case Q::Medium:return 2048;
            case Q::High:return 4096;
            default:return inherited;
            }
        }
        // Include off-camera and non-casting receivers. The shadow page may
        // be sampled by an eye that is not part of the main visibility list.
        RenderDetail::ShadowPool::Envelope ShadowEnvelope(const RenderFrame& frame,const FrameSubmissionDesc& desc,
            const PreparedDraw* draws,std::span<const RenderDetail::ShadowCasterInput> casters,glm::vec3 direction)
        {
            if(!desc.shadowCullingEnabled || desc.retainShadowDepth ||
               (desc.highFidelity && desc.highFidelity->layout!=LightmapLayout::MixedSurface) || casters.empty())return {};
            const auto* storage=RenderCpu::FrameAccess::Storage(frame);
            const auto* snapshot=storage?std::get_if<RenderCpu::CpuOwner<const RenderCpu::DrawSnapshot>>(&storage->rows):nullptr;
            if(!snapshot || !*snapshot)return {};
            std::uint64_t elements=0;
            for(const auto& input:casters)elements+=input.key.submesh[1];
            if(elements<3*512*1024)return {};
            const auto up=std::abs(direction.y)>.99f?glm::vec3(0,0,1):glm::vec3(0,1,0);
            const glm::mat3 basis(glm::lookAt(glm::vec3(0),-direction,up));
            const glm::mat3 axes(glm::abs(basis[0]),glm::abs(basis[1]),glm::abs(basis[2]));
            glm::vec3 lo(std::numeric_limits<float>::max()),hi(-lo);
            glm::vec2 receiverDepth{lo.z,hi.z};
            auto include=[&](const WorldBounds& b,bool receiverOnly){
                if(!RenderDetail::CullableShadowBounds(b))return false;
                const auto a=glm::vec3(glm::make_vec3(b.minimum.data()));
                const auto z=glm::vec3(glm::make_vec3(b.maximum.data()));
                const auto c=basis*((a+z)*.5f);
                const auto error=64.f*std::numeric_limits<float>::epsilon()*(1.f+glm::dot(glm::abs(a)+glm::abs(z),glm::vec3(1.f)));
                if(!std::isfinite(error))return false;
                const auto r=axes*((z-a)*.5f)+error;
                lo=glm::min(lo,c-r);hi=glm::max(hi,c+r);
                if(receiverOnly){
                    receiverDepth.x=std::min(receiverDepth.x,c.z-r.z);
                    receiverDepth.y=std::max(receiverDepth.y,c.z+r.z);
                }
                return true;
            };
            for(const auto& row:casters)if(!include(row.bounds,false))return {};
            std::size_t ordinal=0;
            for(std::size_t i=0;i<frame.Draws().size();++i){
                while(ordinal<casters.size() && casters[ordinal].ordinal<i)++ordinal;
                if(ordinal<casters.size() && casters[ordinal].ordinal==i)continue;
                if(draws[i].role->kind==SceneMaterialKind::Lit && draws[i].draw->receiveShadows &&
                   !include((*snapshot)->inputs->values[i].bounds,true))return {};
            }
            return {(lo+hi)*.5f,(hi-lo)*.5f,true,receiverDepth};
        }
        unsigned RequiredDirectionalCascades(const RenderFrame& frame,const FrameSubmissionDesc& desc,
            const PreparedDraw* draws,std::span<const std::size_t> visible,double cameraNear)
        {
            constexpr unsigned layers=5;
            if(!desc.shadowCullingEnabled || desc.retainShadowDepth)return layers;
            const auto* storage=RenderCpu::FrameAccess::Storage(frame);
            const auto* snapshot=storage?std::get_if<RenderCpu::CpuOwner<const RenderCpu::DrawSnapshot>>(&storage->rows):nullptr;
            if(!snapshot || !*snapshot)return layers;
            // The receiver samples the next cascade throughout the final tenth of each split.
            std::array<double,layers-1> blendStart;
            for(unsigned i=0;i<blendStart.size();++i){
                const double end=desc.cascadeSplits[i],start=i?desc.cascadeSplits[i-1]:cameraNear;
                blendStart[i]=end-.1*(end-start);
            }
            const auto& view=frame.Cameras().front().view;
            unsigned required=1;
            for(auto i:visible){
                if(!draws[i].draw->receiveShadows || draws[i].role->kind!=SceneMaterialKind::Lit)continue;
                const auto& bounds=(*snapshot)->inputs->values[i].bounds;
                if(!RenderDetail::CullableShadowBounds(bounds))return layers;
                double farDepth=-double(view[3][2]),magnitude=std::abs(farDepth);
                for(unsigned axis=0;axis<3;++axis){
                    const double weight=-double(view[axis][2]);
                    farDepth+=weight*(weight<0?bounds.minimum[axis]:bounds.maximum[axis]);
                    magnitude+=std::abs(weight)*std::max(std::abs(bounds.minimum[axis]),std::abs(bounds.maximum[axis]));
                }
                // Include touching bounds and floating point error in the shader's view transform.
                farDepth+=32*std::numeric_limits<float>::epsilon()*(1+magnitude);
                if(!std::isfinite(farDepth))return layers;
                while(required<layers && farDepth>=blendStart[required-1])++required;
                if(required==layers)break;
            }
            return required;
        }
        // Point faces store radial depth. The perspective near plane only clips
        // primitives. Major-axis clearance to a caster AABB bounds the nearest
        // possible face depth, including rays through the cube's corners.
        float CasterNear(const RenderDetail::ShadowPool& pool,glm::vec3 position,
                         unsigned layers,float requested,float range)
        {
            double clearance=range;
            for(const auto& caster:pool.casters){
                if(!(caster.key.layers&layers))continue;
                const auto& box=caster.bounds;
                if(!RenderDetail::CullableShadowBounds(box)){clearance=0;break;}
                double gap=0;
                for(int i=0;i<3;i++){
                    gap=std::max(gap,double(box.minimum[i])-position[i]);
                    gap=std::max(gap,double(position[i])-box.maximum[i]);
                }
                clearance=std::min(clearance,gap);
                if(clearance==0)break;
            }
            // Loose bounds can include the emitter. Use the frustum roundoff
            // margin as a positive numerical floor. No change to depth bias.
            const float scale=std::max({std::abs(position.x),std::abs(position.y),std::abs(position.z),range});
            const float error=32*std::numeric_limits<float>::epsilon()*(1+scale);
            return std::min(requested,std::max(error,float(clearance)-error));
        }

        std::expected<void,SubmissionError> PrepareProjectShadows(RenderDetail::ShadowPool& pool,
            const RenderFrame& frame,const RenderFrame& geometry,const FrameSubmissionDesc& desc,const PreparedDraw* draws,
            std::span<const std::size_t> casters,std::span<const std::size_t> visible,
            const RenderBackend::MaterialBatch& materials,double cameraNear,double cameraFar,std::uint64_t externalBytes,
            bool reflected,bool wrapDepth)
        {
            pool.Begin();
            unsigned receiverLayers=0;
            for(auto index:visible)if(draws[index].draw->receiveShadows && draws[index].role->kind==SceneMaterialKind::Lit)
                receiverLayers|=draws[index].draw->layers;
            if(!receiverLayers){pool.FinishCasters();return pool.CheckBudget(desc.shadowByteBudget,externalBytes);}
            pool.casters.reserve(casters.size());
            for(auto index:casters){
                const auto& prepared=draws[index];const auto& draw=*prepared.draw;
                const auto& resources=*prepared.resources;const auto& material=resources.Material();
                auto& caster=pool.casters.emplace_back();
                auto& key=caster.key;key.entity=draw.entity;key.world=draw.worldTransform;
                key.submesh={draw.submesh.firstElement,draw.submesh.elementCount,draw.submesh.materialSlot};
                key.layers=draw.layers;key.mesh=resources.Mesh().Identity();key.meshRevision=resources.Mesh().Revision();
                key.cullFaces=material.Pipeline().Description().cull!=CullMode::None;
                caster.ordinal=index;
                const auto casterIndex=pool.casters.size()-1;
                const auto* prior=casterIndex<pool.priorCasters.size()?&pool.priorCasters[casterIndex]:nullptr;
                caster.bounds=prior && prior->key.mesh==key.mesh && prior->key.meshRevision==key.meshRevision &&
                    prior->key.world==key.world ? prior->bounds : TransformBounds(resources.Mesh()->Bounds(),key.world);
                if(material.Pipeline().Alpha()==AlphaMode::Masked){
                    std::copy_n(materials.words.get()+std::size_t(materials.offsets[draw.resources])*4,key.coverage.size(),key.coverage.begin());
                    key.coverage[3]=0;key.coverage[7]&=1u;
                    const auto slots=material.Source()->Declaration()->Textures();
                    for(std::size_t i=0;i<slots.size();++i)if(slots[i].declaration.name=="albedoMap"){
                        const auto& binding=material.Textures()[i];
                        if(binding.texture){key.alphaImage=binding.texture.Identity();key.imageRevision=binding.texture.Revision();}
                        if(binding.sampler){key.alphaSampler=binding.sampler.Identity();key.samplerRevision=binding.sampler.Revision();}
                        break;
                    }
                }
            }
            pool.FinishCasters();
            const auto& camera=frame.Cameras().front();
            unsigned directionalLayers=0;
            auto addKind=[&](auto sources,unsigned firstSlot,unsigned ordinalBase)->std::expected<void,SubmissionError>{
                using Light=std::remove_cv_t<typename decltype(sources)::element_type>;
                constexpr bool point=std::is_same_v<Light,PointLightData>;
                constexpr bool spot=std::is_same_v<Light,SpotLightData>;
                constexpr auto kind=spot?Component::RenderLightKind::Spot:point?Component::RenderLightKind::Point:Component::RenderLightKind::Directional;
                unsigned admitted=0;
                for(unsigned index=0;index<sources.size();++index){
                    const auto& light=sources[index];
                    if(!light.shadows.castShadows || !(light.layers&receiverLayers))continue;
                    RenderDetail::ShadowProjection p;p.kind=kind;p.light=light.entity;p.record=ordinalBase+index;
                    if constexpr(spot){
                        auto matrix=SpotShadowMatrix(light.position,light.direction,light.range,light.outerConeRadians);
                        if(!matrix)return Error("Spot shadow projection",Code::InvalidShadowSettings);
                        p.matrix[0]=*matrix;
                    }
                    if constexpr(point || spot){
                        CameraFrustum frustum;
                        if constexpr(spot){FrameCamera c;c.view=glm::mat4(1.f);c.projection=p.matrix[0];frustum=CameraFrustum::FromCamera(c);}
                        const bool potential=std::ranges::any_of(visible,[&](std::size_t i){
                            const auto& d=draws[i];
                            if(!d.draw->receiveShadows || d.role->kind!=SceneMaterialKind::Lit || !(d.draw->layers&light.layers))return false;
                            const auto bounds=TransformBounds(d.resources->Mesh()->Bounds(),d.draw->worldTransform);
                            const auto range=RenderDetail::TestShadowRange(bounds,{light.position,light.range});
                            if constexpr(spot)return RenderDetail::TestShadowVolume(bounds,frustum,range)!=BoundsVisibility::Outside;
                            else return range!=BoundsVisibility::Outside;
                        });
                        if(!potential)continue;
                    }
                    constexpr unsigned capacity=spot?MaxViewSpotShadows:2u;
                    if(admitted==capacity)return std::unexpected(SubmissionError{std::format(
                        "View {}: light {} exceeds the {} simultaneous {} shadow owners. Disable Cast Shadow on one light.",
                        camera.entity.index,light.entity.index,capacity,spot?"Spot":point?"Point":"Directional"),Code::InvalidShadowSettings});
                    p.receiverLayers=light.layers;p.appearance=light.shadows.appearance;
                    // Resolve only the receiver filter. Keep the authored light and depth inputs intact.
                    p.appearance.filter=p.appearance.EffectiveFilter(desc.shadowFilter);
                    const auto quality=p.appearance.quality;
                    p.resolution=ShadowResolution(quality,desc.projectShadowResolution);
                    if constexpr(point){
                        p.layers=6;p.position=light.position;p.range=light.range;
                        if(p.range<=desc.pointNear)return Error("Point shadow near plane exceeds its range",Code::InvalidShadowSettings);
                        p.nearPlane=desc.highFidelity && desc.highFidelity->layout!=LightmapLayout::MixedSurface ?
                            CasterNear(pool,p.position,p.receiverLayers,desc.pointNear,p.range) : desc.pointNear;
                        p.matrix=PointMatrices(p.position,p.nearPlane,p.range,1.f);
                    }else if constexpr(spot){
                        p.layers=1;p.position=light.position;p.direction=light.direction;p.range=light.range;
                        p.spot=light.shadows.spot;p.resolution=ShadowResolution(quality,static_cast<unsigned>(p.spot.resolution));
                        p.nearPlane=SpotShadowNear(light.range);p.projectionScale=.5f/std::tan(light.outerConeRadians);
                    }else{
                        p.layers=5;p.view=camera.entity;p.direction=-light.direction;
                        // Primary view depths do not bound a mirrored ray. All
                        // five ordinary cascade images are already reserved.
                        if(!directionalLayers)directionalLayers=reflected?p.layers:
                            RequiredDirectionalCascades(geometry,desc,draws,visible,cameraNear);
                        RenderDetail::ShadowPool::Fit key{p.light,p.view,p.direction,camera.view,camera.projection,cameraNear,cameraFar};
                        std::copy_n(desc.cascadeSplits.begin(),key.splits.size(),key.splits.begin());
                        key.resolution=p.resolution;key.casters=pool.casterRevision;key.fittedLayers=directionalLayers;key.reflected=reflected;
                        // The optional light frame contains only a camera and
                        // merged light records. Geometry lives in the source frame.
                        if(wrapDepth && pool.casters.size()>=128 && p.resolution>=1024 && std::has_single_bit(p.resolution))
                            key.envelope=ShadowEnvelope(geometry,desc,draws,pool.casters,p.direction);
                        if(key==pool.fits[admitted])p.matrix=pool.fittedMatrices[admitted];
                        else {
                          auto& cache=pool.projectionBounds[admitted];
                          if(pool.casters.size()<=8192){
                              const bool moved=cache.direction!=p.direction;
                              cache.direction=p.direction;cache.rows.resize(pool.casters.size());
                              const auto up=std::abs(p.direction.y)>.99f?glm::vec3(0,0,1):glm::vec3(0,1,0);
                              const auto basis=glm::lookAt(glm::vec3(0),-p.direction,up);
                              const glm::mat3 axes(glm::abs(glm::vec3(basis[0])),glm::abs(glm::vec3(basis[1])),glm::abs(glm::vec3(basis[2])));
                              for(std::size_t j=0;j<pool.casters.size();++j){
                                  const auto& caster=pool.casters[j];auto& row=cache.rows[j];
                                  if(!moved && row.version==caster.depthVersion)continue;
                                  row.version=caster.depthVersion;row.valid=RenderDetail::CullableShadowBounds(caster.bounds);
                                  if(!row.valid)continue;
                                  const glm::vec3 low(glm::make_vec3(caster.bounds.minimum.data())),high(glm::make_vec3(caster.bounds.maximum.data()));
                                  row.center=glm::vec3(basis*glm::vec4((low+high)*.5f,1));row.radius=axes*((high-low)*.5f);
                              }
                          }else cache.rows.clear();
                          // The same conservative receiver envelope governs fitting and depth generation.
                          // A retained depth request requires all five projections.
                          std::fill(p.matrix.begin()+directionalLayers,p.matrix.end(),glm::mat4(1.f));
                          const auto& priorFit=pool.fits[admitted];
                          const bool sameView=priorFit.light==key.light && priorFit.view==key.view && priorFit.direction==key.direction &&
                              priorFit.envelope.valid==key.envelope.valid && priorFit.resolution==key.resolution &&
                              priorFit.projection==key.projection &&
                              priorFit.nearPlane==key.nearPlane && priorFit.farPlane==key.farPlane && priorFit.splits==key.splits;
                          for(unsigned n=0;n<directionalLayers;++n){
                            const double start=n?desc.cascadeSplits[n-1]:cameraNear;
                            const double prior=n>1?desc.cascadeSplits[n-2]:cameraNear;
                            const double nearEdge=n?std::max(cameraNear,start-.1*(start-prior)):cameraNear;
                            const double farEdge=n+1==p.layers?cameraFar:desc.cascadeSplits[n];
                            auto& placement=pool.cascadeFits[admitted][n];
                            // A retained grid only proves coverage of the primary slice.
                            // Off-frustum hits use the margin to blend cascades, so the
                            // grid (including depth) must be a function of this pose.
                            if(!sameView || n>=priorFit.fittedLayers)placement={};
                            auto fit=LightMatrix(camera,desc,p.direction,nearEdge,farEdge,p.resolution,pool.casters,cache.rows,&placement,reflected,key.envelope);
                            if(!fit)return std::unexpected(fit.error());
                            p.matrix[n]=*fit;
                          }
                        }
                        pool.fits[admitted]=key;pool.fittedMatrices[admitted]=p.matrix;
                        // A power-of-two edge makes the camera displacement
                        // exact in texels. Guard integer addressing on large worlds.
                        p.wrapped=key.envelope.valid;
                        for(unsigned i=0;p.wrapped && i<directionalLayers;++i){
                            const auto cells=glm::vec2(p.matrix[i][3])*(.5f*p.resolution);
                            p.wrapped=pool.cascadeFits[admitted][i].windowed &&
                                glm::all(glm::lessThan(glm::abs(cells),glm::vec2(1048576.f))) &&
                                cells==glm::round(cells);
                        }
                    }
                    p.requiredLayers=(point || spot)?p.layers:directionalLayers;
                    if(auto ready=pool.Prepare(firstSlot+admitted,p,desc.shadowByteBudget,externalBytes,desc.shadowCullingEnabled);!ready)return ready;
                    ++admitted;
                }
                return {};
            };
            if(auto r=addKind(frame.DirectionalLights(),0,0);!r)return r;
            if(auto r=addKind(frame.PointLights(),2,static_cast<unsigned>(frame.DirectionalLights().size()));!r)return r;
            if(auto r=addKind(frame.SpotLights(),pool.FirstSpot,static_cast<unsigned>(frame.DirectionalLights().size()+frame.PointLights().size()));!r)return r;
            return pool.CheckBudget(desc.shadowByteBudget,externalBytes);
        }
        struct InstanceGroup { std::size_t index{}, count=1; unsigned base{}; };
        // A view submits serially. Shader variants share one band of copied depth,
        // coverage and occupancy. Only non-depth writers need the projected mask.
        // The copy avoids sampling an attachment of the active overlay FBO.
        struct SelectionScratch
        {
            struct CoverageKey {
                FramebufferStorageHandle target;
                std::uint64_t selection{},picking{};
                EntityRenderId primary,hover;
                std::array<unsigned,4> rectangle{};
                glm::vec2 pixelsPerDip{};
                bool multiple{};
                bool operator==(const CoverageKey&) const = default;
            };
            std::optional<CoverageKey> coverageKey;
            GpuMemoryCharge charge;
            GLuint depth{}, stencil{}, resolved{}, occupiedTiles{}, depthFbo{}, resolvedFbo{}, vao{};
            unsigned width{},height{},samples{};
            GLenum depthFormat{};

            struct Projection {
                GpuMemoryCharge charge;
                GLuint mask{}, fbo{};
                unsigned rows{};
                ~Projection() {
                    if(fbo)glDeleteFramebuffers(1,&fbo);
                    if(mask)glDeleteTextures(1,&mask);
                }
                static std::size_t Cost(unsigned w,unsigned h,unsigned s) noexcept {
                    return std::size_t(w)*h*s*8;
                }
                std::expected<bool,SubmissionError> Create(unsigned w,unsigned h,unsigned s) {
                    if(!charge.Resize(GpuMemoryKind::Viewport,Cost(w,h,s)))return false;
                    rows=h;
                    glCreateTextures(s>1?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D,1,&mask);
                    glCreateFramebuffers(1,&fbo);
                    if(!mask || !fbo)return Error("selection projection names",Code::Allocation);
                    if(s>1)glTextureStorage2DMultisample(mask,s,GL_RG32F,w,h,GL_TRUE);
                    else {
                        glTextureStorage2D(mask,1,GL_RG32F,w,h);
                        glTextureParameteri(mask,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
                        glTextureParameteri(mask,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                    }
                    // This pass uses MAX blending with depth testing disabled.
                    glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT0,mask,0);
                    glNamedFramebufferDrawBuffer(fbo,GL_COLOR_ATTACHMENT0);
                    if(glGetError()!=GL_NO_ERROR || glCheckNamedFramebufferStatus(fbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                        return Error("selection projection storage",Code::Driver);
                    return true;
                }
            };
            std::unique_ptr<Projection> projection;
            std::size_t Bytes() const noexcept {
                return charge.Bytes()+(projection?projection->charge.Bytes():0);
            }
            ~SelectionScratch() {
                const GLuint textures[]{depth,stencil,resolved,occupiedTiles}, fbos[]{depthFbo,resolvedFbo};
                glDeleteFramebuffers(2,fbos);glDeleteTextures(4,textures);
                if(vao) glDeleteVertexArrays(1,&vao);
            }
            static std::size_t Cost(unsigned w,unsigned h,unsigned s) noexcept {
                return std::size_t(w)*h*(4*s+16)+std::size_t((w+7)/8)*((h+7)/8);
            }
            std::expected<bool,SubmissionError> Create(unsigned w,unsigned h,unsigned s,GLenum format) {
                if(!charge.Resize(GpuMemoryKind::Viewport,Cost(w,h,s)))return false;
                width=w;height=h;samples=s;depthFormat=format;
                const GLenum target=s>1?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D;
                glCreateTextures(target,1,&depth);
                glCreateTextures(GL_TEXTURE_2D,1,&resolved);
                glCreateTextures(GL_TEXTURE_2D,1,&occupiedTiles);
                glCreateFramebuffers(1,&depthFbo);glCreateFramebuffers(1,&resolvedFbo);
                glCreateVertexArrays(1,&vao);
                if(!depth || !resolved || !occupiedTiles || !depthFbo || !resolvedFbo || !vao)
                    return Error("selection scratch names",Code::Allocation);
                if(s>1)glTextureStorage2DMultisample(depth,s,format,w,h,GL_TRUE);
                else {
                    glTextureStorage2D(depth,1,format,w,h);
                    glTextureParameteri(depth,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
                    glTextureParameteri(depth,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                }
                if(format==GL_DEPTH24_STENCIL8) {
                    glGenTextures(1,&stencil);
                    glTextureView(stencil,target,depth,format,0,1,0,1);
                    glTextureParameteri(stencil,GL_DEPTH_STENCIL_TEXTURE_MODE,GL_STENCIL_INDEX);
                    if(s==1) {
                        glTextureParameteri(stencil,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
                        glTextureParameteri(stencil,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                    }
                }
                glTextureStorage2D(resolved,1,GL_RGBA32F,w,h);
                glTextureStorage2D(occupiedTiles,1,GL_R8UI,(w+7)/8,(h+7)/8);
                for(auto texture:{resolved,occupiedTiles}){
                    glTextureParameteri(texture,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
                    glTextureParameteri(texture,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                }
                glNamedFramebufferTexture(depthFbo,format==GL_DEPTH24_STENCIL8?GL_DEPTH_STENCIL_ATTACHMENT:GL_DEPTH_ATTACHMENT,depth,0);
                glNamedFramebufferDrawBuffer(depthFbo,GL_NONE);
                glNamedFramebufferReadBuffer(depthFbo,GL_NONE);
                glNamedFramebufferTexture(resolvedFbo,GL_COLOR_ATTACHMENT0,resolved,0);
                glNamedFramebufferDrawBuffer(resolvedFbo,GL_COLOR_ATTACHMENT0);
                if(glGetError()!=GL_NO_ERROR || glCheckNamedFramebufferStatus(depthFbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE
                    || glCheckNamedFramebufferStatus(resolvedFbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                    return Error("selection scratch storage",Code::Driver);
                return true;
            }
        };
        SceneShaders::Recipe SelectionRecipe(const char* file, bool multisample, bool shared, bool multi)
        {
            std::string defines;
            if (multisample) defines += "#define MULTISAMPLE\n";
            if (shared) defines += "#define SHARED_VISIBILITY\n";
            if (multi) defines += "#define MULTIPLE_CLASSES\n";
            auto recipe = SceneShaders::Files(file, {{Asset::VERTEX, "fullscreen.vert"}, {Asset::FRAGMENT, file}},
                (multi ? 4 : 0) + (shared ? 2 : 0) + unsigned(multisample), std::move(defines));
            recipe.coverage = true;
            return recipe;
        }
        std::expected<Shader,SubmissionError> SelectionVisibilityProgram(bool multisample,bool multi=false,bool shared=true)
        {
            auto result=SceneShaders::Create(SelectionRecipe("selection_resolve.frag",multisample,shared,multi));
            if(!result) return std::unexpected(SubmissionError{"selection visibility shader",result.error()});
            return std::move(*result);
        }
        SceneShaders::Recipe TileRecipe()
        {
            // Exact occupancy of 8x8 resolved-mask texels, including partial MSAA
            // coverage of selection and hover. No filtered/thresholded mask.
            auto recipe = SceneShaders::Files("selection tiles", {{Asset::COMPUTE, "selection_tiles.comp"}});
            recipe.coverage = true;
            return recipe;
        }
        std::expected<Shader,SubmissionError> SelectionTileProgram()
        {
            auto result = SceneShaders::Create(TileRecipe());
            if(!result)return std::unexpected(SubmissionError{"selection tile shader",result.error()});
            return std::move(*result);
        }
        std::expected<Shader,SubmissionError> SelectionCompositeProgram(bool multisample,bool shared,bool multi=false)
        {
            auto result=SceneShaders::Create(SelectionRecipe("selection_composite.frag",multisample,shared,multi));
            if(!result) return std::unexpected(SubmissionError{"selection composite shader",result.error()});
            return std::move(*result);
        }
        PassViewport SelectionRegion(const FrameCamera& camera,const FrameSubmissionDesc& desc,
            const PreparedDraw* draws,std::span<const std::size_t> visible)
        {
            const auto& size=desc.color.Description().Storage;
            glm::dvec2 lo(size.Width,size.Height),hi(0);bool found=false,conservative=false;
            for(auto i:visible) {
                const auto& d=draws[i];
                if(!desc.SelectionClass(d.draw->entity) || d.role->kind==SceneMaterialKind::Sky) continue;
                found=true;const auto bounds=d.resources->Mesh()->Bounds();
                if(bounds.empty) {conservative=true;break;}
                const auto transform=glm::dmat4(camera.projection)*glm::dmat4(camera.view)*glm::dmat4(d.draw->worldTransform);
                for(unsigned corner=0;corner<8;++corner) {
                    glm::dvec4 p(0,0,0,1);
                    for(unsigned a=0;a<3;++a) p[a]=(corner&(1u<<a))?bounds.maximum[a]:bounds.minimum[a];
                    p=transform*p;
                    if(p.w<=0 || p.z < -p.w) {conservative=true;break;}
                    const glm::dvec2 pixel=(glm::dvec2(p)/p.w*.5+.5)*glm::dvec2(size.Width,size.Height);
                    if(!std::isfinite(pixel.x) || !std::isfinite(pixel.y)) {conservative=true;break;}
                    lo=glm::min(lo,pixel);hi=glm::max(hi,pixel);
                }
                if(conservative) break;
            }
            if(!found) return {};
            if(conservative) return {0,0,size.Width,size.Height};
            const auto padding=glm::dvec2(desc.selectionPixelsPerDip)*6.0+2.0;
            lo=glm::clamp(glm::floor(lo-padding),glm::dvec2(0),glm::dvec2(size.Width,size.Height));
            hi=glm::clamp(glm::ceil(hi+padding),glm::dvec2(0),glm::dvec2(size.Width,size.Height));
            return {unsigned(lo.x),unsigned(lo.y),unsigned(glm::max(hi.x-lo.x,0.0)),unsigned(glm::max(hi.y-lo.y,0.0))};
        }
        bool Compatible(const PreparedDraw& a,const PreparedDraw& b)
        {
            const auto& x=*a.draw;const auto& y=*b.draw;
            const auto& am=a.resources->Material();const auto& bm=b.resources->Material();
            if(a.role->kind!=SceneMaterialKind::Lit || b.role->kind!=SceneMaterialKind::Lit
                || am.Pipeline().Alpha()==AlphaMode::Transparent || bm.Pipeline().Alpha()==AlphaMode::Transparent
                || x.mesh!=y.mesh || x.pipeline!=y.pipeline || x.material!=y.material
                || a.submesh!=b.submesh || x.receiveShadows!=y.receiveShadows
                || a.resources->Mesh().Revision()!=b.resources->Mesh().Revision()
                || am.PublicationRevision()!=bm.PublicationRevision() || am.Revision()!=bm.Revision()
                || am.Program().Identity()!=bm.Program().Identity() || am.Program().Revision()!=bm.Program().Revision()
                || am.Textures().size()!=bm.Textures().size()) return false;
            for(std::size_t i=0;i<am.Textures().size();++i) {
                const auto& at=am.Textures()[i];const auto& bt=bm.Textures()[i];
                if(at.texture.Identity()!=bt.texture.Identity() || at.texture.Revision()!=bt.texture.Revision()
                    || at.sampler.Identity()!=bt.sampler.Identity() || at.sampler.Revision()!=bt.sampler.Revision()) return false;
            }
            return true;
        }
        bool SameSurfaceState(const PreparedDraw& a,const PreparedDraw& b)
        {
            const auto& x=*a.draw;const auto& y=*b.draw;
            const auto& am=a.resources->Material();const auto& bm=b.resources->Material();
            if(a.role->kind!=SceneMaterialKind::Lit || b.role->kind!=SceneMaterialKind::Lit
                || am.Pipeline().Alpha()==AlphaMode::Transparent || bm.Pipeline().Alpha()==AlphaMode::Transparent
                || x.pipeline!=y.pipeline || x.material!=y.material
                || x.worldTransform!=y.worldTransform || x.layers!=y.layers || x.receiveShadows!=y.receiveShadows
                || am.PublicationRevision()!=bm.PublicationRevision() || am.Revision()!=bm.Revision()
                || am.Program().Identity()!=bm.Program().Identity() || am.Program().Revision()!=bm.Program().Revision()
                || am.Textures().size()!=bm.Textures().size()) return false;
            for(std::size_t i=0;i<am.Textures().size();++i) {
                const auto& at=am.Textures()[i];const auto& bt=bm.Textures()[i];
                if(at.texture.Identity()!=bt.texture.Identity() || at.texture.Revision()!=bt.texture.Revision()
                    || at.sampler.Identity()!=bt.sampler.Identity() || at.sampler.Revision()!=bt.sampler.Revision()) return false;
            }
            return true;
        }
        bool SamePacketState(const PreparedDraw& a,const PreparedDraw& b)
        {
            const auto& x=*a.draw;const auto& y=*b.draw;
            const auto& am=a.resources->Material();const auto& bm=b.resources->Material();
            if(a.role->kind!=SceneMaterialKind::Lit || b.role->kind!=SceneMaterialKind::Lit
                || am.Pipeline().Alpha()==AlphaMode::Transparent || bm.Pipeline().Alpha()==AlphaMode::Transparent
                || x.pipeline!=y.pipeline || am.Source()->Declaration().Get()!=bm.Source()->Declaration().Get()
                || am.Program().Identity()!=bm.Program().Identity() || am.Program().Revision()!=bm.Program().Revision()
                || am.Textures().size()!=bm.Textures().size()) return false;
            for(std::size_t i=0;i<am.Textures().size();++i) {
                const auto& at=am.Textures()[i];const auto& bt=bm.Textures()[i];
                if(at.texture.Identity()!=bt.texture.Identity() || at.texture.Revision()!=bt.texture.Revision()
                    || at.sampler.Identity()!=bt.sampler.Identity() || at.sampler.Revision()!=bt.sampler.Revision()) return false;
            }
            return true;
        }
        struct InstancePlan
        {
            std::unique_ptr<InstanceGroup[]> groups;
            std::unique_ptr<RenderBackend::PackedInstance[]> instances;
            std::size_t groupCount{}, instanceCount{}, capacity{};
            std::size_t groupStorage{}, instanceStorage{};
            std::expected<void,SubmissionError> Reserve(std::size_t draws,std::size_t byteLimit,bool enabled,std::size_t partitions)
            {
                constexpr auto maximum=(std::numeric_limits<std::size_t>::max)();
                if(draws>maximum/partitions/sizeof(InstanceGroup))return Error("instance group capacity",Code::InvalidDraw);
                const auto groupsNeeded=(std::max)(std::size_t{1},draws*partitions);
                const auto limit=enabled?(std::min)({draws*partitions,byteLimit/sizeof(RenderBackend::PackedInstance),std::size_t(UINT_MAX)}):0;
                const auto instancesNeeded=(std::max)(std::size_t{1},limit);
                if(groupsNeeded>groupStorage){
                    auto next=std::unique_ptr<InstanceGroup[]>(new(std::nothrow) InstanceGroup[groupsNeeded]);
                    if(!next)return Error("instance group allocation",Code::Allocation);
                    groups=std::move(next);groupStorage=groupsNeeded;
                }
                if(instancesNeeded>instanceStorage){
                    auto next=std::unique_ptr<RenderBackend::PackedInstance[]>(new(std::nothrow) RenderBackend::PackedInstance[instancesNeeded]);
                    if(!next)return Error("instance data allocation",Code::Allocation);
                    instances=std::move(next);instanceStorage=instancesNeeded;
                }
                instanceCount=groupCount=0;capacity=limit;return {};
            }
            std::span<const InstanceGroup> Append(std::span<const std::size_t> indices,const PreparedDraw* draws,
                                                  const FrameSubmissionDesc* selected=nullptr,bool colorInstances=false,
                                                  bool packetRows=false)
            {
                const auto first=groupCount;
                for(std::size_t i=0;i<indices.size();) {
                    std::size_t count=1;
                    const auto available=(std::min)(capacity-instanceCount,std::size_t(INT_MAX));
                    if(available>=MinimumRenderInstances && (!selected || draws[indices[i]].selectionClass!=1) &&
                        (!packetRows || (colorInstances && !draws[indices[i]].denseMask)))
                        while(i+count<indices.size() && count<available
                        && (!packetRows || !draws[indices[i+count]].denseMask)
                        && (!selected || draws[indices[i+count]].selectionClass==draws[indices[i]].selectionClass)
                        && (!colorInstances || (!draws[indices[i]].planarReceiver && !draws[indices[i+count]].planarReceiver &&
                            draws[indices[i]].lightmapFirst==draws[indices[i+count]].lightmapFirst))
                        && Compatible(draws[indices[i]],draws[indices[i+count]])) ++count;
                    // Bound scanning by available storage; the serial tail remains linear.
                    // Unsupported/too-small groups and exhausted storage retain exact serial order.
                    if(count<MinimumRenderInstances) count=1;
                    auto& group=groups[groupCount++];group={indices[i],count,static_cast<unsigned>(instanceCount)};
                    if(count>1) for(std::size_t j=0;j<count;++j) {
                        const auto& prepared=draws[indices[i+j]];const auto& draw=*prepared.draw;
                        auto& packed=instances[instanceCount++];
                        std::copy_n(glm::value_ptr(draw.worldTransform),16,packed.model.begin());
                        const auto id=draw.entity;
                        packed.identity0={id.index,static_cast<unsigned>(id.generation),static_cast<unsigned>(id.generation>>32),static_cast<unsigned>(id.registry)};
                        packed.identity1={static_cast<unsigned>(id.registry>>32),std::bit_cast<unsigned>(prepared.pixel),
                            colorInstances?draw.layers:prepared.shadowMasks[0],colorInstances?prepared.outlineOwner:prepared.shadowMasks[1]};
                    }
                    i+=count;
                }
                return {groups.get()+first,groupCount-first};
            }
            std::span<const std::byte> Bytes() const
            { static const RenderBackend::PackedInstance empty{};return std::as_bytes(std::span<const RenderBackend::PackedInstance>(instanceCount?instances.get():&empty,(std::max)(instanceCount,std::size_t{1}))); }
        };
        // Exact scalar sequences, split by cause. No padding, hashes, native
        // names, addresses, live scene references or retained heavy resources.
        struct PassInputs
        {
            std::unique_ptr<std::uint64_t[]> words;
            std::size_t capacity{};
            std::array<std::size_t,8> ends{};
            bool valid = false;
            PassDirtyReason pending = PassDirtyReason::None;
            PassDirtyReason Changes(const PassInputs& next) const
            {
                auto reasons=pending;
                if(!valid) return reasons | PassDirtyReason::InitialContent;
                std::size_t a{},b{};
                for(std::size_t i=0;i<ends.size();++i) {
                    if(ends[i]-a!=next.ends[i]-b || !std::equal(words.get()+a,words.get()+ends[i],next.words.get()+b))
                        reasons=reasons | static_cast<PassDirtyReason>(2u<<i);
                    a=ends[i]; b=next.ends[i];
                }
                return reasons;
            }
        };
        struct SelectionOwnerEdges
        {
            enum class Source { Picking, VisibleStencil, SelectedGeometry };
            FrameBuffer edges, fallbackIds;
            FramebufferStorageHandle colorStorage{};
            RenderBackend::UploadBuffer lookup;
            std::vector<unsigned> owners;
            PassInputs sceneInputs,workInputs;
            std::uint64_t revision{},pickGeneration{};
            EntityRenderId primary{},hover{};
            PassViewport region{};
            glm::vec2 scale{};
            Source source=Source::SelectedGeometry;
            bool valid{};

            std::size_t Bytes() const noexcept
            {
                const auto pixels=[](const FrameBuffer& f){return f?std::size_t(f.Description().Width)*f.Description().Height:0;};
                return 4*pixels(edges)+8*pixels(fallbackIds)+owners.size()*sizeof(unsigned);
            }
        };
        struct InputWriter
        {
            std::uint64_t* words{};
            std::size_t size{};
            bool overflow = false;
            void U(std::uint64_t value)
            {
                if(size==(std::numeric_limits<std::size_t>::max)()/sizeof(std::uint64_t)) { overflow=true; return; }
                if(words) words[size]=value;
                ++size;
            }
            void F(float value) { U(std::bit_cast<std::uint32_t>(value)); }
            void V(const glm::vec3& value) { for(int i=0;i<3;++i) F(value[i]); }
            void M(const glm::mat4& value) { for(int c=0;c<4;++c) for(int r=0;r<4;++r) F(value[c][r]); }
            template<class Tag> void Id(Asset::AssetHandle<Tag> value)
            { U(value.index); U(value.generation); U(value.registry); }
        };
        std::expected<PassInputs,SubmissionError> CaptureInputs(RenderPass pass,const RenderFrame& frame,
            const FrameSubmissionDesc& desc,const PreparedDraw* draws,const RenderVisibility& visibility,
            const FrameBuffer& spotTarget,std::span<const std::size_t> pickCoverage,
            const glm::mat4& rasterProjection,PassInputs result={})
        {
            const bool projected=pass==RenderPass::SelectionMask;
            const bool picking=pass==RenderPass::Picking || projected, directional=pass==RenderPass::DirectionalShadow, spot=pass==RenderPass::SpotShadow;
            const auto indices=picking?pickCoverage:visibility.Shadows();
            const auto include=[&](std::size_t i) {return picking ? desc.SceneVisible(draws[i].draw->entity) : draws[i].role->kind==SceneMaterialKind::Lit;};
            const auto emit=[&](InputWriter& out) {
                const auto& target=projected?desc.color.Buffer():picking?desc.picking.Buffer():directional?desc.cascadeShadow.Buffer():spot?spotTarget:desc.pointShadow.Buffer();
                out.Id(target.StorageIdentity());
                if(projected){out.F(desc.selectionPixelsPerDip.x);out.F(desc.selectionPixelsPerDip.y);}
                result.ends[0]=out.size;
                for(auto i:indices) if(include(i)) {
                    const auto& d=*draws[i].draw;
                    out.Id(d.entity); out.U(d.submesh.firstElement); out.U(d.submesh.elementCount); out.U(d.submesh.materialSlot);
                    if(projected)out.U(draws[i].selectionClass==3);
                    else if(picking && desc.solidPickOcclusion)out.U(d.pickable);
                }
                result.ends[1]=out.size;
                for(auto i:indices) if(include(i)) out.M(draws[i].draw->worldTransform);
                result.ends[2]=out.size;
                for(auto i:indices) if(include(i)) {
                    const auto& mesh=draws[i].resources->Mesh(); out.Id(mesh.Identity()); out.U(mesh.Revision());
                }
                result.ends[3]=out.size;
                for(auto i:indices) if(include(i)) {
                    const auto& material=draws[i].resources->Material();
                    out.Id(material.Instance()); out.U(material.PublicationRevision()); out.U(material.Revision());
                    out.Id(material.Source()->Template()); out.U(material.Source()->TemplateRevision());
                    out.U(material.Source()->Declaration()->PipelineRevision());
                    out.Id(draws[i].draw->pipeline); out.U(static_cast<unsigned>(draws[i].role->kind)); out.F(draws[i].role->opacity);
                    if(picking && draws[i].role->kind==SceneMaterialKind::Helper) out.F(draws[i].role->lineWidth);
                    out.Id(material.Program().Identity()); out.U(material.Program().Revision());
                    out.U(material.Textures().size());
                    for(const auto& texture:material.Textures()) {
                        out.Id(texture.texture.Identity()); out.U(texture.texture.Revision());
                        out.Id(texture.sampler.Identity()); out.U(texture.sampler.Revision());
                    }
                }
                result.ends[4]=out.size;
                if(picking || directional) {
                    const auto& camera=frame.Cameras()[0];
                    out.Id(camera.entity); out.M(camera.view); out.M(picking?rasterProjection:camera.projection); out.V(camera.worldPosition);
                    out.U(camera.viewportX); out.U(camera.viewportY); out.U(camera.viewportWidth); out.U(camera.viewportHeight);
                    const auto* snapshot = camera.Snapshot();
                    out.U(snapshot != nullptr);
                    if (snapshot)
                    {
                        const auto& semantic = snapshot->Description();
                        out.U(static_cast<unsigned>(semantic.projection));
                        out.U(std::bit_cast<std::uint64_t>(semantic.nearPlane));
                        out.U(std::bit_cast<std::uint64_t>(semantic.farPlane));
                        // Slice math retains double precision beyond the compatibility
                        // matrices. Exact reuse must retain those authoritative inputs.
                        for (int column = 0; column < 4; ++column)
                            for (int row = 0; row < 4; ++row)
                            {
                                out.U(std::bit_cast<std::uint64_t>(
                                    snapshot->ViewProjection()[column][row]));
                                out.U(std::bit_cast<std::uint64_t>(
                                    snapshot->InverseView()[column][row]));
                            }
                    }
                    if(picking) out.U(camera.visibleLayers);
                }
                result.ends[5]=out.size;
                if(directional) for(const auto& light:frame.DirectionalLights()) {
                    out.Id(light.entity); out.U(light.revision); out.V(light.direction); out.U(light.shadows.castShadows);
                }
                if(!picking && !directional && !spot) for(const auto& light:frame.PointLights()) {
                    out.Id(light.entity);
                    // The authored-light path keys depth on its actual geometric inputs. Curve edits only change shading.
                    if(!desc.smoothPunctualFalloff) out.U(light.revision);
                    out.V(light.position); out.F(light.range); out.U(light.shadows.castShadows);
                }
                if(spot) for(const auto& light:frame.SpotLights()) {
                    out.Id(light.entity);out.V(light.position);out.V(light.direction);out.F(light.range);
                    out.F(light.outerConeRadians);out.U(light.shadows.castShadows);
                }
                result.ends[6]=out.size;
                if(directional) {
                    out.F(desc.cameraFov); out.F(desc.cameraAspect); out.F(desc.cameraNear); out.F(desc.cameraFar);
                    for(float split:desc.cascadeSplits) out.F(split);
                }
                if(!picking && !directional && !spot){
                    out.F(desc.pointNear);
                    if(desc.highFidelity && desc.highFidelity->layout!=LightmapLayout::MixedSurface)out.U(1);
                }
                if(!picking) out.U(desc.shadowCullingEnabled);
                result.ends[7]=out.size;
            };
            InputWriter measure; emit(measure);
            if(measure.overflow) return Error("pass input size",Code::Allocation);
            if(result.capacity<measure.size) { result.words.reset(new (std::nothrow) std::uint64_t[measure.size]);result.capacity=measure.size; }
            if(!result.words) return Error("pass input allocation",Code::Allocation);
            InputWriter writer{result.words.get()}; emit(writer); result.valid=true; result.pending=PassDirtyReason::None;
            return result;
        }
        std::expected<void, SubmissionError> Draw(const PreparedDraw& draw, const Shader& shader,
            InstanceGroup group, FrameSubmissionStats& stats, bool ownerIds=false)
        {
            SetUniform(shader,"geInstanced",group.count>1);
            if(group.count>1) SetUniform(shader,"geInstanceBase",group.base);
            else {
                SetUniform(shader,"u_model",draw.draw->worldTransform);
                SetUniform(shader,"u_EntityID",ownerIds?int(draw.outlineOwner):draw.pixel);
            }
            const auto primitive = draw.role->kind == SceneMaterialKind::Helper ? MeshPrimitive::Lines : MeshPrimitive::Triangles;
            if(primitive==MeshPrimitive::Lines) State::Get().LineWidth(draw.role->lineWidth);
            if(pointDiagnosticActive) PointDiagnosticDraw(group.count,group.base);
            auto result = draw.resources->Mesh()->DrawSubmeshInstanced(draw.submesh, group.count, primitive);
            if (!result) return std::unexpected(SubmissionError{"mesh submission",result.error()});
            ++stats.submittedDrawCalls;stats.submittedInstances+=group.count;
            if(primitive==MeshPrimitive::Triangles)stats.submittedTriangles+=std::uint64_t(draw.draw->submesh.elementCount/3)*group.count;
            if(group.count>1) ++stats.instancedDrawCalls;
            PassTiming::Submitted(group.count,1);
            return {};
        }

        enum class VisibilityRaster : unsigned { Opaque, Masked, MaskOwners, ProjectedOwners };
        SceneShaders::Recipe VisibilityRecipe(VisibilityRaster mode){
            const bool owners=mode==VisibilityRaster::MaskOwners || mode==VisibilityRaster::ProjectedOwners;
            auto recipe=SceneShaders::Files("compact visibility",{{Asset::VERTEX,"compact_visibility.vert"},
                {Asset::FRAGMENT,"compact_visibility.frag"}},unsigned(mode),
                mode==VisibilityRaster::ProjectedOwners?"#define PROJECTED_OWNERS 1\n#define MASKED 1\n#define SIDE_OWNERS 1\n#define geLightmapFirst geMaskFirst\n":
                owners?"#define MASKED 1\n#define SIDE_OWNERS 1\n#define geLightmapFirst geMaskFirst\n":
                mode==VisibilityRaster::Masked?"#define MASKED 1\n":"",
                [](auto,std::string& text){RenderBackend::ReplaceAll(text,"// FRAME_BLOCK",RenderBackend::FrameBlock);});
            recipe.coverage=owners;
            return recipe;
        }

        SceneShaders::Recipe ProjectedFootprint(){
            return SceneShaders::Files("projected radiance footprint",{{Asset::COMPUTE,"projected_footprint.comp"}});
        }
        SceneShaders::Recipe ProjectedIndexRecipe(){
            return SceneShaders::Files("projected cutout compaction",{{Asset::COMPUTE,"projected_replay.comp"}});
        }

        SceneShaders::Recipe LocalBounceSurfaces(){
            return SceneShaders::Files("local bounce surfaces",
                {{Asset::VERTEX,"local_bounce.vert"},{Asset::FRAGMENT,"local_bounce.frag"}});
        }

        SceneShaders::Recipe LocalBounceVisibility(){
            auto recipe=SceneShaders::Files("local bounce visibility",
                {{Asset::COMPUTE,"local_bounce.comp"}});
            recipe.prepareDispatch=true;
            return recipe;
        }

        SceneShaders::Recipe ProjectedDepth(){
            auto recipe=SceneShaders::Files("projected aperture depth",
                {{Asset::VERTEX,"depth_prepass.vert"},{Asset::FRAGMENT,"depth_prepass.frag"}},
                0,"",[](Asset::ShaderStage stage,std::string& text){
                    text.insert(text.find('\n')+1,"#define GENGINE_PROJECTED_DEPTH 1\n");
                    if(stage!=Asset::VERTEX)return;
                    RenderBackend::ReplaceAll(text,"// GENGINE_FRAME_BLOCK",RenderBackend::FrameBlock);
                });
            recipe.coverage=true;
            return recipe;
        }
    }
    struct FrameSubmission::Storage
    {
        std::uint64_t coverageRevision = SceneShaders::CoverageRevision();
        InstancePlan instanceScratch;
        Shader point, cascade, pick, debug, spot, backgroundGradient;
        Shader pointVertexLayers, directionalVertexLayers;
        bool supportsVertexLayers = SDL_GL_ExtensionSupported("GL_ARB_shader_viewport_layer_array") == SDL_TRUE;
        struct IndirectBatch { std::size_t first, offset, count; GeometryArena::Range range; bool scene; };
        std::vector<GeometryArena::Command> indirectCommands;
        std::vector<IndirectBatch> indirectBatches;
        SceneResident sceneResident;
        GLuint surfaceIndirect{};
        GpuMemoryCharge surfaceCommandStorage;
        GLuint backgroundVao{};
        FrameBuffer spotTarget;
        PassInputs spotScratch;
        struct SelectionVariant { Shader mask, resolve, composite; };
        Shader selectionTiles,ownerRaster;
        struct ViewHistory {
            SelectionOwnerEdges ownerEdges;
            std::uint64_t pickGeneration{};
            PassInputs picking,projectedInputs,projectedWork;
            struct PickOrdinal { EntityRenderId entity;std::int32_t pixel; };
            std::vector<PickOrdinal> pickOrdinals;
            EntityPickTable ordinalTable;
            std::vector<std::size_t> projectedDraws;
            std::unique_ptr<SelectionScratch> scratch;
            std::size_t scratchAllocations{};
            std::uint64_t retryAfter{};

            void RetireInk() {
                scratch.reset();
                ownerEdges.edges={};ownerEdges.fallbackIds={};ownerEdges.valid=false;
                ownerEdges.lookup.ReleaseStores();ownerEdges.owners.clear();
                retryAfter=0;
            }
            // Width follows the physical target. Projected bounds, hover, owner count
            // and the dock rectangle never grow or replace the common attachments.
            std::expected<unsigned,SubmissionError> PrepareInk(unsigned w,unsigned h,unsigned samples,GLenum format,
                unsigned minimum,bool projected,bool edges,bool ids)
            {
                using Projection=SelectionScratch::Projection;
                if(scratch && (scratch->samples!=samples || scratch->depthFormat!=format || scratch->width<w))
                    RetireInk();
                const bool baseNeeded=!scratch || scratch->height<minimum;
                const bool maskNeeded=projected && (baseNeeded || !scratch->projection || scratch->projection->rows<minimum);
                const auto ready=[&](const FrameBuffer& b){return b && b.Description().Width>=w && b.Description().Height>=minimum;};
                const bool edgeNeeded=edges && !ready(ownerEdges.edges);
                const bool idNeeded=ids && !ready(ownerEdges.fallbackIds);
                auto capacity=[&]{
                    auto n=scratch->height;
                    if(projected)n=std::min(n,scratch->projection->rows);
                    if(edges)n=std::min(n,ownerEdges.edges.Description().Height);
                    if(ids)n=std::min(n,ownerEdges.fallbackIds.Description().Height);
                    return n;
                };
                if(!baseNeeded && !maskNeeded && !edgeNeeded && !idNeeded)return capacity();
                if(retryAfter && SDL_GetTicks64()<retryAfter)return 0u;

                // Size a reusable band for the costliest combination, including
                // RGBA8 boundaries and R32I + D24 fallback ownership. Only acquire
                // stores actually used. The target is a working-set preference;
                // a wide filter must always fit two halos and one output row.
                constexpr std::size_t preferred=48u*1024*1024;
                const auto room=GpuMemoryCharge::AvailableForNewStore();
                const auto fits=[&](unsigned rows){
                    const auto common=SelectionScratch::Cost(w,rows,samples);
                    const auto mask=Projection::Cost(w,rows,samples);
                    const auto pixels=std::size_t(w)*rows;
                    const auto additional=(baseNeeded?common:0)+(maskNeeded?mask:0)+pixels*((edgeNeeded?4:0)+(idNeeded?8:0));
                    return additional<=room && (rows==minimum || common+mask+pixels*12<=preferred);
                };
                if(!fits(minimum))return 0u;
                unsigned rows=minimum,upper=baseNeeded?h:std::min(h,scratch->height);
                while(rows<upper) {
                    const auto mid=rows+(upper-rows+1)/2;
                    if(fits(mid))rows=mid;
                    else upper=mid-1;
                }

                // The estimate is advisory. Every new store still pays the real
                // charge with all prior owners live. No partial cache publication.
                std::unique_ptr<SelectionScratch> base;
                std::unique_ptr<Projection> mask;
                FrameBuffer boundary,identity;
                if(baseNeeded){
                    base.reset(new(std::nothrow) SelectionScratch);
                    if(!base)return Error("selection scratch owner",Code::Allocation);
                    auto result=base->Create(w,rows,samples,format);
                    if(!result)return std::unexpected(result.error());
                    if(!*result)return 0u;
                }
                if(maskNeeded){
                    mask.reset(new(std::nothrow) Projection);
                    if(!mask)return Error("selection projection owner",Code::Allocation);
                    auto result=mask->Create(w,rows,samples);
                    if(!result)return std::unexpected(result.error());
                    if(!*result)return 0u;
                }
                for(bool id:{false,true}){
                    if(!(id?idNeeded:edgeNeeded))continue;
                    FrameBufferSpecification d;
                    d.Width=w;d.Height=rows;d.ColorCount=1;
                    d.Colors[0]=id?FramebufferFormat::RedInteger:FramebufferFormat::RGBA8;
                    d.Depth=id?FramebufferFormat::Depth24:FramebufferFormat::None;
                    d.DepthRenderbuffer=id;
                    const auto refused=GpuMemoryCharge::Usage().refused;
                    auto next=FrameBuffer::Create(d);
                    if(!next){
                        if(GpuMemoryCharge::Usage().refused!=refused)return 0u;
                        return std::unexpected(SubmissionError{"selection boundary target",next.error()});
                    }
                    (id?identity:boundary)=std::move(*next);
                }
                if(base){scratch=std::move(base);++scratchAllocations;}
                if(mask){scratch->projection=std::move(mask);++scratchAllocations;}
                if(edgeNeeded){ownerEdges.edges=std::move(boundary);++scratchAllocations;}
                if(idNeeded){ownerEdges.fallbackIds=std::move(identity);++scratchAllocations;}
                scratch->coverageKey.reset();
                ownerEdges.valid=false;
                if(retryAfter || SDL_getenv("GENGINE_PASS_TIMING_OUTPUT") || SDL_getenv("GENGINE_REVIEW_LOADING_TRACE"))
                    Log::GetCoreLogger()->info("Selection {}x{} samples={} available={} rows={} common={} projected={} owners={} stores={} live={}",
                        w,h,samples,room,capacity(),scratch->charge.Bytes(),scratch->projection?scratch->projection->charge.Bytes():0,
                        ownerEdges.Bytes(),scratchAllocations,GpuMemoryCharge::Usage().live);
                retryAfter=0;
                return capacity();
            }
            void DeferInk(){
                const auto now=SDL_GetTicks64();
                if(!retryAfter)Log::GetCoreLogger()->warn("Insufficient GPU headroom for selection outline. Picking remains active. Retrying.");
                if(now>=retryAfter)retryAfter=now+250;
                ownerEdges.valid=false;
                if(scratch)scratch->coverageKey.reset();
            }
            void Invalidate() {
                projectedInputs.valid=false;ownerEdges.valid=false;picking.valid=false;
                if(scratch)scratch->coverageKey.reset();
            }
        } primary;
        std::map<EntityRenderId,ViewHistory> auxiliary;
        std::array<SelectionVariant,8> selectionVariants;
        RenderBackend::UploadBuffer frameUpload, materialUpload, instanceUpload;
        RenderBackend::UploadBuffer lightUpload,tileUpload;
        std::shared_ptr<const RenderBackend::ViewLightData> residentLights;
        std::array<std::shared_ptr<const RenderBackend::ViewLightData>,4> recentLightViews;
        unsigned nextLightView{};
        std::optional<RenderBackend::MaterialBatch> materials;
        bool materialPending{},viewBlocksSupported{};
        RenderBackend::UploadBuffer debugUpload;
        GLuint debugVao{};
        std::size_t materialLimit{};
        RenderBackend::PackedFrame lastFrame;
        RenderDetail::ShadowPool pool;
        RenderDetail::ShadowWork patch;
        std::vector<InstanceGroup> patchGroups;
        // A derived bound for the leading directional shadow. The full
        // filter works independently of this small submission cache.
        struct SunBounds {
            Shader reduce;
            GpuMemoryCharge memory;
            FramebufferStorageHandle source{};
            unsigned buffer{}, width{}, valid{};
            std::uint64_t shaderRevision{};
            ~SunBounds(){if(buffer)glDeleteBuffers(1,&buffer);}
            void Clear(){
                if(buffer)glDeleteBuffers(1,&buffer);
                buffer=width=valid=0;
                memory={};
            }
            std::expected<bool,SubmissionError> Prepare(const RenderDetail::ShadowWork& job) {
                const auto resolution=job.projection.resolution;
                if(resolution<64 || !std::has_single_bit(resolution) || resolution>4096 || job.projection.layers!=5)
                    return false;
                if(width!=resolution/16){
                    Clear();
                    const std::uint64_t bytes=5ull*(resolution/16)*(resolution/16)*sizeof(GLuint);
                    if(GpuMemoryCharge::AvailableForNewStore()<bytes ||
                       !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
                    glCreateBuffers(1,&buffer);
                    if(buffer)glNamedBufferStorage(buffer,GLsizeiptr(bytes),nullptr,0);
                    if(glGetError()!=GL_NO_ERROR || !buffer){
                        Clear();
                        return Error("sun depth bounds storage",Code::Driver);
                    }
                    width=resolution/16;
                }
                if(!reduce.IsLinked()){
                    auto recipe=SceneShaders::Files("sun depth bounds",{{Asset::COMPUTE,"sun_bounds.comp"}});
                    recipe.coverage=true;
                    auto program=SceneShaders::Create(recipe);
                    if(!program)return std::unexpected(SubmissionError{"sun depth bounds program",program.error()});
                    reduce=std::move(*program);
                }
                if(source!=job.depth->StorageIdentity() || shaderRevision!=SceneShaders::CoverageRevision()){
                    valid=0;
                    source=job.depth->StorageIdentity();
                    shaderRevision=SceneShaders::CoverageRevision();
                }
                valid&=~job.dirtyMask;
                return true;
            }
        } sunBounds;

        // Optional, view-sized visibility for expensive per-sample cutouts.
        // Never a scene dependency. A missing store uses the complete receiver.
        // A bounded sample buffer for views whose complete opaque/masked
        // lighting comes from an emissive surface field. Its lifetime is
        // independent of the field and its immutable visibility buffers.
        // A new lighting field can be charged to the engine but still absent
        // from the driver's device usage until the first draw actually uses
        // its buffers. Never speculate on that space or stall for the GPU.
        struct ReplayAdmission {
            std::weak_ptr<const HighFidelityLighting> field;
            unsigned width{},height{},samples{};
            bool tryCompact{},compactUnavailable{},baseCacheOnly{},glossUnavailable{};
            GLsync pending{};
            ~ReplayAdmission(){Clear();}
            void Clear() noexcept {
                if(pending)glDeleteSync(pending);
                pending=nullptr;
                field.reset();
                width=height=samples=0;
                tryCompact=compactUnavailable=baseCacheOnly=glossUnavailable=false;
            }
            void Submitted(const std::shared_ptr<const HighFidelityLighting>& lighting,unsigned w,unsigned h,
                           unsigned rate,bool compact){
                pending=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
                if(!pending)return;
                field=lighting;
                width=w;height=h;samples=rate;tryCompact=compact;
            }
            bool Completed(){
                if(!width)return false;
                if(pending){
                    const auto status=glClientWaitSync(pending,0,0);
                    if(status==GL_WAIT_FAILED){Clear();return false;}
                    if(status!=GL_ALREADY_SIGNALED && status!=GL_CONDITION_SATISFIED)return false;
                    glDeleteSync(pending);
                    pending=nullptr;
                }
                return true;
            }
        } replayAdmission;
        struct EmissiveReplay {
            Shader reflection, lighting;
            GLuint owner{},samples{},clearFbo{};
            unsigned width{},height{},span{};
            GpuMemoryCharge memory;
            ~EmissiveReplay(){
                if(clearFbo)glDeleteFramebuffers(1,&clearFbo);
                if(owner)glDeleteTextures(1,&owner);
                if(samples)glDeleteTextures(1,&samples);
            }
            static auto Recipe(bool rays){
                std::string defines="#define GENGINE_MESH_COMPUTE 1\n";
                if(rays)defines+="#define GENGINE_REFLECTION_PASS 1\n";
                return SceneShaders::Files(rays?"emissive reflections":"emissive lighting",
                    {{Asset::COMPUTE,SceneShaders::Surface}},unsigned(rays),std::move(defines));
            }
            // Four scissored regions at most. Align to an 8x8 dispatch.
            static unsigned Span(unsigned w){return ((w+31)/32)*8;}
            static std::uint64_t Bytes(unsigned w,unsigned h){return (4ull*w+7ull*16*Span(w))*4*h;}
            static bool Fits(std::uint64_t growth){
                const auto room=GpuMemoryCharge::Forecast();
                // Once resident, keep the same transient margin as the sample
                // owner surface, above at least 1 GiB of protected capacity.
                const auto guard=(64ull<<20)+((1ull<<30)-std::min<std::uint64_t>(room.reserve,1ull<<30));
                return room.sampled && room.available>=growth+guard;
            }
            std::expected<bool,SubmissionError> Prepare(unsigned w,unsigned h){
                // Never trade the 4x integrand or the protected reserve for
                // storage. Use the forward evaluator if the optional stores
                // do not fit. Count all seven full-precision planes.
                auto supported=[](GLenum target,GLenum format){
                    GLint counts[16]{};
                    glGetInternalformativ(target,format,GL_SAMPLES,16,counts);
                    return std::ranges::find(counts,4)!=std::end(counts);
                };
                width=w;height=h;
                span=Span(w);
                const auto bytes=Bytes(w,h);
                if(!supported(GL_TEXTURE_2D_MULTISAMPLE,GL_R32UI) ||
                   !supported(GL_TEXTURE_2D_MULTISAMPLE_ARRAY,GL_RGBA32F))return false;
                auto rays=SceneShaders::Create(Recipe(true));
                if(!rays)return std::unexpected(SubmissionError{"emissive reflections",rays.error()});
                auto light=SceneShaders::Create(Recipe(false));
                if(!light)return std::unexpected(SubmissionError{"emissive lighting",light.error()});
                if(!Fits(bytes) || !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
                reflection=std::move(*rays);
                lighting=std::move(*light);
                glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,1,&owner);
                glTextureStorage2DMultisample(owner,4,GL_R32UI,width,height,GL_TRUE);
                glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE_ARRAY,1,&samples);
                glTextureStorage3DMultisample(samples,4,GL_RGBA32F,span,height,7,GL_TRUE);
                glCreateFramebuffers(1,&clearFbo);
                glNamedFramebufferTextureLayer(clearFbo,GL_COLOR_ATTACHMENT0,samples,0,0);
                if(glGetError()!=GL_NO_ERROR || !clearFbo ||
                   glCheckNamedFramebufferStatus(clearFbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                    return Error("emissive sample storage",Code::Driver);
                Log::GetCoreLogger()->info("Emissive sample replay {}x{} 4x span {} bytes {}",w,h,span,bytes);
                return true;
            }

            struct Pass {
                GLuint fbo;
                struct Image {GLint name,level,layered,layer,access,format;};
                Image saved[2]{};
                explicit Pass(GLuint target):fbo(target){
                    for(unsigned i=0;i<2;++i){
                        auto& b=saved[i];
                        glGetIntegeri_v(GL_IMAGE_BINDING_NAME,i,&b.name);
                        if(!b.name)continue;
                        glGetIntegeri_v(GL_IMAGE_BINDING_LEVEL,i,&b.level);
                        glGetIntegeri_v(GL_IMAGE_BINDING_LAYERED,i,&b.layered);
                        glGetIntegeri_v(GL_IMAGE_BINDING_LAYER,i,&b.layer);
                        glGetIntegeri_v(GL_IMAGE_BINDING_ACCESS,i,&b.access);
                        glGetIntegeri_v(GL_IMAGE_BINDING_FORMAT,i,&b.format);
                    }
                }
                ~Pass(){
                    glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,0,0);
                    glNamedFramebufferDrawBuffer(fbo,GL_COLOR_ATTACHMENT0);
                    for(unsigned i=0;i<2;++i){
                        const auto& b=saved[i];
                        glBindImageTexture(i,b.name,b.level,GLboolean(b.layered),b.layer,
                            b.name?b.access:GL_READ_ONLY,b.name?b.format:GL_RGBA32F);
                    }
                }
            };
            bool Record(GLuint fbo) const {
                glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,owner,0);
                const GLenum dst[]{GL_NONE,GL_COLOR_ATTACHMENT1};
                glNamedFramebufferDrawBuffers(fbo,2,dst);
                if(glCheckNamedFramebufferStatus(fbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return false;
                const GLuint zero[4]{};
                glClearNamedFramebufferuiv(fbo,GL_COLOR,1,zero);
                return glGetError()==GL_NO_ERROR;
            }
            void Start() const {
                glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
                const GLfloat zero[4]{};
                glClearNamedFramebufferfv(clearFbo,GL_COLOR,0,zero);
                glBindImageTexture(0,owner,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
                glBindImageTexture(1,samples,0,GL_TRUE,0,GL_WRITE_ONLY,GL_RGBA32F);
            }
            void Shade(GLuint color,unsigned x,unsigned extent) const {
                glBindImageTexture(0,color,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
                glBindImageTexture(1,samples,0,GL_TRUE,0,GL_READ_WRITE,GL_RGBA32F);
                glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
                for(const Shader* shader:{&reflection,&lighting}){
                    BindProgram(*shader);
                    glUniform1i(0,GLint(x));
                    glDispatchCompute((extent+7)/8,(height+7)/8,4);
                    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
                }
            }
        };
        std::unique_ptr<EmissiveReplay> emission;
#include "MixedGloss.inl"
#include "MixedRadiance.inl"
#include "CompactVisibility.inl"
        enum class Coverage { Direct, Record, Shade };
        struct SampleOwners {
            GpuMemoryCharge memory;
            Shader coverage;
            std::array<Shader,2> forward;
            bool reportedReplay{}, reportedSunReplay{};
            GLuint texture{};
            unsigned width{},height{},samples{};
            ~SampleOwners(){Clear();}
            void Clear(){
                if(texture)glDeleteTextures(1,&texture);
                texture=width=height=samples=0;
                reportedReplay=reportedSunReplay=false;
                memory={};
            }
            std::expected<bool,SubmissionError> Prepare(unsigned w,unsigned h,unsigned n,bool independent){
                // Color and depth still constrain the effective FBO extent.
                // Keep a single high-water scratch image across editor panes.
                if(n<2 || n>8 || !w || !h)return false;
                if(texture && samples==n){
                    if(width>=w && height>=h)return true;
                    w=std::max(w,width);
                    h=std::max(h,height);
                }
                const std::uint64_t bytes=4ull*w*h*n;
                if(bytes>(128ull<<20))return false;
                Clear();
                GLint counts[8]{};
                glGetInternalformativ(GL_TEXTURE_2D_MULTISAMPLE,GL_R32UI,GL_SAMPLES,8,counts);
                if(std::ranges::find(counts,GLint(n))==std::end(counts))return false;
                if((independent && !EmissiveReplay::Fits(bytes+(64ull<<20))) ||
                   GpuMemoryCharge::AvailableForNewStore()<bytes+(64ull<<20) ||
                   !memory.Resize(GpuMemoryKind::Submission,bytes))return false;
                glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE,1,&texture);
                if(texture)glTextureStorage2DMultisample(texture,n,GL_R32UI,w,h,GL_TRUE);
                if(glGetError()!=GL_NO_ERROR || !texture){
                    Clear();
                    return Error("sample ownership storage",Code::Driver);
                }
                width=w;height=h;samples=n;
                return true;
            }
            // Normally record, then replay immediately. Large primary views
            // can shade opaque survivors between these two operations.
            // Both eyes use the same strict-LESS surface and raster state.
            // Detach the integer target before any shader can read it.
            template<class Draw>
            std::expected<void,SubmissionError> Run(GLuint scene,bool clear,Draw draw,
                    Coverage work=Coverage::Direct) const {
                if(work!=Coverage::Shade){
                    struct Restore {
                        GLuint scene;
                        ~Restore(){
                            glNamedFramebufferDrawBuffer(scene,GL_COLOR_ATTACHMENT0);
                            glNamedFramebufferTexture(scene,GL_COLOR_ATTACHMENT1,0,0);
                        }
                    } restore{scene};
                    constexpr GLenum outputs[]{GL_NONE,GL_COLOR_ATTACHMENT1};
                    glNamedFramebufferTexture(scene,GL_COLOR_ATTACHMENT1,texture,0);
                    glNamedFramebufferDrawBuffers(scene,2,outputs);
                    if(glCheckNamedFramebufferStatus(scene,GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                        return Error("sample ownership attachment",Code::Driver);
                    if(clear){
                        constexpr GLuint zero[4]{};
                        glClearBufferuiv(GL_COLOR,1,zero);
                    }
                    if(auto result=draw(Coverage::Record);!result)return result;
                }
                if(work==Coverage::Record)return {};
                glBindImageTexture(0,texture,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
                auto result=draw(Coverage::Shade);
                glBindImageTexture(0,0,0,GL_FALSE,0,GL_READ_ONLY,GL_R32UI);
                return result;
            }
        } sampleOwners;
#include "ProjectedReplay.inl"
#include "ProjectedLayers.inl"
#include "ForwardReflections.inl"
#include "LocalDiffuseBounce.inl"
        bool projectShadowBindings{};
        bool environmentBindings{};
        std::array<PassInputs,4> inputs;
        std::array<ShadowVisibilityStats,3> shadowVisibility;
        struct CameraDepthCache { PassInputs inputs; decltype(RenderBackend::PackedFrame::cascades) matrices{}; ShadowVisibilityStats stats; };
        std::map<FramebufferStorageHandle,CameraDepthCache> cameraDepths;
        FramebufferStorageHandle activeCameraDepth;
        std::vector<std::size_t> visibleMain,visiblePicking,solidPickCoverage,projectedReceivers;
        std::vector<GLuint> rectangleQueries;
        std::vector<EntityRenderId> rectangleEntities;
        std::uint64_t rectangleSerial{};
        SDL_GLContext context = SDL_GL_GetCurrentContext();
        std::thread::id owner = std::this_thread::get_id();
        std::uint64_t debugRevision{};
        float maxDebugLineWidth{};
        std::expected<void,SubmissionError> DrawRetainedDepthLines(const RetainedDepthLines&,const FrameCamera&,FrameSubmissionStats&);
        ~Storage()
        {
            GLContextThread::RequireOwner(owner,"frame submission destruction");
            Asset::AssetDetail::RequireInvariant(SDL_GL_GetCurrentContext() == context);
            if(surfaceIndirect)glDeleteBuffers(1,&surfaceIndirect);
            if(backgroundVao)glDeleteVertexArrays(1,&backgroundVao);
            if (debugVao) glDeleteVertexArrays(1,&debugVao);
            if(!rectangleQueries.empty())glDeleteQueries(GLsizei(rectangleQueries.size()),rectangleQueries.data());
        }
    };
    namespace {
        SceneShaders::Recipe DebugRecipe()
        {
            return SceneShaders::Files("debug lines", {{Asset::VERTEX,"debug_line.vert"}, {Asset::FRAGMENT,"debug_line.frag"}});
        }
        Asset::ShaderCreationResult DebugLineProgram() { return SceneShaders::Create(DebugRecipe()); }

        SceneShaders::Recipe BackgroundRecipe()
        {
            return SceneShaders::Files("background", {{Asset::VERTEX,"background.vert"}, {Asset::FRAGMENT,"background.frag"}});
        }

        SceneShaders::Recipe PacketRecipe(bool radial)
        {
            auto recipe = SceneShaders::Files("shadow packet", {{Asset::VERTEX, "shadow_indirect.vert"},
                {Asset::FRAGMENT, "shadow_indirect.frag"}}, unsigned(radial), radial ? "#define RADIAL 1\n" : "");
            recipe.coverage = true;
            return recipe;
        }

        SceneShaders::Recipe DepthRecipe()
        {
            auto recipe = SceneShaders::Files("scene depth prepass",
                {{Asset::VERTEX, "depth_prepass.vert"}, {Asset::FRAGMENT, "depth_prepass.frag"}},
                0, {}, [](Asset::ShaderStage stage, std::string& text) {
                    if (stage == Asset::VERTEX)
                        RenderBackend::ReplaceAll(text, "// GENGINE_FRAME_BLOCK", RenderBackend::FrameBlock);
                });
            recipe.coverage = true;
            return recipe;
        }
    }

    std::expected<bool, std::string> SceneShaderReload::PrepareView(bool shared, bool localDiffuseBounce)
    {
        // Use the exact pass builders used for first creation and replacement.
        // No permutation product over unrelated material or lighting settings.
        std::vector requests{CoverageRecipe(RenderPass::DirectionalShadow), CoverageRecipe(RenderPass::PointShadow),
            CoverageRecipe(RenderPass::SpotShadow), CoverageRecipe(RenderPass::Picking),
            CoverageRecipe(RenderPass::Picking, true), TileRecipe(), DepthRecipe(), PacketRecipe(false),
            PacketRecipe(true), DebugRecipe(), BackgroundRecipe()};
        // MSAA and bloom can be toggled on a live viewport. Only the two
        // sampler types matter, irrespective of the actual sample count.
        if (SDL_GL_ExtensionSupported("GL_ARB_shader_viewport_layer_array") == SDL_TRUE)
        {
            requests.push_back(CoverageRecipe(RenderPass::DirectionalShadow, false, false, true));
            requests.push_back(CoverageRecipe(RenderPass::PointShadow, false, false, true));
        }
        for (const bool ms : {false, true})
        for (const bool multi : {false, true})
        {
            requests.push_back(CoverageRecipe(RenderPass::SelectionMask, multi, ms));
            requests.push_back(SelectionRecipe("selection_resolve.frag", ms, shared, multi));
            requests.push_back(SelectionRecipe("selection_composite.frag", ms, shared, multi));
        }
        // The fixed visibility passes share the ordinary asynchronous
        // preparation path. Do not specialize the PBR product for an
        // unopened scene just to avoid a first visible glass stall.
        if(GLAD_GL_NVX_gpu_memory_info && GLAD_GL_ARB_shader_draw_parameters){
            requests.push_back(ProjectedDepth());
            requests.push_back(ProjectedIndexRecipe());
            requests.push_back(ProjectedFootprint());
            requests.push_back(VisibilityRecipe(VisibilityRaster::ProjectedOwners));
            requests.push_back(VisibilityRecipe(VisibilityRaster::MaskOwners));
        }
        // Overlap linking with project preparation. Only a document that
        // requests live transport needs these programs. The frame still owns
        // material, domain, memory and light admission before any dispatch.
        if(localDiffuseBounce && GLAD_GL_NVX_gpu_memory_info){
            requests.push_back(LocalBounceSurfaces());
            requests.push_back(LocalBounceVisibility());
        }
        SceneShaders::AppendPostProcessing(requests);
        SceneShaders::AppendViewMaterials(requests);
        auto ready = SceneShaders::Prepare(requests);
        if (!ready) return std::unexpected(ready.error().log);
        return *ready;
    }

    std::expected<void,SubmissionError> FrameSubmission::Storage::DrawRetainedDepthLines(
        const RetainedDepthLines& batch,const FrameCamera& camera,FrameSubmissionStats& stats)
    {
        if(!batch.revision || batch.vertices.empty() ||
           batch.vertices.size()>std::size_t((std::numeric_limits<GLsizei>::max)()))
            return Error("invalid retained debug batch",Code::InvalidDraw);
        std::size_t first=0;
        for(const auto& run:batch.runs){
            if(run.endVertex<first || run.endVertex%2 || !std::isfinite(run.width) || run.width<=0)
                return Error("invalid debug line range",Code::InvalidDraw);
            first=run.endVertex;
        }
        if(first!=batch.vertices.size())return Error("incomplete debug line ranges",Code::InvalidDraw);
        if(!maxDebugLineWidth){
            GLfloat limits[2]{1.f,1.f};
            glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE,limits);
            maxDebugLineWidth=limits[1];
        }
        if(debugRevision!=batch.revision){
            if(auto r=debugUpload.Update(std::as_bytes(batch.vertices),GL_STREAM_DRAW);!r)
                return std::unexpected(r.error());
            debugRevision=batch.revision;
        }
        if (!debug.IsLinked()) {
            auto shader=DebugLineProgram();
            if (!shader) return std::unexpected(SubmissionError{"debug shader",shader.error()});
            debug=std::move(*shader);
        }
        if (!debugVao) {
            glCreateVertexArrays(1,&debugVao);
            if (!debugVao) return Error("debug vertex array",Code::Allocation);
            glVertexArrayVertexBuffer(debugVao,0,debugUpload.Name(),0,sizeof(RetainedDepthLines::Vertex));
            glEnableVertexArrayAttrib(debugVao,0); glEnableVertexArrayAttrib(debugVao,1);
            glVertexArrayAttribFormat(debugVao,0,3,GL_FLOAT,GL_FALSE,offsetof(RetainedDepthLines::Vertex,position));
            glVertexArrayAttribFormat(debugVao,1,4,GL_FLOAT,GL_FALSE,offsetof(RetainedDepthLines::Vertex,color));
            glVertexArrayAttribBinding(debugVao,0,0); glVertexArrayAttribBinding(debugVao,1,0);
        }
        if(glGetError()!=GL_NO_ERROR)return Error("collider line preparation",Code::Driver);
        // Diagnostic lines have no entity selection class. Do not inherit
        // the final helper's stencil reference when drawing these overlays.
        Toggle(GL_STENCIL_TEST,false);
        BindProgram(debug);
        SetUniform(debug,"u_viewProjection",camera.projection*camera.view);
        State::Get().VertexArray(debugVao);
        State::Get().DepthMask(GL_FALSE); State::Get().DepthFunc(GL_LEQUAL);
        State::Get().LineWidth(1.f);
        Toggle(GL_CULL_FACE,false); Toggle(GL_LINE_SMOOTH,false); Toggle(GL_BLEND,true);
        State::Get().BlendEquation(GL_FUNC_ADD,GL_FUNC_ADD);
        State::Get().BlendFunction(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        // Contiguous depth runs preserve caller order and alpha composition.
        Toggle(GL_DEPTH_TEST,true);
        first=0;
        for(const auto& run:batch.runs){
            if(run.endVertex==first)continue;
            State::Get().LineWidth(std::clamp(run.width,1.f,maxDebugLineWidth));
            const auto count=run.endVertex-first;
            glDrawArrays(GL_LINES,static_cast<GLint>(first),static_cast<GLsizei>(count));
            stats.helperDraws+=count/2; ++stats.submittedDrawCalls; ++stats.submittedInstances;
            PassTiming::Submitted(count/2,1);
            first=run.endVertex;
        }
        State::Get().LineWidth(1.f);
        return {};
    }

    void FrameSubmission::RetireEditorDepthLines()
    {
        if(!m_Storage || !m_Storage->debugRevision)return;
        GLContextThread::RequireOwner(m_Storage->owner,"retire editor depth lines");
        Asset::AssetDetail::RequireInvariant(SDL_GL_GetCurrentContext()==m_Storage->context);
        if(m_Storage->debugVao)glDeleteVertexArrays(1,&m_Storage->debugVao);
        m_Storage->debugVao=0;
        m_Storage->debugUpload.ReleaseStores();
        m_Storage->debugRevision=0;
    }

    std::expected<void,SubmissionError> FrameSubmission::PrepareSelectionPrograms(bool ms,bool sharedSelection,bool multiSelection)
    {
        for(;;){
            auto ready=AdvanceSelectionPrograms(ms,sharedSelection,multiSelection);
            if(!ready)return std::unexpected(ready.error());
            if(*ready)return {};
        }
    }
    std::expected<bool,SubmissionError> FrameSubmission::AdvanceSelectionPrograms(bool ms,bool sharedSelection,bool multiSelection)
    {
        auto& storage=*m_Storage;
        GLContextThread::RequireOwner(storage.owner,"prepare selection programs");
        auto* selection=&storage.selectionVariants[(multiSelection?4:0)+(sharedSelection?2:0)+(ms?1:0)];
        if(!storage.selectionTiles.IsLinked()) {
            auto tiles=SelectionTileProgram();if(!tiles)return std::unexpected(tiles.error());
            storage.selectionTiles=std::move(*tiles);
            return false;
        }
        if(!selection->mask.IsLinked()) {
            auto mask=CoverageProgram(RenderPass::SelectionMask,multiSelection,ms);
            if(!mask) return std::unexpected(mask.error());
            selection->mask=std::move(*mask);
            return false;
        }
        if(multiSelection && !storage.ownerRaster.IsLinked()){
            auto shader=CoverageProgram(RenderPass::Picking,true);if(!shader)return std::unexpected(shader.error());
            storage.ownerRaster=std::move(*shader);return false;
        }
        if(!selection->resolve.IsLinked()){
            auto resolve=SelectionVisibilityProgram(ms,multiSelection,sharedSelection);
            if(!resolve) return std::unexpected(resolve.error());
            selection->resolve=std::move(*resolve);
            return false;
        }
        if(!selection->composite.IsLinked()){
            auto composite=SelectionCompositeProgram(ms,sharedSelection,multiSelection);
            if(!composite) return std::unexpected(composite.error());
            selection->composite=std::move(*composite);
        }
        return true;
    }
    FrameSubmission::FrameSubmission(FrameSubmission&&) noexcept = default;
    FrameSubmission& FrameSubmission::operator=(FrameSubmission&&) noexcept = default;
    FrameSubmission::~FrameSubmission() = default;
    void FrameSubmission::PrepareProjectLightView(FrameCamera& camera) const noexcept
    {
        camera.rangeLimitedLights=true;
        if(m_Storage){
            for(const auto& data:m_Storage->recentLightViews)
                if(data && data->view==camera.entity){camera.previousLights=data;return;}
            camera.previousLights=m_Storage->residentLights;
        }
    }
    void FrameSubmission::CancelRectangleSelection() noexcept
    {
        if(m_Storage){GLContextThread::RequireOwner(m_Storage->owner,"cancel rectangle selection");m_Storage->rectangleSerial=0;}
    }
    std::expected<std::optional<RectangleSelectionResult>,SubmissionError> FrameSubmission::PollRectangleSelection()
    {
        if(!m_Storage || !GLContextThread::IsCurrentOwner())return Error("rectangle selection owner context",Code::Context);
        auto& s=*m_Storage;if(!s.rectangleSerial)return std::optional<RectangleSelectionResult>{};
        for(std::size_t i=0;i<s.rectangleEntities.size();++i) {
            GLuint available{};glGetQueryObjectuiv(s.rectangleQueries[i],GL_QUERY_RESULT_AVAILABLE,&available);
            if(!available)return std::optional<RectangleSelectionResult>{};
        }
        RectangleSelectionResult result;result.serial=s.rectangleSerial;result.draws=s.rectangleEntities.size();
        try {result.entities.reserve(s.rectangleEntities.size());}catch(const std::bad_alloc&){return Error("rectangle results allocation",Code::Allocation);}
        for(std::size_t i=0;i<s.rectangleEntities.size();++i) {
            GLuint covered{};glGetQueryObjectuiv(s.rectangleQueries[i],GL_QUERY_RESULT,&covered);
            if(covered && std::find(result.entities.begin(),result.entities.end(),s.rectangleEntities[i])==result.entities.end())result.entities.push_back(s.rectangleEntities[i]);
        }
        s.rectangleSerial=0;return std::optional<RectangleSelectionResult>{std::move(result)};
    }
    void FrameSubmission::ResetViewHistory() noexcept
    {
        if(!m_Storage)return;
        GLContextThread::RequireOwner(m_Storage->owner,"reset view history");
        m_Storage->pool.fits={};
        m_Storage->recentLightViews={};
        m_Storage->residentLights.reset();
        m_Storage->nextLightView=0;
    }
    void FrameSubmission::RetireCameraCaches() noexcept
    {
        if(!m_Storage)return;
        GLContextThread::RequireOwner(m_Storage->owner,"retire camera caches");
        m_Storage->cameraDepths.clear();m_Storage->activeCameraDepth={};m_Storage->inputs[0]={};
        m_Storage->localBounce.Clear();
        m_Storage->replayAdmission.Clear();
        m_Storage->emission.reset();
        m_Storage->compact.reset();
        m_Storage->mixedGloss.reset();
        m_Storage->mixedPrelink.reset();
        m_Storage->mixedRadiance.reset();
        m_Storage->pool.RetireViews();
        ResetViewHistory();
    }
    void FrameSubmission::RetireEditorView(EntityRenderId id) noexcept
    {
        if(!m_Storage || !id)return;
        GLContextThread::RequireOwner(m_Storage->owner,"retire Editor viewport");
        m_Storage->auxiliary.erase(id);
        for(auto& lights:m_Storage->recentLightViews)if(lights && lights->view==id)lights.reset();
        if(m_Storage->residentLights && m_Storage->residentLights->view==id)m_Storage->residentLights.reset();
        m_Storage->pool.RetireView(id);
    }
    std::uint64_t FrameSubmission::ReclaimViewportShadowBytes(EntityRenderId view,std::uint64_t requested) noexcept
    {
        if(!m_Storage || !view || !requested)return 0;
        GLContextThread::RequireOwner(m_Storage->owner,"resize viewport shadow storage");
        // Drop optional acceleration before evicting reusable shadow pages.
        auto freed=m_Storage->sampleOwners.memory.Bytes();
        freed+=m_Storage->localBounce.memory.Bytes();
        m_Storage->localBounce.Clear();
        freed+=m_Storage->forwardReflections.Bytes();
        m_Storage->forwardReflections.Clear();
        m_Storage->replayAdmission.Clear();
        if(auto& work=m_Storage->mixedGloss){
            freed+=work->memory.Bytes();
            work.reset();
        }
        m_Storage->mixedPrelink.reset();
        if(auto& atlas=m_Storage->mixedRadiance){
            freed+=atlas->memory.Bytes();
            atlas.reset();
        }
        if(auto& compact=m_Storage->compact){
            freed+=compact->memory.Bytes();
            compact.reset();
        }
        if(auto& replay=m_Storage->emission){
            freed+=replay->memory.Bytes();
            replay.reset();
        }
        m_Storage->sampleOwners.Clear();
        if(freed<requested){
            freed+=m_Storage->sunBounds.memory.Bytes();
            m_Storage->sunBounds.Clear();
        }
        if(freed<requested)freed+=m_Storage->pool.ReclaimForViewport(view,requested-freed);
        return freed;
    }
    void FrameSubmission::RetireSceneShadowDepths(std::uint64_t registry) noexcept
    {
        if(!m_Storage || !registry)return;
        GLContextThread::RequireOwner(m_Storage->owner,"retire scene shadow depths");
        m_Storage->pool.RetireScene(registry);
    }

    void FrameSubmission::RetireSceneViewCaches(std::uint64_t registry) noexcept
    {
        if(!m_Storage || !registry)return;
        // The loading screen now owns presentation. Keep the selection and the
        // published view, but release redrawable storage before admitting a map.
        RetireSceneShadowDepths(registry);
        m_Storage->replayAdmission.Clear();
        m_Storage->emission.reset();
        m_Storage->compact.reset();
        m_Storage->mixedGloss.reset();
        m_Storage->mixedPrelink.reset();
        m_Storage->mixedRadiance.reset();
        m_Storage->sampleOwners.Clear();
        m_Storage->forwardReflections.Clear();
        m_Storage->localBounce.Clear();
        m_Storage->sunBounds.Clear();
        m_Storage->primary.RetireInk();
        for(auto& [id,view]:m_Storage->auxiliary)if(id.registry==registry)view.RetireInk();
        InvalidatePassContents();
    }

    void FrameSubmission::InvalidatePassContents() noexcept
    {
        if(m_Storage) {
            GLContextThread::RequireOwner(m_Storage->owner,"invalidate pass contents");
            m_Storage->primary.Invalidate();
            for(auto& [id,view]:m_Storage->auxiliary)view.Invalidate();
            m_Storage->pool.Invalidate();
            m_Storage->sunBounds.valid=0;
            for(auto& inputs:m_Storage->inputs) inputs.pending=inputs.pending | PassDirtyReason::ExternalWrite;
            for(auto& [key,value]:m_Storage->cameraDepths)value.inputs.pending=value.inputs.pending|PassDirtyReason::ExternalWrite;
        }
    }

    unsigned FrameSubmission::AllocatedSpotShadowWidth() const noexcept
    {
        return m_Storage && m_Storage->spotTarget ? m_Storage->spotTarget.Description().Width : 0u;
    }

    std::size_t FrameSubmission::ProjectShadowBytes(const Component::RenderLightComponent& lamp,
                                                     unsigned worldResolution) noexcept
    {
        using Kind = Component::RenderLightKind;
        if (lamp.kind == Kind::Spot) return NewSpotPageBytes(lamp);
        const auto edge = std::size_t(ShadowResolution(lamp.shadow.quality, worldResolution));
        return edge * edge * (lamp.kind == Kind::Point ? 6 : 5) * sizeof(float);
    }

    std::size_t FrameSubmission::NewSpotPageBytes(const Component::RenderLightComponent& lamp) noexcept
    {
        const auto edge=std::size_t(ShadowResolution(lamp.shadow.quality,static_cast<unsigned>(lamp.spotShadow.resolution)));
        return edge*edge*SpotShadowPageLayers*sizeof(float);
    }
    std::expected<void, SubmissionError> FrameSubmission::ReserveProjectSpot(EntityRenderId light,
        const Component::RenderLightComponent& lamp,std::uint64_t budget,std::uint64_t externalBytes)
    {
        if(lamp.kind!=Component::RenderLightKind::Spot)return Error("Spot shadow settings",Code::InvalidShadowSettings);
        return ReserveProjectShadow(light,lamp,{},0,budget,externalBytes);
    }
    std::expected<void, SubmissionError> FrameSubmission::ReserveProjectShadow(EntityRenderId light,
        const Component::RenderLightComponent& lamp,EntityRenderId view,unsigned worldResolution,
        std::uint64_t budget,std::uint64_t externalBytes,bool stageQuality)
    {
        using K=Component::RenderLightKind;
        if(!m_Storage || !GLContextThread::IsCurrentOwner() || SDL_GL_GetCurrentContext()!=m_Storage->context)
            return Error("Shadow owner context",Code::Context);
        const bool spot=lamp.kind==K::Spot;
        if(!light || !lamp.shadow.Valid(lamp.kind) || (spot && ValidateSpotShadow(lamp.spotShadow)) ||
           (!spot && !worldResolution) || (lamp.kind==K::Directional && !view))
            return Error("Project shadow settings",Code::InvalidShadowSettings);
        RenderDetail::ShadowProjection p;
        p.kind=lamp.kind;p.light=light;
        if(lamp.kind==K::Directional)p.view=view;
        p.layers=spot?1u:lamp.kind==K::Point?6u:5u;
        p.resolution=ShadowResolution(lamp.shadow.quality,spot?static_cast<unsigned>(lamp.spotShadow.resolution):worldResolution);
        const auto placeholder=std::uint64_t(AllocatedSpotShadowWidth());
        return m_Storage->pool.Reserve(p,budget,externalBytes+4*placeholder*placeholder,stageQuality);
    }
    void FrameSubmission::FinishShadowQuality(bool publish) noexcept
    {
        if(m_Storage)m_Storage->pool.FinishQuality(publish);
    }

    std::expected<void, SubmissionError> FrameSubmission::PrepareSpotShadowTarget(const SpotShadowSettings& settings)
    {
        if(!m_Storage || !GLContextThread::IsCurrentOwner())return Error("spot shadow owner context",Code::Context);
        if(ValidateSpotShadow(settings))return Error("spot shadow settings",Code::InvalidShadowSettings);
        FrameBufferSpecification spec;
        spec.Width=spec.Height=static_cast<unsigned>(settings.resolution);spec.Depth=FramebufferFormat::Depth32Float;
        auto& target=m_Storage->spotTarget;
        if(target) {
            if(auto result=target.Reconfigure(spec);!result)return std::unexpected(SubmissionError{"spot target resize",result.error()});
        } else {
            auto result=FrameBuffer::Create(spec);
            if(!result)return std::unexpected(SubmissionError{"spot target allocation",result.error()});
            target=std::move(*result);
        }
        return {};
    }

    std::string DescribeSubmissionError(const SubmissionError& error)
    {
        return error.operation + ": " + std::visit([](const auto& cause)->std::string {
            using T=std::decay_t<decltype(cause)>;
            if constexpr (std::is_enum_v<T>) return std::format("domain={} code={}",
                std::same_as<T,SubmissionCode> ? "submission" : "render-ecs",static_cast<int>(cause));
            else if constexpr (std::same_as<T,PlatformError>) return std::format("platform code={} operation={} message={}",static_cast<int>(cause.code),cause.operation,cause.message);
            else if constexpr (std::same_as<T,Asset::ShaderError>) return std::format("shader code={} stage={} source={} log={}",
                static_cast<int>(cause.code), cause.shaderType ? static_cast<int>(*cause.shaderType) : 0,cause.source,cause.log);
            else if constexpr (std::same_as<T,GpuMeshError>) return std::format("mesh code={} element={} registry={} message={}",
                static_cast<int>(cause.code),cause.element,static_cast<int>(cause.registry),cause.message);
            else if constexpr (std::same_as<T,FramebufferError>) return std::format("framebuffer code={} width={} height={} samples={} message={}",
                static_cast<int>(cause.code),cause.width,cause.height,cause.samples,cause.message);
            else if constexpr (std::same_as<T,Asset::TextureError>) return std::format("texture code={} source={} system={} registry={} message={}",
                static_cast<int>(cause.code),cause.source,cause.system.message(),static_cast<int>(cause.registry),cause.message);
            else if constexpr (std::same_as<T,Asset::SamplerError>) return std::format("sampler code={} registry={} message={}",static_cast<int>(cause.code),static_cast<int>(cause.registry),cause.message);
            else return std::format("visibility code={} element={}",int(cause.code),cause.element);
        },error.cause);
    }
    std::expected<FrameSubmission, SubmissionError> FrameSubmission::Create()
    {
        auto result=BeginCreate();if(!result)return result;
        for(;;){
            auto ready=result->AdvanceCreation();
            if(!ready)return std::unexpected(ready.error());
            if(*ready)return result;
        }
    }
    std::expected<FrameSubmission, SubmissionError> FrameSubmission::BeginCreate()
    {
        if (!GLContextThread::IsCurrentOwner()) return Error("create submission",Code::Context);
        FrameSubmission result;
        result.m_Storage.reset(new (std::nothrow) Storage);
        if (!result.m_Storage) return Error("submission storage",Code::Allocation);
        return result;
    }
    std::expected<bool, SubmissionError> FrameSubmission::AdvanceCreation()
    {
        auto& storage=*m_Storage;
        GLContextThread::RequireOwner(storage.owner,"prepare frame submission");
        if(SDL_GL_GetCurrentContext()!=storage.context)return Error("prepare submission context",Code::Context);
        if(storage.materialLimit)return true;
        const std::pair<RenderPass,Shader*> required[]={{RenderPass::PointShadow,&storage.point},
            {RenderPass::DirectionalShadow,&storage.cascade},{RenderPass::SpotShadow,&storage.spot},{RenderPass::Picking,&storage.pick}};
        for(const auto& [pass,program]:required){
            if(program->IsLinked())continue;
            auto compiled=CoverageProgram(pass);if(!compiled)return std::unexpected(compiled.error());
            *program=std::move(*compiled);
            return false;
        }
        // A complete retained binding avoids driver validation warnings when the
        // Spot contribution is disabled. No shadow pass or depth sample occurs.
        SpotShadowSettings placeholder;placeholder.resolution=1;
        if(auto ready=PrepareSpotShadowTarget(placeholder);!ready)return std::unexpected(ready.error());
        GLint frameLimit{};GLint64 materialLimit{};
        glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE,&frameLimit);
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&materialLimit);
        GLint bindings{},fragmentBlocks{};
        GLint fragmentUnits{},combinedUnits{},framebufferLayers{};
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&fragmentUnits);glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&combinedUnits);
        glGetIntegerv(GL_MAX_FRAMEBUFFER_LAYERS,&framebufferLayers);
        storage.projectShadowBindings=fragmentUnits>=16 && combinedUnits>=GLint(16+SpotShadowPageBindings) && framebufferLayers>=6;
        storage.environmentBindings=fragmentUnits>=19 && combinedUnits>=22;
        glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS,&bindings);
        glGetIntegerv(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS,&fragmentBlocks);
        storage.viewBlocksSupported=bindings>int(RenderBackend::LightTileBinding) && fragmentBlocks>=3 &&
            materialLimit>=GLint64(MaxFrameLights*sizeof(RenderBackend::PackedLight));
        if(frameLimit<sizeof(RenderBackend::PackedFrame) || materialLimit<32)
            return Error("packed upload capacity",Code::UnsupportedPipeline);
        if(const auto error=glGetError();error!=GL_NO_ERROR)
            return Error("packed upload limits",Code::Driver);
        storage.materialLimit=static_cast<std::size_t>(materialLimit);
        return true;
    }

    RenderPassDesc FrameSubmission::DescribePass(RenderPass pass,const FrameSubmissionDesc& desc)
    {
        RenderPassDesc result;
        result.pass=pass;
        const auto& target=desc.color.Description().Storage;
        result.viewport={0,0,target.Width,target.Height};
        result.output=PassTarget::SceneColor;
        result.depthTest=true; result.depthWrite=true; result.cull=CullMode::Back;
        switch(pass)
        {
        case RenderPass::DirectionalShadow: {
            const auto& size=desc.cascadeShadow.Buffer().Description();
            result.viewport={0,0,size.Width,size.Height}; result.output=PassTarget::DirectionalDepth;
            // Store the nearest facing occluder. Far-surface depth from front
            // culling leaks directional light at receiver contacts under bias.
            result.colorWrite=false; result.depthLoad=PassLoad::Clear; break;
        }
        case RenderPass::PointShadow: {
            const auto& size=desc.pointShadow.Buffer().Description();
            result.viewport={0,0,size.Width,size.Height}; result.output=PassTarget::PointDepth;
            result.colorWrite=false; result.depthLoad=PassLoad::Clear; break;
        }
        case RenderPass::SpotShadow:
            result.output=PassTarget::SpotDepth;result.colorWrite=false;result.depthLoad=PassLoad::Clear;
            result.viewport={}; // Resolved from the submitter-owned target before Apply.
            result.materialOverrides=true;break;
        case RenderPass::Picking:
            result.output=PassTarget::Picking; result.colorLoad=PassLoad::Clear; result.depthLoad=PassLoad::Clear; break;
        case RenderPass::Opaque:
            result.colorLoad=PassLoad::Clear; result.depthLoad=PassLoad::Clear; [[fallthrough]];
        case RenderPass::Masked:
            result.input=PassTarget::DirectionalDepth; result.secondaryInput=PassTarget::PointDepth;
            result.materialOverrides=true; break;
        case RenderPass::Skybox:
            result.depthCompare=DepthCompare::LessEqual; result.depthWrite=false; result.materialOverrides=true; break;
        case RenderPass::Transparent:
            result.input=PassTarget::DirectionalDepth; result.secondaryInput=PassTarget::PointDepth;
            result.depthWrite=false; result.blend=true; result.materialOverrides=true; break;
        case RenderPass::Debug: result.materialOverrides=true; break;
        case RenderPass::SelectionDepth:
            result.input=PassTarget::SceneColor; result.output=PassTarget::SelectionMask;
            result.depthTest=false; result.depthWrite=false; result.colorWrite=false; result.cull=CullMode::None; break;
        case RenderPass::SelectionMask:
            result.output=PassTarget::SelectionMask;result.depthWrite=false;
            result.depthCompare=DepthCompare::LessEqual;result.materialOverrides=true;break;
        case RenderPass::SelectionResolve:
            result.input=PassTarget::SelectionMask;result.output=PassTarget::SelectionResolved;
            result.depthTest=false;result.depthWrite=false;result.cull=CullMode::None;break;
        case RenderPass::SelectionComposite:
            result.input=PassTarget::SelectionResolved;result.output=PassTarget::SceneColor;
            result.depthTest=false;result.depthWrite=false;result.cull=CullMode::None;result.blend=true;break;
        case RenderPass::Resolve:
            result.input=PassTarget::SceneColor; result.output=PassTarget::ResolvedColor;
            result.depthTest=false; result.depthWrite=false; result.cull=CullMode::None; break;
        case RenderPass::EditorUI:
            result.input=PassTarget::ResolvedColor; result.output=PassTarget::Window;
            result.depthTest=false; result.depthWrite=false; result.blend=true; result.cull=CullMode::None;
            result.boundary=PassBoundary::EstablishBeforeUI; break;
        case RenderPass::Present:
            result.input=PassTarget::Window; result.output=PassTarget::Window;
            result.depthTest=false; result.depthWrite=false; result.colorWrite=false; result.cull=CullMode::None;
            result.boundary=PassBoundary::Presentation; break;
        case RenderPass::LegacyScene:
            result.cull=CullMode::None; result.blend=true; result.materialOverrides=true;
            result.boundary=PassBoundary::RestoreAfterLegacy; break;
        }
        return result;
    }

    std::expected<FrameSubmissionStats, SubmissionError> FrameSubmission::Submit(
        const RenderFrame& frame,const FrameSubmissionDesc& desc,EntityPickTable& picks)
    {
        if (!m_Storage || !GLContextThread::IsCurrentOwner() || SDL_GL_GetCurrentContext()!=m_Storage->context)
            return Error("submit",Code::Context);
        if(!m_Storage->materialLimit)return Error("incomplete submission preparation",Code::UnsupportedPipeline);
        if (m_Storage->coverageRevision != SceneShaders::CoverageRevision())
        {
            InvalidatePassContents();
            CancelRectangleSelection();
            m_Storage->coverageRevision = SceneShaders::CoverageRevision();
        }
        const bool projectShadows=desc.projectShadowResolution!=0;
        if(desc.environmentLighting && !m_Storage->environmentBindings)
            return Error("Indirect lighting requires 19 fragment samplers and 22 combined texture units",Code::UnsupportedPipeline);
        if(projectShadows && !m_Storage->projectShadowBindings)
            return Error("Independent shadows require 16 fragment samplers, 19 combined texture units and six framebuffer layers",Code::InvalidShadowSettings);
        if(desc.ensureShadows && !projectShadows){
            const bool cascade=!frame.DirectionalLights().empty() && frame.DirectionalLights()[0].shadows.castShadows;
            const bool point=!frame.PointLights().empty() && frame.PointLights()[0].shadows.castShadows;
            if((cascade && !desc.cascadeShadow) || (point && !desc.pointShadow)){
                auto ready=desc.ensureShadows(desc.shadowOwner,cascade,point);
                if(!ready)return std::unexpected(SubmissionError{"shadow first use",ready.error()});
            }
        }
        const auto depthKey=desc.cascadeShadow.Buffer().StorageIdentity();
        if(depthKey!=m_Storage->activeCameraDepth) {
            try {
                auto& next=m_Storage->cameraDepths[depthKey];
                if(m_Storage->activeCameraDepth) {
                    auto& previous=m_Storage->cameraDepths[m_Storage->activeCameraDepth];
                    previous.inputs=std::move(m_Storage->inputs[0]);previous.matrices=m_Storage->lastFrame.cascades;
                    previous.stats=m_Storage->shadowVisibility[0];
                }
                m_Storage->inputs[0]=std::move(next.inputs);m_Storage->lastFrame.cascades=next.matrices;
                m_Storage->shadowVisibility[0]=next.stats;m_Storage->activeCameraDepth=depthKey;
            } catch(const std::bad_alloc&) {return Error("camera depth cache",Code::Allocation);}
        }
        std::optional<PassTiming::Scope> submissionTiming;
        if(desc.measureSubmission) submissionTiming.emplace(RenderPass::QualificationSubmission);
        auto* viewHistory=&m_Storage->primary;
        if(desc.auxiliaryView){
            try {viewHistory=&m_Storage->auxiliary.try_emplace(desc.auxiliaryView).first->second;}
            catch(const std::bad_alloc&){return Error("Editor viewport history",Code::Allocation);}
        }
        auto& history=*viewHistory;
        struct FailedSubmission
        {
            Storage& storage; Storage::ViewHistory& history; bool success=false,ownsDepthWrites=false;
            ~FailedSubmission() {
                if(success)return;
                storage.sunBounds.valid=0;
                if(ownsDepthWrites)storage.pool.Invalidate();
                history.Invalidate();
                for(auto& inputs:storage.inputs)inputs.pending=inputs.pending | PassDirtyReason::RetryAfterFailure;
            }
        } transaction{*m_Storage,history};
        if(!desc.selectedOwners.empty() && (!desc.sortedSelection || desc.selectedOwners.size()!=desc.selectedEntities.size()))
            return Error("invalid selection owner mapping",Code::InvalidDraw);
        if(desc.selectedEntities.size()>FrameSubmissionDesc::SelectionCapacity)
            return Error("selection identity capacity exceeded",Code::InvalidDraw);
        if (frame.Cameras().size()!=1) return Error("submission camera count",Code::InvalidCamera);
        if (frame.DebugLines().size()>std::size_t((std::numeric_limits<GLsizei>::max)())/2)
            return Error("debug vertex capacity",Code::InvalidDraw);
        auto lights=frame.ViewLights();
        if(lights && (!m_Storage->viewBlocksSupported || !desc.smoothPunctualFalloff ||
            lights->assignment->size()>m_Storage->materialLimit/sizeof(std::uint32_t)))
            return Error("project light SSBO capacity or finite-range contract",Code::UnsupportedLights);
        if (!lights && (frame.DirectionalLights().size()>1 || frame.PointLights().size()>1 || frame.SpotLights().size()>1))
            return Error("lighting capacity (one directional, one point, one spot)",Code::UnsupportedLights);
        const auto* spot=frame.SpotLights().empty()?nullptr:&frame.SpotLights()[0];
        const bool spotShadow=!projectShadows && spot && spot->shadows.castShadows;
        glm::mat4 spotMatrix(1);
        if(spotShadow) {
            auto matrix=SpotShadowMatrix(spot->position,spot->direction,spot->range,spot->outerConeRadians);
            if(!matrix)return Error("spot projection",Code::InvalidShadowSettings);
            spotMatrix=*matrix;
            if(auto prepared=PrepareSpotShadowTarget(spot->shadows.spot);!prepared)return std::unexpected(prepared.error());
        }
        const auto& camera=frame.Cameras()[0];
        // RenderFrameBuilder validated snapshot/representation agreement before
        // publishing this immutable frame. Submission consumes that validated state.
        const auto* snapshot = camera.Snapshot();
        const double cameraNear = snapshot ? snapshot->Description().nearPlane : desc.cameraNear;
        const double cameraFar = snapshot ? snapshot->Description().farPlane : desc.cameraFar;
        const auto& target=desc.color.Description().Storage;
        const auto* directional=frame.DirectionalLights().empty()?nullptr:&frame.DirectionalLights()[0];
        const auto* point=frame.PointLights().empty()?nullptr:&frame.PointLights()[0];
        const bool directionalShadow=!projectShadows && directional && directional->shadows.castShadows;
        const bool pointShadow=!projectShadows && point && point->shadows.castShadows;
        const auto& pickTarget=desc.picking.Buffer().Description();
        if (!desc.color || (desc.pickingEnabled && (!desc.picking || pickTarget.Width!=target.Width || pickTarget.Height!=target.Height))
            || (directionalShadow && !desc.cascadeShadow) || (pointShadow && !desc.pointShadow)
            || target.ColorCount!=1 || (target.Colors[0]!=FramebufferFormat::RGBA8 && !desc.color.IsLinearHdr()) || target.Depth==FramebufferFormat::None
            || (directionalShadow && desc.cascadeShadow.Buffer().Description().Layers<5)
            || camera.viewportX || camera.viewportY || camera.viewportWidth!=target.Width || camera.viewportHeight!=target.Height)
            return Error("submission required target or dimensions",Code::InvalidTarget);
        if (desc.cascadeSplits.size() != 5 ||
            desc.cascadeSplits.back() != static_cast<float>(cameraFar) ||
            (!snapshot && (!std::isfinite(desc.cameraFov) || desc.cameraFov <= 0 ||
                           desc.cameraFov >= glm::pi<float>() ||
                           !std::isfinite(desc.cameraAspect) || desc.cameraAspect <= 0)) ||
            !std::isfinite(cameraNear) || cameraNear <= 0 || !std::isfinite(cameraFar) ||
            cameraFar <= cameraNear || !std::isfinite(desc.pointNear) || desc.pointNear <= 0 ||
            !std::isfinite(desc.pointFar) || desc.pointFar <= desc.pointNear)
            return Error("shadow projection",Code::InvalidShadowSettings);
        double previous = cameraNear;
        for(float split:desc.cascadeSplits) {
            if (!std::isfinite(split) || split <= previous || split > static_cast<float>(cameraFar))
                return Error("cascade splits", Code::InvalidShadowSettings);
            previous=split;
        }
        float pointFar=point?point->range:desc.pointFar;
        if(pointFar<=desc.pointNear) return Error("point shadow range",Code::InvalidShadowSettings);
        const glm::vec3 lightDirection=directional?-directional->direction:glm::vec3(0,0,1);
        if(directionalShadow && std::abs(glm::dot(lightDirection,glm::vec3(0,1,0)))>.99999f)
            return Error("cascade up vector",Code::InvalidShadowSettings);
        glm::vec3 position=point?point->position:glm::vec3(0,15,-10);
        auto& clocks=m_Storage->sceneResident;
        clocks.stageEntry=clocks.log?SDL_GetPerformanceCounter():0;
        clocks.pickTableHits=0;
        const auto count=frame.Draws().size();
        std::unique_ptr<PreparedDraw[]> draws(new (std::nothrow) PreparedDraw[count]);
        std::unique_ptr<std::size_t[]> conservative(new (std::nothrow) std::size_t[count]);
        if(count && (!draws || !conservative)) return Error("submission metadata",Code::Allocation);
        std::size_t conservativeCount{};
        bool hasHelperCandidates=false;
        const bool compactMasks=desc.highFidelity && !desc.highFidelity->sides.empty() &&
            target.Samples==4 && Storage::CompactVisibility::Requested(desc.preferCompact);
        // Plain UV ownership uses the same raster program but no bindless
        // material table, baked sides or minimum number of object packets.
        const bool forwardMasks=projectShadows && desc.instancingEnabled && target.Samples==4 &&
            clocks.capable && GLAD_GL_NVX_gpu_memory_info;
        // Budget the fixed MSAA owner clear against dense cutout geometry.
        // Keep sparse geometry on the single material draw.
        const auto denseTriangles=std::max(8192ull,(1ull*target.Width*target.Height+127)/128);
        unsigned nextOwner=HighFidelityLighting::MaskAddress;
        unsigned nextProjected=HighFidelityLighting::MaskAddress;
        bool hasDenseMasks=false;
        bool fitDepth=projectShadows && target.Depth==FramebufferFormat::Depth24Stencil8;
        unsigned sideRanges=0;
        for(std::size_t index=0;index<count;++index)
        {
            const auto& draw=frame.Draws()[index];
            const ScenePipeline* role=nullptr;
            for(const auto& entry:desc.pipelines) if(entry.pipeline==draw.pipeline) {role=&entry;break;}
            if(!role) return Error("unregistered scene pipeline",Code::UnsupportedPipeline);
            if(draw.resources>=frame.Resources().size()) return Error("draw resources",Code::InvalidDraw);
            const auto& resources=frame.Resources()[draw.resources];
            if(projectShadows && resources.Material().Textures().size()+3>12)
                return Error("Material texture bindings overlap the reserved shadow units",Code::InvalidShadowSettings);
            const auto& pipeline=resources.Material().Pipeline().Description();
            bool triplanar=false,response=false;
            if(role->typedMaterial) {
                const auto& instance=*resources.Material().Source();
                const auto params=instance.Declaration()->Parameters();
                for(std::size_t p=0;p<params.size();++p) if(params[p].declaration.name=="mappingMode") {
                    const auto* mode=std::get_if<std::int32_t>(&instance.Values()[p]);
                    if(!mode || *mode<0 || *mode>1) return Error("material mapping value",Code::UnsupportedPipeline);
                    triplanar=*mode==1;
                }else if(params[p].declaration.name=="workingSheet"){
                    const auto* sheet=std::get_if<std::array<float,2>>(&instance.Values()[p]);
                    response=sheet && (*sheet)[0]!=0.f;
                }
                if(triplanar) {
                    for(unsigned c=0;c<4;++c) for(unsigned r=0;r<4;++r)
                        if(!std::isfinite(draw.worldTransform[c][r]))
                            return Error("Triplanar requires a finite object transform",Code::UnsupportedPipeline);
                    if(!SceneRenderResources::SupportsLocalProjection(draw.mesh, resources.Mesh().Revision()))
                        return Error("Triplanar requires a retained source with finite nonzero local normals",Code::UnsupportedPipeline);
                    const auto linear=glm::mat3(draw.worldTransform);
                    const auto determinant=glm::determinant(linear);
                    if(!std::isfinite(determinant) || determinant<=0)
                        return Error("Triplanar requires a finite nonsingular nonmirrored transform",Code::UnsupportedPipeline);
                    const auto inverse=glm::inverse(linear);
                    for(unsigned c=0;c<3;++c) for(unsigned r=0;r<3;++r)
                        if(!std::isfinite(inverse[c][r])) return Error("Triplanar normal matrix",Code::UnsupportedPipeline);
                    bool normal=false;
                    for(const auto& attribute:resources.Mesh()->Layout().attributes)
                        if(attribute.semantic==VertexSemantic::Normal) normal=true;
                    if(!normal) return Error("Triplanar requires authored local normals",Code::UnsupportedPipeline);
                }
            }
            if(!pipeline.depthTest || pipeline.polygon!=PolygonMode::Fill || pipeline.frontFace!=FrontFace::CounterClockwise
                || (pipeline.cull!=CullMode::Back && pipeline.cull!=CullMode::None)
                || (pipeline.depthCompare!=DepthCompare::Less && pipeline.depthCompare!=DepthCompare::LessEqual)
                || !std::isfinite(role->lineWidth) || role->lineWidth<=0 || !std::isfinite(role->opacity) || role->opacity<0 || role->opacity>1
                || (role->kind!=SceneMaterialKind::Lit && pipeline.alpha!=AlphaMode::Opaque))
                return Error("unsupported scene pipeline state",Code::UnsupportedPipeline);
            // Alpha coverage is a semantic material contract across all passes.
            if(pipeline.alpha!=AlphaMode::Opaque) {
                bool coverage=false;
                for(const auto& slot:resources.Material().Source()->Declaration()->Textures())
                    if(slot.declaration.name=="albedoMap") coverage=true;
                if(!coverage) return Error("alpha material needs albedoMap coverage",Code::UnsupportedPipeline);
            }
            auto& prepared=draws[index]; prepared={&draw,&resources,role};
            prepared.responseUV=response && !triplanar && pipeline.alpha==AlphaMode::Opaque;
            if(role->kind!=SceneMaterialKind::Sky && (!response || triplanar))fitDepth=false;
            prepared.selectionClass=desc.SelectionClass(draw.entity,&prepared.outlineOwner);
            bool found=false;
            const auto ranges=resources.Mesh()->Submeshes();
            for(std::size_t i=0;i<ranges.size();++i)
                if(ranges[i].firstElement==draw.submesh.firstElement && ranges[i].elementCount==draw.submesh.elementCount
                    && ranges[i].materialSlot==draw.submesh.materialSlot) {prepared.submesh=i;found=true;break;}
            if(!found) return Error("draw submesh",Code::InvalidDraw);
            if(!desc.lightmapDraws.empty()){
                auto it=std::ranges::lower_bound(desc.lightmapDraws,draw.entity,{},&LightmapDrawRange::entity);
                if(it!=desc.lightmapDraws.end() && it->entity==draw.entity && it->submesh==prepared.submesh &&
                   3ull*it->triangles==draw.submesh.elementCount){
                    // Negative addresses below -1 are disjoint from all GELM
                    // addresses and keep unrelated masked instances separate.
                    if(it->first>=HighFidelityLighting::MaskAddress){
                        if(!desc.highFidelity || desc.highFidelity->sides.empty() ||
                           it->first>=2*HighFidelityLighting::MaskAddress ||
                           (pipeline.alpha!=AlphaMode::Masked && pipeline.alpha!=AlphaMode::Opaque))
                            return Error("invalid supplemental surface owner",Code::InvalidDraw);
                        prepared.lightmapFirst=pipeline.alpha==AlphaMode::Masked ?
                            -2-int(it->first-HighFidelityLighting::MaskAddress) : int(it->first);
                    }else prepared.lightmapFirst=int(it->first);
                    prepared.lightmapCells=it->cells;
                }
            }
            if(prepared.lightmapFirst<=-2 && role->typedMaterial && !triplanar &&
               pipeline.depthCompare==DepthCompare::Less && resources.Material().Pipeline().Depth().write &&
               !resources.Material().Pipeline().Blend().enabled)++sideRanges;
            // Assign in frame order, before frustum or selection grouping.
            // This keeps the same object row as a cutout leaves the view.
            // Baked sides occupy [1,MaskAddress). The range above them
            // still leaves one bit for receiveShadows in an indirect row.
            if(pipeline.alpha==AlphaMode::Masked && role->typedMaterial && !triplanar &&
               prepared.lightmapFirst==-1 && pipeline.depthCompare==DepthCompare::Less &&
               resources.Material().Pipeline().Depth().write && !resources.Material().Pipeline().Blend().enabled){
                const auto triangles=draw.submesh.elementCount/3;
                const bool dense=forwardMasks && triangles>=denseTriangles;
                // The mirror has its own clear. Its visible set and overdraw
                // can be very different from those of the primary camera.
                if(forwardMasks && triangles && triangles<=2u*HighFidelityLighting::MaskAddress-nextProjected){
                    prepared.projectedOwner=nextProjected;
                    nextProjected+=unsigned(triangles);
                }
                if((compactMasks || dense) && triangles && triangles<=2u*HighFidelityLighting::MaskAddress-nextOwner){
                    prepared.pixelOwner=nextOwner;
                    nextOwner+=unsigned(triangles);
                    prepared.denseMask=dense;
                    hasDenseMasks|=dense;
                }
            }
            if(role->typedMaterial && pipeline.alpha==AlphaMode::Masked && (prepared.projectedOwner || prepared.denseMask || count<32))
                prepared.extendedMask=std::ranges::any_of(resources.Material().Source()->Declaration()->Parameters(),
                    [](const auto& parameter){return parameter.declaration.name=="materialChannels";});
            if(role->kind==SceneMaterialKind::Sky) conservative[conservativeCount++]=index;
            else if(role->kind==SceneMaterialKind::Helper || role->kind==SceneMaterialKind::PointLight)
                hasHelperCandidates=true;
        }
        // A canopy may comprise many short ranges. Keep the primitive
        // address stable across frustum changes and both camera domains.
        const bool bulkMasks=!compactMasks && !desc.localProbe && desc.fieldReceivers.empty() &&
            nextProjected-HighFidelityLighting::MaskAddress>=Storage::ProjectedReplay::threshold;
        if(bulkMasks){
            for(std::size_t i=0;i<count;++i){
                auto& d=draws[i];
                d.pixelOwner=d.projectedOwner;
                d.denseMask=d.pixelOwner!=0;
            }
            hasDenseMasks=true;
        }
        const auto rasterProjection=RasterProjection(frame,desc,{draws.get(),count},fitDepth);
        auto visibility=RenderVisibility::Build(frame,0,{conservative.get(),conservativeCount});
        if(!visibility) return std::unexpected(SubmissionError{"frame visibility",visibility.error()});
        FrameSubmissionStats stats; stats.visibility=visibility->Stats();
        auto mainVisible=visibility->Main(),pickVisible=visibility->Picking();
        if(!desc.editorHiddenEntities.empty()) {
            try {
                auto filter=[&](auto input,auto& output){output.clear();output.reserve(input.size());
                    for(auto i:input)if(desc.SceneVisible(draws[i].draw->entity))output.push_back(i);return std::span<const std::size_t>(output);};
                mainVisible=filter(mainVisible,m_Storage->visibleMain);pickVisible=filter(pickVisible,m_Storage->visiblePicking);
            } catch(const std::bad_alloc&) {return Error("editor visibility",Code::Allocation);}
        }
        auto pickCoverage=pickVisible;
        if(desc.pickingEnabled && desc.solidPickOcclusion && pickVisible.size()!=mainVisible.size()){
            // Retain draw order and alpha coverage. Unselectable opaque/masked surfaces write
            // the background ID at their real depth; the ordinary CPU pick table stays compact.
            auto& coverage=m_Storage->solidPickCoverage;coverage.clear();
            try {
                coverage.reserve(mainVisible.size());
                for(auto index:mainVisible){
                    const auto& draw=draws[index];
                    if(draw.draw->pickable || (draw.role->kind!=SceneMaterialKind::Sky &&
                        draw.role->kind!=SceneMaterialKind::Helper && draw.role->kind!=SceneMaterialKind::PointLight &&
                        draw.resources->Material().Pipeline().Alpha()!=AlphaMode::Transparent))coverage.push_back(index);
                }
            }catch(const std::bad_alloc&){return Error("picking occluder storage",Code::Allocation);}
            pickCoverage=coverage;
        }
        // Reuse the temporary ordinal buffer after general visibility owns its lists.
        std::size_t casterCount{};
        for(const auto index:visibility->Shadows())
            if(draws[index].role->kind==SceneMaterialKind::Lit) conservative[casterCount++]=index;
        const std::span<const std::size_t> casters(conservative.get(),casterCount);
        // Exact keys are independent of derived matrices, lists and layer masks.
        std::array<PassInputs,4> candidateInputs;
        constexpr RenderPass cachedPasses[]{RenderPass::DirectionalShadow,RenderPass::PointShadow,RenderPass::Picking,RenderPass::SpotShadow};
        const bool requested[]{directionalShadow,pointShadow,desc.pickingEnabled,spotShadow};
        for(std::size_t i=0;i<candidateInputs.size();++i) {
            if((i==2 && !desc.pickingEnabled) || (i==3 && !spotShadow) || (projectShadows && i<2)){stats.decisions[i].pass=cachedPasses[i];continue;}
            auto captured=CaptureInputs(cachedPasses[i],frame,desc,draws.get(),*visibility,m_Storage->spotTarget,pickCoverage,
                rasterProjection,i==3?std::move(m_Storage->spotScratch):PassInputs{});
            if(!captured) return std::unexpected(captured.error());
            candidateInputs[i]=std::move(*captured);
            const auto reasons=(i==2?history.picking:m_Storage->inputs[i]).Changes(candidateInputs[i]);
            stats.decisions[i]={cachedPasses[i],reasons,requested[i],requested[i] && reasons!=PassDirtyReason::None};
        }
        std::array<glm::mat4,5> cascadeMatrices;
        std::array<glm::mat4,6> pointMatrices;
        previous = cameraNear;
        if(stats.decisions[0].executed) for(std::size_t i=0;i<cascadeMatrices.size();++i) {
                const double end =
                    i + 1 == cascadeMatrices.size() ? cameraFar : desc.cascadeSplits[i];
                auto matrix = LightMatrix(camera, desc, lightDirection, previous, end);
                if (!matrix)
                    return std::unexpected(matrix.error());
                cascadeMatrices[i] = *matrix;
                previous = end;
        }
        if(stats.decisions[1].executed) {
            const auto& size=desc.pointShadow.Buffer().Description();
            pointMatrices=PointMatrices(position,desc.pointNear,pointFar,float(size.Width)/size.Height);
        }
        std::array<std::optional<RenderDetail::ShadowCasterLists>,3> shadowLists;
        for(std::size_t light=0;light<shadowLists.size();++light) {
            const auto decision=light==2?3:light;
            if(!stats.decisions[decision].requested) continue;
            if(!stats.decisions[decision].executed) {
                // Reuse value-only visibility metadata, never frame-local ordinals.
                // Submitted counts describe this frame, even on an exact cache hit.
                auto& counts=stats.shadowVisibility[light];
                counts=m_Storage->shadowVisibility[light];
                counts.total.submittedCasters=0;
                for(auto& layer:counts.layers) layer.submittedCasters=0;
                continue;
            }
            const auto matrices=light==0 ? std::span<const glm::mat4>(cascadeMatrices) : light==1?std::span<const glm::mat4>(pointMatrices):std::span<const glm::mat4>(&spotMatrix,1);
            auto lists=RenderDetail::ShadowCasterLists::Build(frame,casters,matrices,
                light==0 ? std::nullopt : std::optional(RenderDetail::ShadowPointRange{light==1?position:spot->position,light==1?pointFar:spot->range}),desc.shadowCullingEnabled);
            if(!lists) return std::unexpected(SubmissionError{"shadow caster lists",lists.error()});
            lists->stats.light=light==0 ? directional->entity : light==1?point->entity:spot->entity;
            stats.shadowVisibility[light]=lists->stats;
            if(light<2) for(std::size_t layer=0;layer<matrices.size();++layer)
                for(const auto index:lists->Layer(layer)) draws[index].shadowMasks[light]|=1u<<layer;
            shadowLists[light]=std::move(*lists);
        }
        EntityPickTable candidatePicks;
        if(desc.pickingEnabled){
            // The signed pixel indexes only the ordered pickable identities. Transforms,
            // mesh revisions and camera changes independently govern the actual picking image.
            const bool cacheable=pickVisible.size()>=64 && pickVisible.size()<=SceneResident::maxRows;
            const bool reuse=cacheable && history.pickOrdinals.size()==pickVisible.size() &&
                std::equal(pickVisible.begin(),pickVisible.end(),history.pickOrdinals.begin(),
                    [&](std::size_t i,const auto& row){return draws[i].draw->entity==row.entity;});
            if(reuse){
                for(std::size_t i=0;i<pickVisible.size();++i)draws[pickVisible[i]].pixel=history.pickOrdinals[i].pixel;
                candidatePicks=history.ordinalTable;++clocks.pickTableHits;
            }else{
                history.pickOrdinals.clear();
                for(auto index:pickVisible){
                    auto& draw=draws[index];
                    auto pixel=candidatePicks.Encode(draw.draw->entity);
                    if(!pixel)return std::unexpected(SubmissionError{"pick encoding",pixel.error()});
                    draw.pixel=*pixel;
                }
                if(cacheable){
                    history.ordinalTable=candidatePicks;
                    history.pickOrdinals.reserve(pickVisible.size());
                    for(auto i:pickVisible)history.pickOrdinals.push_back({draws[i].draw->entity,draws[i].pixel});
                }
            }
        }
        // Disjoint pass partitions fit in count ordinals. Allocate before GL;
        // failure returns a typed error without partially submitting the frame.
        std::unique_ptr<std::size_t[]> ordering(new (std::nothrow) std::size_t[count]);
        if(count && !ordering) return Error("draw ordering",Code::Allocation);
        std::span<std::size_t> remaining(ordering.get(),count);
        auto copyIndices=[&](std::span<const std::size_t> source) {
            auto result=remaining.first(source.size());
            std::size_t used{};for(auto i:source)if(desc.SceneVisible(draws[i].draw->entity))result[used++]=i;
            remaining=remaining.subspan(used);
            return result.first(used);
        };
        auto opaque=copyIndices(visibility->Opaque());
        auto masked=copyIndices(visibility->Masked());
        auto transparent=copyIndices(visibility->Transparent());
        RenderDetail::SortLocality(opaque,frame.Draws());
        RenderDetail::SortLocality(masked,frame.Draws());
        RenderDetail::SortTransparent(transparent,frame.Draws(),camera);
        stats.lighting.materialsReused=m_Storage->materials && m_Storage->materials->Matches(frame,desc.pipelines);
        if(!stats.lighting.materialsReused){
            auto next=RenderBackend::MaterialBatch::Pack(frame,desc.pipelines,m_Storage->materialLimit);
            if(!next)return std::unexpected(next.error());
            m_Storage->materials=std::move(*next);m_Storage->materialPending=true;
        }
        auto& materialBatch=m_Storage->materials;
        // The reflected eye can use the full light list, never the main
        // eye's screen-space tiles. Reserve individual planar receivers
        // before batching so a frustum change cannot instance them away.
        using Planar=Storage::ForwardReflections;
        Planar::Plan forwardPlan;
        const auto* cpuFrame=RenderCpu::FrameAccess::Storage(frame);
        const bool clippedLights=lights && cpuFrame &&
            (cpuFrame->offscreen.incomplete || cpuFrame->offscreen.Count());
        // A few indexed ranges can still describe millions of triangles.
        // Only fit a whole reflected scene when its actual cost fits.
        if(Planar::Small({draws.get(),count},camera,desc) && !clippedLights && desc.color.IsLinearHdr() && projectShadows && desc.environmentLighting &&
           desc.iblIntensity>0 && !desc.highFidelity && !desc.directionalLightmap && !desc.localProbe &&
           !desc.reflectionVisibility && desc.fieldReceivers.empty() && (!lights || !(*lights->assignment)[7]) &&
           target.Samples==4 && GLAD_GL_NVX_gpu_memory_info)
            forwardPlan=Planar::Select({draws.get(),count},camera,desc);
        else if(desc.color.IsLinearHdr() && projectShadows &&
                target.Samples==4 && GLAD_GL_NVX_gpu_memory_info && camera.projection[3][3]==0.f &&
                (!desc.highFidelity || (desc.highFidelity->layout!=LightmapLayout::EmissiveSurface &&
                                        desc.highFidelity->layout!=LightmapLayout::EmissiveSurfaceReflections))){
            for(auto i:opaque)draws[i].primaryOpaque=true;
            forwardPlan=Planar::Project({draws.get(),count},camera,desc);
        }
        // Screen-space visibility must not remove a light from an
        // offscreen object. Merge the frozen records in scene order only
        // when there is a real secondary view. Each eye has its own tiles.
        std::optional<RenderFrame> expandedLights;
        if(forwardPlan.count && forwardPlan.projected && clippedLights){
            auto expanded=RenderBackend::IncludeOffscreenLights(frame);
            if(expanded && expanded->ViewLights() &&
               expanded->ViewLights()->assignment->size()<=m_Storage->materialLimit/sizeof(std::uint32_t))
                expandedLights.emplace(std::move(*expanded));
            else forwardPlan={}; // Never shade a partial light list.
        }
        auto& pool=m_Storage->pool;
        const auto poolStart=clocks.log?SDL_GetPerformanceCounter():0;
        clocks.setupTicks=poolStart-clocks.stageEntry;
        if(projectShadows){
            const auto spotEdge=std::uint64_t(AllocatedSpotShadowWidth());
            // Shadow ownership must include receivers only visible in the
            // reflected eye. Never let an optional view displace a primary
            // shadow owner or expand the world's depth budget.
            const auto prepare=[&](std::span<const std::size_t> visible,bool reflected){
                return PrepareProjectShadows(pool,reflected && expandedLights?*expandedLights:frame,frame,desc,draws.get(),casters,visible,*materialBatch,
                    cameraNear,cameraFar,desc.externalShadowBytes+4*spotEdge*spotEdge,reflected,
                    bulkMasks && m_Storage->supportsVertexLayers && GeometryArena::SupportsObjectDraws() &&
                    // Analytic indirect uses the standard live cascade coordinates.
                    // Spatial and companion maps can require unwrapped sun bounds.
                    count<=SceneResident::maxRows &&
                    (!desc.directionalLightmap || desc.directionalLightmap->analyticIndirect || desc.directionalLightmap->mixedSurface));
            };
            const bool reflected=forwardPlan.projected && forwardPlan.count;
            std::span<const std::size_t> receivers=mainVisible;
            if(reflected)receivers=Planar::ShadowReceivers(forwardPlan,{draws.get(),count},mainVisible,
                camera,desc,m_Storage->projectedReceivers);
            auto ready=prepare(receivers,reflected);
            if(!ready && reflected){
                // A capacity error is recoverable before any draw. Missing
                // maps give zero hit confidence in the reflected material.
                const auto* cause=std::get_if<Code>(&ready.error().cause);
                if(cause && *cause==Code::InvalidShadowSettings){
                    if(expandedLights){expandedLights.reset();forwardPlan={};}
                    ready=prepare(mainVisible,false);
                }
            }
            if(!ready)return std::unexpected(ready.error());
        }
        if(expandedLights){
            lights=expandedLights->ViewLights();
            const auto points=expandedLights->PointLights();
            const auto spots=expandedLights->SpotLights();
            point=points.empty()?nullptr:points.data();
            spot=spots.empty()?nullptr:spots.data();
            if(point){position=point->position;pointFar=point->range;}
        }
        clocks.poolTicks=clocks.log?SDL_GetPerformanceCounter()-poolStart:0;
        unsigned partitions=2u+unsigned(stats.decisions[3].executed);
        if(projectShadows){
            for(const auto& job:std::span(pool.work).first(pool.workCount))partitions+=unsigned(job.dirtyMask!=0);
        }else partitions+=unsigned(stats.decisions[0].executed)+unsigned(stats.decisions[1].executed);
        auto* instancePlan=&m_Storage->instanceScratch;
        if(auto space=instancePlan->Reserve(count,m_Storage->materialLimit,desc.instancingEnabled,partitions);!space)
            return std::unexpected(space.error());
        const auto* stencilSelected=desc.color.Description().Storage.Depth==FramebufferFormat::Depth24Stencil8
            && (desc.selectedEntity || !desc.selectedEntities.empty() || desc.hoveredEntity) ? &desc : nullptr;
        if(stencilSelected) {
            // Selection must not fragment otherwise compatible opaque instances
            // into alternating serial draws. Reorder only within a compatible
            // opaque/masked run; transparent, picking and shadow order is unchanged.
            const auto groupSelection=[&](std::span<std::size_t> indices) {
                for(std::size_t first=0;first<indices.size();) {
                    auto end=first+1;
                    while(end<indices.size() && Compatible(draws[indices[first]],draws[indices[end]]))++end;
                    std::sort(indices.begin()+first,indices.begin()+end,[&](auto a,auto b) {
                        const auto lhs=draws[a].selectionClass,rhs=draws[b].selectionClass;
                        // With GL_LESS a coincident duplicate drawn first owns stencil. Match the
                        // visible selection's feedback without changing batching or material order.
                        if(desc.solidPickOcclusion && (lhs==0)!=(rhs==0))return lhs!=0;
                        return lhs!=rhs?lhs<rhs:a<b;
                    });
                    first=end;
                }
            };
            groupSelection(opaque);groupSelection(masked);
        }
        const auto opaqueGroups=instancePlan->Append(opaque,draws.get(),stencilSelected,true);
        const auto maskedGroups=instancePlan->Append(masked,draws.get(),stencilSelected,true,bulkMasks);
        std::array<std::span<const InstanceGroup>,3> shadowGroups;
        for(std::size_t light=0;light<shadowGroups.size();++light)
            shadowGroups[light]=instancePlan->Append(stats.decisions[light==2?3:light].executed
                ?shadowLists[light]->Union():std::span<const std::size_t>{},draws.get());
        const auto pickingGroups=instancePlan->Append(stats.decisions[2].executed
            ?pickCoverage:std::span<const std::size_t>{},draws.get());
        std::array<std::span<const InstanceGroup>,RenderDetail::ShadowPool::MaxOwners> ownedGroups;
        if(projectShadows){
            for(unsigned slot=0;slot<pool.workCount;++slot){
                const auto& job=pool.work[slot];
                // Wrapped depth assembles the actual draws within each
                // scissored region. A caster may span more than one region.
                if(job.depth && job.projection.wrapped)continue;
                if(slot<pool.FirstSpot)for(std::size_t i=0;i<job.draws.size();++i)draws[job.draws[i]].shadowMasks[slot/2]=job.masks[i];
                // A mixed instance group forces the entire shadow job through
                // the geometry stage. Give each dense directional caster its
                // own layer mask. The indexed draws still share MDI packets.
                const bool packets=slot<2 && bulkMasks && m_Storage->supportsVertexLayers &&
                    job.draws.size()>=32 && count<=SceneResident::maxRows;
                ownedGroups[slot]=instancePlan->Append(job.draws,draws.get(),nullptr,false,packets);
            }
        }
        RenderBackend::PackedFrame packedFrame;
        packedFrame.splits[14][1]=desc.previewBaseColor ? 1.f : 0.f;
        if(const auto& environment=desc.environmentLighting){
            const auto yaw=glm::radians(desc.skyDegrees);
            packedFrame.splits[15][1]=std::cos(yaw);
            packedFrame.splits[15][2]=std::sin(yaw);
            packedFrame.splits[15][3]=desc.iblIntensity*environment->RadianceScale();
            packedFrame.splits[14][3]=static_cast<float>(environment->MipCount());
        }
        // Keep local PCSS loops bounded without cloning a disk of texture
        // instructions into each material. Split boundaries use the x lane.
        packedFrame.splits[2][1]=1.f;
        packedFrame.splits[2][3]=8.f;
        packedFrame.splits[3][3]=12.f;
        if(directionalShadow) packedFrame.cascades=m_Storage->lastFrame.cascades;
        if(pointShadow) packedFrame.pointMatrices=m_Storage->lastFrame.pointMatrices;
        const auto matrixWords=[](const glm::mat4& value) { RenderBackend::MatrixWords words;std::copy_n(glm::value_ptr(value),16,words.begin());return words; };
        const auto lane=[](glm::vec3 value) { return RenderBackend::FloatLane{value.x,value.y,value.z,0}; };
        if(projectShadows){
            packedFrame.splits[1][2]=1.f;
            packedFrame.splits[1][3]=static_cast<float>(cameraNear);
            packedFrame.splits[0][3]=static_cast<float>(pool.workCount-pool.FirstSpot);
            for(unsigned slot=0;slot<pool.workCount;++slot)if(const auto& job=pool.work[slot];job.depth){
                const auto& p=job.projection;
                if(p.kind==Component::RenderLightKind::Spot){
                    const unsigned index=slot-pool.FirstSpot;
                    packedFrame.spotLookup[p.record/32][(p.record/8)%4]|=(index+1)<<((p.record%8)*4);
                    auto& owner=packedFrame.spotOwners[index];owner.matrix=matrixWords(p.matrix[0]);
                    owner.projection={p.nearPlane,p.range,p.projectionScale,1.f/float(p.resolution)};
                    owner.filter={float(p.appearance.filter),p.appearance.sourceRadius,p.spot.bias,float(p.spot.pcfRadius)};
                    const unsigned width=2u*static_cast<unsigned>(p.spot.pcfRadius)+1u;
                    const unsigned samples=p.appearance.filter==Component::LightShadowFilter::ContactHardening?12u:
                        p.appearance.filter==Component::LightShadowFilter::Hard?1u:width*width;
                    owner.page={job.pageBinding,job.imageLayer,p.record,samples};
                    continue;
                }
                const bool isPoint=p.kind==Component::RenderLightKind::Point;
                packedFrame.shadowOwners[slot]=p.record;
                packedFrame.ownerLayers[slot]=p.receiverLayers;
                packedFrame.ownerVectors[slot]=lane(isPoint?p.position:p.direction);
                if(isPoint)packedFrame.ownerVectors[slot][3]=p.nearPlane;
                packedFrame.ownerFilters[slot]={float(p.appearance.filter),isPoint?p.appearance.sourceRadius:
                    std::tan(glm::radians(.5f*p.appearance.sourceAngleDegrees)),1.f/float(p.resolution),isPoint?p.range:float(p.requiredLayers)};
                if(!isPoint)for(unsigned i=0;i<p.layers;++i){
                    const unsigned cascade=slot*5+i;
                    const auto& matrix=p.matrix[i];
                    auto& receiver=packedFrame.ownerCascades[cascade];
                    receiver=matrixWords(matrix);
                    // Orthographic receivers only use xyz. The first three
                    // lanes of the unused last row carry the logical depth
                    // fit. Never alter the matrix used to rasterize the page.
                    const auto remap=pool.cascadeFits[slot][i].depthRemap;
                    receiver[3]=remap.x;
                    receiver[7]=remap.y;
                    receiver[11]=remap.z;
                    if(p.wrapped)receiver[15]=-1.f;
                    if(pool.fits[slot].reflected){
                        // The five unused vec4 lanes 7..11 hold two XY
                        // offsets each. Snap depth storage, never the blend.
                        const auto shift=pool.cascadeFits[slot][i].opticalShift;
                        packedFrame.splits[7+i][slot*2]=shift.x;
                        packedFrame.splits[7+i][slot*2+1]=shift.y;
                    }
                    const auto axis=glm::transpose(glm::mat3(matrix));
                    const glm::vec2 scale{glm::length(axis[0]),glm::length(axis[1])};
                    const float depth=glm::length(axis[2]);
                    const float texel=1.f/float(p.resolution);
                    packedFrame.cascadeScales[cascade]={.5f*scale.x,.5f*scale.y,2.f/std::max(depth,1e-12f),
                        depth*glm::length(texel/scale)};
                }
            }
        }
        packedFrame.view=matrixWords(camera.view);packedFrame.projection=matrixWords(rasterProjection);
        packedFrame.skyView=matrixWords(glm::mat4(glm::mat3(camera.view)));
        packedFrame.viewPosition=lane(camera.worldPosition);packedFrame.lightDirection=lane(lightDirection);packedFrame.lightPosition=lane(position);
        // Five cascade splits occupy slots 0–4. Slot 6 carries the homogeneous
        // eye for PBR in the same frame upload: a point or a parallel direction.
        if(camera.projection[3][3]==1.f)
            packedFrame.splits[6]={camera.view[0][2],camera.view[1][2],camera.view[2][2],0.f};
        else
            packedFrame.splits[6]={camera.worldPosition.x,camera.worldPosition.y,camera.worldPosition.z,1.f};
        packedFrame.directionalColor=lane(directional?directional->color*directional->intensity:glm::vec3(0));
        packedFrame.pointColor=lane(point?point->color*point->intensity:glm::vec3(0));
        packedFrame.splits[5][1]=float(desc.smoothPunctualFalloff);
        auto& bounds=m_Storage->sunBounds;
        bool boundSun=false;
        const bool mixed=desc.highFidelity && desc.highFidelity->layout==LightmapLayout::MixedSurface;
        if((desc.directionalLightmap && desc.directionalLightmap->mixedSurface)!=mixed)
            return Error("Mixed lighting requires the complete pair",Code::Context);
        const bool spatial=desc.directionalLightmap && desc.directionalLightmap->spatial && !mixed;
        if(!mixed && (spatial || desc.highFidelity) && projectShadows && pool.work[0].depth &&
           packedFrame.ownerFilters[0][0]==float(Component::LightShadowFilter::ContactHardening) &&
           packedFrame.ownerFilters[0][1]>0.f){
            auto ready=bounds.Prepare(pool.work[0]);
            if(!ready)return std::unexpected(ready.error());
            boundSun=*ready;
        }
        if(!boundSun)bounds.Clear();
        // Exact integer packing. No lookup beyond an initialized layer.
        packedFrame.splits[5][3]=boundSun?float(8u*bounds.width+pool.work[0].projection.requiredLayers):0.f;
        if(lights){
            const auto& records=*lights->records;
            const auto& assignment=*lights->assignment;
            std::copy_n(assignment.begin()+4,4,packedFrame.receiverCounts.begin());
            if(desc.smoothPunctualFalloff && assignment[7]){
                const auto tileWords=std::size_t(assignment[6])*((assignment[3]-1)/16+1)*assignment[7];
                if(assignment.size()>8+tileWords)
                    packedFrame.splits[5][2]=static_cast<float>(tileWords);
            }
            if(records.packed.size()<=packedFrame.receiverLights.size())
                std::ranges::copy(records.packed,packedFrame.receiverLights.begin());
            // One unrestricted light of each type already has exact frame-uniform
            // carriers. Other views need per-record layer tests or tile traversal.
            const bool uniformLights=records.directional<=1 && records.point<=1
                && records.packed.size()-records.directional-records.point<=1
                && std::ranges::all_of(records.packed,[](const auto& light){return light.meta[1]==UINT32_MAX;});
            // Only x in each split lane is a cascade boundary.
            packedFrame.splits[0][1]=static_cast<float>(records.directional+records.point);
            packedFrame.splits[0][2]=uniformLights?0.f:1.f;
            if(directional)std::copy_n(records.packed.front().radianceInnerCos.begin(),3,packedFrame.directionalColor.begin());
            if(point)std::copy_n(records.packed[records.directional].radianceInnerCos.begin(),3,packedFrame.pointColor.begin());
        }
        // Reciprocal light ranges fit in the existing frame block. Zero keeps legacy shading.
        if (point && desc.smoothPunctualFalloff) {
            packedFrame.pointColor[3] = 1.f / point->range;
            packedFrame.lightPosition[3] = static_cast<float>(point->attenuation.distance);
            packedFrame.viewPosition[3] = point->attenuation.InverseFadeWidth();
        }
        const float pointTexelScale=pointShadow && desc.texelScaledPointShadows ?
            2.f/float(desc.pointShadow.Buffer().Description().Width) : 0.f;
        packedFrame.planes = {static_cast<float>(cameraFar), pointFar, pointTexelScale, 0};
        packedFrame.lights={bool(directional),bool(point),directionalShadow,pointShadow};
        if(spot) {
            packedFrame.spotMatrix=matrixWords(spotMatrix);
            packedFrame.spotShadow={float(spotShadow),spot->shadows.spot.bias,float(spot->shadows.spot.pcfRadius),
                desc.smoothPunctualFalloff ? 1.f / spot->range : 0.f};
            if(desc.smoothPunctualFalloff) {
                packedFrame.directionalColor[3] = static_cast<float>(spot->attenuation.distance);
                packedFrame.lightDirection[3] = spot->attenuation.InverseFadeWidth();
                packedFrame.planes[3] = static_cast<float>(spot->attenuation.angular);
            }
            // The first unrestricted receiver can use the original direct PCF lookup.
            // Its depth still belongs to the same pooled slice as every other Spot.
            if(projectShadows && pool.workCount==pool.FirstSpot+1){
                const auto& first=pool.work[pool.FirstSpot];const auto& p=first.projection;
                if(p.light==spot->entity && p.appearance.filter!=Component::LightShadowFilter::ContactHardening){
                    packedFrame.spotMatrix=matrixWords(p.matrix[0]);
                    packedFrame.spotShadow[0]=1.f;
                    packedFrame.spotShadow[2]=p.appearance.filter==Component::LightShadowFilter::Hard?0.f:float(p.spot.pcfRadius);
                    packedFrame.splits[4][3]=1.f;
                    packedFrame.splits[0][3]=0.f;
                }
            }
            packedFrame.spotPosition=lane(spot->position);packedFrame.spotPosition[3]=spot->range;
            packedFrame.spotDirection=lane(spot->direction);packedFrame.spotDirection[3]=std::cos(spot->innerConeRadians);
            packedFrame.spotColor=lane(spot->color*spot->intensity);packedFrame.spotColor[3]=std::cos(spot->outerConeRadians);
            if(lights){
                const auto& v=lights->records->packed[lights->records->directional+lights->records->point];
                std::copy_n(v.radianceInnerCos.begin(),3,packedFrame.spotColor.begin());
            }
        }
        if(!lights){
            // The compatibility submitter admits one light of each type. Express
            // its existing uniform values in the receiver's ordinary record ABI.
            packedFrame.receiverCounts={unsigned(directional!=nullptr),unsigned(point!=nullptr)+unsigned(spot!=nullptr),0,0};
            unsigned ordinal=0;
            const auto append=[&](unsigned kind,const auto& source,RenderBackend::FloatLane positionRange,
                                  RenderBackend::FloatLane directionOuter,RenderBackend::FloatLane radianceInner){
                auto& record=packedFrame.receiverLights[ordinal++];
                record.positionRange=positionRange;record.directionOuterCos=directionOuter;record.radianceInnerCos=radianceInner;
                record.meta={kind | (unsigned(source.shadows.castShadows)<<8),UINT32_MAX,0,UINT32_MAX};
                if constexpr(requires {source.attenuation;}) {
                    record.meta[0]|=std::uint32_t(source.attenuation.distance)<<16 | std::uint32_t(source.attenuation.angular)<<24;
                    record.meta[2]=std::bit_cast<std::uint32_t>(source.attenuation.fadeStart);
                }
            };
            if(directional)append(0,*directional,{},lane(directional->direction),packedFrame.directionalColor);
            if(point){
                auto positionRange=packedFrame.lightPosition;positionRange[3]=pointFar;
                append(1,*point,positionRange,{},packedFrame.pointColor);
            }
            packedFrame.splits[0][1]=float(ordinal);
            if(spot){
                auto direction=packedFrame.spotDirection,color=packedFrame.spotColor;
                direction[3]=packedFrame.spotColor[3];color[3]=packedFrame.spotDirection[3];
                append(2,*spot,packedFrame.spotPosition,direction,color);
            }
        }
        previous = cameraNear;
        for(std::size_t i=0;i<desc.cascadeSplits.size();++i) {
            packedFrame.splits[i][0]=desc.cascadeSplits[i];
            if(stats.decisions[0].executed) packedFrame.cascades[i]=matrixWords(cascadeMatrices[i]);
            previous=desc.cascadeSplits[i];
        }
        if(stats.decisions[1].executed)
            for(std::size_t i=0;i<pointMatrices.size();++i) packedFrame.pointMatrices[i]=matrixWords(pointMatrices[i]);
        RenderBackend::UploadBindings uploadRestore;
        struct InstanceBindingRestore {
            RenderBackend::UploadBindings::Binding binding=RenderBackend::UploadBindings::Capture(
                GL_SHADER_STORAGE_BUFFER_BINDING,GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,1);
            ~InstanceBindingRestore() { RenderBackend::UploadBindings::Restore(GL_SHADER_STORAGE_BUFFER,1,binding); }
        } instanceRestore;
        TargetRestore restore;
        State state; // Ends before restore and every external scheduler boundary.
        auto& storage=*m_Storage;
        bool sharedSelection=false, multiSelection=false,hasUnselectedDepthWriter=false;
        unsigned firstOwner=0;
        bool distinctOwners=false,usePickOwners=desc.pickingEnabled;
        bool stencilOwners=false;
        int largestSelectedPixel=-1;
        Storage::SelectionVariant* selection=nullptr;
        unsigned selectionRows{},selectionHalo{};
        if(desc.selectedEntity || !desc.selectedEntities.empty() || desc.hoveredEntity) {
            for(auto i:mainVisible) {
                const auto classification=draws[i].selectionClass;
                if(desc.selectedOwnersRevision || !desc.selectedOwners.empty()){
                    const auto& d=draws[i];
                    if(d.outlineOwner){
                        if(!firstOwner)firstOwner=d.outlineOwner;
                        distinctOwners|=d.outlineOwner!=firstOwner;
                        largestSelectedPixel=std::max(largestSelectedPixel,d.pixel);
                        usePickOwners&=d.pixel>=0;
                    }
                    // Ordinary picking and outline masks deliberately differ for blended alpha.
                    if(d.role->kind!=SceneMaterialKind::Sky){
                        const auto& pipeline=d.resources->Material().Pipeline();
                        usePickOwners&=pipeline.Depth().write && pipeline.Alpha()!=AlphaMode::Transparent &&
                            (d.draw->pickable || (desc.solidPickOcclusion && d.role->kind!=SceneMaterialKind::Helper &&
                                                  d.role->kind!=SceneMaterialKind::PointLight));
                    }
                }
                if(classification==1) ++stats.selectionActiveDraws;
                if(classification==2) {++stats.selectionSecondaryDraws;multiSelection=true;}
                if(classification==3) {++stats.selectionHoverDraws;multiSelection=true;}
            }
            if(!std::isfinite(desc.selectionPixelsPerDip.x) || !std::isfinite(desc.selectionPixelsPerDip.y)
                || desc.selectionPixelsPerDip.x<=0 || desc.selectionPixelsPerDip.y<=0)
                return Error("selection viewport ratio",Code::InvalidCamera);
            stats.selectionRegion=SelectionRegion(camera,desc,draws.get(),mainVisible);
            if(stats.selectionRegion.width && stats.selectionRegion.height) {
                const auto& target=desc.color.Description().Storage;
                const bool ms=target.Samples>1;
                sharedSelection=target.Depth==FramebufferFormat::Depth24Stencil8;
                for(auto i:mainVisible) {
                    const auto& draw=draws[i];
                    if(!draw.selectionClass && hasUnselectedDepthWriter)continue;
                    const auto& pipeline=draw.resources->Material().Pipeline();
                    const bool writesDepth=draw.role->kind!=SceneMaterialKind::Sky && pipeline.Depth().write
                        && pipeline.Alpha()!=AlphaMode::Transparent;
                    if(draw.selectionClass)sharedSelection&=writesDepth;
                    else hasUnselectedDepthWriter|=writesDepth;
                }
                if(!desc.pickingEnabled && sharedSelection && distinctOwners && !stats.selectionHoverDraws) {
                    // Bits 0..3 retain visible and projected selection/hover. During navigation,
                    // the material draw can stamp a small owner into bits 4..7 at each winning
                    // sample. Keep the full-ID path if a batch needs multiple stencil references.
                    const auto canStampDraw=[&](std::size_t i) {
                        const auto& d=draws[i];
                        if(d.role->kind==SceneMaterialKind::Sky)return true;
                        const auto& p=d.resources->Material().Pipeline();
                        return d.outlineOwner<=15 && p.Depth().write && p.Alpha()!=AlphaMode::Transparent;
                    };
                    const auto oneOwnerPerBatch=[&](const InstanceGroup& group) {
                        const auto& first=draws[group.index];
                        if(!first.selectionClass || group.count==1)return true;
                        const auto owner=first.outlineOwner;
                        const auto instances=std::span(instancePlan->instances.get()+group.base,group.count);
                        return std::ranges::all_of(instances,[owner](const auto& instance){return instance.identity1[3]==owner;});
                    };
                    stencilOwners=std::ranges::all_of(mainVisible,canStampDraw) &&
                        std::ranges::all_of(opaqueGroups,oneOwnerPerBatch) && std::ranges::all_of(maskedGroups,oneOwnerPerBatch);
                }
                const auto variant=(multiSelection?4:0)+(sharedSelection?2:0)+(ms?1:0);
                selection=&storage.selectionVariants[variant];
                if(auto ready=PrepareSelectionPrograms(ms,sharedSelection,multiSelection);!ready)
                    return std::unexpected(ready.error());
                usePickOwners&=largestSelectedPixel>=0 && largestSelectedPixel<65536;
            }
        }
        if (!frame.DebugLines().empty())
        {
            // Private backend resources belong to this existing submission owner.
            // The immutable frame keeps values only, and survives producer reuse.
            struct DebugVertex { glm::vec3 position; glm::vec4 color; };
            storage.debugRevision=0;
            const auto count=frame.DebugLines().size()*2;
            std::unique_ptr<DebugVertex[]> vertices(new(std::nothrow) DebugVertex[count]);
            if (!vertices) return Error("debug vertex allocation",Code::Allocation);
            for (std::size_t i=0;i<frame.DebugLines().size();++i) {
                const auto& line=frame.DebugLines()[i];
                vertices[2*i]={line.start,line.color}; vertices[2*i+1]={line.end,line.color};
            }
            if (!storage.debug.IsLinked()) {
                auto shader=DebugLineProgram();
                if (!shader) return std::unexpected(SubmissionError{"debug shader",shader.error()});
                storage.debug=std::move(*shader);
            }
            if (auto r=storage.debugUpload.Update(std::as_bytes(std::span(vertices.get(),count)),GL_STREAM_DRAW);!r)
                return std::unexpected(r.error());
            if (!storage.debugVao) {
                glCreateVertexArrays(1,&storage.debugVao);
                if (!storage.debugVao) return Error("debug vertex array",Code::Allocation);
                glVertexArrayVertexBuffer(storage.debugVao,0,storage.debugUpload.Name(),0,sizeof(DebugVertex));
                glEnableVertexArrayAttrib(storage.debugVao,0); glEnableVertexArrayAttrib(storage.debugVao,1);
                glVertexArrayAttribFormat(storage.debugVao,0,3,GL_FLOAT,GL_FALSE,offsetof(DebugVertex,position));
                glVertexArrayAttribFormat(storage.debugVao,1,4,GL_FLOAT,GL_FALSE,offsetof(DebugVertex,color));
                glVertexArrayAttribBinding(storage.debugVao,0,0); glVertexArrayAttribBinding(storage.debugVao,1,0);
            }
            if (glGetError()!=GL_NO_ERROR) return Error("debug preparation",Code::Driver);
        }
        // This is an additive unbaked receiver. Its world-space source set
        // must never depend on whether the eye has a projected reflection.
        bool diffuseReady=false;
        const char* fallback=nullptr;
        if(desc.localDiffuseBounce){
            // Correlated direct-only materials can populate fieldReceivers without a field.
            if(desc.highFidelity || desc.irradianceField || desc.directionalLightmap ||
               desc.localProbe || desc.reflectionVisibility)
                fallback="Another lighting provider owns this view.";
            else if(!GLAD_GL_NVX_gpu_memory_info)
                fallback="Device memory pressure cannot be sampled.";
            else if(!projectShadows || !desc.color.IsLinearHdr() || desc.previewBaseColor || !materialBatch)
                fallback="The current view lacks a compatible HDR lighting pass.";
            else{
                auto all=lights;
                if(all && clippedLights && !expandedLights){
                    auto merged=RenderBackend::IncludeOffscreenLights(frame);
                    all=merged?merged->ViewLights():nullptr;
                }
                if(!all)fallback="The complete analytic light set is unavailable.";
                else{
                    auto ready=storage.localBounce.Prepare({draws.get(),count},*materialBatch,camera,desc,
                        *all,storage.materialLimit,stats);
                    if(!ready)return std::unexpected(ready.error());
                    diffuseReady=*ready;
                    if(!diffuseReady)fallback=storage.localBounce.refusal;
                }
            }
        }
        storage.localBounce.Report(stats.lighting,diffuseReady,fallback);
        packedFrame.splits[14][2]=float(diffuseReady);
        if(auto uploaded=storage.frameUpload.Update(std::as_bytes(std::span(&packedFrame,1)),GL_STREAM_DRAW);!uploaded)
            return std::unexpected(uploaded.error());
        if(storage.materialPending){
            if(auto uploaded=storage.materialUpload.Update(materialBatch->Bytes(),GL_DYNAMIC_DRAW,&stats.lighting.materialUploadBytes,16);!uploaded)
                return std::unexpected(uploaded.error());
            storage.materialPending=false;
        }
        if(auto uploaded=storage.instanceUpload.Update(instancePlan->Bytes(),GL_STREAM_DRAW);!uploaded)
            return std::unexpected(uploaded.error());
        glBindBufferBase(GL_UNIFORM_BUFFER,1,storage.frameUpload.Name());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,storage.materialUpload.Name());
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,1,storage.instanceUpload.Name());
        bool sceneReady=false;
        try {
            if(projectShadows && desc.instancingEnabled)
                sceneReady=storage.sceneResident.Prepare(draws.get(),count,*materialBatch);
        } catch(const std::bad_alloc&) { storage.sceneResident.DropTable(); }
        if(sceneReady && glGetError()!=GL_NO_ERROR)return Error("persistent scene upload",Code::Driver);
        std::optional<SceneBindings> sceneBindings;
        if(sceneReady){sceneBindings.emplace();glBindBufferBase(GL_SHADER_STORAGE_BUFFER,4,storage.sceneResident.objects);}
        struct SceneCounters {SceneResident& scene;bool eligible;~SceneCounters(){if(eligible)scene.WriteCounters();}} sceneCounters{storage.sceneResident,sceneReady};

        struct ViewBindings {
            RenderBackend::UploadBindings::Binding binding[2];
            ViewBindings(){
                for(unsigned i=0;i<2;++i)binding[i]=RenderBackend::UploadBindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,
                    GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,RenderBackend::LightRecordBinding+i);
            }
            ~ViewBindings(){for(unsigned i=0;i<2;++i)RenderBackend::UploadBindings::Restore(GL_SHADER_STORAGE_BUFFER,
                RenderBackend::LightRecordBinding+i,binding[i]);}
        };
        std::optional<ViewBindings> viewBindings;
        if(lights){
            viewBindings.emplace();
            const auto& records=*lights->records;
            const auto& list=*lights->assignment;
            auto& metric=stats.lighting;
            metric.directional=records.directional;metric.local=records.packed.size()-records.directional;
            metric.tiled=list[7]!=0;metric.tileBytes=(list.size()-8)*sizeof(std::uint32_t);
            metric.recordsReused=storage.residentLights && storage.residentLights->records==lights->records;
            metric.assignmentReused=storage.residentLights && storage.residentLights->assignment==lights->assignment;
            if(!metric.recordsReused){
                static const RenderBackend::PackedLight empty{};
                const auto data=records.packed.empty()?std::span(&empty,1):std::span(records.packed);
                if(auto uploaded=storage.lightUpload.Update(std::as_bytes(data),GL_DYNAMIC_DRAW,
                    &metric.recordUploadBytes,sizeof(empty));!uploaded){storage.residentLights.reset();return std::unexpected(uploaded.error());}
            }
            if(!metric.assignmentReused){
                if(auto uploaded=storage.tileUpload.Update(std::as_bytes(std::span(list)),GL_DYNAMIC_DRAW,
                    &metric.assignmentUploadBytes,sizeof(std::uint32_t));!uploaded){storage.residentLights.reset();return std::unexpected(uploaded.error());}
            }
            if(storage.residentLights!=lights){
                auto it=std::ranges::find_if(storage.recentLightViews,[&](const auto& v){return v && v->view==lights->view;});
                if(it==storage.recentLightViews.end())it=storage.recentLightViews.begin()+(storage.nextLightView++%storage.recentLightViews.size());
                *it=lights;storage.residentLights=lights;
            }
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER,RenderBackend::LightRecordBinding,storage.lightUpload.Name());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER,RenderBackend::LightTileBinding,storage.tileUpload.Name());
        }
        const bool hdr=desc.color.IsLinearHdr();
        auto background=desc.backgroundColor ? *desc.backgroundColor : glm::vec4(.1f,.1f,.1f,1.f);
        if(hdr) for(unsigned i=0;i<3;++i) {
            const float v=background[i];
            background[i]=v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);
        }
        auto begin=[&](RenderPass pass) {
            auto contract=DescribePass(pass,desc);
            if(pass==RenderPass::SpotShadow) {
                const auto& size=storage.spotTarget.Description();
                contract.viewport={0,0,size.Width,size.Height};contract.output=PassTarget::SpotDepth;
                contract.colorWrite=false;contract.depthLoad=PassLoad::Clear;
            }
            if(contract.input==PassTarget::DirectionalDepth && !directionalShadow) contract.input=PassTarget::None;
            if(contract.secondaryInput==PassTarget::PointDepth && !pointShadow) contract.secondaryInput=PassTarget::None;
            stats.trace.Pass(contract);
            // Signed picking attachment uses its typed clear operation below.
            if(pass==RenderPass::Picking) contract.colorLoad=PassLoad::Load;
            Apply(contract,pass==RenderPass::Opaque?&background:nullptr);
        };
        auto coverage=[&](const PreparedDraw& draw,const Shader& shader,bool selected=false)->std::expected<void,SubmissionError> {
            const auto& material=draw.resources->Material();
            const auto& pipeline=material.Pipeline();
            const bool masked=pipeline.Alpha()==AlphaMode::Masked;
            SetUniform(shader,"geMaterialOffset",materialBatch->offsets[draw.draw->resources]);
            if(!masked && !(selected && pipeline.Alpha()==AlphaMode::Transparent)) return {};
            auto slots=material.Source()->Declaration()->Textures();
            for(std::size_t i=0;i<slots.size();++i) if(slots[i].declaration.name=="albedoMap") {
                if(!material.Textures()[i].texture) break;
                if(auto bound=BindTexture(Asset::TextureView(material.Textures()[i].texture),0);!bound) return std::unexpected(SubmissionError{"coverage texture",bound.error()});
                if(auto bound=material.Textures()[i].sampler->Bind(0);!bound) return std::unexpected(SubmissionError{"coverage sampler",bound.error()});
                SetUniform(shader,"frameCoverage",0); break;
            }
            return {};
        };
        auto shadowDraws=[&](const Shader& shader,std::size_t light)->std::expected<void,SubmissionError> {
            RenderCounters::RecordPass(RenderCounters::Pass::Shadow);
            if(light<2)SetUniform(shader,"geShadowKind",static_cast<unsigned>(light+2));
            for(const auto group:shadowGroups[light]) {
                if(light<2)SetUniform(shader,"geShadowLayers",draws[group.index].shadowMasks[light]);
                if(light==2)Toggle(GL_CULL_FACE,draws[group.index].resources->Material().Pipeline().Description().cull!=CullMode::None);
                if(auto result=coverage(draws[group.index],shader);!result) return result;
                if(auto result=Draw(draws[group.index],shader,group,stats);!result) return result;
                stats.shadowDraws+=group.count;
            }
            auto& counts=stats.shadowVisibility[light];
            counts.total.submittedCasters=counts.total.visible;
            for(auto& layer:counts.layers) layer.submittedCasters=layer.visible;
            return {};
        };
        if(stats.decisions[0].executed)
        {
            PassTiming::Scope timing(RenderPass::DirectionalShadow);
            BindProgram(storage.cascade);SetUniform(storage.cascade,"geOwnedDepth",0); desc.cascadeShadow.Bind(); begin(RenderPass::DirectionalShadow);
            if(auto result=shadowDraws(storage.cascade,0);!result) return std::unexpected(result.error());
            timing.Complete();
        }
        if(stats.decisions[1].executed)
        {
            PassTiming::Scope timing(RenderPass::PointShadow);
            const auto& diagnosticSize=desc.pointShadow.Buffer().Description();
            if(PointDiagnosticEnabled() && diagnosticSize.Width==128 && diagnosticSize.Height==128 && diagnosticSize.Layers==6 && pointDiagnosticRun<2) {
                pointDiagnosticActive=++pointDiagnosticRun;
                pointDiagnosticTexture=FramebufferDetail::Backend::Depth(desc.pointShadow.Buffer());
                pointDiagnosticFramebuffer=FramebufferDetail::Backend::Name(desc.pointShadow.Buffer());
                pointDiagnosticProgram=Asset::ShaderBackendAccess::Program(storage.point);
            }
            PointGpuCaptureBegin();
            BindProgram(storage.point);SetUniform(storage.point,"geOwnedDepth",0); desc.pointShadow.Bind(); begin(RenderPass::PointShadow);
            if(auto result=shadowDraws(storage.point,1);!result) return std::unexpected(result.error());
            PointGpuCaptureEnd();
            if(pointDiagnosticActive) {
                PointDiagnosticState("after_draw");PointDiagnosticDepth("after_draw");
                Log::GetCoreLogger()->info("PH09_POINT_DIAG_BOUNDARY_COMPLETE run={}",pointDiagnosticActive);
                pointDiagnosticActive=0;
            }
            timing.Complete();
        }
        struct ShadowTextureBindings
        {
            std::array<GLint,4+SpotShadowPageBindings> textures{},samplers{};
            unsigned count{};
            GLint active{};
            // The five projected texture units are consecutive in the receiver.
            static unsigned Unit(unsigned slot) noexcept
            {
                if(slot<2)return 12+slot;
                return slot<4?17+(slot-2):14+(slot-4);
            }
            ShadowTextureBindings(const RenderDetail::ShadowPool& pool)
            {
                glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
                count=4+pool.spotBindingCount;
                for(unsigned slot=0;slot<count;++slot){
                    const unsigned unit=Unit(slot);
                    const bool cube=slot==2 || slot==3;
                    const GLenum target=cube?GL_TEXTURE_CUBE_MAP_ARRAY:GL_TEXTURE_2D_ARRAY;
                    glGetIntegeri_v(cube?GL_TEXTURE_BINDING_CUBE_MAP_ARRAY:GL_TEXTURE_BINDING_2D_ARRAY,unit,&textures[slot]);
                    glGetIntegeri_v(GL_SAMPLER_BINDING,unit,&samplers[slot]);
                    const auto* page=slot<4?pool.work[slot].depth:pool.spotBindings[slot-4];
                    State::Get().Texture(unit,target,page?FramebufferDetail::Backend::Depth(*page):0);
                    State::Get().Sampler(unit,0);
                }
            }
            ~ShadowTextureBindings()
            {
                for(unsigned slot=0;slot<count;++slot){
                    const unsigned unit=Unit(slot);
                    glActiveTexture(GL_TEXTURE0+unit);
                    glBindTexture(slot==2 || slot==3?GL_TEXTURE_CUBE_MAP_ARRAY:GL_TEXTURE_2D_ARRAY,textures[slot]);
                    glBindSampler(unit,samplers[slot]);
                }
                glActiveTexture(active);
            }
        };
        // Shadow depth is order independent. Only opaque rows can cross
        // material boundaries. Cutouts must have matching packed parameters,
        // images, samplers and raster state. Other draws keep their own path.
        auto issueShadowPackets=[&](unsigned slot,unsigned kind,const Shader& previous,const RenderDetail::ShadowWork& job,
                                  std::span<const InstanceGroup> groups)->std::expected<void,SubmissionError> {
            auto& resident=storage.sceneResident;
            if(!sceneReady || !job.depth || !job.dirtyMask || job.draws.size()<32)return {};
            auto& packets=resident.packets;packets.clear();
            const bool packetMasks=bulkMasks && &previous==&storage.directionalVertexLayers &&
                materialBatch->wordCount/4<=16*SceneResident::maxRows;
            if(packetMasks)resident.coverageRows.assign(materialBatch->wordCount/4,0);
            const auto offered=[&](const PreparedDraw& d){
                const auto alpha=d.resources->Material().Pipeline().Alpha();
                return d.sceneSlot && (alpha==AlphaMode::Opaque || (packetMasks && d.denseMask && alpha==AlphaMode::Masked));
            };
            std::array<CameraFrustum,6> frusta{};
            bool fitted=false;
            std::uint64_t admittedTriangles=0,issuedTriangles=0,represented=0,instances=0;
            std::size_t sourceIndex=0;
            for(const auto& group:groups){
                const auto index=sourceIndex;sourceIndex+=group.count;
                auto& p=draws[group.index];
                if(group.count!=1 || !offered(p))continue;
                const auto mask=job.masks[index]&job.dirtyMask;
                if(!mask)continue;
                GLuint coverageRow=0;
                if(packetMasks && p.denseMask){
                    auto& owner=resident.coverageRows[materialBatch->offsets[p.draw->resources]];
                    if(!owner)owner=GLuint(group.index+1);
                    else if(!SamePacketState(p,draws[owner-1]))return {};
                    coverageRow=owner;
                }
                const auto& sub=p.draw->submesh;
                const bool cull=p.resources->Material().Pipeline().Description().cull!=CullMode::None;
                const auto emit=[&](unsigned first,unsigned count,unsigned kept){
                    if(!kept || !count)return;
                    packets.push_back({p.sceneRange.vao,p.sceneRange.type,cull,{p.sceneSlot,first,count,kept},coverageRow});
                    const unsigned copies=std::popcount(kept);
                    issuedTriangles+=std::uint64_t(count/3)*copies;instances+=copies;
                };
                // The caster mask already bounds the cutout. Transforming
                // hundreds of part boxes on every occurrence of a repeated
                // mesh costs more than rasterizing the narrow rejected tail.
                ShadowGeometry::Geometry* region=nullptr;
                unsigned inside=0;
                if(!coverageRow && desc.shadowCullingEnabled && sub.elementCount>=3*2048){
                    if(!fitted){
                        for(unsigned face=0;face<job.projection.requiredLayers;++face){
                            FrameCamera view;view.view=glm::mat4(1.f);view.projection=job.projection.matrix[face];
                            frusta[face]=CameraFrustum::FromCamera(view);
                        }
                        fitted=true;
                    }
                    const auto parentBounds=TransformBounds(p.resources->Mesh()->Bounds(),p.draw->worldTransform);
                    for(unsigned face=0;face<job.projection.requiredLayers;++face)
                        if((mask&(1u<<face)) && frusta[face].Test(parentBounds)==BoundsVisibility::Inside)inside|=1u<<face;
                    // A directional face containing the parent contains
                    // every part. Finite lights also need their range test.
                    if(kind || inside!=mask)
                        region=ShadowGeometry::Find(*p.resources->Mesh().Get(),p.submesh,p.draw->worldTransform);
                }
                if(region){
                    unsigned start=0,count=0,previousMask=0;
                    for(const auto& part:region->parts){
                        auto kept=mask;
                        const auto range=kind?RenderDetail::TestShadowRange(part.world,{job.projection.position,job.projection.range}):BoundsVisibility::Intersecting;
                        for(unsigned face=0;face<job.projection.requiredLayers;++face)
                            if((kept&(1u<<face)) && (range==BoundsVisibility::Outside || (!(inside&(1u<<face)) && RenderDetail::TestShadowVolume(part.world,frusta[face],range)==BoundsVisibility::Outside)))kept&=~(1u<<face);
                        if(!count || kept!=previousMask){
                            emit(start,count,previousMask);start=part.first-GLuint(sub.firstElement);count=0;previousMask=kept;
                        }
                        count+=part.count;
                    }
                    emit(start,count,previousMask);
                } else emit(0,GLuint(sub.elementCount),mask);
                admittedTriangles+=std::uint64_t(sub.elementCount/3)*std::popcount(mask);++represented;
                if(packets.size()>SceneResident::maxCommands)return {};
            }
            if(!represented || packets.empty() || !resident.Admit(slot,packets.size()))return {};
            auto& program=kind==1?resident.radial:resident.projective;
            if(!program.IsLinked()) {
                auto linked=SceneShaders::Create(PacketRecipe(kind==1));
                if(!linked)return std::unexpected(SubmissionError{"shadow packet program",linked.error()});
                program=std::move(*linked);
            }
            auto& stream=resident.streams[slot];
            // Depth-only opaque geometry can share a call across materials. Identical fixed-function
            // state and an actual shared VAO / index type are still required.
            const bool unchanged=stream.rangeVersion==resident.rangeVersion && stream.lastInput==packets;
            if(unchanged)resident.reusedCommands+=packets.size();
            else {
            stream.rangeVersion=0;stream.lastInput=packets;
            std::sort(packets.begin(),packets.end(),[](const auto& a,const auto& b){
                return std::tie(a.coverage,a.vao,a.indexType,a.cull,a.seed.slot,a.seed.delta)<
                       std::tie(b.coverage,b.vao,b.indexType,b.cull,b.seed.slot,b.seed.delta);
            });
            const auto command=[&](const SceneSeed& seed){
                const auto& range=resident.rows[seed.slot].range;
                return GeometryArena::Command{seed.count,GLuint(std::popcount(seed.mask)),range[0]+seed.delta,std::bit_cast<GLint>(range[2]),(seed.slot<<6)|seed.mask};
            };
            auto& native=resident.commands;native.clear();
            for(const auto& p:packets)native.push_back(command(p.seed));
            glNamedBufferSubData(stream.command,0,GLsizeiptr(native.size()*sizeof(GeometryArena::Command)),native.data());
            stream.batches.clear();
            for(std::size_t i=0;i<packets.size();){
                const auto& a=packets[i];auto end=i+1;
                while(end<packets.size() && packets[end].vao==a.vao && packets[end].indexType==a.indexType && packets[end].cull==a.cull &&
                    packets[end].coverage==a.coverage)++end;
                stream.batches.push_back({a.vao,a.indexType,a.cull,i,end-i,a.coverage});i=end;
            }
            stream.rangeVersion=resident.rangeVersion;
            }
            BindProgram(program);glUniformMatrix4fv(Location(program,"layerMatrices[0]"),job.projection.layers,GL_FALSE,glm::value_ptr(job.projection.matrix.front()));
            if(kind==1)glUniform4f(Location(program,"originRange"),job.projection.position.x,job.projection.position.y,job.projection.position.z,job.projection.range);
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER,stream.command);
            GLuint coverageRow=0;
            for(const auto& batch:stream.batches){
                // Sort by coverage first. All zero (opaque) rows use the
                // projective program before the first material binding.
                if(batch.coverage && batch.coverage!=coverageRow){
                    BindProgram(previous);
                    coverageRow=batch.coverage;
                    if(auto r=coverage(draws[coverageRow-1],previous);!r)return r;
                }
                Toggle(GL_CULL_FACE,batch.cull);state.VertexArray(batch.vao);
                glMultiDrawElementsIndirect(GL_TRIANGLES,batch.type,reinterpret_cast<const void*>(batch.first*sizeof(GeometryArena::Command)),GLsizei(batch.count),0);
                PassTiming::Submitted(0,1);++stats.submittedDrawCalls;++resident.shadowCalls;
            }
            if(glGetError()!=GL_NO_ERROR){stream.rangeVersion=0;stream.lastInput.clear();return Error("shadow packet submission",Code::Driver);}
            sourceIndex=0;
            for(const auto& group:groups) {
                const auto i=sourceIndex;sourceIndex+=group.count;auto& p=draws[group.index];
                if(group.count==1 && offered(p) && (job.masks[i]&job.dirtyMask))p.packetOwners|=1u<<slot;
            }
            PassTiming::Submitted(instances,0);
            stats.shadowDraws+=static_cast<decltype(stats.shadowDraws)>(represented);
            stats.submittedTriangles+=issuedTriangles;stats.submittedInstances+=static_cast<decltype(stats.submittedInstances)>(instances);
            resident.shadowInput+=admittedTriangles;resident.shadowIssued+=issuedTriangles;resident.shadowCommands+=packets.size();
            BindProgram(previous);return {};
        };

        std::optional<ShadowTextureBindings> ownedBindings;
        struct RestoreShadowScissor {
            bool used;
            ~RestoreShadowScissor(){if(used)Toggle(GL_SCISSOR_TEST,false);}
        };
        const auto clearOwner=[&](const RenderDetail::ShadowWork& job) {
            const auto fbo=FramebufferDetail::Backend::Name(*job.depth);
            const auto texture=FramebufferDetail::Backend::Depth(*job.depth);
            const auto& rect=job.rectangle;
            if(storage.sceneResident.log){
                auto& counter=storage.sceneResident;
                const auto layers=std::popcount(job.dirtyMask);
                const std::uint64_t area=std::uint64_t(job.projection.resolution)*job.projection.resolution;
                if(!job.projection.wrapped)counter.fullLayerPixels+=area*layers;
                counter.updatedLayerPixels+=(rect[2]?std::uint64_t(rect[2])*rect[3]:area)*layers;
                counter.partialOwners+=rect[2]!=0;
            }
            if(rect[2]){
                state.Scissor(rect[0],rect[1],rect[2],rect[3]);
                Toggle(GL_SCISSOR_TEST,true);
            }
            constexpr GLfloat clear=1.f;
            if(job.projection.kind==Component::RenderLightKind::Spot){
                // The caller has attached this owner's single leased page layer.
                glClearNamedFramebufferfv(fbo,GL_DEPTH,0,&clear);
            }else if(job.dirtyMask==((1u<<job.projection.layers)-1u)){
                glNamedFramebufferTexture(fbo,GL_DEPTH_ATTACHMENT,texture,0);
                glClearNamedFramebufferfv(fbo,GL_DEPTH,0,&clear);
            }else{
                for(unsigned layer=0;layer<job.projection.layers;++layer)if(job.dirtyMask&(1u<<layer)){
                    glNamedFramebufferTextureLayer(fbo,GL_DEPTH_ATTACHMENT,texture,0,layer);
                    glClearNamedFramebufferfv(fbo,GL_DEPTH,0,&clear);
                }
                glNamedFramebufferTexture(fbo,GL_DEPTH_ATTACHMENT,texture,0);
            }
        };
        if(projectShadows){
            for(unsigned kind=0;kind<2;++kind){
                const auto pass=kind?RenderPass::PointShadow:RenderPass::DirectionalShadow;
                const auto& shader=kind?storage.point:storage.cascade;
                std::optional<PassTiming::Scope> timing;
                for(unsigned slot=kind*2;slot<kind*2+2;++slot){
                    auto& job=pool.work[slot];if(!job.depth || !job.dirtyMask)continue;
                    if(!timing)timing.emplace(pass);
                    RestoreShadowScissor restore{job.rectangle[2]!=0};
                    transaction.ownsDepthWrites=true;
                    if(job.configureWrap){
                        const auto texture=FramebufferDetail::Backend::Depth(*job.depth);
                        const auto wrap=job.projection.wrapped?GL_REPEAT:GL_CLAMP_TO_BORDER;
                        glTextureParameteri(texture,GL_TEXTURE_WRAP_S,wrap);
                        glTextureParameteri(texture,GL_TEXTURE_WRAP_T,wrap);
                    }
                    // A multi-instance batch may carry different masks. Keep its established path.
                    if (job.projection.wrapped || (storage.supportsVertexLayers && !ownedGroups[slot].empty() &&
                        std::ranges::all_of(ownedGroups[slot], [](const auto& batch){return batch.count==1;}))) {
                        auto& layered = kind ? storage.pointVertexLayers : storage.directionalVertexLayers;
                        if (!layered.IsLinked()) {
                            auto program = CoverageProgram(pass,false,false,true);
                            if (!program) return std::unexpected(program.error());
                            layered=std::move(*program);
                        }
                        auto contract=DescribePass(pass,desc);
                        contract.viewport={0,0,job.projection.resolution,job.projection.resolution};
                        contract.depthLoad=PassLoad::Load;
                        job.depth->Bind();stats.trace.Pass(contract);Apply(contract);
                        const auto submitLayers=[&](const RenderDetail::ShadowWork& job,
                            std::span<const InstanceGroup> groups)->std::expected<void,SubmissionError>{
                            clearOwner(job);
                            BindProgram(layered);
                            SetUniform(layered,"geOwnedDepth",1);SetUniform(layered,"geInstanced",0);
                            glUniformMatrix4fv(Location(layered,"geDepthMatrices[0]"),job.projection.layers,GL_FALSE,
                                glm::value_ptr(job.projection.matrix.front()));
                            if(kind)glUniform4f(Location(layered,"geDepthOriginRange"),job.projection.position.x,
                                job.projection.position.y,job.projection.position.z,job.projection.range);
                            RenderCounters::RecordPass(RenderCounters::Pass::Shadow);
                            if(auto batched=issueShadowPackets(slot,kind,layered,job,groups);!batched)return std::unexpected(batched.error());
                            for(std::size_t i=0;i<job.draws.size();++i){
                                if(draws[job.draws[i]].packetOwners&(1u<<slot))continue;
                                const unsigned mask=job.masks[i]&job.dirtyMask;
                                if(!mask)continue;
                                const auto& prepared=draws[job.draws[i]];
                                if(auto applied=coverage(prepared,layered);!applied)return std::unexpected(applied.error());
                                SetUniform(layered,"geShadowLayers",mask);
                                SetUniform(layered,"u_model",prepared.draw->worldTransform);
                                Toggle(GL_CULL_FACE,prepared.resources->Material().Pipeline().Description().cull!=CullMode::None);
                                const auto copies=std::popcount(mask);
                                auto issued=prepared.resources->Mesh()->DrawSubmeshInstanced(prepared.submesh,copies,MeshPrimitive::Triangles);
                                if(!issued)return std::unexpected(SubmissionError{"layered vertex submission",issued.error()});
                                ++stats.shadowDraws;++stats.submittedDrawCalls;stats.submittedInstances+=copies;
                                stats.submittedTriangles+=std::uint64_t(prepared.draw->submesh.elementCount/3)*copies;
                                if(copies>1)++stats.instancedDrawCalls;
                                PassTiming::Submitted(copies,1);
                            }
                            return {};
                        };
                        if(!job.projection.wrapped){
                            if(auto r=submitLayers(job,ownedGroups[slot]);!r)return std::unexpected(r.error());
                        }else{
                            restore.used=true;
                            auto& patch=storage.patch;
                            auto& groups=storage.patchGroups;
                            if(storage.sceneResident.log)storage.sceneResident.fullLayerPixels+=
                                std::uint64_t(job.projection.resolution)*job.projection.resolution*std::popcount(job.dirtyMask);
                            patch.depth=job.depth;
                            patch.projection=job.projection;
                            for(const auto& region:job.regions){
                                patch.projection.matrix[region.layer]=region.matrix;
                                patch.dirtyMask=1u<<region.layer;
                                patch.rectangle=region.rectangle;
                                groups.clear();
                                patch.draws.assign(job.regionDraws.begin()+region.first,job.regionDraws.begin()+region.first+region.count);
                                patch.masks.assign(region.count,patch.dirtyMask);
                                for(auto index:patch.draws){
                                    groups.push_back({index});
                                    draws[index].packetOwners&=~(1u<<slot);
                                }
                                if(auto r=submitLayers(patch,groups);!r)return std::unexpected(r.error());
                            }
                            patch.depth=nullptr;
                        }
                        continue;
                    }

                    BindProgram(shader);SetUniform(shader,"geOwnedDepth",1);
                    glUniformMatrix4fv(Location(shader,"geDepthMatrices[0]"),job.projection.layers,GL_FALSE,
                        glm::value_ptr(job.projection.matrix.front()));
                    if(kind)glUniform4f(Location(shader,"geDepthOriginRange"),job.projection.position.x,
                        job.projection.position.y,job.projection.position.z,job.projection.range);
                    auto contract=DescribePass(pass,desc);
                    contract.viewport={0,0,job.projection.resolution,job.projection.resolution};
                    job.depth->Bind();contract.depthLoad=PassLoad::Load;stats.trace.Pass(contract);Apply(contract);
                    clearOwner(job);
                    SetUniform(shader,"geShadowKind",kind+2);
                    for(std::size_t i=0;i<job.draws.size();++i)draws[job.draws[i]].shadowMasks[kind]=job.masks[i];
                    RenderCounters::RecordPass(RenderCounters::Pass::Shadow);
                    if(auto batched=issueShadowPackets(slot,kind,shader,job,ownedGroups[slot]);!batched)return std::unexpected(batched.error());
                    for(auto group:ownedGroups[slot]){
                        if(draws[group.index].packetOwners&(1u<<slot))continue;
                        const auto& prepared=draws[group.index];
                        SetUniform(shader,"geShadowLayers",prepared.shadowMasks[kind]);
                        if(auto r=coverage(prepared,shader);!r)return std::unexpected(r.error());
                        Toggle(GL_CULL_FACE,prepared.resources->Material().Pipeline().Description().cull!=CullMode::None);
                        if(auto r=Draw(prepared,shader,group,stats);!r)return std::unexpected(r.error());
                        stats.shadowDraws+=group.count;
                    }
                }
                if(timing)timing->Complete();
            }
            std::optional<PassTiming::Scope> spotTiming;
            for(unsigned slot=pool.FirstSpot;slot<pool.workCount;++slot){
                const auto& job=pool.work[slot];if(!job.dirtyMask)continue;
                if(!spotTiming)spotTiming.emplace(RenderPass::SpotShadow);
                RestoreShadowScissor restore{job.rectangle[2]!=0};
                transaction.ownsDepthWrites=true;
                BindProgram(storage.spot);SetUniform(storage.spot,"geOwnedDepth",1);
                glUniformMatrix4fv(Location(storage.spot,"geSpotDepthMatrix"),1,GL_FALSE,glm::value_ptr(job.projection.matrix[0]));
                glNamedFramebufferTextureLayer(FramebufferDetail::Backend::Name(*job.depth),GL_DEPTH_ATTACHMENT,
                    FramebufferDetail::Backend::Depth(*job.depth),0,job.imageLayer);
                job.depth->Bind();
                auto contract=DescribePass(RenderPass::SpotShadow,desc);
                contract.viewport={0,0,job.projection.resolution,job.projection.resolution};
                contract.depthLoad=PassLoad::Load;
                stats.trace.Pass(contract);Apply(contract);
                clearOwner(job);
                RenderCounters::RecordPass(RenderCounters::Pass::Shadow);
                if(auto batched=issueShadowPackets(slot,2,storage.spot,job,ownedGroups[slot]);!batched)return std::unexpected(batched.error());
                for(const auto& group:ownedGroups[slot]){
                    if(draws[group.index].packetOwners&(1u<<slot))continue;
                    const auto& prepared=draws[group.index];
                    if(auto applied=coverage(prepared,storage.spot);!applied)return std::unexpected(applied.error());
                    Toggle(GL_CULL_FACE,prepared.resources->Material().Pipeline().Description().cull!=CullMode::None);
                    if(auto drawn=Draw(prepared,storage.spot,group,stats);!drawn)return std::unexpected(drawn.error());
                    stats.shadowDraws+=group.count;
                }
            }
            if(spotTiming)spotTiming->Complete();
            ownedBindings.emplace(pool);
        }
        if(stats.decisions[3].executed)
        {
            PassTiming::Scope timing(RenderPass::SpotShadow);
            BindProgram(storage.spot);SetUniform(storage.spot,"geOwnedDepth",0);storage.spotTarget.Bind();begin(RenderPass::SpotShadow);
            if(auto result=shadowDraws(storage.spot,2);!result)return std::unexpected(result.error());
            timing.Complete();
        }
        if(stats.decisions[2].executed)
        {
            ++history.pickGeneration;
            PassTiming::Scope timing(RenderPass::Picking);
            BindProgram(storage.pick); desc.picking.Bind(); begin(RenderPass::Picking);
            RenderCounters::RecordPass(RenderCounters::Pass::Picking);
            if(auto result=desc.picking.ClearAttachment(0,-1);!result) return std::unexpected(SubmissionError{"clear picking",result.error()});
            for(const auto group:pickingGroups) {
                const auto index=group.index;
                if(auto result=coverage(draws[index],storage.pick);!result) return std::unexpected(result.error());
                // Match the authored color geometry's culling policy.
                Toggle(GL_CULL_FACE,draws[index].resources->Material().Pipeline().Description().cull!=CullMode::None);
                if(auto result=Draw(draws[index],storage.pick,group,stats);!result) return std::unexpected(result.error());
                stats.pickDraws+=group.count;
            }
            timing.Complete();
        }
        if(desc.rectangleSelection && desc.rectangleSelection->serial && desc.rectangleSelection->serial!=storage.rectangleSerial) {
            PassTiming::Scope rectangleTiming(RenderPass::RectangleSelection);
            const auto& request=*desc.rectangleSelection;const auto r=request.pixels;
            if(!desc.pickingEnabled || !r.width || !r.height ||
               std::uint64_t(r.x)+r.width>target.Width || std::uint64_t(r.y)+r.height>target.Height)
                return Error("invalid rectangle selection bounds",Code::InvalidTarget);
            // Rasterize the SAME immutable geometry/alpha coverage as picking. With
            // depth enabled only visible fragments pass; through mode disables only
            // depth testing. Queries are consumed after availability on later frames.
            const auto needed=pickVisible.size();
            try {
                storage.rectangleEntities.resize(needed);
                if(storage.rectangleQueries.size()<needed) {
                    const auto old=storage.rectangleQueries.size();storage.rectangleQueries.resize(needed);
                    glGenQueries(GLsizei(needed-old),storage.rectangleQueries.data()+old);stats.rectangleQueryAllocations=needed-old;
                }
            } catch(const std::bad_alloc&){return Error("rectangle query allocation",Code::Allocation);}
            BindProgram(storage.pick);desc.picking.Bind();
            auto contract=DescribePass(RenderPass::Picking,desc);contract.colorLoad=PassLoad::Load;contract.depthLoad=PassLoad::Load;
            contract.colorWrite=false;contract.depthWrite=false;contract.depthTest=!request.through;Apply(contract);
            auto& state=State::Get();state.DepthFunc(GL_LEQUAL);Toggle(GL_SCISSOR_TEST,true);state.Scissor(r.x,r.y,r.width,r.height);
            std::size_t q{};
            for(auto index:pickVisible) {
                const auto& d=draws[index];storage.rectangleEntities[q]=d.draw->entity;
                if(auto result=coverage(d,storage.pick);!result)return std::unexpected(result.error());
                Toggle(GL_CULL_FACE,d.resources->Material().Pipeline().Description().cull!=CullMode::None);
                glBeginQuery(GL_ANY_SAMPLES_PASSED,storage.rectangleQueries[q++]);
                auto result=Draw(d,storage.pick,InstanceGroup{index,1,0},stats);
                glEndQuery(GL_ANY_SAMPLES_PASSED);
                if(!result)return std::unexpected(result.error());
                ++stats.rectangleSelectionDraws;
            }
            storage.rectangleSerial=request.serial;rectangleTiming.Complete();
            Toggle(GL_SCISSOR_TEST,false);state.DepthFunc(GL_LESS);
            state.DepthMask(GL_TRUE);state.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        }
        // These units are independent of material and shadow slots. Restore the caller's
        // exact bindings on every return, including a refused or nested thumbnail submission.
        struct EnvironmentBindings {
            GLint active{};
            unsigned count;
            std::array<GLint,5> textures{},samplers{};
            explicit EnvironmentBindings(bool local):count(local?5u:3u){
                glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
                for(unsigned i=0;i<count;++i){
                    const auto unit=19+i;
                    glGetIntegeri_v(i==2?GL_TEXTURE_BINDING_2D:GL_TEXTURE_BINDING_CUBE_MAP,unit,&textures[i]);
                    glGetIntegeri_v(GL_SAMPLER_BINDING,unit,&samplers[i]);
                    glBindSampler(unit,0);
                }
            }
            ~EnvironmentBindings(){
                for(unsigned i=0;i<count;++i){
                    glActiveTexture(GL_TEXTURE0+19+i);
                    glBindTexture(i==2?GL_TEXTURE_2D:GL_TEXTURE_CUBE_MAP,textures[i]);
                    glBindSampler(19+i,samplers[i]);
                }
                glActiveTexture(active);
            }
        };
        std::optional<EnvironmentBindings> environmentBindings;
        struct ArrayTextureBinding {
            GLint texture{},sampler{},active{};
            GLuint unit;
            GLenum target;
            ArrayTextureBinding(GLuint unit, GLuint value,GLenum type=GL_TEXTURE_2D_ARRAY):unit(unit),target(type){
                glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
                glActiveTexture(GL_TEXTURE0+unit);
                glGetIntegerv(target==GL_TEXTURE_CUBE_MAP_ARRAY ? GL_TEXTURE_BINDING_CUBE_MAP_ARRAY :
                              GL_TEXTURE_BINDING_2D_ARRAY,&texture);
                glGetIntegeri_v(GL_SAMPLER_BINDING,unit,&sampler);
                glBindTexture(target,value);glBindSampler(unit,0);
                glActiveTexture(active);
            }
            ~ArrayTextureBinding(){
                glActiveTexture(GL_TEXTURE0+unit);glBindTexture(target,texture);
                glBindSampler(unit,sampler);glActiveTexture(active);
            }
        };
        std::optional<ArrayTextureBinding> reflectionDepth,lightmapAtlas,reflectionPlanes,reflectionPanorama;
        if(desc.reflectionVisibility && desc.environmentLighting){
            if(desc.fieldReceivers.empty())return Error("reflection visibility receiver unavailable",Code::Context);
            reflectionDepth.emplace(24,desc.reflectionVisibility->texture);
            // Static radiance needs both the visibility geometry key and the
            // lightmap's material and lighting input checks to be current.
            const auto& visibility=*desc.reflectionVisibility;
            if(visibility.planes && desc.reflectionGeometryCurrent && desc.directionalLightmap){
                reflectionPlanes.emplace(26,visibility.planes);
                reflectionPanorama.emplace(27,visibility.panorama);
            }
        }
        struct FieldBinding {
            unsigned slot;
            RenderBackend::UploadBindings::Binding previous;
            FieldBinding(unsigned slot,GLuint buffer)
                :slot(slot),previous(RenderBackend::UploadBindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,
                          GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,slot)){
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER,slot,buffer);
            }
            ~FieldBinding(){RenderBackend::UploadBindings::Restore(GL_SHADER_STORAGE_BUFFER,slot,previous);}
        };
        std::optional<FieldBinding> fieldBinding,lightmapUV,localReturn;
        if(diffuseReady)localReturn.emplace(IrradianceField::StorageBinding,storage.localBounce.probes);
        std::optional<FieldBinding> geometry,coefficients,detail,sunBounds;
        if(boundSun){
            sunBounds.emplace(RenderBackend::SunBoundsBinding,bounds.buffer);
            const auto& job=pool.work[0];
            const unsigned needed=(1u<<job.projection.requiredLayers)-1u;
            if(const unsigned update=needed&~bounds.valid){
                ArrayTextureBinding bind(12,FramebufferDetail::Backend::Depth(*job.depth));
                BindProgram(bounds.reduce);
                SetUniform(bounds.reduce,"dirtyLayers",update);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
                glDispatchCompute(bounds.width,bounds.width,job.projection.requiredLayers);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
                if(glGetError()!=GL_NO_ERROR)return Error("sun depth bounds dispatch",Code::Driver);
                bounds.valid|=update;
            }
        }
        if(const auto& surface=desc.highFidelity){
            if(!desc.directionalLightmap || surface->base!=desc.directionalLightmap ||
               !surface->grid || !surface->grid->geometry.buffer || !surface->grid->coefficients.buffer ||
               (!surface->panelsOnly && surface->layout!=LightmapLayout::SurfaceSpatial && !surface->detail.buffer))
                return Error("High Fidelity buffers do not match the active lightmap",Code::Context);
            // Supply a real read-only binding even if the branch is disabled.
            if(!boundSun)sunBounds.emplace(RenderBackend::SunBoundsBinding,surface->grid->geometry.buffer);
            geometry.emplace(HighFidelityLighting::Geometry,surface->grid->geometry.buffer);
            coefficients.emplace(HighFidelityLighting::Coefficients,surface->grid->coefficients.buffer);
            if(surface->detail.buffer)detail.emplace(HighFidelityLighting::Detail,surface->detail.buffer);
        }
        if(!desc.highFidelity && spatial && !boundSun)
            sunBounds.emplace(RenderBackend::SunBoundsBinding,desc.directionalLightmap->buffer);
        if(desc.irradianceField){
            if(desc.fieldReceivers.empty())return Error("irradiance field receiver unavailable",Code::Context);
            fieldBinding.emplace(IrradianceField::StorageBinding,desc.irradianceField->buffer);
        }
        if(desc.directionalLightmap){
            if(desc.lightmapReceivers.empty())return Error("directional lightmap receiver unavailable",Code::Context);
            if(desc.directionalLightmap->hasCells && desc.cellLightmapReceivers.empty())
                return Error("cell lightmap receiver unavailable",Code::Context);
            if(!desc.directionalLightmap->mixedSurface)
                lightmapAtlas.emplace(DirectionalLightmap::TextureUnit,desc.directionalLightmap->texture);
            lightmapUV.emplace(DirectionalLightmap::StorageBinding,desc.directionalLightmap->buffer);
        }
        const LocalProbeLighting* probe=nullptr;
        if(desc.environmentLighting){
            if(desc.localProbe && desc.localProbe->environment && !desc.localProbe->receivers.empty())probe=&*desc.localProbe;
            environmentBindings.emplace(probe!=nullptr);
            if(!desc.environmentLighting->BindLighting(19,20,21))
                return Error("bind published indirect lighting generation",Code::Context);
            if(probe && !probe->environment->BindProbe(22,23))probe=nullptr;
        }
        MovingBoxes moving;
        if(projectShadows && reflectionDepth && desc.reflectionGeometryCurrent)
            moving.Collect(desc.movingShadowBoxes,casters,draws.get());
        // The captured field is a single specular provider, including sky.
        // It cannot replace a diffuse probe or an active projected view.
        std::optional<ArrayTextureBinding> sceneReturn,apertures;
        if(reflectionDepth && desc.reflectionGeometryCurrent && !reflectionPlanes && !fieldBinding &&
           probe && probe->specular && !probe->diffuse && !probe->secondaryDiffuse && !probe->roomDiffuse &&
           !forwardPlan.count && !desc.showUnsupportedIrradiance &&
           desc.directionalLightmap && desc.directionalLightmap->directSides && desc.highFidelity &&
           desc.highFidelity->layout==LightmapLayout::SurfaceOpponent){
            const auto& depth=*desc.reflectionVisibility;
            if(depth.returns && depth.baseDigest==desc.highFidelity->baseDigest &&
               depth.surfaceDigest==desc.highFidelity->companion.digest){
                sceneReturn.emplace(26,depth.returns,GL_TEXTURE_CUBE_MAP_ARRAY);
                apertures.emplace(27,depth.apertures);
            }
        }
        using ShaderAccess = Asset::ShaderBackendAccess;
        const auto contactFilter = static_cast<float>(Component::LightShadowFilter::ContactHardening);
        const auto finiteSun = [&](unsigned slot) {
            const auto& filter = packedFrame.ownerFilters[slot];
            return filter[0] == contactFilter && filter[1] > 0.f;
        };
        const bool profileView = projectShadows && packedFrame.splits[0][3] == 0.f &&
            !finiteSun(0) && !finiteSun(1) &&
            packedFrame.ownerFilters[2][0] != contactFilter && packedFrame.ownerFilters[3][0] != contactFilter;
        // The paired surface or spatial GELM program specializes a single, unlayered
        // directional light. Spatial receivers retain the full finite disk.
        // Unmapped, cell and mask receivers have their own profile contract.
        const bool oneSun=projectShadows && lights && lights->records->directional==1 &&
            lights->records->packed.size()==1 && packedFrame.splits[0][2]==0.f && packedFrame.splits[0][3]==0.f &&
            (packedFrame.shadowOwners[0]==0u || packedFrame.shadowOwners[0]==~0u) &&
            packedFrame.shadowOwners[1]==~0u && packedFrame.shadowOwners[2]==~0u && packedFrame.shadowOwners[3]==~0u;
        // One unrestricted directional owner can use the sparse finite-sun
        // profiles. Other light sets retain the original compatibility checks.
        const bool sparseSun=oneSun && finiteSun(0) && desc.highFidelity &&
            desc.highFidelity->layout==LightmapLayout::SurfaceSparse;
        // directSides is established by the GELM reader only after proving
        // one direct texel per present side and no affine charts. This program
        // also requires the current depth-only reflection owner.
        const bool indexedSurface=projectShadows && finiteSun(0) && spatial && desc.directionalLightmap->directSides &&
            desc.highFidelity && desc.highFidelity->layout==LightmapLayout::SurfaceOpponent &&
            reflectionDepth && desc.reflectionGeometryCurrent && !reflectionPlanes && !fieldBinding &&
            !forwardPlan.count && !desc.showUnsupportedIrradiance;
        const bool indexedSun=indexedSurface && oneSun && !probe;
        // The correlated profile keeps the finite disk and the actual per-view
        // point list. Admit only specular capture + direct sides. A local
        // shadow owner, spot, unsupported falloff or extra diffuse provider
        // immediately selects the complete receiver instead.
        const bool indexedPoints=indexedSurface && probe && probe->specular && !probe->diffuse &&
            !probe->secondaryDiffuse && !probe->roomDiffuse && !desc.reflectionVisibility->pointOrigins.empty() &&
            lights && desc.smoothPunctualFalloff && lights->records->directional==1 &&
            lights->records->packed.size()==1u+lights->records->point &&
            lights->records->packed.front().meta[1]==UINT32_MAX &&
            packedFrame.splits[0][3]==0.f && packedFrame.shadowOwners[0]==0u &&
            packedFrame.shadowOwners[1]==~0u && packedFrame.shadowOwners[2]==~0u && packedFrame.shadowOwners[3]==~0u &&
            std::ranges::all_of(std::span(lights->records->packed).subspan(1),[](const auto& light){
                constexpr unsigned point=1u,shadow=256u,window=unsigned(Component::DistanceFalloff::Quadratic)<<16u;
                return (light.meta[0]&(255u|shadow|(255u<<16u)))==(point|window);
            });
        const auto supplemental=[](const PreparedDraw& d){
            return d.lightmapFirst>=int(HighFidelityLighting::MaskAddress);
        };
        const auto profileFor=[&](const PreparedDraw& d,const Shader& complete) -> const Shader* {
            if(d.pixelOwner && !probe && desc.fieldReceivers.empty()){
                const auto& replay=storage.sampleOwners.forward[d.extendedMask];
                return replay.IsLinked()?&replay:nullptr;
            }
            // UV-only replay already uses a complete lighting program. Never
            // select a point-source substitute if the disk variant is absent.
            const bool disk=(sparseSun || ((indexedSun || indexedPoints) && d.responseUV && d.lightmapFirst>=0)) &&
                d.lightmapFirst!=-1 && !d.lightmapCells && !supplemental(d);
            const auto* profile=ShaderAccess::ProfileReceiver(complete,disk);
            if(disk && !sparseSun && profile &&
               (Location(*profile,"geIndexedPointPages[0]")>=0)!=indexedPoints)return nullptr;
            return profile;
        };
        const auto useProfile=[&](const PreparedDraw& d){
            if(supplemental(d))return false;
            // Mixed has its own opaque profile. Only the admitted hybrid
            // can use it, with the same pooled directional shadow kernels
            // and a verified list of ordinary, unshadowed point lights.
            if(mixed && d.lightmapFirst>=0)
                return profileView && lights && desc.smoothPunctualFalloff && storage.mixedRadiance &&
                    storage.mixedRadiance->simplePoints &&
                    d.resources->Material().Pipeline().Alpha()==AlphaMode::Opaque;
            if((spatial || desc.highFidelity) && d.lightmapFirst>=0 && !d.lightmapCells)
                return (indexedPoints && d.responseUV) || (oneSun && (profileView || spatial || sparseSun));
            return profileView;
        };
        // Resolve authored UUIDs against the *final* view list. Mirrored
        // views can expand that list and move every finite light ordinal.
        std::array<unsigned,65> proxyOrdinals{};
        if(mixed && lights){
            const auto& versions=lights->records->versions;
            for(const auto& id:desc.highFidelity->proxies){
                auto it=std::ranges::find(versions,id,&RenderBackend::LightVersion::entity);
                proxyOrdinals[++proxyOrdinals[0]]=it==versions.end()?~0u:unsigned(it-versions.begin());
            }
        }
        const PreparedMaterialBinding* previousSurface = nullptr;
        bool previousPaired=false;
        const Shader* previousReceiver = nullptr;
        // Mapped and unmapped draws can alternate many times in material
        // order. View uniforms belong to the linked program and survive
        // glUseProgram. Keep this cache local to this submission only.
        std::array<const Shader*,8> initializedReceivers{};
        const auto firstReceiverUse=[&](const Shader& shader) {
            if(previousReceiver==&shader)return false;
            for(auto& entry:initializedReceivers){
                if(entry==&shader)return false;
                if(!entry){entry=&shader;break;}
            }
            return true; // Uncached programs still get all their uniforms.
        };
        const Storage::IndirectBatch* activeBatch=nullptr;
        // Draws and batch admission must use the same program generation and its submission history.
        const auto completeReceiver=[&](const PreparedDraw& draw) -> const Shader& {
            const auto& program=draw.resources->Material().Program();
            if((probe || !desc.fieldReceivers.empty() || draw.lightmapFirst!=-1) && draw.role->kind==SceneMaterialKind::Lit){
                const auto receivers=draw.lightmapCells ? desc.cellLightmapReceivers :
                    draw.lightmapFirst!=-1 ? desc.lightmapReceivers :
                    !desc.fieldReceivers.empty()?desc.fieldReceivers:probe->receivers;
                const auto found=std::ranges::find(receivers,program.Identity(),&LocalProbeReceiver::materialProgram);
                if(found!=receivers.end())return found->shader;
            }
            return *program;
        };
        // Replay only the closed set of depth-writing mesh receivers.
        // Mixed materials, forward lights, other AA formats and other
        // lighting layouts retain their original submission contracts.
        const bool reflectedField=desc.highFidelity &&
            desc.highFidelity->layout==LightmapLayout::EmissiveSurfaceReflections;
        int materialTile=0;
        const auto replayGroup=[&](const InstanceGroup& group){
            const auto& d=draws[group.index];
            if(d.lightmapFirst<0 || supplemental(d) || d.lightmapCells || group.count!=1 ||
               d.role->kind!=SceneMaterialKind::Lit || !d.role->typedMaterial)return false;
            const auto& pipeline=d.resources->Material().Pipeline();
            return pipeline.Depth().write && pipeline.Depth().compare==DepthCompare::Less &&
                !pipeline.Blend().enabled && Location(completeReceiver(d),"meTile")>=0;
        };
        const bool compactRequested=reflectedField && sceneReady && Storage::CompactVisibility::Requested(desc.preferCompact) &&
            (target.Samples==1 || target.Samples==2 || target.Samples==4);
        const bool replayInputs=reflectedField && hdr && (target.Samples==4 || compactRequested) && projectShadows &&
            !directional && !point && !spot && (!lights || lights->records->packed.empty());
        const bool canReplay=replayInputs && !opaqueGroups.empty() && std::ranges::all_of(opaqueGroups,replayGroup) &&
            std::ranges::all_of(maskedGroups,replayGroup);
        // An empty frustum changes visibility, not incident lighting. Keep
        // only an already admitted, matching generation with full headroom.
        // Skip both surface passes' compact work until the next fresh clear.
        const bool idleCompact=replayInputs && compactRequested && storage.compact &&
            opaqueGroups.empty() && maskedGroups.empty() && Storage::EmissiveReplay::Fits(0);
        // Only borrow the residency fence. Mixed lighting never enters
        // closed-field visibility replay or the packed incident cache.
        using Gloss=Storage::MixedGloss;
        using Radiance=Storage::MixedRadiance;
        const auto* option=mixed?SDL_getenv("GENGINE_MIXED_GLOSS"):nullptr;
        const bool hybrid=option && std::string_view(option)=="hybrid" && desc.environmentLighting;
        const bool canQueue=mixed && hdr && projectShadows && target.Samples==4 &&
            target.Width<=32768 && target.Height<=32768 && (hybrid || storage.materialLimit>=Gloss::bytes) &&
            Gloss::Requested();
        auto& work=storage.mixedGloss;
        auto& atlas=storage.mixedRadiance;
        auto& prelink=storage.mixedPrelink;
        const auto projectionRoom=4ull*12*target.Width*target.Height+(64ull<<20);
        bool queued=false;
        auto& admission=storage.replayAdmission;
        if(admission.width && ((!canReplay && !idleCompact && !canQueue) || admission.width!=target.Width ||
           admission.height!=target.Height || admission.field.lock()!=desc.highFidelity ||
           admission.samples!=target.Samples || admission.tryCompact!=compactRequested ||
           (atlas && (!hybrid || !atlas->Matches(desc))) || (work && hybrid) ||
           (storage.compact && (!stats.lighting.materialsReused ||
            !storage.compact->Matches({draws.get(),count},storage.sceneResident))))){
            storage.emission.reset();
            storage.compact.reset();
            work.reset();
            atlas.reset();
            admission.Clear();
        }
        if(!hybrid || !canQueue || !admission.width)prelink.reset();
        using Coverage=Storage::Coverage;
        Coverage coverageMode=Coverage::Direct;
        bool depthOnly=false,shadeVisible=false,recordedMasks=false;
        const Shader* compactCoverage=nullptr;
        auto& mirrors=storage.forwardReflections;
        bool primaryIndex=false;
        const Planar::View* plane=nullptr;
        bool reflecting=false,reflectedTiles=false;
        // A program keeps its uniforms while the eye issues successive
        // draws. The material, primitive and clip state are still per draw.
        struct CaptureMode {
            GLuint program{};
            GLint location=-1;
            void Reset(){
                if(location>=0)glProgramUniform1f(program,location,0.f);
                location=-1;program=0;
            }
            ~CaptureMode(){Reset();}
        } captureMode;
        const auto colorDraw=[&](InstanceGroup group,RenderPass pass)->std::expected<void,SubmissionError> {
            const auto& prepared=draws[group.index]; const auto kind=prepared.role->kind;
            const bool sky=kind==SceneMaterialKind::Sky, helper=kind==SceneMaterialKind::Helper || kind==SceneMaterialKind::PointLight;
            if(sky && desc.hideSkybox)return {};
            if((pass==RenderPass::Skybox)!=sky || (pass==RenderPass::Debug)!=helper) return {};
            if(kind==SceneMaterialKind::PointLight && (!point || point->entity!=prepared.draw->entity)) return {};
            const auto& material=prepared.resources->Material();
            const auto& complete=completeReceiver(prepared);
            if(desc.highFidelity && prepared.lightmapFirst!=-1 && &complete==&*material.Program())
                return Error("High Fidelity material receiver unavailable",Code::Context);
            const bool pixelMask=pass==RenderPass::Masked && prepared.lightmapFirst==-1;
            // An unmapped mask's second program requires a populated owner
            // texture. Never warm or substitute it on a direct draw.
            const bool projected=plane && forwardPlan.projected;
            const auto* profile = (!plane || projected) && projectShadows && (pass==RenderPass::Opaque || pass==RenderPass::Masked) &&
                (!pixelMask || coverageMode!=Coverage::Direct) ? profileFor(prepared,complete) : nullptr;
            const bool cutout=prepared.lightmapFirst<=-2 || pixelMask;
            const bool specialized=cutout ? coverageMode==Coverage::Shade : useProfile(prepared);
            const Shader* selected=profile && specialized ? profile : &complete;
            const Shader* prepare = nullptr;
            if (cutout && specialized && profile && desc.highFidelity && !desc.highFidelity->sides.empty() &&
                !ShaderAccess::Submitted(complete)) {
                // A change in visible side count can return both mapped and
                // ordinary cutouts to direct shading. Realize the fallback
                // on its first real layout, before the camera crosses that
                // boundary. A replay program cannot be warmed in reverse.
                prepare = &complete;
            } else if (!cutout && !supplemental(prepared) && profile && (!ShaderAccess::Submitted(*profile) || !ShaderAccess::Submitted(complete))) {
                // Where the kernels agree, realize both with the first two real
                // material groups. The search runs only on a fresh generation.
                if (specialized && !ShaderAccess::Submitted(complete)) {
                    selected = &complete;
                    if (!ShaderAccess::Submitted(*profile) &&
                        std::ranges::none_of(pass==RenderPass::Masked?maskedGroups:opaqueGroups, [&](const InstanceGroup& other) {
                            return other.index != group.index && !supplemental(draws[other.index]) &&
                                &completeReceiver(draws[other.index]) == &complete;
                        }))
                        prepare = profile;
                } else if (!specialized && !ShaderAccess::Submitted(*profile)) {
                    prepare = profile;
                }
            }
            if(storage.compact && (pass==RenderPass::Opaque || pass==RenderPass::Masked)){
                selected=pass==RenderPass::Opaque ? &storage.compact->opaque : &storage.compact->masked;
                prepare=nullptr;
            }
            if(coverageMode==Coverage::Record && compactCoverage)selected=compactCoverage;
            if(plane && !projected)selected=reflecting?&mirrors.CaptureProgram(prepared,coverageMode):&mirrors.receiver;
            if(projected){
                prepare=nullptr;
                // The light profile also shades the mirrored world. It
                // can receive sharp hits when the projected layer interface
                // is present. Only the full program integrates glossy lobes.
                if(!reflecting && selected==profile &&
                   (prepared.glossyLayers || Location(*profile,"geMirrorWeights")<0))
                    selected=&complete;
                if(coverageMode==Coverage::Record)selected=&mirrors.coverage;
                else if(coverageMode==Coverage::Shade && pixelMask && !probe && desc.fieldReceivers.empty())
                    selected=&storage.sampleOwners.forward[prepared.extendedMask];
            }
            const auto& shader=*selected;
            const auto& pipeline=material.Pipeline(); const auto blend=pipeline.Blend();
            BindProgram(shader);
            struct RestoreView {
                GLuint program{};
                GLint mode=-1,clip=-1;
                ~RestoreView(){
                    if(clip>=0)glProgramUniform1f(program,clip,0.f);
                    if(mode>=0)glProgramUniform1f(program,mode,0.f);
                }
            } restoreView;
            if(projected){
                restoreView.program=ShaderAccess::Program(shader);
                if(reflecting){
                    if(captureMode.program!=restoreView.program){
                        captureMode.Reset();
                        captureMode.program=restoreView.program;
                        captureMode.location=Location(shader,"geMirrorPass");
                        const float mode=reflectedTiles?(mirrors.tiles.spatial?-3.f:-2.f):-1.f;
                        glUniform1f(captureMode.location,mode);
                        glUniform4fv(Location(shader,"geMirrorPlane"),1,glm::value_ptr(plane->plane));
                    }
                    if(plane->Member(group.index)){
                        restoreView.clip=Location(shader,"geMirrorClip");
                        glUniform1f(restoreView.clip,plane->separation);
                    }
                }else restoreView.mode=Location(shader,"geMirrorPass");
                if(!reflecting && forwardPlan.stored){
                    // Share a single optical solution across tiled receivers
                    // and let differently oriented faces select their layer.
                    std::array<glm::vec4,4> equations{};
                    std::array<glm::ivec4,4> source{},destination{};
                    glm::vec4 weights(0.f);
                    for(unsigned i=0;i<forwardPlan.count;++i){
                        if(!(prepared.layers&(1u<<i)))continue;
                        const auto& view=forwardPlan.views[i];
                        if(!view.confidence)continue;
                        // With a direct plane at most three other views
                        // can be stored. Slot three then names the live
                        // multisample image, without a secondary resolve.
                        const auto slot=view.slot<0?3:view.slot;
                        equations[slot]=view.plane;
                        const auto& a=view.aperture;
                        source[slot]={a.x,a.y,a.width,a.height};
                        // When both lobes share one view the sharp lookup
                        // still indexes the original, full-size image.
                        const auto& targetRect=view.filtered?a:view.destination;
                        destination[slot]={targetRect.x,targetRect.y,view.page,0};
                        weights[slot]=(prepared.glossyLayers&(1u<<i))?-view.confidence:view.confidence;
                    }
                    glUniform1f(restoreView.mode,plane->slot<0?3.f:2.f);
                    glUniform4fv(Location(shader,"geMirrorLayers[0]"),4,glm::value_ptr(equations[0]));
                    glUniform4fv(Location(shader,"geMirrorWeights"),1,glm::value_ptr(weights));
                    glUniform4iv(Location(shader,"geMirrorWindows[0]"),4,glm::value_ptr(source[0]));
                    glUniform4iv(Location(shader,"geMirrorStorage[0]"),4,glm::value_ptr(destination[0]));
                }else if(!reflecting){
                    glUniform1f(restoreView.mode,plane->confidence);
                    glUniform4fv(Location(shader,"geMirrorPlane"),1,glm::value_ptr(plane->plane));
                }
            }else if(plane)glUniform4fv(Location(shader,"geReflector"),1,glm::value_ptr(plane->plane));
            const bool initialize=kind==SceneMaterialKind::Lit && firstReceiverUse(shader);
            if(initialize && projectShadows){
                stats.lighting.completeReceiver|=selected==&complete;
                stats.lighting.profileReceiver|=selected==profile;
                if(indexedPoints && selected==profile && prepared.responseUV && prepared.lightmapFirst>=0 &&
                   !prepared.lightmapCells && !supplemental(prepared) && !ShaderAccess::Submitted(shader))
                    Log::GetCoreLogger()->info("Indexed UV surface response, finite disk, local specular and {} Points ({} oriented sides)",
                                               lights->records->point,desc.directionalLightmap->directSides);
                if(indexedSun && selected==profile && prepared.responseUV && prepared.lightmapFirst>=0 &&
                   !prepared.lightmapCells && !supplemental(prepared) && !ShaderAccess::Submitted(shader))
                    Log::GetCoreLogger()->info("Indexed UV surface response, finite sun and depth visibility ({} oriented sides, D24 scale {})",
                                               desc.directionalLightmap->directSides,rasterProjection[3][2]/camera.projection[3][2]);
                stats.lighting.compactReceiver|=storage.compact && (selected==&storage.compact->opaque || selected==&storage.compact->masked);
            }
            if(prepared.lightmapFirst<=-2 || (pixelMask && coverageMode!=Coverage::Direct)){
                const auto location=Location(shader,"geMaskFirst");
                if(pass!=RenderPass::Masked || group.count!=1 || (activeBatch && !activeBatch->scene) || location<0)
                    return Error("invalid High Fidelity coverage draw",Code::InvalidDraw);
                glUniform1ui(location,pixelMask?(projected?prepared.projectedOwner:prepared.pixelOwner):
                             unsigned(-1-prepared.lightmapFirst));
                if(coverageMode!=Coverage::Shade && &shader!=compactCoverage)SetUniform(shader,"geRecordCoverage",coverageMode==Coverage::Record);
            }else if(reflecting && pixelMask){
                SetUniform(shader,"geRecordCoverage",false);
            }else if(prepared.lightmapFirst>=0){
                SetUniform(shader,"geLightmapFirst",unsigned(prepared.lightmapFirst));
                if(mixed){
                    if(initialize)glUniform1uiv(Location(shader,"geMixedProxy[0]"),GLsizei(1+proxyOrdinals[0]),proxyOrdinals.data());
                    const bool batch=(work || atlas) && pass==RenderPass::Opaque && !blend.enabled && pipeline.Depth().write &&
                        pipeline.Alpha()==AlphaMode::Opaque && !depthOnly && coverageMode==Coverage::Direct;
                    if(batch && !queued){
                        if(atlas)atlas->Start();
                        else work->Start();
                        queued=true;
                    }
                    SetUniform(shader,"mxCapacity",batch?(atlas?Radiance::capacity:Gloss::capacity):0u);
                    SetUniform(shader,"mxHybrid",atlas && pass==RenderPass::Opaque && !depthOnly);
                    SetUniform(shader,"mxLightMask",batch && atlas && lights && desc.smoothPunctualFalloff?atlas->lightMask:0u);
                }else if(initialize)SetUniform(shader,"geLightmapCharts",desc.directionalLightmap->chartOffset);
            }
            if(initialize)SetUniform(shader,"geLinearHdr",hdr);
            if(initialize && (probe || !desc.fieldReceivers.empty()))
                glUniform1f(Location(shader,"geFallbackSkyScale"),desc.directionalLightmap ? desc.lightmapFallbackSkyScale : 1.f);
            if(initialize && !probe && (!desc.fieldReceivers.empty() || prepared.lightmapFirst!=-1)){
                glUniform3i(Location(shader,"geLocalModes"),0,0,0);
                glUniform1f(Location(shader,"geSecondaryBlend"),0);
                glUniform1f(Location(shader,"geRoomBlend"),0);
                glUniform4f(Location(shader,"geLocalMinimum"),0,0,0,1);
                glUniform4f(Location(shader,"geLocalMaximum"),0,0,0,0);
            }
            if(initialize && reflectionDepth){
                const auto& map=*desc.reflectionVisibility;
                glUniform3fv(Location(shader,"geVisibilityCenter"),1,map.center.data());
                if(desc.reflectionGeometryCurrent)glUniform3fv(Location(shader,"geVisibilityHalf"),1,map.halfExtent.data());
                else glUniform3f(Location(shader,"geVisibilityHalf"),0,0,0);
                glUniform4f(Location(shader,"geVisibilityCapture"),map.capture[0],map.capture[1],map.capture[2],
                            map.layers>=15 ? map.reach : 0.f);
                // An ordinal is valid only in this view. Rebind after culling or edits.
                // Lights with a live shadow owner always use its normal depth path.
                if(!map.pointOrigins.empty()){
                    static_assert(MaxFrameLights<=256);
                    std::array<GLuint,64> pages{};
                    std::array<GLuint,ReflectionVisibility::MaxPointLayers> masks{};
                    int bound=0;
                    unsigned pairs=0;
                    if(desc.reflectionGeometryCurrent && lights){
                        const auto& records=*lights->records;
                        for(unsigned i=0;i<records.point;++i){
                            const auto ordinal=records.directional+i;
                            const auto& light=records.packed[ordinal];
                            if((light.meta[0]&256u) || ordinal>=MaxFrameLights)continue;
                            const auto it=std::ranges::find(map.pointOrigins,light.positionRange);
                            if(it!=map.pointOrigins.end()){
                                const auto layer=ReflectionVisibility::PointLayerBase+unsigned(it-map.pointOrigins.begin());
                                pages[ordinal/4]|=layer<<(8*(ordinal%4));
                                if(moving.count){
                                    auto mask=moving.Mask(*it,light.meta[1]);
                                    masks[layer-ReflectionVisibility::PointLayerBase]|=mask;
                                    pairs+=std::popcount(mask);
                                }
                                ++bound;
                            }
                        }
                    }
                    const auto location=Location(shader,indexedPoints && selected==profile && prepared.responseUV &&
                        prepared.lightmapFirst>=0 && !prepared.lightmapCells && !supplemental(prepared) ?
                        "geIndexedPointPages[0]" : "gePointDepthPages[0]");
                    glUniform1uiv(location,GLsizei(pages.size()),pages.data());
                    if(location>=0)stats.lighting.stationaryPoints=unsigned(bound);
                    if(indexedPoints && selected==profile){
                        if(auto where=Location(shader,"gePointScale");where>=0){
                            PointSlabs slabs;
                            if(slabs.Build(std::span(lights->records->packed).subspan(1))){
                                glUniform3fv(where,1,slabs.scale.data());
                                glUniform3fv(Location(shader,"gePointOrigin"),1,slabs.origin.data());
                                glUniform3uiv(Location(shader,"gePointSlabs[0]"),PointSlabs::Cells,slabs.masks.front().data());
                            }else glUniform3f(where,0.f,0.f,0.f);
                        }
                    }
                    if(auto mask=Location(shader,"geBoxMasks[0]");mask>=0){
                        glUniform1uiv(mask,GLsizei(masks.size()),masks.data());
                        if(moving.count)glUniformMatrix4x3fv(Location(shader,"geBoxFromWorld[0]"),
                            moving.count,GL_FALSE,moving.transforms.front().data());
                        stats.lighting.movingShadowBoxes=moving.count;
                        stats.lighting.stationaryBoxPairs=pairs;
                    }
                    if(storage.sceneResident.log){
                        const std::array<int,4> status{int(desc.reflectionGeometryCurrent),int(location>=0),
                            lights?int(lights->records->point):0,bound};
                        if(status!=storage.sceneResident.pointDepthStatus){
                            storage.sceneResident.pointDepthStatus=status;
                            Log::GetCoreLogger()->info("Point depth geometry={} uniform={} view={} matched={} stored={}",
                                status[0],status[1],status[2],status[3],map.pointOrigins.size());
                        }
                    }
                }
                if(const auto grid=Location(shader,"geCaptureColumns");grid>=0){
                    glUniform1i(grid,sceneReturn ? int(map.columns) : 0);
                    stats.lighting.sceneReturn=bool(sceneReturn);
                    if(sceneReturn){
                        glUniform4fv(Location(shader,"geCaptureSpacing"),1,map.spacing.data());
                        glUniform4fv(Location(shader,"geCaptureStrips"),1,map.strips.data());
                        glUniform4fv(Location(shader,"geFixture[0]"),GLsizei(map.fixtures.size()),map.fixtures.front().data());
                        const auto patches=GLsizei(map.patches.size());
                        glUniform1i(Location(shader,"gePatchCount"),patches);
                        if(patches){
                            glUniform4fv(Location(shader,"gePatch[0]"),patches,map.patches.front().data());
                            glUniform2fv(Location(shader,"gePaneHalfExtents"),1,map.paneHalfExtents.data());
                            glUniform1ui(Location(shader,"gePatchBoxes"),(1u<<moving.count)-1u);
                        }
                    }
                }
                glUniform1i(Location(shader,"geHasReflectionRadiance"),reflectionPlanes.has_value());
                if(reflectionPlanes)glUniform4fv(Location(shader,"geReflectionProjection[0]"),7,map.projection.data());
            }
            if(initialize && fieldBinding){
                SetUniform(shader,"geShowUnsupported",desc.showUnsupportedIrradiance);
                if(!probe)glUniform3i(Location(shader,"geLocalModes"),0,0,0);
            }
            if(initialize && probe && &complete!=&*material.Program()){
                glUniform4f(Location(shader,"geLocalOrigin"),probe->origin.x,probe->origin.y,probe->origin.z,
                            probe->captureGain*probe->environment->RadianceScale());
                glUniform4f(Location(shader,"geLocalMinimum"),probe->minimum.x,probe->minimum.y,probe->minimum.z,probe->blendDistance);
                glUniform4f(Location(shader,"geLocalMaximum"),probe->maximum.x,probe->maximum.y,probe->maximum.z,
                            float(probe->environment->MipCount()-1));
                glUniform3i(Location(shader,"geLocalModes"),probe->specular,probe->diffuse,probe->boxProjection);
                const auto& secondary=probe->secondaryDiffuse;
                glUniform1f(Location(shader,"geSecondaryBlend"),secondary?secondary->blendDistance:0.f);
                if(secondary){
                    glUniform3fv(Location(shader,"geSecondaryMinimum"),1,&secondary->minimum.x);
                    glUniform3fv(Location(shader,"geSecondaryMaximum"),1,&secondary->maximum.x);
                    glUniform4f(Location(shader,"geSecondaryOrigin"),secondary->origin.x,secondary->origin.y,
                                secondary->origin.z,probe->captureGain);
                    glUniform3fv(Location(shader,"geSecondarySH[0]"),9,secondary->coefficients.data());
                }
                const auto& room=probe->roomDiffuse;
                glUniform1f(Location(shader,"geRoomBlend"),room?room->blendDistance:0.f);
                if(room){
                    glUniform3fv(Location(shader,"geRoomMinimum"),1,&room->minimum.x);
                    glUniform3fv(Location(shader,"geRoomMaximum"),1,&room->maximum.x);
                    glUniform3fv(Location(shader,"geRoomOrigin"),1,&room->origin.x);
                    glUniform3fv(Location(shader,"geRoomSH[0]"),9,room->coefficients.data());
                }
            }
            Toggle(GL_CULL_FACE,pipeline.Description().cull!=CullMode::None);
            if(reflectedField && prepared.lightmapFirst>=0)SetUniform(shader,"meTile",materialTile);
            const bool replay=coverageMode==Coverage::Shade || materialTile>0 || shadeVisible;
            State::Get().CullFace(GL_BACK);
            State::Get().DepthFunc(replay ? GL_EQUAL : RenderBackend::DepthFunction(pipeline.Depth().compare));
            State::Get().DepthMask(!replay && !sky && pipeline.Depth().write); Toggle(GL_BLEND,blend.enabled);
            State::Get().BlendFunction(Factor(blend.sourceColor),Factor(blend.destinationColor),Factor(blend.sourceAlpha),Factor(blend.destinationAlpha));
            SetUniform(shader,"geMaterialOffset",materialBatch->offsets[prepared.draw->resources]);
            const bool paired=(materialBatch->keys[prepared.draw->resources].coverage&256u)!=0;
            const bool reuseBindings=profile || (projected && reflecting);
            const auto* prior = reuseBindings && previousPaired==paired ? previousSurface : nullptr;
            const bool assignUnits = !prior || previousReceiver != &shader ||
                prior->Source()->Declaration().Get() != material.Source()->Declaration().Get();
            if(auto result=MaterialTextures(material, shader, prior, assignUnits,paired);!result) return result;
            previousPaired=paired;
            previousSurface = reuseBindings ? &material : nullptr;
            previousReceiver = &shader;
            if(sky){
                const float angle=glm::radians(desc.skyDegrees);
                glUniform4f(Location(shader,"geSkyDisplay"),std::cos(angle),std::sin(angle),desc.skyIntensity,hdr?-1.f:desc.projectSkySrgb?1.f:0.f);
            }
            // The Profile program samples the view's pooled shadow pages on fixed units.
            if(kind==SceneMaterialKind::Lit && (&shader != profile || pixelMask) && assignUnits)
            {
                const auto unit=static_cast<unsigned>(material.Textures().size());
                if(desc.cascadeShadow) {
                    auto view=desc.cascadeShadow.DepthView(); if(!view) return std::unexpected(SubmissionError{"cascade view",view.error()});
                    if(auto result=BindTexture(Asset::TextureView(*view),unit);!result) return std::unexpected(SubmissionError{"cascade binding",result.error()});
                } else { state.Texture(unit,GL_TEXTURE_2D_ARRAY,0); }
                if(desc.pointShadow) {
                    auto view=desc.pointShadow.DepthView(); if(!view) return std::unexpected(SubmissionError{"point view",view.error()});
                    if(auto result=BindTexture(Asset::TextureView(*view),unit+1);!result) return std::unexpected(SubmissionError{"point binding",result.error()});
                } else { state.Texture(unit+1,GL_TEXTURE_CUBE_MAP,0); }
                {
                    auto view=storage.spotTarget.DepthView();if(!view)return std::unexpected(SubmissionError{"spot view",view.error()});
                    if(auto result=BindTexture(Asset::TextureView(*view),unit+2);!result)return std::unexpected(SubmissionError{"spot binding",result.error()});
                }
                State::Get().Sampler(unit,0); State::Get().Sampler(unit+1,0); State::Get().Sampler(unit+2,0);
                SetShadowSamplers(shader, unit);
            }
            if(kind==SceneMaterialKind::Lit)
            {
                SetUniform(shader,"geReceiveShadows",prepared.draw->receiveShadows);
                if(group.count==1 && packedFrame.splits[0][2]!=0.f)SetUniform(shader,"geDrawLayers",prepared.draw->layers);
            }
            Toggle(GL_LINE_SMOOTH,kind==SceneMaterialKind::Helper);
            if(kind==SceneMaterialKind::Helper) State::Get().LineWidth(prepared.role->lineWidth);
            if((depthOnly || shadeVisible) && !reflecting){
                Toggle(GL_STENCIL_TEST,true);
                state.StencilMask(1u);
                glStencilFunc(depthOnly?GL_ALWAYS:GL_EQUAL,1,1u);
                // Store a claim after LESS. The first equal sample consumes
                // it, preserving submission order even on coplanar opaque
                // surfaces. An immediate mirror already produced its colour.
                const bool claimed=depthOnly && !(plane && plane->slot<0);
                glStencilOp(GL_KEEP,GL_KEEP,claimed?GL_REPLACE:GL_ZERO);
            }else if(replay || reflecting)Toggle(GL_STENCIL_TEST,false);
            else if(sharedSelection && !sky && pipeline.Depth().write && pipeline.Alpha()!=AlphaMode::Transparent) {
                // The material's own discard, depth test and MSAA rasterization
                // decide visibility. Mixed color batches isolate the selected
                // entity; picking and shadow batching are unchanged.
                const unsigned mask=stencilOwners?0xf3u:(multiSelection?3u:1u);
                Toggle(GL_STENCIL_TEST,true);state.StencilMask(mask);
                const unsigned coverageClass=prepared.selectionClass==3?2u:prepared.selectionClass?1u:0u;
                const unsigned reference=coverageClass|(stencilOwners?prepared.outlineOwner<<4:0u);
                glStencilFunc(GL_ALWAYS,reference,mask);
                glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
            }
            if(activeBatch) {
                SetUniform(shader,"geInstanced",0);SetUniform(shader,"u_model",prepared.draw->worldTransform);
                if(activeBatch->scene)SetUniform(shader,"geSceneDraw",1);
                state.VertexArray(activeBatch->range.vao);
                if(primaryIndex){
                    const auto& replay=mirrors.replayIndex;
                    const auto at=replay.lookup[group.index]-1u;
                    SetUniform(shader,"geReplayIndexed",true);
                    glVertexArrayElementBuffer(activeBatch->range.vao,replay.elements);
                    glMultiDrawElementsIndirect(GL_TRIANGLES,GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(at*sizeof(Storage::ProjectedReplay::Command)),
                        static_cast<GLsizei>(activeBatch->count),sizeof(Storage::ProjectedReplay::Command));
                    glVertexArrayElementBuffer(activeBatch->range.vao,activeBatch->range.elements);
                    SetUniform(shader,"geReplayIndexed",false);
                }else glMultiDrawElementsIndirect(GL_TRIANGLES,activeBatch->range.type,
                    reinterpret_cast<const void*>(activeBatch->offset*sizeof(GeometryArena::Command)),
                    static_cast<GLsizei>(activeBatch->count),0);
                if(activeBatch->scene) {
                    SetUniform(shader,"geSceneDraw",0);
                    storage.sceneResident.surfaceItems+=activeBatch->count;++storage.sceneResident.surfaceCalls;
                }
                if(glGetError()!=GL_NO_ERROR)return Error("ordered indirect surfaces",Code::InvalidDraw);
                ++stats.submittedDrawCalls;stats.submittedInstances+=activeBatch->count;
                for(std::size_t j=0;j<activeBatch->count;++j)stats.submittedTriangles+=storage.indirectCommands[activeBatch->offset+j].count/3;
                PassTiming::Submitted(activeBatch->count,1);
            } else if(reflecting && coverageMode==Coverage::Record && mirrors.replayIndex.cull &&
                      mirrors.replayIndex.lookup[group.index]){
                if(auto r=mirrors.replayIndex.Record(group.index,prepared,shader,stats);!r)return r;
            } else if((reflecting || primaryIndex) && coverageMode==Coverage::Shade && mirrors.replayIndex.active &&
                      mirrors.replayIndex.lookup[group.index]){
                if(auto r=mirrors.replayIndex.Issue(group.index,prepared,shader,stats);!r)return r;
            } else if(auto result=Draw(prepared,shader,group,stats);!result) return result;
            if (kind == SceneMaterialKind::Lit && !ShaderAccess::Submitted(shader)) ShaderAccess::RecordSubmission(shader);
            if (prepare) {
                // Realize the other kernel against the bound vertex layout
                // once, without writing any samples.
                BindProgram(*prepare);
                SetUniform(*prepare, "geMaterialOffset", materialBatch->offsets[prepared.draw->resources]);
                for (const auto& slot : material.Source()->Declaration()->Textures())
                    SetUniform(*prepare, slot.declaration.name.c_str(), int(slot.bindingIndex));
                SetUniform(*prepare, "u_model", prepared.draw->worldTransform);
                // Direct programs also have 2D, array and cube shadow
                // samplers. They need distinct units even with no fragments.
                if (cutout) SetShadowSamplers(*prepare, static_cast<unsigned>(material.Textures().size()));
                Toggle(GL_SCISSOR_TEST, true);
                state.Scissor(0, 0, 0, 0);
                if (cutout) { state.DepthFunc(GL_LESS); state.DepthMask(GL_TRUE); }
                const auto vertices = static_cast<GLsizei>(std::min<std::size_t>(3, prepared.resources->Mesh()->VertexCount()));
                glDrawArrays(GL_TRIANGLES, 0, vertices);
                if (cutout) { state.DepthFunc(GL_EQUAL); state.DepthMask(GL_FALSE); }
                Toggle(GL_SCISSOR_TEST, false);
                if (glGetError() != GL_NO_ERROR)
                    return Error("prepare alternate material receiver", Code::InvalidDraw);
                ++stats.submittedDrawCalls;
                stats.submittedTriangles += vertices / 3;
                ++stats.submittedInstances;
                PassTiming::Submitted(1, 1);
                ShaderAccess::RecordSubmission(*prepare);
            }
            if((depthOnly && !(plane && plane->slot<0)) || coverageMode==Coverage::Record || materialTile>0 || reflecting)return {};
            if(sky) ++stats.skyDraws; else if(helper) ++stats.helperDraws; else {
                stats.colorDraws+=(activeBatch?activeBatch->count:group.count);
                if(pass==RenderPass::Opaque) stats.opaqueDraws+=(activeBatch?activeBatch->count:group.count);
                if(pass==RenderPass::Masked) stats.maskedDraws+=(activeBatch?activeBatch->count:group.count);
                if(pass==RenderPass::Transparent) stats.transparentDraws+=(activeBatch?activeBatch->count:group.count);
            }
            return {};
        };
        const bool otherInk=hdr && (
            !frame.DebugLines().empty() || (desc.depthLines && !desc.depthLines->vertices.empty()) ||
            (hasHelperCandidates && std::ranges::any_of(mainVisible,[&](auto i){
                const auto kind=draws[i].role->kind;
                return kind==SceneMaterialKind::Helper || (kind==SceneMaterialKind::PointLight && point && point->entity==draws[i].draw->entity);
            })));
        bool needInk=otherInk || (hdr && selection);
        const auto deferSelection=[&]{
            history.DeferInk();
            selection=nullptr;sharedSelection=false;distinctOwners=false;
            stats.selectionRegion={};
        };
        const auto refused=GpuMemoryCharge::Usage().refused;
        if(auto prepared=desc.color.PrepareOverlay(needInk,desc.reserveOverlay);!prepared) {
            if(otherInk || !selection || GpuMemoryCharge::Usage().refused==refused)
                return std::unexpected(SubmissionError{"prepare display-referred overlay",prepared.error()});
            deferSelection();needInk=false;
        }
        if(selection) {
            const auto& target=desc.color.Description().Storage;
            const auto format=target.Depth==FramebufferFormat::Depth24Stencil8?GL_DEPTH24_STENCIL8:
                target.Depth==FramebufferFormat::Depth24?GL_DEPTH_COMPONENT24:
                target.Depth==FramebufferFormat::Depth32Float?GL_DEPTH_COMPONENT32F:0;
            if(!format)return Error("selection requires scene depth",Code::InvalidTarget);
            // Only the multi-layer test reads p+2d and p+3d.
            const auto h=stats.selectionRegion.height;
            const float reach=(distinctOwners || stats.selectionSecondaryDraws)?3.f:1.f;
            selectionHalo=unsigned(std::min(float(h),std::ceil(3.45f*desc.selectionPixelsPerDip.y)*reach));
            auto admitted=history.PrepareInk(target.Width,target.Height,target.Samples,format,
                std::min(h,2*selectionHalo+1),!sharedSelection,distinctOwners,distinctOwners && !usePickOwners && !stencilOwners);
            if(!admitted)return std::unexpected(admitted.error());
            selectionRows=*admitted;
            if(!selectionRows)deferSelection();
        }
        stats.selectionSharedVisibility=selection && sharedSelection;
        if(history.scratch){
            stats.selectionScratchBytes=history.scratch->Bytes();
            if(selection){
                stats.selectionCurrentScratchBytes=history.scratch->charge.Bytes();
                if(!sharedSelection)stats.selectionCurrentScratchBytes+=history.scratch->projection->charge.Bytes();
            }
        }
        stats.selectionScratchAllocations=history.scratchAllocations;
        desc.color.Bind();
        if(sharedSelection) {
            PassTiming::Scope timing(RenderPass::SelectionMask);
            auto contract=DescribePass(RenderPass::SelectionMask,desc);
            contract.output=PassTarget::SceneColor;contract.depthTest=false;
            contract.colorWrite=false;contract.stencilWrite=true;contract.scissor=true;
            contract.viewport=stats.selectionRegion;
            stats.trace.Pass(contract);++stats.selectionPasses;Apply(contract);
            // Low bits belong to the current visible depth winners. Two additional bits
            // retain the geometric projection of the selected and hovered unions, including
            // samples behind occluders. Both live in the existing depth/stencil attachment.
            constexpr GLint clear=0;
            const bool classesCanOcclude=stats.selectionHoverDraws && (stats.selectionActiveDraws || stats.selectionSecondaryDraws);
            if(!hasUnselectedDepthWriter && !classesCanOcclude){
                // A lone selected model, including all its submeshes, needs only the
                // ordinary visible stencil even while the camera or its transform moves.
                history.projectedInputs.valid=false;
                state.StencilMask(15u);glClearBufferiv(GL_STENCIL,0,&clear);
            }else{
                auto& indices=history.projectedDraws;
                indices.clear();
                try {
                    for(auto i:mainVisible)if(draws[i].selectionClass && draws[i].role->kind!=SceneMaterialKind::Sky)indices.push_back(i);
                }catch(const std::bad_alloc&){return Error("selection projection inputs",Code::Allocation);}
                auto key=CaptureInputs(RenderPass::SelectionMask,frame,desc,draws.get(),*visibility,storage.spotTarget,
                                       indices,rasterProjection,std::move(history.projectedWork));
                if(!key)return std::unexpected(key.error());
                const bool redraw=history.projectedInputs.Changes(*key)!=PassDirtyReason::None;
                state.StencilMask(redraw?15u:3u);
                glClearBufferiv(GL_STENCIL,0,&clear);
                if(redraw){
                    history.projectedInputs.valid=false;
                    // The scissor is the padded selection region, but rasterization uses exactly
                    // the same full-frame viewport, culling, sample locations and cutouts as color.
                    state.Viewport(0,0,target.Width,target.Height);
                    Toggle(GL_STENCIL_TEST,true);glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
                    BindProgram(selection->mask);
                    const auto stamp=[&](InstanceGroup group)->std::expected<void,SubmissionError>{
                        const auto& d=draws[group.index];if(!d.selectionClass)return {};
                        const auto bit=d.selectionClass==3?8u:4u;
                        state.StencilMask(bit);glStencilFunc(GL_ALWAYS,bit,bit);
                        if(auto ready=coverage(d,selection->mask,true);!ready)return ready;
                        Toggle(GL_CULL_FACE,d.resources->Material().Pipeline().Description().cull!=CullMode::None);
                        if(auto drawn=Draw(d,selection->mask,group,stats);!drawn)return drawn;
                        ++stats.selectionDrawCalls;return {};
                    };
                    for(auto groups:{opaqueGroups,maskedGroups})for(auto group:groups)
                        if(auto drawn=stamp(group);!drawn)return std::unexpected(drawn.error());
                    for(auto i:indices)if(draws[i].role->kind==SceneMaterialKind::Helper || draws[i].role->kind==SceneMaterialKind::PointLight)
                        if(auto drawn=stamp({i});!drawn)return std::unexpected(drawn.error());
                    history.projectedWork=std::move(history.projectedInputs);
                    history.projectedInputs=std::move(*key);
                }else history.projectedWork=std::move(*key);
            }
            timing.Complete();
        }
        std::unique_ptr<Storage::CompactVisibility> incomingCompact;
        if(canReplay && admission.Completed()){
            using Replay=Storage::EmissiveReplay;
            if(compactRequested && !admission.compactUnavailable){
                if(storage.compact){
                    if(!Replay::Fits(0)){
                        // A just-retired local atlas can make the forecast
                        // look sufficient again. Avoid rebuilding it every
                        // other frame for the same field and viewport.
                        if(storage.compact->Expanded())admission.baseCacheOnly=true;
                        else if(storage.compact->local)admission.compactUnavailable=true;
                        storage.compact.reset();
                    }
                }else{
                    OpeningTrace::Scope timer{"compact-admission"};
                    auto scratch=std::make_unique<Storage::CompactVisibility>();
                    auto ready=scratch->Prepare(target.Width,target.Height,target.Samples,desc.preferCompact,
                        {draws.get(),count},storage.sceneResident,*materialBatch,!admission.baseCacheOnly,desc.openingPrograms);
                    if(!ready)return std::unexpected(ready.error());
                    // Do not stack first reflection dispatch on the same
                    // opening tick as creation of the resident views. Finish
                    // this trial with the valid forward path, then recheck the
                    // field, draw set, extent and headroom before first use.
                    if(*ready && desc.openingPrograms && scratch->local){
                        incomingCompact=std::move(scratch);
                        desc.openingPrograms->pending=true;
                    }
                    else if(*ready)storage.compact=std::move(scratch);
                    else if(!desc.openingPrograms || !desc.openingPrograms->pending){
                        if(scratch->Expanded())admission.baseCacheOnly=true;
                        else admission.compactUnavailable=true;
                    }
                }
            }else if(storage.emission){
                if(!Replay::Fits(0))storage.emission.reset();
            }else if(target.Samples==4 && Replay::Fits(Replay::Bytes(target.Width,target.Height))){
                auto scratch=std::make_unique<Replay>();
                auto ready=scratch->Prepare(target.Width,target.Height);
                if(!ready)return std::unexpected(ready.error());
                if(*ready)storage.emission=std::move(scratch);
            }
        }
        for(auto pass:{RenderPass::Opaque,RenderPass::Masked,RenderPass::Skybox,RenderPass::Transparent,RenderPass::Debug})
        {
            PassTiming::Scope timing(pass);
            previousSurface = nullptr;
            if(pass==RenderPass::Debug && needInk) {
                desc.color.OverlayBuffer().Bind();
                Toggle(GL_SCISSOR_TEST,false);state.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                constexpr GLfloat clear[]{0,0,0,0};glClearBufferfv(GL_COLOR,0,clear);
            }
            begin(pass);
            if(pass==RenderPass::Opaque && desc.gradientTop && desc.backgroundColor){
                if(!storage.backgroundVao){
                    auto program=SceneShaders::Create(BackgroundRecipe());
                    if(!program)return std::unexpected(SubmissionError{"scene background",program.error()});
                    storage.backgroundGradient=std::move(*program);
                    glCreateVertexArrays(1,&storage.backgroundVao);
                }
                BindProgram(storage.backgroundGradient);
                glUniform3fv(0,1,&desc.backgroundColor->x);glUniform3fv(1,1,&desc.gradientTop->x);
                glUniform1i(2,hdr);
                state.VertexArray(storage.backgroundVao);state.DepthMask(GL_FALSE);
                Toggle(GL_DEPTH_TEST,false);Toggle(GL_STENCIL_TEST,false);Toggle(GL_CULL_FACE,false);
                glDrawArrays(GL_TRIANGLES,0,3);
                RenderBackend::ApplyPassState(state,DescribePass(pass,desc));
            }
            // Sky/Debug retain source order; UI stays in the later scheduler stage.
            std::span<const std::size_t> indices=pass==RenderPass::Opaque?opaque:pass==RenderPass::Masked?masked:
                pass==RenderPass::Transparent?std::span<const std::size_t>(transparent):mainVisible;
            if(pass==RenderPass::Opaque || pass==RenderPass::Masked) {
                const auto groups=pass==RenderPass::Opaque?opaqueGroups:maskedGroups;
                Planar::Plan emptyPlan;
                auto& planes=pass==RenderPass::Opaque?forwardPlan:emptyPlan;
                if(pass==RenderPass::Opaque){
                    if(!planes.count && !planes.projected && mirrors.target)mirrors.Clear();
                    else if(planes.count && std::ranges::any_of(groups,[&](const InstanceGroup& g){
                        return draws[g.index].planarReceiver;
                    })){
                        if(planes.projected){
                            // Replay every consecutive compatible cutout in
                            // frame order. Never substitute a different
                            // lighting provider to get a coverage kernel.
                            std::size_t triangles=0;
                            for(size_t k=0;k<count;++k){
                                auto& d=draws[k];
                                if(!d.projectedOwner && d.lightmapFirst>=-1)continue;
                                const auto offset=materialBatch->offsets[d.draw->resources];
                                if(materialBatch->words[std::size_t(offset)*4+8]!=0)continue;
                                if(d.projectedOwner && !probe && desc.fieldReceivers.empty()){
                                    planes.masks|=1u<<unsigned(d.extendedMask);
                                }else{
                                    if(!d.projectedOwner && !profileView && !sparseSun)continue;
                                    const auto* profile=profileFor(d,completeReceiver(d));
                                    if(!profile || Location(*profile,"geMaskFirst")<0)continue;
                                }
                                triangles+=d.draw->submesh.elementCount/3;
                                d.projectedReplay=true;
                            }
                            if(triangles>=denseTriangles)planes.replayMasks=1;
                        }
                        if(atlas && !mirrors.target && !Storage::EmissiveReplay::Fits(projectionRoom))
                            atlas.reset();
                        auto ready=mirrors.Prepare(target.Width,target.Height,planes,storage.sampleOwners);
                        if(!ready)return std::unexpected(ready.error());
                        if(!*ready)planes.count=0;
                        else if(planes.projected && planes.replayMasks && !probe && desc.fieldReceivers.empty()){
                            auto indexed=mirrors.replayIndex.Prepare(nextProjected-HighFidelityLighting::MaskAddress,count,storage.materialLimit);
                            if(!indexed)return std::unexpected(indexed.error());
                            planes.indexed=*indexed;
                        }
                    }
                }
                // Give the current planar resources priority over optional
                // scratch, and wait for the first fully resident forward frame.
                std::optional<FieldBinding> glossBinding;
                std::optional<Radiance::Binding> radianceBinding;
                // Try linking only after a real frame has been submitted.
                // Sampling the fence again below may save a second full
                // exact frame. All payload allocation stays behind it.
                if(pass==RenderPass::Opaque && canQueue && hybrid && admission.pending &&
                   !atlas && !prelink && !admission.glossUnavailable && !admission.Completed() &&
                   storage.materialLimit>=4ull*Radiance::maxWords &&
                   Storage::EmissiveReplay::Fits(projectionRoom+Radiance::Growth(6*Radiance::limit,4ull*Radiance::maxWords))){
                    auto candidate=std::make_unique<Radiance>();
                    if(auto linked=candidate->Link();!linked)return std::unexpected(linked.error());
                    prelink=std::move(candidate);
                    Log::GetCoreLogger()->info("Mixed radiance shaders linked during residency");
                }
                if(pass==RenderPass::Opaque && canQueue && admission.Completed() && !admission.glossUnavailable){
                    if(hybrid){
                        if(atlas && !Storage::EmissiveReplay::Fits(0)){
                            atlas.reset();
                            admission.glossUnavailable=true;
                        }else if(!atlas){
                            // The first camera may not see a plane. Reserve the
                            // real reusable target before optional lighting.
                            // Never leave it competing with an admitted atlas.
                            if(!mirrors.target && planes.projected && !planes.count &&
                               mirrors.CanAllocate(target.Width,target.Height)){
                                auto reserved=mirrors.Allocate(target.Width,target.Height,4ull*12*target.Width*target.Height);
                                if(!reserved)return std::unexpected(reserved.error());
                            }
                            if(mirrors.target && planes.projected && lights && !mirrors.tiles.bytes){
                                // Size with the same offscreen records the reflected
                                // camera would use. Leave the primary list alone.
                                std::expected<bool,SubmissionError> index=false;
                                if(clippedLights && !expandedLights){
                                    auto all=RenderBackend::IncludeOffscreenLights(frame);
                                    if(all && all->ViewLights() &&
                                       all->ViewLights()->assignment->size()<=storage.materialLimit/sizeof(std::uint32_t))
                                        index=mirrors.tiles.Prepare(*all->ViewLights(),std::nullopt);
                                }else index=mirrors.tiles.Prepare(*lights,std::nullopt);
                                if(!index)return std::unexpected(index.error());
                                // Constrained eyes still visit every light.
                            }
                            auto candidate=prelink?std::move(prelink):std::make_unique<Radiance>();
                            auto ready=candidate->Prepare(desc,{draws.get(),count},storage.materialLimit,
                                mirrors.target?0:projectionRoom);
                            if(!ready)return std::unexpected(ready.error());
                            if(*ready)atlas=std::move(candidate);
                            else {
                                Log::GetCoreLogger()->warn("Mixed radiance unavailable. Using exact forward reflections, {} bytes above reserve",
                                    GpuMemoryCharge::Forecast().available);
                                admission.glossUnavailable=true;
                            }
                        }
                        if(atlas){
                            if(lights && desc.smoothPunctualFalloff)
                                if(auto indexed=atlas->IndexLights(*lights->records);!indexed)return std::unexpected(indexed.error());
                            glossBinding.emplace(Gloss::binding,atlas->buffer);
                            radianceBinding.emplace(atlas->texture);
                        }
                    }else if(work && !Storage::EmissiveReplay::Fits(0)){
                        work.reset();
                        admission.glossUnavailable=true;
                    }else if(!work){
                        auto scratch=std::make_unique<Gloss>();
                        auto ready=scratch->Prepare();
                        if(!ready)return std::unexpected(ready.error());
                        if(*ready)work=std::move(scratch);
                        else admission.glossUnavailable=true;
                    }
                    if(work)glossBinding.emplace(Gloss::binding,work->buffer);
                }
                if(pass==RenderPass::Opaque && mixed){
                    using Status=MixedReflectionState;
                    const bool requested=option && std::string_view(option)=="hybrid";
                    auto& status=stats.lighting.mixedReflections;
                    if(atlas)status=Status::Hybrid;
                    else if(work)status=Status::Queued;
                    else if(!Gloss::Requested())status=Status::Forward;
                    else if(!canQueue || admission.glossUnavailable || !GLAD_GL_NVX_gpu_memory_info)
                        status=requested?Status::HybridFallback:Status::QueueFallback;
                    else status=requested?Status::PreparingHybrid:Status::PreparingQueue;
                }
                const auto resolveGloss=[&](GLuint color)->std::expected<void,SubmissionError>{
                    if(!queued)return {};
                    queued=false;
                    return atlas?atlas->refinement.Resolve(color,Radiance::capacity):work->Resolve(color);
                };
                const auto reflectView=[&]() -> std::expected<void,SubmissionError>{
                    // A direct plane may interrupt the primary opaque draw list.
                    if(auto r=resolveGloss(FramebufferDetail::Backend::Color(desc.color.Buffer()));!r)return r;
                    reflectedTiles=false;
                    if(planes.projected && lights){
                        auto ready=mirrors.tiles.Prepare(*lights,plane->plane);
                        if(!ready)return std::unexpected(ready.error());
                        reflectedTiles=*ready;
                    }
                    auto rendered=mirrors.Render(*plane,planes,{draws.get(),count},camera,desc,storage.sampleOwners,frame.Draws(),stats,
                        reflectedTiles?storage.tileUpload.Name():0,resolveGloss,
                        [&](size_t index,Coverage mode,bool secondary=true){
                            if(!secondary)captureMode.Reset();
                            reflecting=secondary;
                            coverageMode=mode;
                            const auto alpha=draws[index].resources->Material().Pipeline().Alpha();
                            return colorDraw({index},alpha==AlphaMode::Masked?RenderPass::Masked:
                                alpha==AlphaMode::Transparent?RenderPass::Transparent:RenderPass::Opaque);
                        });
                    captureMode.Reset();
                    plane=nullptr;
                    reflecting=false;
                    coverageMode=Coverage::Direct;
                    if(!rendered)return rendered;
                    return {};
                };
                std::optional<ArrayTextureBinding> localHits,hitDepth;
                if(planes.count && planes.stored){
                    for(unsigned i=0;i<planes.count;++i){
                        if(planes.views[i].slot<0 || !planes.views[i].confidence)continue;
                        plane=&planes.views[i];
                        if(auto r=reflectView();!r)return std::unexpected(r.error());
                    }
                    auto& layers=mirrors.layers;
                    localHits.emplace(layers.lightUnit,layers.color);
                    hitDepth.emplace(layers.depthUnit,layers.depth);
                    state.DepthMask(true);
                    state.DepthFunc(GL_LESS);
                    Toggle(GL_BLEND,false);
                }
                auto& sharedOwners=storage.sampleOwners;
                const auto typedDepth=[&](const InstanceGroup& g){
                    const auto& d=draws[g.index];
                    const auto& pipeline=d.resources->Material().Pipeline();
                    // These groups draw in their own pass. colorDraw skips
                    // them during both primary opaque submissions.
                    if(d.role->kind==SceneMaterialKind::Sky || d.role->kind==SceneMaterialKind::Helper ||
                       d.role->kind==SceneMaterialKind::PointLight)return true;
                    if(pipeline.Alpha()==AlphaMode::Opaque){
                        // During first-use realization the shading program
                        // can change. Replay only a stable vertex submission.
                        const auto& full=completeReceiver(d);
                        const auto* profile=profileFor(d,full);
                        if(!ShaderAccess::Submitted(full) || (profile && !ShaderAccess::Submitted(*profile)))return false;
                    }
                    return d.role->typedMaterial && d.role->kind==SceneMaterialKind::Lit &&
                        pipeline.Depth().write && pipeline.Depth().compare==DepthCompare::Less &&
                        !pipeline.Blend().enabled && d.lightmapFirst==-1;
                };
                const auto cutoutDepth=[&](const InstanceGroup& g){
                    const auto& d=draws[g.index];
                    if(g.count!=1 || !d.denseMask || !d.pixelOwner || !typedDepth(g))return false;
                    const auto* program=profileFor(d,completeReceiver(d));
                    return program && Location(*program,"geMaskFirst")>=0;
                };
                // Use the submitted cutout workload per pixel. A few
                // large meshes can cover more than many small groups.
                const auto denseCoverage=[&]{
                    std::uint64_t triangles=0;
                    for(const auto& g:maskedGroups){
                        if(!cutoutDepth(g))return false;
                        triangles+=draws[g.index].draw->submesh.elementCount/3;
                    }
                    return triangles>=std::uint64_t(target.Width)*target.Height;
                };
                // Only amortize a second full vertex submission on dense
                // unbaked views with expensive shading. Selection owns the
                // stencil while active. The scratch owner image is borrowed
                // only after the last reflected view and never reallocated.
                const bool pairedDepth=pass==RenderPass::Opaque && sceneReady && projectShadows &&
                    bulkMasks && hasDenseMasks && !maskedGroups.empty() && opaqueGroups.size()>=32 &&
                    lights && lights->records->packed.size()>=16 && !stencilSelected && !sharedSelection &&
                    !desc.highFidelity && !desc.directionalLightmap && !desc.irradianceField &&
                    !desc.reflectionVisibility && !probe && desc.fieldReceivers.empty() &&
                    !storage.compact && !storage.emission && !desc.previewBaseColor && desc.color.IsLinearHdr() &&
                    target.Depth==FramebufferFormat::Depth24Stencil8 && target.Samples==4 &&
                    target.Samples==sharedOwners.samples && target.Width<=sharedOwners.width &&
                    target.Height<=sharedOwners.height && sharedOwners.texture && sharedOwners.coverage.IsLinked() &&
                    (!planes.count || planes.projected) &&
                    denseCoverage() && std::ranges::all_of(opaqueGroups,typedDepth);
                // Piloting a camera or selecting a light may supply an entity
                // with no visible stencil samples. For stationary depth views
                // keep the same early depth and batches as the unselected view.
                // A real selection, hover or outstanding mask keeps its guards.
                const bool noStencilWork=!stencilSelected ||
                    (reflectionDepth && !desc.reflectionVisibility->pointOrigins.empty() &&
                     !selection && !sharedSelection && !stats.selectionActiveDraws &&
                     !stats.selectionSecondaryDraws && !stats.selectionHoverDraws);
                // The optional prepass writes the active view's actual multisampled depth.
                // A positive offset lets the ordinary LESS material pass win equal-depth ties
                // in its original submission order. Coverage-sensitive surfaces stay in color.
                auto& resident=storage.sceneResident;
                // Seven filtered SH layers make overdraw costly even with one light.
                // Use the same resident occluders and selection guards for both layouts.
                if(pass==RenderPass::Opaque && !pairedDepth && sceneReady &&
                   lights && (lights->records->packed.size()>=16 || desc.directionalLightmap) &&
                   (noStencilWork || (selection && desc.instancingEnabled)) &&
                    // A handful of foreground meshes can cover an entire
                    // projected receiver. Protect expensive sample shading
                    // even below the normal draw-count threshold.
                    (groups.size()>=32 || (atlas && !groups.empty())) && groups.size()<=SceneResident::maxRows){
                    auto& occluders=resident.occluders;
                    occluders.clear();
                    for(const auto& group:groups){
                        const auto& draw=draws[group.index];
                        const auto& material=draw.resources->Material();
                        if(group.count!=1 || !draw.sceneSlot || !draw.role->typedMaterial ||
                           draw.role->kind!=SceneMaterialKind::Lit || !material.Pipeline().Depth().write ||
                           material.Pipeline().Blend().enabled || !ShaderAccess::ProfileReceiver(*material.Program()))continue;
                        const auto& range=draw.sceneRange;
                        occluders.push_back({range.vao,range.type,material.Pipeline().Description().cull!=CullMode::None,
                            {draw.sceneSlot,0,GLuint(draw.draw->submesh.elementCount),0}});
                    }
                    if(!occluders.empty()){
                        if(!resident.occluder.IsLinked()){
                            auto linked=SceneShaders::Create(DepthRecipe());
                            if(!linked)return std::unexpected(SubmissionError{"scene depth prepass",linked.error()});
                            resident.occluder=std::move(*linked);
                        }
                        if(resident.depthVersion!=resident.rangeVersion || resident.previousDepthInputs!=occluders){
                            resident.previousDepthInputs=occluders;
                            std::sort(occluders.begin(),occluders.end(),[](const auto& a,const auto& b){
                                return std::tie(a.vao,a.indexType,a.cull)<std::tie(b.vao,b.indexType,b.cull);});
                            auto& commands=resident.depthDraws;commands.clear();
                            resident.depthBatches.clear();resident.depthTriangles=0;
                            for(std::size_t first=0;first<occluders.size();){
                                const auto& p=occluders[first];auto end=first+1;
                                while(end<occluders.size() && occluders[end].vao==p.vao &&
                                      occluders[end].indexType==p.indexType && occluders[end].cull==p.cull)++end;
                                if(occluders.size()<256 || end>first+1 || p.seed.count>=3*512){
                                    resident.depthBatches.push_back({p.vao,p.indexType,p.cull,commands.size(),end-first});
                                    for(auto i=first;i<end;++i){
                                        const auto slot=occluders[i].seed.slot;
                                        const auto& range=resident.rows[slot].range;
                                        commands.push_back({range[1],1,range[0],std::bit_cast<GLint>(range[2]),slot<<6});
                                        resident.depthTriangles+=range[1]/3;
                                    }
                                }
                                first=end;
                            }
                            if(!resident.depthCommands)glCreateBuffers(1,&resident.depthCommands);
                            if(commands.size()>resident.depthSlots){
                                const auto needed=std::bit_ceil(commands.size());
                                if(!resident.depthCommandStorage.Resize(GpuMemoryKind::Submission,needed*sizeof(GeometryArena::Command)))
                                    return Error("GPU memory budget exceeded allocating depth commands",Code::Allocation);
                                resident.depthSlots=needed;
                                glNamedBufferData(resident.depthCommands,GLsizeiptr(resident.depthSlots*sizeof(GeometryArena::Command)),nullptr,GL_DYNAMIC_DRAW);
                            }
                            if(!commands.empty())glNamedBufferSubData(resident.depthCommands,0,GLsizeiptr(commands.size()*sizeof(GeometryArena::Command)),commands.data());
                            if(glGetError()!=GL_NO_ERROR){resident.depthSlots=resident.depthVersion=0;return Error("depth prepass command upload",Code::Driver);}
                            resident.depthVersion=resident.rangeVersion;
                        }
                        resident.prepassTriangles+=resident.depthTriangles;
                        GLint previous{};glGetIntegerv(GL_DRAW_INDIRECT_BUFFER_BINDING,&previous);
                        glBindBuffer(GL_DRAW_INDIRECT_BUFFER,resident.depthCommands);
                        BindProgram(resident.occluder);
                        state.ColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
                        // Only the winning material sample may stamp visible selection.
                        if(sharedSelection)Toggle(GL_STENCIL_TEST,false);
                        Toggle(GL_POLYGON_OFFSET_FILL,true);glPolygonOffset(1.f,4.f);
                        for(const auto& batch:resident.depthBatches){
                            state.VertexArray(batch.vao);Toggle(GL_CULL_FACE,batch.cull);
                            glMultiDrawElementsIndirect(GL_TRIANGLES,batch.type,reinterpret_cast<const void*>(batch.first*sizeof(GeometryArena::Command)),GLsizei(batch.count),0);
                            ++resident.prepassDraws;++stats.submittedDrawCalls;
                            PassTiming::Submitted(batch.count,1);
                        }
                        stats.submittedTriangles+=resident.prepassTriangles;
                        glBindBuffer(GL_DRAW_INDIRECT_BUFFER,GLuint(previous));
                        Toggle(GL_POLYGON_OFFSET_FILL,false);
                        state.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                    }
                }
                if(pass==RenderPass::Opaque && sceneReady)resident.BeginFragmentCount();

                // Retain the ordinary path for small passes. Render plans and all individual bounds stay authoritative.
                auto& commands=storage.indirectCommands;
                auto& batches=storage.indirectBatches;
                commands.clear();batches.clear();
                const bool batchSelected=selection && pass==RenderPass::Opaque && sceneReady &&
                    lights && lights->records->packed.size()>=16;
                if(groups.size()>=32 && groups.size()<=8192 && (noStencilWork || batchSelected) && desc.instancingEnabled) {
                    for(std::size_t i=0;i<groups.size();) {
                        const auto& first=draws[groups[i].index];
                        if(groups[i].count!=1 || first.role->kind!=SceneMaterialKind::Lit || first.planarReceiver){++i;continue;}
                        const auto range=GeometryArena::Resolve(*first.resources->Mesh().Get());
                        if(!range.vao){++i;continue;}
                        const auto& material=first.resources->Material();
                        const auto& program=completeReceiver(first);
                        const auto* profile=projectShadows && !(pass==RenderPass::Masked && first.lightmapFirst==-1)
                            ?profileFor(first,program):nullptr;
                        if((profile&&(!ShaderAccess::Submitted(*profile)||!ShaderAccess::Submitted(program))) ||
                           Location(profile&&useProfile(first)?*profile:program,"u_EntityID")>=0){++i;continue;}
                        const bool scenePackets=sceneReady && first.sceneSlot && Location(profile&&useProfile(first)?*profile:program,"geSceneDraw")>=0;
                        if((first.lightmapFirst<=-2 || first.pixelOwner) && !scenePackets){++i;continue;}
                        const auto start=commands.size();
                        for(std::size_t j=i;j<groups.size();++j) {
                            const auto& d=draws[groups[j].index];
                            // One indirect call shares the first draw's visible stencil reference.
                            if(sharedSelection && (d.selectionClass!=first.selectionClass ||
                               (stencilOwners && d.outlineOwner!=first.outlineOwner)))break;
                            // Keep the receiver, address domain, stencil and
                            // material state fixed. Only an object-table draw can
                            // carry a different lightmap or cutout base.
                            if(d.lightmapFirst!=first.lightmapFirst &&
                               (!scenePackets || (d.lightmapFirst<0)!=(first.lightmapFirst<0) ||
                                d.lightmapFirst==-1 || first.lightmapFirst==-1 || supplemental(first)!=supplemental(d) ||
                                &completeReceiver(d)!=&program))break;
                            if((indexedSun || indexedPoints) && d.responseUV!=first.responseUV)break;
                            if(d.planarReceiver || d.denseMask!=first.denseMask || bool(d.pixelOwner)!=bool(first.pixelOwner) ||
                               d.lightmapCells!=first.lightmapCells || groups[j].count!=1 ||
                               (scenePackets ? (!d.sceneSlot || !SamePacketState(first,d)) :
                                (!SameSurfaceState(first,d) || materialBatch->offsets[d.draw->resources]!=materialBatch->offsets[first.draw->resources])))break;
                            const auto current=j==i?range:GeometryArena::Resolve(*d.resources->Mesh().Get());
                            if(current.vao!=range.vao || current.type!=range.type)break;
                            const auto& sub=d.draw->submesh;
                            commands.push_back({static_cast<GLuint>(sub.elementCount),1,
                                current.firstIndex+static_cast<GLuint>(sub.firstElement),current.baseVertex,scenePackets?(d.sceneSlot<<6):0u});
                        }
                        const auto count=commands.size()-start;
                        if(count>=2)batches.push_back({i,start,count,range,scenePackets});
                        else commands.resize(start);
                        i+=(std::max)(count,std::size_t{1});
                    }
                }
                GLint previousIndirect{};
                struct IndirectBinding {
                    bool used{};GLint& previous;
                    ~IndirectBinding(){if(used)glBindBuffer(GL_DRAW_INDIRECT_BUFFER,static_cast<GLuint>(previous));}
                } restoreIndirect{!batches.empty(),previousIndirect};
                if(!batches.empty()) {
                    glGetIntegerv(GL_DRAW_INDIRECT_BUFFER_BINDING,&previousIndirect);
                    if(!storage.surfaceIndirect)glCreateBuffers(1,&storage.surfaceIndirect);
                    const auto bytes=commands.size()*sizeof(GeometryArena::Command);
                    if(storage.surfaceCommandStorage.Bytes()!=bytes && !storage.surfaceCommandStorage.Resize(GpuMemoryKind::Submission,bytes))
                        return Error("GPU memory budget exceeded allocating indirect surface commands",Code::Allocation);
                    glNamedBufferData(storage.surfaceIndirect,commands.size()*sizeof(GeometryArena::Command),commands.data(),GL_STREAM_DRAW);
                    glBindBuffer(GL_DRAW_INDIRECT_BUFFER,storage.surfaceIndirect);
                }
                const auto submit=[&](std::size_t first,std::size_t end,std::size_t& next,Coverage mode)
                    ->std::expected<void,SubmissionError>{
                    coverageMode=mode;
                    for(auto i=first;i<end;){
                        activeBatch=next<batches.size()&&batches[next].first==i?&batches[next++]:nullptr;
                        if(planes.count && (plane=planes.Find(groups[i].index))){
                            if(plane->slot>=0){
                                if(auto r=colorDraw(groups[i],pass);!r)return r;
                                plane=nullptr;
                            }else if(!shadeVisible){
                                // An unstored view must be rendered once, in order,
                                // while its receiver can still win ordinary LESS.
                                // Its cutouts also borrow the ownership image.
                                const auto scene=FramebufferDetail::Backend::Name(desc.color.Buffer());
                                if(depthOnly)glNamedFramebufferDrawBuffer(scene,GL_COLOR_ATTACHMENT0);
                                auto reflected=reflectView();
                                if(depthOnly)glNamedFramebufferDrawBuffer(scene,GL_NONE);
                                if(!reflected)return reflected;
                            }else plane=nullptr;
                        }else if(auto result=colorDraw(groups[i],pass);!result)return result;
                        i+=activeBatch?activeBatch->count:1;
                    }
                    activeBatch=nullptr;
                    coverageMode=Coverage::Direct;
                    return {};
                };
                if(pairedDepth){
                    // Do not substitute a different depth vertex program.
                    // Reuse identical transforms, grouping and culling for
                    // both draws, with no fragment colour during depth.
                    const auto scene=FramebufferDetail::Backend::Name(desc.color.Buffer());
                    constexpr GLint zeroValue=0;
                    state.StencilMask(1u);
                    glClearBufferiv(GL_STENCIL,0,&zeroValue);
                    const auto primary=[&]() ->std::expected<void,SubmissionError>{
                        glNamedFramebufferDrawBuffer(scene,GL_NONE);
                        depthOnly=true;
                        std::size_t cursor=0;
                        auto result=submit(0,groups.size(),cursor,Coverage::Direct);
                        depthOnly=false;
                        glNamedFramebufferDrawBuffer(scene,GL_COLOR_ATTACHMENT0);
                        Toggle(GL_STENCIL_TEST,false);
                        if(!result)return result;

                        // Finish all depth and cutout ownership before the
                        // expensive opaque material and lighting evaluation.
                        compactCoverage=&sharedOwners.coverage;
                        previousSurface=nullptr;
                        result=sharedOwners.Run(scene,true,[&](Coverage mode)->std::expected<void,SubmissionError>{
                            coverageMode=mode;
                            for(auto g:maskedGroups)if(auto r=colorDraw(g,RenderPass::Masked);!r)return r;
                            return {};
                        },Coverage::Record);
                        compactCoverage=nullptr;
                        previousSurface=nullptr;
                        coverageMode=Coverage::Direct;
                        if(!result)return result;
                        recordedMasks=true;
                        cursor=0;
                        shadeVisible=true;
                        result=submit(0,groups.size(),cursor,Coverage::Direct);
                        shadeVisible=false;
                        return result;
                    };
                    auto result=primary();
                    Toggle(GL_STENCIL_TEST,false);
                    state.StencilMask(1u);
                    glClearBufferiv(GL_STENCIL,0,&zeroValue);
                    state.StencilMask(255u);
                    state.DepthMask(true);
                    state.DepthFunc(GL_LESS);
                    if(!result)return std::unexpected(result.error());
                }else if(canReplay && storage.compact){
                    auto& compact=*storage.compact;
                    const auto fbo=FramebufferDetail::Backend::Name(desc.color.Buffer());
                    Storage::EmissiveReplay::Pass restoreImages(fbo);
                    if(!compact.Attach(fbo,pass==RenderPass::Opaque))
                        return Error("compact visibility target",Code::Driver);
                    std::size_t cursor=0;
                    if(auto result=submit(0,groups.size(),cursor,Coverage::Direct);!result)
                        return std::unexpected(result.error());
                    if(pass==RenderPass::Masked){
                        glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,0,0);
                        glNamedFramebufferDrawBuffer(fbo,GL_NONE);
                        FieldBinding table(2,compact.table),buckets(3,compact.buckets);
                        std::optional<FieldBinding> incident,probes,reflectedBatches;
                        if(compact.incident)incident.emplace(6,compact.incident);
                        if(compact.local){
                            probes.emplace(4,compact.local->regions);
                            reflectedBatches.emplace(5,compact.local->batches);
                        }
                        OpeningTrace::Scope timer{"compact-dispatch"};
                        compact.Evaluate(FramebufferDetail::Backend::Color(desc.color.Buffer()));
                        if(glGetError()!=GL_NO_ERROR)return Error("compact evaluation",Code::Driver);
                    }
                }else if(storage.emission && !groups.empty()){
                    auto& replay=*storage.emission;
                    const auto fbo=FramebufferDetail::Backend::Name(desc.color.Buffer());
                    const auto color=FramebufferDetail::Backend::Color(desc.color.Buffer());
                    Storage::EmissiveReplay::Pass restoreImages(fbo);
                    if(!replay.Record(fbo))return Error("emissive sample ownership",Code::Driver);
                    // The original order, LESS test, coverage and stencil
                    // operations establish the winner, including depth ties.
                    materialTile=-1;
                    std::size_t cursor=0;
                    if(auto recorded=submit(0,groups.size(),cursor,Coverage::Direct);!recorded)
                        return std::unexpected(recorded.error());
                    glNamedFramebufferTexture(fbo,GL_COLOR_ATTACHMENT1,0,0);
                    glNamedFramebufferDrawBuffer(fbo,GL_NONE);
                    for(unsigned x=0;x<target.Width;x+=replay.span){
                        replay.Start();
                        materialTile=int(x+1);
                        cursor=0;
                        previousSurface=nullptr;
                        const auto extent=std::min(replay.span,target.Width-x);
                        state.Scissor(GLint(x),0,extent,target.Height);
                        Toggle(GL_SCISSOR_TEST,true);
                        auto submitted=submit(0,groups.size(),cursor,Coverage::Direct);
                        Toggle(GL_SCISSOR_TEST,false);
                        state.Scissor(0,0,target.Width,target.Height);
                        if(!submitted)return std::unexpected(submitted.error());
                        replay.Shade(color,x,extent);
                        if(glGetError()!=GL_NO_ERROR)return Error("emissive sample shading",Code::Driver);
                    }
                    materialTile=0;
                }else{
                    auto& owners=storage.sampleOwners;
                    bool independent=false;
                    const auto eligible=[&](const InstanceGroup& group,bool includeOrdinary){
                        const auto& d=draws[group.index];
                        if(independent && !d.denseMask)return false;
                        if(d.lightmapFirst>-2 && !(includeOrdinary && d.pixelOwner && (independent || d.sceneSlot)))return false;
                        const auto& pipeline=d.resources->Material().Pipeline();
                        if(group.count!=1 || !pipeline.Depth().write ||
                           pipeline.Depth().compare!=DepthCompare::Less || pipeline.Blend().enabled)return false;
                        const auto* profile=profileFor(d,completeReceiver(d));
                        return profile && (d.lightmapFirst<=-2 || Location(*profile,"geMaskFirst")>=0);
                    };
                    // The side profile has its own lighting and frequency
                    // contract. Ordinary UV replay uses the complete receiver,
                    // including finite lights, regardless of side eligibility.
                    const auto bakedMask=[&](const InstanceGroup& group){return eligible(group,false);};
                    bool split=false;
                    if(pass==RenderPass::Masked){
                        const bool baked=(profileView || sparseSun) && desc.highFidelity && target.Samples>1 &&
                            // A turn may leave one costly cutout filling the viewport.
                            // Size the shared service from the compatible scene, then
                            // check the current program and raster state per group.
                            ((compactMasks && sceneReady && sideRanges>=8) ?
                                std::ranges::any_of(groups,bakedMask) : std::ranges::count_if(groups,bakedMask)>=8);
                        independent=!baked && hasDenseMasks && std::ranges::any_of(groups,[&](const InstanceGroup& g){
                            const auto& d=draws[g.index];
                            if(g.count!=1 || !d.denseMask)return false;
                            if(!probe && desc.fieldReceivers.empty())return true;
                            const auto* profile=profileFor(d,completeReceiver(d));
                            return profile && Location(*profile,"geMaskFirst")>=0;
                        });
                        if(baked || independent){
                            auto ready=owners.Prepare(target.Width,target.Height,target.Samples,independent);
                            if(!ready)return std::unexpected(ready.error());
                            split=*ready;
                            // Only typed UV cutouts share the compact vertex and material
                            // layout. Keep the complete receiver for any mixed mapping.
                            const auto compatible=[&](const InstanceGroup& group){
                                if(!bakedMask(group))return true;
                                const auto& d=draws[group.index];
                                const auto offset=materialBatch->offsets[d.draw->resources];
                                return d.role->typedMaterial && materialBatch->words[std::size_t(offset)*4+8]==0;
                            };
                            if(split && (independent || (compactMasks && sceneReady && std::ranges::all_of(groups,compatible)))){
                                if(independent && !probe && desc.fieldReceivers.empty()){
                                    for(const auto& group:groups){
                                        const auto& d=draws[group.index];
                                        auto& replay=owners.forward[d.extendedMask];
                                        if(!d.denseMask || group.count!=1 || replay.IsLinked())continue;
                                        auto linked=SceneShaders::Create(SceneShaders::MaskReplay(d.extendedMask));
                                        if(!linked)return std::unexpected(SubmissionError{"forward mask replay",linked.error()});
                                        replay=std::move(*linked);
                                    }
                                }
                                if(!owners.coverage.IsLinked()){
                                    auto linked=SceneShaders::Create(VisibilityRecipe(VisibilityRaster::MaskOwners));
                                    if(!linked)return std::unexpected(SubmissionError{"masked sample coverage",linked.error()});
                                    owners.coverage=std::move(*linked);
                                }
                                compactCoverage=&owners.coverage;
                            }
                        }else if((!hasDenseMasks && (!desc.highFidelity || desc.highFidelity->sides.empty())) || target.Samples<=1)
                            owners.Clear();
                    }
                    std::size_t next=0;
                    bool clear=true;
                    for(std::size_t i=0;i<groups.size();){
                        const bool record=split && eligible(groups[i],compactCoverage!=nullptr);
                        auto end=i+1;
                        while(end<groups.size() && (!split || eligible(groups[end],compactCoverage!=nullptr)==record))++end;
                        if(record){
                            // Draw consecutive compatible groups in original order. The
                            // same depth, stencil, sample interpolation and alpha test
                            // determine the unique nonzero owner, including depth ties.
                            const GLuint scene=FramebufferDetail::Backend::Name(desc.color.Buffer());
                            auto cursor=next;
                            auto& index=mirrors.replayIndex;
                            bool reuse=false;
                            if(bulkMasks && independent && i==0 && end==indices.size() && end==groups.size()){
                                auto ready=index.Prepare(nextProjected-HighFidelityLighting::MaskAddress,count,storage.materialLimit);
                                if(!ready)return std::unexpected(ready.error());
                                if(*ready){
                                    index.Select({draws.get(),count},indices,true);
                                    reuse=index.active;
                                }
                            }
                            auto result=owners.Run(scene,clear,[&](Coverage mode)->std::expected<void,SubmissionError>{
                                if(!reuse || mode!=Coverage::Shade)
                                    return submit(i,end,mode==Coverage::Record?cursor:next,mode);
                                Storage::ProjectedReplay::Scope scope;
                                if(auto r=index.Compact({0,0,target.Width,target.Height});!r)return r;
                                primaryIndex=true;
                                auto result=submit(i,end,next,mode);
                                primaryIndex=false;
                                return result;
                            },recordedMasks?Coverage::Shade:Coverage::Direct);
                            index.active=false;
                            if(!result)return std::unexpected(result.error());
                            clear=false;
                            auto& reported=sparseSun ? owners.reportedSunReplay : owners.reportedReplay;
                            if(compactCoverage && !reported){
                                const auto ordinary=std::count_if(groups.begin()+i,groups.begin()+end,
                                    [&](const auto& group){return draws[group.index].pixelOwner!=0;});
                                if(ordinary){
                                    reported=true;
                                    if(auto& log=Log::GetCoreLogger())log->info(
                                        "Compact masked replay active {}x{} {}x, {} ordinary UV groups{}",
                                        target.Width,target.Height,target.Samples,ordinary,
                                        independent ? ", independent coverage" : sparseSun ? ", finite sun" : "");
                                }
                            }
                        }else if(auto result=submit(i,end,next,Coverage::Direct);!result)return std::unexpected(result.error());
                        i=end;
                    }
                }
                if(pass==RenderPass::Opaque){
                    storage.sceneResident.EndFragmentCount();
                    if(auto r=resolveGloss(FramebufferDetail::Backend::Color(desc.color.Buffer()));!r)
                        return std::unexpected(r.error());
                }

            } else for(auto index:indices)
                if(auto result=colorDraw({index},pass);!result) return std::unexpected(result.error());
            if (pass==RenderPass::Debug && !frame.DebugLines().empty())
            {
                // Diagnostic lines have no entity selection class. Do not inherit
                // the final helper's stencil reference when drawing these overlays.
                Toggle(GL_STENCIL_TEST,false);
                BindProgram(storage.debug);
                SetUniform(storage.debug,"u_viewProjection",rasterProjection*camera.view);
                State::Get().VertexArray(storage.debugVao);
                State::Get().DepthMask(GL_FALSE); State::Get().DepthFunc(GL_LEQUAL);
                State::Get().LineWidth(1.f);
                Toggle(GL_CULL_FACE,false); Toggle(GL_LINE_SMOOTH,false); Toggle(GL_BLEND,true);
                State::Get().BlendEquation(GL_FUNC_ADD,GL_FUNC_ADD);
                State::Get().BlendFunction(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
                // Contiguous depth runs preserve caller order and alpha composition.
                const auto lines=frame.DebugLines();
                for (std::size_t first=0;first<lines.size();) {
                    auto end=first+1;
                    while (end<lines.size() && lines[end].depth==lines[first].depth) ++end;
                    Toggle(GL_DEPTH_TEST,lines[first].depth==DebugDepth::Tested);
                    glDrawArrays(GL_LINES,static_cast<GLint>(first*2),static_cast<GLsizei>((end-first)*2));
                    stats.helperDraws+=end-first; ++stats.submittedDrawCalls; ++stats.submittedInstances;
                    PassTiming::Submitted(end-first,1);
                    first=end;
                }
            }
            if(pass==RenderPass::Debug && desc.depthLines){
                if(!frame.DebugLines().empty())return Error("competing debug batches",Code::InvalidDraw);
                if(auto result=storage.DrawRetainedDepthLines(*desc.depthLines,camera,stats);!result)
                    return std::unexpected(result.error());
            }
            timing.Complete();
        }
        // Selection may now reuse the same SSBO binding for its owner lookup.
        sunBounds.reset();
        if(stats.selectionRegion.width && stats.selectionRegion.height) {
            PassTiming::Scope total(RenderPass::SelectionTotal);
            const auto whole=stats.selectionRegion;
            auto& scratch=*history.scratch;
            const bool split=selectionRows<whole.height;
            for(unsigned y=0,end=0;y<whole.height;y=end) {
            const auto low=y>selectionHalo?y-selectionHalo:0;
            const auto high=std::min(whole.height,low+selectionRows);
            end=high==whole.height?high:high-selectionHalo;
            const PassViewport region{whole.x,whole.y+low,whole.width,high-low};
            // Measured small selections cost less than dispatching the occupancy
            // reduction. This threshold changes work only, never coverage.
            const bool useOccupiedTiles=std::uint64_t(region.width)*region.height>=128*128;
            const auto& target=desc.color.Description().Storage;
            auto& edge=history.ownerEdges;
            const bool canRetainCoverage=sharedSelection && usePickOwners && desc.solidPickOcclusion && desc.selectedOwnersRevision;
            using OwnerSource=SelectionOwnerEdges::Source;
            const auto source=usePickOwners?OwnerSource::Picking:
                stencilOwners?OwnerSource::VisibleStencil:OwnerSource::SelectedGeometry;
            const bool sameOwners=!split && distinctOwners && edge.valid && desc.selectedOwnersRevision &&
                edge.source==source && edge.revision==desc.selectedOwnersRevision &&
                edge.primary==desc.selectedEntity && edge.hover==desc.hoveredEntity &&
                edge.colorStorage==desc.color.Buffer().StorageIdentity() && edge.scale==desc.selectionPixelsPerDip &&
                edge.region.x==region.x && edge.region.y==region.y &&
                edge.region.width==region.width && edge.region.height==region.height;
            // A valid solid picking image covers every depth writer, camera and
            // alpha input in this view. Each scratch retains only its last write.
            const SelectionScratch::CoverageKey coverageKey{desc.color.Buffer().StorageIdentity(),
                desc.selectedOwnersRevision,history.pickGeneration,desc.selectedEntity,desc.hoveredEntity,
                {region.x,region.y,region.width,region.height},desc.selectionPixelsPerDip,multiSelection};
            const bool reuseCoverage=!split && canRetainCoverage && scratch.coverageKey==coverageKey &&
                (!distinctOwners || (usePickOwners && sameOwners && edge.pickGeneration==history.pickGeneration));
            const auto selectionPass=[&](RenderPass pass) {
                auto contract=DescribePass(pass,desc);
                if(pass==RenderPass::SelectionMask)contract.depthTest=false;
                contract.scissor=true;contract.viewport=region;
                // One logical pass per stage in the bounded frame trace. Timings
                // and actual draw/pass counts include all physical bands.
                if(!y){auto logical=contract;logical.viewport=whole;stats.trace.Pass(logical);}
                ++stats.selectionPasses;Apply(contract);
            };
            if(!reuseCoverage){
                PassTiming::Scope timing(RenderPass::SelectionDepth);
                scratch.coverageKey.reset();
                selectionPass(RenderPass::SelectionDepth);
                state.Scissor(0,0,region.width,region.height);
                glBlitNamedFramebuffer(FramebufferDetail::Backend::Name(desc.color.Buffer()),scratch.depthFbo,
                    region.x,region.y,region.x+region.width,region.y+region.height,
                    0,0,region.width,region.height,GL_DEPTH_BUFFER_BIT|(sharedSelection?GL_STENCIL_BUFFER_BIT:0),GL_NEAREST);
                timing.Complete();
            }
            if(!sharedSelection) {
                PassTiming::Scope timing(RenderPass::SelectionMask);
                selectionPass(RenderPass::SelectionMask);
                state.Framebuffer(GL_FRAMEBUFFER,scratch.projection->fbo);
                // Translate the original viewport into the tile; identical clip
                // coordinates and sample locations consume the exact frame pose.
                state.Viewport(-GLint(region.x),-GLint(region.y),target.Width,target.Height);
                state.Scissor(0,0,region.width,region.height);
                // Reversed sample depths lie in [0,1]. A negative lane is uncovered.
                constexpr GLfloat clear[]{-1.f,-1.f,0,0};glClearNamedFramebufferfv(scratch.projection->fbo,GL_COLOR,0,clear);
                // MAX preserves the selected/hover unions and nearest reversed
                // depth through overlaps, without another texture or depth write.
                Toggle(GL_BLEND,true);state.BlendEquation(GL_MAX,GL_MAX);
                state.BlendFunction(GL_ONE,GL_ONE,GL_ONE,GL_ONE);
                BindProgram(selection->mask);
                for(auto i:mainVisible) {
                    const auto& draw=draws[i];
                    if(!desc.SelectionClass(draw.draw->entity) || draw.role->kind==SceneMaterialKind::Sky) continue;
                    if(multiSelection) SetUniform(selection->mask,"hoverCoverage",desc.SelectionClass(draw.draw->entity)==3);
                    if(auto covered=coverage(draw,selection->mask,true);!covered) return std::unexpected(covered.error());
                    Toggle(GL_CULL_FACE,draw.resources->Material().Pipeline().Description().cull!=CullMode::None);
                    if(auto result=Draw(draw,selection->mask,{i},stats);!result) return std::unexpected(result.error());
                    ++stats.selectionDrawCalls;
                }
                timing.Complete();
            }
            if(!reuseCoverage){
                PassTiming::Scope timing(RenderPass::SelectionResolve);
                selectionPass(RenderPass::SelectionResolve);state.Scissor(0,0,region.width,region.height);
                {
                    state.Framebuffer(GL_FRAMEBUFFER,scratch.resolvedFbo);
                    state.Viewport(0,0,region.width,region.height);
                    BindProgram(selection->resolve);const auto& shader=selection->resolve;
                    const auto textureTarget=scratch.samples>1?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D;
                    state.Texture(0,textureTarget,sharedSelection?scratch.stencil:scratch.projection->mask);state.Sampler(0,0);
                    if(sharedSelection) {
                        state.Texture(1,textureTarget,scratch.depth);state.Sampler(1,0);
                        SetUniform(shader,"selectedStencil",0);SetUniform(shader,"selectedDepth",1);
                        if(multiSelection)SetUniform(shader,"resolveOwners",stencilOwners);
                    } else {
                        state.Texture(1,textureTarget,scratch.depth);state.Sampler(1,0);
                        SetUniform(shader,"selectedSamples",0);SetUniform(shader,"selectedDepth",1);
                    }
                    SetUniform(shader,"sampleCount",int(scratch.samples));
                    state.VertexArray(scratch.vao);glDrawArrays(GL_TRIANGLES,0,3);
                    ++stats.selectionDrawCalls;++stats.submittedDrawCalls;++stats.submittedInstances;++stats.submittedTriangles;PassTiming::Submitted(1,1);
                }
                const FrameBuffer* ownerIds=nullptr;
                bool writeEdges=false;
                if(distinctOwners){
                    bool dirty=!sameOwners;
                    if(usePickOwners)dirty|=edge.pickGeneration!=history.pickGeneration;
                    else {
                        auto key=CaptureInputs(RenderPass::SelectionMask,frame,desc,draws.get(),*visibility,
                                               storage.spotTarget,mainVisible,rasterProjection,std::move(edge.workInputs));
                        if(!key)return std::unexpected(key.error());
                        dirty|=edge.sceneInputs.Changes(*key)!=PassDirtyReason::None;
                        edge.workInputs=std::move(edge.sceneInputs);edge.sceneInputs=std::move(*key);
                    }
                    if(dirty){
                        edge.valid=false;
                        if(usePickOwners){
                            ownerIds=&desc.picking.Buffer();
                            try {edge.owners.assign(size_t(largestSelectedPixel)+1,0);}
                            catch(const std::bad_alloc&){return Error("selection owner lookup",Code::Allocation);}
                            for(auto i:mainVisible)if(draws[i].outlineOwner)
                                edge.owners[draws[i].pixel]=draws[i].outlineOwner;
                            auto uploaded=edge.lookup.Update(std::as_bytes(std::span(edge.owners)),GL_DYNAMIC_DRAW);
                            if(!uploaded)return std::unexpected(uploaded.error());
                        }else if(!stencilOwners){
                            // Blending, mixed batches and larger owner IDs require exact selected geometry.
                            ownerIds=&edge.fallbackIds;
                            state.Framebuffer(GL_FRAMEBUFFER,FramebufferDetail::Backend::Name(*ownerIds));
                            state.Viewport(-GLint(region.x),-GLint(region.y),target.Width,target.Height);
                            state.Scissor(0,0,region.width,region.height);
                            Toggle(GL_BLEND,false);Toggle(GL_STENCIL_TEST,false);Toggle(GL_DEPTH_TEST,true);
                            state.DepthMask(GL_TRUE);state.DepthFunc(GL_LESS);
                            constexpr GLint none=0;constexpr GLfloat farDepth=1.f;
                            glClearBufferiv(GL_COLOR,0,&none);glClearBufferfv(GL_DEPTH,0,&farDepth);
                            BindProgram(storage.ownerRaster);
                            auto stamp=[&](InstanceGroup group)->std::expected<void,SubmissionError>{
                                const auto& d=draws[group.index];
                                if(!d.outlineOwner || d.role->kind==SceneMaterialKind::Sky)return {};
                                if(auto ready=coverage(d,storage.ownerRaster,true);!ready)return ready;
                                Toggle(GL_CULL_FACE,d.resources->Material().Pipeline().Description().cull!=CullMode::None);
                                if(auto draw=Draw(d,storage.ownerRaster,group,stats,true);!draw)return draw;
                                ++stats.selectionDrawCalls;return {};
                            };
                            if(stencilSelected){
                                for(auto groups:{opaqueGroups,maskedGroups})for(auto group:groups)
                                    if(auto drawn=stamp(group);!drawn)return std::unexpected(drawn.error());
                                for(auto i:transparent)if(auto drawn=stamp({i});!drawn)return std::unexpected(drawn.error());
                                for(auto i:mainVisible)if(draws[i].role->kind==SceneMaterialKind::Helper || draws[i].role->kind==SceneMaterialKind::PointLight)
                                    if(auto drawn=stamp({i});!drawn)return std::unexpected(drawn.error());
                            }else for(auto i:mainVisible)
                                if(auto drawn=stamp({i});!drawn)return std::unexpected(drawn.error());
                        }
                        writeEdges=true;
                        edge.region=region;edge.scale=desc.selectionPixelsPerDip;edge.revision=desc.selectedOwnersRevision;
                        edge.colorStorage=desc.color.Buffer().StorageIdentity();
                        edge.primary=desc.selectedEntity;edge.hover=desc.hoveredEntity;
                        edge.pickGeneration=history.pickGeneration;edge.source=source;edge.valid=!split;
                    }
                }
                if(useOccupiedTiles || writeEdges){
                    const auto& tiles=storage.selectionTiles;
                    BindProgram(tiles);
                    state.Texture(0,GL_TEXTURE_2D,scratch.resolved);state.Sampler(0,0);
                    glUniform2i(Location(tiles,"regionSize"),region.width,region.height);
                    SetUniform(tiles,"writeOwnerEdges",writeEdges);
                    RenderBackend::UploadBindings::Binding previous{};
                    if(writeEdges){
                        if(usePickOwners){
                            previous=RenderBackend::UploadBindings::Capture(GL_SHADER_STORAGE_BUFFER_BINDING,GL_SHADER_STORAGE_BUFFER_START,GL_SHADER_STORAGE_BUFFER_SIZE,5);
                            glBindBufferBase(GL_SHADER_STORAGE_BUFFER,5,edge.lookup.Name());
                        }
                        if(ownerIds){state.Texture(1,GL_TEXTURE_2D,FramebufferDetail::Backend::Color(*ownerIds));state.Sampler(1,0);}
                        SetUniform(tiles,"lookupSize",stencilOwners?-1:usePickOwners?int(edge.owners.size()):0);
                        glUniform2i(Location(tiles,"imageOrigin"),usePickOwners?region.x:0,usePickOwners?region.y:0);
                        glUniform2f(Location(tiles,"pixelsPerDip"),desc.selectionPixelsPerDip.x,desc.selectionPixelsPerDip.y);
                        glBindImageTexture(1,FramebufferDetail::Backend::Color(edge.edges),0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA8);
                    }
                    glBindImageTexture(0,scratch.occupiedTiles,0,GL_FALSE,0,GL_WRITE_ONLY,GL_R8UI);
                    glDispatchCompute((region.width+7)/8,(region.height+7)/8,1);
                    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
                    glBindImageTexture(0,0,0,GL_FALSE,0,GL_WRITE_ONLY,GL_R8UI);
                    if(writeEdges){
                        glBindImageTexture(1,0,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA8);
                        if(usePickOwners)RenderBackend::UploadBindings::Restore(GL_SHADER_STORAGE_BUFFER,5,previous);
                    }
                }
                if(canRetainCoverage && !split)scratch.coverageKey=coverageKey;
                timing.Complete();
            }
            {
                PassTiming::Scope timing(RenderPass::SelectionComposite);
                selectionPass(RenderPass::SelectionComposite);
                state.Framebuffer(GL_FRAMEBUFFER,FramebufferDetail::Backend::Name(needInk?desc.color.OverlayBuffer():desc.color.Buffer()));
                state.Viewport(region.x,region.y,region.width,region.height);
                // Neighbourhoods overlap, writes never do.
                state.Scissor(whole.x,whole.y+y,whole.width,end-y);
                BindProgram(selection->composite);const auto& shader=selection->composite;
                state.Texture(0,GL_TEXTURE_2D,scratch.resolved);state.Sampler(0,0);
                state.Texture(1,scratch.samples>1?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D,scratch.depth);state.Sampler(1,0);
                state.Texture(3,GL_TEXTURE_2D,scratch.occupiedTiles);state.Sampler(3,0);
                SetUniform(shader,"occupiedTiles",3);
                SetUniform(shader,"useOccupiedTiles",int(useOccupiedTiles));
                if(multiSelection){
                    SetUniform(shader,"selectionLayers",distinctOwners?2:int(stats.selectionSecondaryDraws!=0));
                    if(distinctOwners){
                        state.Texture(4,GL_TEXTURE_2D,FramebufferDetail::Backend::Color(history.ownerEdges.edges));
                        state.Sampler(4,0);
                    }
                }
                SetUniform(shader,"selectedMask",0);SetUniform(shader,"sceneDepth",1);
                if(!sharedSelection) {
                    state.Texture(2,scratch.samples>1?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D,scratch.projection->mask);state.Sampler(2,0);
                    SetUniform(shader,"selectedSamples",2);
                }
                if(sharedSelection && multiSelection) {
                    state.Texture(2,scratch.samples>1?GL_TEXTURE_2D_MULTISAMPLE:GL_TEXTURE_2D,scratch.stencil);state.Sampler(2,0);
                    SetUniform(shader,"selectedStencil",2);
                }
                glUniform2i(Location(shader,"regionOrigin"),region.x,region.y);
                glUniform2i(Location(shader,"regionSize"),region.width,region.height);
                glUniform2f(Location(shader,"pixelsPerDip"),desc.selectionPixelsPerDip.x,desc.selectionPixelsPerDip.y);
                state.VertexArray(scratch.vao);
                state.BlendEquation(GL_FUNC_ADD,GL_FUNC_ADD);
                state.BlendFunction(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,needInk?GL_ONE:GL_ZERO,needInk?GL_ONE_MINUS_SRC_ALPHA:GL_ONE);
                if(sharedSelection && !distinctOwners) {
                    // Reject each actually covered scene sample, including edge
                    // samples. The composite can never alter selected PBR color.
                    Toggle(GL_STENCIL_TEST,true);state.StencilMask(0u);
                    glStencilFunc(GL_EQUAL,0,multiSelection?1u:5u);glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);
                }
                glDrawArrays(GL_TRIANGLES,0,3);
                ++stats.selectionDrawCalls;++stats.submittedDrawCalls;++stats.submittedInstances;++stats.submittedTriangles;
                PassTiming::Submitted(1,1);timing.Complete();
            }
            }
            Toggle(GL_SCISSOR_TEST,false);
            if(sharedSelection) Toggle(GL_STENCIL_TEST,false);
            total.Complete();
        }
        if(distinctOwners)stats.selectionCurrentScratchBytes+=history.ownerEdges.Bytes();
        stats.selectionScratchBytes+=history.ownerEdges.Bytes();
        State::Get().DepthFunc(GL_LESS); State::Get().DepthMask(GL_TRUE); State::Get().ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE); Toggle(GL_BLEND,false);
        if((canReplay || canQueue) && !admission.width && GLAD_GL_NVX_gpu_memory_info)
            admission.Submitted(desc.highFidelity,target.Width,target.Height,target.Samples,compactRequested);
        if(incomingCompact)storage.compact=std::move(incomingCompact);
        if(desc.openingPrograms && canReplay && compactRequested && admission.pending)
            desc.openingPrograms->pending=true;
        if(const auto error=glGetError();error!=GL_NO_ERROR)
            return std::unexpected(SubmissionError{std::format("frame submission: driver diagnostic 0x{:x}",error),Code::Driver});
        // Rebuild the same deterministic table on cache hits; absent requests
        // expose no lookup. Deferred dirty inputs never replace the cached key.
        storage.lastFrame=packedFrame;
        picks=std::move(candidatePicks);
        for(std::size_t i=0;i<candidateInputs.size();++i)
            if(stats.decisions[i].executed) {
                if(i==3)m_Storage->spotScratch=std::move(storage.inputs[i]);
                (i==2?history.picking:storage.inputs[i])=std::move(candidateInputs[i]);
                if(i!=2) storage.shadowVisibility[i==3?2:i]=stats.shadowVisibility[i==3?2:i];
            }
        // Keep the double-buffered Spot signature even on exact cache hits.
        if(spotShadow && !stats.decisions[3].executed)storage.spotScratch=std::move(candidateInputs[3]);
        if(projectShadows){
            for(unsigned slot=0;slot<pool.workCount;++slot)if(pool.work[slot].depth){
                pool.Commit(slot,stats.ownedShadows[slot],desc.retainShadowDepth);
                const float filter=slot<pool.FirstSpot ? packedFrame.ownerFilters[slot][0] :
                    packedFrame.spotOwners[slot-pool.FirstSpot].filter[0];
                stats.ownedShadows[slot].filter=static_cast<Component::LightShadowFilter>(static_cast<unsigned>(filter));
                const unsigned kind=slot<2?0u:slot<pool.FirstSpot?1u:2u;
                if(kind==0)++stats.lighting.shadowDirections;
                else if(kind==1)++stats.lighting.shadowPoints;
                else ++stats.lighting.shadowSpots;
                auto& decision=stats.decisions[kind==2?3:kind];
                decision.requested=true;decision.executed|=stats.ownedShadows[slot].dirtyMask!=0;
                if(stats.ownedShadows[slot].dirtyMask)decision.reasons=PassDirtyReason::ShadowSettings;
                if(!stats.shadowVisibility[kind].light)stats.shadowVisibility[kind]=stats.ownedShadows[slot].visibility;
            }
            stats.shadowPoolBytes=pool.Bytes();
        }
        // The display consumes the same camera generation as the geometry just submitted.
        const float exposure=snapshot?snapshot->Description().exposureEV:0.f;
        const auto mode=snapshot?snapshot->Description().toneMapping:ToneMapping::PbrNeutral;
        if(desc.color.ExposureEV()!=exposure || desc.color.DisplayToneMapping()!=mode)
            if(auto applied=desc.color.SetAuthoredDisplay(exposure,mode);!applied)return Error("camera display settings",Code::InvalidCamera);
        transaction.success=true;
        if(submissionTiming) submissionTiming->Complete();
        return stats;
    }
}
