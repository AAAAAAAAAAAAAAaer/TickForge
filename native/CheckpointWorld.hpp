#pragma once
#include <memory>
#include <unordered_set>
#include <vector>

namespace tf {
// A game-state value copy contains pointers into the editor. Keep object
// identity separate from the payload and validate it before loading either.
struct WatchedObject {
    unsigned slot;
    int uid;
    GameObject* object;
    EnhancedGameObject* enhanced;
    bool live(LevelEditorLayer* level)const{
        auto all=level->m_objects;
        return all && slot<all->count() && all->objectAtIndex(slot)==object && object->m_uniqueID==uid;
    }
    unsigned char flags()const{
        return (object->m_isActivated<<3) | (object->m_isDisabled<<4) | (object->m_isDisabled2<<5) |
            (object->m_isGroupDisabled<<6) | (object->m_isGroupDisabledTemp<<7) |
            (enhanced?(enhanced->m_activated | (enhanced->m_activatedByPlayer1<<1) |
                        (enhanced->m_activatedByPlayer2<<2)):0);
    }
    void apply(unsigned char f)const{
        object->m_isActivated=f&8;object->m_isDisabled=f&16;object->m_isDisabled2=f&32;
        object->m_isGroupDisabled=f&64;object->m_isGroupDisabledTemp=f&128;
        if(enhanced){
            enhanced->m_activated=f&1;enhanced->m_activatedByPlayer1=f&2;
            enhanced->m_activatedByPlayer2=f&4;
        }
    }
};

struct Transform {
    double x,y;
    float px,py,rx,ry,sx,sy,scaleX,scaleY,angleX,angleY,lastX,lastY;
    static Transform read(GameObject* o){
        return {o->m_positionX,o->m_positionY,o->m_positionXOffset,o->m_positionYOffset,
                o->m_rotationXOffset,o->m_rotationYOffset,o->m_scaleXOffset,o->m_scaleYOffset,
                o->m_scaleX,o->m_scaleY,o->getRotationX(),o->getRotationY(),
                o->m_lastPosition.x,o->m_lastPosition.y};
    }
    bool operator==(Transform const&)const=default;
    bool samePose(Transform const& b)const{
        auto a=*this;a.lastX=b.lastX;a.lastY=b.lastY;
        return a==b;
    }
};

struct NativeLayout {
    std::vector<WatchedObject> watched;
    std::vector<unsigned> moving;
    unsigned objectCount=0;
    bool effects=false,twoPlayer=false;
    bool scan(LevelEditorLayer* l){
        if(!l || !l->m_objects)return false;
        objectCount=l->m_objects->count();
        twoPlayer=l->m_levelSettings && l->m_levelSettings->m_twoPlayerMode;
        std::unordered_set<int> targets;
        using T=GameObjectType;
        for(unsigned i=0;i<objectCount;++i){
            auto o=static_cast<GameObject*>(l->m_objects->objectAtIndex(i));
            if(!o)continue;
            // Never guess the contents of an unsupported trigger, collectable,
            // collision block, animation, or an independently moving object.
            if(o->m_isTrigger || o->m_objectType==T::Modifier){
                int id=o->m_objectID;
                if(id==901 || id==1346 || id==1049 || id==1007){
                    auto effect=geode::cast::typeinfo_cast<EffectGameObject*>(o);
                    if(!effect || effect->m_targetGroupID<=0)return false;
                    targets.insert(effect->m_targetGroupID);
                    effects=true;
                }else if(o->m_isColorTrigger || id==1006)effects=true;
                else if(id!=31 && id!=200 && id!=201 && id!=202 && id!=203 && id!=1334)return false;
            }
            switch(o->m_objectType){
                case T::Breakable:case T::CollisionObject:case T::CustomRing:
                case T::AnimatedHazard:case T::Collectible:case T::UserCoin:
                case T::SecretCoin:case T::TeleportOrb:case T::TeleportPortal:return false;
                default:break;
            }
        }
        for(unsigned i=0;i<objectCount;++i){
            auto o=static_cast<GameObject*>(l->m_objects->objectAtIndex(i));
            if(!o)continue;
            bool target=false;
            if(!targets.empty() && o->m_groupCount>0){
                if(o->m_groupCount>10 || !o->m_groups || o->m_hasGroupParent || o->m_hasAreaParent)return false;
                for(int j=0;j<o->m_groupCount;++j)
                    if(targets.contains((*o->m_groups)[j])){target=true;break;}
            }
            if(!target && !o->m_isTrigger && (o->m_objectType==T::Solid || o->m_objectType==T::Hazard ||
               o->m_objectType==T::Slope || o->m_objectType==T::Decoration))continue;
            auto e=geode::cast::typeinfo_cast<EnhancedGameObject*>(o);
            if(e && (e->m_hasCustomAnimation || e->m_hasCustomRotation))return false;
            if(target)moving.push_back(unsigned(watched.size()));
            watched.push_back({i,o->m_uniqueID,o,e});
            if(watched.size()>8192 || moving.size()>1024)return false;
        }
        return true;
    }
    bool compatible(LevelEditorLayer* l)const{
        if(!l->m_objects || objectCount!=l->m_objects->count() ||
           twoPlayer!=bool(l->m_levelSettings && l->m_levelSettings->m_twoPlayerMode))return false;
        for(auto& entry:watched)if(!entry.live(l))return false;
        return true;
    }
    size_t estimate()const{
        return watched.size()+moving.size()*sizeof(Transform)+(effects?32768u:0u);
    }
};

// Store a single immutable copy of identical activation vectors. Only moved
// group members need transforms. Static geometry never scales with click count.
struct WorldFrame {
    std::shared_ptr<std::vector<unsigned char> const> flags;
    std::vector<Transform> pose;
    std::unique_ptr<EffectManagerState> effects;
    bool take(LevelEditorLayer* l,NativeLayout const& layout,WorldFrame const* previous){
        if(!layout.compatible(l))return false;
        if(previous && previous->flags && previous->flags->size()==layout.watched.size() &&
           std::equal(layout.watched.begin(),layout.watched.end(),previous->flags->begin(),
              [](auto const& item,unsigned char old){return item.flags()==old;}))flags=previous->flags;
        else{
            auto state=std::make_shared<std::vector<unsigned char>>();
            state->reserve(layout.watched.size());
            for(auto& entry:layout.watched)state->push_back(entry.flags());
            flags=std::move(state);
        }
        pose.reserve(layout.moving.size());
        for(auto i:layout.moving)pose.push_back(Transform::read(layout.watched[i].object));
        if(layout.effects){
            if(!l->m_effectManager)return false;
            effects=std::make_unique<EffectManagerState>();
            l->m_effectManager->saveToState(*effects);
        }
        return true;
    }
    bool matches(NativeLayout const& layout)const{
        for(unsigned j=0;j<pose.size();++j)
            if(!pose[j].samePose(Transform::read(layout.watched[layout.moving[j]].object)))return false;
        return true;
    }
    void load(LevelEditorLayer* l,NativeLayout const& layout)const{
        if(effects){
            // loadFromState takes a mutable reference. A retry must see the
            // identical, pristine snapshot even if the engine consumes it.
            auto copy=*effects;
            l->m_effectManager->loadFromState(copy);
        }
        for(unsigned j=0;j<flags->size();++j)layout.watched[j].apply((*flags)[j]);
        for(unsigned j=0;j<pose.size();++j){
            auto o=layout.watched[layout.moving[j]].object;
            o->m_lastPosition.x=pose[j].lastX;o->m_lastPosition.y=pose[j].lastY;
        }
    }
};
}
