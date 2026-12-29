#include <gtest/gtest.h>

#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>

#include "constants.h"

// --- get_class_from_identifying_spells ---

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
    EXPECT_EQ(Constants::get_class_from_spell(999999), "");
}

TEST(Constants, IdentifyingSpell_ZeroReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(0), "");
}

TEST(Constants, IdentifyingSpell_NegativeReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(-1), "");
}

// --- is_battle_rez ---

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
    EXPECT_FALSE(Constants::is_battle_rez(999999));
}

// --- is_tracked_enemy / enemy_data ---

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
        EXPECT_TRUE(seen_pairs.emplace(row.enemy_id, row.spell_id).second)
            << row.enemy_id << "/" << row.spell_id;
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
    int kick_rows = 0;
    for (const auto& row : Constants::enemy_data) {
        if (row.mechanic == Constants::Mechanic::Kick) {
            ++kick_rows;
        }
    }
    EXPECT_EQ(kick_rows, 14);
}

TEST(Constants, EnemyData_MechanicMapping)
{
    const auto mechanic_for = [](std::string_view enemy_id, int spell_id) {
        for (const auto& row : Constants::enemy_data) {
            if (row.enemy_id == enemy_id && row.spell_id == spell_id) {
                return std::optional<Constants::Mechanic> { row.mechanic };
            }
        }
        return std::optional<Constants::Mechanic> { };
    };

    EXPECT_EQ(mechanic_for("210269", 463218), Constants::Mechanic::Kick);
    EXPECT_EQ(mechanic_for("164557", 326409), Constants::Mechanic::Stun);
    EXPECT_EQ(mechanic_for("234957", 1221483), Constants::Mechanic::Dispel);
    EXPECT_EQ(mechanic_for("242631", 1235368), Constants::Mechanic::TankHit);
    EXPECT_EQ(mechanic_for("236995", 1226111), Constants::Mechanic::Movement);
    EXPECT_EQ(mechanic_for("214761", 431364), Constants::Mechanic::Awareness);
    EXPECT_FALSE(mechanic_for("000000", 1).has_value());
}

// --- find_by_id ---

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
    EXPECT_EQ(Constants::find_by_id(Constants::specs, 999999), nullptr);
    EXPECT_EQ(Constants::find_by_id(Constants::specs, 0), nullptr);
    EXPECT_EQ(Constants::find_by_id(Constants::interrupts, 999999), nullptr);
    EXPECT_EQ(Constants::find_by_id(Constants::crowd_controls, 999999), nullptr);
}

// --- get_class_from_spell ---

TEST(Constants, ClassFromInterruptSpell_Known)
{
    EXPECT_EQ(Constants::get_class_from_spell(6552), "Warrior");
    EXPECT_EQ(Constants::get_class_from_spell(57994), "Shaman");
}

TEST(Constants, ClassFromInterruptSpell_UnknownReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(999999), "");
    EXPECT_EQ(Constants::get_class_from_spell(0), "");
}

TEST(Constants, ClassFromCcSpell_Known)
{
    EXPECT_EQ(Constants::get_class_from_spell(46968), "Warrior");
    EXPECT_EQ(Constants::get_class_from_spell(179057), "Demon Hunter");
}

TEST(Constants, ClassFromCcSpell_UnknownReturnsEmpty)
{
    EXPECT_EQ(Constants::get_class_from_spell(999999), "");
    EXPECT_EQ(Constants::get_class_from_spell(0), "");
}

// --- interrupts / crowd_controls ---

void expect_ability(std::span<const Constants::PlayerAbility> table, int id, std::string_view name,
    std::chrono::seconds cooldown)
{
    const auto* ability = Constants::find_by_id(table, id);
    ASSERT_NE(ability, nullptr) << name;
    EXPECT_EQ(ability->name, name);
    EXPECT_EQ(ability->cooldown, cooldown) << name;
}

TEST(Constants, Interrupts_NamesAndCooldowns)
{
    using namespace std::chrono_literals;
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
    using namespace std::chrono_literals;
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
    using namespace std::chrono_literals;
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
    using Names = std::set<std::string_view>;

    EXPECT_EQ(specs_that_can_use(108199), Names { "Blood Death Knight" });
    EXPECT_EQ(specs_that_can_use(202137), Names { "Vengeance Demon Hunter" });
    EXPECT_EQ(specs_that_can_use(202138), Names { "Vengeance Demon Hunter" });
    EXPECT_EQ(specs_that_can_use(197214), Names { "Enhancement Shaman" });
    EXPECT_EQ(specs_that_can_use(51490).size(), 3u);
}

TEST(Constants, InterruptsAndCrowdControlsShareNoSpell)
{
    for (const auto& interrupt : Constants::interrupts) {
        EXPECT_EQ(Constants::find_by_id(Constants::crowd_controls, interrupt.id), nullptr)
            << interrupt.name;
    }
}
