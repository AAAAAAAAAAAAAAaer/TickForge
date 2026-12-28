#include "Fixture.hpp"
#include <limits>
namespace sim {
constexpr float dt=1.f/240;
void route(Session& s){
    s.tps=s.rate=240;s.group=19;s.guarded=true;
    for(int i=0;i<160;++i){
        float x=60+1.25f*i;
        s.tape.tick(dt);
        s.tape.sample(0,{x-5,95,x+5,105});
        s.tape.frames.push_back(dt);
    }
    s.tape.inputs={{32},{90,1,true,false}};
    s.builtStamp=s.recordStamp=s.stamp();
}
GameObject* obstacle(Session& s,int i){
    auto pos=s.tape.steps[i].primary;
    auto o=s.ed.createObject(8,{pos.x(),pos.y()},true);
    o->m_boxOffsetCalculated=false;o->dirty=true;
    o->sx=o->sy=.25f;
    auto& hit=s.contacts[o];
    hit.uid=o->m_uniqueID;hit.type=o->m_objectID;
    hit.add(i,0,pos,rect(o));
    s.builtStamp=s.recordStamp=s.stamp();
    return o;
}
void transactions(){
    for(int fault=0;fault<9;++fault){
        Session s;route(s);
        auto a=obstacle(s,20);
        auto b=obstacle(s,75);
        if(fault==1)s.ed.m_lockedLayers.assign(10000,true);
        if(fault==2)s.ed.failAtObject=6;
        if(fault==3)s.ed.reject=7;
        if(fault==4)s.ed.rejectMoveNumber=2;
        if(fault==5)UndoObject::rejectUndo=true;
        if(fault==6){b->m_editorLayer=6;s.ed.m_lockedLayers[6]=true;}
        if(fault==7)s.tps=999999;
        if(fault==8)s.contacts[a].uid=-6;
        s.builtStamp=s.recordStamp=s.stamp();
        auto capture=s.ed.getLevelString();
        // Reject hand-placed obstacles before a paste or correction.
        assert(!s.prime() && !s.ed.history.count());
        // Exercise the transaction separately using two owned contacts.
        for(auto* o:{a,b}){
            o->m_isHide=o->m_hasNoGlow=o->m_isDontFade=o->m_isDontEnter=true;
            o->group=s.group;
        }
        s.builtStamp=s.recordStamp=s.stamp();
        capture=s.ed.getLevelString();
        s.scanned=true;
        s.original=std::make_unique<Guard>();
        assert(s.original->protect(s.tape));
        assert(s.ed.getLevelString()==capture && !s.ed.history.count());
        bool ok=s.build();
        UndoObject::rejectUndo=false;
        assert(ok==(fault==0));
        if(!ok){
            assert(!s.status.empty() && !s.reportReady);
            assert(s.ed.live==2 && s.ed.history.count()==0 && !s.batch && !s.placed);
            assert(a->present && b->present && s.ed.getLevelString()==capture);
            if(fault==4){
                s.ed.rejectMoveNumber=-1;
                assert(s.prime() && s.repairOnly && s.moved==2);
            }
        }else{
            assert(s.ed.history.count()==2 && s.moved==2 && s.placed>0);
            assert(s.original->safe(rect(a),fineGap) && s.original->safe(rect(b),fineGap));
            assert(s.ed.history.lastObject()==s.batch);
        }
    }
    Session s;route(s);s.tps=999999;s.routeOnly=true;
    assert(s.prime() && s.build());
    Session stale;route(stale);auto obj=obstacle(stale,8);
    obj->pos.x+=1;
    assert(!stale.prime() && !stale.ed.history.count());
    Session other;route(other);
    other.hazardLayer=4;other.group=18;Box shape;
    auto adjacent=other.spike({90,109},shape);
    auto block=other.ed.createObject(8,{90,109},true);
    block->m_objectType=GameObjectType::Solid;
    other.group=19;other.recordStamp=other.stamp();
    assert(other.prime() && !other.repairOnly && other.group==19);
    assert(!other.contacts.contains(adjacent));
    other.group=18;
    assert(other.prime() && other.repairOnly && other.moved==1);
    std::cout<<"Transactional placement, foreign groups, stale handles, rollback and retry passed.\n";
}
void interruption(){
    Loader::get()->loaded=true;
    using namespace eclipse;
    config::bypass=false;config::rate=360;config::noclip=true;
    {
        Session s;route(s);
        s.importRate=480;s.startTiming();s.begin();
        assert(s.running && config::bypass && config::rate==480 && !config::noclip);
        s.ed.m_playbackMode=PlaybackMode::Not;
        s.manualStop();
        assert(s.mode==Mode::idle && !s.reportReady && !s.running && !s.pending);
        assert(!config::bypass && config::rate==360 && config::noclip);
        s.startTiming();s.begin();s.ed.m_isPaused=true;s.update(dt);
        assert(s.mode==Mode::idle && config::noclip && !config::bypass && config::rate==360);
        s.ed.m_isPaused=false;s.ed.canPlay=false;s.startTiming();s.begin();
        assert(!s.running && s.mode==Mode::idle && !s.reportReady);
        assert(config::noclip && !config::bypass && config::rate==360);
        s.ed.canPlay=true;
        __internal__::getVTable().Config_getDoubleInternal=false;
        s.startTiming();s.begin();assert(s.mode==Mode::idle && !s.running && !s.reportReady);
        __internal__::getVTable()={};
        s.startTiming();s.begin();assert(!config::noclip);
    }
    assert(config::noclip && !config::bypass && config::rate==360);
    {
        Session s;Macro m;m.rate=120;m.events={{2,1,true,true,true},{8,1,true,false,true}};m.presses=1;
        s.launchMacro(std::move(m));s.begin();
        assert(s.importing && s.running && config::rate==120);
        s.onCommand(1.f/120);s.ed.m_gameState.m_currentProgress=4;s.importDue();
        assert(s.macroAt==1 && s.ed.one.keys==std::vector<int>{1});
        s.ed.m_playbackMode=PlaybackMode::Not;s.manualStop();
        assert(!s.importing && s.tape.steps.empty() && !s.reportReady && !s.ed.live);
        assert(config::noclip && !config::bypass && config::rate==360);
    }

    {
        Session s;route(s);s.importRate=480;s.startTiming();s.begin();
        assert(config::bypass && config::rate==480);
        config::rate=360; // External change between trials.
        assert(!s.matchPhysics());
        s.finish("Physics changed");
        assert(!config::bypass && config::rate==360 && config::noclip);
    }
    Loader::get()->loaded=false;
    std::cout<<"Stop, pause, failed playtest, unavailable API, destructor and import cancellation restore settings.\n";
}
// Model a fixed-rate accumulator with a different initial remainder on
// every trial. Real editor callbacks are validated separately in the game.
void bypassFrames(){
    for(double hz:{6000.,50000.}){
        Session s;s.importRate=hz;
        for(int i=0;i<int(hz);++i)s.tape.tick(float(1/hz));
        double capture=.74;
        int end=-1;
        for(int i=0;i<60;++i){
            float delta=float((1.+.02*((i%3)-1))/60.);
            s.tape.frames.push_back(delta);
            capture+=delta*hz;
            end+=int(capture);capture-=int(capture);
            s.tape.frameEnds.push_back(end);
        }
        assert(end==int(hz)-1);
        s.rate=int(hz);s.indexReplay();assert(s.replayHz==hz);
        for(int trial=1;trial<100;++trial){
            double remainder=trial/100.;
            s.frame=0;s.tick=-1;
            for(int i=0;i<60;++i){
                remainder+=s.replayFrame()*hz;
                int n=int(remainder);
                remainder-=n;s.tick+=n;
                assert(s.tick==s.tape.frameEnds[i]);
            }
            assert(s.exhausted());
        }
    }
}
void recordedBypass(){
    Session s;
    s.rate=20000;s.tps=240;
    // Regression: the recording is independent of the selected timing grid.
    for(int i=0;i<244568;++i){
        s.tape.tick(1.f/20000);
        if(i%100==99 || i==244567){
            s.tape.frames.push_back(.005f);
            s.tape.frameEnds.push_back(i);
        }
    }
    s.indexReplay();
    assert(s.replayHz==20000);
    s.tick=-1;s.frame=0;
    for(int attempt=0;!s.exhausted() && attempt<10000;attempt++){
        auto previous=s.tick;
        int count=std::lround(s.replayFrame()*20000);
        if(attempt%7)s.tick+=std::min(64,count);
        bool ready=s.acknowledgeFrame(previous);
        if(ready)assert(s.tick==s.tape.frameEnds.at(s.frame-1));
        else assert(s.tick<s.tape.frameEnds.at(s.frame));
    }
    assert(s.exhausted() && s.tick==244567 && s.failure.empty());
    s.frame=0;s.tick=-1;
    for(int i=0;i<30;++i){
        s.replayFrame();
        assert(!s.acknowledgeFrame(-1));
    }
    assert(s.frame==0 && !s.failure.empty());
    s.tape.steps[40].dt*=.5f;
    s.indexReplay();assert(!s.replayHz);
    s.tape.steps[40].dt=1.f/20000;
    s.queues[1]={{.001}};
    s.indexReplay();assert(!s.replayHz);
}
void deferredClock(){
    Session s;
    s.rate=20000;s.tps=240;
    for(int i=0;i<1200;++i)s.tape.tick(.00005f);
    s.tape.frames={.02f,.02f,.02f};
    s.tape.frameEnds={-1,399,799};
    s.indexReplay();
    assert(s.deferred && s.replayHz==20000);
    assert((s.tape.frameEnds==std::vector<int>{399,799,1199}));
    s.frame=0;s.tick=-1;
    for(int i=0;i<3;++i){
        int old=s.tick;
        assert(s.replayFrame()==.02f);
        assert(!s.exhausted());
        s.tick+=400;
        assert(s.acknowledgeFrame(old));
    }
    assert(s.exhausted());
    s.mode=Mode::test;s.seen=1;
    s.onCommand(.00005f);
    assert(s.failure.empty() && s.tick==1199 && s.previousEnd==-2);
    s.previousEnd=799;s.seen=0;s.onCommand(.00005f);
    assert(!s.failure.empty());
}
void invalidData(){
    for(double hz:{6000.,50000.}){
        Session f;route(f);f.importRate=hz;
        f.rate=int(hz);f.replayHz=hz;
        f.tape.frames={float(80.45/hz),float(79.55/hz)};
        f.tape.frameEnds={79,159};f.tick=-1;
        assert(f.replayFrame()==float(80/hz));
        // If a bypass returned a tick fewer than requested, target the
        // recorded end of the second frame rather than adding a fixed delta.
        f.tick=78;
        assert(f.replayFrame()==float(81/hz));
        f.tick=159;assert(f.exhausted());
        f.onCommand(float(1/hz));assert(!f.failure.empty());
    }
    {
        Session f;route(f);obstacle(f,25);f.mode=Mode::test;
        f.readOnly=true;f.stage=Session::Stage::diagnose;
        f.failRun("Check detected a contact");
        assert(f.contacts.size()==1 && !f.prime());
    }
    for(float bad:{NAN,INFINITY,-1.f}){
        Session s;s.mode=Mode::record;s.saveFrame(bad);assert(s.invalid);
        Session t;t.mode=Mode::record;t.onCommand(bad);assert(t.invalid);
    }
    Session s;s.mode=Mode::record;s.ed.m_clickBetweenSteps=true;
    s.ed.m_timestamp=3;s.ed.m_queuedButtons={{3.125},{3.25}};
    s.saveFrame(.008f);s.ed.m_queuedButtons.clear();s.ed.m_timestamp=5;
    assert(s.replayFrame()==.008f);
    assert(s.ed.m_queuedButtons.size()==2 && s.ed.m_queuedButtons.front().m_timestamp==5.125);
    s.ed.m_queuedButtons={{NAN}};
    s.saveFrame(.001f);assert(s.invalid);
    Session t;route(t);t.startTiming();t.begin();
    t.tick=30;t.frame=int(t.tape.frames.size());assert(t.exhausted());
    t.tick=158;assert(!t.exhausted());assert(t.replayFrame()==dt && t.exhausted());
    t.tick=159;t.onCommand(dt);assert(!t.failure.empty());
    Session u;route(u);u.startTiming();u.begin();u.tick=33;u.playInputs();
    assert(!u.failure.empty());u.afterReplay();assert(!u.reportReady && !u.hasBaseline);
    Session v;route(v);v.startTiming();v.begin();
    int invalidCount=3;std::vector<GameObject*> list;
    v.inspectCandidates(list,invalidCount,0);assert(!v.failure.empty());
    Session w;route(w);w.startTiming();w.begin();
    w.tick=0;w.damage();w.collision(0,{0,0,1,1},{0,0,1,1},true);w.afterReplay();
    assert(w.mode==Mode::idle && !w.reportReady && w.ed.history.count()==0);

    Session missing;route(missing);missing.startTiming();missing.begin();
    missing.onCommand(dt);missing.onCommand(dt);
    assert(!missing.failure.empty());
    missing.afterReplay();assert(!missing.reportReady);
    Session report;route(report);
    assert(report.reportCSV().empty());
    report.guarded=true;report.checks.push_back({0,Result::blocked,Result::blocked,Result::blocked,1,true});
    report.reportReady=report.hasBaseline=true;
    auto csv=report.reportCSV();
    assert(csv.find("frame,seconds,target_tps") == 0);
    assert(csv.find(",240,1,1,press,1,blocked,blocked,blocked,1,1")!=std::string::npos);
    report.ed.createObject(8,{200,200},true);
    assert(report.reportCSV().empty());
    std::cout<<"Invalid dt, timestamps, end-of-tape, missed actions, corrupt collision lists and drift passed.\n";
}
}
int main(){
    sim::transactions();
    sim::interruption();
    sim::bypassFrames();
    sim::recordedBypass();
    sim::deferredClock();
    sim::invalidData();
}
