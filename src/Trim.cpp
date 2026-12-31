#include "Session.hpp"

namespace tf {

bool Session::collectGroup(Guard const& range) {
    refreshAlphaLayers();
    // Never expand a current-session selection to other objects in its group.
    std::unordered_set<GameObject*> own;
    if(batch && batch->m_objects){
        auto items=batch->m_objects;
        for(unsigned i=0;i<items->count();++i)own.insert(static_cast<GameObject*>(items->objectAtIndex(i)));
    }
    auto all=level->m_objects;
    if(!all){status="Editor objects unavailable.";return false;}
    for(unsigned i=0;i<all->count();++i){
        auto o=static_cast<GameObject*>(all->objectAtIndex(i));
        if(!o || (!own.empty() && !own.contains(o)) || !o->belongsToGroup(group))continue;
        if(!signature(o) || locked(o)){
            status=fmt::format("Group {} has other or locked objects. No trim.",group);return false;
        }
        Box r=rect(o);
        // A partial recording must never erase another section of a saved group.
        if(!r.valid() || range.safe(r,clearance()+.09f) || !range.safe(r,fineGap))continue;
        auto k=unsigned(eligible.size());
        if(!member.emplace(o,k).second)continue;
        eligible.push_back(o);
        reduce.index.add(r);
    }
    if(eligible.empty()){status=fmt::format("No matching spikes on this route in group {}.",group);return false;}
    return true;
}

bool Session::applyTrim() {
    if(level->m_playbackMode!=PlaybackMode::Not || !level->m_objects ||
       stamp()!=builtStamp || reduce.cover.keep.size()!=eligible.size() ||
       (!reduce.masked && reduce.cover.size()!=int(eligible.size()))){
        status="Could not verify this batch. Nothing removed.";return false;
    }
    // Verify membership again before dereferencing anything saved across playtests.
    std::unordered_set<GameObject*> live;
    auto all=level->m_objects;
    for(unsigned i=0;i<all->count();++i)live.insert(static_cast<GameObject*>(all->objectAtIndex(i)));
    auto cut=CCArray::create();
    if(!cut){status="No undo storage. Nothing removed.";return false;}
    for(unsigned k=0;k<eligible.size();++k){
        auto o=eligible[k];
        if(!live.contains(o) || !signature(o) || locked(o) || rect(o)!=reduce.index.boxes[k]){
            status="A spike changed during testing. Nothing removed.";return false;
        }
        if(!reduce.cover.keep[k])cut->addObject(o);
    }
    int count=int(cut->count());
    if(count){
        auto undo=UndoObject::createWithArray(cut,UndoCommand::DeleteMulti);
        if(!undo){status="Undo unavailable. Nothing removed.";return false;}
        ui->deselectAll();
        resume.clear();removeBatch(cut);
        level->addToUndoList(undo,false);
        level->m_groupsChanged=true;
        ui->updateButtons();ui->updateObjectInfoLabel();
    }
    trimmed=count;
    placed=reduce.cover.size();
    // Retain our original paste as a membership filter on later trims.
    // Deleted objects remain owned by the editor's undo history.
    builtStamp=stamp();
    status=fmt::format("Removed {} / kept {} on this route",count,placed);
    return true;
}

// Only work with the current paste action. An unrelated object sharing
// the group, layer or coordinates must never enter the removal set.
bool Session::currentPaste()const {
    return batch && batch->m_objects && level->m_undoObjects && level->m_undoObjects->count() &&
        level->m_undoObjects->lastObject()==static_cast<UndoObject*>(batch) &&
        level->m_playbackMode==PlaybackMode::Not && batchSpikeCount()==unsigned(placed) &&
        stamp()==builtStamp;
}

void Session::resetReduction() {
    reduce=Reduction{};eligible.clear();member.clear();
}

// The confirmation dialog can be dismissed. Do not alter the active
// timing report, recording or placement ownership while it is open.
bool Session::previewTrim() {
    if(mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not ||
       tape.steps.empty() || ui->m_isPaused)return false;
    auto expected=hasEdits()?builtStamp:recordStamp;
    if(expected && expected!=stamp()){
        status="Level changed. Record this route again.";return false;
    }
    bool possible=false;
    for(auto [i,clicks]:timings(tape.inputs)){
        if(!clicks && !releases)continue;
        possible=true;
        if(neighbor(tape,i,-1,tps,true)<0 || neighbor(tape,i,1,tps,true)<0){
            status="Off-grid clicks. Match TPS and leave space at both ends.";return false;
        }
    }
    if(!possible){status="No testable inputs. Record a longer route.";return false;}
    resetReduction();
    Guard range;
    if(!range.protect(tape,false)){status="Missing route samples. Record again.";return false;}
    if(!collectGroup(range)){resetReduction();return false;}
    builtStamp=stamp();
    return true;
}

bool Session::prepare(bool old) {
    if(mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not || tape.steps.empty())return false;
    if(old){
        if(eligible.empty() && !previewTrim())return false;
        if(stamp()!=builtStamp || !level->m_objects){
            resetReduction();status="Group changed. Nothing removed.";return false;
        }
        readOnly=true;
        routeOnly=false;
        original.reset();
    }else{
        if(hasEdits()){status="Record a new route first.";return false;}
        resetReduction();
        auto route=std::make_unique<Guard>();
        rebuildSolids();route->solids=&solidIndex;
        if(!route->protect(tape)){status="Record the route again.";return false;}
        auto measured=measure();if(!measured)return false;
        shape=*measured;original=std::move(route);builtStamp=stamp();
    }
    makeTrials();
    if(trials.size()<3){
        status="No testable clicks. Match TPS and record a longer route.";return false;
    }
    reduce.start(int(trials.size()),old);
    return true;
}

bool Session::masked(GameObject* o)const {
    if(!reduce.existing || reduce.pass==Pass::normal || reduce.pass==Pass::reference)return false;
    auto it=member.find(o);
    return it!=member.end() && reduce.suppress(it->second);
}

void Session::maskCandidates(std::vector<GameObject*>& hazards,int& count,int start) {
    // Only the temporary hazard list for this collision call is filtered.
    // Leave the level, the group state and all other objects untouched.
    if(start<0 || start>count || size_t(count)>hazards.size()){
        failure="Unsupported collision list. Nothing removed.";return;
    }
    int out=start;
    for(int i=start;i<count;i++){
        if(masked(hazards[i])){reduce.masked=true;continue;}
        hazards[out++]=hazards[i];
    }
    count=out;
}

// A theoretical contact may miss in the real game. If any fresh pick
// failed, retain coverage only for observed kills. Recheck that smaller
// set in the editor with the same safeguards as a saved-group trim.
bool Session::refine() {
    if(!batch || !batch->m_objects || int(batchSpikeCount())!=placed ||
       placed!=reduce.cover.size())return false;
    Coverage actual;
    actual.hits.resize(trials.size());
    std::vector<unsigned> slot(reduce.cover.keep.size());
    unsigned selected=0;
    for(unsigned i=0;i<slot.size();++i)if(reduce.cover.keep[i])slot[i]=selected++;
    for(unsigned i=0;i<trials.size();++i){
        if(!reduce.required[i] || reduce.natural[i])continue;
        for(auto k:reduce.cover.hits[i])if(reduce.cover.keep[k])actual.hits[i].push_back(slot[k]);
        if(actual.hits[i].empty())return false;
    }
    actual.solve(selected);
    if(actual.size()>=placed)return false;
    reduce.index=Contacts{};
    for(unsigned k=0;k<selected;++k){
        auto o=static_cast<GameObject*>(batch->m_objects->objectAtIndex(k));
        eligible.push_back(o);member.emplace(o,k);reduce.index.add(rect(o));
    }
    reduce.existing=true;reduce.masked=false;
    reduce.cover=std::move(actual);
    startPass();return true;
}

void Session::nextPass(int locked) {
    if(!hasBaseline || stamp()!=builtStamp){
        hasBaseline=false;finish("Level changed during checks. No cleanup applied.");return;
    }
    if(reduce.pass==Pass::reference){
        if(std::count(reduce.required.begin(),reduce.required.end(),true)==0){
            finish("No blocked timings detected. Check damage settings. No trim.");return;
        }
        reduce.pass=Pass::scan;startPass();return;
    }
    if(reduce.pass==Pass::scan){
        if((reduce.existing && !reduce.masked) || !reduce.plan()){
            hasBaseline=false;finish("Could not isolate the spikes. Nothing removed.");return;
        }
        if(!reduce.existing){
            std::vector<Spot> points;
            for(unsigned i=0;i<reduce.cover.keep.size();++i)
                if(reduce.cover.keep[i])points.push_back(reduce.options[i]);
            if(guarded){
                Plan border(shape,tps,clearance(),spikeSpacing);
                border.corridor(*original,tape);
                if(border.overflow || border.points.size()+points.size()>Plan::maxPoints){
                    hasBaseline=false;finish("Corridor exceeds 75,000 spikes. Record a shorter section.");return;
                }
                points.insert(points.end(),border.points.begin(),border.points.end());
            }
            if(points.empty()){
                finish(fmt::format("No new spikes needed or possible. {}/{} tight.",locked,checks.size()));return;
            }
            if(!place(points)){hasBaseline=false;finish(status);return;}
        }
        log::info("Testing {} spikes across {} inputs",reduce.existing?reduce.cover.size():placed,checks.size());
        reduce.masked=false;reduce.pass=Pass::verify;startPass();return;
    }
    if(reduce.existing){
        if(!applyTrim()){hasBaseline=false;finish(status);return;}
        readOnly=true;
        resetReduction();queueSpecial(Stage::finalRun,0);return;
    }else{
        if(!guarded && refine())return;
        status=fmt::format("{} spikes in group {}",placed,group);
    }
    int escapes=0;
    for(auto const& c:checks)escapes+=c.skipped==Result::open;
    if(guarded)finish(fmt::format("{} / {}/{} tight / {} skips survived",status,locked,checks.size(),escapes));
    else finish(fmt::format("{}  /  {}/{} tight at {} TPS",status,locked,checks.size(),tps));
}

} // namespace tf
