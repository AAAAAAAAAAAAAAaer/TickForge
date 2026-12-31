#pragma once
// Only engine entry points are simulated. The actual sessions, passes,
// correction solver and replay scheduling are compiled from production.
#include "Resume.hpp"
#include <cassert>
#include <format>
#include <iostream>
#include <memory>
namespace tf {
using namespace forge;
namespace fmt=std;
struct CCNode{
    virtual ~CCNode()=default;
    virtual void update(float){}
    virtual void onEnter(){}
    virtual void onExit(){}
    void setVisible(bool on){visible=on;}
    bool isVisible() const {return visible;}
    bool visible=true;
    void removeFromParent(){}
};
struct CCLabelBMFont:CCNode{
    std::string text;
    const char* getString()const{return text.c_str();}
};
using CCMenu=CCNode;
using CCDrawNode=CCNode;
using CCObject=CCNode;
struct ccColor3B {int r,g,b;};
namespace log {
template<class... T> void info(T const&...) {}
template<class... T> void warn(T const&...) {}
}

enum class PlaybackMode {Not,Playing,Paused};
enum class UndoCommand {Paste,DeleteMulti,Transform};
enum class GameObjectType {Hazard,Other,AnimatedHazard,Solid,Slope,Breakable};
struct OBB { std::array<Spot,4> m_corners;bool overlaps(OBB*){return true;} };
template<class T>using Ref=T*;
using CCPoint=Spot;
enum class PlayerButton { Jump=1, Left=2, Right=3 };
enum class GJGameEvent {JumpPush,JumpRelease,LeftPush,LeftRelease,RightPush,RightRelease};
struct GameObject {
    virtual ~GameObject()=default;
    bool m_isTrigger=false;
    std::vector<int> keys;
    bool pushButton(PlayerButton k){keys.push_back(int(k));return true;}
    bool releaseButton(PlayerButton k){keys.push_back(-int(k));return true;}
    short m_editorLayer=0,m_editorLayer2=0;
    int m_objectID=8,group=0,m_groupCount=1,m_linkedGroup=0;
    float m_startRotationX=0,m_startRotationY=0,m_customScaleX=.25f,m_customScaleY=.25f;
    GameObject* m_collidedObject=nullptr;
    bool m_isDecoration=false,m_isNoTouch=false,m_isHide=false,m_hasNoGlow=false;
    bool m_isDontFade=false,m_isDontEnter=false,m_boxOffsetCalculated=true;
    bool dirty=false,present=true,wide=false,m_shouldUseOuterOb=false,m_slopeIsHazard=false;
    int m_uniqueID=0;float m_objectRadius=0;
    std::array<short,10>* m_groups=nullptr;
    void setOrientedRectDirty(bool){}
    OBB* getOrientedBox(){return nullptr;}
    bool getGroupDisabled(){return false;}
    float sx=1,sy=1;
    Spot pos{};
    GameObjectType m_objectType=GameObjectType::Hazard;
    void updateCustomScaleX(float v){sx=v;}
    void updateCustomScaleY(float v){sy=v;}
    void dirtifyObjectRect(){dirty=true;}
    Spot getRealPosition(){return pos;}
    bool belongsToGroup(int n){return n==group;}
};
struct EffectGameObject : GameObject {
    int m_targetGroupID=0;
    float m_opacity=1.f,m_duration=.5f;
    bool m_isSpawnTriggered=false,m_isTouchTriggered=false,m_isMultiTriggered=false;
};
namespace geode::cast {
template<class T> T typeinfo_cast(GameObject* o){return dynamic_cast<T>(o);}
}
using PlayerObject=GameObject;
inline Box rect(GameObject* o){
    if(o->m_objectType==GameObjectType::Solid || o->m_objectType==GameObjectType::Slope)
        return Shape{5,5,0,0}.at(o->pos);
    assert(o->dirty && !o->m_boxOffsetCalculated);
    assert(o->sx==.25f && o->sy==.25f);
    return Shape{3*o->sx,o->wide?10.f:6*o->sy,0,-1.5f*o->sy}.at(o->pos);
}
struct CCArray {
    std::vector<void*> items;
    static CCArray* create(){static std::vector<std::unique_ptr<CCArray>> arrays;return arrays.emplace_back(std::make_unique<CCArray>()).get();}
    void addObject(void* p){items.push_back(p);}
    void insertObject(void* p,unsigned i){items.insert(items.begin()+i,p);}
    void* objectAtIndex(int i){return items.at(i);}
    void removeObjectAtIndex(unsigned i){items.erase(items.begin()+i);}
    void removeLastObject(){items.pop_back();}
    void* lastObject(){return items.back();}
    unsigned count(){return unsigned(items.size());}
};
struct UndoObject {
    inline static bool rejectUndo=false;
    CCArray* m_objects;
    UndoCommand kind;
    static UndoObject* createWithTransformObjects(CCArray* a,UndoCommand cmd){return createWithArray(a,cmd);}
    static UndoObject* createWithArray(CCArray* a,UndoCommand cmd){
        if(rejectUndo)return nullptr;
        static std::vector<std::unique_ptr<UndoObject>> undo;
        auto u=undo.emplace_back(std::make_unique<UndoObject>()).get();u->m_objects=a;u->kind=cmd;return u;
    }
};
struct PlayerButtonCommand {double m_timestamp;};
struct Editor {
    bool m_isPaused=false,m_uiHidden=false,m_clickBetweenSteps=false,canPlay=true;
    uint64_t m_randomSeed{},m_replayRandSeed{};
    PlayerObject one,two,*m_player1=&one;
    struct Settings {bool m_twoPlayerMode=false;} settings,*m_levelSettings=&settings;
    struct GameState {bool m_isDualMode=false;unsigned m_currentProgress=0;} m_gameState;
    int m_clicks=0,events=0,effects=0;
    bool m_jumping=false,held=false;
    Editor* m_effectManager=this;
    void gameEventTriggered(GJGameEvent,int,int id){assert(id==1 || id==2);++events;}
    void playerButton(bool,bool){++effects;}
    void handleButton(bool value,int key,bool p1){assert(key==1 && p1);held=value;}
    std::vector<PlayerButtonCommand> m_queuedButtons;
    double m_timestamp=0;
    int m_playtestBtn=0,m_playtestStopBtn=1;
    void onPlaytest(int){if(canPlay)m_playbackMode=PlaybackMode::Playing;}
    void onStopPlaytest(int){m_playbackMode=PlaybackMode::Not;}

    int m_solidCollisionObjectsCount=0;
    std::vector<GameObject*> m_solidCollisionObjects;
    PlayerObject* m_player2=nullptr;
    bool objectIntersectsCircle(PlayerObject*,GameObject*){return false;}
    bool rejectMove=false;
    int moveNumber=0,rejectMoveNumber=-1,failAtObject=-1;
    void moveObject(GameObject* o,Spot d){if(!rejectMove && ++moveNumber!=rejectMoveNumber){o->pos.x+=d.x;o->pos.y+=d.y;}}
    short m_currentLayer=-1;
    std::vector<bool> m_lockedLayers=std::vector<bool>(10000);
    int changeLayerAt=-1;
    std::vector<std::unique_ptr<GameObject>> store;
    CCArray objects,*m_objects=&objects;
    void setVisible(bool){} void deselectAll(){}
    CCArray history,*m_undoObjects=&history;
    bool m_groupsChanged=false,m_triggersChanged=false,shift=false,rejectAlpha=false;
    PlaybackMode m_playbackMode=PlaybackMode::Not;
    int reject=-1,wide=-1;
    int live=0;
    GameObject* createObject(int id,Spot p,bool noUndo){
        assert((id==8 || id==1007) && noUndo);
        if(int(store.size())==failAtObject || (id==1007 && rejectAlpha))return nullptr;
        std::unique_ptr<GameObject> created;
        if(id==1007){
            created=std::make_unique<EffectGameObject>();
            created->m_isTrigger=true;
            created->m_objectType=GameObjectType::Other;
            created->m_groupCount=0;
        }else created=std::make_unique<GameObject>();
        auto o=store.emplace_back(std::move(created)).get();
        o->m_objectID=id;
        o->m_uniqueID=int(store.size());o->m_editorLayer=std::max(0,int(m_currentLayer));
        o->m_editorLayer2=0;
        o->pos=p;
        if(shift)o->pos.y+=90;
        o->wide=int(store.size())==wide;
        objects.addObject(o);++live;return o;
    }
    void addObjectToGroup(GameObject* o,int g){
        if(int(store.size())!=reject)o->group=g;
        if(int(store.size())==changeLayerAt)o->m_editorLayer2=9;
    }
    void removeObject(GameObject* o,bool noUndo){
        assert(noUndo && o->present);o->present=false;--live;
        std::erase(objects.items,static_cast<void*>(o));
    }
    void addToUndoList(UndoObject* u,bool flag){assert(!flag);history.addObject(u);}
    void updateButtons(){}
    void updateObjectInfoLabel(){}
    std::string getLevelString(){
        std::string result;
        for(auto& o:store)if(o->present)
            result+=std::format("{}/{}/{}/{}/{}/{};",o->m_uniqueID,o->pos.x,o->pos.y,
                                o->group,o->m_editorLayer,o->m_editorLayer2);
        return result;
    }
};

using LevelEditorLayer=Editor;
using GJBaseGameLayer=Editor;
using EditorUI=Editor;
struct NativeResume {
    bool enabled=false,coldOnce=false,outerClock=false;
    char const* why="";
    std::vector<Boundary> taken;
    size_t points()const{return taken.size();}
    std::string limits()const{return {};}
    static constexpr int maxFailures=3;
    void rebase(Editor*){}
    int skipped=0,failures=0,count=0,reused=0,checkAt=-1;
    void capture(Editor*,Boundary b,int){taken.push_back(b);}
    bool restore(Editor*,Tape const&,Trial,auto const&,Boundary&){return false;}
    bool before(Editor*,Tape const&,int,auto const&,Boundary&){return false;}
    void clear(){enabled=false;skipped=0;checkAt=-1;}
    void prepare(Editor*,Tape const&,int,bool use,auto const&){enabled=use;}
    void prepareRecording(Editor*,bool use){enabled=use;}
};
struct Mod {
    static Mod* get(){static Mod mod;return &mod;}
    bool turbo=true;
    template<class T>T getSettingValue(std::string_view){return turbo;}
};
struct Loader {
    static Loader* get(){static Loader l;return &l;}
    bool loaded=false;
    bool isModLoaded(std::string_view)const{return loaded;}
};
namespace eclipse {
namespace __internal__ {
struct VTable{
    bool Config_setBoolInternal=true,Config_getBoolInternal=true,
         Config_getDoubleInternal=true,Config_setDoubleInternal=true;
};
inline VTable& getVTable(){static VTable v;return v;}
}
namespace config {
inline bool bypass=false,noclip=false;
inline double rate=240;
template<class T>T getInternal(std::string_view key,T){
    if(key=="player.noclip")return noclip;
    if(key=="global.tpsbypass.toggle")return bypass;
    assert(key=="global.tpsbypass");return rate;
}
template<class T>void setInternal(std::string_view key,T value){
    if(key=="player.noclip")noclip=value;
    else if(key=="global.tpsbypass.toggle")bypass=value;
    else{assert(key=="global.tpsbypass");rate=value;}
}
}
}
}
