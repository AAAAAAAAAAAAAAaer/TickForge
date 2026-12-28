#include "Forge.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace forge;

static Box player(float x,float y){return {x-5,y-5,x+5,y+5};}
int main(){
    for(int rate:{100000,123456,240000,500000,999998,999999}){
        Tape tape;
        for(int i=0;i<1000001;++i){
            tape.tick(1.f/rate);
            float x=65.f+float(312.*i/rate);
            float y=205+float(312.*std::abs(i%100000-50000)/rate);
            tape.sample(0,player(x,y));
        }
        assert(tape.rate()==rate);
        tape.inputs={{1},{500002},{999999}};
        for(int i=0;i<3;++i)for(int d:{-1,1}){
            assert(neighbor(tape,i,d,rate)==tape.inputs[i].tick+d);
            assert(neighbor(tape,i,d,rate==maxTPS?rate-1:rate+1)==-1);
        }
        Guard g;assert(g.protect(tape));
        assert(g.indexed>0);
        Shape shape{.75f,1.5f,0,0};
        Plan plan(shape,rate,.013f);
        plan.corridor(g,tape);
        assert(!plan.overflow && !plan.points.empty());
        for(auto p:plan.points)assert(g.safe(shape.at(p),.004f));
        std::cout<<rate<<" TPS, "<<tape.steps.size()<<" steps, "<<plan.points.size()<<" safe spikes"<<std::endl;
        if(rate==999999){
            std::mt19937 rng(45);
            for(int j=0;j<120;++j){
                float x=60+float(rng()%32500)/100;
                float y=173+float(rng()%7200)/100;
                float gap=j%2?fineGap:.004f;
                Box q=shape.at({x,y});
                bool safe=true;
                for(auto b:g.boxes)if(b.touches(q,gap)){safe=false;break;}
                assert(g.safe(q,gap)==safe);
            }
        }
    }
    Tape t;for(int i=0;i<20;++i)t.tick(1.f/4000);
    t.inputs={{8}};assert(neighbor(t,0,1,100000)==-1);
    t.inputs={{8},{8,1,true,false}};assert(neighbor(t,0,1,4000)==-1);
    GatePool pool;
    for(int i=0;i<1000000;++i)pool.observe(player(50,100+i*.001f),player(50,100),true);
    assert(pool.count<=pool.boxes.size() && pool.distance>999);
    pool.reset();assert(!pool.count && !pool.distance);
}
