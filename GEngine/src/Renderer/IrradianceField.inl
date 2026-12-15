#include "IrradianceField.h"
#include "StaticLightingStorage.h"
#include "StaticLightingDevice.h"
#include <bcrypt.h>
#include <bit>

namespace GEngine
{
    namespace
    {
        bool ValidCellRecords(const std::vector<std::uint32_t>& words,size_t cells)
        {
            const auto records=words[7], nodeWords=words[13], recordOffset=words[14];
            const bool pooled=words[15]==5;
            if(!records || recordOffset!=cells+size_t(nodeWords) || 16ull+recordOffset>words.size())return false;
            const auto* nodes=words.data()+16+cells;
            const auto* lighting=words.data()+16+recordOffset;
            const auto remaining=words.size()-16-recordOffset;
            if(pooled && remaining<3)return false;
            const unsigned hot=pooled?lighting[0]:records,probes=pooled?lighting[1]:0,cold=pooled?lighting[2]:0;
            if(size_t(hot)+cold!=records || probes>4096 || (cold && !probes) ||
               remaining!=(pooled?3u:0u)+14ull*(size_t(hot)+probes)+cold)return false;
            // Children precede their parent. Shared subtrees retain their longest
            // path so a repeated reference cannot bypass the shader's depth limit.
            std::vector<std::uint8_t> layout(nodeWords);
            const auto validPlane=[&](size_t pos){
                float norm2=0;
                for(size_t j=0;j<4;++j){
                    float f=std::bit_cast<float>(nodes[pos+j]);
                    if(!std::isfinite(f))return false;
                    if(j<3)norm2+=f*f;
                }
                return std::abs(norm2-1.f)<=1e-4f;
            };
            auto height=[&](auto&& self,std::uint32_t token,size_t end,unsigned depth)->int{
                if(token==0xffffffffu || token<records)return 0;
                const unsigned kind=token>>30;
                if((kind!=1 && kind!=(pooled?3u:2u)) || depth==8)return -1;
                const size_t pos=token&0x3fffffffu, count=kind==1?8:kind==2?6:3;
                if(pos+count>end)return -1;
                if(layout[pos]){
                    if(layout[pos]>>4!=kind)return -1;
                    return layout[pos]&15;
                }
                for(size_t j=0;j<count;++j)if(layout[pos+j])return -1;
                std::fill_n(layout.begin()+pos,count,0xff);
                if(kind==2 && !validPlane(pos))return -1;
                if(kind==3){
                    size_t plane=nodes[pos];
                    if(plane+4>pos || plane%4)return -1;
                    if(layout[plane]!=0x40){
                        for(size_t j=0;j<4;++j)if(layout[plane+j])return -1;
                        if(!validPlane(plane))return -1;
                        std::fill_n(layout.begin()+plane,4,0xff);
                        layout[plane]=0x40;
                    }
                }
                int longest=0;
                for(size_t j=kind==1?0:count-2;j<count;++j){
                    int child=self(self,nodes[pos+j],pos,depth+1);
                    if(child<0 || child+1+depth>8)return -1;
                    longest=std::max(longest,child+1);
                }
                layout[pos]=static_cast<std::uint8_t>((kind<<4)|longest);
                return longest;
            };
            for(size_t i=0;i<cells;++i)if(height(height,words[16+i],nodeWords,0)<0)return false;
            if(std::ranges::find(layout,0)!=layout.end())return false;
            for(size_t i=16+recordOffset+(pooled?3:0);i<words.size()-cold;++i)
                if((words[i]&0x7c00)==0x7c00 || ((words[i]>>16)&0x7c00)==0x7c00)return false;
            for(size_t i=words.size()-cold;i<words.size();++i){
                const auto v=words[i];
                if((v&4095)>=probes || ((v>>12)&4095)>=probes || (v>>24)>16)return false;
            }
            return true;
        }
    }

    IrradianceField::~IrradianceField()
    {
        if(buffer)glDeleteBuffers(1,&buffer);
    }

    Project::Result<std::shared_ptr<const IrradianceField>> IrradianceField::Load(
        const std::filesystem::path& path,std::string_view expectedSha256)
    {
        using Project::ErrorCode;
        const auto fail=[&](ErrorCode code,const char* reason){
            return std::unexpected(Project::Error{code,path,reason});
        };
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if(!file)return fail(ErrorCode::Io,"Cannot open the referenced irradiance field.");
        const std::streamoff size=file.tellg();
        if(size<64 || size%4 || size_t(size)-16>StaticLighting::Device().Ceiling())
            return fail(ErrorCode::Limit,"Irradiance field exceeds the configured device allowance or has invalid size.");
        std::vector<std::uint32_t> words(static_cast<size_t>(size)/4);
        file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(words.data()),size) || file.peek()!=EOF)
            return fail(ErrorCode::Io,"Cannot read a complete irradiance field.");
        const auto* data=words.data();
        std::array<UCHAR,32> digest{};
        if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(words.data()),
                      static_cast<ULONG>(size),digest.data(),static_cast<ULONG>(digest.size()))<0)
            return fail(ErrorCode::Io,"Cannot verify the irradiance field digest.");
        std::string hex;
        for(auto byte:digest)hex+=std::format("{:02x}",byte);
        if(hex!=expectedSha256)return fail(ErrorCode::Conflict,"The irradiance field differs from its saved reference.");
        const bool cellsFormat=(std::memcmp(data,"GEIRF004",8)==0 && data[15]==4) ||
                               (std::memcmp(data,"GEIRF005",8)==0 && data[15]==5);
        if(!cellsFormat && (std::memcmp(data,"GEIRF003",8) || data[13] || data[14] || data[15]))
            return fail(ErrorCode::UnsupportedVersion,"Unsupported irradiance field format.");
        constexpr size_t probeWords=18+6*8*8*4;
        size_t cells=1;
        for(unsigned i=4;i<7;++i){
            if(!data[i] || data[i]>128)return fail(ErrorCode::Limit,"Invalid irradiance lookup dimensions.");
            cells*=data[i];
        }
        const unsigned probes=data[7];
        if(!cellsFormat && (!probes || probes>4096 || words.size()!=16+6*cells+probeWords*probes))
            return fail(ErrorCode::InvalidDocument,"Invalid irradiance field layout.");
        const auto number=[&](size_t i){return std::bit_cast<float>(data[i]);};
        for(unsigned i=8;i<=12;++i)
            if(!std::isfinite(number(i)) || (i>=11 && number(i)<=0))
                return fail(ErrorCode::InvalidDocument,"Invalid irradiance field coordinates.");
        if(cellsFormat && !ValidCellRecords(words,cells))
            return fail(ErrorCode::InvalidDocument,"Invalid irradiance cell tree or lighting records.");
        const size_t first=cellsFormat?16:16+6*cells;
        for(size_t i=16;i<first;++i){
            const unsigned a=data[i]&65535,b=data[i]>>16;
            if((a!=65535 && a>=probes) || (b!=65535 && b>=probes))
                return fail(ErrorCode::InvalidDocument,"Invalid irradiance lookup index.");
        }
        for(size_t p=cellsFormat?words.size():first;p<words.size();p+=probeWords){
            for(size_t j=0;j<probeWords;++j){
                const unsigned v=data[p+j];
                if(j>=4 && j<18){
                    if((v&0x7c00)==0x7c00 || ((v>>16)&0x7c00)==0x7c00)
                        return fail(ErrorCode::InvalidDocument,"Nonfinite irradiance coefficient.");
                }else if(!std::isfinite(number(p+j)) || ((j==3 || (j>=18 && (j-18)%4==3)) && number(p+j)<0))
                    return fail(ErrorCode::InvalidDocument,"Invalid irradiance visibility region.");
            }
        }
        auto storage = std::make_shared<StaticLighting::Allocation<IrradianceField>>();
        std::shared_ptr<IrradianceField> field(storage, &storage->resource);
        field->classifiedCells=cellsFormat;
        const auto bytes=size-16;
        GLint64 blockLimit{};
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&blockLimit);
        if(bytes>blockLimit)return fail(ErrorCode::Limit,"Irradiance field exceeds the device storage block limit.");
        if (!storage->reservation.Acquire(bytes, StaticLighting::Device(), StaticLighting::Drain))
            return fail(ErrorCode::Limit, "Insufficient static lighting allowance or device headroom for the incoming generation.");
        if(!field->charge.Resize(GpuMemoryKind::Environment,bytes))
            return fail(ErrorCode::Limit,"The irradiance field exceeds the available scene GPU budget.");
        glCreateBuffers(1,&field->buffer);
        if(!field->buffer)return fail(ErrorCode::Limit,"Cannot allocate the irradiance field buffer.");
        glNamedBufferData(field->buffer,bytes,data+4,GL_STATIC_DRAW);
        GLint64 actual{};
        glGetNamedBufferParameteri64v(field->buffer,GL_BUFFER_SIZE,&actual);
        if(actual!=bytes)return fail(ErrorCode::Limit,"Cannot upload the complete irradiance field.");
        return field;
    }
}
