#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>

#include "constants.h"

using namespace std::chrono_literals;

namespace {

constexpr int unknown_id = 999999;

void expect_ability(std::span<const Constants::PlayerAbility> table, int id, std::string_view name,
    std::chrono::seconds cooldown)
{
    const auto* ability = Constants::find_by_id(table, id);
    ASSERT_NE(ability, nullptr) << name;
    EXPECT_EQ(ability->name, name);
    EXPECT_EQ(ability->cooldown, cooldown) << name;
}

}

TEST(Constants, IdentifyingSpell_BattleShout_Warrior)
{
    EXPECT_EQ(Constants::get_class_from_spell(6673), "Warrior");
}

TEST(Constants, IdentifyingSpell_HeroicLeap_Warrior)
{
    EXPECT_EQ(Constants::get_class_from_spell(6544), "Warrior");
}

TEST(Constants, IdentifyingSpell_DeathsAdvance_DeathKnight)
{
    EXPECT_EQ(Constants::get_class_from_spell(48265), "Death Knight");
}

TEST(Constants, IdentifyingSpell_ImmolationAura_DemonHunter)
{
    EXPECT_EQ(Constants::get_class_from_spell(258920), "Demon Hunter");
}

TEST(Constants, IdentifyingSpell_MarkOfTheWild_Druid)
{
    EXPECT_EQ(Constants::get_class_from_spell(1126), "Druid");
}

TEST(Constants, IdentifyingSpell_DeathPact_DeathKnight)
{
    EXPECT_EQ(Constants::get_class_from_spell(48743), "Death Knight");
}

TEST(Constants, IdentifyingSpell_LastEntry)
{
    EXPECT_EQ(Constants::get_class_from_spell(6544), "Warrior");
}

TEST(Constants, IdentifyingSpell_UnknownReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(unknown_id), "");
}

TEST(Constants, IdentifyingSpell_ZeroReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(0), "");
}

TEST(Constants, IdentifyingSpell_NegativeReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(-1), "");
}

TEST(Constants, BattleRez_RecognizesEachClassSpell)
{
    constexpr int rebirth      = 20484;
    constexpr int soulstone    = 20707;
    constexpr int raise_ally   = 61999;
    constexpr int intercession = 391054;
    EXPECT_TRUE(Constants::is_battle_rez(rebirth));
    EXPECT_TRUE(Constants::is_battle_rez(soulstone));
    EXPECT_TRUE(Constants::is_battle_rez(raise_ally));
    EXPECT_TRUE(Constants::is_battle_rez(intercession));
}

TEST(Constants, BattleRez_UnknownReturnsFalse)
{
    EXPECT_FALSE(Constants::is_battle_rez(0));
    EXPECT_FALSE(Constants::is_battle_rez(unknown_id));
}

TEST(Constants, TrackedEnemy_KnownNPC)
{
    EXPECT_TRUE(Constants::is_tracked_enemy("216293"));
}

TEST(Constants, TrackedEnemy_UnknownReturnsFalse)
{
    EXPECT_FALSE(Constants::is_tracked_enemy("000000"));
}

TEST(Constants, TrackedEnemy_EmptyReturnsFalse)
{
    EXPECT_FALSE(Constants::is_tracked_enemy(""));
}

TEST(Constants, EnemyData_TableIsValid)
{
    static_assert(Constants::enemy_data.size() == 54, "enemy_data row count");

    std::set<std::pair<std::string_view, int>> seen_pairs;
    std::map<Constants::Mechanic, int> mechanic_counts;
    for (const auto& row : Constants::enemy_data) {
        EXPECT_GT(row.cooldown.count(), 0);
        EXPECT_GE(row.first_cast.count(), 0);
        EXPECT_FALSE(row.callout.empty());
        EXPECT_TRUE(seen_pairs.emplace(row.npc_id, row.spell_id).second)
            << row.npc_id << "/" << row.spell_id;
        ++mechanic_counts[row.mechanic];
    }

    EXPECT_EQ(mechanic_counts.size(), 6u);
    EXPECT_GT(mechanic_counts[Constants::Mechanic::Kick], 0);
    EXPECT_GT(mechanic_counts[Constants::Mechanic::Stun], 0);
    EXPECT_GT(mechanic_counts[Constants::Mechanic::Dispel], 0);
    EXPECT_GT(mechanic_counts[Constants::Mechanic::TankHit], 0);
    EXPECT_GT(mechanic_counts[Constants::Mechanic::Movement], 0);
    EXPECT_GT(mechanic_counts[Constants::Mechanic::Awareness], 0);
}

TEST(Constants, EnemyData_KickRowsMatchPreviousInterruptableRows)
{
    EXPECT_EQ(std::ranges::count(Constants::enemy_data, Constants::Mechanic::Kick,
                  &Constants::EnemySpellProfile::mechanic),
        14);
}

TEST(Constants, EnemyData_MechanicMapping)
{
    const auto mechanic_for = [](std::string_view npc_id, int spell_id) {
        for (const auto& row : Constants::enemy_data) {
            if (row.npc_id == npc_id && row.spell_id == spell_id) {
                return std::optional<Constants::Mechanic> { row.mechanic };
            }
        }
        return std::optional<Constants::Mechanic> { };
    };
    constexpr int volatile_keg      = 463218;
    constexpr int thrash            = 326409;
    constexpr int arcing_energy     = 1221483;
    constexpr int arcane_slash      = 1235368;
    constexpr int volatile_ejection = 1226111;
    constexpr int tormenting_ray    = 431364;

    EXPECT_EQ(mechanic_for("210269", volatile_keg), Constants::Mechanic::Kick);
    EXPECT_EQ(mechanic_for("164557", thrash), Constants::Mechanic::Stun);
    EXPECT_EQ(mechanic_for("234957", arcing_energy), Constants::Mechanic::Dispel);
    EXPECT_EQ(mechanic_for("242631", arcane_slash), Constants::Mechanic::TankHit);
    EXPECT_EQ(mechanic_for("236995", volatile_ejection), Constants::Mechanic::Movement);
    EXPECT_EQ(mechanic_for("214761", tormenting_ray), Constants::Mechanic::Awareness);
    EXPECT_FALSE(mechanic_for("000000", 1).has_value());
}

TEST(Constants, Spec_FixturePlayers)
{
    const auto expect_spec = [](int id, std::string_view class_name, std::string_view name) {
        const auto* spec = Constants::find_by_id(Constants::specs, id);
        ASSERT_NE(spec, nullptr) << id;
        EXPECT_EQ(spec->class_name, class_name);
        EXPECT_EQ(spec->name, name);
    };
    expect_spec(65, "Paladin", "Holy Paladin");
    expect_spec(267, "Warlock", "Destruction Warlock");
    expect_spec(252, "Death Knight", "Unholy Death Knight");
    expect_spec(262, "Shaman", "Elemental Shaman");
    expect_spec(73, "Warrior", "Protection Warrior");
}

TEST(Constants, FindById_UnknownReturnsNull)
{
    EXPECT_EQ(Constants::find_by_id(Constants::specs, unknown_id), nullptr);
    EXPECT_EQ(Constants::find_by_id(Constants::specs, 0), nullptr);
    EXPECT_EQ(Constants::find_by_id(Constants::interrupts, unknown_id), nullptr);
    EXPECT_EQ(Constants::find_by_id(Constants::crowd_controls, unknown_id), nullptr);
}

TEST(Constants, ClassFromInterruptSpell_Known)
{
    constexpr int pummel     = 6552;
    constexpr int wind_shear = 57994;
    EXPECT_EQ(Constants::get_class_from_spell(pummel), "Warrior");
    EXPECT_EQ(Constants::get_class_from_spell(wind_shear), "Shaman");
}

TEST(Constants, ClassFromInterruptSpell_UnknownReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(unknown_id), "");
    EXPECT_EQ(Constants::get_class_from_spell(0), "");
}

TEST(Constants, ClassFromCcSpell_Known)
{
    constexpr int shockwave  = 46968;
    constexpr int chaos_nova = 179057;
    EXPECT_EQ(Constants::get_class_from_spell(shockwave), "Warrior");
    EXPECT_EQ(Constants::get_class_from_spell(chaos_nova), "Demon Hunter");
}

TEST(Constants, ClassFromCcSpell_UnknownReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(unknown_id), "");
    EXPECT_EQ(Constants::get_class_from_spell(0), "");
}

TEST(Constants, Interrupts_NamesAndCooldowns)
{
    expect_ability(Constants::interrupts, 6552, "Pummel", 15s);
    expect_ability(Constants::interrupts, 57994, "Wind Shear", 12s);
    expect_ability(Constants::interrupts, 2139, "Counterspell", 24s);
    expect_ability(Constants::interrupts, 15487, "Silence", 45s);
    expect_ability(Constants::interrupts, 147362, "Counter Shot", 24s);
    expect_ability(Constants::interrupts, 106839, "Skull Bash", 15s);
    expect_ability(Constants::interrupts, 78675, "Solar Beam", 60s);
}

TEST(Constants, CrowdControls_UseTheIdOfTheCast)
{
    expect_ability(Constants::crowd_controls, 122, "Frost Nova", 30s);
    expect_ability(Constants::crowd_controls, 207167, "Blinding Sleet", 60s);
    expect_ability(Constants::crowd_controls, 108199, "Gorefiend's Grasp", 90s);
    expect_ability(Constants::crowd_controls, 202137, "Sigil of Silence", 90s);
    expect_ability(Constants::crowd_controls, 202138, "Sigil of Chains", 60s);
    expect_ability(Constants::crowd_controls, 358385, "Landslide", 90s);
    expect_ability(Constants::crowd_controls, 357210, "Deep Breath", 120s);
    expect_ability(Constants::crowd_controls, 368970, "Tail Swipe", 180s);
    expect_ability(Constants::crowd_controls, 115750, "Blinding Light", 90s);
}

TEST(Constants, CrowdControls_CooldownsOfPatch11_2_7)
{
    expect_ability(Constants::crowd_controls, 179057, "Chaos Nova", 45s);
    expect_ability(Constants::crowd_controls, 207684, "Sigil of Misery", 120s);
    expect_ability(Constants::crowd_controls, 116844, "Ring of Peace", 45s);
    expect_ability(Constants::crowd_controls, 8122, "Psychic Scream", 45s);
    expect_ability(Constants::crowd_controls, 51490, "Thunderstorm", 30s);
    expect_ability(Constants::crowd_controls, 197214, "Sundering", 40s);
    expect_ability(Constants::crowd_controls, 5484, "Howl of Terror", 40s);
}

TEST(Constants, CrowdControls_LimitedToTheirSpecs)
{
    const auto specs_that_can_use = [](int spell_id) {
        const auto* ability = Constants::find_by_id(Constants::crowd_controls, spell_id);
        std::set<std::string_view> names;
        for (const auto& spec : Constants::specs) {
            if (spec.class_name == ability->class_name && Constants::can_use(*ability, spec.id)) {
                names.insert(spec.name);
            }
        }
        return names;
    };
    using Names                    = std::set<std::string_view>;
    constexpr int gorefiends_grasp = 108199;
    constexpr int sigil_of_silence = 202137;
    constexpr int sigil_of_chains  = 202138;
    constexpr int sundering        = 197214;
    constexpr int thunderstorm     = 51490;

    EXPECT_EQ(specs_that_can_use(gorefiends_grasp), Names { "Blood Death Knight" });
    EXPECT_EQ(specs_that_can_use(sigil_of_silence), Names { "Vengeance Demon Hunter" });
    EXPECT_EQ(specs_that_can_use(sigil_of_chains), Names { "Vengeance Demon Hunter" });
    EXPECT_EQ(specs_that_can_use(sundering), Names { "Enhancement Shaman" });
    EXPECT_EQ(specs_that_can_use(thunderstorm).size(), 3u);
}

TEST(Constants, InterruptsAndCrowdControlsShareNoSpell)
{
    for (const auto& interrupt : Constants::interrupts) {
        EXPECT_EQ(Constants::find_by_id(Constants::crowd_controls, interrupt.id), nullptr)
            << interrupt.name;
    }
}
