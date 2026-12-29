#include <algorithm>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "engine.h"
#include "parser.h"
#include "protocol.h"

namespace {

// Runs work over the whole log repeatedly and returns the median nanoseconds per line.
template <typename Work>
double median_nanoseconds_per_line(std::size_t line_count, const Work& work)
{
    constexpr int samples         = 21;
    constexpr int runs_per_sample = 200;

    std::vector<double> results;
    for (int sample = 0; sample < samples; ++sample) {
        const auto start = std::chrono::steady_clock::now();
        for (int run = 0; run < runs_per_sample; ++run) {
            work();
        }
        const std::chrono::duration<double, std::nano> elapsed
            = std::chrono::steady_clock::now() - start;
        results.push_back(elapsed.count() / runs_per_sample / static_cast<double>(line_count));
    }
    std::ranges::sort(results);
    return results[samples / 2];
}

} // namespace

// Measures parsing alone, then the full path from log line to serialized callout.
int main(int argc, char* argv[])
{
    std::ifstream log { argc > 1 ? argv[1] : "sample_logs/combat_log_sample.txt" };
    std::vector<std::string> lines;
    for (std::string line; std::getline(log, line);) {
        lines.push_back(line);
    }
    if (lines.empty()) {
        std::cerr << "Usage: ShotCallerBenchmark [combat_log]\n";
        return 1;
    }

    std::size_t parsed = 0;
    const double parse = median_nanoseconds_per_line(lines.size(), [&] {
        for (const auto& line : lines) {
            if (parse_line(line)) {
                ++parsed;
            }
        }
    });

    std::size_t callouts = 0;
    std::size_t bytes    = 0;
    const double total   = median_nanoseconds_per_line(lines.size(), [&] {
        ShotCallEngine engine;
        engine.set_shotcall_callback(
            [&bytes](const EngineMessage& message) { bytes += serialize_message(message).size(); });
        callouts = 0;
        for (const auto& line : lines) {
            if (const auto event = parse_line(line)) {
                engine.handle_event(*event);
                callouts += engine.dispatch_due(event->time_stamp);
            }
        }
    });

    std::cout << "parse:           " << parse << " ns/line\n"
              << "line to callout: " << total << " ns/line (" << callouts << " callouts from "
              << lines.size() << " lines)\n";
    return parsed > 0 && bytes > 0 ? 0 : 1;
}
