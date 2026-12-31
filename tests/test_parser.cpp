#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <string_view>

#include "parser.h"

namespace ch = std::chrono;
using namespace std::chrono_literals;

namespace {

constexpr const char* COMBAT_LOG_VERSION_LINE
    = R"(6/14/2025 18:01:13.780-4  COMBAT_LOG_VERSION,22,ADVANCED_LOG_ENABLED,1,BUILD_VERSION,11.1.5,PROJECT_ID,1)";
constexpr const char* ZONE_CHANGE_LINE
    = R"(6/14/2025 18:01:13.780-4  ZONE_CHANGE,2661,"Cinderbrew Meadery",23)";
constexpr const char* CHALLENGE_MODE_START_LINE
    = R"(6/14/2025 18:03:13.665-4  CHALLENGE_MODE_START,"Cinderbrew Meadery",2661,506,13,[9,10,147])";
constexpr const char* COMBATANT_INFO_LINE
    = R"(6/14/2025 18:03:13.666-4  COMBATANT_INFO,Player-3676-0CD71E8D,0,18349,6177,527978,103877,0,0,0,17455,17455,17455,250,0,19997,19997,19997,3163,6188,2821,2821,2821,131649,65,[(81496,102465,1)])";
constexpr const char* SWING_MISSED_LINE
    = R"(6/14/2025 18:03:29.156-4  SWING_MISSED,Creature-0-4218-2661-9671-210269-0000CDF1A1,"Hired Muscle",0xa48,0x80,Player-1427-0E1E8D11,"Orçaos-Ragnaros-US",0x512,0x20,PARRY,nil)";
constexpr const char* SPELL_CAST_START_LINE
    = R"(6/14/2025 18:03:36.479-4  SPELL_CAST_START,Creature-0-4218-2661-9671-210269-0000CDF1A1,"Hired Muscle",0x10a48,0x80,0000000000000000,nil,0x80000000,0x80000000,463218,"Volatile Keg",0x4)";
constexpr const char* SPELL_CAST_SUCCESS_LINE
    = R"(6/14/2025 18:03:38.470-4  SPELL_CAST_SUCCESS,Creature-0-4218-2661-9671-210269-0000CDF1A1,"Hired Muscle",0x10a48,0x80,0000000000000000,nil,0x80000000,0x80000000,463218,"Volatile Keg",0x4,Creature-0-4218-2661-9671-210269-0000CDF1A1,0000000000000000,164906335,208271916,0,0,42857,0,0,0,1,0,0,0,2622.50,-4897.19,2335,2.5457,81)";
constexpr const char* CREATURE_DEATH_LINE
    = R"(6/14/2025 18:03:38.808-4  UNIT_DIED,0000000000000000,nil,0x80000000,0x80000000,Creature-0-4218-2661-9671-217126-0001CDF1A1,"Over-Indulged Patron",0xa28,0x0,0)";
constexpr const char* SPELL_INTERRUPT_LINE
    = R"(6/14/2025 18:04:18.671-4  SPELL_INTERRUPT,Player-11-0E99A7E4,"Lilrawb-Tichondrius-US",0x512,0x0,Creature-0-4218-2661-9671-218671-00024DF1A1,"Venture Co. Pyromaniac",0x30a48,0x2,57994,"Wind Shear",0x8,437721,"Boiling Flames",4)";
constexpr const char* ENCOUNTER_START_LINE
    = R"(6/14/2025 18:05:58.129-4  ENCOUNTER_START,2900,"Brewmaster Aldryr",8,5,2661)";
constexpr const char* ENCOUNTER_END_LINE
    = R"(6/14/2025 18:09:13.594-4  ENCOUNTER_END,2900,"Brewmaster Aldryr",8,5,1,195486)";
constexpr const char* PLAYER_DEATH_LINE
    = R"(6/14/2025 18:23:23.553-4  UNIT_DIED,0000000000000000,nil,0x80000000,0x80000000,Player-11-0E99A7E4,"Lilrawb-Tichondrius-US",0x512,0x0,0)";

// The fields of a synthetic cast line, for cases that captured lines don't cover.
struct CastLine {
    std::string event_name  = "SPELL_CAST_SUCCESS";
    std::string source_guid = "Player-1-ABC";
    std::string source_name = "Healbot";
    std::string target_guid = "Creature-0-0-0-0-216293-0";
    std::string spell_id    = "6673";
};

std::string make_line(const CastLine& line)
{
    return "1/15/2025 20:30:45.123+2  " + line.event_name + "," + line.source_guid + ",\""
        + line.source_name + "\",0x511,0x0," + line.target_guid + ",\"Target\",0x0,0x0,"
        + line.spell_id + ",\"Spell\"";
}

// Parses a line that must be valid; a malformed one throws, which fails the test.
CombatEvent parse_valid(std::string_view line)
{
    return parse_line(line).value();
}

}

TEST(Parser, StandardSpellCastSuccess)
{
    const CombatEvent event = parse_valid(make_line({ }));
    EXPECT_EQ(event.type, EventType::SpellCastSuccess);
    EXPECT_EQ(event.source_name, "Healbot");
    EXPECT_EQ(event.source_guid, "Player-1-ABC");
    EXPECT_EQ(event.target_guid, "Creature-0-0-0-0-216293-0");
    EXPECT_EQ(event.source_flags, 0x511U);
    EXPECT_EQ(event.spell_id, 6673);
}

TEST(Parser, CreatureSourceGUID_ExtractsNpcId)
{
    const std::string line = make_line({ .source_guid = "Creature-0-0-0-0-216293-0" });
    EXPECT_EQ(parse_valid(line).npc_id, "216293");
}

TEST(Parser, PlayerSourceGUID_NpcIdEmpty)
{
    EXPECT_EQ(parse_valid(make_line({ .source_guid = "Player-1-ABC" })).npc_id, "");
}

TEST(Parser, NameWithRealm_StripsRealm)
{
    const std::string line = make_line({ .source_name = "Healbot-Proudmoore" });
    EXPECT_EQ(parse_valid(line).source_name, "Healbot");
}

TEST(Parser, NameWithoutRealm)
{
    EXPECT_EQ(parse_valid(make_line({ .source_name = "Soloname" })).source_name, "Soloname");
}

TEST(Parser, QuotedCommaInName_KeepsLaterFieldsAligned)
{
    const CombatEvent event = parse_valid(make_line(
        { .source_name = "Smith, Agent", .target_guid = "Player-1-DEF", .spell_id = "12345" }));
    EXPECT_EQ(event.source_name, "Smith, Agent");
    EXPECT_EQ(event.source_flags, 0x511U);
    EXPECT_EQ(event.target_guid, "Player-1-DEF");
    EXPECT_EQ(event.spell_id, 12345);
}

TEST(Parser, DoubledQuoteInName_IsUnescaped)
{
    const std::string line = make_line({ .source_name = R"(Bob ""The"" Builder)" });
    EXPECT_EQ(parse_valid(line).source_name, R"(Bob "The" Builder)");
}

TEST(Parser, EmptyLine_ReturnsNullopt)
{
    EXPECT_FALSE(parse_line("").has_value());
}

TEST(Parser, TooFewFields_ReturnsNullopt)
{
    EXPECT_FALSE(parse_line("a,b,c,d,e").has_value());
}

TEST(Parser, NonNumericSpellId_DefaultsToZero)
{
    EXPECT_EQ(parse_valid(make_line({ .spell_id = "notanumber" })).spell_id, 0);
}

TEST(Parser, UnitDiedCreatureRecord_HasTenFields)
{
    const CombatEvent event = parse_valid(CREATURE_DEATH_LINE);
    EXPECT_EQ(event.type, EventType::UnitDied);
    EXPECT_EQ(event.target_guid, "Creature-0-4218-2661-9671-217126-0001CDF1A1");
    EXPECT_EQ(event.spell_id, 0);
}

TEST(Parser, UnitDiedPlayerRecord_HasTenFields)
{
    const CombatEvent event = parse_valid(PLAYER_DEATH_LINE);
    EXPECT_EQ(event.type, EventType::UnitDied);
    EXPECT_EQ(event.target_guid, "Player-11-0E99A7E4");
    EXPECT_EQ(event.target_name, "Lilrawb");
}

TEST(Parser, SpellCastStart_463218)
{
    const CombatEvent event = parse_valid(SPELL_CAST_START_LINE);
    EXPECT_EQ(event.type, EventType::SpellCastStart);
    EXPECT_EQ(event.source_name, "Hired Muscle");
    EXPECT_EQ(event.npc_id, "210269");
    EXPECT_EQ(event.spell_id, 463218);
}

TEST(Parser, SpellCastSuccess_463218)
{
    const CombatEvent event = parse_valid(SPELL_CAST_SUCCESS_LINE);
    EXPECT_EQ(event.type, EventType::SpellCastSuccess);
    EXPECT_EQ(event.spell_id, 463218);
}

TEST(Parser, SwingMissed_ParryYieldsZeroSpell)
{
    const CombatEvent event = parse_valid(SWING_MISSED_LINE);
    EXPECT_EQ(event.type, EventType::SwingMissed);
    EXPECT_EQ(event.npc_id, "210269");
    EXPECT_EQ(event.spell_id, 0);
}

TEST(Parser, SpellInterrupt_RecordsInterruptedSpell)
{
    const CombatEvent event = parse_valid(SPELL_INTERRUPT_LINE);
    EXPECT_EQ(event.type, EventType::SpellInterrupt);
    EXPECT_EQ(event.spell_id, 57994);
    EXPECT_EQ(event.interrupted_spell_id, 437721);
}

TEST(Parser, ChallengeModeStart_InstanceAndKeystone)
{
    const CombatEvent event = parse_valid(CHALLENGE_MODE_START_LINE);
    EXPECT_EQ(event.type, EventType::ChallengeModeStart);
    EXPECT_EQ(event.instance_id, 2661);
    EXPECT_EQ(event.keystone_level, 13);
}

TEST(Parser, EncounterStart_EncounterGroupAndInstance)
{
    const CombatEvent event = parse_valid(ENCOUNTER_START_LINE);
    EXPECT_EQ(event.type, EventType::EncounterStart);
    EXPECT_EQ(event.encounter_id, 2900);
    EXPECT_EQ(event.group_size, 5);
    EXPECT_EQ(event.instance_id, 2661);
}

TEST(Parser, EncounterEnd_EncounterAndGroup)
{
    const CombatEvent event = parse_valid(ENCOUNTER_END_LINE);
    EXPECT_EQ(event.type, EventType::EncounterEnd);
    EXPECT_EQ(event.encounter_id, 2900);
    EXPECT_EQ(event.group_size, 5);
}

TEST(Parser, ZoneChange_InstanceId)
{
    const CombatEvent event = parse_valid(ZONE_CHANGE_LINE);
    EXPECT_EQ(event.type, EventType::ZoneChange);
    EXPECT_EQ(event.instance_id, 2661);
}

TEST(Parser, CombatLogVersion_AdvancedLoggingEnabled)
{
    const CombatEvent event = parse_valid(COMBAT_LOG_VERSION_LINE);
    EXPECT_EQ(event.type, EventType::CombatLogVersion);
    EXPECT_TRUE(event.advanced_logging);
}

TEST(Parser, CombatantInfo_AnchorExtractsSpec)
{
    const CombatEvent event = parse_valid(COMBATANT_INFO_LINE);
    EXPECT_EQ(event.type, EventType::CombatantInfo);
    EXPECT_EQ(event.source_guid, "Player-3676-0CD71E8D");
    EXPECT_EQ(event.source_name, "");
    EXPECT_EQ(event.spec_id, 65);
}

TEST(Parser, CombatantInfo_ExtraFieldBeforeTalentArray)
{
    std::string line    = COMBATANT_INFO_LINE;
    const auto spec_pos = line.find(",65,[(");
    ASSERT_NE(spec_pos, std::string::npos);
    line.insert(spec_pos + 1, "999,");

    const CombatEvent event = parse_valid(line);
    EXPECT_EQ(event.spec_id, 65);
}

TEST(Parser, CombatantInfo_FallsBackToField24)
{
    std::string line                     = "1/15/2025 20:30:45.000+0  COMBATANT_INFO,Player-1-AAA";
    constexpr int first_field_after_guid = 2;
    constexpr int spec_id_field          = 24;
    for (int field = first_field_after_guid; field < spec_id_field; ++field) {
        line += ",0";
    }
    line += ",73";

    const CombatEvent event = parse_valid(line);
    EXPECT_EQ(event.spec_id, 73);
}

TEST(Parser, Timestamp_NegativeOffset)
{
    EXPECT_EQ(parse_timestamp("6/14/2025 18:03:38.808-4"),
        ch::sys_days { 2025y / ch::June / 14 } + 22h + 3min + 38s + 808ms);
}

TEST(Parser, Timestamp_PositiveOffset)
{
    EXPECT_EQ(parse_timestamp("1/15/2025 20:30:45.000+2"),
        ch::sys_days { 2025y / ch::January / 15 } + 18h + 30min + 45s);
}

TEST(Parser, Timestamp_NegativeFiveOffset)
{
    EXPECT_EQ(parse_timestamp("1/15/2025 20:30:45.000-5"),
        ch::sys_days { 2025y / ch::January / 16 } + 1h + 30min + 45s);
}

TEST(Parser, Timestamp_HalfHourOffset)
{
    EXPECT_EQ(parse_timestamp("6/14/2025 18:03:38.808+5.5"),
        ch::sys_days { 2025y / ch::June / 14 } + 12h + 33min + 38s + 808ms);
}

TEST(Parser, Timestamp_OffsetRangeBounds)
{
    EXPECT_EQ(parse_timestamp("6/14/2025 18:03:38.808-12"),
        ch::sys_days { 2025y / ch::June / 15 } + 6h + 3min + 38s + 808ms);
    EXPECT_EQ(parse_timestamp("6/14/2025 18:03:38.808+14"),
        ch::sys_days { 2025y / ch::June / 14 } + 4h + 3min + 38s + 808ms);

    EXPECT_FALSE(parse_timestamp("6/14/2025 18:03:38.808-13").has_value());
    EXPECT_FALSE(parse_timestamp("6/14/2025 18:03:38.808+15").has_value());
}

TEST(Parser, Timestamp_MalformedInput)
{
    EXPECT_FALSE(parse_timestamp("").has_value());
    EXPECT_FALSE(parse_timestamp("not a timestamp").has_value());
    EXPECT_FALSE(parse_timestamp("6/14/2025 18:03:38.808").has_value());
    EXPECT_FALSE(parse_timestamp("6/14/2025 18:03:38+0").has_value());
    EXPECT_FALSE(parse_timestamp("2/30/2025 18:03:38.808+0").has_value());
    EXPECT_FALSE(parse_timestamp("13/14/2025 18:03:38.808+0").has_value());
    EXPECT_FALSE(parse_timestamp("6/14/2025 25:03:38.808+0").has_value());
    EXPECT_FALSE(parse_timestamp("6/14/2025 18:60:38.808+0").has_value());
}

TEST(Parser, Timestamp_OutOfRangeFieldsAreRejected)
{
    for (const char* timestamp : {
             "6/14/2025 18:03:38.808+99999999",
             "6/14/9999 18:03:38.808+0",
             "6/14/67561 18:03:38.808+0",
             "6/14/0 18:03:38.808+0",
             "262/14/2025 18:03:38.808+0",
             "6/270/2025 18:03:38.808+0",
             "6/14/2025 -5:03:38.808+0",
             "6/14/2025 18:03:38.-5+0",
         }) {
        EXPECT_FALSE(parse_timestamp(timestamp).has_value()) << timestamp;
    }
}

TEST(Parser, EventType_NamesTheEngineDoesNotUseAreOther)
{
    const std::string line = make_line({ .event_name = "SPELL_AURA_APPLIED" });
    EXPECT_EQ(parse_valid(line).type, EventType::Other);
}
