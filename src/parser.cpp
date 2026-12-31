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
    std::uint32_t value = 0;
    if (text.starts_with("0x")) {
        std::from_chars(text.data() + 2, text.data() + text.size(), value, 16);
    }
    return value;
}

// Parses a non-negative decimal integer, rejecting signs, trailing characters,
// and overflow.
std::optional<int> parse_uint(std::string_view text)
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

constexpr std::size_t spec_id_field = 24;
using Fields                        = std::array<std::string_view, spec_id_field + 1>;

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

// Extracts the NPC ID from a Creature GUID (fifth dash-delimited segment).
// Returns an empty string for non-Creature GUIDs.
std::string extract_npc_id(std::string_view guid)
{
    if (!guid.starts_with("Creature")) {
        return { };
    }

    std::size_t pos = 0;
    for (int i = 0; i < 5; ++i) {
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
    const int sign = text.front() == '-' ? -1 : 1;
    text.remove_prefix(1);
    const bool has_half_hour = text.ends_with(".5");
    if (has_half_hour) {
        text.remove_suffix(2);
    }

    const auto hours = parse_uint(text);
    if (!hours || *hours > 14) {
        return std::nullopt;
    }
    const int offset_minutes = sign * (*hours * 60 + (has_half_hour ? 30 : 0));
    if (offset_minutes < -12 * 60 || offset_minutes > 14 * 60) {
        return std::nullopt;
    }
    return offset_minutes;
}

// The spec ID is the numeric token before the talent-tree array; the anchor
// survives the field inserted in 12.0+, where fields[24] would shift.
int parse_spec_id(std::string_view line, const Fields& fields)
{
    const std::size_t anchor = line.find("[(");
    if (anchor != std::string_view::npos) {
        std::string_view before = line.substr(0, anchor);
        if (before.ends_with(',')) {
            before.remove_suffix(1);
        }
        before.remove_prefix(before.find_last_not_of("0123456789") + 1);
        if (const auto spec = parse_uint(before)) {
            return *spec;
        }
    }

    return parse_uint(fields[spec_id_field]).value_or(0);
}

} // namespace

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
    const auto milliseconds    = parse_uint(remaining);
    if (!offset_minutes || !month || !day || !year || !hour || !minute || !second || !milliseconds) {
        return std::nullopt;
    }

    constexpr unsigned last_year_in_nanoseconds = 2261;
    if (*year < 1970 || *year > last_year_in_nanoseconds || *month > 12 || *day > 31 || *hour > 23
        || *minute > 59 || *second > 59 || *milliseconds > 999) {
        return std::nullopt;
    }

    const ch::year_month_day date_parts { ch::year { static_cast<int>(*year) },
        ch::month { *month }, ch::day { *day } };
    if (!date_parts.ok()) {
        return std::nullopt;
    }

    const auto local_time = ch::system_clock::time_point { ch::sys_days { date_parts } }
        + ch::hours { *hour } + ch::minutes { *minute } + ch::seconds { *second }
        + ch::milliseconds { *milliseconds };
    return local_time - ch::minutes { *offset_minutes };
}

std::optional<CombatEvent> parse_line(std::string_view line)
{
    const Fields fields         = split_fields(line);
    const std::string_view head = fields[0];
    const std::size_t separator = head.find("  ");
    if (separator == std::string_view::npos) {
        return std::nullopt;
    }

    const auto timestamp = parse_timestamp(head.substr(0, separator));
    if (!timestamp) {
        return std::nullopt;
    }

    const std::string_view event_name = head.substr(separator + 2);
    if (event_name.empty()) {
        return std::nullopt;
    }

    CombatEvent event;
    event.time_stamp   = *timestamp;
    event.type         = parse_event_type(event_name);
    event.source_id    = fields[1];
    event.name         = clean_name(fields[2]);
    event.target_name  = clean_name(fields[6]);
    event.source_flags = parse_hex(fields[3]);
    event.target_id    = fields[5];
    event.npc_id       = extract_npc_id(fields[1]);

    const auto number_at = [&fields](std::size_t index) {
        return parse_uint(fields[index]).value_or(0);
    };
    event.spell_id = number_at(9);

    switch (event.type) {
    case EventType::SpellInterrupt:
        event.interrupted_spell_id = number_at(12);
        break;
    case EventType::EncounterStart:
        event.encounter_id = number_at(1);
        event.group_size   = number_at(4);
        event.instance_id  = number_at(5);
        break;
    case EventType::EncounterEnd:
        event.encounter_id = number_at(1);
        event.group_size   = number_at(4);
        break;
    case EventType::ChallengeModeStart:
        event.instance_id    = number_at(2);
        event.keystone_level = number_at(4);
        break;
    case EventType::ChallengeModeEnd:
    case EventType::ZoneChange:
        event.instance_id = number_at(1);
        break;
    case EventType::CombatLogVersion:
        event.advanced_logging = fields[3] == "1";
        break;
    case EventType::CombatantInfo:
        event.spec_id = parse_spec_id(line, fields);
        event.name.clear();
        break;
    default:
        break;
    }

    return event;
}
