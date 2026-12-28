#include "Widgets.hpp"
#include "Library.hpp"
#include <Geode/loader/Dirs.hpp>

namespace tf {
struct MacroPicker final : Window {
    Session* session=nullptr;
    Library library;
    std::array<Choice,5> rows{};
    Choice previous,next;
    CCLabelBMFont* msg=nullptr;
    TextInput* search=nullptr;
    int page=0;
    void message(std::string const& m,ccColor3B color=coral){
        fit(msg,m,.59f,287,color);
    }
    void refresh(){
        int n=int(library.matches.size());
        int last=std::max(0,(n-1)/5);
        page=std::clamp(page,0,last);
        previous.enable(page>0);next.enable(page<last);
        for(int j=0;j<5;++j){
            int at=page*5+j;
            auto const& row=rows[j];
            row.item->setVisible(at<n);
            if(at<n){
                auto const& file=library.files[library.matches[at]];
                auto title=fmt::format("{}.   {}",at+1,file.name);
                fit(row.title,title,.66f,352,pale);
            }
        }
        if(!library.error.empty())message(library.error);
        else if(library.files.empty())message("Save a GDR2 in the Eclipse replays folder first.",gold);
        else if(!n)message("No matches. Try a shorter name.",gold);
        else message(fmt::format("{} files     /     Page {} of {}",n,page+1,last+1),muted);
    }
    void turn(CCObject* sender){
        page+=sender==next.item?1:-1;
        refresh();
    }
    void onClose(CCObject* sender)override{
        auto owner=session;
        Popup::onClose(sender);
        if(current==owner && owner && owner->mode==Mode::idle)owner->openDelay=1;
    }
    void loadMacro(CCObject* sender){
        if(!session || current!=session || session->mode!=Mode::idle ||
            session->level->m_playbackMode!=PlaybackMode::Not || session->ui->m_isPaused)return;
        int i=page*5+static_cast<CCNode*>(sender)->getTag();
        if(i<0 || i>=int(library.matches.size()))return;
        Macro input;
        if(!input.read(library.files[library.matches[i]].path)){message(input.error);return;}
        auto owner=session;
        if(owner->hasEdits())owner->group=owner->freeID();
        Popup::onClose(nullptr);
        owner->launchMacro(std::move(input));
    }
    bool setup(Session* s){
        if(!initWindow(418,278))return false;
        session=s;setID("picker"_spr);
        label(m_mainLayer,"Eclipse replays",24,254,.62f,gold,204,"bigFont.fnt",0);
        label(m_mainLayer,"GDR2   /   newest first",395,254,.56f,muted,154,"chatFont.fnt",1);
        auto dir=std::filesystem::path(geode::dirs::getModsSaveDir().string())/"eclipse.eclipse-menu"/"replays";
        library.scan(dir);
        search=TextInput::create(455.f,"Search by filename","chatFont.fnt");
        search->setFontScale(.85f);search->setPlaceholderScale(.76f);search->setScale(.84f);search->setMaxCharCount(72);
        search->setID("search"_spr);search->setPosition({209,222});m_mainLayer->addChild(search,5);
        search->setCallback([this](std::string const& value){
            library.filter(value);page=0;refresh();
        });
        for(int i=0;i<5;++i){
            rows[i]=choice("tickforge.tickforge/file-"+std::to_string(i),"",209,187-i*32.f,382,28,
                menu_selector(MacroPicker::loadMacro),i%2?slate:ink);
            rows[i].item->setTag(i);
            rows[i].title->setAnchorPoint({0,.5f});rows[i].title->setPositionX(13);
        }
        previous=choice("previous"_spr,"<",36,25,38,23,menu_selector(MacroPicker::turn),slate,aqua,.76f);
        next=choice("next"_spr,">",382,25,38,23,menu_selector(MacroPicker::turn),slate,aqua,.76f);
        msg=label(m_mainLayer,"",209,25,.6f,muted,298);
        msg->setID("picker-status"_spr);
        refresh();return true;
    }
};
void pickMacro(Session* s){
    auto a=new MacroPicker;
    if(!a->setup(s)){
        delete a;s->status="Could not open the replay list.";s->openDelay=1;return;
    }
    a->autorelease();a->show();
}
}
