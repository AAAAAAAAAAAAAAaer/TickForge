#pragma once

#include "Tape.hpp"
#include <filesystem>
#include <string_view>

namespace forge {
enum class Format { eclipse, echo, silicate };

struct RateChange {
    int frame;
    double rate;
    bool operator==(RateChange const&) const = default;
};

// Frame numbers are integers in the source clock. Never convert them to
// seconds and back, even for fractional rates and same-frame bursts.
struct SourceInfo {
    Format format=Format::eclipse;
    uint32_t containerVersion=0,version=0,build=0,flags=0,algorithm=0;
    uint64_t attempts=0;
    std::optional<uint64_t> seed;
    std::string author,description,level;
    int offset=0,levelId=0;
    std::array<int,4> startGroups{};
    unsigned startFlags=0;
    std::optional<std::array<float,4>> startPositions;
    float endX=0;
    double duration=0;
    unsigned physicsOptions=0,legacySteps=0;
    std::vector<RateChange> rates;
    std::vector<int> bugpoints;
    // Keep optional, application-specific metadata byte-for-byte.
    std::string extra;
    char const* name() const {
        switch(format){
            case Format::echo:return "Echo";
            case Format::silicate:return "Silicate";
            default:return "Eclipse";
        }
    }
};

struct Macro : SourceInfo {
    static constexpr size_t maxBytes=16*1024*1024;
    std::vector<Event> events;
    double rate=0;
    int presses=0;
    std::string error;
    bool read(std::filesystem::path const& file);
    bool parse(std::string_view bytes,std::string_view filename={});
    static bool validRate(double hz){return std::isfinite(hz) && hz>=1 && hz<=1000000;}
    bool fail(std::string why){
        *this={};error=std::move(why);return false;
    }
};
} // namespace forge
