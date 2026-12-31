#include "Session.hpp"

namespace tf {

bool Session::diagnostic()const {return mode==Mode::record || stage==Stage::diagnose;}

bool Session::originalJob()const {
    return mode==Mode::test && testIndex<int(trials.size()) && trials[testIndex].which<0 &&
           reduce.pass==Pass::normal;
}

bool Session::checking()const {return mode==Mode::record || originalJob();}

void Session::resetRepairs() {
    stage=Stage::timing;repairOnly=scanned=false;contactData=0;
    moved=deleted=offGrid=checksMade=0;lastUnsafe=-1;firstUnsafe=INT32_MAX;
    incidents.clear();unknownDeath=-1;assisted=false;passes=0;refreshing=false;refreshed.reset();
    drawIncidents();
    candidates.clear();contacts.clear();attempts.clear();constraints.clear();solidIndex={};
    collecting=nullptr;recordStamp=0;localEnd=-1;liveSolids={};lastSolid.clear();nativeLists=false;
}

bool Session::generated(GameObject* o) {
    return o && o->m_objectID==8 && o->m_objectType==GameObjectType::Hazard &&
        o->m_hasNoGlow && o->m_isDontFade && o->m_isDontEnter &&
        o->m_groupCount==1 && o->m_linkedGroup<=0 && !o->m_isDecoration && !o->m_isNoTouch &&
        std::abs(o->m_customScaleX-.25f)<.0001f && std::abs(o->m_customScaleY-.25f)<.0001f &&
        std::abs(o->m_startRotationX)<.0001f && std::abs(o->m_startRotationY)<.0001f;
}

void Session::rebuildSolids() {
    solidIndex={};liveSolids.sealDense();solidIndex.solids=&liveSolids;
    auto all=level->m_objects;
    if(!all)return;
    for(unsigned i=0;i<all->count();++i){
        auto o=static_cast<GameObject*>(all->objectAtIndex(i));
        if(!o || o->m_isDecoration || o->m_isNoTouch)continue;
        auto t=o->m_objectType;
        if(t!=GameObjectType::Solid && t!=GameObjectType::Breakable &&
           !(t==GameObjectType::Slope && !o->m_slopeIsHazard))continue;
        // The enclosing box is deliberately conservative for slopes and rotations.
        auto b=rect(o);
        if(o->m_shouldUseOuterOb)if(auto ob=o->getOrientedBox())
            for(auto v:ob->m_corners)b=Guard::merge(b,{v.x,v.y,v.x,v.y});
        solidIndex.addSolid(b);
    }
}

void Session::logHits() {
    for(auto& [o,c]:contacts){
        if(c.solid)log::info("Solid overlap with hazard uid {} type {} at ({}, {})",c.uid,c.type,c.hazard.x(),c.hazard.y());
        for(int p=0;p<2;p++)for(auto span:c.times[p])
            log::info("P{} F{}..{} hazard uid {} type {} / first hazard [{},{},{},{}] player [{},{},{},{}]",
                p+1,span.first,span.last,c.uid,c.type,span.hazard.l,span.hazard.b,span.hazard.r,span.hazard.t,
                span.player.l,span.player.b,span.player.r,span.player.t);
    }
}

void Session::beginContacts(PlayerObject* p) {
    candidates.clear();sampled=false;collecting=p;
}

void Session::inspectCandidates(std::vector<GameObject*>& list,int& count,int start) {
    if(start<0 || count<start || size_t(count)>list.size()){
        if(mode==Mode::record)invalid=true;
        else failure="Unexpected hazard list. No verified result.";
        return;
    }
    nativeLists=true;
    if(diagnostic())for(int i=start;i<count;i++)if(list[i])candidates.push_back(list[i]);
    if(diagnostic())count=start;
}

void Session::sampleContacts(PlayerObject* p) {
    if(!p || p!=collecting || sampled || damaged || invalid || !failure.empty())return;
    sampled=true;
    int at=mode==Mode::record?int(tape.steps.size())-1:tick;
    if(at<0 || at>=int(tape.steps.size()))return;
    int side=p==level->m_player2;
    auto a=rect(p);
    ++checksMade;
    if(diagnostic()){
        auto& solids=level->m_solidCollisionObjects;
        int n=level->m_solidCollisionObjectsCount;
        if(n<0 || size_t(n)>solids.size()){
            invalid=mode==Mode::record;
            failure="Invalid solid collision list. Record again.";return;
        }
        for(int i=0;i<n;++i){
            auto o=solids[i];
            if(!o || o->m_isDecoration || o->m_isNoTouch || o->m_slopeIsHazard)continue;
            auto b=rect(o);auto& old=lastSolid[o];
            if(!old.same(b,0.f)){
                if(b.valid())liveSolids.add(b,true);
                else liveSolids.addSolid(b);
                old=b;
            }
        }
    }
    if(!diagnostic())return;
    if(!a.valid()){if(mode==Mode::record)invalid=true;else failure="Invalid live player hitbox.";return;}
    for(auto o:candidates){
        if(o->getGroupDisabled() || o->m_isDecoration || o->m_isNoTouch)continue;
        auto b=rect(o);
        if(o->m_objectRadius>0){
            if(!level->objectIntersectsCircle(p,o))continue;
        }else if(!a.touches(b))continue;
        if(o->m_shouldUseOuterOb){
            auto ob=o->getOrientedBox(),pb=p->getOrientedBox();
            if(ob && pb && !ob->overlaps(pb))continue;
        }
        markIncident(p,o,at,b);
        auto& c=contacts[o];c.uid=o->m_uniqueID;c.type=o->m_objectID;
        auto total=c.times[side].size()+c.relative.size();
        c.add(at,side,a,b);
        contactData+=c.times[side].size()+c.relative.size()-total;
        if(contactData>2000000 || contacts.size()>Plan::maxPoints){
            invalid=mode==Mode::record;
            failure="Too many hazard contacts. Record a shorter section.";return;
        }
        firstUnsafe=std::min(firstUnsafe,at);

    }
}

// The spider beam reads hazards directly, before any collision list exists.
// Hide the same spikes from it that this pass hides from collisions.
CCArray* Session::filterBeam(CCArray* hazards,Box beam) {
    bool scan=diagnostic();
    if(!hazards || (!scan && !reduce.existing))return hazards;
    auto visible=CCArray::create();
    if(!visible)return hazards;
    int at=mode==Mode::record?int(tape.steps.size())-1:tick;
    for(unsigned i=0;i<hazards->count();++i){
        auto o=static_cast<GameObject*>(hazards->objectAtIndex(i));
        if(scan?!signature(o):!masked(o)){visible->addObject(o);continue;}
        if(!scan){reduce.masked=true;continue;}
        if(at<0)continue;
        auto b=rect(o);auto part=beam;
        part.b=std::max(beam.b,b.b-30);part.t=std::min(beam.t,b.t+30);
        part.l=std::max(beam.l,b.l-30);part.r=std::min(beam.r,b.r+30);
        auto& c=contacts[o];c.uid=o->m_uniqueID;c.type=o->m_objectID;
        c.add(at,0,part,b);firstUnsafe=std::min(firstUnsafe,at);
        markIncident(level->m_player1,o,at,b);
    }
    return visible;
}

void Session::finishContacts(PlayerObject* p) {
    sampleContacts(p);collecting=nullptr;
}

// Include buried spikes from a previous TickForge run near this recording.
// An arbitrary object is never selected just because it shares a group.
void Session::findBuried(Guard& route) {
    auto all=level->m_objects;
    bool old=false;
    for(unsigned i=0;all && i<all->count();++i){
        auto o=static_cast<GameObject*>(all->objectAtIndex(i));
        if(o==level->m_player1 || o==level->m_player2 || !signature(o))continue;
        auto b=rect(o);
        if(!b.valid() || (!contacts.contains(o) && route.safe(b,36.f)))continue;
        // Timing spikes may sit inside the margin. Only real contact is a fault.
        if(!solidIndex.safe(b,fineGap) || !route.safe(b,fineGap)){
            auto& c=contacts[o];c.solid=true;
            if(c.earliest==INT32_MAX)c.hazard=b;
            c.uid=o->m_uniqueID;c.type=o->m_objectID;
        }
        if(!old)hazardLayer=o->m_editorLayer;
        old=true;
    }
    repairOnly=old;
}

// Remove this group's hidden spikes along the route. Anything else is left alone.
bool Session::clearCorridor() {
    refreshAlphaLayers();
    Guard route;
    if(!route.protect(tape)){status="Missing collision samples. Record again.";return false;}
    std::unordered_set<GameObject*> own;
    if(batch && batch->m_objects)for(unsigned i=0;i<batch->m_objects->count();++i)
        own.insert(static_cast<GameObject*>(batch->m_objects->objectAtIndex(i)));
    auto old=CCArray::create();
    if(!old){status="Cannot allocate undo storage. Nothing changed.";return false;}
    auto all=level->m_objects;
    for(unsigned i=0;i<all->count();++i){
        auto o=static_cast<GameObject*>(all->objectAtIndex(i));
        if(o==level->m_player1 || o==level->m_player2 || !signature(o) ||
           (!own.contains(o) && route.safe(rect(o),36.f)))continue;
        if(locked(o)){status=fmt::format("Spikes in group {} are on a locked layer. Nothing changed.",group);return false;}
        old->addObject(o);
    }
    if(old->count()){
        auto undo=UndoObject::createWithArray(old,UndoCommand::DeleteMulti);
        if(!undo){status="Undo unavailable. Nothing changed.";return false;}
        for(unsigned i=0;i<old->count();++i)contacts.erase(static_cast<GameObject*>(old->objectAtIndex(i)));
        std::erase_if(incidents.rows,[](auto const& row){return row.generated;});incidents.latest.clear();
        ui->deselectAll();removeBatch(old);level->addToUndoList(undo,false);
        level->m_groupsChanged=true;ui->updateButtons();ui->updateObjectInfoLabel();
    }
    resume.clear();batch=nullptr;placed=extra=0;hazardLayer=0;
    repairOnly=false;trimmed=-1;reportReady=hasBaseline=false;windows.clear();
    builtStamp=stamp();
    return true;
}

bool Session::reposition(GameObject* o,Spot target) {
    auto old=o->getRealPosition();
    ui->moveObject(o,{target.x-old.x,target.y-old.y});
    o->m_boxOffsetCalculated=false;o->dirtifyObjectRect();o->setOrientedRectDirty(true);
    auto now=o->getRealPosition();
    return std::abs(now.x-target.x)<.0005f && std::abs(now.y-target.y)<.0005f;
}

bool Session::correctContacts(Guard const& route) {
    if(!onlyGenerated())return false;
    if(contacts.empty())return true;
    if(level->m_playbackMode!=PlaybackMode::Not || !level->m_objects || stamp()!=builtStamp){
        status="Level changed. No correction applied.";return false;
    }
    logHits();
    std::unordered_set<GameObject*> live;
    auto all=level->m_objects;
    for(unsigned i=0;i<all->count();++i)live.insert(static_cast<GameObject*>(all->objectAtIndex(i)));
    struct Change {GameObject* o;Spot from,to;float pad;};
    std::vector<Change> move;
    auto oldMoves=CCArray::create(),oldDeletes=CCArray::create();
    if(!oldMoves || !oldDeletes){status="Could not allocate a correction batch.";return false;}
    std::unordered_set<GameObject*> owned,cut;
    if(batch && batch->m_objects){
        if(!currentPaste()){status="The current Buff action changed. No correction applied.";return false;}
        for(unsigned i=0;i<batch->m_objects->count();++i)
            owned.insert(static_cast<GameObject*>(batch->m_objects->objectAtIndex(i)));
    }
    firstUnsafe=INT32_MAX;localEnd=-1;
    for(auto& [o,c]:contacts){
        if(!live.contains(o) || o->m_uniqueID!=c.uid || o->m_objectID!=c.type ||
           (o->m_objectType!=GameObjectType::Hazard && o->m_objectType!=GameObjectType::AnimatedHazard &&
            !(o->m_objectType==GameObjectType::Slope && o->m_slopeIsHazard))){
            status="Contact no longer matches an editable hazard. No correction applied.";return false;
        }
        if(locked(o)){
            status=fmt::format("Hazard {} is on a locked layer. Nothing changed.",c.uid);
            return false;
        }
        auto b=rect(o);auto pos=o->getRealPosition();Spot from{pos.x,pos.y};
        if(!b.valid() || !std::isfinite(pos.x) || !std::isfinite(pos.y)){
            status="Unsupported hazard bounds. No verified result.";return false;
        }
        firstUnsafe=std::min(firstUnsafe,c.earliest);
        for(auto& series:c.times)if(!series.empty())localEnd=std::max(localEnd,series.back().last);
        if(c.solid)localEnd=int(tape.steps.size())-1;
        auto& tries=attempts[c.uid];
        // Include measured live contacts in the hazard's resting coordinate
        // system, e.g. when a move trigger offset its collision box.
        auto& extraBoxes=constraints[c.uid];
        if(c.earliest!=INT32_MAX){
            auto a=c.player;
            extraBoxes.add({a.l+(b.r-c.hazard.r),a.b+(b.t-c.hazard.t),
                            a.r+(b.l-c.hazard.l),a.t+(b.b-c.hazard.b)},true);
            for(auto q:c.relative)extraBoxes.add({q.l+b.r,q.b+b.t,q.r+b.l,q.t+b.b},true);
            extraBoxes.sealDense();
        }
        // Escalate only on a repeated native hit, including sub-ULP rounding.
        float pad=clearance()+(std::ldexp(fineGap,std::min(tries*2u,16u))-fineGap);
        auto answer=closestClear(from,b,route,&extraBoxes,pad);
        // Every hazard here is a generated spike. Drop one that has no safe spot
        // or keeps hitting, so the recorded route always survives in the end.
        if(answer.result!=Correction::found || tries>=4 || passes>=8 ||
           (answer.position.x==from.x && answer.position.y==from.y)){
            if(!owned.contains(o))oldDeletes->addObject(o);
            cut.insert(o);continue;
        }
        if(!owned.contains(o))oldMoves->addObject(o);
        move.push_back({o,from,answer.position,pad});
    }
    if(firstUnsafe==INT32_MAX)firstUnsafe=0;
    if(localEnd>=0)localEnd=std::min(int(tape.steps.size())-1,localEnd+std::max(4,tps/20));
    Ref<UndoObject> undoMove=nullptr,undoDelete=nullptr;
    if(oldMoves->count())undoMove=UndoObject::createWithTransformObjects(oldMoves,UndoCommand::Transform);
    if(oldDeletes->count())undoDelete=UndoObject::createWithArray(oldDeletes,UndoCommand::DeleteMulti);
    if((oldMoves->count()&&!undoMove)||(oldDeletes->count()&&!undoDelete)){
        status="Could not create correction undo. Nothing changed.";return false;
    }
    ui->deselectAll();
    size_t done=0;
    for(auto& change:move){
        auto o=change.o;
        ++done;
        bool ok=reposition(o,change.to);
        auto b=rect(o);
        if(!ok || !route.safe(b,clearance()) || !constraints[o->m_uniqueID].safe(b,clearance())){
            // The editor may round the anchor or include a live box offset.
            // Re-solve from the readback before giving up on this transaction.
            if(ok && b.valid()){
                auto next=closestClear(change.to,b,route,&constraints[o->m_uniqueID],change.pad+.001f);
                ok=next.result==Correction::found && reposition(o,next.position) &&
                   route.safe(rect(o),clearance()) && constraints[o->m_uniqueID].safe(rect(o),clearance());
            }else ok=false;
            if(!ok){
                bool restored=true;
                while(done){
                    auto& q=move[--done];
                    auto current=q.o->getRealPosition();
                    if(current.x==q.from.x && current.y==q.from.y)continue;
                    if(!reposition(q.o,q.from))restored=false;
                }
                if(!restored && undoMove)level->addToUndoList(undoMove,false);
                status=restored?"Correction rejected. All moves rolled back.":
                    "Rollback incomplete. Use Undo and inspect the level.";
                return false;
            }
        }
    }
    if(undoMove)level->addToUndoList(undoMove,false);
    if(undoDelete){removeBatch(oldDeletes);level->addToUndoList(undoDelete,false);}
    if(!cut.empty() && batch){
        auto items=batch->m_objects;
        for(int i=int(items->count())-1;i>=0;--i){
            auto o=static_cast<GameObject*>(items->objectAtIndex(i));
            if(!cut.contains(o))continue;
            level->removeObject(o,true);items->removeObjectAtIndex(i);
            if(i>=placed-extra)--extra;
            --placed;
        }
    }
    for(auto& q:move){
        ++attempts[q.o->m_uniqueID];auto pos=q.o->getRealPosition();
        log::info("Corrected hazard {} ({},{}) -> ({},{})",q.o->m_uniqueID,q.from.x,q.from.y,pos.x,pos.y);
    }
    resume.clear();
    moved+=int(move.size());deleted+=int(cut.size());
    level->m_groupsChanged=true;ui->updateButtons();ui->updateObjectInfoLabel();
    builtStamp=stamp();contacts.clear();return true;
}

bool Session::commitCorrections(){
    if(!original || !correctContacts(*original))return false;
    if(repairOnly)status=fmt::format("Checking this corridor / {} moved / {} removed",moved,deleted);
    return true;
}

bool Session::prime() {
    if(mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not ||
       !level->m_objects || tape.steps.empty() || stamp()!=recordStamp){
        status="Level changed since capture. Record or import again.";return false;
    }
    builtStamp=recordStamp;
    // A rejected previous plan must not leave inferred buried objects or
    // search constraints attached to the next group the user selects.
    std::erase_if(contacts,[](auto const& pair){return pair.second.earliest==INT32_MAX;});
    refreshAlphaLayers();
    if(!onlyGenerated())return false;
    for(auto& [object,contact]:contacts)contact.solid=false;
    constraints.clear();attempts.clear();repairOnly=scanned=false;hazardLayer=0;
    original.reset();
    rebuildSolids();
    auto route=std::make_unique<Guard>();
    if(!route->protect(tape)){status="Missing collision samples. Record again.";return false;}
    findBuried(*route);
    route->solids=&solidIndex;
    original=std::move(route);
    scanned=true;
    // Existing corridors need no paste. A new corridor defers all changes
    // until place() has obtained a usable undo for the complete batch.
    if(repairOnly && !commitCorrections()){repairOnly=false;return false;}
    return true;
}

void Session::markIncident(PlayerObject* p,GameObject* o,int at,Box obstacle){
    if(at<0)return;
    assisted=true;
    if(!incidents.add(at,p==level->m_player2,o?o->m_uniqueID:-1,o?o->m_objectID:0,
                      physics(p,level),obstacle,o && signature(o))){
        failure="Too many distinct deaths. Record a shorter route.";invalid=mode==Mode::record;
    }
}

bool Session::recover(PlayerObject* p){
    if(!diagnostic() || !p || (p!=level->m_player1 && p!=level->m_player2))return false;
    int at=mode==Mode::record?int(tape.steps.size())-1:tick;
    if(at<0 || at>=int(tape.steps.size()))return false;
    // The editor damage callback has no object argument. Trust a pointer only
    // if this collision actually supplied it. Contacts already cover hazards.
    GameObject* object=nullptr;
    auto n=level->m_solidCollisionObjectsCount;
    auto& solid=level->m_solidCollisionObjects;
    for(int i=0;i<n && i<int(solid.size());++i)
        if(solid[i] && solid[i]==p->m_collidedObject){object=solid[i];break;}
    markIncident(p,object,at,object?rect(object):Box{});
    if(unknownDeath<0)unknownDeath=at;
    return true;
}

bool Session::onlyGenerated(){
    if(unknownDeath>=0){
        status=fmt::format("Original level death at F{}. See Deaths. No repair attempted.",unknownDeath);return false;
    }
    if(contacts.empty())return true;
    std::unordered_set<GameObject*> live;
    auto objects=level->m_objects;
    for(unsigned i=0;objects && i<objects->count();++i)
        live.insert(static_cast<GameObject*>(objects->objectAtIndex(i)));
    std::unordered_set<GameObject*> owned;
    if(batch && batch->m_objects)for(unsigned i=0;i<batch->m_objects->count();++i)
        owned.insert(static_cast<GameObject*>(batch->m_objects->objectAtIndex(i)));
    int first=INT32_MAX;
    for(auto& [o,c]:contacts){
        if(!live.contains(o) || o->m_uniqueID!=c.uid || o->m_objectID!=c.type){
            status="Hazards changed. Run Check again.";return false;
        }
        if(!signature(o) || (!owned.empty() && !owned.contains(o))){
            first=std::min(first,c.earliest==INT32_MAX?0:c.earliest);
        }
    }
    if(first!=INT32_MAX){
        status=fmt::format("Original or other-group hit at F{}. See Deaths. No edits.",first);return false;
    }
    return true;
}
} // namespace tf
