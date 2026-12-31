#include "parser.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <system_error>
#include <utility>

namespace ch = std::chrono;

namespace {

constexpr auto event_types = std::to_array<std::pair<std::string_view, EventType>>({
    { "CHALLENGE_MODE_END", EventType::ChallengeModeEnd },
    { "CHALLENGE_MODE_START", EventType::ChallengeModeStart },
    { "COMBATANT_INFO", EventType::CombatantInfo },
    { "COMBAT_LOG_VERSION", EventType::CombatLogVersion },
    { "ENCOUNTER_END", EventType::EncounterEnd },
    { "ENCOUNTER_START", EventType::EncounterStart },
    { "RANGE_DAMAGE", EventType::RangeDamage },
    { "RANGE_MISSED", EventType::RangeMissed },
    { "SPELL_CAST_START", EventType::SpellCastStart },
    { "SPELL_CAST_SUCCESS", EventType::SpellCastSuccess },
    { "SPELL_DAMAGE", EventType::SpellDamage },
    { "SPELL_INTERRUPT", EventType::SpellInterrupt },
    { "SPELL_MISSED", EventType::SpellMissed },
    { "SPELL_PERIODIC_DAMAGE", EventType::SpellPeriodicDamage },
    { "SWING_DAMAGE", EventType::SwingDamage },
    { "SWING_MISSED", EventType::SwingMissed },
    { "UNIT_DESTROYED", EventType::UnitDestroyed },
    { "UNIT_DIED", EventType::UnitDied },
    { "ZONE_CHANGE", EventType::ZoneChange },
});

// Returns the type for an event name, or Other for events the engine doesn't tell apart.
EventType parse_event_type(std::string_view name)
{
    const auto* const entry
        = std::ranges::find(event_types, name, &std::pair<std::string_view, EventType>::first);
    return entry == event_types.end() ? EventType::Other : entry->second;
}

// Parses a hexadecimal field such as "0x511", or returns 0 when it is malformed.
std::uint32_t parse_hex(std::string_view text)
{
    constexpr std::string_view prefix = "0x";

    std::uint32_t value = 0;
    if (text.starts_with(prefix)) {
        std::from_chars(text.data() + prefix.size(), text.data() + text.size(), value, 16);
    }
    return value;
}

// Parses a non-negative decimal integer, rejecting signs, trailing characters,
// and overflow.
std::optional<int> parse_non_negative_int(std::string_view text)
{
    if (text.starts_with('-')) {
        return std::nullopt;
    }

    int value               = 0;
    const char* first       = text.data();
    const char* last        = text.data() + text.size();
    const auto [ptr, error] = std::from_chars(first, last, value);
    if (error != std::errc { } || ptr != last) {
        return std::nullopt;
    }
    return value;
}

namespace field_index {
    constexpr std::size_t source_guid          = 1;
    constexpr std::size_t source_name          = 2;
    constexpr std::size_t source_flags         = 3;
    constexpr std::size_t target_guid          = 5;
    constexpr std::size_t target_name          = 6;
    constexpr std::size_t spell_id             = 9;
    constexpr std::size_t interrupted_spell_id = 12;

    constexpr std::size_t encounter_id             = 1;
    constexpr std::size_t encounter_group_size     = 4;
    constexpr std::size_t encounter_instance_id    = 5;
    constexpr std::size_t challenge_instance_id    = 2;
    constexpr std::size_t challenge_keystone_level = 4;
    constexpr std::size_t zone_instance_id         = 1;
    constexpr std::size_t advanced_logging         = 3;
    constexpr std::size_t combatant_spec_id        = 24;
}

using Fields = std::array<std::string_view, field_index::combatant_spec_id + 1>;

// Removes the next comma-separated field from the line and returns it without
// its surrounding quotes. Doubled quotes inside a quoted field are kept.
std::string_view take_field(std::string_view& line)
{
    std::size_t begin = 0;
    std::size_t end   = 0;
    if (line.starts_with('"')) {
        begin = 1;
        end   = line.find('"', begin);
        while (end != std::string_view::npos && line.substr(end + 1).starts_with('"')) {
            end = line.find('"', end + 2);
        }
    } else {
        end = line.find(',');
    }

    const std::string_view field = line.substr(begin, end - begin);
    const std::size_t comma      = line.find(',', end);
    line                         = comma == std::string_view::npos ? std::string_view { } : line.substr(comma + 1);
    return field;
}

// Splits off the leading fields the parser uses; missing ones are empty.
Fields split_fields(std::string_view line)
{
    Fields fields;
    for (auto& field : fields) {
        field = take_field(line);
    }
    return fields;
}

// Returns the NPC ID from a GUID such as "Creature-0-4218-2661-9671-210269-0000CDF1A1",
// or an empty string when it isn't a creature.
std::string extract_npc_id(std::string_view guid)
{
    if (!guid.starts_with("Creature")) {
        return { };
    }

    constexpr int dashes_before_npc_id = 5;

    std::size_t pos = 0;
    for (int dash = 0; dash < dashes_before_npc_id; ++dash) {
        pos = guid.find('-', pos);
        if (pos == std::string_view::npos) {
            return { };
        }
        ++pos;
    }

    const std::size_t end = guid.find('-', pos);
    if (end == std::string_view::npos) {
        return { };
    }

    return std::string { guid.substr(pos, end - pos) };
}

// Returns the character name without its "-Realm" suffix or doubled quotes.
std::string clean_name(std::string_view field)
{
    std::string name { field.substr(0, field.find('-')) };
    for (std::size_t pos = 0; (pos = name.find("\"\"", pos)) != std::string::npos; ++pos) {
        name.erase(pos, 1);
    }
    return name;
}

// Removes a leading number and the delimiter after it from the text. Returns nullopt
// and leaves the text unchanged when either is missing.
std::optional<unsigned> take_number(std::string_view& text, char delimiter)
{
    unsigned value          = 0;
    const char* first       = text.data();
    const char* last        = text.data() + text.size();
    const auto [ptr, error] = std::from_chars(first, last, value);
    if (error != std::errc { } || ptr == last || *ptr != delimiter) {
        return std::nullopt;
    }
    text = { ptr + 1, last };
    return value;
}

// Returns the signed offset in minutes for text that starts with a sign, supporting
// integer and half-hour forms such as "+2", "-5", and "+5.5".
std::optional<int> parse_timezone_offset(std::string_view text)
{
    constexpr int max_offset_hours   = 14;
    constexpr int min_offset_minutes = -12 * 60;
    constexpr int max_offset_minutes = max_offset_hours * 60;

    const int sign = text.front() == '-' ? -1 : 1;
    text.remove_prefix(1);
    const bool has_half_hour = text.ends_with(".5");
    if (has_half_hour) {
        text.remove_suffix(2);
    }

    const auto hours = parse_non_negative_int(text);
    if (!hours || *hours > max_offset_hours) {
        return std::nullopt;
    }
    const int offset_minutes = sign * (*hours * 60 + (has_half_hour ? 30 : 0));
    if (offset_minutes < min_offset_minutes || offset_minutes > max_offset_minutes) {
        return std::nullopt;
    }
    return offset_minutes;
}

// Returns the spec ID, or 0 when it is missing. It is the number before the talent
// array "[(...", because patch 12.0 adds a field that shifts its fixed position.
int parse_spec_id(std::string_view line, const Fields& fields)
{
    const std::size_t talents_pos = line.find("[(");
    if (talents_pos != std::string_view::npos) {
        std::string_view before = line.substr(0, talents_pos);
        if (before.ends_with(',')) {
            before.remove_suffix(1);
        }
        before.remove_prefix(before.find_last_not_of("0123456789") + 1);
        if (const auto spec = parse_non_negative_int(before)) {
            return *spec;
        }
    }

    return parse_non_negative_int(fields[field_index::combatant_spec_id]).value_or(0);
}

}

// Rejects out-of-range values before building the date, because the chrono calendar
// types store only the low bits of a larger number.
std::optional<TimePoint> parse_timestamp(std::string_view timestamp)
{
    const std::size_t offset_pos = timestamp.find_last_of("+-");
    if (offset_pos == std::string_view::npos) {
        return std::nullopt;
    }

    std::string_view remaining = timestamp.substr(0, offset_pos);
    const auto offset_minutes  = parse_timezone_offset(timestamp.substr(offset_pos));
    const auto month           = take_number(remaining, '/');
    const auto day             = take_number(remaining, '/');
    const auto year            = take_number(remaining, ' ');
    const auto hour            = take_number(remaining, ':');
    const auto minute          = take_number(remaining, ':');
    const auto second          = take_number(remaining, '.');
    const auto milliseconds    = parse_non_negative_int(remaining);
    if (!offset_minutes || !month || !day || !year || !hour || !minute || !second || !milliseconds) {
        return std::nullopt;
    }

    constexpr unsigned first_supported_year = 1970;
    constexpr unsigned last_supported_year  = 2261;
    if (*year < first_supported_year || *year > last_supported_year || *month > 12 || *day > 31 || *hour > 23
        || *minute > 59 || *second > 59 || *milliseconds > 999) {
        return std::nullopt;
    }

    const ch::year_month_day date
        = ch::year { static_cast<int>(*year) } / ch::month { *month } / ch::day { *day };
    if (!date.ok()) {
        return std::nullopt;
    }

    const auto local_time = ch::system_clock::time_point { ch::sys_days { date } }
        + ch::hours { *hour } + ch::minutes { *minute } + ch::seconds { *second }
        + ch::milliseconds { *milliseconds };
    return local_time - ch::minutes { *offset_minutes };
}

std::optional<CombatEvent> parse_line(std::string_view line)
{
    constexpr std::string_view timestamp_separator = "  ";

    const Fields fields         = split_fields(line);
    const std::string_view head = fields[0];
    const std::size_t separator = head.find(timestamp_separator);
    if (separator == std::string_view::npos) {
        return std::nullopt;
    }

    const auto timestamp = parse_timestamp(head.substr(0, separator));
    if (!timestamp) {
        return std::nullopt;
    }

    const std::string_view event_name = head.substr(separator + timestamp_separator.size());
    if (event_name.empty()) {
        return std::nullopt;
    }

    CombatEvent event;
    event.timestamp    = *timestamp;
    event.type         = parse_event_type(event_name);
    event.source_guid  = fields[field_index::source_guid];
    event.source_name  = clean_name(fields[field_index::source_name]);
    event.target_name  = clean_name(fields[field_index::target_name]);
    event.source_flags = parse_hex(fields[field_index::source_flags]);
    event.target_guid  = fields[field_index::target_guid];
    event.npc_id       = extract_npc_id(fields[field_index::source_guid]);

    const auto number_at = [&fields](std::size_t index) {
        return parse_non_negative_int(fields[index]).value_or(0);
    };
    event.spell_id = number_at(field_index::spell_id);

    switch (event.type) {
    case EventType::SpellInterrupt:
        event.interrupted_spell_id = number_at(field_index::interrupted_spell_id);
        break;
    case EventType::EncounterStart:
        event.encounter_id = number_at(field_index::encounter_id);
        event.group_size   = number_at(field_index::encounter_group_size);
        event.instance_id  = number_at(field_index::encounter_instance_id);
        break;
    case EventType::EncounterEnd:
        event.encounter_id = number_at(field_index::encounter_id);
        event.group_size   = number_at(field_index::encounter_group_size);
        break;
    case EventType::ChallengeModeStart:
        event.instance_id    = number_at(field_index::challenge_instance_id);
        event.keystone_level = number_at(field_index::challenge_keystone_level);
        break;
    case EventType::ChallengeModeEnd:
    case EventType::ZoneChange:
        event.instance_id = number_at(field_index::zone_instance_id);
        break;
    case EventType::CombatLogVersion:
        event.advanced_logging = fields[field_index::advanced_logging] == "1";
        break;
    case EventType::CombatantInfo:
        event.spec_id = parse_spec_id(line, fields);
        event.source_name.clear();
        break;
    default:
        break;
    }

    return event;
}
