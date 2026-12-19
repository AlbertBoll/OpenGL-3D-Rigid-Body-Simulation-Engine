// Runtime-only acceleration of validated SLM1 and SLM2 line segments.
// A side owns its segment range exclusively. Replace ranges in place
// only when the complete index and its exact endpoints fit in the same space.
// No change to the companion, tap order, cut orientation or radial records.
namespace GEngine::SurfaceFile
{
    class CutIndex
    {
        using Point = std::array<unsigned,2>;
        struct Segment {
            Point a,b;
            unsigned pair;
        };
        std::vector<Segment> edges;
        std::vector<Point> points;
        std::vector<unsigned> index,nodes;

        unsigned PointId(Point p) {
            // Bit identity, including the sign of zero. No epsilon welding.
            const auto mask=unsigned(index.size()-1);
            unsigned h=(p[0]*0x9e3779b1u)^std::rotl(p[1]*0x85ebca77u,13);
            h=(h^(h>>16))&mask;
            while(index[h]!=~0u){
                if(points[index[h]]==p)return index[h];
                h=(h+1)&mask;
            }
            index[h]=unsigned(points.size());
            points.push_back(p);
            return index[h];
        }

        static float Value(unsigned word){return std::bit_cast<float>(word);}
        unsigned Pack(std::span<unsigned> range) {
            const auto count=unsigned(range.size()/4);
            edges.clear();points.clear();nodes.clear();
            index.assign(std::bit_ceil(count*4u),~0u);
            for(unsigned i=0;i<count;i++){
                const Point a{range[4*i],range[4*i+1]},b{range[4*i+2],range[4*i+3]};
                const auto first=PointId(a),last=PointId(b);
                edges.push_back({a,b,first|(last<<16u)});
            }
            if(points.size()>65536u || 2*points.size()+count>=range.size())return 0;
            const unsigned groups=(count+31u)/32u;
            const unsigned spare=unsigned(range.size()-count-2*points.size());
            if(spare<4+16*groups)return 0;
            const unsigned buckets=spare>=4+32*groups ? 8 : 4;
            float lo[2]{},hi[2]{},scale[2]{};
            for(unsigned i=0;i<2;i++){
                lo[i]=hi[i]=Value(points.front()[i]);
                for(auto p:points){
                    lo[i]=std::min(lo[i],Value(p[i]));
                    hi[i]=std::max(hi[i],Value(p[i]));
                }
                // Exclude extreme and degenerate axes. Keep spills in
                // the first / last bucket, including queries outside the box.
                if(!(hi[i]-lo[i]>=1.e-5f && std::abs(lo[i])<=1.e5f && std::abs(hi[i])<=1.e5f))return 0;
                scale[i]=float(buckets)/(hi[i]-lo[i]);
                nodes.push_back(std::bit_cast<unsigned>(lo[i]));
            }
            for(auto v:scale)nodes.push_back(std::bit_cast<unsigned>(v));
            const auto offset=4*buckets*groups;
            nodes.resize(4+offset+count);
            for(unsigned i=0;i<count;i++){
                const auto& edge=edges[i];
                const auto group=i/32u;
                const auto bit=1u<<(i%32u);
                for(unsigned axis=0;axis<2;++axis){
                    const float l=std::min(Value(edge.a[axis]),Value(edge.b[axis]));
                    const float h=std::max(Value(edge.a[axis]),Value(edge.b[axis]));
                    // Round the endpoints outwards by more than FP32 bin
                    // arithmetic error. Lookup is just a conservative filter.
                    const auto first=unsigned(std::max(0.f,(l-lo[axis])*scale[axis]-.0001f));
                    const auto last=std::min(buckets-1,unsigned((h-lo[axis])*scale[axis]+.0001f));
                    for(unsigned k=first;k<buckets;++k)nodes[4+(axis*buckets+k)*groups+group]|=bit;
                    for(unsigned k=0;k<=last;++k)nodes[4+((axis+2)*buckets+k)*groups+group]|=bit;
                }
                nodes[4+offset+i]=edge.pair;
            }
            if(nodes.size()+2*points.size()>range.size())return 0;
            auto out=std::copy(nodes.begin(),nodes.end(),range.begin());
            for(auto p:points)out=std::copy(p.begin(),p.end(),out);
            return count|(buckets==8 ? 0x20000000u : 0);
        }
    public:
        void Prepare(std::span<unsigned> detail) {
            // ValidMasks proved the disjoint, bounded spans. A segment
            // occupies 16 bytes, so bit 30 cannot be a file count.
            for(size_t p=detail[5];p<detail[6];p+=19){
                auto& count=detail[p+16];
                if(count<16 || count>65535 || !detail[p+18])continue;
                auto words=detail.subspan(detail[6]+4ull*detail[p+15],4ull*count);
                if(auto size=Pack(words))count=0x40000000u|size;
            }
        }
    };
}
