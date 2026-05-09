#pragma once

#include <cstdint>
#include <string>

namespace sim {

constexpr uint32_t kProtocolMagic   = 0x53494D31u; // 'SIM1'
constexpr uint32_t kProtocolVersion = 1u;

#pragma pack(push, 1)
struct AircraftState {
    uint32_t magic    = kProtocolMagic;
    uint32_t version  = kProtocolVersion;
    uint64_t sequence = 0;
    double   time     = 0.0;   // seconds since sim start
    double   x        = 0.0;   // meters east
    double   y        = 0.0;   // meters north
    double   altitude = 0.0;   // meters MSL
    double   speed    = 0.0;   // meters/second
    double   heading  = 0.0;   // radians, 0 = +x (east), CCW positive
};
#pragma pack(pop)

static_assert(sizeof(AircraftState) == 4 + 4 + 8 + 6 * 8,
              "AircraftState wire size mismatch (expected 64 bytes, packed)");

struct Threat {
    std::string name;
    double x             = 0.0;
    double y             = 0.0;
    double detect_radius = 0.0; // meters
    double lock_radius   = 0.0; // meters
};

enum class ThreatStatus {
    SAFE,
    DETECTED,
    THREATENED
};

inline const char* threatStatusToString(ThreatStatus s) {
    switch (s) {
        case ThreatStatus::SAFE:       return "SAFE";
        case ThreatStatus::DETECTED:   return "DETECTED";
        case ThreatStatus::THREATENED: return "THREATENED";
    }
    return "UNKNOWN";
}

} // namespace sim