#include "Forge.hpp"
#include <cassert>
#include <iostream>
using namespace forge;
void step(Tape& t,float x,float y,float w,float h,int p=0){
    if(!p)t.tick(1.f/720);
    t.sample(p,{x-w/2,y-h/2,x+w/2,y+h/2});
}
int main(){
    Shape shape{.75f,1.5f,0,0};
    for(bool vertical:{false,true})for(float w:{6.f,10.f,18.f,30.f}){
        float h=w*.83f;
        Tape t;
        for(int i=0;i<4000;++i)step(t,100+(vertical?0:i*.43f),100+(vertical?i*.43f:0),w,h);
        Guard g;assert(g.protect(t));Plan plan(shape,720,.013f);
        plan.corridor(g,t);
        assert(t.inputs.empty() && !plan.overflow && plan.points.size()>80);
        auto hold=t;
        hold.inputs={{12,1,true,true},{3960,1,true,false}};
        Plan held(shape,720,.013f);held.corridor(g,hold);
        assert(plan.points.size()==held.points.size());
        for(size_t i=0;i<plan.points.size();++i){
            assert(plan.points[i].x==held.points[i].x && plan.points[i].y==held.points[i].y);
        }
        float lo=100,hi=0;
        for(int side:{-1,1}){
            float prev=-1;
            for(auto q:plan.points){
                assert(g.safe(shape.at(q),.004f));
                float dir=vertical?q.x:q.y,pos=vertical?q.y:q.x;
                if((dir-100)*side<=0)continue;
                if(prev<0)assert(pos<=101);
                if(prev>0){
                    float gap=(pos-prev-(vertical?3.f:1.5f))/(vertical?h:w);
                    lo=std::min(lo,gap);hi=std::max(hi,gap);
                }
                prev=pos;
            }
            assert(prev>1819-(vertical?h+3:w+1.5f));
        }
        std::cout<<(vertical?"Vertical ":"Horizontal ")<<w<<" x "<<h<<", edge gaps "<<lo<<" to "<<hi<<std::endl;
        assert(lo>=.889 && hi<.95);
    }
    Tape both;
    for(int i=0;i<5000;i++){
        float x=100+i*.4f;
        step(both,x,120,i<2500?30:10,i<2500?30:10);
        step(both,x,320,8,8,1);
    }
    Guard g;assert(g.protect(both));Plan p(shape,720,.013f);p.corridor(g,both);
    int big=0,mini=0,dual=0;
    for(auto q:p.points){
        assert(g.safe(shape.at(q),.004f));
        if(q.y>200)dual++;
        else if(q.x<1100)big++;else mini++;
    }
    std::cout<<"Size change "<<big<<" then "<<mini<<" and second player "<<dual<<std::endl;
    assert(mini>big*2 && dual>mini*2);
}
