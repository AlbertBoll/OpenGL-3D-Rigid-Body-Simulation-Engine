#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <stop_token>
#include <vector>

using Words=std::span<const unsigned>;
struct DirectionalLightmap {bool spatial=true; size_t indexedSides=1;};
bool Finite(unsigned word){return std::isfinite(std::bit_cast<float>(word));}
#include "../../../GEngine/src/Renderer/EmissiveSurface.inl"

using Data=std::vector<unsigned>;
constexpr unsigned one=std::bit_cast<unsigned>(1.f);
int checks;
void expect(bool result,const char* what){
    if(!result){std::printf("Failed %s\n",what);std::exit(1);}
    ++checks;
}
void trial(bool tiles,unsigned version,unsigned lights){
    const bool colored=version==3;
    const bool angular=version>=2;
    const bool compressed=version==1 || (angular && lights<255);
    const bool wide=angular ? lights>=255 : lights>256;
    const unsigned codes=angular ? 255-lights : 256-lights;
    // A single triangle with an oriented chart, two columns and a leaf.
    const unsigned sites=tiles?20:2;
    Data grid={0x32564c53,4,0,1,4,1,1,sites,lights,1,0,0,17,29,33,3*(sites+1),
        0x80000000,0,0,0,one,0,0,0,one,0,0,0,1,0,1,1,1};
    for(unsigned i=0;i<lights;i++)grid.insert(grid.end(),{0,0,one,one,one,one,one,0});
    auto dict=grid.size();
    if(version)grid.push_back(colored?0x33434456:angular?0x32434456:0x31434456);
    if(compressed)grid.insert(grid.end(),codes,0xff00);
    auto header=grid.size();
    if(tiles)grid.insert(grid.end(),{0x314c5443,2,one,2,0,2,0,2,1,1});
    const auto start=grid.size();
    grid[10]=unsigned(start);
    unsigned length=compressed?(angular?7u:3u):wide?(angular?6u:4u):1u;
    if(colored)length=compressed?12u:8u;
    for(unsigned i=0;i<=sites;i++)grid.insert(grid.end(),{i?length:0,0,0});
    if(colored && compressed)grid.insert(grid.end(),{0x54ff80ff,0x0201ff33,0x01000003|(codes<<16)});
    else if(colored)grid.insert(grid.end(),{0,one,0x01030201,0x00ff8020,lights-1,one,0,0});
    else if(angular && compressed)grid.insert(grid.end(),{0x030201ff,0x00010000|(codes<<8)});
    else if(angular)grid.insert(grid.end(),{0,one,0x01030201,lights-1,one,0});
    else if(compressed)grid.push_back(0x0001fe00);
    else if(wide)grid.insert(grid.end(),{0,one,256,one});
    else grid.push_back(0xff01ff00);
    grid[2]=grid[11]=unsigned(grid.size());
    Data detail={0x32485642,1,1,sites,0,0,0,one,one,one,1,0x10000000};
    detail.insert(detail.end(),12+sites,0);
    auto valid=[&]{return ValidEmissiveSurface(grid,detail,{},{});};
    expect(valid(),"valid package");
    std::stop_source cancel;cancel.request_stop();
    expect(!ValidEmissiveSurface(grid,detail,{},cancel.get_token()),"stop");
    expect(!ValidEmissiveSurface(grid,detail,{true,0},{}),"wrong ownership");
    expect(!ValidEmissiveSurface(grid,detail,{false,1},{}),"not spatial");
    for(size_t i=0;i<grid.size();i++)
        expect(!ValidEmissiveSurface(Words(grid).first(i),detail,{},{}),"short grid");
    for(size_t i=0;i<detail.size();i++)
        expect(!ValidEmissiveSurface(grid,Words(detail).first(i),{},{}),"short tree");
    auto bad=[&](Data& block,size_t i,unsigned value,const char* label){
        auto original=block.at(i);
        block[i]=value;
        expect(!valid(),label);
        block[i]=original;
    };
    bad(grid,7,0xffffffff,"site range");
    bad(grid,9,0xffffffff,"patch range");
    bad(grid,10,0xffffffff,"coefficient range");
    bad(grid,16,0,"overlapping address");
    bad(grid,25,0x7fc00000,"nonfinite basis");
    bad(grid,28,0,"empty chart");
    bad(grid,29,1,"first column offset");
    bad(grid,32,0,"empty column");
    bad(grid,36,0,"zero radius");
    bad(grid,37,0x40000000,"invalid chroma");
    bad(grid,start,1,"initial offset");
    bad(grid,start+3,0xffffffff,"out of range offset");
    bad(grid,start+3*sites,length+5,"bad sentinel");
    bad(detail,10,0,"escape loop");
    bad(detail,11,0x20000000,"excess face");
    bad(detail,12,0x7f800000,"invalid position");
    bad(detail,21,1,"bad reflection owner");
    bad(detail,21,0x80000000,"absent reverse side");
    if(colored && compressed){
        bad(grid,grid.size()-3,0x544080ff,"missing unit color");
        bad(grid,grid.size()-2,0x0280ff33,"extra color after color");
        bad(grid,grid.size()-2,0x8001ff33,"invalid axis after color");
        bad(grid,grid.size()-1,0x0100ff03,"tag following moment");
        bad(grid,start+3,3,"short color");
        bad(grid,start+3,5,"no pair after color");
        bad(grid,dict,0x32434456,"older format color");
    }else if(colored){
        bad(grid,grid.size()-5,0x01ff8020,"unexpected color tag");
        bad(grid,grid.size()-5,0x00808020,"wide color not normalized");
        bad(grid,grid.size()-6,0x02010203,"invalid wide moment");
        bad(grid,grid.size()-4,lights,"bad wide source");
        bad(grid,start+3,3,"partial color word");
    }else if(angular && compressed){
        bad(grid,dict+1,0,"zero visibility");
        bad(grid,dict+1,(0xff00|lights),"invalid delta");
        bad(grid,grid.size()-2,0x038001ff,"noncanonical signed component");
        bad(grid,grid.size()-1,0x0001fdff,"repeated tag");
        bad(grid,grid.size()-1,0x0001ff00,"short direction");
        bad(grid,grid.size()-1,codes<<8,"zero weight");
        bad(grid,start+3,4,"missing pair");
        bad(grid,start+3,2,"cut through direction bytes");
    }else if(angular){
        bad(grid,grid.size()-1,0x02000000,"wide offset tag");
        bad(grid,grid.size()-1,0x01008001,"wide offset range");
        bad(grid,grid.size()-3,lights,"wide source range");
        bad(grid,grid.size()-3,0,"wide source order");
        bad(grid,start+3,4,"partial wide record");
    }else if(compressed){
        bad(grid,dict+1,0,"zero visibility");
        bad(grid,dict+1,0xff02,"excess source delta");
        bad(grid,grid.size()-1,0x0000fe00,"zero escape");
        bad(grid,grid.size()-1,0x01fe0000,"padding");
        bad(grid,grid.size()-1,0x00fefe00+0x100,"excess decoded ID");
        bad(grid,start+3,2,"incomplete escape");
    }else if(lights>256){
        bad(grid,grid.size()-2,0,"duplicate wide ID");
        bad(grid,grid.size()-2,257,"large ID overflow");
        bad(grid,grid.size()-1,0x7f800000,"infinite weight");
    }else{
        bad(grid,grid.size()-1,0xff00ff00,"duplicate ID");
        bad(grid,grid.size()-1,0xff010000,"empty first weight");
    }
    if(tiles){
        bad(grid,header,0,"unknown extension");
        bad(grid,header+1,1,"bad tile base");
        bad(grid,header+2,0,"zero width");
        bad(grid,header+2,0x7fc00000,"bad width");
        bad(grid,header+3,65536,"huge tile");
        bad(grid,header+3,3,"wrong size");
        bad(grid,header+4,1,"initial patch offset");
        bad(grid,header+5,3,"excess tiles");
        bad(grid,header+8,0,"duplicate key");
        bad(grid,header+9,256,"invalid neighbor mask");
    }
    expect(valid(),"restored fixture");
}
int main(){
    for(bool fine:{false,true}){
        trial(fine,0,2);
        trial(fine,1,2);
        trial(fine,0,256);
        trial(fine,0,257);
        for(unsigned lamps:{2u,132u,254u,255u,256u,257u,1024u}){
            trial(fine,2,lamps);
            trial(fine,3,lamps);
        }
    }
    std::printf("PASS %d checks\n",checks);
}
