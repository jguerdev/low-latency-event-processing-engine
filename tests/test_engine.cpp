#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "constants.h"
#include "engine.h"

namespace ch = std::chrono;
using namespace std::chrono_literals;

namespace {

// Returns the ID of the row with this name; a name missing from the table fails to compile.
template <typename Table>
consteval int id_of(const Table& table, std::string_view name)
{
    return std::ranges::find(table, name, &std::ranges::range_value_t<Table>::name)->id;
}

consteval int spec_id_of(std::string_view name)
{
    return id_of(Constants::specs, name);
}

// Returns an NPC's row for this spell; a row missing from the table fails to compile.
consteval const Constants::EnemySpellProfile& enemy_ability(
    std::string_view npc_id, std::string_view spell_name)
{
    return *std::ranges::find_if(Constants::enemy_data, [=](const auto& row) {
        return row.npc_id == npc_id && row.spell_name == spell_name;
    });
}

constexpr int unknown_id = 999999;

constexpr int battle_shout     = id_of(Constants::identifying_spells, "Battle Shout");
constexpr int healing_surge    = id_of(Constants::identifying_spells, "Healing Surge");
constexpr int arcane_intellect = id_of(Constants::identifying_spells, "Arcane Intellect");
constexpr int mark_of_the_wild = id_of(Constants::identifying_spells, "Mark of the Wild");
constexpr int flash_of_light   = id_of(Constants::identifying_spells, "Flash of Light");
constexpr int flash_heal       = id_of(Constants::identifying_spells, "Flash Heal");
constexpr int pummel           = id_of(Constants::interrupts, "Pummel");
constexpr int wind_shear       = id_of(Constants::interrupts, "Wind Shear");
constexpr int skull_bash       = id_of(Constants::interrupts, "Skull Bash");
constexpr int solar_beam       = id_of(Constants::interrupts, "Solar Beam");
constexpr int counter_shot     = id_of(Constants::interrupts, "Counter Shot");
constexpr int muzzle           = id_of(Constants::interrupts, "Muzzle");
constexpr int shockwave        = id_of(Constants::crowd_controls, "Shockwave");
constexpr int raise_ally       = id_of(Constants::battle_rezzes, "Raise Ally");

constexpr const auto& kick_ability     = enemy_ability("216293", "Resonant Barrage");
constexpr const auto& dot_kick_ability = enemy_ability("210269", "Volatile Keg");
constexpr const auto& stop_ability     = enemy_ability("164557", "Thrash");
constexpr const auto& dispel_ability   = enemy_ability("234957", "Arcing Energy");
constexpr const auto& tank_hit_ability = enemy_ability("242631", "Arcane Slash");
constexpr const auto& movement_ability = enemy_ability("236995", "Volatile Ejection");
constexpr const auto& seed_ability     = enemy_ability("214761", "Stygian Seed");
constexpr const auto& ray_ability      = enemy_ability("214761", "Tormenting Ray");

static_assert(kick_ability.first_cast == 4000ms && kick_ability.cooldown == 16900ms);
static_assert(dot_kick_ability.first_cast == 8500ms && dot_kick_ability.cooldown == 24200ms);
static_assert(stop_ability.first_cast == 8900ms);
static_assert(dispel_ability.first_cast == 15000ms);
static_assert(tank_hit_ability.first_cast == 6900ms);
static_assert(movement_ability.first_cast == 15000ms);
static_assert(seed_ability.first_cast == 8300ms);
static_assert(ray_ability.first_cast == 3300ms);

constexpr auto default_call_lead              = 2500ms;
constexpr auto default_late_grace             = 1000ms;
constexpr auto default_party_status_interval  = 25000ms;
constexpr std::string_view no_assignee_phrase = "this one is going off";

struct TestPlayer {
    std::string_view guid;
    std::string_view name;
};

constexpr TestPlayer tank   = { "Player-1-AAA", "Tank" };
constexpr TestPlayer healer = { "Player-1-BBB", "Healer" };
constexpr TestPlayer druid  = { "Player-1-DRU", "Druid" };
constexpr TestPlayer pala   = { "Player-1-PALA", "Pala" };

constexpr std::array full_party_specs = { spec_id_of("Holy Paladin"),
    spec_id_of("Unholy Death Knight"), spec_id_of("Protection Warrior"),
    spec_id_of("Elemental Shaman"), spec_id_of("Destruction Warlock") };

std::string enemy_guid(const Constants::EnemySpellProfile& ability, std::string_view spawn = "ABC")
{
    return "Creature-0-0-0-0-" + std::string { ability.npc_id } + "-" + std::string { spawn };
}

// When an ability's first call is announced to an engine with the default lead.
constexpr ch::milliseconds first_announcement(const Constants::EnemySpellProfile& ability)
{
    return ability.first_cast - default_call_lead;
}

// Feeds events to an idle engine and records its messages. Times are offsets from start.
struct Scenario {
    explicit Scenario(EngineOptions options = { })
        : engine { options }
    {
        engine.set_shotcall_callback(
            [this](const EngineMessage& message) { messages.push_back(message); });
    }

    void handle(CombatEvent event, ch::milliseconds at)
    {
        event.timestamp = start + at;
        engine.handle_event(event);
    }

    void handle(EventType type, ch::milliseconds at)
    {
        CombatEvent event;
        event.type = type;
        handle(event, at);
    }

    void start_encounter(int group_size, ch::milliseconds at = 0ms)
    {
        CombatEvent event;
        event.type       = EventType::EncounterStart;
        event.group_size = group_size;
        handle(event, at);
    }

    void log_version(bool advanced_logging)
    {
        CombatEvent event;
        event.type             = EventType::CombatLogVersion;
        event.advanced_logging = advanced_logging;
        handle(event, 0ms);
    }

    void combatant_info(std::string_view guid, int spec_id, ch::milliseconds at = 0ms)
    {
        CombatEvent event;
        event.type        = EventType::CombatantInfo;
        event.source_guid = guid;
        event.spec_id     = spec_id;
        handle(event, at);
    }

    void player_event(EventType type, const TestPlayer& player, int spell_id,
        ch::milliseconds at = 0ms, std::string_view target_guid = "")
    {
        CombatEvent event;
        event.type         = type;
        event.source_name  = player.name;
        event.source_guid  = player.guid;
        event.target_guid  = target_guid;
        event.source_flags = party_player_flags;
        event.spell_id     = spell_id;
        handle(event, at);
    }

    void player_casts(const TestPlayer& player, int spell_id, ch::milliseconds at = 0ms,
        std::string_view target_guid = "")
    {
        player_event(EventType::SpellCastSuccess, player, spell_id, at, target_guid);
    }

    void enemy_event(EventType type, const Constants::EnemySpellProfile& ability,
        ch::milliseconds at = 0ms, std::string_view spawn = "ABC")
    {
        CombatEvent event;
        event.type         = type;
        event.source_name  = "Mob";
        event.source_guid  = enemy_guid(ability, spawn);
        event.npc_id       = ability.npc_id;
        event.source_flags = hostile_npc_flags;
        event.spell_id     = ability.spell_id;
        handle(event, at);
    }

    void enemy_casts(const Constants::EnemySpellProfile& ability, ch::milliseconds at = 0ms,
        std::string_view spawn = "ABC")
    {
        enemy_event(EventType::SpellCastSuccess, ability, at, spawn);
    }

    void dies(std::string_view guid, ch::milliseconds at = 0ms)
    {
        CombatEvent event;
        event.type        = EventType::UnitDied;
        event.target_guid = guid;
        handle(event, at);
    }

    std::size_t dispatch(ch::milliseconds at) { return engine.dispatch_due(start + at); }

    std::string last_text() const { return messages.empty() ? "" : messages.back().text; }

    std::ptrdiff_t count(MessageType type) const
    {
        return std::ranges::count(messages, type, &EngineMessage::type);
    }

    static constexpr std::uint32_t party_player_flags = 0x511;
    static constexpr std::uint32_t hostile_npc_flags  = 0xa48;

    TimePoint start = ch::sys_days { 2025y / ch::June / 14 };
    ShotCallEngine engine;
    std::vector<EngineMessage> messages;
};

// A scenario that begins with a challenge run starting.
struct ChallengeRun : Scenario {
    explicit ChallengeRun(EngineOptions options = { })
        : Scenario { options }
    {
        handle(EventType::ChallengeModeStart, 0ms);
    }
};

// Returns the interrupt assigned to a player who has just cast a spell, or an empty string.
std::string interrupt_assigned_after_cast(int spec_id, int cast_spell_id)
{
    ChallengeRun run;
    run.combatant_info(tank.guid, spec_id);
    run.player_casts(tank, cast_spell_id);
    run.enemy_casts(kick_ability);
    run.dispatch(first_announcement(kick_ability));

    const auto& assignment = run.messages.at(0).assignment;
    return assignment ? std::string { assignment->spell_name } : "";
}

}

TEST(Engine, IdentifyPlayer_BattleShout_Warrior)
{
    Scenario scenario;
    scenario.player_casts(tank, battle_shout);
    scenario.player_casts(tank, battle_shout);
}

TEST(Engine, IdentifyPlayer_UnknownSpell_NotAdded)
{
    Scenario scenario;
    scenario.player_casts(tank, unknown_id);
}

TEST(Engine, IdentifyPlayer_MultipleDifferentClasses)
{
    Scenario scenario;
    scenario.player_casts({ "Player-1-AAA", "Warrior" }, battle_shout);
    scenario.player_casts({ "Player-1-BBB", "Shaman" }, healing_surge);
    scenario.player_casts({ "Player-1-CCC", "Mage" }, arcane_intellect);
}

TEST(Engine, FirstEventInterrupt_IdentifiesWarriorAndAppliesCooldown)
{
    ChallengeRun run;
    run.player_casts(tank, pummel);
    run.player_casts(tank, battle_shout, 1s);
    run.enemy_casts(kick_ability);

    run.dispatch(kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains(no_assignee_phrase));

    run.dispatch(kick_ability.first_cast + kick_ability.cooldown);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, FirstEventCrowdControl_IdentifiesWarrior)
{
    ChallengeRun run;
    run.player_casts(tank, shockwave);
    run.enemy_casts(stop_ability);

    run.dispatch(stop_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, UnknownFirstSpell_IgnoredUntilIdentified)
{
    ChallengeRun run;
    run.player_casts(tank, unknown_id);
    run.player_casts(tank, battle_shout, 1s);
    run.enemy_casts(kick_ability, 1s);

    run.dispatch(1s + kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, UnknownSpecCombatantInfo_DoesNotBlockIdentification)
{
    ChallengeRun run;
    run.combatant_info(tank.guid, unknown_id);
    run.player_casts(tank, battle_shout, 1s);
    run.enemy_casts(kick_ability, 1s);

    run.dispatch(1s + kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, InterruptCast_PutsOnCooldown)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(tank, pummel);
    run.enemy_casts(kick_ability);

    run.dispatch(3500ms);
    EXPECT_TRUE(run.last_text().contains(no_assignee_phrase));
}

TEST(Engine, CCCast_PutsOnCooldown)
{
    Scenario scenario;
    scenario.player_casts(tank, battle_shout);
    scenario.player_casts(tank, shockwave);
}

TEST(Engine, DamageFromADeadEnemyDoesNotTrackItAgain)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    run.dies(enemy_guid(kick_ability));
    run.enemy_event(EventType::SpellPeriodicDamage, kick_ability, 1s);

    EXPECT_EQ(run.dispatch(3500ms), 0u);
}

TEST(Engine, OnlyACastStartsAPlayerCooldown)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_event(EventType::Other, tank, pummel);
    run.enemy_casts(kick_ability);

    run.dispatch(3500ms);
    EXPECT_EQ(run.last_text(), "Tank kick AoE Barrage soon");
}

TEST(Engine, PlayerDeath_MarkedDead)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.dies(tank.guid);
    run.enemy_casts(kick_ability);

    run.dispatch(3500ms);
    EXPECT_TRUE(run.last_text().contains(no_assignee_phrase));
}

TEST(Engine, BattleRez_RevivesPlayer)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(healer, mark_of_the_wild);
    run.dies(tank.guid);
    run.player_casts(healer, raise_ally, 0ms, tank.guid);
    run.enemy_casts(kick_ability);

    run.dispatch(3500ms);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, EnemyDeath_RemovesAndPurgesQueue)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    run.dies(enemy_guid(kick_ability));

    EXPECT_EQ(run.dispatch(5s), 0u);
}

TEST(Engine, DeathOfUnknownEntity_NoOp)
{
    Scenario scenario;
    scenario.dies("Player-1-UNKNOWN");
}

TEST(Engine, IdentifyEnemy_TrackedNPC)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 1u);
}

TEST(Engine, IdentifyEnemy_UntrackedNPC_Ignored)
{
    ChallengeRun run;
    auto untracked_ability   = kick_ability;
    untracked_ability.npc_id = "000000";
    run.enemy_casts(untracked_ability);
    EXPECT_EQ(run.dispatch(5s), 0u);
}

TEST(Engine, IdentifyEnemy_EmptyNpcId_Ignored)
{
    ChallengeRun run;
    auto ability_without_npc   = kick_ability;
    ability_without_npc.npc_id = "";
    run.enemy_casts(ability_without_npc);
    EXPECT_EQ(run.dispatch(5s), 0u);
}

TEST(Engine, IdentifyEnemy_DuplicateGUID_NotReidentified)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    run.enemy_casts(kick_ability);
}

TEST(Engine, IdentifyEnemy_MultipleSpells)
{
    ChallengeRun run;
    run.enemy_casts(seed_ability);

    run.dispatch(ray_ability.first_cast);
    run.dispatch(seed_ability.first_cast);
    EXPECT_GE(run.messages.size(), 2u);
}

TEST(Engine, GenerateShotcalls_CorrectCount)
{
    constexpr int casts_in_five_minutes = 5min / kick_ability.cooldown + 1;
    static_assert(casts_in_five_minutes == 18);

    ChallengeRun run;
    run.enemy_casts(kick_ability);
    for (int cast = 0; cast < casts_in_five_minutes; ++cast) {
        run.dispatch(kick_ability.first_cast + cast * kick_ability.cooldown);
    }
    EXPECT_EQ(run.count(MessageType::ShotCall), casts_in_five_minutes);
}

TEST(Engine, GenerateShotcalls_SortedByTime)
{
    ChallengeRun run;
    run.enemy_casts(seed_ability);

    std::size_t dispatched = 0;
    for (auto at = 0ms; at <= 310s; at += 500ms) {
        dispatched += run.dispatch(at);
    }
    EXPECT_GT(dispatched, 0u);
}

TEST(Engine, Dispatch_AvailableInterrupter)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.enemy_casts(kick_ability);

    run.dispatch(kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, Dispatch_InterrupterOnCooldown_AssignsNext)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(healer, healing_surge);
    run.player_casts(tank, pummel);
    run.enemy_casts(kick_ability);

    run.dispatch(kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains("Healer"));
}

TEST(Engine, Dispatch_AllOnCooldown_GoingOff)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(tank, pummel);
    run.enemy_casts(kick_ability);

    run.dispatch(kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains(no_assignee_phrase));
}

TEST(Engine, Dispatch_DeadPlayerSkipped)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.dies(tank.guid);
    run.enemy_casts(kick_ability);

    run.dispatch(kick_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains(no_assignee_phrase));
}

TEST(Engine, Dispatch_StunRow_AssignsCcer)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.enemy_casts(stop_ability);

    run.dispatch(stop_ability.first_cast);
    EXPECT_TRUE(run.last_text().contains("Tank"));
}

TEST(Engine, Mechanics_TextOnlyRowsIgnoreAvailableAssignees)
{
    const auto expect_text_only
        = [](const Constants::EnemySpellProfile& ability, std::string_view text) {
              ChallengeRun run;
              run.player_casts(tank, battle_shout);
              run.enemy_event(EventType::SpellCastStart, ability);
              run.dispatch(first_announcement(ability));

              EXPECT_EQ(run.messages.at(0).text, text);
              EXPECT_FALSE(run.messages.at(0).assignment.has_value()) << text;
          };

    expect_text_only(dispel_ability, "Dispel Dispel soon");
    expect_text_only(tank_hit_ability, "Tank Tank Frontal soon");
    expect_text_only(movement_ability, "Ejection soon");
    expect_text_only(ray_ability, "Ray soon");
}

TEST(Engine, EnemyEventWhileIdle_IgnoredUntilChallengeStart)
{
    Scenario scenario;
    scenario.enemy_casts(kick_ability);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 0u);

    scenario.handle(EventType::ChallengeModeStart, 0ms);
    scenario.enemy_casts(kick_ability);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 1u);
}

TEST(Engine, EnemyAuraDuringRun_DoesNotEngage)
{
    ChallengeRun run;
    run.enemy_event(EventType::Other, kick_ability);
    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 0u);

    run.enemy_event(EventType::SpellCastStart, kick_ability);
    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 1u);
}

TEST(Engine, EncounterStart_GroupSizeFiveAllowsCalls)
{
    Scenario scenario;
    scenario.start_encounter(5);
    scenario.enemy_casts(kick_ability);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 1u);
}

TEST(Engine, EncounterStart_WrongGroupSizePausesAndValidRestores)
{
    Scenario scenario;
    scenario.start_encounter(3);
    scenario.enemy_casts(kick_ability);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 0u);

    scenario.start_encounter(5, 1s);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 1u);
}

TEST(Engine, ChallengeModeEnd_PurgesCallsAndIgnoresEndBeforeStart)
{
    Scenario scenario;
    scenario.handle(EventType::ChallengeModeEnd, 0ms);

    scenario.handle(EventType::ChallengeModeStart, 0ms);
    scenario.enemy_casts(kick_ability);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 1u);

    scenario.handle(EventType::ChallengeModeEnd, 1s);
    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast + kick_ability.cooldown), 0u);
}

TEST(Engine, EncounterEnd_DoesNotPurgeChallengeQueue)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    run.start_encounter(5);
    run.handle(EventType::EncounterEnd, 1s);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 1u);
}

TEST(Engine, ZoneChangeWhileEncounterActive_EndsRun)
{
    Scenario scenario;
    scenario.start_encounter(5);
    scenario.enemy_casts(kick_ability);
    CombatEvent zone_change;
    zone_change.type        = EventType::ZoneChange;
    zone_change.instance_id = 9999;
    scenario.handle(zone_change, 1s);

    EXPECT_EQ(scenario.dispatch(kick_ability.first_cast), 0u);
    EXPECT_FALSE(scenario.engine.party_status().in_run);
}

TEST(Engine, PartyStatus_FivePlayerSnapshot)
{
    ChallengeRun run;
    for (const int spec_id : full_party_specs) {
        run.combatant_info("Player-1-" + std::to_string(spec_id), spec_id, 1ms);
    }
    run.player_casts({ "Player-1-65", "Pala" }, flash_of_light, 2ms);

    const PartyStatus status = run.engine.party_status();
    EXPECT_TRUE(status.roster_known);
    EXPECT_TRUE(status.in_run);
    EXPECT_EQ(status.identified, 5);
    EXPECT_EQ(status.expected, 5);
}

TEST(Engine, PartyStatus_SnapshotWithFourPlayersReportsGap)
{
    ChallengeRun run;
    run.combatant_info(tank.guid, spec_id_of("Holy Paladin"));
    run.combatant_info("Player-1-B", spec_id_of("Unholy Death Knight"));
    run.combatant_info("Player-1-C", spec_id_of("Protection Warrior"));
    run.combatant_info("Player-1-D", unknown_id);
    run.player_casts(tank, battle_shout, 1ms);

    const PartyStatus status = run.engine.party_status();
    EXPECT_TRUE(status.roster_known);
    EXPECT_EQ(status.identified, 3);
    EXPECT_EQ(status.expected, 4);
}

TEST(Engine, PartyStatus_NoSnapshotIsNotKnown)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);

    const PartyStatus status = run.engine.party_status();
    EXPECT_FALSE(status.roster_known);
    EXPECT_EQ(status.expected, 5);
}

TEST(Engine, PartyStatus_SnapshotFinalizesWhenWindowElapses)
{
    constexpr auto snapshot_window = 500ms;
    ChallengeRun run;
    run.combatant_info("Player-1-A", spec_id_of("Holy Paladin"));
    run.combatant_info("Player-1-B", spec_id_of("Unholy Death Knight"));

    run.dispatch(snapshot_window - 1ms);
    EXPECT_FALSE(run.engine.party_status().roster_known);

    run.dispatch(snapshot_window + 1ms);
    const PartyStatus status = run.engine.party_status();
    EXPECT_TRUE(status.roster_known);
    EXPECT_EQ(status.identified, 2);
    EXPECT_EQ(status.expected, 2);
}

TEST(Engine, PartyStatus_CombatLogVersionRecordsAdvancedLogging)
{
    Scenario scenario;
    scenario.log_version(true);

    const PartyStatus status = scenario.engine.party_status();
    EXPECT_TRUE(status.advanced_logging);
    EXPECT_FALSE(status.in_run);
}

TEST(Engine, ClassKnowledgeSurvivesBetweenKeys)
{
    ChallengeRun run;
    run.combatant_info(pala.guid, spec_id_of("Holy Paladin"));
    run.player_casts(pala, flash_of_light, 1ms);
    run.handle(EventType::ChallengeModeEnd, 5s);

    run.handle(EventType::ChallengeModeStart, 10s);
    run.combatant_info(pala.guid, spec_id_of("Holy Paladin"), 10s);
    run.player_casts(pala, flash_of_light, 10s + 1ms);
    run.enemy_casts(kick_ability, 10s + 1ms);

    EXPECT_EQ(run.dispatch(10s + 1ms + kick_ability.first_cast), 1u);
    EXPECT_TRUE(run.last_text().contains("Pala"));
}

TEST(Engine, PreviousRunPlayerNotInSnapshotIsNotAssigned)
{
    ChallengeRun run;
    run.player_casts({ "Player-1-OLD", "OldTank" }, battle_shout);
    run.handle(EventType::ChallengeModeEnd, 5s);

    run.handle(EventType::ChallengeModeStart, 10s);
    run.combatant_info(pala.guid, spec_id_of("Holy Paladin"), 10s);
    run.player_casts(pala, flash_of_light, 10s + 1ms);
    run.enemy_casts(kick_ability, 10s + 1ms);

    EXPECT_EQ(run.dispatch(10s + 1ms + kick_ability.first_cast), 1u);
    EXPECT_TRUE(run.last_text().contains("Pala"));
    EXPECT_FALSE(run.last_text().contains("OldTank"));
}

TEST(Engine, DispatchDue_RespectsLeadWindow)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability) - 1ms), 0u);
    EXPECT_EQ(run.messages.size(), 0u);
    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    EXPECT_EQ(run.messages.size(), 1u);
}

TEST(Engine, DispatchDue_LateWithinGraceAndRecurrenceAfterExpiry)
{
    constexpr auto second_cast = kick_ability.first_cast + kick_ability.cooldown;
    constexpr auto third_cast  = second_cast + kick_ability.cooldown;
    ChallengeRun run;
    run.enemy_casts(kick_ability);

    run.dispatch(kick_ability.first_cast + default_late_grace - 1ms);
    EXPECT_EQ(run.count(MessageType::ShotCall), 1);
    run.dispatch(second_cast + default_late_grace + 500ms);
    EXPECT_EQ(run.count(MessageType::ShotCall), 1);
    run.dispatch(third_cast);
    EXPECT_EQ(run.count(MessageType::ShotCall), 2);
}

TEST(Engine, DispatchDue_BacklogDispatchesDueCallInSamePass)
{
    ChallengeRun run;
    for (int expired_enemy = 0; expired_enemy < 10; ++expired_enemy) {
        run.enemy_casts(kick_ability, 0ms, std::to_string(expired_enemy));
    }
    run.enemy_casts(kick_ability, 5s);

    EXPECT_EQ(run.dispatch(5s + kick_ability.first_cast), 1u);
    EXPECT_EQ(run.messages.size(), 1u);
}

TEST(Engine, DispatchDue_DispatchesInDueOrder)
{
    ChallengeRun run;
    run.enemy_casts(seed_ability);
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 2u);
    ASSERT_EQ(run.messages.size(), 2u);
    EXPECT_EQ(run.messages[0].enemy_guid, enemy_guid(seed_ability));
    EXPECT_EQ(run.messages[1].enemy_guid, enemy_guid(kick_ability));
}

TEST(Engine, DispatchDue_LazyRecurrenceOneCooldownLater)
{
    constexpr auto second_announcement = first_announcement(kick_ability) + kick_ability.cooldown;
    ChallengeRun run;
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 1u);
    EXPECT_EQ(run.dispatch(second_announcement - 1ms), 0u);
    EXPECT_EQ(run.dispatch(second_announcement), 1u);
    EXPECT_EQ(run.messages.size(), 2u);
}

TEST(Engine, DispatchDue_EnemyDeathLazilyCancelsCalls)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    run.dies(enemy_guid(kick_ability), 1s);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 0u);
    EXPECT_EQ(run.messages.size(), 0u);
    EXPECT_EQ(run.dispatch(kick_ability.first_cast + kick_ability.cooldown), 0u);
}

TEST(Engine, DispatchDue_CustomLead)
{
    constexpr auto call_lead = 2000ms;
    ChallengeRun run { { .call_lead = call_lead, .late_grace = 500ms } };
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast - call_lead - 1ms), 0u);
    EXPECT_EQ(run.dispatch(kick_ability.first_cast - call_lead), 1u);
}

TEST(Engine, DispatchDue_CustomGrace)
{
    constexpr auto late_grace = 100ms;
    ChallengeRun run { { .call_lead = 1000ms, .late_grace = late_grace } };
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast + late_grace + 1ms), 0u);
}

TEST(Engine, ProcessShotcalls_StopsPromptly)
{
    ShotCallEngine engine;
    std::promise<void> finished;
    std::jthread worker { [&engine, &finished](const std::stop_token& stop_token) {
        engine.process_shotcalls(stop_token);
        finished.set_value();
    } };

    worker.request_stop();
    EXPECT_EQ(finished.get_future().wait_for(2s), std::future_status::ready);
}

TEST(Engine, ProcessShotcalls_DispatchesEventsFedFromAnotherThread)
{
    Scenario scenario { { .late_grace = 1min } };
    std::promise<std::string> first_callout;
    auto received = first_callout.get_future();
    scenario.engine.set_shotcall_callback(
        [&, delivered = false](const EngineMessage& message) mutable {
            if (!std::exchange(delivered, true)) {
                first_callout.set_value(message.text);
            }
        });

    const std::jthread scheduler { [&scenario](const std::stop_token& stop_token) {
        scenario.engine.process_shotcalls(stop_token);
    } };

    scenario.start = ch::system_clock::now();
    scenario.handle(EventType::ChallengeModeStart, 0ms);
    for (int enemy = 0; enemy < 50; ++enemy) {
        scenario.enemy_casts(kick_ability, -3s, std::to_string(enemy));
        EXPECT_TRUE(scenario.engine.party_status().in_run);
    }

    ASSERT_EQ(received.wait_for(10s), std::future_status::ready);
    EXPECT_EQ(received.get(), "this one is going off — AoE Barrage soon");
}

TEST(Engine, ResyncLaterCastMovesNextCall)
{
    constexpr auto resynced_cast = 10s + dot_kick_ability.cooldown;
    ChallengeRun run;
    run.enemy_event(EventType::SpellCastStart, dot_kick_ability);
    run.enemy_event(EventType::SpellCastStart, dot_kick_ability, 10s);

    run.dispatch(dot_kick_ability.first_cast);
    EXPECT_EQ(run.count(MessageType::ShotCall), 0);

    run.dispatch(resynced_cast - default_call_lead);
    EXPECT_EQ(run.count(MessageType::ShotCall), 1);
    EXPECT_EQ(run.messages.at(0).origin, CallOrigin::Resync);
    EXPECT_EQ(run.messages.at(0).due, run.start + resynced_cast);
}

TEST(Engine, ResyncEarlierCastMovesNextCall)
{
    constexpr auto resynced_cast = 7s + dot_kick_ability.cooldown;
    ChallengeRun run;
    run.enemy_event(EventType::SpellCastStart, dot_kick_ability);
    run.enemy_casts(dot_kick_ability, 7s);

    run.dispatch(dot_kick_ability.first_cast);
    EXPECT_EQ(run.count(MessageType::ShotCall), 0);

    run.dispatch(resynced_cast - default_call_lead);
    EXPECT_EQ(run.count(MessageType::ShotCall), 1);
    EXPECT_EQ(run.messages.at(0).origin, CallOrigin::Resync);
    EXPECT_EQ(run.messages.at(0).due, run.start + resynced_cast);
}

TEST(Engine, InterruptResyncsInterruptedSpell)
{
    constexpr auto resynced_cast = 2s + kick_ability.cooldown;
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    CombatEvent interrupt;
    interrupt.type                 = EventType::SpellInterrupt;
    interrupt.source_name          = "Kicker";
    interrupt.source_guid          = "Player-1-AAA";
    interrupt.target_guid          = enemy_guid(kick_ability);
    interrupt.spell_id             = wind_shear;
    interrupt.interrupted_spell_id = kick_ability.spell_id;
    run.handle(interrupt, 2s);

    EXPECT_EQ(run.dispatch(kick_ability.first_cast), 0u);
    EXPECT_EQ(run.dispatch(resynced_cast - default_call_lead), 1u);
    EXPECT_EQ(run.messages.at(0).origin, CallOrigin::Resync);
    EXPECT_EQ(run.messages.at(0).due, run.start + resynced_cast);
}

TEST(Engine, UnknownSpellDoesNotDisturbSchedule)
{
    ChallengeRun run;
    run.enemy_casts(kick_ability);
    auto unknown_ability     = kick_ability;
    unknown_ability.spell_id = unknown_id;
    run.enemy_event(EventType::SpellCastStart, unknown_ability, 2s);

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    EXPECT_EQ(run.messages.at(0).origin, CallOrigin::Prediction);
    EXPECT_EQ(run.messages.at(0).due, run.start + kick_ability.first_cast);
}

TEST(Engine, SpokenText_UsesKickAndStopTemplates)
{
    {
        ChallengeRun run;
        run.player_casts(tank, battle_shout);
        run.enemy_event(EventType::SpellCastStart, dot_kick_ability);
        EXPECT_EQ(run.dispatch(first_announcement(dot_kick_ability)), 1u);
        EXPECT_EQ(run.last_text(), "Tank kick DoT soon");
    }
    {
        ChallengeRun run;
        run.player_casts(tank, battle_shout);
        run.enemy_casts(stop_ability);
        EXPECT_EQ(run.dispatch(first_announcement(stop_ability)), 1u);
        EXPECT_EQ(run.last_text(), "Tank stop AOE soon");
    }
    {
        ChallengeRun run;
        run.enemy_event(EventType::SpellCastStart, dot_kick_ability);
        EXPECT_EQ(run.dispatch(first_announcement(dot_kick_ability)), 1u);
        EXPECT_TRUE(run.last_text().contains(no_assignee_phrase));
        EXPECT_TRUE(run.last_text().contains("DoT"));
        EXPECT_TRUE(run.last_text().contains("soon"));
    }
}

TEST(Engine, InterruptCooldownsTrackIndividualSpells)
{
    ChallengeRun run;
    run.player_casts(druid, mark_of_the_wild);
    run.player_casts(druid, solar_beam);
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    ASSERT_TRUE(run.messages.at(0).assignment.has_value());
    EXPECT_EQ(run.messages.at(0).assignment->spell_id, skull_bash);
    EXPECT_EQ(run.messages.at(0).assignment->spell_name, "Skull Bash");
}

TEST(Engine, SkullBashCooldownDoesNotBlockSolarBeam)
{
    ChallengeRun run;
    run.player_casts(druid, mark_of_the_wild);
    run.player_casts(druid, skull_bash);
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    ASSERT_TRUE(run.messages.at(0).assignment.has_value());
    EXPECT_EQ(run.messages.at(0).assignment->spell_id, solar_beam);
    EXPECT_EQ(run.messages.at(0).assignment->spell_name, "Solar Beam");
}

TEST(Engine, PlayerIsAssignedTheInterruptOfTheirSpec)
{
    constexpr int unrelated_spell = 1;
    const auto interrupt_for
        = [](int spec_id) { return interrupt_assigned_after_cast(spec_id, unrelated_spell); };

    EXPECT_EQ(interrupt_for(spec_id_of("Beast Mastery Hunter")), "Counter Shot");
    EXPECT_EQ(interrupt_for(spec_id_of("Marksmanship Hunter")), "Counter Shot");
    EXPECT_EQ(interrupt_for(spec_id_of("Survival Hunter")), "Muzzle");
    EXPECT_EQ(interrupt_for(spec_id_of("Balance Druid")), "Solar Beam");
    EXPECT_EQ(interrupt_for(spec_id_of("Feral Druid")), "Skull Bash");
    EXPECT_EQ(interrupt_for(spec_id_of("Guardian Druid")), "Skull Bash");
    EXPECT_EQ(interrupt_for(spec_id_of("Restoration Druid")), "Skull Bash");
    EXPECT_EQ(interrupt_for(spec_id_of("Shadow Priest")), "Silence");
}

TEST(Engine, HolyAndDisciplinePriestsAreNotAskedToInterrupt)
{
    EXPECT_EQ(interrupt_assigned_after_cast(spec_id_of("Discipline Priest"), flash_heal), "");
    EXPECT_EQ(interrupt_assigned_after_cast(spec_id_of("Holy Priest"), flash_heal), "");
}

TEST(Engine, HunterInterruptOnCooldownIsNotAssigned)
{
    EXPECT_EQ(interrupt_assigned_after_cast(spec_id_of("Beast Mastery Hunter"), counter_shot), "");
    EXPECT_EQ(interrupt_assigned_after_cast(spec_id_of("Marksmanship Hunter"), counter_shot), "");
    EXPECT_EQ(interrupt_assigned_after_cast(spec_id_of("Survival Hunter"), muzzle), "");
}

// The first assignment reserves Pummel for three seconds after its call is due, which
// covers the second enemy's cast but not the third's.
TEST(Engine, ReservationPreventsImmediateReassignment)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.enemy_casts(kick_ability, 0s, "A");
    run.enemy_casts(kick_ability, 1s, "B");
    run.enemy_casts(kick_ability, 4s, "C");

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    ASSERT_EQ(run.messages.size(), 1u);
    ASSERT_TRUE(run.messages[0].assignment.has_value());

    EXPECT_EQ(run.dispatch(1s + first_announcement(kick_ability)), 1u);
    ASSERT_EQ(run.messages.size(), 2u);
    EXPECT_FALSE(run.messages[1].assignment.has_value());

    EXPECT_EQ(run.dispatch(4s + first_announcement(kick_ability)), 1u);
    ASSERT_EQ(run.messages.size(), 3u);
    ASSERT_TRUE(run.messages[2].assignment.has_value());
}

// The second call comes after the reservation ends but before Pummel's real cooldown does.
TEST(Engine, RealCastOverwritesReservation)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.enemy_casts(kick_ability, 0s, "A");

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    ASSERT_EQ(run.messages.size(), 1u);
    ASSERT_TRUE(run.messages[0].assignment.has_value());

    run.player_casts(tank, pummel, 5s);
    run.enemy_casts(kick_ability, 4s, "C");

    EXPECT_EQ(run.dispatch(4s + first_announcement(kick_ability)), 1u);
    ASSERT_EQ(run.messages.size(), 2u);
    EXPECT_FALSE(run.messages[1].assignment.has_value());
}

// Both players are ready again by the call; the one ready first wins despite GUID order.
TEST(Engine, LruChoosesEarliestReadyPlayer)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(healer, battle_shout);
    run.player_casts(healer, pummel, 1s);
    run.player_casts(tank, pummel, 2s);
    run.enemy_casts(kick_ability, 14s);

    EXPECT_EQ(run.dispatch(14s + first_announcement(kick_ability)), 1u);
    ASSERT_TRUE(run.messages.at(0).assignment.has_value());
    EXPECT_EQ(run.messages.at(0).assignment->player_guid, healer.guid);
    EXPECT_EQ(run.messages.at(0).assignment->player_name, healer.name);
}

TEST(Engine, LruTieBreaksByGuidOrder)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(healer, battle_shout);
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    ASSERT_TRUE(run.messages.at(0).assignment.has_value());
    EXPECT_EQ(run.messages.at(0).assignment->player_guid, tank.guid);
}

TEST(Engine, DeadPlayerIsSkippedForAssignment)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.player_casts(healer, battle_shout);
    run.dies(tank.guid, 1s);
    run.enemy_casts(kick_ability);

    EXPECT_EQ(run.dispatch(first_announcement(kick_ability)), 1u);
    ASSERT_TRUE(run.messages.at(0).assignment.has_value());
    EXPECT_EQ(run.messages.at(0).assignment->player_guid, healer.guid);
}

TEST(Engine, EngineMessage_ShotCallFieldsArePopulated)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.enemy_event(EventType::SpellCastStart, dot_kick_ability);

    EXPECT_EQ(run.dispatch(first_announcement(dot_kick_ability)), 1u);
    ASSERT_EQ(run.messages.size(), 1u);

    const EngineMessage& message = run.messages[0];
    EXPECT_EQ(message.type, MessageType::ShotCall);
    EXPECT_EQ(message.text, "Tank kick DoT soon");
    EXPECT_EQ(message.enemy_guid, "Creature-0-0-0-0-210269-ABC");
    EXPECT_EQ(message.mechanic, "kick");
    EXPECT_EQ(message.spell_id, dot_kick_ability.spell_id);
    EXPECT_EQ(message.due, run.start + dot_kick_ability.first_cast);
    EXPECT_EQ(message.origin, CallOrigin::Prediction);
    EXPECT_GT(message.call_id, 0u);
    ASSERT_TRUE(message.assignment.has_value());
    EXPECT_EQ(message.assignment->player_guid, tank.guid);
    EXPECT_EQ(message.assignment->spell_name, "Pummel");
}

TEST(Engine, EngineMessage_CallIdsIncrease)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);
    run.enemy_casts(kick_ability, 0s, "A");
    run.enemy_casts(kick_ability, 1s, "B");

    run.dispatch(first_announcement(kick_ability));
    run.dispatch(1s + first_announcement(kick_ability));
    ASSERT_EQ(run.messages.size(), 2u);
    EXPECT_LT(run.messages[0].call_id, run.messages[1].call_id);
}

TEST(Engine, PartyStatus_EmittedAfterInterval)
{
    ChallengeRun run;
    run.player_casts(tank, battle_shout);

    run.dispatch(default_party_status_interval - 1ms);
    EXPECT_TRUE(run.messages.empty());

    run.dispatch(default_party_status_interval);
    ASSERT_EQ(run.messages.size(), 1u);
    EXPECT_EQ(run.messages[0].type, MessageType::PartyStatus);
    EXPECT_EQ(run.messages[0].text,
        "1/5 players identified. Use your class ability to identify yourself. (enable advanced "
        "combat logging for automatic detection)");

    run.dispatch(default_party_status_interval + 1ms);
    EXPECT_EQ(run.messages.size(), 1u);
    run.dispatch(2 * default_party_status_interval);
    EXPECT_EQ(run.messages.size(), 2u);
}

TEST(Engine, PartyStatus_StopsWhenIdentifiedMatchesExpectedAndResetsOnRunEnd)
{
    ChallengeRun run;
    for (int player = 0; player < 5; ++player) {
        const std::string guid = "Player-1-" + std::to_string(player);
        run.player_casts({ guid, "P" }, battle_shout);
    }
    run.dispatch(30s);
    EXPECT_TRUE(run.messages.empty());

    run.handle(EventType::ChallengeModeEnd, 31s);
    run.handle(EventType::ChallengeModeStart, 32s);
    run.player_casts({ "Player-2-AAA", "Solo" }, battle_shout, 32s);

    run.dispatch(32s + default_party_status_interval - 1ms);
    EXPECT_TRUE(run.messages.empty());
    run.dispatch(32s + default_party_status_interval);
    ASSERT_EQ(run.messages.size(), 1u);
    EXPECT_TRUE(run.messages[0].text.starts_with("1/5"));
}

TEST(Engine, PartyStatus_IntervalIsClamped)
{
    const auto expect_interval = [](ch::milliseconds requested, ch::milliseconds actual) {
        ChallengeRun run { { .party_status_interval = requested } };
        run.player_casts(tank, battle_shout);

        run.dispatch(actual - 1ms);
        EXPECT_EQ(run.count(MessageType::PartyStatus), 0) << requested;
        run.dispatch(actual);
        EXPECT_EQ(run.count(MessageType::PartyStatus), 1) << requested;
    };

    expect_interval(1s, 20s);
    expect_interval(45s, 30s);
}

TEST(Engine, PartyStatus_NotEmittedWhileIdle)
{
    Scenario scenario;
    scenario.player_casts(tank, battle_shout);

    scenario.dispatch(60s);
    EXPECT_EQ(scenario.count(MessageType::PartyStatus), 0);
}

TEST(Engine, PartyStatus_OmitsAdvancedLoggingNoteWhenEnabled)
{
    ChallengeRun run;
    run.log_version(true);
    run.player_casts(tank, battle_shout);

    run.dispatch(default_party_status_interval);
    EXPECT_EQ(run.count(MessageType::PartyStatus), 1);
    EXPECT_EQ(run.last_text(),
        "1/5 players identified. Use your class ability to identify yourself.");
}

TEST(Engine, StrictPartySize_EncounterWithFewerPlayersSetsViolation)
{
    Scenario short_party { { .strict_party_size = true } };
    short_party.start_encounter(3);
    EXPECT_TRUE(short_party.engine.strict_party_violation());

    Scenario full_party { { .strict_party_size = true } };
    full_party.start_encounter(5);
    EXPECT_FALSE(full_party.engine.strict_party_violation());
}

TEST(Engine, StrictPartySize_SnapshotWithFewerPlayersSetsViolation)
{
    const auto snapshot_violates = [](std::size_t party_size) {
        ChallengeRun run { { .strict_party_size = true } };
        for (const int spec_id : full_party_specs | std::views::take(party_size)) {
            run.combatant_info("Player-1-" + std::to_string(spec_id), spec_id);
        }
        run.player_casts({ "Player-1-65", "A" }, battle_shout, 1ms);
        return run.engine.strict_party_violation();
    };

    EXPECT_TRUE(snapshot_violates(4));
    EXPECT_FALSE(snapshot_violates(5));
}

TEST(Engine, StrictPartySize_DisabledByDefault)
{
    Scenario scenario;
    scenario.start_encounter(3);
    EXPECT_FALSE(scenario.engine.strict_party_violation());
}
