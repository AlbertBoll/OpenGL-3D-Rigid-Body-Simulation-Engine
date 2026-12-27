// Supplement the unrepresented sides with a small BSP. The source raster
// geometry does not change. Every leaf has a distinct interior sample.
#include "geometry.h"
#include <limits>
using U=uint32_t;
constexpr U leaf=0x80000000,barrier=0x40000000;
struct Risk{U lane;uint8_t scores[8];float area,span;};
struct Site{glm::vec3 p,n;};
struct Node{glm::vec3 n;float d;U neg,pos;};
struct Link{U lane,root,count,lines,reason;};
struct Split{V n;double d;};
static_assert(sizeof(Site)==24&&sizeof(Node)==24&&sizeof(Link)==20&&sizeof(Risk)==20);
using Poly=vector<V>;
struct Builder{
    const Geometry& g;
    double pitch;
    V n,shift;
    vector<Split> planes;
    vector<Site> sites;
    vector<Node> nodes;
    int depthMax=0;
    int invalid=0,marked=0,split=0,refused=0,accepted=0,level=0;
    double rejected=0.,supported=0.;
    ofstream link{"roots.bin",ios::binary};
    ofstream coords{"sites.bin",ios::binary};
    ofstream decision{"nodes.bin",ios::binary};
    Builder(const Geometry& input,double size):g(input),pitch(size){}
    static double side(const Split& s,V v){return glm::dot(s.n,v)-s.d;}
    void cuts(int id,const Poly& poly){
        planes.clear();
        Aabb box;
        for(V a:poly)box.add(glm::vec3(a+shift));
        box.lo-=.000012f;box.hi+=.000012f;
        g.visit(box,[&](int j){
            if(id==j||invalid)return;
            auto& b=g.tri[j];
            V o=poly.front()+shift;
            double ds[3]={glm::dot(n,b[0]-o),glm::dot(n,b[1]-o),glm::dot(n,b[2]-o)};
            double lo=min({ds[0],ds[1],ds[2]}),hi=max({ds[0],ds[1],ds[2]});
            if(lo>1.e-9||hi<-1.e-9)return;
            if(hi-lo<1.e-9){invalid=1;return;}
            V pts[6];int count=0;
            for(int x=0;x<3;x++){
                int y=(x+1)%3;
                if(abs(ds[x])<1.e-10)pts[count++]=b[x]-shift;
                else if((ds[x]>0)!=(ds[y]>0))pts[count++]=b[x]+(b[y]-b[x])*(ds[x]/(ds[x]-ds[y]))-shift;
            }
            if(count<2)return;
            V a=pts[0],edge(0.);
            for(int k=1;k<count;k++)
                if(glm::length(pts[k]-a)>glm::length(edge))edge=pts[k]-a;
            if(glm::length(edge)<1.e-9)return;
            // Clip the intersection segment against the source face. For a
            // two-sided owner, poly always follows its own oriented normal.
            double first=0.,last=1.;
            for(int i=0;i<3;i++){
                V axis=glm::normalize(glm::cross(n,poly[(i+1)%3]-poly[i]));
                double v=glm::dot(axis,a-poly[i]),s=glm::dot(axis,edge);
                if(abs(s)<1.e-14){if(v<-1.e-10)return;}
                else if(s>0)first=max(first,(-1.e-10-v)/s);
                else last=min(last,(-1.e-10-v)/s);
                if(last<first)return;
            }
            V v=glm::normalize(glm::cross(n,edge));
            if(!isfinite(v.x)){invalid=1;return;}
            double d=glm::dot(v,a);
            planes.push_back({v,d});
            if(planes.size()>512)invalid=2;
        });
    }
    pair<Poly,Poly> cut(const Poly& p,const Split& line){
        Poly left,right;
        V prev=p.back();
        double before=side(line,prev);
        for(V a:p){
            double now=side(line,a);
            if((now<0&&before>0)||(now>0&&before<0)){
                V b=prev+(a-prev)*(before/(before-now));
                left.push_back(b);right.push_back(b);
            }
            if(now<=0)left.push_back(a);
            if(now>=0)right.push_back(a);
            prev=a;before=now;
        }
        return {std::move(left),std::move(right)};
    }
    U branch(const Poly& p,size_t k,int depth,U base,U address){
        if(invalid)return 0;
        depthMax=max(depthMax,depth);
        if(depth>=30||p.size()<3||nodes.size()>=4096){invalid=3;return 0;}
        Split line{};
        bool physical=false;
        for(;k<planes.size();k++){
            line=planes[k];
            bool neg=false,pos=false;
            for(V pt:p){
                double d=side(line,pt);
                neg|=d<-1.e-9;pos|=d>1.e-9;
            }
            if(neg&&pos){physical=true;k++;break;}
        }
        if(!physical){
            // Subdivide long strips regardless of original mesh edge count.
            double longest=0.;
            V a(0.),b(0.);
            for(V u:p)for(V v:p){
                double d=glm::length(u-v);
                if(d>longest){a=u;b=v;longest=d;}
            }
            if(longest<=pitch){
                V sum(0.);double area=0.;
                for(size_t i=2;i<p.size();i++){
                    double w=glm::length(glm::cross(p[i-1]-p[0],p[i]-p[0]))*.5;
                    sum+=w*(p[0]+p[i-1]+p[i]);area+=w;
                }
                if(area<1.e-11){refused++;rejected+=area;return 0;}
                V center=sum/(3.*area);
                V fp(glm::vec3(center+shift));
                // A quantized site may not move through a cut. An ambiguous
                // sample stays unassigned. Never turn such a case into zero Q.
                for(const Split& s:planes){
                    double d=side(s,center),q=side(s,fp-shift);
                    if(abs(d)<.000004||d*q<=0.){
                        refused++;rejected+=area;return 0;
                    }
                }
                for(V v:p){
                    // With the entire region on one side of every cut, these
                    // additional interior sight lines test numeric and offset error.
                    if(g.blocked(fp,center*.03+v*.97+shift,1.e-7)){
                        refused++;rejected+=area;return 0;
                    }
                }
                supported+=area;
                U pos=leaf|(base+U(sites.size()));
                sites.push_back({glm::vec3(fp),glm::vec3(n)});
                return pos;
            }
            V normal=(a-b)/longest;
            line=Split{normal,glm::dot(normal,(a+b)*.5)};
        }
        auto [a,b]=cut(p,line);
        U id=U(nodes.size());
        nodes.push_back({glm::vec3(line.n),float(line.d),0u,0u});
        U left=branch(a,k,depth+1,base,address);
        U right=branch(b,k,depth+1,base,address);
        nodes[id].neg=left;nodes[id].pos=right;
        return (address+id+1u)|(physical?barrier:0u);
    }
    int run(const char* records){
        ifstream r(records,ios::binary);
        U base=0,address=0;
        double total=0.;
        Risk rec;
        while(r.read((char*)&rec,sizeof(rec))){
            invalid=0;
            U j=rec.lane>>1;
            assert(j<g.source.size());
            int id=g.source[j];
            auto& t=g.tri[id];
            int s=int(rec.lane&1);
            Poly poly{t[0],t[1+s],t[2-s]};
            n=glm::normalize(t.areaNormal())*(s?-1.:1.);
            shift=offset*n;
            total+=rec.area;
            sites.clear();nodes.clear();
            cuts(id,poly);
            if(!planes.empty())marked++;
            double old=supported,lost=rejected;
            U root=branch(poly,0,0,base,address);
            if(invalid||sites.empty()){
                supported=old;
                rejected=lost+rec.area;
                put(link,Link{rec.lane,0,0,U(planes.size()),invalid?U(invalid):4u});
                continue;
            }
            assert(root&&abs((supported-old)+(rejected-lost)-rec.area)<max(1.e-9,rec.area*.00005));
            accepted++;
            if(!nodes.empty())split++;
            put(link,Link{rec.lane,root,U(sites.size()),U(planes.size()),0});
            emit(decision,nodes);emit(coords,sites);
            base+=U(sites.size());address+=U(nodes.size());
            assert(address<barrier&&base<barrier);
        }
        cout<<"sites "<<base<<" nodes "<<address<<" cut "<<marked<<" accepted "<<accepted
            <<" split "<<split<<" refused leaves "<<refused<<" retained area "<<supported
            <<" rejected "<<rejected<<" total "<<total<<" max depth "<<depthMax<<"\n";
        return r.eof()&&decision&&coords&&link?0:1;
    }
};
int main(int argc,char** argv){
    assert(argc==4);
    Geometry g(argv[1]);
    double pitch=stod(argv[3]);
    assert(pitch>.001&&pitch<=1.);
    return Builder(g,pitch).run(argv[2]);
}
