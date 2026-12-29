#ifndef SHOTCALLERENGINEWOW_CONSTANTS_H
#define SHOTCALLERENGINEWOW_CONSTANTS_H

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace Constants {

using std::chrono_literals::operator""ms;
using std::chrono_literals::operator""s;

struct IdentifyingSpell {
    int id;
    std::string_view class_name;
    std::string_view name;
};

struct Spec {
    int id;
    std::string_view class_name;
    std::string_view name;
};

inline constexpr std::span<const int> any_spec;

struct PlayerAbility {
    int id;
    std::string_view class_name;
    std::string_view name;
    std::chrono::seconds cooldown;
    std::span<const int> required_specs = any_spec;
};

struct BattleRez {
    int id;
    std::string_view name;
};

enum class Mechanic : std::uint8_t { Kick,
    Stun,
    Dispel,
    TankHit,
    Movement,
    Awareness };

struct EnemySpellProfile {
    std::string_view dungeon;
    std::string_view enemy_id;
    int spell_id;
    std::string_view spell_name;
    std::chrono::milliseconds first_cast;
    std::chrono::milliseconds cooldown;
    std::string_view callout;
    Mechanic mechanic;
};

inline constexpr auto identifying_spells = std::to_array<IdentifyingSpell>({
    { 48265, "Death Knight", "Death's Advance" },
    { 48743, "Death Knight", "Death Pact" },
    { 48707, "Death Knight", "Anti-Magic Shell" },
    { 258920, "Demon Hunter", "Immolation Aura" },
    { 198793, "Demon Hunter", "Vengeful Retreat" },
    { 1126, "Druid", "Mark of the Wild" },
    { 8936, "Druid", "Regrowth" },
    { 364342, "Evoker", "Blessing of the Bronze" },
    { 361469, "Evoker", "Living Flame" },
    { 5384, "Hunter", "Feign Death" },
    { 1459, "Mage", "Arcane Intellect" },
    { 1953, "Mage", "Blink" },
    { 212653, "Mage", "Shimmer" },
    { 116670, "Monk", "Vivify" },
    { 109132, "Monk", "Roll" },
    { 115008, "Monk", "Chi Torpedo" },
    { 19750, "Paladin", "Flash of Light" },
    { 190784, "Paladin", "Divine Steed" },
    { 21562, "Priest", "Power Word: Fortitude" },
    { 2061, "Priest", "Flash Heal" },
    { 1784, "Rogue", "Stealth" },
    { 36554, "Rogue", "Shadowstep" },
    { 8004, "Shaman", "Healing Surge" },
    { 462854, "Shaman", "Skyfury" },
    { 111771, "Warlock", "Demonic Gateway" },
    { 29893, "Warlock", "Create Soulwell" },
    { 6673, "Warrior", "Battle Shout" },
    { 6544, "Warrior", "Heroic Leap" },
});

inline constexpr auto specs = std::to_array<Spec>({
    { 250, "Death Knight", "Blood Death Knight" },
    { 251, "Death Knight", "Frost Death Knight" },
    { 252, "Death Knight", "Unholy Death Knight" },
    { 577, "Demon Hunter", "Havoc Demon Hunter" },
    { 581, "Demon Hunter", "Vengeance Demon Hunter" },
    { 1480, "Demon Hunter", "Devourer Demon Hunter" },
    { 102, "Druid", "Balance Druid" },
    { 103, "Druid", "Feral Druid" },
    { 104, "Druid", "Guardian Druid" },
    { 105, "Druid", "Restoration Druid" },
    { 1467, "Evoker", "Devastation Evoker" },
    { 1468, "Evoker", "Preservation Evoker" },
    { 1473, "Evoker", "Augmentation Evoker" },
    { 253, "Hunter", "Beast Mastery Hunter" },
    { 254, "Hunter", "Marksmanship Hunter" },
    { 255, "Hunter", "Survival Hunter" },
    { 62, "Mage", "Arcane Mage" },
    { 63, "Mage", "Fire Mage" },
    { 64, "Mage", "Frost Mage" },
    { 268, "Monk", "Brewmaster Monk" },
    { 269, "Monk", "Windwalker Monk" },
    { 270, "Monk", "Mistweaver Monk" },
    { 65, "Paladin", "Holy Paladin" },
    { 66, "Paladin", "Protection Paladin" },
    { 70, "Paladin", "Retribution Paladin" },
    { 256, "Priest", "Discipline Priest" },
    { 257, "Priest", "Holy Priest" },
    { 258, "Priest", "Shadow Priest" },
    { 259, "Rogue", "Assassination Rogue" },
    { 260, "Rogue", "Outlaw Rogue" },
    { 261, "Rogue", "Subtlety Rogue" },
    { 262, "Shaman", "Elemental Shaman" },
    { 263, "Shaman", "Enhancement Shaman" },
    { 264, "Shaman", "Restoration Shaman" },
    { 265, "Warlock", "Affliction Warlock" },
    { 266, "Warlock", "Demonology Warlock" },
    { 267, "Warlock", "Destruction Warlock" },
    { 71, "Warrior", "Arms Warrior" },
    { 72, "Warrior", "Fury Warrior" },
    { 73, "Warrior", "Protection Warrior" },
});

inline constexpr std::array balance_druid          = { 102 };
inline constexpr std::array other_druids           = { 103, 104, 105 };
inline constexpr std::array ranged_hunters         = { 253, 254 };
inline constexpr std::array survival_hunter        = { 255 };
inline constexpr std::array shadow_priest          = { 258 };
inline constexpr std::array blood_death_knight     = { 250 };
inline constexpr std::array vengeance_demon_hunter = { 581 };
inline constexpr std::array enhancement_shaman     = { 263 };

inline constexpr auto interrupts = std::to_array<PlayerAbility>({
    { 47528, "Death Knight", "Mind Freeze", 15s },
    { 183752, "Demon Hunter", "Disrupt", 15s },
    { 106839, "Druid", "Skull Bash", 15s, other_druids },
    { 78675, "Druid", "Solar Beam", 60s, balance_druid },
    { 351338, "Evoker", "Quell", 20s },
    { 187707, "Hunter", "Muzzle", 15s, survival_hunter },
    { 147362, "Hunter", "Counter Shot", 24s, ranged_hunters },
    { 2139, "Mage", "Counterspell", 24s },
    { 116705, "Monk", "Spear Hand Strike", 15s },
    { 96231, "Paladin", "Rebuke", 15s },
    { 15487, "Priest", "Silence", 45s, shadow_priest },
    { 1766, "Rogue", "Kick", 15s },
    { 57994, "Shaman", "Wind Shear", 12s },
    { 19647, "Warlock", "Spell Lock", 24s },
    { 6552, "Warrior", "Pummel", 15s },
});

inline constexpr auto crowd_controls = std::to_array<PlayerAbility>({
    { 207167, "Death Knight", "Blinding Sleet", 60s },
    { 108199, "Death Knight", "Gorefiend's Grasp", 90s, blood_death_knight },
    { 179057, "Demon Hunter", "Chaos Nova", 45s },
    { 202137, "Demon Hunter", "Sigil of Silence", 90s, vengeance_demon_hunter },
    { 207684, "Demon Hunter", "Sigil of Misery", 120s },
    { 202138, "Demon Hunter", "Sigil of Chains", 60s, vengeance_demon_hunter },
    { 102359, "Druid", "Mass Entanglement", 30s },
    { 102793, "Druid", "Ursol's Vortex", 60s },
    { 132469, "Druid", "Typhoon", 30s },
    { 358385, "Evoker", "Landslide", 90s },
    { 357210, "Evoker", "Deep Breath", 120s },
    { 368970, "Evoker", "Tail Swipe", 180s },
    { 109248, "Hunter", "Binding Shot", 45s },
    { 122, "Mage", "Frost Nova", 30s },
    { 31661, "Mage", "Dragon's Breath", 45s },
    { 113724, "Mage", "Ring of Frost", 45s },
    { 157981, "Mage", "Blast Wave", 30s },
    { 119381, "Monk", "Leg Sweep", 60s },
    { 116844, "Monk", "Ring of Peace", 45s },
    { 115750, "Paladin", "Blinding Light", 90s },
    { 8122, "Priest", "Psychic Scream", 45s },
    { 192058, "Shaman", "Capacitor Totem", 60s },
    { 51485, "Shaman", "Earthgrab Totem", 30s },
    { 51490, "Shaman", "Thunderstorm", 30s },
    { 197214, "Shaman", "Sundering", 40s, enhancement_shaman },
    { 5484, "Warlock", "Howl of Terror", 40s },
    { 30283, "Warlock", "Shadowfury", 60s },
    { 5246, "Warrior", "Intimidating Shout", 90s },
    { 46968, "Warrior", "Shockwave", 40s },
});

inline constexpr auto battle_rezzes = std::to_array<BattleRez>({
    { 20484, "Rebirth" },
    { 20707, "Soulstone" },
    { 61999, "Raise Ally" },
    { 391054, "Intercession" },
});

inline constexpr auto enemy_data = std::to_array<EnemySpellProfile>({
    { "Eco-dome", "245092", 1215850, "Earthcrusher", 20000ms, 37000ms, "AoE", Mechanic::Stun },
    { "Eco-dome", "234883", 1221152, "Gorging Smash", 6500ms, 18200ms, "AoE", Mechanic::Stun },
    { "Eco-dome", "242631", 1235368, "Arcane Slash", 6900ms, 15800ms, "Tank Frontal", Mechanic::TankHit },
    { "Eco-dome", "236995", 1226111, "Volatile Ejection", 15000ms, 20600ms, "Ejection", Mechanic::Movement },
    { "Eco-dome", "234957", 1221483, "Arcing Energy", 15000ms, 20600ms, "Dispel", Mechanic::Dispel },
    { "Eco-dome", "234962", 1221679, "Farstalker's Leap", 6000ms, 13300ms, "Leap", Mechanic::Movement },
    { "Tazavesh", "180567", 357827, "Frantic Rip", 5000ms, 17000ms, "Leap", Mechanic::Movement },
    { "Tazavesh", "246285", 1240912, "Pierce", 14300ms, 23000ms, "Buster", Mechanic::TankHit },
    { "Tazavesh", "246285", 1240821, "Energized Slam", 8000ms, 23000ms, "Spread", Mechanic::Awareness },
    { "Tazavesh", "178165", 355429, "Tidal Stomp", 11300ms, 23000ms, "AOE", Mechanic::Stun },
    { "Tazavesh", "178141", 355132, "Invigorating Fish Stick", 9700ms, 27900ms, "Fish sticks", Mechanic::Awareness },
    { "Tazavesh", "180429", 357238, "Wandering Pulsar", 13600ms, 26700ms, "Pulsar", Mechanic::Awareness },
    { "Tazavesh", "179386", 368661, "Sword Toss", 8300ms, 14500ms, "Toss", Mechanic::Movement },
    { "Tazavesh", "177716", 351119, "Shuriken Blitz", 8000ms, 18200ms, "Tee Pee", Mechanic::Kick },
    { "Tazavesh", "177816", 355915, "Glyph of Restraint", 7300ms, 17000ms, "Dispel", Mechanic::Dispel },
    { "Tazavesh", "180431", 357260, "Unstable Rift", 13300ms, 21800ms, "Unstable Rift", Mechanic::Kick },
    { "Halls of Atonement", "164557", 326409, "Thrash", 8900ms, 23000ms, "AOE", Mechanic::Stun },
    { "Halls of Atonement", "167607", 1235326, "Disrupting Screech", 15900ms, 32800ms, "Stop casting", Mechanic::Stun },
    { "Halls of Atonement", "164562", 326450, "Loyal Beasts", 15300ms, 24200ms, "Loyal Beast", Mechanic::Kick },
    { "Halls of Atonement", "165414", 325876, "Mark of Obliteration", 9700ms, 24200ms, "Dispel", Mechanic::Dispel },
    { "Floodgate", "230748", 465827, "Warp Blood", 6800ms, 19400ms, "Warp blood", Mechanic::Awareness },
    { "Floodgate", "231014", 465120, "Wind Up", 8300ms, 17000ms, "Loaderbots spinning", Mechanic::Awareness },
    { "Dawnbreaker", "214761", 432448, "Stygian Seed", 8300ms, 23000ms, "Seed", Mechanic::Awareness },
    { "Dawnbreaker", "214761", 431364, "Tormenting Ray", 3300ms, 10900ms, "Ray", Mechanic::Awareness },
    { "Dawnbreaker", "210966", 451107, "Bursting Cocoon", 4900ms, 20600ms, "Cocoon", Mechanic::Awareness },
    { "Dawnbreaker", "228540", 431309, "Ensnaring Shadows", 12400ms, 23000ms, "Curse", Mechanic::Dispel },
    { "Dawnbreaker", "213892", 431309, "Ensnaring Shadows", 12400ms, 23000ms, "Curse", Mechanic::Dispel },
    { "Dawnbreaker", "211261", 451102, "Shadowy Decay", 14300ms, 27800ms, "Aoe", Mechanic::Stun },
    { "Dawnbreaker", "211261", 451119, "Abyssal Blast", 8300ms, 12100ms, "Dot", Mechanic::Dispel },
    { "Dawnbreaker", "211262", 451119, "Abyssal Blast", 3900ms, 12100ms, "Dot", Mechanic::Dispel },
    { "Dawnbreaker", "211263", 451119, "Abyssal Blast", 4900ms, 12100ms, "Dot", Mechanic::Dispel },
    { "Dawnbreaker", "211263", 450854, "Dark Orb", 12100ms, 24300ms, "Orb", Mechanic::Awareness },
    { "Ara-kara", "216293", 434793, "Resonant Barrage", 4000ms, 16900ms, "AoE Barrage", Mechanic::Kick },
    { "Ara-kara", "217531", 434802, "Horrifying Shrill", 9600ms, 20800ms, "Fear", Mechanic::Kick },
    { "Ara-kara", "218324", 438877, "Call of the Brood", 12100ms, 21900ms, "AoE", Mechanic::Stun },
    { "Ara-kara", "216338", 1241693, "Locust Swarm", 6000ms, 30300ms, "AoE", Mechanic::Stun },
    { "Ara-kara", "223253", 448248, "Revolting Volley", 4800ms, 20600ms, "Volley", Mechanic::Kick },
    { "Ara-kara", "216364", 433841, "Venom Volley", 5800ms, 19000ms, "Volley", Mechanic::Kick },
    { "Priory of the Sacred Flame", "206696", 427609, "Disrupting Shout", 20400ms, 23000ms, "Stop casting", Mechanic::Stun },
    { "Priory of the Sacred Flame", "206696", 427621, "Impale", 3800ms, 15700ms, "Impale bleed", Mechanic::TankHit },
    { "Priory of the Sacred Flame", "221760", 444743, "Fireball Volley", 9500ms, 24300ms, "Volley", Mechanic::Kick },
    { "Priory of the Sacred Flame", "212826", 448485, "Shield Slam", 5900ms, 12100ms, "Tank Buster", Mechanic::TankHit },
    { "Priory of the Sacred Flame", "212826", 448492, "Thunderclap", 14700ms, 15700ms, "AoE", Mechanic::Stun },
    { "Priory of the Sacred Flame", "212831", 427897, "Heat Wave", 10800ms, 18200ms, "AoE", Mechanic::Stun },
    { "Priory of the Sacred Flame", "239833", 424431, "Holy Radiance", 26100ms, 37600ms, "AoE", Mechanic::Stun },
    { "Priory of the Sacred Flame", "206704", 448791, "Sacred Toll", 15500ms, 21700ms, "AoE", Mechanic::Stun },
    { "Priory of the Sacred Flame", "206699", 446776, "Pounce", 7000ms, 15800ms, "Leap bleed", Mechanic::Movement },
    { "Cinderbrew Meadery", "214697", 463206, "Tenderize", 8100ms, 18100ms, "Knock", Mechanic::Kick },
    { "Cinderbrew Meadery", "210269", 463218, "Volatile Keg", 8500ms, 24200ms, "DoT", Mechanic::Kick },
    { "Cinderbrew Meadery", "223423", 448619, "Reckless Delivery", 9100ms, 30300ms, "Charge", Mechanic::Kick },
    { "Cinderbrew Meadery", "220946", 442995, "Swarming Surprise", 10300ms, 23000ms, "AoE", Mechanic::Kick },
    { "Cinderbrew Meadery", "222964", 441434, "Failed Batch", 8700ms, 23000ms, "Batch", Mechanic::Stun },
    { "Cinderbrew Meadery", "220141", 440687, "Honey Volley", 5900ms, 25400ms, "Volley", Mechanic::Kick },
    { "Cinderbrew Meadery", "218671", 437956, "Erupting Inferno", 10500ms, 18200ms, "Dispel", Mechanic::Kick },
});

// Returns the row with the given ID, or nullptr when the table has none.
template <typename Table>
constexpr auto find_by_id(const Table& table, int id) -> const std::ranges::range_value_t<Table>*
{
    const auto row = std::ranges::find(table, id, &std::ranges::range_value_t<Table>::id);
    return row == table.end() ? nullptr : std::to_address(row);
}

// Returns the class that can cast a spell, or an empty view when it isn't class-specific.
constexpr std::string_view get_class_from_spell(int spell_id)
{
    if (const auto* spell = find_by_id(identifying_spells, spell_id)) {
        return spell->class_name;
    }
    if (const auto* interrupt = find_by_id(interrupts, spell_id)) {
        return interrupt->class_name;
    }
    if (const auto* crowd_control = find_by_id(crowd_controls, spell_id)) {
        return crowd_control->class_name;
    }
    return "";
}

// True when a player's spec can use an ability; a spec ID of 0 means unknown and allows any.
constexpr bool can_use(const PlayerAbility& ability, int spec_id)
{
    return spec_id == 0 || ability.required_specs.empty()
        || std::ranges::contains(ability.required_specs, spec_id);
}

constexpr bool is_battle_rez(int spell_id)
{
    return find_by_id(battle_rezzes, spell_id) != nullptr;
}

constexpr bool is_tracked_enemy(std::string_view enemy_id)
{
    return std::ranges::contains(enemy_data, enemy_id, &EnemySpellProfile::enemy_id);
}

// Returns the delivery protocol name for a mechanic.
constexpr std::string_view get_mechanic_name(Mechanic mechanic)
{
    switch (mechanic) {
    case Mechanic::Kick:
        return "kick";
    case Mechanic::Stun:
        return "stop";
    case Mechanic::Dispel:
        return "dispel";
    case Mechanic::TankHit:
        return "tank";
    case Mechanic::Movement:
        return "movement";
    case Mechanic::Awareness:
        return "awareness";
    }

    return "awareness";
}

} // namespace Constants

#endif // SHOTCALLERENGINEWOW_CONSTANTS_H
