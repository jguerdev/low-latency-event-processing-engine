#include "line_reader.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <thread>
#include <utility>

volatile std::sig_atomic_t stop_requested = 0;

namespace ch = std::chrono;

namespace {

constexpr std::string_view log_name_marker = "WoWCombatLog";
constexpr auto rotation_check_interval     = ch::seconds { 2 };
constexpr auto new_line_poll_interval      = ch::milliseconds { 250 };

// Parses one line, without its trailing carriage return, and passes it to the engine.
void handle_log_line(std::string& line, ShotCallEngine& engine)
{
    if (line.ends_with('\r')) {
        line.pop_back();
    }
    if (const auto event = parse_line(line)) {
        engine.handle_event(*event);
    }
}

// Opens the newest log when it isn't the current one; returns whether it switched.
bool switch_to_newer_log(
    const std::string& directory, std::string& current_file, std::ifstream& log_file)
{
    const std::string latest = select_latest_log(directory, current_file);
    if (latest.empty() || latest == current_file) {
        return false;
    }
    std::ifstream newer_log { latest };
    if (!newer_log.is_open()) {
        return false;
    }
    log_file     = std::move(newer_log);
    current_file = latest;
    std::cout << "Switched to new combat log: " << current_file << std::endl;
    return true;
}

}

std::string select_latest_log(const std::string& directory, const std::string& current_path)
{
    namespace fs = std::filesystem;

    if (!fs::is_directory(directory)) {
        return { };
    }

    std::string latest_file;
    fs::file_time_type latest_time;
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (!entry.is_regular_file()) {
            continue;
        }

        const std::string filename = entry.path().filename().string();
        if (!filename.contains(log_name_marker)) {
            continue;
        }

        const auto file_time = entry.last_write_time();
        if (latest_file.empty() || file_time > latest_time) {
            latest_time = file_time;
            latest_file = entry.path().string();
        }
    }

    if (latest_file == current_path) {
        return current_path;
    }
    return latest_file;
}

std::string get_latest_combat_log(const std::string& logs_directory)
{
    namespace fs = std::filesystem;

    if (!fs::is_directory(logs_directory)) {
        std::cerr << "Logs directory does not exist: " << logs_directory << std::endl;
        return "";
    }

    std::string latest_file = select_latest_log(logs_directory);
    if (latest_file.empty()) {
        std::cerr << "No combat log files found in: " << logs_directory << std::endl;
        return "";
    }

    std::cout << "Found latest combat log: " << latest_file << std::endl;
    return latest_file;
}

bool read_complete_line(std::istream& file, std::string& line)
{
    if (std::getline(file, line) && !file.eof()) {
        return true;
    }
    file.clear();
    file.seekg(-static_cast<std::streamoff>(line.size()), std::ios::cur);
    return false;
}

void monitor_file(const std::string& directory, const std::string& initial_file,
    ShotCallEngine& engine, const std::stop_token& stop_token, bool replay)
{
    std::ifstream log_file { initial_file };
    if (!log_file.is_open()) {
        std::cerr << "Failed to open combat log: " << initial_file << std::endl;
        return;
    }

    std::string current_file = initial_file;
    if (!replay) {
        log_file.seekg(0, std::ios::end);
    }
    std::cout << "Monitoring: " << current_file << std::endl;

    std::string line;
    auto last_rotation_check = ch::steady_clock::now();
    while (stop_requested == 0 && !stop_token.stop_requested()
        && !engine.strict_party_violation()) {
        if (read_complete_line(log_file, line)) {
            handle_log_line(line, engine);
            continue;
        }

        const auto now = ch::steady_clock::now();
        if (now - last_rotation_check >= rotation_check_interval) {
            last_rotation_check = now;
            if (switch_to_newer_log(directory, current_file, log_file)) {
                continue;
            }
        }

        std::this_thread::sleep_for(new_line_poll_interval);
    }
}
