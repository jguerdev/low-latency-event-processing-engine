#ifndef SHOTCALLERCPP_PARSER_H
#define SHOTCALLERCPP_PARSER_H

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

using TimePoint = std::chrono::system_clock::time_point;

enum class EventType : std::uint8_t {
    Other,
    ChallengeModeEnd,
    ChallengeModeStart,
    CombatantInfo,
    CombatLogVersion,
    EncounterEnd,
    EncounterStart,
    RangeDamage,
    RangeMissed,
    SpellCastStart,
    SpellCastSuccess,
    SpellDamage,
    SpellInterrupt,
    SpellMissed,
    SpellPeriodicDamage,
    SwingDamage,
    SwingMissed,
    UnitDestroyed,
    UnitDied,
    ZoneChange,
};

// One parsed log line. Fields the event type doesn't carry keep their defaults.
struct CombatEvent {
    TimePoint timestamp;
    EventType type = EventType::Other;
    std::string source_name;
    std::string target_name;
    std::string source_guid;
    std::string target_guid;
    std::string npc_id;
    std::uint32_t source_flags = 0;
    int spell_id               = 0;
    int interrupted_spell_id   = 0;
    int spec_id                = 0;
    int encounter_id           = 0;
    int group_size             = 0;
    int instance_id            = 0;
    int keystone_level         = 0;
    bool advanced_logging      = false;
};

// Parses "M/D/YYYY H:MM:SS.mmm±H[.5]" as a UTC system_clock time point.
// Returns nullopt when it is malformed or outside 1970-2261, the years a nanosecond
// time point can hold.
std::optional<TimePoint> parse_timestamp(std::string_view timestamp);

// Parses one combat-log line. Returns nullopt for empty or malformed input.
std::optional<CombatEvent> parse_line(std::string_view line);

#endif
