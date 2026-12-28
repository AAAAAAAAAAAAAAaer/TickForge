#include "Session.hpp"
namespace tf {
void panel(Session*){}
void Session::drawIncidents(){}
Physics physics(PlayerObject* p,LevelEditorLayer*){return {p->pos.x,p->pos.y};}
void Session::setHUD(std::string msg,ccColor3B){hud->text=std::move(msg);}
void Session::makePreview(){}
void Session::preview(){}
Session::~Session(){restoreDamage();if(current==this)current=nullptr;}
void Session::onEnter(){current=this;}
void Session::onExit(){restoreDamage();if(current==this)current=nullptr;}
}
