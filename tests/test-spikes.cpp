#include "Fixture.hpp"
namespace sim {
#include "test-prune.inc"
#include "test-fine.inc"
void recoveryTests(){
    Session s;
    load(s,4000,700);
    s.group=70;s.hazardLayer=5;s.guarded=true;
    auto spawn=[&](float x,float y){Box r;return s.spike({x,y},r);};
    auto a=spawn(96,181),b=spawn(96,182),buried=spawn(135,200),unrelated=spawn(850,820);
    for(auto o:{a,b,buried,unrelated})o->m_isHide=true; // Legacy corridor
    auto solid=s.ed.createObject(1+7,{135,200},true);solid->m_objectType=GameObjectType::Solid;
    auto player=spawn(96,181);s.ed.m_player2=player;
    s.mode=Mode::record;
    std::vector<GameObject*> hits{a,b,unrelated,b};
    int n=4;s.beginContacts(player);s.inspectCandidates(hits,n,0);s.finishContacts(player);
    assert(!n && s.contacts.size()==2 && s.contacts[b].times[1].size()==1);
    assert(s.contacts[b].earliest==3999);
    s.mode=Mode::idle;s.recordStamp=s.stamp();
    assert(s.prime() && s.repairOnly && s.moved==3 && s.deleted==0);
    assert(s.ed.history.count()==1 && s.ed.live==6 && unrelated->pos.x==850);
    for(auto o:{a,b,buried})assert(s.original->safe(rect(o),fineGap));
    assert(!rect(buried).touches(rect(solid)));
    s.startBuff();assert(s.stage==Session::Stage::local && !s.reportReady);
    auto pass=[&](){
        s.checksMade=4000;s.failTick=-1;s.tick=3999;s.cursor=s.actions.size();s.seen=1;
        s.afterReplay();
    };
    pass();assert(s.stage==Session::Stage::timing);
    s.queueSpecial(Session::Stage::finalRun,0);
    s.failTick=200;s.afterReplay();
    assert(s.stage==Session::Stage::diagnose && !s.reportReady && s.firstUnsafe==200);
    auto late=spawn(120,195);late->m_isHide=true;s.builtStamp=s.stamp();
    auto& contact=s.contacts[late];contact.uid=late->m_uniqueID;contact.type=8;
    contact.add(230,0,rect(late),rect(late));pass();
    assert(s.stage==Session::Stage::local && s.moved==4);
    pass();s.queueSpecial(Session::Stage::finalRun,0);
    s.usingEclipse=true;eclipse::config::noclip=true;pass();assert(!s.reportReady);
    s.usingEclipse=true;eclipse::config::noclip=false;s.queueSpecial(Session::Stage::finalRun,0);pass();
    assert(s.reportReady && s.hasBaseline && s.status.starts_with("0 deaths"));
    s.routeOnly=true;s.startTiming();
    assert(s.stage==Session::Stage::finalRun && s.trials.size()==1 && !s.reportReady);
    s.resume.skipped=4;pass();assert(!s.reportReady);
    s.resume.skipped=0;s.startTiming();pass();
    assert(s.reportReady && s.status.find("1F off")!=std::string::npos);
    std::cout<<"Two simultaneous hazards, buried spike, new collision and mandatory damage-on final passed."<<std::endl;
    for(bool slope:{false,true}){
        Session q;load(q,4000,700);q.guarded=true;
        auto block=q.ed.createObject(8,{122,204},true);
        block->m_objectType=slope?GameObjectType::Slope:GameObjectType::Solid;
        q.rebuildSolids();assert(q.build());
        for(auto o:q.batch->m_objects->items)if(static_cast<GameObject*>(o)->m_objectID==8)
            assert(!rect(static_cast<GameObject*>(o)).touches(rect(block)));
        q.suggestion=Spot{122,204};assert(!q.tighten());
    }
}
void layerTests(){
    Session s;
    auto& ed=s.ed;
    ed.m_currentLayer=4;
    ed.m_lockedLayers[3]=true;
    auto existing=ed.createObject(8,{300,50},true);
    existing->m_editorLayer=1;existing->m_editorLayer2=2;
    existing->m_objectType=GameObjectType::Other;
    load(s,3200,700);
    assert(s.build() && s.hazardLayer==5 && ed.m_currentLayer==4);
    assert(s.status.find("Layer 5")!=std::string::npos);
    assert(existing->m_editorLayer==1 && existing->m_editorLayer2==2);
    auto first=s.batch;
    assert(first->m_objects->count()>1);
    s.suggestion=Spot{100,350};
    assert(s.tighten() && ed.history.count()==1);
    for(auto obj:first->m_objects->items){
        auto o=static_cast<GameObject*>(obj);
        assert(o->m_editorLayer==5 && !o->m_editorLayer2 && (o->group==7 || o->m_objectID==1007));
    }
    // Place a new batch in the same level. Leave the first one unchanged.
    s.batch=nullptr;s.placed=s.extra=0;s.hazardLayer=0;s.group=8;
    assert(s.build() && s.hazardLayer==6 && ed.history.count()==2);
    for(auto obj:s.batch->m_objects->items){
        auto o=static_cast<GameObject*>(obj);
        assert(o->m_editorLayer==6 && o->m_editorLayer2==0 && (o->group==8 || o->m_objectID==1007));
    }
    for(auto obj:first->m_objects->items)assert(static_cast<GameObject*>(obj)->m_editorLayer==5);
    Session full;
    load(full,3200,700);
    full.ed.m_lockedLayers.assign(10000,true);
    full.ed.m_lockedLayers[9999]=false;
    assert(full.freeHazardLayer()==9999);
    full.ed.m_lockedLayers[9999]=true;
    assert(!full.build() && full.ed.live==0 && !full.ed.history.count());
    assert(full.status.find("Nothing placed")!=std::string::npos);
    Session fault;
    load(fault,3200,700);
    fault.ed.changeLayerAt=4;
    assert(!fault.build() && fault.ed.live==0 && !fault.ed.history.count());
    assert(fault.status.find("rejected editor layer")!=std::string::npos);
    std::cout<<"Editor layer selection, retries, repeat batches, exhaustion and rollback passed."<<std::endl;
}
void alphaTests(){
    Session s;
    load(s,3200,700);
    assert(s.build() && s.batchSpikeCount()==unsigned(s.placed));
    auto trigger=Session::startAlpha(static_cast<GameObject*>(s.batch->m_objects->lastObject()));
    assert(trigger && trigger->m_targetGroupID==s.group && s.ed.m_triggersChanged);
    auto spike=static_cast<GameObject*>(s.batch->m_objects->objectAtIndex(0));
    assert(!spike->m_isHide && s.signature(spike));
    s.suggestion=Spot{100,350};
    assert(s.tighten() && s.batch->m_objects->lastObject()==trigger);
    s.discardMiss();
    assert(s.extra==0 && s.batch->m_objects->lastObject()==trigger);
    assert(s.clearCorridor() && s.ed.live==1 && trigger->present);
    assert(s.build() && s.ed.live==s.placed+1 && s.batch->m_objects->count()==unsigned(s.placed));

    Session occupied;
    load(occupied,3200,700);
    auto foreign=occupied.ed.createObject(8,{40,60},true);
    foreign->group=occupied.group;
    assert(!occupied.build() && occupied.ed.live==1 && !occupied.ed.history.count());

    Session conflict;
    load(conflict,3200,700);
    auto existing=static_cast<EffectGameObject*>(conflict.ed.createObject(1007,{15,105},true));
    existing->m_targetGroupID=conflict.group;
    assert(!conflict.build() && conflict.ed.live==1 && !conflict.ed.history.count());

    Session rejected;
    load(rejected,3200,700);
    rejected.ed.rejectAlpha=true;
    assert(!rejected.build() && rejected.ed.live==0 && !rejected.ed.history.count());
}
void simulate(int count,int fault){
    Session s;
    auto& ed=s.ed;
    ed.shift=fault==1;
    if(fault==2)ed.reject=10;
    if(fault==3)ed.wide=3;
    for(int i=0;i<count;i++){
        float x=70+312.f*i/6000;
        float y=120+312.f*std::abs((i%1900)-950)/6000;
        s.tape.tick(1.f/6000);
        s.tape.sample(0,{x-5,y-5,x+5,y+5});
        if(i%950==0)s.tape.inputs.push_back({i,1,true,i%1900==950,true});
    }
    bool ok=s.build();
    if(fault==1 || fault==2){
        assert(!ok && ed.live==0 && !ed.history.count());
        assert(s.status.find(fault==1?"90.00":"901")!=std::string::npos);
        std::cout<<s.status<<" Rollback passed.\n";
        return;
    }
    assert(ok && s.placed>0 && ed.live==s.placed+1 && ed.history.count()==1);
    assert(!ed.store.front()->present && s.batchSpikeCount()==unsigned(s.placed));
    assert(s.shape.halfW==.75f && s.shape.halfH==1.5f && s.shape.oy==-.375f);
    if(fault==3)assert(!ed.store[2]->present);
    std::cout<<s.tape.steps.size()<<" steps, "<<s.tape.presses()<<" presses. "<<s.status<<"\n";
    if(count>50000){
        assert(s.tape.presses()==31 && s.placed>300 && s.placed<1300);
        bool upper=false,lower=false;
        for(auto& a:ed.store)if(a->present && a->m_objectID==8){
            assert(!a->m_isHide && a->group==901 && s.original->safe(rect(a.get()),.004f));
            upper|=a->pos.y>175;lower|=a->pos.y<115;
        }
        assert(upper && lower);
    }
    s.suggestion=Spot{100,350};
    assert(s.tighten() && ed.live==s.placed+1 && ed.history.count()==1);
    assert(ed.store.back()->group==901 && ed.store.back()->pos.y==350);
    s.suggestion=Spot{s.tape.steps[50].primary.x(),s.tape.steps[50].primary.y()};
    assert(!s.tighten() && ed.live==s.placed+1);
    s.removeBatch(s.batch->m_objects);
    assert(ed.live==0);
}
}
int main(){
    sim::recoveryTests();
    sim::layerTests();
    sim::alphaTests();
    sim::simulate(800,1);
    sim::simulate(800,2);
    sim::simulate(800,3);
    sim::simulate(59100,0);
    sim::pruneTests();
    for(int tps:{100000,240000,500000,999999})sim::fineWave(tps,6);
    sim::fineWave(50000,3);
    sim::fineWave(100000,2,true);
}
