#include "Widgets.hpp"
namespace tf {
Box rect(GameObject* o){
    const auto& r=o->getObjectRect();
    return {r.origin.x,r.origin.y,r.origin.x+r.size.width,r.origin.y+r.size.height};
}
Session* Session::make(EditorUI* ui,LevelEditorLayer* layer) {
    auto s=new Session();
    if(!s->init()){delete s;return nullptr;}
    s->autorelease();s->ui=ui;s->level=layer;
    s->setID("session"_spr);
    s->tps=std::clamp(Mod::get()->getSavedValue<int>("tps",240),1,maxTPS);
    s->spikeMargin=marginFromSetting(Mod::get()->getSettingValue<double>("spike-margin"));
    s->spikeSpacing=int(Mod::get()->getSettingValue<int64_t>("spike-spacing"));
    s->releases=Mod::get()->getSavedValue<bool>("releases",false);
    s->routeOnly=Mod::get()->getSavedValue<bool>("route-only",false);
    auto size=CCDirector::get()->getWinSize();
    auto menu=CCMenu::create();menu->setPosition({0,0});menu->setID("tools"_spr);
    auto spr=ButtonSprite::create("Buff",58,0,.63f,true,"bigFont.fnt","GJ_button_02.png",32.f);
    spr->setScale(.66f);
    auto open=CCMenuItemSpriteExtra::create(spr,s,menu_selector(Session::onOpen));
    open->setID("buff"_spr);
    open->setPosition({size.width*.5f,size.height-34.f});
    menu->addChild(open);s->addChild(menu,5);s->tool=menu;
    s->hud=label(s,"",size.width*.5f,size.height-16,.65f,aqua,size.width*.78f);
    s->hud->setVisible(false);
    s->scheduleUpdate();
    return s;
}

void Session::onEnter() {
    CCNode::onEnter();current=this;
}

void Session::onExit() {
    if(markers){markers->removeFromParent();markers=nullptr;}
    restoreDamage();
    if(current==this)current=nullptr;
    resetReduction();resume.clear();
    running=pending=false; mode=Mode::idle;
    if(ghost){ghost->removeFromParent();ghost=nullptr;}
    CCNode::onExit();
}

Session::~Session() {restoreDamage();if(current==this)current=nullptr;}

int Session::freeID() {auto group=level->getNextFreeGroupID({});
    return group>=1 && group<=9999?group:0;}

void Session::onOpen(CCObject*) {
    if(current!=this || openDelay || mode!=Mode::idle || level->m_playbackMode!=PlaybackMode::Not || ui->m_isPaused)return;
    auto distance=marginFromSetting(Mod::get()->getSettingValue<double>("spike-margin"));
    int spacing=int(Mod::get()->getSettingValue<int64_t>("spike-spacing"));
    if(distance!=spikeMargin || spacing!=spikeSpacing){
        spikeMargin=distance;spikeSpacing=spacing;
        resume.clear();reportReady=hasBaseline=false;windows.clear();
        status="Spike settings changed. Press Buff to apply them.";
    }
    if(!recordCount && !placed)group=freeID();
    openDelay=0;panel(this);
}

void Session::setHUD(std::string msg,ccColor3B color) {
    hud->setString(msg.c_str());hud->setColor(color);hud->setVisible(true);
    hud->setScale(std::min(.70f,CCDirector::get()->getWinSize().width*.79f/std::max(hud->getContentWidth(),1.f)));
}

void Session::makePreview(){
    if(!level->m_objectLayer || !Mod::get()->getSettingValue<bool>("preview"))return;
    ghost=CCDrawNode::create();
    if(ghost){
        ghost->setID("hitbox-preview"_spr);
        level->m_objectLayer->addChild(ghost,10000);
    }
}

void Session::preview(){
    const size_t n=tape.steps.size();
    if(!n || n==lastPreview)return;
    lastPreview=n;
    if(int(tape.clock*5)!=lastHUD){
        lastHUD=int(tape.clock*5);
        setHUD(fmt::format("{}   {:.1f}s   /   {}   /   Stop to {}",
            importing?"IMPORT":directPresses?"REC + BOT":"REC",tape.clock,pressCount(recordedPresses),
            importing?"cancel":"finish"));
    }
    if(!ghost)return;
    ghost->clear();
    // Keep the same visible history at 240 and 50,000 TPS. Sample the
    // actual timestamp rather than drawing every step of a dense recording.
    constexpr double trail=.30;
    constexpr int dots=48;
    const double end=tape.steps.back().time;
    size_t prior=n;
    for(int slot=0;slot<=dots;++slot){
        auto time=end-trail*(dots-slot)/dots;
        if(time<0)continue;
        auto i=slot==dots?n-1:size_t(std::lower_bound(tape.steps.begin(),tape.steps.end(),time,
            [](Step const& step,double t){return step.time<t;})-tape.steps.begin());
        if(i>=n || (i==prior && slot!=dots) || (i==n-1 && slot!=dots))continue;
        prior=i;
        auto const& s=tape.steps[i];
        for(int p=0;p<2;++p)if(s.mask&(1<<p)){
            auto r=tape.after(s,p);
            if(!r.valid())continue;
            float alpha=.12f+.72f*slot/dots;
            ccColor4F col=p?ccColor4F{1,.68f,.2f,alpha}:ccColor4F{.18f,1,.83f,alpha};
            if(i==n-1)ghost->drawRect({r.l,r.b},{r.r,r.t},{0,0,0,0},.48f,col);
            else {
                ghost->drawDot({r.x(),r.t+clearance()},.72f,col);
                ghost->drawDot({r.x(),r.b-clearance()},.72f,col);
            }
        }
    }
}
Physics physics(PlayerObject* p,LevelEditorLayer* l){
    auto mode=p->m_isDart?"Wave":p->m_isShip?"Ship":p->m_isBall?"Ball":p->m_isBird?"UFO":
        p->m_isRobot?"Robot":p->m_isSpider?"Spider":p->m_isSwing?"Swing":"Cube";
    return {p->m_position.x,p->m_position.y,p->getRotation(),p->m_playerSpeed,p->m_vehicleSize,
        p->m_platformerXVelocity,p->m_yVelocity,p->m_gravity,mode,p->m_isUpsideDown,
        p->m_isOnGround,l->m_gameState.m_isDualMode,p->m_isSideways};
}
void Session::drawIncidents(){
    if(markers){markers->removeFromParent();markers=nullptr;}
    if(incidents.rows.empty() || !level->m_objectLayer || mode!=Mode::idle)return;
    markers=CCDrawNode::create();if(!markers)return;
    markers->setID("death-markers"_spr);level->m_objectLayer->addChild(markers,10001);
    CCDrawNode* draw=markers;
    size_t i=0;
    for(auto& r:incidents.rows){
        float x=r.state.x,y=r.state.y;
        if(!std::isfinite(x) || !std::isfinite(y))continue;
        if(i && i%400==0){
            draw=CCDrawNode::create();if(!draw)break;
            markers->addChild(draw);
        }
        ccColor4F color=r.generated?ccColor4F{1,.74f,.1f,1}:ccColor4F{1,.16f,.32f,1};
        draw->drawDot({x,y},7.f,{.08f,.02f,.12f,.86f});
        draw->drawSegment({x-4,y-4},{x+4,y+4},1.3f,color);
        draw->drawSegment({x+4,y-4},{x-4,y+4},1.3f,color);
        if(i<128)label(markers,fmt::format("P{} F{}  #{}",r.player+1,r.first,r.type),
            x,y+12,.32f,r.generated?gold:coral,72);
        ++i;
    }
}
} // namespace tf
