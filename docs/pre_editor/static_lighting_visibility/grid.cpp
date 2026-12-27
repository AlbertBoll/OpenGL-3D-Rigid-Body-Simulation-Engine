// Lossless reindexing of certified receivers. The fine masks only reject
// candidate faces, the original barycentric containment test is still required.
#include <cassert>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>
#ifdef NDEBUG
#error Need invariant checks
#endif
using namespace std;
using U=uint32_t;
struct P {
    double x,y;
    P operator-(P b)const{return {x-b.x,y-b.y};}
};
double cross(P a,P b){return a.x*b.y-b.x*a.y;}
struct Tri {
    P p[3];
    double area;
    double lo[2],hi[2];
    void ready(){
        area=cross(p[1]-p[0],p[2]-p[0]);
        assert(area>0);
        lo[0]=min({p[0].x,p[1].x,p[2].x});lo[1]=min({p[0].y,p[1].y,p[2].y});
        hi[0]=max({p[0].x,p[1].x,p[2].x});hi[1]=max({p[0].y,p[1].y,p[2].y});
    }
    // Work in plane coordinates. Conservatively dilate cell bounds for
    // roundoff in the product by rate and the edge-function test.
    bool possible(int x,int y,double scale)const{
        double m=2.e-6*(1.+max(abs(x),abs(y))*scale+max(hi[0]-lo[0],hi[1]-lo[1]));
        P a={x*scale-m,y*scale-m},b={(x+1)*scale+m,(y+1)*scale+m};
        if(b.x<lo[0]||b.y<lo[1]||a.x>hi[0]||a.y>hi[1])return false;
        for(int k=0;k<3;k++){
            P e=p[(k+1)%3]-p[k];
            P corner={e.y>0?a.x:b.x,e.x>0?b.y:a.y};
            if(cross(e,corner-p[k])<-2.e-6*(1.+area))return false;
        }
        return true;
    }
};
int main(int argc,char** argv){
    assert(argc==5);
    ifstream in(argv[1],ios::binary|ios::ate);
    assert(in&&in.tellg()>64&&size_t(in.tellg())%4==0);
    vector<U> src(size_t(in.tellg())/4);
    in.seekg(0);
    in.read((char*)src.data(),src.size()*4);
    assert(in&&src[0]==0x31564c53&&src[1]==1&&src[2]==src.size()&&src[15]==1);
    const float rate=stof(argv[3]);
    assert(rate>0&&rate<128);
    const bool fine=stoi(argv[4])==1;
    vector<U> dst(src.begin(),src.begin()+src[11]);
    dst[0]=0x32564c53;dst[1]=2;dst[12]=dst[11]+2*src[8];
    dst.resize(dst[12]);
    size_t next=src[11];
    uint64_t nBins=0,nRefs=0,nBits=0,nEmpty=0,maxLen=0;
    U v0=0,f0=0;
    auto value=[&](size_t x){return bit_cast<float>(src.at(x));};
    ifstream layout("sizes.bin",ios::binary);
    assert(layout);
    for(U s=0;s<src[14];++s){
        const U h=src[9]-(src[14]-s)*16;
        const U count=src[h+15];
        assert(count<=65535&&src[h+14]==src[11]+f0*3);
        array<U,2> totals;layout.read((char*)totals.data(),8);
        assert(layout&&totals[0]==v0&&totals[1]<=65535);
        float old=value(h+11);
        // Round up the old covered domain. Underflow and overflow retain
        // clamping in both readers.
        int nx=max(1,int(ceil(double(src[h+9])*rate/old)));
        int ny=max(1,int(ceil(double(src[h+10])*rate/old)));
        assert(uint64_t(nx)*ny<(1ull<<26));
        size_t start=dst.size();
        dst[h+9]=nx;dst[h+10]=ny;dst[h+11]=bit_cast<U>(rate);
        dst[h+12]=U(start);dst[h+13]=v0;dst[h+14]=src[11]+f0*2;
        dst.resize(start+size_t(nx)*ny+1);
        vector<vector<U>> list(size_t(nx)*ny);
        vector<Tri> t(count);
        vector<U> order(count);
        iota(order.begin(),order.end(),0);
        for(U i=0;i<count;++i){
            U a=src[next]&0x1fffffff,b=src[next+1],c=src[next+2],g=src[next]>>29;
            assert(g<6&&min({a,b,c})>=v0&&max({a,b,c})<v0+totals[1]);
            next+=3;
            dst[src[11]+2*(f0+i)]=(a-v0)|((b-v0)<<16);
            dst[src[11]+2*(f0+i)+1]=(c-v0)|(g<<16);
            int j=0;
            for(auto id:{a,b,c}){
                size_t at=src[9]+2*id;
                t[i].p[j++]={value(at),value(at+1)};
            }
            t[i].ready();
        }
        stable_sort(order.begin(),order.end(),[&](U a,U b){return t[a].area>t[b].area;});
        for(U i:order){
            auto& f=t[i];
            int firstX=clamp(int(floor((f.lo[0]-2.e-6)*rate)),0,nx-1);
            int firstY=clamp(int(floor((f.lo[1]-2.e-6)*rate)),0,ny-1);
            int lastX=clamp(int(floor((f.hi[0]+2.e-6)*rate)),0,nx-1);
            int lastY=clamp(int(floor((f.hi[1]+2.e-6)*rate)),0,ny-1);
            for(int y=firstY;y<=lastY;y++)for(int x=firstX;x<=lastX;x++){
                U mask=fine?0u:65535u;
                if(fine)for(int j=0;j<16;++j){
                    if(f.possible(4*x+(j&3),4*y+(j>>2),.25/rate))mask|=1u<<j;
                }
                if(mask)list[x+nx*y].push_back(i|(mask<<16));
                else ++nEmpty;
            }
        }
        dst[start]=U(dst.size());
        for(auto& bin:list){
            for(U ref:bin)nBits+=popcount(ref>>16);
            ++nBins;
            nRefs+=bin.size();
            maxLen=max(maxLen,uint64_t(bin.size()));
            dst.insert(dst.end(),bin.begin(),bin.end());
            dst[++start]=U(dst.size());
        }
        v0+=totals[1];f0+=count;
    }
    assert(v0==src[7]&&f0==src[8]&&next==src[12]&&dst.size()<=0x7fffffffull/4);
    dst[2]=U(dst.size());
    cout<<"bytes "<<dst.size()*4<<" bins "<<nBins<<" refs "<<nRefs<<" maxLen "<<maxLen<<" AABBexcluded "<<nEmpty
        <<" bits "<<nBits<<" avg "<<double(nRefs)/nBins<<" fine "<<double(nBits)/(nBins*16)<<endl;
    ofstream out(argv[2],ios::binary);
    out.write((const char*)dst.data(),dst.size()*4);
    out.close();
    assert(out);
}
