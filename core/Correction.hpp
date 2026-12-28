#pragma once
#include "Forge.hpp"
#include <queue>
#include <memory>
#include <map>
namespace forge {
inline Box translated(Box b,Spot offset){
    return {b.l+offset.x,b.b+offset.y,b.r+offset.x,b.t+offset.y};
}
struct Interval {int first,last;Box player,hazard;};
struct Contact {
    int uid=0,type=0;
    Box hazard{},player{};
    std::array<std::vector<Interval>,2> times;
    int earliest=INT32_MAX;
    bool solid=false;
    // If a trigger moves a hazard, remember the player's forbidden offsets
    // relative to that hazard, including changes in the hitbox dimensions.
    std::vector<Box> relative;
    Box prev{};
    void add(int tick,int p,Box a,Box b){
        if(tick<earliest){earliest=tick;player=a;hazard=b;}
        if(!b.same(hazard,0.f)){
            Box local{a.l-b.r,a.b-b.t,a.r-b.l,a.t-b.b};
            if(relative.empty() || !prev.same(local,0.f)){relative.push_back(local);prev=local;}
        }
        auto& v=times[p];
        if(v.empty() || v.back().last+1<tick)v.push_back({tick,tick,a,b});
        else v.back().last=std::max(tick,v.back().last);
    }
};
struct Correction {
    enum Result { found, impossible, incomplete };
    Result result=incomplete;
    Spot position{};
    unsigned probes=0;
};
// The editor's milligrid plus the unchanged coordinate on either axis.
// Best-first traversal visits candidate regions by minimum Euclidean distance.
// One colliding witness excludes a rectangle of grid positions, leaving
// at most four disjoint regions. This also finds diagonal exits at corners.
inline Correction closestClear(Spot origin,Box actual,Guard const& route,
                               Guard const* extra=nullptr,float gap=fineGap,
                               float bound=9999999.f,unsigned budget=100000){
    using I=int64_t;
    struct Region {I l,b,r,t;double cost;bool operator<(Region const& q)const{return cost>q.cost;}};
    Correction result;
    if(!actual.valid() || !(bound>=0 && bound<=9999999.f) ||
       !(gap>=0 && gap<=10000000.f) || !(origin.x>=0 && origin.x<=bound) ||
       !(origin.y>=0 && origin.y<=bound))return result;
    struct Axis {
        float at;
        I center;
        float value(I i)const{return i==center?at:float(double(i-(i>center))/1000.);}
    };
    auto axis=[](float x){return Axis{x,I(std::floor(double(x)*1000))+1};};
    auto X=axis(origin.x),Y=axis(origin.y);
    auto point=[&](Region r){return Spot{X.value(std::clamp(X.center,r.l,r.r)),Y.value(std::clamp(Y.center,r.b,r.t))};};
    std::priority_queue<Region> queue;
    auto push=[&](I l,I b,I r,I t){
        if(l>r || b>t)return;
        Region q{l,b,r,t,0};
        auto a=point(q);
        double dx=double(a.x)-origin.x,dy=double(a.y)-origin.y;
        q.cost=dx*dx+dy*dy;queue.push(q);
    };
    I limit=I(std::llround(double(bound)*1000));
    push(0,0,limit+(origin.x<=bound),limit+(origin.y<=bound));
    auto lower=[](I l,I r,auto predicate){
        while(l<r){I m=l+(r-l)/2;if(predicate(m))r=m;else l=m+1;}
        return l;
    };
    while(!queue.empty()){
        if(result.probes>=budget)return result;
        ++result.probes;
        auto q=queue.top();queue.pop();auto pos=point(q);
        auto box=translated(actual,{pos.x-origin.x,pos.y-origin.y});
        auto w=extra?extra->witness(box,gap):nullptr;
        if(!w)w=route.witness(box,gap);
        if(!w){
            if(!box.valid())return result;
            result.result=Correction::found;result.position=pos;return result;
        }
        I l=lower(q.l,q.r+1,[&](I i){return w->l<=actual.r+(X.value(i)-origin.x)+gap;});
        I r=lower(q.l,q.r+1,[&](I i){return w->r<actual.l+(X.value(i)-origin.x)-gap;});
        I b=lower(q.b,q.t+1,[&](I i){return w->b<=actual.t+(Y.value(i)-origin.y)+gap;});
        I t=lower(q.b,q.t+1,[&](I i){return w->t<actual.b+(Y.value(i)-origin.y)-gap;});
        if(l>=r || b>=t)return result;
        push(q.l,q.b,l-1,q.t);push(r,q.b,q.r,q.t);
        push(l,q.b,r-1,b-1);push(l,t,r-1,q.t);
    }
    result.result=Correction::impossible;
    return result;
}
}
