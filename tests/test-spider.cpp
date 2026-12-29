#include "Fixture.hpp"
namespace sim {
// A spider level using GD's teleport rule: a beam 8 units wide looks for the
// far surface, and the first hazard inside it catches the player.
constexpr float floorY=105,ceilingY=285,speed=311.58f;
struct Level {
    Session s;
    int rate,n;
    std::vector<int> clicks;
    int replays=0;
    float x(int i)const{return 100+speed*(i+1)/rate;}
    static Box body(float x,float y){return {x-15,y-15,x+15,y+15};}
    Level(int physics,std::vector<int> presses):rate(physics),clicks(presses){
        n=clicks.back()+rate/3;
        s.tps=240;s.rate=rate;s.group=5;s.guarded=true;
        for(int k=0;k<60;++k)for(float y:{floorY-20,ceilingY+20}){
            auto o=s.ed.createObject(8,{60+10.f*k,y},true);
            o->m_objectType=GameObjectType::Solid;
        }
        bool top=false;size_t next=0;
        for(int i=0;i<n;++i){
            if(next<clicks.size() && clicks[next]==i){top=!top;++next;
                s.tape.inputs.push_back({i,1,true,true});s.tape.inputs.push_back({i,1,true,false});}
            s.tape.tick(1.f/rate);
            s.tape.sample(0,body(x(i),top?ceilingY:floorY));
        }
        s.recordStamp=s.stamp();
    }
    std::vector<GameObject*> spikes(){
        std::vector<GameObject*> out;
        for(auto& o:s.ed.store)if(o->present && o->m_objectType==GameObjectType::Hazard)out.push_back(o.get());
        return out;
    }
    void run(){
        while(s.mode==Mode::test){
            assert(++replays<4000);
            s.actions.reset(s.tape.inputs,s.trials.at(s.testIndex));
            s.suggestion.reset();s.gates.reset();s.trailTick={-1,-1};s.failure.clear();
            s.failTick=-1;s.cursor=0;s.checksMade=0;
            bool scan=s.stage==Session::Stage::diagnose;
            auto hazards=spikes();
            std::vector<Box> boxes;for(auto o:hazards)boxes.push_back(rect(o));
            float y=floorY,px=100;
            for(int i=0;i<s.expectedSteps();++i){
                s.tick=i;s.seen=0;
                if(s.refreshing)s.refreshed->tick(s.tape.steps[i].dt);
                bool hit=false;
                while(s.cursor<int(s.actions.size()) && s.actions[s.cursor].tick==i){
                    if(!s.actions[s.cursor++].down)continue;
                    float to=y==floorY?ceilingY:floorY;
                    Box beam{px-4,std::min(y,to)+13,px+4,std::max(y,to)+15};
                    CCArray seen;
                    for(auto o:hazards)if(rect(o).touches(beam))seen.addObject(o);
                    hit|=s.filterBeam(&seen,beam)->count()>0;
                    y=to;
                }
                px=x(i);
                auto b=body(px,y);
                for(size_t k=0;k<boxes.size();++k)if(boxes[k].touches(b)){
                    if(!scan){hit=true;break;}
                    auto& c=s.contacts[hazards[k]];c.uid=hazards[k]->m_uniqueID;c.type=8;c.add(i,0,b,boxes[k]);
                }
                ++s.checksMade;
                s.collision(0,b,b,hit);
                if(hit || !s.failure.empty())break;
            }
            s.nativeLists=true;s.afterReplay();
        }
    }
    void verified(){
        if(!s.reportReady)std::cout<<s.status<<std::endl;
        assert(s.reportReady && s.hasBaseline && s.status.starts_with("0 deaths"));
        for(auto const& c:s.checks)if(!c.oneFrame(true))std::cout<<"open click at "<<s.tape.inputs[c.event].tick<<" early "<<int(c.early)<<" late "<<int(c.late)<<" skip "<<int(c.skipped)<<std::endl;
        for(auto const& c:s.checks)assert(c.oneFrame(true));
        assert(s.checks.size()==clicks.size() && int(spikes().size())==s.placed);
        // Nothing may sit in the path of a recorded teleport.
        for(int at:clicks)for(auto o:spikes())
            assert(!rect(o).touches({x(at-1)-4,floorY,x(at-1)+4,ceilingY}));
    }
};
}
int main(){
    using namespace sim;
    for(int rate:{240,1200,20000})for(int offset:{0,3,7,11,16}){
        std::vector<int> presses;
        for(int k=1;k<=6;++k)presses.push_back(rate/240*(k*47+offset*(k%3)));
        Level l(rate,presses);auto& s=l.s;
        assert(s.buff());l.run();l.verified();
        int first=s.placed,replays=l.replays;
        std::cout<<"Spider "<<rate<<" TPS +"<<offset<<": "<<s.status<<" / "<<replays<<" replays"<<std::endl;
        if(offset)continue;
        // Pressing Buff again replaces the corridor instead of stacking one.
        assert(s.buff());l.run();l.verified();assert(s.placed==first);
        s.spikeSpacing=250;assert(s.buff());l.run();l.verified();assert(s.placed<first);
        s.spikeSpacing=20;assert(s.buff());l.run();l.verified();assert(s.placed>first);
        // An edited level is scanned again before anything is placed.
        s.ed.createObject(8,{900,900},true)->m_objectType=GameObjectType::Solid;
        assert(s.buff() && s.refreshing && s.rebuild);l.run();l.verified();
        // An older corridor from a previous session, with one spike in a beam.
        s.batch=nullptr;Box r;auto bad=s.spike({l.x(presses[0]-1),195},r);assert(bad);
        assert(s.buff());l.run();l.verified();assert(!bad->present);
        // A spike that hits the route during the cycle is moved or dropped.
        s.spikeSpacing=89;assert(s.buff());
        auto killer=s.spike({l.x(20),floorY},r);s.batch->m_objects->addObject(killer);++s.placed;
        s.builtStamp=s.stamp();l.run();l.verified();
        // Hazards that belong to the level are never touched.
        auto foreign=s.ed.createObject(8,{l.x(30),floorY},true);
        foreign->m_boxOffsetCalculated=false;foreign->dirty=true;foreign->sx=foreign->sy=.25f;
        auto& hit=s.contacts[foreign];hit.uid=foreign->m_uniqueID;hit.type=8;hit.add(30,0,rect(foreign),rect(foreign));
        s.recordStamp=s.builtStamp=s.stamp();
        assert(!s.buff() && foreign->present && s.status.starts_with("Original"));
    }
}
