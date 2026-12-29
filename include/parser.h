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

struct CombatEvent {
    TimePoint time_stamp;
    EventType type = EventType::Other;
    std::string name;
    std::string target_name;
    std::string source_id;
    std::string target_id;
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
// Returns nullopt when the timestamp or its offset is malformed.
std::optional<TimePoint> parse_timestamp(std::string_view timestamp);

// Parses one combat-log line. Returns nullopt for empty or malformed input.
std::optional<CombatEvent> parse_line(std::string_view line);

#endif // SHOTCALLERCPP_PARSER_H
