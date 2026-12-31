#include "Session.hpp"

namespace tf {

void Session::cacheFrame(int lead) {
    if(stage!=Stage::timing || testIndex || !resume.enabled || tick<0 || tick+1>=int(tape.steps.size()) ||
       failTick>=0 || !failure.empty() || seen!=tape.steps[tick].mask || !(seen&1))return;
    resume.capture(level,{tick,frame,cursor},lead);
}

// A TPS bypass like Echo paces its batches to real time. Run the same batch
// again until the redraw's time budget is used. Every step keeps its length
// and every check, so only the waiting goes away.
void Session::drive(std::function<void()> const& batch) {
    if(tick<0 && !frame)resumeTrial();
    replaySlice([&](ReplayBudget& budget){
        if(rejoined || failTick>=0 || !failure.empty() || tick+1>=expectedSteps() || ui->m_isPaused)return false;
        budget=replayBudget(turbo,tape,trials[testIndex],actions,cursor,tick);
        const int before=tick;
        ++frame;
        batch();
        if(current!=this || !live(level) || tick==before)return false;
        progressed=std::chrono::steady_clock::now();
        // The next redraw can bring a longer batch. Leave room for twice this one.
        cacheFrame(2*(tick-before));
        return true;
    });
}

bool Session::stalled() {
    if(std::chrono::steady_clock::now()-progressed<std::chrono::seconds(5))return false;
    failure=fmt::format("Physics stalled at F{} of {}. Check the TPS bypass.",tick+1,tape.steps.size());
    return true;
}

void Session::resumeTrial() {
    // One mismatch replays that trial only. The other save states stay usable.
    if(resume.coldOnce){resume.coldOnce=false;return;}
    if(stage!=Stage::timing || !hasBaseline || !testIndex || !resume.enabled || tick!=-1 || frame || !failure.empty() ||
       trials[testIndex].which<0)return;
    Boundary b{};
    if(!resume.restore(level,tape,trials[testIndex],actions,b))return;
    tick=b.tick;frame=b.frame;cursor=b.cursor;seen=tape.steps[tick].mask;
    setHUD(fmt::format("Resume F{}  /  {}",tick+1,hud->getString()),aqua);
    if(!rect(level->m_player1).same(tape.steps[tick].primary,0.f) ||
       ((seen&2) && (!level->m_player2 || rect(level->m_player2)!=tape.after(tape.steps[tick],1))))
        failure="Restored player position changed.";
}

bool Session::retryCold() {
    if(!resume.skipped)return false;
    auto branch=stage==Stage::timing?ResumePlan::branch(tape,trials[testIndex]):firstUnsafe;
    bool bad=resume.checkAt>=0 || !failure.empty() || (failTick>=0 && failTick<branch) ||
        (failTick<0 && !rejoined && tick+1<expectedSteps()) ||
        (cursor<int(actions.size()) && actions[cursor].tick<=(failTick>=0?failTick:tick));
    if(!bad){resume.reused+=resume.skipped;++resume.count;return false;}
    log::info("Checkpoint mismatch at step {} ({}). Replaying from start. {}",tick,resume.why,failure);
    if(++resume.failures>=NativeResume::maxFailures)resume.clear();
    else resume.coldOnce=true;
    pending=true;hold=1;return true;
}

void Session::saveFrame(float dt) {
    if(invalid || damaged)return;
    if(tape.frames.size()>=maxFrames || !std::isfinite(dt) || dt<0){
        invalid=true;failure="Invalid frame duration or frame limit reached.";return;
    }
    int at=int(tape.frames.size());
    if(level->m_clickBetweenSteps && !level->m_queuedButtons.empty()){
        if(level->m_queuedButtons.size()>maxQueuedButtons-queuedCount){
            invalid=true;failure="Too many queued inputs. Record a shorter route.";return;
        }
        auto& q=queues[at];
        q=level->m_queuedButtons;
        queuedCount+=q.size();
        for(auto& b:q){
            b.m_timestamp-=level->m_timestamp;
            if(!std::isfinite(b.m_timestamp)){
                invalid=true;failure="Invalid substep input timestamp.";return;
            }
        }
    }
    tape.frames.push_back(dt);
}

void Session::indexReplay(){
    replayHz=0;deferred=late;
    // Batches of a bypass that runs its own physics never line up with the
    // editor updates. Save states and replays use the steps themselves.
    if(deferred){tape.frameEnds.clear();return;}
    if(rate<=240 || tape.frames.empty() || tape.steps.empty() || !queues.empty() ||
       tape.frameEnds.size()!=tape.frames.size() ||
       !std::is_sorted(tape.frameEnds.begin(),tape.frameEnds.end()))return;
    // The target window is independent of the simulation clock. Manual
    // recordings can use a bypass too, even when the target is 240 TPS.
    auto dt=tape.steps.front().dt;
    if(dt<=0 || std::any_of(tape.steps.begin(),tape.steps.end(),[dt](auto const& step){
        return step.dt!=dt;
    }))return;
    if(tape.frameEnds.back()!=int(tape.steps.size())-1)return;
    replayHz=importRate>0?importRate:(float(1./rate)==dt?double(rate):1./dt);
}

bool Session::acknowledgeFrame(int previousTick){
    if(!replayHz || frame<=0 || frame>int(tape.frameEnds.size()) ||
       failTick>=0 || !failure.empty())return true;
    int target=tape.frameEnds[frame-1];
    if(tick>previousTick || tick>=target)stalledFrames=0;
    if(tick>=target)return true;
    // Some bypasses cap work per redraw. Keep the unfinished boundary,
    // yield to the outer scheduler, then request just the remaining ticks.
    // No queued inputs are re-sent and no partial checkpoint is published.
    --frame;
    if(tick==previousTick && ++stalledFrames>=30)
        failure=fmt::format("Physics stalled at F{} of {}. Check the TPS bypass.",tick+1,tape.steps.size());
    return false;
}

bool Session::exhausted()const {
    if(deferred)return false;
    if(frame<int(tape.frames.size()))return false;
    // A fractional time accumulator can leave the final tick pending.
    // Allow exactly one more native update for that tick only.
    return frame>int(tape.frames.size()) || tick+2!=int(tape.steps.size()) ||
           tick<0 || level->m_clickBetweenSteps;
}

float Session::replayFrame() {
    // Preserve native input substep boundaries during this editor test.
    // Actual changes are delivered only by the trial's event stream.
    level->m_queuedButtons.clear();
    if(frame==int(tape.frames.size())){
        ++frame;
        return tape.steps.back().dt;
    }
    if(!queues.empty())if(auto it=queues.find(frame);it!=queues.end()){
        level->m_queuedButtons=it->second;
        for(auto& b:level->m_queuedButtons)b.m_timestamp+=level->m_timestamp;
    }
    // Eclipse carries a fractional tick between updates. Replaying the
    // display delta with a new remainder can add a physics tick at the
    // tail. For fixed-rate imports target the recorded cumulative step
    // count, keeping queued substep timestamps on their native schedule.
    auto index=frame++;
    if(replayHz && tape.frameEnds.size()==tape.frames.size()){
        auto count=tape.frameEnds[index]-tick;
        if(count>0 && count<=int(tape.steps.size()))
            return float(count/replayHz);
    }
    return tape.frames[index];
}

// Sample only while this editor owns an active recording or timing test.
bool Session::live(GJBaseGameLayer* l)const {
    return l==level && running && mode!=Mode::idle && !(mode==Mode::test && previousEnd==-2) &&
        l->m_playbackMode==PlaybackMode::Playing;
}

void Session::finish(std::string msg,bool show) {
    restoreDamage();collecting=nullptr;refreshing=rebuild=rejoined=false;refreshed.reset();
    if(mode==Mode::test){
        lastResumes=resume.count;lastReused=resume.reused;lastFallbacks=resume.failures;
        // Retain real hits from a failed scan so a following Buff cannot
        // bypass the original-hazard guard. prime() checks object liveness.
        if(stage!=Stage::diagnose || hasEdits())contacts.clear();
        stage=Stage::timing;
        constraints.clear();candidates.clear();
        if(hasEdits()){
            original.reset();solidIndex={};liveSolids={};lastSolid.clear();
            shape={};
        }
    }
    if(mode==Mode::test && simulatedSteps){
        double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
        log::info("Replays took {:.2f}s for {} physics steps, {:.1f}x real time at {} TPS",
            secs,simulatedSteps,simulatedSteps/(std::max(.001,secs)*std::max(rate,1)),rate);
    }
    if(resume.count || resume.failures)log::info("Checkpoint resumes: {} / {} physics steps skipped / {} fallbacks",
        resume.count,resume.reused,resume.failures);
    resume.clear();
    if(tape.steps.empty()){
        queues.clear();queuedCount=0;contacts.clear();constraints.clear();
        liveSolids={};lastSolid.clear();importRate=0;
    }
    actions={};
    if(importing && !tape.steps.empty())source=std::move(static_cast<SourceInfo&>(macro));
    importing=false;macro={};
    started={};simulatedSteps=0;
    resetReduction();
    status=std::move(msg);
    log::info("{}",status);
    if(ghost){ghost->removeFromParent();ghost=nullptr;}
    running=pending=inside=inject=false;
    mode=Mode::idle;openDelay=show?3:0;drawIncidents();
    hud->setVisible(false);
}

// The installed Eclipse bot compares GDR2 frames against half of
// GD's progress counter. Store the actual physics tick for later tests.
void Session::importDue() {
    if(!importing || !inside || damaged || invalid || tape.steps.empty())return;
    auto progress=level->m_gameState.m_currentProgress>>1;
    while(!invalid && !damaged && macroAt<macro.events.size() && unsigned(macro.events[macroAt].tick)<=progress){
        auto e=macro.events[macroAt++];
        if(macroAt<=3)log::info("{} input F{} -> step {} (GD frame {})",macro.name(),e.tick,tape.steps.size()-1,progress);
        e.tick=int(tape.steps.size())-1;
        tape.inputs.push_back(e);
        if(e.down){++directPresses;++recordedPresses;}
        inject=true;playDirect(e);inject=false;
        if(macroAt==macro.events.size())endImport=tape.clock+.5;
    }
}

void Session::launchMacro(Macro input) {
    if(!input.rates.empty()){
        status="TPS changes need a constant-rate export. No inputs played.";openDelay=1;return;
    }
    record();
    importRate=input.rate;macro=std::move(input);importing=true;macroAt=0;endImport=1e30;
    log::info("Importing {} {} inputs, {} presses, file rate {} TPS",macro.events.size(),macro.name(),macro.presses,macro.rate);
}

void Session::record() {
    refreshAlphaLayers();
    crushed=-1;replayHz=0;deferred=updating=late=false;previousEnd=-1;source={};importRate=0;importRateChecked=false;resetRepairs();resume.clear();
    resume.failures=0;resume.count=resume.reused=0;
    trimmed=-1;readOnly=false;builtStamp=0;
    turbo=Mod::get()->getSettingValue<bool>("turbo");
    importing=false;macro={};macroAt=0;endImport=1e30;
    failure.clear();queuedCount=0;actions={};recordedPresses=0;
    resetReduction();
    batch=nullptr;original.reset();queues.clear();extra=0;hazardLayer=0;
    reportReady=false;windows.clear();liveCount=0;
    tape={};directPresses=0;placed=rate=0;checks.clear();trials.clear();++recordCount;
    hasBaseline=invalid=damaged=inside=inject=false;
    lastHUD=-1;lastPreview=0;failTick=-1;
    mode=Mode::record;pending=true;hold=2;
    tool->setVisible(false);
}

std::string Session::progress()const {
    if(stage==Stage::diagnose)return refreshing?"Scanning the route":"Finding what hit the player";
    if(stage==Stage::local)return "Checking the repair";
    if(stage==Stage::finalRun)return "Final run  /  damage on";
    auto const& t=trials.at(testIndex);
    if(reduce.pass!=Pass::normal)return fmt::format("Trim {}/3  /  test {} of {}",
        reduce.pass==Pass::reference?1:reduce.pass==Pass::scan?2:3,testIndex+1,trials.size());
    if(t.which<0)return testIndex?"Original route  /  damage on":"Saving click states";
    return fmt::format("{}Click {}/{}  /  {}{}  /  {} at 1F",verifying && extra?"Second pass  /  ":"",
        t.row+1,checks.size(),!t.side?"skipped":t.side<0?"1 tick early":"1 tick late",
        retried?"  /  new spike":"",liveCount);
}

void Session::begin() {
    if(level->m_playbackMode!=PlaybackMode::Not || ui->m_isPaused){
        finish("Stop playback before starting TickForge.",false);return;
    }
    pending=false;
    if(!matchPhysics()){finish("Set Eclipse Physics Bypass to the recorded rate and retry.");return;}
    if(markers)markers->setVisible(false);
    if(mode==Mode::test){
        if(testIndex<0 || testIndex>=int(trials.size()) || tape.steps.empty()){
            failRun("Missing replay data. Record again.");return;
        }
        if(!enableDamage()){failRun("Cannot confirm Eclipse damage settings. Turn off noclip and retry.");return;}
        if(originalJob()){contacts.clear();contactData=0;checksMade=0;nativeLists=false;}
        if(!started.time_since_epoch().count()){
                started=std::chrono::steady_clock::now();
                simulatedSteps=0;resume.failures=0;resume.count=resume.reused=0;
                turbo=Mod::get()->getSettingValue<bool>("turbo");
            }
        resume.skipped=0;rejoined=false;resume.outerClock=deferred;resume.why="";
        if(!testIndex && stage==Stage::timing){
            resume.prepare(level,tape,rate,turbo && reduce.pass==Pass::normal,trials);
            if(turbo && reduce.pass==Pass::normal)log::info("Turbo checkpoint cache: {}",resume.enabled?"building":"full replay");
        }
        suggestion.reset();gates.reset();trailTick={-1,-1};
        previousEnd=-1;stalledFrames=0;frame=cursor=0;tick=-1;seen=0;failTick=-1;failure.clear();
        actions.reset(tape.inputs,trials.at(testIndex));
        setHUD(progress()+"   |   Stop",gold);
    }
    else setHUD(importing?fmt::format("{} import  /  Stop to cancel",macro.name()):"REC   |   Stop to finish");
    ui->onPlaytest(ui->m_playtestBtn);
    if(level->m_playbackMode!=PlaybackMode::Playing){
        finish("Could not start a playtest. Check the start position.");return;
    }
    running=true;progressed=std::chrono::steady_clock::now();
    auto seed=importing?macro.seed:source.seed;
    if(seed){level->m_randomSeed=*seed;level->m_replayRandSeed=*seed;}

    if(mode==Mode::record)makePreview();
}

void Session::stop() {
    if(level->m_playbackMode!=PlaybackMode::Not){
        ownStop=true;ui->onStopPlaytest(ui->m_playtestStopBtn);ownStop=false;
    }
    running=false;
}

// GD keeps running steps after a crush until its batch ends. They are no route.
void Session::crush() {
    if(crushed<0 && !importing)crushed=int(tape.steps.size())-1;
}

void Session::manualStop(bool died) {
    // A death or stop after the last recorded step cannot undo a finished run.
    if(ownStop || !running || (mode==Mode::test && (previousEnd==-2 || rejoined)))return;
    running=false;
    // GD also ends the playtest when the player dies. That is a test result.
    if(died && mode==Mode::test)damage();
    if(mode==Mode::record)completeRecord();
    else if(mode==Mode::test && failTick<0 && failure.empty()){
        failRun(trimmed>0?"Stopped. Undo restores the trimmed spikes.":hasEdits()?"Stopped. Existing edits kept. No verified result.":"Stopped. No spikes removed.");
    }
}

void Session::completeRecord() {
    if(importing){
        auto hz=tape.rate();
        log::info("Import ended after {} steps at {} TPS / {} inputs / {} checks / {} contacts / damage {} invalid {}",
                  tape.steps.size(),hz,macroAt,checksMade,contacts.size(),damaged,invalid);
        if(hz && std::abs(hz-importRate)>.51){
            tape={};finish(fmt::format("Physics {} TPS / file {} TPS. Match Eclipse Physics Bypass.",hz,importRate));return;
        }
    }
    if(damaged || invalid || (importing && (macroAt!=macro.events.size() || tape.clock<endImport))){
        auto at=tape.steps.size();logHits();
        auto why=invalid?"Invalid physics data":damaged?"Unresolved death":"Incomplete import";
        auto count=tape.inputs.size();
        tape={};
        finish(!failure.empty()?failure:fmt::format("{} at F{} / {} inputs. No changes.",why,at,count));return;
    }

    int n=crushed>=0?crushed:int(tape.steps.size());
    while(n && !(tape.steps[n-1].mask&1))--n;
    tape.trim(n);
    if(n<3){tape={};finish("No usable route. Record again and stop before dying.");return;}
    if(importing && tape.inputs.size()!=macro.events.size()){
        tape={};finish("Missing imported inputs. Capture the complete replay again.");return;
    }
    if(std::any_of(tape.steps.begin(),tape.steps.end(),[](auto const& s){return !(s.mask&1);}) ||
       (importing && tape.clock<endImport)){
        tape={};finish("Missing collision steps. Record the full route again.");return;
    }
    recordStamp=stamp();
    rate=tape.rate();
    indexReplay();
    log::info("Capture: {} ticks, {} editor updates, {} indexed, {} queued, fixed replay {} Hz{}",
              tape.steps.size(),tape.frames.size(),tape.frameEnds.size(),queuedCount,replayHz,
              deferred?", physics run by a TPS bypass":"");
    status=fmt::format("{:.2f}s   /   {}   /   {} observed TPS",tape.clock,pressCount(tape.presses()),rate);
    directPresses=int(std::count_if(tape.inputs.begin(),tape.inputs.end(),[](auto e){return e.direct && e.down;}));
    log::info("Captured {} direct player presses and {} total input events.",directPresses,tape.inputs.size());
    if(importing)status=fmt::format("Imported {}/{} inputs   /   {}   /   {} TPS",tape.inputs.size(),macro.events.size(),pressCount(directPresses),rate);
    int swift=0,burst=0;
    for(auto slot:timings(tape.inputs))if(slot.clicks>1){++swift;burst=slot.clicks;}
    if(swift)status+=swift==1?fmt::format(" / Swift Click x{}",burst):fmt::format(" / {} Swift Clicks",swift);
    if(!contacts.empty())status=fmt::format("{}   /   {} TPS   /   See Deaths for {} {}",pressCount(tape.presses()),rate,contacts.size(),contacts.size()==1?"hazard":"hazards");
    finish(status);
}

void Session::update(float) {
    if(current!=this)return;
    bool idle=level->m_playbackMode==PlaybackMode::Not && !ui->m_isPaused;
    auto visible=mode==Mode::idle && idle && !ui->m_uiHidden && openDelay==0;
    if(tool->isVisible()!=visible)tool->setVisible(visible);
    if(mode==Mode::idle){
        if(openDelay>0 && idle && --openDelay==0)panel(this);
        return;
    }
    if(pending){if(--hold<=0)begin();return;}
    if(mode==Mode::record){
        // Detect an unavailable bypass early. Waiting for a high-rate
        // file to reach its last input at 240 TPS could take hours.
        if(importing && !importRateChecked && tape.steps.size()>=24 && tape.clock>=.25){
            importRateChecked=true;
            if(std::abs(tape.rate()-importRate)>.51)invalid=true;
        }
        if(damaged||invalid||(importing && tape.clock>=endImport)){stop();completeRecord();}
        else if(!running || level->m_playbackMode==PlaybackMode::Not){
            tape={};finish("Recording interrupted. Try again.");
        }else if(level->m_playbackMode==PlaybackMode::Playing && !ui->m_isPaused)preview();
        return;
    }
    if(level->m_playbackMode==PlaybackMode::Paused || ui->m_isPaused){
        stop();hasBaseline=false;finish("Replay paused. No timing result.",false);return;
    }
    if(rejoined || failTick>=0 || !failure.empty() || tick+1>=expectedSteps() || exhausted()){
        simulatedSteps+=uint64_t(std::clamp(tick+1-resume.skipped,0,int(tape.steps.size())));
        stop();
        if(!retryCold())afterReplay();
    } else if(!running || idle){hasBaseline=false;finish("Replay interrupted. No timing result.");}
}

void Session::damage() {
    if(mode==Mode::test){if(failTick<0 && tick>=0 && tick<int(tape.steps.size()))failTick=tick;return;}
    if(mode!=Mode::record || damaged)return;
    damaged=true;
    if(!tape.steps.empty())tape.trim(int(tape.steps.size())-1);
}

void Session::onCommand(float dt) {
    if(mode==Mode::record){
        if(damaged || invalid)return;
        if(!std::isfinite(dt) || dt<=0 || dt>1 || tape.steps.size()>=maxSteps){
            invalid=true;
            failure=tape.steps.size()>=maxSteps?"Step limit reached. Record a shorter route.":"Invalid physics step.";
            return;
        }
        late=late || !updating;
        tape.tick(dt);inside=true;return;
    }
    if(failTick>=0 || !failure.empty())return;
    if(tick+1>=int(tape.steps.size())){
        // A TPS bypass can finish the remainder of its display batch after the
        // recorded interval. Every recorded step already matched exactly. Detach only at the NEXT command, after all
        // final-tick collision callbacks, inputs and damage have run.
        if(tick+1==int(tape.steps.size()) && (seen&1) && cursor==int(actions.size())){
            previousEnd=-2;
            return;
        }
        failure="Extra physics steps at the end. Check the recorded rate.";
        return;
    }
    // A variation may change dual state, but it still needs a real P1 collision sample.
    if(tick>=0 && !(seen&1)){
        failure="Missing player collision sample. No timing result.";return;
    }
    if(!refreshing && tick>=0 && tick<int(tape.steps.size()) && seen!=tape.steps[tick].mask &&
        (trials[testIndex].which<0 || tick<std::min(trials[testIndex].at,tape.inputs[trials[testIndex].which].tick)))
        failure="Player count changed before the test.";
    ++tick; seen=0;
    if(refreshing && refreshed)refreshed->tick(dt);
    if(tick<int(tape.steps.size()) && dt!=tape.steps[tick].dt)
        failure="Physics steps changed. Disable sub-tick input mods and retry.";
}

// Direct playback uses the physical player, after any control swap.
// Reproduce jump/movement events and click effects once per logical
// input, without sending the recorded playback through a second bot.
void Session::playDirect(forge::Event const& e) {
    const bool independent=level->m_levelSettings && level->m_levelSettings->m_twoPlayerMode;
    auto button=static_cast<PlayerButton>(e.key);
    auto apply=[&](PlayerObject* player,int index){
        if(!player){
            failure="Replay needs a missing player. Check two-player settings.";
            if(mode==Mode::record)invalid=true;
            return;
        }
        bool changed=e.down?player->pushButton(button):player->releaseButton(button);
        if(!changed)return;
        auto event=e.key==1?(e.down?GJGameEvent::JumpPush:GJGameEvent::JumpRelease):
                   e.key==2?(e.down?GJGameEvent::LeftPush:GJGameEvent::LeftRelease):
                            (e.down?GJGameEvent::RightPush:GJGameEvent::RightRelease);
        level->gameEventTriggered(event,0,index);
    };
    if(independent){
        apply(e.p1?level->m_player1:level->m_player2,e.p1?1:2);
    }else{
        apply(level->m_player1,1);
        if(level->m_gameState.m_isDualMode)apply(level->m_player2,2);
    }
    if(level->m_effectManager)level->m_effectManager->playerButton(e.down,e.p1);
    if(e.down){
        ++level->m_clicks;
        if(e.key==1)level->m_jumping=true;
    }
}

void Session::playInputs() {
    if(!failure.empty() || failTick>=0 || tick<0 || tick>=int(tape.steps.size()))return;
    if(cursor>=int(actions.size()))return;
    const int next=actions[cursor].tick;
    if(next<tick){failure="Missed replay input. No timing result.";return;}
    if(next>tick)return;
    inject=true;
    while(failure.empty() && failTick<0 && cursor<int(actions.size()) && actions[cursor].tick==tick){
        auto e=actions[cursor++];
        if(e.direct)playDirect(e);
        else level->handleButton(e.down,e.key,e.p1);
    }
    inject=false;
}

void Session::onPlayerInput(bool down,int key,bool first,bool twoPlayer) {
    if(inputScope.capturePlayer(inside,first,twoPlayer))
        onInput(down,key,first,true);
}

void Session::onInput(bool down,int key,bool p1,bool direct) {
    if(damaged || invalid || key<1 || key>3)return;
    if(tape.inputs.size()>=maxInputs){
        invalid=true;failure="Input limit reached. Record a shorter route.";return;
    }
    int n=int(tape.steps.size())-(inside?1:0);
    if(n<0)return;
    tape.inputs.push_back({n,key,p1,down,direct});
    if(down){++recordedPresses;if(direct)++directPresses;}
}

void Session::collision(int p,Box before,Box after,bool hit) {
    if(mode==Mode::record){
        if(damaged || invalid || tape.steps.empty())return;
        if(hit){damage();return;}
        if(!before.valid() || !after.valid()){invalid=true;return;}
        tape.sample(p,before,after);
    }else if(mode==Mode::test){
        if(tick<0 || tick>=int(tape.steps.size()) || !failure.empty() ||
           (failTick>=0 && failTick!=tick))return;
        seen|=1u<<p;
        if(refreshing && refreshed){
            if(hit || !before.valid() || !after.valid() || refreshed->steps.size()!=size_t(tick+1)){
                failure="Invalid current-level collision trace.";return;
            }
            refreshed->sample(p,before,after);return;
        }
        auto job=trials[testIndex];
        auto const& ref=tape.steps[tick];
        bool prefix=job.which<0 || tick<std::min(job.at,tape.inputs[job.which].tick);
        // A simultaneous death must not hide a changed approach. Do not
        // diagnose or move hazards for a different run.
        if(prefix && (!(ref.mask&(1u<<p)) || before!=tape.before(ref,p))){
            failure=fmt::format("Replay diverged at F{}. Check the start position and physics.",tick);
            return;
        }
        if(hit || failTick>=0){damage();return;}
        if(!before.valid() || !after.valid()){failure="Invalid replay hitbox. No result.";return;}
        if(!prefix && reduce.pass==Pass::scan){
            if(!(ref.mask&(1u<<p)) || !after.same(tape.after(ref,p),.0001f))
                reduce.observe(testIndex,tick,tps,after,shape,original.get(),clearance());
        }else if(!prefix && reduce.pass==Pass::normal)sampleGate(p,after,ref);
        trail[p]=after;trailTick[p]=tick;
        if(prefix && after!=tape.after(ref,p))
            failure=fmt::format("Replay diverged at F{}. Check the start position and physics.",tick);
    }
}

} // namespace tf
