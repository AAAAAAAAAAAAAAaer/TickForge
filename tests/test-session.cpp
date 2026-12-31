#include "Fixture.hpp"
namespace sim {
Box square(int i,float y) {float x=100+1.3f*i;return {x-5,y-5,x+5,y+5};}
void simulate(int tps,bool identical,bool createOutline,bool drift){
    Session s;
    s.tps=tps;s.shape={.75f,1.5f,0,-.375f};s.mode=Mode::record;
    constexpr float dt=1.f/240;
    float y=200;
    for(int i=0;i<241;i++){
        s.onCommand(dt);
        if(i==55 || i==130){s.onInput(i==55,1,true);s.ed.held=i==55;}
        s.inside=false;
        if(!identical)y+=s.ed.held?1.3f:-.4f;
        Box r=square(i,y);
        s.collision(0,r,r,i==240);
    }
    assert(s.damaged && s.tape.steps.size()==240 && s.tape.inputs.size()==2);
    s.original=std::make_unique<Guard>();
    assert(s.original->protect(s.tape));
    s.mode=Mode::idle;
    if(createOutline){
        Plan plan(s.shape,tps,.035f);plan.build(*s.original,s.tape);
        assert(s.place(plan.points));
    }else assert(s.place({{110,700}}));
    s.releases=true;s.audit();
    int count=0;
    while(s.mode==Mode::test){
        assert(++count<=40 && !s.reportReady && s.windows.empty());
        s.ed.held=false;
        s.failTick=-1;s.tick=-1;s.seen=0;s.cursor=0;s.gates.reset();s.suggestion.reset();
        s.actions.reset(s.tape.inputs,s.trials[s.testIndex]);
        y=200;
        for(int i=0;i<240;i++){
            s.onCommand(dt);
            s.playInputs();
            if(!identical)y+=s.ed.held?1.3f:-.4f;
            if(i==3&&drift)y+=.5f;
            auto r=square(i,y);bool hit=false;
            for(auto& o:s.ed.store)if(o->present && o->m_objectID==8 && rect(o.get()).touches(r)){hit=true;break;}
            s.collision(0,r,r,hit);
            if(hit || !s.failure.empty())break;
        }
        s.checksMade=240;s.nativeLists=true;s.afterReplay();
    }
    std::cout<<s.status<<"  trials="<<count<<" extra="<<s.extra<<"\n";
    if(drift){assert(!s.hasBaseline && !s.reportReady && count==3);return;}
    assert(s.reportReady && int(s.windows.size())==s.liveCount);
    assert(s.liveCount==((identical || tps==144 || tps==360)?0:2));
    assert(s.hasBaseline);
    for(auto c:s.checks){
        if(identical)assert(!c.locked() && c.early==Result::open);
        else if(tps==144 || tps==360)assert(c.early==Result::unavailable && c.late==Result::unavailable);
        else assert(c.locked());
    }
}
void directCases(){
    Session s; s.mode=Mode::record;
    s.onPlayerInput(true,1,true,false); // reset outside command dispatch
    assert(s.tape.inputs.empty());
    s.onCommand(1.f/6000);
    {
        InputScope::Call queue(s.inputScope.queueDepth);
        { // Native layer -> pushButton for both icons
            s.onInput(true,1,true);
            InputScope::Call native(s.inputScope.layerDepth);
            s.onPlayerInput(true,1,true,false);
            s.onPlayerInput(true,1,false,false);
        }
        assert(s.tape.inputs.size()==1 && !s.tape.inputs[0].direct);
        // Eclipse issues both calls on a mirrored dual. Count once.
        s.onPlayerInput(false,1,true,false);
        s.onPlayerInput(false,1,false,false);
        s.onPlayerInput(true,1,true,false);
        s.onPlayerInput(true,1,false,false);
        {InputScope::Call nested(s.inputScope.playerDepth);s.onPlayerInput(false,1,true,false);}
        assert(s.tape.inputs.size()==3 && s.directPresses==1 && s.tape.presses()==2);
        s.onPlayerInput(true,2,false,true);
        s.onPlayerInput(true,3,true,true);
    }
    assert(s.tape.inputs.size()==5 && !s.tape.inputs[3].p1);
    s.ed.m_player2=&s.ed.two;s.ed.settings.m_twoPlayerMode=true;
    s.actions=s.tape.inputs; s.tick=0;s.playInputs();s.playInputs();
    assert(s.ed.held && s.ed.m_clicks==3 && s.ed.effects==4);
    assert(s.ed.one.keys==std::vector<int>({-1,1,3}));
    assert(s.ed.two.keys==std::vector<int>({2}));
    s.ed.settings.m_twoPlayerMode=false; s.ed.m_gameState.m_isDualMode=true;
    s.playDirect({0,1,true,false,true});
    assert(s.ed.one.keys.back()==-1 && s.ed.two.keys.back()==-1 && s.ed.effects==5);
}
void playback(std::vector<std::pair<int,int>> const& stream,int tps){
    Session s; s.mode=Mode::record;
    int index=0,presses=0;std::vector<int> wanted;
    for(int step=0;step<=stream.back().first;++step){
        s.onCommand(1.f/tps);
        {InputScope::Call q(s.inputScope.queueDepth);
        while(index<int(stream.size()) && stream[index].first==step){
            int k=stream[index++].second;
            wanted.push_back(k);
            presses+=k>0;
            s.onPlayerInput(k>0,std::abs(k),true,false);
            s.onPlayerInput(k>0,std::abs(k),false,false);
        }}
        s.inside=false;
    }
    assert(s.tape.inputs.size()==stream.size() && s.tape.presses()==presses && s.directPresses==presses);
    if(tps==50000){
        s.tps=tps;s.guarded=true;s.makeTrials();
        int total=0;
        for(auto c:s.checks){
            total+=c.clicks;
            if(c.clicks>1)std::cout<<"Swift Click x"<<c.clicks<<" at F"<<s.tape.inputs[c.event].tick<<std::endl;
        }
        assert(total==presses);
    }
    s.mode=Mode::test;
    s.actions=s.tape.inputs;
    for(int i=0;i<index;i++)assert(s.actions[i].tick==stream[i].first && s.actions[i].direct);
    for(s.tick=0;s.tick<=stream.back().first;s.tick++){s.playInputs();s.playInputs();}
    assert(s.ed.one.keys==wanted && s.ed.m_clicks==presses && s.ed.effects==index);
    std::cout<<"Playback "<<tps<<" TPS: "<<presses<<" presses, "<<index-presses<<" releases verified on exact steps."<<std::endl;
}
void checkDrift(){
    for(int rate:{100000,999999}){
        Session s;s.mode=Mode::test;s.tps=rate;s.trials.push_back({});
        float dt=1.f/rate;
        s.tape.tick(dt);
        auto b=square(4,200);
        s.tape.sample(0,b);
        s.onCommand(std::nextafter(dt,1.f));
        assert(!s.failure.empty());
        s.tick=-1;s.failure.clear();
        s.onCommand(dt);assert(s.failure.empty());
        auto moved=b;moved.l=std::nextafter(b.l,0.f);
        s.collision(0,b,moved,false);
        assert(!s.failure.empty());
    }
}
}
int main(){
    using namespace sim;
    directCases();checkDrift();
    std::vector<std::pair<int,int>> events;
    int frame,value;
    while(std::cin>>frame>>value)events.emplace_back(frame,value);
    if(events.empty())events={{0,-1},{14,1},{14,-1},{14,1},{68,-1},{97,1},{101,-1}};
    playback(events,240);
    playback(events,6000);
    playback(events,720);
    playback(events,50000);
    playback(events,10000);
    playback(events,100000);
    playback(events,999999);
    playback({{100,1},{400000,-1},{550001,1},{601000,-1}},999999);
    // Stretch the synthetic stress case within the recording step limit.
    int scale=std::min(25,int(maxSteps-1)/std::max(1,events.back().first));
    assert(scale>=1);
    for(auto& e:events)e.first*=scale;
    playback(events,240*scale);
    simulate(240,false,true,false);
    simulate(60,false,true,false);
    simulate(240,false,false,false);
    simulate(240,true,false,false);
    simulate(240,false,true,true);
    simulate(144,false,true,false);
    simulate(360,false,true,false);
}
