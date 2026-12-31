#include "Session.hpp"

namespace tf {

int Session::expectedSteps()const {
    return stage==Stage::local && localEnd>=0?localEnd+1:int(tape.steps.size());
}

void Session::queueSpecial(Stage kind,int at) {
    resume.clear();misses=0;
    if(kind==Stage::diagnose){
        if(++passes>40){failRun("Repair limit reached. Inspect Deaths and movement triggers.");return;}
        incidents.clear();unknownDeath=-1;lastSolid.clear();liveSolids={};contactData=0;
        if(refreshing)refreshed=std::make_unique<Tape>();
    }
    assisted=false;
    stage=kind;firstUnsafe=at;contacts.clear();checksMade=0;
    reportReady=hasBaseline=false;
    if(trials.empty() || trials.back().which>=0)trials.push_back({});
    testIndex=int(trials.size())-1;
    running=false;mode=Mode::test;pending=true;hold=1;tool->setVisible(false);
}

void Session::startTiming() {
    assisted=false;stage=Stage::timing;resetReduction();
    if(routeOnly){
        trials.clear();checks.clear();windows.clear();liveCount=0;
        queueSpecial(Stage::finalRun,0);return;
    }
    makeTrials();
    // After a repair, new spikes keep the full margin. Stop adding them if the
    // route still has not settled.
    verifying=readOnly || repairOnly || passes>=6;
    startPass();
}

void Session::startBuff() {
    passes=0;assisted=false;readOnly=false;trimmed=-1;offGrid=0;
    if(moved || deleted)queueSpecial(Stage::local,firstUnsafe);
    else startTiming();
}

void Session::completedTiming(int unknown) {
    offGrid=unknown;
    // The last job is already a full, unskipped original with these spikes.
    resetReduction();
    if(resume.skipped){queueSpecial(Stage::finalRun,0);return;}
    finishVerified();
}

bool Session::buff() {
    if(mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not || !level->m_objects || tape.steps.empty()){
        status="Record or import a route first.";return false;
    }
    if(group<1 || group>9999){status="Enter a group from 1 to 9999.";return false;}
    if(!gridded()){status="No press has both target ticks. Match physics TPS and leave room around clicks.";return false;}
    bool changed=stamp()!=(hasEdits()?builtStamp:recordStamp);
    if(!alphaGroupAvailable() || !clearCorridor())return false;
    if(changed){
        if(!recheck(true))return false;
        rebuild=true;return true;
    }
    recordStamp=builtStamp;
    return launchBuff();
}

bool Session::launchBuff() {
    repairOnly=scanned=false;moved=deleted=0;lastUnsafe=-1;firstUnsafe=INT32_MAX;trimmed=-1;
    if(!prime() || (!repairOnly && !build()))return false;
    startBuff();return true;
}

bool Session::recheck(bool repair) {
    if(mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not ||
       !level->m_objects || tape.steps.empty() || (repair && (group<1 || group>9999))){
        status="Record or import a route before checking.";return false;
    }
    uint64_t stampNow=stamp();
    bool changed=stampNow!=(hasEdits()?builtStamp:recordStamp);
    if(batch && (!currentPaste() || changed)){
        // An undo, manual edit or deletion invalidates the paste pointers.
        batch=nullptr;placed=extra=0;trimmed=-1;hazardLayer=0;
    }
    resetReduction();resume.clear();resetRepairs();original.reset();
    refreshAlphaLayers();
    readOnly=!repair;repairOnly=repair;refreshing=true;
    builtStamp=stampNow;
    checks.clear();windows.clear();trials.clear();liveCount=0;
    failure.clear();damaged=invalid=false;
    queueSpecial(Stage::diagnose,0);
    return true;
}

void Session::failRun(std::string message) {
    reportReady=hasBaseline=false;windows.clear();finish(std::move(message));
}

void Session::afterReplay() {
    if(testIndex<0 || testIndex>=int(trials.size()) || tape.steps.empty()){
        failRun("Missing replay data. Record the route again.");return;
    }
    if(!originalJob()){
        auto job=trials[testIndex];
        if(job.which>=0 && reduce.pass==Pass::normal && failure.empty() && failTick>=0 &&
           failTick<std::min(job.at,tape.inputs[job.which].tick)){
            if(readOnly){failRun("Hit before the changed input. No edits made.");return;}
            resetReduction();lastUnsafe=failTick;queueSpecial(Stage::diagnose,failTick);return;
        }
        endTrial();return;
    }
    if(!failure.empty()){
        if(stage!=Stage::diagnose && ++misses<3){
            log::warn("Original replay failed at F{}: {} Trying again.",tick,failure);
            pending=true;hold=2;return;
        }
        failRun(failure);return;
    }
    if(failTick>=0){
        if(readOnly && passes>1){
            failRun(fmt::format("Native death at F{}. No edits made.",failTick));return;
        }
        if(stage==Stage::diagnose){
            failRun(fmt::format("Unresolved solid or non-hazard death at F{}. No verified result.",failTick));return;
        }
        int hit=failTick<0?firstUnsafe:failTick;
        log::info("Original failed at F{} / running a full hazard scan from the previous safe state",hit);
        resetReduction();lastUnsafe=hit;
        queueSpecial(Stage::diagnose,hit);return;
    }
    bool full=tick+1==int(tape.steps.size());
    if(tick<0 || tick>=int(tape.steps.size()) || tick+1<expectedSteps()){
        log::warn("Short replay: {} / {} ticks, {} / {} frames, {} / {} inputs, recorded {} TPS, target {} TPS",
            tick+1,expectedSteps(),frame,tape.frames.size(),cursor,actions.size(),rate,tps);
        failRun(fmt::format("Played {} of {} ticks. Check the {} TPS physics clock.",tick+1,expectedSteps(),rate));return;
    }
    if((full && cursor!=int(actions.size())) ||
       (!full && cursor<int(actions.size()) && actions[cursor].tick<=tick)){
        failRun(fmt::format("Missed input after {} of {} events. Check other bots.",cursor,actions.size()));return;
    }
    if((!refreshing || stage!=Stage::diagnose) && seen!=tape.steps[tick].mask){
        failRun(fmt::format("Player count changed at F{}. Check dual settings.",tick));return;
    }
    if(!checksMade){failRun("No collision samples. Disable other collision overrides.");return;}
    if(stage!=Stage::timing && stamp()!=builtStamp){
        failRun("Level changed during playback. Run Check again.");return;
    }
    if(stage==Stage::timing){endTrial();return;}
    if(stage==Stage::diagnose){
        if(refreshing){
            if(!refreshed || refreshed->steps.size()!=tape.steps.size() ||
               std::any_of(refreshed->steps.begin(),refreshed->steps.end(),[](auto const& step){return !(step.mask&1);})){
                failRun("Incomplete current-level path. No changes.");return;
            }
            refreshed->frames=std::move(tape.frames);refreshed->frameEnds=std::move(tape.frameEnds);
            refreshed->inputs=std::move(tape.inputs);
            tape=std::move(*refreshed);refreshed.reset();refreshing=false;
            recordStamp=builtStamp;
            if(readOnly){
                if(!incidents.rows.empty() || !contacts.empty() || unknownDeath>=0){
                    failRun(fmt::format("Check found {} contacts. See Deaths. No edits.",incidents.rows.size()));return;
                }
                startTiming();return;
            }
            if(!onlyGenerated()){failRun(status);return;}
            if(rebuild){
                rebuild=false;mode=Mode::idle;
                if(!launchBuff()){auto why=status;mode=Mode::test;failRun(why);}
                return;
            }
            rebuildSolids();original=std::make_unique<Guard>();
            if(!original->protect(tape)){failRun("Missing current route hitboxes.");return;}
            findBuried(*original);original->solids=&solidIndex;
            repairOnly=true;scanned=true;
            if(contacts.empty()){startTiming();return;}
        }
        if(!onlyGenerated()){failRun(status);return;}
        if(readOnly || contacts.empty()){
            failRun(fmt::format("Native death at F{}. No safe repair. See Deaths.",lastUnsafe));return;
        }
        liveSolids.sealDense();
        auto previous=builtStamp;
        if(!original || !correctContacts(*original)){failRun(status);return;}
        if(builtStamp==previous){failRun("Correction made no progress. Inspect Deaths.");return;}
        queueSpecial(Stage::local,firstUnsafe);return;
    }
    if(stage==Stage::local){startTiming();return;}
    finishVerified();
}

void Session::finishVerified() {
    if(tick+1!=int(tape.steps.size()) || checksMade<int(tape.steps.size()) ||
       assisted || diagnostic() || resume.skipped || reduce.existing || !strictDamage() ||
       ((placed || moved || repairOnly) && !nativeLists)){
        failRun("Damage verification unavailable. Disable external noclip and retry.");return;
    }
    hasBaseline=true;
    int fixed=publishWindows();
    log::info("Full unmasked verification: {} ticks, {} inputs, {} collision checks, zero deaths, {} off grid",
              tape.steps.size(),actions.size(),checksMade,offGrid);
    std::string summary="0 deaths";
    if(!checks.empty())summary+=fmt::format("   /   {}/{} 1F",windows.size(),checks.size());
    else summary+=fmt::format("   /   {} ticks   /   {}",tape.steps.size(),routeOnly?"1F off":"no timing inputs");
    if(trimmed>=0)summary+=fmt::format("   /   {} of {} removed",trimmed,trimmed+placed);
    else if(placed)summary+=fmt::format("   /   {} spikes",placed);
    if(fixed)summary+=fmt::format("   /   {} fixed",fixed);
    if(moved)summary+=fmt::format("   /   {} moved",moved);
    if(deleted)summary+=fmt::format("   /   {} removed",deleted);
    finish(std::move(summary));
}

void Session::startPass() {
    reportReady=false;windows.clear();liveCount=0;
    if(stamp()!=builtStamp){hasBaseline=false;finish("Level changed before the test. Try again.");return;}
    for(auto& c:checks){
        c.skipped=Result::untested;
        if(c.early!=Result::unavailable)c.early=Result::untested;
        if(c.late!=Result::unavailable)c.late=Result::untested;
    }
    hasBaseline=false;misses=0;
    retried=false;mode=Mode::test;pending=true;hold=2;testIndex=0;tool->setVisible(false);
}

void Session::audit() {
    if(!placed || tape.steps.empty() || mode!=Mode::idle)return;
    if(builtStamp!=stamp()){finish("Level has changed. Record a fresh route before testing.");return;}
    resetReduction();
    makeTrials();startPass();
}

int Session::publishWindows() {
    windows.clear();
    int fixed=0;
    for(int i=0;i<int(checks.size());++i)if(checks[i].oneFrame(guarded)){
        windows.push_back(i);
        fixed+=checks[i].repaired;
    }
    liveCount=int(windows.size());
    reportReady=true;
    return fixed;
}

// Export every check, regardless of the current results-page filter. Only
// a completed, current verification may be exported.
std::string Session::reportCSV()const {
    if(mode!=Mode::idle || !reportReady || !hasBaseline || stamp()!=builtStamp)return {};
    auto name=[](Result r){
        switch(r){
            case Result::blocked:return "blocked";
            case Result::open:return "survived";
            case Result::unavailable:return "off-grid";
            default:return "not-tested";
        }
    };
    std::string out="frame,seconds,target_tps,player,button,input,presses,early,late,skipped,one_frame,repaired\n";
    for(auto const& c:checks){
        if(c.event<0 || c.event>=int(tape.inputs.size()))return {};
        auto e=tape.inputs[c.event];
        if(e.tick<0 || e.tick>=int(tape.steps.size()))return {};
        out+=fmt::format("{},{:.9f},{},{},{},{},{},{},{},{},{},{}\n",
            e.tick,tape.steps[e.tick].time,tps,e.p1?1:2,e.key,e.down?"press":"release",
            c.clicks,name(c.early),name(c.late),name(c.skipped),c.oneFrame(guarded)?1:0,c.repaired?1:0);
    }
    return out;
}

void Session::makeTrials() {
    reportReady=false;windows.clear();liveCount=0;
    verifying=false;alternatives.clear();
    trials.clear();checks.clear();trials.push_back({});hasBaseline=false;
    for(auto [i,clicks]:timings(tape.inputs)){
        if(!clicks && !releases)continue;
        Check check{i};check.clicks=clicks;
        for(int sign:{-1,1}){
            int j=neighbor(tape,i,sign,tps,true);
            if(j<0)(sign<0?check.early:check.late)=Result::unavailable;
            else trials.push_back({i,j,sign,clicks,int(checks.size())});
        }
        if(guarded && tape.inputs[i].down)trials.push_back({i,tape.inputs[i].tick,0,clicks,int(checks.size())});
        checks.push_back(check);
    }
    if(trials.size()>1)trials.push_back({}); // Repeat original to catch drift.
}

bool Session::nextTrial() {
    while(++testIndex<int(trials.size())){
        auto const& t=trials[testIndex];
        if(t.which<0 || !verifying || !extra || !hasBaseline)return true;
        auto const& c=checks[t.row];
        if((!t.side?c.skipped:t.side<0?c.early:c.late)!=Result::blocked)return true;
    }
    return false;
}

void Session::endTrial() {
    auto job=trials[testIndex];
    auto bad=failure;
    if(bad.empty() && failTick<0 && !rejoined && (tick+1<int(tape.steps.size()) || !(seen&1)))
        bad="Replay ended early. Check physics and input settings.";
    if(bad.empty() && job.which>=0){
        if(failTick>=0 && failTick<std::min(job.at,tape.inputs[job.which].tick))
            bad="Unexpected hit before the changed input. Test invalid.";
        // A dropped queued action must never masquerade as a lethal variation.
        else if(cursor<int(actions.size()) && actions[cursor].tick<=(failTick>=0?failTick:tick))
            bad="Missed replay input. No timing result.";
    }
    // One bad replay must not end the run. Repeat it once, then leave that check
    // untested. Many in a row mean the setup itself is wrong.
    if(!bad.empty()){
        if(job.which<0 || reduce.pass!=Pass::normal || ++misses>12){hasBaseline=false;finish(bad);return;}
        log::warn("Test {} of {} failed at F{}: {}",testIndex+1,trials.size(),tick,bad);
        if(misses%2){pending=true;hold=2;return;}
        if(retried)discardMiss();
        alternatives.clear();
    }else misses=0;
    if(job.which<0){
        if(failTick>=0){
            hasBaseline=false;
            finish(fmt::format("Original hit at step {}. Undo and record again.",failTick+1));return;
        }
        if(cursor!=int(actions.size()) || seen!=tape.steps.back().mask){
            hasBaseline=false;finish("Original could not be reproduced. Check input settings.");return;
        }
        hasBaseline=true;
        if(!testIndex && resume.enabled)log::info("{} save states ready{}",resume.points(),resume.limits());
    }else if(bad.empty()){
        bool blocked=failTick>=0;
        if(reduce.pass==Pass::reference || (reduce.pass==Pass::verify && !reduce.existing))
            reduce.required[testIndex]=blocked;
        if(reduce.pass==Pass::scan)reduce.natural[testIndex]=blocked;
        if(reduce.pass==Pass::verify && reduce.existing && blocked!=reduce.required[testIndex]){
            hasBaseline=false;
            finish(fmt::format("Timing changed for input {}. Nothing removed.",job.which+1));return;
        }
        if(reduce.pass==Pass::normal && failTick<0 && !verifying){
            if(retried){
                int before=extra;
                discardMiss();
                if(extra>=before){
                    hasBaseline=false;finish("Retry spike changed. Undo and record again.");return;
                }
            }else findGates();
            while(!alternatives.empty()){
                suggestion=alternatives.back();alternatives.pop_back();
                if(tighten()){retried=true;pending=true;hold=1;return;}
            }
        }
        if(job.row<0 || job.row>=int(checks.size()) || checks[job.row].event!=job.which){
            hasBaseline=false;finish("Timing list changed. No verified result.");return;
        }
        {
            auto& c=checks[job.row];
            bool counted=c.oneFrame(guarded);
            (job.side==0?c.skipped:job.side<0?c.early:c.late)=blocked?Result::blocked:Result::open;
            if(blocked && retried && !verifying)c.repaired=true;
            if(!counted && c.oneFrame(guarded))++liveCount;
        }
    }
    retried=false;
    if(nextTrial()){pending=true;hold=1;return;}
    // Added spikes can also catch a click that survived earlier. A blocked click
    // stays blocked, so only the open ones need another look.
    if(reduce.pass==Pass::normal && extra && !verifying){
        verifying=true;
        if(std::any_of(checks.begin(),checks.end(),[](auto const& c){
            return c.early==Result::open || c.late==Result::open || c.skipped==Result::open;})){
            testIndex=0;nextTrial();pending=true;hold=1;return;
        }
    }
    int locked=0,unknown=0;
    for(auto& c:checks){
        locked+=c.oneFrame(guarded);
        unknown+=c.early==Result::unavailable || c.late==Result::unavailable;
    }
    if(reduce.pass!=Pass::normal){nextPass(locked);return;}
    if(!hasBaseline || stamp()!=builtStamp){
        hasBaseline=false;finish("Level changed. No verified timing result.");return;
    }
    completedTiming(unknown);
}

} // namespace tf
