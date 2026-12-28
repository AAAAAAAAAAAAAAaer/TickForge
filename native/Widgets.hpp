#pragma once
#include "Session.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/NineSlice.hpp>

namespace tf {
constexpr ccColor3B ink{7,18,43}, slate{47,75,126}, sky{135,218,255}, muted{168,193,225};
inline void fit(CCLabelBMFont* text,std::string const& value,float scale,float width,ccColor3B color){
    text->setString(value.c_str());
    text->setScale(std::min(scale,width/std::max(1.f,text->getContentWidth())));
    text->setColor(color);
}
inline CCLabelBMFont* label(CCNode* parent,std::string const& text,float x,float y,float scale,
                    ccColor3B color,float limit,const char* font="chatFont.fnt",float anchor=.5f){
    auto a=CCLabelBMFont::create(text.c_str(),font);
    a->setAnchorPoint({anchor,.5f});
    fit(a,text,scale,limit,color);
    a->setPosition({x,y});parent->addChild(a,4);return a;
}
inline NineSlice* tile(float w,float h,ccColor3B color,int opacity=255){
    auto box=NineSlice::create("square02b_001.png");
    box->setColor(color);box->setOpacity(opacity);box->setContentSize({w,h});
    return box;
}
struct Choice {
    CCMenuItemSpriteExtra* item=nullptr;
    NineSlice* background=nullptr;
    CCLabelBMFont* title=nullptr;
    void select(bool on){
        background->setColor(on?aqua:slate);
        title->setColor(on?ink:pale);
    }
    void enable(bool active){
        item->setEnabled(active);
        background->setOpacity(active?255:100);
        title->setOpacity(active?255:130);
    }
};
struct Window : Popup {
    bool initWindow(float w,float h){
        if(!Popup::init(w,h,"GJ_square02.png"))return false;
        m_bgSprite->setColor({121,153,194});
        m_closeBtn->setScale(.68f);
        return true;
    }
    void band(float x,float y,float w,float h,ccColor3B color=ink,int alpha=174){
        auto box=tile(w,h,color,alpha);
        box->setPosition({x,y});m_mainLayer->addChild(box,1);
    }
    Choice choice(std::string id,std::string const& text,float x,float y,float w,float h,SEL_MenuHandler fn,
                  ccColor3B bg=slate,ccColor3B fg=pale,float scale=.66f){
        auto box=tile(w,h,bg);
        auto title=label(box,text,w/2,h/2,scale,fg,w-9);
        auto item=CCMenuItemSpriteExtra::create(box,this,fn);
        item->setID(std::move(id));item->setPosition({x,y});
        m_buttonMenu->addChild(item);
        return {item,box,title};
    }
    CCMenuItemSpriteExtra* action(std::string id,const char* title,float x,float y,float width,
                                    SEL_MenuHandler fn,bool primary=true){
        auto face=ButtonSprite::create(title,int(width/.76f)-15,0,.60f,true,"bigFont.fnt",
            primary?"GJ_button_01.png":"GJ_button_02.png",35.f);
        face->setScale(.76f);
        auto item=CCMenuItemSpriteExtra::create(face,this,fn);
        item->setPosition({x,y});item->setID(std::move(id));m_buttonMenu->addChild(item);
        return item;
    }
};
void pickMacro(Session* s);
} // namespace tf
