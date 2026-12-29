#ifndef SHOTCALLERCPP_ENGINE_H
#define SHOTCALLERCPP_ENGINE_H

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "parser.h"

namespace Constants {
struct EnemySpellProfile;
struct PlayerAbility;
}

struct AbilityState {
    const Constants::PlayerAbility* ability = nullptr;
    TimePoint on_cooldown_until;
};

struct EnemyAbility {
    const Constants::EnemySpellProfile* profile = nullptr;
    std::uint64_t schedule_generation           = 0;
};

enum class CallOrigin : std::uint8_t { Prediction,
    Resync };

struct ScheduledShotCall {
    std::string enemy_guid;
    const Constants::EnemySpellProfile* profile = nullptr;
    TimePoint due;
    std::uint64_t schedule_generation = 0;
    CallOrigin origin                 = CallOrigin::Prediction;
};

struct Assignment {
    std::string player_guid;
    std::string player_name;
    int spell_id = 0;
    std::string spell_name;
};

enum class MessageType : std::uint8_t { ShotCall,
    PartyStatus };

struct EngineMessage {
    MessageType type = MessageType::ShotCall;
    std::string text;
    std::string enemy_guid;
    std::string mechanic;
    int spell_id = 0;
    TimePoint due;
    std::uint64_t call_id = 0;
    CallOrigin origin     = CallOrigin::Prediction;
    std::optional<Assignment> assignment;
};

using MessageCallback = std::function<void(const EngineMessage&)>;

struct Player {
    std::string name;
    std::string class_name;
    int spec_id = 0;
    std::map<int, AbilityState> interrupts;
    std::map<int, AbilityState> crowd_control;
    bool is_alive = true;
    TimePoint last_seen;
};

struct PartyStatus {
    int identified        = 0;
    int expected          = 0;
    bool roster_known     = false;
    bool advanced_logging = false;
    bool in_run           = false;
};

class ShotCallEngine {
public:
    // call_lead is how early a call may fire; late_grace is how late it may
    // fire; reservation_window reserves an assigned ability after dispatch;
    // party_status_interval is clamped to 20-30 seconds; strict_party_size
    // reports boundaries with fewer than five players instead of pausing.
    explicit ShotCallEngine(std::chrono::milliseconds call_lead = std::chrono::milliseconds { 2500 },
        std::chrono::milliseconds late_grace                    = std::chrono::milliseconds { 1000 },
        std::chrono::milliseconds reservation_window            = std::chrono::milliseconds { 3000 },
        std::chrono::milliseconds party_status_interval         = std::chrono::milliseconds { 25000 },
        bool strict_party_size                                  = false);
    void handle_event(const CombatEvent& event);
    // Sets the function that receives each message, called without the engine lock held.
    // Set it before any other thread uses the engine.
    void set_shotcall_callback(MessageCallback callback);
    // Dispatches every call whose window contains now, emits a party status
    // message when one is due, and returns the number of messages delivered.
    std::size_t dispatch_due(TimePoint now);
    // Dispatches calls until stop is requested, waiting for the next due time
    // or a new schedule change.
    void process_shotcalls(const std::stop_token& stop_token);
    PartyStatus party_status() const;
    // True when strict_party_size is on and a boundary reported fewer than
    // five players; the caller decides how to exit.
    bool strict_party_violation() const;

private:
    // Applies a run, encounter, zone, or logging change; returns false for any other event.
    bool handle_boundary_event_locked(const CombatEvent& event);
    void start_challenge_locked(TimePoint now);
    void start_encounter_locked(const CombatEvent& event);
    void change_zone_locked(int zone_id);
    void end_run_locked();
    void clear_enemies_locked();
    void handle_player_event_locked(const CombatEvent& event);
    void handle_enemy_event_locked(const CombatEvent& event);
    void handle_death_locked(const std::string& guid);
    void handle_combatant_info_locked(const CombatEvent& event);

    // Starts collecting the COMBATANT_INFO records that follow a boundary.
    void begin_roster_snapshot_locked(TimePoint started_at);
    void reset_roster_snapshot_locked();
    // Records the snapshot once its window closes or another event follows.
    void finalize_roster_snapshot_if_due_locked(TimePoint now, bool event_followed);
    bool in_active_run_locked() const;
    bool player_in_current_run_locked(const std::string& guid, const Player& player) const;
    PartyStatus party_status_locked() const;

    // Returns the player who caused the event, adding them if the spell reveals their
    // class, or nullptr when they are still unknown.
    Player* find_or_identify_player_locked(const CombatEvent& event);
    void learn_player_name_locked(const std::string& guid, std::string_view name);
    // Returns a living player and the earliest-ready ability for the call, or
    // nullopt if none is available. The player's name may be empty.
    std::optional<Assignment> find_available_locked(
        std::map<int, AbilityState> Player::* abilities, TimePoint call_time) const;
    // Picks a player for a kick or stop and keeps their ability reserved for it.
    std::optional<Assignment> assign_player_locked(const ScheduledShotCall& call);

    void track_enemy_locked(const CombatEvent& event);
    // Restarts the ability's timeline from a cast; does nothing for unknown enemies or spells.
    void resync_ability_locked(const std::string& enemy_guid, int spell_id, TimePoint cast_time);
    // Queues the ability's next call and invalidates any call already queued for it.
    void schedule_ability_locked(const std::string& enemy_guid, EnemyAbility& ability,
        TimePoint due, CallOrigin origin);
    // Returns the ability a call was scheduled for, or nullptr if the enemy died or the
    // ability was rescheduled since.
    EnemyAbility* find_scheduled_ability_locked(const ScheduledShotCall& call);
    std::vector<EngineMessage> collect_due_messages_locked(TimePoint now);
    EngineMessage build_shotcall_locked(const ScheduledShotCall& call);
    std::optional<EngineMessage> build_party_status_if_due_locked(TimePoint now);
    void deliver(const std::vector<EngineMessage>& messages) const;
    void wake_scheduler_locked();
    std::optional<TimePoint> next_actionable_time_locked() const;

    const std::chrono::milliseconds call_lead_;
    const std::chrono::milliseconds late_grace_;
    const std::chrono::milliseconds reservation_window_;
    const std::chrono::milliseconds party_status_interval_;
    const bool strict_party_size_;
    MessageCallback shotcall_callback_;

    mutable std::mutex mtx_;
    std::condition_variable_any wakeup_;
    std::uint64_t queue_revision_ = 0;
    std::uint64_t next_call_id_   = 1;
    std::optional<TimePoint> party_status_since_;
    bool strict_party_violation_ = false;
    std::map<std::string, Player> roster_;
    std::map<std::string, std::vector<EnemyAbility>> enemy_roster_;
    std::set<std::string> dead_enemies_;
    std::set<std::string> run_roster_;
    std::multimap<TimePoint, ScheduledShotCall> shot_call_queue_;
    bool challenge_active_        = false;
    bool encounter_active_        = false;
    bool party_size_ok_           = true;
    bool roster_snapshot_known_   = false;
    bool roster_snapshot_pending_ = false;
    TimePoint roster_snapshot_started_at_;
    bool advanced_logging_ = false;
    TimePoint run_started_at_;
    int current_zone_id_ = 0;
};

#endif // SHOTCALLERCPP_ENGINE_H
