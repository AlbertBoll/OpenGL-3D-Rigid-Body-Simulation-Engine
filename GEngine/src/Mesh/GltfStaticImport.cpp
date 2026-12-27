#include "gepch.h"
#include "../Project/ProjectJson.h"
#include "Project/ProjectAsset.h"

#define CGLTF_IMPLEMENTATION
#include <cgltf/cgltf.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace GEngine::Project::ImportDetail
{
    namespace
    {
        using Bytes = std::span<const std::byte>;
        auto Bad(std::string detail) { return std::unexpected(Error{ErrorCode::InvalidDocument, {}, std::move(detail)}); }
        auto Limit() { return std::unexpected(Error{ErrorCode::Limit, {}, "Model import exceeded its request budget."}); }
        const char* Name(const char* value, const char* fallback) { return value && *value ? value : fallback; }

        Result<std::string> RelativeUri(const char* raw)
        {
            std::string uri(raw);
            if (uri.find_first_of("\\:?#") != uri.npos) return Bad("Expected a relative glTF filesystem URI: " + uri);
            for (std::size_t i = 0; i < uri.size(); ++i) {
                if (uri[i] != '%') continue;
                if (i + 2 >= uri.size() || !std::isxdigit(static_cast<unsigned char>(uri[i+1])) ||
                    !std::isxdigit(static_cast<unsigned char>(uri[i+2]))) return Bad("Invalid glTF URI escape.");
                i += 2;
            }
            auto size = cgltf_decode_uri(uri.data());
            uri.resize(size);
            if (uri.find('\0') != uri.npos) return Bad("Invalid NUL in glTF URI.");
            return uri;
        }

        struct Decoder
        {
            Context& c;
            cgltf_options options{};
            explicit Decoder(Context& context) : c(context)
            {
                options.memory.user_data = &c;
                options.memory.alloc_func = [](void* user, std::size_t bytes) { return static_cast<Context*>(user)->Allocate(bytes); };
                options.memory.free_func = [](void* user, void* ptr) { static_cast<Context*>(user)->Free(ptr); };
            }

            Result<Bytes> Encoded(const char* uri, std::optional<std::size_t> expected, void*& allocation)
            {
                std::string_view str(uri);
                const auto comma = str.find(',');
                if (comma == str.npos) return Bad("Invalid glTF data URI.");
                const auto mime = str.substr(0, comma);
                if (mime != "data:application/octet-stream;base64" && mime != "data:application/gltf-buffer;base64" &&
                    mime != "data:image/png;base64" && mime != "data:image/jpeg;base64") return Bad("Unsupported glTF data URI encoding.");
                return Base64(str.substr(comma+1),expected,allocation);
            }
            Result<Bytes> Base64(std::string_view body,std::optional<std::size_t> expected,void*& allocation)
            {
                if (body.empty() || body.size()%4) return Bad("Invalid base64 length.");
                const auto padding = body.ends_with("==") ? 2 : body.ends_with("=") ? 1 : 0;
                const auto text = body.substr(0,body.size()-padding);
                if (std::ranges::any_of(text, [](unsigned char ch) {
                    return !(std::isalnum(ch) || ch=='/' || ch=='+');
                })) return Bad("Invalid base64 character.");
                const auto bytes = body.size()/4*3-padding;
                if (expected && bytes != *expected) return Bad("glTF buffer length does not match its data URI.");
                if (cgltf_load_buffer_base64(&options,bytes,body.data(),&allocation) != cgltf_result_success) return Limit();
                return Bytes(static_cast<const std::byte*>(allocation),bytes);
            }

            Result<void> Buffers(cgltf_data& data)
            {
                for (std::size_t i=0; i<data.buffers_count; ++i) {
                    auto& b=data.buffers[i];
                    if (!b.uri) {
                        if (i!=0 || !data.bin || b.size>data.bin_size) return Bad("Missing GLB binary chunk.");
                        b.data=const_cast<void*>(data.bin);
                    } else if (std::string_view(b.uri).starts_with("data:")) {
                        auto decoded=Encoded(b.uri,b.size,b.data);
                        if (!decoded) return std::unexpected(decoded.error());
                        b.data_free_method=cgltf_data_free_method_memory_free;
                    } else {
                        auto uri=RelativeUri(b.uri);
                        if (!uri) return std::unexpected(uri.error());
                        auto side=c.Capture(*uri);
                        if (!side) return std::unexpected(side.error());
                        auto& bytes=c.model.sources[*side].bytes;
                        if (b.size>bytes.size()) return Bad("Truncated glTF buffer: "+*uri);
                        b.data=bytes.data();
                    }
                }
                // Validate offset/stride arithmetic before the library traverses accessor data.
                for (std::size_t i=0;i<data.buffer_views_count;++i) {
                    const auto& v=data.buffer_views[i];
                    if (!v.buffer || v.offset>v.buffer->size || v.size>v.buffer->size-v.offset || v.has_meshopt_compression)
                        return Bad("Invalid or compressed glTF buffer view "+std::to_string(i));
                }
                for (std::size_t i=0;i<data.accessors_count;++i) {
                    const auto& a=data.accessors[i];
                    const auto width=cgltf_calc_size(a.type,a.component_type);
                    if (a.is_sparse || !a.buffer_view || !a.count || !width || a.stride<width ||
                        a.offset>a.buffer_view->size || width>a.buffer_view->size-a.offset ||
                        a.count-1>(a.buffer_view->size-a.offset-width)/a.stride)
                        return Bad("Invalid or unsupported sparse glTF accessor "+std::to_string(i));
                }
                if (cgltf_validate(&data)!=cgltf_result_success) return Bad("glTF structural validation failed.");
                return {};
            }

            Result<std::size_t> ReadImage(const cgltf_image& im, std::size_t index)
            {
                const auto name=Name(im.name,"Image");
                if (im.buffer_view) {
                    const auto v=im.buffer_view;
                    if (!im.mime_type || (std::strcmp(im.mime_type,"image/png") && std::strcmp(im.mime_type,"image/jpeg")))
                        return Bad("Unsupported embedded image MIME at image "+std::to_string(index));
                    return c.Image("#image/"+std::to_string(index),name,cgltf_buffer_view_data(v),v->size);
                }
                if (!im.uri) return Bad("Missing content for glTF image "+std::to_string(index));
                if (std::string_view(im.uri).starts_with("data:")) {
                    void* data=nullptr;
                    auto decoded=Encoded(im.uri,{},data);
                    if (!decoded) return std::unexpected(decoded.error());
                    auto result=c.Image("#image/"+std::to_string(index),name,decoded->data(),decoded->size());
                    c.Free(data);
                    return result;
                }
                auto uri=RelativeUri(im.uri);
                if (!uri) return std::unexpected(uri.error());
                auto source=c.Capture(*uri);
                if (!source) return std::unexpected(source.error());
                const auto& file=c.model.sources[*source];
                return c.Image(file.relativePath,name,file.bytes.data(),file.bytes.size());
            }
        };

        Asset::SamplerDesc Sampler(const cgltf_sampler* s)
        {
            Asset::SamplerDesc result;
            result.mipFilter=Asset::SamplerMipFilter::Linear;
            if (!s) return result;
            auto wrap=[](cgltf_wrap_mode mode) { return mode==cgltf_wrap_mode_clamp_to_edge ? Asset::SamplerWrap::ClampToEdge :
                mode==cgltf_wrap_mode_mirrored_repeat ? Asset::SamplerWrap::MirroredRepeat : Asset::SamplerWrap::Repeat; };
            result.wrapU=wrap(s->wrap_s); result.wrapV=wrap(s->wrap_t);
            result.magFilter=s->mag_filter==cgltf_filter_type_nearest ? Asset::SamplerFilter::Nearest : Asset::SamplerFilter::Linear;
            switch (s->min_filter) {
            case cgltf_filter_type_nearest: case cgltf_filter_type_nearest_mipmap_nearest: case cgltf_filter_type_nearest_mipmap_linear:
                result.minFilter=Asset::SamplerFilter::Nearest; break;
            default: break;
            }
            switch (s->min_filter) {
            case cgltf_filter_type_nearest: case cgltf_filter_type_linear: result.mipFilter=Asset::SamplerMipFilter::None; break;
            case cgltf_filter_type_nearest_mipmap_nearest: case cgltf_filter_type_linear_mipmap_nearest:
                result.mipFilter=Asset::SamplerMipFilter::Nearest; break;
            default: break;
            }
            return result;
        }

        Result<ModelMaterial> ConvertMaterial(const cgltf_material& m, const cgltf_data& d,
                                              const std::vector<std::size_t>& imageMap)
        {
            ModelMaterial result{};
            result.name=Name(m.name,"Material");
            auto& f=result.factors;
            const auto& p=m.pbr_metallic_roughness;
            if (m.has_pbr_specular_glossiness || m.has_clearcoat || m.has_transmission || m.has_volume || m.has_ior ||
                m.has_specular || m.has_sheen || m.has_anisotropy || m.has_dispersion || m.has_iridescence || m.has_diffuse_transmission || m.unlit)
                return Bad("Unsupported material model at "+result.name);
            std::copy_n(p.base_color_factor,4,f.baseColor.begin());
            std::copy_n(m.emissive_factor,3,f.emissive.begin());
            if (m.has_emissive_strength) for (auto& x:f.emissive) x*=m.emissive_strength.emissive_strength;
            f.metallic=p.metallic_factor; f.roughness=p.roughness_factor;
            f.normalStrength=m.normal_texture.texture ? m.normal_texture.scale : 1;
            f.aoStrength=m.occlusion_texture.texture ? m.occlusion_texture.scale : 1;
            f.normalConvention=NormalMapConvention::PositiveY;
            f.doubleSided=m.double_sided!=0; f.alphaCutoff=m.alpha_cutoff;
            f.kind=m.alpha_mode==cgltf_alpha_mode_mask ? MaterialKind::Masked :
                   m.alpha_mode==cgltf_alpha_mode_blend ? MaterialKind::Transparent : MaterialKind::Standard;
            auto unit=[](float v){return std::isfinite(v) && v>=0 && v<=1;};
            if (!std::ranges::all_of(f.baseColor,unit) || !unit(f.metallic) || !unit(f.roughness) || !unit(f.aoStrength) ||
                !unit(f.alphaCutoff) || !std::isfinite(f.normalStrength) || f.normalStrength<0 || f.normalStrength>2 ||
                !std::ranges::all_of(f.emissive,[](float n){return std::isfinite(n)&&n>=0&&n<=64;})) return Bad("Invalid factors at "+result.name);
            auto bind=[&](ModelTextureUse use,const cgltf_texture_view& view,ModelTextureChannel ch,Asset::TextureColorSpace color)->Result<void>{
                if (!view.texture) return {};
                if (view.texcoord || view.has_transform || !view.texture->image || view.texture->has_basisu || view.texture->has_webp)
                    return Bad("Unsupported texture, transform or UV set at "+result.name+" slot "+std::to_string(static_cast<int>(use)));
                result.bindings[static_cast<std::size_t>(use)]={imageMap[view.texture->image-d.images],ch,color,Sampler(view.texture->sampler)};
                return {};
            };
            using C=ModelTextureChannel; using U=ModelTextureUse; using S=Asset::TextureColorSpace;
            for (const auto& [use,view,ch,color]:std::array{
                std::tuple{U::BaseColor,&p.base_color_texture,C::RGBA,S::SRGB},std::tuple{U::Normal,&m.normal_texture,C::RGB,S::Linear},
                std::tuple{U::Metallic,&p.metallic_roughness_texture,C::B,S::Linear},std::tuple{U::Roughness,&p.metallic_roughness_texture,C::G,S::Linear},
                std::tuple{U::Occlusion,&m.occlusion_texture,C::R,S::Linear},std::tuple{U::Emissive,&m.emissive_texture,C::RGB,S::SRGB}}) {
                if (auto got=bind(use,*view,ch,color);!got) return std::unexpected(got.error());
            }
            return result;
        }

        Result<Primitive> ConvertPrimitive(Context& c, const cgltf_primitive& input, const cgltf_data& d, std::size_t fallback)
        {
            if (input.type!=cgltf_primitive_type_triangles || input.targets_count || input.has_draco_mesh_compression || input.mappings_count)
                return Bad("Expected an uncompressed, static triangle primitive.");
            auto get=[&](cgltf_attribute_type type){return cgltf_find_accessor(&input,type,0);};
            const auto pos=get(cgltf_attribute_type_position),normal=get(cgltf_attribute_type_normal),
                       uv=get(cgltf_attribute_type_texcoord),tangent=get(cgltf_attribute_type_tangent);
            const cgltf_accessor* suppliedBitangent=nullptr;
            for (std::size_t a=0;a<input.attributes_count;++a) {
                auto& attr=input.attributes[a];
                // Split shading normals can disagree with the original tangent
                // frame. Keep both directions, including degenerate witnesses.
                if (attr.type==cgltf_attribute_type_custom && attr.name && std::string_view(attr.name)=="_GE_BITANGENT") {
                    if (suppliedBitangent || !pos || !normal || !tangent || !attr.data || attr.data->type!=cgltf_type_vec3 ||
                        attr.data->component_type!=cgltf_component_type_r_32f || attr.data->count!=pos->count)
                        return Bad("Expected one float3 bitangent per signed tangent.");
                    suppliedBitangent=attr.data;
                    continue;
                }
                if (attr.index || (attr.type!=cgltf_attribute_type_position && attr.type!=cgltf_attribute_type_normal &&
                    attr.type!=cgltf_attribute_type_tangent && attr.type!=cgltf_attribute_type_texcoord)) return Bad("Unsupported primitive attribute "+std::string(attr.name));
            }
            if (!pos || pos->type!=cgltf_type_vec3 || (normal && normal->type!=cgltf_type_vec3) ||
                (uv && uv->type!=cgltf_type_vec2) || (tangent && (!normal || tangent->type!=cgltf_type_vec4)))
                return Bad("Invalid position, normal, UV0 or tangent accessor.");
            const std::size_t count=pos->count, indices=input.indices ? input.indices->count : count;
            Primitive part;
            part.preserveSplitFrame=suppliedBitangent!=nullptr;
            part.material=static_cast<std::uint32_t>(input.material ? input.material-d.materials : fallback);
            const auto& bindings=c.model.materials[part.material].bindings;
            if (!uv && std::ranges::any_of(bindings,[](auto& b){return b.has_value();})) return Bad("Textured primitive has no UV0.");
            const auto width=sizeof(MeshImportVector)*(1+(normal!=nullptr)+2*(tangent!=nullptr))+(uv?sizeof(MeshImportUV):0);
            if (count>UINT32_MAX || count>(c.limit-c.used)/width || !c.Reserve(count*width) ||
                indices>(c.limit-c.used)/sizeof(std::uint32_t) || !c.Reserve(indices*sizeof(std::uint32_t))) return Limit();
            part.positions.resize(count); if (normal) part.normals.resize(count); if (uv) part.uvs.resize(count);
            if (tangent) {part.tangents.resize(count);part.bitangents.resize(count);}
            for (std::size_t i=0;i<count;++i) {
                if ((i%1024)==0 && c.control.Stopped()) return Bad("Model import cancelled.");
                if (!cgltf_accessor_read_float(pos,i,part.positions[i].data(),3) ||
                    (normal && !cgltf_accessor_read_float(normal,i,part.normals[i].data(),3)) ||
                    (uv && !cgltf_accessor_read_float(uv,i,part.uvs[i].data(),2))) return Bad("Cannot read glTF vertex attributes.");
                if (tangent) {
                    float t[4]{};
                    if (!cgltf_accessor_read_float(tangent,i,t,4) || std::abs(t[3])!=1) return Bad("Invalid tangent handedness.");
                    auto& n=part.normals[i];
                    part.tangents[i]={t[0],t[1],t[2]};
                    part.bitangents[i]={t[3]*(n[1]*t[2]-n[2]*t[1]),t[3]*(n[2]*t[0]-n[0]*t[2]),t[3]*(n[0]*t[1]-n[1]*t[0])};
                    if (suppliedBitangent && !cgltf_accessor_read_float(suppliedBitangent,i,part.bitangents[i].data(),3))
                        return Bad("Cannot read supplied bitangent.");
                }
            }
            part.indices.resize(indices);
            for (std::size_t i=0;i<indices;++i) {
                const auto idx=input.indices ? cgltf_accessor_read_index(input.indices,i) : i;
                if (idx>=count) return Bad("glTF triangle index out of range.");
                part.indices[i]=static_cast<std::uint32_t>(idx);
            }
            return part;
        }
    }

    Result<std::size_t> DecodeEmbeddedBase64(Context& c,std::string sourceKey,std::string name,std::string_view body)
    {
        Decoder decoder(c);void* allocation=nullptr;
        auto bytes=decoder.Base64(body,{},allocation);
        if (!bytes) return std::unexpected(bytes.error());
        struct Release { Context& c;void* allocation;~Release(){c.Free(allocation);} } release{c,allocation};
        return c.Image(std::move(sourceKey),std::move(name),bytes->data(),bytes->size());
    }

    Result<void> DecodeGltf(Context& c)
    {
        Decoder decoder(c);
        cgltf_data* raw=nullptr;
        const auto& primary=c.model.sources.front().bytes;
        const auto parse=cgltf_parse(&decoder.options,primary.data(),primary.size(),&raw);
        if (parse==cgltf_result_out_of_memory) return Limit();
        if (parse!=cgltf_result_success) return Bad("Invalid glTF 2 container or JSON.");
        std::unique_ptr<cgltf_data,decltype(&cgltf_free)> owner(raw,cgltf_free);
        const auto& d=*raw;
        if (!d.asset.version || std::strcmp(d.asset.version,"2.0")) return Bad("Expected glTF 2.0.");
        if (d.animations_count || d.skins_count) return Bad("Animated or skinned glTF is outside static model support.");
        for (std::size_t i=0;i<d.extensions_required_count;++i) {
            if (std::strcmp(d.extensions_required[i],"KHR_materials_emissive_strength"))
                return Bad("Unsupported required glTF extension: "+std::string(d.extensions_required[i]));
        }
        auto buffers=decoder.Buffers(*raw);
        if (!buffers) return buffers;
        if (!d.meshes_count || !d.nodes_count || d.materials_count>=UINT32_MAX) return Bad("No static mesh/node or too many materials.");
        if (!c.Reserve(d.images_count*sizeof(std::size_t)+(d.materials_count+1)*sizeof(ModelMaterial)+
            d.meshes_count*sizeof(ModelMesh)+d.nodes_count*sizeof(ModelNode))) return Limit();
        std::vector<std::size_t> imageMap;
        imageMap.reserve(d.images_count);
        for (std::size_t i=0;i<d.images_count;++i) {
            auto image=decoder.ReadImage(d.images[i],i);
            if (!image) return std::unexpected(image.error());
            imageMap.push_back(*image);
        }
        c.model.materials.reserve(d.materials_count+1);
        for (std::size_t i=0;i<d.materials_count;++i) {
            auto material=ConvertMaterial(d.materials[i],d,imageMap);
            if (!material) return std::unexpected(material.error());
            c.model.materials.push_back(std::move(*material));
        }
        std::size_t fallback=d.materials_count;
        for (std::size_t i=0;i<d.meshes_count;++i) {
            const auto& src=d.meshes[i];
            const auto name=std::string(Name(src.name,"Mesh"));
            if (!src.primitives_count || !c.Reserve(src.primitives_count*sizeof(Primitive))) return Limit();
            const auto before=c.used-src.primitives_count*sizeof(Primitive);
            std::vector<Primitive> parts; parts.reserve(src.primitives_count);
            for (std::size_t j=0;j<src.primitives_count;++j) {
                if (!src.primitives[j].material && c.model.materials.size()==fallback) {
                    ModelMaterial mat{}; mat.name="Default material"; mat.factors.metallic=1;
                    c.model.materials.push_back(std::move(mat));
                }
                auto part=ConvertPrimitive(c,src.primitives[j],d,fallback);
                if (!part) {part.error().detail=name+" primitive "+std::to_string(j)+": "+part.error().detail; return std::unexpected(part.error());}
                parts.push_back(std::move(*part));
            }
            const auto scratch=c.used-before;
            auto mesh=c.Normalize(name,parts,true);
            if (!mesh) return mesh;
            c.Release(scratch);
        }
        c.model.nodes.reserve(d.nodes_count);
        // Keep only the selected scene tree; glTF nodes outside it do not produce instances.
        auto scene=d.scene ? d.scene : (d.scenes_count ? &d.scenes[0] : nullptr);
        if (!scene || !scene->nodes_count) return Bad("glTF has no default scene roots.");
        auto visit=[&](auto&& self,const cgltf_node& src,std::optional<std::size_t> parent,std::size_t depth)->Result<void>{
            if (depth>256 || src.camera || src.light || src.has_mesh_gpu_instancing) return Bad("Unsupported node or hierarchy depth: "+std::string(Name(src.name,"Node")));
            ModelNode node{};
            node.name=Name(src.name,"Node"); node.parent=parent;
            cgltf_node_transform_local(&src,node.localMatrix.data());
            if (!std::ranges::all_of(node.localMatrix,[](float v){return std::isfinite(v);})) return Bad("Non-finite transform at "+node.name);
            if (src.mesh) node.meshes.push_back(src.mesh-d.meshes);
            const auto index=c.model.nodes.size();
            c.model.nodes.push_back(std::move(node));
            for (std::size_t k=0;k<src.children_count;++k) {
                auto got=self(self,*src.children[k],index,depth+1);
                if (!got) return got;
            }
            return {};
        };
        for (std::size_t i=0;i<scene->nodes_count;++i) if (auto r=visit(visit,*scene->nodes[i],{},0);!r) return r;
        c.model.decoder="cgltf-1.15/glTF-2.0";
        return {};
    }
}
