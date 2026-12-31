#include <gtest/gtest.h>

#include <algorithm>
#include <initializer_list>
#include <string>
#include <string_view>

#include "constants.h"
#include "engine.h"
#include "parser.h"

namespace {

constexpr const char* CHALLENGE_MODE_START_LINE
    = R"(6/14/2025 18:03:13.665-4  CHALLENGE_MODE_START,"Cinderbrew Meadery",2661,506,13,[9,10,147])";
constexpr const char* SKYFURY_LINE
    = R"(6/14/2025 18:02:53.252-4  SPELL_CAST_SUCCESS,Player-11-0E99A7E4,"Lilrawb-Tichondrius-US",0x512,0x0,Player-11-0E99A7E4,"Lilrawb-Tichondrius-US",0x512,0x0,462854,"Skyfury",0x8,Player-11-0E99A7E4,0000000000000000,10876976,10876976,27212,99534,89207,679,300,0,0,2365840,2500000,25000,2650.96,-4852.19,2335,4.7281,679)";
constexpr const char* COMBATANT_INFO_PALADIN_LINE
    = R"(6/14/2025 18:03:13.666-4  COMBATANT_INFO,Player-3676-0CD71E8D,0,18349,6177,527978,103877,0,0,0,17455,17455,17455,250,0,19997,19997,19997,3163,6188,2821,2821,2821,131649,65,[(81496,102465,1)])";
constexpr const char* COMBATANT_INFO_DK_LINE
    = R"(6/14/2025 18:03:13.666-4  COMBATANT_INFO,Player-1427-0860A3DB,0,78465,14644,556659,9528,0,0,0,4029,4029,4029,0,2040,26272,26272,26272,545,22003,4688,4688,4688,74678,252,[(76044,96172,1)])";
constexpr const char* COMBATANT_INFO_WARLOCK_LINE
    = R"(6/14/2025 18:03:13.666-4  COMBATANT_INFO,Player-76-0BED3564,1,6704,13590,523669,97197,0,0,0,11793,11793,11793,0,0,18991,18991,18991,1635,13693,5141,5141,5141,39210,267,[(71939,91427,1)])";
constexpr const char* COMBATANT_INFO_WARRIOR_LINE
    = R"(6/14/2025 18:03:13.666-4  COMBATANT_INFO,Player-1427-0E1E8D11,0,80740,12173,770240,11999,0,15255,0,15255,15255,15255,783,3348,22174,22174,22174,1090,3500,9001,9001,9001,194691,73,[(90450,112110,1)])";
constexpr const char* COMBATANT_INFO_SHAMAN_LINE
    = R"(6/14/2025 18:03:13.666-4  COMBATANT_INFO,Player-11-0E99A7E4,1,7590,17645,494408,99534,0,0,0,6172,6172,6172,0,0,17353,17353,17353,1635,20821,5300,5300,5300,89207,262,[(80981,101849,1)])";
constexpr const char* HIRED_MUSCLE_CAST_LINE
    = R"(6/14/2025 18:03:36.479-4  SPELL_CAST_START,Creature-0-4218-2661-9671-210269-0000CDF1A1,"Hired Muscle",0x10a48,0x80,0000000000000000,nil,0x80000000,0x80000000,463218,"Volatile Keg",0x4)";
constexpr const char* HIRED_MUSCLE_DAMAGE_LINE
    = R"(6/14/2025 18:03:38.492-4  SPELL_DAMAGE,Creature-0-4218-2661-9671-210269-0000CDF1A1,"Hired Muscle",0x10a48,0x80,Player-3676-0CD71E8D,"Bigchalupa-Area52-US",0x511,0x0,463218,"Volatile Keg",0x4,Player-3676-0CD71E8D,0000000000000000,7384075,10559560,108032,103877,131649,934,581,0,0,2416820,2500000,0,2620.45,-4892.46,2335,4.9466,680,3175485,3899633,-1,4,0,0,0,nil,nil,nil,AOE)";
constexpr const char* SECOND_HIRED_MUSCLE_CAST_LINE
    = R"(6/14/2025 18:03:42.577-4  SPELL_CAST_START,Creature-0-4218-2661-9671-210269-00014DF1A1,"Hired Muscle",0xa48,0x0,0000000000000000,nil,0x80000000,0x80000000,463218,"Volatile Keg",0x4)";
constexpr const char* HIRED_MUSCLE_DEATH_LINE
    = R"(6/14/2025 18:03:53.151-4  UNIT_DIED,0000000000000000,nil,0x80000000,0x80000000,Creature-0-4218-2661-9671-210269-0000CDF1A1,"Hired Muscle",0xa48,0x80,0)";
constexpr const char* PLAYER_DEATH_LINE
    = R"(6/14/2025 18:23:23.553-4  UNIT_DIED,0000000000000000,nil,0x80000000,0x80000000,Player-11-0E99A7E4,"Lilrawb-Tichondrius-US",0x512,0x0,0)";

constexpr auto volatile_keg_first_cast
    = std::ranges::find(Constants::enemy_data, "Volatile Keg", &Constants::EnemySpellProfile::spell_name)
          ->first_cast;

// Parses a line that must be valid; a malformed one throws, which fails the test.
CombatEvent parse_valid(std::string_view line)
{
    return parse_line(line).value();
}

// Feeds captured combat log lines to an engine and records the shotcalls it sends.
struct LogReplay {
    LogReplay()
    {
        engine.set_shotcall_callback([this](const EngineMessage& message) {
            if (message.type == MessageType::ShotCall) {
                ++shotcall_count;
                last_callout = message.text;
            }
        });
    }

    void feed(std::initializer_list<std::string_view> lines)
    {
        for (const auto line : lines) {
            engine.handle_event(parse_valid(line));
        }
    }

    std::size_t dispatch_first_keg_after(std::string_view line)
    {
        return engine.dispatch_due(parse_valid(line).timestamp + volatile_keg_first_cast);
    }

    ShotCallEngine engine;
    int shotcall_count = 0;
    std::string last_callout;
};

}

TEST(Integration, EnemyCast_QueuesCall)
{
    LogReplay replay;
    replay.feed({ CHALLENGE_MODE_START_LINE, HIRED_MUSCLE_CAST_LINE });

    replay.dispatch_first_keg_after(HIRED_MUSCLE_CAST_LINE);
    EXPECT_EQ(replay.shotcall_count, 1);
    EXPECT_FALSE(replay.last_callout.empty());
}

TEST(Integration, EnemyDeath_PurgesQueuedCalls)
{
    LogReplay replay;
    replay.feed({ CHALLENGE_MODE_START_LINE, HIRED_MUSCLE_CAST_LINE, HIRED_MUSCLE_DEATH_LINE });

    replay.dispatch_first_keg_after(HIRED_MUSCLE_CAST_LINE);
    EXPECT_EQ(replay.shotcall_count, 0);
}

TEST(Integration, PlayerDeath_MakesPlayerUnselectable)
{
    LogReplay replay;
    replay.feed({ SKYFURY_LINE, CHALLENGE_MODE_START_LINE, COMBATANT_INFO_SHAMAN_LINE,
        HIRED_MUSCLE_CAST_LINE });
    EXPECT_EQ(replay.dispatch_first_keg_after(HIRED_MUSCLE_CAST_LINE), 1u);
    EXPECT_TRUE(replay.last_callout.contains("Lilrawb"));

    replay.feed({ PLAYER_DEATH_LINE, SECOND_HIRED_MUSCLE_CAST_LINE });
    EXPECT_EQ(replay.dispatch_first_keg_after(SECOND_HIRED_MUSCLE_CAST_LINE), 1u);
    EXPECT_TRUE(replay.last_callout.contains("this one is going off"));
}

TEST(Integration, CombatantInfoMakesPlayerAssignableWithoutAction)
{
    const CombatEvent combatant_info = parse_valid(COMBATANT_INFO_PALADIN_LINE);
    EXPECT_EQ(combatant_info.source_guid, "Player-3676-0CD71E8D");
    EXPECT_EQ(combatant_info.spec_id, 65);

    LogReplay replay;
    replay.feed({ CHALLENGE_MODE_START_LINE, COMBATANT_INFO_PALADIN_LINE, HIRED_MUSCLE_CAST_LINE });

    EXPECT_EQ(replay.dispatch_first_keg_after(HIRED_MUSCLE_CAST_LINE), 1u);
    EXPECT_FALSE(replay.last_callout.contains("this one is going off"));
    EXPECT_FALSE(replay.last_callout.contains("Bigchalupa"));

    const PartyStatus status = replay.engine.party_status();
    EXPECT_TRUE(status.roster_known);
    EXPECT_EQ(status.identified, 1);
    EXPECT_EQ(status.expected, 1);
}

TEST(Integration, NameLearnedFromEnemyEventTargetingPlayer)
{
    LogReplay replay;
    replay.feed({ CHALLENGE_MODE_START_LINE, COMBATANT_INFO_PALADIN_LINE, HIRED_MUSCLE_DAMAGE_LINE });

    EXPECT_EQ(replay.dispatch_first_keg_after(HIRED_MUSCLE_DAMAGE_LINE), 1u);
    EXPECT_TRUE(replay.last_callout.contains("Bigchalupa"));
}

TEST(Integration, ChallengeRosterSnapshotCompletes)
{
    LogReplay replay;
    replay.feed({ CHALLENGE_MODE_START_LINE, COMBATANT_INFO_PALADIN_LINE, COMBATANT_INFO_DK_LINE,
        COMBATANT_INFO_WARLOCK_LINE, COMBATANT_INFO_WARRIOR_LINE, COMBATANT_INFO_SHAMAN_LINE,
        HIRED_MUSCLE_CAST_LINE });

    const PartyStatus status = replay.engine.party_status();
    EXPECT_TRUE(status.roster_known);
    EXPECT_TRUE(status.in_run);
    EXPECT_EQ(status.identified, 5);
    EXPECT_EQ(status.expected, 5);

    EXPECT_EQ(replay.dispatch_first_keg_after(HIRED_MUSCLE_CAST_LINE), 1u);
}
