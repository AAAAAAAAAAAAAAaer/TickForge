#include "Session.hpp"

namespace tf {

uint64_t Session::stamp()const {
    // Keep audit results tied to the current editor snapshot.
    return std::hash<std::string>{}(level->getLevelString());
}

void Session::removeBatch(CCArray* result) {
    if(!result)return;
    for(int i=int(result->count())-1;i>=0;--i)
        level->removeObject(static_cast<GameObject*>(result->objectAtIndex(i)),true);
}

// Both editor-layer fields can make an object appear on a layer.
// Leave the current editing layer alone, even when it is empty.
short Session::freeHazardLayer()const {
    auto all=level->m_objects;
    if(!all)return 0;
    std::array<bool,10000> used{};
    auto mark=[&](int index){
        if(index>0 && index<int(used.size()))used[index]=true;
    };
    mark(level->m_currentLayer);
    for(unsigned i=0;i<all->count();++i){
        auto obj=static_cast<GameObject*>(all->objectAtIndex(i));
        if(!obj)continue;
        mark(obj->m_editorLayer);
        mark(obj->m_editorLayer2);
    }
    auto const& locked=level->m_lockedLayers;
    for(size_t i=1;i<used.size();++i)
        if(!used[i] && (i>=locked.size() || !locked[i]))return short(i);
    return 0;
}

EffectGameObject* Session::startAlpha(GameObject* object) {
    if(!object || object->m_objectID!=alphaID || !object->m_isTrigger ||
       object->m_editorLayer<=0 || object->m_editorLayer2 || object->m_groupCount ||
       std::abs(object->getRealPosition().x-alphaStartX)>.002f)return nullptr;
    auto trigger=geode::cast::typeinfo_cast<EffectGameObject*>(object);
    if(!trigger || trigger->m_isSpawnTriggered || trigger->m_isTouchTriggered ||
       trigger->m_isMultiTriggered || trigger->m_opacity!=0.f || trigger->m_duration!=0.f)return nullptr;
    return trigger;
}

void Session::refreshAlphaLayers() {
    alphaLayers.fill(0);
    auto objects=level->m_objects;
    for(unsigned i=0;objects && i<objects->count();++i){
        auto trigger=startAlpha(static_cast<GameObject*>(objects->objectAtIndex(i)));
        if(!trigger || trigger->m_targetGroupID<1 || trigger->m_targetGroupID>=int(alphaLayers.size()))continue;
        auto& layer=alphaLayers[trigger->m_targetGroupID];
        layer=layer==0?trigger->m_editorLayer:-1;
    }
}

bool Session::alphaGroupAvailable() {
    refreshAlphaLayers();
    auto objects=level->m_objects;
    if(!objects)return false;
    for(unsigned i=0;i<objects->count();++i){
        auto object=static_cast<GameObject*>(objects->objectAtIndex(i));
        if(!object)continue;
        auto alpha=object->m_objectID==alphaID?geode::cast::typeinfo_cast<EffectGameObject*>(object):nullptr;
        if((object->belongsToGroup(group) && !signature(object)) ||
           (alpha && alpha->m_targetGroupID==group && (!startAlpha(alpha) || alphaLayers[group]<0))){
            status=fmt::format("Group {} has other objects or Alpha triggers. Use a dedicated group.",group);
            return false;
        }
    }
    return true;
}

bool Session::chooseAlphaLayer() {
    if(!alphaGroupAvailable())return false;
    hazardLayer=alphaLayers[group]>0?alphaLayers[group]:freeHazardLayer();
    auto const& lockedLayers=level->m_lockedLayers;
    if(!hazardLayer || (size_t(hazardLayer)<lockedLayers.size() && lockedLayers[hazardLayer])){
        status="No usable, unlocked spike layer. Nothing placed.";
        return false;
    }
    return true;
}

GameObject* Session::createStartAlpha() {
    auto object=level->createObject(alphaID,CCPoint{alphaStartX,105.f},true);
    if(object){
        object->m_editorLayer=hazardLayer;
        object->m_editorLayer2=0;
        if(auto trigger=geode::cast::typeinfo_cast<EffectGameObject*>(object)){
            trigger->m_targetGroupID=group;
            trigger->m_opacity=0.f;
            trigger->m_duration=0.f;
            if(startAlpha(trigger)==trigger){
                level->m_triggersChanged=true;
                return trigger;
            }
        }
        level->removeObject(object,true);
    }
    status="Could not place the start Alpha trigger. Batch removed.";
    return nullptr;
}

unsigned Session::batchSpikeCount()const {
    if(!batch || !batch->m_objects || !batch->m_objects->count())return 0;
    auto items=batch->m_objects;
    auto tail=static_cast<GameObject*>(items->lastObject());
    return items->count()-unsigned(tail->m_objectID==alphaID);
}

// Collision samples are already in world coordinates. The GD 2.2091
// string importer adds 90 to saved Y values, so never feed it these points.
GameObject* Session::spike(Spot point,Box& hitbox,bool probe) {
    if(!(point.x>=0 && point.y>=0 && point.x<=9999999.f && point.y<=9999999.f)){
        status="Invalid editor coordinates.";return nullptr;
    }
    if(!probe && !hazardLayer){status="No free hazard layer.";return nullptr;}
    auto o=level->createObject(8,CCPoint{point.x,point.y},true);
    if(!o){
        status="GD couldn't create spike 8. Check the object limit.";
        log::warn("{} At ({}, {})",status,point.x,point.y);
        return nullptr;
    }
    auto reject=[&](std::string why)->GameObject*{
        status=std::move(why);
        log::warn("{} Target ({}, {}), ID {}, type {}, group {}, box [{}, {}, {}, {}]",
                  status,point.x,point.y,o->m_objectID,int(o->m_objectType),group,
                  hitbox.l,hitbox.b,hitbox.r,hitbox.t);
        level->removeObject(o,true);
        return nullptr;
    };
    if(o->m_objectID!=8 || o->m_objectType!=GameObjectType::Hazard)
        return reject("GD created a non-hazard for spike 8.");
    o->updateCustomScaleX(.25f);
    o->updateCustomScaleY(.25f);
    o->m_isHide=false;
    o->m_hasNoGlow=true;
    o->m_isDontFade=true;
    o->m_isDontEnter=true;
    o->m_boxOffsetCalculated=false;
    o->dirtifyObjectRect();
    auto actual=o->getRealPosition();
    hitbox=rect(o);
    if(!std::isfinite(actual.x) || !std::isfinite(actual.y) ||
       std::abs(actual.x-point.x)>.002f || std::abs(actual.y-point.y)>.002f)
        return reject(fmt::format("Spike moved by {:.2f}, {:.2f} units.",actual.x-point.x,actual.y-point.y));
    if(!hitbox.valid() || std::abs(hitbox.x()-actual.x)>10 || std::abs(hitbox.y()-actual.y)>10)
        return reject("GD returned an invalid spike hitbox. See the Geode log.");
    if(!probe){
        // Use one dedicated editor layer for the corridor and every retry.
        o->m_editorLayer=hazardLayer;
        o->m_editorLayer2=0;
        if(!o->belongsToGroup(group))level->addObjectToGroup(o,group);
        if(!o->belongsToGroup(group))
            return reject(fmt::format("GD rejected group {}. Choose another group.",group));
        if(o->m_editorLayer!=hazardLayer || o->m_editorLayer2!=0)
            return reject(fmt::format("GD rejected editor layer {}.",hazardLayer));
        if(o->m_isHide || o->m_isNoTouch || o->m_isDecoration)
            return reject("Spike visibility or collision settings changed.");
    }
    return o;
}

std::optional<Shape> Session::measure() {
    constexpr Spot point{120,120};
    Box r;
    auto o=spike(point,r,true);
    if(!o)return {};
    auto anchor=o->getRealPosition();
    Shape result{(r.r-r.l)*.5f,(r.t-r.b)*.5f,r.x()-anchor.x,r.y()-anchor.y};
    level->removeObject(o,true);
    log::info("Spike 8 hitbox {} x {}, offset ({}, {})",2*result.halfW,2*result.halfH,result.ox,result.oy);
    return result;
}

// At extreme rates a target tick can fall between two recorded steps.
bool Session::gridded()const {
    if(routeOnly || !fineTiming(tps) || !tape.presses())return true;
    for(auto [i,clicks]:timings(tape.inputs))if(clicks &&
        neighbor(tape,i,-1,tps,true)>=0 && neighbor(tape,i,1,tps,true)>=0)return true;
    return false;
}

bool Session::build() {
    if(tape.steps.empty() || placed || mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not)return false;
    if(!gridded()){
        status="No press has both target ticks. Match physics TPS and leave room around clicks.";
        return false;
    }
    Guard guard;
    if(original && scanned)guard=std::move(*original);
    else if(!guard.protect(tape)){status="Missing collision steps. Record again.";return false;}
    guard.solids=&solidIndex;
    auto shape=measure();
    if(!shape){ui->updateButtons();return false;}
    Plan plan(*shape,tps,clearance(),spikeSpacing);
    plan.corridor(guard,tape);
    if(plan.overflow){status="Over 75,000 objects. Record a shorter section.";return false;}
    if(plan.points.empty()){status="No safe positions around this path.";return false;}
    original=std::make_unique<Guard>(std::move(guard));
    this->shape=*shape;
    return place(plan.points);
}

bool Session::place(std::vector<Spot> const& points) {
    if(!original || points.empty() || points.size()>Plan::maxPoints || group<1 || group>9999){
        status="No usable spike positions.";return false;
    }
    if(!chooseAlphaLayer())return false;
    bool needsAlpha=alphaLayers[group]==0;
    if(scanned && stamp()!=recordStamp){status="Level changed. Record again.";return false;}
    auto a=CCArray::create();
    if(!a){status="Cannot allocate the spike batch.";return false;}
    unsigned skipped=0;
    for(auto p:points){
        Box r;
        auto o=spike(p,r);
        if(!o){
            removeBatch(a);ui->updateButtons();return false;
        }
        // Only keep the actual editor hitbox if it clears the entire tape.
        if(!original->safe(r,clearance())){
            level->removeObject(o,true);
            ++skipped;continue;
        }
        a->addObject(o);
    }
    if(!a->count()){
        ui->updateButtons();status="No spikes cleared the recorded path.";return false;
    }
    int spikeCount=int(a->count());
    if(needsAlpha){
        auto trigger=createStartAlpha();
        if(!trigger){
            removeBatch(a);ui->updateButtons();return false;
        }
        a->addObject(trigger); // Keep it after every spike in the paste array.
    }
    auto undo=UndoObject::createWithArray(a,UndoCommand::Paste);
    if(!undo){
        removeBatch(a);ui->updateButtons();
        status="Undo unavailable. Batch removed.";return false;
    }
    // Stage the complete, validated paste and its undo object before
    // touching any pre-existing hazard. A failed repair discards the paste.
    if(scanned && !contacts.empty()){
        builtStamp=stamp();
        if(!commitCorrections()){
            removeBatch(a);ui->updateButtons();ui->updateObjectInfoLabel();
            builtStamp=recordStamp;
            return false;
        }
    }
    resume.clear();
    level->addToUndoList(undo,false);
    batch=undo;
    alphaLayers[group]=hazardLayer;
    level->m_groupsChanged=true;
    ui->updateButtons();ui->updateObjectInfoLabel();
    placed=spikeCount;builtStamp=stamp();
    status=fmt::format("{} hazards / Group {} / Layer {}. Undo removes the batch.",placed,group,hazardLayer);
    if(skipped)status=fmt::format("{} hazards / Group {} / Layer {}. Skipped {} unsafe spots.",placed,group,hazardLayer,skipped);
    log::info("{}",status);
    return true;
}

// A blocked variation never needs a new spike. Search only on survival.
void Session::sampleGate(int p,Box actual,Step const& ref) {
    if(retried || verifying || !original || !actual.valid())return;
    // The step before a trial starts from a save state is the original's.
    auto old=trailTick[p]==tick-1?trail[p]:tick?tape.after(tape.steps[tick-1],p):Box{};
    if(old.valid() && gates.beams.size()<4 && Guard::teleported(old,actual,ref.dt))
        if(auto beam=Guard::beam(old,actual))gates.beams.push_back(*beam);
    if((ref.mask&(1u<<p)) && actual.same(tape.after(ref,p),0.f))return;
    gates.observe(actual,tape.after(ref,p),true);
}

void Session::findGates() {
    alternatives.clear();
    if(!original)return;
    // Honor the spike margin first. Go closer only for a click that has no other
    // way to become one frame, and never after a spike has hit the route.
    auto add=[&](Box box,bool precision,float gap){
        auto spot=precision?fineGate(*original,shape,box,gap):separatingGate(*original,shape,box,gap);
        if(!spot)return;
        for(auto old:alternatives)if(old.x==spot->x && old.y==spot->y)return;
        alternatives.push_back(*spot);
    };
    // Prefer a wide separation. Avoid spending all retries at the same
    // point in time by spreading the search across the sampled route.
    for(float gap:{clearance(),fineGap})for(bool precision:{false,true}){
        if(passes && gap<clearance())continue;
        const auto limit=alternatives.size()+3;
        if(gates.distance>0)add(gates.peak,precision,gap);
        for(unsigned k=0;k<gates.count && alternatives.size()<limit;++k){
            unsigned column=k%3;
            unsigned i=column*(gates.count/3)+std::min(column,gates.count%3)+k/3;
            add(gates.boxes[i],precision,gap);
        }
        if(!precision)for(auto beam:gates.beams)
            if(auto spot=beamGate(*original,shape,beam,gap))alternatives.push_back(*spot);
    }
    std::reverse(alternatives.begin(),alternatives.end());
}

bool Session::tighten() {
    if(!suggestion || !original || !batch || !batch->m_objects || !level->m_undoObjects ||
       !level->m_undoObjects->count() || level->m_undoObjects->lastObject()!=static_cast<UndoObject*>(batch) ||
       level->m_playbackMode!=PlaybackMode::Not || placed>=int(Plan::maxPoints) ||
       batchSpikeCount()!=unsigned(placed) || stamp()!=builtStamp)return false;
    Box r;
    auto o=spike(*suggestion,r);
    if(!o)return false;
    if(!original->safe(r,fineGap)){
        level->removeObject(o,true);return false;
    }
    batch->m_objects->insertObject(o,unsigned(placed));
    ++placed;++extra;
    level->m_groupsChanged=true;
    // A spike clear of the route is appended last. Every save state stays valid.
    resume.rebase(level);
    ui->updateButtons();
    builtStamp=stamp();
    return true;
}

void Session::discardMiss() {
    // Only the last spike appended for this retry belongs to the trial.
    if(!extra || !batch || !batch->m_objects || !level->m_undoObjects ||
       !level->m_undoObjects->count() || level->m_undoObjects->lastObject()!=static_cast<UndoObject*>(batch) ||
       level->m_playbackMode!=PlaybackMode::Not || batchSpikeCount()!=unsigned(placed) ||
       stamp()!=builtStamp)return;
    auto o=static_cast<GameObject*>(batch->m_objects->objectAtIndex(placed-1));
    if(!signature(o))return;
    level->removeObject(o,true);
    resume.rebase(level);
    batch->m_objects->removeObjectAtIndex(placed-1);
    --placed;--extra;level->m_groupsChanged=true;
    builtStamp=stamp();ui->updateButtons();ui->updateObjectInfoLabel();
}

bool Session::signature(GameObject* o)const {
    if(!generated(o) || !o->belongsToGroup(group))return false;
    return o->m_isHide || (group>0 && group<int(alphaLayers.size()) &&
        alphaLayers[group]>0 && o->m_editorLayer==alphaLayers[group] && o->m_editorLayer2==0);
}

bool Session::locked(GameObject* o)const {
    auto const& layers=level->m_lockedLayers;
    auto isLocked=[&](int n){return n>=0 && size_t(n)<layers.size() && layers[n];};
    return isLocked(o->m_editorLayer) || (o->m_editorLayer2>0 && isLocked(o->m_editorLayer2));
}

} // namespace tf
