#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace forge {
inline constexpr int defaultMargin = 13; // thousandths of one editor unit
inline constexpr int maxMargin = 30000;
inline constexpr int defaultSpacing = 89; // percentage of local player size
inline constexpr int minSpacing = 10, maxSpacing = 300; // over 95 the player can fit through
inline constexpr float fineGap = .00003f;

// Use fixed-point in the UI so a saved value round-trips without depending on
// locale or availability of floating-point from_chars on mobile.
inline std::optional<int> parseMargin(std::string_view text) {
    int whole=0, frac=0, place=100;
    bool point=false, any=false;
    for(char c:text){
        if(c=='.' && !point){point=true;continue;}
        if(c<'0' || c>'9')return {};
        any=true;
        if(!point){
            whole=whole*10+(c-'0');
            if(whole>maxMargin/1000)return {};
        }else{
            if(!place)return {};
            frac+=(c-'0')*place;
            place/=10;
        }
    }
    int n=whole*1000+frac;
    if(!any || n>maxMargin)return {};
    return n;
}

inline int marginFromSetting(double value) {
    return value>=0 && value<=maxMargin/1000. ? int(std::lround(value*1000.)) : defaultMargin;
}
inline float marginDistance(int thousandths) {
    return std::max(fineGap,float(std::clamp(thousandths,0,maxMargin))/1000.f);
}
}
