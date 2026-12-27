#pragma once

#include "Project/ProjectDescriptor.h"
#include "Mesh/MeshImporter.h"
#include <yyjson/src/yyjson.h>
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <stdexcept>
#include <memory>
#include <vector>

namespace GEngine::Project { struct MaterialRecord; }
namespace GEngine::Project::Wire
{
    using Document = std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)>;
    using MutableDocument = std::unique_ptr<yyjson_mut_doc, decltype(&yyjson_mut_doc_free)>;

    Result<Document> Read(const std::filesystem::path& file, std::string* exactBytes = nullptr);
    Result<yyjson_val*> Header(yyjson_doc& doc, std::string_view format, const std::filesystem::path& file);
    Result<void> Write(const std::filesystem::path& file, yyjson_mut_doc& document, std::string* emittedBytes = nullptr,
                       const std::string* expectedBytes = nullptr, bool createOnly = false);
    inline std::string_view String(yyjson_val* value)
    {
        return yyjson_is_str(value) ? std::string_view(yyjson_get_str(value), yyjson_get_len(value)) : std::string_view{};
    }

    // One field traversal owns both v1 directions. Unknown members and failed
    // conversions terminate parsing before the document can become active.
    struct Fields
    {
        yyjson_val* src;
        yyjson_mut_doc* doc;
        yyjson_mut_val* dst;
        std::string where;
        std::vector<std::string_view> keys;
        void fail(std::string_view reason) const { throw std::runtime_error(where + ": " + std::string(reason)); }
        yyjson_val* get(const char* key, bool required = false)
        {
            keys.emplace_back(key);
            auto* v = yyjson_obj_get(src,key);
            if (src && required && !v) fail(std::string("missing ") + key);
            return v;
        }
        void put(const char* k, yyjson_mut_val* v) const
        {
            if (!v || !yyjson_mut_obj_add_val(doc,dst,k,v)) throw std::bad_alloc();
        }
        void finish() const
        {
            if (!src) return;
            if (!yyjson_is_obj(src)) fail("expected object");
            std::size_t i,n; yyjson_val *key,*value;
            yyjson_obj_foreach(src,i,n,key,value)
                if (std::find(keys.begin(),keys.end(),Wire::String(key))==keys.end())
                    fail("unknown field " + std::string(Wire::String(key)));
        }
        void str(const char* key,std::string& value,bool required = false)
        {
            auto* v = get(key,required);
            if (src) {
                if (v && !yyjson_is_str(v)) fail(std::string(key)+" must be a string");
                if (v) value=Wire::String(v);
            } else put(key,yyjson_mut_strncpy(doc,value.data(),value.size()));
        }
        template<class T> static bool number(yyjson_val* v,T& result)
        {
            if constexpr(std::is_floating_point_v<T>) {
                if (!yyjson_is_num(v)) return false;
                result=static_cast<T>(yyjson_get_num(v));
                return std::isfinite(result);
            } else {
                if (!yyjson_is_uint(v) || yyjson_get_uint(v)>std::uint64_t((std::numeric_limits<T>::max)())) return false;
                result=static_cast<T>(yyjson_get_uint(v)); return true;
            }
        }
        template<class T> void num(const char* key,T& value,bool required=false)
        {
            auto* v=get(key,required);
            if(src) { if(v && !number(v,value)) fail(std::string(key)+" is outside its numeric type"); }
            else if constexpr(std::is_floating_point_v<T>) {
                if(!std::isfinite(value)) fail(std::string(key)+" must be finite");
                put(key,yyjson_mut_real(doc,value));
            } else put(key,yyjson_mut_uint(doc,static_cast<std::uint64_t>(value)));
        }
        void boolean(const char* key,bool& value)
        {
            auto* v=get(key);
            if(src) {
                if(v && !yyjson_is_bool(v)) fail(std::string(key)+" must be boolean");
                if(v) value=yyjson_get_bool(v);
            } else put(key,yyjson_mut_bool(doc,value));
        }
        template<class V> void vector(const char* key,V& vec,std::size_t length,bool required=false)
        {
            auto* v=get(key,required);
            if(src) {
                if(!v) return;
                if(!yyjson_is_arr(v)||yyjson_arr_size(v)!=length) fail(std::string(key)+" has incorrect dimensions");
                for(std::size_t i=0;i<length;++i)
                    if(!number(yyjson_arr_get(v,i),vec[static_cast<int>(i)])) fail(std::string(key)+" must contain finite numbers");
            } else {
                auto* a=yyjson_mut_arr(doc); put(key,a);
                for(std::size_t i=0;i<length;++i){
                    const auto x=vec[static_cast<int>(i)];
                    if(!std::isfinite(x)) fail(std::string(key)+" must contain finite numbers");
                    if(!yyjson_mut_arr_add_real(doc,a,x)) throw std::bad_alloc();
                }
            }
        }
        void id(const char* key,std::uint64_t& value,bool nullable=false)
        {
            auto* v=get(key,true);
            if(src){
                if(nullable&&yyjson_is_null(v)){value=0;return;}
                auto parsed=ParseId(Wire::String(v),{});
                if(!parsed) fail(std::string(key)+" requires a nonzero 16-digit hexadecimal ID");
                value=*parsed;
            } else if(nullable&&!value) put(key,yyjson_mut_null(doc));
            else {
                if(!value) fail(std::string(key)+" cannot be zero");
                put(key,yyjson_mut_strcpy(doc,FormatId(value).c_str()));
            }
        }
        template<class E> void choice(const char* key,E& value,std::initializer_list<const char*> labels,bool required=false)
        {
            auto* v=get(key,required);
            if(src) {
                if(!v)return;
                const auto text=Wire::String(v);
                auto it=std::find_if(labels.begin(),labels.end(),[&](const char* s){return s==text;});
                if(it==labels.end()) fail(std::string("unsupported ")+key+" '"+std::string(text)+"'");
                value=static_cast<E>(it-labels.begin());
            } else {
                const auto i=static_cast<std::size_t>(value);
                if(i>=labels.size()) fail(std::string("unsupported ")+key);
                put(key,yyjson_mut_str(doc,labels.begin()[i]));
            }
        }
        template<class Fn> void object(const char* key,Fn fn,bool required=true)
        {
            auto* v=get(key,required); if(src&&!v)return;
            if (v&&!yyjson_is_obj(v)) fail(std::string(key)+" must be an object");
            Fields f{v,doc,nullptr,where+"."+key};
            if(!src){f.dst=yyjson_mut_obj(doc);put(key,f.dst);}
            fn(f);f.finish();
        }
        template<class T,class Fn> void optional(const char* key,std::optional<T>& value,Fn fn)
        {
            if(src&&yyjson_obj_get(src,key)) value.emplace();
            if(value) object(key,[&](Fields& x){fn(x,*value);});
            else get(key);
        }
        template<class T,class Fn> void list(const char* key,std::vector<T>& values,Fn fn,bool required=false)
        {
            auto* v=get(key,required); if(src&&!v)return;
            if(src && !yyjson_is_arr(v)) fail(std::string(key)+" must be an array");
            yyjson_mut_val* arr=nullptr;
            if(src) values.resize(yyjson_arr_size(v)); else {arr=yyjson_mut_arr(doc);put(key,arr);}
            for(std::size_t i=0;i<values.size();++i){
                Fields item{src?yyjson_arr_get(v,i):nullptr,doc,nullptr,std::format("{}.{}[{}]",where,key,i)};
                if(src&&!yyjson_is_obj(item.src)) item.fail("expected object");
                if(!src){item.dst=yyjson_mut_obj(doc);if(!item.dst||!yyjson_mut_arr_append(arr,item.dst))throw std::bad_alloc();}
                fn(item,values[i]);item.finish();
            }
        }
    };
    void MaterialFields(Fields&,const Descriptor&,MaterialRecord&);
}

namespace GEngine::Project { struct PreparedModel; }
namespace GEngine { struct MeshImportControl; }
namespace GEngine::Project::ImportDetail
{
    struct Primitive
    {
        std::vector<MeshImportVector> positions, normals, tangents, bitangents;
        std::vector<MeshImportUV> uvs;
        std::vector<std::uint32_t> indices;
        std::uint32_t material = 0;
        bool preserveSplitFrame = false;
    };
    // Shared by the two private static import adapters. Sources remain immutable until package installation.
    struct Context
    {
        std::filesystem::path root;
        PreparedModel& model;
        const MeshImportControl& control;
        std::size_t limit, used = 0, peak = 0;
        bool Reserve(std::size_t bytes);
        void Release(std::size_t bytes);
        void* Allocate(std::size_t bytes);
        void Free(void* data);
        Result<void> Normalize(std::string name, const std::vector<Primitive>& parts, bool retainDegenerateWithTangentFrame=false);
        Result<std::size_t> Capture(std::string_view relativePath);
        static std::size_t StandaloneImageLimit();
        Result<void> BudgetStandaloneImage(std::span<const std::byte> encoded);
        Result<std::byte*> DecodeOpeningPixels(std::span<const std::byte>,int& width,int& height);
        Result<std::size_t> Image(std::string key, std::string name, const void* data, std::size_t length);
    };
    Result<void> DecodeGltf(Context&);
    Result<std::size_t> DecodeEmbeddedBase64(Context&,std::string sourceKey,std::string name,std::string_view body);
}
