#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <numeric>
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <span>
using namespace std;
using V=glm::dvec3;
using Q=glm::dvec2;
constexpr double offset=.00075;
struct Triangle{
    glm::vec3 x[3];
    V operator[](int k) const {return V(x[k]);}
    V areaNormal() const {return glm::cross(V(x[1])-V(x[0]),V(x[2])-V(x[0]));}
};
static_assert(sizeof(Triangle)==36);
struct Row{int start,count,first,opaque,two;};
struct Aabb{
    glm::vec3 lo{1.e20f},hi{-1.e20f};
    void add(glm::vec3 p){lo=glm::min(lo,p);hi=glm::max(hi,p);}
    void add(const Triangle& t){for(auto p:t.x)add(p);}
    bool outside(const Aabb& b)const{return glm::any(glm::greaterThan(lo,b.hi))||glm::any(glm::lessThan(hi,b.lo));}
    bool ray(V p,V inv,double end)const{
        V a=(V(lo)-p)*inv,b=(V(hi)-p)*inv;
        V l=glm::min(a,b),u=glm::max(a,b);
        return max({0.,l.x,l.y,l.z})<=min({end,u.x,u.y,u.z});
    }
};
struct Geometry{
    struct Node{ Aabb box; int left=0,first=0,size=0; };
    vector<Node> nodes;
    vector<int> order;
    vector<Triangle> tri;
    vector<Row> rows;
    vector<int> source;
    int count;
    int build(int begin,int end,vector<glm::vec3>& mid){
        int idx=int(nodes.size());
        nodes.emplace_back();
        Node item;
        Aabb range;
        for(int j=begin;j<end;++j){item.box.add(tri[order[j]]);range.add(mid[order[j]]);}
        if(end-begin<=10){
            item.first=begin;item.size=end-begin;
        }else{
            glm::vec3 s=range.hi-range.lo;
            int axis=s.x>s.y?0:1;
            if(s.z>s[axis])axis=2;
            int half=(begin+end)/2;
            nth_element(order.begin()+begin,order.begin()+half,order.begin()+end,[&](int a,int b){return mid[a][axis]<mid[b][axis];});
            build(begin,half,mid);
            item.left=build(half,end,mid);
        }
        nodes[idx]=item;
        return idx;
    }
    Geometry(const char* filename){
        int nr,n;
        ifstream r("input.txt");
        r>>n>>count>>nr;
        assert(r&&n>0&&nr>0&&count>0);
        tri.resize(n);source.assign(count,-1);rows.resize(nr);
        ifstream f(filename,ios::binary);
        f.read(reinterpret_cast<char*>(tri.data()),size_t(n)*sizeof(Triangle));
        assert(f&&f.peek()==EOF);
        for(auto& a:rows){
            r>>a.start>>a.count>>a.first>>a.opaque>>a.two;
            assert(r&&a.start>=0&&a.start+a.count<=n);
            if(a.first>=0){
                assert(a.opaque&&a.first+a.count<=count);
                iota(source.begin()+a.first,source.begin()+a.first+a.count,a.start);
            }
            if(a.opaque)for(int i=0;i<a.count;i++)order.push_back(a.start+i);
        }
        assert(*min_element(source.begin(),source.end())>=0);
        vector<glm::vec3> mid(n);
        for(int i:order)mid[i]=(tri[i].x[0]+tri[i].x[1]+tri[i].x[2])/3.f;
        nodes.reserve(order.size()/3);
        build(0,int(order.size()),mid);
        cout<<n<<" triangles, "<<order.size()<<" opaque, "<<nodes.size()<<" nodes\n"<<flush;
    }
    template<class Call>void visit(const Aabb& box,const Call& f,int i=0)const{
        auto& node=nodes[i];
        if(node.box.outside(box))return;
        if(node.size){
            for(int k=node.first;k<node.first+node.size;++k)f(order[k]);
        }else{visit(box,f,i+1);visit(box,f,node.left);}
    }
    bool hit(V p,V d,V inv,double start,double end,int i=0)const{
        auto& n=nodes[i];
        if(!n.box.ray(p,inv,end))return false;
        if(!n.size)return hit(p,d,inv,start,end,i+1)||hit(p,d,inv,start,end,n.left);
        for(int j=n.first;j<n.first+n.size;++j){
            const auto& t=tri[order[j]];
            V e=t[1]-t[0],h=t[2]-t[0],s=p-t[0],v=glm::cross(d,h);
            double a=glm::dot(e,v);
            if(abs(a)<1e-17)continue;
            double u=glm::dot(s,v)/a;
            if(u<0||u>1)continue;
            V w=glm::cross(s,e);
            double y=glm::dot(d,w)/a;
            if(y<0||u+y>1)continue;
            double z=glm::dot(h,w)/a;
            if(z>start&&z<end)return true;
        }
        return false;
    }
    bool blocked(V p,V q,double eps=1e-6)const{
        auto d=q-p;
        double n=glm::length(d);
        if(n<=2*eps)return false;
        d/=n;
        auto inv=d;
        for(int i=0;i<3;i++)inv[i]=d[i]==0?1e24:1/d[i];
        return hit(p,d,inv,eps,n-eps);
    }
};
template<class T>void put(ofstream& f,const T& t){f.write((const char*)&t,sizeof(T));}
template<class T>void emit(ofstream& f,const vector<T>& v){if(!v.empty())f.write((const char*)v.data(),sizeof(T)*v.size());}
