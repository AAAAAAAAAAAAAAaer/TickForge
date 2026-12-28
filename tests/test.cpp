#include "Forge.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace forge;
static Box square(float x,float y,float h=15){return {x-h,y-h,x+h,y+h};}
static void append(Tape& t,Box a,Box b={},float dt=1.f/240){
    t.tick(dt);
    t.sample(0,a);
    if(b.valid())t.sample(1,b);
}
static Shape spike{.75f,1.5f,0,-.375f};
static Tape wave(int tick,int n=660){
    Tape t;
    float y=120;
    for(int i=0;i<n;i++){
        if(i==tick || i==tick+61 || i==tick+132 || i==tick+192)t.inputs.push_back({i,1,true,i==tick||i==tick+132});
        if(i>=tick && i<tick+61)y+=1.3f;
        if(i>=tick+61 && i<tick+132)y-=1.3f;
        if(i>=tick+132 && i<tick+192)y+=1.3f;
        append(t,square(55+i*1.3f,y,5));
    }
    return t;
}
static bool clips(Plan const& plan,Tape const& t){
    for(auto p:plan.points)for(auto& s:t.steps)for(int j=0;j<2;j++)if(s.mask&(1<<j)){
        auto h=plan.shape.at(p);
        if(h.touches(t.before(s,j))||h.touches(t.after(s,j)))return true;
    }
    return false;
}
static Plan run(Tape const& t,int rate=240){
    Guard g;
    assert(g.protect(t));
    Plan plan(spike,rate,.035f);
    plan.build(g,t);
    assert(!plan.overflow && !plan.points.empty());
    assert(!clips(plan,t));
    for(auto p:plan.points) assert(g.safe(spike.at(p),.025f));
    return plan;
}
int main(){
    Tape t=wave(101);
    assert(t.rate()==240 && t.presses()==2);
    assert(neighbor(t,0,-1,240)==100 && neighbor(t,0,1,240)==102);
    assert(neighbor(t,0,-1,120)==99 && neighbor(t,0,1,60)==105);
    assert(neighbor(t,0,-1,144)==-1 && neighbor(t,0,1,360)==-1);
    assert(neighbor(t,0,-1,1)==-1 && neighbor(t,0,1,1)==-1);
    assert(shifted(t.inputs,{0,100,-1})[0].tick==100 && t.inputs[0].tick==101);
    auto w=run(t);
    assert(clips(w,wave(100)) && clips(w,wave(102)));
    Guard protectedRoute;
    assert(protectedRoute.protect(t));
    Box base=t.steps[42].primary;
    assert(!separatingGate(protectedRoute,spike,base,.012f));
    Box alt=base; alt.b+=.1f;alt.t+=.1f;
    auto gate=separatingGate(protectedRoute,spike,alt,.012f);
    assert(gate && protectedRoute.safe(spike.at(*gate),.012f) && spike.at(*gate).touches(alt));
    auto low=run(t,60);
    assert(low.points.size()<w.points.size());
    std::cout<<"Wave 240 / 60 TPS: "<<w.points.size()<<" / "<<low.points.size()<<" hazards\n";
    for(int rate:{60,120,240,360,480,1000}){
        Tape a;
        for(int i=0;i<rate*2;i++)append(a,square(40.f+300.f*i/rate,55.f),{},1.f/rate);
        a.inputs.push_back({rate,1,true,true});
        assert(a.rate()==rate && neighbor(a,0,-1,rate)==rate-1 && neighbor(a,0,1,rate)==rate+1);
        auto flat=run(a,rate);
        bool above=false,below=false;
        for(auto p:flat.points){
            auto h=spike.at(p);
            above|=std::abs(h.b-70.035f)<.005f;below|=std::abs(h.t-39.965f)<.005f;
            assert(p.y>70 || p.y<40);
        }
        assert(above && below);
        a.trim(rate);assert(a.inputs.empty());
    }
    Tape jump;
    for(int i=0;i<400;++i){
        float d=i-100;
        float y=std::max(0.f,d*(1.9f-.012f*d));
        append(jump,square(50+1.28f*i,15+y));
    }
    jump.inputs={{100,1,true,true},{144,1,true,false}};
    auto j=run(jump);
    for(int side:{-1,1}){
        Tape alt=jump;
        for(int i=0;i<398;i++) alt.steps[i].primary=square(50+1.28f*i,jump.steps[std::max(i-side,0)].primary.y());
        assert(clips(j,alt));
    }
    Tape dual;
    for(int k=0;k<840;k++){
        float x=60+1.33f*(k<420?k:840-k),y=100+63*std::sin(k*.022);
        append(dual,square(x,y,k>615?9:15),square(x,200-y,5));
        if(k==370)dual.sample(1,square(700,800),dual.after(dual.steps.back(),1));
        if(k%40==10)dual.inputs.push_back({k,1,(k/40)%2==0,k%160<80});
    }
    run(dual);
    Tape stress;
    std::mt19937 random(52);
    for(int i=0;i<1600;++i){
        float x=300+(random()%14000)*.05f,y=300+(random()%7000)*.05f;
        append(stress,square(x,y,3+random()%15));
    }
    run(stress);
    auto bad=stress; bad.steps[400].primary.r=NAN;
    Guard g;assert(!g.protect(bad));
    auto longRun=wave(80,240*180);
    assert(g.protect(longRun));
    Plan p(spike,240,.035f);p.build(g,longRun);
    for(auto s:p.points)assert(g.safe(spike.at(s),.025f));
    assert(!p.overflow);
    std::cout<<"180s simulation: "<<p.points.size()<<" hazards. All checks passed.\n";
}
