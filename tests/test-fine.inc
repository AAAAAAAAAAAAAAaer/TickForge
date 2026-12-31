// A deterministic wave model. One altered press changes every subsequent
// position through integration, never by teleporting to an assumed hit.
void fineWave(int rate,int presses,bool identical=false){
    Session s;
    // A one-tick displacement here is smaller than the default margin.
    // Exercise the closest-safe option all the way up to 999,999 TPS.
    s.group=3;s.tps=rate;s.guarded=true;
    int interval=rate/40;
    int n=interval*(presses*2+1);
    auto box=[&](int i,int height){
        return Box{float(95+312.*i/rate),float(195+312.*height/rate),
                                      float(105+312.*i/rate),float(205+312.*height/rate)};
    };
    int height=0;bool held=false;
    for(int i=0;i<n;++i){
        if(i && i%interval==0){
            held=!held;s.tape.inputs.push_back({i,1,true,held,true});
            if(rate==50000 && held)for(int j=0;j<2;++j){
                s.tape.inputs.push_back({i,1,true,false,true});
                s.tape.inputs.push_back({i,1,true,true,true});
            }
        }
        height+=held?1:-1;
        s.tape.tick(1.f/rate);
        s.tape.sample(0,box(i,height));
    }
    if(rate==100000){
        s.tps=999999;
        assert(!s.build() && s.ed.live==0 && !s.ed.history.count());
        s.tps=rate;
    }
    assert(s.build());
    // Start with a wider corridor so the trial must actually add gates.
    s.spikeMargin=0;
    s.audit();
    int calls=0;
    while(s.mode==Mode::test){
        assert(++calls<presses*20+10);
        auto job=s.trials[s.testIndex];
        s.actions.reset(s.tape.inputs,job);
        s.suggestion.reset();s.gates.reset();
        s.failTick=-1;s.seen=0;s.cursor=0;s.failure.clear();
        height=0;held=false;
        std::vector<Box> hazards;
        std::vector<GameObject*> visible;
        for(auto& o:s.ed.store)if(o->present && o->m_objectID==8)visible.push_back(o.get());
        int count=int(visible.size());
        if(s.reduce.existing)s.maskCandidates(visible,count,0);
        for(int j=0;j<count;++j)hazards.push_back(rect(visible[j]));
        for(int i=0;i<n;++i){
            s.tick=i;s.seen=0;
            while(s.cursor<int(s.actions.size()) && s.actions[s.cursor].tick==i)
                held=s.actions[s.cursor++].down;
            height+=held?1:-1;
            auto r=identical?s.tape.steps[i].primary:box(i,height);
            bool hit=false;
            for(auto h:hazards)if(h.touches(r)){hit=true;break;}
            s.collision(0,r,r,hit);
            if(hit || !s.failure.empty())break;
        }
        s.checksMade=n;s.nativeLists=true;s.afterReplay();
    }
    assert(s.hasBaseline && s.ed.history.count()==1 && s.ed.live==s.placed+1 && int(s.batchSpikeCount())==s.placed);
    int tight=0;
    for(auto c:s.checks)if(c.locked() && c.skipped==Result::blocked)++tight;
    std::cout<<"Wave model "<<rate<<" TPS, "<<s.status<<" / "<<calls<<" trials"<<std::endl;
    assert(s.reportReady && s.liveCount==tight && int(s.windows.size())==tight);
    assert(int(s.checks.size())==presses);
    for(auto c:s.checks)assert(c.clicks==(rate==50000?3:1));
    if(identical)assert(!tight && !s.extra);
    else assert(tight==presses && s.extra>0 && s.verifying);
    Guard checked;assert(checked.protect(s.tape));
    for(auto& o:s.ed.store)if(o->present && o->m_objectID==8){
        assert(checked.safe(rect(o.get()),fineGap));
        assert(o->m_editorLayer==s.hazardLayer && s.hazardLayer>0 && !o->m_editorLayer2);
    }
}
