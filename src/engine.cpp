#include "engine.h"

#include <algorithm>
#include <iostream>
#include <ranges>
#include <span>
#include <utility>

#include "constants.h"

namespace ch = std::chrono;

namespace {

constexpr int full_party_size = 5;
constexpr ch::milliseconds roster_snapshot_window { 500 };

// True when the source is a player affiliated with the logging player or their party.
bool is_cast_by_party_member(const CombatEvent& event)
{
    constexpr std::uint32_t affiliation_mine  = 0x1;
    constexpr std::uint32_t affiliation_party = 0x2;
    constexpr std::uint32_t type_player       = 0x400;
    return (event.source_flags & type_player) != 0
        && (event.source_flags & (affiliation_mine | affiliation_party)) != 0;
}

// Enemy events that can start a timeline; auras and idle casts do not engage.
bool is_hostile_action(EventType type)
{
    switch (type) {
    case EventType::SpellCastStart:
    case EventType::SpellCastSuccess:
    case EventType::SpellDamage:
    case EventType::SpellMissed:
    case EventType::SpellPeriodicDamage:
    case EventType::SwingDamage:
    case EventType::SwingMissed:
    case EventType::RangeDamage:
    case EventType::RangeMissed:
        return true;
    default:
        return false;
    }
}

// Returns the class's abilities from a table, keyed by spell ID and ready to use.
std::map<int, AbilityState> build_abilities(
    std::span<const Constants::PlayerAbility> table, std::string_view class_name)
{
    std::map<int, AbilityState> abilities;
    for (const auto& ability : table) {
        if (ability.class_name == class_name) {
            abilities.emplace(ability.id, AbilityState { &ability, { } });
        }
    }
    return abilities;
}

// Sets a player's class and resets their interrupts and crowd control to match.
void assign_class(Player& player, std::string_view class_name)
{
    player.class_name    = class_name;
    player.interrupts    = build_abilities(Constants::interrupts, class_name);
    player.crowd_control = build_abilities(Constants::crowd_controls, class_name);
}

// Returns the player's interrupt or crowd control with this spell ID, or nullptr.
AbilityState* find_ability(Player& player, int spell_id)
{
    for (auto* abilities : { &player.interrupts, &player.crowd_control }) {
        if (const auto entry = abilities->find(spell_id); entry != abilities->end()) {
            return &entry->second;
        }
    }
    return nullptr;
}

// Builds the spoken text for one dispatched call; all templates live here.
std::string format_spoken_call(
    const Constants::EnemySpellProfile& profile, const std::optional<Assignment>& assignment)
{
    std::string callout = std::string { profile.callout } + " soon";

    switch (profile.mechanic) {
    case Constants::Mechanic::Kick:
    case Constants::Mechanic::Stun: {
        if (!assignment) {
            return "this one is going off — " + callout;
        }
        const std::string player = assignment->player_name.empty() ? "" : assignment->player_name + " ";
        const std::string verb   = profile.mechanic == Constants::Mechanic::Kick ? "kick " : "stop ";
        return player + verb + callout;
    }
    case Constants::Mechanic::Dispel:
        return "Dispel " + callout;
    case Constants::Mechanic::TankHit:
        return "Tank " + callout;
    case Constants::Mechanic::Movement:
    case Constants::Mechanic::Awareness:
        break;
    }
    return callout;
}

} // namespace

ShotCallEngine::ShotCallEngine(ch::milliseconds call_lead, ch::milliseconds late_grace,
    ch::milliseconds reservation_window, ch::milliseconds party_status_interval,
    bool strict_party_size)
    : call_lead_ { call_lead }
    , late_grace_ { late_grace }
    , reservation_window_ { reservation_window }
    , party_status_interval_ { std::clamp(
          party_status_interval, ch::milliseconds { 20000 }, ch::milliseconds { 30000 }) }
    , strict_party_size_ { strict_party_size }
{
}

void ShotCallEngine::handle_event(const CombatEvent& event)
{
    const std::scoped_lock lock { mtx_ };
    learn_player_name_locked(event.source_id, event.name);
    learn_player_name_locked(event.target_id, event.target_name);

    if (event.type == EventType::CombatantInfo) {
        handle_combatant_info_locked(event);
        return;
    }
    finalize_roster_snapshot_if_due_locked(event.time_stamp, true);

    if (event.type == EventType::UnitDied || event.type == EventType::UnitDestroyed) {
        handle_death_locked(event.target_id);
        return;
    }
    if (handle_boundary_event_locked(event)) {
        wake_scheduler_locked();
        return;
    }

    if (event.type == EventType::SpellInterrupt) {
        resync_ability_locked(event.target_id, event.interrupted_spell_id, event.time_stamp);
    }
    if (is_cast_by_party_member(event)) {
        handle_player_event_locked(event);
    } else {
        handle_enemy_event_locked(event);
    }
}

bool ShotCallEngine::handle_boundary_event_locked(const CombatEvent& event)
{
    switch (event.type) {
    case EventType::ChallengeModeStart:
        start_challenge_locked(event.time_stamp);
        return true;
    case EventType::ChallengeModeEnd:
        if (challenge_active_) {
            end_run_locked();
        }
        return true;
    case EventType::EncounterStart:
        start_encounter_locked(event);
        return true;
    case EventType::EncounterEnd:
        encounter_active_ = false;
        return true;
    case EventType::ZoneChange:
        change_zone_locked(event.instance_id);
        return true;
    case EventType::CombatLogVersion:
        advanced_logging_ = event.advanced_logging;
        return true;
    default:
        return false;
    }
}

void ShotCallEngine::start_challenge_locked(TimePoint now)
{
    clear_enemies_locked();
    challenge_active_   = true;
    run_started_at_     = now;
    party_size_ok_      = true;
    party_status_since_ = now;
    begin_roster_snapshot_locked(now);
}

void ShotCallEngine::start_encounter_locked(const CombatEvent& event)
{
    encounter_active_   = true;
    party_status_since_ = event.time_stamp;
    begin_roster_snapshot_locked(event.time_stamp);

    party_size_ok_ = event.group_size == full_party_size;
    if (party_size_ok_) {
        return;
    }
    if (strict_party_size_ && event.group_size < full_party_size) {
        strict_party_violation_ = true;
        return;
    }
    std::cerr << "Encounter started with group size " << event.group_size << " (expected "
              << full_party_size << "); pausing shotcalls." << std::endl;
}

void ShotCallEngine::change_zone_locked(int zone_id)
{
    if (zone_id != current_zone_id_ && encounter_active_ && !challenge_active_) {
        end_run_locked();
    }
    current_zone_id_ = zone_id;
}

void ShotCallEngine::end_run_locked()
{
    clear_enemies_locked();
    challenge_active_ = false;
    encounter_active_ = false;
    party_size_ok_    = true;
    party_status_since_.reset();
    reset_roster_snapshot_locked();
}

void ShotCallEngine::clear_enemies_locked()
{
    enemy_roster_.clear();
    dead_enemies_.clear();
    shot_call_queue_.clear();
}

void ShotCallEngine::begin_roster_snapshot_locked(TimePoint started_at)
{
    reset_roster_snapshot_locked();
    roster_snapshot_pending_    = true;
    roster_snapshot_started_at_ = started_at;
}

void ShotCallEngine::reset_roster_snapshot_locked()
{
    run_roster_.clear();
    roster_snapshot_known_   = false;
    roster_snapshot_pending_ = false;
}

void ShotCallEngine::finalize_roster_snapshot_if_due_locked(TimePoint now, bool event_followed)
{
    if (!roster_snapshot_pending_
        || (!event_followed && now - roster_snapshot_started_at_ < roster_snapshot_window)) {
        return;
    }

    roster_snapshot_pending_ = false;
    roster_snapshot_known_   = !run_roster_.empty();
    if (roster_snapshot_known_ && strict_party_size_ && run_roster_.size() < full_party_size) {
        strict_party_violation_ = true;
    }
}

bool ShotCallEngine::in_active_run_locked() const
{
    return challenge_active_ || encounter_active_;
}

bool ShotCallEngine::player_in_current_run_locked(
    const std::string& guid, const Player& player) const
{
    if (roster_snapshot_known_) {
        return run_roster_.contains(guid);
    }
    return player.last_seen >= run_started_at_;
}

void ShotCallEngine::handle_death_locked(const std::string& guid)
{
    if (const auto player = roster_.find(guid); player != roster_.end()) {
        player->second.is_alive = false;
        return;
    }
    dead_enemies_.insert(guid);
    if (enemy_roster_.erase(guid) > 0) {
        wake_scheduler_locked();
    }
}

void ShotCallEngine::handle_player_event_locked(const CombatEvent& event)
{
    Player* player = find_or_identify_player_locked(event);
    if (player == nullptr) {
        return;
    }
    player->last_seen = event.time_stamp;

    if (event.type != EventType::SpellCastSuccess) {
        return;
    }
    if (Constants::is_battle_rez(event.spell_id)) {
        if (const auto target = roster_.find(event.target_id); target != roster_.end()) {
            target->second.is_alive = true;
        }
    } else if (auto* state = find_ability(*player, event.spell_id)) {
        state->on_cooldown_until = event.time_stamp + state->ability->cooldown;
    }
}

void ShotCallEngine::handle_enemy_event_locked(const CombatEvent& event)
{
    if (!in_active_run_locked() || !is_hostile_action(event.type)) {
        return;
    }

    if (!enemy_roster_.contains(event.source_id)) {
        track_enemy_locked(event);
    } else if (event.type == EventType::SpellCastStart
        || event.type == EventType::SpellCastSuccess) {
        resync_ability_locked(event.source_id, event.spell_id, event.time_stamp);
    }
}

void ShotCallEngine::handle_combatant_info_locked(const CombatEvent& event)
{
    if (event.source_id.empty()) {
        return;
    }

    if (in_active_run_locked()) {
        run_roster_.insert(event.source_id);
        if (roster_snapshot_pending_) {
            roster_snapshot_started_at_ = event.time_stamp;
        }
    }

    const auto* spec = Constants::find_by_id(Constants::specs, event.spec_id);
    if (spec == nullptr) {
        return;
    }

    Player& player = roster_[event.source_id];
    if (player.class_name != spec->class_name) {
        assign_class(player, spec->class_name);
    }
    player.spec_id   = event.spec_id;
    player.last_seen = event.time_stamp;
}

Player* ShotCallEngine::find_or_identify_player_locked(const CombatEvent& event)
{
    if (const auto known = roster_.find(event.source_id); known != roster_.end()) {
        return &known->second;
    }

    const std::string_view class_name = Constants::get_class_from_spell(event.spell_id);
    if (class_name.empty()) {
        return nullptr;
    }

    Player& player = roster_[event.source_id];
    player.name    = event.name;
    assign_class(player, class_name);
    return &player;
}

void ShotCallEngine::learn_player_name_locked(const std::string& guid, std::string_view name)
{
    if (guid.empty() || name.empty()) {
        return;
    }
    if (const auto player = roster_.find(guid);
        player != roster_.end() && player->second.name.empty()) {
        player->second.name = name;
    }
}

void ShotCallEngine::track_enemy_locked(const CombatEvent& event)
{
    if (dead_enemies_.contains(event.source_id) || !Constants::is_tracked_enemy(event.npc_id)) {
        return;
    }

    auto& abilities = enemy_roster_[event.source_id];
    for (const auto& profile : Constants::enemy_data) {
        if (profile.enemy_id == event.npc_id) {
            schedule_ability_locked(event.source_id, abilities.emplace_back(&profile),
                event.time_stamp + profile.first_cast, CallOrigin::Prediction);
        }
    }
}

void ShotCallEngine::resync_ability_locked(
    const std::string& enemy_guid, int spell_id, TimePoint cast_time)
{
    const auto enemy = enemy_roster_.find(enemy_guid);
    if (enemy == enemy_roster_.end()) {
        return;
    }

    for (auto& ability : enemy->second) {
        if (ability.profile->spell_id == spell_id) {
            schedule_ability_locked(
                enemy_guid, ability, cast_time + ability.profile->cooldown, CallOrigin::Resync);
            return;
        }
    }
}

void ShotCallEngine::schedule_ability_locked(
    const std::string& enemy_guid, EnemyAbility& ability, TimePoint due, CallOrigin origin)
{
    ++ability.schedule_generation;
    shot_call_queue_.emplace(due,
        ScheduledShotCall { enemy_guid, ability.profile, due, ability.schedule_generation, origin });
    wake_scheduler_locked();
}

EnemyAbility* ShotCallEngine::find_scheduled_ability_locked(const ScheduledShotCall& call)
{
    const auto enemy = enemy_roster_.find(call.enemy_guid);
    if (enemy == enemy_roster_.end()) {
        return nullptr;
    }
    for (auto& ability : enemy->second) {
        if (ability.profile == call.profile
            && ability.schedule_generation == call.schedule_generation) {
            return &ability;
        }
    }
    return nullptr;
}

void ShotCallEngine::wake_scheduler_locked()
{
    ++queue_revision_;
    wakeup_.notify_all();
}

std::optional<TimePoint> ShotCallEngine::next_actionable_time_locked() const
{
    if (!party_size_ok_ || shot_call_queue_.empty()) {
        return std::nullopt;
    }
    return shot_call_queue_.begin()->first - call_lead_;
}

std::optional<Assignment> ShotCallEngine::find_available_locked(
    std::map<int, AbilityState> Player::* abilities, TimePoint call_time) const
{
    std::optional<Assignment> best;
    TimePoint best_ready;
    for (const auto& [guid, player] : roster_) {
        if (!player.is_alive || !player_in_current_run_locked(guid, player)) {
            continue;
        }

        for (const auto& [spell_id, state] : player.*abilities) {
            if (state.on_cooldown_until > call_time
                || !Constants::can_use(*state.ability, player.spec_id)) {
                continue;
            }
            if (!best || state.on_cooldown_until < best_ready) {
                best       = Assignment { guid, player.name, spell_id, std::string { state.ability->name } };
                best_ready = state.on_cooldown_until;
            }
        }
    }
    return best;
}

std::optional<Assignment> ShotCallEngine::assign_player_locked(const ScheduledShotCall& call)
{
    std::optional<Assignment> assignment;
    if (call.profile->mechanic == Constants::Mechanic::Kick) {
        assignment = find_available_locked(&Player::interrupts, call.due);
    } else if (call.profile->mechanic == Constants::Mechanic::Stun) {
        assignment = find_available_locked(&Player::crowd_control, call.due);
    }

    if (assignment) {
        AbilityState& state
            = *find_ability(roster_.at(assignment->player_guid), assignment->spell_id);
        state.on_cooldown_until
            = call.due + std::min<ch::milliseconds>(reservation_window_, state.ability->cooldown);
    }
    return assignment;
}

void ShotCallEngine::set_shotcall_callback(MessageCallback callback)
{
    shotcall_callback_ = std::move(callback);
}

PartyStatus ShotCallEngine::party_status() const
{
    const std::scoped_lock lock { mtx_ };
    return party_status_locked();
}

bool ShotCallEngine::strict_party_violation() const
{
    const std::scoped_lock lock { mtx_ };
    return strict_party_violation_;
}

PartyStatus ShotCallEngine::party_status_locked() const
{
    const auto identified = std::ranges::count_if(roster_, [this](const auto& entry) {
        return player_in_current_run_locked(entry.first, entry.second);
    });
    return {
        .identified       = static_cast<int>(identified),
        .expected         = roster_snapshot_known_ ? static_cast<int>(run_roster_.size()) : full_party_size,
        .roster_known     = roster_snapshot_known_,
        .advanced_logging = advanced_logging_,
        .in_run           = in_active_run_locked(),
    };
}

std::optional<EngineMessage> ShotCallEngine::build_party_status_if_due_locked(TimePoint now)
{
    const PartyStatus status = party_status_locked();
    if (!status.in_run || status.identified >= status.expected) {
        party_status_since_.reset();
        return std::nullopt;
    }
    if (!party_status_since_) {
        party_status_since_ = now;
    }
    if (now - *party_status_since_ < party_status_interval_) {
        return std::nullopt;
    }
    party_status_since_ = now;

    EngineMessage message;
    message.type = MessageType::PartyStatus;
    message.text = std::to_string(status.identified) + "/" + std::to_string(status.expected)
        + " players identified. Use your class ability to identify yourself.";
    if (!status.advanced_logging) {
        message.text += " (enable advanced combat logging for automatic detection)";
    }
    message.call_id = next_call_id_++;
    return message;
}

EngineMessage ShotCallEngine::build_shotcall_locked(const ScheduledShotCall& call)
{
    const auto assignment = assign_player_locked(call);
    return {
        .type       = MessageType::ShotCall,
        .text       = format_spoken_call(*call.profile, assignment),
        .enemy_guid = call.enemy_guid,
        .mechanic   = std::string { Constants::get_mechanic_name(call.profile->mechanic) },
        .spell_id   = call.profile->spell_id,
        .due        = call.due,
        .call_id    = next_call_id_++,
        .origin     = call.origin,
        .assignment = assignment,
    };
}

std::vector<EngineMessage> ShotCallEngine::collect_due_messages_locked(TimePoint now)
{
    finalize_roster_snapshot_if_due_locked(now, false);

    std::vector<EngineMessage> messages;
    while (party_size_ok_ && !shot_call_queue_.empty()) {
        const auto next       = shot_call_queue_.begin();
        EnemyAbility* ability = find_scheduled_ability_locked(next->second);
        if (ability != nullptr && next->first - call_lead_ > now) {
            break;
        }

        const ScheduledShotCall call = std::move(next->second);
        shot_call_queue_.erase(next);
        if (ability == nullptr) {
            continue;
        }
        if (now <= call.due + late_grace_) {
            messages.push_back(build_shotcall_locked(call));
        }
        schedule_ability_locked(
            call.enemy_guid, *ability, call.due + call.profile->cooldown, CallOrigin::Prediction);
    }

    if (auto status = build_party_status_if_due_locked(now)) {
        messages.push_back(*std::move(status));
    }
    return messages;
}

void ShotCallEngine::deliver(const std::vector<EngineMessage>& messages) const
{
    if (!shotcall_callback_) {
        return;
    }
    for (const auto& message : messages) {
        shotcall_callback_(message);
    }
}

std::size_t ShotCallEngine::dispatch_due(TimePoint now)
{
    std::vector<EngineMessage> messages;
    {
        const std::scoped_lock lock { mtx_ };
        messages = collect_due_messages_locked(now);
    }
    deliver(messages);
    return messages.size();
}

void ShotCallEngine::process_shotcalls(const std::stop_token& stop_token)
{
    while (!stop_token.stop_requested()) {
        std::vector<EngineMessage> messages;
        {
            std::unique_lock lock { mtx_ };
            messages = collect_due_messages_locked(ch::system_clock::now());

            if (messages.empty()) {
                const auto changed
                    = [this, revision = queue_revision_] { return queue_revision_ != revision; };
                if (const auto deadline = next_actionable_time_locked()) {
                    wakeup_.wait_until(lock, stop_token, *deadline, changed);
                } else {
                    wakeup_.wait(lock, stop_token, changed);
                }
            }
        }
        deliver(messages);
    }
}
