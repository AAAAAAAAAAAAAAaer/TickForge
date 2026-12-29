#include "Session.hpp"
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;
using namespace forge;

class $modify(TFEditor,EditorUI){
    bool init(LevelEditorLayer* layer){
        if(!EditorUI::init(layer))return false;
        if(auto s=tf::Session::make(this,layer))addChild(s,124);
        return true;
    }
};
class $modify(TFPlaytest,LevelEditorLayer){
    void onStopPlaytest(){
        auto s=tf::current;
        bool died=m_player1->m_maybeIsColliding || (m_gameState.m_isDualMode && m_player2->m_maybeIsColliding);
        LevelEditorLayer::onStopPlaytest();
        if(s && s==tf::current && s->level==this)s->manualStop(died);
    }
    void playerTookDamage(PlayerObject* p){
        if(auto s=tf::current;s && s->live(this)){
            if(s->recover(p)){p->m_isDead=false;return;}
            s->damage();
        }
        LevelEditorLayer::playerTookDamage(p);
    }
    void updateEditor(float dt){
        auto s=tf::current;
        if(!s || !s->live(this))return LevelEditorLayer::updateEditor(dt);
        if(s->mode==tf::Mode::record){
            if(s->importing)m_queuedButtons.clear();
            s->saveFrame(dt);
            s->updating=true;
            LevelEditorLayer::updateEditor(dt);
            s->updating=false;
            if(s==tf::current && s->live(this) && !s->invalid && !s->damaged)
                s->tape.frameEnds.push_back(int(s->tape.steps.size())-1);
            return;
        }
        if(!s->strictDamage()){s->failure="Noclip was enabled during verification.";return;}
        // The bypass runs the physics. TFTicks::update drives it.
        if(s->deferred){
            if(!s->stalled())LevelEditorLayer::updateEditor(dt);
            return;
        }
        // Apply after the outer display scheduler has consumed its own delta.
        // Loading inside begin() lets the next display update alter m_extraDelta.
        if(s->tick<0 && !s->frame && !s->stalledFrames)s->resumeTrial();
        // Each iteration is a full, unmodified editor frame, even at 6000 TPS.
        replaySlice([&](ReplayBudget& budget){
            if(s!=tf::current || !s->live(this) || s->mode!=tf::Mode::test ||
               s->exhausted() || s->tick+1>=s->expectedSteps() ||
               !s->failure.empty() || s->failTick>=0 || s->ui->m_isPaused)return false;
            if(s->rejoined)return false;
            budget=replayBudget(s->turbo,s->tape,s->trials[s->testIndex],s->actions,s->cursor,s->tick);
            int previousTick=s->tick;
            auto delta=s->replayFrame();
            LevelEditorLayer::updateEditor(delta);
            if(s!=tf::current || !s->live(this) || !s->acknowledgeFrame(previousTick))return false;
            s->cacheFrame();
            return true;
        });
    }
};
// Eclipse 1.10 plays through PlayerObject from processQueuedButtons,
// skipping GJBaseGameLayer::handleButton. Capture only the editor's real
// players during input dispatch, never trajectory clones or reset calls.
class $modify(TFPlayerInput,PlayerObject){
    void postCollision(float dt,bool between){
        if(auto s=tf::current;s && s->collecting==this)s->sampleContacts(this);
        PlayerObject::postCollision(dt,between);
    }
    bool pushButton(PlayerButton key){return tfDispatch(key,true);}
    bool releaseButton(PlayerButton key){return tfDispatch(key,false);}
    bool tfDispatch(PlayerButton key,bool down){
        auto next=[&](){return down?PlayerObject::pushButton(key):PlayerObject::releaseButton(key);};
        auto s=tf::current;
        if(!s || !s->running || s->mode!=tf::Mode::record || s->importing)return next();
        auto level=s->level;
        if(!s->live(level) || (this!=level->m_player1 && this!=level->m_player2))return next();
        s->onPlayerInput(down,int(key),this==level->m_player1,
                         level->m_levelSettings && level->m_levelSettings->m_twoPlayerMode);
        InputScope::Call guard(s->inputScope.playerDepth);
        return next();
    }
};
class $modify(TFTicks,GJBaseGameLayer){
    static void onModify(auto& self){
        // Inside every TPS bypass, so a repeated batch keeps its step count.
        (void)self.setHookPriority("GJBaseGameLayer::update",Priority::VeryLate);
        (void)self.setHookPriorityAfter("GJBaseGameLayer::update","decks.echo");
        (void)self.setHookPriorityAfter("GJBaseGameLayer::update","eclipse.eclipse-menu");
        (void)self.setHookPriority("GJBaseGameLayer::checkCollisions",Priority::VeryLate);
        (void)self.setHookPriority("GJBaseGameLayer::processQueuedButtons",Priority::VeryEarly);
        (void)self.setHookPriorityBefore("GJBaseGameLayer::processQueuedButtons","eclipse.eclipse-menu");
        (void)self.setHookPriorityAfter("GJBaseGameLayer::handleButton","eclipse.eclipse-menu");
    }
    void update(float dt){
        auto s=tf::current;
        if(!s || !s->live(this) || s->mode!=tf::Mode::test || !s->deferred)return GJBaseGameLayer::update(dt);
        if(!s->strictDamage()){s->failure="Noclip was enabled during verification.";return;}
        // A bypass may send several small batches per redraw. One slice is enough.
        auto redraw=CCDirector::get()->getTotalFrames();
        if(redraw==s->redraw)return;
        s->redraw=redraw;
        s->drive([&]{GJBaseGameLayer::update(dt);});
    }
    void processQueuedButtons(float dt,bool clear){
        auto s=tf::current;
        if(!s || !s->live(this))return GJBaseGameLayer::processQueuedButtons(dt,clear);
        if(s->importing){
            m_queuedButtons.clear();
            if(dt>0)s->importDue();
            return;
        }
        if(s->mode==tf::Mode::test){
            // Only the test tape may drive these trials. Eclipse normally
            // appends its original inputs after the native queue runs.
            m_queuedButtons.clear();
            if(dt>0 && s->tick>=0)s->playInputs();
            return;
        }
        InputScope::Call guard(s->inputScope.queueDepth);
        GJBaseGameLayer::processQueuedButtons(dt,clear);
    }
    void handleButton(bool down,int key,bool p1){
        auto s=tf::current;
        if(s && s->live(this)){
            if(s->importing)return;
            if(s->mode==tf::Mode::test && !s->inject)return;
            if(s->mode==tf::Mode::record){
                if(!s->inputScope.layerDepth)s->onInput(down,key,p1);
                InputScope::Call guard(s->inputScope.layerDepth);
                return GJBaseGameLayer::handleButton(down,key,p1);
            }
        }
        GJBaseGameLayer::handleButton(down,key,p1);
    }
    void processCommands(float dt,bool half,bool last){
        auto s=tf::current;
        if(!s || !s->live(this) || !(dt>0))
            return GJBaseGameLayer::processCommands(dt,half,last);
        s->onCommand(dt);
        if(!s->live(this))return GJBaseGameLayer::processCommands(dt,half,last);
        if(s->importing && (s->tape.steps.size()==1 || s->tape.steps.size()==1000 || s->tape.steps.size()%500000==0))
            log::info("Capture step {} / dt {} / GD progress {} / {} inputs",s->tape.steps.size(),dt,m_gameState.m_currentProgress,s->macroAt);
        if(s->mode==tf::Mode::test && s->stage==tf::Session::Stage::timing && (s->testIndex==0 || s->resume.skipped) &&
           s->failure.empty() && s->failTick<0 && !s->resume.check(s->level,s->tick))
            s->failure="Checkpoint input state changed.";
        if(s->mode==tf::Mode::test && s->stage==tf::Session::Stage::timing && s->reduce.pass==Pass::normal &&
           s->failure.empty() && s->failTick<0 && !s->rejoined){
            auto const& job=s->trials[s->testIndex];
            if(job.which>=0 && s->resume.rejoins(s->level,s->tick,std::max(job.at,s->tape.inputs[job.which].tick)))
                s->rejoined=true;
        }
        GJBaseGameLayer::processCommands(dt,half,last);
        if(s!=tf::current || !s->live(this))return;
        if(s->importing)s->importDue();
        s->inside=false;
        if(s->mode==tf::Mode::test){
            s->playInputs();
            if(s->stage==tf::Session::Stage::timing && (s->testIndex==0 || s->resume.skipped) &&
               s->failure.empty() && s->failTick<0 && !s->resume.measured(s->level,s->tick,s->cursor))
                s->failure="Checkpoint command state changed.";
        }
    }
    CCArray* damagingObjectsInRect(CCRect area,bool enabled){
        auto found=GJBaseGameLayer::damagingObjectsInRect(area,enabled);
        auto s=tf::current;
        if(!s || !s->live(this))return found;
        return s->filterBeam(found,{area.origin.x,area.origin.y,
            area.origin.x+area.size.width,area.origin.y+area.size.height});
    }
    void collisionCheckObjects(PlayerObject* p,std::vector<GameObject*>* objects,int count,float dt){
        auto s=tf::current;
        bool watch=s && s->collecting==p;
        bool mask=s && s->reduce.existing && (s->reduce.pass==Pass::scan || s->reduce.pass==Pass::verify);
        if(!s || (!watch && !mask) || !s->live(this) || (p!=m_player1 && p!=m_player2))
            return GJBaseGameLayer::collisionCheckObjects(p,objects,count,dt);
        int first=m_hazardCollisionObjectsCount;
        GJBaseGameLayer::collisionCheckObjects(p,objects,count,dt);
        if(s!=tf::current || !s->live(this))return;
        if(mask)s->maskCandidates(m_hazardCollisionObjects,m_hazardCollisionObjectsCount,first);
        if(watch)s->inspectCandidates(m_hazardCollisionObjects,m_hazardCollisionObjectsCount,first);
    }
    int checkCollisions(PlayerObject* p,float dt,bool ignore){
        auto s=tf::current;
        if(!s || !s->live(this) || !p || (p!=m_player1 && p!=m_player2))
            return GJBaseGameLayer::checkCollisions(p,dt,ignore);
        int player=p==m_player2?1:0;
        Box before=tf::rect(p);
        bool watch=s->checking();
        if(watch)s->beginContacts(p);
        bool layerIgnore=m_ignoreDamage,playerIgnore=p->m_ignoreDamage;
        m_ignoreDamage=false;p->m_ignoreDamage=false;
        int hit=GJBaseGameLayer::checkCollisions(p,dt,false);
        bool bypass=m_ignoreDamage || p->m_ignoreDamage;
        m_ignoreDamage=layerIgnore;p->m_ignoreDamage=playerIgnore;
        if(s==tf::current && s->live(this)){
            if(watch)s->finishContacts(p);
            // Despite its name this field is GD's death mark. A crush into a block
            // sets nothing else, and GD stops the playtest after the batch.
            bool crushed=p->m_maybeIsColliding;
            if(crushed && s->mode==tf::Mode::record)s->crush();
            crushed=crushed && s->mode==tf::Mode::test;
            if(watch && (hit==1 || p->m_isDead || crushed) && (s->mode!=tf::Mode::record || !s->damaged))
                log::info("GD hit P{} at ({},{}) / {} candidates / {} solids / hit {} dead {}",player+1,before.x(),before.y(),s->candidates.size(),m_solidCollisionObjectsCount,hit,p->m_isDead);
            if(bypass && s->mode==tf::Mode::test)s->failure="External damage bypass detected. No verified result.";
            if((hit==1 || p->m_isDead || crushed) && s->recover(p)){
                if(crushed)p->m_maybeIsColliding=false;
                p->m_isDead=crushed=false;hit=0;
            }
            s->collision(player,before,tf::rect(p),hit==1 || p->m_isDead || crushed);
        }
        return hit;
    }
};
