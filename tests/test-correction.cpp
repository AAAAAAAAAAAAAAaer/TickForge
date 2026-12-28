#include "Correction.hpp"
#include <iostream>
#include <cassert>
#include <random>
using namespace forge;
static double d2(Spot a,Spot b){
    double x=double(a.x)-b.x,y=double(a.y)-b.y;return x*x+y*y;
}
int main(){
    std::mt19937 gen(175376);
    auto coord=[](int i){return float(i/1000.);};
    auto rnd=[&](){return coord(gen()%21);};
    for(int r=0;r<1200;++r){
        Guard route,solids;
        route.solids=&solids;
        for(int j=0;j<8;++j){
            float x=rnd(),y=rnd();
            (j%2?route:solids).add({x,y,x+.005f,y+.007f});
        }
        Spot origin{rnd(),rnd()};
        if(r%2){origin.x+=.00038f;origin.y+=.00048f;}
        if(origin.x>.02f || origin.y>.02f)continue;
        auto b=Shape{.0012f,.0023f,0,0}.at(origin);
        auto best=closestClear(origin,b,route,nullptr,fineGap,.020f);
        double expected=1e9;
        for(int x=0;x<=21;++x)for(int y=0;y<=21;++y){
            Spot q{x==21?origin.x:coord(x),y==21?origin.y:coord(y)};
            auto box=translated(b,{q.x-origin.x,q.y-origin.y});
            if(route.safe(box,fineGap))expected=std::min(expected,d2(origin,q));
        }
        assert((best.result==Correction::impossible)==(expected==1e9));
        if(expected<1e9)assert(best.result==Correction::found && expected==d2(origin,best.position));
    }
    Contact c;
    for(int i:{0,1,1,2,4,6,7})c.add(i,0,{},{});
    c.add(2,1,{},{});
    assert(c.times[0].size()==3 && c.times[1].size()==1 && c.times[0][0].last==2);
    std::cout<<"Exhaustive milligrid reference and simultaneous contact ranges passed."<<std::endl;
    Guard g;
    for(int i=0;i<120000;++i){
        float x=1000+i*.00624f;
        g.add({x-5,x-5,x+5,x+5},true);
    }
    g.indexed=g.boxes.size();g.bounds.resize(4*((g.indexed+31)/32));g.indexRange(1,0,g.indexed);
    Spot origin{1350,1350};Shape shape{.75,1.5,0,0};
    auto result=closestClear(origin,shape.at(origin),g);
    std::cout<<"Dense wave correction: "<<result.probes<<" probes, "<<result.position.x<<","<<result.position.y<<std::endl;
    assert(result.result==Correction::found && g.safe(shape.at(result.position),fineGap));
    Guard blocked;
    blocked.addSolid({-10,-10,11000000,11000000});
    assert(closestClear(origin,shape.at(origin),blocked).result==Correction::impossible);
    assert(closestClear(origin,shape.at(origin),blocked,nullptr,fineGap,9999999,0).result==Correction::incomplete);
}
