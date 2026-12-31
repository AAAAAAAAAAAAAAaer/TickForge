// Exercise the production session against simulated editor contacts.
float yAt(int tick,int spacing){
    int r=tick%(spacing*2);
    return 180.f+.052f*std::abs(r-spacing);
}
Box player(int i,float y){
    float x=60+.052f*i;
    return {x-5,y-5,x+5,y+5};
}
void load(Session& s,int n,int period){
    s.group=7;
    for(int i=0;i<n;++i){
        s.tape.tick(1.f/6000);
        s.tape.sample(0,player(i,yAt(i,period)));
        if(i && i%period==0)s.tape.inputs.push_back({i,1,true,(i/period)%2==1,true});
    }
}
// Reproduce a shift of one input in a straight diagonal wave using a fixed
// timestep. The real game supplies the collision list and movement in play.
void replay(Session& s,int period,int fault){
    s.startPass();
    int calls=0;
    auto& ed=s.ed;
    int objects=-1;
    std::unordered_map<int,std::vector<GameObject*>> bins;
    std::vector<GameObject*> touch;
    while(s.mode==Mode::test){
        assert(++calls<800);
        if(objects!=ed.live){
            objects=ed.live;bins.clear();
            for(auto& ptr:ed.store)if(ptr->present && ptr->m_objectID==8){
                Box r=rect(ptr.get());
                for(int i=cell(r.l);i<=cell(r.r);++i)bins[i].push_back(ptr.get());
            }
        }
        auto job=s.trials.at(s.testIndex);
        bool alt=job.which>=0;
        int at=alt?s.tape.inputs[job.which].tick:-1;
        s.actions.reset(s.tape.inputs,job);
        s.suggestion.reset();s.gates.reset();
        s.failTick=-1;s.seen=0;s.cursor=0;s.failure.clear();
        int n=int(s.tape.steps.size());
        for(int i=0;i<n;++i){
            s.tick=i;s.seen=0;
            if(s.refreshing)s.refreshed->tick(s.tape.steps[i].dt);
            while(s.cursor<int(s.actions.size()) && s.actions[s.cursor].tick==i)++s.cursor;
            float y=yAt(i,period);
            if(alt && i>=std::min(at,job.at))
                y+=(s.tape.inputs[job.which].down?-1.f:1.f)*job.side*.104f;
            if(alt && !job.side && i>=at)y-=.104f*std::min(period,i-at+1);
            auto r=player(i,y);
            touch.clear();
            if(alt && i>=std::min(at,job.at)){
                for(int j=cell(r.l);j<=cell(r.r);j++)for(auto o:bins[j]){
                    if(rect(o).touches(r))touch.push_back(o);
                }
            }
            int count=int(touch.size());
            if(s.reduce.existing && s.reduce.pass!=Pass::reference && fault!=4)
                s.maskCandidates(touch,count,0);
            bool hit=count>0;
            if(fault==1 && s.reduce.pass==Pass::verify && alt)hit=false;
            if(fault==7 && s.reduce.pass==Pass::verify && alt && job.which==0)hit=false;
            // Force an initial survivor to trigger a repair and final verification.
            if((fault==8 || fault==9) && !s.verifying && !s.retried && job.which==0 && job.side==-1)hit=false;
            // A second look must skip clicks that already have a lethal spike.
            if(fault==8 && s.verifying && alt)assert(false);
            if(fault==9 && (s.verifying || s.extra) && !alt && s.testIndex>0 && i==20)hit=true;
            if(fault==10 && s.stage==Session::Stage::finalRun && i==85)hit=true;
            if(fault==2 && alt && i>=at+3)hit=true; // a natural death
            if(fault==3 && s.reduce.pass==Pass::verify && !alt && i==10)y+=1;
            s.collision(0,player(i,y),player(i,y),hit);
            if(hit || !s.failure.empty())break;
        }
        s.checksMade=n;s.nativeLists=true;s.afterReplay();
    }
}
void pruneTests(){
    // Two lanes with duplicate contacts, one shared spike, and an unused one.
    Coverage c;c.hits={{0,2,2},{1,2},{3},{0,3}};c.solve(5);
    assert(c.size()==2 && c.keep[2] && c.keep[3]);
    for(int f:{0,1,2,3,4,5,6,10}){
        Session s;load(s,3200,700);assert(s.build());
        s.placed=0;s.batch=nullptr; // reopen a group from a prior session
        Box r;
        auto other=s.spike({900,600},r);
        int before=s.ed.live;
        if(f==5)other->m_hasNoGlow=false;
        if(f==6)s.tps=7000;
        if(f==5 || f==6){
            assert(!s.prepare(true) && s.ed.live==before);continue;
        }
        assert(s.prepare(true));
        replay(s,700,f);
        assert(other->present);
        std::cout<<"Saved group ("<<f<<") "<<s.status<<std::endl;
        if(f==10){
            assert(!s.hasBaseline && !s.reportReady && s.ed.live<before && s.trimmed>0);
            assert(s.ed.history.count()==2);
        }else if(f==0 || f==2){
            assert(s.ed.live<before && s.placed<=4 && s.hasBaseline);
            if(f==2)assert(s.placed==0);
            auto del=static_cast<UndoObject*>(s.ed.history.lastObject());
            assert(del->kind==UndoCommand::DeleteMulti && s.ed.live+int(del->m_objects->count())==before);
            for(void* obj:del->m_objects->items)assert(!static_cast<GameObject*>(obj)->present);
        }else assert(s.ed.live==before && s.ed.history.count()==1);
    }
    {
        Session s;load(s,3200,700);
        assert(s.prepare(false));
        replay(s,700,7);
        assert(s.ed.live==3 && s.placed==2 && s.hasBaseline && s.ed.history.count()==2);
        assert(!s.checks[0].locked() && s.checks[1].locked());
        std::cout<<"Recheck after an ineffective placement. "<<s.status<<std::endl;
    }
    {
        Session s;load(s,50880,820);s.guarded=true;
        assert(s.build());int initial=s.placed;
        assert(initial>0 && initial<1000);
        s.audit();assert(s.trials.size()==95);
        replay(s,820,0);
        assert(s.hasBaseline && s.ed.history.count()==1 && s.ed.live==s.placed+1);
        assert(s.reportReady && s.liveCount==31 && s.windows.size()==31);
        for(auto c:s.checks)assert(c.locked() && c.skipped==Result::blocked);
        auto stamp=s.stamp();
        auto windows=s.windows;
        auto batch=s.batch;
        assert(s.previewTrim() && !s.eligible.empty());
        s.resetReduction(); // cancel
        assert(s.reportReady && s.hasBaseline && s.windows==windows && s.batch==batch && s.stamp()==stamp);
        assert(s.recheck(false) && s.readOnly && !s.original);
        replay(s,820,0);
        assert(s.reportReady && s.hasBaseline && s.windows==windows && s.stamp()==stamp && s.ed.history.count()==1);
        assert(s.recheck(false));replay(s,820,9);
        assert(!s.reportReady && !s.hasBaseline && s.ed.history.count()==1 && s.stamp()==stamp);
        assert(s.recheck(false));replay(s,820,0);
        assert(s.reportReady && s.windows==windows);
        std::cout<<"Single Buff action. "<<initial<<" before checks. "<<s.status<<std::endl;
    }
    for(int f:{8,9}){
        Session s;load(s,3200,700);s.guarded=true;
        assert(s.build());s.audit();replay(s,700,f);
        if(f==8){
            assert(s.verifying && s.extra==1);
            assert(s.reportReady && s.liveCount==2 && s.windows.size()==2);
            assert(s.checks[0].repaired && s.checks[0].skipped==Result::blocked);
        }else assert(!s.reportReady && s.windows.empty() && !s.hasBaseline);
    }
    for(bool old:{false,true}){
        Session s;load(s,50880,820);
        assert(s.tape.presses()==31);
        if(old)assert(s.build());
        int before=s.ed.live;
        assert(s.prepare(old));replay(s,820,0);
        std::cout<<"6000 TPS, "<<before<<" before. "<<s.status<<std::endl;
        assert(s.hasBaseline && s.placed>0 && s.placed<=62 && s.ed.live==s.placed+1);
        assert(s.checks.size()==31);
        for(auto& check:s.checks)assert(check.locked());
    }
}
