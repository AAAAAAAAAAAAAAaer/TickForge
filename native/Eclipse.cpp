#include "Session.hpp"

namespace tf {

bool Session::strictDamage()const {
    return !usingEclipse || !eclipse::config::getInternal<bool>("player.noclip",false);
}

bool Session::enableDamage() {
    if(!usingEclipse && Loader::get()->isModLoaded("eclipse.eclipse-menu")){
        auto& api=eclipse::__internal__::getVTable();
        if(!api.Config_getBoolInternal || !api.Config_setBoolInternal)return false;
        usingEclipse=true;
        savedNoclip=eclipse::config::getInternal<bool>("player.noclip",false);
        if(savedNoclip)eclipse::config::setInternal("player.noclip",false);
    }
    return strictDamage();
}

bool Session::matchPhysics() {
    if(!importRate || !Loader::get()->isModLoaded("eclipse.eclipse-menu"))return true;
    auto& api=eclipse::__internal__::getVTable();
    if(!api.Config_getDoubleInternal || !api.Config_setDoubleInternal ||
       !api.Config_getBoolInternal || !api.Config_setBoolInternal)return false;
    // Never silently reuse a bypass that was edited during a multi-trial run.
    if(changingRate)return eclipse::config::getInternal<double>("global.tpsbypass",0.)==importRate &&
        eclipse::config::getInternal<bool>("global.tpsbypass.toggle",false);
    previousRate=eclipse::config::getInternal<double>("global.tpsbypass",240.);
    previousBypass=eclipse::config::getInternal<bool>("global.tpsbypass.toggle",false);
    // A redundant 240 TPS bypass starts a second frame accumulator.
    // GD already supplies this rate when the bypass is off.
    if(!previousBypass && importRate==240)return true;
    if(previousBypass && previousRate==importRate)return true;
    changingRate=true;
    eclipse::config::setInternal("global.tpsbypass",importRate);
    eclipse::config::setInternal("global.tpsbypass.toggle",true);
    log::info("Temporary Eclipse physics {} TPS (was {}, enabled {})",importRate,previousRate,previousBypass);
    return eclipse::config::getInternal<double>("global.tpsbypass",0.)==importRate &&
           eclipse::config::getInternal<bool>("global.tpsbypass.toggle",false);
}

void Session::restoreDamage() {
    if(changingRate){
        changingRate=false;
        eclipse::config::setInternal("global.tpsbypass",previousRate);
        eclipse::config::setInternal("global.tpsbypass.toggle",previousBypass);
    }
    if(usingEclipse && savedNoclip)eclipse::config::setInternal("player.noclip",true);
    usingEclipse=savedNoclip=false;
}

} // namespace tf
