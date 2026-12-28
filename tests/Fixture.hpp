#pragma once
#include "Session.hpp"
namespace sim {
using namespace tf;
struct Session final : tf::Session {
    Editor ed;
    CCMenu buttons;
    CCLabelBMFont label;
    Session(){
        level=ui=&ed;
        tool=&buttons;hud=&label;
        tps=6000;group=901;guarded=false;
        current=this;
    }
};
}
