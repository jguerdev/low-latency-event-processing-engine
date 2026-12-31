#include "line_writer.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace ch = std::chrono;

namespace {

const char* origin_name(CallOrigin origin)
{
    return origin == CallOrigin::Resync ? "resync" : "prediction";
}

}

std::string open_output_file(std::ofstream& file)
{
    namespace fs = std::filesystem;
    fs::create_directories("output");

    const std::time_t now = std::time(nullptr);
    std::tm local_time { };
    localtime_r(&now, &local_time);
    std::ostringstream path_builder;
    path_builder << "output/" << std::put_time(&local_time, "%Y-%m-%d_%H-%M-%S") << ".txt";
    std::string path = path_builder.str();

    file.open(path);
    if (!file.is_open()) {
        std::cerr << "Failed to open output file: " << path << std::endl;
    }

    return path;
}

MessageCallback make_shotcall_writer(std::ofstream& file)
{
    return [&file](const EngineMessage& message) {
        if (message.type == MessageType::PartyStatus) {
            file << "STATUS " << message.text << "\n";
        } else {
            file << "[" << std::format("{:%F %T}", ch::floor<ch::milliseconds>(message.due)) << " UTC] ["
                 << origin_name(message.origin) << "] [" << message.mechanic << "] "
                 << message.text;
            if (message.assignment) {
                file << " (" << message.assignment->spell_name << ")";
            }
            file << "\n";
        }
        file.flush();
    };
}
